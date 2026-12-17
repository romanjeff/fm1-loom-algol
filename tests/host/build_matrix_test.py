"""tools/build_matrix.py: the pure parts (build-line parser, slot gate, work-copy paths, baseline compare, test-script
retargeting). Stdlib only.   python3 tests/host/build_matrix_test.py"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import build_matrix as bm  # noqa: E402

LINE = "  ok    image 573188 B; RAM .data+.bss 96524 B of 98304; pool 335852 B of 344064"


def t_parse_build_line():
    assert bm.parse_build_line(LINE) == (573188, 96524, 98304)


def t_parse_build_line_in_log():
    log = "app  x\n" + LINE + "\npackage y\n"
    assert bm.parse_build_line(log) == (573188, 96524, 98304)


# c8e0599's build.py puts the RAM code (.ram_text) first (sm B1): the note as the merged base prints it
LINE_C8 = ("  ok    image 595188 B; RAM code .ram_text 20588 B of 32768; RAM .data+.bss 88036 B of 98304; "
           "pool 334584 B of 344064")


def t_parse_build_line_c8e0599():
    assert bm.parse_build_line(LINE_C8) == (595188, 88036, 98304)
    assert bm.slot_only_refusal(LINE_C8 + "\n        FAIL  image 595188 B exceeds the app slot\n")


# ram_layout = "packed" (one SRAM budget, build.py checks it with its spare): the note names .data+.bss inside the SRAM
# line (sm B4c: Algol's 10-channel USB trial); the RAM figure is .data+.bss as before, the limit the SRAM's size
LINE_PACKED = ("  ok    image 553356 B; SRAM 453540 B of 475136: RAM code 20224 B, .data+.bss 83368 B, pool 349948 B; "
               "free 21596 B (8192 kept spare)")


def t_parse_build_line_packed():
    assert bm.parse_build_line(LINE_PACKED) == (553356, 83368, 475136)
    assert bm.parse_build_line("x\n" + LINE_PACKED + "\ny\n") == (553356, 83368, 475136)
    assert bm.slot_only_refusal(LINE_PACKED + "\n        FAIL  image 553356 B exceeds the app slot\n")


def t_commit_label():
    # BUILD_INFO names the commit, flagged when tracked files were changed (sm B4c fix 1: a snapshot built from a
    # working tree named a commit it was not built from)
    assert bm.commit_label("b89bb7a\n", "") == "b89bb7a"
    assert bm.commit_label("b89bb7a\n", " M app/engine.c\n") == "b89bb7a (DIRTY: built with uncommitted changes)"
    assert bm.commit_label("", " M x\n") == "-"


def t_scratch_commit_untracked():
    # up U12a: scratch_commit and scratch_branch run git rev-parse and nothing else (no git status on a live tree);
    # an uncommitted file changes nothing in the label but the note says it was not checked; a trial copy's sentinel
    # in the tree root is still named (sm B4c fix 2's sentinel half)
    import subprocess
    import tempfile
    real, seen = subprocess.run, []

    def spy(cmd, *a, **k):
        if cmd[:1] == ["git"] and "-C" in cmd and cmd[cmd.index("-C") + 1] == spy.repo:
            seen.append(cmd[cmd.index("-C") + 2])
        return real(cmd, *a, **k)
    with tempfile.TemporaryDirectory() as t:
        spy.repo = t
        g = ["git", "-C", t, "-c", "user.name=t", "-c", "user.email=t@t"]
        subprocess.run(["git", "init", "-q", t], check=True)
        (Path(t) / "a.c").write_text("int a;\n")
        (Path(t) / ".git" / "info").mkdir(exist_ok=True)
        (Path(t) / ".git" / "info" / "exclude").write_text("base/\n")
        subprocess.run(g + ["add", "a.c"], check=True)
        subprocess.run(g + ["commit", "-q", "-m", "a"], check=True)
        head = subprocess.run(["git", "-C", t, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        (Path(t) / "base").mkdir()
        (Path(t) / "base" / "x.c").write_text("int x;\n")
        idx = (Path(t) / ".git" / "index").read_bytes()
        (Path(t) / "a.c").write_text("int a2;\n")                         # (a stale index entry: status would refresh it)
        (Path(t) / "new.c").write_text("int n;\n")
        bm.subprocess.run = spy
        try:
            want = f"{head} ({bm.UNCHECKED_NOTE})"
            assert bm.scratch_commit(t) == want, bm.scratch_commit(t)
            (Path(t) / ".b4_trial").write_text("clk\n")
            got = bm.scratch_commit(t)
            assert got.startswith(head + " (") and "trial copy's sentinel" in got and bm.UNCHECKED_NOTE in got, got
            assert bm.scratch_branch(t) in ("master", "main"), bm.scratch_branch(t)
            assert (Path(t) / ".git" / "index").read_bytes() == idx, "the index was rewritten"
            real(["git", "-C", t, "checkout", "-q", "--detach"], check=True)
            assert bm.scratch_branch(t) == "-", bm.scratch_branch(t)
        finally:
            bm.subprocess.run = real
        assert seen and all(c == "rev-parse" for c in seen), seen
    assert bm.scratch_commit("/nonexistent/u12a") == "-"
    assert "flash-tools" not in str(bm.PKG_DIR).lower(), bm.PKG_DIR


def t_parse_build_line_missing():
    try:
        bm.parse_build_line("nothing here")
    except ValueError:
        return
    raise AssertionError("no ValueError")


def t_gate():
    """the fit budget (582,588 B image since up U9's 0x94000 slot, 578,492 before; 96,256 B RAM: owner 2026-11-23: the
    slot less 3,072) enforced for the builds handed to people (Algol, BeatNick, Deep Hauser); the Loom-Roman Edition
    (every pack, never handed out: the ruling after Task 8) is gated on the physical slot (585,660) alone, its fit only
    reported"""
    assert bm.FIT == 582588 and bm.RAM_FIT == 96256 and bm.SLOT == 585660 and bm.FIT < bm.SLOT
    assert bm.SLOT - bm.FIT == 3072 and bm.SLOT == 581564 + 4096
    for b in ("algol", "beatnick", "deephauser"):
        assert bm.gate(b, 582588, 96256) == "ok", b
        assert bm.gate(b, 582589, 96256) == "FAIL", b
        assert bm.gate(b, 582588, 96257) == "FAIL", b
        assert bm.gate(b, 585661, 80000) == "FAIL", b
    assert bm.gate("loom-roman", 582588, 96256) == "ok"
    assert bm.gate("loom-roman", 582589, 96256) == "REPORT"   # over the fit, inside the slot: reported
    assert bm.gate("loom-roman", 585660, 96257) == "REPORT"
    assert bm.gate("loom-roman", 585661, 80000) == "REPORT"   # past the slot: reported too (song machine conflict 3,
                                                               # P7: no package, build.py refuses it; still tested)
    assert bm.gate("loom-roman", 600000, 99999) == "REPORT"
    assert bm.gate("other", 600000, 99999) == "REPORT"


def t_gate_twin():
    """(up R1, OWNER 2026-12-15) the JieLi row of an LLVM build is its twin: past the fit REPORT, past the slot
    JIELI-OVERSLOT, neither a failure; RAM past the fit still fails, and the LLVM image's own gate has no such
    allowance. Every committed manifest's JieLi row is a twin under --toolchain, none without it"""
    for b in ("algol", "beatnick", "deephauser"):
        assert bm.gate(b, 582588, 96256, True) == "ok", b
        assert bm.gate(b, 582589, 96256, True) == "REPORT" == bm.gate(b, 585660, 80000, True), b
        assert bm.gate(b, 585661, 96256, True) == "JIELI-OVERSLOT" == bm.gate(b, 605288, 87672, True), b
        assert bm.gate(b, 500000, 96257, True) == "FAIL" == bm.gate(b, 605288, 96257, True), b
        assert bm.gate(b, 605288, 87672) == "FAIL", b              # (the LLVM column, and any build without the key)
        assert bm.is_twin(b, "jieli") and bm.is_twin(b, "llvm") and not bm.is_twin(b, None), b
    assert bm.gate("loom-roman", 600000, 99999, True) == "REPORT"


def t_twin_overslot_run():
    """(up R1) a whole run with the twin past the slot alone: no package, the simulator still built, exit 0 and the table
    says JIELI-OVERSLOT; the same with the LLVM image past its gate, or with a second failed check in the twin: exit 1"""
    import contextlib
    import io
    import tempfile
    tmp = Path(tempfile.mkdtemp())
    saved = (bm.MATRIX, bm.sh, bm.subprocess.run, bm.run_llvm)
    size = "        ok    image 601552 B; RAM .data+.bss 87660 B of 98304; pool 334584 B of 344064\n"
    slot = "        FAIL  image 601552 B exceeds the app slot\n"
    ran = []

    def case(extra, limg):
        def fake_sh(cmd, cwd, logf, env=None):
            ran.append(cmd)
            Path(logf).write_text(size + slot + extra)
            return 0 if "--host" in cmd else 1
        bm.sh = fake_sh
        bm.run_llvm = lambda *a, **k: {"image": limg, "ram": 87660, "sha": "0" * 64, "delta": limg - 601552, "checks": {},
                                       "loader": "identical", "ir_step": "pass", "errors": []}
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = bm.main(["--only", "deephauser", "--no-tests", "--toolchain", "llvm", "--pkg-dir", str(tmp / "pkg")])
        return rc, out.getvalue()
    try:
        bm.MATRIX = str(tmp / "m")
        bm.subprocess.run = lambda cmd, **k: bm.subprocess.CompletedProcess(cmd, 0, "", "")
        rc, out = case("", 567956)
        assert rc == 0 and "JIELI-OVERSLOT" in out and "deephauser: package not published" in out, out
        assert any("--host" in c for c in ran), ran
        assert not list((tmp / "pkg").glob("*.fwsc")), list((tmp / "pkg").iterdir())
        rc, out = case("", 582589)
        assert rc == 1 and "the LLVM image 582589 B" in out, out
        rc, out = case("        FAIL  soft-double routines linked: [x]\n", 567956)
        assert rc == 1 and "build failed" in out, out
    finally:
        bm.MATRIX, bm.sh, bm.subprocess.run, bm.run_llvm = saved


def t_slot_only_refusal():
    """a REPORT_ONLY build refused by build.py for the slot alone goes on (simulator, tests); any other failed check, or
    no size line, stops it as before"""
    size = "        ok    image 582684 B; RAM .data+.bss 86096 B of 98304; pool 334584 B of 344064\n"
    slot = "        FAIL  image 582684 B exceeds the app slot\n      build: checks failed\n"
    assert bm.slot_only_refusal(size + slot)
    assert not bm.slot_only_refusal(size)                                  # (nothing refused)
    assert not bm.slot_only_refusal(slot)                                  # (no size line)
    assert not bm.slot_only_refusal(size + slot + "        FAIL  RAM region overflow\n")
    assert not bm.slot_only_refusal(size + "        FAIL  soft-double routines linked: [x]\n")
    assert bm.REPORT_ONLY == ("loom-roman",) and not set(bm.REPORT_ONLY) & set(bm.ENFORCED)


def t_step_env():
    """every step's environment: the build's name and manifest, and the outer LOOM_FIBER_LIVE (the live size) as it is"""
    e = bm.step_env("algol", "builds/algol.toml", {"LOOM_FIBER_LIVE": "1", "PATH": "/x"})
    assert e == {"LOOM_NAME": "algol", "LOOM_MANIFEST": "builds/algol.toml", "LOOM_FIBER_LIVE": "1"}, e
    e = bm.step_env("algol", "builds/algol.toml", {"PATH": "/x"})
    assert e == {"LOOM_NAME": "algol", "LOOM_MANIFEST": "builds/algol.toml"}, e
    e = bm.step_env("beatnick", "builds/beatnick.toml", {"LOOM_PHOTO_LIVE": "1", "LOOM_FIBER_LIVE": "0"})   # (ps P1)
    assert e == {"LOOM_NAME": "beatnick", "LOOM_MANIFEST": "builds/beatnick.toml", "LOOM_FIBER_LIVE": "0",
                 "LOOM_PHOTO_LIVE": "1"}, e


def t_isolated():
    a, b = bm.work_copy("algol"), bm.work_copy("beatnick")
    assert a != b
    import os
    # the shared tree: this one, or LOOM_SHARED_TREE's. Run inside a work copy, ROOT is that copy and says nothing about
    # the shared tree: name it there (without it this one check is left out, and said so)
    shared = Path(os.environ.get("LOOM_SHARED_TREE") or ROOT).resolve()
    if not os.environ.get("LOOM_SHARED_TREE") and Path(bm.MATRIX).resolve() in shared.parents:
        print("  note t_isolated: run inside a work copy without LOOM_SHARED_TREE: the shared tree not checked")
    else:
        for p in (a, b):
            p = Path(p)
            assert p != shared and shared not in p.parents and p not in shared.parents
    # (sm D1e) a gate run in a copy whose MATRIX points elsewhere names that root (FM1_MATRIX_EXPECT=PATH):
    # MATRIX must be exactly it; unset (or empty), the shared work copies' parent as always
    want = os.environ.get("FM1_MATRIX_EXPECT") or os.path.expanduser("~/fm1_matrix")
    assert bm.MATRIX == want and str(a) == f"{want}/algol", (bm.MATRIX, want)


def t_baseline():
    assert bm.baseline_cmp("loom-roman", "ab", "ab") == "match"
    assert bm.baseline_cmp("loom-roman", "ab", "cd") == "DIFFERS"
    assert bm.baseline_cmp("loom-roman", "ab", None) == "-"
    assert bm.baseline_cmp("algol", "ab", "ab") == "-"


def t_publish_name():
    assert bm.publish_name("algol", "pass", "ok") == "algol-dev.fwsc"
    assert bm.publish_name("loom", "pass", "REPORT") == "loom-dev.fwsc"
    assert bm.publish_name("algol", "FAIL", "ok") == "algol-dev.FAILED.fwsc"
    assert bm.publish_name("algol", "pass", "FAIL") == "algol-dev.FAILED.fwsc"
    assert bm.publish_name("algol", "skipped", "ok") == "algol-dev.UNTESTED.fwsc"


def t_publish_files():
    import tempfile
    d = Path(tempfile.mkdtemp())
    assert bm.publish(d, "x", b"abc", "pass", "ok") == "x-dev.fwsc"
    assert (d / "x-dev.fwsc").read_bytes() == b"abc" and (d / "x-dev.fwsc.sha256").exists()
    assert bm.publish(d, "x", b"abd", "FAIL", "ok") == "x-dev.FAILED.fwsc"        # the stale good one is removed
    assert sorted(p.name for p in d.iterdir()) == ["x-dev.FAILED.fwsc", "x-dev.FAILED.fwsc.sha256"]
    assert bm.publish(d, "x", b"abd", "skipped", "ok") == "x-dev.UNTESTED.fwsc"
    assert sorted(p.name for p in d.iterdir()) == ["x-dev.UNTESTED.fwsc", "x-dev.UNTESTED.fwsc.sha256"]
    assert bm.publish(d, "x", None, "FAIL", "FAIL") is None                       # nothing built: nothing left
    assert list(d.iterdir()) == []


def t_hardcoded_names_detects():
    assert bm.hardcoded_names("run x $B/host/loom_host a\n") == [1]
    assert bm.hardcoded_names("ok\n[ -f $B/loom.fwsc ]\n") == [2]
    assert bm.hardcoded_names("run host-build sh build.sh --host\n") == [1]
    assert bm.hardcoded_names("sh build.sh --web >/dev/null\n") == [1]
    assert bm.hardcoded_names("sh build.sh --host $MF\n# loom_host in a comment\nx # loom.fwsc\n") == []


def t_scripts_take_the_build_from_env():
    for f in bm.TEST_SCRIPTS:
        text = (ROOT / f).read_text()
        assert bm.hardcoded_names(text) == [], (f, bm.hardcoded_names(text))
        assert "LOOM_NAME" in text, f
    assert "LOOM_MANIFEST" in (ROOT / "tests/run_tests.sh").read_text()


def t_res_bounds():
    """the resource image inside the region (app.h APP_RES_BASE 0xAB000, 22 sectors: to 0xC1000), not empty"""
    assert bm.res_bounds_ok(0xAB000, 88476)
    assert bm.res_bounds_ok(0xAB000, 0x16000)                       # the whole region
    assert not bm.res_bounds_ok(0xAB000 - 1, 16)                    # starts below it
    assert not bm.res_bounds_ok(0xAB000, 0x16001)                   # ends at 0xC1001
    assert not bm.res_bounds_ok(0xAB000, 0)                         # nothing to write


def t_res_protected():
    """with a region wide enough to hold them, only the protected clauses reject (up U9's set: SMP_REG2
    0x94000..0x96FFF, V15's Bluetooth data and voices 0xE9000..0xFBFFF): never inside a written range"""
    wide = (0x90000, 0x100000)
    assert bm.PROTECTED == ((0x94000, 0x97000), (0xE9000, 0xFC000))
    assert not bm.res_bounds_ok(0x93000, 0x2000, region=wide)       # runs into 0x94000
    assert not bm.res_bounds_ok(0x96000, 0x2000, region=wide)       # SMP_REG2's last sector
    assert not bm.res_bounds_ok(0xE8000, 0x2000, region=wide)       # runs into 0xE9000
    assert not bm.res_bounds_ok(0xE9000, 0x1000, region=wide)       # the Bluetooth data
    assert not bm.res_bounds_ok(0xEA000, 0x1000, region=wide)       # the voices
    assert bm.res_bounds_ok(0xE8000, 0x1000, region=wide)           # ends where it starts
    assert bm.res_bounds_ok(0x97000, 0x1000, region=wide)           # just after SMP_REG2
    assert bm.res_bounds_ok(0xFC000, 0x1000, region=wide)           # just after the voices
    assert bm.res_bounds_ok(0x93000, 0x1000, region=wide)           # ends where SMP_REG2 starts
    assert not bm.res_bounds_ok(0x94800, 0x10, region=wide)         # inside
    assert not bm.res_bounds_ok(0x93000, 0x6B000, region=wide)      # over both
    assert not bm.res_bounds_ok(0x97000, 0x1000, region=wide, protected=((0x97800, 0x97900),))   # injected


def t_app_res_base():
    """the base is app.h's, parsed (the matrix checks the tree's own)"""
    assert bm.app_res_base("#define APP_RES_BASE 0xAB000u  /* x */\n") == 0xAB000
    assert bm.app_res_base((ROOT / "app" / "app.h").read_text()) == 0xAB000
    try:
        bm.app_res_base("nothing")
    except ValueError:
        return
    raise AssertionError("no ValueError")


def t_res_published():
    """a fake run of the three manifests: each package with its resource image and its source archive beside it,
    named after the package (fm1_install.py takes PKG-res.bin beside PKG.fwsc); a bad image is not published. The
    archive is the owner's snapshot of the whole tree as built (every manifest, splash and note, docs/superpowers,
    port/), without build output, bytecode, .git or .superpowers, with BUILD_INFO.txt naming the manifest and the
    package's sha256"""
    import tarfile
    import tempfile
    from types import SimpleNamespace
    tmp = Path(tempfile.mkdtemp())
    pkg_dir, saved = tmp / "pkg", (bm.steps, bm.MATRIX, bm.pkg_regions_error)
    bm.pkg_regions_error = lambda pkg: None     # (its fake packages have no app table: fwsc_regions_test.py)
    bm.MATRIX = str(tmp / "m")

    def fake(build, name, r, args, logdir, res_len=88476):
        wc = Path(bm.work_copy(build))
        (wc / "app" / "build").mkdir(parents=True, exist_ok=True)
        (wc / "app" / "app.h").write_text("#define APP_RES_BASE 0xAB000u\n")
        (wc / "README.md").write_text(build)
        (wc / "builds").mkdir(exist_ok=True)
        for f in (ROOT / "builds").iterdir():                     # the real manifests, splashes and notes
            (wc / "builds" / f.name).write_bytes(f.read_bytes())
        for f in ("build.sh", "base/device/x.c", "app/x.c", "tools/x.py", "tests/x.sh", "docs/MANUAL.md",
                  "docs/img/a.png", "port/notes.txt", "docs/superpowers/plans/p.md", "docs/feedback-2026-10-21.md",
                  "docs/test-plan-2026-10-21.md", "build_matrix_g2a_t2.log", ".superpowers", "build/junk",
                  "app/build/junk", "tools/__pycache__/x.pyc", ".git/HEAD", "base/.git", "tools/.superpowers/x"):
            (wc / f).parent.mkdir(parents=True, exist_ok=True)
            (wc / f).write_text(f)
        r["src_files"] = bm.source_files(wc)
        r["sha"] = "ab" * 32
        (wc / "app" / "build" / f"{name}-res.bin").write_bytes(bytes(res_len))
        r["tests"], r["image"], r["ram"], r["ram_max"] = "pass", 500000, 1, 2
        return b"pkg-" + build.encode()
    try:
        bm.steps = fake
        args = SimpleNamespace(no_tests=False, pkg_dir=pkg_dir)
        for b in ("algol", "beatnick", "loom-roman"):
            r = bm.run_one(b, args, tmp)
            assert not r["errors"], r["errors"]
        names = sorted(p.name for p in pkg_dir.iterdir())
        for n in ("algol", "beatnick", "loom"):
            for f in ("-dev.fwsc", "-dev-res.bin", "-dev-src.tar.gz"):
                assert n + f in names and n + f + ".sha256" in names, (n + f, names)
            assert (pkg_dir / f"{n}-dev-res.bin").read_bytes() == bytes(88476)
            with tarfile.open(pkg_dir / f"{n}-dev-src.tar.gz") as t:
                got = t.getnames()
            assert f"{n}-dev-src/README.md" in got and not any("/build/" in x for x in got), got
            rel = {x.split("/", 1)[1] for x in got}
            b = "loom-roman" if n == "loom" else n
            for keep in ("build.sh", "base/device/x.c", "app/x.c", "tools/x.py", "tests/x.sh", "docs/MANUAL.md",
                         "docs/img/a.png", "port/notes.txt", "docs/superpowers/plans/p.md", "docs/feedback-2026-10-21.md",
                         "docs/test-plan-2026-10-21.md", "build_matrix_g2a_t2.log", "BUILD_INFO.txt",
                         *(f"builds/{f.name}" for f in (ROOT / "builds").iterdir())):
                assert keep in rel, (n, keep)
            for x in rel:
                parts = x.split("/")
                assert parts[0] != "build" and not x.startswith("app/build/"), (n, x)
                assert ".git" not in parts and ".superpowers" not in parts and "__pycache__" not in parts, (n, x)
            with tarfile.open(pkg_dir / f"{n}-dev-src.tar.gz") as t:
                info = t.extractfile(f"{n}-dev-src/BUILD_INFO.txt").read().decode()
            assert f"manifest: builds/{b}.toml" in info and "ab" * 32 in info and f"{n}-dev.fwsc" in info, info
        assert len(names) == 18, names
        bm.steps = lambda *a: fake(*a, res_len=0x16001)            # over the region: an error, nothing beside
        r = bm.run_one("algol", args, tmp)
        assert r["errors"] and "res" in r["errors"][0], r["errors"]
        assert r["published"] == "algol-dev.FAILED.fwsc"
        left = sorted(p.name for p in pkg_dir.iterdir() if p.name.startswith("algol"))
        assert left == ["algol-dev.FAILED-src.tar.gz", "algol-dev.FAILED-src.tar.gz.sha256",   # (its source kept)
                        "algol-dev.FAILED.fwsc", "algol-dev.FAILED.fwsc.sha256"], left
    finally:
        bm.steps, bm.MATRIX, bm.pkg_regions_error = saved


def t_build_info_song_live():
    """(song machine Task 18) a package built with the song machine offered (LOOM_SONG_LIVE=1 in the environment: the
    Deep Hauser demo) says so in its BUILD_INFO.txt, and its rebuild line carries it; without it, as before"""
    import os
    saved = os.environ.pop("LOOM_SONG_LIVE", None)
    packs = {k: os.environ.pop(k) for k in ("LOOM_FIBER_LIVE", "LOOM_PHOTO_LIVE") + bm.FUGUE_ENV
             if k in os.environ}                                                                       # (P1 fix 1, F2:
    try:                                                     # a live-size matrix run's environment is not this test's)
        plain = bm.build_info("deephauser", "deephauser-dev.fwsc", "ab", "c0", "now")
        assert "rebuild: ./build.sh --manifest builds/deephauser.toml\n" in plain and "LOOM_SONG_LIVE" not in plain, plain
        os.environ["LOOM_SONG_LIVE"] = "1"
        live = bm.build_info("deephauser", "deephauser-dev.fwsc", "ab", "c0", "now")
        assert "rebuild: LOOM_SONG_LIVE=1 ./build.sh --manifest builds/deephauser.toml\n" in live, live
        assert "env: LOOM_SONG_LIVE=1" in live, live
    finally:
        os.environ.pop("LOOM_SONG_LIVE", None)
        if saved is not None:
            os.environ["LOOM_SONG_LIVE"] = saved
        os.environ.update(packs)


def t_build_info_options():
    """(sm RC1) the manifest's fm1-base opt-ins in BUILD_INFO.txt, one line each: cpu_clock = 396 (Deep
    Hauser's own; every build's since up R1) with its Puya gate; a trial copy's marked line likewise (its comment left out); a manifest without one, none"""
    import tempfile
    for b in ("algol", "beatnick", "deephauser", "loom-roman"):
        info = bm.build_info(b, f"{b}-dev.fwsc", "ab", "c0", "now")
        assert info.count("option:") == 1 and f"option: cpu_clock = 396 (fm1-base opt-in, builds/{b}.toml; raised over " \
            "the Puya P25Q80 (0x856014) only: FM1B_CPU396_PART_OK)\n" in info, info
    with tempfile.TemporaryDirectory() as t:
        m = Path(t) / "x.toml"
        m.write_text('name = "algol"\n')
        info = bm.build_info("algol", "a.fwsc", "ab", "c0", "now", manifest=m)
        assert "option:" not in info, info                   # (a manifest without one: none)
        m.write_text('name = "algol"\ninput_hz = 5000   # B4 trial variant (tools/trial_b4.sh scan): never\n'
                     'cpu_clock = 360\nusb_audio_channels = 10\n')
        info = bm.build_info("algol", "a.fwsc", "ab", "c0", "now", manifest=m)
        assert "option: input_hz = 5000 (fm1-base opt-in, builds/algol.toml)\n" in info, info
        assert "option: usb_audio_channels = 10 (" in info and "cpu_clock" not in info, info   # (360: the stock)


def t_build_info_pack_live():
    """(ps P1, ruling C2) the packs' live flags as the environment gave them (LOOM_FIBER_LIVE, LOOM_PHOTO_LIVE: a demo
    or a live-size package) in BUILD_INFO.txt and its rebuild line, after LOOM_SONG_LIVE; unset: as before"""
    import os
    keys = ("LOOM_SONG_LIVE", "LOOM_FIBER_LIVE", "LOOM_PHOTO_LIVE") + bm.FUGUE_ENV
    saved = {k: os.environ.pop(k) for k in keys if k in os.environ}
    try:
        plain = bm.build_info("beatnick", "beatnick-dev.fwsc", "ab", "c0", "now")
        assert "rebuild: ./build.sh --manifest builds/beatnick.toml\n" in plain and "_LIVE" not in plain, plain
        os.environ.update({"LOOM_SONG_LIVE": "1", "LOOM_PHOTO_LIVE": "1"})
        live = bm.build_info("beatnick", "beatnick-dev.fwsc", "ab", "c0", "now")
        assert "rebuild: LOOM_SONG_LIVE=1 LOOM_PHOTO_LIVE=1 ./build.sh --manifest builds/beatnick.toml\n" in live, live
        assert "env: LOOM_SONG_LIVE=1" in live and "env: LOOM_PHOTO_LIVE=1" in live and "FIBER" not in live, live
        os.environ["LOOM_FIBER_LIVE"] = "0"
        held = bm.build_info("beatnick", "beatnick-dev.fwsc", "ab", "c0", "now")
        assert "rebuild: LOOM_SONG_LIVE=1 LOOM_FIBER_LIVE=0 LOOM_PHOTO_LIVE=1 ./build.sh" in held, held
    finally:
        for k in keys:
            os.environ.pop(k, None)
        os.environ.update(saved)


def t_build_info_fugue_live():
    """(fg T16 fix2, review m-5) the fugue demo's package (LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 in the environment, from
    the fugue branch merged onto the upstream merge, LOOM_SCRATCH naming that tree): BUILD_INFO.txt carries the fugue's
    flag and its rebuild line both live flags, so it makes the same image (the manifest holds the fugue back), a cut's
    flag (LOOM_FUGUE_PIC=0) too; the commit's repo is LOOM_SCRATCH's, this tree only when it is unset"""
    import os
    keys = ("LOOM_SONG_LIVE", "LOOM_FIBER_LIVE", "LOOM_PHOTO_LIVE", "LOOM_SCRATCH") + bm.FUGUE_ENV
    saved = {k: os.environ.pop(k) for k in keys if k in os.environ}
    try:
        plain = bm.build_info("deephauser", "deephauser-dev.fwsc", "ab", "c0", "now")
        assert "FUGUE" not in plain and f"scratch commit: c0 ({bm.SCRATCH}, branch" in plain, plain
        assert bm.scratch_repo() == bm.SCRATCH, bm.scratch_repo()
        os.environ.update({"LOOM_SONG_LIVE": "1", "LOOM_FUGUE_LIVE": "1", "LOOM_SCRATCH": "/nonexistent/fg_merged"})
        live = bm.build_info("deephauser", "deephauser-fuguedemo.fwsc", "ab", "c0", "now")
        assert "rebuild: LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 ./build.sh --manifest builds/deephauser.toml\n" in live, live
        assert "env: LOOM_SONG_LIVE=1" in live and "env: LOOM_FUGUE_LIVE=1" in live, live
        assert "scratch commit: c0 (/nonexistent/fg_merged, branch -;" in live and "v012_merge" not in live, live
        assert bm.scratch_commit() == "-", bm.scratch_commit()       # (no repo there: nothing named)
        os.environ["LOOM_FUGUE_PIC"] = "0"
        cut = bm.build_info("deephauser", "deephauser-fuguedemo.fwsc", "ab", "c0", "now")
        assert "rebuild: LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_FUGUE_PIC=0 ./build.sh" in cut, cut
    finally:
        for k in keys:
            os.environ.pop(k, None)
        os.environ.update(saved)


def t_pkg_regions_refused():
    """(sm B1 fix 1) a package whose app table cannot be read, or that declares VM / BTIF a wipe would erase over a
    protected range, is refused: run_one records the error and the gate is FAIL; nothing is published (sm B2-0)"""
    assert bm.pkg_regions_error(b"pkg-demo").startswith("package: its app table unreadable")
    import tempfile
    from types import SimpleNamespace
    tmp = Path(tempfile.mkdtemp())
    saved = (bm.steps, bm.MATRIX, bm.pkg_regions_error)
    bm.MATRIX = str(tmp / "m")
    (tmp / "pkg").mkdir()

    def fake(build, name, r, args, logdir):
        wc = Path(bm.work_copy(build))
        (wc / "app" / "build").mkdir(parents=True, exist_ok=True)
        (wc / "app" / "app.h").write_text("#define APP_RES_BASE 0xAB000u\n")
        (wc / "app" / "build" / f"{name}-res.bin").write_bytes(bytes(88900))
        r["image"], r["ram"], r["ram_max"], r["sha"] = 566816, 1, 2, "ab" * 32
        r["tests"] = "skipped" if args.no_tests else "pass"
        return b"pkg-demo"
    try:
        bm.steps = fake
        bm.pkg_regions_error = lambda pkg: "package: a wipe would erase VM 0x93000+0x56000"
        # (sm B2-0, m3) a refused package is published under no name: not FAILED, not UNTESTED (--no-tests), not
        # --name's; the variants of earlier runs go
        for no_tests, as_name in ((False, None), (True, None), (False, "dh-x"), (True, "dh-x")):
            for stale in ("deephauser-dev.fwsc", "deephauser-dev.FAILED.fwsc", "deephauser-dev.UNTESTED.fwsc",
                          "dh-x.fwsc"):
                (tmp / "pkg" / stale).write_bytes(b"old")
            r = bm.run_one("deephauser", SimpleNamespace(no_tests=no_tests, pkg_dir=tmp / "pkg", name=as_name), tmp)
            assert any(e.startswith("package: a wipe would erase") for e in r["errors"]), r["errors"]
            assert r["published"] is None, (no_tests, as_name, r["published"])
            left = sorted(p.name for p in (tmp / "pkg").iterdir())
            assert not [f for f in left if (f.startswith("dh-x") if as_name else f.startswith("deephauser-dev"))], \
                (no_tests, as_name, left)
    finally:
        bm.steps, bm.MATRIX, bm.pkg_regions_error = saved


def t_publish_as_name():
    """(song machine Task 18 fix 1, review m3) --name PKG: the package, its resource image and source archive published
    as PKG.fwsc, PKG-res.bin, PKG-src.tar.gz (each with its .sha256), the archive under PKG-src/ with a BUILD_INFO.txt
    naming PKG.fwsc and what the matrix gave it (tests skipped); the NAME-dev* files of the regular build untouched; a
    failed build never published under the name; --name takes one build"""
    import tarfile
    import tempfile
    from types import SimpleNamespace
    tmp = Path(tempfile.mkdtemp())
    pkg_dir, saved = tmp / "pkg", (bm.steps, bm.MATRIX, bm.pkg_regions_error)
    bm.MATRIX = str(tmp / "m")
    bm.pkg_regions_error = lambda pkg: None     # (b"pkg-demo" has no app table: tests/host/fwsc_regions_test.py)
    pkg_dir.mkdir(parents=True)
    (pkg_dir / "deephauser-dev.fwsc").write_bytes(b"regular")      # (the regular build's, kept)

    def fake(build, name, r, args, logdir, tests="skipped"):
        wc = Path(bm.work_copy(build))
        (wc / "app" / "build").mkdir(parents=True, exist_ok=True)
        (wc / "app" / "app.h").write_text("#define APP_RES_BASE 0xAB000u\n")
        (wc / "README.md").write_text(build)
        r["src_files"] = bm.source_files(wc)
        r["sha"] = "cd" * 32
        (wc / "app" / "build" / f"{name}-res.bin").write_bytes(bytes(88900))
        r["tests"], r["image"], r["ram"], r["ram_max"] = tests, 566816, 1, 2
        return b"pkg-demo"
    try:
        bm.steps = fake
        args = SimpleNamespace(no_tests=True, pkg_dir=pkg_dir, name="deephauser-songdemo")
        r = bm.run_one("deephauser", args, tmp)
        assert not r["errors"], r["errors"]
        assert r["published"] == "deephauser-songdemo.fwsc", r["published"]
        names = sorted(p.name for p in pkg_dir.iterdir())
        assert names == ["deephauser-dev.fwsc", "deephauser-songdemo-res.bin", "deephauser-songdemo-res.bin.sha256",
                         "deephauser-songdemo-src.tar.gz", "deephauser-songdemo-src.tar.gz.sha256",
                         "deephauser-songdemo.fwsc", "deephauser-songdemo.fwsc.sha256"], names
        assert (pkg_dir / "deephauser-dev.fwsc").read_bytes() == b"regular"
        assert (pkg_dir / "deephauser-songdemo.fwsc.sha256").read_text().endswith("  deephauser-songdemo.fwsc\n")
        with tarfile.open(pkg_dir / "deephauser-songdemo-src.tar.gz") as t:
            got = t.getnames()
            info = t.extractfile("deephauser-songdemo-src/BUILD_INFO.txt").read().decode()
        assert all(x.startswith("deephauser-songdemo-src/") for x in got), got
        assert "package: deephauser-songdemo.fwsc\n" in info and "UNTESTED" not in info and "-dev" not in info, info
        assert "matrix: published under --name deephauser-songdemo; tests skipped, gate ok" in info, info
        bm.steps = lambda *a: fake(*a, tests="FAIL")                 # a failed run: nothing left under the name
        r = bm.run_one("deephauser", args, tmp)
        assert r["published"] is None, r["published"]
        assert sorted(p.name for p in pkg_dir.iterdir()) == ["deephauser-dev.fwsc"]
        for argv in (["--name", "x"], ["--only", "algol,beatnick", "--name", "x"], ["--only", "algol", "--name", "../x"]):
            try:
                bm.main(argv)
            except SystemExit as e:
                assert "--name" in str(e.code), e.code
                continue
            raise AssertionError(f"{argv}: no refusal")
    finally:
        bm.steps, bm.MATRIX, bm.pkg_regions_error = saved


LLVM_LOG = """loader: image 15368 B at 0x1c0a800 (JieLi's toolchain: toolchain = "llvm" builds the app only)
  ok    image 474148 B; RAM code .ram_text 19728 B of 24576; RAM .data+.bss 83896 B of 98304; pool 334580 B of 344064
llvm-check mul64: pass
llvm-check loader: identical to the JieLi twin (loader.bin 8abbcae4, ota.bin 5b9ff89a; twin /m/deephauser/app/build/loader)
llvm-check ir: ok (cpu396_ir_check on unity.ll)
package  none: toolchain = "llvm" (FM1B_LLVM_PKG=1 not set; builds/LLVM_TRIAL.md)
"""


def t_llvm_checks():
    """(up U12c) build.py's llvm-check lines read as pass / fail; a missing line is absent"""
    c = bm.llvm_checks(LLVM_LOG)
    assert {k: v[0] for k, v in c.items()} == {"mul64": True, "loader": True, "ir": True}, c
    bad = LLVM_LOG.replace("mul64: pass", "mul64: BLOCKED: XHIT f@1").replace("ir: ok", "ir: FAILED: x")
    c = bm.llvm_checks(bad.replace("llvm-check loader: identical to the JieLi twin", "llvm-check loader: REFUSED: y"))
    assert {k: v[0] for k, v in c.items()} == {"mul64": False, "loader": False, "ir": False}, c
    assert "XHIT f@1" in c["mul64"][1]
    assert set(bm.llvm_checks(LLVM_LOG.replace("llvm-check ir: ok (cpu396_ir_check on unity.ll)\n", ""))) == {"mul64", "loader"}


def t_build_info_toolchain():
    """(up U12c) BUILD_INFO without --toolchain: no toolchain line and the rebuild line as before (the default path);
    --toolchain jieli / llvm: the forced JieLi line, llvm's with the LLVM toolchain's release and full sha256"""
    plain = bm.build_info("deephauser", "deephauser-dev.fwsc", "ab", "c0", "now")
    assert "toolchain" not in plain and "rebuild: ./build.sh --manifest builds/deephauser.toml\n" in plain, plain
    j = bm.build_info("deephauser", "deephauser-dev.fwsc", "ab", "c0", "now", toolchain="jieli")
    assert "toolchain: jieli (forced" in j and "rebuild: FM1B_TOOLCHAIN=jieli ./build.sh" in j and "pi32v2" not in j, j
    llv = bm.build_info("deephauser", "deephauser-dev.fwsc", "ab", "c0", "now", toolchain="llvm")
    assert "toolchain: jieli (forced" in llv and "pi32v2-llvm 23.1.6-2" in llv, llv
    assert "b9aa6878a3e9863d54f7dea96ec5dd2e4f438b02a1503f7b042fa601bb5e4c22" in llv, llv


def t_llvm_column():
    """(up U12c) --toolchain llvm's column on a faked build (rsync and the shell steps stubbed): its own work copy,
    FM1B_TOOLCHAIN=llvm, FM1B_LLVM_PKG=0, the JieLi row's loader/ as FM1B_LOADER_TWIN, LOOM_TESTS=ir for the IR step;
    every check passing gives no error and a table row; a loader differing from the JieLi row's, a failing check, a
    missing check line, a failing IR step: each an error. No package is left in the column's work copy"""
    import tempfile
    tmp = Path(tempfile.mkdtemp())
    saved = (bm.MATRIX, bm.sh, bm.subprocess.run)
    calls = []

    def run(log=LLVM_LOG, ota=b"o", ir=0):
        def fake_sh(cmd, cwd, logf, env=None):
            calls.append((cmd, cwd, dict(env or {})))
            if cmd.startswith("./build.sh"):
                b = Path(cwd) / "app" / "build"
                (b / "loader").mkdir(parents=True, exist_ok=True)
                (b / "loader" / "loader.bin").write_bytes(b"l")
                (b / "loader" / "ota.bin").write_bytes(ota)
                (b / "deephauser.bin").write_bytes(b"img")
                (b / "deephauser-llvm.fwsc").write_bytes(b"p")
                Path(logf).write_text(log)
                return 0
            Path(logf).write_text("IR tests passed\n" if not ir else "IR TESTS FAILED\n")
            return ir
        bm.sh = fake_sh
        return bm.run_llvm("deephauser", "deephauser", tmp, 500316)
    try:
        bm.MATRIX = str(tmp / "m")
        bm.subprocess.run = lambda cmd, **k: bm.subprocess.CompletedProcess(cmd, 0)
        j = Path(bm.work_copy("deephauser")) / "app" / "build" / "loader"
        j.mkdir(parents=True)
        (j / "loader.bin").write_bytes(b"l")
        (j / "ota.bin").write_bytes(b"o")
        L = run()
        assert not L["errors"] and L["image"] == 474148 and L["delta"] == 474148 - 500316, L
        assert L["loader"] == "identical" and L["ir_step"] == "pass", L
        b, i = calls[0], calls[1]
        assert b[1] == bm.llvm_work_copy("deephauser") != bm.work_copy("deephauser"), b
        assert b[2]["FM1B_TOOLCHAIN"] == "llvm" and b[2]["FM1B_LLVM_PKG"] == "0", b
        assert b[2]["FM1B_LOADER_TWIN"] == f"{bm.work_copy('deephauser')}/app/build/loader", b
        assert i[0] == "sh tests/run_tests.sh" and i[2]["LOOM_TESTS"] == "ir" and i[2]["LOOM_MANIFEST"] == "builds/deephauser.toml", i
        assert not list((Path(bm.llvm_work_copy("deephauser")) / "app" / "build").glob("*.fwsc")), "a package left"
        t = bm.table_llvm([{"build": "deephauser", "llvm": L}])
        assert "474,148" in t and "-26,168" in t and "pass / identical" in t, t
        assert bm.table_llvm([{"build": "algol"}]).count("\n") == 1, "a row without the column has no LLVM row"
        L = run(ota=b"x")
        assert L["loader"] == "DIFFERS" and any("not the JieLi row's" in e for e in L["errors"]), L
        L = run(log=LLVM_LOG.replace("mul64: pass", "mul64: BLOCKED: XHIT f@1"))
        assert any("mul64: BLOCKED: XHIT f@1" in e for e in L["errors"]), L
        L = run(log=LLVM_LOG.replace("llvm-check ir: ok (cpu396_ir_check on unity.ll)\n", ""))
        assert any("no llvm-check ir line" in e for e in L["errors"]), L
        L = run(ir=1)
        assert L["ir_step"] == "FAIL" and any("IR steps" in e for e in L["errors"]), L
    finally:
        bm.MATRIX, bm.sh, bm.subprocess.run = saved


def t_llvm_fit_gate():
    """(up U12c fix, review I1) main with --toolchain llvm: an LLVM image over the fit fails the run (exit 1, said so)
    though its JieLi row and every check pass; at the fit it passes; a REPORT_ONLY build's LLVM image over it does not
    fail (run_one and run_llvm stubbed: main's own decision)"""
    import io
    import contextlib
    import tempfile
    saved = (bm.run_one, bm.run_llvm, bm.MATRIX)
    got = {}

    def row(b, args, logdir):
        return {"build": b, "image": 500000, "ram": 90000, "sha": "ab" * 32, "tests": "ok", "errors": [],
                "published": None, "res_len": 0}

    def llvm(image):
        return lambda b, name, logdir, jimg: {"image": image, "ram": 90000, "delta": image - jimg, "sha": "cd" * 32,
                                               "checks": {"mul64": (True, "pass"), "loader": (True, "x"),
                                                          "ir": (True, "ok")},
                                               "loader": "identical", "ir_step": "pass", "errors": []}
    try:
        bm.run_one, bm.MATRIX = row, tempfile.mkdtemp()      # (never the shared work copies)
        for k, b, image in (("over", "deephauser", bm.FIT + 1), ("at", "deephauser", bm.FIT),
                            ("report", "loom-roman", bm.FIT + 1)):
            bm.run_llvm = llvm(image)
            so = io.StringIO()
            with contextlib.redirect_stdout(so):
                got[k] = (bm.main(["--only", b, "--toolchain", "llvm"]), so.getvalue())
    finally:
        bm.run_one, bm.run_llvm, bm.MATRIX = saved
    assert got["over"][0] == 1 and "the LLVM image" in got["over"][1] and "over its gate" in got["over"][1], got["over"]
    assert got["at"][0] == 0 and "the LLVM image" not in got["at"][1], got["at"]
    assert got["report"][0] == 0 and "the LLVM image" not in got["report"][1], got["report"]


def t_toolchain_rows():
    """(up U12c) the JieLi row's environment: unchanged without --toolchain (no FM1B_TOOLCHAIN), FM1B_TOOLCHAIN=jieli
    with it; a manifest that sets toolchain itself is refused without --toolchain; (up U14L, U12j's m2) every committed
    manifest sets toolchain = llvm"""
    import tempfile
    from types import SimpleNamespace
    tmp = Path(tempfile.mkdtemp())
    saved = (bm.MATRIX, bm.sh, bm.subprocess.run, bm.ROOT)
    envs = []

    def fake_sh(cmd, cwd, logf, env=None):
        envs.append(dict(env or {}))
        Path(logf).write_text(LINE + "\n")
        return 1                                     # (stop after the first step: the environment is the point)
    try:
        bm.MATRIX, bm.sh = str(tmp / "m"), fake_sh
        bm.subprocess.run = lambda cmd, **k: bm.subprocess.CompletedProcess(cmd, 0)
        for tc in (None, "jieli", "llvm"):
            r = {"errors": []}
            bm.steps("deephauser", "deephauser", r, SimpleNamespace(no_tests=True, toolchain=tc), tmp)
        assert "FM1B_TOOLCHAIN" not in envs[0] and envs[1]["FM1B_TOOLCHAIN"] == "jieli" == envs[2]["FM1B_TOOLCHAIN"], envs
        bm.steps("deephauser", "deephauser", {"errors": []}, SimpleNamespace(no_tests=True), tmp)
        assert "FM1B_TOOLCHAIN" not in envs[3], envs[3]
        root = tmp / "tree"
        (root / "builds").mkdir(parents=True)
        (root / "builds" / "deephauser.toml").write_text('name = "deephauser"\ntoolchain = "llvm"\n')
        bm.ROOT = root
        try:
            bm.main(["--only", "deephauser"])
            raise AssertionError("a manifest with toolchain ran without --toolchain")
        except SystemExit as e:
            assert "sets toolchain itself" in str(e.code), e.code
        mts = {b: bm.manifest_toolchain(ROOT / "builds" / f"{b}.toml") for b in ("algol", "beatnick", "deephauser",
                                                                                   "loom-roman")}
        assert mts == dict.fromkeys(mts, "llvm"), f"the committed manifests set toolchain = llvm (up U14L): {mts}"
    finally:
        bm.MATRIX, bm.sh, bm.subprocess.run, bm.ROOT = saved


if __name__ == "__main__":
    n = 0
    for k, f in sorted(globals().items()):
        if k.startswith("t_"):
            f()
            n += 1
            print("ok", k)
    print(f"{n} passed")
