#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The region descriptors an FM-1 package (.fwsc) declares in its app table, and the ones a wipe would erase over V15's
protected sectors (sm B1 fix 1).

M-Flasher 0.7.0 (ops.rs plan_firmware, its "Also erase settings and Bluetooth pairings" box, ticked by default) and
m-bootloader's WIPE USER DATA (core.c core_wipe_plan) erase every app-table entry named VM or BTIF with attribute 0x12
or 0x92 and a positive length. The old packages declared VM 0x93000 + 0x56000 and BTIF 0xE9000 + 0x1000: V15's factory
settings sector and per-unit Bluetooth data, which no package brings back. base/tools/fm1pkg_make.py now declares
them with length 0; build_matrix.py refuses a package that still declares one over a protected range, whose app table
does not decode to an app.bin, or whose written spans (flash.bin from 0, the table's files, res.bin) reach into a
protected range (pkg_problems, sm B2-0).
  fwsc_regions.py PKG.fwsc ...      print each package's table and spans; exit 1 when one is refused"""
import struct
import sys

PROTECTED = ((0x94000, 0x97000), (0xE9000, 0xFC000))   # tools/build_matrix.py PROTECTED (up U9: the 0x94000 slot)
APP_AREA = 0x4000
KEY = 0x980F                                            # every FM-1's chip key
BLK, KEEP, BLOCKS = 0x30, 0x2F, 20                      # the .fwsc's identity: a marker byte after each 0x2F bytes


def _crc_table():
    t = []
    for i in range(256):
        c = i << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if c & 0x8000 else (c << 1)
        t.append(c & 0xFFFF)
    return t


_T = _crc_table()


def crc16(data, crc=0):
    for b in data:
        crc = ((crc << 8) & 0xFFFF) ^ _T[((crc >> 8) ^ b) & 0xFF]
    return crc


def enc(buf, key):
    """JieLi ENC (its own inverse), a copy"""
    out = bytearray(buf)
    for i in range(len(out)):
        out[i] ^= key & 0xFF
        key = ((key << 1) ^ (0x1021 if key & 0x8000 else 0)) & 0xFFFF
    return bytes(out)


def logical(raw):
    """the package without its 20 identity bytes (fm1_install.py logical_image)"""
    out = bytearray()
    for i in range(BLOCKS):
        out += raw[i * BLK:i * BLK + KEEP]
    return bytes(out + raw[BLOCKS * BLK:])


def files(pkg):
    """[(type, offset, size, entry)] of the package's file list: after the 0x40-byte header, 0x50-byte entries, ENC
    0xFFFF (flash.bin type 0, ota.bin 100, res.bin 101)"""
    img = logical(pkg)
    hdr = enc(img[:0x40], 0xFFFF)
    n = struct.unpack_from("<H", hdr, 8)[0]
    out = []
    for i in range(n):
        e = enc(img[0x40 + 0x50 * i:0x40 + 0x50 * (i + 1)], 0xFFFF)
        typ, _, _, _, off, size = struct.unpack_from("<HHHHII", e, 0)
        out.append((typ, off, size, e))
    return out


def flash_bin(pkg):
    """the package's flash.bin (type 0)"""
    img = logical(pkg)
    for typ, off, size, _ in files(pkg):
        if typ == 0:
            return img[off:off + size]
    raise ValueError("no flash.bin in the package")


RES_TYPE, RES_AT = 101, 0x14                            # base/tools/fm1pkg_make.py: res.bin, its base's word


def write_spans(pkg, key=KEY):
    """[(what, lo, hi)]: the flash an install writes from the package (sm B2-0, m5). M-Flasher writes flash.bin whole
    from 0 (ops.rs plan_firmware: "Installs (0x04000-..)" from its length); the app table's files (attribute 0x82:
    app.bin, cfg_tool.bin) lie at 0x4000 + their offset; the bsp loader writes res.bin (type 101) at its base"""
    out = []
    for typ, off, size, e in files(pkg):
        if typ == 0:
            out.append(("flash.bin", 0, size))
        elif typ == RES_TYPE:
            base = struct.unpack_from("<I", e, RES_AT)[0]
            out.append(("res.bin", base, base + size))
    for name, addr, size, attr in app_table(flash_bin(pkg), key):
        if attr == 0x82:
            out.append((name, APP_AREA + addr, APP_AREA + addr + size))
    return out


def pkg_problems(pkg, protected=PROTECTED):
    """what makes the package unsafe to hand on ([] when nothing): an app table that does not decode or has no
    app.bin (sm B2-0, m4), a VM / BTIF a wipe would erase over a protected range (B1 fix 1), a written span reaching
    into a protected range (m5)"""
    try:
        t = app_table(flash_bin(pkg))
        spans = write_spans(pkg)
    except (ValueError, struct.error, IndexError) as e:
        return [f"its app table unreadable ({e})"]
    out = []
    if not any(e[0] == "app.bin" for e in t):
        out.append(f"its app table does not decode to an app.bin ({len(t)} records)")
    bad = erasable_over_protected(t, protected)
    if bad:
        out.append("a wipe would erase " + ", ".join(f"{n} {a:#x}+{s:#x}" for n, a, s, _ in bad))
    for what, lo, hi in spans:
        if any(lo < phi and plo < hi for plo, phi in protected):
            out.append(f"{what} is written at {lo:#x}..{hi:#x}, into a protected range")
    return out


def app_table(flash, key=KEY):
    """[(name, addr, len, attr)] of the app area's table (SFC: ENC per 32-byte block, key ^ (offset >> 2)), up to the
    first record whose CRC fails"""
    out = []
    for i in range(16):
        raw = flash[APP_AREA + 32 * i:APP_AREA + 32 * (i + 1)]
        if len(raw) < 32:
            break
        d = enc(raw, key ^ ((32 * i) >> 2))
        if struct.unpack_from("<H", d, 0)[0] != crc16(d[2:32]):
            break
        _, addr, size, attr, _, _ = struct.unpack_from("<HIIBBH", d, 2)
        name = d[16:32].split(b"\0")[0].decode("latin-1")
        out.append((name, addr, size, attr))
    return out


def erasable_over_protected(table, protected=PROTECTED):
    """the entries a VM/BTIF wipe (M-Flasher, m-bootloader) would erase that reach into a protected range"""
    return [e for e in table if e[0] in ("VM", "BTIF") and e[3] in (0x12, 0x92) and e[2] > 0 and
            any(e[1] < hi and lo < e[1] + e[2] for lo, hi in protected)]


def main(argv):
    bad = 0
    for f in argv[1:]:
        pkg = open(f, "rb").read()
        print(f)
        try:
            for name, addr, size, attr in app_table(flash_bin(pkg)):
                print(f"  {name:<14} {addr:#09x} {size:#08x} attr {attr:#04x}")
            for what, lo, hi in write_spans(pkg):
                print(f"  writes {what:<12} {lo:#09x}..{hi:#09x}")
        except (ValueError, struct.error, IndexError):
            pass                                        # (pkg_problems names it)
        for p in pkg_problems(pkg):
            bad = 1
            print("  REFUSED: " + p)
    return bad


if __name__ == "__main__":
    sys.exit(main(sys.argv))
