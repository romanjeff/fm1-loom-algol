// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Jeff Roman
//
// The 32 bytes that head the program in a package (the "app_area_head" at flash 0x4000): they say how long it is, and an
// update loader that checks them refuses a package too long for its slot.

import { ufwEntries } from "./lib/fm1pkg.js";
import { cipher, crc16 } from "./backupfile.js";

export const APP_LO = 0x4000, SLOT = 0x90000;          // our slot: [0x4000, 0x94000)

// -> { at: its place in the image, head: deciphered, length: the program's }; throws when it isn't one
export function appHead(image) {
  const flash = ufwEntries(image)[0];
  if (!flash) throw new Error("no program in it");
  const at = flash.off + APP_LO, head = cipher(image.slice(at, at + 32)), v = new DataView(head.buffer);
  if (head.length !== 32 || String.fromCharCode(...head.subarray(16, 29)) !== "app_area_head" || crc16(head.subarray(2)) !== v.getUint16(0, true))
    throw new Error("its program's head is damaged");
  return { at, head, length: v.getUint32(8, true) };
}

// the image with that length set to 4 KiB more than our slot holds, everything else as it was -> { image, at }. Not
// installable on purpose: should a loader read all of it, the package's own checksum no longer fits either
export function oversized(image) {
  const { at, head } = appHead(image), out = image.slice(), v = new DataView(head.buffer);
  v.setUint32(8, SLOT + 0x1000, true);
  v.setUint16(0, crc16(head.subarray(2)), true);
  out.set(cipher(head), at);
  if (appHead(out).length !== SLOT + 0x1000) throw new Error("the test package came out wrong");
  return { image: out, at };
}
