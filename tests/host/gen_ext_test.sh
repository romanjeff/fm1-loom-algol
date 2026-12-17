#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The EXTENDED generator records (pattern.c, kind 3): layout, tables, defaults, round trips, clamp, fuzz.
#   sh tests/host/gen_ext_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
mkdir -p build/host
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, pattern.h: tools/mods.py, from the environment)
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST -Ibuild/gen -Iapp/seq \
    -o build/host/gen_ext_test tests/host/gen_ext_test.c app/seq/pattern.c
build/host/gen_ext_test
