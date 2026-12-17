"""build.py --manifest: merge_manifest overlays a builds/*.toml on app/fm1.toml (stdlib only)"""
import re
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "base" / "tools"))
import build  # noqa: E402

BASE = build.read_conf(ROOT / "app" / "fm1.toml")


def man(text):
    d = tempfile.mkdtemp()
    p = Path(d) / "m.toml"
    p.write_text(text)
    return p


def t_overlay_replaces():
    c = build.merge_manifest(BASE, man('name = "algol"\n'))
    assert c["name"] == "algol"
    assert {k: v for k, v in c.items() if k != "name"} == {k: v for k, v in BASE.items() if k != "name"}
    assert BASE["name"] == "loom"                  # the base dict is not mutated


def t_unknown_key():
    try:
        build.merge_manifest(BASE, man("ble_mid = false\n"))
    except SystemExit as e:
        assert "ble_mid" in str(e), e
        return
    raise AssertionError("no SystemExit")


def t_env_key():
    c = build.merge_manifest(BASE, man('env = ["LOOM_SPLASH_ART=builds/x.txt"]\n'))
    assert c["env"] == ["LOOM_SPLASH_ART=builds/x.txt"]


def t_env_bad():
    try:
        build.merge_manifest(BASE, man('env = ["NOEQUALS"]\n'))
    except SystemExit as e:
        assert "NOEQUALS" in str(e), e
        return
    raise AssertionError("no SystemExit")


def t_known_key_absent_from_toml():
    assert "font_full" not in BASE and "font_full" in build.KNOWN_KEYS
    assert build.merge_manifest(BASE, man("font_full = true\n"))["font_full"] is True


def t_known_keys_v012():
    # fm1-base 2e96d84's new fm1.toml keys (and ours, ble_midi): a manifest may set each
    for k in ("unity_opt", "boot_pack", "resources", "usb_midi_last", "usb_iad", "ble_midi", "install_app"):
        assert k in build.KNOWN_KEYS, k



def t_known_keys_c8e0599():
    # fm1-base c8e0599 (sm B1): every key build.py's docstring documents (and stack_bounds, read without a doc line) is
    # one a manifest may set, so a new upstream key is caught here, not by a manifest refused later
    import re
    doc = (ROOT / "base" / "tools" / "build.py").read_text().split('"""')[1]
    keys = set(re.findall(r"^\s{2}([a-z][a-z0-9_]*)\s*=", doc, re.M)) | {"stack_bounds"}
    missing = sorted(keys - build.KNOWN_KEYS)
    assert not missing, missing
    for k in ("audio_ahead", "audio_aside", "cpu_clock", "input_hz", "ram_layout", "mirror", "usb_audio_channels",
              "crash_history", "debug_stats", "cache_ram_ways", "stack_check", "pool_spare"):
        assert k in build.KNOWN_KEYS, k


# c8e0599's opt-ins: off in every build until the owner's unit trials (B4); a manifest that sets one is a decision
NEW_OPTINS = ("audio_ahead", "audio_aside", "cpu_clock", "input_hz", "ram_layout", "mirror", "usb_audio_channels",
              "crash_history", "debug_stats", "cache_ram_ways")


TRIAL_MARK = "# B4 trial variant (tools/trial_b4.sh "   # (the line tools/trial_b4.sh appends in its /root copies)


def trial_keys(text):
    """the keys set on lines tools/trial_b4.sh appended (a trial copy's manifest, never the tree's own)"""
    import re
    return {m.group(1) for ln in text.splitlines() if TRIAL_MARK in ln
            for m in [re.match(r"\s*([a-z][a-z0-9_]*)\s*=", ln)] if m}


TRIAL_SENTINEL = ".b4_trial"   # (tools/trial_b4.sh writes it at its copy's root, naming the variant; never in the tree)
# which marked keys a trial copy may set, per manifest (tools/trial_b4.sh's variants)
TRIAL_ALLOWED = {"deephauser.toml": {"audio_ahead", "input_hz", "cpu_clock"},
                 "algol.toml": {"usb_audio_channels", "ram_layout"}}


# an opt-in that is a manifest's own (an owner decision each, not a trial): {manifest: {key: its one value}}. Only a
# builds/*.toml; app/fm1.toml (every build's base) never. cpu_clock = 396: Deep Hauser's first (sm RC1, for
# more CPU budget), every build's since up R1: raised
# over the Puya P25Q80 (0x856014) only, fm1-base FM1B_CPU396_PART_OK; any other part runs at the stock 360.
BUILDS = ("algol", "beatnick", "deephauser", "loom-roman")
OWN_OPTINS = {f"{b}.toml": {"cpu_clock": 396} for b in BUILDS}


def optin_problems(root):
    """[(manifest, [keys])]: the opt-ins a manifest under root sets. Accepted as a manifest's own (OWN_OPTINS: that
    key, that value, that manifest), or inside a trial copy (its sentinel at root), on trial_b4.sh's marked lines, and
    in that key's own manifest (TRIAL_ALLOWED); refused everywhere else, the tree's own manifests whatever their
    comments say (sm B4c fix 1)"""
    copy = (root / TRIAL_SENTINEL).is_file()
    out = []
    for f in [root / "app" / "fm1.toml", *sorted((root / "builds").glob("*.toml"))]:
        conf = build.read_conf(f)
        ok = trial_keys(f.read_text()) & TRIAL_ALLOWED.get(f.name, set()) if copy and f.parent.name == "builds" else set()
        own = {k for k, v in OWN_OPTINS.get(f.name, {}).items() if conf.get(k) == v} if f.parent.name == "builds" \
            else set()
        on = [k for k in NEW_OPTINS if k in conf and k not in ok | own]
        if on:
            out.append((f.name, on))
    return out


def t_new_optins_off():
    # the tree's own manifests: every opt-in refused, whatever its line says (sm B4c fix 1), but a manifest's own
    # (OWN_OPTINS: cpu_clock = 396, Deep Hauser's since sm RC1, every build's since up R1)
    assert optin_problems(ROOT) == [], optin_problems(ROOT)


def t_trial_keys():
    text = ('name = "algol"\nusb_audio_channels = 10   ' + TRIAL_MARK + 'algol10): never in the tree\'s own manifest\n'
            'ram_layout = "packed"\n')
    assert trial_keys(text) == {"usb_audio_channels"}   # (an unmarked line stays refused)


def optin_fixture(d, files, sentinel, marked=True, app=()):
    """a tree-like directory: app/fm1.toml (+ lines app), builds/NAME.toml from files {name: extra lines} (marked as
    trial_b4.sh marks them, or plain lines as a manifest's own), and trial_b4.sh's sentinel when sentinel names a
    variant"""
    (d / "app").mkdir(parents=True)
    (d / "builds").mkdir()
    (d / "app" / "fm1.toml").write_text('name = "loom"\n' + "".join(f"{ln}\n" for ln in app))
    tail = f"   {TRIAL_MARK}x): never in the tree's own manifest" if marked else ""
    for name, extra in files.items():
        (d / "builds" / f"{name}.toml").write_text(f'name = "{name}"\n' + "".join(f"{ln}{tail}\n" for ln in extra))
    if sentinel:
        (d / TRIAL_SENTINEL).write_text(sentinel + "\n")
    return d


def t_optins_marker_refused_in_tree():
    # RED before B4c fix 1: a marked line in a tree's own manifest (no sentinel) passed the guard and would have
    # shipped in the -dev.fwsc. Still closed for every trial key a manifest has not been given as its own (sm RC1:
    # cpu_clock = 396 in deephauser.toml is that manifest's own now; up R1: in all four, so it is not in the fixture)
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        d = optin_fixture(Path(t), {"deephauser": ["audio_ahead = true", "input_hz = 5000"],
                                    "algol": ["usb_audio_channels = 10", "ram_layout = \"packed\""]},
                          None)
        assert optin_problems(d) == [("algol.toml", ["ram_layout", "usb_audio_channels"]),
                                     ("deephauser.toml", ["audio_ahead", "input_hz"])], optin_problems(d)


def t_cpu396_every_builds_own():
    # sm RC1 (owner 2026-11-18): cpu_clock = 396 is Deep Hauser's own opt-in, a plain line in its manifest, no trial;
    # up R1 (OWNER 2026-12-15): every build's
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        d = optin_fixture(Path(t), {b: ["cpu_clock = 396"] for b in BUILDS}, None, marked=False)
        assert optin_problems(d) == [], optin_problems(d)


def t_cpu396_other_manifests_refused():
    # ... and nobody else's: app/fm1.toml (every build's base) and a manifest that is not one of the four refuse it, in
    # the tree and in a trial copy alike; in the four builds', a value other than 396 too
    import tempfile
    for sentinel in (None, "clk"):
        with tempfile.TemporaryDirectory() as t:
            d = optin_fixture(Path(t), {"newbuild": ["cpu_clock = 396"]}, sentinel,
                              marked=False, app=["cpu_clock = 396"])
            assert optin_problems(d) == [("fm1.toml", ["cpu_clock"]), ("newbuild.toml", ["cpu_clock"])], \
                (sentinel, optin_problems(d))
    with tempfile.TemporaryDirectory() as t:
        d = optin_fixture(Path(t), {b: ["cpu_clock = 360"] for b in BUILDS}, None, marked=False)
        assert optin_problems(d) == [(f"{b}.toml", ["cpu_clock"]) for b in BUILDS], optin_problems(d)


def t_cpu396_every_manifest():
    # each build's manifest carries it, one line, with the owner's decision (Deep Hauser's 2026-11-18; the others' up R1,
    # 2026-12-15) and the Puya gate on it; a fifth manifest would have to decide (the builds' list is BUILDS)
    assert tuple(sorted(f.stem for f in (ROOT / "builds").glob("*.toml"))) == BUILDS
    for b in BUILDS:
        lines = [ln for ln in (ROOT / "builds" / f"{b}.toml").read_text().splitlines()
                 if ln.lstrip().startswith("cpu_clock")]
        assert len(lines) == 1, (b, lines)
        assert build.read_conf(ROOT / "builds" / f"{b}.toml")["cpu_clock"] == 396, b
        assert TRIAL_MARK not in lines[0] and "856014" in lines[0] and "FM1B_CPU396_PART_OK" in lines[0] \
            and ("2026-11-18" if b == "deephauser" else "2026-12-15") in lines[0], (b, lines[0])
    assert "cpu_clock" not in build.read_conf(ROOT / "app" / "fm1.toml")


def t_optins_marker_wrong_manifest():
    # inside a trial copy, each key only in its own variant's manifest
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        d = optin_fixture(Path(t), {"algol": ["input_hz = 5000"], "deephauser": ["ram_layout = \"packed\""]}, "clk")
        assert optin_problems(d) == [("algol.toml", ["input_hz"]), ("deephauser.toml", ["ram_layout"])], \
            optin_problems(d)


def t_optins_trial_copy_ok():
    import tempfile
    with tempfile.TemporaryDirectory() as t:
        d = optin_fixture(Path(t), {"deephauser": ["cpu_clock = 396"],
                                    "algol": ["usb_audio_channels = 10", "ram_layout = \"packed\""]}, "algol10")
        assert optin_problems(d) == [], optin_problems(d)
        (d / "builds" / "algol.toml").write_text((d / "builds" / "algol.toml").read_text() + "input_hz = 5000\n")
        assert optin_problems(d) == [("algol.toml", ["input_hz"])]   # (unmarked: refused even in a copy)

OPT = ["-Oz", "-ffunction-sections", "-fno-builtin", "-target", "pi32v2", "-mcpu=r3", "-mfprev1", "-ffp-contract=off"]


def final_cmds(conf):
    """build.py's final step for each o2 unit (its code from the IR, after ir_pass) with conf as fm1.toml: {unit: flags}.
    OPT is what build_app hands it (the unity build's flags without -I/-D/-W: -Oz, as unity_opt = "z")"""
    old_conf, old_app = build.CONF, build.APP
    build.CONF, build.APP = conf, ROOT / "app"
    try:
        return {str(f.relative_to(ROOT / "app")): build.ir_final_flags(f, OPT) for f in build.o2_files()}
    finally:
        build.CONF, build.APP = old_conf, old_app


def t_final_os_absent():
    """without final_os (Task 18e): every o2 unit's final step at -O2, as build.py's expression before the key"""
    got = final_cmds(BASE)
    assert "seq/seq.c" in got and len(got) == len(BASE["o2"]), got
    for u, fl in got.items():
        assert fl == [f if f not in ("-Os", "-Oz") else "-O2" for f in OPT], (u, fl)
    assert "final_os" not in BASE


def t_final_os_present():
    """final_os = ["seq/seq.c"]: that unit's final step at -Os (level-only: the front end stays -O2 with the optimiser
    off, no optsize from the source), its other flags as they were; every other o2 unit unchanged"""
    base, got = final_cmds(BASE), final_cmds({**BASE, "final_os": ["seq/seq.c"]})
    assert got.keys() == base.keys()
    for u in base:
        if u == "seq/seq.c":
            assert got[u] == [f if f != "-O2" else "-Os" for f in base[u]], got[u]
            assert got[u].count("-Os") == 1 and "-O2" not in got[u] and "-Oz" not in got[u], got[u]
        else:
            assert got[u] == base[u], (u, got[u])


def t_final_os_checked():
    """final_os names o2 units only (a typo, or app/seq/seq.c, would otherwise build the plain image silently), and
    needs ir_pass (without it there is no final step apart: the unit is one -O2 compile)"""
    for bad in (["app/seq/seq.c"], ["seq/nope.c"], ["ui.c"]):
        try:
            final_cmds({**BASE, "final_os": bad})
        except SystemExit as e:
            assert bad[0] in str(e), e
        else:
            raise AssertionError(f"no SystemExit for {bad}")
    try:
        final_cmds({k: v for k, v in {**BASE, "final_os": ["seq/seq.c"]}.items() if k != "ir_pass"})
    except SystemExit as e:
        assert "ir_pass" in str(e), e
    else:
        raise AssertionError("no SystemExit without ir_pass")


def t_final_os_build_stops():
    """the firmware build itself (build_app) stops on a bad final_os before any compile, ir_pass or not (Task 18e fix 1:
    the check sat only on the IR path, so without ir_pass the key was ignored and the plain -O2 image came out)"""
    old_conf, old_app = build.CONF, build.APP
    no_ir = {k: v for k, v in BASE.items() if k != "ir_pass"}
    try:
        for conf, word in (({**no_ir, "final_os": ["seq/seq.c"]}, "ir_pass"),
                           ({**BASE, "ir_pass": "", "final_os": ["seq/seq.c"]}, "ir_pass"),
                           ({**BASE, "final_os": ["app/seq/seq.c"]}, "app/seq/seq.c")):
            build.CONF, build.APP = conf, ROOT / "app"
            try:
                build.build_app()
            except SystemExit as e:
                assert "final_os" in str(e) and word in str(e), e
            except Exception as e:                       # (past the check: the build's own set-up fails here)
                raise AssertionError(f"build_app did not stop on final_os first ({type(e).__name__}: {e})")
            else:
                raise AssertionError("build_app did not stop")
    finally:
        build.CONF, build.APP = old_conf, old_app


# (sm S1b) the final_os units of Deep Hauser and BeatNick: seq.c (Task 18e) and every other seq/* o2 unit, in o2's order
SEQ_FINAL_OS = ["seq/pattern.c", "seq/euclid.c", "seq/con_tables.c", "seq/seq.c", "seq/nebula.c", "seq/neb_tables.c",
                "seq/mach.c", "seq/song.c"]
SEQ_KEEP_O2 = ["seq/constellation.c",   # (sm S1 fix 1) at -Os JieLi's clang takes the Stars tick's sine out of line (rot_row1:
                                        # 6 calls a con_tick, in the audio ISR); -O2 keeps it inline as constellation.c says
               "seq/selftest_seq.c"]    # (up U12d) the device self-test's sequencer cases: empty unless XY_SELFTEST=1, a test
                                        # driver (its constant divisions through a volatile divisor), never in a release


def t_final_os_manifests():
    """the key in Deep Hauser and BeatNick (the fugue's builds), not in Algol or the Loom-Roman Edition (app/fm1.toml);
    (sm S1b) in both, every seq/* o2 unit but constellation.c (S1 fix 1), seq.c among them, and nothing outside seq/ (the DSP units stay at -O2)"""
    assert "final_os" in build.KNOWN_KEYS
    # (S1 fix 1) as sets: build.py final_os_units() is a set, the order in a manifest does nothing
    assert sorted(u for u in BASE["o2"] if u.startswith("seq/")) == sorted(SEQ_FINAL_OS + SEQ_KEEP_O2),         "a seq/* o2 unit added or gone: rule on it"
    for b, want in (("deephauser", SEQ_FINAL_OS), ("beatnick", SEQ_FINAL_OS), ("algol", None), ("loom-roman", None)):
        got = build.merge_manifest(BASE, ROOT / "builds" / f"{b}.toml").get("final_os")
        assert (got if got is None or want is None else sorted(got)) == (want if want is None else sorted(want)), (b, got)
    assert BASE.get("final_os") is None


def t_missing_manifest():
    try:
        build.merge_manifest(BASE, Path(tempfile.mkdtemp()) / "nope.toml")
    except SystemExit as e:
        assert "nope.toml" in str(e), e
        return
    raise AssertionError("no SystemExit")


def t_build_id_name():
    # (c8e0599 caches build_id, one build a process; main() sets MANIFEST_NAME before the first call: cleared here per name)
    build.APP = ROOT / "app"
    bid = lambda: (build.build_id.cache_clear(), build.build_id())[1]   # noqa: E731
    try:
        build.MANIFEST_NAME = None
        base = bid()
        build.MANIFEST_NAME = "algol"
        algol = bid()
        build.MANIFEST_NAME = "beatnick"
        beat = bid()
        build.MANIFEST_NAME = None
        assert bid() == base
    finally:
        build.MANIFEST_NAME = None
        build.build_id.cache_clear()
    assert len({base, algol, beat}) == 3


def t_empty_manifest():
    assert build.merge_manifest(BASE, man("# nothing\n")) == BASE


def t_splash_env():
    import os
    import subprocess
    gen = str(ROOT / "tools" / "gen_splash.py")
    d = Path(tempfile.mkdtemp())
    art = d / "a.txt"
    art.write_text("# c\n# c\n# c\nALGOL\n" + "\n" * 18 + "built on LOOM-8\n")
    env = {k: v for k, v in os.environ.items() if k != "LOOM_SPLASH_ART"}
    subprocess.run([sys.executable, "-I", gen, str(d / "o.h")], check=True, env=dict(env, LOOM_SPLASH_ART=str(art)))
    assert "ALGOL" in (d / "o.h").read_text()
    subprocess.run([sys.executable, "-I", gen, str(d / "def.h")], check=True, env=env)
    cur = ROOT / "app" / "build" / "gen" / "splash.h"
    if cur.exists() and os.environ.get("LOOM_NAME", "loom") in ("", "loom", "loom-roman"):   # the default-identity build's card, byte for byte (the matrix names it loom-roman; other builds have their own)
        assert (d / "def.h").read_bytes() == cur.read_bytes()
    assert b"ALGOL" not in (d / "def.h").read_bytes()


PACK_ENV = ("LOOM_PACKS", "LOOM_FIBER_LIVE", "LOOM_PHOTO_LIVE")   # (tools/packs.py: what a pack's build reads)


def gen_packs(env_over):
    """tools/gen_packs.py run with LOOM_PACKS / LOOM_FIBER_LIVE / LOOM_PHOTO_LIVE as env_over has them (absent: unset):
    (exit status, the header's text)"""
    import os
    import subprocess
    d = Path(tempfile.mkdtemp())
    env = {k: v for k, v in os.environ.items() if k not in PACK_ENV}
    env.update(env_over)
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_packs.py"), str(d / "packs.h")], env=env,
                       capture_output=True, text=True)
    return r.returncode, (d / "packs.h").read_text() if (d / "packs.h").exists() else ""


def define(text, name):
    import re
    m = re.search(rf"^#define {name} (\d+)$", text, re.M)
    assert m, (name, text)
    return int(m.group(1))


def t_packs_env():
    rc, h = gen_packs({"LOOM_PACKS": "fiber"})
    assert rc == 0 and define(h, "MOD_FIBER") == 1 and define(h, "MOD_PHOTO") == 0, h
    rc, h = gen_packs({"LOOM_PACKS": ""})                   # empty: no pack (BeatNick)
    assert rc == 0 and define(h, "MOD_FIBER") == 0 and define(h, "MOD_PHOTO") == 0, h
    rc, h = gen_packs({})                                   # unset: every pack (Loom-Roman Edition)
    assert rc == 0 and define(h, "MOD_FIBER") == 1, h
    rc, h = gen_packs({"LOOM_PACKS": "lace"})               # an unknown pack: the build stops
    assert rc != 0 and not h, h


def t_fiber_live_env():
    rc, h = gen_packs({})                                   # unset: live (the owner's listening "done", Task 10)
    assert rc == 0 and define(h, "FIBER_LIVE") == 1, h
    rc, h = gen_packs({"LOOM_FIBER_LIVE": "0"})             # still a manifest's to hold back
    assert rc == 0 and define(h, "FIBER_LIVE") == 0, h


def t_packs_photo_env():
    """(ps P1) PhotoSynthesis (68..71) built where the packs name it: LOOM_PACKS=photo (BeatNick), both, and unset (every
    pack: the default simulator); not with Fiber Art alone (Deep Hauser) or none (Algol, the Loom-Roman Edition)"""
    for over, fiber, photo in (({"LOOM_PACKS": "photo"}, 0, 1), ({"LOOM_PACKS": "fiber,photo"}, 1, 1), ({}, 1, 1),
                               ({"LOOM_PACKS": "fiber"}, 1, 0), ({"LOOM_PACKS": ""}, 0, 0)):
        rc, h = gen_packs(over)
        assert rc == 0 and define(h, "MOD_FIBER") == fiber and define(h, "MOD_PHOTO") == photo, (over, h)


def t_photo_live_env():
    """(ps P1, Fiber F8) one live flag a pack: PHOTO_LIVE from LOOM_PHOTO_LIVE, default 1 since ps P9 (the owner's
    listening, checkpoint 3, done 2026-11-23; 0 still holds it back), apart from FIBER_LIVE; anything but 0 / 1 stops the
    build"""
    for over, fl, pl in (({}, 1, 1), ({"LOOM_PHOTO_LIVE": "1"}, 1, 1), ({"LOOM_PHOTO_LIVE": "0"}, 1, 0),
                         ({"LOOM_PHOTO_LIVE": "1", "LOOM_FIBER_LIVE": "0"}, 0, 1)):
        rc, h = gen_packs(over)
        assert rc == 0 and define(h, "FIBER_LIVE") == fl and define(h, "PHOTO_LIVE") == pl, (over, h)
    rc, h = gen_packs({"LOOM_PHOTO_LIVE": "yes"})
    assert rc != 0 and not h, h


def gen_samples_h(env_over):
    """tools/gen_samples.py's header with the pack variables as env_over has them (absent: unset)"""
    import os
    import subprocess
    d = Path(tempfile.mkdtemp())
    env = {k: v for k, v in os.environ.items() if k not in PACK_ENV}
    env.update(env_over)
    subprocess.run([sys.executable, str(ROOT / "tools" / "gen_samples.py"), str(d / "samples.h")], env=env,
                   capture_output=True, text=True, check=True)
    return (d / "samples.h").read_text()


def t_photo_cores():
    """(ps P1, Fiber F16) the photo cores' names in tools/packs.py, the single source; c_name unique across the packs
    (it drops the prefix); recorded since P3b (no longer placeholders): in the PKC_* enum, the name table, SMP_KNOWN and
    the factory set where photo is built (BeatNick)"""
    sys.path.insert(0, str(ROOT / "tools"))
    import packs
    names = [c.name for c in packs.PACKS["photo"]]
    assert names == ["ps fp open", "ps fp close", "ps leaf", "ps pop", "ps ratchet", "ps stop", "ps crank", "ps zip"], names
    every = [packs.c_name(c) for p in packs.PACKS for c in packs.PACKS[p]]
    assert len(set(every)) == len(every) and all(len(n) <= 11 for n in names), every
    assert not packs.placeholder("photo") and not packs.placeholder("fiber") and not packs.PLACEHOLDER
    h = gen_samples_h({"LOOM_PACKS": "photo"})
    assert "PKC_FP_OPEN = 8, PKC_FP_CLOSE = 9, PKC_LEAF = 10, PKC_POP = 11, PKC_RATCHET = 12, PKC_STOP = 13, PKC_CRANK = 14, " \
           "PKC_ZIP = 15, SMP_NPACK = 16" in h, h[:2000]                  # (its fixed block: P1 fix 1)
    assert '"ps fp open"' in h and "#define SMP_NKNOWN 16\n" in h, h[-1200:]   # (Fiber Art's, the site's bank, + photo)
    import os
    keep = {k: os.environ.pop(k) for k in PACK_ENV if k in os.environ}
    try:
        os.environ["LOOM_PACKS"] = "photo"
        import gen_samples
        assert [f[0] for f in gen_samples.factory_set()] == ["kick", "snare", "hat", "clap"] + names
    finally:
        os.environ.pop("LOOM_PACKS", None)
        os.environ.update(keep)


def t_smp_live_per_pack():
    """(ps P1, Fiber F1/F4) the sample model's offered core rows per pack: SMP_PKLIVE0 the first live core, SMP_NPACK_LIVE
    their count (contiguous: two packs, Fiber's first in the enum); no Fiber-first assumption"""
    for over, first, n in (({}, 0, 16), ({"LOOM_PHOTO_LIVE": "1"}, 0, 16), ({"LOOM_PHOTO_LIVE": "0"}, 0, 8),
                           ({"LOOM_FIBER_LIVE": "0", "LOOM_PHOTO_LIVE": "1"}, 8, 8), ({"LOOM_FIBER_LIVE": "0"}, 8, 8),
                           ({"LOOM_FIBER_LIVE": "0", "LOOM_PHOTO_LIVE": "0"}, 0, 0),
                           ({"LOOM_PACKS": "photo", "LOOM_PHOTO_LIVE": "1"}, 8, 8), ({"LOOM_PACKS": "photo"}, 8, 8),
                           ({"LOOM_PACKS": "photo", "LOOM_PHOTO_LIVE": "0"}, 0, 0),
                           ({"LOOM_PACKS": "fiber"}, 0, 8), ({"LOOM_PACKS": ""}, 0, 0)):
        h = gen_samples_h(over)
        assert define(h, "SMP_PKLIVE0") == first and define(h, "SMP_NPACK_LIVE") == n, (over, h[:1500])


def pack_rows(h):
    """a samples.h's core rows: [name or ""], index = the row - SMP_PKROW"""
    import re
    m = re.search(r"SMP_PACK\[\d+\]\[SMP_NAME\] = \{(.*)\};", h)
    return re.findall(r'"([^"]*)"', m.group(1))


def t_rows_fixed():
    """(ps P1 fix 1, F1) each pack's cores a fixed block of sample rows in every build, in PACKS order (Fiber Art
    SMP_PKROW + 0..7, PhotoSynthesis + 8..15), as the model numbers: a stored row is the same core in Deep Hauser,
    BeatNick and the both-pack simulator, or nothing ("") where its pack is not built"""
    sys.path.insert(0, str(ROOT / "tools"))
    import packs
    every = [c.name for p in packs.PACKS for c in packs.PACKS[p]]
    for over in ({"LOOM_PACKS": "fiber"}, {"LOOM_PACKS": "photo"}, {"LOOM_PACKS": "fiber,photo"}, {},
                 {"LOOM_PACKS": "photo", "LOOM_PHOTO_LIVE": "1"}, {"LOOM_PACKS": ""}):
        h = gen_samples_h(over)
        sel = [p for p in packs.PACKS if "LOOM_PACKS" not in over or p in over["LOOM_PACKS"].split(",")]
        want = [c.name if p in sel else "" for p in packs.PACKS for c in packs.PACKS[p]]
        while want and not want[-1]:
            want.pop()
        rows = pack_rows(h)
        assert rows == (want or [""]) and all(r in ("", every[i]) for i, r in enumerate(rows)), (over, rows)


def gen_kits(env_over, *args):
    """tools/gen_kits.py ARGS with the pack variables as env_over has them (absent: unset): its output"""
    import os
    import subprocess
    env = {k: v for k, v in os.environ.items() if k not in PACK_ENV}
    env.update(env_over)
    return subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_kits.py"), *args], env=env,
                          capture_output=True, text=True, check=True).stdout


def build_env(b):
    """a build's pack variables as its manifest sets them (builds/<b>.toml env)"""
    e = build.merge_manifest(BASE, ROOT / "builds" / f"{b}.toml").get("env", [])
    return dict(s.split("=", 1) for s in e if s.split("=", 1)[0] in PACK_ENV)


def t_fiber_kit_present():
    """the factory kit "Fiber Art" in every build that carries the pack (Deep Hauser), last; none in Algol, BeatNick
    (PhotoSynthesis alone) and the Loom-Roman Edition (no pack: ruling C1, the owner's Q7), none with the pack held
    back (LOOM_FIBER_LIVE=0)"""
    for b, has in (("deephauser", True), ("loom-roman", False), ("algol", False), ("beatnick", False)):
        names = gen_kits(build_env(b), "--names").split()
        assert ("Art" in names) == has and (not has or " ".join(names).endswith("Fiber Art")), (b, names)
    assert "Art" not in gen_kits({"LOOM_FIBER_LIVE": "0"}, "--names").split()


def t_beatnick_photo():
    """(ps P1; rulings C1, C2) the packs per build: BeatNick PhotoSynthesis alone with the song module (held back: no
    LOOM_SONG_LIVE in a manifest), Deep Hauser Fiber Art alone, Algol and the Loom-Roman Edition none; no manifest sets
    a live flag (a demo package's environment does); BeatNick gains no opt-in key and keeps its final_os"""
    want = {"beatnick": "photo", "deephauser": "fiber", "algol": "", "loom-roman": ""}
    for b, p in want.items():
        e = build.merge_manifest(BASE, ROOT / "builds" / f"{b}.toml").get("env", [])
        assert build_env(b) == {"LOOM_PACKS": p}, (b, e)
        assert not [s for s in e if "_LIVE=" in s], (b, e)
    c = build.merge_manifest(BASE, ROOT / "builds" / "beatnick.toml")
    assert "LOOM_MODS=jacquard,voile,song,fugue" in c["env"] and sorted(c.get("final_os") or []) == sorted(SEQ_FINAL_OS), c   # (fugue Task 16: the
                                                              # fugue module, held back; up R1: Jacquard, Voile)
    assert [k for k in NEW_OPTINS if k in build.read_conf(ROOT / "builds" / "beatnick.toml")] == ["cpu_clock"], \
        "BeatNick: no opt-in key but cpu_clock (up R1)"


def t_beatnick_fugue_held():
    """(fugue Task 16, replacing the ps plan's t_beatnick_no_fugue: the owner 2026-11-22, the fugue in Deep Hauser and
    BeatNick) BeatNick carries the song and fugue modules, both held back: no live flag in the manifest (the hand-off
    package's env sets them)"""
    e = build.merge_manifest(BASE, ROOT / "builds" / "beatnick.toml").get("env", [])
    mods = [s.split("=", 1)[1] for s in e if s.startswith("LOOM_MODS=")]
    assert mods and mods[0].split(",") == ["jacquard", "voile", "song", "fugue"], e
    assert not [s for s in e if s.startswith(("LOOM_FUGUE_LIVE=", "LOOM_SONG_LIVE="))], e


def t_fiber_kit_keys():
    """keys 1..8 the listening variants (tools/packs.py VARIANTS, as the owner approved them: models 64..67 two each),
    their filter where a variant has one; keys 9..11 the kick at volume 0 (drumline.c volume_lin(0): exact silence)"""
    sys.path.insert(0, str(ROOT / "tools"))
    import packs
    import re
    h = Path(tempfile.mkdtemp()) / "kits.h"
    gen_kits({"LOOM_PACKS": "fiber"}, str(h))                 # (Deep Hauser's: every pack, PhotoSynthesis' kit after it)
    text = h.read_text()
    names = re.search(r"GKIT_NAME\[NGKITS\] = \{(.*)\};", text).group(1)
    assert names.split(", ")[-1] == '"Fiber Art"', names
    block = text[text.index("/* Fiber Art */"):]
    rows = [list(map(int, r.split(", "))) for r in re.findall(r"\{([\d, ]+)\},", block)[:11]]
    var = packs.VARIANTS["fiber"]
    assert sorted(r[0] for r in rows[:8]) == [64, 64, 65, 65, 66, 66, 67, 67], rows
    for r, v in zip(rows, var):
        assert r == [v["model"], *v["knobs"], v["volume"], v["pan"], v["mode"], v["decay"]], (r, v)
    for r in rows[8:]:
        assert r[0] == 0 and r[9] == 0, r                      # the kick, volume 0
    kit = names.split(", ").index('"Fiber Art"')
    filt = [list(map(int, f.split(", "))) for f in re.findall(r"\{(\d+, \d+, \d+, \d+)\}", text[text.index("GKIT_FILT"):])]
    want = [[kit, i, v["ftype"], v["cut"]] for i, v in enumerate(var) if v.get("ftype")]
    assert want and filt == want, (filt, want)
    h0 = h.parent / "kits0.h"
    gen_kits({"LOOM_PACKS": ""}, str(h0))                                  # (a build without it: no filter table)
    assert "#define NGKIT_FILT 0" in h0.read_text() and "Fiber" not in h0.read_text()


PHOTO_KIT = "PhotoSynth"       # (the kit "PhotoSynthesis": a kit's name is 11 characters at most, gen_kits.py, NAME_LEN 12)


def kit_names(env_over):
    """gen_kits.py --names as a list (a kit's name may hold a space: "Fiber Art")"""
    return gen_kits(env_over, "--names").splitlines()


def kit_rows(text, name):
    """a kits.h's eleven key rows of the kit NAME (each: the model, knobs 1..8, volume, pan, mode, decay)"""
    import re
    block = text[text.index(f"/* {name} */"):]
    return [list(map(int, r.split(", "))) for r in re.findall(r"\{([\d, ]+)\},", block)[:11]]


def t_photo_kit_present():
    """(ps P9) the factory kit "PhotoSynthesis" (PHOTO_KIT) in the build that carries the pack (BeatNick), last; none in
    Deep Hauser (Fiber Art alone), Algol and the Loom-Roman Edition (no pack: the owner's Q7), none with the pack held
    back (LOOM_PHOTO_LIVE=0); the default simulator (every pack) has Fiber Art then it, last"""
    for b, has in (("beatnick", True), ("deephauser", False), ("algol", False), ("loom-roman", False)):
        names = kit_names(build_env(b))
        assert (PHOTO_KIT in names) == has and (not has or names[-1] == PHOTO_KIT), (b, names)
        assert names.count(PHOTO_KIT) <= 1, (b, names)
    assert PHOTO_KIT not in kit_names({"LOOM_PACKS": "photo", "LOOM_PHOTO_LIVE": "0"})
    both = kit_names({})
    assert both[-2:] == ["Fiber Art", PHOTO_KIT], both


def t_photo_kit_keys():
    """(ps P9) keys 1..8 the listening variants the owner approved at checkpoint 3 (tools/packs.py VARIANTS["photo"]:
    models 68..71 two each, their stored bytes exactly); keys 9..11 the kick at volume 0 (exact silence:
    drumline_test.c t_photo_kit_keys renders them); no key of it a filter (no variant sets one)"""
    sys.path.insert(0, str(ROOT / "tools"))
    import packs
    import re
    h = Path(tempfile.mkdtemp()) / "kits.h"
    gen_kits({"LOOM_PACKS": "photo"}, str(h))                 # (BeatNick's: the pack live by default)
    text = h.read_text()
    names = re.search(r"GKIT_NAME\[NGKITS\] = \{(.*)\};", text).group(1)
    assert names.split(", ")[-1] == f'"{PHOTO_KIT}"', names
    rows = kit_rows(text, PHOTO_KIT)
    var = packs.VARIANTS["photo"]
    assert len(var) == 8 and [r[0] for r in rows[:8]] == [68, 68, 69, 69, 70, 70, 71, 71], rows
    for r, v in zip(rows, var):
        assert r == [v["model"], *v["knobs"], v["volume"], v["pan"], v["mode"], v["decay"]], (r, v)
        assert not v.get("ftype"), v
    for r in rows[8:]:
        assert r == [0, 82, 42, 64, 64, 0, 0, 0, 0, 0, 64, 0, 127], r   # (the kick's defaults, volume 0)
    assert "#define NGKIT_FILT 0" in text, text[-600:]


def t_photo_kit_appended():
    """(ps P9, I3) the kit appended at the end renumbers no stored kit: with it, every build's kits are the held-back
    build's in the same order with the same keys, then it (a scene or project names a factory kit by its name's hash,
    ui.c ui_kit_find; the KIT list's index and the style tables' kit indices, tools/gen_styles.py, count from Loom); the
    style tables are the same bytes"""
    import os
    import subprocess
    for over in ({"LOOM_PACKS": "photo"}, {}):
        held = dict(over, LOOM_PHOTO_LIVE="0")
        a, b = kit_names(held), kit_names(over)
        assert b == a + [PHOTO_KIT], (over, a, b)
        d = Path(tempfile.mkdtemp())
        gen_kits(held, str(d / "held.h"))
        gen_kits(over, str(d / "live.h"))
        th, tl = (d / "held.h").read_text(), (d / "live.h").read_text()
        for n in a:
            assert kit_rows(th, n) == kit_rows(tl, n), (over, n)
        for f, e in (("held", held), ("live", over)):
            env = {k: v for k, v in os.environ.items() if k not in PACK_ENV}
            env.update(e)
            subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_styles.py"), str(d / f"st_{f}.h")], env=env,
                           capture_output=True, text=True, check=True)
        assert (d / "st_held.h").read_bytes() == (d / "st_live.h").read_bytes(), over


NUM_WORDS = {w: i for i, w in enumerate("zero one two three four five six seven eight nine ten eleven twelve thirteen "
                                         "fourteen fifteen sixteen seventeen eighteen nineteen twenty".split())}


def t_manual_busy_sentence():
    """(fugue plan Task 11a; T11a fix M3) the owner's words for BUSY, "busy level (how many notes the voice plays)",
    are in the manual, and each time they are there they are on one line (a grep finds every one; none wraps)"""
    want = "busy level (how many notes the voice plays)"
    text = (ROOT / "docs" / "MANUAL.md").read_text()
    lines = sum(ln.count(want) for ln in text.splitlines())
    assert lines >= 1, "the manual lacks the owner's BUSY sentence"
    assert " ".join(text.split()).count(want) == lines, "the owner's BUSY sentence wraps over a line somewhere"


def t_words_fugue():
    """(fugue plan Task 11b) the screen reader's words for the fugue's pages are in app/words.tsv (the voices, the
    Strictness bands, BUSY's, the form's sections, NEW THEME; and the tenor's hyphenated sound on KNOB 1), and the words
    file the build points the reader at (base/tools/gen_words.py: its id the content's fingerprint) is in app/web/words,
    to be published"""
    import hashlib
    import json
    sys.path.insert(0, str(ROOT / "base" / "tools"))
    import gen_words
    want = ["soprano", "alto", "tenor", "bass", "strict", "imitative", "free imitation", "free", "busy", "low", "mid",
            "high", "exposition", "episode", "entry", "cadence", "new theme", "harmo- nium"]
    own = {}
    for ln in (ROOT / "app" / "words.tsv").read_text().splitlines():
        if "\t" in ln:
            a, b = ln.split("\t")
            own[a.strip()] = b.strip()
    missing = [w for w in want if w not in own]
    assert not missing, "words.tsv lacks %s" % missing
    assert own["harmo- nium"] == "harmonium"
    with tempfile.TemporaryDirectory() as d:
        gen_words.main(ROOT / "app" / "words.tsv", Path(d) / "words", Path(d) / "ann_words.h")
        made = list((Path(d) / "words").glob("*.json"))
        assert len(made) == 1
        body = made[0].read_text()
        kept = ROOT / "app" / "web" / "words" / made[0].name
        assert kept.exists() and kept.read_text() == body, "app/web/words lacks %s" % made[0].name
        said = dict(json.loads(body)["words"])
        assert all(said[w] == own[w] for w in want)
        assert made[0].stem == hashlib.sha256(body.encode()).hexdigest()[:10]


def t_manual_kit_counts():
    """(ps P9 fix 1) every count of kits the manual's Kits paragraph states is a real one: the eleven named for fibers
    and cloth (Loom and the kits of a build with no module and no pack), or some build's whole picker list (Loom, then
    gen_kits.py's kits with its manifest's LOOM_MODS and LOOM_PACKS, less the NAME syn twins the picker hides while the
    resource region is good: ui.c kit_hidden)"""
    text = (ROOT / "docs" / "MANUAL.md").read_text()
    para = text[text.index("**Kits.**"):]
    para = para[para.index("LOOM-8 comes with"):]
    para = para[:para.index("\n- ")]
    def visible(over):
        return 1 + len([n for n in kit_names(over) if not n.endswith(" syn")])
    base = visible({"LOOM_PACKS": "", "LOOM_MODS": ""})
    real = {base}
    for b in ("beatnick", "deephauser", "algol", "loom-roman"):
        e = build.merge_manifest(BASE, ROOT / "builds" / f"{b}.toml").get("env", [])
        mods = [s.split("=", 1)[1] for s in e if s.startswith("LOOM_MODS=")]
        over = dict(build_env(b), **({"LOOM_MODS": mods[0]} if mods else {}))
        if not mods:
            over.pop("LOOM_MODS", None)
        real.add(visible(over))
    said = [NUM_WORDS[w.lower()] for w in re.findall(r"[A-Za-z]+", para) if w.lower() in NUM_WORDS]
    assert said and base in said and all(n in real for n in said), (said, sorted(real), para)


def no_photo(b):
    """a build's manifest carries none of PhotoSynthesis: no MOD_PHOTO, no kit, no photo core in its sample names or
    factory set, with its live flag set too (a demo package's environment: the flag alone offers nothing); each with the
    manifest's own modules (LOOM_MODS: Deep Hauser's song module, whose style kits come before a pack's kit) and the
    song machine held back and live (LOOM_SONG_LIVE 0 and 1: the Deep Hauser song demo's configuration)"""
    mods = [s.split("=", 1)[1] for s in build.merge_manifest(BASE, ROOT / "builds" / f"{b}.toml").get("env", [])
            if s.startswith("LOOM_MODS=")]
    assert len(mods) == 1, (b, mods)
    e = build_env(b)
    envs = [dict(e, **ph, LOOM_MODS=mods[0], LOOM_SONG_LIVE=sl) for sl in ("0", "1") for ph in ({}, {"LOOM_PHOTO_LIVE": "1"})]
    for over in envs:
        rc, h = gen_packs(over)
        assert rc == 0 and define(h, "MOD_PHOTO") == 0, (b, h)
        assert PHOTO_KIT not in kit_names(over), (b, over)
        s = gen_samples_h(over)
        assert '"ps ' not in s and "#define SMP_NPACK_LIVE " in s, (b, s[-1500:])
        d = Path(tempfile.mkdtemp())
        gen_kits(over, str(d / "k.h"))
        assert not re.search(r"\{(6[89]|7[01]), ", (d / "k.h").read_text()), b   # (no kit key on 68..71)


def t_dh_no_photo():
    """(ps P9) Deep Hauser (Fiber Art alone, with or without the song module live) carries nothing of PhotoSynthesis"""
    no_photo("deephauser")


def t_algol_no_photo():
    """(ps P9) Algol (no pack) carries nothing of PhotoSynthesis"""
    no_photo("algol")


def t_usb_host_off_all():
    """(up U1, upstream f32af1f's host half; owner 2026-11-27: the USB MIDI host off in ALL builds) every builds/*.toml
    sets usb_host = false: its merged build has no FM1B_USB_HOST (Setup's USB PORT row and the host's code out, about
    3.8 KB). app/fm1.toml keeps true (the default simulator still runs the host's code paths): the control"""
    import os
    files = sorted((ROOT / "builds").glob("*.toml"))
    assert [f.stem for f in files] == ["algol", "beatnick", "deephauser", "loom-roman"], files
    saved, env = build.CONF, os.environ.pop("FM1B_USB_HOST", None)
    try:
        for f in files:
            assert build.read_conf(f).get("usb_host") is False, (f.name, build.read_conf(f).get("usb_host"))
            build.CONF = build.merge_manifest(BASE, f)
            assert "-DFM1B_USB_HOST=1" not in build.opt_flags(), (f.name, build.opt_flags())
        build.CONF = BASE
        assert "-DFM1B_USB_HOST=1" in build.opt_flags(), build.opt_flags()
    finally:
        build.CONF = saved
        if env is not None:
            os.environ["FM1B_USB_HOST"] = env


def t_app_end_all():
    """(up U9, fm1-base 03fe71b / 17cac74 / e2576fd, felucca-bsp 2bd9dbe: the app_end key;
    0x94000 for all) every builds/*.toml sets app_end = 0x94000 (and no app_clear_end): merged, build.app_end() is 0x94000
    and the slot 585,660 B (fm1pkg_make.app_slot: 4,096 B more than 581,564); every unit gets -DFM1B_APP_END=0x94000u
    -DFL_APP_END=0x94000u (opt_flags: the device, the simulators), the update loader -DFL_APP_END=0x94000u and, as every
    loader since e2576fd, -DLDR_SLOT_SWITCH=1 (build.loader_defs). app/fm1.toml sets none (the default simulator keeps
    the 0x93000 slot: the control)"""
    import os
    files = sorted((ROOT / "builds").glob("*.toml"))
    assert [f.stem for f in files] == ["algol", "beatnick", "deephauser", "loom-roman"], files
    assert {"app_end", "app_clear_end"} <= build.KNOWN_KEYS
    assert build.fm1pkg_make.app_slot(0x93000) == 581564 and build.fm1pkg_make.app_slot(0x94000) == 585660
    slot = ["-DFM1B_APP_END=0x94000u", "-DFL_APP_END=0x94000u"]
    saved, env = build.CONF, os.environ.pop("FM1B_APP_END", None)
    try:
        for f in files:
            own = build.read_conf(f)
            assert own.get("app_end") == 0x94000 and "app_clear_end" not in own, (f.name, own.get("app_end"))
            build.CONF = build.merge_manifest(BASE, f)
            assert build.app_end() == 0x94000 and build.app_slot() == 585660, (f.name, build.app_end())
            assert all(x in build.opt_flags() for x in slot), (f.name, build.opt_flags())
            assert build.loader_defs() == ["-DLDR_SLOT_SWITCH=1", "-DFL_APP_END=0x94000u"], build.loader_defs()
        build.CONF = BASE
        assert "app_end" not in BASE and build.app_end() is None and build.app_slot() == 581564
        assert not any(x.startswith(("-DFM1B_APP_END", "-DFL_APP_END")) for x in build.opt_flags()), build.opt_flags()
        assert build.loader_defs() == ["-DLDR_SLOT_SWITCH=1"], build.loader_defs()
    finally:
        build.CONF = saved
        if env is not None:
            os.environ["FM1B_APP_END"] = env


def t_deephauser_manifest():
    c = build.merge_manifest(BASE, ROOT / "builds" / "deephauser.toml")
    assert c["name"] == "deephauser" and c["id_prefix"] == "FM-1_86" and c["usb_product"] == "Deep Hauser FM-1", c
    assert c["env"] == ["LOOM_SPLASH_ART=../builds/deephauser_splash.txt", "LOOM_PACKS=fiber",
                        "LOOM_MODS=jacquard,voile,song,fugue"], c["env"]
    assert (ROOT / "builds" / "deephauser_splash.txt").exists()
    for b, packs in (("algol", ""), ("beatnick", "photo")):  # (no packs: Algol since the owner's 2026-11-05 ruling;
                                                              # BeatNick PhotoSynthesis since ps P1)
        e = build.merge_manifest(BASE, ROOT / "builds" / f"{b}.toml")["env"]
        assert f"LOOM_PACKS={packs}" in e, (b, e)
    assert "../tools/gen_packs.py {gen}/packs.h" in BASE["gen"], BASE["gen"]


def t_no_jacq_presets():
    """a build without Jacquard (LOOM_MODS empty; BeatNick and Deep Hauser until up R1) carries none of its factory presets; a build
    with it (unset: every module) carries them, the rest the same in the same order (song machine Task 1, S11)"""
    import os
    import subprocess

    def names(env_over):
        env = {k: v for k, v in os.environ.items() if k != "LOOM_MODS"}
        env.update(env_over)
        out = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_presets.py"), "--names"], env=env,
                             capture_output=True, text=True, check=True).stdout
        return [ln.split("\t") for ln in out.splitlines()]
    full = names({})
    assert any(e == "jacquard" for _, e in full), full
    lean = names({"LOOM_MODS": ""})
    assert lean and not any(e == "jacquard" for _, e in lean), lean
    assert any(e == "voile" for _, e in full), full                 # (Task 6b: Voile a module)
    assert not any(e == "voile" for _, e in lean), lean
    assert [r for r in full if r[1] not in ("jacquard", "voile")] == lean
    for b in ("algol", "beatnick", "deephauser", "loom-roman"):     # (up R1: every build has both engines, all 67)
        e = build.merge_manifest(BASE, ROOT / "builds" / f"{b}.toml")["env"]
        assert names(dict(x.split("=", 1) for x in e if x.startswith("LOOM_MODS="))) == full and len(full) == 67, b


def t_res_sections():
    """the resource region per build (Task 6b): with large type (the default build; a manifest naming it) the 909 cymbals
    and its faces (LFT1), as before; without it (every shipped build since up U15b: Algol, Loom-Roman, BeatNick, Deep
    Hauser) the cymbals and the B, M and L faces (LFS1), whose bytes are the faces the image held (the same glyphs: a
    frame drawn from either is the same); both fit the region's 22 sectors. Algol's and Loom-Roman's own lists give
    BeatNick's and Deep Hauser's bytes (one resource image for every build)"""
    import os
    import struct
    import subprocess
    import tempfile

    def sections(mods_env):
        d = Path(tempfile.mkdtemp())
        env = {k: v for k, v in os.environ.items() if k != "LOOM_MODS"}
        if mods_env is not None:
            env["LOOM_MODS"] = mods_env
        subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "gen_res.py"), str(d / "r.bin")], env=env,
                       check=True, capture_output=True)
        p = (d / "r.bin").read_bytes()
        magic, cnt, _ = struct.unpack_from("<IHH", p)
        assert magic == 0x3153524C and len(p) <= 22 * 4096 - 32, len(p)
        out = {}
        for i in range(cnt):
            t, o, n = struct.unpack_from("<4sII", p, 8 + 12 * i)
            out[t.decode()] = p[o:o + n]
        return out
    full, withlt, lean = sections(None), sections("jacquard,voile,largetype"), sections("")
    assert sorted(full) == sorted(withlt) == ["LFT1", "N9S1"] and full == withlt
    assert sorted(lean) == ["LFS1", "N9S1"] and lean["N9S1"] == full["N9S1"]
    for b in ("algol", "loom-roman", "beatnick", "deephauser"):      # (up U15b: each manifest's own LOOM_MODS)
        v = [e.split("=", 1)[1] for e in build.merge_manifest(build.read_conf(ROOT / "app" / "fm1.toml"),
                                                              ROOT / "builds" / f"{b}.toml").get("env", [])
             if e.startswith("LOOM_MODS=")]
        assert v and sections(v[-1]) == lean, b
    sys.path.insert(0, str(ROOT / "tools"))
    import gen_font
    faces = [e for e in gen_font.SIZES if e[0] in gen_font.RES_FACES]
    assert [e[0] for e in faces] == ["B", "M", "L"]
    blob = lean["LFS1"]
    assert struct.unpack_from("<H", blob)[0] == 3
    for i, e in enumerate(faces):                                    # each face's glyph data as the image's
        o = struct.unpack_from("<I", blob, 4 + 4 * i)[0]
        h, pad, first, last, runs = blob[o:o + 5]
        o_adv, o_box, o_off, o_dat = struct.unpack_from("<4I", blob, o + 8)
        fh, fpad, ffirst, flast, fruns, adv, boxes, offs, data = gen_font.face(*e)
        n = flast - ffirst + 1
        assert (h, pad, first, last, runs) == (fh, fpad, ffirst, flast, fruns), e[0]
        assert list(blob[o + o_adv:o + o_adv + n]) == adv
        assert list(struct.unpack_from(f"<{n}H", blob, o + o_off)) == offs
        assert list(blob[o + o_dat:o + o_dat + len(data)]) == data


if __name__ == "__main__":
    n = 0
    for k, f in sorted(globals().items()):
        if k.startswith("t_"):
            f()
            n += 1
            print("ok", k)
    print(f"{n} passed")
