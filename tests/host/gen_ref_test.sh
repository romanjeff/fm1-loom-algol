#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
OUT="${GEN_TEST_OUT:-build/host/gen}"
sh tests/host/gen_ref_build.sh
$CC -O2 -std=c99 -Wall -Wextra ${WERROR--Werror} -Itests/host -o "$OUT/gen_ref_test" tests/host/gen_ref_test.c \
    "$OUT/ref_con.ref.o" "$OUT/constellation.ref.o" "$OUT/con_tables.ref.o"
"$OUT/gen_ref_test"
