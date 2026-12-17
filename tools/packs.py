#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The themed sound packs (docs/superpowers/specs/2026-11-03-themed-sound-packs-design.md): the single source of which
packs a build carries, whether they are offered yet, and each pack's cores (the samples its models play). A build's
manifest sets them in its env, as LOOM_SPLASH_ART:
  LOOM_PACKS       a comma list of pack names (fiber, photo); unset: every pack (Loom-Roman Edition); empty: none
  LOOM_FIBER_LIVE  1 (the default since the owner's listening "done", Fiber Art Task 10): the Fiber Art models offered
                   (the picker, a MIDI CC, a load, the factory kit "Fiber Art"); 0: held back, the pack's numbers play
                   silent and no route reaches them
  LOOM_PHOTO_LIVE  the same for PhotoSynthesis, its own flag (ps P1, Fiber F8): 1 (the default since the owner's
                   listening "done", the ps plan's checkpoint 3, 2026-11-23: ps P9) offered (the picker, a MIDI CC, a
                   load, the factory kit "PhotoSynthesis", named PhotoSynth); 0 held back
tools/gen_packs.py writes the flags as packs.h; tools/gen_samples.py puts the selected packs' cores in the factory set
(the bank entries the installer adds, found by name: dsp/sample.c smp_pack) and their PKC_* enum in samples.h. A pack in
PLACEHOLDER has its cores' names (the enum, the build's name table) but no recordings yet: none of them in a factory set
(a bank, the installer, the site's factory.bin) nor in SMP_KNOWN, their rows empty in the built-in set; it leaves
PLACEHOLDER when tools/prep_pack.py imports them (PhotoSynthesis left it in the ps plan's Task 3b; none is in it now).
The banks the site ships are BANKS, each a named pack set, whatever LOOM_PACKS says (ps P3b, ruling A).
Stdlib only."""
import os
from collections import namedtuple
from pathlib import Path

# a pack's core: its bank entry's name (11 characters at most), the rate the bank keeps it at, its file under
# app/samples/<pack>/ (None: the name, spaces as _, .wav: "fa stitch h" -> fiber/fa_stitch_h.wav, made by
# tools/prep_pack.py from a recording, its source in fiber/SOURCES.md), its loop (None: a one-shot)
CoreSpec = namedtuple("CoreSpec", "name rate file loop", defaults=(None, None))

# the packs in their number order, each with its cores in its enum's order (pack_fiber.c reads them by PKC_*)
PACKS = {
    "fiber": [CoreSpec("fa stitch h", rate=22050), CoreSpec("fa stitch l", rate=22050),    # Fiber Art: models 64..67
              CoreSpec("fa snip a", rate=22050), CoreSpec("fa snip b", rate=22050),
              CoreSpec("fa punch a", rate=22050), CoreSpec("fa punch b", rate=22050),
              CoreSpec("fa click a", rate=22050), CoreSpec("fa click b", rate=22050)],
    "photo": [CoreSpec("ps fp open", rate=22050), CoreSpec("ps fp close", rate=22050),    # PhotoSynthesis: 68..71
              CoreSpec("ps leaf", rate=22050), CoreSpec("ps pop", rate=22050),             # (the ps spec's eight;
              CoreSpec("ps ratchet", rate=22050), CoreSpec("ps stop", rate=22050),         # recorded since P3b)
              CoreSpec("ps crank", rate=22050), CoreSpec("ps zip", rate=22050)],
}
PLACEHOLDER = set()                          # packs whose cores are not imported yet (the docstring: names, no audio)
# the sample banks the site ships (tools/make_pages.py: samples/), each a named pack set (the drums, then these packs'
# cores), the same bytes whatever LOOM_PACKS says. factory.bin is SITE_BANK: what the web installer, the samples page
# and loom_samples.py factory write, for every unit that does not run BeatNick (Deep Hauser, Algol, Loom-Roman); every
# build's SMP_KNOWN holds its packs' names (tools/gen_samples.py), so every build takes it. photo-factory-bank.bin is
# BeatNick's (PhotoSynthesis is BeatNick's alone, the owner 2026-11-17; the ps plan's Task 11 ships it; loom_samples.py
# factory photo-factory-bank.bin), refused by a build without photo (app/samples.c sb_end). (ps P3b, ruling A: one
# factory.bin per build on the site stays open)
BANKS = {"factory.bin": ("fiber",), "photo-factory-bank.bin": ("photo",)}
SITE_BANK = "factory.bin"
LIVE_ENV = {"fiber": ("LOOM_FIBER_LIVE", "1"), "photo": ("LOOM_PHOTO_LIVE", "1")}   # each pack's live flag: env, default
SAMPLE_DIR = Path(__file__).resolve().parents[1] / "app" / "samples"


def selected():
    """the packs this build carries, in PACKS order (env LOOM_PACKS); SystemExit on a name that is not a pack"""
    v = os.environ.get("LOOM_PACKS")
    if v is None:
        return list(PACKS)
    names = [n.strip() for n in v.split(",") if n.strip()]
    bad = [n for n in names if n not in PACKS]
    if bad:
        raise SystemExit(f"LOOM_PACKS: no pack {bad[0]!r} (the packs: {', '.join(PACKS)})")
    return [p for p in PACKS if p in names]


def live(pack):
    """a pack's models offered (LIVE_ENV: its own env flag, 0 or 1, else SystemExit)"""
    k, d = LIVE_ENV[pack]
    v = os.environ.get(k, d)
    if v not in ("0", "1"):
        raise SystemExit(f"{k}: 0 or 1, not {v!r}")
    return v == "1"


def fiber_live():
    """the Fiber Art models offered (env LOOM_FIBER_LIVE, default "1": the owner's listening "done", Task 10)"""
    return live("fiber")


def photo_live():
    """the PhotoSynthesis models offered (env LOOM_PHOTO_LIVE, default "1": the owner's listening "done", ps checkpoint 3,
    2026-11-23; the ps plan's Task 9)"""
    return live("photo")


def sig_pack():
    """the build's signature pack (sig SIG1: the song machine's rhythm track 5 plays it): the one pack the build carries
    and offers, None with none or with both (the Loom-Roman Edition, the default simulator)"""
    on = [p for p in PACKS if p in selected() and live(p)]
    return on[0] if len(on) == 1 else None


def placeholder(pack):
    """a pack whose cores are names only (PLACEHOLDER): no recording, never in a bank"""
    return pack in PLACEHOLDER


def pack_of(spec):
    return next(p for p, cores in PACKS.items() if spec in cores)


def core_file(spec):
    """where a core's recording lives: app/samples/<pack>/, made by tools/prep_pack.py import (its cut and source in
    cuts.toml and SOURCES.md there)"""
    return SAMPLE_DIR / pack_of(spec) / (spec.file or spec.name.replace(" ", "_") + ".wav")


def core_audio(spec):
    """a core's samples at its rate, int16, pre-emphasised as the factory drums (gen_samples.py): its file under
    app/samples/<pack>/ (Fiber Art Task 4 imported the real recordings; the synthetic stand-ins are gone)"""
    import sampleio as sio
    f = core_file(spec)
    if not f.exists():
        raise SystemExit(f"packs: {spec.name!r}: no {f} (tools/prep_pack.py import makes it)")
    sr, x, _ = sio.read_any_wav(f)
    return sio.to_int16(sio.emphasis(sio.resample(x, sr, spec.rate) if sr != spec.rate else x))


def c_name(spec):
    """"fa stitch h" -> PKC_STITCH_H (the pack's two-letter prefix dropped: unique across the packs, asserted below)"""
    return "PKC_" + "_".join(spec.name.split()[1:]).upper()


_ALL = [c_name(c) for cs in PACKS.values() for c in cs]
assert len(set(_ALL)) == len(_ALL), f"packs: two cores share a PKC_* name: {sorted(n for n in _ALL if _ALL.count(n) > 1)}"


def base(pack):
    """a pack's first core's fixed place among every pack's (PACKS order, whatever a build carries: ps P1 fix 1): its
    cores are PKC_* base.. and sample rows SMP_PKROW + base.. in every build, as its model numbers are fixed (Fiber Art
    0..7, PhotoSynthesis 8..15)"""
    n = 0
    for p in PACKS:
        if p == pack:
            return n
        n += len(PACKS[p])
    raise KeyError(pack)


def c_enum(pack):
    """the PKC_* enum's members for a pack's cores at their fixed places (samples.h: tools/gen_samples.py)"""
    return ", ".join(f"{c_name(c)} = {base(pack) + i}" for i, c in enumerate(PACKS[pack]))


# The listening variants (Fiber Art Task 8; Task 10's kit "Fiber Art" consumes the table): two settings per sound, each a
# key's stored bytes as the engine reads them (drumline.h DP_*). knobs: the model's eight (page 1, then page 2; a model
# with fewer has 0 past its last), volume (drumline.c VOL0 76 = 0 dB; the roles' balance, tools/gen_kits.py docstring:
# the kick's first 50 ms is the reference, tools/render_fiber.sh prints each variant's level against it), pan, mode
# (0 one-shot, 1 gated), decay (127: the key's decay off), and optionally the key's filter, ftype (0 off, 1 LP, 2 HP, 3 BP) and cut
# (0..127, 50 Hz .. 20 kHz exponential; default off, 127). "sound" is the listening sheet's name, "variant" A or B.
VARIANTS = {
    "fiber": [
        # sewing (64): rate sync hum click | weight wobble pitch.  A the heavy slow machine (core h, low motor), B the
        # light fast one (core l, higher motor). The hum is held low so it sits under the stitches.
        dict(sound="sewing", variant="A", model=64, knobs=[68, 0, 24, 100, 14, 36, 64, 0], volume=80, pan=44, mode=1, decay=127,
             what="heavy slow machine: ~5 stitches a second, low motor, a slow spin-up"),
        dict(sound="sewing", variant="B", model=64, knobs=[110, 0, 18, 96, 110, 12, 70, 0], volume=85, pan=84, mode=1, decay=127,
             what="light fast machine: ~13 stitches a second, higher motor, a quick spin-up"),
        # scissors (65): speed blade fabric pitch, gated (cutting while held; a tap or a generator's hit: one snip).
        # A slow, deliberate cutting (2.1 snips a second), B fast cutting (9.1 a second).
        dict(sound="snip", variant="A", model=65, knobs=[20, 100, 30, 80, 0, 0, 0, 0], volume=89, pan=44, mode=1, decay=127,
             what="slow, deliberate cutting: silk, a bright blade, pitched up a little, ~2.1 snips a second while held"),
        dict(sound="snip", variant="B", model=65, knobs=[110, 64, 96, 64, 0, 0, 0, 0], volume=90, pan=84, mode=1, decay=127,
             what="fast cutting through denim, a milder blade, ~9 snips a second while held"),
        # punch (66): thud crack ring pitch.  A the heavy, B the sharp.
        dict(sound="punch", variant="A", model=66, knobs=[100, 56, 28, 56, 0, 0, 0, 0], volume=93, pan=44, mode=0, decay=127,
             what="heavy punch: a deep thud, a soft crack, a little ring, pitched down"),
        dict(sound="punch", variant="B", model=66, knobs=[36, 120, 90, 76, 0, 0, 0, 0], volume=92, pan=84, mode=0, decay=127,
             what="sharp punch: a light thud, a hard crack, a long ring, pitched up"),
        # knit (67): rate material pair pitch, gated (knitting while held; a tap: one click or one click-clack).
        # A the wooden pair, B the metal single.
        dict(sound="knit", variant="A", model=67, knobs=[70, 16, 127, 64, 0, 0, 0, 0], volume=102, pan=44, mode=1, decay=127, cut=26, ftype=2,
             what="wooden needles, click-clack pair, knitting while held"),
        dict(sound="knit", variant="B", model=67, knobs=[70, 112, 0, 64, 0, 0, 0, 0], volume=85, pan=84, mode=1, decay=127,
             what="metal needles, a single click, again and again while held"),
    ],
    # PhotoSynthesis (the ps spec section 1's pairs; the ps plan's Task 7, checkpoint 3: tools/render_photo.sh), knobs as
    # pack_photo.c reads them. The owner took every one at checkpoint 3 (2026-11-23); Task 9's kit "PhotoSynthesis"
    # (tools/gen_kits.py, named PhotoSynth) is them
    "photo": [
        # shutter (68): speed mech mirror pitch | drive sync.  A an SLR at 1/60 (band 4: 48), the focal plane, the mirror
        # up, gated: held, the motor-drive burst at 5 fps (drive 48). B a rangefinder at 1/250 (band 2: 26), the leaf, no
        # mirror, +1.5 st, gated too (PS-SH3, the owner 2026-12-08: both shutters burst while held, B held open)
        dict(sound="shutter", variant="A", model=68, knobs=[48, 110, 90, 64, 48, 0, 0, 0], volume=100, pan=44, mode=1, decay=127,
             what="SLR 1/60: mirror slap, the focal plane's open and close 57 ms apart; held, a 4.6 fps motor-drive burst"),
        dict(sound="shutter", variant="B", model=68, knobs=[26, 20, 0, 72, 48, 0, 0, 0], volume=117, pan=84, mode=1, decay=127,
             what="rangefinder 1/250: a light leaf tick, its quieter close 8 ms on, no mirror; held, a 4.9 fps burst of leaf ticks"),
        # flash (69): whine recharge pop fizz | pitch sync.  A a speedlight: the pop, then the whine rising to ~6.7 kHz
        # over a 1.2 s recharge (77). B a flashbulb: whine 0, a big low pop, the fizz and a glass tink, -1.1 st (58)
        dict(sound="flash", variant="A", model=69, knobs=[96, 77, 80, 0, 64, 0, 0, 0], volume=100, pan=44, mode=0, decay=127,
             what="speedlight: the pop, 0.24 s quiet, the recharge whine rising to ~6.7 kHz over 1.2 s"),
        dict(sound="flash", variant="B", model=69, knobs=[0, 77, 100, 90, 58, 0, 0, 0], volume=96, pan=84, mode=0, decay=127,
             what="flashbulb: a softer, lower pop with a fizz and a glass tink, no whine"),
        # advance (70): length rate spring pitch | motor sync.  A the thumb lever: 14 clicks (56) at ~35/s (64), the
        # clack 64 ms after the last. B the motor winder: 9 clicks (21) at 70/s (117), a light clack, the whirr (90),
        # +2.1 st (75)
        dict(sound="advance", variant="A", model=70, knobs=[56, 64, 80, 64, 0, 0, 0, 0], volume=93, pan=44, mode=0, decay=127,
             what="thumb lever: 14 ratchet clicks at ~35 a second, the hand's uneven throw, the cock's clack and a spring tink"),
        dict(sound="advance", variant="B", model=70, knobs=[21, 117, 30, 75, 90, 0, 0, 0], volume=100, pan=84, mode=0, decay=127,
             what="motor winder: 9 even clicks at 70 a second over a gear whirr, a light clack"),
        # rewind (71): rate sync friction release | motor wobble pitch.  A the hand crank at 1.6 turns a second (49),
        # gated (while held), the zip at the release (100). B the motor rewind, synced at 1/16 (40, sync on), its whirr
        # spinning up 0.79 -> 0.93 kHz (motor 85), pitch 0 (the ps ledger's P5 fix 1 carry: +3 would put it at 0.94 ->
        # 1.10 kHz)
        dict(sound="rewind", variant="A", model=71, knobs=[49, 0, 80, 100, 0, 30, 64, 0], volume=96, pan=44, mode=1, decay=127,
             what="hand crank: 1.6 turns a second while held, a rasp a half-turn, the leader's zip at the release"),
        dict(sound="rewind", variant="B", model=71, knobs=[40, 127, 40, 90, 85, 16, 64, 0], volume=90, pan=84, mode=1, decay=127,
             what="motor rewind: synced at 1/16, a whirr spinning up as the roll empties, the zip at the release"),
    ],
}
# each sound's role for the level balance (dB under the kick's first 50 ms, tools/gen_kits.py): the sewing machine is
# a hat-like texture, the snip and the knitting needles percussion, the punch a tom; PhotoSynthesis (the ps spec section
# 5): the shutter a backbeat accent (a rimshot's slot), the flash's pop the same (its whine ~20 dB under it), the
# advance percussion, the rewind a texture. tools/render_photo.sh and tests/host/drumline_test.c t_photo_defaults (+-2 dB)
LEVEL_ROLE_DB = {"sewing": -10.0, "snip": -8.0, "punch": -4.0, "knit": -8.0,
                 "shutter": -6.0, "flash": -6.0, "advance": -8.0, "rewind": -10.0}


def variant_row(v):
    """a variant as tools/render_fiber.c's and render_photo.c's tab line: sound variant model k1..k8 volume pan mode decay
    ftype cut"""
    return [v["sound"], v["variant"], v["model"], *v["knobs"], v["volume"], v["pan"], v["mode"], v["decay"],
            v.get("ftype", 0), v.get("cut", 127)]


if __name__ == "__main__":
    import sys
    a = sys.argv[1:]
    if a in (["variants"], ["variants", "fiber"], ["variants", "photo"]):   # tab lines (render_fiber.c, render_photo.c)
        for v in VARIANTS[a[1] if len(a) > 1 else "fiber"]:
            print("\t".join(str(x) for x in variant_row(v)))
    elif a == ["variants-h", "photo"]:       # the photo variants and their roles as a C table (drumline_test.c t_photo_defaults)
        print("/* generated by tools/packs.py variants-h photo: VARIANTS[\"photo\"], each with its LEVEL_ROLE_DB */")
        print(f"#define PS_NVAR {len(VARIANTS['photo'])}")
        print("static const struct { const char *sound, *variant; int model, k[8], vol, pan, mode, decay, ftype, cut; "
              "float role_db; } PS_VAR[PS_NVAR] = {")
        for v in VARIANTS["photo"]:
            r = variant_row(v)
            print(f'    {{"{r[0]}", "{r[1]}", {r[2]}, {{{", ".join(map(str, r[3:11]))}}}, '
                  f'{", ".join(map(str, r[11:]))}, {LEVEL_ROLE_DB[v["sound"]]:.1f}f}},')
        print("};")
    elif a == ["roles"]:
        for k, d in LEVEL_ROLE_DB.items():
            print(f"{k}\t{d}")
    else:
        raise SystemExit("packs.py variants [fiber|photo] | variants-h photo | roles")
