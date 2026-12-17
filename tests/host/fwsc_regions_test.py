#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""sm B1 fix 1: the package declares no VM / BTIF region a wipe would erase over V15's protected sectors (0x93000,
0xE9000..0xFBFFF), and keeps what tells M-Flasher it is an FM-1 (VM at 0x93000 / BTIF at 0xE9000, USR at 0xEA000,
attributes 0x12 / 0x92). A package from base/tools/fm1pkg_make.py (the SDK files from AC79_SDK), and the built one
(app/build/$LOOM_NAME.fwsc) when there is one; build_matrix.py refuses such a package. Stdlib only."""
import os
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "base" / "tools"))
import build_matrix as bm  # noqa: E402
import fm1pkg_make as P  # noqa: E402
import fwsc_regions as R  # noqa: E402

fails = 0


def ok(cond, what):
    global fails
    print("  %s %s" % ("ok  " if cond else "FAIL", what))
    fails += not cond


def check_table(t, what):
    by = {e[0]: e for e in t}
    ok(R.erasable_over_protected(t) == [], f"{what}: no VM / BTIF a wipe would erase over a protected sector")
    ok(by.get("VM", (0, 0, 0, 0))[1::2] == (0x93000, 0x12) and by.get("BTIF", (0, 0, 0, 0))[1::2] == (0xE9000, 0x92)
       and by.get("USR", (0, 0, 0, 0))[1::2] == (0xEA000, 0x92),
       f"{what}: VM 0x93000 / BTIF 0xE9000 / USR 0xEA000 kept with their attributes (M-Flasher's FM-1 layout)")
    ok(by.get("VM", (0, 0, 1))[2] == 0 and by.get("BTIF", (0, 0, 1))[2] == 0, f"{what}: VM and BTIF declare length 0")
    ok("app.bin" in by and "cfg_tool.bin" in by and "PRCT" in by, f"{what}: app.bin, cfg_tool.bin, PRCT in the table")


# the old table (2e96d84 .. sm B1): both caught
OLD = [("VM", 0x93000, 0x56000, 0x12), ("PRCT", 0, 0x93000, 0x92), ("BTIF", 0xE9000, 0x1000, 0x92),
       ("USR", 0xEA000, 0x12000, 0x92)]
ok([e[0] for e in R.erasable_over_protected(OLD)] == ["VM", "BTIF"], "the old table: VM and BTIF caught")
ok(R.erasable_over_protected([("VM", 0x97000, 0x49000, 0x12)]) == [], "a VM inside the store alone is not caught")
ok(R.erasable_over_protected([("USR", 0xEA000, 0x12000, 0x92)]) == [], "USR (no wipe takes it) is not caught")
ok(R.PROTECTED == bm.PROTECTED, "the same protected ranges as build_matrix.py")

sdk = Path(os.environ.get("AC79_SDK", Path.home() / "fw-AC79_AIoT_SDK"))
if (sdk / "cpu" / "wl82" / "tools" / "uboot.boot").is_file():
    P.SDK = sdk
    app = bytes(range(256)) * 2000
    pkg = P.ufw(P.flash_image(app, P.KEY), b"\x01" * 4096, "FM-1_900")
    t = R.app_table(R.flash_bin(pkg))
    check_table(t, "fm1pkg_make.py's package")
    ok(bm.pkg_regions_error(pkg) is None, "build_matrix.pkg_regions_error passes it")
    flash = R.flash_bin(pkg)
    a = next(e for e in t if e[0] == "app.bin")
    plain = R.enc(flash[0x4000 + a[1]:0x4000 + a[1] + 32], P.KEY ^ (a[1] >> 2))
    ok(plain == app[:32], "app.bin decrypts to the app (the table and the area unchanged but for the two lengths)")
    ok(R.pkg_problems(pkg) == [], "pkg_problems: nothing")
    ok(("flash.bin", 0, 0x93000) in R.write_spans(pkg), "flash.bin is written 0..0x93000 (the normal slot)")
    resp = P.ufw(P.flash_image(app, P.KEY), b"\x01" * 4096, "FM-1_900", b"\x02" * 5000, 0xAB000)
    ok(("res.bin", 0xAB000, 0xAD000) in R.write_spans(resp) and R.pkg_problems(resp) == [],
       "with res.bin: written at its base 0xAB000, clear of the protected ranges")

    # (sm B2-0, m4) a package whose app table does not decode, or has no app.bin, is refused
    flash = bytearray(P.flash_image(app, P.KEY))
    flash[0x4000:0x4040] = b"\xFF" * 0x40
    nohead = P.ufw(bytes(flash), b"\x01" * 4096, "FM-1_900")
    ok(R.app_table(R.flash_bin(nohead)) == [] and bm.pkg_regions_error(nohead) is not None,
       "an app table that does not decode (empty): refused")
    ok(bm.pkg_regions_error(P.ufw(b"\xFF" * 0x93000, b"\x01" * 4096, "FM-1_900")) is not None,
       "a blank flash.bin (no table at all): refused")
    flash = bytearray(P.flash_image(app, P.KEY))
    flash[0x4020:0x4040] = b"\xFF" * 0x20                   # (the head decodes; app.bin's record does not)
    noapp = P.ufw(bytes(flash), b"\x01" * 4096, "FM-1_900")
    ok(len(R.app_table(R.flash_bin(noapp))) == 1 and any("app.bin" in p for p in R.pkg_problems(noapp)) and
       bm.pkg_regions_error(noapp) is not None, "a table without app.bin (only its head decodes): refused")

    # (up U9) the 0x94000 slot (LOOM-8's four builds: app_end): flash.bin [0, 0x94000), the code's descriptor that long,
    # VM / BTIF / USR as before (length 0), app.bin 585,660 B; passed. 585,661 B: the packer refuses it
    p94 = P.ufw(P.flash_image(app, P.KEY, 0x94000), b"\x01" * 4096, "FM-1_900")
    t94 = R.app_table(R.flash_bin(p94))
    check_table(t94, "fm1pkg_make.py's 0x94000 package")
    by94 = {e[0]: e for e in t94}
    ok(by94["PRCT"][1:3] == (0, 0x94000) and by94["app.bin"][2] == 585660 == P.app_slot(0x94000),
       "the 0x94000 package: the code's descriptor [0, 0x94000), app.bin 585,660 B")
    ok(("flash.bin", 0, 0x94000) in R.write_spans(p94) and R.pkg_problems(p94) == [] and
       bm.pkg_regions_error(p94) is None, "the 0x94000 package: written 0..0x94000 (ends where SMP_REG2 starts), passed")
    try:
        P.flash_image(b"\x00" * 585661, P.KEY, 0x94000)
        ok(False, "an app of 585,661 B in the 0x94000 slot: refused by the packer")
    except SystemExit as e:
        ok("585660" in str(e), f"an app of 585,661 B in the 0x94000 slot: refused by the packer ({e})")

    # (sm B2-0, m5) flash.bin, the table's files or res.bin written into a protected range: refused
    longer = P.ufw(P.flash_image(app, P.KEY, 0x94000) + b"\xFF" * 0x1000, b"\x01" * 4096, "FM-1_900")
    ok(any(p.startswith("flash.bin") for p in R.pkg_problems(longer)) and bm.pkg_regions_error(longer) is not None,
       "flash.bin one sector longer than the 0x94000 slot (written over SMP_REG2's 0x94000): refused")
    slot = P.app_slot
    try:
        P.app_slot = lambda hi: slot(hi) + 0x2000           # (app.bin + cfg_tool.bin past the area's end)
        P.flash_image(app, P.KEY, 0x94000)
        ok(False, "a slot whose files reach past the app area's end: refused by the packer")
    except SystemExit as e:
        ok("past 0x94000" in str(e), f"a slot whose files reach past the app area's end: refused by the packer ({e})")
    finally:
        P.app_slot = slot
    moved = bytearray(resp)                                 # res.bin's base moved onto BTIF (0xE9000): the third
    at = 0x40 + 0x50 * 2 + R.RES_AT                         # entry's word, ENC is a stream XOR: flip the plain bits
    for k, (o, n) in enumerate(zip((0xAB000).to_bytes(4, "little"), (0xE9000).to_bytes(4, "little"))):
        moved[at + k + (at + k) // R.KEEP] ^= o ^ n         # (the identity byte after each 0x2F)
    ok(("res.bin", 0xE9000, 0xEB000) in R.write_spans(bytes(moved)) and bm.pkg_regions_error(bytes(moved)) is not None,
       "res.bin at 0xE9000: refused")

    # (sm B2-0, m1) felucca-bsp's own packager (base/bsp/tools/fm1pkg.py) declares the same length-0 VM / BTIF
    sys.path.insert(0, str(ROOT / "base" / "bsp" / "tools"))
    import fm1pkg as B  # noqa: E402
    B.SDK = sdk
    bpkg = B.ufw(B.flash_image(app, B.KEY), b"\x01" * 4096, "FM-1_1200")
    check_table(R.app_table(R.flash_bin(bpkg)), "base/bsp/tools/fm1pkg.py's package")
    ok(bm.pkg_regions_error(bpkg) is None, "build_matrix.pkg_regions_error passes it")
else:
    print("  skip the package build (no AC79 SDK at %s)" % sdk)

built = ROOT / "app" / "build" / (os.environ.get("LOOM_NAME", "loom") + ".fwsc")
if built.is_file():
    check_table(R.app_table(R.flash_bin(built.read_bytes())), built.name)
print("fwsc_regions: %s" % ("all passed" if not fails else "%d FAILED" % fails))
sys.exit(1 if fails else 0)
