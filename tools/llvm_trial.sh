#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# LOOM-8 (up U10 follow-up): the open-LLVM trial's DH+song build, a dev-only trial (builds/LLVM_TRIAL.md). Run from the
# repository, in WSL (the toolchains are Linux x86-64):
#   bash tools/llvm_trial.sh [--pkg] [--rev REV] WORKDIR
# - WORKDIR/src: a git archive of REV (default HEAD; never the working tree, never a copy of it), base/ linked to this
#   repository's base/ as it is.
# - The row: builds/deephauser.toml with LOOM_MODS=song LOOM_SONG_LIVE=1 (the round's DH+song), and
#   `toolchain = "llvm"` appended in WORKDIR/src only (since up U14L the committed manifests set it too: harmless,
#   the last line wins).
# - The song machine must be live: the build's generated mods.h must have SONG_LIVE 1 and MOD_SONG 1, else exit 3 and
#   no package (the env edit missed: the build would be plain DH).
# - --pkg (up U12c; refused from up U12b fix until then): first the JieLi twin, WORKDIR/twin, the same archive and
#   DH+song edit with FM1B_TOOLCHAIN=jieli (no toolchain line); then the LLVM build with FM1B_LLVM_PKG=1 and
#   FM1B_LOADER_TWIN=WORKDIR/twin/app/build/loader. build.py writes the package only when its gate passes: the 64-bit
#   multiply gate, the update loader byte-identical to the twin's (JieLi-built either way: every package's loader
#   is), the cpu396 IR check (its "llvm-check" lines). This script compares the two loaders' sha256 as well (exit 5
#   on a difference, the package deleted). The package is copied to WORKDIR/deephauser-song-llvm-TRIAL.fwsc: a
#   TRIAL, not for flash-tools/pkg. Never into flash-tools (refused), and this script flashes nothing.
# - FM1B_OPEN_TC: the toolchain's bin/ (default ~/.pi32v2-llvm/current/bin, pi32v2-llvm 23.1.6-2, LLVM_TRIAL.md section 1).
set -eu
PKG=0; REV=HEAD
while [ $# -gt 1 ]; do
    case $1 in
        --pkg) PKG=1; shift ;;
        --rev) REV=$2; shift 2 ;;
        *) break ;;
    esac
done
[ $# = 1 ] || { echo "usage: bash tools/llvm_trial.sh [--pkg] [--rev REV] WORKDIR"; exit 2; }
W=$(realpath -m "$1")
case "$(printf %s "$W" | tr '[:upper:]' '[:lower:]')" in    # (any case: /mnt/c is case-blind; up U12c fix m2)
    *flash-tools*) echo "llvm_trial: $W is under flash-tools: never there"; exit 2 ;;
esac
REPO=$(cd "$(dirname "$0")/.." && pwd)
BASE=$(realpath "$REPO/base")
export FM1B_OPEN_TC=${FM1B_OPEN_TC:-$HOME/.pi32v2-llvm/current/bin}
[ -x "$FM1B_OPEN_TC/clang" ] || { echo "llvm_trial: no clang in FM1B_OPEN_TC=$FM1B_OPEN_TC"; exit 2; }
unset FM1B_TOOLCHAIN FM1B_LOADER_TWIN
if [ $PKG = 1 ]; then export FM1B_LLVM_PKG=1; else unset FM1B_LLVM_PKG; fi
R=$(git -C "$REPO" rev-parse --short "$REV")
MF=builds/deephauser.toml
prep() {    # prep DIR: a git archive of REV in DIR, base linked, the DH+song env edit
    rm -rf "$1" && mkdir -p "$1"
    git -C "$REPO" archive "$REV" | tar -xf - -C "$1"
    ln -s "$BASE" "$1/base"
    sed -i 's/"LOOM_MODS=[a-z,]*"\]/"LOOM_MODS=song", "LOOM_SONG_LIVE=1"]/' "$1/$MF"   # (whatever the manifest's list, up R1: Jacquard, Voile and the fugue too; the row the song module alone)
    grep -q '"LOOM_MODS=song", "LOOM_SONG_LIVE=1"\]' "$1/$MF" || { echo "llvm_trial: the DH+song env edit missed $MF"; exit 3; }
}
same_loader() {    # same_loader OWN TWIN: loader.bin and ota.bin in both, byte-identical; a missing file is never
                   # "the same" (two empty hashes were equal before: up U12c fix, review I1)
    for f in loader.bin ota.bin; do
        [ -f "$1/$f" ] && [ -f "$2/$f" ] || { echo "llvm_trial: no $f in $1 or $2"; return 1; }
        a=$(sha256sum < "$1/$f" | cut -c1-64); b=$(sha256sum < "$2/$f" | cut -c1-64)
        echo "llvm_trial: $f $a (JieLi twin $b)"
        [ -n "$a" ] && [ "$a" = "$b" ] || return 1
    done
}
live() {    # live BUILD_DIR SRC_DIR: the song machine is in the build's mods.h
    for k in SONG_LIVE MOD_SONG; do
        cat $1/gen/mods.h $2/build/gen/mods.h 2>/dev/null | grep -q "^#define $k 1$" || { echo "llvm_trial FAIL: $k is not 1 in mods.h ($1)"; return 1; }
    done
}
if [ $PKG = 1 ]; then
    T=$W/twin
    prep "$T"
    echo "llvm_trial: $R, DH+song, the JieLi twin first (FM1B_TOOLCHAIN=jieli: its update loader for the comparison)"
    e=0; (cd "$T" && FM1B_TOOLCHAIN=jieli sh build.sh --manifest $MF) > "$W/twin.log" 2>&1 || e=$?
    rm -f $T/app/build/*.fwsc                    # (the twin is for its loader only: no JieLi package from here)
    [ $e = 0 ] || { echo "llvm_trial: the JieLi twin's build exit $e ($W/twin.log)"; exit 1; }
    live $T/app/build $T || exit 3
    export FM1B_LOADER_TWIN=$T/app/build/loader
fi
prep "$W/src"
printf '\ntoolchain = "llvm"              # tools/llvm_trial.sh only (never committed)\n' >> "$W/src/$MF"
echo "llvm_trial: $R, DH+song, toolchain llvm ($FM1B_OPEN_TC), package: $([ $PKG = 1 ] && echo 'if the gate allows' || echo no)"
e=0; (cd "$W/src" && sh build.sh --manifest $MF) > "$W/build.log" 2>&1 || e=$?
B=$W/src/app/build
ok=1
live $B $W/src || ok=0
grep -h "^package\|64-bit multipl\|^toolchain\|^app  \|^  FAIL\|^llvm-check" "$W/build.log" | cut -c1-200 || true
[ $e = 0 ] || { echo "llvm_trial: build exit $e ($W/build.log)"; rm -f $B/*.fwsc; exit 1; }
[ $ok = 1 ] || { rm -f $B/*.fwsc; exit 3; }
echo "llvm_trial: image $(stat -c %s $B/deephauser.bin) B, sha256 $(sha256sum $B/deephauser.bin | cut -c1-16)"
P=$(ls $B/*.fwsc 2>/dev/null | head -1 || true)
if [ $PKG = 1 ]; then
    same_loader "$B/loader" "$FM1B_LOADER_TWIN" || { echo "llvm_trial: the update loader differs from the JieLi twin's: no package"; rm -f $B/*.fwsc; exit 5; }
fi
if [ $PKG = 1 ] && [ -n "$P" ]; then
    cp "$P" "$W/deephauser-song-llvm-TRIAL.fwsc"
    echo "llvm_trial: package $W/deephauser-song-llvm-TRIAL.fwsc ($(stat -c %s "$P") B, sha256 $(sha256sum "$P" | cut -c1-16)): a TRIAL, not for flash-tools/pkg"
elif [ $PKG = 1 ]; then
    echo "llvm_trial: no package (build.py's gate refused it: see the package line above)"; exit 4
else
    rm -f $B/*.fwsc
fi
