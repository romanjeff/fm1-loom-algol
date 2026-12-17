// SPDX-License-Identifier: MPL-2.0
// LOOM-8's sample bank in the browser: the parts of tools/loom_samples.py and tools/sampleio.py the samples page
// (app/web/samples/index.html), the installer (app/web/install_app.js) and the backup page (app/web/backup/extras.js)
// share: the bank's constants and header, the upload's frames, the FM-1 over USB-MIDI. Since Fiber Art Task 3b (owner,
// 2026-11-04) the bank holds LOOM-8's own sounds alone (the factory set: factory.bin beside the samples page, written as
// it is); no page adds a user sample. A bank written before still reads: its user entries are ignored by the FM-1 and
// dropped here (factoryOnly). tests/host/samples_web.mjs checks this against loom_samples.py. Copyright (C) 2026
// Charles Vestal.

export const REGIONS = [[0xC1000, 0x1B000], [0xE5000, 0x4000], [0x94000, 0x3000]];   // (sampleio.py: clear of V15's 0x93000..0x93FFF, 0xE9000..0xFBFFF)
export const BANK_SIZE = REGIONS.reduce((a, r) => a + r[1], 0);
export const BANK_HDR = 2048, BANK_MAX_DATA = BANK_SIZE - BANK_HDR, BANK_VER = 3;
// the factory set (the kits' drums and the sound packs' cores): up to NFENT entries marked E_FACTORY (an entry's
// flags, byte 33), which its factory rows and the packs' models play (sample.h SMP_NFENT; tests/host/bank_test.py
// checks the three agree). The header has room for HDR_CAP entries: an old bank's count (its user entries too) up to it
export const NFENT = 28, E_FACTORY = 0x01;
export const NENT = NFENT;                    // the entries a bank written now holds: the factory set's alone
export const ENT0 = 64, ENT = 40, BANK_MAGIC = 0x504D534C, NAME_LEN = 12;
export const HDR_CAP = 49;                    // (BANK_HDR - ENT0) / ENT
export const HDR_USED = ENT0 + NENT * ENT;    // the header's bytes an upload stages (1184)
export const PART = 320, NPART = Math.ceil(HDR_USED / PART);
export const READ_MAX = 224;                  // samples.c SB_READ_MAX

let CRC_T = null;
export function crc32(b) {                        // zlib.crc32
  if (!CRC_T) {
    CRC_T = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
      let c = n;
      for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
      CRC_T[n] = c >>> 0;
    }
  }
  let c = 0xFFFFFFFF;
  for (let i = 0; i < b.length; i++) c = CRC_T[(c ^ b[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

export const isFactory = (e) => !!((e.flags || 0) & E_FACTORY);

// a bank's header -> its entries (null: not a bank); an old bank's count up to HDR_CAP
export function parseHeader(hdr) {
  const v = new DataView(hdr.buffer, hdr.byteOffset, hdr.byteLength);
  const ver = hdr.length >= ENT0 ? v.getUint16(4, true) : 0;
  if (hdr.length < ENT0 || v.getUint32(0, true) !== BANK_MAGIC || (ver !== 2 && ver !== 3)) return null;
  const count = hdr[6], out = [];
  if (count > HDR_CAP || hdr.length < ENT0 + count * ENT) return null;
  for (let k = 0; k < count; k++) {
    const o = ENT0 + k * ENT;
    let name = "";
    for (let i = 0; i < NAME_LEN && hdr[o + i]; i++) name += String.fromCharCode(hdr[o + i]);
    out.push({ name, n: v.getUint32(o + 20, true), flags: hdr[o + 33], rate: v.getUint16(o + 36, true) });
  }
  return { count, ver, dataLen: v.getUint32(8, true), crc: v.getUint32(12, true), entries: out };
}

// sampleio.factory_only: a bank image with its entries not the factory set's dropped from the header (the data and its
// CRC as they are), the count rewritten
export function factoryOnly(img) {
  const out = new Uint8Array(img.length);
  out.set(img.subarray(0, ENT0));
  out.set(img.subarray(BANK_HDR), BANK_HDR);
  let k = 0;
  for (let i = 0; i < img[6]; i++) {
    const o = ENT0 + i * ENT;
    if (img[o + 33] & E_FACTORY) out.set(img.subarray(o, o + ENT), ENT0 + ENT * k++);
  }
  out[6] = k;
  return out;
}

// loom_samples.factory_installed: the bank whose header starts with hdr (64 bytes at least) holds the factory set fimg
// and nothing else: the same count, data length and data CRC (a set of other bytes, an earlier one, or user entries
// beside it: not installed)
export function factoryInstalled(hdr, fimg) {
  if (!hdr || hdr.length < 16 || new DataView(hdr.buffer, hdr.byteOffset, 16).getUint32(0, true) !== BANK_MAGIC) return false;
  for (let i = 6; i < 16; i++) if (hdr[i] !== fimg[i]) return false;
  return true;
}

// loom_samples.pack7: groups of up to 7 bytes, each preceded by their top bits; and back
export function pack7(b) {
  const out = [];
  for (let i = 0; i < b.length; i += 7) {
    let m = 0;
    const g = b.subarray ? b.subarray(i, i + 7) : b.slice(i, i + 7);
    g.forEach((x, j) => { m |= ((x >> 7) & 1) << j; });
    out.push(m);
    for (const x of g) out.push(x & 0x7F);
  }
  return out;
}
export function unpack7(a) {
  const out = [];
  for (let i = 0; i < a.length;) {
    const m = a[i++];
    for (let j = 0; j < 7 && i < a.length; j++) out.push(a[i++] | ((m >> j) & 1) << 7);
  }
  return new Uint8Array(out);
}

// loom_samples.frames: the upload's frames, [command, args, timeout ms, what]
export function* frames(image) {
  yield [11, [0], 10000, "begin"];
  for (let off = BANK_HDR; off < image.length; off += 256)
    yield [12, [0, off & 0x7F, (off >> 7) & 0x7F, (off >> 14) & 0x7F, ...pack7(image.subarray(off, off + 256))], 5000, off];
  for (let part = 0; part < NPART; part++)
    yield [16, [0, part, ...pack7(image.subarray(0, BANK_HDR).subarray(part * PART, (part + 1) * PART))], 3000, `header part ${part}`];
  yield [13, [0], 20000, "end"];
}

// ---- the FM-1 over USB-MIDI (app/samples.c: F0 7D 46 4C cmd ... F7): shared by the samples page and the installer
export const HDR = [0x7D, 0x46, 0x4C];
export const RC = { 1: "a size or offset", 2: "erasing", 3: "writing", 4: "the bank not begun", 5: "the header",
  6: "the data's check", 7: "no samples", 8: "a reserved mark" };
export class Link {
  constructor(input, output) {
    this.input = input; this.output = output; this.wait = null;
    input.onmidimessage = (ev) => {
      const d = ev.data;
      if (d[0] !== 0xF0 || d[1] !== HDR[0] || d[2] !== HDR[1] || d[3] !== HDR[2] || !this.wait || d[4] !== this.wait.cmd) return;
      const w = this.wait;
      this.wait = null;
      clearTimeout(w.timer);
      w.resolve([...d.slice(5, d.length - 1)]);
    };
  }
  req(cmd, args, ms = 3000) {
    return new Promise((resolve, reject) => {
      this.wait = { cmd, resolve, timer: setTimeout(() => { this.wait = null; reject(new Error("The FM-1 stopped answering.")); }, ms) };
      this.output.send([0xF0, ...HDR, cmd, ...args, 0xF7]);
    });
  }
  async retry(cmd, args, ms, tries = 3) {
    for (let k = 1; ; k++) { try { return await this.req(cmd, args, ms); } catch (e) { if (k >= tries) throw e; } }
  }
  close() { this.input.onmidimessage = null; }
}
// the FM-1 running LOOM-8 among midi's ports (it answers SB_SINFO); null: none
export async function findLink(midi, wait = 1000) {
  // the names the backup page and the installer take (Windows may call the port "USB-MIDI", or keep an earlier name,
  // and names the two ends apart: "LOOM-8 FM-1" in, "MIDIOUT2 (LOOM-8 FM-1)" out); never probe other gear
  const outs = [...midi.outputs.values()].filter((o) => o.state !== "disconnected");
  const ins = [...midi.inputs.values()].filter((i) => i.state !== "disconnected" &&
    /loom|fm-?1|felucca|composite|sinco|usb-midi/i.test(i.name || ""))
    .sort((a, b) => /loom/i.test(b.name) - /loom/i.test(a.name));
  const base = (s) => (s || "").replace(/\s+\d+$/, "").replace(/^MIDI(?:IN|OUT)\d*\s*\((.*)\)$/i, "$1");
  for (const input of ins) {
    const same = outs.filter((o) => base(o.name) === base(input.name));
    const output = outs.find((o) => o.name === input.name) || (same.length === 1 ? same[0] : null) ||
      (outs.length === 1 ? outs[0] : null);
    if (!output) continue;
    try { await input.open(); await output.open(); } catch (_) { continue; }   // another app holds it: the next
    const l = new Link(input, output);
    try { await l.retry(25, [], wait); return l; } catch (_) { l.close(); }
  }
  return null;
}
// SMP_READ, 224 bytes a request
export async function readBytes(link, off, n, onPart) {
  const out = new Uint8Array(n);
  for (let at = 0; at < n;) {
    const want = Math.min(READ_MAX, n - at), adr = off + at;
    const r = await link.retry(17, [0, adr & 0x7F, (adr >> 7) & 0x7F, (adr >> 14) & 0x7F, want & 0x7F, want >> 7], 3000);
    if (r[4]) throw new Error(r[4] === 4 ? "The FM-1 is in the middle of writing its samples." : "The FM-1 couldn't read its samples.");
    const b = unpack7(r.slice(5));
    if (b.length < want) throw new Error("short read");
    out.set(b.subarray(0, want), at);
    at += want;
    if (onPart) onPart(at / n);
  }
  return out;
}
// the bank's header as the FM-1 holds it (its first 64 bytes and every entry: an old bank's user entries too), or null
// when it holds no bank; throws on an old LOOM-8
export async function readHeader(link) {
  const info = await link.req(15, [0]);
  if (info[0] !== 2) throw new Error("This LOOM-8 is too old for this page. Update it from the install page, then connect again.");
  let hdr;
  try { hdr = await readBytes(link, 0, ENT0); } catch (e) {
    if (/stopped answering/.test(e.message))
      throw new Error("This LOOM-8 can't send its samples back to the page. Update it from the install page (0.5-beta or later), then connect again.");
    throw e;
  }
  if (new DataView(hdr.buffer).getUint32(0, true) !== BANK_MAGIC || hdr[6] > HDR_CAP) return null;
  const all = new Uint8Array(ENT0 + hdr[6] * ENT);
  all.set(hdr);
  if (hdr[6]) all.set(await readBytes(link, ENT0, hdr[6] * ENT), ENT0);
  return parseHeader(all) ? all : null;
}
// the bank sent (a factory set's image: factory.bin, or a backup's factoryOnly); onPart(done fraction)
export async function sendBank(link, img, onPart) {
  const total = img.length - BANK_HDR;
  for (const [cmd, args, ms, what] of frames(img)) {
    let r;
    for (let k = 1; ; k++) {                         // a write again when its answer is lost (the same bytes)
      try { r = await link.req(cmd, args, ms); break; } catch (e) { if (cmd !== 12 || k >= 4) throw e; }
    }
    const rc = r.length ? r[r.length - 1] : 99;
    if (rc) throw new Error(`The FM-1 didn't take the samples (${RC[rc] || rc}${cmd === 12 ? ` at ${what}` : ""}).`);
    if (cmd === 12 && onPart) onPart((Math.min(what + 256, img.length) - BANK_HDR) / total);
  }
}
