#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The song machine's listening renders per style (song machine plan Task 16; tools/render_styles.py says what is
# rendered and measured), through the host simulator built as Deep Hauser with the song machine live (its manifest's
# env: the Fiber Art pack, the song module, LOOM_SONG_LIVE=1), in a copy of the tree so this tree's build is left as
# it is. Silent: nothing is played, nothing is sent to an FM-1.
#   tools/render_styles.sh [OUT] [STYLE ...]     (OUT default build/style_renders; STYLE hiphop newwave goth house
#                                                 trance techno, default all)
# BUILD_ENV: the build's env instead (default "LOOM_PACKS=fiber LOOM_MODS=song LOOM_SONG_LIVE=1"). Needs ffmpeg.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
OUT="${1:-build/style_renders}"
[ $# -gt 0 ] && shift
PY="${PYTHON:-python3}"
command -v ffmpeg >/dev/null || { echo "render_styles: needs ffmpeg (the loudness)"; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
tar -cf - --exclude=./build --exclude=./base --exclude=./.superpowers --exclude=./app/build . | tar -xf - -C "$TMP"
ln -s "$ROOT/base" "$TMP/base"
(cd "$TMP" && env ${BUILD_ENV:-LOOM_PACKS=fiber LOOM_MODS=song LOOM_SONG_LIVE=1} sh build.sh --host > build.log 2>&1) ||
    { tail -20 "$TMP/build.log"; exit 1; }
mkdir -p "$OUT"
"$PY" tools/render_styles.py "$TMP/app/build/host/loom_host" "$OUT" "$@"
