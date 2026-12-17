#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The sample bank's builder (tools/sampleio.py user_bank: the layout over the three windows, each sample's checkpoints
in one window, its ADPCM read back across a seam exactly as encoded), the bounds (a bank larger than the windows
refused, the header's 49 entries, the factory set's 28), an update record's mark kept out of the extra windows, and
the factory set's tool (tools/loom_samples.py since Fiber Art Task 3b: no user samples; factory, info, backup,
restore of the factory set; an old bank's user entries dropped, never sent).
  tests/host/bank_test.py           (tests/run_tests.sh runs it)"""
import math
import struct
import sys
import tempfile
import wave
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import sampleio as sio  # noqa: E402
import loom_samples as ls  # noqa: E402

bad = 0


def check(what, ok):
    global bad
    print(f"{what:<88} {'ok' if ok else 'FAIL'}")
    bad += not ok


def tone(n, hz, rate, amp=20000):
    return [int(amp * math.sin(2 * math.pi * hz * i / rate)) for i in range(n)]


def entries(img):
    """the header as the firmware reads it (dsp/sample.c smp_user_scan)"""
    magic, ver, cnt, flags, ln, crc, size = struct.unpack_from("<IHBBIII", img, 0)
    out = []
    for i in range(cnt):
        e = struct.unpack_from("<12sIIIIIBBBBHH", img, sio.ENT0 + i * sio.ENT)
        out.append(dict(name=e[0].rstrip(b"\0").decode(), adp=e[1], ck=e[2], n=e[3], ls=e[4], le=e[5], root=e[6],
                        bars=e[8], rate=e[10]))
    return dict(magic=magic, ver=ver, cnt=cnt, len=ln, crc=crc, size=size), out


def window_end(v):
    r = sio.region_of(v)
    return sio.region_starts()[r] + sio.REGIONS[r][1]


# ---- a bank over the windows: the first sample long enough to run into the second window
rate = 22050
a = tone(210000, 440, rate)                         # 109 KB: past the first window's 106 KB of data
b = tone(30000, 220, 16000)
c = tone(5000, 880, 11025)
img = sio.user_bank([("long", a, 69, None, 0, rate), ("mid", b, 57, None, 0, 16000), ("short", c, 81, (100, 4000), 2,
                                                                                         11025)])
h, es = entries(img)
check("header: magic, version 3, 3 samples, made for 136 KB, CRC of the data",
      h["magic"] == sio.BANK_MAGIC and h["ver"] == 3 and h["cnt"] == 3 and h["size"] == sio.BANK_SIZE == 139264 == 136 * 1024 and
      h["len"] == len(img) - sio.BANK_HDR and h["crc"] == (zlib.crc32(img[sio.BANK_HDR:]) & 0xFFFFFFFF))
check("each sample's rate, root, loop and bars kept",
      [e["rate"] for e in es] == [22050, 16000, 11025] and [e["root"] for e in es] == [69, 57, 81] and
      (es[2]["ls"], es[2]["le"], es[2]["bars"]) == (100, 4000, 2))
ok = all(e["ck"] % 4 == 0 and e["ck"] >= sio.BANK_HDR and
         e["ck"] + 4 * ((e["n"] + sio.BLK - 1) // sio.BLK) <= window_end(e["ck"]) for e in es)
check("every sample's checkpoints in one window, 4-aligned, after the header", ok)
e0 = es[0]
nb = (e0["n"] + 1) // 2
seam = e0["adp"] + nb > window_end(e0["adp"])
check(f"the long one's ADPCM runs on into the second window (from {e0['adp']:#x}, {nb} B)", seam)
adp, ck = sio.ima_encode(a)
check("read back across the seam: the bytes as encoded", bytes(img[e0["adp"]:e0["adp"] + nb]) == adp)
full = img + b"\xFF" * (sio.BANK_SIZE - len(img))
win = [full[v:v + n] for v, (_, n) in zip(sio.region_starts(), sio.REGIONS)]
r0 = sio.region_of(e0["adp"])
room = window_end(e0["adp"]) - e0["adp"]
part1 = win[r0][e0["adp"] - sio.region_starts()[r0]:]
part2 = win[r0 + 1][:nb - room]
check("and through the windows apart (as the FM-1 maps them): the same bytes", part1 + part2 == adp)
check("the flash offsets: virtual 0 at 0xC1000, the second window at 0xE5000, the third at 0x94000",
      sio.flash_of(0) == 0xC1000 and sio.flash_of(sio.region_starts()[1]) == 0xE5000 and
      sio.flash_of(sio.region_starts()[2]) == 0x94000 and sio.flash_of(sio.BANK_SIZE - 1) == 0x96FFF)
PROTECTED = ((0x93000, 0x94000), (0xE9000, 0xFC000))     # V15's factory settings, its per-unit Bluetooth data and voices
check("no window touches 0x93000..0x93FFF or 0xE9000..0xFBFFF",
      all(not (lo < p1 and p0 < lo + n) for lo, n in sio.REGIONS for p0, p1 in PROTECTED))
import re  # noqa: E402
hdr = (ROOT / "app/dsp/sample.h").read_text(encoding="utf-8")
js = (ROOT / "app/web/samples/loom_samples.js").read_text(encoding="utf-8")
c_regions = [(int(re.search(rf"#define SMP_REG{r} (0x[0-9A-Fa-f]+)u", hdr).group(1), 16),
              int(re.search(rf"#define SMP_REG{r}_SIZE (0x[0-9A-Fa-f]+)u", hdr).group(1), 16)) for r in range(3)]
m = re.search(r"REGIONS = \[\[(0x\w+), (0x\w+)\], \[(0x\w+), (0x\w+)\], \[(0x\w+), (0x\w+)\]\]", js)
js_regions = [(int(m.group(i), 16), int(m.group(i + 1), 16)) for i in (1, 3, 5)]
check("the windows agree: sample.h, sampleio.py and loom_samples.js (REGIONS)",
      c_regions == [tuple(r) for r in sio.REGIONS] == js_regions)
check("the second window ends at 0xE8FFF: the bank is 136 KB, 134 KB of data",
      sio.REGIONS[1] == (0xE5000, 0x4000) and sio.BANK_SIZE == 136 * 1024 and sio.BANK_MAX_DATA == 134 * 1024)
dec = sio.ima_decode(img[e0["adp"]:e0["adp"] + nb], 2000)
check("its decode is the encoder's own state", dec == sio.ima_decode(adp, 2000))

# ---- bounds
try:
    sio.user_bank([("big", tone(int(sio.BANK_MAX_DATA / sio.bytes_per_second(11025) * 11025) + 2000, 300, 11025), 60,
                    None, 0, 11025)])
    check("a bank larger than the windows is refused", False)
except ValueError as e:
    check("a bank larger than the windows is refused", str(e).startswith("too long"))
try:
    sio.user_bank([(f"s{i}", tone(100, 300, 22050), 60, None) for i in range(sio.HDR_CAP + 1)])
    check("50 entries are refused (the header holds 49)", False)
except ValueError:
    check("50 entries are refused (the header holds 49)", True)
check("49 are laid out (an old bank's most: what the FM-1 still reads)",
      entries(sio.user_bank([(f"s{i}", tone(100, 300, 22050), 60, None) for i in range(49)]))[0]["cnt"] == 49)
try:
    sio.user_bank([(f"f{i}", tone(100, 300, 22050), 60, None, 0, 22050, sio.E_FACTORY) for i in range(sio.NFENT + 1)])
    check("29 factory entries are refused (SMP_NFENT 28)", False)
except ValueError:
    check("29 factory entries are refused (SMP_NFENT 28)", True)
try:
    sio.user_bank([("x", tone(100, 300, 22050), 60, None, 0, 60000)])
    check("a rate past 48 kHz is refused", False)
except ValueError:
    check("a rate past 48 kHz is refused", True)
# the biggest that fits, at 22050 Hz (the whole of the first two windows, about 11 s), and the seconds in all
one = int((sio.REGIONS[0][1] - sio.BANK_HDR + sio.REGIONS[1][1]) / sio.bytes_per_second(22050) * 22050) - 2000
img = sio.user_bank([("one", tone(one, 300, 22050), 60, None)])
check(f"one sample of {one / 22050:.1f} s at 22050 Hz fits (two windows)", entries(img)[0]["cnt"] == 1)
secs = {r: sio.BANK_MAX_DATA / sio.bytes_per_second(r) for r in sio.RATES}
check("in all: 23.4 s at 11025, 16.1 at 16000, 11.7 at 22050, 8.1 at 32000 (136 KB)",
      [round(secs[r], 1) for r in sio.RATES] == [23.4, 16.1, 11.7, 8.1])

# ---- restore of a bank made for an earlier set of windows: the 216 KB ones (before the 0.12 merge, header size 0x36000)
# and the 140 KB ones (0.12 to the Nebula round: window 1 ran to 0xE9FFF, into V15's per-unit Bluetooth data at
# 0xE9000, header size 0x23000). loom_samples.bank_in (restore) takes one when its data lies where both layouts agree
# (the size rewritten: the CRC covers the data only), lays it out again when it is longer but still fits, and refuses
# it BEFORE any frame when it cannot fit
OLD216 = [(0xC1000, 0x1B000), (0xE5000, 0x17000), (0x93000, 0x4000)]
OLD140 = [(0xC1000, 0x1B000), (0xE5000, 0x5000), (0x94000, 0x3000)]
F = sio.E_FACTORY


def old_bank(layout, smps):                         # a bank as an earlier tool made it (its windows, its size)
    keep = sio.REGIONS, sio.BANK_SIZE, sio.BANK_MAX_DATA
    sio.REGIONS = layout
    sio.BANK_SIZE = sum(n for _, n in layout)
    sio.BANK_MAX_DATA = sio.BANK_SIZE - sio.BANK_HDR
    try:
        return sio.user_bank(smps)
    finally:
        sio.REGIONS, sio.BANK_SIZE, sio.BANK_MAX_DATA = keep


for layout, oldkb, oldsize in ((OLD216, 216, 0x36000), (OLD140, 140, 0x23000)):
    small_old = old_bank(layout, [("a", tone(40000, 300, 22050), 60, None, 0, 22050, F),
                                  ("b", tone(20000, 400, 16000), 62, None, 0, 16000, F)])
    check(f"an old bank's header says {oldkb} KB", struct.unpack_from("<I", small_old, 16)[0] == oldsize)
    got = ls.bank_in(small_old, "old.bin")
    check(f"restore of a small {oldkb} KB bank: taken, its size rewritten to 136 KB, every other byte the same",
          struct.unpack_from("<I", got, 16)[0] == sio.BANK_SIZE and got[:16] == small_old[:16] and
          got[20:] == small_old[20:len(got)] and len(got) == len(small_old))
    mid_old = old_bank(layout, [("a", tone(192000, 300, 22050), 60, None, 0, 22050, F),
                                ("b", tone(29000, 500, 22050), 64, None, 0, 22050, F),
                                ("c", tone(29000, 700, 22050), 67, None, 0, 22050, F)])
    mlen = struct.unpack_from("<I", mid_old, 8)[0]
    check(f"(an old {oldkb} KB bank of {mlen} B of data: past 124 KB in all, within 134 KB of data)",
          sio.region_starts()[2] < sio.BANK_HDR + mlen and mlen <= sio.BANK_MAX_DATA)
    got = ls.bank_in(mid_old, "old.bin")
    h2, e2 = entries(got)
    _, e1 = entries(mid_old)
    check(f"restore of a longer {oldkb} KB bank: laid out again for 136 KB, the samples' bytes as stored",
          h2["size"] == sio.BANK_SIZE and h2["cnt"] == 3 and
          all(got[x["adp"]:x["adp"] + (x["n"] + 1) // 2] == mid_old[y["adp"]:y["adp"] + (y["n"] + 1) // 2]
              for x, y in zip(e2, e1)) and
          all(x["ck"] + 4 * ((x["n"] + sio.BLK - 1) // sio.BLK) <= window_end(x["ck"]) for x in e2))
    # more than the 134 KB this build holds (the 216 KB bank held 210; the 140 KB one 138)
    big_old = bytearray(mid_old) + b"Z" * (138000 - mlen)           # (placed samples cannot fill a bank: pad the data)
    struct.pack_into("<I", big_old, 8, 138000)
    struct.pack_into("<I", big_old, 12, zlib.crc32(bytes(big_old[sio.BANK_HDR:])) & 0xFFFFFFFF)
    blen = struct.unpack_from("<I", big_old, 8)[0]
    check(f"(an old {oldkb} KB bank of {blen} B of data: past 134 KB)", blen > sio.BANK_MAX_DATA)
    try:
        ls.bank_in(bytes(big_old), "old.bin")
        check(f"restore of a {oldkb} KB bank past 134 KB: refused before any frame", False)
    except ValueError as e:
        check(f"restore of a {oldkb} KB bank past 134 KB: refused before any frame (\"made for the {oldkb} KB bank ...\")",
              f"made for the {oldkb} KB bank" in str(e) and "this build holds 134 KB" in str(e))
    odd = bytearray(small_old)
    struct.pack_into("<I", odd, 16, 0xD000)
    try:
        ls.bank_in(bytes(odd), "odd.bin")
        check("a bank made for another size is refused", False)
    except ValueError:
        check("a bank made for another size is refused", True)
# the 140 KB bank's boundary: data ending exactly at 124 KB is only rewritten; one 4-aligned step past it is laid out again
edge = old_bank(OLD140, [("a", tone(40000, 300, 22050), 60, None)])
edge_len = struct.unpack_from("<I", edge, 8)[0]
check("a 140 KB bank is rewritten, not laid out again, while its data ends by 124 KB",
      sio.BANK_HDR + edge_len <= sio.region_starts()[2] and ls.bank_in(edge, "e.bin")[sio.BANK_HDR:] ==
      edge[sio.BANK_HDR:sio.BANK_HDR + edge_len])

# ---- an update record's mark ("AT" at 0xF06 of a sector of an extra window) kept out: make the layout see one
long = tone(117400, 523, 22050)                     # (two: past 0x3F06 into the third window, the second one being 16 KB)
img = sio.user_bank([("a", long, 60, None), ("b", long, 60, None)])
marks0 = sio._marks(img, len(img))
v = sio.region_starts()[1] + 0x3000 + sio.REC_MARK
was = bytes(img[v:v + 2])
saved = sio._marks


def fake(im, end):                                  # these bytes there count as a mark, as "AT" would
    return [v] if bytes(im[v:v + 2]) == was else []


sio._marks = fake
img2 = sio.user_bank([("a", long, 60, None), ("b", long, 60, None)])
sio._marks = saved
_, e2 = entries(img2)
_, e1 = entries(img)
check(f"no mark in the extra windows of a real bank ({len(marks0)})", not marks0)
check("a mark: the sample under it moved on by 4 bytes, nothing else",
      bytes(img2[v:v + 2]) != was and e2[0] == e1[0] and e2[1]["ck"] in (e1[1]["ck"] + 4, e1[1]["ck"] + 8))

# ---- the frames of an upload (the factory set's image: since Task 3b the only bank a tool sends)
img = ls.factory_image()
fr = list(ls.frames(img))
pages = [f for f in fr if f[0] == 12]
check(f"an upload: begin, {len(pages)} pages from 2048, {ls.NPART} header parts (28 entries: 1184 B), end",
      fr[0][0] == 11 and fr[-1][0] == 13 and [f[0] for f in fr].count(16) == ls.NPART == 4 and
      pages[0][3] == sio.BANK_HDR and pages[-1][3] + 256 >= len(img))
out = bytearray()
for f in fr:
    if f[0] == 16:
        body, i = f[1][2:], 0
        while i < len(body):
            m, g = body[i], body[i + 1:i + 8]
            out += bytes(x | ((m >> j) & 1) << 7 for j, x in enumerate(g))
            i += 1 + len(g)
check("the header's parts carry the header", bytes(out[:sio.ENT0 + img[6] * sio.ENT]) == img[:sio.ENT0 + img[6] * sio.ENT])

# a version 2 bank (a checkpoint every 64 samples, before 0.8) read back: kept as version 3 (every 128), its checkpoints
# every other one of the old (the same decoder states: none lost), the ADPCM as it was
smps = [("a", tone(5000, 220, 22050), 60, None), ("b", tone(777, 440, 16000), 64, (100, 700), 0, 16000)]
blk, ver = sio.BLK, sio.BANK_VER
sio.BLK, sio.BANK_VER = sio.BLK_V2, 2
try:
    v2 = sio.user_bank(smps)
finally:
    sio.BLK, sio.BANK_VER = blk, ver
kept = sio.stored_of(v2)
v3 = sio.user_bank(kept)
fresh = sio.user_bank(smps)
check("a version 2 bank, rebuilt: the version 3 bank of the same samples, byte for byte",
      struct.unpack_from("<H", v2, 4)[0] == 2 and v3 == fresh)
check("a checkpoint every 128 samples: 0.53 bytes a sample, not 0.56", abs(sio.bytes_per_second(1) - 0.53125) < 1e-9)

# ---- the factory set re-laid (Fiber Art, Task 2): the kits' four drums and the selected packs' cores (tools/packs.py);
# the eight unused instruments (piano .. sweep) gone from it. loom_samples.py factory (relay): every factory-marked entry
# whose name is not in the set dropped, the missing ones added after the user's samples, which keep their slots and bytes
import os  # noqa: E402
import gen_samples  # noqa: E402
import packs  # noqa: E402

OLD_SET = ["kick", "snare", "hat", "clap", "sweep", "piano", "upright", "strings", "brass", "flute", "orch hit", "vinyl"]
FIBER = ["fa stitch h", "fa stitch l", "fa snip a", "fa snip b", "fa punch a", "fa punch b", "fa click a", "fa click b"]


def with_packs(v, fn):
    keep = os.environ.get("LOOM_PACKS")
    if v is None:
        os.environ.pop("LOOM_PACKS", None)
    else:
        os.environ["LOOM_PACKS"] = v
    try:
        return fn()
    finally:
        if keep is None:
            os.environ.pop("LOOM_PACKS", None)
        else:
            os.environ["LOOM_PACKS"] = keep


def t_factory_set_fiber():
    fs = with_packs("fiber", gen_samples.factory_set)
    check("t_factory_set_fiber (LOOM_PACKS=fiber, Deep Hauser): 12 entries, kick/snare/hat/clap + the 8 Fiber Art "
          "cores, all marked", [f[0] for f in fs] == ["kick", "snare", "hat", "clap"] + FIBER and
          len(fs) <= sio.NFENT and all(f[6] & sio.E_FACTORY for f in fs))
    every = with_packs(None, gen_samples.factory_set)
    check("  LOOM_PACKS unset (every pack: the simulator, ps P3b): 20, the drums + Fiber Art + PhotoSynthesis",
          [f[0] for f in every] == ["kick", "snare", "hat", "clap"] + FIBER + PHOTO and len(every) <= sio.NFENT)
    check("  the pack's core names: packs.py's (the single source)", [c.name for c in packs.PACKS["fiber"]] == FIBER)
    check("  names(): still 16 rows (the gone ones' numbers kept)", len(gen_samples.names()) == 16 and
          gen_samples.names()[:12] == OLD_SET)


def t_factory_set_none():
    fs = with_packs("", gen_samples.factory_set)
    check("t_factory_set_none (LOOM_PACKS=): the four drums", [f[0] for f in fs] == ["kick", "snare", "hat", "clap"])


def legacy_bank(own, fs=None):
    """a bank as LOOM-8 before Fiber Art Task 3b left it: the user's samples, then a factory set"""
    return sio.user_bank(own + (gen_samples.factory_set() if fs is None else fs))


OWN = [("mine a", tone(9000, 300, 22050), 60, None, 0, 22050),
       ("mine b", tone(4000, 500, 11025), 62, (10, 3000), 0, 11025)]


def content(img):
    """each entry's content (name, samples, rate, root, loop, bars, flags, its checkpoints and ADPCM as stored)"""
    return [(t[0], t[1].n, t[5], t[2], t[3], t[4], t[6], bytes(t[1].ckb), bytes(t[1].adp)) for t in sio.stored_of(img)]


def t_constants_agree():
    """one constant, mirrored: the factory entries (SMP_NFENT), the header's entries (SMP_NENT, the factory set's alone
    since Task 3b) and the header's room, in sample.h, sampleio.py and loom_samples.js"""
    def c_def(name):
        return int(re.search(rf"#define {name} (\d+)", hdr).group(1))

    def js_def(name):
        return int(re.search(rf"\b{name} = (\d+)", js).group(1))
    check("t_constants_agree: SMP_NFENT 28 in sample.h, sampleio.py and loom_samples.js",
          c_def("SMP_NFENT") == sio.NFENT == js_def("NFENT") == 28)
    check("  the header's entries: the factory set's alone (SMP_NENT = SMP_NFENT, sio.NENT, JS NENT)",
          re.search(r"#define SMP_NENT SMP_NFENT\b", hdr) is not None and sio.NENT == sio.NFENT and
          re.search(r"\bNENT = NFENT\b", js) is not None)
    check("  no user slots left (SMP_NUSER, sio.BANK_N, JS BANK_N gone)",
          "SMP_NUSER" not in hdr and not hasattr(sio, "BANK_N") and re.search(r"\bBANK_N\b", js) is None)
    check("  the header's room: 49 entries ((2048 - 64) / 40) in all three", sio.HDR_CAP == 49 ==
          (sio.BANK_HDR - sio.ENT0) // sio.ENT and js_def("HDR_CAP") == 49 and
          re.search(r"#define SMP_HDR_CAP \(\(SMP_BANK_HDR - SMP_ENT0\) / SMP_ENT\)", hdr) is not None)


def t_factory_only():
    old = legacy_bank(OWN)
    new = sio.factory_only(old)
    _, e_old = entries(old)
    h_new, e_new = entries(new)
    check("t_factory_only: an old bank (2 user + the factory set): the factory entries alone, in order",
          [e["name"] for e in e_new] == [f[0] for f in gen_samples.factory_set()] and h_new["cnt"] == len(e_old) - 2)
    check("  the data and its CRC as they were (the header alone rewritten)", new[sio.BANK_HDR:] == old[sio.BANK_HDR:] and
          new[8:20] == old[8:20] and e_new == e_old[2:])
    check("  a bank of the factory set alone: unchanged", sio.factory_only(ls.factory_image()) == ls.factory_image())
    none = sio.factory_only(sio.user_bank(OWN))
    check("  user entries only: a header with no entries", none[6] == 0)


def t_factory_cli():
    """(ps P3b fix 1) loom_samples.py factory [BANK], driven through main() with the link stubbed: BANK names the bank
    uploaded (BeatNick's photo-factory-bank.bin, not the site's factory.bin); no BANK: the site's; an unknown BANK
    refused before any link is opened"""
    opened, sent = [], []

    class Stub:
        def __init__(self):
            opened.append(1)
    saved = (ls.Link, ls.read_bank, ls.upload, sys.argv)
    ls.Link = Stub
    ls.read_bank = lambda link, off, n: bytes(n)            # (an erased bank: no magic, nothing installed)
    ls.upload = lambda link, img: sent.append(img) or True

    def cli(*args):
        opened.clear()
        sent.clear()
        sys.argv = ["loom_samples.py", "factory", *args]
        try:
            ls.main()
            return 0
        except SystemExit as e:
            return e.code
    try:
        rc = cli("photo-factory-bank.bin")
        check("t_factory_cli: factory photo-factory-bank.bin uploads BeatNick's bank (the drums + photo), not the site's",
              rc == 0 and len(sent) == 1 and sent[0] == ls.factory_image("photo-factory-bank.bin") and
              ls.names_of(sent[0]) == DRUMS + PHOTO)
        rc = cli()
        check("  factory (no BANK): the site's factory.bin", rc == 0 and sent == [ls.factory_image("factory.bin")])
        rc = cli("bogus.bin")
        check("  factory bogus.bin: refused (a message, not 0) before any link is opened",
              rc not in (0, None) and "BANK" in str(rc) and not opened and not sent)
    finally:
        ls.Link, ls.read_bank, ls.upload, sys.argv = saved


def t_factory_installed():
    f = ls.factory_image()
    check("t_factory_installed: the set's own image is installed", ls.factory_installed(f[:sio.ENT0], f))
    check("  an old bank holding the set beside user samples: not (the installer rewrites it)",
          not ls.factory_installed(legacy_bank(OWN)[:sio.ENT0], f))
    other = sio.user_bank([(t[0], tone(1000 + 10 * k, 300, 22050), t[2], t[3], t[4], t[5], t[6])
                           for k, t in enumerate(gen_samples.bank_set())])   # (the site's set: f's names)
    check("  the same names with other bytes (placeholder cores, Task 4's real ones): not (I2: by CRC)",
          not ls.factory_installed(other[:sio.ENT0], f))
    check("  an empty bank: not", not ls.factory_installed(ls.empty_bank()[:sio.ENT0], f))


def t_restore_drops_user():
    with tempfile.TemporaryDirectory() as d:
        pth = Path(d) / "old.bin"
        pth.write_bytes(legacy_bank(OWN))
        img = ls.restore_image(pth.read_bytes(), str(pth))
    check("t_restore_drops_user: a backup holding user samples restores its factory entries alone",
          [e["name"] for e in entries(img)[1]] == [x[0] for x in gen_samples.factory_set()] and
          content(img) == content(legacy_bank(OWN))[2:])
    try:
        ls.restore_image(sio.user_bank(OWN), "own.bin")
        check("  a backup of user samples alone: nothing to restore (ValueError, before any frame)", False)
    except ValueError as e:
        check("  a backup of user samples alone: nothing to restore (ValueError, before any frame)",
              "nothing" in str(e))


def t_no_user_commands():
    doc = ls.__doc__
    check("t_no_user_commands: load, erase, build and syx are gone from loom_samples.py",
          not any(f"loom_samples.py {c} " in doc for c in ("load", "erase", "build", "syx")) and
          not hasattr(ls, "parse") and not hasattr(ls, "make_room") and not hasattr(ls, "relay"))
    check("  factory, info, backup, restore, extract stay", all(f"loom_samples.py {c}" in doc for c in
                                                               ("factory", "info", "backup", "restore", "extract")))


PHOTO = ["ps fp open", "ps fp close", "ps leaf", "ps pop", "ps ratchet", "ps stop", "ps crank", "ps zip"]
DRUMS = ["kick", "snare", "hat", "clap"]


def t_photo_bank_bytes():
    """(ps P3b) PhotoSynthesis's eight real cores in the bank: at most 40 KB (the ps plan's stop), each decoding from
    its ADPCM within tolerance"""
    cores = [packs.core_audio(c) for c in packs.PACKS["photo"]]
    total = sum(sio.sample_bytes(len(s)) for s in cores)
    check(f"t_photo_bank_bytes: the 8 photo cores, {total} B in the bank (<= 40 KB; the doc's estimate ~7.3-7.9 KB)",
          [c.name for c in packs.PACKS["photo"]] == PHOTO and all(len(s) for s in cores) and total <= 40 * 1024)
    worst = 99.0
    for s in cores:
        d = sio.ima_decode(sio.ima_encode(s)[0], len(s))
        e = sum((a - b) ** 2 for a, b in zip(s, d))
        worst = min(worst, 10 * math.log10(sum(a * a for a in s) / max(e, 1e-9)))
    check(f"  each decodes from the bank's ADPCM within tolerance (worst SNR {worst:.1f} dB > 10; Fiber's 11.9)", worst > 10.0)


def manifest_packs(build):
    """a build manifest's LOOM_PACKS (builds/<build>.toml env), None when it sets none"""
    import tomllib
    env = tomllib.loads((ROOT / "builds" / f"{build}.toml").read_text())["env"]
    v = [e.split("=", 1)[1] for e in env if e.startswith("LOOM_PACKS=")]
    return v[0] if v else None


MANIFESTS = ("beatnick", "deephauser", "algol", "loom-roman")


def t_factory_set_photo():
    """(ps P3b) the photo cores join the factory set where photo is built: BeatNick's 12 entries"""
    fs = with_packs("photo", gen_samples.factory_set)
    check("t_factory_set_photo (LOOM_PACKS=photo, BeatNick): 12 entries, the 4 drums + the 8 photo cores, all marked",
          [f[0] for f in fs] == DRUMS + PHOTO and all(f[6] & sio.E_FACTORY for f in fs) and all(len(f[1]) for f in fs))


def t_factory_set_builds():
    """(ps P3b) each manifest's factory set: BeatNick drums + photo, Deep Hauser drums + Fiber (unchanged), Algol and
    Loom-Roman the drums alone (unchanged; Loom-Roman <= 28)"""
    want = {"beatnick": DRUMS + PHOTO, "deephauser": DRUMS + FIBER, "algol": DRUMS, "loom-roman": DRUMS}
    got = {b: [f[0] for f in with_packs(manifest_packs(b), gen_samples.factory_set)] for b in want}
    check("t_factory_set_builds: beatnick 12 (photo), deephauser 12 (fiber), algol 4, loom-roman 4",
          got == want and len(got["loom-roman"]) <= sio.NFENT)
    if got != want:
        print("   ", got)


def smp_known(build):
    """a manifest's SMP_KNOWN (samples.h, tools/gen_samples.py under its LOOM_PACKS; the names sb_end takes)"""
    import re
    import subprocess
    with tempfile.TemporaryDirectory() as d:
        env = {k: v for k, v in os.environ.items() if not k.startswith("LOOM_")}
        if manifest_packs(build) is not None:
            env["LOOM_PACKS"] = manifest_packs(build)
        subprocess.run([sys.executable, str(ROOT / "tools" / "gen_samples.py"), f"{d}/samples.h"], env=env,
                       check=True, capture_output=True)
        h = Path(f"{d}/samples.h").read_text()
    m = re.search(r"SMP_KNOWN\[\d+\]\[SMP_NAME\] = \{(.*)\};", h)
    return re.findall(r'"([^"]*)"', m.group(1))


def t_smp_known_photo():
    """(ps P3b) SMP_KNOWN (the names a factory entry may have, app/samples.c sb_end) gains the photo names only where
    photo is built; Fiber's (the site's factory.bin, packs.BANKS) stay in every build's"""
    out = {b: smp_known(b) for b in MANIFESTS}
    want = {"beatnick": FIBER + PHOTO, "deephauser": FIBER, "algol": FIBER, "loom-roman": FIBER}
    check("t_smp_known_photo: beatnick knows Fiber + photo, deephauser/algol/loom-roman Fiber only", out == want)
    if out != want:
        print("   ", out)
    site = ls.names_of(ls.factory_image("factory.bin"))
    bn = ls.names_of(ls.factory_image("photo-factory-bank.bin"))
    check("  every build takes the site's factory.bin; only BeatNick takes photo-factory-bank.bin (sb_end: by name)",
          all(set(site) - set(DRUMS) <= set(out[b]) for b in MANIFESTS) and
          [b for b in MANIFESTS if set(bn) - set(DRUMS) <= set(out[b])] == ["beatnick"])


SITE_SHA = "162fb8c124c836e6aedd68fad14842fe1a38cb58199ec5dcaaa34e41f1c9fa14"   # (factory.bin since Fiber Art Task 4:
                                                                                # fiber-factory-bank.bin, private notes)


def t_site_banks():
    """(ps P3b, ruling A) the site's banks, each a named pack set (tools/packs.py BANKS), whatever LOOM_PACKS says:
    factory.bin the non-BeatNick set (the drums + Fiber Art), byte-identical to the site's before P3b;
    photo-factory-bank.bin BeatNick's (the drums + PhotoSynthesis: its build's own factory set). tools/make_pages.py
    writes each into the site's samples/"""
    import hashlib
    import make_pages
    check("t_site_banks: packs.BANKS: factory.bin (fiber, the site's), photo-factory-bank.bin (photo, BeatNick's)",
          packs.BANKS == {"factory.bin": ("fiber",), "photo-factory-bank.bin": ("photo",)} and
          packs.SITE_BANK == "factory.bin")
    imgs = {v: with_packs(v, lambda: {n: ls.factory_image(n) for n in packs.BANKS})
            for v in (None, "", "fiber", "photo", "fiber,photo")}
    site, bn = imgs[None]["factory.bin"], imgs[None]["photo-factory-bank.bin"]
    check("  the same bytes under any LOOM_PACKS (unset, empty, fiber, photo, both)",
          all(i == imgs[None] for i in imgs.values()))
    check(f"  factory.bin: 12 entries (the drums + Fiber Art), {len(site)} B, sha256 {SITE_SHA[:8]}.. as before P3b",
          ls.names_of(site) == DRUMS + FIBER and hashlib.sha256(site).hexdigest() == SITE_SHA)
    check(f"  photo-factory-bank.bin: 12 entries (the drums + the photo cores), {sio.bank_used(bn)} B used, BeatNick's "
          "own set (LOOM_PACKS=photo) byte for byte", ls.names_of(bn) == DRUMS + PHOTO and
          bn == with_packs("photo", lambda: sio.user_bank(gen_samples.factory_set())))
    check("  loom_samples.factory_image(): the site's factory.bin (the installer's step's default)",
          with_packs("photo", ls.factory_image) == site)
    with tempfile.TemporaryDirectory() as d:
        make_pages.write_banks(Path(d))
        got = {p.name: p.read_bytes() for p in Path(d).iterdir()}
    check("  make_pages writes both into the site's samples/, nothing else", got == imgs[None])


def t_site_emulator_packs():
    """(ps P4 item 0, ruling F4) the site's web emulator (tools/publish_pages.sh: its one build.sh --web) is built with
    LOOM_PACKS set to the site factory.bin's pack set (packs.BANKS[packs.SITE_BANK]), so the emulator and the bank the
    site offers cannot drift apart"""
    import re
    lines = [ln for ln in (ROOT / "tools" / "publish_pages.sh").read_text().splitlines()
             if "build.sh --web" in ln and not ln.lstrip().startswith("#")]
    m = re.search(r"(?:^|\s)LOOM_PACKS=(\S*)", lines[0]) if len(lines) == 1 else None
    got = tuple(p for p in m.group(1).strip("\"'").split(",") if p) if m else None
    check(f"t_site_emulator_packs: publish_pages.sh's web build LOOM_PACKS={got} is the site bank's "
          f"{packs.BANKS[packs.SITE_BANK]} ({packs.SITE_BANK})",
          len(lines) == 1 and got is not None and set(got) == set(packs.BANKS[packs.SITE_BANK]))


t_site_emulator_packs()
t_factory_set_fiber()
t_factory_set_none()
t_photo_bank_bytes()
t_factory_set_photo()
t_factory_set_builds()
t_smp_known_photo()
t_site_banks()
t_constants_agree()
t_factory_only()
t_factory_installed()
t_factory_cli()
t_restore_drops_user()
t_no_user_commands()

print("bank tool:", "all ok" if not bad else f"{bad} FAILED")
sys.exit(1 if bad else 0)
