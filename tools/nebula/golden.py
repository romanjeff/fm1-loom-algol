# SPDX-License-Identifier: GPL-3.0-only
r"""The Calc III oracle for Nebula: run Calc III's NebulaEngine.tick over eight configurations and write its fire sequence.

    python3 -I tools/nebula/golden.py [OUT]
        OUT defaults to tests/host/data/neb_golden.txt.gz (committed: the suite never needs Calc III at test time).
        Run in WSL with Calc III's checkout at CALC3_SRC (calc3_shim.py).

tests/host/neb_agree.c reads it and holds app/seq/nebula.c's neb_tick to it (tests/host/neb_agree_test.sh, the floors).

Calc III is run as the firmware means it: polyphony 64 (every fire makes an event: the firmware's NEB_POLY cap is the
harness's business), root_octave 4, rotation_rate_base = our dA(idx) in rad/tick (from neb_tables.json's rate_m), and the
spread set so Calc III's sigma factor equals the configuration's sigma (spread = 3 sigma base). Calc III's own defaults
otherwise (entropy 0.1, velocity_weight_max 0.6, rng_seed 0, engine seed 0). Clock ticks 0..TICKS-1.

The file, one record a line:
    CFG name n idx sigma_pct dens octs mask root ticks dA base
                                                           a configuration starts (mask: Calc III's, relative to root;
                                                           dA = rate_m[idx % 13] << (idx // 13), the base advance a tick
                                                           (Q16 of 2^32-turn units, neb_tables.json); base: it in rad/tick
                                                           as given to Calc III). neb_agree checks dA is the firmware's.
    P i w rate t                                           particle i: velocity weight, live rate (rad/tick), and Calc III's
                                                           gate position t (0..1 on its log rate curve: gate_ticks =
                                                           max(4, round(1536 (1 - t) + 4 t)), checked here per event)
    F tick i pitch vel                                     particle i fired on `tick` (in fired_set) and its event
    X tick i                                               particle i crossed the plane on `tick`, before the density
                                                           gate (the same run at density 1): the fires' timing apart
                                                           from the gate's re-roll when a crossing moves a tick
    END fires crossings                                    the configuration's counts
Each fire has its event: with polyphony 64 >= n, Calc III's particle events are fired_set in index order (asserted)."""
import copy
import gzip
import io
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import calc3_shim  # noqa: E402,F401  (before any calc3 import)
from calc3.engine.engines import nebula as neb  # noqa: E402
from calc3.engine.engines.physics_constants import clamp_rate  # noqa: E402
from calc3.models.nebula import NebulaConfig  # noqa: E402

TICKS = 16384
MINOR = 0x5AD          # natural minor, degrees 0 2 3 5 7 8 10 from the root
# name, n, speed index, sigma %, density %, octaves, scale mask, root
CFGS = [
    ("default", 16, 35, 50, 75, 1, 0, 0),
    ("n64", 64, 35, 50, 100, 1, 0, 0),
    ("idx79", 16, 79, 50, 75, 1, 0, 0),
    ("idx127", 16, 127, 50, 75, 1, 0, 0),
    ("n64_s10_o3", 64, 79, 10, 100, 3, 0, 0),
    ("n64_s0", 64, 79, 0, 100, 1, 0, 0),
    ("dminor", 64, 35, 50, 100, 2, MINOR, 2),
    ("dminor79", 64, 79, 50, 100, 2, MINOR, 2),     # the snap where Calc III's pitch moves with the tick (Task 10 preamble)
]


def rate_dA(rate_m, idx):
    return rate_m[idx % 13] << (idx // 13)


def rate_rad(rate_m, idx):
    return rate_dA(rate_m, idx) * 2.0 * math.pi / 2.0 ** 32


def gate_t(live_rate):
    lo, hi = neb._LOG_NEBULA_RATE_MIN, neb._LOG_NEBULA_RATE_MAX
    return max(0.0, min(1.0, (math.log(live_rate) - lo) / (hi - lo)))


def run(out, rate_m, name, n, idx, sig, dens, octs, mask, root):
    base = rate_rad(rate_m, idx)
    cfg = NebulaConfig()
    cfg.num_particles = n
    cfg.rotation_rate_base = base
    cfg.rotation_rate_spread = 3.0 * (sig / 100.0) * base
    cfg.density = dens / 100.0
    cfg.spread_octaves = octs
    eng = neb.NebulaEngine()
    eng.reset(cfg)
    parts = eng._particle_set.particles
    out.write("CFG %s %d %d %d %d %d %d %d %d %d %.12e\n" % (name, n, idx, sig, dens, octs, mask, root, TICKS,
                                                       rate_dA(rate_m, idx), base))
    t_of = []
    for i, p in enumerate(parts):
        lr = clamp_rate(p.rate_factor * base)
        t_of.append(gate_t(lr))
        out.write("P %d %.9f %.9e %.9f\n" % (i, p.velocity_weight, lr, t_of[-1]))
    # the crossings before the density gate: the same engine at density 1 (the rotation is advanced alike either way)
    xcfg = copy.copy(cfg)
    xcfg.density = 1.0
    xeng = neb.NebulaEngine()
    xeng.reset(xcfg)
    fires = cross = 0
    ndrone = None
    for tick in range(TICKS):
        evs, snap = eng.tick(tick, cfg, mask, root, base_octave=4, polyphony=64)
        _, xsnap = xeng.tick(tick, xcfg, mask, root, base_octave=4, polyphony=64)
        xs = [i for i, s in enumerate(xsnap.particles) if s.fired_this_tick]
        for i in xs:
            out.write("X %d %d\n" % (tick, i))
        cross += len(xs)
        fired = [i for i, s in enumerate(snap.particles) if s.fired_this_tick]
        nd = len(evs) - len(fired)
        if ndrone is None:
            ndrone = nd
        assert nd == ndrone, (name, tick, nd, ndrone)       # the drone's events lead; one particle event a fire
        for i, e in zip(fired, evs[nd:]):
            g = max(4, round(96 * 16 * (1.0 - t_of[i]) + 4 * t_of[i]))
            assert e.gate_length_ticks == g, (name, tick, i, e.gate_length_ticks, g)
            out.write("F %d %d %d %d\n" % (tick, i, e.pitch, e.velocity))
        fires += len(fired)
    out.write("END %d %d\n" % (fires, cross))
    return fires, cross


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "tests", "host", "data", "neb_golden.txt.gz")
    with open(os.path.join(HERE, "neb_tables.json")) as f:
        rate_m = json.load(f)["rate_m"]
    # mtime 0 and no stored name: a re-run on the same Calc III gives the same bytes
    with open(path, "wb") as raw, io.TextIOWrapper(
            gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0, compresslevel=9), newline="\n") as out:
        out.write("# GENERATED by tools/nebula/golden.py from Calc III's NebulaEngine.tick. Do not edit: re-run.\n")
        for c in CFGS:
            f, x = run(out, rate_m, *c)
            print("golden: %-11s n %2d idx %3d sigma %2d%% dens %3d%% octs %d: %6d fires, %6d crossings" % (c[:6] + (f, x)))
    print("golden: %s" % path)


main()
