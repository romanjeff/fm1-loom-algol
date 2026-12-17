#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Nebula's particles in the sequencer (the Nebula round, Task 7): the main build at the shipped GEN_NOTE_MAX (the transport
# tests and Stars' unchanged queue), the arithmetic build (the quantize queue alone decides), and the budget build at
# GEN_NOTE_MAX 1 (due queue entries wait, none dropped from the queue).
#   sh tests/host/gen_neb_test.sh
set -eu
cd "$(dirname "$0")/../.."
sh tests/host/gen_seq_run.sh gen_neb_test gen_neb_test
sh tests/host/gen_seq_run.sh gen_neb_test gen_neb_arith -DNT_ARITH -DGEN_NOTE_MAX=65535
sh tests/host/gen_seq_run.sh gen_neb_test gen_neb_budget1 -DNT_BUDGET1 -DGEN_NOTE_MAX=1
