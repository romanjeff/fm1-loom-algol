#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The song machine's block (app/seq/mach.c, mach.h): pure, built with pattern.c (the stream's layouts) and plpages.c (the
# players a scene may hold), three times: with the song machine held back (LOOM_SONG_LIVE 0, every build today), live,
# and live with a signature pack (Deep Hauser's: LOOM_PACKS=fiber, sig SIG1's flag and nibbles kept).
#   sh tests/host/mach_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host build/gen_songlive build/gen_sig
"$PY" tools/gen_mods.py build/gen/mods.h                       # (the build's modules: tools/mods.py, from the environment)
LOOM_SONG_LIVE=1 "$PY" tools/gen_mods.py build/gen_songlive/mods.h
LOOM_SONG_LIVE=1 LOOM_PACKS=fiber "$PY" tools/gen_mods.py build/gen_sig/mods.h
for v in "" _songlive _sig; do
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -DPLAT_HOST \
        -Ibuild/gen$v -Iapp -Iapp/seq -Iapp/dsp -Ibase/include \
        -o build/host/mach_test$v tests/host/mach_test.c app/seq/mach.c app/seq/pattern.c app/seq/plpages.c
    build/host/mach_test$v
done
