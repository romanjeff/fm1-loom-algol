#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Rebuild one of this fork's releases from this tree (BUILDING-RELEASES.md). It flashes nothing.
#   sh builds/rebuild_release.sh algol|beatnick|deephauser [X.Y] [OUTDIR]     DRY=1: print the two builds, run neither
set -eu
cd "$(dirname "$0")/.."
B=${1:-}; V=${2:-}; OUT=${3:-build/release-$B}
case $B in algol|beatnick|deephauser) ;; *) echo "usage: $0 algol|beatnick|deephauser [X.Y] [OUTDIR]"; exit 2 ;; esac
case $V in *[!0-9.]*) echo "a version is X.Y"; exit 2 ;; esac
[ ! -e "$OUT" ] || { echo "$OUT exists: remove it, or name another folder"; exit 2; }
# nothing from the caller's shell may change the image
# (every build switch goes, by its prefix, so a new one can't be forgotten; kept: where the compiler is, how many jobs)
for v in $(env | sed -n 's/^\(\(FM1B\|FM1\|LOOM\|XY\)_[A-Za-z0-9_]*\)=.*/\1/p'); do
    case $v in FM1B_OPEN_TC|FM1B_JOBS) ;; *) unset "$v" ;; esac
done
export LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PHOTO_LIVE=1 LOOM_FIBER_LIVE=1 XY_SELFTEST=0
set -- --manifest "builds/$B.toml"
[ -z "$V" ] || set -- "$@" --release "$V"
if [ "${DRY:-0}" = 1 ]; then
    echo "1: FM1B_TOOLCHAIN=jieli sh build.sh $*"
    echo "2: FM1B_LOADER_TWIN=<1's app/build/loader> sh build.sh $*"
    exit 0
fi
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
for t in twin llvm; do
    mkdir "$OUT/$t"
    tar -cf - --exclude=./build --exclude=./app/build --exclude=./.git . | tar -xf - -C "$OUT/$t"
done
# the JieLi image may be too big for its slot; only its loader is wanted, so that alone decides
(cd "$OUT/twin" && FM1B_TOOLCHAIN=jieli sh build.sh "$@") > "$OUT/twin.log" 2>&1 \
    || echo "the JieLi build ended with an error ($OUT/twin.log); going on if its loader is there"
for f in loader.bin ota.bin; do
    [ -s "$OUT/twin/app/build/loader/$f" ] || { echo "no $f: see $OUT/twin.log"; exit 1; }
done
(cd "$OUT/llvm" && FM1B_LOADER_TWIN="$OUT/twin/app/build/loader" sh build.sh "$@") > "$OUT/llvm.log" 2>&1 \
    || { tail -20 "$OUT/llvm.log"; exit 1; }
ls "$OUT"/llvm/app/build/*-llvm.fwsc > /dev/null 2>&1 || { echo "no package: see $OUT/llvm.log"; exit 1; }
sha256sum "$OUT"/llvm/app/build/*-llvm.fwsc "$OUT"/llvm/app/build/*-res.bin
