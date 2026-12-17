"""The build-time modules (tools/mods.py, tools/gen_mods.py: env LOOM_MODS, LOOM_SONG_LIVE, LOOM_FUGUE_LIVE) and the
manifests that choose them (song machine Task 1: Jacquard out of BeatNick and Deep Hauser, owner decision S11; fugue Task 1:
the fugue module, which requires song, held back by LOOM_FUGUE_LIVE). Stdlib only.
  python3 -I tests/host/mods_test.py"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "base" / "tools"))
import mods  # noqa: E402
import build  # noqa: E402

VARS = ("LOOM_MODS", "LOOM_SONG_LIVE", "LOOM_FUGUE_LIVE", "LOOM_FUGUE_LEAN", "LOOM_FUGUE_BAKE", "LOOM_FUGUE_PIC")


def gen_mods(env_over):
    """tools/gen_mods.py with LOOM_MODS / LOOM_SONG_LIVE / LOOM_FUGUE_LIVE as env_over has them (absent: unset): (exit status, header)"""
    d = Path(tempfile.mkdtemp())
    env = {k: v for k, v in os.environ.items() if k not in VARS}
    env.update(env_over)
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_mods.py"), str(d / "mods.h")], env=env,
                       capture_output=True, text=True)
    return r.returncode, (d / "mods.h").read_text() if (d / "mods.h").exists() else ""


def define(text, name):
    m = re.search(rf"^#define {name} (\d+)$", text, re.M)
    assert m, (name, text)
    return int(m.group(1))


def t_mods_env():
    rc, h = gen_mods({})                                    # unset: every module (the Loom-Roman Edition)
    assert rc == 0 and define(h, "MOD_JACQUARD") == 1 and define(h, "MOD_SONG") == 1, h
    rc, h = gen_mods({"LOOM_MODS": "jacquard"})             # Algol (song from Task 18)
    assert rc == 0 and define(h, "MOD_JACQUARD") == 1 and define(h, "MOD_SONG") == 0, h
    rc, h = gen_mods({"LOOM_MODS": ""})                     # empty: none (BeatNick, Deep Hauser until Task 19)
    assert rc == 0 and define(h, "MOD_JACQUARD") == 0 and define(h, "MOD_SONG") == 0, h
    rc, h = gen_mods({"LOOM_MODS": "lace"})                 # an unknown module: the build stops
    assert rc != 0 and not h, (rc, h)
    assert mods.MODS == ("jacquard", "song", "voile", "largetype", "fugue")   # (fugue Task 1: appended)
    rc, h = gen_mods({})                                    # Task 6b: every module, the faces in the image
    assert define(h, "MOD_VOILE") == 1 and define(h, "MOD_LARGETYPE") == 1 and define(h, "LFONT_RES") == 0, h
    rc, h = gen_mods({"LOOM_MODS": "jacquard,voile,largetype"})   # (a manifest may still name large type: the faces in the image)
    assert define(h, "MOD_VOILE") == 1 and define(h, "MOD_LARGETYPE") == 1 and define(h, "LFONT_RES") == 0, h
    rc, h = gen_mods({"LOOM_MODS": "jacquard,voile,song,fugue"})  # Algol since up U15b: Voile kept, large type out
    assert define(h, "MOD_VOILE") == 1 and define(h, "MOD_LARGETYPE") == 0 and define(h, "LFONT_RES") == 1, h
    rc, h = gen_mods({"LOOM_MODS": "song"})                 # BeatNick, Deep Hauser: neither; B, M and L in the region
    assert define(h, "MOD_VOILE") == 0 and define(h, "MOD_LARGETYPE") == 0 and define(h, "LFONT_RES") == 1, h


def t_song_live_env():
    rc, h = gen_mods({})                                    # unset: held back (G6: only working features exposed)
    assert rc == 0 and define(h, "SONG_LIVE") == 0, h
    rc, h = gen_mods({"LOOM_SONG_LIVE": "1"})
    assert rc == 0 and define(h, "SONG_LIVE") == 1, h
    rc, h = gen_mods({"LOOM_SONG_LIVE": "2"})
    assert rc != 0, h


def t_fugue_requires_song():
    """fugue Task 1: the fugue module needs the song module (its pure core links song.c: sg_rng, the scale masks); a list
    naming fugue without song stops the build, as an unknown name does"""
    for v in ("fugue", "jacquard,fugue", "fugue,largetype"):
        rc, h = gen_mods({"LOOM_MODS": v})
        assert rc != 0 and not h, (v, rc, h)
        try:
            mods.parse(v)
        except SystemExit as e:
            assert "song" in str(e), e
        else:
            raise AssertionError(v)
    rc, h = gen_mods({"LOOM_MODS": "song,fugue"})
    assert rc == 0 and define(h, "MOD_FUGUE") == 1 and define(h, "MOD_SONG") == 1, h
    rc, h = gen_mods({"LOOM_MODS": "fugue,song"})            # (order free: MODS order out)
    assert rc == 0 and define(h, "MOD_FUGUE") == 1, h
    assert mods.parse("fugue,song") == ["song", "fugue"]
    rc, h = gen_mods({"LOOM_MODS": "song"})                 # Deep Hauser, BeatNick: no fugue
    assert rc == 0 and define(h, "MOD_FUGUE") == 0, h
    rc, h = gen_mods({"LOOM_MODS": ""})
    assert rc == 0 and define(h, "MOD_FUGUE") == 0, h


def t_fugue_live_env():
    rc, h = gen_mods({})                                    # unset: held back (G6), the module in (every module)
    assert rc == 0 and define(h, "FUGUE_LIVE") == 0 and define(h, "MOD_FUGUE") == 1, h
    rc, h = gen_mods({"LOOM_MODS": "song,fugue", "LOOM_SONG_LIVE": "1"})
    assert rc == 0 and define(h, "FUGUE_LIVE") == 0, h
    rc, h = gen_mods({"LOOM_MODS": "song,fugue", "LOOM_SONG_LIVE": "1", "LOOM_FUGUE_LIVE": "1"})
    assert rc == 0 and define(h, "FUGUE_LIVE") == 1 and define(h, "SONG_LIVE") == 1, h
    rc, h = gen_mods({"LOOM_SONG_LIVE": "1", "LOOM_FUGUE_LIVE": "0"})
    assert rc == 0 and define(h, "FUGUE_LIVE") == 0, h
    for bad in ("2", "yes", ""):
        rc, h = gen_mods({"LOOM_SONG_LIVE": "1", "LOOM_FUGUE_LIVE": bad})
        assert rc != 0 and not h, (bad, rc, h)


def t_fugue_lean_env():
    """LOOM_FUGUE_LEAN (fugue Task 7, the plan's cut 3): unset or 1 -> MOD_FUGUE_LEAN 1; 0 -> 0; any other value stops the
    build"""
    rc, h = gen_mods({})
    assert rc == 0 and define(h, "MOD_FUGUE_LEAN") == 1, h
    rc, h = gen_mods({"LOOM_FUGUE_LEAN": "1"})
    assert rc == 0 and define(h, "MOD_FUGUE_LEAN") == 1, h
    rc, h = gen_mods({"LOOM_MODS": "song,fugue", "LOOM_FUGUE_LEAN": "0"})
    assert rc == 0 and define(h, "MOD_FUGUE_LEAN") == 0, h
    for bad in ("2", "yes", ""):
        rc, h = gen_mods({"LOOM_FUGUE_LEAN": bad})
        assert rc != 0, (bad, h)


def t_fugue_bake_env():
    """LOOM_FUGUE_BAKE (fugue Task 13, the plan's cut 2): unset or 1 -> MOD_FUGUE_BAKE 1; 0 -> 0; any other value stops the
    build"""
    rc, h = gen_mods({})
    assert rc == 0 and define(h, "MOD_FUGUE_BAKE") == 1, h
    rc, h = gen_mods({"LOOM_MODS": "song,fugue", "LOOM_FUGUE_BAKE": "0"})
    assert rc == 0 and define(h, "MOD_FUGUE_BAKE") == 0, h
    for bad in ("2", "yes", ""):
        rc, h = gen_mods({"LOOM_FUGUE_BAKE": bad})
        assert rc != 0, (bad, h)


def t_fugue_pic_env():
    """LOOM_FUGUE_PIC (fugue Task 14, the plan's cut 1): unset or 1 -> MOD_FUGUE_PIC 1; 0 -> 0; any other value stops the
    build"""
    rc, h = gen_mods({})
    assert rc == 0 and define(h, "MOD_FUGUE_PIC") == 1, h
    rc, h = gen_mods({"LOOM_MODS": "song,fugue", "LOOM_FUGUE_PIC": "0"})
    assert rc == 0 and define(h, "MOD_FUGUE_PIC") == 0, h
    for bad in ("2", "yes", ""):
        rc, h = gen_mods({"LOOM_FUGUE_PIC": bad})
        assert rc != 0, (bad, h)


def t_fugue_live_needs_song_live():
    """LOOM_FUGUE_LIVE=1 without LOOM_SONG_LIVE=1 stops the build: the fugue's routes ride the song machine's"""
    for over in ({"LOOM_FUGUE_LIVE": "1"}, {"LOOM_FUGUE_LIVE": "1", "LOOM_SONG_LIVE": "0"},
                 {"LOOM_MODS": "song,fugue", "LOOM_FUGUE_LIVE": "1"}):
        rc, h = gen_mods(over)
        assert rc != 0 and not h, (over, rc, h)


def t_fugue_live_needs_module():
    """LOOM_FUGUE_LIVE=1 in a build without the fugue module stops the build (fugue T1 fix 1): a FUGUE_LIVE 1 beside
    MOD_FUGUE 0 would switch on a later '#if FUGUE_LIVE' alone in a module-less build"""
    for mods_v in ("song", "jacquard,song,largetype", ""):
        rc, h = gen_mods({"LOOM_MODS": mods_v, "LOOM_SONG_LIVE": "1", "LOOM_FUGUE_LIVE": "1"})
        assert rc != 0 and not h, (mods_v, rc, h)
    rc, h = gen_mods({"LOOM_MODS": "song", "LOOM_SONG_LIVE": "1", "LOOM_FUGUE_LIVE": "0"})   # (held: no module, 0)
    assert rc == 0 and define(h, "MOD_FUGUE") == 0 and define(h, "FUGUE_LIVE") == 0, h


def manifest_mods(b):
    """a build's LOOM_MODS as its manifest sets it (None: unset, every module)"""
    base = build.read_conf(ROOT / "app" / "fm1.toml")
    e = build.merge_manifest(base, ROOT / "builds" / f"{b}.toml").get("env", [])
    v = [s.split("=", 1)[1] for s in e if s.startswith("LOOM_MODS=")]
    return v[0] if v else None


def t_manifests_mods():
    # up R1: Jacquard and Voile in every build, BeatNick and Deep
    # Hauser too (S11, 2026-11-07, and Task 6b, 2026-11-08, had left them out of those two)
    for b in ("algol", "beatnick", "deephauser"):
        assert mods.manifest_selected(ROOT / "builds" / f"{b}.toml") == ["jacquard", "song", "voile", "fugue"], b
    # up U15b (OWNER 2026-12-08): Algol = Jacquard, Voile, the song machine and the fugue machine; large type out of
    # every build (Algol, Loom-Roman; BeatNick and Deep Hauser never had it)
    for b in ("algol", "beatnick", "deephauser", "loom-roman"):
        assert "largetype" not in mods.manifest_selected(ROOT / "builds" / f"{b}.toml"), b
    # Task 18: the song machine in Deep Hauser for the demo (owner 2026-11-07); BeatNick after the demo (ps P1, ruling C2: held
    # back, LOOM_SONG_LIVE default 0, as Deep Hauser's); the fugue, fugue Task 16; Algol since up U15b
    assert "../tools/gen_mods.py {gen}/mods.h" in build.read_conf(ROOT / "app" / "fm1.toml")["gen"]


def manifest_env(b):
    base = build.read_conf(ROOT / "app" / "fm1.toml")
    return build.merge_manifest(base, ROOT / "builds" / f"{b}.toml").get("env", [])


def t_manifests_fugue_hidden():
    """fugue Task 16 (was t_manifests_no_fugue, Task 1): Deep Hauser and BeatNick carry the fugue module,
    held back: no manifest sets LOOM_FUGUE_LIVE (G6: the live flag travels in the demo package's env, ps ruling C2), so
    their builds compile the module with FUGUE_LIVE 0; Algol too since up U15b (OWNER 2026-12-08), held back the same
    way (no manifest sets LOOM_SONG_LIVE either). The behaviour held back (no fugue mode, no player 13, the CC refused)
    is tests/scenarios/fg_heldback.xy's (# needs: fugue), run in those builds' matrix runs"""
    for b in ("algol", "beatnick", "deephauser"):
        assert "fugue" in mods.manifest_selected(ROOT / "builds" / f"{b}.toml"), b
    for b in ("algol", "beatnick", "deephauser", "loom-roman"):
        assert not [e for e in manifest_env(b) if e.startswith(("LOOM_FUGUE_LIVE=", "LOOM_SONG_LIVE="))], (b, manifest_env(b))
    for b in ("algol", "beatnick", "deephauser"):           # (the generated mods.h of the manifest's own LOOM_MODS)
        rc, h = gen_mods(dict(e.split("=", 1) for e in manifest_env(b) if e.startswith("LOOM_MODS=")))
        assert rc == 0 and define(h, "MOD_FUGUE") == 1 and define(h, "FUGUE_LIVE") == 0, (b, h)
        assert define(h, "MOD_SONG") == 1 and define(h, "SONG_LIVE") == 0, (b, h)
    held = ROOT / "tests" / "scenarios" / "fg_heldback.xy"
    assert held.read_text().splitlines()[0] == "# needs: fugue", "fg_heldback.xy runs in the fugue-carrying builds"


def t_lr_everything_but_largetype():
    """(report only) the Loom-Roman Edition carries every module but large type (OWNER 2026-12-08, up U15b: its list
    names MODS less largetype, so a module appended to MODS must be added to builds/loom-roman.toml or this fails), the
    song and fugue machines among them, held back; the default build (no manifest) keeps every module, large type too"""
    assert mods.manifest_selected(ROOT / "builds" / "loom-roman.toml") == [m for m in mods.MODS if m != "largetype"]
    assert mods.parse(None) == list(mods.MODS)
    assert not [e for e in manifest_env("loom-roman") if e.startswith(("LOOM_FUGUE_LIVE=", "LOOM_SONG_LIVE="))]


def t_manifest_has():
    """mods.py has MOD [MANIFEST]: what run_tests.sh asks to pick the scenarios a build can run (0: carried)"""
    def has(m, mf):
        env = {k: v for k, v in os.environ.items() if k not in VARS}
        return subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "mods.py"), "has", m, *mf], env=env,
                              cwd=ROOT).returncode
    assert has("jacquard", []) == 0                          # no manifest: the default build, every module
    assert has("jacquard", ["builds/algol.toml"]) == 0
    for b in ("beatnick", "deephauser", "loom-roman"):      # (up R1: the two synths in every build)
        assert has("jacquard", [f"builds/{b}.toml"]) == 0 and has("voile", [f"builds/{b}.toml"]) == 0, b
    assert has("song", ["builds/deephauser.toml"]) == 0      # (Task 18: its "# needs: song" scenarios run in the matrix)
    assert has("song", ["builds/algol.toml"]) == 0 and has("song", ["builds/beatnick.toml"]) == 0   # (ps P1; Algol: U15b)
    assert has("fugue", []) == 0 and has("fugue", ["builds/loom-roman.toml"]) == 0   # (fugue Task 1)
    for b in ("algol", "beatnick", "deephauser"):           # (fugue Task 16, Algol up U15b: held back; fg_heldback.xy runs)
        assert has("fugue", [f"builds/{b}.toml"]) == 0, b
    assert has("voile", ["builds/algol.toml"]) == 0
    with tempfile.NamedTemporaryFile("w", suffix=".toml") as f:   # (a manifest without them: not carried)
        f.write('name = "x"\nenv = ["LOOM_MODS=song,fugue"]\n')
        f.flush()
        assert has("jacquard", [f.name]) != 0 and has("voile", [f.name]) != 0 and has("song", [f.name]) == 0
    assert has("largetype", []) == 0                         # (the default build keeps it: its scenarios run there)
    for b in ("algol", "beatnick", "deephauser", "loom-roman"):   # (up U15b: large type out of every build)
        assert has("largetype", [f"builds/{b}.toml"]) != 0, b


if __name__ == "__main__":
    n = 0
    for k, f in sorted(globals().items()):
        if k.startswith("t_"):
            f()
            n += 1
            print("ok", k)
    print(f"{n} passed")
