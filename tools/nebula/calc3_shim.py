# SPDX-License-Identifier: GPL-3.0-only
r"""Import Calc III's Nebula engine without its application: `import calc3_shim` before any `import calc3...`.

Calc III's package __init__ files pull in the whole app (the MIDI backend `rtmidi`, the macOS clock's
`mach_absolute_time`). Nebula's engine and models need none of it, so this installs bare packages whose __path__ points
at Calc III's source directories (their __init__.py files are never run), a stub `rtmidi`, and a stub `calc3.engine.clock`
holding only PPQN = 96. Nothing of Calc III is changed. The source is CALC3_SRC (default: a checkout
beside this tree, ../calc3-seq/src/calc3)."""
import os
import sys
import types

CALC3 = os.environ.get("CALC3_SRC", "../calc3-seq/src/calc3")
if not os.path.isdir(CALC3):
    raise SystemExit("calc3_shim: no Calc III source at %s (set CALC3_SRC)" % CALC3)


def _pkg(name, rel):
    m = types.ModuleType(name)
    m.__path__ = [os.path.join(CALC3, rel)] if rel is not None else []
    sys.modules[name] = m
    return m


_pkg("calc3", "")
_pkg("calc3.engine", "engine")
_pkg("calc3.engine.engines", os.path.join("engine", "engines"))
_pkg("calc3.models", "models")
_pkg("calc3.midi", "midi")
sys.modules["rtmidi"] = types.ModuleType("rtmidi")
_clock = types.ModuleType("calc3.engine.clock")
_clock.PPQN = 96
sys.modules["calc3.engine.clock"] = _clock
