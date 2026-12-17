#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Song machine Task 17: the pictures' view of the players (seq.c seq_sg_view), with the song machine live (LOOM_SONG_LIVE=1,
# the song module).
#   sh tests/host/gen_sgview_test.sh
set -eu
cd "$(dirname "$0")/../.."
export LOOM_MODS=song LOOM_SONG_LIVE=1
# the ISR/main-loop boundary in the source: the picks' code (machpages.c from "the owner's picks" on: page 1, page 2, the
# pictures) touches the sequencer only through seq_sg_view's copy, and page 2's cued scene (seq.cue, one volatile byte, as
# pages.c reads it)
bad=$(awk '/---- the owner.s picks/,0' app/machpages.c | grep -o '&seq\b\|\bseq\(\.\|->\)[a-z_]*\|\bseq_[a-z_]*(' |
      grep -v '^seq_sg_view($\|^&seq$\|^seq\.cue$\|^seq\.h$' || true)   # (seq.h: its comments name the header)
if [ -n "$bad" ]; then
    echo "FAIL the pictures read the sequencer beside seq_sg_view: $bad"
    exit 1
fi
echo "  ok the picks read the sequencer through seq_sg_view only"
sh tests/host/gen_seq_run.sh gen_sgview_test gen_sgview_test "$@"
