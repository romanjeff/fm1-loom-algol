#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Builds and runs one test that includes app/seq/seq.c itself (the statics are the unit under test).
#   sh tests/host/gen_seq_run.sh TESTNAME OUTNAME [extra cc flags, for example -DGEN_NOTE_MAX=5]
# TESTNAME is tests/host/TESTNAME.c, the binary is build/host/OUTNAME. Links pattern.c, constellation.c, con_tables.c, euclid.c,
# nebula.c, neb_tables.c, song.c (with this build's style tables: the Groove player, song machine Task 10).
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
"${PYTHON:-python3}" tools/gen_styles.py build/gen/styles.h      # (the song machine's style tables, song.c's: the Groove player's, live)
CC="${CC:-cc}"
T="$1"
O="$2"
shift 2
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wno-unused-function -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST \
    -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include -Itests/host "$@" \
    -o "build/host/$O" "tests/host/$T.c" app/seq/pattern.c app/seq/constellation.c app/seq/con_tables.c app/seq/euclid.c \
    app/seq/nebula.c app/seq/neb_tables.c app/seq/song.c
"build/host/$O"
