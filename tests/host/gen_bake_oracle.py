#!/usr/bin/env python3 -I
"""SKETCH oracle: the G7 OVERLAY bake ("what is heard": the steps plus the pulses) over Calc III's rhythms and logic.
Calc III's bake (pattern_page.py _on_euclidean_changed, lines 1347-1369 as read, with the 8-slot Step.notes list) is
transcribed on top of euclidean.py loaded BY FILE PATH (data only, no calc3 package import, so no PySide6), with two G7
changes, both in bake(): each generator tiles on its own length, and no ownership (Calc III removed the generators'
pitches from every step first; live G7 plays the steps whole, so the bake keeps them) with the same-pitch rule (a pulse
of a pitch a step slot holds is that slot, at the louder velocity). Writes cases for euclid_bake_oracle.c.
Usage: gen_bake_oracle.py OUT [N]
Run: python3 -I gen_bake_oracle.py /tmp/bake_cases.txt 20000
"""
import importlib.util, random, sys

EUC = sys.argv[3] if len(sys.argv) > 3 else "../calc3-seq/src/calc3/engine/euclidean.py"
spec = importlib.util.spec_from_file_location("euc", EUC)
euc = importlib.util.module_from_spec(spec)
sys.modules["euc"] = euc          # dataclasses needs the module registered
spec.loader.exec_module(euc)
LOGICS = [euc.EuclideanLogic.OR, euc.EuclideanLogic.AND, euc.EuclideanLogic.XOR,
          euc.EuclideanLogic.NOR, euc.EuclideanLogic.NAND]


def bake(cfg, steps):
    """steps: list of 64 lists of 8 slots (pitch, vel) or None. Returns new steps. Overlay mode only."""
    cfg.generate_all(64)
    for p in cfg.pulses:          # G7 (generators 2a): each generator tiles on its own length over the 64-cell loop window
        if p.enabled:             # (Calc III zero-pads: the rest of the pattern stayed empty); same logic, tiled patterns
            base = p._cached_pattern[:min(p.steps, 64)]
            p._cached_pattern = [base[i % len(base)] for i in range(64)]
    for i in range(64):
        for pitch, vel in cfg.get_notes_at_step(i):
            same = [k for k in range(8) if steps[i][k] is not None and steps[i][k][0] == pitch]
            if same:              # G7: the step's note and the pulse sound once, at the louder (Calc III: no ownership)
                k = same[0]
                steps[i][k] = (pitch, max(vel, steps[i][k][1]))
                continue
            for k in range(8):
                if steps[i][k] is None:
                    steps[i][k] = (pitch, vel)
                    break
    return steps


def main():
    out, n = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 5000
    rnd = random.Random(20260822)
    pool = list(range(36, 46))
    with open(out, "w") as f:
        for case in range(n):
            cfg = euc.EuclideanConfig()
            cfg.logic = rnd.choice(LOGICS)
            for p in cfg.pulses:
                p.enabled = rnd.random() < 0.7
                p.steps = rnd.randint(1, 64)
                p.pulses = rnd.randint(0, p.steps + 2)
                p.rotate = rnd.randint(-63, 63)
                p.pitch = rnd.choice(pool) if rnd.random() < 0.6 else rnd.randint(46, 80)
                p.velocity = rnd.choice([60, 80, 100, 120]) if rnd.random() < 0.5 else rnd.randint(1, 127)
            steps = []
            for s in range(64):
                row = [None] * 8
                if rnd.random() < 0.3:
                    for k in range(rnd.randint(1, 3)):
                        row[k] = (rnd.choice(pool + [90, 91]), 77)
                steps.append(row)
            before = [[n for n in s if n is not None] for s in steps]
            after = bake(cfg, steps)
            f.write("K %d " % (cfg.logic == LOGICS[0] and 0 or LOGICS.index(cfg.logic)))
            for p in cfg.pulses:
                f.write("%d %d %d %d %d %d " % (p.enabled, p.pulses, p.steps, p.rotate, p.pitch, p.velocity))
            f.write("\n")
            for s in range(64):
                f.write("B %d %s\n" % (len(before[s]), " ".join(str(p) for p, v in before[s])))
                notes = [n for n in after[s] if n is not None]
                f.write("A %d %s\n" % (len(notes), " ".join("%d:%d" % n for n in notes)))
    print("wrote", out)


main()
