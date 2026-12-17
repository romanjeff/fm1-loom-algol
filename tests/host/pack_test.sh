#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The packs' shared voice (tests/host/pack_test.c): dsp/pack.c with dsp/sample.c alone (the factory set built in: the
# pack cores; and dsp/pack_kit.c, the sewing bands), as the firmware's o2 units are built (-O2, no fused multiply-add, no double promotion).
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host build/gen
PY="${PYTHON:-python3}"
"$PY" tools/gen_samples.py build/gen/samples.h build/gen/wav >/dev/null
"$PY" tools/gen_mods.py build/gen/mods.h        # (pack_kit.h's drumline.h, synth.h: t_div_x reads the sewing bands)
"$PY" tools/gen_packs.py build/gen/packs.h
${CC:-cc} -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST -Iapp/dsp \
    -Ibase/include -Ibuild/gen -o build/host/pack_test tests/host/pack_test.c app/dsp/pack.c app/dsp/sample.c \
    app/dsp/pack_kit.c -lm
build/host/pack_test
