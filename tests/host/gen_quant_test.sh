#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Stars quantize from the SEQ page's QUANT, delay only (phase 1 Task 5). Two builds: the arithmetic tests with the note
# budget off (the queue alone decides), and the load tests (-DQT_LOAD) at the shipped GEN_NOTE_MAX.
#   sh tests/host/gen_quant_test.sh
set -eu
cd "$(dirname "$0")/../.."
sh tests/host/gen_seq_run.sh gen_quant_test gen_quant_test -DGEN_NOTE_MAX=65535
sh tests/host/gen_seq_run.sh gen_quant_test gen_quant_load -DQT_LOAD
