// SPDX-License-Identifier: MPL-2.0
// The backup page's sample section (app/web/backup/extras.js on app/web/samples/loom_samples.js, assembled as
// tools/make_pages.py assembles it) against a simulated FM-1 speaking app/samples.c's commands (INFO 15, READ 17,
// BEGIN 11, WRITE 12, HDR 16, END 13), and against the command line (tools/loom_samples.py, fm1_backup.py):
//   1. a backup reads the bank back byte for byte (an old bank: its user samples too): the image loom_samples.py
//      checks; an empty bank: a header alone
//   2. a restore writes its LOOM-8 sounds back (Fiber Art Task 3b: an old backup's user samples left out, the data as
//      it was; the FM-1's END refuses a user entry); a backup with none leaves the bank as it is
//   3. answers lost on the way (a read, a write): asked again, the same result; a late answer is not taken
//   4. a damaged section: refused before anything is sent; an FM-1 that refuses (rc): said
//   5. the .loom8 file the page writes (fm1-base's join) is one fm1_backup.py splits and loom_samples.py restores from
//   node tests/host/backup_web.mjs [PYTHON]
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const PY = process.argv[2] || process.env.PYTHON || "python3";
const strip = (src) => src.replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
const code = strip(readFileSync("app/web/samples/loom_samples.js", "utf8")) + "\n" + readFileSync("app/web/backup/extras.js", "utf8");
const [EX] = new Function(code)();
const L = new Function(strip(readFileSync("app/web/samples/loom_samples.js", "utf8")) +
  "\nreturn { BANK_HDR, BANK_SIZE, BANK_MAGIC, REGIONS, pack7, unpack7, crc32, parseHeader, factoryOnly };")();

let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
const err = async (p) => { try { await p; return null; } catch (e) { return e; } };

// a simulated FM-1: the bank's 136 KB (virtual offsets), the commands as samples.c answers them
class FakeFM1 {
  constructor(img, { drop = [], late = [], rc = {} } = {}) {
    this.bank = new Uint8Array(L.BANK_SIZE).fill(0xFF);
    if (img) this.bank.set(img);
    this.q = []; this.n = 0; this.drop = drop; this.late = late; this.rc = rc; this.open = false; this.hdr = null;
    this.writes = 0; this.lost = false;
  }
  count() { const h = L.parseHeader(this.bank.subarray(0, L.BANK_HDR)); return h ? h.count : 0; }
  send(bytes) {
    const cmd = bytes[4], a = bytes.slice(5, -1), k = this.n++;
    const r = this.answer(cmd, a);
    if (!r) return true;
    const msg = [0xF0, 0x7D, 0x46, 0x4C, cmd, ...r, 0xF7];
    if (this.drop.includes(k)) return true;                     // the answer lost on the way
    if (this.late.includes(k)) { this.held = msg; return true; } // ... or late: it comes after the next request's
    this.q.push(msg);
    if (this.held && !this.late.includes(k)) { this.q.unshift(this.held); this.held = null; }
    return true;
  }
  answer(cmd, a) {
    const off = (i) => a[i] | a[i + 1] << 7 | a[i + 2] << 14;
    if (cmd === 15) return [2, 0, 0, 0, 0, this.count(), 0, 0];
    if (cmd === 17) {
      const o = off(1), n = a[4] | a[5] << 7;
      if (this.open) return [0, ...a.slice(1, 4), 4];
      return [0, ...a.slice(1, 4), 0, ...L.pack7(this.bank.subarray(o, o + n))];
    }
    if (cmd === 11) { this.open = true; this.hdr = new Uint8Array(L.BANK_HDR); this.bank.fill(0xFF, 0, 4096); return [0, this.rc[11] || 0]; }
    if (cmd === 12) {
      const o = off(1), d = L.unpack7(a.slice(4));
      if (!this.open) return [0, ...a.slice(1, 4), 4];
      this.bank.set(d.subarray(0, 256), o); this.writes++;
      return [0, ...a.slice(1, 4), this.rc[12] || 0];
    }
    if (cmd === 16) { this.hdr.set(L.unpack7(a.slice(2)).subarray(0, 320), a[1] * 320); return [0, a[1], 0]; }
    if (cmd === 13) {
      const h = L.parseHeader(this.hdr);
      this.open = false;
      if (!h || h.entries.some((e) => !(e.flags & 1))) return [0, 5];   // (samples.c sb_end: a user entry refused)
      const ok = L.crc32(this.bank.subarray(L.BANK_HDR, L.BANK_HDR + h.dataLen)) === h.crc;
      if (ok) this.bank.set(this.hdr.subarray(0, 1344));
      return [0, ok ? 0 : 6];
    }
    return null;
  }
  async read(ms) {
    if (!this.q.length) await new Promise((r) => setTimeout(r, Math.min(ms, 20)));
    return this.q.shift() || null;
  }
  drain() { this.q.length = 0; }
}

const dir = mkdtempSync(join(tmpdir(), "loom-backup-"));
const py = (code) => execFileSync(PY, ["-c", `import sys; sys.path.insert(0, "tools"); sys.path.insert(0, "base/tools"); sys.path.insert(0, "tests/host")\n${code}`],
  { encoding: "utf8", stdio: ["ignore", "pipe", "pipe"] });
// an old bank (as LOOM-8 before Fiber Art Task 3b left it): two user samples, then the factory set
py(`import make_banks, gen_samples, sampleio as sio
open("${dir}/legacy.bin", "wb").write(sio.user_bank(make_banks.two_users() + gen_samples.factory_set()))`);
const img = Uint8Array.from(readFileSync(join(dir, "legacy.bin")));
const NF = img[6] - 2;                               // (the factory set's entries)

console.log("backup page: the samples section");
{
  const dev = new FakeFM1(img);
  const got = await EX.backup(dev);
  check("1. a backup: the bank's image byte for byte (its user samples too)", same(got, img));
  check(`   ... its summary: ${NF} of LOOM-8's sounds, 2 old user samples left out (${EX.check(got)})`,
        EX.check(got) === `LOOM-8's sounds: ${NF} samples (2 old user samples, no longer played, left out)`);
  writeFileSync(join(dir, "sec.bin"), got);
  check("   ... the image loom_samples.py checks", py(`import loom_samples as L\nprint(L.checked(open("${dir}/sec.bin","rb").read(),"x")[6])`).trim() === String(NF + 2));
  const empty = await EX.backup(new FakeFM1(null));
  check("   an empty bank: a header alone, 0 samples", empty.length === L.BANK_HDR &&
        EX.check(empty) === "no LOOM-8 sounds (the bank is left as it is)");

  const back = new FakeFM1(null);
  await EX.restore(back, got);
  const only = L.factoryOnly(got), bh = L.parseHeader(back.bank.subarray(0, L.BANK_HDR));
  check("2. a restore: the backup's LOOM-8 sounds alone, the data as it was",
        same(back.bank.subarray(0, got.length).subarray(L.BANK_HDR), got.subarray(L.BANK_HDR)) && back.count() === NF &&
        bh.entries.every((e) => e.flags & 1) && same(back.bank.subarray(0, 64 + NF * 40), only.subarray(0, 64 + NF * 40)));
  const full = new FakeFM1(img);
  await EX.restore(full, empty);
  check("   a backup with no LOOM-8 sounds: the bank left as it is, nothing sent", full.count() === NF + 2 && full.n === 0);

  const lossy = new FakeFM1(img, { drop: [3, 40] });
  const got2 = await EX.backup(lossy);
  check("3. a read's answer lost: asked again, the same bytes", same(got2, got));
  const lossyW = new FakeFM1(null, { drop: [5], late: [9] });
  await EX.restore(lossyW, got);
  check("   a write's answer lost, another's late: the same bank", lossyW.count() === NF &&
        same(lossyW.bank.subarray(L.BANK_HDR, got.length), got.subarray(L.BANK_HDR)));

  const dmg = Uint8Array.from(got); dmg[L.BANK_HDR + 100] ^= 1;
  const dev4 = new FakeFM1(img);
  let e = await err(EX.restore(dev4, dmg));
  check("4. a damaged section: refused, nothing sent", e && /damaged/.test(e.message) && dev4.n === 0);
  e = null; try { EX.check(dmg); } catch (x) { e = x; }
  check("   ... and said when the file is chosen", e && /damaged/.test(e.message));
  const refusing = new FakeFM1(null, { rc: { 12: 3 } });
  e = await err(EX.restore(refusing, got));
  check("   the FM-1 refuses a write: said", e && /write/.test(e.message));
  // a backup made for the 216 KB bank (before the 0.12 merge): taken when its data lies where both layouts agree (the
  // size field rewritten, nothing else); a longer one refused before anything is sent
  const old = Uint8Array.from(got);
  new DataView(old.buffer).setUint32(16, 0x36000, true);
  const devOld = new FakeFM1(img);
  await EX.restore(devOld, old);
  check("   an old (216 KB) backup: restored, its header made for this bank",
        new DataView(devOld.bank.buffer).getUint32(16, true) === L.BANK_SIZE &&
        same(devOld.bank.subarray(L.BANK_HDR, got.length), got.subarray(L.BANK_HDR)));
  const longLen = L.REGIONS[0][1] + L.REGIONS[1][1];   // (past where both layouts agree)
  const big = new Uint8Array(L.BANK_HDR + longLen);
  big.set(got.subarray(0, L.BANK_HDR));
  for (let i = L.BANK_HDR; i < big.length; i++) big[i] = (i * 7) & 255;
  const bv = new DataView(big.buffer);
  bv.setUint32(8, longLen, true);
  bv.setUint32(12, L.crc32(big.subarray(L.BANK_HDR)), true);
  bv.setUint32(16, 0x36000, true);
  const devBig = new FakeFM1(img);
  e = await err(EX.restore(devBig, big));
  check("   an old backup too long for this bank: refused, nothing sent", e && /216 KB/.test(e.message) && devBig.n === 0);
  // the same for a backup made for the 140 KB bank (0.12 to the Nebula round: its window 1 ran to 0xE9FFF, into V15's
  // per-unit Bluetooth data): the first 124 KB are where both layouts agree
  const old140 = Uint8Array.from(got);
  new DataView(old140.buffer).setUint32(16, 0x23000, true);
  const dev140 = new FakeFM1(img);
  await EX.restore(dev140, old140);
  check("   a 140 KB backup: restored, its header made for this bank",
        new DataView(dev140.bank.buffer).getUint32(16, true) === L.BANK_SIZE &&
        same(dev140.bank.subarray(L.BANK_HDR, got.length), got.subarray(L.BANK_HDR)));
  bv.setUint32(16, 0x23000, true);
  const dev140big = new FakeFM1(img);
  e = await err(EX.restore(dev140big, big));
  check("   a 140 KB backup past 124 KB: refused, nothing sent, the 140 KB bank named",
        e && /140 KB bank/.test(e.message) && /134 KB/.test(e.message) && dev140big.n === 0);

  // 5. the page's file (fm1-base's join: the backup, then "LSMP", length, the bank, its CRC-32)
  const page = readFileSync("base/web/backup/index.html", "utf8");
  const m = /\/\/ --- backup protocol: begin[^\n]*\n([\s\S]*?)\/\/ --- backup protocol: end/.exec(page);
  const PORTS_JS = readFileSync("base/web/fm1ports.js", "utf8").replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
  const proto = m[1].replace(/\{\{[A-Z_]+\}\}/g, (k) => ({ "{{NAME}}": "LOOM-8", "{{ID}}": "FM-1_10", "{{MAGIC}}": "LM8B",
    "{{BACKUP_VERSION}}": "1", "{{EXT}}": "loom8", "{{PORTS_JS}}": PORTS_JS })[k] || k);   // (fm1-base make_site's fill)
  const PB = new Function(`"use strict";\n${proto}\nreturn PB;`)();
  py(`import fm1_backup as B\nopen("${dir}/proj.bin","wb").write(B.build([(1, b"p" * 300), (2, b"")], magic=b"LM8B", version=1))`);
  const proj = Uint8Array.from(readFileSync(join(dir, "proj.bin")));
  const file = PB.join(proj, [{ tag: "LSMP", data: got }]);
  writeFileSync(join(dir, "both.loom8"), file);
  const sp = PB.split(file);
  check("5. the page's .loom8: its own split gives the backup and the samples", same(sp.image, proj) && same(sp.sections[0].data, got));
  const out = py(`import fm1_backup as B, loom_samples as L\nd=open("${dir}/both.loom8","rb").read()\nimg, s = B.split(d)\n` +
                 `print(img == open("${dir}/proj.bin","rb").read(), s[0][0], L.restore_image(d, "f")[6])`).trim();
  check(`   fm1_backup.py splits it, loom_samples.py restores its LOOM-8 sounds from it (${out})`, out === `True LSMP ${NF}`);
}
console.log(bad ? `backup web test FAILED (${bad})` : "backup web test passed");
process.exit(bad ? 1 : 0);
