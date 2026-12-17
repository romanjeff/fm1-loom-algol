#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The song machine's six styles (song machine plan Task 8; spec S6, S6a): the source of the style tables, transcribed
from the style reference docs/superpowers/specs/2026-11-07-song-machine-styles.md (sections 1-6, in its section 8.2
shape). tools/gen_styles.py packs them for a build (app/seq/style.h's style_t, {gen}/styles.h).

Notation as the reference's section 0: a grid is one lane over one bar, 16 characters, step 1 first: - rest, g ghost,
x hit, o accent, r a hit that rolls (the family's ratchet count, or the bar's roll). The lanes K (kick), S (backbeat),
H (closed hat), O (open hat, choke 1 with H), P1, P2 (the style's percussion). Every family has three bars: A (the
reference's grid), B (its variation) and the fill. Each grid carries the reference's tag in its comment: [std] (more
than one source, or one strong one), [conv] (common practice, no source found), [tmpl] (a template written for this
machine). The variations and fills are written from the reference's text ("Variations", "Fill"): [conv] unless said.

A bass template: notes, one character a step: R root, O octave, 5 fifth, 7 the flat 7th, 3 the flat 3rd, 6 the flat
6th, 2 the 2nd, ? the player's choice (S7's knobs bias it), - rest. A two-character degree in the reference ("b7") sits
on its first character's step, the step after it a rest (the reference's own reading: goth GB3 "with 2 on step 16").
gate: s short, l long (held to the next note), t a tie (slides into the next note); acc: x on the accented steps.

A progression: roman numerals against the major scale (the reference's; a minor-key numeral without a flat, as
trance's "i-VI-III-VII", is the natural minor's own degree: VI there is bVI), with the quality from the case and the
suffix (7, maj7, m7 written i7, 9, m9 written i9, sus2, sus4, 5, add9). bars: a chord's length.

Sounds: a pool of 1-4 presets a part (bass, chords, lead; spec S18), the style's and a family's own where the reference
differs, by name in each build's presets (tools/gen_presets.py); a scene's seed picks one (app/seq/song.c style_pool_pick:
track 1's seed, so a new scene or a reroll can give another, with the drums). Every member is on an engine every song
build has (SONG_ENGINES: no Jacquard, S11, no Voile; gen_styles.py checks each build). An acid member is left out where
the acid engine is not built. The kit is the style's (and its syn twin), not pooled: tools/gen_kits.py, by its name.
Stdlib only."""
import re
from dataclasses import dataclass, field

LANES = ("K", "S", "H", "O", "P1", "P2")
CELL = {"-": 0, "g": 1, "x": 2, "o": 3, "r": 2}
Q = ["maj", "min", "m7", "maj7", "7", "m9", "sus2", "sus4", "5", "add9", "9", "m11", "dim"]   # style.h SQ_*
DEG = {"R": 0, "O": 1, "5": 2, "7": 3, "3": 4, "6": 5, "2": 6, "?": 7}                       # style.h SBD_*
BS = ["major", "minor", "dorian", "mixolyd", "lydian", "phrygian", "harm min", "penta", "penta min", "chrom"]   # seq.h BS_*
ROLES = ["none", "motif", "arp", "riff", "303"]                                               # style.h SLR_*


def bar(**lanes):
    """a bar: each lane's grid (an omitted lane rests); roll=(lane, count, grid) names its roll where its cells are not r"""
    b = {ln: lanes.pop(ln, "-" * 16) for ln in LANES}
    if "roll" in lanes:
        b["roll"] = lanes.pop("roll")
    assert not lanes, lanes
    for ln in LANES:
        assert len(b[ln]) == 16 and set(b[ln]) <= set(CELL), (ln, b[ln])
    rl = [ln for ln in LANES if "r" in b[ln]]
    assert len(rl) <= 1 and not (rl and "roll" in b), ("one rolling lane a bar", b)
    return b


def vary(b, **lanes):
    """bar b with these lanes replaced (a variation or a fill written as the reference's change to the main bar)"""
    n = {ln: b[ln] for ln in LANES}
    n.update(lanes)
    return bar(**n)


@dataclass
class Family:
    name: str
    bpm_lo: int
    bpm_hi: int
    swing: int                      # MPC % (50 straight; section 8.4: converted at load, style.h style_swing_amount)
    swing_lanes: str                # the lanes that swing ("KSHOPQ": P1 is P, P2 is Q)
    bars: list                      # [A, B, fill]
    keys: dict                      # lane -> kit key 1..11, or (key, layered key)
    ratchet: int = 2                # an r cell's roll count
    var: tuple = (4, 4)             # B on bar var[1] of every var[0] bars
    crash: bool = False             # a crash after a fill and at a section's start (style.h STF_CRASH)
    drop: bool = False              # the bar before a section change may drop the kick (STF_DROP)
    pin_only: bool = False          # STF_PIN
    needs_acid: bool = False        # STF_ACID: left out where the acid engine is not built (section 10.1)
    fill_keys: tuple = (0, 0)       # the fill's P1, P2 keys (the toms of a tom run)
    bass: list = None               # its own sound pools (preset names): None the style's
    chords: list = None
    lead: list = None
    lead_role: str = None           # its own lead role: None the style's
    sig_keep: tuple = ()            # the kit keys its P lanes keep on track 1 beside the signature pack (SIG_ROLES)


@dataclass
class BassTpl:
    name: str
    notes: str
    fams: tuple                     # the families it suits (indices)
    gate: str = None                # None: every note `dflt`
    dflt: str = "s"
    acc: str = "-" * 16
    acid: bool = False              # an acid line (only where acid is built)
    leadrest: bool = False          # the bass is the melody: the lead thins out (goth GB3)


@dataclass
class Prog:
    chords: str                     # "i7-iv7"
    bars: int = 1                   # a chord's bars: 1, 2, 4, 8
    fams: tuple = (0, 1, 2, 3)


@dataclass
class Harmony:
    modes: list                     # BS names, the usual one first
    progs: list
    voicing: str                    # close / rootless / parallel / fifth
    stab_masks: tuple               # two grids: the stab rhythms ("" held)


@dataclass
class Lead:
    role: str
    scale: str = "penta min"
    density: int = 50
    grid: str = "16th"              # 8th / 16th / triplet
    bars: int = 2
    rest: int = 30
    oct: int = 0
    cell: int = 0                   # 0 none, 1 1-5-8-5, 2 1-3-5-8, 3 8-5-3-5


@dataclass
class Sounds:
    kit: str
    kit_nores: str                  # the kit without the resource region's 909 cymbals (d909_res_ok 0)
    bass: list                      # the pools (preset names, 1-4 each; spec S18)
    chords: list
    lead: list
    pump: int = 0                   # the master PUMP by the kick, % (the reference's mix: recorded, not applied)
    mix: dict = field(default_factory=dict)   # the style's mix: a preset's VOLUME, dB on its own (40 log10 of the byte),
                                    # wherever the style gives it (its own and its families'), up to the byte's 127;
                                    # a preset not named keeps its own. Set by the stems' loudness (tools/render_styles.py
                                    # BAL; song machine plan Task 16)


@dataclass
class Style:
    name: str
    bpm_def: int
    families: list
    bass: list
    harmony: Harmony
    lead: Lead
    sounds: Sounds
    notes: list = field(default_factory=list)   # what the reference leaves open or the FM-1 cannot do (Task 16)


def rolls(f, b, ln, i):
    """step i (0-based) of lane ln rolls in bar b of family f"""
    if "roll" in b:
        return b["roll"][0] == ln and b["roll"][2][i] == "r"
    return b[ln][i] == "r"


def roll_count(f, b, ln):
    return b["roll"][1] if "roll" in b and b["roll"][0] == ln else f.ratchet


def chord(tok, minor_key):
    """a roman numeral (b, the numeral, the suffix) -> (degree 0..6, flat, quality)"""
    flat = tok.startswith("b")
    t = tok[1:] if flat else tok
    num = ""
    while t and t[0] in "ivxIVX":
        num, t = num + t[0], t[1:]
    deg = ["I", "II", "III", "IV", "V", "VI", "VII"].index(num.upper())
    minor = num.islower()
    if minor_key and not flat and deg in (2, 5, 6):   # (the natural minor's III, VI, VII: flat against the major)
        flat = True
    q = {"": "min" if minor else "maj", "7": "m7" if minor else "7", "maj7": "maj7", "9": "m9" if minor else "9",
         "11": "m11", "sus2": "sus2", "sus4": "sus4", "5": "5", "add9": "add9", "dim": "dim"}[t]
    return deg, flat, Q.index(q)


def prog_chords(p):
    toks = p.chords.split("-")
    minor_key = any(re.match(r"b?([ivxIVX]*)", t).group(1) == "i" for t in toks)   # (the minor tonic, i, in it)
    return [chord(t, minor_key) for t in toks]


# ---------------------------------------------------------------------------------------------------- 1. hip hop ---
_HHA = bar(K="x------x--x-----",   # [std] K on 1 and 8; the step-11 pickup [conv]
           S="----o-------o---",   # [std] the backbeat on 5 and 13
           H="x-g-x-g-x-g-x-g-",   # hats alternating loud and soft [conv]
           O="--------------x-")
_HHB = bar(K="x------x-xx-----",   # [tmpl] the chopped-break family, unverified against the records
           S="----o--g-g--o--g",
           H="x-xxx-x-x-xxx-x-",
           O="------x---------",
           P1="------------x---")  # rim or tambourine doubling the backbeat
_HHC = bar(K="x-----x---x-----",   # [conv] sparse, following the 808
           S="--------o-------",   # [std] the half-time snare on 9
           H="xxxxxxrrxxxxxxrr",   # [std] straight 16ths, rolls before the snare and at the phrase's end
           P1="-------------x--")  # rim or snap
_HHD = bar(K="x--x------x--x--",   # [std, one source for S on 11; the rest tmpl]
           S="----------o-----",
           H="x-x-xr--x-x-x-r-")   # triplet-feel rolls (r = 3)
# trap and drill's own pools (both families; spec S18, Task 16p): the 808 (knit's trap bass) or round sub (acid's square,
# the reference's fallback, garage sq, stays 9 dB under at its volume's cap), dark wide pads (dusty pad, ribbon's PWM
# strings, rayon's glass pad: the reference's knit pad, its voile / jacquard fallbacks cut), bells (cane's temple bell,
# rayon's glass bell at 3.5:1, toy keys: the music box of trap's melodies)
TRAP_BASS = ["trap bass", "round sub"]
TRAP_CHORDS = ["dusty pad", "ribbon", "glass pad"]
TRAP_LEAD = ["temple bell", "glass bell", "toy keys"]
HIPHOP = Style(
    "hip hop", 90,
    [Family("boom bap", 70, 100, 60, "KSHOPQ",
            [_HHA,
             vary(_HHA, K="x---------x---x-"),                      # bar 4: no step-8 kick, a kick on 15 [conv]
             vary(_HHA, K="x------x--------", S="----o-------og-g")],   # fill: ghosts on 14 and 16, no kick after 9
            keys=dict(K=1, S=(2, 5), H=3, O=4, P1=9, P2=8), drop=True),
     Family("break", 70, 100, 60, "KSHOPQ",
            [_HHB,
             vary(_HHB, K="x--------xx---x-"),
             vary(_HHB, K="x------x--------", S="----o--g-g--og-g")],
            keys=dict(K=1, S=(2, 5), H=3, O=4, P1=9, P2=8), drop=True),
     Family("trap", 130, 150, 50, "H",
            [_HHC,
             vary(_HHC, K="x--x-------x----", S="--------o------x"),   # bar 2: kicks to 4 and 12, a snare on 16
             vary(_HHC, H="xxxxxxxxxxxxxxxx", S="--------o---gxxo",    # fill: the snare rolls in, rising (4 a step)
                  roll=("S", 4, "------------rrrr"))],
            keys=dict(K=6, S=5, H=7, O=4, P1=8, P2=9), sig_keep=(6, 7), ratchet=2, var=(2, 2), drop=True,
            bass=TRAP_BASS, chords=TRAP_CHORDS, lead=TRAP_LEAD),
     Family("drill", 140, 145, 50, "H",
            [_HHD,
             vary(_HHD, S="----------o----x"),                      # an extra snare on 16 [conv]
             vary(_HHD, H="x-x-xx--x-x-x-x-", S="----------o-gxxo", roll=("S", 4, "------------rrrr"))],
            keys=dict(K=6, S=2, H=7, O=4, P1=8, P2=9), sig_keep=(6, 7), ratchet=3, var=(2, 2), drop=True,
            bass=TRAP_BASS, chords=TRAP_CHORDS, lead=TRAP_LEAD)],
    [BassTpl("HB1 boom bap", "R------5-R------", (0, 1), gate="l------s-s------"),   # [conv] long, then short pickups
     BassTpl("HB2 trap 808", "R-----R---?-----", (2, 3), gate="l-----t---l-----"),   # [std] cut by the next, a glide
                                                                                     # into the bar's last ("b7 or O")
     BassTpl("HB3 trap held", "R---------------", (2, 3), dflt="l")],               # [conv] held (2 bars: the player)
    Harmony(["minor", "dorian", "phrygian", "harm min"],
            [Prog("i7-iv7", 1, (0, 1)), Prog("ii7-V7", 1, (0, 1)), Prog("i-bVII-bVI-bVII", 1, (0, 1)),
             Prog("Imaj7-vi7", 1, (0, 1)),
             Prog("i-bVI-bVII", 1, (2, 3)), Prog("i-bII", 2, (2, 3)), Prog("i-bVI-bIII-bVII", 1, (2, 3)),
             Prog("i-bVII-bVI-V", 1, (2, 3)), Prog("i-bVI-bVII-iv", 1, (2, 3))],
            "close", ("--x---x---x---x-", "")),
    Lead("motif", "penta min", density=40, grid="8th", bars=2, rest=50),
    Sounds("Corduroy", "Corduroy", bass=["finger bass", "round sub"], chords=["mellow ep", "rayon", "bellows"],
           lead=["breath lead", "reed lead", "knit pluck"],
           mix={"finger bass": 1, "round sub": -3, "mellow ep": -2, "rayon": -3, "bellows": -6, "breath lead": -4,
                "reed lead": -4, "knit pluck": 2, "trap bass": -0.5, "dusty pad": 5.5, "ribbon": -2, "glass pad": 4,
                "temple bell": 3.5, "glass bell": -0.5, "toy keys": 5.5}),
    ["HB1's reference voice (cane pluck) has no factory preset: finger bass (the listed knit fallback); cane's nylon was"
     " tried in the pool (Task 16p) and left out: 8 dB under the bass's level at its volume's cap",
     "trap 0-10 % swing read as MPC 50 (straight): the unit of the reference's 0-10 % is unclear",
     "the SP-1200 sampler character, the vinyl and the 808 kick's pitch dive are not in the kit (track settings)",
     "one kit for boom bap and trap: the trap families use their own keys (6 the long kick, 7 the square hat)",
     "HB3's 2-bar hold and its glide drop are the player's (a template is a bar)"])

# --------------------------------------------------------------------------------------------------- 2. new wave ---
_NWA = bar(K="x---x---x---x---",   # [std skeleton, tmpl grid] the LM-1/Linn four on the floor
           S="----o-------o---",   # clap layered on 2 and 4
           H="x-x-x-x-x-x-x-x-",
           P1="--x---x---x---x-")  # tambourine or cabasa offbeats
_NWB = bar(K="x-----x-x-------",   # [std] the 8th-note rock beat
           S="----o-------o---",
           H="x-x-x-x-x-x-x-x-",
           O="--------------x-")
_NWC = bar(K="x-------x-x-----",   # [std sound, tmpl grid] the CR-78
           S="----x-------x---",   # thin snare or rim
           H="oxxxoxxxoxxxoxxx",
           P1="x--x--x---x--x--",  # bongo or conga
           P2="----x-------x---")  # tambourine on 2 and 4
_NWD = bar(K="oxgxoxgxoxgxoxgx",   # [std] the DMX's 16th kick, its three levels
           S="----o-------o---",
           H="--x---x---x---x-")
_NW_TOMS = dict(K="x---x---x-------", S="----o-----------", H="x-x-x-x-x-------", O="-" * 16,
                P1="--------xxxx----", P2="------------xx--")   # the Simmons run: high 9-12, low 13-14 [conv]
NEWWAVE = Style(
    "new wave", 122,
    [Family("synth-pop", 110, 140, 50, "H",
            [_NWA, vary(_NWA, K="x---x---x---x-x-", O="--------------x-"),   # a kick on 15, the open hat at the end
             vary(_NWA, **_NW_TOMS)],
            keys=dict(K=1, S=(2, 5), H=3, O=4, P1=9, P2=8), crash=True, fill_keys=(7, 6),
            lead_role="arp"),   # the 16th arp countermelody ("Just Can't Get Enough"); the style's hook is a riff (S17)
     Family("rock", 110, 140, 50, "H",
            [_NWB, vary(_NWB, K="x-----x-x-x-----"),                   # a kick on 11
             vary(_NWB, S="----o-------gxxo")],                         # the snare's 16ths, a velocity ramp
            keys=dict(K=1, S=2, H=3, O=4, P1=9, P2=8), crash=True),
     Family("compurhythm", 110, 140, 50, "H",
            [_NWC, vary(_NWC, O="--------------x-"),
             vary(_NWC, S="----x-------gxxo")],
            keys=dict(K=1, S=2, H=3, O=4, P1=8, P2=9), crash=True),
     Family("motorik", 110, 140, 50, "H",
            [_NWD, vary(_NWD, O="--------------x-"),
             vary(_NWD, **dict(_NW_TOMS, K="oxgxoxgxoxgx----"))],
            keys=dict(K=1, S=(2, 5), H=3, O=4, P1=9, P2=8), crash=True, fill_keys=(7, 6))],
    [BassTpl("NB1 root pedal", "R-R-R-R-R-R-R-R-", (0, 1, 2, 3)),            # [std] the most common
     BassTpl("NB2 octaves", "R-O-R-O-R-O-R-O-", (0, 1, 2, 3)),
     BassTpl("NB3 sequencer", "RRRRRRRRRRRRRRRR", (0, 3), acc="x---x---x---x---"),   # Moroder, Numan
     BassTpl("NB4 syncopated", "R--R--O-R-5-R--O", (0, 1, 2)),                # [tmpl] Duran
     BassTpl("NB5 sustained", "R-------R-------", (0, 1, 2), dflt="l")],     # ballads
    Harmony(["minor", "dorian", "major", "mixolyd"],
            [Prog("i-VI-III-VII"), Prog("i-VII-VI-VII"), Prog("I-V-vi-IV"), Prog("vi-IV-I-V"), Prog("i-iv"),
             Prog("i", 4)],
            "parallel", ("--x---x---x---x-", "-x-x-x-x-x-x-x-x")),   # parallel triads moving by step [conv]
    Lead("riff", "minor", density=70, grid="16th", bars=2, rest=20, cell=2),   # (S17: the hook; synth-pop arps)
    Sounds("Lurex", "Lurex", bass=["finger bass", "dx bass", "slap"], chords=["brass swell", "fm brass", "ribbon"],
           lead=["soft lead", "combo", "knit pluck"],
           mix={"finger bass": 1.5, "dx bass": 1.5, "slap": 0, "brass swell": -3.5, "fm brass": -6, "ribbon": -2.5,
                "soft lead": -5, "combo": -1, "knit pluck": 1}),
    ["the reference's 'at most 8 %' swing read as none (MPC 50): its unit is unclear",
     "one kick for Linn/DMX and the CR-78 (the CR-78 family plays the Linn kick)",
     "the tom run has two toms (high 9-12, low 13-14), not three",
     "no gated reverb (the snare's long length stands in), no Fairlight, no vocoder"])

# ------------------------------------------------------------------------------------------------------- 3. goth ---
# no published transcriptions: the grids are [tmpl] on cited descriptions (the reference's section 3)
_GOA = bar(K="x-------x-------",   # [std] kick on 1 and 3, snare with rim on 2 and 4, sparse low 8th hats
           S="----x-------x---",
           H="g-g-g-g-g-g-g-g-",
           P1="----x-------x---")  # rim, layered with S
_GOB = bar(K="x-----x-x-----x-",   # [tmpl; the backbeat conv] Cure, Sisters
           S="----o-------o---",
           H="oxoxoxoxoxoxoxox",
           O="--------------x-",
           P1="----x-------x---")  # tambourine doubling S
_GOC = bar(K="x-------x-------",   # [std tom-led groove; tmpl grid] Banshees, Joy Division, Bauhaus
           S="------------x---",
           P1="o--x--x-o--x--x-",  # low tom, 3-3-2
           P2="------x-------x-")  # high tom
_GOD = bar(K="x---x---x---x---",   # [tmpl; the krautrock influence std]
           S="----x-------x---",
           H="x-x-x-x-x-x-x-x-",
           P1="--g---g---g---g-")  # rim or shaker, quiet
_GO_ROLL = "----x---ggxxxxoo"      # the last half bar's 8 snares, a velocity ramp [conv]
GOTH = Style(
    "goth", 118,
    [Family("coldwave", 100, 120, 50, "H",
            [_GOA, vary(_GOA, K="x-------x-----x-"),                    # a kick on 15 at the bar's end
             vary(_GOA, S=_GO_ROLL)],
            keys=dict(K=1, S=2, H=3, O=4, P1=8, P2=9), crash=True,
            lead_role="arp"),   # 8th arps under a dotted delay; the style's line a riff (S17)
     Family("goth rock", 115, 140, 50, "H",
            [_GOB, vary(_GOB, K="x-----x-x-----xx"),
             vary(_GOB, H="oxoxoxox--------", O="-" * 16, P1="--------xxxx----", P2="------------xxxx")],   # toms descend
            keys=dict(K=1, S=2, H=3, O=4, P1=11, P2=9), crash=True, fill_keys=(7, 6)),
     Family("tribal", 100, 140, 50, "",
            [_GOC, vary(_GOC, K="x-------x-----x-"),
             vary(_GOC, S="-" * 16, P1="o--x--x-----xxxx", P2="------x-xxxx----")],   # high 9-12, low 13-16
            keys=dict(K=1, S=2, H=3, O=4, P1=6, P2=7), sig_keep=(6, 7), crash=True),
     Family("motorik", 110, 135, 50, "H",
            [_GOD, vary(_GOD, O="--------------x-"),                    # the open hat on 15, every 4th bar
             vary(_GOD, S=_GO_ROLL)],
            keys=dict(K=1, S=2, H=3, O=4, P1=9, P2=8), crash=True)],
    [BassTpl("GB1 picked 8ths", "R-R-R-R-R-R-R-O-", (0, 1, 3)),               # [conv] the roots, changing on the bar
     BassTpl("GB2 coldwave pulse", "RRORRRORRRORRROR", (0, 3)),               # [std]
     BassTpl("GB3 Hook riff", "R--5--6--5---3-2", (1, 3), leadrest=True),     # [tmpl] the bass as the melody
     BassTpl("GB4 sustained", "R-----------O---", (2,), dflt="l")],           # under the tom groove
    Harmony(["minor", "dorian", "phrygian"],
            [Prog("i-bVII-i-bVII", 2), Prog("i-bVI-bVII-i"), Prog("i-bVII-bVI-bVII"), Prog("i-VI-VII"),
             Prog("i-bVII-bVI-V"), Prog("i-bII-i-bVII"), Prog("i", 8)],
            "fifth", ("", "")),
    Lead("riff", "minor", density=50, grid="8th", bars=2, rest=30, cell=2),   # (S17: the line; coldwave arps)
    Sounds("Crepe", "Crepe", bass=["finger bass", "rubber", "reese"], chords=["ribbon", "dusty pad", "rotor pad"],
           lead=["koto", "soft lead", "glass bell"],
           mix={"finger bass": -3, "rubber": 5, "reese": -4, "ribbon": -14, "dusty pad": -14, "rotor pad": -14.5,
                "koto": 0, "soft lead": -13.5, "glass bell": -11}),
    ["no gated reverb, no flanger (the phaser was cut), no distorted guitar, no picked bass",
     "GB3's 'over static harmony' and the dotted-1/8 delay on the arp are the players' and the FX's (not in the table)"])

# ------------------------------------------------------------------------------------------------------ 4. house ---
_HOA = bar(K="x---x---x---x---",   # [std] the 909 Chicago core
           S="----x-------x---",   # clap
           H="-g-g-g-g-g-g-g-g",   # light 16th ticks
           O="--x---x---x---x-")   # chokes H
_HOB = bar(K="x---x---x---x--g",   # [std per Attack] deep / dusted: a ghost kick pickup
           S="----x-------x---",
           H="-------g-------g",
           O="--x---x---x---x-",   # the 808-style open hat, a short decay
           P1="gxgxgxgxgxgxgxgx")  # shaker, accents on the even steps
_HOC = bar(K="x---x---x---x---",   # [roles std per Attack; the steps tmpl] jacking 707
           S="----x-------x---",
           H="oxgxoxgxoxgxoxgx",
           O="-------x-------x",   # not on every offbeat
           P1="--x---x---x---x-",  # tambourine
           P2="---x------x--x--")  # rim
_HOD = bar(K="x---x---x---x---",   # [tmpl] garage / conga
           S="----x-------x---",   # the 909 snare instead of the clap
           O="--x---x---x---x-",
           P1="---x------x----x",  # conga high (the reference's alternating pair: P1 high, P2 low)
           P2="------x-----x---")
_HO_ROLL = "----x---ggxxxxoo"      # the 16th roll over 9-16, rising [conv]
HOUSE = Style(
    "house", 124,
    [Family("chicago", 118, 128, 56, "KSHOPQ",
            [_HOA, vary(_HOA, K="x---x---x---x-g-"),                    # [std, Attack] a quiet kick on 15
             vary(_HOA, S=_HO_ROLL)],
            keys=dict(K=1, S=5, H=3, O=4, P1=9, P2=8), crash=True, drop=True),
     Family("deep", 110, 125, 72, "KSHOPQ",
            [_HOB, vary(_HOB, K="x---x---x---x-gg"),
             vary(_HOB, S=_HO_ROLL)],
            keys=dict(K=1, S=5, H=3, O=4, P1=9, P2=8), crash=True, drop=True,
            bass=["round sub", "finger bass"], chords=["mellow ep", "dusty pad", "glass pad"]),
     Family("jacking", 118, 128, 57, "KSHOPQ",
            [_HOC, vary(_HOC, K="x---x---x---x-g-"),
             vary(_HOC, S=_HO_ROLL)],
            keys=dict(K=1, S=5, H=3, O=4, P1=11, P2=8), crash=True, drop=True,
            bass=["acid line", "acid", "rat acid"]),
     Family("garage", 118, 130, 56, "KSHOPQ",
            [_HOD, vary(_HOD, K="x---x---x---x-g-"),
             vary(_HOD, K="x---x---x-------", S="----x-----------", P1="------------xx--", P2="--------------xx")],   # fill:
            # a conga run high to low on 13-16 (Jersey has congas, not 909 toms, on keys 7 and 6), the kick off beat 4
            keys=dict(K=1, S=2, H=3, O=4, P1=7, P2=6), crash=True, drop=True, fill_keys=(7, 6),
            bass=["organ bass", "dx bass", "garage sq"], chords=["organ stab", "house stab", "gospel"])],
    [BassTpl("HOB1 offbeat pump", "--R---R---R---R-", (0, 1, 2, 3)),        # [conv] root only, short
     BassTpl("HOB2 octave bounce", "R--O--R-R-O--R-5", (0, 1, 3), dflt="l"),  # [std idea, tmpl steps] the fifth on 16 (the text)
     BassTpl("HOB3 organ bass", "R--R--O--R-7--R-", (0, 3), acc="x---------------"),   # [tmpl] M1 organ / Solid Bass
     BassTpl("HOB4 acid", "RROR-ROR7RRO-R3O", (0, 2), gate="ssts-sstssst-sss", acc="x-----x---x---x-", acid=True),
     BassTpl("HOB5 deep sustained", "R-------------R-", (1,), dflt="l")],   # [std] muted deep lines
    Harmony(["dorian", "minor", "mixolyd"],
            [Prog("i7-IV7", 2), Prog("i7-iv7", 2), Prog("i7-IVmaj7-V9-i7"), Prog("i9-bVII-bVI-bVII"), Prog("i7", 8)],
            "rootless", ("--x-------------", "--x-------x-----")),
    Lead("motif", "dorian", density=25, grid="16th", bars=2, rest=60),   # (oct 0: S17's melody sits over the line)
    Sounds("Jersey", "Jersey syn", bass=["finger bass", "dx bass", "rubber"],
           chords=["house stab", "mellow ep", "organ stab"],
           lead=["soft lead", "acid lead", "marimba"], pump=40,
           mix={"finger bass": -4, "dx bass": -2.5, "rubber": 1, "house stab": 3, "mellow ep": -2.5,
                "organ stab": 3.5, "soft lead": -10.5, "acid lead": -3, "marimba": -2.5, "round sub": -6,
                "dusty pad": 2.5, "glass pad": 2, "acid line": 4.15, "acid": 0, "rat acid": 5, "organ bass": 0,
                "garage sq": 2.5, "gospel": -5}),
    ["deep's 70-80 % swing (Attack's) is past GR_SWING's 75 % top: 72 here",
     "one kick: the deep family's 808-ish kick plays the 909 kick",
     "the garage congas are one model at two pitches (keys 7 and 6), not a pair",
     "the master PUMP is the project's (every scene): recorded, not applied",
     "HOB3's b7 sits on step 12, its last root on 15 (the reference's 'R--R--O--R-b7-R-' read by character position)",
     "the 707 samples, M1 piano/organ and the vocal are not on the FM-1"])

# ----------------------------------------------------------------------------------------------------- 5. trance ---
_TRA = bar(K="x---x---x---x---",   # [std] uplifting
           S="----x-------x---",   # clap
           H="g-g-g-g-g-g-g-g-",
           O="--x---x---x---x-",   # the offbeat "tss"
           P1="ggxgggxgggxgggxg")  # shaker
_TRB = bar(K="x---x---x---x---",   # [std] classic 909
           S="----x-------x---",
           H="xgx-xgx-xgx-xgx-",
           O="--x---x---x---x-",
           P1="--x---x---x---x-")  # the ride under the open hat
_TRC = bar(K="x---x---x---x---",   # [conv] driving / tech
           S="----x-------x---",
           H="-gg--gg--gg--gg-",
           O="--x---x---x---x-",
           P1="---g------g---g-")  # rim or tom ghosts
_TRD = bar(S="x---x---x---x---")   # [std arrangement, conv roll] the build: quarters, then 8ths, then 16ths rising
_TR_FILL = dict(K="x---x---x-------", S="----x-------x-xx", P2="------------xxxx")   # the reference's fill [conv]
TRANCE = Style(
    "trance", 138,
    [Family("uplifting", 134, 140, 50, "HO",
            [_TRA, vary(_TRA, O="--x---x---x-----"),                   # every 4th bar, no open hat on 15
             vary(_TRA, **_TR_FILL)],
            keys=dict(K=1, S=5, H=3, O=4, P1=9, P2=2), crash=True),
     Family("classic", 130, 140, 50, "HO",
            [_TRB, vary(_TRB, O="--x---x---x-----"), vary(_TRB, **_TR_FILL)],
            keys=dict(K=1, S=(5, 2), H=3, O=4, P1=11, P2=2), crash=True, needs_acid=True,
            bass=["acid line", "rat acid", "devilfish"], lead=["acid lead", "squelch"], lead_role="303"),
     Family("driving", 130, 140, 50, "HO",
            [_TRC, vary(_TRC, O="--x---x---x-----"), vary(_TRC, **_TR_FILL)],
            keys=dict(K=1, S=5, H=3, O=4, P1=8, P2=2), crash=True),
     Family("build", 130, 140, 50, "",
            [_TRD, vary(_TRD, S="x-x-x-x-x-x-x-x-"),
             bar(S="gggxxxxxxxxxoooo", roll=("S", 2, "------------rrrr"))],   # 16ths 40 -> 127, the last bar 32nds
            keys=dict(K=1, S=(5, 2), H=3, O=4, P1=9, P2=2), crash=True, pin_only=True, var=(2, 2))],
    [BassTpl("TRB1 rolling", "-RRR-RRR-RRR-RRR", (0, 2)),                   # [std] the uplifting standard, ~50 % gate
     BassTpl("TRB2 offbeat", "--R---R---R---?-", (0, 1, 2)),                # [std] the octave on 15 sometimes
     BassTpl("TRB3 galloping", "--RR--RR--RR--RO", (0, 2)),                 # [conv]
     BassTpl("TRB4 acid", "R-RO-R-357-R-OR-", (1,), gate="s-ts-s-tts-s-ts-", acc="x----x--x----x--", acid=True)],
    Harmony(["minor", "phrygian", "major"],
            [Prog("i-VI-III-VII"), Prog("VI-III-VII-i"), Prog("i-VII-VI-VII"), Prog("i-VI-VII-i"), Prog("i-iv-VI-VII"),
             Prog("i-VII-VI-V")],
            "close", ("--x---x---x---x-", "xxxxxxxxxxxxxxxx")),
    Lead("arp", "minor", density=90, grid="16th", bars=1, rest=10, cell=1),
    Sounds("Chiffon", "Chiffon syn", bass=["pumped sub"], chords=["supersaw", "house stab", "ribbon"],
           lead=["knit pluck", "rayon", "koto"], pump=65,
           mix={"pumped sub": -0.5, "supersaw": 7.5, "house stab": -0.5, "ribbon": 3, "knit pluck": -0.5,
                "rayon": -5.5, "koto": 0, "acid line": 0.4, "rat acid": 0.5, "devilfish": 3, "acid lead": -3,
                "squelch": -1}),
    ["the rolling bass's mandatory pump is the master PUMP, the project's: recorded (65 %), not applied (owner); the bass's"
     " own pump instead (Task 11: the pumped sub preset, its LT_PUMP on the kit's kick, pump source 11)",
     "the build (TR-D) is a family only a pin plays: a seed never picks a kickless scene",
     "risers and filter sweeps need automation over 8-16 bars: not in the table",
     "the supersaw pad holds 5 unison voices (the reference's polyphony cap), not the JP-8000's 7",
     "the bass pool is the pumped sub alone (Task 16p): the rolling bass's pump is that preset's (LT_PUMP), no other has it;"
     " the pads dusty pad and glass pad stay 8-11 dB under the supersaw's level at their volume's cap: not in the pool"])

# ----------------------------------------------------------------------------------------------------- 6. techno ---
_TEA = bar(K="x---x---x---x---",   # [std] Detroit 909
           S="----x-------x---",   # clap
           H="g-g-g-g-g-g-g-g-",
           O="--x---x---x---x-",
           P1="--g---g---g---g-")  # ride
_TEB = bar(K="x---x---x---x---",   # [std] Jeff Mills rolling 909
           S="----g-------g---",   # clap, quiet
           H="oggoggogoggoggog",
           O="--x---x---x---x-",
           P1="------x---x--x--")  # low-mid tom, 3+3+2 [conv]
_TEC = bar(K="x---x---x---x---",   # [std kick, rumble, ride; conv grid] Berlin
           S="----g-------g---",
           H="g-g-g-g-g-g-g-g-",
           O="--x---x---x---x-",
           P1="-gg--gg--gg--gg-",  # rumble
           P2="x-g-x-g-x-g-x-g-")  # ride
_TED = bar(K="x---x---x---x---",   # [std sparseness; conv grid] minimal
           S="---x------x--x--",   # a rim click
           H="--x---x-----x-x-",
           O="----------x-----",
           P1="-x-----x--x-----")  # conga or clave, tuned
TECHNO = Style(
    "techno", 128,
    [Family("detroit", 120, 135, 52, "HOPQ",
            [_TEA, vary(_TEA, K="x---x---x---x--x"),                   # bar 4 of 4: a kick on 16
             vary(_TEA, S="----x---xxxxoooo")],                         # [conv] the fill
            keys=dict(K=1, S=5, H=3, O=4, P1=11, P2=8), sig_keep=(7, 8), drop=True),
     Family("rolling", 125, 138, 52, "HOPQ",
            [_TEB, vary(_TEB, S="----g-------g--x"),                   # a clap on 16
             vary(_TEB, S="----g---xxxxoooo")],
            keys=dict(K=1, S=5, H=3, O=4, P1=6, P2=8), sig_keep=(7, 8), drop=True),
     Family("berlin", 128, 138, 50, "HOPQ",
            [_TEC, vary(_TEC, O="--x---x---x---xx"),                   # an open hat on 16
             vary(_TEC, S="----g---xxxxoooo")],
            keys=dict(K=1, S=5, H=3, O=4, P1=7, P2=11), sig_keep=(7, 8), drop=True, lead_role="none",
            bass=["round sub", "reese", "pumped sub"]),
     Family("minimal", 122, 128, 56, "HOPQ",
            [_TED, vary(_TED, K="x---x---x---x--x"), vary(_TED, S="---x----xxxxoooo")],
            keys=dict(K=1, S=8, H=3, O=4, P1=9, P2=11), sig_keep=(7, 8), drop=True, needs_acid=True,
            bass=["acid line", "dub acid", "rat acid"], lead=["marimba", "glass bell", "toy keys"], lead_role="303")],
    [BassTpl("TEB1 offbeat root", "--R---R---R---R-", (0, 2)),              # [conv] octave up in bar 4: the player's
     BassTpl("TEB2 rolling", "-RRR-RRR-RRR-RRR", (1, 2)),                   # [conv] never on a kick step
     BassTpl("TEB3 Detroit", "R--O--R---?--R--", (0, 1), dflt="l", acc="x---------------"),   # root octave root b7/5 root
     BassTpl("TEB4 303", "RR-ORR3-RO-7R-5R", (3,), gate="st-ssts-ts-ss-ss", acc="x-----x--x------", acid=True),
     BassTpl("TEB5 sub drone", "R---------------", (2, 3), dflt="l")],     # [conv] dub
    Harmony(["minor", "dorian", "phrygian"],
            [Prog("i7-bvii7-bvi7", 1, (0, 1)), Prog("i7-iv7", 2, (0, 1)), Prog("i7", 8, (2, 3))],
            "parallel", ("x--x--x-x--x--x-", "--x--x----x--x--")),
    Lead("riff", "penta min", density=50, grid="16th", bars=2, rest=40),
    Sounds("Kevlar", "Kevlar syn", bass=["round sub", "reese", "dx bass"],
           chords=["house stab", "dusty pad", "organ stab"],
           lead=["glass bell", "temple bell", "soft lead"], pump=40,
           mix={"round sub": 2.5, "reese": 5, "dx bass": 3.5, "house stab": 0.5, "dusty pad": 1, "organ stab": 3,
                "glass bell": -5.5, "temple bell": 1, "soft lead": -9, "pumped sub": 2, "acid line": 4.15,
                "dub acid": 4, "rat acid": 3, "marimba": -2.5, "toy keys": -1.5}),
    ["Detroit's chord memory moves one m7 shape in parallel: bVII7 and bVI7 are m7 (not the scale's)",
     "the rumble is a kit key (a long low kick), not the send chain (unverified)",
     "Berlin's chords are 'none, or one stab': the progression is a held i7 the chords player may thin to nothing",
     "dub's delay and Mirage strings: not in the table"])

STYLES = [HIPHOP, NEWWAVE, GOTH, HOUSE, TRANCE, TECHNO]

# the signature rhythm track (sig SIG1; the owner 2026-11-24): in Deep Hauser (Fiber Art) and BeatNick (PhotoSynthesis),
# the build's one pack (tools/packs.py sig_pack), a scene's percussion lanes P1 and P2 play the pack's kit on track 5, by
# the role of the style kit's key the lane plays: kit key -> the pack kit's key 1..8 (tools/packs.py VARIANTS). The kick,
# backbeat, hats and crash stay on track 1 (lanes K, S, H, O and the crash), and so do the fill bar's toms (fill_keys), a
# P lane on any other key (trance's snare on 2) and a family's sig_keep (trap and drill's 808 and ticks on 6 and 7, goth
# tribal's toms, techno's rumble and rim on 7 and 8). tools/gen_styles.py makes the table (style.h STYLE_SIG) and its
# words (--sig)
SIG_ROLES = {"photo": {8: 2, 9: 6, 11: 4, 6: 3, 7: 5},   # rim: the leaf shutter; shaker or tambourine: the motor winder;
                                                          # cowbell: the flashbulb; toms: the speedlight, the thumb lever
             "fiber": {8: 7, 9: 4, 11: 8, 6: 5, 7: 6}}   # rim: knit A (wood); shaker or tambourine: snip B; cowbell: knit
                                                          # B (metal); toms: punch A, punch B
SIG_ROLE_NAME = {6: "tom", 7: "tom", 8: "rim", 9: "shaker or tambourine", 11: "cowbell or bell"}


SONG_ENGINES = ("knit", "rayon", "bellows", "cane", "acid")   # the engines every song build has (no Jacquard, no Voile)

# The fugue's consort (fugue plan Task 9b, Q7: the wind/organ consort as the default voices): soprano, alto, tenor, bass
# (tracks 1-4: the fugue's voice t & 3), each a preset and its fallbacks in order. tools/gen_styles.py resolves them per
# build (styles.h FUGUE_SND): each voice the first name the build has that no earlier voice took; every name a preset
# every song build has on knit, rayon, bellows or cane (no Jacquard, no Voile: S11; no acid) at its own octave (0: the
# fugue's registers, fugue.h soprano 60-81 .. bass 36-60, are the notes it sounds, so no bass preset's -2), else the
# build stops, as it does when a voice finds none (no silent fallback). Task 10 (the checkpoint renders, tools/
# render_fugue.sh) retuned it: every voice a poly preset with no glide (Task 9b's flute stop and reed lead are legato
# with glide 8, so each note of the line slid 8 ms from the last one's pitch, the release still sounding over the
# gap: app/dsp/synth.c), and the four within 3 dB of each other, each voice alone at the defaults (Task 9b's spread
# 6.4 dB, the bellows bass the quietest; these 1.5 dB). Two winds over two organs, each a different engine or rank:
#   soprano  brass swell: knit's soft brass, a 54 ms rise (amp attack 55), round (no tape); the line on top is the
#            plainest one, so the inner voices' colours show under it (fallback ribbon)
#   alto     fm brass: rayon's FM brass, brighter and edgier (a 37 ms rise), the other engine, so the alto never merges
#            with the soprano's brass an octave or less above it (fallback the transistor combo's reedy bars)
#   tenor    harmonium: the theatre ranks, darker (lp 88) and through worn tape, a slow wheeze: a reed organ's tone in
#            the middle, rounder than the brasses (fallback the rotor pad)
#   bass     combo: the transistor combo's reedy bars, an attack at once and full sustain: bright upper partials carry a
#            moving bass line's pitch on a small speaker down to C2 (the plan's risk 11); Task 9b's bellows drawbars sat
#            3 dB under the others (fallback bellows, then church)
# The choice itself is the owner's at Task 10's listening (checkpoint 1).
FUGUE_CONSORT = (("brass swell", "ribbon"), ("fm brass", "combo"), ("harmonium", "rotor pad"),
                 ("combo", "bellows", "church"))


def sound_names():
    """every preset a style names (every pool's members)"""
    out = set()
    for s in STYLES:
        for chain in (s.sounds.bass, s.sounds.chords, s.sounds.lead):
            out |= set(chain)
        for f in s.families:
            for chain in (f.bass, f.chords, f.lead):
                out |= set(chain or [])
    return out


for _s in STYLES:                                         # (the shape the tables take)
    assert len(_s.families) <= 4 and len(_s.bass) <= 5 and len(_s.harmony.progs) <= 10, _s.name
    for _f in _s.families:
        assert len(_f.bars) == 3 and 40 <= _f.bpm_lo <= _f.bpm_hi <= 255 and 50 <= _f.swing <= 75, (_s.name, _f.name)
        assert set(_f.keys) == set(LANES), (_s.name, _f.name)
    for _t in _s.bass:
        assert len(_t.notes) == 16 and set(_t.notes) <= set(DEG) | {"-"}, _t.name
        assert _t.gate is None or (len(_t.gate) == 16 and all((g == "-") == (n == "-") for g, n in zip(_t.gate, _t.notes))), _t.name
    for _p in _s.harmony.progs:
        assert 1 <= len(prog_chords(_p)) <= 4 and _p.bars in (1, 2, 4, 8), _p.chords
