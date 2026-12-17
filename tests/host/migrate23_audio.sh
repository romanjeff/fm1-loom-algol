#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Format 23's migration keeps a format 22 project's sound: tests/fixtures/f22_dlyarp.proj (arps at every old speed, one
# past them, their locks; FX I's delay at 1/2 and 1/32D in two slots: tests/fixtures/make_f22_dlyarp.xy) played by
# tests/fixtures/render_f22_dlyarp.xy (slot 1: 4 bars at its 104 BPM, 4 at 200 where FX I's 1/2 fits the line, 2 at 60;
# slot 2, FX I at 1/32D, 2 bars) in this simulator must give the same WAVs, sample for sample, as the format 22
# simulator that saved it (2974d03, under LOOM_LOAD=0), built the same way: CONFIG default (every module, the plain
# host build) or dhsong (Deep Hauser + song: LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber). A deliberate change of
# the sound of any of it (the arp, a synth, the delay, the mix) re-pins the hashes below, from that change's simulators.
# Re-pinned by sm B5 (the players read their locks: the fixture's arp-speed and roll locks now sound): the hashes are
# format 22's simulators (2974d03) with B5's fix ported (sm/b5_bench/old22.sh), so the lock migration is heard too.
# Again by sm B5 fix 1 (M3: a SPEED lock realigns a playing arp; the fixture's speed locks over slower knobs): fix 1
# ported to the same simulators too (sm/b5_bench/old22_f1.sh). And by fix 2 (N1, N2: the realign's phase, the sixteenth
# in progress, and no second note at a line the arp just played): sm/b5_bench/old22_f2.sh. And by fix 3 (one arp
# scheduler: the pending note replaced, a late "now"'s successor back on the grid): sm/b5_bench/old22_f3.sh.
# And by up U13c (upstream fdd5480 + fec6ab7: a stolen voice attacks at once, its fade-out <= 6 ms; the fixture's renders
# steal): old22_f3.sh's simulators with 5add8d3's synth.c device hunks ported (up/tools/u13c/old22_u13c.sh; its control,
# without them, gives the previous pins exactly).
# And by up U15c (Jacquard 128 points a frame, upstream 5eae139: the fixture plays Jacquard in the default config):
# old22_u13c.sh's simulators with U15c's tools/gen_wavetables.py ported (up/tools/u15c/old22_u15c.sh; its control gives the
# previous pins exactly; dhsong, no Jacquard, unchanged).
#   sh tests/host/migrate23_audio.sh HOST [default|dhsong]
set -eu
cd "$(dirname "$0")/../.."
HOST=${1:-build/host/loom_host}
CFG=${2:-default}
case "$CFG" in
default) WANT="a:d3b5df8e3d8ba7fe9c92e1f26e9695fcd73f91e044d474e7af6b3454db6e77c3
b:ff805b00cdc363c8da560594e9b585725c00a28450d7a9acd9dbcc02f2ed88dc
c:0c58888db9052e7098995963f78dab4b8418e3d6cf66472bd73704a39e4639fc
d:3a64c3750837fe4df486b9bdf7ff3256f35e3392b02bf9b45ac7718c8acb33d6" ;;
dhsong) WANT="a:c6f38b8e7ffd1976240a274d32cdd37b324033065bbb96f1cd5e2098364af07b
b:510731a8f6ae7f1683c09f80620f9a0106fc311da35fd884255775dcc572db78
c:32b125e85b2aa7a6dad77aac6cf6463fca3d14e77dc1a2a612fc350f698669d1
d:54c85f7ea3b86bc33812792d256bcd43d7979d4f30c93c019f560252743fd20a" ;;
*) echo "migrate23_audio: CONFIG default or dhsong"; exit 2 ;;
esac
OUT=build/host/migrate23_audio_$CFG
rm -rf "$OUT"; mkdir -p "$OUT"
LOOM_LOAD=0 "$HOST" tests/fixtures/render_f22_dlyarp.xy "$OUT" > "$OUT.log" 2>&1 || { tail -5 "$OUT.log"; echo "render failed"; exit 1; }
if grep -q "^FAIL" "$OUT.log"; then grep "^FAIL" "$OUT.log"; exit 1; fi
fails=0
for want in $WANT; do
    n=${want%%:*}; h=${want#*:}
    got=$(sha256sum "$OUT/$n.wav" | cut -d' ' -f1)
    if [ "$got" = "$h" ]; then echo "  ok $n.wav ($CFG) as format 22 played it"; else echo "FAIL $n.wav ($CFG) $got, format 22's $h"; fails=1; fi
done
exit $fails
