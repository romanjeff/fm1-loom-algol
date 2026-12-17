#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOM-8 Nebula: the Calc III oracle (the Nebula round, Task 9). Holds app/seq/nebula.c's fire sequence (which particle,
# which tick, pitch, note length, velocity) to Calc III's NebulaEngine.tick over eight configurations of 16,384 ticks
# (tests/host/neb_agree.c says what is compared and why). The golden data is Calc III's output, committed (checksum-pinned),
# so the suite never needs Calc III: tools/nebula/golden.py rewrites it from the owner's checkout.
#   sh tests/host/neb_agree_test.sh
#   NEB_GOLDEN=FILE      another golden file (.txt or .txt.gz; default tests/host/data/neb_golden.txt.gz, pinned)
#   NEB_SKIP_AGREE=1     accept a missing golden file (the run then ends ok, with a SKIPPED line, as con_test.sh)
# Each planted mismatch (neb_agree -plant) must FAIL its floors: the oracle is shown to catch what it is for.
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
B=build/host
DEF=tests/host/data/neb_golden.txt.gz
GOLDEN="${NEB_GOLDEN:-$DEF}"
GOLDEN_SHA=78d007eb321693ea049590c1cbe2d1a8d3ef4a1fa2ef36263dcdf368feef5c9f   # of the unpacked default
mkdir -p "$B"

if [ ! -f "$GOLDEN" ]; then
    if [ -n "${NEB_SKIP_AGREE:-}" ]; then
        echo "SKIPPED Nebula agreement floors: no golden data ($GOLDEN)"
        echo "neb_agree_test: ok"
        exit 0
    fi
    echo "neb_agree_test: no golden data ($GOLDEN); run tools/nebula/golden.py, set NEB_GOLDEN, or NEB_SKIP_AGREE=1 to accept"
    exit 1
fi
case "$GOLDEN" in
*.gz) gzip -dc "$GOLDEN" > "$B/neb_golden.txt" ;;
*) cp "$GOLDEN" "$B/neb_golden.txt" ;;
esac
if [ "$GOLDEN" = "$DEF" ]; then
    [ "$(sha256sum < "$B/neb_golden.txt" | cut -d' ' -f1)" = "$GOLDEN_SHA" ] || { echo "golden file differs from the pinned checksum"; exit 2; }
fi

$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra ${WERROR--Werror} -Iapp/seq -Itests/host -o "$B/neb_agree" \
    tests/host/neb_agree.c app/seq/nebula.c app/seq/neb_tables.c app/seq/constellation.c app/seq/con_tables.c -lm

echo "== agreement with Calc III (floors)"
if ! "$B/neb_agree" "$B/neb_golden.txt" > "$B/neb_agree.out" 2>&1; then
    cat "$B/neb_agree.out"
    echo "FAILED: neb_agree"
    exit 1
fi
cat "$B/neb_agree.out"
if [ "$GOLDEN" = "$DEF" ]; then   # the measured figures pinned: any change to the fire sequence shows here first
    grep -q "^floors ok: crossings 20495, same tick 18572, within one 20485, extra 10, gate 18572/18572; fires 17873, same tick 16236, within one 17621; events 17618, pitch exact 14555, within one 17319, length 17618; velocity envelope 17867, means 64$" "$B/neb_agree.out" \
        || { echo "FAILED: the figures moved from the pinned ones (re-measure, and record why in the ledger)"; exit 1; }
fi

echo "== planted mismatches (each must fail its floors)"
for x in fire gate pitch len vel snap shift; do
    if "$B/neb_agree" -plant "$x" "$B/neb_golden.txt" > "$B/neb_agree_$x.out" 2>&1; then
        tail -n 8 "$B/neb_agree_$x.out"
        echo "FAILED: planted $x mismatch not caught"
        exit 1
    fi
    grep -q "^floors FAILED" "$B/neb_agree_$x.out" || { tail -n 8 "$B/neb_agree_$x.out"; echo "FAILED: planted $x: no floor verdict"; exit 1; }
    case $x in   # the floor each of these two exists for (Task 10 preamble) must be among the misses
    snap) grep -q "^FAIL dminor79: pitch exact" "$B/neb_agree_$x.out" || { echo "FAILED: planted snap: dminor79's pitch floor missed it"; exit 1; } ;;
    shift) [ "$(grep -c 'on the same tick' "$B/neb_agree_$x.out")" -ge 16 ] || { echo "FAILED: planted shift: a configuration's same-tick floors missed it"; exit 1; } ;;
    esac
    echo "planted $x: caught ($(grep -c '^FAIL' "$B/neb_agree_$x.out") floors missed; first: $(grep -m1 '^FAIL' "$B/neb_agree_$x.out"))"
done
echo "neb_agree_test: ok"
