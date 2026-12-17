#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The B4 trial packages (private notes), all from this one tree. Each variant is a copy of the tree under $B4_OUT
# (default $HOME/b4_trial/tree-V) whose build manifest gets its extra lines; the tree's own manifests are never touched
# (every option stays off in them). Packaged by the build matrix under its own name (tools/build_matrix.py --name: the
# regions check, res.bin bounds, the source archive).
#
#   sh tools/trial_b4.sh base ahead scan clk algol10
#   Deep Hauser with the song machine live (LOOM_SONG_LIVE=1, as deephauser-songdemo and the SEQOS A/B pair), one image
#   per fm1-base option, without the matrix's tests (LOOM_SONG_LIVE=1 does not link the matrix suite; the tree's own
#   Deep Hauser build is tested):
#     base   no option (today's Deep Hauser + song): deephauser-trial-base
#     ahead  audio_ahead = true:                      deephauser-trial-ahead
#     scan   input_hz = 5000:                         deephauser-trial-scan
#     clk    cpu_clock = 396:                         deephauser-trial-clk. The flash's clocks rise with HSB / LSB, so
#            the firmware raises the clock only over a Puya P25Q80 (JEDEC 0x856014; any other part stays at 360:
#            fm1-base fm1_flash_ok.h FM1B_CPU396_PART_OK, private notes; its IR checked by
#            tests/host/cpu396_ir_check.py, the package withdrawn if not). Its package goes to $B4_OUT/held unless
#            B4_CLK_PKG=DIR names the folder (B4_PKG never applies to it: publishing it is an explicit choice;
#            owner OK 2026-11-17).
#   Algol, with the matrix's tests:
#     algol10  usb_audio_channels = 10 and ram_layout = "packed" (the 10-channel ring and the tracks' buffer fit only
#              in the packed SRAM; owner OK 2026-11-17): algol-usb10-trial
#
# Each variant's build output (ELF, image, IR) is kept in $B4_OUT/out-V for the image diff.
# Since sm RC1 the tree's deephauser.toml sets cpu_clock = 396 itself, and since up R1 algol.toml too: each copy has
# both lines stripped (said so), so base is stock and each variant still differs from it by its own options. A package
# already in the destination is never overwritten (exit 3) unless B4_FORCE=1. B4_DRY=1 prepares the copies
# and stops before building (tests/host/trial_b4_test.py).
# The packages go to B4_PKG, default $HOME/fm1_pkg/ours (LOOM-8 up U12c, as build_matrix.py's default since up U12a);
# a B4_PKG or B4_CLK_PKG under flash-tools is refused (exit 2) before anything is copied or built, as
# tools/llvm_trial.sh refuses one: a run never puts a package there, the owner copies one in.
# Runs inside WSL; FM1_ENV names a file to source first, if there is one (the pinned font toolchain).
set -eu
[ -z "${FM1_ENV:-}" ] || . "$FM1_ENV"
TREE=$(cd "$(dirname "$0")/.." && pwd)
OUT=${B4_OUT:-$HOME/b4_trial}
PKG=${B4_PKG:-$HOME/fm1_pkg/ours}
for d in "$PKG" "${B4_CLK_PKG:-$OUT/held}"; do
    case "$(realpath -m "$d" | tr '[:upper:]' '[:lower:]')" in    # (any case: /mnt/c is case-blind; up U12c fix m2)
        *flash-tools*) echo "trial_b4: $d is under flash-tools: never there (the owner copies a package in)" >&2; exit 2 ;;
    esac
done
NL='
'
mkdir -p "$OUT"
for v in "$@"; do
    dest=$PKG mf=deephauser name=deephauser-trial-$v live=1 tests=--no-tests
    case $v in
        base)  key= ;;
        ahead) key='audio_ahead = true' ;;
        scan)  key='input_hz = 5000' ;;
        clk)   key='cpu_clock = 396'; dest=${B4_CLK_PKG:-$OUT/held} ;;   # (not B4_PKG: an explicit opt-in)
        algol10) key="usb_audio_channels = 10${NL}ram_layout = \"packed\""; mf=algol name=algol-usb10-trial live=0 tests= ;;
        *) echo "trial_b4: base, ahead, scan, clk or algol10, not $v" >&2; exit 2 ;;
    esac
    if [ -e "$dest/$name.fwsc" ] && [ "${B4_FORCE:-0}" != 1 ]; then
        echo "trial_b4: $dest/$name.fwsc exists; not overwriting a published package (B4_FORCE=1 to replace it)" >&2
        exit 3
    fi
    W=$OUT/tree-$v
    rm -rf "$W" && mkdir -p "$W"
    rsync -a --exclude=/build --exclude=/app/build --exclude=/.superpowers --exclude=/.git --exclude=__pycache__ \
        --exclude=/.b4_trial "$TREE/" "$W/"
    printf '%s\n' "$v" > "$W/.b4_trial"   # (a trial copy: tests/host/manifest_test.py accepts its marked lines only here)
    for m in deephauser algol; do                 # (sm RC1: the tree's own; up R1: Algol's too)
        grep -Eq '^[[:space:]]*cpu_clock[[:space:]]*=' "$W/builds/$m.toml" || continue
        sed -i -E '/^[[:space:]]*cpu_clock[[:space:]]*=/d' "$W/builds/$m.toml"
        echo "trial_b4 $v: the tree's cpu_clock line stripped from this copy's $m.toml (base = stock)"
    done
    if [ -n "$key" ]; then
        printf '%s\n' "$key" | while IFS= read -r line; do
            printf '%s   # B4 trial variant (tools/trial_b4.sh %s): never in the tree'"'"'s own manifest\n' "$line" "$v"
        done >> "$W/builds/$mf.toml"
    fi
    if [ "${B4_DRY:-0}" = 1 ]; then echo "== trial $v: dry, $W prepared"; continue; fi
    mkdir -p "$dest"
    echo "== trial $v: ${key:-no option} -> $dest/$name.fwsc"
    if [ "$live" = 1 ]; then
        (cd "$W" && LOOM_SONG_LIVE=1 python3 tools/build_matrix.py --only $mf $tests --pkg-dir "$dest" --name "$name") \
            > "$OUT/matrix-$v.log" 2>&1 || { tail -30 "$OUT/matrix-$v.log"; exit 1; }
    else
        (cd "$W" && python3 tools/build_matrix.py --only $mf $tests --pkg-dir "$dest" --name "$name") \
            > "$OUT/matrix-$v.log" 2>&1 || { tail -30 "$OUT/matrix-$v.log"; exit 1; }
    fi
    tail -4 "$OUT/matrix-$v.log"
    B=$HOME/fm1_matrix/$mf/app/build
    rm -rf "$OUT/out-$v" && mkdir -p "$OUT/out-$v"
    cp "$B/$mf.elf" "$B/$mf.bin" "$B/$mf.fwsc" "$B/$mf-res.bin" "$B/unity.ll" "$B/firmware.json" "$OUT/out-$v/"
    cp -r "$B/o2" "$OUT/out-$v/o2"
    grep -h "image .* B;" $HOME/fm1_matrix/logs/$mf-build.log > "$OUT/out-$v/sizes.txt" || true
    cat "$OUT/out-$v/sizes.txt"
    if [ "$v" = clk ]; then                      # the overclock's gate and the stock clock before resets, on the IR
        python3 "$TREE/tests/host/cpu396_ir_check.py" "$OUT/out-$v/unity.ll" || {
            rm -f "$dest/$name.fwsc" "$dest/$name.fwsc.sha256" "$dest/$name-res.bin" "$dest/$name-res.bin.sha256" \
                "$dest/$name-src.tar.gz" "$dest/$name-src.tar.gz.sha256"
            echo "trial_b4: $name withdrawn: its IR fails the cpu396 check" >&2; exit 1; }
    fi
done
