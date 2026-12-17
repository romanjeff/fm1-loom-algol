#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Fingerprints of the DSP's output (tests/host/dsp_hash.c), for changes that must not move a sample:
#   tests/host/dsp_hash.sh save     before the change: build/host/dsp_hash.ref
#   tests/host/dsp_hash.sh          after it: compare with the reference (exit 1 on a difference)
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host
[ -f build/gen/wavetables.h ] || "$PY" tools/gen_wavetables.py build/gen/wavetables.h
[ -f build/gen/samples.h ] || "$PY" tools/gen_samples.py build/gen/samples.h >/dev/null
"$PY" tools/gen_packs.py build/gen/packs.h   # (the sound packs, drumline.h: tools/packs.py, from the environment)
mkdir -p build/gen_live                      # (built with every pack live: the packs' models' cases, appended)
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 "$PY" tools/gen_packs.py build/gen_live/packs.h
"$PY" tools/gen_presets.py build/gen/presets.h
"$PY" tools/gen_909res.py build/gen/res909.bin >/dev/null
[ -f build/gen/breaks_fset.bin ] || "$PY" tests/host/make_banks.py breaks build/gen/breaks_fset.bin
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST -Ibuild/gen_live -Iapp/dsp \
    -Ibase/include -Ibuild/gen -Itests/host \
    -o build/host/dsp_hash tests/host/dsp_hash.c tests/host/dsp_cases.c app/dsp/synth.c app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c \
    app/dsp/sample.c app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c app/dsp/bass303.c app/dsp/fx.c -lm
build/host/dsp_hash > build/host/dsp_hash.txt
if [ "${1:-}" = save ]; then
    cp build/host/dsp_hash.txt build/host/dsp_hash.ref
    echo "dsp_hash: $(wc -l < build/host/dsp_hash.ref) cases saved to build/host/dsp_hash.ref"
elif diff build/host/dsp_hash.ref build/host/dsp_hash.txt > build/host/dsp_hash.diff; then
    echo "dsp_hash: $(wc -l < build/host/dsp_hash.txt) cases, all the same"
else
    echo "dsp_hash: $(grep -c '^>' build/host/dsp_hash.diff) of $(wc -l < build/host/dsp_hash.txt) cases differ:"
    grep '^>' build/host/dsp_hash.diff | head -20
    exit 1
fi
