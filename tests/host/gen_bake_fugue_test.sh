#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fugue Task 13: BAKE FUGUE, the per-scene bake's recorder with a mask of voices and its window (tests/host/
# gen_bake_fugue_test.c; the glue included, fugue.c and mach.c linked), with the fugue live; then the one-track bake's
# own tests (gen_bake_rec_test.c, through gen_bake_rec_fugue_test.c: the glue after them) on the fugue live with BAKE
# FUGUE built and with it cut (LOOM_FUGUE_BAKE=0: the plan's cut 2, the recorder's one-track path as before; the cut's
# simulator: tests/run_tests.sh host-build-fgnobake). The build's own mods.h is written again after.
#   sh tests/host/gen_bake_fugue_test.sh
set -eu
cd "$(dirname "$0")/../.."
E="LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1"
G="app/seq/plpages.c app/seq/fugue.c app/seq/mach.c"
env $E sh tests/host/gen_seq_run.sh gen_bake_fugue_test gen_bake_fugue_test $G
env $E sh tests/host/gen_seq_run.sh gen_bake_rec_fugue_test gen_bake_rec_fugue $G
env $E LOOM_FUGUE_BAKE=0 sh tests/host/gen_seq_run.sh gen_bake_rec_fugue_test gen_bake_rec_fugue_nobake $G
env $E LOOM_FUGUE_BAKE=0 sh tests/host/gen_seq_run.sh gen_bake_fugue_test gen_bake_fugue_nobake $G
"${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h
