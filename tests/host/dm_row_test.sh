#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The kit's model numbers (tests/host/dm_row_test.c), built over the packs x live grid (ps P1), the pack flags from
# tools/gen_packs.py's env as a build's manifest sets them, every variable named (none left to a default):
#   packs {none, fiber, photo, both} x live {0, 1} (each pack's flag the same), and both packs with one of them live:
#   fiber 1 photo 0 (the default simulator's) and fiber 0 photo 1. Each with its own samples.h (the cores' enum and the
#   sample model's live core rows)
#   sh tests/host/dm_row_test.sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
PY="${PYTHON:-python3}"
mkdir -p build/host build/gen
for cfg in "none - 0 0" "none - 1 1" "fiber fiber 0 0" "fiber fiber 1 1" "photo photo 0 0" "photo photo 1 1" \
           "both fiber,photo 0 0" "both fiber,photo 1 1" "both fiber,photo 1 0" "both fiber,photo 0 1"; do
    set -- $cfg
    packs=$2
    [ "$packs" = - ] && packs=
    g=build/gen_packs_$1_$3$4
    mkdir -p $g
    LOOM_PACKS="$packs" LOOM_FIBER_LIVE=$3 LOOM_PHOTO_LIVE=$4 "$PY" tools/gen_packs.py $g/packs.h
    LOOM_PACKS="$packs" LOOM_FIBER_LIVE=$3 LOOM_PHOTO_LIVE=$4 "$PY" tools/gen_samples.py $g/samples.h >/dev/null
    ${CC:-cc} -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST -I$g -Iapp/dsp \
        -Ibase/include -Ibuild/gen -o build/host/dm_row_test_$1_$3$4 tests/host/dm_row_test.c app/dsp/drumline.c \
        app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c \
        app/dsp/pack_photo.c -lm
    build/host/dm_row_test_$1_$3$4
done
