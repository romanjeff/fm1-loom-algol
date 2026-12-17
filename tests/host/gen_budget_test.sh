#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The shared note budget, at the shipped GEN_NOTE_MAX and at 5 (the formula's value at 320 MHz), so a changed constant stays covered.
#   sh tests/host/gen_budget_test.sh
set -eu
cd "$(dirname "$0")/../.."
sh tests/host/gen_seq_run.sh gen_budget_test gen_budget_test
sh tests/host/gen_seq_run.sh gen_budget_test gen_budget_test5 -DGEN_NOTE_MAX=5
sh tests/host/gen_seq_run.sh gen_budget_test gen_budget_test_nb -DGEN_NOTE_MAX=100000   # the "budget off" value Part C uses: gen_n must take it
sh tests/host/gen_seq_run.sh gen_budget_test gen_budget_test_neb -DGB_NEB -DCON_COUNT   # Nebula: the speed cap's fires, neb_tick's op counts
