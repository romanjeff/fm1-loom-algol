#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The fugue machine's listening renders (fugue plan Task 10, the owner's checkpoint 1): fugue scenes made as a player
makes them (HOME page 1 KNOB 1 to fugue on a new project: scene 1 the fugue's, its consort sounds, minor), then the
render's parameters set (KNOB 3 the scale; machset the voices' seeds, BUSY and entropy and the scene's Strictness;
the leader's record its THEME), played by the fugue-live host simulator to WAVs, then measured. Run by
tools/render_fugue.sh (which builds the simulator and tools/fugue_form, the form's table).
  render_fugue.py HOST FORM OUT                    (OUT: the MP3s, index.html, levels.tsv, results.json)
  render_fugue.py --index FORM OUT                 (index.html, levels.tsv and results.json again from OUT/results.json
                                                    and FORM: the form's fields recomputed, nothing rendered)
results.json: {"rendered": the tree the audio came from, "indexed": the tree that wrote the index, "renders": [...]};
a tree is {"commit", "status"} (`git status --porcelain`, from render_fugue.sh's FUGUE_TREE_COMMIT and _STATUS). A
results.json from before (a bare list) records no tree: RENDERED=<commit> (the env) names the clean commit it came from.

The renders (BPM 100, KEY C; the defaults: Strictness 80, THEME 2, natural minor, BUSY mid, entropy 20; seeds 1009 and
each voice 37 on; seed 1009's entry order is S A T B and its first toss da capo, its second a continue: fugue_form):
  matrix    Strictness 100, 70, 35 and 0 x THEME 1 and 2 bars x natural minor, major and dorian, 24 bars each (one
            cycle at THEME 2 plus the exposition)
  default   64 bars at the defaults: the da capo (bar 24's toss), then cycle 2 after the second exposition (its toss
            a continue at bar 48: cycle 3 follows at once)
  s16       the leader's entropy 100 (seed 1020: cycle 1 plain, its toss a continue; cycle 2 redrawn, S16), 40 bars
  busy      BUSY low, mid and high on the alto, the rest at the defaults, 24 bars
  bass      the defaults with tracks 1-3 silent (their level 0): the bass alone, the small-speaker check (risk 11)
Each file is the FM-1's output with MASTER full up, 6 dB up (the codec's headroom, as tools/render_styles.py), encoded
as MP3 (WAV kept only where ffmpeg cannot encode). The checks (CHECKS below; index.html and the task report):
  peak      every file's peak at or under -1 dBFS, no clipped sample
  balance   the default render played once a voice (app/host.c LOOM_SOLO=T,fx1,fx2, LOOM_MST=raw): each voice's
            loudness (ffmpeg ebur128, LUFS-I) within 3 dB of every other's (the loudest less the quietest <= 3)
  glide     the soprano and the alto: the track's voice mode and glide (TP_PORTA) as the simulator reads them, and the
            line's note gaps (MIDI out): a mono or legato track with glide glides every note from the last one's pitch
            (app/dsp/synth.c: the release still sounds over the gap), a poly one never
  expo8     the first 8 bars' roles read from the default render's MIDI out (app/host.c midi_out.txt; the bar lines from
            a silent marker note on track 8's step 1 every 4 bars), against tests/host/fugue_test.c t_expo_first8: S
            alone in bars 1-2, A's answer in 3-4, T's subject in 5-6 an octave or more below S's, B's answer in 7-8 below
            A's, each voice silent before its entry, the answers the subject's rhythm and its degrees up 4 (3 on the
            head's 5ths: the tonal answer)
CONSORT=a,b,c,d (the env): the four voices' sounds forced (machsnd) for a trial of other presets; RENDER=k1,k2: only
those kinds (and the checks they feed)."""
import html
import json
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from render_styles import ffm, master6, REF_NAME, ENGINE, VOLUME   # noqa: E402  (the measures, the presets)

BPM = 100
BAR_MS = 4 * 60000.0 / BPM
SEED = 1009                    # (order S A T B; cycle 1's toss da capo, cycle 2's a continue: fugue_form)
SEED_S16 = 1020                # (cycle 1 plain and continued; cycle 2 redrawn at the leader's entropy 100)
SCALES = {"minor": 1, "major": 0, "dorian": 2}   # (seq.h BS_*; the fugue starts in natural minor)
VOICE = ["soprano", "alto", "tenor", "bass"]
ROLE = ["rest", "theme", "answer", "CS", "free", "sequence", "root", "cadence", "hold"]
ROLE_CODE = {"rest": "·", "theme": "Th", "answer": "An", "CS": "CS", "free": "f", "sequence": "sq", "root": "rt",
             "cadence": "cd", "hold": "hd"}


def anti(L):
    """the anti-goal for THEME L: where the answer falls (the alto's entry after the soprano's L bars)"""
    return ("the answer in %s must be heard as the theme (the soprano's %s a 4th below, in the alto); not random "
            "notes in a scale" % (("bar 2", "bar 1") if L == 1 else ("bars 3-4", "bars 1-2")))


def seeds(s):
    return [s + 37 * t for t in range(4)]


def rec(L):
    """the leader's fugue record (seq/pattern.c FD_FG, LSB first): the sub-kind 7 tag, THEME L, OCTAVE 0, STRICT default,
    velocity 100, BUSY mid, entropy 20, seed 0 (the scene's BUSY, entropy, seed and Strictness ride over these)"""
    b = [0x1F | L << 5 | 0x80, 0x00, 100, 1 | 20 << 1] + [0] * 15
    return "".join("%02x" % x for x in b)


def jobs():
    out = []
    d = dict(strict=80, L=2, scale="minor", seeds=seeds(SEED), busy=[2] * 4, ent=[20] * 4, bars=24, mute=[])
    for s in (100, 70, 35, 0):
        for L in (1, 2):
            for sc in ("minor", "major", "dorian"):
                out.append(dict(d, kind="matrix", strict=s, L=L, scale=sc, name="fg_s%d_L%d_%s" % (s, L, sc)))
    out.append(dict(d, kind="default", bars=64, name="fg_default64_dacapo"))
    out.append(dict(d, kind="s16", bars=40, seeds=seeds(SEED_S16), ent=[100, 20, 20, 20], name="fg_s16_e100"))
    for b, nm in ((1, "low"), (2, "mid"), (3, "high")):
        out.append(dict(d, kind="busy", busy=[2, b, 2, 2], name="fg_busy_alto_%s" % nm))
    out.append(dict(d, kind="bass", mute=[1, 2, 3], name="fg_bass_alone"))
    return out


def script(job, extra=()):
    s = ["wait 300", "bpm %d" % BPM, "tap HOME", "expect page Mode", "turn K1 1", "expect machmode 2", "turn K1 1",
         "expect machmode 1", "expect listopen 0", "expect par9.e3 1"]   # (fg T14 fix: compose -> song -> fugue)
    sc = SCALES[job["scale"]]
    if sc != 1:
        s += ["turn K3 %d" % (sc - 1)]
    s += ["expect par9.e3 %d" % sc, "expect par9.e2 0"]
    for t in range(4):
        s += ["machset 1 %d seed %d" % (t + 1, job["seeds"][t]), "machset 1 %d entropy %d" % (t + 1, job["ent"][t]),
              "machset 1 %d speed %d" % (t + 1, job["busy"][t])]
    s += ["machset 1 1 rsv %d" % (job["strict"] + 1), "genset 1 " + rec(job["L"])]
    for t, nm in enumerate(job.get("consort") or []):
        s += ["machsnd 1 %d %s %s" % (t + 1, ENGINE[nm], nm.replace(" ", "_"))]
    s += ["knob 8 level 0", "step 8 1 1 60 100"]                  # (the bar marker: silent, on MIDI out)
    s += ["knob %d level 0" % t for t in job["mute"]]
    s += ["wait 300"] + ["expect machsnd1.%d >0" % t for t in (1, 2, 3, 4)]
    s += ["expect par%d.%s >-1" % (t, p) for t in (1, 2, 3, 4) for p in ("volume", "porta", "vmode")]
    s += list(extra)
    s += ["master 4096", "wav r.wav", "tap PLAY", "bars %d" % job["bars"],
          "expect fgtheme %d" % job["L"], "expect fgstrict %d" % job["strict"], "expect fgvmask 15",
          "expect fgdacapo >-1", "tap PLAY", "wait 2000", "wavstop", ""]
    return "\n".join(s)


def run1(host, d, job, extra=(), env=None):
    d.mkdir(parents=True, exist_ok=True)
    (d / "r.xy").write_text(script(job, extra))
    p = subprocess.run([host, str(d / "r.xy"), str(d)], capture_output=True, text=True,
                       env=dict(os.environ, LOOM_LOAD="0", **(env or {})))
    bad = [ln for ln in p.stdout.splitlines() if ln.startswith("FAIL") or "unknown" in ln]
    got = {m.group(1): int(m.group(2)) for m in re.finditer(r"ok (\S+) == (-?\d+)", p.stdout)}
    return p.returncode == 0 and not bad, bad or p.stdout.splitlines()[-3:], got


def form(fbin, job):
    a = job["seeds"] + [job["L"], SCALES[job["scale"]], job["strict"], 0] + job["ent"] + job["busy"] + [0, job["bars"]]
    out = subprocess.run([fbin] + [str(x) for x in a], capture_output=True, text=True, check=True).stdout
    bars = [dict(zip(("b", "sect", "slot", "sbar", "k", "dc"), map(int, re.findall(r"\d+", ln)[:6])),
                 roles=list(map(int, ln.split("roles ")[1].split()))) for ln in out.splitlines() if ln.startswith("bar ")]
    cyc = {int(a): (int(b), int(c)) for a, b, c in re.findall(r"cycle (\d+) toss (\d) s16 (\d)", out)}
    order = int(re.search(r"order (\d+)", out).group(1))
    return dict(bars=bars, cycles=cyc, order=order)


def tosses(f, L):
    """the tosses in the render: [(render bar, cycle, 'da capo' | 'continue')] at each cycle's last bar; the redrawn
    cycles: [(cycle, first render bar, last)]"""
    t, rd, seen = [], [], set()
    bs = f["bars"]
    for i, b in enumerate(bs):
        if b["sect"] == 1 and b["slot"] == 7 and b["sbar"] == L - 1:
            t.append((b["b"] + 1, b["k"] + 1, "da capo" if b["dc"] else "continue"))
        if b["sect"] == 1 and b["k"] not in seen:
            seen.add(b["k"])
            if f["cycles"].get(b["k"], (0, 0))[1]:
                last = max(x["b"] for x in bs if x["sect"] == 1 and x["k"] == b["k"])
                rd.append((b["k"] + 1, b["b"] + 1, last + 1))
    return t, rd


def entries(f, L):
    """the entries in the render (fugue_form's roles): [(render bar, voice, 'theme' | 'answer')] where each starts (a run
    of the role, L bars an entry)"""
    out = []
    for v in range(4):
        run = 0
        for i, b in enumerate(f["bars"]):
            r = b["roles"][v]
            if r in (1, 2):
                if run == 0 or f["bars"][i - 1]["roles"][v] != r or run >= L:
                    out.append((b["b"] + 1, v, ROLE[r]))
                    run = 0
                run += 1
            else:
                run = 0
    return sorted(out)


def formed(fbin, r):
    """a render's fields from the form (fugue_form for its settings): the entry order, the tosses and redraws, the da
    capos heard in the file (a da capo toss at its last bar returns after the file ends: in tosses, not counted), the
    first 8 bars' roles per voice (roles8: S A T B, a role name a bar) and the entries"""
    f = form(fbin, r)
    t = tosses(f, r["L"])
    r.update(order=f["order"], tosses=t, dacapos=sum(1 for x in t[0] if x[2] == "da capo" and x[0] < r["bars"]),
             roles8=[[ROLE[f["bars"][b]["roles"][v]] for b in range(min(8, len(f["bars"])))] for v in range(4)],
             entries=entries(f, r["L"]))
    return r


def midi(d):
    """each channel's notes from the render's MIDI out: {ch: [(on ms, off ms, note)]}"""
    on, out = {}, {}
    for ln in open(d / "midi_out.txt"):
        m = re.match(r"(\d+) ms: ([89])([0-9A-F]) ([0-9A-F]{2}) ([0-9A-F]{2})", ln)
        if not m:
            continue
        t, kind, ch, n, v = int(m.group(1)), m.group(2), int(m.group(3), 16), int(m.group(4), 16), int(m.group(5), 16)
        if kind == "9" and v:
            if (ch, n) in on:
                out.setdefault(ch, []).append((on[(ch, n)], t, n))
            on[(ch, n)] = t
        elif (ch, n) in on:
            out.setdefault(ch, []).append((on.pop((ch, n)), t, n))
    for (ch, n), t in on.items():
        out.setdefault(ch, []).append((t, t + 1, n))
    for ch in out:
        out[ch].sort()
    return out


SCALE_SEMI = {1: (0, 2, 3, 5, 7, 8, 10), 0: (0, 2, 4, 5, 7, 9, 11), 2: (0, 2, 3, 5, 7, 9, 10)}


def degree(n, sc, key=0):
    """a MIDI note's scale degree (signed, from the tonic at 60 + key); a raised note (not in the scale) its degree below"""
    s = SCALE_SEMI[sc]
    r = n - 60 - key
    o, pc = divmod(r, 12)
    while pc not in s:
        pc -= 1
    return 7 * o + s.index(pc)


def expo8(d, job):
    """the first 8 bars against t_expo_first8 (see the module's text), read from the render: '' agrees, else the misses"""
    nt = midi(d)
    mk = [t for t, _, n in nt.get(7, [])]
    if not mk:
        return "no bar marker on MIDI out"
    t0 = mk[0]
    if len(mk) < 2 or any(abs((b - a) / BAR_MS - round((b - a) / BAR_MS)) * BAR_MS > 30 or b - a < BAR_MS / 2
                          for a, b in zip(mk, mk[1:])):
        return "the marker is not on the bar lines"
    st = BAR_MS / 16

    def rows(v, b0, b1):                                   # (voice v's notes in bars b0..b1 (1-based): (step, len, note))
        r = []
        for on, off, n in nt.get(v, []):
            s = round((on - t0) / st)
            if (b0 - 1) * 16 <= s < b1 * 16:
                r.append((s - (b0 - 1) * 16, max(1, round((off - on) / st)), n))
        return r
    miss = []
    entry = {0: 1, 1: 3, 2: 5, 3: 7}
    for v, b in entry.items():
        if b > 1 and rows(v, 1, b - 1):
            miss.append("%s sounds before bar %d" % (VOICE[v], b))
        if not rows(v, b, b + 1):
            miss.append("%s silent in bars %d-%d" % (VOICE[v], b, b + 1))
    subj, ans = rows(0, 1, 2), rows(1, 3, 4)
    ten, bas = rows(2, 5, 6), rows(3, 7, 8)
    rhy = lambda r: [s for s, _, _ in r]                 # (the onsets: a note's gate is shorter than its value, by a varying few ms)
    if rhy(ans) != rhy(subj):
        miss.append("the alto's bars 3-4 not the subject's rhythm")
    else:
        sc = SCALES[job["scale"]]
        ds, da = [degree(n, sc) for _, _, n in subj], [degree(n, sc) for _, _, n in ans]
        head = 0
        while head < len(ds) and ds[head] % 7 in (0, 4):
            head += 1
        dd = [b - a for a, b in zip(ds, da)]              # (the answer at the alto's octave: up 4 degrees, octaves apart)
        step = [d % 7 for d in dd]
        octs = {(d - s) // 7 for d, s in zip(dd, step)}
        if any(s not in (3, 4) for s in step) or any(s != 4 for s in step[head:]) or len(octs) != 1:
            miss.append("the alto's bars 3-4 not the subject up 4 degrees (the head's 5ths 3), octaves apart: %s / %s" %
                        (ds, da))
    for nm, got, ref in (("tenor's bars 5-6", ten, subj), ("bass's bars 7-8", bas, ans)):
        off = {n2 - n1 for (_, _, n1), (_, _, n2) in zip(ref, got)}
        if rhy(got) != rhy(ref) or len(off) != 1 or off.pop() % 12 or not got or got[0][2] >= ref[0][2]:
            miss.append("the %s not the entry before it octaves below" % nm)
    return "; ".join(miss)


def gaps(d, v):
    """voice v's line from the render's MIDI out: the gaps between a note's end and the next one's start (ms), sorted"""
    n = midi(d).get(v, [])
    return sorted(b[0] - a[1] for a, b in zip(n, n[1:]))


RUN = Path(os.environ.get("TMPDIR", "/tmp")) / "render_fugue_run"   # (the WAVs while measured: off the output's disk)


def one(host, fbin, out, job):
    run = RUN / job["name"]
    ok, why, got = run1(host, run / "mix", job)
    if not ok:
        return dict(job, err="; ".join(why))
    snd = [REF_NAME.get(got.get("machsnd1.%d" % t), str(got.get("machsnd1.%d" % t))) for t in (1, 2, 3, 4)]
    vol = [got.get("par%d.volume" % t) for t in (1, 2, 3, 4)]
    porta = [got.get("par%d.porta" % t) for t in (1, 2, 3, 4)]
    vmode = [got.get("par%d.vmode" % t) for t in (1, 2, 3, 4)]
    clip, lim, secs = master6(run / "mix" / "r.wav", run / "m6.wav")
    lu, pk = ffm(run / "m6.wav")
    res = formed(fbin, dict(job, snd=snd, vol=vol, porta=porta, vmode=vmode, clip=clip, lim=lim, secs=secs, lufs=lu,
                            peak=pk))
    if job["kind"] == "default":
        res["expo8"] = expo8(run / "mix", job)
        lv = {}
        for t in (1, 2, 3, 4):
            ok, why, _ = run1(host, run / ("t%d" % t), job, env={"LOOM_SOLO": "%d,fx1,fx2" % t, "LOOM_MST": "raw"})
            lv[t] = ffm(run / ("t%d" % t) / "r.wav")[0] if ok else float("nan")
        res["solo"] = lv
        res["gaps"] = [gaps(run / "mix", v) for v in range(4)]
    enc = os.environ.get("ENCODE", "mp3")
    if enc == "mp3":
        r = subprocess.run(["ffmpeg", "-nostats", "-loglevel", "error", "-y", "-i", str(run / "m6.wav"), "-codec:a",
                            "libmp3lame", "-b:a", "160k", str(out / (job["name"] + ".mp3"))], capture_output=True, text=True)
        res["file"] = job["name"] + ".mp3" if r.returncode == 0 else None
    if not res.get("file"):
        shutil.copy(run / "m6.wav", out / (job["name"] + ".wav"))
        res["file"] = job["name"] + ".wav"
    res["bytes"] = (out / res["file"]).stat().st_size
    shutil.rmtree(run, ignore_errors=True)
    return res


def checks(res):
    """the checks' rows: (name, verdict, what was measured)"""
    ok = [r for r in res if "err" not in r]
    rows = []
    pk = max(r["peak"] for r in ok)
    cl = sum(r["clip"] for r in ok)
    rows.append(("peak <= -1 dBFS, no clip", pk <= -1.0 and cl == 0,
                 "loudest peak %.2f dBFS (%s); clipped samples %d over %d files" %
                 (pk, max(ok, key=lambda r: r["peak"])["name"], cl, len(ok))))
    d = [r for r in ok if r["kind"] == "default"]
    if d:
        d = d[0]
        lv = d["solo"]
        spread = max(lv.values()) - min(lv.values())
        rows.append(("per-voice loudness within 3 dB (defaults, each voice alone)", spread <= 3.0,
                     "; ".join("%s %s %.1f LUFS (volume %s)" % (VOICE[t - 1], d["snd"][t - 1], lv[t], d["vol"][t - 1])
                               for t in (1, 2, 3, 4)) + "; spread %.1f dB" % spread))
        for t in (1, 2):                                   # (app/dsp/synth.c: a mono or legato track's new note on its
            g, vm, pt = d["gaps"][t - 1], d["vmode"][t - 1], d["porta"][t - 1]   # still-sounding voice (the last note's
            med = g[len(g) // 2] if g else None            # release) glides from its pitch over porta^2/8 ms; poly never)
            glides = vm in (1, 2) and pt > 0
            rows.append(("%s: no glide between its notes" % VOICE[t - 1], not glides,
                         "%s: voice mode %s, glide %s (%s); the line's notes %s ms apart (median; the shortest %s)" % (
                             d["snd"][t - 1], {0: "poly", 1: "mono", 2: "legato"}.get(vm, vm), pt,
                             "every note glides %.0f ms from the last one's pitch, its release still sounding" %
                             (pt * pt / 8.0) if glides else "no glide path", med, g[0] if g else None)))
        rows.append(("first 8 bars' roles (t_expo_first8), read from the render", d["expo8"] == "",
                     d["expo8"] or "S alone 1-2; A's answer 3-4 (the subject's rhythm, up 4 degrees, the head's 5ths "
                                   "3); T's subject 5-6 and B's answer 7-8 octaves below; each voice silent before "
                                   "its entry"))
    return rows


def write(out, res, tree):
    ok = [r for r in res if "err" not in r]
    rows = ["name\tkind\tstrict\tL\tscale\tseeds\tbusy\tentropy\tbars\tsounds\tlufs\tpeak\tclip\ttosses\tbytes"]
    for r in ok:
        rows.append("\t".join(map(str, [r["name"], r["kind"], r["strict"], r["L"], r["scale"],
                                         "/".join(map(str, r["seeds"])), "/".join(map(str, r["busy"])),
                                         "/".join(map(str, r["ent"])), r["bars"], "/".join(r["snd"]),
                                         "%.1f" % r["lufs"], "%.2f" % r["peak"], r["clip"],
                                         "; ".join("bar %d cycle %d %s" % t for t in r["tosses"][0]), r["bytes"]])))
    (out / "levels.tsv").write_text("\n".join(rows) + "\n")
    BUSY = {1: "low", 2: "mid", 3: "high"}
    css = (":root{--bg:#fbfaf7;--fg:#1d1c1a;--mut:#6b675f;--card:#fff;--line:#e4e0d8;--ok:#1f7a3a;--bad:#b3261e;"
           "--acc:#7a4d12}"
           "@media (prefers-color-scheme: dark){:root:not([data-theme=light]){--bg:#151412;--fg:#ece9e2;--mut:#a29d93;"
           "--card:#1f1d1a;--line:#34312c;--ok:#7fd08f;--bad:#f2867c;--acc:#e0b070}}"
           ":root[data-theme=dark]{--bg:#151412;--fg:#ece9e2;--mut:#a29d93;--card:#1f1d1a;--line:#34312c;--ok:#7fd08f;"
           "--bad:#f2867c;--acc:#e0b070}"
           "*{box-sizing:border-box}body{background:var(--bg);color:var(--fg);font:16px/1.45 system-ui,-apple-system,"
           "sans-serif;margin:0 auto;max-width:760px;padding:16px}h1{font-size:1.35em;margin:.2em 0 .4em}"
           "h2{font-size:1.1em;margin:1.6em 0 .5em;color:var(--acc)}p{margin:.5em 0}.mut{color:var(--mut);font-size:.92em}"
           ".card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px;margin:10px 0}"
           ".card h3{font-size:1em;margin:0 0 6px;word-break:break-word}audio{width:100%;margin:6px 0}"
           "dl{display:grid;grid-template-columns:max-content 1fr;gap:2px 10px;margin:6px 0;font-size:.92em}"
           "dt{color:var(--mut)}dd{margin:0}.listen{border-left:3px solid var(--acc);padding-left:8px;margin-top:6px}"
           ".ok{color:var(--ok)}.bad{color:var(--bad)}table{border-collapse:collapse;width:100%;font-size:.9em}"
           "td,th{text-align:left;padding:4px 6px;border-bottom:1px solid var(--line);vertical-align:top}"
           "nav a{margin-right:10px;color:var(--acc)}.listen ul{margin:.3em 0;padding-left:1.2em}"
           "table.roles{width:auto;font:.85em/1.2 ui-monospace,Menlo,Consolas,monospace;margin:2px 0 4px}"
           "table.roles td,table.roles th{padding:2px 4px;text-align:center}table.roles th{color:var(--mut)}")
    page = ["<!doctype html><html lang=en><head><meta charset=utf-8>"
            "<meta name=viewport content='width=device-width,initial-scale=1'><title>Fugue checkpoint renders</title>"
            "<style>%s</style></head><body>" % css,
            "<h1>Fugue machine: checkpoint 1 renders</h1>",
            "<p>The FM-1 simulator playing a fugue scene as a player makes one (HOME page 1, KNOB 1 to fugue on a new "
            "project: the consort's sounds, natural minor), then each file's settings. %d BPM, key C. MASTER full up, "
            "+6 dB (the codec's headroom). Bar numbers count from the scene's start (bar 1).</p>" % BPM,
            "<div class=listen><p><b>The anti-goal, for every file:</b></p><ul>"
            "<li><b>THEME 1 bar (L1):</b> %s.</li><li><b>THEME 2 bars (L2, the default):</b> %s.</li></ul>"
            "<p>Below Strictness about 67 the entries thin out by design (each card shows its roles and entries); at "
            "35 and 0 a band is judged only on &ldquo;not random notes in a scale&rdquo;. Mark each band <b>done</b> "
            "or <b>tune</b>.</p></div>" % (html.escape(anti(1)), html.escape(anti(2))),
            "<nav><a href=#checks>Checks</a><a href=#matrix>Matrix</a><a href=#more>Default, S16, BUSY, bass</a></nav>",
            "<h2 id=checks>Checks</h2><table><tr><th>Check</th><th></th><th>Measured</th></tr>"]
    for nm, good, what in checks(res):
        page.append("<tr><td>%s</td><td class=%s>%s</td><td>%s</td></tr>" % (html.escape(nm), "ok" if good else "bad",
                                                                           "pass" if good else "FAIL", html.escape(what)))
    page.append("</table>")
    band = {                                               # (the matrix's listen line per Strictness band)
        100: "the answer (alto, bar 2 or bars 3-4) heard as the theme, a 4th below",
        70: "the answer (alto, bar 2 or bars 3-4) heard as the theme, a 4th below",
        35: "entries come and go by design: where the card shows an entry it should be heard as the theme; elsewhere, "
            "not random notes in a scale",
        0: "no entries after the subject's own statement: free counterpoint; the test is only 'not random notes in a scale'",
    }
    listen = {
        "default": "the da capo at bar 25 (the soprano alone with the theme again) heard as a return, not a restart; "
                   "the cadence before it (bars 23-24) closing",
        "s16": "cycle 2 (bars 25-40) heard as the same fugue on another plan (other keys, the episodes' material or "
               "direction, maybe an inverted entry), not another piece",
        "busy": "the alto's free lines get denser or sparser, and the tenor answers it (the scorer reacts); the "
                "soprano and bass unchanged",
        "bass": "every bass note's pitch clear on a phone speaker down to C2",
    }
    sect = None
    for r in ok:
        k = "matrix" if r["kind"] == "matrix" else "more"
        if k != sect:
            sect = k
            page.append("<h2 id=%s>%s</h2>" % (k, "The matrix: Strictness x THEME x scale (24 bars)" if k == "matrix"
                                                else "Default (64 bars, the da capo), S16 redraw, BUSY, bass alone"))
        t, rd = r["tosses"]
        tz = "; ".join("bar %d: cycle %d's toss, %s" % x for x in t) or "none in these bars"
        rz = "; ".join("cycle %d (bars %d-%d) redrawn" % x for x in rd) or "none"
        what = band[r["strict"]] if r["kind"] == "matrix" else listen[r["kind"]]
        grid = ("<table class=roles><tr><th></th>%s</tr>%s</table>" % (
            "".join("<th>%d</th>" % (b + 1) for b in range(len(r["roles8"][0]))),
            "".join("<tr><th>%s</th>%s</tr>" % ("SATB"[v], "".join("<td>%s</td>" % ROLE_CODE[x] for x in r["roles8"][v]))
                    for v in range(4))))
        ez = "; ".join("bar %d %s %s" % (b, "SATB"[v], nm) for b, v, nm in r["entries"]) or "none in these bars"
        page.append(
            "<div class=card><h3>%s</h3><audio controls preload=none src='%s'></audio><dl>"
            "<dt>Strictness</dt><dd>%d</dd><dt>THEME (L)</dt><dd>%d bar%s</dd><dt>Scale</dt><dd>%s</dd>"
            "<dt>Seeds</dt><dd>%s</dd><dt>BUSY</dt><dd>%s</dd><dt>Entropy</dt><dd>%s</dd><dt>Sounds</dt><dd>%s</dd>"
            "<dt>Tosses</dt><dd>%s</dd><dt>S16</dt><dd>%s</dd><dt>Entries</dt><dd>%s</dd>"
            "<dt>Length</dt><dd>%d bars, %.0f s</dd><dt>Level</dt><dd>%.1f LUFS, peak %.1f dBFS</dd></dl>"
            "<p class=mut>Bars 1-8, each voice's role:</p>%s"
            "<p class=listen>Listen for: %s.%s</p></div>" % (
                html.escape(r["name"]), html.escape(r["file"]), r["strict"], r["L"], "" if r["L"] == 1 else "s",
                r["scale"] if r["scale"] != "minor" else "natural minor", " / ".join(map(str, r["seeds"])),
                " / ".join(BUSY[b] for b in r["busy"]) + " (S A T B)", " / ".join(map(str, r["ent"])),
                html.escape(" / ".join(r["snd"])), html.escape(tz), html.escape(rz), html.escape(ez), r["bars"],
                r["secs"], r["lufs"], r["peak"], grid, html.escape(what),
                "" if r["kind"] == "matrix" else " And the anti-goal."))
    page.append("<p class=mut>Roles: Th theme (the subject), An answer, CS countersubject, f free, sq sequence, "
                "rt root, cd cadence, hd hold, &middot; rest. An entry is a voice's theme or answer; the bar where it "
                "starts.</p>")
    page.append("<p class=mut>Made by tools/render_fugue.sh (fugue plan Task 10). The roles, entries, tosses and "
                "redraws are tools/fugue_form's table for each file's settings; the checks read the renders. Rendered "
                "from %s; this page from %s.</p></body></html>" % (html.escape(treez(tree["rendered"])),
                                                                    html.escape(treez(tree["indexed"]))))
    (out / "index.html").write_text("\n".join(page) + "\n")
    (out / "results.json").write_text(json.dumps(dict(tree, renders=res), indent=1, default=str))


def treez(t):
    """a tree record as text: the commit (short) and whether it was clean"""
    if not t or not t.get("commit"):
        return "an unrecorded tree"
    st = t.get("status") or ""
    return "commit %s (%s)" % (t["commit"][:7], "clean" if not st else "dirty: " + " ".join(st.split()))


def here():
    """this run's tree, from render_fugue.sh (FUGUE_TREE_COMMIT, FUGUE_TREE_STATUS)"""
    return dict(commit=os.environ.get("FUGUE_TREE_COMMIT") or None, status=os.environ.get("FUGUE_TREE_STATUS", ""))


def index(fbin, out):
    """index.html, levels.tsv and results.json again from out/results.json: the form's fields recomputed, the
    measures and the audio as they are"""
    old = json.loads((out / "results.json").read_text())
    if isinstance(old, list):                              # (Task 10's results.json: no tree recorded)
        rc = os.environ.get("RENDERED")
        old = dict(rendered=dict(commit=rc, status="", note="given at index time (RENDERED)") if rc else
                   dict(commit=None, status=""), renders=old)
    res = old["renders"]
    for r in res:
        if "solo" in r:
            r["solo"] = {int(k): v for k, v in r["solo"].items()}
        if "err" not in r:
            formed(fbin, r)
    write(out, res, dict(rendered=old["rendered"], indexed=here()))
    print("index: %s/index.html (%d renders; rendered from %s, indexed from %s)" % (
        out, len(res), treez(old["rendered"]), treez(here())))
    return 0


def main():
    if sys.argv[1] == "--index":
        return index(sys.argv[2], Path(sys.argv[3]))
    host, fbin, out = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    out.mkdir(parents=True, exist_ok=True)
    kinds = [k for k in os.environ.get("RENDER", "").split(",") if k]
    cons = [c.strip() for c in os.environ.get("CONSORT", "").split(",") if c.strip()]
    js = [dict(j, consort=cons) for j in jobs() if not kinds or j["kind"] in kinds]
    if not kinds:
        for f in list(out.glob("*.mp3")) + list(out.glob("*.wav")):
            f.unlink()
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res = list(ex.map(lambda j: one(host, fbin, out, j), js))
    write(out, res, dict(rendered=here(), indexed=here()))
    shutil.rmtree(RUN, ignore_errors=True)
    for nm, good, what in checks(res):
        print("CHECK %s: %s: %s" % ("pass" if good else "FAIL", nm, what))
    errs = [r for r in res if "err" in r]
    for r in errs:
        print("FAIL", r["name"], r["err"])
    print("renders: %s/index.html (%d files, %d bytes)" % (out, sum(1 for r in res if "err" not in r),
                                                         sum(r.get("bytes", 0) for r in res)))
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
