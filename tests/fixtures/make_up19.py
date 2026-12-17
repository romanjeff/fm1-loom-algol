#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""store_up19.bin (tests/fixtures/make_up19.xy, saved by upstream 105c70e as format 20) made format 19: slot 1's
settings object (the store file: per object an int32 length, then the payload; object 2 is slot 1's settings, its
payload's bytes 4..7 the format, little-endian) 20 -> 19. Nothing else differs between the two formats' bytes.
    python3 tests/fixtures/make_up19.py [FILE]"""
import struct
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "tests/fixtures/store_up19.bin"
b = bytearray(open(path, "rb").read())
at = 0
for _ in range(2):                               # objects 0 (the panel) and 1 (the presets) before slot 1's settings
    n = struct.unpack_from("<i", b, at)[0]
    at += 4 + max(n, 0)
n = struct.unpack_from("<i", b, at)[0]
magic, fmt = struct.unpack_from("<II", b, at + 4)
if n < 8 or magic != 0x384D4F4C or fmt not in (19, 20):
    sys.exit(f"make_up19: object 2 is not a LOOM-8 project of format 19 or 20 (magic {magic:#x}, format {fmt})")
struct.pack_into("<I", b, at + 8, 19)
open(path, "wb").write(b)
print(f"make_up19: {path}: slot 1 format {fmt} -> 19")
