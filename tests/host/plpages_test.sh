#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# LOOM-8's Players page tables (seq/plpages.c): pure, built on its own (synth.h's enums only).
#   sh tests/host/plpages_test.sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
CC="${CC:-cc}"
mkdir -p build/host
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST \
    -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include \
    -o build/host/plpages_test tests/host/plpages_test.c app/seq/plpages.c
build/host/plpages_test
mkdir -p build/gen_songlive                          # (and the song machine live: its players offered, t_song_players)
LOOM_SONG_LIVE=1 "${PYTHON:-python3}" tools/gen_mods.py build/gen_songlive/mods.h
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST \
    -Ibuild/gen_songlive -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include \
    -o build/host/plpages_test_songlive tests/host/plpages_test.c app/seq/plpages.c
build/host/plpages_test_songlive
mkdir -p build/gen_fuguelive                         # (and the fugue machine live: player 13 offered, its 2 pages, K1 on to it;
LOOM_MODS=jacquard,song,fugue,largetype LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 \
    "${PYTHON:-python3}" tools/gen_mods.py build/gen_fuguelive/mods.h   # fugue T5a fix 1: before, only by default)
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST \
    -Ibuild/gen_fuguelive -Iapp -Iapp/seq -Iapp/dsp -Ibuild/gen -Ibase/include \
    -o build/host/plpages_test_fuguelive tests/host/plpages_test.c app/seq/plpages.c
build/host/plpages_test_fuguelive
