#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The photo CPU gate (ps P10b ruling, 2026-11-24): a BeatNick song scene, the PhotoSynth kit on track 1 against the
default kit, the engine's total load. Run by tests/host/eng_bench.sh photo, which builds the simulator as BeatNick with
the song machine and the photo pack live (LOOM_MODS=jacquard,voile,song LOOM_SONG_LIVE=1 LOOM_PACKS=photo
LOOM_PHOTO_LIVE=1; Jacquard and Voile since up R1).
  photo_song_bench.py HOST OUT

The scene: machine scene 1 made as a player makes it, in each of the six styles (tools/render_styles.py setup: HOME page
1 song machine, ALGO the style, its four players and sounds, the style's tempo, every track at 1x), its track 1 sound then
set (machsnd 1 1 kit NAME) to the kit PhotoSynth, or to the default kit (Loom), or left as the style's own kit (a
diagnostic row). Two passes a style: entropy 30 for 16 bars (the style renders' "auto") and entropy 100 for 32 bars (their
"sections": drop bars, the section crash, family excursions). Each run plays a bar, then counts the next bars' blocks.

The metric: app/host.c's "work" (LOOM_WORK=1 LOOM_WORK_HW=1: each 256-frame block's instructions from the CPU's counter,
less the count's own, as a share of the block's budget over the two cores, in the FM-1's ticks at LOOM_WORK_K), the
worst block's load %, as eng_bench.sh seq reports the song's; the overload guard sees that load, as on the unit.
[HOST]: an order of magnitude for the unit (k is a calibration); the comparison holds.

The gate, per style and pass (ps P10c, the controller ruling of 2026-11-24: the device's headroom, not a richer kit's
cost against Loom): STOP (exit 1) when the PhotoSynth kit's worst load is over 92 % (the overload guard's line) or the
guard steals a voice. The rise over the default kit and over the style's own kit are printed figures, not gates.

Those three rows run with SIGNATURE off (LOOM_SIG=0: the simulator's song entry as before sig SIG1, track 5 left as it
is). sig SIG1 (I6) adds a fourth: the style's own kit on track 1 with SIGNATURE on, as a song starts in BeatNick (the
pack's lanes on track 5, the PhotoSynth kit there: ui.c sig_take, checked: machsig 3). Its gate: STOP when its worst load
is over 92 % or the guard steals a voice where the style's own kit with SIGNATURE off steals none; its rise over that row
is a printed figure (the ps ruling of 2026-11-24)."""
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import render_styles as R  # noqa: E402
import styles as S  # noqa: E402

KITS = [("photo", "PhotoSynth"), ("default", "Loom"), ("style", None),   # (None: the style's own kit, a diagnostic)
        ("sig", None)]                     # (sig SIG1: the style's kit, SIGNATURE on: the pack's lanes on track 5)
PASSES = [("e30", 30, 16), ("e100", 100, 32)]
GUARD = 92.0   # (the overload guard's line, app/host.c work's "over 92 %")
WORK = re.compile(r"work: (\d+) blocks, mean ([\d.]+) %, worst ([\d.]+) % at ([\d.]+) s, over 92 %: (\d+), "
                  r"over 100 %: (\d+) .*load steals (\d+)")


def script(si, kit, ent, bars, sig=False):
    st = S.STYLES[si]
    s = R.setup(si, st, st.bpm_def, 1101 + 17 * si, ent)
    s += ["expect machsig %d" % (3 if sig else 0)]       # (sig SIG1: SIGNATURE on, track 5 the pack's kit; or off)
    if kit:
        s += ["machsnd 1 1 kit %s" % kit, "wait 300"]
    s += ["tap PLAY", "bars 1", "expect playing 1"]
    if kit:
        s += ["expect machsnd1.1 %d" % R.snd_ref(kit), "expect sndis1.1 1"]
    if kit == "PhotoSynth":
        s += ["expect par1.d1.model 68", "expect par1.d7.model 71"]   # (the shutter on key 1, the rewind on key 7)
    s += ["work", "bars %d" % bars, "work", "tap PLAY", "wait 100", "expect playing 0"]
    return "\n".join(s) + "\n"


def run(host, out, job):
    si, (kn, kit), (pn, ent, bars) = job
    d = out / ("%s_%s_%s" % (R.TAG[si], pn, kn))
    d.mkdir(parents=True, exist_ok=True)
    (d / "r.xy").write_text(script(si, kit, ent, bars, kn == "sig"))
    env = {k: v for k, v in os.environ.items() if k not in ("LOOM_LOAD", "LOOM_WORK_LOG")}
    env.update(LOOM_WORK="1", LOOM_WORK_HW="1", LOOM_SIG="1" if kn == "sig" else "0")
    p = subprocess.run([host, str(d / "r.xy"), str(d)], capture_output=True, text=True, env=env)
    (d / "run.log").write_text(p.stdout + p.stderr)
    bad = [ln.strip() for ln in p.stdout.splitlines() if ln.strip().startswith("FAIL") or "unknown" in ln]
    w = WORK.findall(p.stdout)
    if p.returncode or bad or len(w) != 2:
        return job, None, bad or ["exit %d, %d work lines" % (p.returncode, len(w))]
    n, mean, worst, at, o92, o100, steals = w[1]
    return job, dict(n=int(n), mean=float(mean), worst=float(worst), at=float(at), o92=int(o92), o100=int(o100),
                     steals=int(steals)), []


def main():
    host, out = sys.argv[1], Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    jobs = [(si, k, p) for si in range(len(R.TAG)) for p in PASSES for k in KITS]
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res = {(j[0], j[1][0], j[2][0]): (r, bad) for j, r, bad in ex.map(lambda j: run(host, out, j), jobs)}
    fail = 0
    print("photo song scene [HOST] (the engine's total load, app/host.c work: worst / mean %, blocks over 92, guard "
          "steals; track 1 the kit PhotoSynth against the default kit Loom; the style's own kit a diagnostic)")
    for si, tag in enumerate(R.TAG):
        for pn, ent, bars in PASSES:
            row = {}
            for kn, _ in KITS:
                r, bad = res[(si, kn, pn)]
                if r is None:
                    print("  FAIL %s %s %s: %s" % (tag, pn, kn, "; ".join(bad[:3])))
                    fail = 1
                row[kn] = r
            if None in row.values():
                continue
            ph, df, sk, sg = row["photo"], row["default"], row["style"], row["sig"]
            stop = ph["worst"] > GUARD or ph["steals"] > 0
            sstop = sg["worst"] > GUARD or (sg["steals"] > 0 and sk["steals"] == 0)
            fail |= stop | sstop
            print("  %s %-7s %s %3d BPM, %d bars (%d blocks): PhotoSynth worst %.1f mean %.1f (over 92: %d, steals %d): "
                  "%s; default kit worst %.1f mean %.1f (over 92: %d, steals %d), rise %+.1f points; the style's kit "
                  "worst %.1f mean %.1f, rise %+.1f points" % (
                      "FAIL" if stop else "ok  ", tag, pn, S.STYLES[si].bpm_def, bars, ph["n"], ph["worst"], ph["mean"],
                      ph["o92"], ph["steals"], "STOP" if stop else "within %.0f, no steal" % GUARD, df["worst"],
                      df["mean"], df["o92"], df["steals"], ph["worst"] - df["worst"], sk["worst"], sk["mean"],
                      ph["worst"] - sk["worst"]))
            print("  %s %-7s %s SIGNATURE on (the style's kit, the pack on track 5) worst %.1f mean %.1f (over 92: %d, "
                  "steals %d): %s; rise over SIGNATURE off %+.1f worst, %+.1f mean" % (
                      "FAIL" if sstop else "ok  ", tag, pn, sg["worst"], sg["mean"], sg["o92"], sg["steals"],
                      "STOP" if sstop else "within %.0f, no new steal" % GUARD, sg["worst"] - sk["worst"],
                      sg["mean"] - sk["mean"]))
    ok = [res[(si, k, p)][0] for si in range(len(R.TAG)) for p, _, _ in PASSES for k, _ in KITS]
    if all(ok):
        ph = max(res[(si, "photo", p)][0]["worst"] for si in range(len(R.TAG)) for p, _, _ in PASSES)
        df = max(res[(si, "default", p)][0]["worst"] for si in range(len(R.TAG)) for p, _, _ in PASSES)
        rise = [(res[(si, "photo", p)][0]["worst"] - res[(si, "default", p)][0]["worst"],
                 res[(si, "photo", p)][0]["worst"] - res[(si, "style", p)][0]["worst"])
                for si in range(len(R.TAG)) for p, _, _ in PASSES]
        steals = sum(res[(si, "photo", p)][0]["steals"] for si in range(len(R.TAG)) for p, _, _ in PASSES)
        print("  all: the worst load PhotoSynth %.1f %%, the default kit %.1f %%; PhotoSynth's guard steals %d (stop: "
              "over %.0f %%, or a steal); the rise over the default kit %+.1f..%+.1f points, over the style's kit "
              "%+.1f..%+.1f (figures)" % (ph, df, steals, GUARD, min(r[0] for r in rise), max(r[0] for r in rise),
                                          min(r[1] for r in rise), max(r[1] for r in rise)))
        sr = [res[(si, "sig", p)][0]["worst"] - res[(si, "style", p)][0]["worst"] for si in range(len(R.TAG))
              for p, _, _ in PASSES]
        print("  all, SIGNATURE on: the worst load %.1f %%, guard steals %d; the rise over SIGNATURE off %+.1f..%+.1f "
              "points (figures)" % (max(res[(si, "sig", p)][0]["worst"] for si in range(len(R.TAG)) for p, _, _ in PASSES),
                                    sum(res[(si, "sig", p)][0]["steals"] for si in range(len(R.TAG)) for p, _, _ in PASSES),
                                    min(sr), max(sr)))
    print("photo song gate: %s" % ("FAIL" if fail else "ok"))
    return fail


if __name__ == "__main__":
    sys.exit(main())
