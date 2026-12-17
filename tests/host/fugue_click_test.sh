#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fugue Task 9a, t_kit_to_synth_clean (the plan's Review Focus 3: "fugue entry turns a kit into a synth with no stuck note
# or click"), by tests/host/stage_click_test.sh's method (tools/click_metric.py: the largest sample-to-sample step within
# +-20 ms of the change, in full scale, track 1 alone through the whole master: LOOM_SOLO=1):
#   kit_ref     today's KIT change on kit track 1 at the line (stage_click_test.sh's kit_ref, its very script: a beat, a
#               string and an open hat ringing into it, Loom to Nylon), the reference
#   fug_entry   a compose project (steps on track 5, track 1's kit empty) playing, the kit's string (10) and open hat (4)
#               struck live and ringing (FG_CLICK_PACK=fiber: the sewing machine, DM_SEW, held on sound 1 beside them;
#               photo: the shutter's motor-drive burst held on sound 1 and the flash popped on sound 2, its whine charging);
#               page 1's KNOB 1 to fugue, THIS PROJECT taken mid-bar: track 1's kit becomes a synth there (ui.c fug_enter:
#               the Engine page's engine change, its hits choked). Measured at the SEL press
# Gates: fug_entry <= kit_ref; after the change, until the fugue's first line, track 1 sounds nothing (tail peak <= 0.002:
# no stuck kit or pack voice, no stray onset); no kit hit held on its old key (kitheld 0), no sequencer note held
# (seqheld 0) once stopped. Run on a fugue-live simulator only (tests/run_tests.sh: the fuguelive one).
#   FG_CLICK_SIM=SIM FG_CLICK_PACK=|fiber|photo sh tests/host/fugue_click_test.sh   (the figures in build/host/fugue_click.txt)
set -eu
cd "$(dirname "$0")/../.."
PY="${PYTHON:-python3}"
LN="${LOOM_NAME:-loom}"
SIM="${FG_CLICK_SIM:-app/build/host/${LN}_fuguelive_host}"
PACK="${FG_CLICK_PACK:-}"
O="build/host/fugue_click${PACK:+_$PACK}"
T="build/host/fugue_click${PACK:+_$PACK}.txt"
[ -x "$SIM" ] || { echo "no simulator $SIM (tests/run_tests.sh builds ${LN}_fuguelive_host)"; exit 1; }
rm -rf $O && mkdir -p $O
: > $T
run() {     # $1 name; stdin the script; the change is the second framepos (just before it)
    mkdir -p $O/$1
    cat > $O/$1.xy
    LOOM_LOAD=0 LOOM_SOLO=1 LOOM_MST=all "$SIM" $O/$1.xy $O/$1 > $O/$1.log 2>&1 || { tail -5 $O/$1.log; exit 1; }
    ! grep -q FAIL $O/$1.log || { grep FAIL $O/$1.log; exit 1; }
    w=$(grep '^framepos' $O/$1.log | sed -n 1p | awk '{print $2}')
    at=$(grep '^framepos' $O/$1.log | sed -n 2p | awk '{print $2}')
    m=$("$PY" -I tools/click_metric.py $O/$1/click.wav $((at - w)) 20)
    tl=$("$PY" -I -c "
import struct, sys, wave
w = wave.open(sys.argv[1], 'rb'); ch, r, n = w.getnchannels(), w.getframerate(), w.getnframes()
x = struct.unpack('<%dh' % (n * ch), w.readframes(n)); a = int(sys.argv[2])
lo, hi = min(n, a + int(r * 0.025)), min(n, a + int(r * 0.45))
print('%.4f' % (max((abs(v) for v in x[lo * ch:hi * ch]), default=0) / 32768.0))" $O/$1/click.wav $((at - w)))
    echo "$1: change at $((at - w)), $m, tail $tl" | tee -a $T
    echo "$m" | awk '{print $2}' > $O/$1.step
    echo "$tl" > $O/$1.tail
}
cat <<'EOF' | run kit_ref
wait 300
bpm 120
pat 1 1 16
hits 1 1 1 x...x...x...x...
hits 1 1 10 ............x...
hits 1 1 4 ..............x.
wait 50
framepos
wav click.wav
tap PLAY
bars 0.75
bars 0.25
wait 123
framepos
kitload 1 1
bars 0.0625
wait 20
framepos
bars 0.875
wavstop
EOF
{
cat <<'EOF'
wait 300
bpm 120
tap HOME
expect page Mode
expect par1.engine 8
step 5 1 1 60 100
step 5 1 9 64 100
EOF
case "$PACK" in
fiber) printf 'param 1 d1.model 64\nparam 1 d1.mode 1\n' ;;
photo) printf 'param 1 d1.model 68\nparam 1 d1.k1 48\nparam 1 d1.k5 40\nparam 1 d1.mode 1\nparam 1 d2.model 69\n' ;;
esac
cat <<'EOF'
wait 50
framepos
wav click.wav
tap PLAY
bars 0.5
play 1 10 on 120
turn K1 1
expect listopen 1
turn K1 1
expect listopen 1
expect listhas THIS_PROJECT 1
row THIS PROJECT
bars 0.125
play 1 4 on 120
EOF
case "$PACK" in
fiber) printf 'play 1 1 on 120\n' ;;
photo) printf 'play 1 1 on 120\nplay 1 2 on 120\nwait 30\nplay 1 2 off\n' ;;
esac
cat <<'EOF'
bars 0.125
press SEL
wait 30
framepos
release SEL
wait 20
expect listopen 0
expect machmode 1
expect par1.engine <8
expect kitheld 0
bars 0.75
play 1 10 off
play 1 4 off
play 1 1 off
bars 1
tap PLAY
wait 300
expect seqheld 0
expect voices_trk 1 0
wavstop
EOF
} | run fug_entry
K=$(cat $O/kit_ref.step) F=$(cat $O/fug_entry.step) TL=$(cat $O/fug_entry.tail)
"$PY" -I -c "import sys; k, f, t = map(float, sys.argv[1:4]); ok = f <= k and t <= 0.002; \
print(f'kit_ref {k:.4f}, fug_entry {f:.4f} (tail {t:.4f}); ' + ('ok' if ok else 'FAIL') + ': fug_entry <= kit_ref, tail <= 0.002'); \
sys.exit(0 if ok else 1)" "$K" "$F" "$TL" > $O/verdict.txt && rc=0 || rc=$?
echo "${PACK:-factory kit}: $(cat $O/verdict.txt)" | tee -a $T
exit $rc
