#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The fugue machine's listening renders (fugue plan Task 10, the owner's checkpoint 1; tools/render_fugue.py says what
# is rendered and measured), through the host simulator built as Deep Hauser with the fugue live (the Fiber Art pack,
# the song and fugue modules, LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1), and tools/fugue_form (the form's table: where the
# tosses fall, each bar's roles) built with the pure core as tests/host/fugue_test.sh builds it. Both are built, and
# the renders made, from `git archive HEAD` (the commit, never the working tree), so the files say what made them:
# results.json records the commit and `git status --porcelain`. A dirty tree is refused; --dirty renders the working
# tree as it is instead (its status recorded). Silent: nothing is played, nothing is sent to an FM-1.
#   tools/render_fugue.sh [--dirty] [OUT]           (OUT default build/fugue_renders; the owner's:
#                                                    docs/superpowers/audio/fugue)
#   tools/render_fugue.sh [--dirty] --index OUT     index.html and results.json again from OUT/results.json and
#                                                    fugue_form, the audio untouched (nothing rendered)
# BUILD_ENV: the build's env instead (default "LOOM_PACKS=fiber LOOM_MODS=song,fugue LOOM_SONG_LIVE=1
# LOOM_FUGUE_LIVE=1"); CONSORT, RENDER, RENDERED: tools/render_fugue.py's. Needs ffmpeg (the loudness, the MP3s).
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
DIRTY=0
INDEX=0
while [ $# -gt 0 ]; do
    case "$1" in
    --dirty) DIRTY=1 ;;
    --index) INDEX=1 ;;
    -*) echo "render_fugue: unknown option $1"; exit 2 ;;
    *) break ;;
    esac
    shift
done
OUT="${1:-build/fugue_renders}"
[ $INDEX = 0 ] || [ $# -gt 0 ] || { echo "render_fugue: --index needs OUT (the renders' folder)"; exit 2; }
PY="${PYTHON:-python3}"
CC="${CC:-cc}"
[ $INDEX = 1 ] || command -v ffmpeg >/dev/null || { echo "render_fugue: needs ffmpeg (the loudness, the MP3s)"; exit 1; }
COMMIT=$(git rev-parse HEAD 2>/dev/null) || { echo "render_fugue: not a git checkout (the renders record the commit)"; exit 1; }
STATUS=$(git status --porcelain)
if [ -n "$STATUS" ] && [ $DIRTY = 0 ]; then
    echo "render_fugue: the tree is dirty (renders are made from the commit; --dirty renders the working tree):"
    echo "$STATUS"
    exit 1
fi
case "$OUT" in /*) ;; *) OUT="$ROOT/$OUT" ;; esac
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
if [ $DIRTY = 1 ]; then
    tar -cf - --exclude=./build --exclude=./base --exclude=./.superpowers --exclude=./app/build --exclude=./.git . |
        tar -xf - -C "$TMP"
else
    git archive HEAD | tar -xf - -C "$TMP"
fi
ln -s "$ROOT/base" "$TMP/base"
cd "$TMP"
if [ $INDEX = 0 ]; then
    env ${BUILD_ENV:-LOOM_PACKS=fiber LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1} \
        sh build.sh --host > build.log 2>&1 || { tail -20 build.log; exit 1; }
fi
mkdir -p gen_form
LOOM_MODS=song "$PY" tools/gen_mods.py gen_form/mods.h
LOOM_MODS=song "$PY" tools/gen_styles.py gen_form/styles.h
$CC -O2 -std=c99 -Wall -Wextra -DPLAT_HOST -Igen_form -Iapp -Iapp/seq -o fugue_form tools/fugue_form.c app/seq/fugue.c \
    app/seq/song.c
mkdir -p "$OUT"
export FUGUE_TREE_COMMIT="$COMMIT" FUGUE_TREE_STATUS="$STATUS"
if [ $INDEX = 1 ]; then
    TMPDIR="$TMP" "$PY" tools/render_fugue.py --index "$TMP/fugue_form" "$OUT"
else
    TMPDIR="$TMP" "$PY" tools/render_fugue.py "$TMP/app/build/host/loom_host" "$TMP/fugue_form" "$OUT"
fi
