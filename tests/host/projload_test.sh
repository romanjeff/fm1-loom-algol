#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOM-8 project load and save against a store (app/project.c whole; tests/host/projload_test.c says what it checks).
# Run by projstream_test.sh.
#   sh tests/host/projload_test.sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host
[ -f build/gen/wavetables.h ] || "$PY" tools/gen_wavetables.py build/gen/wavetables.h
[ -f build/gen/samples.h ] || "$PY" tools/gen_samples.py build/gen/samples.h >/dev/null
[ -f build/gen/presets.h ] || "$PY" tools/gen_presets.py build/gen/presets.h
LOOM_PACKS= "$PY" tools/gen_packs.py build/gen/packs.h   # (no pack: Algol's, BeatNick's; a pack's keys kept, silent)
mkdir -p build/gen_live build/gen_photo             # (and every pack live, and PhotoSynthesis alone live: BeatNick's,
                                                     # its own cores' enum: t_keys_fix_pack alone, --keys)
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 LOOM_PHOTO_LIVE=1 "$PY" tools/gen_packs.py build/gen_live/packs.h
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "$PY" tools/gen_packs.py build/gen_photo/packs.h
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "$PY" tools/gen_samples.py build/gen_photo/samples.h >/dev/null
for v in "" _live _photo; do
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -Wno-unused-function \
        -DPLAT_HOST -Ibuild/gen$v -Iapp -Iapp/seq -Iapp/dsp -Ibase/include -Ibuild/gen \
        -o build/host/projload_test$v tests/host/projload_test.c app/seq/pattern.c app/seq/plpages.c app/seq/mach.c \
        app/dsp/synth.c app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c \
        app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c app/dsp/bass303.c app/dsp/fx.c -lm
done
build/host/projload_test_live --keys
build/host/projload_test_photo --keys
build/host/projload_test tests/fixtures/*.bin
