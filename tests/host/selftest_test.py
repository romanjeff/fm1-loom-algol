#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The device self-test (up U12d; app/selftest.c, a build with XY_SELFTEST=1) on the host: its simulator built so, from
a copy of this tree (build/host/selftest/<cfg>: Deep Hauser + song, BeatNick + song + photo, as the U12 device images):
- the self-test boot from a fresh start (LOOM_SELFTEST_BOOT=1, the host's stand-in for the restart into it): every case's
  line equals the host drivers' (tools/selftest_host.sh on the copy's generated headers: dsp_hash --h32, seq_cases --h32),
  but the engine's (no host driver) and the dev-only ones (the DSP cases a bank changes: none, or listed); twice, the
  same lines. So the device driver is the host drivers, case for case.
- safety: a normal boot, then SELFTEST 1D 0: answered, the restart, the self-test boot with its one-shot flag cleared;
  keys pressed and turned, a sample upload begun and a preset sent during it; then every case run, and 0 store saves
  tried (plat_store_save), 0 written, the bank's one erase refused (and counted), the debug stats off; the slowest case
  under 2 s of the host's clock; 1D 1 for every case decoded by tools/selftest_read.py into that run's own lines; a 1D 2
  frame; 1D 3: the restart into a normal boot. (U12d fix, review I1) the bank's writes past its refused erase: an
  SB_WRITE inside a sector refused by sb_write's own guard (rc 3), one at a sector's start (rc 2), SB_END (rc 5), the
  header commit sb_write(0) tried directly (-1), each refusal counted exactly; SOUND's reply checked (refused). (Review
  I2) 1D 2 frame 0 of every case again, the engine cases after each other: all rc 0; an engine case streamed whole: its
  bytes' FNV-1a 32 is its h32. app.c's self-test branch comes before the project's load and the
  second core's cpu2-bar save (a source check: the host has no second core to bar).
- tools/build.py refuses a --release with XY_SELFTEST=1 (selftest_release_refusal, and the command itself).
- dsp_hash --h32 --flip K: case K's h32 alone moves.
  python3 tests/host/selftest_test.py [dh|bn ...]"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "base" / "tools"))
sys.path.insert(0, str(ROOT / "tools"))
import build  # noqa: E402
import selftest_read  # noqa: E402

FAILS = 0
REFUSED0 = 2                                  # (the self-test boot's refused writes after selftest_trysave: its two saves)
CFG = {"dh": ("builds/deephauser.toml", "deephauser", ['"LOOM_MODS=song"', '"LOOM_SONG_LIVE=1"']),
       "bn": ("builds/beatnick.toml", "beatnick", ['"LOOM_MODS=song"', '"LOOM_SONG_LIVE=1"', '"LOOM_PHOTO_LIVE=1"'])}


def check(ok, what):
    global FAILS
    print(("ok   " if ok else "FAIL ") + what)
    FAILS += not ok


def run(cmd, cwd=ROOT, env=None, check_rc=True):
    r = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True, shell=isinstance(cmd, str))
    if check_rc and r.returncode:
        print(r.stdout[-3000:], r.stderr[-3000:])
        raise SystemExit(f"selftest_test: {cmd} exit {r.returncode}")
    return r


def tree(cfg):
    """a copy of this tree's sources (no build products), base linked, the manifest's env with the song (and photo)
    modules live, built as the simulator with XY_SELFTEST=1"""
    mf, name, env = CFG[cfg]
    w = ROOT / "build" / "host" / "selftest" / cfg
    shutil.rmtree(w, ignore_errors=True)
    w.mkdir(parents=True)
    for d in ("app", "tools", "tests", "builds", "docs", "port"):
        if (ROOT / d).exists():
            shutil.copytree(ROOT / d, w / d, ignore=shutil.ignore_patterns("build", "__pycache__"))
    shutil.copy(ROOT / "build.sh", w / "build.sh")
    (w / "base").symlink_to((ROOT / "base").resolve())
    t = (w / mf).read_text()
    t2 = re.sub(r'"LOOM_MODS=[a-z,]*"\]', ", ".join(env) + "]", t)
    if t2 == t:
        raise SystemExit(f"selftest_test: {mf}: its env line not found")
    (w / mf).write_text(t2)
    e = dict(os.environ, XY_SELFTEST="1")
    run(["sh", "build.sh", "--host", "--manifest", mf], cwd=w, env=e)
    gen = (w / "app" / "build" / "gen" / "loom_build.h").read_text()
    check("#define XY_SELFTEST 1" in gen, f"{cfg}: the simulator built with XY_SELFTEST 1")
    return w, w / "app" / "build" / "host" / f"{name}_host"


def sim(host, script, out, env_extra=None):
    out.mkdir(parents=True, exist_ok=True)
    e = dict(os.environ, **(env_extra or {}))
    e.pop("LOOM_SELFTEST_BOOT", None)
    if env_extra:
        e.update(env_extra)
    r = subprocess.run([str(host), str(script), str(out)], capture_output=True, text=True, env=e)
    return r.returncode, r.stdout


def h32_lines(text):
    return [ln for ln in text.splitlines() if ln.startswith("h32\t")]


def fresh(cfg, w, host):
    s = w / "fresh.xy"
    s.write_text("wait 40000\nexpect selftest_boot 1\nexpect store_tries 0\nexpect selftest_refused 0\n")
    rc, out = sim(host, s, w / "o_fresh", {"LOOM_SELFTEST_BOOT": "1"})
    rc2, out2 = sim(host, s, w / "o_fresh2", {"LOOM_SELFTEST_BOOT": "1"})
    a, b = h32_lines(out), h32_lines(out2)
    m = re.search(r"selftest: (\d+) cases done \((\d+) dsp, (\d+) seq, (\d+) lz, (\d+) engine\)", out)
    check(rc == 0 and m is not None and len(a) == int(m[1]), f"{cfg}: the self-test boot ran {m[1] if m else '?'} cases "
          f"({m.groups()[1:] if m else ''}), its checks passed (exit {rc})")
    check(a == b and rc2 == 0, f"{cfg}: a second fresh run gives the same {len(b)} lines")
    ref_none, ref_brk = w / "ref_none.txt", w / "ref_breaks.txt"
    run(["sh", "tools/selftest_host.sh", str(w / "app" / "build" / "gen"), str(ref_none), "none"])
    run(["sh", "tools/selftest_host.sh", str(w / "app" / "build" / "gen"), str(ref_brk), "breaks"])
    rn, rb = h32_lines(ref_none.read_text()), h32_lines(ref_brk.read_text())
    devonly = sorted(x.split("\t")[1] for x in set(rn) ^ set(rb))
    check(len(rn) == len(rb), f"{cfg}: the host drivers: {len(rn)} cases (no bank and the break pack alike in number)")
    print(f"     {cfg}: dev-only (a bank moves them): {len(devonly)} {devonly[:8]}")
    eng = [x for x in a if x.split("\t")[1].startswith("eng ")]
    rest = [x for x in a if not x.split("\t")[1].startswith("eng ")]
    same = [x for x, y in zip(rest, rn) if x == y]
    bad = [(x, y) for x, y in zip(rest, rn) if x != y and x.split("\t")[1] not in devonly]
    check(len(rest) == len(rn) and not bad, f"{cfg}: the device driver's {len(rest)} DSP / sequencer / lz lines equal the "
          f"host drivers' ({len(same)} identical, {len(bad)} not){': ' + str(bad[:2]) if bad else ''}")
    check(len(eng) == (2 if "song" in "".join(CFG[cfg][2]) else 1) and all(x.split("\t")[5] == "176128" for x in eng)
          and len(set(x.split("\t")[2] for x in eng)) == len(eng), f"{cfg}: the engine cases ({len(eng)}) rendered "
          f"176,128 words each, their h32 apart")
    n = [int(x.split("\t")[5]) for x in a]
    check(max(n) <= 640000, f"{cfg}: the longest case hashes {max(n)} values (<= 640,000: 909 ride's 160,000 frames)")
    (w / "fresh_lines.txt").write_text("\n".join(a) + "\n")
    return int(m[1]) if m else 0, a


def safety(cfg, w, host, ncase, fresh_lines):
    names = [x.split("\t")[1] for x in fresh_lines]
    kb = names.index("seq basic")             # (a case streamed whole by 1D 2: its bytes hashed must give its h32)
    nfr = (4 * int(fresh_lines[kb].split("\t")[5]) + 239) // 240
    ke = [i for i, x in enumerate(names) if x.startswith("eng ")]   # (the engine cases: the last streamed whole)
    nfe = (4 * int(fresh_lines[ke[-1]].split("\t")[5]) + 239) // 240
    lines = ["wait 500", "expect selftest_boot 0", "expect restarts 0", "expect page Steps",
             "sysex F0 7D 46 4C 1D 00 F7", "expect_sysex F0 7D 46 4C 1D 00 00 F7", "sysex_out", "wait 400",
             "expect restarts 1", "expect selftest_boot 1", "expect selftest_flag 0", "expect stats_on 0",
             # (a save tried in it: refused, plat_store_save never reached; the output silence; Bluetooth off)
             "selftest_trysave", "expect store_tries 0", "expect store_writes 0", f"expect selftest_refused {REFUSED0}", "peakreset", "wait 1500",
             "expect peak_db_max -100", "expect ble 0",
             # (the keys and the knobs do nothing in it; a sample upload begun is refused at its erase; a preset refused)
             "press PLAY", "wait 30", "release PLAY", "tap SAVE", "tap REC", "tap GLO", "tap HOME",
             "key 3 down", "wait 20", "key 3 up", "turn K1 4", "turn SELECT 3", "press SAVE", "wait 1200", "release SAVE",
             "expect page Steps",
             "sysex F0 7D 46 4C 0B 00 F7", "expect_sysex F0 7D 46 4C 0B 00 02 F7", "sysex_out",
             f"expect selftest_refused {REFUSED0 + 1}",
             # (the bank stays begun after the refused erase (SB_BEGIN opens it first; a normal boot's too): so a page
             # inside a sector, 0x800, reaches sb_write, and its own guard alone refuses it (rc 3); a sector's first
             # page, 0x1000, is refused at its erase (rc 2); SB_END with no header refuses before any write (rc 5), and
             # its header commit, sb_write(0, ...), is tried directly (selftest_trybank): -1. Review I1)
             "sysex F0 7D 46 4C 0C 00 00 10 00 00 01 02 03 04 05 06 07 F7",
             "expect_sysex F0 7D 46 4C 0C 00 00 10 00 03 F7", "sysex_out", f"expect selftest_refused {REFUSED0 + 2}",
             "sysex F0 7D 46 4C 0C 00 00 20 00 00 01 02 03 04 05 06 07 F7",
             "expect_sysex F0 7D 46 4C 0C 00 00 20 00 02 F7", "sysex_out", f"expect selftest_refused {REFUSED0 + 3}",
             "sysex F0 7D 46 4C 0D 00 F7", "expect_sysex F0 7D 46 4C 0D 00 05 F7", "sysex_out",
             "selftest_trybank", f"expect selftest_refused {REFUSED0 + 4}",
             "expect store_tries 0", "expect store_writes 0",
             # (a preset sent: refused, 127 for its engine: no project to put it on)
             "sysex F0 7D 46 4C 1C 00 05 00 F7", "sysex_out",
             "wait 40000",
             f"expect selftest_done {ncase}", f"expect selftest_cases {ncase}",
             "expect store_tries 0", "expect store_writes 0", f"expect selftest_refused {REFUSED0 + 4}", "expect stats_on 0",
             "expect peak_db_max -100", "expect page Steps",
             "expect selftest_slow_ms <2000", f"sysex_log out:replies.syx"]
    for k in range(ncase):
        lines.append(f"sysex F0 7D 46 4C 1D 01 {k & 127:02X} {k >> 7 & 127:02X} F7")
    lines += ["sysex_log off", "sysex_out",
              "sysex F0 7D 46 4C 1D 02 00 00 00 00 00 F7", "sysex_out", "sysex_log out:stream.syx"]
    for f in range(nfr):
        lines.append(f"sysex F0 7D 46 4C 1D 02 {kb & 127:02X} {kb >> 7 & 127:02X} {f & 127:02X} {f >> 7 & 127:02X} "
                     f"{f >> 14 & 127:02X} F7")
    # (review I2: every case run again by 1D 2 hashes as its first run, rc 0: frame 0 of each in order, then eng mix
    # again after eng song; then eng song streamed whole after eng mix: the bytes sent are the hashed run's)
    lines += ["sysex_log off", "sysex_out", "sysex_log out:rerun.syx"]
    for k in list(range(ncase)) + ([ke[0]] if len(ke) > 1 else []):
        lines.append(f"sysex F0 7D 46 4C 1D 02 {k & 127:02X} {k >> 7 & 127:02X} 00 00 00 F7")
    lines += ["sysex_log off", "sysex_out", "sysex_log out:engstream.syx"]
    for f in range(nfe):
        lines.append(f"sysex F0 7D 46 4C 1D 02 {ke[-1] & 127:02X} {ke[-1] >> 7 & 127:02X} {f & 127:02X} {f >> 7 & 127:02X} "
                     f"{f >> 14 & 127:02X} F7")
    lines += ["sysex_log off", "sysex_out",
              "sysex F0 7D 46 4C 1D 03 F7", "expect_sysex F0 7D 46 4C 1D 03 00 F7", "wait 400",
              "expect restarts 2", "expect selftest_boot 0", "expect store_tries 0"]
    s = w / "safety.xy"
    s.write_text("\n".join(lines) + "\n")
    rc, out = sim(host, s, w / "o_safety")
    fails = [ln for ln in out.splitlines() if ln.startswith("FAIL") or " FAIL" in ln[:8]]
    m = re.search(r"selftest_trysave: presets_save (-?\d+), project_save (-?\d+)", out)
    mb = re.search(r"selftest_trybank: sb_write (-?\d+)", out)
    check(mb is not None and mb[1] == "-1", f"{cfg}: safety: the bank's header commit (sb_write at 0) tried in it: "
          f"refused ({mb[1] if mb else '?'}); an SB_WRITE inside a sector (the bank begun, its erase refused) rc 3, "
          f"one at a sector's start rc 2, SB_END rc 5, each refusal counted (selftest_refused {REFUSED0} -> {REFUSED0 + 4})")
    check(rc == 0 and not fails and m is not None and int(m[2]) < 0,
          f"{cfg}: safety: 1D 0 answered and restarted, the flag one-shot; a presets save and a project save tried in it "
          f"refused ({m[1] if m else '?'}, {m[2] if m else '?'}); keys (the page as it was: no UI), an upload and a preset in it; "
          f"0 store saves tried or written, the bank's erase refused, the output silent, Bluetooth off, stats off; "
          f"1D 3 back to a normal boot (exit {rc}){': ' + str(fails[:3]) if fails else ''}")
    got = h32_lines(out)
    dec = w / "replies.txt"
    selftest_read.main(["decode", str(w / "o_safety" / "replies.syx"), str(dec)])
    d = [ln.split("\t")[:6] if "not run" not in ln else ln.split("\t") for ln in dec.read_text().splitlines()]
    g = [ln.split("\t")[:6] for ln in got]
    check(len(d) == ncase and d == g, f"{cfg}: 1D 1 for each of the {ncase} cases, decoded by selftest_read.py, gives "
          f"that run's lines ({sum(x == y for x, y in zip(d, g))} equal)")
    st = re.findall(r"F0 7D 46 4C 1D 02 ([0-9A-F ]+) F7", out.upper())
    ok = False
    if st:
        b = [int(x, 16) for x in st[0].split()]
        k, off, rc2, data, total = selftest_read.decode_stream([0x1D, 2] + b)
        ok = rc2 == 0 and len(data) == 240 and total == 4 * int(g[0][5])
        print(f"     {cfg}: 1D 2 case 0 frame 0: rc {rc2}, {len(data)} bytes of {total}")
    check(ok, f"{cfg}: 1D 2 streams case 0's first 240 bytes (its total = 4 x its values)")
    def streamed(fn):
        """the 1D 2 replies logged in fn -> [(k, rc)], the bytes sent one after another"""
        got_k, data = [], bytearray()
        for fr in (w / "o_safety" / fn).read_bytes().split(b"\xf0")[1:]:
            q = list(fr.split(b"\xf7")[0])
            if q[:5] == [0x7D, 0x46, 0x4C, 0x1D, 2]:
                k, off, rc3, b, total = selftest_read.decode_stream(q[3:])
                got_k.append((k, rc3))
                data += b
        return got_k, data

    def fnv(data):
        h = 2166136261
        for x in data:
            h = ((h ^ x) * 16777619) & 0xFFFFFFFF
        return f"{h:08x}"
    kr, data = streamed("stream.syx")
    rcs, want = set(r for _, r in kr), g[kb][2]
    check(rcs == {0} and len(data) == 4 * int(g[kb][5]) and fnv(data) == want, f"{cfg}: 1D 2 streams 'seq basic' whole "
          f"({nfr} frames, {len(data)} bytes, rc {sorted(rcs)}): its FNV-1a 32 {fnv(data)} is its h32 {want}")
    # (review I2) every case run again hashes as its first run: no rc 4, the engine cases' too, in either order
    kr, _ = streamed("rerun.syx")
    bad = [(names[k] if k < len(names) else k, r) for k, r in kr if r != 0]
    want_k = list(range(ncase)) + ([ke[0]] if len(ke) > 1 else [])
    check([k for k, _ in kr] == want_k and not bad, f"{cfg}: 1D 2 frame 0 of every case again ({len(kr)} re-runs, the "
          f"engine cases {[names[k] for k in ke]} after each other): all rc 0{': ' + str(bad[:4]) if bad else ''}")
    kr, data = streamed("engstream.syx")
    rcs, want = set(r for _, r in kr), g[ke[-1]][2]
    check(rcs == {0} and len(data) == 4 * int(g[ke[-1]][5]) and fnv(data) == want, f"{cfg}: 1D 2 streams "
          f"'{names[ke[-1]]}' whole ({nfe} frames, {len(data)} bytes, its window refilled by runs again, rc {sorted(rcs)}): "
          f"its FNV-1a 32 {fnv(data)} is its h32 {want}")
    snd = re.findall(r"F0 7D 46 4C 1C ([0-9A-F ]+) F7", out.upper())
    check(len(snd) == 1 and snd[0].split()[0] == "00" and snd[0].split()[-2:] == ["7F", "00"],
          f"{cfg}: SOUND (a preset onto track 1) in the self-test boot: refused, engine 127 ({snd})")


def structure():
    s = (ROOT / "app" / "selftest.c").read_text()
    check(re.search(r"static volatile struct \{ uint32_t magic, inv; \} stx_ni STX_NOINIT;", s) is not None,
          "selftest.c: the .noinit flag is volatile (a power-on's garbage never folds into 'set')")
    t = (ROOT / "app" / "app.c").read_text()
    i = t.find("stx_boot_check()")
    check(0 < i < t.find("project_load(project_last_slot())") < t.find("plat_cpu2_barred() && !proj.one_core"),
          "app.c: the self-test boot returns before the project's load and the cpu2-bar save")
    for why, env in (("unset", {}), ("0", {"XY_SELFTEST": "0"}), ("empty", {"XY_SELFTEST": ""})):
        check(build.selftest_release_refusal(env) is None, f"build.py: a release with XY_SELFTEST {why}: allowed")
    for v in ("1", "2"):
        r = build.selftest_release_refusal({"XY_SELFTEST": v})
        check(bool(r) and "XY_SELFTEST" in r, f"build.py: a release with XY_SELFTEST={v} refused")
    r = run(["python3", "base/tools/build.py", "app", "--release", "0.99"], env=dict(os.environ, XY_SELFTEST="1"),
            check_rc=False)
    check(r.returncode != 0 and "XY_SELFTEST" in r.stdout + r.stderr, "build.py --release 0.99 with XY_SELFTEST=1: "
          f"refused (exit {r.returncode}) before anything is built")


def flip():
    run(["sh", "tests/host/dsp_hash.sh"])
    a = run(["build/host/dsp_hash", "--h32"]).stdout.splitlines()
    b = run(["build/host/dsp_hash", "--h32", "--flip", "7"]).stdout.splitlines()
    diff = [i for i, (x, y) in enumerate(zip(a, b)) if x != y]
    x, y = (a[7].split("\t"), b[7].split("\t")) if len(a) > 7 else ([], [])
    check(len(a) == len(b) and diff == [7] and x[2] != y[2] and x[3:] == y[3:], "dsp_hash --h32 --flip 7: case 7's h32 "
          "alone moves (one bit of its first sample)")


def main(argv):
    cfgs = argv or ["dh", "bn"]
    structure()
    flip()
    for cfg in cfgs:
        w, host = tree(cfg)
        n, fl = fresh(cfg, w, host)
        if n:
            safety(cfg, w, host, n, fl)
    print(f"selftest_test: {FAILS} failures")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
