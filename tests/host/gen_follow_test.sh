#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 2: the conductor FOLLOWs a live player (its notes, muted too), and the harmony pre-pass (stub engines);
# twice: as the build is, and with the song machine live (Task 9: the song players' rows reach the pre-pass).
#   sh tests/host/gen_follow_test.sh
set -eu
cd "$(dirname "$0")/../.."
sh tests/host/gen_seq_run.sh gen_follow_test gen_follow_test
LOOM_MODS=song LOOM_SONG_LIVE=1 sh tests/host/gen_seq_run.sh gen_follow_test gen_follow_test_live
