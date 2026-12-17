#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 4: the per-scene bake recorder (seq.c seq_bake_arm): the next loop of a machine scene's track into a
# pattern, the player off for that scene from the bar line that ends it (the test skips itself without the song module).
#   sh tests/host/gen_bake_rec_test.sh
set -eu
cd "$(dirname "$0")/../.."
exec sh tests/host/gen_seq_run.sh gen_bake_rec_test gen_bake_rec_test
