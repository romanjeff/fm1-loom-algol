#!/usr/bin/env python3
"""Host check of the Constellation units in the firmware build manifests (read with re/ast, nothing is executed):
seq/constellation.c and seq/con_tables.c are in app/fm1.toml's o2 list and have COLD entries in tools/size_fns.py;
the COLD names of constellation.c are exactly the setup-path functions and are non-static definitions in the source;
no hot per-tick function is named. Run from the repository root: python3 -I tests/host/con_build_check.py"""
import ast
import re
import sys

MUST_COLD = {"con_reset", "con_build_snap", "con_dens_thr", "con_gate_ticks", "con_spin_rates", "con_params_default",
             "con_cfg_build", "con_view", "con_project", "con_catalog_name", "con_spin_text", "con_tilt_deg"}
NEVER_COLD = {"con_tick", "sin_q15", "rot_row1", "rot_rows02", "dot3", "r15", "disarm_update", "xorshift32"}


def main():
    toml = open("app/fm1.toml").read()
    o2 = re.findall(r'"([^"]+)"', re.search(r"^o2\s*=\s*\[(.*?)\]", toml, re.S | re.M).group(1))
    cold = None
    for node in ast.parse(open("tools/size_fns.py").read()).body:
        if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "COLD" for t in node.targets):
            cold = ast.literal_eval(node.value)
    errors = []
    for unit in ("seq/constellation.c", "seq/con_tables.c"):
        if unit not in o2:
            errors.append("%s is not in the o2 list" % unit)
        if cold is None or unit not in cold:
            errors.append("%s has no COLD entry" % unit)
    if not errors:
        if cold["seq/con_tables.c"] != []:
            errors.append("COLD[seq/con_tables.c] must be [] (data only)")
        names = set(cold["seq/constellation.c"])
        if names != MUST_COLD:
            errors.append("COLD[seq/constellation.c] differs: extra %s, missing %s"
                          % (sorted(names - MUST_COLD), sorted(MUST_COLD - names)))
        if names & NEVER_COLD:
            errors.append("hot functions named cold: %s" % sorted(names & NEVER_COLD))
        src = open("app/seq/constellation.c").read()
        for n in sorted(names):
            if not re.search(r"^(?:const\s+char|void|int|unsigned|uint\d+_t|int\d+_t)\s+\**%s\s*\(" % re.escape(n), src, re.M):
                errors.append("%s is not a non-static definition in constellation.c" % n)
        for n in sorted(NEVER_COLD):
            if not re.search(r"\b%s\s*\(" % re.escape(n), src):
                errors.append("hot function %s is gone from constellation.c: update NEVER_COLD" % n)
    if errors:
        print("con_build_check: FAILED")
        for e in errors:
            print("  " + e)
        sys.exit(1)
    print("con_build_check: constellation.c and con_tables.c are registered; %d cold names, none hot" % len(MUST_COLD))


main()
