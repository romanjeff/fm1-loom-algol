#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The build matrix: every builds/*.toml built and tested in its own work copy, and a size table.

    python3 tools/build_matrix.py [--only b1,b2] [--no-tests] [--baseline SHA] [--pkg-dir DIR] [--name PKG]
                                  [--toolchain jieli|llvm]

--toolchain (LOOM-8 up U12c): jieli forces each build's row to JieLi's toolchain (FM1B_TOOLCHAIN=jieli: a manifest's
own toolchain = "llvm" overridden; the JieLi twin of an LLVM candidate). llvm does the same and adds an LLVM column:
after each build's JieLi row, the build again under the open LLVM (FM1B_TOOLCHAIN=llvm, FM1B_OPEN_TC or
~/.pi32v2-llvm/current/bin) in its own work copy ~/fm1_matrix/B-llvm, with build.py's gate reported (its
"llvm-check" lines: the 64-bit multiply scan, the update loader against the JieLi row's (FM1B_LOADER_TWIN), the
cpu396 IR check) and, here again, the two loaders' sha256 compared and tests/run_tests.sh's IR steps run on the LLVM
IR (LOOM_TESTS=ir; with --no-tests too). The LLVM column publishes no package (FM1B_LLVM_PKG=0: LLVM candidates are
build.py --release's, builds/LLVM_TRIAL.md); a failing check, or a loader differing from the JieLi row's, fails the
run. The JieLi rows and their packages are as without the option, and BUILD_INFO names the toolchain (with the LLVM
toolchain's release and full sha256 when the column was built). Without --toolchain, a manifest that sets toolchain
itself is refused (say which row you mean): since up U14L (the owner's switch, 2026-12-06) every committed manifest
sets toolchain = "llvm", so every run names --toolchain (an argument error such as --name's is reported first).

Runs inside WSL (it calls ./build.sh, sh tests/run_tests.sh, sh tests/host/port_all.sh in each copy; the environment
is wsl/env.sh). Per manifest B (builds/B.toml), sequentially:
  1. rsync -a --delete --delete-excluded the tree to ~/fm1_matrix/B/ (/build, /app/build and /.superpowers left
     out, so the copy is built from clean: two builds never share an output directory, the .bin being named by `name`);
  2. ./build.sh --manifest builds/B.toml, then ./build.sh --host --manifest builds/B.toml;
  3. sh tests/run_tests.sh and sh tests/host/port_all.sh, unless --no-tests. Every step gets LOOM_NAME=<name> and
     LOOM_MANIFEST=builds/B.toml in its environment: run_tests.sh and lookahead_test.sh read them for the simulator,
     the package and the manifest of the build under test (unset: the default loom build); and LOOM_FIBER_LIVE and
     LOOM_PHOTO_LIVE as the matrix was given them (unset: each pack's default, tools/packs.py: Fiber Art offered since
     its Task 10, PhotoSynthesis since its checkpoint 3, ps P9; LOOM_PHOTO_LIVE=0 python3 tools/build_matrix.py ...:
     the pack held back; a manifest never sets them);
  4. image / RAM from build.py note "image N B; [RAM code .ram_text C B of M; ]RAM .data+.bss R B of L; pool ...";
  5. the package, only when it deserves it: app/build/NAME.fwsc -> PKG_DIR/NAME-dev.fwsc + NAME-dev.fwsc.sha256 when
     build, tests and gate all passed; otherwise NAME-dev.FAILED.fwsc (tests or gate failed) or NAME-dev.UNTESTED.fwsc
     (--no-tests), with the NAME-dev* variants of earlier runs removed. Beside it, named after it (PKG.fwsc ->
     PKG-res.bin, PKG-src.tar.gz, each with its .sha256):
     - the resource image, app/build/NAME-res.bin (the 909 cymbals and the large type faces; M-Flasher writes the
       firmware only, so it is written after with base/tools/fm1_resources.py, or by fm1_install.py, which takes
       PKG-res.bin beside PKG.fwsc). Checked first with res_bounds_ok at app.h APP_RES_BASE: inside the resource
       region and clear of the protected ranges, else not published and the package FAILED;
     - the source archive: a snapshot of the work tree as built, for debugging and hotfixing that build (a release's
       source is the public repository at its tag): every file the work copy held after the rsync (all manifests, splashes and notes,
       docs/superpowers, port/), without build output (/build, /app/build), bytecode, .git or .superpowers, and a
       BUILD_INFO.txt at its root (the manifest, the package and its sha256, the scratch commit, the date).
  --name PKG (one build only): the package published as PKG.fwsc (tests passed or skipped, the gate not failed; else
     nothing under that name), beside it PKG-res.bin and PKG-src.tar.gz (under PKG-src/), each with its .sha256, and BUILD_INFO.txt naming PKG.fwsc and saying what the
     tests and the gate gave; only PKG* files of earlier runs are removed (the NAME-dev* ones stay). For a package handed
     on under its own name: the Deep Hauser song demo, LOOM_SONG_LIVE=1 ... --only deephauser --no-tests --name
     deephauser-songdemo (song machine Task 18 fix 1).
Exit status: non-zero when a step or test fails, or a build is over the fit budget (FIT image bytes, RAM_FIT RAM bytes,
under the SLOT: the builds handed to people, Algol, BeatNick, Deep Hauser; Fiber Art F23). The Loom-Roman Edition
(every pack and module, never handed out) is reported only, past the fit and past the SLOT too (the ruling after Task 8;
song machine plan conflict 3, product line P7): past the slot build.py refuses its image, so it has no package, but it
is still built for the simulator and tested, and its size printed (slot_only_refusal).
The JieLi twin (up R1, OWNER 2026-12-15: LLVM is the releases' toolchain, a JieLi image that does not fit is
accepted): under --toolchain, the JieLi row of a build whose manifest sets toolchain = "llvm" is that build's twin, not
what ships. Its image past the fit says REPORT, past the slot JIELI-OVERSLOT (no package; still built for the simulator
and tested; its loader, which the LLVM column is compared with, is built all the same); neither fails the run. Its RAM
past RAM_FIT, and any other failed check, fail as before, and the LLVM column, the image that ships, is gated in full.
The --baseline compare is for loom-roman only. Stdlib only."""
import argparse
import hashlib
import os
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

SLOT = 585660                                   # the app slot, bytes (the physical cap): app_end 0x94000 (up U9, owner 2026-11-27; was 581,564)
FIT = 582588                                    # the fit budget: the slot less a 3,072 B reserve for the fm1-base merge (owner 2026-11-23; was 578,492 before up U9, 575,420 before that)
RAM_FIT = 96256                                 # and RAM .data+.bss past this
ENFORCED = ("algol", "beatnick", "deephauser")   # over the fit (or RAM_FIT) fails these
REPORT_ONLY = ("loom-roman",)                   # over the fit or past the slot reported, never failed (no package
                                                # past the slot: build.py refuses it); others not enforced: reported
ROOT = Path(__file__).resolve().parents[1]      # the tree (absolute: rsync gets literal paths)
MATRIX = os.path.expanduser("~/fm1_matrix")     # the work copies' parent, WSL
PKG_DIR = Path.home() / "fm1_pkg" / "ours"       # outside flash-tools (up U12a): a round never puts a package there;
                                                # the owner copies one in, or passes --pkg-dir
BASELINE_ROW = "loom-roman"
TEST_SCRIPTS = ("tests/run_tests.sh", "tests/host/lookahead_test.sh")   # read LOOM_NAME / LOOM_MANIFEST
EXCLUDES = ("/build/", "/app/build/", "/.superpowers/", "/firmware.json")                 # anchored at the tree root
RES_REGION = (0xAB000, 0xC1000)                 # the resource region: app.h APP_RES_BASE, 22 sectors of 4 KB
PROTECTED = ((0x94000, 0x97000), (0xE9000, 0xFC000))   # never written by an install (up U9, the plan's protected set): SMP_REG2
                                                # (the sample tools' only), V15's per-unit Bluetooth data and voices.
                                                # V15's factory settings sector 0x93000 is the 0x94000 slot's last code
                                                # sector now (dump it first: builds/INSTALL_0x94000.md)
SIDES = ("-res.bin", "-src.tar.gz")             # beside the package, after its name without .fwsc


# build.py's size note; since fm1-base c8e0599 (sm B1) "RAM code .ram_text N B of M; " may come before .data+.bss
IMAGE_RE = r"image (\d+) B; (?:RAM code \.ram_text \d+ B of \d+; )?RAM \.data\+\.bss"
# ram_layout = "packed" (sm B4c, Algol's 10-channel USB trial): one SRAM line, build.py checks its budget and spare
IMAGE_PACKED_RE = r"image (\d+) B; SRAM \d+ B of (\d+): RAM code \d+ B, \.data\+\.bss (\d+) B"


def parse_build_line(text):
    """(image bytes, RAM .data+.bss bytes, RAM limit) from build.py's note; packed: .data+.bss, the SRAM's size;
    ValueError when there is none"""
    m = re.search(IMAGE_RE + r" (\d+) B of (\d+)", text)
    if m:
        return tuple(int(g) for g in m.groups())
    m = re.search(IMAGE_PACKED_RE, text)
    if m:
        return int(m.group(1)), int(m.group(3)), int(m.group(2))
    raise ValueError("no 'image N B; RAM .data+.bss R B of L' (or packed 'SRAM') line in the build output")


OVERSLOT = "JIELI-OVERSLOT"                      # (gate(): an LLVM build's JieLi twin past the slot: reported)


def is_twin(build, toolchain):
    """whether the JieLi row is an LLVM build's twin (up R1): --toolchain given and the manifest's own key is llvm"""
    return bool(toolchain) and manifest_toolchain(ROOT / "builds" / f"{build}.toml") == "llvm"


def gate(build, image, ram, twin=False):
    """the fit gate: 'FAIL' when an enforced build's image is over FIT (so also the slot) or its RAM over RAM_FIT,
    'ok' when within, 'REPORT' for the rest; a REPORT_ONLY build 'REPORT' over the fit or past the slot, else 'ok'.
    twin (up R1, is_twin): an enforced build's JieLi twin: its image past the slot OVERSLOT, over the fit 'REPORT', its
    RAM over RAM_FIT still 'FAIL'"""
    if twin and build in ENFORCED and ram <= RAM_FIT and image > FIT:
        return OVERSLOT if image > SLOT else "REPORT"
    if build in REPORT_ONLY:
        return "REPORT" if image > FIT or ram > RAM_FIT else "ok"
    if build not in ENFORCED:
        return "REPORT"
    return "FAIL" if image > FIT or image > SLOT or ram > RAM_FIT else "ok"


def slot_only_refusal(text):
    """build.py's output refused the image for the app slot alone (its size line there, no other check failed): a
    REPORT_ONLY build, or an LLVM build's JieLi twin (up R1), goes on to its simulator and tests without a package"""
    fails = [ln for ln in text.splitlines() if re.match(r"\s*FAIL\s", ln)]
    return bool(fails) and all("exceeds the app slot" in ln for ln in fails) and \
        (re.search(IMAGE_RE, text) is not None or re.search(IMAGE_PACKED_RE, text) is not None)


PACK_LIVE_ENV = ("LOOM_FIBER_LIVE", "LOOM_PHOTO_LIVE")   # (tools/packs.py LIVE_ENV: each pack's own flag)


def step_env(name, mf, outer):
    """the environment a step adds: the build's name and manifest, and the outer packs' live flags as they are (unset:
    the packs' defaults; a manifest never sets them)"""
    e = {"LOOM_NAME": name, "LOOM_MANIFEST": mf}
    for k in PACK_LIVE_ENV:
        if k in outer:
            e[k] = outer[k]
    return e


def work_copy(build):
    """the build's own work copy (WSL path); never the shared tree"""
    return f"{MATRIX}/{build}"


def baseline_cmp(build, sha, baseline):
    if build != BASELINE_ROW or not baseline:
        return "-"
    return "match" if sha == baseline else "DIFFERS"


def hardcoded_names(text):
    """line numbers of a test script's code (comments aside) that hardcode the loom build: loom_host, loom.fwsc /
    loom.bin, or a build.sh --host / --web without the $MF manifest variable"""
    bad = []
    for n, line in enumerate(text.splitlines(), 1):
        code = "" if line.lstrip().startswith("#") else re.sub(r"\s#.*$", "", line)
        if re.search(r"loom_host|loom\.(fwsc|bin)\b", code) or re.search(r"build\.sh --(host|web)\b(?!.*\$MF)", code):
            bad.append(n)
    return bad


def publish_name(name, tests, gate_result):
    """the package file name: NAME-dev.fwsc only when the tests passed and the gate did not fail; otherwise
    NAME-dev.FAILED.fwsc, or NAME-dev.UNTESTED.fwsc when the tests were skipped (tests: 'pass', 'FAIL', 'skipped')"""
    if tests == "skipped":
        return f"{name}-dev.UNTESTED.fwsc"
    if tests != "pass" or gate_result == "FAIL":
        return f"{name}-dev.FAILED.fwsc"
    return f"{name}-dev.fwsc"


def put(pkg_dir, fname, data):
    (pkg_dir / fname).write_bytes(data)
    (pkg_dir / (fname + ".sha256")).write_text(f"{hashlib.sha256(data).hexdigest()}  {fname}\n")


def publish(pkg_dir, name, pkg, tests, gate_result, res=None, src=None, as_name=None):
    """put the package where publish_name says (none when it did not build), its resource image (res) and source
    archive (src) beside it as PKG-res.bin and PKG-src.tar.gz (bytes, or None: not published), and remove the
    NAME-dev* variants of earlier runs; returns the package's file name or None. as_name (--name): the package is
    as_name.fwsc when its tests passed or were skipped and the gate did not fail (else nothing is published under that
    name), and only the as_name* files of earlier runs are removed"""
    pkg_dir.mkdir(parents=True, exist_ok=True)
    if as_name and (tests == "FAIL" or gate_result == "FAIL"):
        pkg = None                                  # (a named package is handed on: never a failed one)
    for v in (("",) if as_name else ("", ".FAILED", ".UNTESTED")):
        for f in (".fwsc", *SIDES):
            for ext in ("", ".sha256"):
                (pkg_dir / (f"{as_name}{f}{ext}" if as_name else f"{name}-dev{v}{f}{ext}")).unlink(missing_ok=True)
    if pkg is None:
        return None
    keep = f"{as_name}.fwsc" if as_name else publish_name(name, tests, gate_result)
    put(pkg_dir, keep, pkg)
    stem = keep[:-len(".fwsc")]
    for side, data in zip(SIDES, (res, src)):
        if data is not None:
            put(pkg_dir, stem + side, data)
    return keep


def res_bounds_ok(base, length, region=RES_REGION, protected=PROTECTED):
    """True only when [base, base + length) is not empty, lies inside region [lo, hi) and is clear of every protected
    [lo, hi)"""
    end = base + length
    if length <= 0 or base < region[0] or end > region[1]:
        return False
    return all(end <= lo or base >= hi for lo, hi in protected)


def pkg_regions_error(pkg):
    """None when the package declares no VM / BTIF region a wipe (M-Flasher's "Also erase settings and Bluetooth
    pairings", m-bootloader's WIPE USER DATA) would erase over a protected range (tools/fwsc_regions.py, sm B1 fix 1),
    whose app table decodes to an app.bin, and whose written spans (flash.bin from 0, the table's files, res.bin) stay
    clear of every protected range (sm B2-0); else what is wrong"""
    import fwsc_regions
    bad = fwsc_regions.pkg_problems(pkg, PROTECTED)
    if bad:
        return "package: " + "; ".join(bad) + " (V15's protected sectors: base/tools/fm1pkg_make.py declares VM / " \
            "BTIF with length 0 and writes nothing at or past the app area's end 0x94000 but res.bin)"
    return None


def app_res_base(text):
    """APP_RES_BASE from app.h's text; ValueError when it has none"""
    m = re.search(r"^\s*#define\s+APP_RES_BASE\s+(0[xX][0-9A-Fa-f]+|\d+)[uU]?\b", text, re.M)
    if not m:
        raise ValueError("no #define APP_RES_BASE in app.h")
    return int(m.group(1), 0)


SCRATCH = str(ROOT)                             # the git repo whose HEAD BUILD_INFO names: this tree (LOOM_SCRATCH: another)
FUGUE_ENV = ("LOOM_FUGUE_LIVE", "LOOM_FUGUE_PIC", "LOOM_FUGUE_BAKE", "LOOM_FUGUE_LEAN")   # (tools/mods.py: the fugue offered,
                                                # its cuts; fg T16 fix2 m-5: what a fugue package's rebuild needs)


def scratch_repo():
    """the git repo whose HEAD BUILD_INFO names: LOOM_SCRATCH when set (fg T16 fix2 m-5: a package built from another
    tree, the fugue branch merged onto the upstream merge, names that tree's commit), else SCRATCH"""
    return os.environ.get("LOOM_SCRATCH") or SCRATCH


def source_keep(rel):
    """whether the work copy's file rel (posix, relative) goes in the source archive: all but build output (/build,
    /app/build), bytecode, .git and .superpowers"""
    parts = rel.split("/")
    if ".git" in parts or ".superpowers" in parts or "__pycache__" in parts or rel.endswith(".pyc"):
        return False
    return not (parts[0] == "build" or rel.startswith("app/build/"))


def source_files(wc):
    """the work copy's files for the source archive (source_keep), sorted; taken before the build"""
    wc, files = Path(wc), []
    for dp, dns, fns in os.walk(wc):
        rel = Path(dp).relative_to(wc)
        dns.sort()
        files += [(rel / f).as_posix() for f in sorted(fns)]
    return sorted(f for f in files if source_keep(f))


def commit_label(head, porcelain, sentinel=False):
    """BUILD_INFO's commit: HEAD, and a flag when porcelain (a caller's git status --porcelain text) is not empty or a
    trial copy's sentinel is at the tree's root (tools/trial_b4.sh: never in the tree). scratch_commit passes no
    porcelain since up U12a (it runs git rev-parse only), so its label carries the sentinel flag and
    UNCHECKED_NOTE"""
    head = head.strip() or "-"
    if head == "-":
        return head
    flags = (["DIRTY: built with uncommitted changes"] if porcelain.strip() else []) + \
        (["the trial copy's sentinel .b4_trial in the tree's root"] if sentinel else [])
    return head + (f" ({'; '.join(flags)})" if flags else "")


UNCHECKED_NOTE = "uncommitted changes not checked: git rev-parse only"


def scratch_commit(repo=None):
    """the scratch repo's HEAD by git rev-parse alone, never git status (up U12a): status refreshes and may rewrite
    the index, and the live tree can be another agent's mid-commit. So BUILD_INFO no longer says DIRTY; it says
    UNCHECKED_NOTE, and the source archive beside the package is the record of what was built. '-' when there is no
    HEAD. repo: scratch_repo() (LOOM_SCRATCH, else SCRATCH: fg T16 fix2 m-5)"""
    repo = repo or scratch_repo()
    try:
        head = subprocess.run(["git", "-C", repo, "rev-parse", "HEAD"], capture_output=True, text=True,
                              check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "-"
    label = commit_label(head, "", (Path(repo) / ".b4_trial").exists())
    if label == "-":
        return label
    return label[:-1] + f"; {UNCHECKED_NOTE})" if label.endswith(")") else f"{label} ({UNCHECKED_NOTE})"


# fm1-base's opt-ins a manifest may set (tests/host/manifest_test.py NEW_OPTINS), and the value that is no option
OPTION_KEYS = {"audio_ahead": "false", "audio_aside": "false", "cpu_clock": "360", "input_hz": "10000",
               "ram_layout": None, "mirror": None, "usb_audio_channels": None, "crash_history": None,
               "debug_stats": None, "cache_ram_ways": None}


def manifest_options(path):
    """[(key, value)]: the fm1-base opt-ins the manifest at path sets (OPTION_KEYS; the last line of a key wins, as
    build.py reads it; a trial line's comment left out), the stock value not counted"""
    got = {}
    for ln in path.read_text().splitlines() if path.is_file() else []:
        m = re.match(r"\s*([a-z_0-9]+)\s*=\s*(.*?)\s*(?:#.*)?$", ln)
        if m and m.group(1) in OPTION_KEYS:
            got[m.group(1)] = m.group(2)
    return [(k, v) for k, v in got.items() if v != OPTION_KEYS[k]]


def scratch_branch(repo=None):
    """the scratch repo's branch (merge, or dh-rc for a Deep Hauser release candidate: sm RC1); '-' when none or
    detached. git rev-parse only (up U12a); repo: scratch_repo() as scratch_commit's"""
    repo = repo or scratch_repo()
    try:
        b = subprocess.run(["git", "-C", repo, "rev-parse", "--abbrev-ref", "HEAD"], capture_output=True, text=True,
                           check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "-"
    return "-" if b in ("", "HEAD") else b


LLVM_TC = "pi32v2-llvm 23.1.6-2"                  # (base/tools/build.py LLVM_TC, LLVM_TC_SHA256: the column's toolchain)
LLVM_TC_SHA256 = "b9aa6878a3e9863d54f7dea96ec5dd2e4f438b02a1503f7b042fa601bb5e4c22"
LLVM_OPEN_TC = os.path.expanduser("~/.pi32v2-llvm/current/bin")   # its bin/ when FM1B_OPEN_TC is not set (builds/LLVM_TRIAL.md section 1)


def toolchain_line(toolchain):
    """BUILD_INFO's toolchain line (--toolchain given; none without it, as before)"""
    if toolchain is None:
        return ""
    if toolchain == "jieli":
        return "toolchain: jieli (forced: build_matrix --toolchain, FM1B_TOOLCHAIN=jieli)\n"
    return (f"toolchain: jieli (forced: build_matrix --toolchain llvm, FM1B_TOOLCHAIN=jieli); its LLVM column (no "
            f"package): {LLVM_TC}, release tarball sha256 {LLVM_TC_SHA256}\n")


def build_info(build, package, sha, commit, when, matrix=None, manifest=None, toolchain=None):
    """BUILD_INFO.txt: what a hotfix starts from. A build with the song machine offered (LOOM_SONG_LIVE=1 in the
    environment: a demo package, song machine Task 18) says so, and its rebuild line carries it. matrix (--name):
    what the matrix gave it (its tests and gate), since the name no longer says. The packs' live flags as the
    environment set them (ps P1: LOOM_FIBER_LIVE, LOOM_PHOTO_LIVE) likewise, after the song's. The manifest's fm1-base
    opt-ins (manifest: default builds/BUILD.toml), one line each (sm RC1, up R1: cpu_clock = 396). fg T16 fix2
    (m-5): the fugue's flags as the environment set them (FUGUE_ENV: LOOM_FUGUE_LIVE=1 for the fugue demo, a cut's 0),
    after the song's, so the rebuild line makes the same image; the commit is scratch_repo()'s"""
    opts = manifest_options(manifest or ROOT / "builds" / f"{build}.toml")
    gate396 = "; raised over the Puya P25Q80 (0x856014) only: FM1B_CPU396_PART_OK"
    live = os.environ.get("LOOM_SONG_LIVE") == "1"
    packs = [f"{k}={os.environ[k]}" for k in PACK_LIVE_ENV if k in os.environ]
    fug = [f"{k}={os.environ[k]}" for k in FUGUE_ENV if k in os.environ]
    pre = ("LOOM_SONG_LIVE=1 " if live else "") + "".join(v + " " for v in fug + packs)
    return (f"manifest: builds/{build}.toml\npackage: {package}\npackage sha256: {sha or '-'}\n"
            f"scratch commit: {commit} ({scratch_repo()}, branch {scratch_branch()}; the tree is mirrored there)\n"
            + ("env: LOOM_SONG_LIVE=1 (the song machine offered: tools/mods.py)\n" if live else "")
            + "".join(f"env: {v} (the fugue machine: tools/mods.py)\n" for v in fug)
            + "".join(f"env: {v} (a pack's models offered or held back: tools/packs.py)\n" for v in packs)
            + "".join(f"option: {k} = {v} (fm1-base opt-in, builds/{build}.toml"
                      f"{gate396 if (k, v) == ('cpu_clock', '396') else ''})\n" for k, v in opts)
            + toolchain_line(toolchain)
            + (f"matrix: {matrix}\n" if matrix else "")
            + f"built: {when}\nrebuild: {pre}{'FM1B_TOOLCHAIN=jieli ' if toolchain else ''}"
              f"./build.sh --manifest builds/{build}.toml\n")


def source_archive(wc, name, out, files, info, root=None):
    """files (source_files: relative to the work copy wc) and BUILD_INFO.txt (info) into the tar.gz out, under
    NAME-dev-src/ (root: under root/ instead, --name's PKG-src); owner and times fixed. Returns out"""
    root = root or f"{name}-dev-src"
    import gzip
    import io
    import tarfile
    wc, out = Path(wc), Path(out)
    out.parent.mkdir(parents=True, exist_ok=True)

    def norm(ti):
        ti.uid = ti.gid = 0
        ti.uname = ti.gname = ""
        ti.mtime = 0
        return ti
    with open(out, "wb") as raw, gzip.GzipFile(fileobj=raw, mode="wb", mtime=0) as gz, \
            tarfile.open(fileobj=gz, mode="w") as t:
        data = info.encode()
        ti = norm(tarfile.TarInfo(f"{root}/BUILD_INFO.txt"))
        ti.size = len(data)
        t.addfile(ti, io.BytesIO(data))
        for f in files:
            if (wc / f).is_file():
                t.add(wc / f, arcname=f"{root}/{f}", recursive=False, filter=norm)
    return out


def manifest_name(path):
    """the build name (app/fm1.toml's own, loom, when the manifest does not set one)"""
    m = re.search(r'^\s*name\s*=\s*"([^"]*)"', path.read_text(), re.M)
    return (m.group(1) if m else "loom").lower()


def sh(cmd, cwd, log, env=None):
    """run a shell command (sh -c) with env added, its output to the log file; the exit status"""
    with open(log, "wb") as f:
        return subprocess.run(["sh", "-c", cmd], cwd=cwd, env={**os.environ, **(env or {})}, stdout=f,
                              stderr=subprocess.STDOUT).returncode


def tail(log, n=15):
    return "\n".join("      " + l for l in Path(log).read_text(errors="replace").splitlines()[-n:])


def steps(build, name, r, args, logdir):
    """rsync, build, host build, tests; fills r; returns the package bytes (None when it did not build)"""
    wc = work_copy(build)
    mf = f"builds/{build}.toml"
    Path(wc).mkdir(parents=True, exist_ok=True)
    cmd = ["rsync", "-a", "--delete", "--delete-excluded", *(f"--exclude={e}" for e in EXCLUDES), f"{ROOT}/", f"{wc}/"]
    if subprocess.run(cmd).returncode:
        r["errors"].append("rsync failed")
        return None
    r["src_files"] = source_files(wc)               # (before the build: the source as built)
    env = step_env(name, mf, os.environ)
    if getattr(args, "toolchain", None):            # (up U12c: the JieLi row, forced)
        env["FM1B_TOOLCHAIN"] = "jieli"
    twin = is_twin(build, getattr(args, "toolchain", None))
    over = False                                    # (a REPORT_ONLY build or a JieLi twin past the slot: no package, tested still)
    for step, c in (("build", f"./build.sh --manifest {mf}"), ("host", f"./build.sh --host --manifest {mf}")):
        log = logdir / f"{build}-{step}.log"
        if sh(c, wc, log, env):
            if step == "build" and (build in REPORT_ONLY or twin) and slot_only_refusal(log.read_text(errors="replace")):
                over = True
                print(f"   {build}: {'its JieLi twin ' if twin else ''}past the app slot ({SLOT} B): no package; built "
                      f"for the simulator and tested", flush=True)
            else:
                r["errors"].append(f"{step} failed (see {log})\n{tail(log)}")
                return None
        if step == "build":
            try:
                r["image"], r["ram"], r["ram_max"] = parse_build_line(log.read_text(errors="replace"))
            except ValueError as e:
                r["errors"].append(str(e))
                return None
    pkg = None if over else (Path(wc) / "app" / "build" / f"{name}.fwsc").read_bytes()
    r["sha"] = hashlib.sha256(pkg).hexdigest() if pkg is not None else None
    if args.no_tests:
        return pkg
    for f in TEST_SCRIPTS:                          # the scripts must take the build from the environment
        bad = hardcoded_names(Path(wc, f).read_text())
        if bad:
            r["errors"].append(f"{f}: lines {bad} hardcode the loom build (use LOOM_NAME / LOOM_MANIFEST)")
            return pkg
    ok = True
    for step, c in (("tests", "sh tests/run_tests.sh"), ("port", "sh tests/host/port_all.sh")):
        log = logdir / f"{build}-{step}.log"
        if sh(c, wc, log, env):
            ok = False
            r["errors"].append(f"{step} failed (see {log})\n{tail(log)}")
    if ok:
        r["tests"] = "pass"
    return pkg


def res_image(build, name, r):
    """the build's resource image, checked against its app.h APP_RES_BASE (res_bounds_ok); None (and an error) when
    it is missing or out of bounds"""
    wc = Path(work_copy(build))
    f = wc / "app" / "build" / f"{name}-res.bin"
    if not f.exists():
        r["errors"].append(f"res: no resource image {f} (fm1.toml resources)")
        return None
    data = f.read_bytes()
    try:
        base = app_res_base((wc / "app" / "app.h").read_text())
    except (OSError, ValueError) as e:
        r["errors"].append(f"res: {e}")
        return None
    if not res_bounds_ok(base, len(data)):
        r["errors"].append(f"res: {f.name} ({len(data)} B at {base:#x}) is outside the resource region "
                           f"{RES_REGION[0]:#x}..{RES_REGION[1]:#x} or over a protected range")
        return None
    r["res_len"] = len(data)
    return data


def run_one(build, args, logdir):
    r = {"build": build, "image": None, "ram": None, "ram_max": None, "sha": None, "errors": [], "published": None,
         "tests": "skipped" if args.no_tests else "FAIL", "src_files": None, "res_len": None}   # (FAIL until they passed)
    name = manifest_name(ROOT / "builds" / f"{build}.toml")
    pkg = steps(build, name, r, args, logdir)
    r["twin"] = is_twin(build, getattr(args, "toolchain", None))
    g = gate(build, r["image"], r["ram"], r["twin"]) if r["image"] is not None else "FAIL"
    res = res_image(build, name, r) if pkg is not None else None
    if pkg is not None and res is None:
        g = "FAIL"                                  # (a package without its checked resource image is not handed on)
    if pkg is not None and pkg_regions_error(pkg):
        r["errors"].append(pkg_regions_error(pkg))
        g, pkg = "FAIL", None                       # (nor one that would erase or write V15's protected sectors: it
                                                    #  is published under no name, not FAILED, not UNTESTED: sm B2-0)
    src, as_name = None, getattr(args, "name", None)
    if pkg is not None and r["src_files"] is not None:
        info = build_info(build, f"{as_name}.fwsc" if as_name else publish_name(name, r["tests"], g), r["sha"],
                          scratch_commit(), time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime()),
                          matrix=f"published under --name {as_name}; tests {r['tests']}, gate {g}" if as_name else None,
                          toolchain=getattr(args, "toolchain", None))
        out = source_archive(work_copy(build), name, Path(MATRIX) / "src" / f"{build}-src.tar.gz", r["src_files"], info,
                             root=f"{as_name}-src" if as_name else None)
        src = out.read_bytes()
    r["published"] = publish(args.pkg_dir, name, pkg, r["tests"], g, res=res, src=src, as_name=as_name)
    return r


CHECK_RE = re.compile(r"^llvm-check (mul64|loader|ir): (.*)$", re.M)
CHECK_PASS = {"mul64": "pass", "loader": "identical to the JieLi twin", "ir": "ok"}


def llvm_checks(text):
    """build.py's llvm-check lines: {mul64|loader|ir: (passed, the line's text)}; a missing line is absent"""
    return {k: (v.startswith(CHECK_PASS[k]), v) for k, v in CHECK_RE.findall(text)}


def loader_shas(build_dir):
    """(loader.bin, ota.bin) sha256 under build_dir/loader, None for a missing file"""
    d = Path(build_dir) / "loader"
    return tuple(hashlib.sha256((d / f).read_bytes()).hexdigest() if (d / f).is_file() else None
                 for f in ("loader.bin", "ota.bin"))


def llvm_work_copy(build):
    """the build's LLVM column work copy (up U12c): never the JieLi row's"""
    return f"{MATRIX}/{build}-llvm"


def run_llvm(build, name, logdir, jieli_image=None):
    """--toolchain llvm's column for one build (up U12c): rsync to its own work copy, ./build.sh under the open LLVM
    (FM1B_TOOLCHAIN=llvm, FM1B_LLVM_PKG=0: no package; FM1B_LOADER_TWIN the JieLi row's loader/), build.py's
    llvm-check lines, the two loaders' sha256 compared here too, run_tests.sh's IR steps (LOOM_TESTS=ir). Returns
    {image, ram, sha (of NAME.bin), delta (against jieli_image), checks, loader, ir_step, errors}"""
    L = {"image": None, "ram": None, "sha": None, "delta": None, "checks": {}, "loader": "-", "ir_step": "-",
         "errors": []}
    wc, jwc, mf = llvm_work_copy(build), work_copy(build), f"builds/{build}.toml"
    Path(wc).mkdir(parents=True, exist_ok=True)
    cmd = ["rsync", "-a", "--delete", "--delete-excluded", *(f"--exclude={e}" for e in EXCLUDES), f"{ROOT}/", f"{wc}/"]
    if subprocess.run(cmd).returncode:
        L["errors"].append("llvm: rsync failed")
        return L
    env = {**step_env(name, mf, os.environ), "FM1B_TOOLCHAIN": "llvm", "FM1B_LLVM_PKG": "0",
           "FM1B_OPEN_TC": os.environ.get("FM1B_OPEN_TC") or LLVM_OPEN_TC,
           "FM1B_LOADER_TWIN": f"{jwc}/app/build/loader"}
    log = logdir / f"{build}-llvm-build.log"
    if sh(f"./build.sh --manifest {mf}", wc, log, env):
        L["errors"].append(f"llvm: build failed (see {log})\n{tail(log)}")
        return L
    text = log.read_text(errors="replace")
    for f in (Path(wc) / "app" / "build").glob("*.fwsc"):
        f.unlink()                                  # (the column publishes nothing, and leaves no package about)
    try:
        L["image"], L["ram"], _ = parse_build_line(text)
    except ValueError as e:
        L["errors"].append(f"llvm: {e}")
        return L
    if jieli_image is not None:
        L["delta"] = L["image"] - jieli_image
    b = Path(wc) / "app" / "build" / f"{name}.bin"
    L["sha"] = hashlib.sha256(b.read_bytes()).hexdigest() if b.is_file() else None
    L["checks"] = llvm_checks(text)
    for k in CHECK_PASS:
        if k not in L["checks"]:
            L["errors"].append(f"llvm: build.py printed no llvm-check {k} line (see {log})")
        elif not L["checks"][k][0]:
            L["errors"].append(f"llvm: {k}: {L['checks'][k][1]}")
    own, twin = loader_shas(f"{wc}/app/build"), loader_shas(f"{jwc}/app/build")
    L["loader"] = "identical" if None not in own and own == twin else "DIFFERS"
    if L["loader"] != "identical":
        L["errors"].append(f"llvm: the update loader (loader.bin, ota.bin {own}) is not the JieLi row's {twin}")
    log = logdir / f"{build}-llvm-ir.log"
    L["ir_step"] = "pass" if sh("sh tests/run_tests.sh", wc, log, {**env, "LOOM_TESTS": "ir"}) == 0 else "FAIL"
    if L["ir_step"] != "pass":
        L["errors"].append(f"llvm: run_tests.sh's IR steps (LOOM_TESTS=ir) failed (see {log})\n{tail(log)}")
    return L


def table_llvm(rows):
    """--toolchain llvm: the LLVM column, a row a build"""
    head = ["build", "LLVM image B", "vs JieLi", f"headroom of {FIT:,}", "RAM", "gate", "mul64", "loader",
            "cpu396 IR", "IR step", "image sha256"]
    body = []
    for r in rows:
        L = r.get("llvm")
        if L is None:
            continue
        if L["image"] is None:
            body.append([r["build"]] + ["-"] * 4 + ["FAIL"] + ["-"] * 5)
            continue
        ck = {k: ("pass" if L["checks"][k][0] else "FAIL") if k in L["checks"] else "-" for k in CHECK_PASS}
        body.append([r["build"], f"{L['image']:,}", f"{L['delta']:+,}" if L["delta"] is not None else "-",
                     f"{FIT - L['image']:,}", f"{L['ram']:,} / {RAM_FIT:,}", gate(r["build"], L["image"], L["ram"]),
                     ck["mul64"], f"{ck['loader']} / {L['loader']}", ck["ir"], L["ir_step"],
                     (L["sha"] or "-")[:12]])
    w = [max(len(x[i]) for x in [head, *body]) for i in range(len(head))]

    def line(x):
        return "| " + " | ".join(c.ljust(w[i]) for i, c in enumerate(x)) + " |"
    return "\n".join([line(head), "|" + "|".join("-" * (n + 2) for n in w) + "|", *map(line, body)])


def manifest_toolchain(path):
    """the toolchain a manifest sets itself (its last toolchain line), None when none"""
    got = None
    for ln in path.read_text().splitlines() if path.is_file() else []:
        m = re.match(r'\s*toolchain\s*=\s*"([^"]*)"', ln)
        if m:
            got = m.group(1)
    return got


def table(rows, baseline):
    head = ["build", "image B", f"headroom of {FIT:,}", "RAM", "tests", "gate", "sha256 vs baseline"]
    body = []
    for r in rows:
        if r["image"] is None:
            body.append([r["build"], "-", "-", "-", r["tests"], "FAIL", "-"])
            continue
        c = baseline_cmp(r["build"], r["sha"], baseline)
        body.append([r["build"], f"{r['image']:,}", f"{FIT - r['image']:,}", f"{r['ram']:,} / {RAM_FIT:,}",
                     r["tests"], gate(r["build"], r["image"], r["ram"], r.get("twin", False)), f"{c} ({r['sha'][:12]})" if r["sha"] else c])
    w = [max(len(x[i]) for x in [head, *body]) for i in range(len(head))]

    def line(x):
        return "| " + " | ".join(c.ljust(w[i]) for i, c in enumerate(x)) + " |"
    return "\n".join([line(head), "|" + "|".join("-" * (n + 2) for n in w) + "|", *map(line, body)])


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--only", help="comma-separated builds (builds/NAME.toml without .toml)")
    ap.add_argument("--no-tests", action="store_true", help="build only (the package is published as UNTESTED)")
    ap.add_argument("--baseline", metavar="SHA", help="sha256 the loom-roman package must equal")
    ap.add_argument("--pkg-dir", type=Path, default=PKG_DIR, help="where NAME-dev.fwsc goes (default: %(default)s)")
    ap.add_argument("--name", metavar="PKG", help="one build only: publish it as PKG.fwsc (+ PKG-res.bin, PKG-src.tar.gz), "
                    "BUILD_INFO naming PKG.fwsc and what the tests and gate gave")
    ap.add_argument("--toolchain", choices=("jieli", "llvm"), help="jieli: each row forced to JieLi's toolchain; llvm: "
                    "the same, and an LLVM column beside it (no LLVM package; see the top)")
    args = ap.parse_args(argv)
    avail = sorted(p.stem for p in (ROOT / "builds").glob("*.toml"))
    pick = args.only.split(",") if args.only else avail
    bad = [b for b in pick if b not in avail]
    if bad:
        sys.exit(f"build_matrix: no builds/{bad[0]}.toml (have: {', '.join(avail)})")
    if args.name and (len(pick) != 1 or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", args.name)):
        sys.exit("build_matrix: --name PKG takes one build (--only B) and a plain file name")
    # (up U14L: every committed manifest sets toolchain = "llvm" since the owner's switch: say which row you mean)
    keyed = [b for b in pick if manifest_toolchain(ROOT / "builds" / f"{b}.toml") is not None]
    if keyed and not args.toolchain:
        sys.exit(f"build_matrix: builds/{keyed[0]}.toml sets toolchain itself: --toolchain jieli (its JieLi twin) or "
                 f"--toolchain llvm (the JieLi row and the LLVM column)")
    if args.baseline and BASELINE_ROW not in pick:
        print(f"warning: --baseline given but {BASELINE_ROW} is not among the builds run; no baseline compare")
    logdir = Path(MATRIX) / "logs"
    logdir.mkdir(parents=True, exist_ok=True)
    t0, rows = time.time(), []
    for b in pick:
        t = time.time()
        print(f"== {b}", flush=True)
        rows.append(run_one(b, args, logdir))
        if args.toolchain == "llvm":
            print(f"== {b} (LLVM column)", flush=True)
            rows[-1]["llvm"] = run_llvm(b, manifest_name(ROOT / "builds" / f"{b}.toml"), logdir, rows[-1]["image"])
            rows[-1]["errors"] += rows[-1]["llvm"]["errors"]
        print(f"   {time.time() - t:.0f} s", flush=True)
    print("\n" + table(rows, args.baseline))
    if args.toolchain == "llvm":
        print("\nLLVM column (no package; mul64, loader, cpu396 IR: build.py's llvm-check lines; loader x / y: build.py's "
              "compare / this script's; IR step: run_tests.sh LOOM_TESTS=ir)\n" + table_llvm(rows))
    status = 0
    for r in rows:
        L = r.get("llvm")
        if L and L["image"] is not None and gate(r["build"], L["image"], L["ram"]) == "FAIL":
            print(f"\n{r['build']}: the LLVM image {L['image']} B / RAM {L['ram']} B is over its gate")
            status = 1
        for e in r["errors"]:
            print(f"\n{r['build']}: {e}")
            status = 1
        if r["image"] is not None and gate(r["build"], r["image"], r["ram"], r.get("twin", False)) == "FAIL":
            print(f"\n{r['build']}: image {r['image']} B / RAM {r['ram']} B is over its gate "
                  f"({FIT} B image, {RAM_FIT} B RAM; the slot is {SLOT} B; {', '.join(REPORT_ONLY)} reported only)")
            status = 1
        if args.baseline and r["build"] == BASELINE_ROW and baseline_cmp(r["build"], r["sha"], args.baseline) != "match":
            print(f"\n{r['build']}: sha256 differs from the baseline")
            status = 1
    print()
    for r in rows:
        print(f"{r['build']}: package {r['published'] or 'not published'}" +
              (f" (+ -res.bin {r['res_len']:,} B, -src.tar.gz)" if r["published"] and r["res_len"] else ""))
    print(f"\ntotal {time.time() - t0:.0f} s; exit {status}")
    return status


if __name__ == "__main__":
    sys.exit(main())
