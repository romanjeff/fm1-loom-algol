#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Builds the frozen prototype into three objects with every exported symbol renamed ref_*; verifies its checksum first.
#   sh tests/host/gen_ref_build.sh        objects land in ${GEN_TEST_OUT:-build/host/gen}
# The oracle is always built with plain cc (REF_CC to override), also when the tests are built with sanitizers.
set -eu
cd "$(dirname "$0")/../.."
CC="${REF_CC:-cc}"
OUT="${GEN_TEST_OUT:-build/host/gen}"
mkdir -p "$OUT"
( cd tests/host/ref && shasum -a 256 -c SOURCE.sha256 > /dev/null ) || { echo "tests/host/ref differs from SOURCE.sha256"; exit 1; }
REN="-Dcon_reset=ref_con_reset -Dcon_tick=ref_con_tick -Dcon_build_snap=ref_con_build_snap -Dcon_dens_thr=ref_con_dens_thr -Dcon_gate_ticks=ref_con_gate_ticks -Dcon_rate_to_delta=ref_con_rate_to_delta -Dcon_div3_dbg=ref_con_div3_dbg -Dcon_sin_q15_dbg=ref_con_sin_q15_dbg -Dcon_sin_q15=ref_con_sin_q15 -Dcon_stars=ref_con_stars -Dcon_star_r8=ref_con_star_r8 -Dcon_cat_start=ref_con_cat_start -Dcon_cat_name=ref_con_cat_name"
for f in ref_con.c ref/constellation.c ref/con_tables.c; do
    $CC -O2 -std=c99 -Wall -Wextra $REN -Itests/host/ref -Itests/host -c "tests/host/$f" -o "$OUT/$(basename "$f" .c).ref.o"
done
echo "oracle objects in $OUT"
