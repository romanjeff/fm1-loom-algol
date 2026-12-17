#!/usr/bin/env python3
"""Host check of the firmware build manifests: every app/seq/*.c unit is in app/fm1.toml's o2 list and has a COLD
entry in tools/size_fns.py (read with ast, nothing is executed), and a COLD entry names exactly the non-static
functions its unit defines (the main-loop-only units). The packs' DSP units (app/dsp/pack*.c, Fiber Art) too: each in
the o2 list with a COLD entry whose every name the unit defines (size_fns.py refuses a name it does not find). Every
COLD entry's every name is defined in its unit (song machine Task 10: a stale name in seq/song.c's went unseen; a name
the unit no longer defines leaves that function at -O2; "its unit" is the file with the headers of its own directory
it includes, up U15d: synth.c's engines' preps cn_prep and vo_prep are braids.h's, which synth.c includes). The units of the UI's unity build (UI_UNITS: app/app.c
includes them, tools/size_fns.py SIZE_FILES lists them) are not o2 units and are skipped; so are the sequencer's units
of the unity build (UNITY_SEQ_UNITS), which app/app.c must include and the o2 list must not hold.
Run from the repository root: python3 -I tests/host/cold_check.py (tests/run_tests.sh runs it)"""
import ast
import glob
import re
import sys

UI_UNITS = {"seq/plpages.c", "seq/gen_edit.c", "seq/gen_drop.c", "seq/gen_plot.c"}   # main-loop code of the pages and the UI (added by later tasks)
# the sequencer's units in the unity build at its own level (-Oz): not o2 units, and not in size_fns.py SIZE_FILES (the
# interrupt reaches them). Fugue plan ruling: the fugue core (under MOD_FUGUE) and its bar-rate glue (Task 5b: under
# MOD_FUGUE && FUGUE_LIVE && SONG_LIVE)
UNITY_SEQ_UNITS = {"seq/fugue.c", "seq/fugue_glue.c"}


def defines(src, name):
    """a definition of function `name` at column 0: its type words, the name, its parameters (on this line or the next
    ones), then a body; a prototype (the line ends in ';') is not one. The type words may hold an attribute"""
    for m in re.finditer(r"^[A-Za-z_][^;{}=\n]*?[ \*)]%s\s*\(([^\n]*)$" % re.escape(name), src, re.M):
        if not m.group(1).rstrip().endswith(";"):
            return True
    return False


def unit_text(path, seen=None):
    """the unit's source with every header of its own directory it includes (#include "x.h", followed once each): a
    static function there is the unit's after the preprocessor, as size_fns.py's IR sees it (up U15d)"""
    seen = set() if seen is None else seen
    if path in seen:
        return ""
    seen.add(path)
    src = open(path).read()
    d = path.rsplit("/", 1)[0]
    for inc in re.findall(r'^#include "([^"/]+\.h)"', src, re.M):
        try:
            src += "\n" + unit_text(d + "/" + inc, seen)
        except OSError:
            pass
    return src


def main():
    toml = open("app/fm1.toml").read()
    o2 = re.findall(r'"([^"]+)"', re.search(r"^o2\s*=\s*\[(.*?)\]", toml, re.S | re.M).group(1))
    cold = None
    for node in ast.parse(open("tools/size_fns.py").read()).body:
        if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "COLD" for t in node.targets):
            cold = ast.literal_eval(node.value)
    assert cold is not None, "no COLD in tools/size_fns.py"
    errors = []
    for path in sorted(glob.glob("app/dsp/pack*.c")):
        unit = path[len("app/"):]
        if unit not in o2:
            errors.append("%s is not in the o2 list of app/fm1.toml" % unit)
        if unit not in cold:
            errors.append("%s has no COLD entry in tools/size_fns.py" % unit)
            continue
    for path in sorted(glob.glob("app/seq/*.c")):
        unit = path[len("app/"):]
        if unit in UI_UNITS:
            continue
        if unit in UNITY_SEQ_UNITS:
            if not re.search(r'^#include "' + re.escape(unit) + '"', open("app/app.c").read(), re.M):
                errors.append("%s is a unity unit but app/app.c does not include it" % unit)
            if unit in o2:
                errors.append("%s is a unity unit and an o2 unit" % unit)
            continue
        if unit not in o2:
            errors.append("%s is not in the o2 list of app/fm1.toml" % unit)
        if unit not in cold:
            errors.append("%s has no COLD entry in tools/size_fns.py" % unit)
    for unit in sorted(cold):                         # every entry's every name: defined in its unit
        try:
            src = unit_text("app/" + unit)
        except OSError:
            errors.append("COLD names %s, which does not exist" % unit)
            continue
        for name in cold[unit]:
            if not defines(src, name):
                errors.append("COLD[%s] names %s, which the unit does not define" % (unit, name))
    mainloop_units = ["seq/euclid.c"]
    for unit in mainloop_units:
        if unit not in cold:
            continue
        src = open("app/" + unit).read()
        defined = set(re.findall(r"^(?:void|int|eu64_t)\s+\**(\w+)\s*\([^;\n]*$", src, re.M))   # column 0, not static, not a prototype (a line with no ';' after the parenthesis)
        if set(cold[unit]) != defined:
            errors.append("COLD[%s] = %s but the file defines %s" % (unit, sorted(cold[unit]), sorted(defined)))
    if errors:
        print("cold_check: FAILED")
        for e in errors:
            print("  " + e)
        sys.exit(1)
    print("cold_check: %d o2 units, %d COLD entries (%d names, each defined in its unit), seq and pack units registered, "
          "euclid.c cold names match its definitions" % (len(o2), len(cold), sum(len(v) for v in cold.values())))


main()
