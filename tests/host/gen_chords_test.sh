#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 12: the Chords player (seq.c chd_*) following the conductor, and the arp lead (seq.c arp_lead) arping its
# chord, with the song machine live (LOOM_SONG_LIVE=1, the song module).
#   sh tests/host/gen_chords_test.sh [extra cc flags: -DCH_RED, the RED run]
set -eu
cd "$(dirname "$0")/../.."
LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 sh tests/host/gen_seq_run.sh gen_chords_test gen_chords_test_fg app/seq/fugue.c -DCT_FUGUE "$@"   # (fugue Task 5a: the lead's speed-byte guard)
export LOOM_MODS=song LOOM_SONG_LIVE=1
sh tests/host/gen_seq_run.sh gen_chords_test gen_chords_test "$@"
