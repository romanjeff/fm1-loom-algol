#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The song machine's style tables for this build (song machine plan Task 8): tools/styles.py's six styles packed as
app/seq/style.h's style_t (the style reference's section 8.2 shape), their sound pools resolved against this build's
presets (tools/gen_presets.py; spec S18: every member on an engine every song build has, styles.SONG_ENGINES, and in
this build, else the build stops; the style's pools first, then the families' own, one each however many families name
it) and kits (tools/gen_kits.py: 0 Loom, then its kits), the families, bass templates and pool members that need the
acid engine left out where it is not built (the reference's 10.1: hidden, not substituted). The fugue's consort too
(fugue Task 9b: styles.FUGUE_CONSORT's four voices, each its first name here, as FUGUE_SND[4]; none found: the build
stops).
A build without the song module (tools/mods.py) gets an empty table: nothing reads it there.
A song build with a signature pack (tools/packs.py sig_pack: Deep Hauser's Fiber Art, BeatNick's PhotoSynthesis; sig SIG1)
also gets STYLE_SIG: each built family's P1 and P2 lanes as the pack kit's key 1..8 on track 5, 0 where the lane stays on
track 1 (tools/styles.py SIG_ROLES, a family's sig_keep).
  tools/gen_styles.py OUT.h [--no-acid]     (run by the build: app/fm1.toml gen; included once, by app/seq/song.c)
  tools/gen_styles.py --json [--no-acid]    the resolved tables as JSON (tests/host/styles_test.py)
  tools/gen_styles.py --sig [PACK]          the signature mapping in words, a table a style (Markdown; PACK fiber or
                                            photo, default both; the listening pack's LISTEN.md and the MANUAL)
--no-acid: as a build without the acid engine (none leaves it out today: the tests' case)."""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "presets"))
import gen_kits  # noqa: E402
import gen_presets  # noqa: E402
import lib  # noqa: E402
import mods  # noqa: E402
import packs  # noqa: E402
import styles  # noqa: E402

LANE_BIT = {"K": 0, "S": 1, "H": 2, "O": 3, "P": 4, "Q": 5}
GATE = {"-": 0, "s": 1, "l": 2, "t": 3}
GRID = {"8th": 0, "16th": 1, "triplet": 2}
VOICING = {"close": 0, "rootless": 1, "parallel": 2, "fifth": 3}
RATE = {1: 0, 2: 1, 4: 2, 8: 3}
STY_NPOOL, STY_NMEM = 8, 4                              # style.h: pools a style, presets a pool
PARTS = ("bass", "chords", "lead")                      # style.h SP_*
CONSORT_ENGINES = ("knit", "rayon", "bellows", "cane")  # the fugue's consort: styles.SONG_ENGINES but acid (no 303 voice)


def absent_engines():
    return [m for m in mods.MODS if m in lib.ENGINES and m not in mods.selected()]


class Build:
    def __init__(self, acid=True):
        self.acid = acid
        allp = gen_presets.load()                       # (once: it runs the recipes, which append)
        self.presets = [p for p in allp if acid or p["engine"] != "acid"]
        self.pindex = {p["name"]: i for i, p in enumerate(allp)}   # (the C table's order: all of them)
        self.every = {p["name"]: p for p in allp}
        assert len(allp) < 0xFF, "a preset index is a byte (style.h STY_NONE apart)"
        self.kits = ["Loom"] + [n for n, _ in gen_kits.KITS]
        self.kit_keys = dict(gen_kits.KITS)

    def pool(self, names, what):
        """a pool's members in this build: [(name, its PRESETS index, its engine)]. Every member on a song engine
        (styles.SONG_ENGINES, none absent here) among the presets, else the build stops; acid's left out without acid"""
        have = {p["name"]: p for p in self.presets}
        if not 1 <= len(names) <= STY_NMEM or len(set(names)) != len(names):
            raise SystemExit(f"gen_styles.py: {what}: a pool is 1-{STY_NMEM} presets, each once: {names}")
        out = []
        for n in names:
            e = self.every.get(n, {}).get("engine")
            if e not in styles.SONG_ENGINES or e in absent_engines():
                raise SystemExit(f"gen_styles.py: {what}: {n!r} is not a preset every song build has "
                                 f"(the engines {', '.join(styles.SONG_ENGINES)})")
            if n in have:
                out.append((n, self.pindex[n], e))
        if not out:
            raise SystemExit(f"gen_styles.py: {what}: no member of {names} in this build")
        return out

    def consort(self, chains=None):
        """the fugue's four voices (soprano, alto, tenor, bass) in this build (fugue Task 9b; styles.FUGUE_CONSORT, or
        chains): [(name, its PRESETS index, its engine)], each voice the first name of its chain this build has (on an
        engine built here) that no earlier voice took. Every name a preset on a consort engine (none absent here, as
        pool()'s) at its own octave (0), else the build stops; so does a voice left with none (no silent fallback)"""
        chains = styles.FUGUE_CONSORT if chains is None else chains
        gone = absent_engines()
        have = {p["name"] for p in self.presets if p["engine"] not in gone}
        if len(chains) != 4:
            raise SystemExit(f"gen_styles.py: the fugue's consort is four voices: {chains}")
        out = []
        for v, names in enumerate(chains):
            got = None
            for n in names:
                p = self.every.get(n)
                if not p or p["engine"] not in CONSORT_ENGINES or p["engine"] in gone or p["octave"]:
                    raise SystemExit(f"gen_styles.py: the consort's voice {v + 1}: {n!r} is not a preset on "
                                     f"{', '.join(CONSORT_ENGINES)} (none absent here) at its own octave")
                if got is None and n in have and n not in [o[0] for o in out]:
                    got = (n, self.pindex[n], p["engine"])
            if got is None:
                raise SystemExit(f"gen_styles.py: the consort's voice {v + 1}: none of {list(names)} in this build "
                                 f"(or an earlier voice's)")
            out.append(got)
        return out

    def vol(self, st, name):
        """the VOLUME style st's mix gives preset `name` (tools/styles.py Sounds.mix: dB on its own, 40 log10 of the
        byte, at most 127), 0 for its own"""
        db = st.sounds.mix.get(name)
        if not db:
            return 0
        v = next(p["volume"] for p in self.presets if p["name"] == name)
        return max(1, min(127, round(v * 10 ** (db / 40))))

    def kit(self, name, what):
        if name not in self.kits:
            raise SystemExit(f"gen_styles.py: {what}: no kit {name!r} in this build ({', '.join(self.kits)})")
        return self.kits.index(name)

    def kit_res(self, name):
        return any(k["model"] in gen_kits.RES_MODELS for k in self.kit_keys.get(name, []))


def sig_lanes(f, pack):
    """family f's P1 and P2 on the signature pack's kit (tools/styles.py SIG_ROLES): its key 1..8 each, 0 stays on track
    1 (a key with no role there, or one of the family's sig_keep)"""
    out = []
    for ln in ("P1", "P2"):
        k = f.keys[ln]
        if not isinstance(k, int):
            raise SystemExit(f"gen_styles.py: {f.name}: a layered {ln} key {k}: the signature table maps one key a lane")
        out.append(0 if k in f.sig_keep else styles.SIG_ROLES[pack].get(k, 0))
    return tuple(out)


def packed(st, b):
    """style st for build b: a nested tuple in style_t's order, and its JSON view"""
    fams = [f for f in st.families if b.acid or not f.needs_acid]
    fmap = {st.families.index(f): i for i, f in enumerate(fams)}
    remap = lambda fs: sum(1 << fmap[i] for i in fs if i in fmap)
    pools, pmap = [], {}                                # (the pools' members; their table index by part and names)

    def pool_of(part, names, what):
        key = (part, tuple(names))
        if key not in pmap:
            pmap[key] = len(pools)
            pools.append(b.pool(names, what))
        return pmap[key]
    for k in PARTS:
        pool_of(k, getattr(st.sounds, k), f"{st.name} {k}")
    named = set(st.sounds.bass + st.sounds.chords + st.sounds.lead).union(
        *(set((f.bass or []) + (f.chords or []) + (f.lead or [])) for f in st.families))
    if set(st.sounds.mix) - named:
        raise SystemExit(f"gen_styles.py: {st.name}: the mix names {sorted(set(st.sounds.mix) - named)}, which it never gives")
    if named - set(st.sounds.mix):                      # (spec S18: the style's mix for every member; 0 its own volume)
        raise SystemExit(f"gen_styles.py: {st.name}: no mix for {sorted(named - set(st.sounds.mix))} (0: its own volume)")
    view = dict(name=st.name, kit=st.sounds.kit, kit_nores=st.sounds.kit_nores,
                kit_nores_res=b.kit_res(st.sounds.kit_nores), families=[], templates=[], notes=st.notes)
    for k, p in zip(PARTS, pools):
        view[k], view[k + "_engines"] = [m[0] for m in p], [m[2] for m in p]
    fam_c = []
    for f in fams:
        ov = []
        fv = dict(name=f.name, acid=f.needs_acid, pin=f.pin_only)
        if packs.sig_pack() and mods.song_live():
            fv["sig"] = list(sig_lanes(f, packs.sig_pack()))
        for pi, k in enumerate(PARTS):
            own = getattr(f, k)
            i = pool_of(k, own, f"{st.name} {f.name} {k}") if own else None
            ov.append(0xFF if i is None else i)
            p = pools[pi if i is None else i]
            fv[k], fv[k + "_engines"], fv[k + "_own"] = [m[0] for m in p], [m[2] for m in p], i is not None
        view["families"].append(fv)
        bars = []
        for br in f.bars:
            cells = []
            for ln in styles.LANES:
                v = [styles.CELL[c] for c in br[ln]]
                cells.append(tuple(v[i] | v[i + 1] << 2 | v[i + 2] << 4 | v[i + 3] << 6 for i in range(0, 16, 4)))
            rl = [ln for ln in styles.LANES if any(styles.rolls(f, br, ln, i) for i in range(16))]
            mask, ln_n = 0, 0
            if rl:
                mask = sum(1 << i for i in range(16) if styles.rolls(f, br, rl[0], i))
                ln_n = styles.LANES.index(rl[0]) | styles.roll_count(f, br, rl[0]) << 4
            bars.append((tuple(cells), (mask & 255, mask >> 8), ln_n))
        key = lambda k: k if isinstance(k, int) else k[0] | k[1] << 4
        flags = (1 if f.crash else 0) | (2 if f.drop else 0) | (4 if f.pin_only else 0) | (8 if f.needs_acid else 0)
        fam_c.append((f.bpm_lo, f.bpm_hi, f.swing, sum(1 << LANE_BIT[c] for c in f.swing_lanes), flags,
                      f.var[0] | f.var[1] << 4, tuple(key(f.keys[ln]) for ln in styles.LANES), tuple(f.fill_keys),
                      tuple(ov), styles.ROLES.index(f.lead_role) if f.lead_role else 0xFF, tuple(bars)))
    bass_c = []
    for t in st.bass:
        fm = remap(t.fams)
        if (t.acid and not b.acid) or not fm:
            continue
        gate = t.gate or "".join("-" if n == "-" else t.dflt for n in t.notes)
        bass_c.append((tuple(GATE[g] | (styles.DEG[n] << 2 if n != "-" else 0) | (1 << 5 if a == "x" else 0)
                             for g, n, a in zip(gate, t.notes, t.acc)),
                       fm | (0x40 if t.leadrest else 0) | (0x80 if t.acid else 0)))
        view["templates"].append(dict(name=t.name, acid=t.acid))
    if len(pools) > STY_NPOOL:
        raise SystemExit(f"gen_styles.py: {st.name}: {len(pools)} pools, style.h holds {STY_NPOOL}")
    pad = lambda v, x: tuple(v) + (x,) * (STY_NMEM - len(v))
    pool_c = tuple((pad([m[1] for m in p], 0xFF), pad([b.vol(st, m[0]) for m in p], 0)) for p in pools) + \
        (((0xFF,) * STY_NMEM, (0,) * STY_NMEM),) * (STY_NPOOL - len(pools))
    view["pools"] = [[dict(name=m[0], engine=m[2], index=m[1], vol=b.vol(st, m[0])) for m in p] for p in pools]
    view["mix"] = {m[0]: b.vol(st, m[0]) for p in pools for m in p}
    prog_c = []
    for p in st.harmony.progs:
        fm = remap(p.fams)
        if not fm:
            continue
        ch = styles.prog_chords(p)
        prog_c.append((len(ch) - 1 | RATE[p.bars] << 2 | fm << 4,
                       tuple(d | f << 3 | q << 4 for d, f, q in ch) + (0,) * (4 - len(ch))))
    modes = sum(1 << styles.BS.index(m) for m in st.harmony.modes)
    stab = tuple((sum(1 << i for i, c in enumerate(g) if c == "x") & 255, sum(1 << i for i, c in enumerate(g) if c == "x")
                  >> 8) for g in st.harmony.stab_masks)
    ld = st.lead
    c = (st.bpm_def, len(fam_c), len(bass_c), len(prog_c), (modes & 255, modes >> 8), styles.BS.index(st.harmony.modes[0]),
         VOICING[st.harmony.voicing], stab, b.kit(st.sounds.kit, st.name), b.kit(st.sounds.kit_nores, st.name),
         st.sounds.pump,
         (styles.ROLES.index(ld.role), styles.BS.index(ld.scale), ld.density, GRID[ld.grid], ld.bars, ld.rest, ld.oct,
          ld.cell),
         tuple(fam_c), tuple(bass_c), tuple(prog_c), pool_c)
    return c, view


def c_init(v):
    if isinstance(v, tuple):
        return "{" + ", ".join(c_init(x) for x in v) + "}" if v else "{0}"
    return str(v)


def header(b):
    if "song" not in mods.selected():                 # (no song machine: nothing reads the tables, nor are its kits built)
        return ("/* generated by tools/gen_styles.py: this build has no song machine (tools/mods.py), so no style tables */\n"
                "const style_t STYLE[NSTYLE] = {{0}};\n")
    out = ["/* generated by tools/gen_styles.py from tools/styles.py (the style reference's six styles): edit those, not",
           " * this. Included once, by app/seq/song.c: the kits and presets are this build's indices */",
           "_Static_assert(NSTYLE == %d, \"gen_styles.py: a table a style, in ST_* order\");" % len(styles.STYLES),
           "const style_t STYLE[NSTYLE] = {"]
    for st in styles.STYLES:
        c, _ = packed(st, b)
        out.append(f"    /* {st.name} */")
        out.append("    " + c_init(c) + ",")
    out.append("};")
    sig = packs.sig_pack()
    if sig and mods.song_live():                      # (seq/mach.h SIG_BUILT, the song machine live: seq.c grv_play reads it)
        out += ["/* the signature track (sig SIG1): each built family's P1, P2 as the %s kit's key 1..8 on track 5, 0 on "
                "track 1 */" % sig, "const uint8_t STYLE_SIG[NSTYLE][STY_NFAM][2] = {"]
        for st in styles.STYLES:
            fams = [sig_lanes(f, sig) for f in st.families if b.acid or not f.needs_acid]
            fams += [(0, 0)] * (4 - len(fams))
            out.append("    {" + ", ".join("{%d, %d}" % p for p in fams) + "},   /* %s */" % st.name)
        out.append("};")
    fs = b.consort()                                   # (every song build resolves it: a missing voice stops the build)
    out += ["/* the fugue's consort (fugue Task 9b; tools/styles.py FUGUE_CONSORT): soprano, alto, tenor, bass, this",
            " * build's PRESETS indices; compiled where the fugue is live alone (seq/style.h) */",
            "#if MOD_FUGUE && FUGUE_LIVE",
            "const uint8_t FUGUE_SND[4] = {%s};   /* %s */" % (", ".join(str(f[1]) for f in fs),
                                                            ", ".join(f[0] for f in fs)),
            "#endif"]
    return "\n".join(out) + "\n"


def sig_words(pack):
    """the signature mapping as Markdown, a table a style: each family's percussion lanes, the style kit's key and its
    role, the pack's sound it plays on track 5 (or track 1)"""
    var = packs.VARIANTS[pack]
    name = lambda k: f"{var[k - 1]['sound']} {var[k - 1]['variant']}"
    out = [f"### {dict(fiber='Fiber Art (Deep Hauser)', photo='PhotoSynthesis (BeatNick)')[pack]}", ""]
    for st in styles.STYLES:
        out += [f"**{st.name}** (kit {st.sounds.kit})", "", "| family | lane | kit key (role) | plays |", "|---|---|---|---|"]
        for f in st.families:
            for ln, pk in zip(("P1", "P2"), sig_lanes(f, pack)):
                k = f.keys[ln]
                role = styles.SIG_ROLE_NAME.get(k, {2: "snare", 5: "clap"}.get(k, "key %d" % k))
                why = "kept: the family's own" if k in f.sig_keep else "kept: no pack role"
                out.append(f"| {f.name} | {ln} | {k} ({role}) | " + (f"track 5: {name(pk)} (key {pk})" if pk else
                                                                      f"track 1 ({why})") + " |")
            if any(f.fill_keys):
                out.append(f"| {f.name} | fill | {', '.join(map(str, f.fill_keys))} (toms) | track 1 (the fill's toms) |")
        out.append("")
    return "\n".join(out)


def main(argv):
    acid = "--no-acid" not in argv
    argv = [a for a in argv if a != "--no-acid"]
    if argv and argv[0] == "--sig":
        print("\n".join(sig_words(p) for p in (argv[1:2] or ["fiber", "photo"])))
        return
    b = Build(acid)
    if argv and argv[0] == "--json":
        print(json.dumps(dict(absent_engines=absent_engines(), acid=acid,
                              styles=[packed(st, b)[1] for st in styles.STYLES],
                              consort=[dict(name=n, index=i, engine=e) for n, i, e in b.consort()]), indent=1))
        return
    text = header(b)
    out = Path(argv[0])
    if not out.exists() or out.read_text() != text:   # (unchanged: left alone, so nothing rebuilds for it)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text)


if __name__ == "__main__":
    main(sys.argv[1:])
