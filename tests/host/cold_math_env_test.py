#!/usr/bin/env python3
"""tools/size_fns.py's cold-math list (COLD_MATH: the math the COLD code calls out of line) is SHARED, whatever the
environment says: S2's XY_COLD_MATH override (an UPSZ experiment knob) let a stray setting in a build shell change the
image with no trace but the pass's own line (S2 review: XY_COLD_MATH= gave drumline.c 0 math calls out of line, not 39).
Each case imports size_fns in a fresh interpreter with the variable set (unset, empty, one name, a bogus name).
Run from the repository root: python3 -I tests/host/cold_math_env_test.py (tests/run_tests.sh runs it)"""
import os
import subprocess
import sys

PROBE = ("import sys; sys.path.insert(0, 'tools'); import size_fns as s; "
         "print(int(list(s.COLD_MATH) == list(s.SHARED)), ' '.join(s.COLD_MATH))")
CASES = [("unset", None), ("empty", ""), ("one name", "fm_expf"), ("bogus name", "no_such_math")]


def main():
    bad = 0
    for label, val in CASES:
        env = dict(os.environ)
        env.pop("XY_COLD_MATH", None)
        if val is not None:
            env["XY_COLD_MATH"] = val
        r = subprocess.run([sys.executable, "-I", "-c", PROBE], env=env, capture_output=True, text=True)
        out = r.stdout.strip()
        if r.returncode != 0 or not out.startswith("1 "):
            bad += 1
            print("FAIL XY_COLD_MATH %s: COLD_MATH = [%s] (exit %d) %s" % (label, out[2:], r.returncode, r.stderr.strip()[-200:]))
        else:
            print("ok   XY_COLD_MATH %s: COLD_MATH = SHARED (%s)" % (label, out[2:]))
    if bad:
        print("cold_math_env: FAILED, %d of %d" % (bad, len(CASES)))
        sys.exit(1)
    print("cold_math_env: COLD_MATH is SHARED in all %d cases" % len(CASES))


main()
