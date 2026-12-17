#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The factory set in the bank, as on the FM-1 (tests/host/factory_test.c): sample.c without the factory samples
# built in (SMP_FACT_MOVED), against an old bank (two user samples from the drums' WAVs, then the factory set: their
# entries ignored since Fiber Art Task 3b) and one of the user samples alone (tests/host/make_banks.py); then the same in
# BeatNick's configuration (LOOM_PACKS=photo, PhotoSynthesis live by default since ps P9: its own samples.h and its own
# old bank, the drums and PhotoSynthesis' cores).
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host build/gen
PY="${PYTHON:-python3}"
"$PY" tools/gen_samples.py build/gen/samples.h build/gen/wav >/dev/null
"$PY" tests/host/make_banks.py legacybuilt build/gen/legacy_built.bin   # (every pack's cores: the simulator's set)
"$PY" tests/host/make_banks.py nofactory build/gen/nofactory_bank.bin
# (each configuration its own samples.h and old bank, its pack variables named, none left to the environment: the
# default simulator's, every pack live; BeatNick's, PhotoSynthesis alone)
for cfg in "all - 0 16" "photo photo 8 8"; do
    set -- $cfg
    G=build/gen_ft_$1
    mkdir -p $G
    e="env -u LOOM_PACKS -u LOOM_FIBER_LIVE -u LOOM_PHOTO_LIVE"
    [ "$2" = - ] || e="$e LOOM_PACKS=$2"
    $e "$PY" tools/gen_samples.py $G/samples.h >/dev/null
    $e "$PY" tests/host/make_banks.py legacybuilt $G/legacy_built.bin
    ${CC:-cc} -O2 -std=c99 -Wall -Wextra -Werror -DPLAT_HOST -DSMP_FACT_MOVED -DFT_LIVE0=$3 -DFT_NLIVE=$4 -I$G -Iapp/dsp \
        -Ibase/include -Ibuild/gen -o build/host/factory_test_$1 tests/host/factory_test.c app/dsp/sample.c -lm
    echo "-- factory_test: $1 (LOOM_PACKS $2)"
    build/host/factory_test_$1 $G/legacy_built.bin build/gen/nofactory_bank.bin
done
