#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fugue Task 1: the generator record's sub-kind 7, the sentinel at 0xFF, the scene byte (tests/host/fg_codec_test.c), pure:
# pattern.c and mach.c (with plpages.c) built three times, mods.h from tools/gen_mods.py: no fugue module (as Deep Hauser,
# BeatNick, Algol: LOOM_MODS=song, the song machine live), the module held back (LOOM_MODS=song,fugue: as the Loom-Roman
# Edition), live (LOOM_FUGUE_LIVE=1).
#   sh tests/host/fg_codec_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
mkdir -p build/host
for v in nofugue held live; do
    G=build/gen_fgc_$v
    mkdir -p $G
    case $v in
        nofugue) LOOM_MODS=song LOOM_SONG_LIVE=1 "$PY" tools/gen_mods.py $G/mods.h ;;
        held) LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 "$PY" tools/gen_mods.py $G/mods.h ;;
        live) LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 "$PY" tools/gen_mods.py $G/mods.h ;;
    esac
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST \
        -I$G -Iapp -Iapp/seq -Iapp/dsp -Ibase/include -Itests/host \
        -o build/host/fg_codec_test_$v tests/host/fg_codec_test.c app/seq/pattern.c app/seq/mach.c app/seq/plpages.c
    echo "== $v"
    build/host/fg_codec_test_$v
done
