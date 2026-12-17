#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The host tests' bank images (since Fiber Art Task 3b no tool makes a bank with user samples; these fixtures stand
for the banks units may still hold, and for the break pack the DSP tests attach):
  make_banks.py breaks OUT.bin       the four breaks as factory-marked entries (tests/host/breaks.h: rows 12..15 find
                                     them by name, as a player who installed the pack had them)
  make_banks.py legacy OUT.bin       an old bank: two user samples (kick two, clap two: the drums' WAVs), then the
                                     site's factory set (factory.bin: every build takes it), as tools/loom_samples.py
                                     load made it before Task 3b
  make_banks.py legacybuilt OUT.bin  the same with this build's own factory set (LOOM_PACKS; unset: every pack, the
                                     simulator's: tests/host/factory_test.sh reads each core from its entry)
  make_banks.py nofactory OUT.bin    an old bank of the two user samples alone
  make_banks.py factory OUT.bin      LOOM-8's sounds (loom_samples.py factory_image: the installer's factory.bin)
  make_banks.py factorysyx OUT.syx   their upload's SysEx frames (the host simulator plays them: "upload FILE")
  make_banks.py userentry OUT.syx    an upload's frames whose header lists a user entry beside the factory set (the
                                     FM-1 refuses its commit: app/samples.c sb_end, rc 5)
  make_banks.py strangename OUT.syx  the factory set and a factory-marked entry of a name no factory list has (a user
                                     sample flagged as the set's: sb_end refuses it too, rc 5, Fiber Art Task 4)
  make_banks.py allpacks OUT.syx     the factory set with every pack's cores, whatever LOOM_PACKS says (the default
                                     simulator takes it: tests/scenarios/live/allpacks_bank.xy)
  make_banks.py photobank OUT.syx    BeatNick's bank, photo-factory-bank.bin (tools/packs.py BANKS: the drums and the
                                     photo cores; ps P3b): taken where photo is built, refused elsewhere (sb_end, rc 5)
The others hold the site's factory set (loom_samples.py factory_image: tools/packs.py BANKS factory.bin, the same in
every build), so each build's scenarios read them alike.
Run from the tree's root (tests/run_tests.sh); build/gen/wav (gen_samples.py) first."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gen_samples  # noqa: E402
import loom_samples as ls  # noqa: E402
import sampleio as sio  # noqa: E402


def user(name, wav, root, rate):
    """a user sample as loom_samples.py load stored one: mono, resampled, pre-emphasised, normalised"""
    sr, x, _ = sio.read_any_wav(wav)
    return (name, sio.to_int16(sio.emphasis(sio.resample(x, sr, rate))), root, None, 0, rate, 0)


def two_users():
    w = ROOT / "build" / "gen" / "wav"
    return [user("kick two", w / "kick.wav", 60, 16000), user("clap two", w / "clap.wav", 57, 22050)]


def breaks():
    out = []
    for name, f, rate, bars in gen_samples.RECORDINGS:
        sr, x, loop = sio.read_any_wav(gen_samples.SAMPLE_DIR / f)   # (as loom_samples.py load stored it: its
        if loop:                                                        # WAV's loop kept, at the new rate)
            loop = (int(loop[0] * rate / sr), int((loop[1] + 1) * rate / sr))
        out.append((name, sio.to_int16(sio.emphasis(sio.resample(x, sr, rate))), gen_samples.BREAK_ROOT, loop, bars,
                    rate, sio.E_FACTORY))
    return out


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("breaks", "legacy", "nofactory", "userentry", "strangename",
                                                         "allpacks", "factory", "factorysyx", "photobank",
                                                         "legacybuilt"):
        sys.exit(__doc__)
    what, out = sys.argv[1], Path(sys.argv[2])
    if what == "breaks":
        img = sio.user_bank(breaks())
    elif what == "legacy":
        img = sio.user_bank(two_users() + gen_samples.bank_set())
    elif what == "legacybuilt":
        img = sio.user_bank(two_users() + gen_samples.factory_set())
    elif what == "factory":
        img = ls.factory_image()
    elif what in ("factorysyx", "photobank"):
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(ls.syx_of(ls.factory_image("photo-factory-bank.bin" if what == "photobank" else "factory.bin")))
        return
    elif what in ("strangename", "allpacks"):
        if what == "allpacks":
            os.environ.pop("LOOM_PACKS", None)       # (tools/packs.py selected(): unset = every pack)
            fs = gen_samples.factory_set()
        else:
            fs = gen_samples.bank_set() + [two_users()[0][:6] + (sio.E_FACTORY,)]
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(ls.syx_of(sio.user_bank(fs)))
        return
    elif what == "nofactory":
        img = sio.user_bank(two_users())
    else:
        img = sio.user_bank(two_users()[:1] + gen_samples.bank_set())
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(ls.syx_of(img))
        return
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(img)


if __name__ == "__main__":
    main()
