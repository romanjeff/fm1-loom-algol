#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The Nebula round against the m12 build (9568aea, the build before it; Task 6), both ways, by each build's own
# app/project.c (tests/host/projdump.c, built twice):
#   t_m12_proj_loads    a format 21 project the m12 build saved (Euclid and Stars records on T1, T3, T4: made here by
#                       the m12 code itself, from store_up20.bin) loads byte-identically into patterns_t and the settings
#                       in this build; tests/fixtures/cut_sample.bin (format 21, before cut 1) into patterns_t;
#   t_neb_proj_on_m12   tests/fixtures/neb_proj.bin (tests/fixtures/make_neb_proj.xy: T2 on Nebula, player 7, its record
#                       edited) loads in the m12 build with T2's player OFF, its record zeroed (sub-kind 3 is none to it),
#                       and every other track as this build loads it.
# The m12 tree comes from the scratch repo (M12_REPO; no default) by git archive into build/host/m12 (no
# worktree left behind); without that repo the test says skip.
#   sh tests/host/m12_compat_test.sh
set -eu
cd "$(dirname "$0")/../.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
REPO="${M12_REPO:-/nonexistent}"
REV=9568aea
W=build/host/m12
OUT=build/host/m12_out
if ! git -C "$REPO" cat-file -e "$REV^{commit}" 2>/dev/null; then
    echo "skip m12_compat: no $REPO with $REV (M12_REPO)"
    exit 0
fi
mkdir -p build/gen build/host "$OUT"
if [ ! -f "$W/.rev_$REV" ]; then
    rm -rf "$W" && mkdir -p "$W"
    git -C "$REPO" archive "$REV" app tools | tar -x -C "$W"
    touch "$W/.rev_$REV"
fi
for d in . "$W"; do                                   # each tree's own generated headers
    mkdir -p "$d/build/gen"
    [ -f "$d/build/gen/wavetables.h" ] || (cd "$d" && "$PY" tools/gen_wavetables.py build/gen/wavetables.h)
    [ -f "$d/build/gen/samples.h" ] || (cd "$d" && "$PY" tools/gen_samples.py build/gen/samples.h >/dev/null)
    [ -f "$d/build/gen/presets.h" ] || (cd "$d" && "$PY" tools/gen_presets.py build/gen/presets.h)
    [ ! -f "$d/tools/gen_packs.py" ] || (cd "$d" && "$PY" tools/gen_packs.py build/gen/packs.h)   # (m12 had no packs)
    [ ! -f "$d/tools/gen_mods.py" ] || (cd "$d" && "$PY" tools/gen_mods.py build/gen/mods.h)     # (nor modules: song machine Task 1)
done
build() {   # build TREE OUT
    pk=""                                             # (the pack units: the trees that have them, Fiber Art Task 5 on)
    for u in pack pack_fiber pack_kit pack_photo; do [ ! -f "$1/app/dsp/$u.c" ] || pk="$pk $1/app/dsp/$u.c"; done
    [ ! -f "$1/app/seq/mach.c" ] || pk="$pk $1/app/seq/mach.c"   # (the song machine's block: song machine Task 3 on)
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion ${WERROR--Werror} -Wno-unused-function \
        -DPLAT_HOST -I"$1/app" -I"$1/app/seq" -I"$1/app/dsp" -Ibase/include -I"$1/build/gen" \
        -o "$2" tests/host/projdump.c "$1/app/seq/pattern.c" "$1/app/seq/plpages.c" "$1/app/dsp/synth.c" \
        "$1/app/dsp/drumline.c" "$1/app/dsp/d909.c" "$1/app/dsp/digisophie.c" "$1/app/dsp/sample.c" "$1/app/dsp/bass303.c" \
        "$1/app/dsp/fx.c" $pk -lm
}
build . build/host/projdump
build "$W" build/host/projdump_m12
NEW=build/host/projdump
OLD=build/host/projdump_m12
# t_m12_proj_loads
$OLD make tests/fixtures/store_up20.bin "$OUT/m12_gen.bin"
$OLD load "$OUT/m12_gen.bin" 1 "$OUT/m12_gen.old"
$NEW load "$OUT/m12_gen.bin" 1 "$OUT/m12_gen.new"
$NEW cmp "$OUT/m12_gen.new" "$OUT/m12_gen.old" 0
$OLD load tests/fixtures/cut_sample.bin 0 "$OUT/cut.old"
$NEW load tests/fixtures/cut_sample.bin 0 "$OUT/cut.new"
$NEW cmp "$OUT/cut.new" "$OUT/cut.old" -1           # (patterns only: cut 1 made its sample and slice sounds knit here)
echo "ok m12_proj_loads"
# t_neb_proj_on_m12
$OLD load tests/fixtures/neb_proj.bin 0 "$OUT/neb.old"
$NEW load tests/fixtures/neb_proj.bin 0 "$OUT/neb.new"
$NEW cmp "$OUT/neb.new" "$OUT/neb.old" 2
echo "ok neb_proj_on_m12"
