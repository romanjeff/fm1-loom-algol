#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Builds and runs seqhash_test.c and compares its line with port/seq_stream_baseline.txt.
#   sh tests/host/seqhash_test.sh            compare
#   sh tests/host/seqhash_test.sh record     record the baseline (only on the pristine app/ of baseline-b524b20)
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST \
    -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include \
    -o build/host/seqhash_test tests/host/seqhash_test.c app/seq/seq.c app/seq/pattern.c app/seq/constellation.c app/seq/con_tables.c app/seq/euclid.c app/seq/nebula.c app/seq/neb_tables.c
build/host/seqhash_test > build/host/seqhash.out
cat build/host/seqhash.out
if [ "${1:-}" = "record" ]; then
    git diff --quiet baseline-b524b20 -- app tests/host/seq_test.c || { echo "app/ differs from baseline-b524b20: record only on the pristine sequencer"; exit 1; }
    cp build/host/seqhash.out port/seq_stream_baseline.txt
    echo "recorded port/seq_stream_baseline.txt"
    exit 0
fi
[ -f port/seq_stream_baseline.txt ] || { echo "no baseline: sh tests/host/seqhash_test.sh record"; exit 1; }
diff port/seq_stream_baseline.txt build/host/seqhash.out && echo "seqhash: identical to the baseline"
