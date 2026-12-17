#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 10: the Groove player (seq.c grv_*) with the song machine live (LOOM_SONG_LIVE=1, the song module),
# twice: at the shipped GEN_NOTE_MAX, and at 2 for t_groove_budget_skeleton (the kick and backbeat never the refused ones);
# then with each signature pack (sig SIG1: t_groove_sig_split).
#   sh tests/host/gen_groove_play_test.sh
set -eu
cd "$(dirname "$0")/../.."
export LOOM_MODS=song LOOM_SONG_LIVE=1
sh tests/host/gen_seq_run.sh gen_groove_play_test gen_groove_play_test
sh tests/host/gen_seq_run.sh gen_groove_play_test gen_groove_play_test2 -DGEN_NOTE_MAX=2
# sig SIG1: the signature track's split (t_groove_sig_split) with each pack's table: Deep Hauser's, BeatNick's
LOOM_PACKS=fiber sh tests/host/gen_seq_run.sh gen_groove_play_test gen_groove_play_test_fiber
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 sh tests/host/gen_seq_run.sh gen_groove_play_test gen_groove_play_test_photo
"${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h          # (the generated headers as the runs before left them: every
"${PYTHON:-python3}" tools/gen_styles.py build/gen/styles.h      # pack, no signature table)
