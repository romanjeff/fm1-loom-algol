// SPDX-License-Identifier: MPL-2.0
// The installer's steps for LOOM-8 (app/web/install_app.js on app/web/samples/loom_samples.js, assembled as
// tools/make_pages.py assembles them for fm1-base's web/installer.html APP) against a simulated FM-1 on a Web MIDI
// shaped port, speaking app/samples.c's commands (PING 25, SINFO 15, READ 17, BEGIN 11, WRITE 12, HDR 16, END 13; its
// END refusing a header with an entry not the factory set's, rc 5, as sb_end does since Fiber Art Task 3b):
//   1. an empty (erased) bank: LOOM-8's sounds written, factory.bin as it is; nothing asked
//   2. an old bank: user samples and the factory set (as LOOM-8 before Task 3b left it): replaced by factory.bin (the
//      user samples, which the FM-1 no longer plays, gone); nothing asked
//   3. the set already there: nothing sent
//   4. the same names with other bytes (placeholder cores; Task 4's real ones: I2): written again
//   5. factory.bin not fetched: before says so, nothing sent
//   node tests/host/install_web.mjs [PYTHON]
import { execFileSync } from "node:child_process";
import { readFileSync } from "node:fs";

const PY = process.argv[2] || process.env.PYTHON || "python3";
const strip = (src) => src.replace(/^export\s+/gm, "").replace(/^import .*?;\n/gm, "");
const LIB = strip(readFileSync("app/web/samples/loom_samples.js", "utf8"));
const APP = new Function(LIB + "\n" + readFileSync("app/web/install_app.js", "utf8") + "\nreturn { before, after };")();
const L = new Function(LIB + "\nreturn { BANK_HDR, BANK_SIZE, HDR_USED, NENT, ENT0, ENT, E_FACTORY, pack7, unpack7, " +
  "crc32, parseHeader, isFactory };")();
const py = (code) => new Uint8Array(execFileSync(PY, ["-c", `import sys; sys.path.insert(0, "tools"); sys.path.insert(0, "tests/host")
${code}`], { maxBuffer: 1 << 24 }));

// the factory set as the site publishes it (samples/factory.bin): fetch() answers it
const FACTORY = py(`import loom_samples as ls; sys.stdout.buffer.write(ls.factory_image())`);
const LEGACY = py(`import make_banks, gen_samples, sampleio as sio
sys.stdout.buffer.write(sio.user_bank(make_banks.two_users() + gen_samples.bank_set()))`);
const OTHER = py(`import gen_samples, sampleio as sio
fs = gen_samples.bank_set()
sys.stdout.buffer.write(sio.user_bank([(t[0], [((i * 37 + k) % 200 - 100) * 90 for i in range(900 + 10 * k)], t[2], t[3],
                                        t[4], t[5], t[6]) for k, t in enumerate(fs)]))`);
let fetchOk = true;
globalThis.fetch = async (url) => ({ ok: fetchOk && /factory\.bin$/.test(url), status: fetchOk ? 200 : 404,
  arrayBuffer: async () => FACTORY.buffer.slice(0) });

let bad = 0;
const check = (what, ok) => { console.log(`  ${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) bad++; };
const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
// the same bank: its used header (the entries; the rest of the 2048 bytes is not read) and its data
const sameBank = (a, b) => a.length === b.length && same(a.subarray(0, L.ENT0 + b[6] * L.ENT), b.subarray(0, L.ENT0 + b[6] * L.ENT)) &&
  same(a.subarray(L.BANK_HDR), b.subarray(L.BANK_HDR));

// a simulated FM-1 behind a Web MIDI port pair: the bank (virtual offsets), samples.c's answers
class Fake {
  constructor(img) {
    this.bank = new Uint8Array(L.BANK_SIZE).fill(0xFF);
    if (img) this.bank.set(img);
    this.sent = 0; this.hdr = null; this.refused = 0;
    const self = this;
    this.input = { name: "LOOM-8 FM-1", state: "connected", open: async () => {}, onmidimessage: null };
    this.output = { name: "LOOM-8 FM-1", open: async () => {}, send(d) { self.recv(d); } };
    this.midi = { inputs: new Map([["i", this.input]]), outputs: new Map([["o", this.output]]) };
  }
  factoryCount() {                               // (SINFO: the factory entries the FM-1 keeps)
    const h = L.parseHeader(this.bank.subarray(0, L.BANK_HDR));
    return h ? h.entries.filter(L.isFactory).length : 0;
  }
  image() { const h = L.parseHeader(this.bank.subarray(0, L.BANK_HDR)); return this.bank.slice(0, L.BANK_HDR + h.dataLen); }
  recv(d) {
    const cmd = d[4], a = d.slice(5, -1), r = this.answer(cmd, a);
    if (r && this.input.onmidimessage)
      setTimeout(() => this.input.onmidimessage({ data: Uint8Array.from([0xF0, 0x7D, 0x46, 0x4C, cmd, ...r, 0xF7]) }), 0);
  }
  answer(cmd, a) {
    const off = (i) => a[i] | a[i + 1] << 7 | a[i + 2] << 14;
    if (cmd === 25) return [0];
    if (cmd === 15) return [2, 0, 0, 0, 0, this.factoryCount(), 0, 0];
    if (cmd === 17) { const o = off(1), n = a[4] | a[5] << 7; return [0, ...a.slice(1, 4), 0, ...L.pack7(this.bank.subarray(o, o + n))]; }
    if (cmd === 11) { this.sent++; this.hdr = new Uint8Array(L.BANK_HDR); this.bank.fill(0xFF, 0, 4096); return [0, 0]; }
    if (cmd === 12) { const o = off(1); this.bank.set(L.unpack7(a.slice(4)).subarray(0, 256), o); return [0, ...a.slice(1, 4), 0]; }
    if (cmd === 16) { this.hdr.set(L.unpack7(a.slice(2)).subarray(0, 320), a[1] * 320); return [0, a[1], 0]; }
    if (cmd === 13) {
      const h = L.parseHeader(this.hdr);
      if (!h || !h.count || h.count > L.NENT || !h.entries.every(L.isFactory)) { this.refused++; return [0, 5]; }
      const ok = L.crc32(this.bank.subarray(L.BANK_HDR, L.BANK_HDR + h.dataLen)) === h.crc;
      if (ok) this.bank.set(this.hdr.subarray(0, L.HDR_USED));
      return [0, ok ? 0 : 6];
    }
    return null;
  }
}
const ui = () => {
  const u = { asked: [], said: [], log: (t) => u.said.push(t), say: (t) => u.said.push(t), progress: () => {} };
  u.ask = async (title) => { u.asked.push(title); return "cancel"; };
  return u;
};
const run = async (dev) => {
  const u = ui();
  const st = await APP.before(dev.midi, u);
  if (st !== false) await APP.after(dev.midi, u, st);
  return { u, st };
};

console.log("installer: LOOM-8's sounds into the sample bank");
{
  const dev = new Fake(null);
  const { u } = await run(dev);
  check("1. an empty bank: factory.bin written as it is, nothing asked", dev.sent === 1 && sameBank(dev.image(), FACTORY) &&
    u.asked.length === 0 && u.said.at(-1) === "LOOM-8 is installed, with its sounds.");
}
{
  const dev = new Fake(LEGACY);
  const { u } = await run(dev);
  const h = L.parseHeader(dev.bank.subarray(0, L.BANK_HDR));
  check("2. an old bank (2 user samples + the set): replaced by factory.bin, no user entry left, nothing asked",
    LEGACY[6] === FACTORY[6] + 2 && dev.sent === 1 && dev.refused === 0 && sameBank(dev.image(), FACTORY) &&
    h.entries.every(L.isFactory) && u.asked.length === 0);
}
{
  const dev = new Fake(FACTORY);
  await run(dev);
  check("3. the set already there: nothing sent", dev.sent === 0);
}
{
  const dev = new Fake(OTHER);
  await run(dev);
  check("4. the same names, other bytes (placeholder cores): written again (by CRC)", OTHER[6] === FACTORY[6] &&
    dev.sent === 1 && sameBank(dev.image(), FACTORY));
}
{
  fetchOk = false;
  const dev = new Fake(null);
  const { u } = await run(dev);
  fetchOk = true;
  check("5. factory.bin not fetched: said, nothing sent", dev.sent === 0 && /Couldn't fetch/.test(u.said.join(" ")));
}
console.log(bad ? "INSTALL WEB FAILED" : "install web: the factory set written as the installer writes it");
process.exit(bad ? 1 : 0);
