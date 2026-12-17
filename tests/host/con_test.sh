#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOM-8 Constellation tests (app/seq/constellation.c, con_tables.c): the tables, the primitives, the invariants, the
# lock against the verified prototype, agreement with the Python reference, the view, the spin and configuration
# derivation, the spin clamp model and the build manifests. The engine has no libm; the test programs use it.
#   sh tests/host/con_test.sh
#   CON_GOLDEN=DIR          the prototype's golden event files (default: the owner's seq-port/constellation/golden)
#   CON_SNAP_GOLDEN=FILE    the full scale-snap golden (default: seq-port/constellation/snap_golden.txt)
#   CON_FAST=1              skip the slow runs (the full snap golden, the spin model)
#   CON_SKIP_AGREE=1        accept a missing golden directory / snap golden (the run then ends ok, with SKIPPED lines)
# The golden data (17 MB, 5.8 MB gzipped: over the 5 MB limit for the repository) is the owner's and is not committed. Without
# it the agreement floors and the full snap golden do not run: the script says SKIPPED and exits 1 unless CON_SKIP_AGREE=1,
# and port_all.sh lists every SKIPPED line at its end.
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
GOLDEN="${CON_GOLDEN:-../seq-port/constellation/golden}"
SNAPFULL="${CON_SNAP_GOLDEN:-../seq-port/constellation/snap_golden.txt}"
B=build/host
MISSING=""
mkdir -p "$B"
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, pattern.h: tools/mods.py, from the environment)
INC="-Ibuild/gen -Iapp/seq -Itests/host"
STRICT="-O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror}"
LAX="-O2 -ffp-contract=off -std=c99 -Wall -Wextra"
ENG="app/seq/constellation.c app/seq/con_tables.c"
# the lock and the agreement hold the engine to the prototype and to Calc III, whose catalogs 0..20 are Calc III's 5..8
# stars: they link the test-only tables baked from Calc III (tools/stars/bake_catalog.py --calc3) instead
ENG3="app/seq/constellation.c tests/host/con_tables_calc3.c"

run() {   # run NAME CMD...: the last 25 lines of the output shown, the command's status kept
    log="$B/$1.out"
    shift
    if "$@" > "$log" 2>&1; then
        tail -n 25 "$log"
    else
        tail -n 40 "$log"
        echo "FAILED: $*"
        exit 1
    fi
}

echo "== catalog data (tools/stars/catalog.py)"
run con_catalog python3 -I tests/host/con_catalog_check.py

echo "== tables"
$CC $STRICT $INC -c app/seq/con_tables.c -o "$B/con_tables.o"
$CC $STRICT $INC -c tests/host/con_tables_calc3.c -o "$B/con_tables_calc3.o"
# the Calc III table keeps the prototype's 0..20 and the firmware's 21..26 (a re-bake of one without the other is caught)
C3REN="-Dcon_sin_q15=c3_sin_q15 -Dcon_stars=c3_stars -Dcon_star_r8=c3_star_r8 -Dcon_cat_start=c3_cat_start -Dcon_cat_line=c3_cat_line -Dcon_cat_line_start=c3_cat_line_start -Dcon_cat_name=c3_cat_name"
RREN="-Dcon_sin_q15=r_sin_q15 -Dcon_stars=r_stars -Dcon_star_r8=r_star_r8 -Dcon_cat_start=r_cat_start -Dcon_cat_name=r_cat_name"
$CC $LAX $INC $C3REN -c tests/host/con_tables_calc3.c -o "$B/con_tables_c3ren.o"
$CC $LAX -Itests/host/ref $RREN -c tests/host/ref/con_tables.c -o "$B/con_tables_rren.o"
$CC $LAX $INC -o "$B/con_calc3_sync_test" tests/host/con_calc3_sync_test.c app/seq/con_tables.c "$B/con_tables_c3ren.o" "$B/con_tables_rren.o"
run con_calc3_sync "$B/con_calc3_sync_test"
$CC $LAX $INC -o "$B/con_tables_test" tests/host/con_tables_test.c app/seq/con_tables.c -lm
run con_tables "$B/con_tables_test"

echo "== engine files, strict"
$CC $STRICT $INC -c app/seq/constellation.c -o "$B/constellation.o"

echo "== primitives (sine, density, gate, Q24, div3, scale snap)"
$CC $LAX $INC -DCON_TEST_HOOKS -o "$B/con_prims_test" tests/host/con_prims_test.c $ENG -lm
run con_prims "$B/con_prims_test" tests/fixtures/con_snap_min.txt
grep -q "^snap table: 768 (mask,root) rows, 0 mismatches; 512 pitch checks incl. clamp edges, 0 mismatches" "$B/con_prims.out"
if [ -n "${CON_FAST:-}" ]; then
    echo "SKIPPED full snap golden (CON_FAST)"
elif [ -f "$SNAPFULL" ]; then
    run con_prims_full "$B/con_prims_test" "$SNAPFULL"
    grep -q "^snap table: 49140 (mask,root) rows, 0 mismatches; 6144 pitch checks incl. clamp edges, 0 mismatches" "$B/con_prims_full.out"
else
    echo "SKIPPED full snap golden: no $SNAPFULL"
    MISSING=1
fi

echo "== invariants"
$CC $LAX $INC -o "$B/con_inv_test" tests/host/con_inv_test.c $ENG
run con_inv "$B/con_inv_test"

echo "== lock against the prototype (bit-exact digests, 132 configs)"
$CC $LAX $INC -o "$B/con_lock_test" tests/host/con_lock_test.c $ENG3
run con_lock "$B/con_lock_test" tests/fixtures/con_lock.txt

echo "== agreement with the Python reference (floors)"
if [ -n "${CON_SKIP_AGREE:-}" ]; then
    echo "SKIPPED agreement floors (CON_SKIP_AGREE)"
elif [ ! -d "$GOLDEN" ]; then
    echo "SKIPPED agreement floors and full snap golden: no golden data ($GOLDEN)"
    MISSING=1
else
    $CC $LAX $INC -DCON_DEBUG -DCON_TEST_HOOKS -o "$B/con_agree" tests/host/con_agree.c $ENG3 -lm
    run con_agree "$B/con_agree" "$GOLDEN"/*.txt
    grep -q "^floors ok: 110006 events, full-exact 107240, within one tick 110001, gate 0, missing 5, extra 8" "$B/con_agree.out"
fi

echo "== view (shares the engine's rotation)"
$CC $LAX $INC -DCON_DEBUG -o "$B/con_view_test" tests/host/con_view_test.c $ENG
run con_view "$B/con_view_test"

echo "== spin to rates"
$CC $LAX $INC -o "$B/con_spin_test" tests/host/con_spin_test.c $ENG -lm
run con_spin "$B/con_spin_test"

echo "== configuration derivation"
$CC $LAX -Ibuild/gen -Iapp/seq -Itests/host -o "$B/con_cfg_test" tests/host/con_cfg_test.c app/seq/constellation.c app/seq/con_tables.c app/seq/pattern.c -lm
run con_cfg "$B/con_cfg_test"

echo "== spin clamp model (CON_SPIN_MAX_* against the cost model; slow)"
if [ -n "${CON_FAST:-}" ]; then
    echo "SKIPPED spin clamp model (CON_FAST)"
else
    $CC $LAX $INC -o "$B/con_spin_model" tests/host/con_spin_model.c $ENG -lm
    run con_spin_model "$B/con_spin_model" --check
fi

echo "== ui texts"
$CC $LAX $INC -o "$B/con_ui_test" tests/host/con_ui_test.c $ENG -lm
run con_ui "$B/con_ui_test"

echo "== build manifests"
run con_build python3 -I tests/host/con_build_check.py

if [ -n "$MISSING" ] && [ -z "${CON_SKIP_AGREE:-}" ]; then
    echo "con_test: INCOMPLETE: golden data missing (see SKIPPED above); set CON_GOLDEN / CON_SNAP_GOLDEN, or CON_SKIP_AGREE=1 to accept"
    exit 1
fi
echo "con_test: ok"
