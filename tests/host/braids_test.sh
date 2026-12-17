#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The Braids engines' host test (tests/host/braids_test.c): cane, voile and gingham bounded, in tune, at their
# levels, cane's cap, the arp; their cost a voice by model. Built with the device's rules (C99, float only in the
# DSP, no fused multiply-add).
#   tests/host/braids_test.sh
set -e
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host
[ -f build/gen/wavetables.h ] || "$PY" tools/gen_wavetables.py build/gen/wavetables.h
[ -f build/gen/samples.h ] || "$PY" tools/gen_samples.py build/gen/samples.h >/dev/null
"$PY" tools/gen_packs.py build/gen/packs.h   # (the sound packs, drumline.h: tools/packs.py, from the environment)
"$PY" tools/gen_presets.py build/gen/presets.h
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST -Iapp/dsp -Ibase/include -Ibuild/gen \
    -o build/host/braids_test tests/host/braids_test.c app/dsp/synth.c app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c \
    app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c app/dsp/bass303.c -lm
build/host/braids_test
