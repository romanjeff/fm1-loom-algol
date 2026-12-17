#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The fugue core's CPU per slice (fugue plan Task 4; Task 5b: the interrupt's slices as fugue_glue.c runs them, the
# score's precompute and the bar; fugue T6b: the countersubject's bars in FG_CS_NPART parts, its placement and each free
# voice in FG_NPART, a diagnostic since eng_bench's whole blocks are the CPU gate): the worst retired host instructions of
# each slice, of fg_score_init, of a whole bar and of a build at a line (T6b, R1: the score's subject step and bar 0),
# over the whole parameter space (T5b fix 1: 30,000 random
# configurations x 24 bars and the review's two worst; tests/host/fugue_test.c cost_c; `fugue_cost.sh N SEED` sweeps N
# from another seed). The
# counter is drumline_test's t_fiber_cost's (instr_count.h: the CPU's instruction counter, user mode; none in a
# container without perf: then it says so). Exit 1 when a slice is over the
# plan's 1.2 x reference (119,352: the fugue brief's stop for a controller ruling); Task 6's eng_bench on the
# sequencer's worst block is the gate proper (fg/fit.md).
#   sh tests/host/fugue_cost.sh
set -eu
cd "$(dirname "$0")/../.."
sh tests/host/fugue_test.sh > /dev/null            # (builds build/host/fugue_test, -O2; its tests must pass)
build/host/fugue_test cost_c "$@"
