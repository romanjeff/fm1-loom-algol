#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# G3: on a generator track at its voice cap the sequencer fires the soonest pending off before a note-on (note budget off).
# The acid cases drive the real synth (tests/host/gen_steal_synth.c is dsp/synth.c with a look at its voices).
#   sh tests/host/gen_steal_test.sh
set -eu
cd "$(dirname "$0")/../.."
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host
"$PY" tools/gen_wavetables.py build/gen/wavetables.h
[ -f build/gen/samples.h ] || "$PY" tools/gen_samples.py build/gen/samples.h >/dev/null
"$PY" tools/gen_packs.py build/gen/packs.h   # (the sound packs, drumline.h: tools/packs.py, from the environment)
"$PY" tools/gen_presets.py build/gen/presets.h
[ -f build/gen/breaks_fset.bin ] || "$PY" tests/host/make_banks.py breaks build/gen/breaks_fset.bin
exec sh tests/host/gen_seq_run.sh gen_steal_test gen_steal_test -DGEN_NOTE_MAX=65535 -Ibuild/gen tests/host/gen_steal_synth.c \
    app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c \
    app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c app/dsp/bass303.c
