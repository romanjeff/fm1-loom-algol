#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's resource region (fm1-base's device/res.c; fm1.toml resources): what the firmware keeps out of its image,
written by the installer after an update and read in place. Its sections:
  N9S1  the 909 cymbals' samples (tools/gen_909res.py: dsp/d909.c reads them)
  LFT1  the large type faces (tools/gen_font.py LARGE, blob: app/gfx_loom.c loom_large_load): a build with large type
  LFS1  the B, M and L faces (tools/gen_font.py RES_FACES, res_blob: app/gfx_loom.c loom_fonts_sync): a build without
        it (tools/mods.py fonts_in_res: BeatNick, Deep Hauser; song machine Task 6b), out of its image
The payload (little-endian): u32 magic "LRS1", u16 count, u16 0; count entries of u32 tag, u32 offset (from the
payload's start), u32 length; the sections, each 4-aligned. Deterministic: the same bytes every run, for the same
modules (env LOOM_MODS, as the build's manifest sets it). A firmware knows its own payload's length and CRC-32
(fm1-base build.py: fm1_res.h), so a region written for another build or an older one reads as missing.

  gen_res.py OUT.bin
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_909res  # noqa: E402
import gen_font  # noqa: E402
import mods  # noqa: E402

MAGIC = 0x3153524C                                # "LRS1"
ROOM = 22 * 4096 - 32                             # app.h APP_RES_SECTORS 4 KB sectors, less device/res.c's header


def tag(s): return struct.unpack("<I", s.encode())[0]


def sections():
    fonts = ("LFS1", gen_font.res_blob()) if mods.fonts_in_res() else ("LFT1", gen_font.blob())
    return [("N9S1", gen_909res.payload()), fonts]


def payload():
    secs = sections()
    head = 8 + 12 * len(secs)
    out, at, table = b"", head, b""
    for t, b in secs:
        b += bytes(-len(b) % 4)
        table += struct.pack("<III", tag(t), at, len(b))
        out += b
        at += len(b)
    p = struct.pack("<IHH", MAGIC, len(secs), 0) + table + out
    if len(p) > ROOM:                              # (device/res.c asserts it too, at the build)
        raise SystemExit(f"gen_res: the resource region's payload {len(p)} B does not fit its {ROOM} B")
    return p


def main(argv):
    if len(argv) != 2:
        raise SystemExit(__doc__)
    p = payload()
    Path(argv[1]).parent.mkdir(parents=True, exist_ok=True)
    Path(argv[1]).write_bytes(p)
    what = "the B, M and L faces" if mods.fonts_in_res() else "the large type faces"
    print(f"  ok    the resource region: {len(p)} B of {ROOM} (the 909 cymbals, {what})")


if __name__ == "__main__":
    main(sys.argv)
