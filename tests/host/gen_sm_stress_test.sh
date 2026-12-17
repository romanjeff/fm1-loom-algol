#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 18 (the plan's Task 20 Step 1, t_sm_stress): the song machine's stress on the Deep Hauser song
# configuration (LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber: no Jacquard, no Voile, the Fiber pack). The scenario is
# written by tests/host/gen_sm_stress_test.c (what it plays and checks: its header) and run on that simulator.
#   sh tests/host/gen_sm_stress_test.sh [SIMULATOR]   (none: built here, kept as app/build/host/loom_dhsong_host;
#                                                       tests/run_tests.sh passes its own)
set -eu
cd "$(dirname "$0")/../.."
SIM="${1:-}"
if [ -z "$SIM" ]; then
    LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber sh build.sh --host > build/host_dhsong.log 2>&1 ||
        { tail -20 build/host_dhsong.log; exit 1; }
    cp app/build/host/loom_host app/build/host/loom_dhsong_host
    SIM=app/build/host/loom_dhsong_host
fi
mkdir -p build/host build/gen
${CC:-cc} -O2 -std=c99 -Wall -Wextra -Werror -o build/host/gen_sm_stress_test tests/host/gen_sm_stress_test.c
build/host/gen_sm_stress_test > build/gen/sm_stress.xy
OUT=app/build/scenarios/sm_stress
rm -rf "$OUT" && mkdir -p "$OUT"
if "$SIM" build/gen/sm_stress.xy "$OUT" > "$OUT/run.log" 2>&1 && ! grep -q '^[[:space:]]*FAIL' "$OUT/run.log"; then
    echo "  ok t_sm_stress: $(grep -c '^  ok' "$OUT/run.log") checks ($(tail -1 "$OUT/run.log"))"
    grep 'bakehalf: scene\|said!: BAKE\|NOTES DROPPED' "$OUT/run.log" | sort | uniq -c | sed 's/^/    /'
    tail -12 "$OUT/run.log" | grep 'gendrop\|ksrefused\|sndrefused' | sed 's/^ *ok /    /'   # (the refusals at the end)
else
    grep '^[[:space:]]*FAIL' "$OUT/run.log" | head -20
    echo "FAIL t_sm_stress (see $OUT/run.log)"
    exit 1
fi
