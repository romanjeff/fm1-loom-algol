// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// A simulated FM-1 on a pretend WebMIDI, a virtual clock (an update's waits take no real time), and made-up files: no
// firmware, no bank and no backup of a real unit is in here.
import { pack7, unpack7, crc32, ufwCrc16 } from "../js/lib/fm1ota.js";
import * as bank from "../js/lib/loom_samples.js";
import { cipher, crc16, FLASH_SIZE, SETTINGS, VOICES } from "../js/backupfile.js";

// ---- the clock: timers run in order as soon as nothing else is left to do
export function virtualClock() {
  const q = []; let now = 1e12, n = 0, on = false;
  const tick = () => {
    if (!q.length) { on = false; return; }
    q.sort((a, b) => a.at - b.at || a.id - b.id);
    const t = q.shift();
    now = Math.max(now, t.at);
    t.f();
    setImmediate(tick);
  };
  globalThis.setTimeout = (f, ms = 0) => { const id = ++n; q.push({ id, at: now + Math.max(0, ms || 0), f }); if (!on) { on = true; setImmediate(tick); } return id; };
  globalThis.clearTimeout = (id) => { const i = q.findIndex((t) => t.id === id); if (i >= 0) q.splice(i, 1); };
  Date.now = () => now;
}

const le32 = (v) => [v & 255, (v >>> 8) & 255, (v >>> 16) & 255, (v >>> 24) & 255];
const u32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
const ascii = (s) => [...s].map((c) => c.charCodeAt(0));
const ufw = (d) => { const o = d.slice(); for (let i = 0, k = 0xFFFF; i < o.length; i++) { o[i] ^= k & 255; k = ((k << 1) ^ (k & 0x8000 ? 0x1021 : 0)) & 0xFFFF; } return o; };
const noise = (n, seed) => Uint8Array.from({ length: n }, (_, i) => (i * 31 + (i >> 8) * 7 + seed * 13) & 255);

// ---- files. sectors: the program's length in 4 KiB sectors (short: the test is about the order of things)
export const FLASH_OFF = 0x400;
// program: the length its head claims (a real one's: 0x8F25B), whatever sectors says
export function makePackage(identity, sectors = 6, program = 0x8F25B) {
  const flash = noise(0x4000 + sectors * 4096, identity.charCodeAt(identity.length - 1) + identity.charCodeAt(6));
  flash.set(cipher(dirEntry("app_area_head", 0x2000120, program, 0)), 0x4000);
  const loader = Uint8Array.from([...noise(600, 3), ...ascii("FELUCCA-LOADER-1"), ...noise(400, 5)]);
  const img = new Uint8Array(FLASH_OFF + flash.length + loader.length), ents = [[0, flash, FLASH_OFF], [100, loader, FLASH_OFF + flash.length]];
  const list = ents.flatMap(([type, d, off]) => {
    img.set(d, off);
    const e = new Uint8Array(0x50), v = new DataView(e.buffer);
    v.setUint16(0, type, true); v.setUint16(4, ufwCrc16(d), true); v.setUint32(8, off, true); v.setUint32(12, d.length, true);
    return [...ufw(e)];
  });
  img.set(list, 0x40);
  const h = new Uint8Array(0x40), v = new DataView(h.buffer);
  v.setUint16(8, ents.length, true); v.setUint16(2, ufwCrc16(Uint8Array.from(list)), true); v.setUint16(0, ufwCrc16(h.subarray(2)), true);
  img.set(ufw(h), 0);
  const out = new Uint8Array(img.length + 20);                     // the identity: a marker byte after each of 20 blocks
  for (let i = 0; i < 20; i++) {
    out.set(img.subarray(i * 47, i * 47 + 47), i * 48);
    out[i * 48 + 47] = i < identity.length ? (identity.charCodeAt(i) + i + 1) & 255 : 0x7D;
  }
  out.set(img.subarray(940), 960);
  return out;
}
export function makeResources(seed = 1) {
  const p = noise(2000, seed), f = new Uint8Array(32 + p.length), v = new DataView(f.buffer);
  v.setUint32(0, 0x31534552, true); v.setUint32(4, p.length, true); v.setUint32(8, crc32(p), true); v.setUint32(28, crc32(f.subarray(0, 28)), true);
  f.set(p, 32);
  return f;
}
export function makeBank(names) {
  const data = noise(1500, names.length + names[names.length - 1].charCodeAt(0)), f = new Uint8Array(bank.BANK_HDR + data.length), v = new DataView(f.buffer);
  v.setUint32(0, bank.BANK_MAGIC, true); v.setUint16(4, 3, true); f[6] = names.length;
  v.setUint32(8, data.length, true); v.setUint32(12, bank.crc32(data), true);
  names.forEach((n, k) => { f.set(ascii(n), 64 + k * 40); f[64 + k * 40 + 33] = bank.E_FACTORY; });
  f.set(data, bank.BANK_HDR);
  return f;
}
function dirEntry(name, off, len, crc) {
  const e = new Uint8Array(32), v = new DataView(e.buffer);
  v.setUint16(2, crc, true); v.setUint32(4, off, true); v.setUint32(8, len, true); e.set(ascii(name), 16);
  v.setUint16(0, crc16(e.subarray(2)), true);
  return e;
}
// a whole-flash backup with a made-up firmware in it that names itself text. more: another name in it; long: its program runs past
// 0x93000, as our 1.0's does
export function makeBackup(text = "FM-1_015", more = "", long = false) {
  const d = new Uint8Array(FLASH_SIZE).fill(0xFF), app = new Uint8Array(SETTINGS - 0x4000).fill(0xFF), body = noise(9000, 2);
  body.set(ascii(text), 5000); body.set(ascii(more), 6000);
  app.set(body, 0x120);
  app.set(dirEntry("app_area_head", 0x2000120, 9000, 0)); app.set(dirEntry("app.bin", 0x120, long ? 0x8F13B : body.length, crc16(body)), 32);
  d.set(cipher(app), 0x4000);
  d.set([0x55, 0xAA, 0xAA, 0x55], SETTINGS); d.set(noise(4096, 9), VOICES);
  return d;
}

// ---- the unit
// the update loaders an FM-1 may be waiting in; all say "ota-FM-1_900". slot: where the loader stops writing; checks: it refuses
// a program longer than its slot (ldr_core.c ldr_head, -14) and an installed app that reaches past the slot into what it
// protects (ldr_slot_switch, -15). felucca: felucca-bsp's as read on 2026-12-15; bigger: one that checks, with a bigger slot
export const LOADERS = { ours: { slot: 0x94000, checks: true }, felucca: { slot: 0x93000, checks: false }, feluccaBig: { slot: 0x94000, checks: false },
                         smaller: { slot: 0x93000, checks: true }, bigger: { slot: 0xCE000, checks: true } };
const HS = [0xF0, 0, 0x32, 0x45, 0, 0, 0, 0x40, 0x7F, 0xF7].join(), FULL = [0xF0, 0, 0x32, 0x45, 8, 0, 0, 0x40, 0, 0x7E, 1, 0xF7].join();
const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7].join();
export class FakeMidi { constructor() { this.inputs = new Map(); this.outputs = new Map(); } }
let serial = 0;
export class Unit {
  // wants: { identity: {res, bank} } what each firmware this unit may run expects of its resources (as the real ones: their own only)
  constructor(midi, identity, { port = "FM-1", wants = {}, fast = true, playing = false, kind = "ours" } = {}) {
    Object.assign(this, { midi, identity, port, wants, fast, playing, kind, erased: 0, refused: null, loader: false, staged: false, sectors: new Map(), res: null, bankImg: null,
                          sent: [], cutAt: null, counts: {}, newIdentity: null });
    this.plug();
  }
  // messages that were not just "who are you?"
  get updates() { return this.sent.filter((d) => ![HS, FULL].includes(d.join()) && !(d[1] === 0x7D && d[2] === 0x53)); }
  plug() {
    const id = ++serial, u = this, name = this.loader ? "Felucca Update" : this.port;
    this.input = { id: `i${id}`, name, state: "connected", open: async () => {}, onmidimessage: null, addEventListener() {}, removeEventListener() {} };
    const me = this.input;
    this.output = { id: `o${id}`, name, state: "connected", open: async () => {}, send(d) { if (me.state !== "connected") throw new Error("gone"); u.sent.push([...d]); u.rx([...d]); } };
    this.midi.inputs.set(this.input.id, this.input); this.midi.outputs.set(this.output.id, this.output);
    this.wait = null; this.job = null;
  }
  unplug() {
    this.input.state = this.output.state = "disconnected";
    this.midi.inputs.delete(this.input.id); this.midi.outputs.delete(this.output.id);
  }
  // counts how far each stage got; at cutAt = [stage, n] the cable is pulled
  passes(stage) {
    const n = this.counts[stage] = (this.counts[stage] || 0) + 1;
    if (this.cutAt && this.cutAt[0] === stage && this.cutAt[1] === n) { this.cutAt = null; this.unplug(); return false; }
    return true;
  }
  restart(then) { this.unplug(); setTimeout(() => { then(); this.plug(); }, 1500); }
  tx(d) { const i = this.input; setTimeout(() => { if (i.state === "connected" && i.onmidimessage) i.onmidimessage({ data: Uint8Array.from(d) }); }, 1); }
  frame(cmd, body) { const s = body.reduce((a, b) => a + b, 0); this.tx([0xF0, ...pack7([0, 0x59, cmd, body.length & 255, body.length >> 8, 0, ...body, ~s & 255]), 0xF7]); }
  // a read: asked again after 5 s and 10 s without an answer, given up after 15 (ota.c ota_read)
  ask(addr, len, then) {
    const w = this.wait = { addr, then }, say = (n) => { if (this.wait !== w) return; if (n === 3) { this.wait = null; return; } this.frame(0x30, [0, ...le32(addr), len & 255, len >> 8, 0]); setTimeout(() => say(n + 1), 5000); };
    say(0);
  }
  name(text) { this.tx([0xF0, ...pack7([0, 0x59, 0x11, 0, 0, 0, ...ascii(text), ...new Array(28 - text.length).fill(0)]), 0xF7]); }
  rx(d) {
    const s = d.join();
    const id = this.loader ? "ota-FM-1_900" : this.identity, ours = /^FM-1_8[346]/.test(id);
    if (s === HS) return this.name(ours ? id.slice(0, 8) : id);
    if (s === FULL) return ours ? this.name(id) : undefined;
    if (d[1] === 0x7D) return d[2] === 0x46 && !this.loader && ours ? this.samples(d[4], d.slice(5, -1)) : undefined;
    if (s === UPGRADE) return this.loader ? this.write() : this.check();
    const u = unpack7(d.slice(1, -1));
    if (u[2] === 0x31 && this.loader && this.fast) { this.hello = true; return this.frame(0x31, [1, 0, 16]); }
    if (u[2] === 0x44 && ours) return this.resources(u32(u, 6), u32(u, 10));
    if (u[2] === 0x30 && this.wait && u32(u, 7) === this.wait.addr) { const w = this.wait; this.wait = null; w.then(u.slice(14, -1)); }
  }
  // the running firmware: the package's head and its loader, then a restart into the loader
  check() {
    const parts = [[0, 512], [512, 512], [64, 80]];
    const next = () => {
      if (!this.passes("check")) return;
      const p = parts.shift();
      if (p) this.ask(p[0], p[1], next);
      else this.ask(0xE0000000, 8, () => this.restart(() => { this.loader = true; this.kind = "ours"; if (this.cutAt && this.cutAt[0] === "switch") { this.cutAt = null; setTimeout(() => this.unplug(), 0); } }));
    };
    next();
  }
  // the loader, in ldr_core.c's order: the package's head and its program's (no answer: refused), the whole package checked
  // (or its table), and only then the first erase; then the sectors that differ, and a restart into what was written
  write() {
    const { slot, checks } = LOADERS[this.kind], lo = FLASH_OFF + 0x4000, all = this.programSectors, fast = this.fast && this.hello;
    const n = all - Math.max(0, (0x94000 - slot) / 4096);       // (a smaller slot: the program's end is never written)
    this.hello = false; this.refused = null;
    const refuse = (why) => { this.refused = why; };
    const finish = () => this.ask(0xF0000000, 8, () => { this.restart(() => { this.loader = false; this.identity = this.newIdentity; }); this.passes("written"); });
    const fetch = (todo) => {
      if (!this.passes("write")) return;
      if (!todo.length) return finish();
      const k = todo[0], got = [], size = fast ? 4096 : 512;
      this.erased++;
      const piece = () => got.length < 4096 ? this.ask(lo + k * 4096 + got.length, size, (b) => { got.push(...b); piece(); }) : (this.sectors.set(k, crc32(Uint8Array.from(got))), fetch(todo.slice(1)));
      piece();
    };
    const start = (todo) => {
      if (this.identity === "FM-1_016" && checks) return refuse(-15);
      if (this.identity === "FM-1_016") this.erased++;            // (the slot switch clears the rest of the old program)
      fetch(todo);
    };
    const each = [...Array(n).keys()];
    const whole = (flash, want) => {
      if (fast) return this.ask(0xD0000000 + lo - 0x4000, (4 + all) * 6, (t) => {
        let c = 0;                                                // the CRC16s of the sectors, combined: the package's (ldr_table_ok)
        for (let k = 0; k < 4 + all; k++) c = (((c << 1) ^ (c & 0x8000 ? 0x1021 : 0)) & 0xFFFF) ^ (t[k * 6] | (t[k * 6 + 1] << 8));
        if (c !== want) return refuse(-12);
        start(each.filter((k) => this.sectors.get(k) !== u32(t, (k + 4) * 6 + 2)));
      });
      const got = [];
      const next = () => got.length < flash.len ? this.ask(flash.off + got.length, 512, (b) => { for (const x of b) got.push(x); next(); }) : crc16(got) === want ? start(each) : refuse(-7);
      next();
    };
    this.ask(0, 512, (a) => this.ask(512, 512, (b) => {
      const head = Uint8Array.from([...a, ...b]), e = ufw(head.slice(0x40, 0x90));   // (flash.bin is the first entry)
      this.ask(lo, 32, (h) => {
        const p = cipher(Uint8Array.from(h));
        if (crc16(p.subarray(2)) !== (p[0] | (p[1] << 8))) return refuse(-6);
        if (checks && u32(p, 8) > slot - 0x4000) return refuse(-14);
        whole({ off: u32(e, 8), len: u32(e, 12) }, e[4] | (e[5] << 8));
      });
    }));
  }
  resources(len, crc) {
    const want = this.wants[this.identity];
    if (this.playing) return this.ask(0xCF000000 | 10, 8, () => {});
    if (!want || crc !== want.res) return this.ask((0xCF000000 | 20) >>> 0, 8, () => {});
    if (this.res === crc) return this.ask(0xC0000000, 8, () => {});
    const got = [];
    const next = () => {
      if (!this.passes("resources")) return;
      if (got.length < len) this.ask(got.length, Math.min(512, len - got.length), (b) => { got.push(...b); next(); });
      else { this.res = crc32(Uint8Array.from(got)); this.ask(this.res === crc ? 0xC0000000 : (0xCF000000 | 22) >>> 0, 8, () => {}); }
    };
    next();
  }
  samples(cmd, a) {
    const say = (...b) => this.tx([0xF0, 0x7D, 0x46, 0x4C, cmd, ...b, 0xF7]), off = a[1] | (a[2] << 7) | (a[3] << 14);
    if (cmd === 25) return say();
    if (cmd === 15) return say(2, 0, 0, 0, 0, this.bankImg ? this.bankImg[6] : 0);
    if (cmd === 17) { const b = new Uint8Array(a[4] | (a[5] << 7)); if (this.bankImg) b.set(this.bankImg.subarray(off, off + b.length)); return say(0, a[1], a[2], a[3], 0, ...bank.pack7(b)); }
    if (cmd === 11) { this.bankImg = null; this.draft = { hdr: new Uint8Array(bank.BANK_HDR), data: [] }; return say(0); }
    if (cmd === 12) { if (!this.passes("bank")) return; const b = bank.unpack7(a.slice(4)); b.forEach((x, i) => { this.draft.data[off - bank.BANK_HDR + i] = x; }); return say(0, a[1], a[2], a[3], 0); }
    if (cmd === 16) { this.draft.hdr.set(bank.unpack7(a.slice(2)), a[1] * bank.PART); return say(0, a[1], 0); }
    if (cmd === 13) { this.bankImg = Uint8Array.from([...this.draft.hdr, ...this.draft.data]); return say(0); }
  }
}
