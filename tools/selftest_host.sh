#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# The device self-test's host reference (up U12d): the host drivers of its cases, built against a build's own generated
# headers (its manifest's packs and modules: the build's app/build/gen, after its ./build.sh), so their lines are the
# ones the FM-1 built from that tree should give:
#   tests/host/dsp_hash.c --h32 (tests/host/dsp_cases.c), then tests/host/seq_cases.c --h32 (seq_cases.c, lz_cases.c)
# in the device's order (app/selftest.c: the DSP's, the sequencer's, lz's; its engine cases have no host driver: the
# host simulator's self-test gives them, tools/selftest_cmp.py). BANK: the user bank the DSP cases see (breaks: the
# host's break pack, tests/host/breaks.h, as dsp_hash.sh; none: no bank, as a unit with nothing installed; or a bank
# image file) - the cases that read it are the dev-only ones (tools/selftest_cmp.py --devonly).
#   sh tools/selftest_host.sh GENDIR OUT [BANK] [extra cc flags]
set -eu
cd "$(dirname "$0")/.."
GEN=$1; OUT=$2; BANK=${3:-breaks}
[ $# -ge 3 ] && shift 3 || shift $#
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
[ -f "$GEN/mods.h" ] && [ -f "$GEN/packs.h" ] && [ -f "$GEN/samples.h" ] || { echo "selftest_host: $GEN is not a build's gen directory"; exit 2; }
W=build/host/selftest_host
mkdir -p $W build/gen
[ -f build/gen/res909.bin ] || "$PY" tools/gen_909res.py build/gen/res909.bin >/dev/null
[ -f build/gen/breaks_fset.bin ] || "$PY" tests/host/make_banks.py breaks build/gen/breaks_fset.bin
case $BANK in
    breaks) BDEF="" ;;
    none) BDEF="-DDSP_HASH_NO_BANK" ;;
    *) BDEF="-DDSP_HASH_BANK=\"$BANK\"" ;;
esac
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST $BDEF "$@" -I"$GEN" -Iapp/dsp \
    -Ibase/include -Itests/host -o $W/dsp_hash tests/host/dsp_hash.c tests/host/dsp_cases.c app/dsp/synth.c \
    app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c app/dsp/pack.c app/dsp/pack_fiber.c \
    app/dsp/pack_kit.c app/dsp/pack_photo.c app/dsp/bass303.c app/dsp/fx.c -lm
# the fugue machine's units (app.c's unity: seq/fugue.c, seq/fugue_glue.c) when the build has it live: seq.c's FUGUE row
# calls fug_reset/fug_harmony/fug_gate (BN-RC1 review I1: the BeatNick + fugue build did not link)
FUG=""
grep -q '^#define MOD_FUGUE 1' "$GEN/mods.h" && FUG="app/seq/fugue.c app/seq/fugue_glue.c"
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST -DSEQ_CASES_MAIN "$@" \
    -Iapp -Iapp/seq -Iapp/dsp -I"$GEN" -Ibase/include -Itests/host -o $W/seq_cases \
    tests/host/seq_cases.c app/seq/seq.c app/seq/pattern.c app/seq/constellation.c app/seq/con_tables.c app/seq/euclid.c \
    app/seq/nebula.c app/seq/neb_tables.c app/seq/song.c $FUG
{ $W/dsp_hash --h32; $W/seq_cases --h32; } > "$OUT"
echo "selftest_host: $(wc -l < "$OUT") cases into $OUT (gen $GEN, bank $BANK)"
