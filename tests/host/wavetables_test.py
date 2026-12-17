#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Jacquard's wavetables at 128 points a frame (up U15c, upstream 5eae139; OWNER 2026-12-14: step 1 only, 16 frames
kept): tools/gen_wavetables.py's header, and each stored frame played through the device's linear read against the
256-point frame it replaced.
  python3 -I tests/host/wavetables_test.py [--header H]
--header tests a header already made (the RED runs: a 256-point header, a naive decimation, the lift unguarded);
without it the generator is run, as fm1.toml's gen step runs it.

What "plays as it did" means here. synth.c wt_run reads a table at a continuous phase with a linear interpolation
(k = (int)(q * WT_N), masked WT_N - 1). For a periodic table of L points, that read gives harmonic k of the cycle as
the table's own DFT bin k times sinc^2(k / L) (the linear kernel's response), plus images at m L +- k. So harmonic k
of the 128-point table as played is X128[k] sinc^2(k/128), and the 256-point one's X256[k] sinc^2(k/256); halve()
lifts each harmonic by the ratio so the two agree. The images are not harmonics 1..40 and are left to the null test
(the report's table). t_read_model checks this model against the read itself, sample by sample, as synth.c does it.

Tolerances (stated, per frame, harmonics 1..40):
  shape  the 128-point frame's played harmonics, after the one level that fits them best, within SHAPE_DB (-40 dB) of
         the 256-point frame's, relative to that frame's energy in harmonics 1..40. Measured worst: -41.5 dB (nasal);
         int8 quantising is ~-48 dB a table, so this is the quantising of two tables plus the guard below.
  level  that level within LEVEL_LO .. LEVEL_HI (-1.0 .. +0.1 dB): halve() scales a frame down only where the lift
         would clip (a few of nasal's frames, -0.77 dB worst), never up.
A naive decimation (every other point of the 256-point table, no lift) is -25.3 dB worst and fails shape on 7 of the
9 tables: the lift is load-bearing (red_U15c.log)."""
import cmath
import math
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gen_wavetables as gw  # noqa: E402

FAILS = []
NT, NF, OUT_N, NHARM = 9, 16, 128, 40
SHAPE_DB, LEVEL_LO, LEVEL_HI = -40.0, -1.0, 0.1


def check(name, ok, why=""):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else ": " + why))
    if not ok:
        FAILS.append(name)


def make_header(mods):
    out = Path(tempfile.mkdtemp(prefix="wt_")) / "wavetables.h"
    env = {k: v for k, v in os.environ.items() if k != "LOOM_MODS"}
    env["LOOM_MODS"] = mods
    subprocess.run([sys.executable, "-I", str(ROOT / "tools/gen_wavetables.py"), str(out)], env=env, check=True)
    return out.read_text()


def parse(text):
    defs = {m.group(1): int(m.group(2)) for m in re.finditer(r"^#define (\w+) (\d+)", text, re.M)}
    decl = re.search(r"const int8_t WT\[(\d+)\]\[(\d+)\]\[(\d+)\] = \{", text)
    vals = [int(v) for v in re.findall(r"-?\d+", text[decl.end():])] if decl else []
    return defs, (tuple(int(decl.group(i)) for i in (1, 2, 3)) if decl else None), vals


def played(t):
    """harmonics 1..NHARM of table t as the linear read plays it (complex, the cycle's Fourier series)"""
    n = len(t)
    out = []
    for k in range(1, NHARM + 1):
        s = sum(v * cmath.exp(-2j * math.pi * k * i / n) for i, v in enumerate(t))
        out.append(s * 2.0 / n * gw.sinc2(k / n))
    return out


def compare(new, ref):
    """(shape dB, level dB): new's best-fitting level against ref, and what is left after it, re ref's energy"""
    e_new = sum(abs(x) ** 2 for x in new)
    e_ref = sum(abs(y) ** 2 for y in ref)
    c = sum((x.conjugate() * y).real for x, y in zip(new, ref)) / e_new
    left = sum(abs(c * x - y) ** 2 for x, y in zip(new, ref))
    return 10.0 * math.log10(left / e_ref + 1e-30), 10.0 * math.log10(e_new / e_ref)


def device_read(t, m):
    """one cycle of table t at m samples a cycle, read as synth.c wt_run reads it (no bend, no ripple, one frame)"""
    n = len(t)
    out = []
    for i in range(m):
        s = (i / m) * n
        k = int(s)
        fa = s - k
        k &= n - 1
        out.append(t[k] + (t[(k + 1) & (n - 1)] - t[k]) * fa)
    return out


def dft_harm(x):
    m = len(x)
    return [sum(v * cmath.exp(-2j * math.pi * k * i / m) for i, v in enumerate(x)) * 2.0 / m for k in range(1, NHARM + 1)]


HEADER = None


def frames():
    defs, dims, vals = parse(HEADER)
    n = (dims or (0, 0, defs.get("WT_N", 0)))[2]
    for ti in range(NT):
        for f in range(NF):
            o = (ti * NF + f) * n
            yield ti, f, vals[o:o + n]


def t_format():
    defs, dims, vals = parse(HEADER)
    bad = []
    if defs.get("WT_N") != OUT_N:
        bad.append(f"WT_N {defs.get('WT_N')} (want {OUT_N})")
    if defs.get("WT_NFRAME") != NF:
        bad.append(f"WT_NFRAME {defs.get('WT_NFRAME')} (want {NF}: e81110b's 8 is not taken)")
    if defs.get("WT_NTABLE") != NT:
        bad.append(f"WT_NTABLE {defs.get('WT_NTABLE')}")
    if dims != (NT, NF, OUT_N):
        bad.append(f"WT{list(dims) if dims else None} (want [{NT}][{NF}][{OUT_N}])")
    if len(vals) != NT * NF * OUT_N:
        bad.append(f"{len(vals)} values = {len(vals)} B (want {NT * NF * OUT_N} = 18,432 B; was 36,864)")
    if vals and not all(-127 <= v <= 127 for v in vals):
        bad.append("a value outside -127..127")
    if defs.get("WT_HALVED") != 1:
        bad.append("no WT_HALVED 1 (synth.c refuses a header made before the halving)")
    check("t_format", not bad, "; ".join(bad))


def t_no_table():
    """a build without the module (DH, BN): no table, the same WT_N (synth.c reads none)"""
    defs, dims, vals = parse(make_header("song"))
    check("t_no_table", defs.get("WT_NTABLE") == 0 and dims is None and not vals and defs.get("WT_N") == OUT_N,
          f"{defs} {dims} {len(vals)} values")


def t_spectrum():
    """every table and frame, harmonics 1..40 as played: shape within SHAPE_DB, level within LEVEL_LO..LEVEL_HI of the
    256-point frame (gen_wavetables.frame256: the table as stored before)"""
    worst = {}
    bad = []
    for ti, f, t in frames():
        if len(t) != OUT_N:
            bad.append(f"{gw.TABLES[ti]} f{f}: {len(t)} points")
            continue
        sh, lv = compare(played(t), played(gw.frame256(ti, f)))
        w = worst.setdefault(ti, [-999.0, 0, 0.0, 0.0])
        if sh > w[0]:
            w[0], w[1] = sh, f
        w[2], w[3] = min(w[2], lv), max(w[3], lv)
        if sh > SHAPE_DB or not LEVEL_LO <= lv <= LEVEL_HI:
            bad.append(f"{gw.TABLES[ti]} f{f}: shape {sh:.1f} dB, level {lv:+.2f} dB")
    for ti, (sh, f, lo, hi) in sorted(worst.items()):
        print(f"       {gw.TABLES[ti]:8s} shape worst {sh:6.1f} dB (frame {f:2d}), level {lo:+.2f} .. {hi:+.2f} dB")
    check("t_spectrum", not bad, f"{len(bad)} frames out: " + "; ".join(bad[:8]))


def t_read_model():
    """the model above (DFT bin x sinc^2) against synth.c's read itself, 1,024 samples a cycle: within -60 dB"""
    bad = []
    for ti, f, t in frames():
        if (ti, f) not in ((1, 15), (6, 15), (0, 8)) or len(t) != OUT_N:
            continue
        a, b = played(t), dft_harm(device_read(t, 4096))
        sh, lv = compare(a, b)
        e = 10.0 * math.log10(sum(abs(x - y) ** 2 for x, y in zip(a, b)) / sum(abs(y) ** 2 for y in b))
        print(f"       read model {gw.TABLES[ti]} f{f}: {e:.1f} dB")
        if e > -60.0:
            bad.append(f"{gw.TABLES[ti]} f{f} {e:.1f} dB")
    check("t_read_model", not bad, "; ".join(bad) or "no frame checked")


def main():
    global HEADER
    if "--header" in sys.argv:
        HEADER = Path(sys.argv[sys.argv.index("--header") + 1]).read_text()
    else:
        HEADER = make_header("jacquard")
    for t in (t_format, t_no_table, t_spectrum, t_read_model):
        try:
            t()
        except Exception as e:                    # (a missing piece is a failure, not a crash)
            check(t.__name__, False, f"{type(e).__name__}: {e}")
    print("wavetables_test: " + ("all passed" if not FAILS else f"{len(FAILS)} failed: {', '.join(FAILS)}"))
    sys.exit(1 if FAILS else 0)


if __name__ == "__main__":
    main()
