#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""PhotoSynthesis's eight cores (the ps plan's Task 3b), cut from the round-1 downloads by tools/prep_pack.py: the
cuts of docs/superpowers/specs/2026-11-17-photosynthesis-samples.md (section 1), each placed again on its onset as
this run decodes the source (the doc's ms are on ffmpeg's timeline; another decoder can shift them by up to ~26 ms),
plus the synthesized zip (tools/synth_zip.py) and the recorded zip's cut kept as the A/B for checkpoint 3.

  python3 -I tools/photo_cores.py onsets INCOMING           each cut's onset found again, against the doc's
  python3 -I tools/photo_cores.py import INCOMING [DIR]     the cores into DIR (app/samples/photo/), via prep_pack.py
  python3 -I tools/photo_cores.py ab INCOMING DIR           the 649339 zip's cut (CC BY 4.0, not a core) into DIR
  python3 -I tools/photo_cores.py zip DIR                   the synthesized zip alone (no download needed)

The noise floors (as Fiber's punch b and click b): a cut whose tail is the recording's floor has it gated out
(prep_pack.py --gate-db, 10 ms): the fp open's (the exposure's escapement buzz, which runs on past the cut at the
tail's level: -40 dB) and the ratchet's (the click falls to the floor, -70..-74 dBFS, about 10 ms after its onset and
stays there until the next click: about -40 dB under the core's peak, so -36 dB, Fiber's click b's gate). The fp close,
leaf, pop and stop end on their own decay, which the fade-out ends. The crank is cut inside the stroke (the rasp runs
on past the cut at the tail's level for about 70 ms): its tail is body, and its 20 ms fade-out ends it.

INCOMING: samples/photo/incoming, outside the tree: untrusted downloads, read only, never in the
tree; each file is checked against its JSON's downloaded_sha256 before it is read. The onset: the source decoded by
ffmpeg (prep_pack.read_source), a 2-pole 200 Hz high-pass (2 kHz for the ratchet's click), 0.5 ms RMS frames; in
+-WIN_MS of the doc's onset, the first frame within RISE_DB (or the cut's own "rise": the fp open's release step, 19
dB under it, 41 ms before, must not count) of the window's loudest that rose 10 dB over 2 ms; the onset is that
frame's end (as the doc's ons.py). The frames lie on a grid from the window's start, so the found onset is the doc's
plus whole 0.5 ms frames: one frame for seven of the cuts (the detector's resolution: no decoder shift), four for the
stop (the doc's onset is 2 ms early). The cut then starts PRE ms before it (the doc's pre-roll). A found onset
more than TOL_MS from the doc's is refused (look again: the doc's positions no longer hold). Stdlib only: run it with
the system python3 (no numpy), as the tree's cores were made. sampleio.resample takes numpy when it can import it,
and then the recorded cores' bytes differ slightly. The synthesized zip is made at its core's rate and is not
resampled, so its bytes are the same under any Python."""
import hashlib
import json
import math
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import prep_pack  # noqa: E402

TOOLS = Path(__file__).resolve().parent
CHECKED = "2026-11-17"        # (each licence read on its item's page: the round-1 sourcing, the samples doc)
WIN_MS, RISE_DB, TOL_MS = 12.0, 20.0, 3.0

# the cuts (the samples doc's section 1): the doc's onset (ms on ffmpeg's timeline; the search's centre), the pre-roll
# kept before the found onset (the doc's cut start to its onset), the length, the fades, the high-pass the onset is
# found after, a floor's gate; the provenance as prep_pack.py import takes it
CUTS = [
    dict(core="ps fp open", src="fp_open/freesound_516489.mp3", onset=23666.0, pre=4.0, ms=128.0, fade_in=3.0, fade=3.0,
         gate=-40.0, rise=12.0, id="516489", author="khenshom", licence="CC0",
         note="the open half of the 1 s exposure (the curtains fully apart; the -48 dB release step 41 ms before it "
              "left out), a 4 ms pre-roll; an unnamed old mechanical SLR; the exposure's escapement buzz after it "
              "gated out (it runs on past the cut at the cut's own tail level, so it is the floor, not the body)"),
    dict(core="ps fp close", src="fp_close/freesound_516489.mp3", onset=24660.0, pre=5.0, ms=120.0, fade_in=3.0,
         fade=30.0, id="516489", author="khenshom", licence="CC0",
         note="the close half of the same 1 s exposure (its loudest transient 16-18 ms after the onset)"),
    dict(core="ps leaf", src="leaf/freesound_170139.mp3", onset=18406.5, pre=4.5, ms=48.0, fade_in=3.0, fade=15.0,
         id="170139", author="jgrzinich", licence="CC0",
         note="take 4, a Yashica Electro 35 (an electronic leaf shutter); the -27 dB button travel before it left out"),
    dict(core="ps pop", src="ps_pop/freesound_148267.mp3", onset=6250.9, pre=0.9, ms=40.0, fade_in=0.3, fade=10.0,
         id="148267", author="satanicupsman", licence="CC0",
         note="one discharge of an Achiever 260AF fired off-camera: the pop alone, ending before the secondary tick "
              "143-184 ms later; the whine (0.58-0.75 s later) not in it"),
    dict(core="ps ratchet", src="ref_lever_wind/freesound_170139.mp3", onset=1293.4, pre=1.0, ms=21.0, fade_in=0.5,
         fade=5.0, hp=2000.0, gate=-36.0, id="170139", author="jgrzinich", licence="CC0",
         note="one click of take 1's lever wind, a Pentax Spotmatic (the 12th of its 14; the cut ends before the next "
              "click, 22-28 ms on); the recording's floor after the click (from about 10 ms in, about -40 dB under "
              "its peak) gated out at -36 dB, as Fiber's click b"),
    dict(core="ps stop", src="ps_stop/freesound_676375.mp3", onset=1061.9, pre=1.0, ms=70.1, fade_in=0.5, fade=10.0,
         id="676375", author="drewtait", licence="CC0",
         note="the lever's end-of-stroke clack, a Minolta XG-1; the cut starts 1 ms before the found onset, as the "
              "doc's rule (the friction swell before it is loud and left out); the doc's onset is 2 ms early (the "
              "clack rises at 1063.0-1063.5)"),
    dict(core="ps crank", src="ps_crank/freesound_721024.mp3", onset=34000.0, pre=60.0, ms=190.0, fade_in=3.0, fade=20.0, rise=8.0,
         id="721024", author="alexdarek", licence="CC-BY",
         attribution="\"Ansco Co. Binghamton N.Y. Vintage Camera - produced in 1903\" by alexdarek "
                     "(https://freesound.org/s/721024/), CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/); "
                     "cut, resampled and ADPCM-encoded for LOOM-8",
         note="one half-turn of a 1903 Ansco roll-film camera's winding knob (contact mic): the rasp swell, the "
              "detent tick 60 ms in, the decay; a knob wind, not a 35 mm rewind crank"),
]
# the recorded zip (CC BY 4.0): the synthesized zip's timbral target and its A/B at checkpoint 3, not a core
AB_ZIP = dict(core="ps zip", src="ps_zip/freesound_649339.mp3", onset=573.5, pre=8.5, ms=95.0, fade_in=5.0, fade=30.0,
              id="649339", author="isaacburkevideo", licence="CC-BY",
              attribution="\"analog camera shutter rewind.wav\" by isaacburkevideo (https://freesound.org/s/649339/), "
                          "CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/); cut, resampled and "
                          "ADPCM-encoded for LOOM-8",
              note="the A/B for the synthesized zip (checkpoint 3): a Canon AE-1 rewind's flick, three sub-impacts "
                   "(0, +12, +22 ms); its identity inferred from measurement, not by ear")


def fail(msg):
    sys.stderr.write(f"photo_cores: {msg}\n")
    sys.exit(1)


def meta(inc, c):
    """the source's JSON (provenance), its bytes checked against downloaded_sha256"""
    f = Path(inc) / c["src"]
    j = json.loads(f.with_suffix(".json").read_text(encoding="utf-8"))
    got = hashlib.sha256(f.read_bytes()).hexdigest()
    if got != j["downloaded_sha256"]:
        fail(f"{c['src']}: sha256 {got} is not its JSON's {j['downloaded_sha256']}")
    return f, j


def highpass(x, sr, hz):
    """a 2-pole Butterworth high-pass (RBJ biquad, Q 0.7071), run forward"""
    w = 2.0 * math.pi * hz / sr
    al = math.sin(w) / (2.0 * 0.7071067811865476)
    cw = math.cos(w)
    b0, b1, b2 = (1 + cw) / 2, -(1 + cw), (1 + cw) / 2
    a0, a1, a2 = 1 + al, -2 * cw, 1 - al
    b0, b1, b2, a1, a2 = b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0
    y, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
    for v in x:
        o = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, v, y1, o
        y.append(o)
    return y


def find_onset(sr, x, ref_ms, hp=200.0, rise=RISE_DB):
    """the onset (ms) near ref_ms: see the docstring (rise: RISE_DB, or a cut's own); None when no frame qualifies"""
    a = int((ref_ms - WIN_MS - 10.0) * sr / 1000.0)
    b = min(len(x), int((ref_ms + WIN_MS) * sr / 1000.0))
    h = highpass([0.0] * max(0, -a) + list(x[max(0, a):b]), sr, hp)   # (before a core's start: silence)
    fl = max(1, int(sr / 2000))
    e = []
    for i in range(0, len(h) - fl + 1, fl):
        s = h[i:i + fl]
        e.append(10.0 * math.log10(sum(v * v for v in s) / fl + 1e-18))
    lo = int(10.0 * 2)                                  # (the 10 ms before the window: the rise's history only)
    top = max(e[lo:])
    for i in range(max(lo, 4), len(e)):
        if e[i] >= top - rise and e[i] - e[i - 4] >= 10.0:
            return 1000.0 * (a + (i + 1) * fl) / sr
    return None


def onsets(inc, cuts, strict=True):
    out, bad = [], []
    for c in cuts:
        f, _ = meta(inc, c)
        sr, x = prep_pack.read_source(f)
        got = find_onset(sr, x, c["onset"], c.get("hp", 200.0), c.get("rise", RISE_DB))
        if got is None or abs(got - c["onset"]) > TOL_MS:
            bad.append(f"{c['core']}: the onset near {c['onset']} ms is at {got} ms (more than {TOL_MS} ms off: "
                       "look again)")
        out.append((c, got))
    if bad and strict:
        fail("; ".join(bad))
    return out


def prep(args):
    return subprocess.run([sys.executable, "-I", str(TOOLS / "prep_pack.py"), *args], capture_output=True, text=True)


def do_import(inc, d, cuts):
    for c, got in onsets(inc, cuts):
        f, j = meta(inc, c)
        start = round(got - c["pre"], 1) / 1000.0
        end = round(got - c["pre"] + c["ms"], 1) / 1000.0
        args = ["import", "--pack", "photo", "--core", c["core"], "--src", str(f), "--start", f"{start:.4f}",
                "--end", f"{end:.4f}", "--fade-in-ms", str(c["fade_in"]), "--fade-ms", str(c["fade"]),
                "--licence", c["licence"], "--source", j["page"], "--author", c["author"], "--checked", CHECKED,
                "--id", c["id"], "--title", j["title"], "--sha256",
                "--note", f"onset {got:.1f} ms (the doc's {c['onset']:g}); " + c["note"], "--dir", str(d)]
        if c.get("attribution"):
            args += ["--attribution", c["attribution"]]
        if "gate" in c:
            args += ["--gate-db", str(c["gate"]), "--gate-ms", "10"]
        r = prep(args)
        if r.returncode:
            fail(f"{c['core']}: {r.stderr.strip()}")
        print(r.stdout.strip())


def do_zip(d):
    """the synthesized zip (tools/synth_zip.py, its fixed seed) as the core, through prep_pack.py like the others"""
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        src = Path(t) / "synth_zip.wav"
        r = subprocess.run([sys.executable, "-I", str(TOOLS / "synth_zip.py"), str(src)], capture_output=True, text=True)
        if r.returncode:
            fail(f"synth_zip.py: {r.stderr.strip()}")
        import synth_zip
        n = synth_zip.length()
        r = prep(["import", "--pack", "photo", "--core", "ps zip", "--src", str(src), "--start", "0",
                  "--end", f"{n / synth_zip.SR:.6f}", "--fade-in-ms", "0.5", "--fade-ms", "5", "--licence", "synth",
                  "--source", f"tools/synth_zip.py (seed {synth_zip.SEED})", "--author", "LOOM-8 (offline synthesis)",
                  "--checked", CHECKED, "--sha256", "--title", "synthesized film-leader zip",
                  "--note", "three accelerating band-passed noise sub-impacts (0, +12, +22 ms, the last loudest), a "
                            "downward flap, a faint 3/4.5/6 kHz ring; its timbral target the 649339 cut (the A/B at "
                            "checkpoint 3, not a core)", "--dir", str(d)])
        if r.returncode:
            fail(f"ps zip: {r.stderr.strip()}")
        print(r.stdout.strip())


def main():
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == "onsets":
        res = onsets(a[1], CUTS + [AB_ZIP], strict=False)
        for c, got in res:
            print(f"{c['core']:12s} the doc's onset {c['onset']:9.1f} ms, found " +
                  (f"{got:9.1f} ms ({got - c['onset']:+.1f})" if got is not None else "none"))
        sys.exit(any(g is None or abs(g - c["onset"]) > TOL_MS for c, g in res))
    elif len(a) in (2, 3) and a[0] == "import":
        d = Path(a[2]) if len(a) == 3 else prep_pack.packs.SAMPLE_DIR / "photo"
        do_import(a[1], d, CUTS)
        do_zip(d)
    elif len(a) == 3 and a[0] == "ab":
        do_import(a[1], Path(a[2]), [AB_ZIP])
    elif len(a) == 2 and a[0] == "zip":
        do_zip(Path(a[1]))
    else:
        fail("photo_cores.py onsets INCOMING | import INCOMING [DIR] | ab INCOMING DIR | zip DIR")


if __name__ == "__main__":
    main()
