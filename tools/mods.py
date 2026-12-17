#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The build-time modules (docs/superpowers/specs/2026-11-02-product-line-design.md M2; the song machine plan): the
single source of which modules a build carries. A build's manifest sets them in its env, as LOOM_PACKS (tools/packs.py):
  LOOM_MODS       a comma list of module names (MODS); unset: every module (Loom-Roman Edition); empty: none
  LOOM_SONG_LIVE  1: the song machine offered (its mode, players and presets reachable); 0 (the default): held back, no
                  route reaches it (G6: only working features exposed)
  LOOM_FUGUE_LIVE 1: the fugue machine offered (needs LOOM_SONG_LIVE=1: its routes ride the song machine's; and fugue
                  in LOOM_MODS); 0 (the default): held back, no route reaches it (the fugue plan's Gating: only
                  Task 16's package env sets it)
  LOOM_FUGUE_LEAN 1 (the default): the fugue's full cycle; 0: the fugue plan's cut 3 (its Fit table: no dominant pedal,
                  Task 8 no S16 inversion), the owner's call per build (a manifest's env)
  LOOM_FUGUE_BAKE 1 (the default): BAKE FUGUE, the four voices' recorder (fugue Task 13); 0: the fugue plan's cut 2 (no
                  BAKE FUGUE row, the recorder's one-track path only), the owner's call per build
  LOOM_FUGUE_PIC  1 (the default): the fugue player's picture (fugue Task 14); 0: the fugue plan's cut 1 (pre-approved,
                  Q9: the player page its title and values only, as before Task 14)
The modules:
  jacquard  the wavetable engine (EG_JACQUARD 2, ~20 KB: 18,432 B its tables): in every build since up R1 (OWNER 2026-12-15;
            out of BeatNick and Deep Hauser from S11, 2026-11-07, until then). Absent, a stored 2 (a project, a user preset, a CC) loads as knit
            (synth.h eg_absent), its presets are not generated, the picker never offers it
  song      the song machine (from the song machine plan's Task 3 on)
  voile     the Braids voice engine (EG_VOILE 5, ~9 KB): in every build since up R1 (OWNER 2026-12-15; out of BeatNick
            and Deep Hauser from 2026-11-08 until then, the song machine's room). Absent, as jacquard: a stored 5 loads as knit (synth.h eg_absent), no presets, not offered
  largetype Setup > SEL > LARGE TYPE (~11 KB of layout, and its faces, 15.8 KB of the resource region): out of
            every build (owner, 2026-11-08, 2026-12-08, 2026-12-15). Absent, the setting is not offered and a saved "large" draws
            as normal; the room it leaves in the resource region takes the B, M and L faces out of the image
            (gen_mods.py LFONT_RES, tools/gen_font.py RES_FACES, tools/gen_res.py LFS1)
  fugue     the fugue machine (the fugue plan, round 2; from its Task 1: the codec's sub-kind 7 and the scene byte). It
            requires song (its pure core links song.c), so a list naming fugue without song stops the build. Absent, or
            held back: a stored sub-kind 7 record and a stored player 13 read as none / OFF, the fugue mode as compose
tools/gen_mods.py writes the flags as mods.h (MOD_JACQUARD, MOD_SONG, MOD_VOILE, MOD_LARGETYPE, MOD_FUGUE, LFONT_RES,
SONG_LIVE, FUGUE_LIVE).
  mods.py has MOD [MANIFEST]   exit 0 when the build (its manifest's env; none: this environment) carries MOD
                               (tests/run_tests.sh: a scenario's "# needs: MOD" line)
Stdlib only."""
import os
import sys
from pathlib import Path

MODS = ("jacquard", "song", "voile", "largetype", "fugue")   # (append only)
NEEDS = {"fugue": "song"}                                    # a module and the one it requires


def parse(v):
    """LOOM_MODS's value (None: unset) as the modules it names, in MODS order; SystemExit on a name that is not one, or a
    module without the one it requires (NEEDS)"""
    if v is None:
        return list(MODS)
    names = [n.strip() for n in v.split(",") if n.strip()]
    bad = [n for n in names if n not in MODS]
    if bad:
        raise SystemExit(f"LOOM_MODS: no module {bad[0]!r} (the modules: {', '.join(MODS)})")
    for m, need in NEEDS.items():
        if m in names and need not in names:
            raise SystemExit(f"LOOM_MODS: the {m} module requires {need} ({v!r})")
    return [m for m in MODS if m in names]


def selected():
    """the modules this build carries, in MODS order (env LOOM_MODS)"""
    return parse(os.environ.get("LOOM_MODS"))


def song_live():
    """the song machine offered (env LOOM_SONG_LIVE, default "0": held back until the owner's listening)"""
    v = os.environ.get("LOOM_SONG_LIVE", "0")
    if v not in ("0", "1"):
        raise SystemExit(f"LOOM_SONG_LIVE: 0 or 1, not {v!r}")
    return v == "1"


def fugue_live():
    """the fugue machine offered (env LOOM_FUGUE_LIVE, default "0": held back until it works and the owner has heard it);
    SystemExit on a value not 0 or 1, or 1 without LOOM_SONG_LIVE=1, or 1 in a build without the fugue module (a
    FUGUE_LIVE 1 beside MOD_FUGUE 0 would switch on an '#if FUGUE_LIVE' alone: fugue T1 fix 1)"""
    v = os.environ.get("LOOM_FUGUE_LIVE", "0")
    if v not in ("0", "1"):
        raise SystemExit(f"LOOM_FUGUE_LIVE: 0 or 1, not {v!r}")
    if v == "1" and not song_live():
        raise SystemExit("LOOM_FUGUE_LIVE=1 needs LOOM_SONG_LIVE=1 (the fugue's routes ride the song machine's)")
    if v == "1" and "fugue" not in selected():
        raise SystemExit("LOOM_FUGUE_LIVE=1 needs the fugue module (LOOM_MODS names no fugue)")
    return v == "1"


def fugue_lean():
    """the fugue's cut 3 not taken (env LOOM_FUGUE_LEAN, default "1": the dominant pedal and, Task 8, the S16 inversion
    built); SystemExit on a value not 0 or 1"""
    v = os.environ.get("LOOM_FUGUE_LEAN", "1")
    if v not in ("0", "1"):
        raise SystemExit(f"LOOM_FUGUE_LEAN: 0 or 1, not {v!r}")
    return v == "1"


def fugue_bake():
    """BAKE FUGUE built (env LOOM_FUGUE_BAKE, default "1"; fugue Task 13, the plan's cut 2 when 0); SystemExit on a value
    not 0 or 1"""
    v = os.environ.get("LOOM_FUGUE_BAKE", "1")
    if v not in ("0", "1"):
        raise SystemExit(f"LOOM_FUGUE_BAKE: 0 or 1, not {v!r}")
    return v == "1"


def fugue_pic():
    """the fugue player's picture built (env LOOM_FUGUE_PIC, default "1"; fugue Task 14, the plan's cut 1 when 0);
    SystemExit on a value not 0 or 1"""
    v = os.environ.get("LOOM_FUGUE_PIC", "1")
    if v not in ("0", "1"):
        raise SystemExit(f"LOOM_FUGUE_PIC: 0 or 1, not {v!r}")
    return v == "1"


def manifest_selected(path):
    """the modules a manifest (builds/X.toml) carries: its env's LOOM_MODS (none there: every module)"""
    import tomllib
    env = tomllib.loads(Path(path).read_text()).get("env", [])
    v = [e.split("=", 1)[1] for e in env if e.startswith("LOOM_MODS=")]
    return parse(v[-1] if v else None)


def fonts_in_res(sel=None):
    """the B, M and L faces in the resource region, not the image: a build without large type (its faces' 15.8 KB of
    the region are then free; with them, the region has no room: tools/gen_res.py checks)"""
    return "largetype" not in (selected() if sel is None else sel)


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) in (2, 3) and a[0] == "has":
        if a[1] not in MODS:
            raise SystemExit(f"mods.py has: no module {a[1]!r}")
        sys.exit(0 if a[1] in (manifest_selected(a[2]) if len(a) == 3 and a[2] else selected()) else 1)
    raise SystemExit("mods.py has MOD [MANIFEST]")

