#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build and run the drumline's host test (tests/host/drumline_test.c): WAVs in build/host/drum_*.wav
# (each key, and drum_beat.wav). Built three times: without the sound packs (LOOM_PACKS empty: Algol's and the Loom-Roman
# Edition's, the pack numbers silent), every pack with Fiber Art live (Deep Hauser's pack, PhotoSynthesis held back; its
# pack tests alone, "packs"), and PhotoSynthesis alone, live (BeatNick's, ps P1: its pack tests alone; its own samples.h,
# the photo cores' enum; ps P9: its kit, kits_photo.h); and every pack live (the default simulator's since ps P9; ps P5:
# the sewing machine's release compared with the Fiber-live build's)
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
mkdir -p build/host build/gen build/gen_live
[ -f build/gen/samples.h ] || "${PYTHON:-python3}" tools/gen_samples.py build/gen/samples.h >/dev/null
LOOM_PACKS= "${PYTHON:-python3}" tools/gen_packs.py build/gen/packs.h
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 LOOM_PHOTO_LIVE=0 "${PYTHON:-python3}" tools/gen_packs.py build/gen_live/packs.h
mkdir -p build/gen_photo
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "${PYTHON:-python3}" tools/gen_packs.py build/gen_photo/packs.h
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "${PYTHON:-python3}" tools/gen_samples.py build/gen_photo/samples.h >/dev/null
"${PYTHON:-python3}" tools/packs.py variants-h photo > build/gen/photo_variants.h   # (ps P7: t_photo_defaults, the variants by role)
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 LOOM_PHOTO_LIVE=0 "${PYTHON:-python3}" tools/gen_kits.py build/gen_live/kits_fiber.h   # (t_fiber_stress: the kit "Fiber Art")
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "${PYTHON:-python3}" tools/gen_kits.py build/gen_photo/kits_photo.h   # (ps P9 t_photo_kit_keys: the kit "PhotoSynthesis")
"${PYTHON:-python3}" tools/gen_909res.py build/gen/res909.bin >/dev/null   # (the 909 cymbals: the resource region)
[ -f build/gen/breaks_fset.bin ] || "${PYTHON:-python3}" tests/host/make_banks.py breaks build/gen/breaks_fset.bin
mkdir -p build/gen_both                      # (ps P5: every pack live, the sewing machine's release beside the photo glue)
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 LOOM_PHOTO_LIVE=1 "${PYTHON:-python3}" tools/gen_packs.py build/gen_both/packs.h
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 LOOM_PHOTO_LIVE=1 "${PYTHON:-python3}" tools/gen_kits.py build/gen_both/kits_fiber.h
for v in "" _live _photo _both; do
    d=; [ "$v" = _photo ] && d=-DDL_TEST_PHOTO_ONLY
    ${CC:-cc} -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST $d -Ibuild/gen$v -Iapp/dsp \
        -Ibase/include -Ibuild/gen -o build/host/drumline_test$v tests/host/drumline_test.c app/dsp/drumline.c \
        app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c -lm
done
build/host/drumline_test_live packs
# (ps P5, I2: t_sew_release_unchanged) the sewing machine's release byte for byte with PhotoSynthesis' glue built in
a=$(build/host/drumline_test_live sewrel | grep 't_sew_release_unchanged: hash')
b=$(build/host/drumline_test_both sewrel | grep 't_sew_release_unchanged: hash')
if [ -z "$a" ] || [ "$a" != "$b" ]; then
    echo "t_sew_release_unchanged: the Fiber-live and the both-live builds differ ($a / $b)                FAIL"
    exit 1
fi
echo "t_sew_release_unchanged: the both-live build's sewing release is the Fiber-live build's ($a)    ok"
build/host/drumline_test_photo packs
build/host/drumline_test
