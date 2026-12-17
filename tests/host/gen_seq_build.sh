#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Builds and runs one generator test (gen_timer_test, gen_groove_test or gen_equiv_test).
#   sh tests/host/gen_seq_build.sh gen_timer_test
# Each test file #includes app/seq/seq.c itself (the statics are the unit under test), so seq.c is not on the link
# line. The oracle objects are the frozen prototype (gen_ref_build.sh). The prototype holds at most 8 stars and knows
# only Calc III's 21 catalogs, so the tests that compare the sequencer with it (gen_equiv_test, gen_groove_test: tg_ref) link
# the test-only tests/host/con_tables_calc3.c (Calc III's stars for catalogs 0..20) in place of app/seq/con_tables.c;
# tg_flat (gen_ref.h) hands the oracle the catalog number. Every other test links the firmware's tables.
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
OUT="${GEN_TEST_OUT:-build/host/gen}"
# (-Wno-unused-function: the test files share one harness header and use different parts of it; seq.c itself is still
# compiled with -Wunused-function by seq_test.sh and seqhash_test.sh, so an unused production function is caught there)
FLAGS="-O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wno-unused-function -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include -Itests/host ${GEN_EXTRA:-}"
sh tests/host/gen_ref_build.sh > /dev/null
case "$1" in
    gen_equiv_test|gen_groove_test) TABLES=tests/host/con_tables_calc3.c ;;   # they compare with the oracle (tg_ref)
    *) TABLES=app/seq/con_tables.c ;;
esac
$CC $FLAGS -o "$OUT/$1" "tests/host/$1.c" app/seq/pattern.c app/seq/constellation.c app/seq/euclid.c app/seq/nebula.c app/seq/neb_tables.c "$TABLES" \
    "$OUT/ref_con.ref.o" "$OUT/constellation.ref.o" "$OUT/con_tables.ref.o"
"$OUT/$1"
