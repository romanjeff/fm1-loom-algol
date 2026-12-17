#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Sums up runs of tools/perf_read.py for the S2 timing run, private notes (no FM-1 and no mido needed).

  tools/perf_summary.py --a A_1.txt A_2.txt A_3.txt --b B_1.txt B_2.txt B_3.txt --a2 A_4.txt     the gated run (slot 2)
  tools/perf_summary.py --stress --a A_s.txt --b B_s.txt                                         the stress pass (slot 3)

Each file is the output of one `perf_read.py --every 1 --for 60` (UTF-8 or UTF-16: PowerShell 5.1's `>` writes
UTF-16, read here too). Per run: the median and the maximum of the lines' "worst all" (the slowest block of the
second, % of its budget), the same for "worst note", the mean of the "note" stage, and how far the drops and guard
counters rose (a counter that goes backwards is a restart: FAIL for a B run, NOT DECIDED for an A run).

Gated mode (rules: private notes): first, if A's maximum worst all is over 70 or A itself drops, it stops with
NOT DECIDED ("stop and report"): the project is too heavy to judge S2 on. Else FAIL if B's drops or guard rose beyond
A's, or B's maximum worst all is 85 or more; PASS needs the median worst all of B minus A at 3.0 points or less and the
second A (--a2) within 1 point of the median of the first A runs.
--stress: only drops and guard (the 85 and 3.0 limits do not apply to the overloaded project).
The crash log is not here (private notes). Exit 0 PASS, 1 FAIL, 2 NOT DECIDED."""
import argparse
import re
import statistics as st
import sys

LINE = re.compile(r"worst all (\d+):(.*?) subs \d+")
COUNTERS = re.compile(r"guard (\d+) drops (\d+)")
WARNINGS = []
RESTARTS = set()                                         # files in which a counter went backwards


def text_of(path):
    """the file's text: UTF-16 (a BOM, or NUL bytes) or UTF-8 (a BOM or none)"""
    raw = open(path, "rb").read()
    if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return raw.decode("utf-16", errors="replace")
    if b"\x00" in raw[:400]:                             # UTF-16 without a BOM: little-endian if the NULs are odd
        return raw.decode("utf-16-be" if raw[0] == 0 else "utf-16-le", errors="replace")
    return raw.decode("utf-8-sig", errors="replace")


def rise(path, name, vals):
    """how far a cumulative counter rose over the run; a step backwards (a restart) is warned about, not counted,
    and recorded in RESTARTS (main turns it into FAIL for a B run and NOT DECIDED for an A run)"""
    up = 0
    for p, c in zip(vals, vals[1:]):
        if c < p:
            RESTARTS.add(path)
            WARNINGS.append(f"{path}: {name} went backwards ({p} -> {c}): the unit restarted or crashed during the run")
        else:
            up += c - p
    return up


def read(path):
    r = {"all": [], "note": [], "stage_note": [], "guard": [], "drops": []}
    for ln in text_of(path).splitlines():
        m = LINE.search(ln)
        if not m:
            continue
        r["all"].append(int(m.group(1)))
        n = re.search(r"\bnote (\d+)\b", m.group(2))
        r["note"].append(int(n.group(1)) if n else 0)
        n = re.search(r"\bnote (\d+(?:\.\d+)?)\b", ln.split(" | ")[0])
        r["stage_note"].append(float(n.group(1)) if n else 0.0)
        c = COUNTERS.search(ln)
        if c:
            r["guard"].append(int(c.group(1)))
            r["drops"].append(int(c.group(2)))
    if len(r["all"]) < 10:
        sys.exit(f"perf_summary: {path}: only {len(r['all'])} usable lines (a 60 s run gives about 60). Did a line "
                 f"of the file keep the 'worst all N: ... subs N' and 'guard N drops N' fields? Compare with a line "
                 f"of perf_read.py's output.")
    if not r["guard"]:
        sys.exit(f"perf_summary: {path}: no 'guard N drops N' fields in the lines (perf_read's line format changed?)")
    return r


def summary(path):
    r = read(path)
    return {"file": path, "n": len(r["all"]), "all_med": st.median(r["all"]), "all_max": max(r["all"]),
            "note_med": st.median(r["note"]), "note_max": max(r["note"]), "stage_note": st.mean(r["stage_note"]),
            "guard_inc": rise(path, "guard", r["guard"]), "drops_inc": rise(path, "drops", r["drops"])}


def show(tag, rows):
    for i, s in enumerate(rows, 1):
        print(f"{tag}{i}: {s['n']:3d} lines  worst all median {s['all_med']:5.1f} max {s['all_max']:3d}  "
              f"worst note median {s['note_med']:5.1f} max {s['note_max']:3d}  note stage mean {s['stage_note']:5.2f}  "
              f"guard +{s['guard_inc']} drops +{s['drops_inc']}   ({s['file']})")


def finish(fails, undecided, ok_text):
    for w in WARNINGS:
        print("WARNING:", w)
    print("\nNot checked here: a crash log entry (fm1_remote.py log, before and after) fails the run too.")
    if fails:
        print("\nFAIL:\n  " + "\n  ".join(fails))
        sys.exit(1)
    if undecided:
        print("\nNOT DECIDED:\n  " + "\n  ".join(undecided))
        sys.exit(2)
    print("\n" + ok_text)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--a", nargs="+", required=True, help="the A runs (before B)")
    ap.add_argument("--b", nargs="+", required=True, help="the B runs")
    ap.add_argument("--a2", nargs="*", default=[], help="the A run(s) after B (the second A)")
    ap.add_argument("--stress", action="store_true", help="the overloaded project: only drops and guard")
    a = ap.parse_args()
    A, B, A2 = [summary(f) for f in a.a], [summary(f) for f in a.b], [summary(f) for f in a.a2]
    show("A", A)
    show("B", B)
    show("A again ", A2)
    fails = []
    undecided0 = []
    for s in B:
        if s["file"] in RESTARTS:
            fails.append(f"{s['file']}: a counter went backwards (the unit restarted or crashed during a B run)")
    for s in A + A2:
        if s["file"] in RESTARTS:
            undecided0.append(f"{s['file']}: a counter went backwards (the unit restarted during an A run): "
                              f"check the crash log and rerun")
    a_drops, b_drops = max(s["drops_inc"] for s in A), max(s["drops_inc"] for s in B)
    a_guard, b_guard = max(s["guard_inc"] for s in A), max(s["guard_inc"] for s in B)
    if b_drops > a_drops:
        fails.append(f"drops rose in a B run (+{b_drops}) beyond A's (+{a_drops})")
    if b_guard > a_guard:
        fails.append(f"guard rose in a B run (+{b_guard}) beyond A's (+{a_guard})")
    if a.stress:
        print("\nStress pass: only drops, guard and the crash log count; the 85 and 3.0 limits do not apply.")
        finish(fails, undecided0, "PASS (stress: no more drops or guard trips in B than in A; the crash log must still be clean)")
        return
    a_max = max(s["all_max"] for s in A)
    if (a_max > 70 or a_drops > 0) and not fails:
        for w in WARNINGS:
            print("WARNING:", w)
        print(f"\nNOT DECIDED: STOP AND REPORT. A's own maximum worst all is {a_max} (limit 70) and A's drops rose "
              f"+{a_drops} (limit 0): this project is too heavy on A to judge S2 on. Report these numbers; do not call PASS or FAIL.")
        sys.exit(2)
    med_a = st.median(s["all_med"] for s in A)
    med_b = st.median(s["all_med"] for s in B)
    print(f"\nmedian worst all: A {med_a:.1f}  B {med_b:.1f}  B - A = {med_b - med_a:+.1f} points (limit +3.0)")
    mean_a = st.mean(s["stage_note"] for s in A)
    mean_b = st.mean(s["stage_note"] for s in B)
    if mean_a:
        print(f"note stage mean: A {mean_a:.2f}  B {mean_b:.2f}  B/A = {mean_b / mean_a:.2f}x "
              f"(recorded, not gated: about 1.1x expected, over 1.5x means cold code misses the cache)")
    b_max = max(s["all_max"] for s in B)
    if b_max >= 85:
        fails.append(f"B's maximum worst all is {b_max} (85 or more)")
    if med_b - med_a > 3.0:
        fails.append(f"median worst all rose {med_b - med_a:+.1f} points (limit 3.0)")
    undecided = list(undecided0)
    if not A2:
        undecided.append("no second A run (--a2): the drift check is missing")
    else:
        drift = abs(st.median(s["all_med"] for s in A2) - med_a)
        print(f"second A vs the median of the first A runs: {drift:.1f} points apart (limit 1.0)")
        if drift > 1.0:
            undecided.append(f"the second A differs from the first A runs by {drift:.1f} points: too noisy, rerun")
    finish(fails, undecided, "PASS (both conditions met; the crash log must still be clean)")


if __name__ == "__main__":
    main()
