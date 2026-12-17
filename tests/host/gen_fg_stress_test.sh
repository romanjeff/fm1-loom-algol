#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fugue Task 15 (the plan's Step 1, t_fg_stress): the fugue machine's stress on the Deep Hauser fugue configuration
# (LOOM_MODS=jacquard,voile,song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=fiber). The scenario is written by
# tests/host/gen_fg_stress_test.c (what it plays and checks: its header) and run on that simulator twice: each run must
# pass, and the second's note log (its hash in order, its timed set and count, notelogh) must equal the first's, and its
# timed MIDI log (midi_out.txt) the first's byte for byte (bit-identical from the start; fg T15 fix, review m-6: the
# onset times too).
# A stuck note (the sequencer's note off never sent: seqheld, held at the stop; restrike, a note started on a tag still
# held, which a later note off on that tag would hide) is named as such.
#   sh tests/host/gen_fg_stress_test.sh [SIMULATOR]   (none: built here, kept as app/build/host/loom_dhfuguelive_host;
#                                                       tests/run_tests.sh passes its own)
set -eu
cd "$(dirname "$0")/../.."
SIM="${1:-}"
mkdir -p build/host build/gen
if [ -z "$SIM" ]; then
    LOOM_MODS=jacquard,voile,song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=fiber sh build.sh --host > build/host_dhfuguelive.log 2>&1 ||
        { tail -20 build/host_dhfuguelive.log; exit 1; }
    cp app/build/host/loom_host app/build/host/loom_dhfuguelive_host
    "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's own mods.h again)
    SIM=app/build/host/loom_dhfuguelive_host
fi
${CC:-cc} -O2 -std=c99 -Wall -Wextra -Werror -o build/host/gen_fg_stress_test tests/host/gen_fg_stress_test.c
build/host/gen_fg_stress_test > build/gen/fg_stress.xy
RC=0
for r in 1 2; do
    OUT=app/build/scenarios/fg_stress_$r
    rm -rf "$OUT" && mkdir -p "$OUT"
    "$SIM" build/gen/fg_stress.xy "$OUT" > "$OUT/run.log" 2>&1 || true
    if grep -q '^[[:space:]]*FAIL' "$OUT/run.log"; then
        grep '^[[:space:]]*FAIL' "$OUT/run.log" | head -20
        grep -q 'FAIL expect seqheld\|FAIL expect restrike' "$OUT/run.log" &&
            { echo "  stuck note:"; grep '  seqheld: track\|FAIL expect restrike' "$OUT/run.log" | sed 's/^/  /'; }
        echo "FAIL t_fg_stress run $r (see $OUT/run.log)"
        RC=1
    fi
done
[ $RC = 0 ] || exit 1
H1=$(grep -m1 'notelogh:' app/build/scenarios/fg_stress_1/run.log); H2=$(grep -m1 'notelogh:' app/build/scenarios/fg_stress_2/run.log)
if [ -z "$H1" ] || [ "$H1" != "$H2" ]; then
    echo "FAIL t_fg_stress: the second run's note log is not the first's ($H1 / $H2)"
    exit 1
fi
if [ ! -s app/build/scenarios/fg_stress_1/midi_out.txt ] ||
   ! cmp -s app/build/scenarios/fg_stress_1/midi_out.txt app/build/scenarios/fg_stress_2/midi_out.txt; then
    echo "FAIL t_fg_stress: the second run's timed MIDI log is not the first's (midi_out.txt)"
    exit 1
fi
L=app/build/scenarios/fg_stress_1/run.log
echo "  ok t_fg_stress: $(grep -c '^  ok' $L) checks a run, two runs, the note log and the timed MIDI log the same ($H1)"
grep 'said!: BAKE\|said!: NEW THEME\|said!: ALL NOTES' $L | sort | uniq -c | sed 's/^/    /'
grep 'fglate\|gendrop' $L | sed 's/^ *ok /    /'
