#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 11: the Bass player (seq.c bas_*) and the conductor following it, with the song machine live
# (LOOM_SONG_LIVE=1, the song module).
#   sh tests/host/gen_bass_test.sh
set -eu
cd "$(dirname "$0")/../.."
export LOOM_MODS=song LOOM_SONG_LIVE=1
sh tests/host/gen_seq_run.sh gen_bass_test gen_bass_test
