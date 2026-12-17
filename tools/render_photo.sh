#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# PhotoSynthesis' listening renders (the ps plan's Task 7, owner checkpoint 3; tools/render_photo.c): the pack's models
# through the drumline engine on the host, as BeatNick runs them (PhotoSynthesis alone and live, the real cores), the
# variants from tools/packs.py VARIANTS["photo"]. WAVs (44.1 kHz stereo, one gain for all) in OUTDIR (default
# docs/superpowers/audio/photo/listen/ under $FM1), with roles.tsv (each variant against the kick, by role) and files.tsv
# (each file's peak, loudest 50 ms and LUFS-I), then the reference excerpts (tools/photo_refs.py) and index.html
# (tools/photo_listen_index.py). The checkpoint-3 questions' B sides come from binaries built with another constant (-D:
# pack_photo.h's #ifndef) or other cores (a samples.h from a copy of app/samples/photo with cores swapped):
#   clack15      PS_CLACK_S 15 ms                     the Spotmatic's 1413.5 ms event a 15th click
#   pre0         PS_PRE_S 0                           the whine straight after the pop
#   end10        PS_ADV_END 1.0                       the hand's throw a plain ramp
#   rasp         PS_RASP0/1 0.3/0.9                   P5's rasp length (dead air between the strokes)
#   cores_old    the ratchet and the stop as P3b part 2 cut them (git cbd93b8: needs a git checkout; skipped, with a
#                warning, outside one), the zip the 649339 recording ($AB)
#   crank_synth  the crank synthesized (tools/synth_crank.py)
#   whine10      PS_WHINE_LO/HI x sqrt 10             the flash's whine ~10 dB under its pop (the firmware's: ~20, the spec)
#   whine_p4     PS_WHINE_LO/HI 0.08/0.12             P4's whine, ~16 dB over its pop (before ps P7 fix 1)
#   tools/render_photo.sh [OUTDIR]     tools/render_photo.sh levels|check     (the level table only; check: exit 1 if a
#                                                                            variant is more than 2 dB from its role)
# Env: FM1 (the fm1 folder: wsl/env.sh), INCOMING (default $FM1/samples/photo/incoming, read only), AB (default
# $FM1/samples/photo/ab), PYTHON.
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
G=build/gen_photolisten
mkdir -p "$G" build/gen build/host
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "$PY" tools/gen_samples.py "$G/samples.h" >/dev/null
LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "$PY" tools/gen_packs.py "$G/packs.h"
"$PY" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
"$PY" tools/gen_presets.py "$G/presets.h"
[ -f build/gen/wavetables.h ] || "$PY" tools/gen_wavetables.py build/gen/wavetables.h >/dev/null
"$PY" tools/packs.py variants photo > build/host/photo_variants.tsv
"$PY" tools/packs.py roles > build/host/photo_roles.tsv
# build NAME GENDIR [-D...]: build/host/render_photo_NAME
build() {
    n=$1 g=$2
    shift 2
    $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -DPLAT_HOST "$@" -I"$g" -I"$G" -Iapp/dsp -Ibase/include -Ibuild/gen \
        -o build/host/render_photo_$n tools/render_photo.c app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c \
        app/dsp/sample.c app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c -lm
}
build main "$G"
case "$1" in
levels|check|probe)
    exec build/host/render_photo_main build/host/photo_variants.tsv /dev/null "$1" build/host/photo_roles.tsv ;;
esac
FM1="${FM1:-..}"
OUT="${1:-$FM1/docs/superpowers/audio/photo/listen}"
INCOMING="${INCOMING:-$FM1/samples/photo/incoming}"
AB="${AB:-$FM1/samples/photo/ab}"
# a samples.h from a copy of app/samples/photo with some cores swapped: swap GENDIR CORE=FILE...
swap() {
    g=$1
    shift
    rm -rf "$g" && mkdir -p "$g/samples/photo"
    cp app/samples/photo/*.wav "$g/samples/photo/"
    for c in "$@"; do
        cp "${c#*=}" "$g/samples/photo/${c%%=*}.wav"
    done
    LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 "$PY" - "$g/samples" "$g/samples.h" <<'EOF' >/dev/null
import runpy, sys
from pathlib import Path
sys.path.insert(0, "tools")
import packs                                   # (gen_samples.py reads the cores through packs.core_file)
packs.SAMPLE_DIR = Path(sys.argv[1])
sys.argv = ["gen_samples.py", sys.argv[2]]
runpy.run_path("tools/gen_samples.py", run_name="__main__")
EOF
}
# (Q2's old cores come from git: outside a checkout the cores_old set is skipped, the rest rendered)
OLD=cores_old
if top=$(git rev-parse --show-toplevel 2>/dev/null) &&
    git -C "$top" show cbd93b8:app/samples/photo/ps_ratchet.wav > build/host/photo_ratchet_p3b2.wav &&
    git -C "$top" show cbd93b8:app/samples/photo/ps_stop.wav > build/host/photo_stop_p3b2.wav; then
    swap build/gen_photolisten_old ps_ratchet=build/host/photo_ratchet_p3b2.wav ps_stop=build/host/photo_stop_p3b2.wav \
        ps_zip="$AB/ps_zip_649339/ps_zip.wav"
else
    echo "render_photo.sh: WARNING: no git checkout (or no commit cbd93b8): Q2's B and the zip's B (the cores_old set)" \
        "are not rendered; that set needs P3b part 2's ratchet and stop from git" >&2
    OLD=
fi
"$PY" -I tools/synth_crank.py build/host/photo_crank_synth.wav
swap build/gen_photolisten_crank ps_crank=build/host/photo_crank_synth.wav
build clack15 "$G" -DPS_CLACK_S=0.015f
build pre0 "$G" -DPS_PRE_S=0.0f
build end10 "$G" -DPS_ADV_END=1.0f
build rasp "$G" -DPS_RASP0=0.3f -DPS_RASP1=0.9f
[ -n "$OLD" ] && build cores_old build/gen_photolisten_old
build crank_synth build/gen_photolisten_crank
build whine10 "$G" -DPS_WHINE_LO=0.0042164f -DPS_WHINE_HI=0.0063246f
build whine_p4 "$G" -DPS_WHINE_LO=0.08f -DPS_WHINE_HI=0.12f
mkdir -p "$OUT"
rm -f "$OUT"/*.wav
build/host/render_photo_main build/host/photo_variants.tsv "$OUT" main build/host/photo_roles.tsv | tee build/host/render_photo.log
GAIN=$(sed -n 's/^GAIN //p' build/host/render_photo.log)
for s in clack15 pre0 end10 rasp $OLD crank_synth whine10 whine_p4; do
    build/host/render_photo_$s build/host/photo_variants.tsv "$OUT" $s "$GAIN" | tee -a build/host/render_photo.log
done
"$PY" -I tools/photo_refs.py "$INCOMING" "$OUT" | tee -a build/host/render_photo.log
"$PY" -I tools/photo_listen_index.py "$OUT"
