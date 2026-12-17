#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""PhotoSynthesis's reference recordings for the listening A/Bs (the ps plan's Task 7, owner checkpoint 3: "A/B vs the
reference recording at matched settings"): an excerpt of each, beside the recipe's render at the recording's settings
(tools/render_photo.c, the ref_*_recipe files, centred: pan 64, ps P7 fix 1). Each excerpt at the same peak as its
recipe's render, so the two are heard at one level and in one place; 44.1 kHz 16-bit stereo (the recording's mono on both
sides).

  python3 -I tools/photo_refs.py INCOMING OUTDIR

INCOMING: samples/photo/incoming, outside the tree (untrusted downloads, read only: each file checked against its
JSON's sha256 first; ffmpeg decodes the MP3s). OUTDIR: the listening folder, its ref_*_recipe WAVs rendered already.
The positions are the samples doc's (docs/superpowers/specs/2026-11-17-photosynthesis-samples.md). Two excerpts are
CC BY 4.0 (alexdarek 721024, isaacburkevideo 649339): LISTEN.md credits them. Stdlib only (ffmpeg on PATH)."""
import array
import hashlib
import json
import math
import subprocess
import sys
import wave
from pathlib import Path

SR = 44100
# (out name, file under INCOMING, start s, end s, the recipe render whose peak it takes, what)
REFS = [
    ("ref_shutter_slr_1_60_516489", "fp_open/freesound_516489.mp3", 10.55, 11.10, "ref_shutter_recipe_1_60",
     "khenshom 516489 (CC0): the cores' own SLR at its labelled 1/60"),
    ("ref_shutter_slr_1s_516489", "fp_open/freesound_516489.mp3", 23.60, 24.85, "ref_shutter_recipe_1s",
     "khenshom 516489 (CC0): the 1 s exposure the fp cores are cut from"),
    ("ref_leaf_170139", "leaf/freesound_170139.mp3", 18.35, 18.95, "ref_leaf_recipe_1_2",
     "jgrzinich 170139 (CC0) take 4: a Yashica Electro 35's leaf shutter, open and close ~0.4 s apart"),
    ("ref_flash_148267", "ps_pop/freesound_148267.mp3", 6.15, 11.15, "ref_flash_recipe",
     "satanicupsman 148267 (CC0): an Achiever 260AF fired, then its recharge whine (the pop core's own take)"),
    ("ref_advance_170139", "ref_lever_wind/freesound_170139.mp3", 0.95, 1.55, "ref_advance_recipe_A_14clicks",
     "jgrzinich 170139 (CC0) take 1: a Pentax Spotmatic's lever wind (14 clicks, the 1413.5 ms event, the clack)"),
    ("ref_crank_588609", "ps_crank/freesound_588609.mp3", 127.5, 131.5, "ref_crank_recipe",
     "kulmajaba 588609 (CC0): a Canonet's rewind crank, empty (very faint: raised ~30 dB here, its hiss with it)"),
    ("ref_crank_721024", "ps_crank/freesound_721024.mp3", 32.55, 36.05, "ref_crank_recipe",
     "alexdarek 721024 (CC BY 4.0): the 1903 knob wind the crank core is cut from, three strokes"),
    ("ref_motor_rewind_14117", "ps_zip/freesound_14117.mp3", 3.5, 5.8, "ref_motor_rewind_recipe",
     "adcbicycle 14117 (CC0): a compact camera's motor rewind (0.78 -> 0.92 kHz) and its stop"),
    ("ref_zip_649339", "ps_zip/freesound_649339.mp3", 0.3, 1.3, "ref_zip_recipe",
     "isaacburkevideo 649339 (CC BY 4.0): a Canon AE-1's rewind flick (the zip's timbral target)"),
]


def load(inc, rel):
    f = Path(inc) / rel
    j = json.loads(f.with_suffix(".json").read_text(encoding="utf-8"))
    if hashlib.sha256(f.read_bytes()).hexdigest() != j["downloaded_sha256"]:
        raise SystemExit(f"{rel}: sha256 differs from its JSON")
    raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", str(f), "-ac", "1", "-ar", str(SR), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    a = array.array("h")
    a.frombytes(raw)
    return a


def peak_of_wav(p):
    with wave.open(str(p), "rb") as w:
        a = array.array("h")
        a.frombytes(w.readframes(w.getnframes()))
    return max(abs(v) for v in a) or 1


def main():
    if len(sys.argv) != 3:
        raise SystemExit("photo_refs.py INCOMING OUTDIR")
    inc, out = sys.argv[1], Path(sys.argv[2])
    cache = {}
    for name, rel, s0, s1, recipe, what in REFS:
        if rel not in cache:
            cache[rel] = load(inc, rel)
        x = cache[rel][int(s0 * SR):int(s1 * SR)]
        fade = int(0.005 * SR)
        g = peak_of_wav(out / f"{recipe}.wav") / max(max(abs(v) for v in x), 1)
        y = array.array("h")
        for i, v in enumerate(x):
            e = min(1.0, i / fade, (len(x) - 1 - i) / fade)
            s = max(-32767, min(32767, int(round(v * g * e))))
            y.extend((s, s))
        with wave.open(str(out / f"{name}.wav"), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(SR)
            w.writeframes(y.tobytes())
        print(f"{name}: {s1 - s0:.2f} s of {rel} at {20 * math.log10(g):+.1f} dB (the peak of {recipe}): {what}")


if __name__ == "__main__":
    main()
