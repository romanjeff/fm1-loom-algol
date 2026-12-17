#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOM-8's generator knobs over the packed record (seq/gen_edit.c): pure, built with pattern.c (the record codec it is cross-checked against).
# Nebula's views call nebula.c (neb_speed_text, neb_rate_cap: Nebula round Task 6), which links constellation.c's helpers.
#   sh tests/host/gen_edit_test.sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST \
    -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include \
    -o build/host/gen_edit_test tests/host/gen_edit_test.c app/seq/gen_edit.c app/seq/pattern.c \
    app/seq/nebula.c app/seq/neb_tables.c app/seq/constellation.c app/seq/con_tables.c
build/host/gen_edit_test
