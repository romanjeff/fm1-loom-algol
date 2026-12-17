#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""LOOM-8's sample bank: its own sounds (the kits' drums and the sound packs' cores, tools/gen_samples.py
factory_set) in the FM-1's flash, over USB-MIDI.

  loom_samples.py info                          what the bank holds now
  loom_samples.py factory [BANK]                LOOM-8's sounds into the bank (the installer's step): the bank written
                                                again as the set, unless it holds that set already (by its data's CRC:
                                                a set of other bytes, an earlier set or an old bank's user samples, is
                                                replaced). BANK: one of the site's banks (tools/packs.py BANKS):
                                                factory.bin (the default: every unit but BeatNick's) or
                                                photo-factory-bank.bin (BeatNick's)
  loom_samples.py backup OUT.bin                the bank as it is, read back from the FM-1, into OUT.bin
  loom_samples.py restore IN.bin                put a backup (or the web backup page's .loom8 file: its samples) back:
                                                its LOOM-8 sounds (an old bank's user samples are left out)
  loom_samples.py extract DUMP.bin OUT.bin      no device: the bank out of a full flash dump (1 MB: fm1t.py dump,
                                                fm1_rescue.py), into OUT.bin for "restore"

User samples are gone since Fiber Art Task 3b (owner, 2026-11-04): the bank holds the factory set alone (at most 28
entries: app/dsp/sample.h SMP_NFENT). A bank written before still reads on the FM-1: its user entries are ignored,
never played; "factory" replaces such a bank with the set.

Protocol (app/samples.c): F0 7D 46 4C cmd ... F7; BEGIN 11, WRITE 12, HDR 16, END 13 (the FM-1 checks the data's CRC,
and that every entry is the factory set's, before it commits), INFO 15, READ 17. Needs mido and a backend (pip install
mido python-rtmidi) for the device commands.
"""
import struct
import sys
import time
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sampleio as sio  # noqa: E402

HDR = [0x7D, 0x46, 0x4C]
RC = {1: "size or offset", 2: "erase", 3: "write", 4: "not begun", 5: "header", 6: "data CRC", 7: "no samples",
      8: "an update record's mark"}
PART = 320
NPART = (sio.ENT0 + sio.NENT * sio.ENT + PART - 1) // PART


def pack7(b):
    """bytes -> 7-bit MIDI data: each run of up to seven bytes after a byte holding their eighth bits (bit k: byte k)"""
    out = []
    for start in range(0, len(b), 7):
        run = bytes(b[start:start + 7])
        high = 0
        for k, x in enumerate(run):
            high |= (x >> 7) << k
        out.append(high)
        out.extend(x & 0x7F for x in run)
    return out


def factory_image(name=None):
    """a site bank's image (tools/packs.py BANKS; default SITE_BANK, the installer's factory.bin: tools/make_pages.py),
    whatever LOOM_PACKS says"""
    import gen_samples
    import packs
    return sio.user_bank(gen_samples.bank_set(packs.SITE_BANK if name is None else name))


def factory_installed(hdr, fimg=None):
    """the bank whose header (its first 64 bytes at least) is hdr holds this build's factory set and nothing else: its
    count, data length and data CRC are the set image's (fimg; default factory_image()). A set of other bytes (the
    placeholder cores, an earlier set) or an old bank's user entries beside it: not installed"""
    fimg = factory_image() if fimg is None else fimg
    return bytes(hdr[6:16]) == bytes(fimg[6:16])


def frames(image):
    """the upload's frames: (command, args, timeout s, what it is)"""
    hdr = image[:sio.BANK_HDR]
    yield 11, [0], 10, "begin"
    for off in range(sio.BANK_HDR, len(image), 256):
        yield 12, [0, off & 0x7F, (off >> 7) & 0x7F, (off >> 14) & 0x7F] + pack7(image[off:off + 256]), 5, off
    for part in range(NPART):
        yield 16, [0, part] + pack7(hdr[part * PART:(part + 1) * PART]), 3, f"header part {part}"
    yield 13, [0], 20, "end"


def syx_of(image):
    """the upload's frames as SysEx bytes, then the info request (the host simulator plays them: "upload FILE")"""
    fr = list(frames(image)) + [(15, [0], 3, "info")]
    return b"".join(bytes([0xF0] + HDR + [c] + a + [0xF7]) for c, a, _, _ in fr)


class Link:
    """the FM-1 running LOOM-8 over USB-MIDI (its ports found by fm1-base's tools/fm1_remote.py), asked in the
    samples protocol (app/samples.c): req sends a command and waits for its answer"""
    def __init__(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "base" / "tools"))
        try:
            import fm1_remote
        except ImportError:
            sys.exit("needs mido: pip install mido python-rtmidi")
        self.dev = fm1_remote.FM1()               # (the first port named FM-1: LOOM-8's, as USB names it)
        self.o, self.i = self.dev.out, self.dev.inp
        for _ in range(3):                         # (a port just opened can miss its first frame: PING until heard)
            try:
                self.req(25, [], 1.0)
                return
            except TimeoutError:
                pass

    def req(self, cmd, args, timeout=3.0):
        for _ in self.i.iter_pending():            # (what came before is not this command's answer)
            pass
        self.dev.sysex(HDR + [cmd] + list(args))
        end = time.time() + timeout
        while time.time() < end:
            for m in self.i.iter_pending():
                d = list(m.data) if m.type == "sysex" else []
                if d[:4] == HDR + [cmd]:
                    return d[4:]
            time.sleep(0.002)
        raise TimeoutError(f"no reply to command {cmd}")


def upload(link, image):
    t0 = time.time()
    total = len(image) - sio.BANK_HDR
    for cmd, args, timeout, what in frames(image):
        for tries in range(4):                      # a WRITE again when its answer is lost (the same bytes: the
            try:                                    # sector's erase, if it starts one, and the page written again)
                r = link.req(cmd, args, timeout)
                break
            except TimeoutError:
                if cmd != 12 or tries == 3:
                    raise
                print(f"\n  (no answer to the write at {what:#x}: sent again)")
                time.sleep(0.5)
        rc = r[-1] if r else 99
        if rc:
            where = f"write at {what:#x}" if cmd == 12 else what
            print()
            sys.exit(f"{where} failed ({RC.get(rc, rc)})")
        if cmd == 12:
            done = min(what + 256, len(image)) - sio.BANK_HDR
            print(f"\r  {done / 1024:6.1f} / {total / 1024:.1f} KB  {100 * done // max(1, total):3d} %", end="",
                  flush=True)
    print(f"\n  {time.time() - t0:.1f} s: loaded, the data's CRC checked by the FM-1")
    n, _, used, names = info(link)
    if n != image[6]:
        sys.exit(f"  but the FM-1 shows {n} samples, not {image[6]}")
    return True


def info(link):
    """-> (count, size KB, used KB, [(name, rate, samples)]): the bank's factory entries (the FM-1 lists no other)"""
    out, size, used, n = [], 0, 0, 0
    while True:
        r = link.req(15, [len(out)])
        if r[0] != 2:
            sys.exit("the FM-1's LOOM-8 is older than this tool: update it")
        size, used, n, k = r[1] | r[2] << 7, r[3] | r[4] << 7, r[5], r[7]
        i = 8
        for _ in range(k):
            j = r.index(0, i)
            nm = bytes(r[i:j]).decode(errors="replace")
            rate = r[j + 1] | r[j + 2] << 7 | r[j + 3] << 14
            ns = r[j + 4] | r[j + 5] << 7 | r[j + 6] << 14
            out.append((nm, rate, ns))
            i = j + 7
        if not k or len(out) >= n:
            return n, size, used, out


def unpack7(a):
    """pack7 undone: runs of up to eight values, the first holding the others' eighth bits"""
    out = bytearray()
    for start in range(0, len(a), 8):
        high, run = a[start], a[start + 1:start + 8]
        out.extend(x | (high >> k & 1) << 7 for k, x in enumerate(run))
    return bytes(out)


def checked(img, what):
    """a bank image (backup, extract) cut to its used length; ValueError if it is not one or is damaged. A bank with
    no samples is a header alone, with a count of 0. An old bank's count (its user entries too) up to the header's
    room is taken: restore_image drops those entries"""
    if len(img) < sio.BANK_HDR:
        raise ValueError(f"{what}: not a LOOM-8 sample bank (too short)")
    magic, ver, n, _, dlen, crc, _ = struct.unpack_from("<IHBBIII", img)
    if magic != sio.BANK_MAGIC or ver not in sio.BANK_VERS:
        raise ValueError(f"{what}: not a LOOM-8 sample bank (version {sio.BANK_VER})")
    size = struct.unpack_from("<I", img, 16)[0]
    cap = size - sio.BANK_HDR if size in OLD_BANK_SIZES else sio.BANK_MAX_DATA   # (an old bank: for_this_bank says why)
    if n > sio.HDR_CAP or dlen > cap or len(img) < sio.BANK_HDR + dlen:
        raise ValueError(f"{what}: cut short or damaged")
    if zlib.crc32(img[sio.BANK_HDR:sio.BANK_HDR + dlen]) & 0xFFFFFFFF != crc:
        raise ValueError(f"{what}: damaged (the data's CRC does not match)")
    return bytes(img[:sio.BANK_HDR + dlen])


OLD_BANK_SIZES = (0x36000, 0x23000)   # the bank's size before the 0.12 merge (216 KB: its windows ran into V15's ranges), and
                                          # from it to the Nebula round (140 KB: window 1 ran into V15's Bluetooth data, 0xE9000)


def for_this_bank(img, what):
    """a bank image (checked's) made for this build's windows -> as it is; one made for the 216 KB or the 140 KB bank ->
    its size field rewritten (the data where both layouts agree: the first 124 KB of the bank) or laid out again (longer,
    still within 134 KB); else ValueError, before anything is sent"""
    size, dlen = struct.unpack_from("<I", img, 16)[0], struct.unpack_from("<I", img, 8)[0]
    if size == sio.BANK_SIZE:
        return img
    if size not in OLD_BANK_SIZES:
        raise ValueError(f"{what}: made for a bank of {size // 1024} KB, not this build's {sio.BANK_SIZE // 1024} KB")
    old = f"{size // 1024} KB"
    if dlen > sio.BANK_MAX_DATA:
        raise ValueError(f"{what}: made for the {old} bank: {dlen / 1024:.0f} KB of data, this build holds "
                         f"{sio.BANK_MAX_DATA // 1024} KB (install LOOM-8's sounds instead: loom_samples.py factory)")
    if sio.BANK_HDR + dlen <= sio.region_starts()[2]:
        out = bytearray(img)
        struct.pack_into("<I", out, 16, sio.BANK_SIZE)   # (the CRC covers the data only)
        return bytes(out)
    try:
        return sio.user_bank(sio.stored_of(img))         # (each sample kept as stored, placed for these windows)
    except ValueError:
        raise ValueError(f"{what}: made for the {old} bank: {dlen / 1024:.0f} KB of data, which this build's "
                         f"{sio.BANK_MAX_DATA // 1024} KB cannot lay out (install LOOM-8's sounds instead)")


def bank_in(data, what):
    """a bank image, or the samples section of a .loom8 file (the web backup page's: fm1_backup.py split) -> the
    bank's image, checked and made for this build's bank (for_this_bank)"""
    return for_this_bank(_bank_in(data, what), what)


def restore_image(data, what):
    """a backup (bank_in's) -> the image restore sends: its factory entries alone (an old bank's user samples left
    out: sampleio.factory_only). ValueError when none is left: nothing to restore"""
    img = sio.factory_only(bank_in(data, what))
    if not img[6]:
        raise ValueError(f"{what}: nothing to restore (no LOOM-8 sounds in it; loom_samples.py factory installs them)")
    return img


def _bank_in(data, what):
    if data[:4] != struct.pack("<I", sio.BANK_MAGIC) and len(data) > 16:
        sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "base" / "tools"))
        import fm1_backup
        try:
            _, sections = fm1_backup.split(data)
        except fm1_backup.BackupError as e:
            raise ValueError(f"{what}: {e}")
        found = [body for tag, body in sections if tag == "LSMP"]
        if not found:
            raise ValueError(f"{what}: no samples in it (a backup made before the backup page kept them?)")
        return checked(found[0], f"{what}'s samples")
    return checked(data, what)


def empty_bank():
    return struct.pack("<IHBBIII", sio.BANK_MAGIC, sio.BANK_VER, 0, 0, 0, 0, sio.BANK_SIZE).ljust(sio.BANK_HDR, b"\0")


def listing(img):
    """a bank image's samples, a line: LOOM-8's sounds (the factory set's entries), and an old bank's user entries
    (counted: the FM-1 ignores them)"""
    names = names_of(img)
    fset = [k for k in range(len(names)) if img[sio.ENT0 + k * sio.ENT + 33] & sio.E_FACTORY]
    old = len(names) - len(fset)
    return ((f"\n  LOOM-8's: {', '.join(names[k] for k in fset)}" if fset else "") +
            (f"\n  and {old} old user sample{'s' if old > 1 else ''} (no longer played)" if old else ""))


def names_of(img):
    return [img[sio.ENT0 + k * sio.ENT:sio.ENT0 + k * sio.ENT + sio.NAME_LEN].split(b"\0")[0].decode(errors="replace")
            for k in range(img[6])]


def read_bank(link, off, n):
    """n bytes of the bank from virtual offset off (SMP_READ, 224 a request)"""
    out = bytearray()
    while len(out) < n:
        at, want = off + len(out), min(224, n - len(out))
        for tries in range(4):
            try:
                r = link.req(17, [0, at & 0x7F, (at >> 7) & 0x7F, (at >> 14) & 0x7F, want & 0x7F, want >> 7])
                break
            except TimeoutError:
                if tries == 3:
                    raise
        if r[4]:
            sys.exit("the FM-1 is writing its samples" if r[4] == 4 else f"read at {at:#x} failed ({RC.get(r[4], r[4])})")
        b = unpack7(r[5:])
        if len(b) < want:
            sys.exit(f"read at {at:#x}: short reply")
        out += b[:want]
        if n > 4096 and (len(out) == n or 100 * len(out) // n != 100 * (len(out) - want) // n):
            print(f"\r  {len(out) / 1024:6.1f} / {n / 1024:.1f} KB  {100 * len(out) // n:3d} %", end="", flush=True)
    if n > 4096:
        print()
    return bytes(out)


def backup(link):
    """the bank's image, read back (a header alone if it holds no samples)"""
    if not info(link)[0]:
        hdr = read_bank(link, 0, sio.ENT0)
        if struct.unpack_from("<I", hdr)[0] != sio.BANK_MAGIC or not hdr[6]:
            return empty_bank()                     # (an old bank of user entries alone reads back whole, below)
    hdr = read_bank(link, 0, sio.BANK_HDR)
    dlen = struct.unpack_from("<I", hdr, 8)[0]
    return checked(hdr + read_bank(link, sio.BANK_HDR, dlen), "the FM-1's bank")


def extract(dump):
    """the bank's image out of a full flash dump (its windows end to end)"""
    if len(dump) < 0x100000:
        raise ValueError(f"a full 1 MB flash dump, not {len(dump)} bytes")
    v = b"".join(dump[o:o + n] for o, n in sio.REGIONS)
    if struct.unpack_from("<I", v)[0] != sio.BANK_MAGIC:
        return empty_bank()                         # (an erased bank: no samples)
    return checked(v, "the dump's bank")


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("info", "backup", "restore", "extract", "factory"):
        sys.exit(__doc__)
    cmd, rest = sys.argv[1], sys.argv[2:]
    try:
        if cmd == "extract":
            if len(rest) != 2:
                sys.exit(__doc__)
            img = extract(Path(rest[0]).read_bytes())
            Path(rest[1]).write_bytes(img)
            print(f"{rest[1]}: {img[6]} samples, {sio.bank_used(img) / 1024:.1f} KB" + listing(img))
            return
        if cmd == "restore":
            if len(rest) != 1:
                sys.exit(__doc__)
            img = restore_image(Path(rest[0]).read_bytes(), rest[0])
            print(f"{rest[0]}: {img[6]} samples, {sio.bank_used(img) / 1024:.1f} KB" + listing(img))
            sys.exit(0 if upload(Link(), img) else 1)
        if cmd == "factory":
            import packs
            if len(rest) > 1 or (rest and rest[0] not in packs.BANKS):
                sys.exit(f"factory [BANK]: BANK one of {', '.join(packs.BANKS)}")
        fimg = factory_image(*rest) if cmd == "factory" else None
    except (OSError, ValueError) as e:
        sys.exit(f"cannot: {e}")
    link = Link()
    if cmd == "factory":                            # the installer's step: the set, as the bank
        hdr = read_bank(link, 0, sio.ENT0)
        if struct.unpack_from("<I", hdr)[0] == sio.BANK_MAGIC and factory_installed(hdr, fimg):
            print("LOOM-8's sounds are in the bank already")
            return
        print(f"LOOM-8's sounds: {fimg[6]} samples, {sio.bank_used(fimg) / 1024:.1f} KB")
        sys.exit(0 if upload(link, fimg) else 1)
    if cmd == "backup":
        if len(rest) != 1:
            sys.exit(__doc__)
        img = backup(link)
        Path(rest[0]).write_bytes(img)
        print(f"{rest[0]}: {img[6]} samples, {sio.bank_used(img) / 1024:.1f} KB" + listing(img))
        return
    n, size, used, smp = info(link)
    print(f"sample bank: LOOM-8's sounds ({n}), {used} of {size} KB" +
          (f"\n  {', '.join(nm for nm, _, _ in smp)}" if smp else ""))


if __name__ == "__main__":
    try:
        main()
    except TimeoutError as e:
        sys.exit(f"{e}: is LOOM-8 running, and no other app using its MIDI port?")
