#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The bank scan (tests/host/smp_scan_test.c): a bank made for the 140 KB windows, an old bank's user entries ignored
# (Fiber Art Task 3b), the sample picker's offered rows. sample.c with the factory set moved to the bank
# (SMP_FACT_MOVED). Built three times: samples.h as the environment has it (every pack, live: the default since Fiber
# Art Task 10), with LOOM_FIBER_LIVE=1 (the same, said), and with the pack held back (LOOM_FIBER_LIVE=0: no core offered).
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host build/gen build/gen_live_smp
PY="${PYTHON:-python3}"
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 LOOM_PHOTO_LIVE=0 "$PY" tools/gen_samples.py build/gen/samples.h build/gen/wav >/dev/null
                                                     # (the default simulator's: P1 fix 1, F3, not the caller's env)
env -u LOOM_PACKS LOOM_FIBER_LIVE=1 LOOM_PHOTO_LIVE=0 "$PY" tools/gen_samples.py build/gen_live_smp/samples.h >/dev/null
mkdir -p build/gen_held_smp
env -u LOOM_PACKS LOOM_FIBER_LIVE=0 LOOM_PHOTO_LIVE=0 "$PY" tools/gen_samples.py build/gen_held_smp/samples.h >/dev/null
for g in gen gen_live_smp gen_held_smp; do
    ${CC:-cc} -O2 -std=c99 -Wall -Wextra -Werror -Wno-unused-function -DPLAT_HOST -DSMP_FACT_MOVED -Iapp/dsp \
        -Ibase/include -Ibuild/$g -o build/host/smp_scan_test_$g tests/host/smp_scan_test.c app/dsp/sample.c -lm
    echo "samples.h: build/$g"
    build/host/smp_scan_test_$g
done
