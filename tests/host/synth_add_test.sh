#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# up R1 (OWNER 2026-12-15: Jacquard and Voile in Deep Hauser and BeatNick too): what a build without the two saved sounds
# the same on the build with them. The stores: tests/fixtures/rc1_bn.proj and rc1_dh.proj, saved by BeatNick RC1's and
# Deep Hauser RC1's own simulators (a compose project with two user presets, a song with a hand-picked sound and a user
# preset in its scene, then a fugue or a second song; their make_*.xy); BeatNick's store on Deep Hauser's two as well, for
# a fugue there (RC1's Deep Hauser had no fugue). Each is opened, played and saved again (tests/scenarios/synthadd/render.xy) on the simulator with
# the module list of before (OLD_*: song,fugue) and on today's (NEW_*), both from this tree: every WAV, the timed MIDI
# log and the store saved again must be the same, byte for byte. Nothing here is pinned, so a change of the sound itself
# needs no re-pin; against the RC1 programs' own audio: task R1's report.
#   tests/host/synth_add_test.sh OLD_DH NEW_DH OLD_BN NEW_BN [OUT]
# (tests/run_tests.sh: ${LN}_dhold_host, _dhfuguelive_host, _bnold_host, _bnfuguelive_host)
set -u
cd "$(dirname "$0")/../.."
ODH=$1; NDH=$2; OBN=$3; NBN=$4; OUT=${5:-app/build/tests/synth_add}
S=tests/scenarios/synthadd/render.xy
FAIL=0
rm -rf "$OUT"; mkdir -p "$OUT" build/gen
play() {   # play NAME HOST STORE SCENARIO
    mkdir -p "$OUT/$1"
    rm -f build/gen/synth_add_out.store
    cp "$3" build/gen/synth_add.store
    LOOM_LOAD=0 "$2" "$4" "$OUT/$1" > "$OUT/$1.log" 2>&1 || { echo "FAIL $1: the run stopped"; tail -3 "$OUT/$1.log"; FAIL=1; return; }
    grep 'FAIL' "$OUT/$1.log" && FAIL=1
    cp build/gen/synth_add_out.store "$OUT/$1/out.store"
}
pair() {   # pair NAME OLD NEW STORE
    play "$1.old" "$2" "$4" $S; play "$1.new" "$3" "$4" $S
    n=0
    for f in p1.wav p2.wav p3.wav u.wav midi_out.txt out.store; do
        if [ ! -s "$OUT/$1.old/$f" ]; then echo "FAIL $1: no $f"; FAIL=1
        elif cmp -s "$OUT/$1.old/$f" "$OUT/$1.new/$f"; then n=$((n + 1))
        else echo "FAIL $1: $f differs with Jacquard and Voile built in"; FAIL=1; fi
    done
    # (not silence, and not four copies of one sound)
    d=$(for f in p1 p2 p3 u; do od -An -v -tx1 "$OUT/$1.new/$f.wav" | tr -d ' 0\n' | head -c 200 | wc -c; done | awk '$1 >= 200' | wc -l)
    u=$(cd "$OUT/$1.new" && sha256sum p1.wav p2.wav p3.wav u.wav | cut -c1-64 | sort -u | wc -l)
    [ "$d" = 4 ] && [ "$u" = "${5:-4}" ] || { echo "FAIL $1: $d of 4 files sound, $u different"; FAIL=1; }
    echo "  $1: $n of 6 the same"
}
pair t_bn_rc1 "$OBN" "$NBN" tests/fixtures/rc1_bn.proj
pair t_dh_rc1 "$ODH" "$NDH" tests/fixtures/rc1_dh.proj
pair t_dh_fugue "$ODH" "$NDH" tests/fixtures/rc1_bn.proj
[ $FAIL = 0 ] && echo "synth_add: 0 failures" || echo "synth_add: FAILED"
exit $FAIL
