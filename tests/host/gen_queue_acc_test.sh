#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The queue budget's accepted counts against the addendum's recurrence. Second half: the same test built without the queue
# budget (-DGEN_Q_MAX=100000) must FAIL, which proves the test can fail.
#   sh tests/host/gen_queue_acc_test.sh
set -u
cd "$(dirname "$0")/../.."
mkdir -p build/host
sh tests/host/gen_seq_run.sh gen_queue_acc_test gen_queue_acc_test -DGEN_NOTE_MAX=65535 || exit 1
if sh tests/host/gen_seq_run.sh gen_queue_acc_test gen_queue_acc_nobudget -DGEN_NOTE_MAX=65535 -DGEN_Q_MAX=100000 > build/host/gen_queue_acc_nobudget.log 2>&1; then
    tail -n 8 build/host/gen_queue_acc_nobudget.log
    echo "FAIL: the test passes without the queue budget (it cannot fail)"
    exit 1
fi
echo "ok: the same test fails without the queue budget (expected; its last line: $(tail -n 1 build/host/gen_queue_acc_nobudget.log | sed s/^FAIL/failed/))"
