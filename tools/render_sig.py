#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The signature track's listening pack (sig SIG1, the owner's checkpoint): a song scene in each style, 8 bars with
SIGNATURE off and 8 with it on, in Deep Hauser (Fiber Art) and in BeatNick (PhotoSynthesis), on the song-live simulators
of each build; one family a style (the one whose percussion lanes give the pack the most to play: hip hop's break, new
wave's compurhythm, goth's motorik, house's jacking, trance's uplifting, techno's berlin), and goth's tribal (its toms
stay on track 1) and hip hop's trap as well. The scene is made as tools/render_styles.py makes its renders (HOME page 1 song
machine, ALGO the style, its players and sounds, the family pinned on the Groove page, entropy 30, KEY A) and the file
is the FM-1's output with MASTER full up, 6 dB up (render_styles.master6); off and on are the same seed, the same notes.
  render_sig.py DH_HOST BN_HOST OUT       (the simulators: LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber, and
                                           LOOM_PACKS=photo LOOM_PHOTO_LIVE=1; tools/render_sig.sh builds them)
Writes OUT/*.wav (BUILD_STYLE_FAMILY_off|on), OUT/files.tsv (each file's track 1 and track 5 hits, peak dBFS, LUFS-I),
OUT/LISTEN.md (what to listen for, the mapping in words: tools/gen_styles.py sig_words) and OUT/index.html. Needs
ffmpeg."""
import html
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import render_styles as R  # noqa: E402
import styles as S  # noqa: E402

# (style, family 1-based): each style's family with percussion lanes the pack takes, then tribal and trap
CASES = [(0, 2), (1, 3), (2, 4), (3, 3), (4, 1), (5, 3), (2, 3), (0, 3)]
BUILDS = [("dh", "Deep Hauser", "fiber", "Fiber Art"), ("bn", "BeatNick", "photo", "PhotoSynth")]


def script(si, pin, sig):
    st = S.STYLES[si]
    f = st.families[pin - 1]
    s = R.setup(si, st, R.fam_bpm(st, f), 1101 + 17 * si + 1101 * (pin - 1), 30, pin)
    s += ["expect machsig %d" % (3 if sig else 0), "expect machfam1 %d" % pin, "master 4096", "wav r.wav", "tap PLAY",
          "bars 8", "wavstop", "tap PLAY", "wait 100", "expect seqheld 0"]
    return "\n".join(s) + "\n"


def run(host, out, job):
    b, si, pin, sig = job
    st = S.STYLES[si]
    name = "%s_%s_%s_%s" % (b, R.TAG[si], st.families[pin - 1].name.replace(" ", "").replace("-", ""), "on" if sig else "off")
    d = out / "run" / name
    d.mkdir(parents=True, exist_ok=True)
    (d / "r.xy").write_text(script(si, pin, sig) + "expect drumhits1 -1\nexpect drumhits5 -1\n")
    p = subprocess.run([host, str(d / "r.xy"), str(d)], capture_output=True, text=True,
                       env=dict(os.environ, LOOM_LOAD="0", LOOM_SIG="1" if sig else "0"))
    hits = {int(t): int(v) for t, v in re.findall(r"expect drumhits(\d) == -1, got (\d+)", p.stdout)}
    bad = [ln for ln in p.stdout.splitlines() if (ln.startswith("FAIL") and "drumhits" not in ln) or "unknown" in ln]
    if bad or len(hits) != 2:
        return job, name, None, bad or p.stdout.splitlines()[-3:]
    clip, lim, secs = R.master6(d / "r.wav", out / (name + ".wav"))
    lu, pk = R.ffm(out / (name + ".wav"))
    return job, name, dict(t1=hits[1], t5=hits[5], lufs=lu, peak=pk, secs=secs, bpm=R.fam_bpm(st, st.families[pin - 1])), []


def listen_md(rows):
    gs = __import__("gen_styles")
    out = ["# The signature track: listening check (sig SIG1)", "",
           "A song in Deep Hauser and in BeatNick now plays its percussion on the build's own pack: Fiber Art in Deep",
           "Hauser, PhotoSynthesis in BeatNick. Track 1 keeps the style kit's kick, backbeat, hats and crash; the style's",
           "percussion lanes (its rim, shaker or tambourine, cowbell, toms) play the pack's kit on track 5. These files are",
           "the same scene twice: **off** is SIGNATURE off (everything on the style kit, as before), **on** is SIGNATURE on",
           "(the percussion on the pack). Same seed, same notes, 8 bars at the family's tempo, entropy 30.", "",
           "- The FM-1's output with MASTER full up, 6 dB up (as the style renders); 44.1 kHz stereo 16-bit.",
           "- **`index.html`** has a player for every file, off and on side by side, each file's peak and loudness, and how",
           "  many hits each track played (track 1 + track 5 on = track 1 off: nothing is added or lost).",
           "- Each pack hit plays one unit: one stitch, one snip, one click; one shutter release, one half-turn of the",
           "  crank. Held bursts and trains do not come from the drums.", "",
           "**What I need back, per style and build:** keep / swap a sound (say which pack sound for which role) / move a",
           "lane back to track 1 / level (track 5 louder or quieter). For any style you skip, the mapping stays as it is.", "",
           "## Questions", "",
           "| | Question | If \"your call\" |", "|---|---|---|",
           "| Q1 | Is track 5's level right against the kit? It plays at the pack kit's own levels (each key's volume as "
           "the pack's listening set them), track 5 at the default mix. | keep |",
           "| Q2 | Hip hop and new wave play little percussion, so little of the pack: boom bap, drill, rock and new "
           "wave's motorik none in their main bars, break and trap one hit a bar (here: break). Accepted for now "
           "(2026-11-24): still fine after hearing it? | keep |",
           "| Q3 | Techno keeps its rim and rumble (keys 7, 8) on track 1, so only detroit's cowbell, rolling's tom and "
           "berlin's and minimal's cowbell lanes move (here: berlin's cowbell; its rumble stays). Enough? | keep |",
           "| Q4 | The BeatNick fallback (the in-track hybrid: the pack's sounds inside the style kits, no track 5) is not "
           "rendered here: it is only for BeatNick, if the fugue does not fit. | - |", "",
           "## The files", "", "| Build | Style, family | BPM | off | on | track 1 off -> on, track 5 on |",
           "|---|---|---|---|---|---|"]
    for (b, si, pin), r in rows:
        st = S.STYLES[si]
        off, on = r.get(0), r.get(1)
        if not off or not on:
            continue
        out.append("| %s | %s, %s | %d | `%s` | `%s` | %d -> %d, %d |" % (
            dict(dh="Deep Hauser", bn="BeatNick")[b], st.name, st.families[pin - 1].name, off[1]["bpm"], off[0],
            on[0], off[1]["t1"], on[1]["t1"], on[1]["t5"]))
    out += ["", "## Which sound plays what", "",
            "By the style kit's key the lane plays (tools/styles.py SIG_ROLES; the families' own keys stay):", ""]
    out.append(gs.sig_words("fiber"))
    out.append(gs.sig_words("photo"))
    return "\n".join(out) + "\n"


def index_html(rows):
    h = ["<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>",
         "<title>Signature track renders</title><style>body{font:14px system-ui;margin:16px;max-width:1100px;"
         "background:#fff;color:#111}table{border-collapse:collapse;width:100%}td,th{padding:3px 6px;border-bottom:1px solid"
         " #ddd;text-align:left;vertical-align:middle}audio{height:28px;width:220px;max-width:100%}.n{white-space:nowrap}"
         ".wrap{overflow-x:auto}@media (prefers-color-scheme: dark){body{background:#111;color:#ddd}td,th{border-color:#333}}"
         "</style>",
         "<h1>The signature track: SIGNATURE off and on (sig SIG1)</h1>",
         "<p>The same scene twice, 8 bars: off, everything on the style kit (track 1); on, the style's percussion lanes on "
         "the pack's kit on track 5. LISTEN.md says what to listen for and what the mapping is. Under each file: its peak "
         "dBFS / LUFS-I and the hits of track 1 and track 5.</p>"]
    for b, bname, _, kit in BUILDS:
        h.append("<h2>%s (%s on track 5)</h2><div class=wrap><table><tr><th>Style, family</th><th>off</th><th></th>"
                 "<th>on</th><th></th></tr>" % (html.escape(bname), html.escape(kit)))
        for (bb, si, pin), r in rows:
            if bb != b:
                continue
            st = S.STYLES[si]
            cells = []
            for sig in (0, 1):
                if sig not in r:
                    cells.append("<td colspan=2>(missing)</td>")
                    continue
                n, m = r[sig]
                cells.append("<td class=n>%s<br><small>%.1f / %.1f; T1 %d, T5 %d</small></td><td><audio controls "
                             "preload=none src='%s.wav'></audio></td>" % (html.escape(n), m["peak"], m["lufs"], m["t1"],
                                                                         m["t5"], html.escape(n)))
            h.append("<tr><td>%s, %s</td>%s</tr>" % (html.escape(st.name), html.escape(st.families[pin - 1].name),
                                                     "".join(cells)))
        h.append("</table></div>")
    return "\n".join(h) + "\n"


def main():
    if len(sys.argv) != 4:
        raise SystemExit("render_sig.py DH_HOST BN_HOST OUT")
    hosts = dict(dh=sys.argv[1], bn=sys.argv[2])
    out = Path(sys.argv[3])
    out.mkdir(parents=True, exist_ok=True)
    jobs = [(b, si, pin, sig) for b, *_ in BUILDS for si, pin in CASES for sig in (0, 1)]
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res = list(ex.map(lambda j: run(hosts[j[0]], out, j), jobs))
    rows, fail, tsv = {}, 0, ["file\tbuild\tstyle\tfamily\tsig\ttrack1_hits\ttrack5_hits\tpeak_dbfs\tlufs_i"]
    for (b, si, pin, sig), name, m, bad in res:
        if m is None:
            print("FAIL %s: %s" % (name, "; ".join(bad[:3])))
            fail = 1
            continue
        rows.setdefault((b, si, pin), {})[sig] = (name, m)
        tsv.append("%s\t%s\t%s\t%s\t%s\t%d\t%d\t%.2f\t%.2f" % (name, b, R.TAG[si], S.STYLES[si].families[pin - 1].name,
                                                              "on" if sig else "off", m["t1"], m["t5"], m["peak"], m["lufs"]))
    for k, r in rows.items():                         # (the split conserves the hits: on's track 1 + 5 = off's track 1)
        if 0 in r and 1 in r and (r[0][1]["t5"] or r[1][1]["t1"] + r[1][1]["t5"] != r[0][1]["t1"]):
            print("FAIL %s: hits off %d, on %d + %d" % (r[0][0], r[0][1]["t1"], r[1][1]["t1"], r[1][1]["t5"]))
            fail = 1
    order = sorted(rows.items(), key=lambda kv: ([b for b, *_ in BUILDS].index(kv[0][0]), CASES.index(kv[0][1:])))
    (out / "files.tsv").write_text("\n".join(tsv) + "\n")
    (out / "LISTEN.md").write_text(listen_md(order))
    (out / "index.html").write_text(index_html(order))
    import shutil
    shutil.rmtree(out / "run", ignore_errors=True)
    print("render_sig: %d files%s" % (len(tsv) - 1, ", FAILED" if fail else ""))
    return fail


if __name__ == "__main__":
    sys.exit(main())
