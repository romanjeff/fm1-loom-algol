#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Task 43B: the generator emission budget under the look-ahead queue. Second half: the same test built without the
# budget (-DGEN_Q_MAX=100000) must FAIL, which proves the test can fail.
set -u
cd "$(dirname "$0")/../.."
# the note budget (GEN_NOTE_MAX, gen_budget_test.c) would cut the burst before the queue budget bites: it is off in both builds
# (65535: the largest value gen_n, a uint16_t, can be compared with without an always-false warning)
GEN_EXTRA="-DGEN_NOTE_MAX=65535" sh tests/host/gen_seq_build.sh gen_la_queue_test || exit 1
if GEN_TEST_OUT=build/host/gen_nobudget GEN_EXTRA="-DGEN_Q_MAX=100000 -DGEN_NOTE_MAX=65535" sh tests/host/gen_seq_build.sh gen_la_queue_test > build/host/gen_nobudget.log 2>&1; then
    tail -n 8 build/host/gen_nobudget.log
    echo "FAIL: the test passes without the budget (it cannot fail)"
    exit 1
fi
echo "ok: the same test fails without the budget (expected; its last line: $(tail -n 1 build/host/gen_nobudget.log | sed s/^FAIL/failed/))"
