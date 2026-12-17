#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Runs LOOM-8's sequencer harness and checks that every test of the baseline (port/seq_ok_names.txt) still passes.
# New tests are welcome; a missing one fails.
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/host
sh tests/host/seq_test.sh > build/host/seq_run.log 2>&1 || { tail -20 build/host/seq_run.log; echo "seq_test.sh failed"; exit 1; }
grep '^ok ' build/host/seq_run.log | sort > build/host/seq_ok_names.txt
missing=$(comm -23 port/seq_ok_names.txt build/host/seq_ok_names.txt)
[ -z "$missing" ] || { echo "baseline tests missing:"; echo "$missing"; exit 1; }
tail -1 build/host/seq_run.log
echo "seqnames: $(wc -l < build/host/seq_ok_names.txt | tr -d ' ') tests, none of the 56 baseline tests missing (weave, weave-live: gone with the weave's stub, 2026-11-04)"
