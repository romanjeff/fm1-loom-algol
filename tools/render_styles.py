#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The song machine's listening renders, per style (song machine plan Task 16, the owner's listening checkpoint 2):
machine scenes made as a player makes them (HOME page 1 song machine, ALGO the style: its kit, bass, chords and lead
sounds and its four players, the suggestion of Task 8; KEY A, the style's usual mode), played by the song-live host
simulator to WAVs, then measured. Run by tools/render_styles.sh (which builds the simulator).
  render_styles.py HOST OUT [STYLE ...]       (STYLE: hiphop newwave goth house trance techno; default all)

Per style:
  fam       each family pinned (the Groove page), entropy 0, 30 and 70, 8 bars, at the style's tempo (a family whose
            band does not hold it: its band's middle)
  half/dbl  the default family (the one the seed picks at the style's tempo), pinned, every track at 1/2x and at 2x
  drums     the default family, entropy 30, the kit alone (tracks 2-4 at level 0)
  scenes    16 bars: scene 1 (auto family) for 8, then a black key's new scene (fresh seeds: a reroll), cued to bar 9: each
            scene's sounds its seed's picks from the style's pools (spec S18, Task 16p)
  sections  32 bars at entropy 100 (auto family): the phrases' section changes (a drop bar, the section crash, a family
            excursion)
RENDER_KINDS=auto,sections (the env): only those kinds, merged into OUT as it is (the other files, their rows in
levels.tsv and index.html kept; the kinds' own replaced). RENDER_KINDS=members (Task 16p, never in the default set): every
member of every sound pool forced on its track (machsnd: at the style's mix, ui.c sty_vol) in a family that plays its
pool, entropy 30, 8 bars, measured as the balance below: OUT/members.tsv, each member's level against BAL and the dB its
mix (tools/styles.py Sounds.mix) is off by; no WAV kept. NOTES=DIR (the env): each render's MIDI out (app/host.c
midi_out.txt: every track's notes on its channel) kept as DIR/NAME.txt, for the note analyses (Task 16b).
Each file is the FM-1's output with MASTER full up, 6 dB up (the codec's headroom: tools/demos/analyze.py --master):
LOOM-8's limiter keeps the peaks near -1.9 dBFS (index.html gives the loudest measured). Every render is played six more times for its levels (app/host.c
LOOM_SOLO, LOOM_MST=raw: each track alone with the FX returns, the master's raw tap; and the kick alone): their
loudness (ffmpeg's ebur128, LUFS-I) against the style's balance (BAL below). Entropy-0 renders: bar 1's K and S hits
(the kit's MIDI out) against tests/host/styles_test.py's REF_KS (the reference's grids, t_skeletons): heard, not only
tabled. Writes OUT/*.wav, OUT/levels.tsv, OUT/index.html. Needs ffmpeg (for the loudness)."""
import array
import html
import os
import re
import shutil
import subprocess
import sys
import wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tests" / "host"))
import styles as S  # noqa: E402
sys.path.insert(0, str(ROOT / "tools" / "presets"))
import gen_presets  # noqa: E402

TAG = ["hiphop", "newwave", "goth", "house", "trance", "techno"]
# the balance each style is mixed to (dB, LUFS-I of the stems): the bass against the kick, the chords and the lead against
# the drums (the whole kit). Common practice for each genre's mixes, not a source: kick and bass together at the bottom
# (bass 2 dB under the kick; goth's melodic bass level with it), the harmony a few dB under the kit (trance's supersaw
# and new wave's synths up front, techno's and hip hop's chords back), the lead between. Tolerance 3 dB (the plan's)
BAL = {"hiphop": (-2, -7, -6), "newwave": (-2, -5, -5), "goth": (0, -6, -5),
       "house": (-2, -6, -8), "trance": (-2, -4, -6), "techno": (-2, -8, -7)}
TOL = 3.0
GM = [36, 38, 42, 46, 39, 45, 50, 63, 70, 67, 75]          # seq.c GM_DRUM: the kit's keys 1..11 on MIDI out
REF_KS = None
_PRESETS = gen_presets.load()
ENGINE = {p["name"]: p["engine"] for p in _PRESETS}        # (a member's engine, for machsnd)
VOLUME = {p["name"]: p["volume"] for p in _PRESETS}


def snd_ref(name):
    """seq/mach.c snd_ref_factory: 1 + FNV-1a 32 of the name (NAME_LEN 12) mod 32767"""
    h = 2166136261
    for c in name.encode()[:12]:
        h = (h ^ c) * 16777619 & 0xFFFFFFFF
    return 1 + h % 0x7FFF


REF_NAME = {snd_ref(p["name"]): p["name"] for p in _PRESETS}   # (machsndS.T's reference -> its preset)


def ref_ks():
    src = (ROOT / "tests/host/styles_test.py").read_text()
    m = re.search(r"^REF_KS = (\{.*?^\})", src, re.S | re.M)
    return eval(m.group(1), {})                            # (a literal: the test's table, kept in one place)


def fam_bpm(st, f):
    return st.bpm_def if f.bpm_lo <= st.bpm_def <= f.bpm_hi else (f.bpm_lo + f.bpm_hi) // 2


def setup(si, st, bpm, seed, ent, pin=0, speed=2, sc=1):
    """(the scene's sounds: its seed's picks from the pools, stylefollow, once its seeds and pin are set)"""
    mode = S.BS.index(st.harmony.modes[0])
    out = ["wait 300", "bpm %d" % bpm, "tap HOME", "turn K1 1", "wait 100",
           "turn ALGO %d" % si if si else "wait 1", "wait 300", "turn K2 9", "wait 100",
           "expect scene1.scale %d" % mode]   # (the style's usual mode: ALGO sets it, SCALE never turned: ui.c sty_scale)
    for t in range(4):
        out += ["machset %d %d seed %d" % (sc, t + 1, seed + t), "machset %d %d entropy %d" % (sc, t + 1, ent),
                "machset %d %d speed %d" % (sc, t + 1, speed)]
    if pin:
        out += ["tap ARP", "turn K3 %d" % pin, "tap HOME"]
    return out + ["stylefollow %d" % sc, "wait 300"]


def script(job, extra):
    si, st = job["si"], S.STYLES[job["si"]]
    s = setup(si, st, job["bpm"], job["seed"], job["ent"], job.get("pin", 0), job.get("speed", 2))
    if job["kind"] == "scenes":                            # (scene 2 from 1: fresh seeds, set here so it replays)
        s += ["tapkey b1", "wait 100"]
        s += ["machset 2 %d seed %d" % (t + 1, job["seed2"] + t) for t in range(4)]
        s += ["stylefollow 2", "tapkey b0", "wait 300", "expect scene 1"]
    s += extra + ["expect machfam1 >0", "master 4096", "wav r.wav", "tap PLAY"]
    s += ["expect machsnd%d.%d >0" % (c, t) for c in ((1, 2) if job["kind"] == "scenes" else (1,)) for t in (2, 3, 4)]
    if job["kind"] == "scenes":
        s += ["bars 7.5", "tapkey b1", "bars 8.5", "expect scene 2"]
    else:
        s += ["bars %d" % job["bars"]]
    return "\n".join(s + ["wavstop", "tap PLAY", "wait 100", "expect gendrops3 0", ""])


def ffm(path):
    r = subprocess.run(["ffmpeg", "-nostats", "-i", str(path), "-af", "ebur128=peak=sample", "-f", "null", "-"],
                       capture_output=True, text=True).stderr
    i = re.findall(r"I:\s+(-?[\d.]+) LUFS", r)
    p = re.findall(r"Peak:\s+(-?[\d.inf]+) dBFS", r)
    return (float(i[-1]) if i else float("nan")), (float(p[-1]) if p and p[-1] != "-inf" else -99.0)


def master6(src, dst):
    """+6 dB (the codec's headroom), and the share of 10 ms windows whose peak is within 0.5 dB of the limiter's
    ceiling (0.8, -1.94 dBFS after the gain): how much of the time it works"""
    w = wave.open(str(src))
    rate, n = w.getframerate(), w.getnframes()
    a = array.array("h", w.readframes(n))
    w.close()
    clip = 0
    for i, v in enumerate(a):
        v *= 2
        if v > 32767 or v < -32768:
            clip += 1
            v = 32767 if v > 0 else -32768
        a[i] = v
    win, hot, tot = rate // 100 * 2, 0, 0
    thr = int(0.8 * 0.944 * 32768)
    for s in range(0, len(a) - win, win):
        tot += 1
        hot += max(max(a[s:s + win]), -min(a[s:s + win])) >= thr
    o = wave.open(str(dst), "wb")
    o.setnchannels(2)
    o.setsampwidth(2)
    o.setframerate(rate)
    o.writeframes(a.tobytes())
    o.close()
    return clip, 100.0 * hot / max(1, tot), n / rate


def skeleton(d, job):
    """bar 1's K and S hits from the kit's MIDI out (channel 1) against the reference: '' agrees, else what differs"""
    st = S.STYLES[job["si"]]
    f = st.families[job["fam"] - 1]
    k_ref, s_ref = REF_KS[st.name][job["fam"] - 1]
    if k_ref[0] == "-":
        return "n/a (no kick on step 1)"
    keys = {}
    for ln in ("K", "S"):
        k = f.keys[ln]
        keys[ln] = {GM[x - 1] for x in (k if isinstance(k, tuple) else (k,))}
    on = []
    for ln in open(d / "midi_out.txt"):
        m = re.match(r"(\d+) ms: 90 ([0-9A-F]{2}) ([0-9A-F]{2})", ln)
        if m and m.group(3) != "00":
            on.append((int(m.group(1)), int(m.group(2), 16)))
    kick = [t for t, n in on if n in keys["K"]]
    if not kick:
        return "no kick heard"
    t0, step = kick[0], 60000.0 / job["bpm"] / 4
    got = {}
    for ln in ("K", "S"):
        got[ln] = {round((t - t0) / step) + 1 for t, n in on if n in keys[ln] and -step / 2 <= t - t0 < 16 * step - step / 2}
    ref = {"K": {i + 1 for i, c in enumerate(k_ref) if c != "-"}, "S": {i + 1 for i, c in enumerate(s_ref) if c != "-"}}
    bad = ["%s heard %s, the reference %s" % (ln, sorted(got[ln]), sorted(ref[ln])) for ln in ("K", "S") if got[ln] != ref[ln]]
    return "; ".join(bad)


def run1(host, d, job, extra, env):
    d.mkdir(parents=True, exist_ok=True)
    (d / "r.xy").write_text(script(job, extra))
    p = subprocess.run([host, str(d / "r.xy"), str(d)], capture_output=True, text=True,
                       env=dict(os.environ, LOOM_LOAD="0", **env))
    bad = [ln for ln in p.stdout.splitlines() if ln.startswith("FAIL") or "unknown" in ln]
    fam = re.search(r"machfam1 == (\d+)", p.stdout)
    snd = {(int(a), int(b)): REF_NAME.get(int(c), c) for a, b, c in re.findall(r"machsnd(\d+)\.(\d+) == (\d+)", p.stdout)}
    return (p.returncode == 0 and not bad), bad or p.stdout.splitlines()[-3:], int(fam.group(1)) if fam else 0, snd


def one(host, out, job):
    run = out / "run" / job["name"]
    ok, why, fam, snd = run1(host, run / "mix", job, job.get("mute", []), {})
    if not ok:
        return dict(job, err="; ".join(why))
    job = dict(job, snd=snd)
    if os.environ.get("NOTES"):
        Path(os.environ["NOTES"]).mkdir(parents=True, exist_ok=True)
        shutil.copy(run / "mix" / "midi_out.txt", Path(os.environ["NOTES"]) / (job["name"] + ".txt"))
    job = dict(job, fam=job.get("pin") or fam)
    clip, lim, secs = master6(run / "mix" / "r.wav", out / (job["name"] + ".wav"))
    lu, pk = ffm(out / (job["name"] + ".wav"))
    res = dict(job, clip=clip, lim=lim, secs=secs, lufs=lu, peak=pk)
    if job["ent"] == 0 and job["kind"] == "fam":
        res["skel"] = skeleton(run / "mix", job)
    st = S.STYLES[job["si"]]
    kk = st.families[job["fam"] - 1].keys["K"]
    kk = kk[0] if isinstance(kk, tuple) else kk
    stems = [("t%d" % t, ["knob %d level 0" % u for u in (2, 3, 4) if u != t and job["kind"] == "drums"], "%d,fx1,fx2" % t)
             for t in (1, 2, 3, 4) if not (job["kind"] == "drums" and t > 1)]
    stems.append(("kick", ["knob 1 d%d.volume 0" % k for k in range(1, 12) if k != kk], "1,fx1,fx2"))
    for tag, extra, solo in stems:
        ok, why, _, _ = run1(host, run / tag, job, extra, {"LOOM_SOLO": solo, "LOOM_MST": "raw"})
        res[tag] = ffm(run / tag / "r.wav")[0] if ok else float("nan")
    shutil.rmtree(run, ignore_errors=True)
    return res


def jobs_of(si):
    st, tag = S.STYLES[si], TAG[si]
    base = 1101 + 17 * si
    out = []
    for fi, f in enumerate(st.families):
        for e in (0, 30, 70):
            seed = base + 1101 * fi
            out.append(dict(si=si, kind="fam", pin=fi + 1, bpm=fam_bpm(st, f), ent=e, seed=seed, bars=8,
                            name="%s_fam%d_%s_e%d_s%d" % (tag, fi + 1, f.name.replace(" ", "").replace("-", ""), e, seed)))
    out.append(dict(si=si, kind="auto", bpm=st.bpm_def, ent=30, seed=base, bars=8,
                    name="%s_auto_e30_s%d" % (tag, base)))
    out.append(dict(si=si, kind="drums", bpm=st.bpm_def, ent=30, seed=base, bars=8, mute=["knob 2 level 0", "knob 3 level 0",
                    "knob 4 level 0"], name="%s_drums_e30_s%d" % (tag, base)))
    out.append(dict(si=si, kind="scenes", bpm=st.bpm_def, ent=30, seed=base, seed2=base + 5000, bars=16,
                    name="%s_scenes_e30_s%d_s%d" % (tag, base, base + 5000)))
    out.append(dict(si=si, kind="sections", bpm=st.bpm_def, ent=100, seed=base, bars=32,
                    name="%s_sections_e100_s%d" % (tag, base)))
    return out


def half_double(si, fam):
    st, tag = S.STYLES[si], TAG[si]
    base = 1101 + 17 * si
    return [dict(si=si, kind=k, pin=fam, speed=sp, bpm=st.bpm_def, ent=30, seed=base, bars=8,
                 name="%s_%s_fam%d_e30_s%d" % (tag, k, fam, base)) for k, sp in (("half", 1), ("double", 3))]


def member_jobs(si):
    """(RENDER_KINDS=members) each pool member of style si on its track, in a family that plays the pool: a family's own
    pool in that family, the style's in the first family without its own for that part (its band's tempo)"""
    st, tag = S.STYLES[si], TAG[si]
    out, seen = [], set()
    for part, t in (("bass", 2), ("chords", 3), ("lead", 4)):
        for fi, f in enumerate(st.families):
            if f.pin_only or (part == "lead" and (f.lead_role or st.lead.role) == "none"):
                continue
            pool = getattr(f, part) or getattr(st.sounds, part)
            if (part, tuple(pool)) in seen:
                continue
            seen.add((part, tuple(pool)))
            for m in pool:
                nm = "%s_member_%s_%s_%s" % (tag, f.name.replace(" ", ""), part, m.replace(" ", ""))
                out.append(dict(si=si, kind="member", pin=fi + 1, bpm=fam_bpm(st, f), ent=30, seed=1101 + 17 * si, bars=8,
                                part=part, trk=t, member=m, name=nm,
                                force=["machsnd 1 %d %s %s" % (t, ENGINE[m], m.replace(" ", "_")), "wait 300"]))
    return out


def member(host, out, job):
    """a member's level: the drums, the kick and its track, each alone (LOOM_SOLO), against BAL; the mix's dB off"""
    run = out / "run" / job["name"]
    st = S.STYLES[job["si"]]
    kk = st.families[job["pin"] - 1].keys["K"]
    kk = kk[0] if isinstance(kk, tuple) else kk
    lv = {}
    for tag, extra, solo in (("t1", [], "1,fx1,fx2"), ("kick", ["knob 1 d%d.volume 0" % k for k in range(1, 12) if k != kk],
                                                       "1,fx1,fx2"), ("t", [], "%d,fx1,fx2" % job["trk"])):
        ok, why, _, snd = run1(host, run / tag, job, job["force"] + extra, {"LOOM_SOLO": solo, "LOOM_MST": "raw"})
        if not ok or snd.get((1, job["trk"])) != job["member"]:
            return dict(job, err="; ".join(why) if not ok else "the track holds %s" % snd.get((1, job["trk"])))
        lv[tag] = ffm(run / tag / "r.wav")[0]
    shutil.rmtree(run, ignore_errors=True)
    want = BAL[TAG[job["si"]]][job["trk"] - 2]
    got = lv["t"] - (lv["kick"] if job["trk"] == 2 else lv["t1"])
    return dict(job, lv=lv, got=got, want=want, off=got - want)


def members_main(host, out, only):
    jobs = [j for si, t in enumerate(TAG) if t in only for j in member_jobs(si)]
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res = list(ex.map(lambda j: member(host, out, j), jobs))
    rows = ["style\tpart\tfamily\tmember\tmix dB\tvolume\tlevel\twant\toff"]
    for r in res:
        st = S.STYLES[r["si"]]
        if "err" in r:
            print("FAIL", r["name"], r["err"])
            continue
        rows.append("\t".join(map(str, [st.name, r["part"], st.families[r["pin"] - 1].name, r["member"],
                                         st.sounds.mix.get(r["member"], 0), VOLUME[r["member"]], "%+.1f" % r["got"],
                                         "%+d" % r["want"], "%+.1f" % r["off"]])))
    (out / "members.tsv").write_text("\n".join(rows) + "\n")
    shutil.rmtree(out / "run", ignore_errors=True)
    print("members: %s/members.tsv (%d)" % (out, len(rows) - 1))
    return 1 if any("err" in r for r in res) else 0


def judge(r):
    """the style's balance: bass - kick, chords - drums, lead - drums against BAL (TOL); the misses"""
    b = BAL[TAG[r["si"]]]
    live = lambda k: r.get(k, -99.0) > -60             # (a part not heard: Berlin's lead, the build's kick)
    got = tuple(r[x] - r[y] if live(x) and live(y) else float("nan") for x, y in (("t2", "kick"), ("t3", "t1"), ("t4", "t1")))
    miss = []
    for nm, g, want in zip(("bass-kick", "chords-drums", "lead-drums"), got, b):
        if g == g and abs(g - want) > TOL:
            miss.append("%s %+.1f (want %+d)" % (nm, g, want))
    return got, miss


def main():
    global REF_KS
    host, out = sys.argv[1], Path(sys.argv[2])
    only = sys.argv[3:] or TAG
    REF_KS = ref_ks()
    kinds = [k for k in os.environ.get("RENDER_KINDS", "").split(",") if k]
    out.mkdir(parents=True, exist_ok=True)
    if kinds == ["members"]:
        return members_main(host, out, only)
    for f in out.glob("*.wav"):
        if not kinds:
            f.unlink()
    jobs = [j for si, t in enumerate(TAG) if t in only for j in jobs_of(si) if not kinds or j["kind"] in kinds]
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res = list(ex.map(lambda j: one(host, out, j), jobs))
    more = [j for r in res if r["kind"] == "auto" and "err" not in r for j in half_double(r["si"], r["fam"])
            if not kinds or j["kind"] in kinds]
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        res += list(ex.map(lambda j: one(host, out, j), more))
    order = {"fam": 0, "auto": 1, "half": 2, "double": 3, "drums": 4, "scenes": 5, "sections": 6}
    res.sort(key=lambda r: (r["si"], order[r["kind"]], r.get("pin", 0), r["ent"]))
    write(out, res, merge=bool(kinds))
    shutil.rmtree(out / "run", ignore_errors=True)
    errs = [r for r in res if "err" in r]
    for r in errs:
        print("FAIL", r["name"], r["err"])
    return 1 if errs else 0


def sounds(r, sc=1):
    """the kit and the sounds scene sc played (its seed's picks, as the simulator said them: machsndS.T)"""
    st = S.STYLES[r["si"]]
    f = st.families[r["fam"] - 1]
    role = f.lead_role or st.lead.role
    g = lambda t: r.get("snd", {}).get((sc, t), "?")
    return st.sounds.kit, g(2), g(3), "-" if role == "none" else g(4)


def write(out, res, merge=False):
    rows = ["name\tstyle\tkind\tfamily\tbpm\tspeed\tentropy\tseed\tlufs\tpeak\tlimiter%\tclip\tdrums\tkick\tbass\tchords\t"
            "lead\tbass-kick\tchords-drums\tlead-drums\tbalance\tskeleton"]
    page = ["<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>",
            "<title>Song machine renders</title><style>body{font:14px system-ui;margin:16px;max-width:1100px}"
            "table{border-collapse:collapse;width:100%}td,th{padding:3px 6px;border-bottom:1px solid #ddd;text-align:left;"
            "vertical-align:middle}audio{height:28px;width:220px}.m{color:#b00}.ok{color:#070}h2{margin-top:28px}"
            "@media (prefers-color-scheme: dark){body{background:#111;color:#ddd}td,th{border-color:#333}.m{color:#f77}"
            ".ok{color:#7c7}}</style>",
            "<h1>Song machine: listening renders (Task 16)</h1>",
            "<p>The FM-1 simulator playing machine scenes as a player makes them (HOME page 1 song machine, ALGO the style: "
            "its kit, sounds and players; KEY A, the style's mode). MASTER full up, +6 dB (the codec's headroom): the "
            "loudest peak %.1f dBFS (LOOM-8's limiter; Task 16's rule: at most -1, no clipping). Levels: LUFS-I. Drums, "
            "kick, bass, chords, lead: each part alone, raw (no master), in LUFS; the balance columns are bass against the kick, chords and lead against the whole kit, "
            "against the style's target (under each style's name), 3 dB either way. LISTEN.md says what to listen for.</p>"
            % max([r["peak"] for r in res if "err" not in r and r.get("peak") == r.get("peak")] or [float("nan")])]
    # the page's hand-written notes ("What changed since the last listen", whose Bar 1 bullet credits the power-on load
    # to 16p fix 2): this file never writes them, so a full render keeps them as a merge does (Task 18e)
    if not merge and (out / "index.html").exists():
        page += [ln for ln in (out / "index.html").read_text().splitlines() if ln.startswith("<h2>What changed")]
    cur = None
    for r in res:
        if "err" in r:
            continue
        st = S.STYLES[r["si"]]
        fam = st.families[r["fam"] - 1].name
        kit, bs, ch, ld = sounds(r)
        got, miss = judge(r) if r["kind"] != "drums" else ((float("nan"),) * 3, [])
        bal = "ok" if not miss else "; ".join(miss)
        spd = {1: "1/2x", 2: "1x", 3: "2x"}[r.get("speed", 2)]
        f = lambda k: "%.1f" % r[k] if k in r and r[k] == r[k] else "-"
        g = lambda v: "%+.1f" % v if v == v else "-"
        rows.append("\t".join(map(str, [r["name"], st.name, r["kind"], fam, r["bpm"], spd, r["ent"], r["seed"], f("lufs"),
                                         f("peak"), "%.0f" % r["lim"], r["clip"], f("t1"), f("kick"), f("t2"), f("t3"),
                                         f("t4"), g(got[0]), g(got[1]), g(got[2]), bal, r.get("skel", "")])))
        if r["si"] != cur:
            cur = r["si"]
            b = BAL[TAG[cur]]
            page.append("<h2>%s</h2><p>Kit %s. Default %d BPM, %s. Balance target: bass %+d dB from the kick, chords %+d "
                        "and lead %+d from the drums.</p><table><tr><th>File</th><th>Kind</th><th>Family</th><th>BPM</th>"
                        "<th>Speed</th><th>Entropy</th><th>Seed</th><th>Sounds (bass / chords / lead)</th><th>LUFS</th>"
                        "<th>Peak</th><th>Drums / kick / bass / chords / lead</th><th>Balance</th><th>Bar 1 K/S</th><th></th>"
                        "</tr>" % (html.escape(st.name), html.escape(kit), st.bpm_def, st.harmony.modes[0], *b))
        skel = r.get("skel")
        sk = "" if skel is None else ("<span class=ok>as the reference</span>" if not skel else
                                      "<span class=m>%s</span>" % html.escape(skel))
        bl = ("<span class=ok>%s / %s / %s</span>" % (g(got[0]), g(got[1]), g(got[2])) if not miss else
              "<span class=m>%s</span>" % html.escape(bal)) if r["kind"] != "drums" else ""
        seed = "%d / %d" % (r["seed"], r["seed2"]) if "seed2" in r else str(r["seed"])
        page.append("<tr><td>%s</td><td>%s</td><td>%s%s</td><td>%d</td><td>%s</td><td>%d</td><td>%s</td><td>%s</td>"
                    "<td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td><audio controls preload=none src='%s.wav'>"
                    "</audio></td></tr>" % (
                        html.escape(r["name"]), r["kind"], html.escape(fam), "" if r.get("pin") else " (auto)", r["bpm"],
                        spd, r["ent"], seed, html.escape("%s / %s / %s" % (bs, ch, ld) if r["kind"] != "scenes" else
                                                         "%s / %s / %s, then %s / %s / %s" % ((bs, ch, ld) + sounds(r, 2)[1:])),
                        f("lufs"), f("peak"),
                        " / ".join(f(k) for k in ("t1", "kick", "t2", "t3", "t4")), bl, sk, html.escape(r["name"])))
        if r is res[-1] or res[res.index(r) + 1]["si"] != cur:
            page.append("</table>")
    if merge:                                              # (only these files' rows: the others' kept as they are)
        new = {ln.split("\t")[0]: ln for ln in rows[1:]}
        newp = {ln.split("</td>")[0]: ln for ln in page if ln.startswith("<tr><td>")}
        rows = [new.get(ln.split("\t")[0], ln) for ln in (out / "levels.tsv").read_text().splitlines()]
        page = [newp.get(ln.split("</td>")[0], ln) if ln.startswith("<tr><td>") else ln
                for ln in (out / "index.html").read_text().splitlines()]
    (out / "levels.tsv").write_text("\n".join(rows) + "\n")
    (out / "index.html").write_text("\n".join(page) + "\n")
    print("renders: %s/index.html (%d files)" % (out, sum(1 for r in res if "err" not in r)))


if __name__ == "__main__":
    sys.exit(main())
