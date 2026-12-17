#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The break pack has no install route in any build (Task 9, owner 2026-11-03: the breaks go, the slice engine that
played them being hidden, and they no longer fit the 134 KB bank beside the factory set): no "Add the breaks" on the
samples page, no "breaks" SPEC in tools/loom_samples.py, no breaks/ folder on the published site, no break pack built
into the emulator (samples.h SMP_WEB). Their four factory rows (gen_samples.py RECORDINGS: 12..15, empty) are what the
sample pickers pass over (ui.c, tests/scenarios/sample_rows_hidden.xy); nothing that ships points at them: no factory
kit's sample key, no factory preset, no engine's or kit model's default. The host DSP tests keep the breaks as their
bank (tests/host/breaks.h), built by tests/host/make_banks.py breaks (factory-marked: the FM-1 reads no other entry since
Fiber Art Task 3b, which also took loom_samples.py's load / build / syx, and with them every SPEC).
    python3 tests/host/breaks_gone_test.py"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gen_samples  # noqa: E402
import loom_samples  # noqa: E402

BREAK_NAMES = [r[0] for r in gen_samples.RECORDINGS]
FIRST = gen_samples.names().index(BREAK_NAMES[0])
ROWS = range(FIRST, FIRST + len(BREAK_NAMES))


def t_rows_are_the_breaks():
    assert BREAK_NAMES == ["classic", "heat", "choke", "ecstasy"], BREAK_NAMES
    assert list(ROWS) == [12, 13, 14, 15] and len(gen_samples.names()) == 16
    h = (ROOT / "app" / "dsp" / "sample.h").read_text()
    assert re.search(r"#define SMP_BREAK 12\b", h) and re.search(r"#define SMP_NBREAK 4\b", h), "sample.h"


def t_no_breaks_spec():
    """loom_samples.py: no SPEC at all since Fiber Art Task 3b (no user samples, no load / build / syx); the help does not
    offer the breaks"""
    assert not hasattr(loom_samples, "expand"), "loom_samples.py still expands SPECs"
    assert "break" not in loom_samples.__doc__.lower(), "the help still offers the break pack"
    r = subprocess.run([sys.executable, str(ROOT / "tools" / "loom_samples.py"), "build", "--no-factory",
                        str(Path(tempfile.mkdtemp()) / "b.bin"), "breaks"], capture_output=True, text=True)
    assert r.returncode != 0, "loom_samples.py build ... breaks still builds the break pack"


def t_samples_page():
    page = (ROOT / "app" / "web" / "samples" / "index.html").read_text(encoding="utf-8")
    for gone in ('id="breaks"', "Add the breaks", "addBreaks", "breaks/", "breaksMissing"):
        assert gone not in page, gone


def t_site():
    src = (ROOT / "tools" / "make_pages.py").read_text(encoding="utf-8")
    assert '"breaks"' not in src and "RECORDINGS" not in src, "make_pages.py still publishes the break WAVs"


def t_emulator():
    """the emulator plays what a unit plays: no break pack built in"""
    assert "SMP_WEB" not in (ROOT / "tools" / "gen_samples.py").read_text()
    assert "SMP_WEB" not in (ROOT / "app" / "dsp" / "sample.c").read_text()


def t_nothing_points_at_the_rows():
    import gen_kits
    import gen_presets
    sample_model = gen_kits.M["sample"]
    for name, keys in gen_kits.KITS:
        for k in keys:
            if k["model"] == sample_model:
                assert k["knobs"][0] not in ROWS, (name, k)
    for p in gen_presets.load():
        assert p["engine"] not in ("slice", "sample"), p["name"]   # (both engines removed: cut 1, 2026-11-04)
    syn = (ROOT / "app" / "dsp" / "synth.c").read_text()
    eg = re.search(r"EG_DEF\[NENGINE\]\[4\] = \{(.*?)\};", syn, re.S)[1]
    rows = re.findall(r"\{([^{}]*)\}", eg)
    assert [r.replace(" ", "") for r in rows[6:8]] == ["0,0,0,0"] * 2, rows[6:8]   # sample, slice: gone, no default sample
    dl = (ROOT / "app" / "dsp" / "drumline.c").read_text()
    d = re.search(r"\[DM_SAMPLE\] = \{(\d+),", dl)[1]
    assert int(d) not in ROWS, d


if __name__ == "__main__":
    n = 0
    for k, f in sorted(globals().items()):
        if k.startswith("t_"):
            f()
            n += 1
            print("ok", k)
    print(f"{n} passed")
