#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Fiber Art's listening renders (Task 8; tools/render_fiber.c): the pack models through the drumline engine on the host,
# every pack live, the real cores, the variants from tools/packs.py VARIANTS. WAVs (44.1 kHz stereo, one gain for all) in
# OUTDIR (default docs/superpowers/audio/fiber/listen/ next to the tree), the level table on the terminal.
#   tools/render_fiber.sh [OUTDIR]        tools/render_fiber.sh levels     (the level table only)
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
LIVE=build/gen_listen
mkdir -p "$LIVE" build/gen build/host
"$PY" tools/gen_samples.py "$LIVE/samples.h" >/dev/null
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 "$PY" tools/gen_packs.py "$LIVE/packs.h"
mkdir -p build/gen && "$PY" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
"$PY" tools/gen_presets.py "$LIVE/presets.h"
[ -f build/gen/wavetables.h ] || "$PY" tools/gen_wavetables.py build/gen/wavetables.h >/dev/null
"$PY" tools/packs.py variants > build/host/fiber_variants.tsv
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -DPLAT_HOST -I"$LIVE" -Iapp/dsp -Ibase/include -Ibuild/gen \
    -o build/host/render_fiber tools/render_fiber.c app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c \
    app/dsp/sample.c app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c -lm
if [ "$1" = levels ]; then
    build/host/render_fiber build/host/fiber_variants.tsv /dev/null levels
else
    OUT="${1:-../docs/superpowers/audio/fiber/listen}"
    mkdir -p "$OUT"
    rm -f "$OUT"/*.wav
    build/host/render_fiber build/host/fiber_variants.tsv "$OUT"
fi
