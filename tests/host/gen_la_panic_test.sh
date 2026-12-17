#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A panic under the look-ahead: the generator's notes are queued a block ahead (engine.c engine_render), so the release
# must go through the sequencer pass, not the live key path. Queued-sink emulation of engine.c's order of calls.
# Run twice: Stars unquantized (QUANT 0), then at the shipped default QUANT 100 (gen_harness.h TG_QUANT).
set -eu
GEN_EXTRA="-DTG_QUANT=0" sh "$(dirname "$0")/gen_seq_build.sh" gen_la_panic_test
exec sh "$(dirname "$0")/gen_seq_build.sh" gen_la_panic_test
