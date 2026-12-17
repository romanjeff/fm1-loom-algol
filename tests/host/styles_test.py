#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The song machine's style tables (song machine plan Task 8; the style reference
docs/superpowers/specs/2026-11-07-song-machine-styles.md): tools/styles.py (the source), tools/gen_styles.py (the packed
tables, {gen}/styles.h) and app/seq/song.c's accessors over them (tests/host/styles_dump.c).
  python3 -I tests/host/styles_test.py
The skeletons below are typed again from the reference, apart from tools/styles.py: a slip in either shows."""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
FAILS = []
CC = os.environ.get("CC", "cc")
TMP = Path(tempfile.mkdtemp(prefix="styles_"))
# the builds that carry (or will carry: Tasks 18, 19) the song machine: their modules and packs (builds/*.toml + song)
BUILDS = {"deephauser+song": dict(LOOM_MODS="jacquard,voile,song,fugue", LOOM_PACKS="fiber"),
          "beatnick+song": dict(LOOM_MODS="jacquard,voile,song,fugue", LOOM_PACKS="photo"),
          "algol+song": dict(LOOM_MODS="jacquard,voile,song,fugue", LOOM_PACKS=""),
          "deephauser before R1": dict(LOOM_MODS="song,fugue", LOOM_PACKS="fiber"),   # (its RC1, U14, U15: no Jacquard,
          "beatnick before R1": dict(LOOM_MODS="song,fugue", LOOM_PACKS="photo"),     # no Voile: up R1 added both)
          "loom-roman": dict(LOOM_PACKS=""),     # (no pack since ps P1, ruling C1)
          "every pack": dict()}                   # (the default simulator: every pack and module)


def check(name, ok, why=""):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else ": " + why))
    if not ok:
        FAILS.append(name)


def env_of(build, **extra):
    e = {k: v for k, v in os.environ.items() if k not in ("LOOM_MODS", "LOOM_PACKS", "LOOM_FIBER_LIVE", "LOOM_PHOTO_LIVE")}
    e.update(BUILDS[build])
    e.update(extra)
    return e


def gen_json(build, *args):
    out = subprocess.run([sys.executable, "-I", str(ROOT / "tools/gen_styles.py"), "--json", *args], env=env_of(build),
                         capture_output=True, text=True, cwd=ROOT)
    if out.returncode:
        raise RuntimeError(f"gen_styles.py --json ({build}): {out.stderr}")
    return json.loads(out.stdout)


def dump_tool(build, *args):
    """styles_dump built against this build's styles.h (and its mods.h): its path"""
    d = TMP / (build + "".join(args).replace("-", "_"))
    d.mkdir(exist_ok=True)
    e = env_of(build)
    for tool, out in (("gen_mods.py", "mods.h"), ("gen_styles.py", "styles.h")):
        subprocess.run([sys.executable, "-I", str(ROOT / "tools" / tool), str(d / out), *(args if tool == "gen_styles.py"
                                                                                           else ())],
                       env=e, check=True, cwd=ROOT)
    exe = d / "styles_dump"
    subprocess.run([CC, "-O2", "-std=c99", "-Wall", "-Wextra", "-Werror", "-I" + str(d), "-Iapp/seq", "-Iapp",
                    "-o", str(exe), "tests/host/styles_dump.c", "app/seq/song.c"], check=True, cwd=ROOT)
    return exe


def run(exe, *args):
    return subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, check=True).stdout


def steps(grid, hit="xorg"):
    return {i + 1 for i, c in enumerate(grid) if c in hit}


try:
    import styles  # noqa: E402  (tools/styles.py)
except ImportError as e:                                  # (RED: every test fails on it)
    styles = None
    print("  (no tools/styles.py: " + str(e) + ")")

STYLE_NAME = re.search(r'STYLE_NAME\[NSTYLE\] = \{([^}]*)\}', (ROOT / "app/machpages.c").read_text()).group(1)
STYLE_NAME = re.findall(r'"([^"]*)"', STYLE_NAME)

# each family's bar A, K and S, as the reference writes them (sections 1.2, 2.2, 3.2, 4.2, 5.2, 6.2; trance's TR-D is
# its build's first stage, quarter-note snares)
REF_KS = {
    "hip hop": [("x------x--x-----", "----o-------o---"), ("x------x-xx-----", "----o--g-g--o--g"),
                ("x-----x---x-----", "--------o-------"), ("x--x------x--x--", "----------o-----")],
    "new wave": [("x---x---x---x---", "----o-------o---"), ("x-----x-x-------", "----o-------o---"),
                 ("x-------x-x-----", "----x-------x---"), ("oxgxoxgxoxgxoxgx", "----o-------o---")],
    "goth": [("x-------x-------", "----x-------x---"), ("x-----x-x-----x-", "----o-------o---"),
             ("x-------x-------", "------------x---"), ("x---x---x---x---", "----x-------x---")],
    "house": [("x---x---x---x---", "----x-------x---"), ("x---x---x---x--g", "----x-------x---"),
              ("x---x---x---x---", "----x-------x---"), ("x---x---x---x---", "----x-------x---")],
    "trance": [("x---x---x---x---", "----x-------x---"), ("x---x---x---x---", "----x-------x---"),
               ("x---x---x---x---", "----x-------x---"), ("----------------", "x---x---x---x---")],
    "techno": [("x---x---x---x---", "----x-------x---"), ("x---x---x---x---", "----g-------g---"),
               ("x---x---x---x---", "----g-------g---"), ("x---x---x---x---", "---x------x--x--")],
}
OFFBEATS = {3, 7, 11, 15}
FOUR = {1, 5, 9, 13}


def t_six_styles():
    names = [s.name for s in styles.STYLES]
    check("t_six_styles", names == STYLE_NAME == ["hip hop", "new wave", "goth", "house", "trance", "techno"],
          f"{names} / machpages.c {STYLE_NAME}")


def t_skeletons():
    bad = []
    for s in styles.STYLES:
        if len(s.families) != 4:
            bad.append(f"{s.name}: {len(s.families)} families")
            continue
        for f, (k, sn) in zip(s.families, REF_KS[s.name]):
            a = f.bars[0]
            if a["K"] != k or a["S"] != sn:
                bad.append(f"{s.name} {f.name}: K {a['K']} S {a['S']} (the reference: {k} {sn})")
    # the signatures (section 7) that must be heard in bar 1
    fam = {s.name: s.families for s in styles.STYLES}
    hh = fam["hip hop"]
    for f in hh[:2]:
        if not FOUR - {1, 9} <= steps(f.bars[0]["S"], "xo"):
            bad.append(f"hip hop {f.name}: the backbeat on 5 and 13")
    if steps(hh[2].bars[0]["S"]) != {9} or "r" not in hh[2].bars[0]["H"]:
        bad.append("hip hop trap: the snare on 9, rolled hats")
    for f in fam["new wave"][:2]:
        if not {1, 3, 5, 7, 9, 11, 13, 15} <= steps(f.bars[0]["H"]):
            bad.append(f"new wave {f.name}: straight 8th hats")
    if steps(fam["goth"][2].bars[0]["P1"]) == set():
        bad.append("goth tribal: the tom groove")
    for f in fam["house"]:
        if not FOUR <= steps(f.bars[0]["K"]) or (f is not fam["house"][2] and steps(f.bars[0]["O"]) != OFFBEATS):
            bad.append(f"house {f.name}: four on the floor and the offbeat open hat")
    for f in fam["trance"]:
        if f.pin_only:
            continue
        if steps(f.bars[0]["K"]) != FOUR or steps(f.bars[0]["O"]) != OFFBEATS:
            bad.append(f"trance {f.name}: four on the floor, the offbeat open hat")
    for f in fam["techno"]:
        if steps(f.bars[0]["K"]) != FOUR:
            bad.append(f"techno {f.name}: the four-on-the-floor kick")
    if not all(f.pin_only for f in fam["trance"][3:]) or any(f.pin_only for s in styles.STYLES for f in s.families
                                                             if f is not fam["trance"][3]):
        bad.append("only trance's breakdown and build is pin-only")
    check("t_skeletons", not bad, "; ".join(bad))


def t_cells_roundtrip():
    exe = dump_tool("loom-roman")
    got, bad = {}, []
    for line in run(exe, "cells").splitlines():
        w = line.split()
        if w[0] == "oob":
            if w[1:] != ["0"] * 4:
                bad.append("out of range: " + line)
            continue
        got[tuple(map(int, w[:4]))] = (w[4], w[5])
    lanes = ["K", "S", "H", "O", "P1", "P2"]
    for si, s in enumerate(styles.STYLES):
        for fi, f in enumerate(s.families):
            for bi, b in enumerate(f.bars):
                for li, ln in enumerate(lanes):
                    g = b[ln]
                    want_c = "".join("x" if c == "r" else c for c in g)
                    roll = b.get("roll")
                    want_r = "".join(str(styles.roll_count(f, b, ln)) if styles.rolls(f, b, ln, i) else "-"
                                     for i in range(16))
                    have = got.get((si, fi, bi, li))
                    if have != (want_c, want_r):
                        bad.append(f"{s.name} {f.name} bar {bi} {ln}: {have} != {(want_c, want_r)} ({roll})")
    check("t_cells_roundtrip", not bad and len(got) == 6 * 4 * 3 * 6, "; ".join(bad[:4]) + f" ({len(got)} lanes)")


def t_no_jacquard():
    allp = json.loads(subprocess.run([sys.executable, "-I", "tools/gen_presets.py", "--json"], env=env_of("loom-roman"),
                                     capture_output=True, text=True, check=True, cwd=ROOT).stdout)
    jac = {p["name"] for p in allp if p["engine"] == "jacquard"}
    named = styles.sound_names()
    bad = sorted(n for n in named if n in jac)
    check("t_no_jacquard", not bad and len(named) > 20, f"{bad} ({len(named)} names)")


PARTS = ("bass", "chords", "lead")
# (Task 16p, spec S18) the pools of one member, and why: the trance bass's pump lives in its preset (pumped sub, Task 11:
# LT_PUMP on the kit's kick), the reference's "mandatory" pump: no other preset has it
SINGLE = {("trance", None, "bass")}


def pools_of(st):
    """style st's pools in tools/styles.py: (family name or None, part, names)"""
    out = [(None, k, getattr(st.sounds, k)) for k in PARTS]
    return out + [(f.name, k, getattr(f, k)) for f in st.families for k in PARTS if getattr(f, k)]


def t_pools_shape():
    """every pool 2-4 presets (SINGLE apart), each once, on an engine every song build has (no Jacquard, no Voile: spec
    S11, S18), the chords on a polyphonic engine (not acid); every member in the style's mix (its per-style volume)"""
    allp = json.loads(subprocess.run([sys.executable, "-I", "tools/gen_presets.py", "--json"], env=env_of("loom-roman"),
                                     capture_output=True, text=True, check=True, cwd=ROOT).stdout)
    eng = {p["name"]: p["engine"] for p in allp}
    bad = []
    for st in styles.STYLES:
        for fam, k, names in pools_of(st):
            where = f"{st.name} {fam or ''} {k}"
            lo = 1 if (st.name, fam, k) in SINGLE else 2
            if not lo <= len(names) <= 4 or len(set(names)) != len(names):
                bad.append(f"{where}: {names}")
            for n in names:
                if eng.get(n) not in ("knit", "rayon", "bellows", "cane", "acid"):
                    bad.append(f"{where}: {n} ({eng.get(n)})")
                if k == "chords" and eng.get(n) == "acid":
                    bad.append(f"{where}: {n} is monophonic")
                if n not in st.sounds.mix:
                    bad.append(f"{where}: {n} has no mix")
    check("t_pools_shape", not bad, "; ".join(bad[:6]))


def t_pools_exist():
    """every member of every pool in every song build (the generator's tables: as styles.py names them), on an engine
    present there; the kits too"""
    bad = []
    for b in BUILDS:
        j = gen_json(b)
        for st, src in zip(j["styles"], styles.STYLES):
            for k in ("kit", "kit_nores"):
                if st[k] is None:
                    bad.append(f"{b} {st['name']} {k}: nothing resolves")
            if st["kit_nores_res"]:
                bad.append(f"{b} {st['name']}: the kit without the resource region has its models")
            fams = [f for f in src.families if f.name in [x["name"] for x in st["families"]]]
            for fv, f in zip(st["families"], fams):
                for k in PARTS:
                    want = getattr(f, k) or getattr(src.sounds, k)
                    if fv[k] != want:
                        bad.append(f"{b} {st['name']} {f.name} {k}: {fv[k]} (styles.py {want})")
                    for e in fv[k + "_engines"]:
                        if e in j["absent_engines"]:
                            bad.append(f"{b} {st['name']} {f.name} {k}: engine {e} absent")
    check("t_pools_exist", not bad, "; ".join(bad[:6]))


def t_pools_same_with_the_synths():
    """(up R1) Jacquard and Voile added to Deep Hauser and BeatNick change no song sound: every style's kits, every pool's
    names, engines and volumes and the fugue's consort are those of the builds without the two (a member's PRESETS index
    alone moves), so the song machine picks neither by itself and a seed gives the sounds it gave"""
    def view(b):
        j = gen_json(b)
        for s in j["styles"]:
            for p in s["pools"]:
                for m in p:
                    del m["index"]
        return dict(styles=j["styles"], consort=[(c["name"], c["engine"]) for c in j["consort"]])
    bad = [b for b in ("deephauser", "beatnick") if view(b + "+song") != view(b + " before R1")]
    check("t_pools_same_with_the_synths", not bad, ", ".join(bad))


def t_pools_refused():
    """the generator stops a build whose pool names a preset some song build lacks (a Jacquard or Voile one, even where
    built) or none at all, and a member without a mix"""
    import copy
    import gen_styles
    bad = []
    b = gs_build()
    for names in (["finger bass", "vowel pad"], ["finger bass", "vocal lead"], ["finger bass", "no such"]):
        st = copy.deepcopy(styles.HIPHOP)
        st.sounds.bass = names
        st.sounds.mix[names[1]] = 0
        try:
            gen_styles.packed(st, b)
            bad.append(f"{names}: packed")
        except SystemExit:
            pass
    st = copy.deepcopy(styles.HIPHOP)
    del st.sounds.mix["round sub"]
    try:
        gen_styles.packed(st, b)
        bad.append("round sub without a mix: packed")
    except SystemExit:
        pass
    check("t_pools_refused", not bad, "; ".join(bad))


def t_pool_pick():
    """the firmware's pick (song.c style_pool_pick, track 1's seed): the pools as the generator packed them; the same seed
    the same member; every member of every pool reached, each 1/n of 600 seeds +- 40 %; for every style, seed pairs
    (2k, 2k+1) give another member on at least one part at least 75 % of the time, and the renders' scene pairs (tools/
    render_styles.py: 1101 + 17 x style, + 5000) do; a pool of one always its member; out of range: none"""
    exe = dump_tool("deephauser+song")
    j = gen_json("deephauser+song")
    name = {m["index"]: m["name"] for st in j["styles"] for p in st["pools"] for m in p}   # (this build's PRESETS order)
    bad = []
    N = 600
    for si, st in enumerate(j["styles"]):
        out = run(exe, "pool", si, N)
        if out != run(exe, "pool", si, N):
            bad.append(f"{st['name']}: two runs differ")
        pools, pick, auto = {}, {}, {}
        for line in out.splitlines():
            w = line.split()
            if w[0] == "pool":
                pools[int(w[1]), int(w[2])] = [name[int(x)] for x in w[3:]]
            elif w[0] == "pick":
                pick[int(w[1]), int(w[2]), int(w[3])] = int(w[4])
            elif w[0] == "auto":
                auto[int(w[1])] = int(w[2])
            elif w[0] == "oob" and w[1:] != ["1", "0"]:
                bad.append(f"{st['name']}: out of range {w[1:]}")
        for fi, fv in enumerate(st["families"]):
            for p, k in enumerate(PARTS):
                if pools[fi, p] != fv[k]:
                    bad.append(f"{st['name']} {fv['name']} {k}: {pools[fi, p]} != {fv[k]}")
                n = len(pools[fi, p])
                cnt = [sum(pick[sd, fi, p] == m for sd in range(N)) for m in range(n)]
                if any(not 0.6 * N / n <= c <= 1.4 * N / n for c in cnt) or sum(cnt) != N:
                    bad.append(f"{st['name']} {fv['name']} {k}: {cnt}")
        sounds = lambda pk, fa, sd: [pools[fa[sd], p][pk[sd, fa[sd], p]] for p in range(3)]   # (the seed's own family's)
        diff = sum(sounds(pick, auto, 2 * k) != sounds(pick, auto, 2 * k + 1) for k in range(N // 2)) / (N // 2)
        base = 1101 + 17 * si
        if diff < 0.75:
            bad.append(f"{st['name']}: seed pairs differ {diff:.0%}")
        r = run(exe, "pool", si, base + 5001)
        rp = {tuple(map(int, ln.split()[1:4])): int(ln.split()[4]) for ln in r.splitlines() if ln.startswith("pick ")}
        fa = {int(ln.split()[1]): int(ln.split()[2]) for ln in r.splitlines() if ln.startswith("auto ")}
        if sounds(rp, fa, base) == sounds(rp, fa, base + 5000):
            bad.append(f"{st['name']}: the renders' scenes ({base}, {base + 5000}) pick the same")
        print(f"       {st['name']}: seed pairs differ {diff:.0%}; the renders' scenes {sounds(rp, fa, base)} / "
              f"{sounds(rp, fa, base + 5000)}")
    check("t_pool_pick", not bad, "; ".join(bad[:6]))


def t_bpm_bands():
    exe = dump_tool("deephauser+song")
    names = [f.name for f in styles.STYLES[0].families]
    bad = []

    def picks(bpm):
        out = {}
        for line in run(exe, "fam", 0, bpm, 2000).splitlines():
            w = line.split()
            if w[0] != "pin":
                out[names[int(w[0])] if int(w[0]) >= 0 else "?"] = int(w[1])
        return out
    p90, p140, p70 = picks(90), picks(140), picks(70)
    if set(p90) != {"boom bap", "break"}:
        bad.append(f"90: {p90}")
    if set(p140) != {"trap", "drill"}:
        bad.append(f"140: {p140}")
    if set(p70) != {"boom bap", "break"}:                 # (140 at 1/2x: boom bap at half time)
        bad.append(f"140 at 1/2x: {p70}")
    if set(picks(110)) - {"boom bap", "break"} or len(picks(200)) != 1:   # (nearest band: 110 boom bap; 200 trap's
        bad.append(f"none in band: 110 {picks(110)}, 200 {picks(200)}")    # band alone, the nearest)
    pins = [line.split() for line in run(exe, "fam", 0, 90, 1).splitlines() if line.startswith("pin")]
    if [int(w[2]) for w in pins] != [0, 1, 2, 3]:
        bad.append(f"pins {pins}")
    tr = [line.split() for line in run(exe, "fam", 4, 138, 2000).splitlines() if not line.startswith("pin")]
    if any(int(w[0]) == 3 for w in tr):
        bad.append("trance's build picked by a seed")
    check("t_bpm_bands", not bad, "; ".join(bad))


def t_acid_hidden():
    bad = []
    with_acid, without = gen_json("deephauser+song"), gen_json("deephauser+song", "--no-acid")
    for a, n in zip(with_acid["styles"], without["styles"]):
        acid = [f["name"] for f in a["families"] if f["acid"]]
        if [f["name"] for f in n["families"]] != [f["name"] for f in a["families"] if not f["acid"]]:
            bad.append(f"{a['name']}: {[f['name'] for f in n['families']]}")
        if any(t["acid"] for t in n["templates"]):
            bad.append(f"{a['name']}: an acid bass template")
        for f in n["families"]:
            if any(e == "acid" for k in ("bass", "chords", "lead") for e in f[k + "_engines"]):
                bad.append(f"{a['name']} {f['name']}: an acid sound")
        if a["name"] in ("trance", "techno") and not acid:
            bad.append(f"{a['name']}: no acid family to hide")
    exe = dump_tool("deephauser+song", "--no-acid")
    sizes = {int(w[1]): int(w[3]) for w in (line.split() for line in run(exe, "sizes").splitlines()) if w[0] == "style"}
    for si in range(6):
        nf = sizes[si]
        for bpm in range(40, 301, 7):
            for line in run(exe, "fam", si, bpm, 300).splitlines():
                w = line.split()
                if w[0] != "pin" and not 0 <= int(w[0]) < nf:
                    bad.append(f"style {si} at {bpm}: family {w[0]} of {nf}")
    if sizes[4] != 3 or sizes[5] != 3:
        bad.append(f"families without acid: trance {sizes[4]}, techno {sizes[5]}")
    check("t_acid_hidden", not bad, "; ".join(bad[:6]))


def t_sig_table():
    """sig SIG1: the signature table (style.h STYLE_SIG) by role, typed again here from the owner's ruling and SIG0's
    section 6 with its Check: rim, shaker or tambourine, cowbell and the toms to the pack; trap and drill's 6 and 7,
    goth tribal's toms, techno's 7 and 8 kept; any other P key (trance's snare) kept. Only where the song machine is live
    with one pack (Deep Hauser's Fiber Art, BeatNick's PhotoSynthesis): no table elsewhere, held too"""
    roles = {"fiber": {8: 7, 9: 4, 11: 8, 6: 5, 7: 6}, "photo": {8: 2, 9: 6, 11: 4, 6: 3, 7: 5}}
    keep = {("hip hop", "trap"): {6, 7}, ("hip hop", "drill"): {6, 7}, ("goth", "tribal"): {6, 7}}
    import styles as S
    bad = []
    for build, pack in (("deephauser+song", "fiber"), ("beatnick+song", "photo")):
        e = env_of(build, LOOM_SONG_LIVE="1")
        j = json.loads(subprocess.run([sys.executable, "-I", str(ROOT / "tools/gen_styles.py"), "--json"], env=e,
                                      capture_output=True, text=True, cwd=ROOT, check=True).stdout)
        h = subprocess.run([sys.executable, "-I", str(ROOT / "tools/gen_styles.py"), str(TMP / "sig.h")], env=e, cwd=ROOT,
                           check=True)
        if "STYLE_SIG[NSTYLE][STY_NFAM][2]" not in (TMP / "sig.h").read_text():
            bad.append(f"{build}: no STYLE_SIG")
        for st, js in zip(S.STYLES, j["styles"]):
            fams = {f.name: f for f in st.families}
            for jf in js["families"]:
                f = fams[jf["name"]]
                kp = keep.get((st.name, f.name), {7, 8} if st.name == "techno" else set())
                want = [0 if f.keys[ln] in kp else roles[pack].get(f.keys[ln], 0) for ln in ("P1", "P2")]
                if jf.get("sig") != want:
                    bad.append(f"{build} {st.name} {f.name}: {jf.get('sig')} want {want}")
    for build, extra in (("deephauser+song", {}), ("beatnick+song", {}), ("every pack", {"LOOM_SONG_LIVE": "1"}),
                         ("loom-roman", {"LOOM_SONG_LIVE": "1"})):
        e = env_of(build, **extra)
        subprocess.run([sys.executable, "-I", str(ROOT / "tools/gen_styles.py"), str(TMP / "nosig.h")], env=e, cwd=ROOT,
                       check=True)
        if "STYLE_SIG" in (TMP / "nosig.h").read_text():
            bad.append(f"{build} {extra}: a STYLE_SIG")
    check("t_sig_table", not bad, "; ".join(bad[:4]))


def t_table_bytes():
    exe = dump_tool("loom-roman")
    out = run(exe, "sizes")
    n = int(re.search(r"style_t (\d+)", out).group(1))
    sw = re.search(r"swing 50 (\d+) 66 (\d+) 75 (\d+) 80 (\d+)", out).groups()
    check("t_table_bytes", n <= 640 and sw == ("0", "63", "99", "99"), f"style_t {n} B; swing {sw}")   # (618 with
    # Task 16p's pools: the reference's 8.2 sized 524 B for one sound a part)


# ---- the fugue's consort (fugue plan Task 9b, Q7: the wind/organ consort as the default voices) ----
CONSORT_ENGINES = ("knit", "rayon", "bellows", "cane")   # (no Jacquard, no Voile: S11; no acid: a 303 is no consort voice)
FUGUE_ENV = dict(LOOM_MODS="jacquard,voile,song,fugue", LOOM_SONG_LIVE="1", LOOM_FUGUE_LIVE="1")


def presets_of(build):
    return json.loads(subprocess.run([sys.executable, "-I", "tools/gen_presets.py", "--json"], env=env_of(build),
                                     capture_output=True, text=True, check=True, cwd=ROOT).stdout)


_GB = []


def gs_build(keep=None):
    """one gen_styles.Build for the whole run (gen_presets.load appends its recipes on every call), its presets reset to
    the build's own, or to those keep() keeps"""
    import gen_styles
    if not _GB:
        _GB.append(gen_styles.Build())
        _GB.append(list(_GB[0].presets))
    _GB[0].presets = [p for p in _GB[1] if keep is None or keep(p)]
    return _GB[0]


def consort_of(b, chains):
    """gen_styles.py's consort for Build b and chains; SystemExit's text when it stops the build"""
    try:
        return b.consort(chains)
    except SystemExit as e:
        return "stopped: " + str(e)


def t_consort_resolves():
    """every song build resolves each of the four voices to the first name of its chain (tools/styles.py FUGUE_CONSORT:
    a preset and its fallbacks) that it has, on a consort engine present there, at its own octave (0: the fugue's
    registers are its notes); no chain names a Jacquard, Voile or acid preset, nor one a song build lacks; a build
    without a voice's first name takes the next (the fallback applied), and one without any of them stops (no silent
    fallback); the fugue-live build's styles.h carries FUGUE_SND[4] as the resolved indices, under MOD_FUGUE &&
    FUGUE_LIVE alone"""
    bad = []
    chains = getattr(styles, "FUGUE_CONSORT", None)
    if not chains or len(chains) != 4:
        check("t_consort_resolves", False, f"tools/styles.py FUGUE_CONSORT: {chains}")
        return
    allp = {p["name"]: p for p in presets_of("loom-roman")}
    for v, names in enumerate(chains):
        for n in names:
            p = allp.get(n)
            if not p or p["engine"] not in CONSORT_ENGINES or p["octave"]:
                bad.append(f"voice {v + 1}: {n} ({p and p['engine']}, octave {p and p['octave']})")
    for b in BUILDS:
        j = gen_json(b)
        have = {p["name"]: p for p in presets_of(b) if p["engine"] not in j["absent_engines"]}
        idx = {p["name"]: i for i, p in enumerate(presets_of(b))}
        c = j.get("consort")
        if not c or len(c) != 4:
            bad.append(f"{b}: consort {c}")
            continue
        taken = []
        for v, (got, names) in enumerate(zip(c, chains)):
            want = next((n for n in names if n in have and n not in taken), None)
            taken.append(want)
            if got["name"] != want or got["index"] != idx.get(want) or got["engine"] != have[want]["engine"]:
                bad.append(f"{b} voice {v + 1}: {got} (want {want} at {idx.get(want)})")
    for v in range(4):                                    # (each voice's first name gone: its fallback)
        c = consort_of(gs_build(lambda p: p["name"] != chains[v][0]), chains)
        if isinstance(c, str) or c[v][0] != chains[v][1]:
            bad.append(f"voice {v + 1} without {chains[v][0]!r}: {c}")
        c = consort_of(gs_build(lambda p: p["name"] not in chains[v]), chains)
        if not isinstance(c, str):
            bad.append(f"voice {v + 1} without any of {chains[v]}: {c} (not stopped)")
    for names in (("vowel pad",), ("flute stop", "vocal lead"), ("acid line",), ("organ bass",), ("no such",)):
        ch = [names] + list(chains[1:])                   # (a Jacquard, a Voile, an acid, a bass-octave, no preset)
        if not isinstance(consort_of(gs_build(), ch), str):
            bad.append(f"{names}: resolved")
    env = {k: v for k, v in env_of("deephauser+song").items()}
    env.update(FUGUE_ENV)
    with tempfile.TemporaryDirectory() as d:
        subprocess.run([sys.executable, "-I", "tools/gen_styles.py", d + "/styles.h"], env=env, check=True, cwd=ROOT)
        h = Path(d, "styles.h").read_text()
        j = gen_json("deephauser+song")
        m = re.search(r"#if MOD_FUGUE && FUGUE_LIVE\nconst uint8_t FUGUE_SND\[4\] = \{([^}]*)\};[^\n]*\n#endif", h)
        if not m or [int(x) for x in m.group(1).split(",")] != [c["index"] for c in j["consort"]]:
            bad.append(f"styles.h: {m and m.group(0)} (want {[c['index'] for c in j['consort']]})")
    print("       consort: " + "; ".join(f"{b}: " + ", ".join(c["name"] for c in gen_json(b)["consort"]) for b in BUILDS))
    check("t_consort_resolves", not bad, "; ".join(bad[:6]))


def t_consort_absent_engine():
    """(T9b fix 1, the T9b review's M3) a consort name on an engine this build leaves out (gen_styles.absent_engines)
    stops the build, as a pool member's does (Build.pool), not passed over for its fallback: the chains as they are with
    voice 1's first preset's engine absent (the stop names the first name of the chains on it), and one chain alone
    naming a cane preset (voice 2: reed lead, then combo, on bellows); the stop's text names the preset and says the
    engine is absent"""
    import gen_styles
    bad = []
    chains = getattr(styles, "FUGUE_CONSORT", None)
    keep = gen_styles.absent_engines
    try:
        every = gs_build().every
        e0 = every[chains[0][0]]["engine"]
        n0 = next(n for names in chains for n in names if every[n]["engine"] == e0)
        gen_styles.absent_engines = lambda: [e0]
        c = consort_of(gs_build(), chains)
        if not isinstance(c, str) or "absent" not in c or repr(n0) not in c:
            bad.append(f"{e0} absent: {c}")
        only = [("flute stop",), ("reed lead", "combo"), ("harmonium",), ("bellows",)]
        gen_styles.absent_engines = lambda: ["cane"]
        c = consort_of(gs_build(), only)
        if not isinstance(c, str) or "absent" not in c or "reed lead" not in c:
            bad.append(f"cane absent, voice 2 reed lead then combo: {c} (passed over, not stopped)")
        gen_styles.absent_engines = lambda: []
        if isinstance(consort_of(gs_build(), only), str):
            bad.append("nothing absent: the same chains stopped")
    finally:
        gen_styles.absent_engines = keep
    check("t_consort_absent_engine", not bad, "; ".join(bad[:4]))


def t_consort_distinct():
    """four distinct presets in every song build (four voices, four sounds); a name an earlier voice took is passed over
    for the chain's next, and a chain left with none stops the build"""
    bad = []
    for b in BUILDS:
        c = gen_json(b).get("consort") or []
        if len({x["index"] for x in c}) != 4:
            bad.append(f"{b}: {c}")
    chains = getattr(styles, "FUGUE_CONSORT", None)
    if chains and len(chains) == 4:
        two = [chains[0], (chains[0][0],) + tuple(chains[1])] + list(chains[2:])   # (voice 2 names voice 1's first)
        c = consort_of(gs_build(), two)
        if isinstance(c, str) or c[1][0] != chains[1][0] or len({x[1] for x in c}) != 4:
            bad.append(f"voice 2 naming voice 1's first: {c}")
        same = [chains[0], (chains[0][0],)] + list(chains[2:])
        if not isinstance(consort_of(gs_build(), same), str):
            bad.append("voice 2 with voice 1's preset alone: not stopped")
    else:
        bad.append(f"tools/styles.py FUGUE_CONSORT: {chains}")
    check("t_consort_distinct", not bad, "; ".join(bad[:6]))


for t in (t_six_styles, t_skeletons, t_cells_roundtrip, t_no_jacquard, t_pools_shape, t_pools_exist, t_pools_same_with_the_synths,
          t_pools_refused,
          t_pool_pick, t_bpm_bands, t_acid_hidden, t_table_bytes, t_sig_table, t_consort_resolves,
          t_consort_distinct, t_consort_absent_engine):
    try:
        t()
    except Exception as e:                                # (a missing piece is a failure, not a crash)
        check(t.__name__, False, f"{type(e).__name__}: {e}")
print("styles_test: " + ("all passed" if not FAILS else f"{len(FAILS)} failed: {', '.join(FAILS)}"))
sys.exit(1 if FAILS else 0)
