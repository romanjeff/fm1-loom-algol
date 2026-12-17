#!/usr/bin/env python3
"""Host check of the Nebula units in the firmware build manifests (read with re/ast, nothing is executed), as
con_build_check.py: seq/nebula.c and seq/neb_tables.c are in app/fm1.toml's o2 list and have COLD entries in
tools/size_fns.py (its IR pass raises on a missing unit or on a listed name the file does not define); every COLD name of
nebula.c is a non-static definition there; no hot function is named; nebula.c keeps to the fixed-point rules (no float,
no double, no 64-bit types, no libm). Run from the repository root: python3 -I tests/host/neb_build_check.py"""
import ast
import re
import sys

NEVER_COLD = {"neb_tick", "neb_k", "neb_gate", "neb_log2_q8", "neb_rate_q16", "xorshift32"}


def main():
    toml = open("app/fm1.toml").read()
    o2 = re.findall(r'"([^"]+)"', re.search(r"^o2\s*=\s*\[(.*?)\]", toml, re.S | re.M).group(1))
    cold = None
    for node in ast.parse(open("tools/size_fns.py").read()).body:
        if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "COLD" for t in node.targets):
            cold = ast.literal_eval(node.value)
    errors = []
    for unit in ("seq/nebula.c", "seq/neb_tables.c"):
        if unit not in o2:
            errors.append("%s is not in the o2 list" % unit)
        if cold is None or unit not in cold:
            errors.append("%s has no COLD entry" % unit)
    src = open("app/seq/nebula.c").read()
    code = re.sub(r"/\*.*?\*/|//[^\n]*", " ", src, flags=re.S)
    names = set()
    if not errors:
        if cold["seq/neb_tables.c"] != []:
            errors.append("COLD[seq/neb_tables.c] must be [] (data only)")
        names = set(cold["seq/nebula.c"])
        if not {"neb_cfg_build", "neb_speed_text", "neb_view", "neb_proj", "neb_halo"} <= names:
            errors.append("COLD[seq/nebula.c] lacks neb_cfg_build / neb_speed_text / the picture's neb_view, neb_proj, neb_halo")
        for n in sorted(names):
            if not re.search(r"^(?:const\s+char|void|int|unsigned|uint\d+_t|int\d+_t)\s+\**%s\s*\(" % re.escape(n), code, re.M):
                errors.append("%s is listed cold but is not a non-static definition in nebula.c (size_fns.py raises)" % n)
        if names & NEVER_COLD:
            errors.append("hot functions named cold: %s" % sorted(names & NEVER_COLD))
        for n in sorted(NEVER_COLD):
            if not re.search(r"\b%s\s*\(" % re.escape(n), code):
                errors.append("hot function %s is gone from nebula.c: update NEVER_COLD" % n)
    for bad in (r"\bfloat\b", r"\bdouble\b", r"int64_t", r"\blong\s+long\b", r"<math\.h>"):
        if re.search(bad, code):
            errors.append("nebula.c uses %s (fixed point only: no float, no 64-bit, no libm)" % bad)
    if errors:
        print("neb_build_check: FAILED")
        for e in errors:
            print("  " + e)
        sys.exit(1)
    print("neb_build_check: nebula.c and neb_tables.c are registered; %d cold names, none hot; fixed point only" % len(names))


main()
