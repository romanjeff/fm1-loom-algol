#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""PhotoSynthesis's listening page (the ps plan's Task 7, owner checkpoint 3): index.html in the listening folder, every
WAV tools/render_photo.sh made there with a player, grouped as LISTEN.md reads (the questions' A/B pairs first, then the
reference A/Bs, the variants, the grooves, the specials, the sweeps), each file's peak, loudest 50 ms and LUFS-I
(files.tsv), and the variants' levels by role (roles.tsv).

  python3 -I tools/photo_listen_index.py OUTDIR
Stdlib only."""
import html
import sys
from pathlib import Path

# the checkpoint-3 questions: (id, the question in plain words, the A file, the B file, the default if "your call"[,
# more files to hear with it])
QUESTIONS = [
    ("Q1", "The Spotmatic's event 50 ms after the 14th click (about as loud as a click): a pre-clack (14 clicks, the clack "
     "64 ms after the last) or a 15th click (15 clicks, the clack 15 ms after it)?", "q1_clack_A_14clicks_64ms", "q1_clack_B_15clicks_15ms",
     "A (14 clicks, 64 ms)"),
    ("Q2", "The lever's cores: the re-cut stop and the gated ratchet (now) or as first cut (the stop with 2.6 ms of the "
     "friction swell before it, the ratchet's floor ungated)?", "q2_cores_A_now", "q2_cores_B_p3b_part2", "A (now)"),
    ("Q3", "The SLR's close (the second curtain and the mirror down) against its open: now about +0 dB in loudness "
     "(short-term rms) and +3..+4 dB in peak; the reference recording's is +8 dB in loudness, +7.5 in peak. Loud enough?", "q3_close_A_now", "ref_shutter_slr_1_60_516489", "A (keep: louder needs the pack voice, "
     "the Deep Hauser image)"),
    ("Q4", "The flash's quiet gap between the pop and the whine: 0.24 s (the measured flashes range 0.16-0.75 s; the 148267 "
     "reference here has about 0.75 s) or none (the whine straight away)?", "q4_prewhine_A_0.24s", "q4_prewhine_B_0s",
     "A (0.24 s)"),
    ("Q5", "The thumb lever's throw: long first and last clicks (the hand's, x1.6) or an even ramp?", "q5_end_A_1.6",
     "q5_end_B_linear", "A (x1.6)"),
    ("Q6", "The rewind's zip at the release: as now (about level with the crank's strokes) or 6 dB quieter?",
     "q6_zip_A_release100", "q6_zip_B_release29", "A (as now)"),
    ("Q7", "The hand crank's rasp while held: a longer rasp that fades into the next stroke (now; about 35 dB down between "
     "strokes) or P5's shorter rasp, cut at about 170 ms, with silence between the strokes?", "q7_rasp_A_now",
     "q7_rasp_B_p5", "A (the longer rasp)"),
    ("Q8", "The lever synced to the tempo: the throw spans a 1/8 note, its clack on the grid (now), or a free throw at its "
     "own speed?", "q8_span_A_synced_1_8", "q8_span_B_free", "A (the span)"),
    ("Q9", "The flash's whine: 20 dB under the pop (now: the spec; the reference is 23 dB under; in a groove it sits about "
     "20 dB under the kit, close to inaudible) or 10 dB under it? Also to hear: P4's whine, 16 dB over the pop (louder "
     "than the whole kit in a groove).", "q9_whine_A_now", "q9_whine_B_10db_under_pop", "A (20 dB under the pop)",
     ["groove_flash_120", "q9_whine_B_flash_120", "q9_whine_C_p4_16db_over_pop", "q9_whine_C_flash_120"]),
    ("Z", "The zip core: synthesized (now) or the 649339 recording (CC BY 4.0)?", "zip_A_synth", "zip_B_recorded_649339",
     "A (synthesized)"),
    ("C", "The crank core: the recording (now, CC BY 4.0, a 1903 knob wind) or synthesized?", "crank_A_recorded",
     "crank_B_synth", "A (the recording)"),
]
REFS = [("ref_shutter_recipe_1_60", "ref_shutter_slr_1_60_516489", "the SLR at 1/60"),
        ("ref_shutter_recipe_1s", "ref_shutter_slr_1s_516489", "the SLR at 1 s (the cores' own exposure)"),
        ("ref_leaf_recipe_1_2", "ref_leaf_170139", "the leaf shutter (recipe 1/2 s; the recording ~0.4 s)"),
        ("ref_flash_recipe", "ref_flash_148267", "the flash: pop and recharge (recipe 3 s, the recording ~5 s)"),
        ("ref_advance_recipe_A_14clicks", "ref_advance_170139", "the lever wind (recipe 14 clicks; Q1's 15-click B: "
         "ref_advance_recipe_B_15clicks)"),
        ("ref_crank_recipe", "ref_crank_588609", "the hand crank (a Canonet, very faint)"),
        ("ref_crank_recipe", "ref_crank_721024", "the crank core's own source (a 1903 knob wind)"),
        ("ref_motor_rewind_recipe", "ref_motor_rewind_14117", "the motor rewind"),
        ("ref_zip_recipe", "ref_zip_649339", "the zip (its timbral target)")]


def tsv(p):
    if not p.exists():
        return []
    rows = [ln.split("\t") for ln in p.read_text().splitlines() if ln.strip()]
    return [dict(zip(rows[0], r)) for r in rows[1:]]


def main():
    if len(sys.argv) != 2:
        raise SystemExit("photo_listen_index.py OUTDIR")
    out = Path(sys.argv[1])
    files = {r["file"]: r for r in tsv(out / "files.tsv")}
    wavs = sorted(p.stem for p in out.glob("*.wav"))
    done = set()
    h = ["<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>",
         "<title>PhotoSynthesis renders</title><style>body{font:14px system-ui;margin:16px;max-width:1100px;background:#fff;"
         "color:#111}table{border-collapse:collapse;width:100%}td,th{padding:3px 6px;border-bottom:1px solid #ddd;"
         "text-align:left;vertical-align:middle}audio{height:28px;width:220px;max-width:100%}h2{margin-top:28px}"
         ".n{white-space:nowrap}.wrap{overflow-x:auto}@media (prefers-color-scheme: dark){body{background:#111;color:#ddd}"
         "td,th{border-color:#333}}</style>",
         "<h1>PhotoSynthesis: listening renders (checkpoint 3)</h1>",
         "<p>The pack's four models through the drumline engine as BeatNick runs them (the real cores), dry, 44.1 kHz stereo. "
         "One gain for every render (the loudest at -1 dBFS); the reference excerpts at their recipe's peak. LISTEN.md says "
         "what to listen for, and asks one verdict a sound: done / tune (what) / swap core (which).</p>"]

    def player(name):
        done.add(name)
        if name not in wavs:
            return f"<td colspan=2>(missing: {html.escape(name)})</td>"
        f = files.get(name, {})
        lv = f"{f.get('peak_dbfs', '')} / {f.get('lufs_i', '')}" if f else ""
        return (f"<td class=n>{html.escape(name)}<br><small>{lv}</small></td>"
                f"<td><audio controls preload=none src='{html.escape(name)}.wav'></audio></td>")

    h.append("<h2>The questions (A = the default now)</h2><div class=wrap><table><tr><th></th><th>Question</th><th>A</th>"
             "<th></th><th>B</th><th></th><th>If \"your call\"</th></tr>")
    for q, text, a, b, d, *more in QUESTIONS:
        h.append(f"<tr><td>{q}</td><td>{html.escape(text)}</td>{player(a)}{player(b)}<td>{html.escape(d)}</td></tr>")
        for i in range(0, len(more[0]) if more else 0, 2):
            pair = more[0][i:i + 2]
            h.append(f"<tr><td></td><td><small>{q}, also</small></td>{player(pair[0])}"
                     f"{player(pair[1]) if len(pair) > 1 else '<td colspan=2></td>'}<td></td></tr>")
        if more:
            done.difference_update(more[0])           # (also listed in their own group below)
    h.append("</table></div><p><small>Under each file: its peak dBFS / LUFS-I.</small></p>")
    h.append("<h2>Recipe against the recording</h2><div class=wrap><table><tr><th>What</th><th>Recipe</th><th></th>"
             "<th>Recording</th><th></th></tr>")
    for a, b, what in REFS:
        h.append(f"<tr><td>{html.escape(what)}</td>{player(a)}{player(b)}</tr>")
    h.append("</table></div>")
    roles = tsv(out / "roles.tsv")
    if roles:
        h.append("<h2>The variants' levels by role</h2><p>Each alone at velocity 127 against the default kit's kick "
                 "(loudest 50 ms; the flash: its pop; the rewind: held, its rms). Within 2 dB of the role, or "
                 "peak-limited: its peak reaches full scale before its level reaches the role.</p><div class=wrap><table>"
                 "<tr><th>Sound</th><th>Variant</th><th>Volume</th><th>Peak dBFS</th><th>Against the kick</th>"
                 "<th>Role</th><th>Off</th><th>Verdict</th></tr>")
        for r in roles:
            h.append(f"<tr><td>{r['sound']}</td><td>{r['variant']}</td><td>{r['volume']}</td><td>{r['peak_dbfs']}</td>"
                     f"<td>{r['vs_kick_db']}</td><td>{r['role_db']}</td><td>{r['off_db']}</td><td>{r['verdict']}</td></tr>")
        h.append("</table></div>")
    groups = [("The variants alone", lambda n: n.endswith("_solo")),
              ("Grooves: 4 bars beside the default kit (bar 1 A, bar 2 B, bars 3-4 both)",
               lambda n: n.startswith("groove_") or n.startswith("kit_only_") or n.startswith("q9_whine_B_flash")
               or n.startswith("q9_whine_C_flash")),
              ("Specials", lambda n: n.split("_")[0] in ("shutter", "flash", "rewind", "ref")),
              ("Velocity sweeps (20, 40, 60, 80, 100, 127)", lambda n: n.startswith("vel_")),
              ("Knob sweeps (0, 32, 64, 96, 127; a switch off, on), on variant A", lambda n: n.startswith("sweep_")),
              ("Other", lambda n: True)]
    for title, test in groups:
        names = [n for n in wavs if n not in done and test(n)]
        if not names:
            continue
        h.append(f"<h2>{html.escape(title)}</h2><div class=wrap><table>")
        for n in names:
            h.append(f"<tr>{player(n)}</tr>")
        h.append("</table></div>")
    (out / "index.html").write_text("\n".join(h) + "\n", encoding="utf-8")
    print(f"index.html: {len(wavs)} files")


if __name__ == "__main__":
    main()
