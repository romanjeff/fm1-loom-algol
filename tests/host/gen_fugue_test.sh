#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fugue Task 5a: the fugue's player number and its plumbing (tests/host/gen_fugue_test.c, a stub engine in the FUGUE row),
# twice: the fugue live (song + fugue live), and held back (the module built, FUGUE_LIVE 0, the song machine live: the DH
# fugue simulator's configuration). The build's own mods.h is written again after (the next units read it).
# Fugue Task 5b: the real row and the glue (fugue.c linked; fugue_glue.c included by the test), and the live build again
# at -Os: the 8 bars' golden G (t_fg_plays_table) the same at -O2 and -Os (the brief's I4, its host side).
# Fugue Task 12: mach.c linked in the live builds (t_black_keep_theme: mach_scene_new's fugue branch).
#   sh tests/host/gen_fugue_test.sh
set -eu
cd "$(dirname "$0")/../.."
G=0x324169f4u   # (Task 8: 0x1e09eeb1 before; its scene has entropy 20 on every voice: the ornaments. The notes heard are
                # the pure core's still, sixteenth by sixteenth: t_fg_plays_table's match)
E="LOOM_MODS=song,fugue LOOM_SONG_LIVE=1"
env $E LOOM_FUGUE_LIVE=1 sh tests/host/gen_seq_run.sh gen_fugue_test gen_fugue_test_live app/seq/plpages.c app/seq/fugue.c \
    app/seq/mach.c -DFG_PLAY_GOLDEN=$G
env $E LOOM_FUGUE_LIVE=1 sh tests/host/gen_seq_run.sh gen_fugue_test gen_fugue_test_os app/seq/plpages.c app/seq/fugue.c \
    app/seq/mach.c -DFG_PLAY_GOLDEN=$G -Os
env $E LOOM_FUGUE_LIVE=0 sh tests/host/gen_seq_run.sh gen_fugue_test gen_fugue_test_held app/seq/plpages.c app/seq/fugue.c
"${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h
