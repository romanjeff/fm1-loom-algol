#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The Euclid writer's tests: properties (always), then the Calc III oracle (20,000 cases x 64 steps; BAKE_CASES=N
# for fewer). The oracle needs the owner's Calc III source (checksum-pinned); without it that part is skipped, loudly.
#   sh tests/host/euclid_bake_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
FLAGS="-O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST -Ibuild/gen -Iapp/seq"
CASES="${BAKE_CASES:-20000}"
ORACLE_SRC="${CALC3_EUCLIDEAN:-../calc3-seq/src/calc3/engine/euclidean.py}"
ORACLE_SHA=8a7026aa4755b5ed62537a64eec6e64bdbd769df1418d6c4d4666045597dfa0a
mkdir -p build/host
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, pattern.h: tools/mods.py, from the environment)
# each step's output is kept in build/host/euclid_bake_<step>.log and its exit status is named on failure (a first run once
# reported FAIL with every check passing in the log; the status says which step it was)
step() {
    name=$1
    shift
    rc=0
    "$@" > "build/host/euclid_bake_$name.log" 2>&1 || rc=$?
    cat "build/host/euclid_bake_$name.log"
    if [ "$rc" -ne 0 ]; then
        echo "euclid_bake_test.sh: FAILED step '$name' with exit status $rc: $*"
        exit "$rc"
    fi
}
step build_test $CC $FLAGS -o build/host/euclid_bake_test tests/host/euclid_bake_test.c app/seq/euclid.c app/seq/pattern.c
step run_test build/host/euclid_bake_test
if [ ! -f "$ORACLE_SRC" ]; then
    echo "SKIPPED the Calc III oracle: no $ORACLE_SRC"
    exit 0
fi
if [ "$(shasum -a 256 < "$ORACLE_SRC" | cut -d' ' -f1)" != "$ORACLE_SHA" ] && [ -z "${ORACLE_ANY:-}" ]; then
    echo "Calc III euclidean.py changed since the oracle was written: re-read it, then ORACLE_ANY=1"
    exit 2
fi
step gen_cases "$PY" -I tests/host/gen_bake_oracle.py build/host/bake_cases.txt "$CASES" "$ORACLE_SRC"
step build_oracle $CC $FLAGS -o build/host/euclid_bake_oracle tests/host/euclid_bake_oracle.c app/seq/euclid.c app/seq/pattern.c
step run_oracle build/host/euclid_bake_oracle build/host/bake_cases.txt "$CASES"
