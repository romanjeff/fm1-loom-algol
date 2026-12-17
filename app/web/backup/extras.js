// SPDX-License-Identifier: MPL-2.0
// LOOM-8's sample bank as a section of the backup file (fm1-base's web/backup page, EXTRAS; tag "LSMP"): read back
// through SMP_READ (17), written as the samples page writes it (BEGIN 11, WRITE 12, HDR 16, END 13), app/samples.c. The
// section is the bank's image as tools/loom_samples.py backup / extract make it (the 2048-byte header, then the data; a
// header alone with a count of 0 for an empty bank), so "loom_samples.py restore" takes the file too. Since Fiber Art
// Task 3b (no user samples) a restore writes the backup's LOOM-8 sounds alone (factoryOnly: an old backup's user
// samples left out, the FM-1 refusing them), and one with none leaves the bank as it is. tools/make_pages.py inlines it after app/web/samples/loom_samples.js,
// both inside one function that returns EXTRAS; tests/host/backup_web.mjs runs it against a simulated FM-1.
const SB = [0x7D, 0x46, 0x4C];
const SB_RC = { 1: "size or offset", 2: "erase", 3: "write", 4: "not begun", 5: "header", 6: "the data's check",
  7: "no samples", 8: "an update record's mark" };

// one request, its answer (the bytes after the command; one that is(r) accepts: a read's or a write's own offset, not
// a late answer to an earlier one) or an error; link: fm1-base's backup page Link
async function sbReq(link, cmd, args, ms = 3000, is = () => true) {
  link.send([0xF0, ...SB, cmd, ...args, 0xF7]);
  const end = Date.now() + ms;
  for (;;) {
    const left = end - Date.now();
    if (left <= 0 || link.lost) throw new Error("LOOM-8 stopped answering.");
    const p = await link.read(left);
    if (p && p.length > 5 && p[1] === SB[0] && p[2] === SB[1] && p[3] === SB[2] && p[4] === cmd && is(p.slice(5, -1))) return p.slice(5, -1);
  }
}
const off3 = (o) => [o & 0x7F, (o >> 7) & 0x7F, (o >> 14) & 0x7F];
const sameOff = (r, o) => r[1] === (o & 0x7F) && r[2] === ((o >> 7) & 0x7F) && r[3] === ((o >> 14) & 0x7F);

// n bytes of the bank from virtual offset off (224 a request; a lost answer asked again)
async function sbRead(link, off, n, onPart) {
  const out = new Uint8Array(n);
  for (let at = 0; at < n;) {
    const want = Math.min(READ_MAX, n - at), adr = off + at;
    let r = null;
    for (let k = 1; !r; k++) {
      try { r = await sbReq(link, 17, [0, ...off3(adr), want & 0x7F, want >> 7], 3000, (a) => sameOff(a, adr)); }
      catch (e) { if (k >= 4) throw e; }
    }
    if (r[4]) throw new Error(r[4] === 4 ? "LOOM-8 is in the middle of writing its samples. Try again when it's done."
                                         : `LOOM-8 couldn't read its samples (${SB_RC[r[4]] || r[4]}).`);
    const b = unpack7(r.slice(5));
    if (b.length < want) throw new Error("A piece of the samples went missing on the way. Press Back up again.");
    out.set(b.subarray(0, want), at);
    at += want;
    if (onPart) onPart(at / n);
  }
  return out;
}

function emptyBank() {
  const hdr = new Uint8Array(BANK_HDR), v = new DataView(hdr.buffer);
  v.setUint32(0, BANK_MAGIC, true);
  v.setUint16(4, BANK_VER, true);
  v.setUint32(16, BANK_SIZE, true);
  return hdr;
}

const OLD_BANK_SIZES = [0x36000, 0x23000];   // the bank's size before the 0.12 merge (216 KB: its windows ran into V15's ranges),
                                              // and from it to the Nebula round (140 KB: window 1 ran into V15's Bluetooth data)
// a section's bank image checked -> {count, used, img} (throws in plain words). A backup made for the 216 KB or the 140 KB
// bank is taken when its data lies where both layouts agree (the bank's first 124 KB: its size field rewritten, the CRC
// covers the data only); a longer one is refused here, before anything is sent (loom_samples.py restore lays it out again)
function bankOf(data) {
  const h = data.length >= BANK_HDR ? parseHeader(data.subarray(0, BANK_HDR)) : null;
  const size = data.length >= BANK_HDR ? new DataView(data.buffer, data.byteOffset, data.byteLength).getUint32(16, true) : 0;
  if (h && OLD_BANK_SIZES.includes(size) && data.length === BANK_HDR + h.dataLen && BANK_HDR + h.dataLen > REGIONS[0][1] + REGIONS[1][1])
    throw new Error(`These samples were made for the ${size / 1024} KB bank: ${Math.round(h.dataLen / 1024)} KB of data, this ` +
                    `LOOM-8 holds ${Math.floor(BANK_MAX_DATA / 1024)} KB. Load them again from their files (fewer of them).`);
  if (!h || h.dataLen > BANK_MAX_DATA || data.length !== BANK_HDR + h.dataLen)
    throw new Error("The samples in this backup are damaged.");
  if (size !== BANK_SIZE && !OLD_BANK_SIZES.includes(size) && h.count) throw new Error("These samples were made for another bank.");
  if (crc32(data.subarray(BANK_HDR)) !== h.crc) throw new Error("The samples in this backup are damaged (a byte changed).");
  let img = data;
  if (OLD_BANK_SIZES.includes(size)) {
    img = new Uint8Array(data);
    new DataView(img.buffer).setUint32(16, BANK_SIZE, true);
  }
  img = factoryOnly(img);
  return { count: img[6], old: h.count - img[6], used: h.dataLen, img };
}

const LOOM_SAMPLES = {
  tag: "LSMP",
  what: "the samples",
  async backup(link, onProgress = () => {}) {
    const info = await sbReq(link, 15, [0]);
    if (info[0] !== 2) throw new Error("This LOOM-8 is too old to back up its samples. Update it from the Install page.");
    const hdr = await sbRead(link, 0, BANK_HDR);       // (an old bank's user entries too: the FM-1's count is its factory
    if (new DataView(hdr.buffer).getUint32(0, true) !== BANK_MAGIC || !hdr[6]) {   // entries alone)
      onProgress(1);
      return emptyBank();
    }
    const h = parseHeader(hdr);
    if (!h || h.dataLen > BANK_MAX_DATA) throw new Error("LOOM-8's samples could not be read (their header).");
    const data = await sbRead(link, BANK_HDR, h.dataLen, onProgress);
    if (crc32(data) !== h.crc) throw new Error("The samples arrived damaged. Press Back up again.");
    const img = new Uint8Array(BANK_HDR + data.length);
    img.set(hdr);
    img.set(data, BANK_HDR);
    return img;
  },
  check(data) {
    const b = bankOf(data);
    return (b.count ? `LOOM-8's sounds: ${b.count} sample${b.count === 1 ? "" : "s"}` : "no LOOM-8 sounds (the bank is left as it is)") +
      (b.old ? ` (${b.old} old user sample${b.old === 1 ? "" : "s"}, no longer played, left out)` : "");
  },
  async restore(link, data, onProgress = () => {}) {
    const b = bankOf(data);
    if (!b.count) {                                  // (nothing of LOOM-8's in it: the bank left as it is)
      onProgress(1);
      return;
    }
    const total = b.img.length - BANK_HDR;
    for (const [cmd, args, ms, what] of frames(b.img)) {
      let r = null;
      for (let k = 1; !r; k++) {                     // a write again when its answer is lost (the same bytes)
        try { r = await sbReq(link, cmd, args, ms, (a) => cmd !== 12 || sameOff(a, what)); }
        catch (e) { if (cmd !== 12 || k >= 4) throw e; }
      }
      const rc = r.length ? r[r.length - 1] : 99;
      if (rc) throw new Error(`LOOM-8 didn't take the samples (${SB_RC[rc] || rc}).`);
      if (cmd === 12) onProgress((Math.min(what + 256, b.img.length) - BANK_HDR) / total);
    }
    const info = await sbReq(link, 15, [0]);
    if (info[5] !== b.count) throw new Error(`LOOM-8 shows ${info[5]} samples, not ${b.count}.`);
  },
};
return [LOOM_SAMPLES];
