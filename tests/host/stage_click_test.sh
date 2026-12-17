#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 5 (spec S12: "the swap must not click"): a machine scene's sound landing at its bar line, rendered by
# the simulator and measured (tools/click_metric.py: the largest sample-to-sample step within +-20 ms of the change, in
# full scale, and the peak of what sounded in the 80 ms before), against today's firmware's own changes, measured here
# too (the references):
#   preset_ref   today's preset load on track 3 at the line (load_preset: C_ALL), a held pad "dusty pad" going to "acid"
#                (another filter, drive, resonance 100, louder: the flip a sounding voice hears is as large as it gets)
#   pad_staged   the same pad and the same sound, a machine scene's, landing at the line (the stage)
#   pad_none     the same pad held, a scene change at the line that loads nothing (the floor: the pad's own steps)
#   kit_ref      today's KIT change on kit track 1 at the line, Loom to Nylon (act_kit: the unit set up again, what rings
#                cut at once), a string (step 13) and an open hat (15) ringing into it, the beat's kick on the line
#   kit_staged   the same change, a machine scene's kit (Nylon) landing at the line: the ringing hits choke (5 ms) on
#                their old keys (drumline.h drumline_hold_keys; Task 5 fix 2)
#   kit_none     the same beat, a scene change at the line that loads nothing (the kit's floor)
#   start_staged the pad held while stopped (an audition), scene 1 in force; SEL's PLAY SONG, the song's slot 1 scene 2
#                with "acid": its sound staged before the transport starts, landing in the start's pass (Task 18b)
#   start_none   the same, slot 1's scene 2 with the same pad (the start's floor: the pad's own steps)
# The pad cases at PHASES (ms between the pad's note and the transport's start: where its waveform is at the line), the
# worst taken. Each track alone, through the whole master (LOOM_SOLO; CLICK_MST=raw for the groups' raw sum). Gates:
#   pad_staged <= 0.25 and <= kit_ref (the plan's); pad_staged <= pad_none x 1.5 (like for like: a voice sounding at
#   the line releases under its own sound, a snapshot taken at the land (synth.h synth_hold_sound; Task 5 fix 1), so the
#   swap is the pad let go, its own floor), at every phase (staged <= none x 1.5 phase by phase) and at the worst;
#   kit_staged <= kit_ref; start_staged <= 0.25 and <= start_none x 1.5 at every phase and at the worst (Task 18b: the
#   song's first slot's sound landing under a held note at the start is the line's swap). preset_ref (today's load, unchanged: the flip under a held note) and kit_none are printed for
#   comparison. Skipped without the song module.
#   sh tests/host/stage_click_test.sh   (after sh build.sh --host; the figures in build/host/stage_click.txt)
set -eu
cd "$(dirname "$0")/../.."
PY="${PYTHON:-python3}"
LN="${LOOM_NAME:-loom}"
SIM=app/build/host/${LN}_host
O=build/host/stage_click
PHASES="${PHASES:-0 3 5 8 11 14 17 21}"
if ! "$PY" -I tools/mods.py has song "${LOOM_MANIFEST:-}"; then
    echo "skip: no song module in this build"
    exit 0
fi
[ -x "$SIM" ] || { echo "no simulator $SIM: sh build.sh --host"; exit 1; }
rm -rf $O && mkdir -p $O
pre() {     # the common start: track 1 a beat, a string (13) and an open hat (15) ringing into the line
    cat <<'EOF'
wait 300
bpm 120
pat 1 1 16
hits 1 1 1 x...x...x...x...
hits 1 1 10 ............x...
hits 1 1 4 ..............x.
machnew 1
machset 1 1 pl 0
machset 1 2 pl 0
machset 1 3 pl 0
machset 1 4 pl 0
machnew 2 1
EOF
}
tail_() {   # the line and a bar after it ($1 ref: today's change, $2, just before the line's block)
    [ "$1" = ref ] || echo "cue 2"
    echo "bars 0.25"
    [ "$1" = ref ] && printf 'wait 123\nframepos\n%s\n' "$2"   # (the sixteenth before the line is 125 ms)
    printf 'bars 0.0625\nwait 20\nframepos\nbars 0.875\nwavstop\n'
}
pad() {     # $1 staged | ref | none, $2 the phase (ms)
    pre
    echo "machsnd 1 3 knit dusty_pad"
    case $1 in
    staged) echo "machsnd 2 3 knit acid" ;;
    none) echo "machsnd 2 3 knit dusty_pad" ;;
    ref) echo "machsnd 2 3 knit 0" ;;
    esac
    printf 'scene 1\nwait 50\nframepos\nwav click.wav\nplay 3 60 on 100\nwait %s\ntap PLAY\nbars 0.75\n' "$2"
    tail_ "$1" "preset 3 acid"
}
start() {   # $1 staged | none, $2 the phase (ms): the pad held while stopped, then SEL's PLAY SONG (slot 1: scene 2)
    pre
    echo "machsnd 1 3 knit dusty_pad"
    [ "$1" = staged ] && echo "machsnd 2 3 knit acid" || echo "machsnd 2 3 knit dusty_pad"
    printf 'song 2:1\nscene 1\nwait 50\nframepos\nwav click.wav\nplay 3 60 on 100\nwait 80\ntap HOME\nwait 20\ntap SEL\nwait 20\n'
    printf 'row PLAY SONG\nwait %s\ntap SEL\nbars 0.25\nexpect scene 2\nexpect sndlate 0\nframepos\nbars 0.5\nwavstop\n' "$2"
}
kit() {     # $1 staged (scene 2's kit Nylon) | ref (KIT Nylon at the line) | none (scene 2's kit the same Loom)
    pre
    echo "machsnd 1 1 kit Loom"
    [ "$1" = staged ] && echo "machsnd 2 1 kit Nylon" || echo "machsnd 2 1 kit Loom"
    printf 'scene 1\nwait 50\nframepos\nwav click.wav\ntap PLAY\nbars 0.75\n'
    tail_ "$1" "kitload 1 1"
}
run() {     # $1 name, $2 solo, $3 2: the change is the second framepos (before it), else the last one's scene change;
            # stdin: the script. Prints "name: change at F, step S at F peak P"; the step into $O/$1.step
    mkdir -p $O/$1
    cat > $O/$1.xy
    LOOM_LOAD=0 LOOM_SOLO=$2 LOOM_MST=${CLICK_MST:-all} "$SIM" $O/$1.xy $O/$1 > $O/$1.log 2>&1 || { tail -5 $O/$1.log; exit 1; }
    ! grep -q FAIL $O/$1.log || { grep FAIL $O/$1.log; exit 1; }
    w=$(grep '^framepos' $O/$1.log | sed -n 1p | awk '{print $2}')
    if [ "$3" = 2 ]; then
        at=$(grep '^framepos' $O/$1.log | sed -n 2p | awk '{print $2}')
    else
        at=$(grep '^framepos' $O/$1.log | tail -1 | awk '{print $4}')
    fi
    m=$("$PY" -I tools/click_metric.py $O/$1/click.wav $((at - w)) 20)
    echo "$1: change at $((at - w)), $m" | tee -a build/host/stage_click.txt
    echo "$m" | awk '{print $2}' > $O/$1.step
}
worst() { cat "$@" | sort -g | tail -1; }   # the largest of the files' steps
: > build/host/stage_click.txt
BADP=""
for p in $PHASES; do
    pad ref $p | run preset_ref_$p 3 2
    pad staged $p | run pad_staged_$p 3 3
    pad none $p | run pad_none_$p 3 3
    "$PY" -I -c "import sys; sys.exit(0 if float(sys.argv[1]) <= 1.5 * float(sys.argv[2]) else 1)" \
        "$(cat $O/pad_staged_$p.step)" "$(cat $O/pad_none_$p.step)" || BADP="$BADP $p"
done
kit ref | run kit_ref 1 2
for p in $PHASES; do
    start staged $p | run start_staged_$p 3 3
    start none $p | run start_none_$p 3 3
    "$PY" -I -c "import sys; sys.exit(0 if float(sys.argv[1]) <= 1.5 * float(sys.argv[2]) else 1)" \
        "$(cat $O/start_staged_$p.step)" "$(cat $O/start_none_$p.step)" || BADP="$BADP start:$p"
done
kit staged | run kit_staged 1 3
kit none | run kit_none 1 3
[ -z "$BADP" ] || echo "FAIL: pad_staged (or start_staged: start:) over 1.5 x its none at phase(s)$BADP" | tee -a build/host/stage_click.txt
R=$(worst $O/preset_ref_*.step) S=$(worst $O/pad_staged_*.step) N=$(worst $O/pad_none_*.step)
SS=$(worst $O/start_staged_*.step) SN=$(worst $O/start_none_*.step)
K=$(cat $O/kit_ref.step) KS=$(cat $O/kit_staged.step) KN=$(cat $O/kit_none.step)
"$PY" -I -c "import sys; r, s, n, k, ks, kn = map(float, sys.argv[1:7]); \
ss, sn = map(float, sys.argv[8:10]); \
ok = s <= 0.25 and s <= k and s <= n * 1.5 and ks <= k and ss <= 0.25 and ss <= sn * 1.5 and not sys.argv[7].strip(); \
print(f'worst over the phases: pad_staged {s:.4f}, preset_ref {r:.4f}, pad_none {n:.4f}; kit_ref {k:.4f}, kit_staged {ks:.4f}, kit_none {kn:.4f}; start_staged {ss:.4f}, start_none {sn:.4f}'); \
print(('ok' if ok else 'FAIL') + f': pad_staged <= 0.25, <= kit_ref and <= pad_none x 1.5 ({n * 1.5:.4f}); kit_staged <= kit_ref; start_staged <= 0.25 and <= start_none x 1.5 ({sn * 1.5:.4f})'); \
sys.exit(0 if ok else 1)" "$R" "$S" "$N" "$K" "$KS" "$KN" "$BADP " "$SS" "$SN" > $O/verdict.txt && rc=0 || rc=$?
cat $O/verdict.txt | tee -a build/host/stage_click.txt
exit $rc
