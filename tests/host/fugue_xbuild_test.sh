#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# up U15b: a fugue project carried between Deep Hauser and Algol (OWNER 2026-12-08: the fugue machine in Algol too; it
# retires fg round 12's deviation 6, "Algol drops a fugue project's fugue bytes"), and the Algol before U15b's projects.
# Four scenarios on two simulators, the store handed on through build/gen (tests/scenarios/xbuild/):
#   t_dh_make          xb_dh_make.xy, Deep Hauser fugue-live: a fugue project, SIGNATURE on (slot 1)
#   t_dh_make_nosig    xb_dh_make_nosig.xy, the same with LOOM_SIG=0: SIGNATURE off (slot 2)
#   t_algol_loads_dh   xb_al_load.xy, Algol fugue-live: slot 2 byte for byte, slot 1 its fugue and notes (the no-pack
#                      rule's two bytes: SIGNATURE, track 5's Fiber key), each saved again (slots 2, 3)
#   t_dh_loads_algol   xb_dh_back.xy, Deep Hauser again: Algol's slot 2 = Deep Hauser's own, slot 3 the fugue as made
# and t_algol_f24: tests/scenarios/al_f24_load.xy on the Algol fugue-live simulator (a format 24 project of 8ea86a3's Algol).
#   tests/host/fugue_xbuild_test.sh DH_FUGUELIVE_HOST ALGOL_FUGUELIVE_HOST [OUT]
# (tests/run_tests.sh: the default build's ${LN}_dhfuguelive_host and ${LN}_alfuguelive_host)
set -u
cd "$(dirname "$0")/../.."
DH=$1; AL=$2; OUT=${3:-app/build/tests/xbuild}
X=tests/scenarios/xbuild
rm -rf "$OUT" && mkdir -p "$OUT" build/gen
rm -f build/gen/xb_dh.store build/gen/xb_al.store
FAIL=0
step() {   # step NAME HOST SCENARIO [ENV=V]
    n=$1 h=$2 s=$3; shift 3
    mkdir -p "$OUT/$n"
    if env "$@" "$h" "$s" "$OUT/$n" > "$OUT/$n.log" 2>&1; then echo "ok   $n ($(grep -c '^  ok' "$OUT/$n.log") expects)"
    else echo "FAIL $n (see $OUT/$n.log)"; grep 'FAIL' "$OUT/$n.log" | head -8 | sed 's/^/       /'; FAIL=1; fi
}
step t_dh_make "$DH" $X/xb_dh_make.xy
step t_dh_make_nosig "$DH" $X/xb_dh_make_nosig.xy LOOM_SIG=0
[ -s build/gen/xb_dh.store ] || { echo "FAIL no build/gen/xb_dh.store"; exit 1; }
step t_algol_loads_dh "$AL" $X/xb_al_load.xy
if [ -s build/gen/xb_al.store ]; then step t_dh_loads_algol "$DH" $X/xb_dh_back.xy
else echo "FAIL t_dh_loads_algol: no build/gen/xb_al.store"; FAIL=1; fi
step t_algol_f24 "$AL" tests/scenarios/al_f24_load.xy
[ $FAIL = 0 ] && echo "fugue_xbuild: 0 failures" || echo "fugue_xbuild: FAILED"
exit $FAIL
