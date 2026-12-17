#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tools/font_env.py (Task U2 fix 1): the pinned font toolchain. The pinned versions pass, Ubuntu's Pillow 10.2 and any
one version off (HarfBuzz too, sm B1) are refused, an absent Pillow is refused; build.sh runs the check before base/tools/build.py and picks
~/fm1venv when PYTHON is unset; this Python (the tests') is the pinned one, as every build here needs."""
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import font_env as F  # noqa: E402

fails = 0


def ok(cond, what):
    global fails
    print("  %s %s" % ("ok  " if cond else "FAIL", what))
    fails += not cond


ok(F.wrong(dict(F.PIN)) == [], "the pinned versions pass")
ok(F.wrong({"Pillow": "10.2.0", "FreeType": "2.13.2", "raqm": "0.10.1", "HarfBuzz": None})
   == ["Pillow", "FreeType", "raqm", "HarfBuzz"],
   "Ubuntu's Pillow 10.2 (FreeType 2.13.2, raqm 0.10.1, no HarfBuzz version) is refused")
ok(F.wrong(dict(F.PIN, HarfBuzz="14.4.0")) == ["HarfBuzz"], "another HarfBuzz alone (14.4.0) is refused")
ok(F.wrong({k: v for k, v in F.PIN.items() if k != "HarfBuzz"}) == ["HarfBuzz"], "a Pillow without HarfBuzz is refused")
ok("fribidi" not in F.PIN and "fribidi" in Path(F.__file__).read_text(), "fribidi left out, and why said")
for k in F.PIN:
    g = dict(F.PIN, **{k: "0.0.1"})
    ok(F.wrong(g) == [k], "only %s off is refused" % k)
ok(F.wrong({k: None for k in F.PIN}) == list(F.PIN), "no Pillow is refused")
ok(F.PIN == {"Pillow": "13.0.0", "FreeType": "2.14.3", "raqm": "0.11.0", "HarfBuzz": "14.5.0"},
   "the pin is the venv's (13.0.0, 2.14.3, 0.11.0, HarfBuzz 14.5.0)")
ok(F.wrong(F.found()) == [], "this Python is the pinned toolchain (%s)" % F.line(F.found()))
sh = (ROOT / "build.sh").read_text()
i, j = sh.find("tools/font_env.py"), sh.find("base/tools/build.py app")
ok(0 <= i < j, "build.sh checks the toolchain before it builds")
ok(re.search(r'fm1venv/bin/python', sh) is not None, "build.sh takes ~/fm1venv when PYTHON is unset")
print("font_env: %s" % ("all passed" if not fails else "%d FAILED" % fails))
sys.exit(1 if fails else 0)
