#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's factory samples: the factory set (the bank entries the installer adds: the FM-1 plays them from there since
0.8) and the factory rows (the sample knob's first 16 values, which projects store as numbers).
  - rows 0..3: 9W9's 909 drums (app/samples/909_*, tools/prep_909.py), the kits' sample keys; in the factory set.
  - rows 4..11: sweep, piano, upright, strings, brass, flute, orch hit, vinyl: out of the factory set since Fiber Art
    Task 2 (no kit or preset used them after cut 1). Their numbers and names stay (projects name samples by number),
    empty: they play nothing (dsp/sample.c resolves no bank entry for them, not even one of their name) and no picker
    offers them (sample.h smp_hidden). Their recordings (app/samples/, tools/prep_recordings.py: VSCO 2 CE, CC0) stay in
    the tree for now (LICENSING.md).
  - rows 12..15: the four breaks' places (app/samples/: the gone slice engine's), empty since 0.7, with no install
    route since 0.12; hidden too. The WAVs stay for the host DSP tests' bank (tests/host/make_banks.py breaks,
    tests/host/breaks.h).
  - the selected sound packs' cores (tools/packs.py, env LOOM_PACKS: the single source of their names): in the factory
    set after the drums; a pack's model finds its core by name (dsp/sample.c smp_pack, samples.h PKC_*). The kit's
    sample model offers them too (rows SMP_PKROW.., sample.h), once their pack is live (SMP_PKLIVE0, SMP_NPACK_LIVE:
    each pack's own flag, env LOOM_FIBER_LIVE / LOOM_PHOTO_LIVE, tools/packs.py). A placeholder pack's cores (packs.py
    PLACEHOLDER: PhotoSynthesis until the ps plan's Task 3b; none now) are names only: in the enum and the name table,
    empty in the built-in set, in no factory set (no bank, no installer, no site's factory.bin) and not in SMP_KNOWN.
  - the site's banks (packs.py BANKS, ps P3b ruling A): each a named pack set, not the build's: factory.bin (the
    drums + Fiber Art: every unit but BeatNick's) and photo-factory-bank.bin (the drums + PhotoSynthesis: BeatNick's).
    SMP_KNOWN (the names sb_end takes) is the site bank's packs' and the build's own: photo's only where it is built.
No user samples since Fiber Art Task 3b (owner, 2026-11-04): the bank holds this set alone (at most sampleio.NFENT
entries, 28).
Each at its own rate, IMA ADPCM with a checkpoint every 128 samples (tools/sampleio.py), into a header the firmware
compiles in (dsp/sample.c). Deterministic: the same bytes every run.

  gen_samples.py OUT.h [WAVDIR]      WAVDIR: also each sample of the set as a 16-bit WAV (to listen to)
  gen_samples.py --factory-bank OUT.bin   the factory set as a bank image, its entries marked as the factory set's
                                     (the installer and the samples page write it to the FM-1's bank)

Since 0.8 the FM-1's build leaves the factory set out of the image (for Bluetooth): its rows and cores are empty there
and play the bank's entries of the factory set, the same bytes (sampleio.ima_encode); the host simulator, the DSP
tests and the emulator keep it built in (SMP_FACT_BUILTIN, dsp/sample.c).
"""
import math
import struct
import sys
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sampleio as sio  # noqa: E402
import packs  # noqa: E402

SR = sio.RATE
TWO_PI = 2.0 * math.pi


class Rng:
    """a small LCG: the same noise everywhere"""
    def __init__(self, seed):
        self.s = seed & 0xFFFFFFFF

    def __call__(self):
        self.s = (self.s * 1664525 + 1013904223) & 0xFFFFFFFF
        return (self.s / 2147483648.0) - 1.0


def onepole(x, hz, hp=False, sr=SR):
    a = 1.0 - math.exp(-TWO_PI * hz / sr)
    y, out = 0.0, []
    for v in x:
        y += a * (v - y)
        out.append(v - y if hp else y)
    return out


def bandpass(x, hz_of, q, sr=SR):
    """a state-variable band-pass whose centre may move (hz_of: index -> Hz)"""
    lo = bp = 0.0
    out = []
    for i, v in enumerate(x):
        f = 2.0 * math.sin(math.pi * min(hz_of(i), sr * 0.24) / sr)
        hp = v - lo - bp / q
        bp += f * hp
        lo += f * bp
        out.append(bp)
    return out


BREAK_ROOT = 53                                      # F3, the lowest key: slice 1

# the drums first (their places in the bank as the made ones had: projects name samples by number): renders of 9W9
# by athousanddetails, the TR-909 model (GPL-3.0), cut where they fall silent (tools/prep_909.py); the kick, snare and
# clap MPL-2.0 by his permission, the hat (ER-99's sample) GPL-3.0, in the bank and the emulator only, never the
# firmware image (LICENSING.md): name, file, rate
DRUMS = [("kick", "909_kick.wav", 16000), ("snare", "909_snare.wav", 22050), ("hat", "909_hat.wav", 22050),
         ("clap", "909_clap.wav", 22050)]
# the rows after the drums that left the factory set (Fiber Art Task 2): their numbers and names kept, empty
GONE = ["sweep", "piano", "upright", "strings", "brass", "flute", "orch hit", "vinyl"]
# recordings (app/samples/: one bar each as labelled, mono, cut from the source loops), after the gone rows: name,
# file, rate the user bank keeps it at, bars. Not in the image since 0.7: their places stay (projects name samples by
# number) as empty rows, which no picker offers since 0.12 (no install route: the slice engine is gone; a bank entry of
# the name would still fill one, dsp/sample.c) (a break: the slice engine played it at the song's tempo, slice 1 on
# BREAK_ROOT; choke is labelled 69 BPM but is a half-time beat at 138, so its cut holds two bars). The breaks:
# free loops posted on Reddit by u/FCTRYBEATS, their words "You have my full permission to use these loops in commercial
# or personal projects" (LICENSING.md has the source)
RECORDINGS = [("classic", "classic.wav", 16000, 1), ("heat", "heat.wav", 16000, 1), ("choke", "choke.wav", 16000, 2),
              ("ecstasy", "ecstasy.wav", 16000, 1)]
BUDGET = 100 * 1024                                  # B: the host image's room for the factory set
SAMPLE_DIR = Path(__file__).resolve().parents[1] / "app" / "samples"


def names():
    """the factory rows' names, in their order (16: the numbers projects store)"""
    return [d[0] for d in DRUMS] + GONE + [r[0] for r in RECORDINGS]


def build():
    """the drums (rows 0..3): (name, int16 samples, root, loop, bars, rate)"""
    out = []
    for name, f, rate in DRUMS:
        sr, x, _ = sio.read_any_wav(SAMPLE_DIR / f)
        out.append((name, sio.to_int16(sio.emphasis(sio.resample(x, sr, rate) if sr != rate else x)), 60, None, 0,
                    rate))
    return out


def cores(bank=False, sel=None):
    """the packs' cores (sel; None: the build's, tools/packs.py selected()), in enum order: (name, int16 samples, root,
    loop, bars, rate); a placeholder pack's with no samples (bank: left out, as a bank must never hold one)"""
    sel = packs.selected() if sel is None else [p for p in packs.PACKS if p in sel]
    return [(c.name, [] if packs.placeholder(p) else packs.core_audio(c), 60, c.loop, 0, c.rate)
            for p in sel if not (bank and packs.placeholder(p)) for c in packs.PACKS[p]]


def factory_set(sel=None):
    """the factory set (the drums, then the packs' cores: sel's, None the build's; a placeholder pack's none) as
    sampleio.user_bank's samples, marked as the factory set's; at most sio.NFENT entries (sample.h SMP_NFENT)"""
    out = [(name, s, root, loop, bars, rate, sio.E_FACTORY)
           for name, s, root, loop, bars, rate in build() + cores(True, sel)]
    assert len(out) <= sio.NFENT, f"the factory set: {len(out)} entries, the bank keeps {sio.NFENT} (SMP_NFENT)"
    return out


def bank_set(name=packs.SITE_BANK):
    """a site bank's set (packs.BANKS: factory.bin the site's, every unit but BeatNick's; photo-factory-bank.bin
    BeatNick's), whatever LOOM_PACKS says"""
    return factory_set(packs.BANKS[name])


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--factory-bank":
        fs = factory_set()
        img = sio.user_bank(fs)
        Path(sys.argv[2]).parent.mkdir(parents=True, exist_ok=True)
        Path(sys.argv[2]).write_bytes(img)
        print(f"factory bank: {len(fs)} samples, {sio.bank_used(img)} B")
        return
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    drums, pk = build(), cores()
    adp_all, ck_all, rows, at = bytearray(), [], [], []
    for name, s, root, loop, bars, rate in drums + pk:
        if len(name) >= sio.NAME_LEN:
            sys.exit(f"gen_samples: {name!r}: a bank entry's name holds {sio.NAME_LEN - 1} characters")
        adp, ck = sio.ima_encode(s) if len(s) else (b"", [])   # (a placeholder core: an empty row)
        ls, le = loop if loop else (0, 0)
        at.append((name, len(adp_all), len(ck_all), len(s), ls, le, root, bars, rate))
        adp_all += adp
        ck_all += ck
    rows = at[:len(drums)]
    rows += [(name, 0, 0, 0, 0, 0, 60, 0, SR) for name in GONE]     # out of the set: empty, no entry found for them
    for name, _, rate, bars in RECORDINGS:          # the breaks' places: empty (n 0), found in the user bank by name
        rows.append((name, 0, 0, 0, 0, 0, BREAK_ROOT, bars, rate))
    total = len(adp_all) + 4 * len(ck_all)
    if total > BUDGET:
        sys.exit(f"gen_samples: {total} B, over the {BUDGET // 1024} KB the factory set may take (the host image's room)")
    sel = [p for p in packs.selected() if packs.PACKS[p]]
    # each pack's cores at its fixed block (packs.base: PACKS order, every build alike, ps P1 fix 1): a stored sample
    # row is the same core in every build. Up to the last selected pack's block; a pack not built leaves its block
    # empty (no name: no bank entry has one, sample.c names an empty entry "?"; n 0)
    npk = packs.base(sel[-1]) + len(packs.PACKS[sel[-1]]) if sel else 0
    pk_at, slots = list(at[len(drums):]), []
    for p in packs.PACKS:
        if len(slots) >= npk:
            break
        for _ in packs.PACKS[p]:
            slots.append(pk_at.pop(0) if p in sel else ("", 0, 0, 0, 0, 0, 60, 0, SR))
    assert not pk_at and len(slots) == npk
    first, live = 0, []                             # the live packs' cores: contiguous blocks (two packs)
    for p in sel:
        if packs.live(p):
            if not live:
                first = packs.base(p)
            elif packs.base(p) != first + len(live):
                sys.exit(f"gen_samples: the live packs' cores are not contiguous ({sel})")
            live += packs.PACKS[p]
    lines = ["/* generated by tools/gen_samples.py: LOOM-8's factory samples: the drums' rows (0..3), the gone rows (4..11)",
             " * and the breaks' (12..15) empty, n 0; the selected packs' cores (tools/packs.py) by their PKC_* number. IMA",
             f" * ADPCM each at its rate, a checkpoint every {sio.BLK} samples; {len(adp_all)} B of ADPCM + "
             f"{4 * len(ck_all)} B of checkpoints */",
             "#pragma once",
             f"#define SMP_NFACT {len(rows)}",
             f"#define SMP_FACT_NBUILT {len(drums)}   /* the factory set's rows (the drums: sample.h SMP_FACT_NSET) */",
             f"#define SMP_FACT_BREAK {[r[0] for r in rows].index(RECORDINGS[0][0])}   /* the first break: the slice "
             "engine's sample */",
             f"/* the packs' cores (packs: {', '.join(sel) or 'none'}): smp_pack(PKC_*), the bank's factory entry of the "
             "name; each pack's at its fixed block (tools/packs.py base), SMP_NPACK the last built block's end */",
             "enum { " + "".join(packs.c_enum(p) + ", " for p in sel) + f"SMP_NPACK = {npk} }};",
             "/* the cores the kit's sample model offers (rows SMP_PKROW + SMP_PKLIVE0 .., dsp/sample.h): the live packs'",
             " * (each pack's own flag, env LOOM_FIBER_LIVE / LOOM_PHOTO_LIVE, tools/packs.py: the owner's listening done),",
             " * contiguous blocks; none live: 0, 0 */",
             f"#define SMP_PKLIVE0 {first}",
             f"#define SMP_NPACK_LIVE {len(live)}",
             "#ifndef SMP_PKC_ONLY                 /* (a unit that wants the enum alone) */",
             "#if SMP_FACT_BUILTIN                /* (dsp/sample.c: the host and the emulator) */",
             f"static const uint8_t SMP_FACT_ADP[{len(adp_all)}] = {{"]
    for i in range(0, len(adp_all), 24):
        lines.append("    " + ", ".join(str(b) for b in adp_all[i:i + 24]) + ",")
    lines.append("};")
    lines.append(f"static const uint32_t SMP_FACT_CK[{len(ck_all)}] = {{")
    for i in range(0, len(ck_all), 8):
        lines.append("    " + ", ".join(f"0x{c:08X}u" for c in ck_all[i:i + 8]) + ",")
    lines.append("};")
    lines.append("/* the cores' data: ADPCM offset, checkpoint index, samples, loop start, loop end (0: none), rate */")
    lines.append("static const struct { uint32_t adp, ck, n, ls, le; uint16_t rate; } "
                 f"SMP_PACK_AT[{max(1, npk)}] = {{")
    for name, a, c, n, ls, le, root, bars, rate in slots:
        lines.append(f"    {{{a}u, {c}u, {n}u, {ls}u, {le}u, {rate}}},   /* {name or '(a pack not built)'} */")
    if not npk:
        lines.append("    {0u, 0u, 0u, 0u, 0u, 0},")
    lines.append("};")
    lines.append("#endif")
    lines.append("/* name, ADPCM offset, checkpoint index, samples, loop start, loop end (0: none), root, bars (0: "
                 "not a loop of bars), rate */")
    lines.append("static const struct { const char *name; uint32_t adp, ck, n, ls, le; uint8_t root, bars; "
                 "uint16_t rate; } SMP_FACT[SMP_NFACT] = {")
    for name, a, c, n, ls, le, root, bars, rate in rows:
        lines.append(f'    {{"{name}", {a}u, {c}u, {n}u, {ls}u, {le}u, {root}, {bars}, {rate}}},')
    lines.append("};")
    lines.append("/* the cores' bank entry names, by PKC_* */")
    lines.append(f"static const char SMP_PACK[{max(1, npk)}][SMP_NAME] = {{" +
                 (", ".join(f'"{s[0]}"' for s in slots) if npk else '""') + "};")
    site = packs.BANKS[packs.SITE_BANK]             # (ps P3b ruling A: every build takes the site's factory.bin)
    known = [c.name for p in packs.PACKS if not packs.placeholder(p) and (p in site or p in packs.selected())
             for c in packs.PACKS[p]]
    lines.append("/* the cores' names a factory entry may have (app/samples.c sb_end: one of another name is refused):")
    lines.append(" * the site's factory.bin's packs' (tools/packs.py BANKS: every build takes it) and this build's own;")
    lines.append(" * a placeholder pack's none (tools/packs.py PLACEHOLDER: no bank holds them) */")
    lines.append(f"#define SMP_NKNOWN {len(known)}")
    lines.append(f"static const char SMP_KNOWN[{max(1, len(known))}][SMP_NAME] = {{" +
                 (", ".join(f'"{n}"' for n in known) if known else '""') + "};")
    lines.append("#endif")
    Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
    Path(sys.argv[1]).write_text("\n".join(lines) + "\n")
    if len(sys.argv) > 2:
        d = Path(sys.argv[2])
        d.mkdir(parents=True, exist_ok=True)
        for name, s, root, loop, bars, rate in drums + pk:
            if not len(s):                          # (a placeholder core: no WAV)
                continue
            with wave.open(str(d / f"{name}.wav"), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(rate)
                w.writeframes(struct.pack("<%dh" % len(s), *s))
    print(f"samples: {len(rows)} rows, {npk} cores, {total} B")


if __name__ == "__main__":
    main()
