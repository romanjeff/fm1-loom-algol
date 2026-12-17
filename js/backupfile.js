// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// The check of an M-Flasher backup chosen by the user. Everything happens in the browser: the file is never sent anywhere.
//
// Why each test is here: our builds are 4 KiB longer than M-VAVE's app area, so the first install writes program code over
// the sector at 0x93000, where stock 015 keeps its factory settings. No download brings that sector back. A file that
// passes is one that can return an FM-1 to a working stock 015. It can't show WHICH FM-1 it came from: two units
// have been seen to give the same id.

export const FLASH_SIZE = 0x100000, APP_LO = 0x4000, SETTINGS = 0x93000, VOICES = 0xEA000;
const MARK = [0x55, 0xAA, 0xAA, 0x55];
const CHIP_KEY = 0x980F;                 // the FM-1's chip key (M-VAVE's packages are enciphered with it: one for all units)
// the builds of 015 seen so far, by app.bin's CRC-16: M-VAVE's published FM-1_015.fwsc, and the factory's own
const KNOWN_015 = new Set([0x5D48, 0xBD93]);

const step = (k) => ((k << 1) ^ (k & 0x8000 ? 0x1021 : 0)) & 0xFFFF;
// JieLi's flash cipher: every 32 bytes start again from the chip key and the place in the area (its own inverse)
export function cipher(bytes, key = CHIP_KEY) {
  const out = new Uint8Array(bytes.length);
  for (let i = 0, k = 0; i < bytes.length; i++) {
    if (i % 32 === 0) k = (key ^ (i >> 2)) & 0xFFFF;
    out[i] = bytes[i] ^ (k & 0xFF);
    k = step(k);
  }
  return out;
}
export function crc16(d) {
  let c = 0;
  for (const b of d) { c ^= b << 8; for (let k = 0; k < 8; k++) c = step(c); }
  return c;
}
const u16 = (b, o) => b[o] | (b[o + 1] << 8);
const u32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
const nameAt = (b, o) => { let s = ""; for (let i = 0; i < 16 && b[o + i]; i++) s += String.fromCharCode(b[o + i]); return s; };
const blank = (d) => d.every((b) => b === 0xFF);

// -> { ok: true, known } (known: one of the two 015 builds above) or { ok: false, why }, why one of:
//   size       not 1,048,576 bytes
//   notfm1     no FM-1 firmware where it should be (another synth, another kind of file)
//   damaged    an FM-1 firmware, but its own checksum fails
//   v016       stock 016 inside
//   other      some other firmware inside (one of our builds, say)
//   settings   no 55 AA AA 55 at 0x93000: the factory settings are gone already
//   voices     the stock sounds at 0xEA000 are blank
export function checkBackup(bytes) {
  const no = (why) => ({ ok: false, why });
  if (bytes.length !== FLASH_SIZE) return no("size");
  const app = cipher(bytes.subarray(APP_LO, SETTINGS));
  if (nameAt(app, 16) !== "app_area_head" || crc16(app.subarray(2, 32)) !== u16(app, 0)) return no("notfm1");
  let file = null;
  for (let o = 32; o < 32 * 9 && !file; o += 32) {
    if (nameAt(app, o + 16) === "app.bin" && crc16(app.subarray(o + 2, o + 32)) === u16(app, o))
      file = { crc: u16(app, o + 2), off: u32(app, o + 4), len: u32(app, o + 8) };
  }
  if (!file) return no("notfm1");
  // (016's app.bin runs past 0x93000: its text is looked for in what is here, its checksum can't be)
  const body = app.subarray(file.off, Math.min(file.off + file.len, app.length));
  const text = new TextDecoder("latin1").decode(body);
  // (the firmware's own names only: every felucca-bsp firmware, ours too, also holds "ota-FM-1_015", its loader's USB name)
  const names = [...text.matchAll(/(?<!ota-)FM-1_(\d{3,})/g)].map((m) => m[1]);
  if (names.includes("016")) return no("v016");
  if (!names.length || names.some((n) => n !== "015")) return no("other");
  if (file.off + file.len > app.length || crc16(body) !== file.crc) return no("damaged");
  if (!MARK.every((b, i) => bytes[SETTINGS + i] === b)) return no("settings");
  if (blank(bytes.subarray(VOICES, VOICES + 0x1000))) return no("voices");
  return { ok: true, known: KNOWN_015.has(file.crc) };
}
