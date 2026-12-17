#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Listening renders of the kit's per-key envelopes and filters and the sample model (tools/render_drums.c: the units
# dry; the sample engine and its presets went with cut 1, 2026-11-04), into build/drum_renders/ with index.html (a player for each) and index.txt.
# The factory samples themselves (22.05 kHz) are in build/drum_renders/factory/. Silent: nothing is played.
#   tools/render_drums.sh
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
PY="${PYTHON:-python3}"
OUT=build/drum_renders
mkdir -p "$OUT" build/gen build/host
"$PY" tools/gen_samples.py build/gen/samples.h "$OUT/factory" >/dev/null
"$PY" tools/gen_packs.py build/gen/packs.h
"$PY" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
"$PY" tools/gen_presets.py build/gen/presets.h
[ -f build/gen/wavetables.h ] || "$PY" tools/gen_wavetables.py build/gen/wavetables.h >/dev/null
$CC -O2 -std=c99 -DPLAT_HOST -Iapp/dsp -Ibase/include -Ibuild/gen -o build/host/render_drums tools/render_drums.c \
    app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c app/dsp/synth.c app/dsp/sample.c \
    app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c app/dsp/bass303.c -lm
rm -f "$OUT"/*.wav
build/host/render_drums "$OUT"
"$PY" - "$OUT" <<'EOF'
import html, sys
from pathlib import Path
out = Path(sys.argv[1])
rows = [l.split("\t") for l in (out / "index.txt").read_text().splitlines() if l.strip()]
facts = sorted((out / "factory").glob("*.wav"))
page = ["<!doctype html><meta charset=utf-8><title>LOOM-8 drum renders</title>",
        "<style>body{font:15px system-ui;margin:24px;max-width:860px}td{padding:4px 8px;vertical-align:middle}"
        "audio{height:30px}</style><h1>LOOM-8: per-key envelopes and filters, samples</h1>",
        "<p>Dry from the units (no FX, no master) unless it says so. The factory samples are placeholders, made by "
        "tools/gen_samples.py.</p><table>"]
for name, peak, what in rows:
    page.append(f"<tr><td><b>{html.escape(name)}</b><br>{html.escape(what)}</td><td>{html.escape(peak)} dBFS</td>"
                f"<td><audio controls preload=none src='{html.escape(name)}.wav'></audio></td></tr>")
page.append("</table><h2>The factory samples</h2><table>")
for f in facts:
    page.append(f"<tr><td>{html.escape(f.stem)}</td><td><audio controls preload=none src='factory/{f.name}'></audio></td></tr>")
page.append("</table>")
(out / "index.html").write_text("\n".join(page))
print(f"renders: {out}/index.html ({len(rows)} renders, {len(facts)} factory samples)")
EOF
