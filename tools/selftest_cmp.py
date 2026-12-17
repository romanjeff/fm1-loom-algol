#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The device self-test's results compared, case by case (up U12d; tools/selftest_read.py reads them off the FM-1):

  tools/selftest_cmp.py A B [--devonly FILE] [--divergence FILE] [--config NAME]

A and B: lines as dsp_hash --h32 / seq_cases --h32 print them ("h32", the name, the h32, the energy's and the peak's float
bits, the values hashed; more columns ignored): the FM-1's (selftest_read.py), the host's (tools/selftest_host.sh, plus the
host simulator's self-test lines for the engine cases), or another FM-1's (the JieLi image's against the LLVM image's).
Each case of either side, by name:
  same        h32, energy, peak and count equal
  dev-only    named in --devonly (a case whose data the host does not have): reported, not compared
  LISTED      differs, and the divergence list (up/U12/divergence.txt, frozen before any device run) names it for this
              --config with its measured bound: allowed only within that bound, which the h32 cannot show; the raw
              samples decide (selftest_read.py samples K, against the host's), so it is listed for that check
  FAIL        differs and is not listed; a count differs; a case on one side only; not run on one side; over 2 s
No tolerance by percentage. Exit 1 on any FAIL, 0 otherwise."""
import argparse
import sys


def rows(path):
    out = {}
    for ln in open(path):
        p = ln.rstrip("\n").split("\t")
        if not p or p[0] != "h32" or len(p) < 3:
            continue
        if p[1] in out:
            raise SystemExit(f"selftest_cmp: {path}: the case {p[1]!r} twice")
        out[p[1]] = p[2:]
    return out


def divergence(path, config):
    """the frozen list: lines "CONFIG<TAB>NAME<TAB>resid_db<TAB>peak_bits"; comments with #"""
    out = {}
    for ln in open(path):
        if ln.startswith("#") or not ln.strip():
            continue
        p = ln.rstrip("\n").split("\t")
        if len(p) >= 3 and (config is None or p[0] == config):
            out[p[1]] = float(p[2])
    return out


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--devonly")
    ap.add_argument("--divergence")
    ap.add_argument("--config")
    a = ap.parse_args(argv)
    A, B = rows(a.a), rows(a.b)
    dev = set(ln.strip() for ln in open(a.devonly) if ln.strip() and not ln.startswith("#")) if a.devonly else set()
    div = divergence(a.divergence, a.config) if a.divergence else {}
    count = {"same": 0, "dev-only": 0, "LISTED": 0, "FAIL": 0}
    order = list(A) + [n for n in B if n not in A]
    for n in order:
        x, y = A.get(n), B.get(n)
        if n in dev:
            count["dev-only"] += 1
            print(f"dev-only {n}")
            continue
        if x is None or y is None:
            count["FAIL"] += 1
            print(f"FAIL {n}: only in {a.a if y is None else a.b}")
            continue
        if x[0] == "not run" or y[0] == "not run":
            if x == y:
                count["same"] += 1
            else:
                count["FAIL"] += 1
                print(f"FAIL {n}: not run on one side ({x[0]} / {y[0]})")
            continue
        slow = [len(s) > 5 and s[5].isdigit() and int(s[5]) & 2 for s in (x, y)]
        if any(slow):
            count["FAIL"] += 1
            print(f"FAIL {n}: over 2 s on the FM-1 (the slice bound)")
            continue
        if x[:4] == y[:4]:
            count["same"] += 1
            continue
        if x[3] != y[3]:
            count["FAIL"] += 1
            print(f"FAIL {n}: {x[3]} values against {y[3]}")
        elif n in div:
            count["LISTED"] += 1
            print(f"LISTED {n}: h32 {x[0]} / {y[0]}, energy {x[1]} / {y[1]}; its bound {div[n]:.1f} dB: check the raw "
                  f"samples (selftest_read.py samples)")
        else:
            count["FAIL"] += 1
            print(f"FAIL {n}: h32 {x[0]} / {y[0]}, energy {x[1]} / {y[1]}, peak {x[2]} / {y[2]} (not on the divergence "
                  f"list: a root cause is needed)")
    print("selftest_cmp: " + ", ".join(f"{v} {k}" for k, v in count.items()) + f" ({len(order)} cases)")
    return 1 if count["FAIL"] else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
