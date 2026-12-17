#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The fault-class torture (up U12e; app/selftest_mul.c, TORTURE 30, a build with XY_SELFTEST=1) on the host: its
simulator built so from a copy of this tree (build/host/torture/dh: Deep Hauser + song), the kernels' C stand-ins
(no pi32 here; the device's shapes are checked on its image: kclass.py, private notes):
- refusals: in a normal boot (rc 1); in the self-test boot's first 31 s (rc 2); k 7, d 0 / 9, k2 at d 1, 0 s, k5 at
  d 10, k6 at d 9 (rc 3); a second start while one runs (rc 4);
- the slicing: a run of 2 s goes on across main-loop passes (a status asked in its middle is answered: running, its
  iterations so far), in slices no longer than the bound (each a main-loop pass: the platform feeds the watchdog
  between them), and ends when its time is up with its answer (1E 1) and a status that says done; 0 mismatches;
  (up U12e fix, review M1) with the block cap lifted (host command torture_slice) the time bound ends each slice;
- the checks: one fault injected at an iteration (host command torture_inject: the product's low or high word, a loaded
  value, the filler count, sp, the loop counter's shadow, and (M1) the kernel's own counter, which ends its call at once
  and is counted when the call returns early) is found, once, at that iteration, under its kind, on every kernel (k5
  and k6, the direction controls, too);
- the restart count: a crash during a run (the script's "crash": the restart, .noinit kept) comes back as a normal
  boot with the boot count one up and one more crash record; tools/torture_read.py's account() counts it as one
  failure of the kernel that was running (and a power cycle, the count lost, as one too);
- (up U12e fix, review I1) a run cut by restarts is resumed and summed (a fake device on a virtual clock): each piece's
  mismatches before its restart kept, one failure a restart, the rate failures / the seconds actually run, a run
  stopped after MAX_RESTARTS restarts; (up U12e fix2, re-review N1) a fake device that drops off USB on a restart
  (status timing out after Dev.ask's 9 s, the re-enumeration taking seconds): a cut piece's seconds bounded by the new
  boot's uptime, secs_run within a few s of the seconds actually run; (up U12 tidy, U12e fix2 review M1, M3) a hang
  that ends in a watchdog reset 8 s later bounded by the first status that timed out, and the start's round trip
  (0.3 s): no cut piece under its true seconds (the bounds count from t_go, not t_ack);
- the power rule (torture_read.py plan / verdict; review I2): the direction controls k5 at d + 1 and k6 at d for each
  d where k0 failed, each for 5 / r0(d) s (at least 120, at most 1,800: fix2, N2); k1 at d for 30 / rB(d + 1) s, k2
  for 30 / rA(d) s, capped at 1,800 s ("weak" past the cap), a kernel whose control never failed not run: "blind" when
  k0's rate predicted >= 5 in the control's time, else "inconclusive" (N2, and a shorter 0 control run again); k4 and
  k3 (M2) for the longest; "blind" when k0 never failed or every k1 / k2 is blind; a k0 failure at d > 4 says W must
  grow (M3); a FOUND is on the verdict's last line (fix2, N3); a control run again printed once, its older run
  marked superseded (U12 tidy, fix2 review M2);
- the device's slice bounds are at most 1 s (source), and the kernels' asm is in no other file.
  python3 tests/host/torture_test.py"""
import math
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import torture_read as tr  # noqa: E402

FAILS = 0
MF, NAME, ENV = "builds/deephauser.toml", "deephauser", ['"LOOM_MODS=song"', '"LOOM_SONG_LIVE=1"']


def check(ok, what):
    global FAILS
    print(("ok   " if ok else "FAIL ") + what)
    FAILS += not ok


def guarded(fn):
    """a test of torture_read's API run so that an older API (a TypeError, a missing name) is a FAIL, not a stop"""
    try:
        fn()
    except Exception as e:  # noqa: BLE001
        check(False, f"{fn.__name__}: {type(e).__name__}: {e}")


def tree():
    w = ROOT / "build" / "host" / "torture" / "dh"
    shutil.rmtree(w, ignore_errors=True)
    w.mkdir(parents=True)
    for d in ("app", "tools", "tests", "builds", "docs", "port"):
        if (ROOT / d).exists():
            shutil.copytree(ROOT / d, w / d, ignore=shutil.ignore_patterns("build", "__pycache__"))
    shutil.copy(ROOT / "build.sh", w / "build.sh")
    (w / "base").symlink_to((ROOT / "base").resolve())
    t = (w / MF).read_text()
    t2 = re.sub(r'"LOOM_MODS=[a-z,]*"\]', ", ".join(ENV) + "]", t)
    if t2 == t:
        raise SystemExit(f"torture_test: {MF}: its env line not found")
    (w / MF).write_text(t2)
    r = subprocess.run(["sh", "build.sh", "--host", "--manifest", MF], cwd=w, env=dict(os.environ, XY_SELFTEST="1"),
                       capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-3000:], r.stderr[-3000:])
        raise SystemExit("torture_test: the simulator did not build")
    return w, w / "app" / "build" / "host" / f"{NAME}_host"


def sx(*b):
    return "sysex F0 7D 46 4C 1E " + " ".join(f"{x & 127:02X}" for x in b) + " F7"


def start(k, d, secs):
    return sx(k, d, secs & 127, secs >> 7)


STATUS = sx(127)


def replies(path):
    return [tr.decode(d[3:]) for d in tr.frames(path.read_bytes()) if d[:4] == tr.HDR + [tr.CMD]]


def sim(host, w, name, lines, timeout=None):
    s = w / f"{name}.xy"
    s.write_text("\n".join(lines) + "\n")
    out = w / f"o_{name}"
    out.mkdir(exist_ok=True)
    e = dict(os.environ)
    e.pop("LOOM_SELFTEST_BOOT", None)
    try:
        r = subprocess.run([str(host), str(s), str(out)], capture_output=True, text=True, env=e, timeout=timeout)
    except subprocess.TimeoutExpired:
        check(False, f"{name}: the simulator did not finish in {timeout} s")
        return out, ""
    fails = [ln for ln in r.stdout.splitlines() if ln.startswith("FAIL")]
    check(r.returncode == 0 and not fails, f"{name}: the script's own checks (exit {r.returncode})"
          + (f": {fails[:3]}" if fails else ""))
    return out, r.stdout


def scenario_main(w, host):
    lines = ["wait 500", "sysex_log out:a.syx",
             start(0, 1, 2), STATUS,                                    # a normal boot: refused; state 0
             "sysex F0 7D 46 4C 1D 00 F7", "wait 400", "expect selftest_boot 1",
             start(0, 1, 2),                                            # the self-test boot's first 31 s
             start(7, 1, 2), start(0, 0, 2), start(0, 9, 2), start(2, 1, 2), start(0, 1, 0),
             "wait 31000", STATUS,
             start(0, 3, 2), start(0, 3, 2),                            # started; a second: busy
             "wait 1000", STATUS, "wait 1200", STATUS]
    inj = [(1, 0, 2, 100), (2, 3, 4, 201), (3, 1, 2, 300), (4, 2, 2, 402), (5, 4, 8, 500), (1, 1, 1, 77),
           (2, 2, 5, 33), (3, 3, 7, 1000), (4, 0, 6, 64), (5, 1, 8, 90), (6, 0, 5, 11), (6, 3, 1, 12),
           (2, 5, 9, 40), (2, 6, 2, 41), (1, 5, 1, 42), (6, 6, 8, 43), (4, 5, 3, 44), (3, 6, 4, 46),
           (7, 0, 2, 100), (7, 5, 3, 254)]
    for what, k, d, at in inj:
        lines += [f"torture_inject {what} {at}", start(k, d, 1), "wait 1100", STATUS]
    lines += ["torture_inject 0", start(5, 10, 1), start(6, 9, 1), "sysex_log off"]
    out, _ = sim(host, w, "main", lines)
    r = replies(out / "a.syx")
    acks = [x for x in r if x["kind"] == "ack"]
    sts = [x for x in r if x["kind"] == "status"]
    dones = [x for x in r if x["kind"] == "done"]
    check([a["rc"] for a in acks[:9]] == [1, 2, 3, 3, 3, 3, 3, 0, 4],
          f"refusals: a normal boot 1, the first 31 s 2, k 7 / d 0 / d 9 / k2 d 1 / 0 s 3, a start 0, a second 4: "
          f"{[a['rc'] for a in acks[:9]]}")
    check([a["rc"] for a in acks[-2:]] == [3, 3] and [a["rc"] for a in acks[9:-2]] == [0] * len(inj),
          f"k5 at d 10 and k6 at d 9 refused (3), every injected run started, k5 at d 9 included: "
          f"{[a['rc'] for a in acks[9:]]}")
    check(len(sts) >= 4 and sts[0]["state"] == 0 and sts[1]["state"] == 1,
          f"status: a normal boot 0, the self-test boot before any run 1 ({[s['state'] for s in sts[:2]]})")
    if len(sts) >= 4 and dones:
        mid, end, d0 = sts[2], sts[3], dones[0]
        check(mid["state"] == 2 and mid["k"] == 0 and mid["d"] == 3 and mid["iters"] > 0 and 900 <= mid["elapsed"] <= 1100
              and mid["slices"] >= 40, f"the slicing: 1 s into a 2-s run a status is answered (the main loop runs on): "
              f"running, {mid['iters']} iterations, {mid['slices']} slices, {mid['elapsed']} ms")
        check(end["state"] == 3 and d0["k"] == 0 and d0["d"] == 3 and d0["secs"] == 2 and d0["mism"] == 0
              and d0["iters"] == end["iters"] and d0["iters"] % 2 == 0 and d0["slices"] >= 100,
              f"the run ended at its 2 s with its answer (1E 1): {d0['iters']} iterations, {d0['mism']} mismatches, "
              f"{d0['slices']} slices; the status after it: done ({end['state']})")
        check(0 < d0["slice_max"] <= 100000000, f"each slice under the host's 1 s (plat_cycles ns / 10): the longest "
              f"{d0['slice_max']}")
    else:
        check(False, f"the run's statuses and answer ({len(sts)} statuses, {len(dones)} answers)")
    kinds = ["product", "load", "fill", "sp", "counter", "product", "counter"]
    got = dones[1:]
    check(len(got) == len(inj), f"every injected run answered ({len(got)} of {len(inj)})")
    for (what, k, d, at), x in zip(inj, got):
        want = {b: int(b == kinds[what - 1]) for b in kinds[:5]}
        first = at if what != 7 else (at // 2 + 1) * 2     # (7: counted when the call returns early, after the block)
        ok = x["k"] == k and x["d"] == d and x["mism"] == 1 and x["first"] == first and x["bad"] == want
        if what == 7:
            ok &= x["slice_max"] < 2000000   # (review M1: the guard ends the call at once; not ~8M blocks later)
        check(ok, f"k{k} d {d}: one {kinds[what - 1]} fault ({what}) at iteration {at}: found {x['mism']} at "
                  f"{x['first']} { {b: v for b, v in x['bad'].items() if v} }"
                  + (f", the longest slice {x['slice_max']} ticks" if what == 7 else ""))


def scenario_slice(w, host):
    """(review M1) the time bound ends a slice when the block cap is out of the way"""
    lines = ["wait 500", "sysex F0 7D 46 4C 1D 00 F7", "wait 400", "expect selftest_boot 1", "wait 31000",
             "torture_slice 1000000 1073741824", "sysex_log out:s.syx", start(0, 2, 1), "wait 1200", STATUS,
             "sysex_log off"]
    out, _ = sim(host, w, "slice", lines, timeout=240)
    p = out / "s.syx"
    dones = [x for x in replies(p) if x["kind"] == "done"] if p.exists() else []
    if dones:
        x = dones[0]
        check(x["mism"] == 0 and x["slices"] >= 2 and 1000000 <= x["slice_max"] < 21000000,
              f"the slice's time bound ends it (block cap lifted, 1,000,000 ticks): the longest slice "
              f"{x['slice_max']} ticks, {x['slices']} slices, {x['iters']} iterations")
    else:
        check(False, "the time-bound run's answer (a slice that never ended?)")


def scenario_restart(w, host):
    lines = ["wait 500", "sysex F0 7D 46 4C 1D 00 F7", "wait 400", "expect selftest_boot 1", "wait 31000",
             "sysex_log out:b.syx", STATUS, "sysex F0 7D 4C 48 F7", "sysex_log off", "sysex_log out:c.syx",
             start(0, 1, 20), "wait 1500", "crash 02012344 3", "wait 600", "expect selftest_boot 0", STATUS,
             "sysex F0 7D 4C 48 F7", "expect crashes 1", "sysex_log off"]
    out, _ = sim(host, w, "restart", lines)
    b, c = replies(out / "b.syx"), replies(out / "c.syx")
    before = [x for x in b if x["kind"] == "status"]
    after = [x for x in c if x["kind"] == "status"]
    ack = [x for x in c if x["kind"] == "ack"]

    def records(p):
        texts = [bytes(d[3:]) for d in tr.frames(p.read_bytes()) if d[:3] == [0x7D, 0x4C, 0x48]]
        sys.path.insert(0, str(ROOT / "base" / "tools"))
        import fm1_remote
        recs, end = fm1_remote.parse_crash_frames(texts)
        return len(recs) if end is not None else None
    cb, ca = records(out / "b.syx"), records(out / "c.syx")
    if before and after and ack:
        a = tr.account(0, {**before[0], "run": ack[0]["run"] - 1}, after[-1], None, cb, ca)
        check(ack[0]["rc"] == 0 and after[-1]["state"] == 0 and after[-1]["boots"] == before[0]["boots"] + 1
              and cb == 0 and ca == 1, f"a crash during a run: a normal boot after it, the boot count "
              f"{before[0]['boots']} -> {after[-1]['boots']}, crash records {cb} -> {ca}")
        check(a["restarts"] == 1 and a["failures"] == 1 and a["k"] == 0 and not a["complete"]
              and a["new_crash_records"] == 1, f"torture_read.account: the restart is one failure of k0: {a}")
        p = tr.account(0, {**before[0], "run": 0}, {**after[-1], "boots": 1, "ms": 5000}, None)
        check(p["restarts"] == 1 and p["failures"] == 1, f"a power cycle (the count lost) counts one: {p['failures']}")
        q = tr.account(1, {**before[0], "run": 0}, {**before[0], "state": 3, "run": 1, "mism": 2}, None)
        check(q["restarts"] == 0 and q["failures"] == 2 and q["complete"], f"a run with 2 mismatches and no restart: "
              f"{q['failures']} failures")
    else:
        check(False, f"the restart scenario's replies ({len(before)}, {len(after)}, {len(ack)})")


class FakeDev:
    """(review I1) the FM-1 as torture_read sees it, on a virtual clock: crash(piece) -> the torture second of that
    piece at which it crashes (None: it does not); mps: mismatches a torture second (counted whole); start_lat (up U12
    tidy, U12e fix2 review M3): the start command's round trip, the run starting halfway through it (after t_go, before
    the ack)"""

    def __init__(self, crash, mps=0.0, start_lat=0.0):
        self.t, self.boot_t, self.boots, self.state, self.run, self.ncrash = 0.0, 0.0, 1, 0, 0, 0
        self.crash, self.mps, self.piece, self.t0, self.secs, self.k, self.d = crash, mps, -1, 0.0, 0, 0, 0
        self.start_lat = start_lat

    def clock(self):
        return self.t

    def sleep(self, s):
        self.t += s
        if self.state == 2:
            c = self.crash(self.piece)
            if c is not None and self.t - self.t0 >= c:
                self.boots += 1
                self.state, self.run, self.ncrash, self.boot_t = 0, 0, self.ncrash + 1, self.t0 + c
            elif self.t - self.t0 >= self.secs:
                self.state = 3

    def status(self):
        e = min(self.t - self.t0, self.secs) if self.state in (2, 3) else 0.0
        mism = int(self.mps * e) if self.state in (2, 3) else 0
        return {"kind": "status", "state": self.state, "k": self.k, "d": self.d, "secs": self.secs,
                "elapsed": int(round((self.t - self.t0) * 1000)) if self.state in (2, 3) else 0,
                "iters": int(e * 1000), "mism": mism, "first": 7 if mism else 0,
                "bad": {b: (mism if b == "product" else 0) for b in tr.BAD}, "slices": int(e * 2),
                "slice_max": 12000000, "boots": self.boots, "ms": int(round((self.t - self.boot_t) * 1000)),
                "run": self.run, "cases_done": 0, "cases": 0}

    def selftest_boot(self):
        if self.state == 0:
            self.boots, self.state, self.boot_t = self.boots + 1, 1, self.t
        self.t = max(self.t, self.boot_t + 31.5)
        return self.status()

    def crashes(self):
        return self.ncrash

    def start(self, k, d, secs):
        self.t += self.start_lat / 2
        self.piece, self.run, self.state, self.t0, self.secs, self.k, self.d = (self.piece + 1, self.run + 1, 2, self.t,
                                                                                 secs, k, d)
        self.t += self.start_lat / 2
        return {"kind": "ack", "k": k, "d": d, "rc": 0, "why": "started", "boots": self.boots, "ms": 0, "run": self.run}

    def reopen(self, timeout=60.0):
        pass


class UsbFakeDev(FakeDev):
    """(up U12e fix2, re-review N1) a restart as the FM-1 makes it: the new boot starts boot_lat s after the crash, and
    the FM-1 is off USB until reopen(): status() costs Dev.ask's 3 tries x 3 s and raises TimeoutError; reopen() waits
    for the re-enumeration (reenum s after the boot) and the port's open (0.5 s). A hang that ends in a watchdog reset
    (up U12 tidy, U12e fix2 review M1) is boot_lat = the watchdog's ~8 s + the boot's 0.25 s: the FM-1 answers nothing
    from the crash on"""

    def __init__(self, crash, mps=0.0, boot_lat=0.25, reenum=4.0, start_lat=0.0):
        super().__init__(crash, mps, start_lat)
        self.boot_lat, self.reenum, self.down, self.back = boot_lat, reenum, False, 0.0

    def sleep(self, s):
        b = self.boots
        super().sleep(s)
        if self.boots != b:
            self.boot_t += self.boot_lat
            self.down, self.back = True, self.boot_t + self.reenum

    def status(self):
        if self.down:
            self.t += 9.0
            raise TimeoutError("off USB")
        return super().status()

    def reopen(self, timeout=60.0):
        self.t = max(self.t, self.back) + 0.5
        self.down = False


def usb_drop():
    """(up U12e fix2, re-review N1) a cut piece's seconds are bounded by the new boot's uptime: the status timeout and
    the re-enumeration are not torture seconds; secs_run within a few s of the seconds actually run"""
    for c in (2.0, 5.0, 9.0, 60.0):
        f = UsbFakeDev(lambda p, c=c: c)
        r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
        ps = r["pieces"]
        true = sum(min(p["secs"], c) if p["restarts"] else p["secs"] for p in ps)
        cut = [p for p in ps if p["restarts"]]
        # (over by at most the reboot's latency a cut piece: never under the true time, a few s in all)
        ok = (cut and all(c - 1e-9 <= p["secs_run"] <= c + f.boot_lat + 1e-6 for p in cut)
              and true - 1e-6 <= r["secs_run"] <= min(true + 3.0, true + len(cut) * f.boot_lat + 1e-6)
              and r["failures"] > 0 and abs(tr.rate(r) - r["failures"] / r["secs_run"]) < 1e-12)
        check(ok, f"off USB on a restart, a crash {c:.0f} s into every piece: secs_run {r['secs_run']:.2f} s against "
                  f"{true:.2f} s actually run, rate {tr.rate(r):.4f} against {r['failures'] / true:.4f} "
                  f"({[(p['secs'], p['secs_run']) for p in ps]})")
    f = UsbFakeDev(lambda p: 5.0, boot_lat=-200.0)      # (a new boot's uptime longer than the run: a host clock step)
    r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
    check(all(p["secs_run"] >= 0 for p in r["pieces"]) and r["secs_run"] >= 0,
          f"a cut piece's seconds never below 0: {[p['secs_run'] for p in r['pieces']]}")


def iv_of(n):
    """run_piece's poll interval for an n-s piece"""
    return min(5.0, max(0.5, n / 20.0))


def wdt_hang():
    """(up U12 tidy, U12e fix2 review M1) a hang that ends in a watchdog reset: the FM-1 answers nothing from the
    crash, its new boot starts ~8 s later. A cut piece's seconds are bounded by the first status that timed out (the
    FM-1 was no longer running torture then, give or take one slice): over by at most one poll interval + SLICE_S,
    never by the watchdog's 8 s, and never under the seconds actually run"""
    sl = getattr(tr, "SLICE_S", 1.0)
    m = re.search(r"#else\n#define STM_SLICE_TICKS (\d+)u", (ROOT / "app" / "selftest_mul.c").read_text())
    check(hasattr(tr, "SLICE_S") and m is not None and tr.SLICE_S * tr.TICK_HZ >= int(m[1]) and tr.SLICE_S <= 1.0,
          f"SLICE_S (a status waits at most one slice) covers the device's slice bound {m[1] if m else '?'} ticks: "
          f"{getattr(tr, 'SLICE_S', None)}")
    for c in (2.0, 5.0, 9.0, 60.0):
        f = UsbFakeDev(lambda p, c=c: c, boot_lat=8.25)
        r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
        ps = r["pieces"]
        cut = [p for p in ps if p["restarts"]]
        true = sum(min(p["secs"], c) if p["restarts"] else p["secs"] for p in ps)
        ok = (cut and all(min(p["secs"], c) - 1e-9 <= p["secs_run"]
                          <= min(p["secs"], c + iv_of(p["secs"]) + sl) + 1e-6 for p in cut)
              and all(p["secs_run"] < c + 8.0 for p in cut)
              and r["secs_run"] >= true - 1e-6 and r["failures"] > 0)
        check(ok, f"a watchdog-reset hang {c:.0f} s into every piece (new boot 8.25 s after it): secs_run "
                  f"{r['secs_run']:.2f} s against {true:.2f} s actually run, each cut piece within a poll interval + "
                  f"{sl} s of its crash ({[(p['secs'], round(p['secs_run'], 2)) for p in ps]})")
    f = UsbFakeDev(lambda p: 5.0 if p == 0 else None, boot_lat=8.25)
    r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
    check(len(r["pieces"]) == 2 and 5.0 <= r["pieces"][0]["secs_run"] <= 5.0 + 5.0 + sl
          and r["pieces"][0]["secs_run"] < 13.0 and r["secs_run"] >= 120.0 - 1e-6,
          f"the review's scenario, one hang 5 s in: that piece {r['pieces'][0]['secs_run']:.2f} s (not ~13), the rest "
          f"run: {[(p['secs'], round(p['secs_run'], 2)) for p in r['pieces']]}")
    for c in (5.3, 10.2):
        f = SliceFakeDev(lambda p, c=c: c if p == 0 else None, boot_lat=8.25)
        r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
        p0 = r["pieces"][0]
        check(f.lost == 1 and p0["restarts"] == 1 and c - 1e-9 <= p0["secs_run"] <= c + sl + 1e-6,
              f"a hang {c} s in, while a status sent before it waits for the slice's end (no answer): that piece "
              f"{p0['secs_run']:.2f} s, not under the {c} s run (SLICE_S)")
    f = GlitchFakeDev(lambda p: 30.0 if p == 0 else None)
    r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
    p0 = r["pieces"][0]
    check(f.glitched == 1 and p0["restarts"] == 1 and 30.0 - 1e-9 <= p0["secs_run"] <= 30.0 + 5.0 + 1e-6,
          f"a status that timed out with no restart (a USB glitch at 10 s), then a crash at 30 s found on USB: the "
          f"glitch's time not taken for the crash's: that piece {p0['secs_run']:.2f} s")


class SliceFakeDev(UsbFakeDev):
    """(U12 tidy) a status is answered between two slices (0.5 s): a status sent less than a slice before the crash is
    never answered"""

    def __init__(self, crash, **kw):
        super().__init__(crash, **kw)
        self.lost = 0

    def status(self):
        c = self.crash(self.piece) if self.state == 2 else None
        if not self.down and c is not None and self.t - self.t0 < c <= self.t - self.t0 + 0.5:
            self.lost += 1
            self.sleep(9.0)                    # (Dev.ask's 3 x 3 s: the crash comes in them)
            raise TimeoutError("lost in the slice")
        return super().status()


class GlitchFakeDev(FakeDev):
    """(U12 tidy) one status of the first piece, 10 s in, times out with no restart (Dev.ask's 9 s; reopen at once)"""

    def __init__(self, crash, **kw):
        super().__init__(crash, **kw)
        self.glitched = 0

    def status(self):
        if self.piece == 0 and self.state == 2 and not self.glitched and self.t - self.t0 >= 10.0:
            self.glitched = 1
            self.t += 9.0
            raise TimeoutError("a glitch")
        return super().status()


def t_go_pin():
    """(up U12 tidy, U12e fix2 review M3) a cut piece's bound counts from t_go (before the start command), not t_ack:
    with the start command's round trip 0.3 s (the run starting 0.15 s into it) and a new boot at the crash, no cut
    piece comes in under its true seconds, with the FM-1 on USB (the poll's bound) and off it (the new boot's)"""
    for usb in (False, True):
        for c in (2.0, 5.1, 9.0):
            f = (UsbFakeDev(lambda p, c=c: c, boot_lat=0.0, start_lat=0.3) if usb
                 else FakeDev(lambda p, c=c: c, start_lat=0.3))
            r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
            cut = [p for p in r["pieces"] if p["restarts"]]
            ok = cut and all(min(p["secs"], c) - 1e-9 <= p["secs_run"] <= min(p["secs"], c) + 0.3 + 1e-6 for p in cut)
            check(ok, f"the start's round trip 0.3 s, a crash {c} s in ({'off USB' if usb else 'on USB'}): no cut "
                      f"piece under its true seconds: {[(p['secs'], round(p['secs_run'], 3)) for p in r['pieces']]}")


def resume():
    """(review I1) a run cut by restarts: resumed, its pieces summed, the rate from the seconds actually run"""
    f = FakeDev(lambda p: 9.0 if p == 0 else None, mps=0.5)
    r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
    # piece 1: polled at 5 s (2 mismatches), the crash at 9 s found at 10 s: 9 s run (the new boot's uptime 1 s at
    # 10 s: fix2, re-review N1); piece 2: 111 s, 55
    check(len(r["pieces"]) == 2 and r["restarts"] == 1 and r["mism"] == 2 + 55 and r["failures"] == 58
          and r["secs_run"] == 120 and r["pieces"][0]["secs_run"] == 9.0 and r["pieces"][1]["secs"] == 111
          and not r["stopped_early"] and r["iters"] == 5000 + 111000,
          f"one crash 9 s in: resumed for the 111 s left, 2 mismatches before it kept, 58 failures in "
          f"{r['secs_run']} s "
          f"({[(p['secs'], p['secs_run'], p['failures']) for p in r['pieces']]})")
    f = FakeDev(lambda p: 9.0, mps=0.5)
    r = tr.run_one(f, 0, 1, 120, clock=f.clock, sleep=f.sleep, quiet=True)
    ps = r["pieces"]
    # (each piece: its mismatches by the last poll before 9 s, one restart; its seconds bounded by the new boot's
    # uptime (fix2): the 9 s run)
    check(len(ps) == tr.MAX_RESTARTS == 10 and r["restarts"] == 10 and r["stopped_early"]
          and all(p["restarts"] == 1 and p["mism"] >= 2 and abs(p["secs_run"] - 9.0) < 1e-6 for p in ps)
          and r["failures"] == sum(p["failures"] for p in ps) == 10 + sum(p["mism"] for p in ps)
          and abs(r["secs_run"] - sum(p["secs_run"] for p in ps)) < 1e-6 and r["secs_run"] < 120
          and abs(tr.rate(r) - r["failures"] / r["secs_run"]) < 1e-12 and tr.rate(r) > 0.3,
          f"a crash 9 s into every piece: stopped after {len(ps)} restarts, {r['failures']} failures in "
          f"{r['secs_run']} s, rate {tr.rate(r):.3f} / s (the planned 120 s would give {r['failures'] / 120:.3f})")
    runs, notes, _ = tr.plan({"1": r}, [])
    k4 = [x for x in runs if x[0] == 4]
    w4 = math.ceil(30 / tr.rate(r) - 1e-9)
    check(k4 and k4[0][2] == w4 and w4 <= 100, f"plan: k4 from that rate: 30 / rate = {w4} s ({k4})")
    f = FakeDev(lambda p: 2.0 if p == 0 else None)
    r = tr.run_one(f, 0, 2, 120, clock=f.clock, sleep=f.sleep, quiet=True)
    check(r["failures"] == 1 and r["pieces"][0]["secs_run"] == 2.0 and r["secs_run"] == 120 and r["first"] is None,
          f"a crash before the first poll: that piece's seconds bounded by the new boot's uptime (2 s), the rest run: "
          f"{[(p['secs'], p['secs_run']) for p in r['pieces']]}")
    f = FakeDev(lambda p: None, mps=0.25)
    r = tr.run_one(f, 0, 3, 120, clock=f.clock, sleep=f.sleep, quiet=True)
    check(len(r["pieces"]) == 1 and r["failures"] == 30 and r["secs_run"] == 120 and r["complete"],
          f"no restart: one piece, its answer's 30 mismatches in 120 s ({r['failures']}, {r['secs_run']})")
    old = {"secs": 120, "failures": 6, "iters": 1}
    check(tr.secs_of(old) == 120 and tr.rate(old) == 0.05, "a result without secs_run (before the fix): its secs")


def run(k, d, secs, failures):
    return {"k": k, "d": d, "secs": secs, "secs_run": secs, "failures": failures, "iters": 1}


def power_rule():
    sw = {str(d): {"secs": 120, "failures": 0} for d in range(1, 9)}
    runs, notes, _ = tr.plan(sw)
    check(runs == [] and notes and notes[0].startswith("blind"), f"plan: k0 never failed: blind ({notes[:1]})")
    word, _ = tr.verdict({"sweep": {d: dict(v, iters=1) for d, v in sw.items()}})
    check(word == "blind", f"verdict with k0 at 0 everywhere: {word}")
    sw["2"], sw["3"] = {"secs": 120, "failures": 12}, {"secs": 120, "failures": 1}
    check(tr.control_runs(sw) == [(5, 3, 120), (5, 4, 600), (6, 2, 120), (6, 3, 600)],
          f"the direction controls: k5 (load before) at d + 1, k6 (load after) at d, each until k0's rate at d "
          f"predicts 5 (at least 120 s; fix2): {tr.control_runs(sw)}")
    ctl = [run(5, 3, 120, 12), run(5, 4, 120, 1), run(6, 2, 120, 6), run(6, 3, 600, 0)]
    runs, notes, st = tr.plan(sw, ctl)
    want = [(1, 2, 300, 30.0), (2, 2, 600, 30.0), (1, 3, 1800, 15.0), (4, 2, 1800, 180.0), (3, 2, 1800, None)]
    check([(k, d, s, None if p is None else round(p, 1)) for k, d, s, p in runs] == want,
          f"plan: k1 d 2 from k5 d 3 (12 / 120: 300 s), k2 d 2 from k6 d 2 (6 / 120: 600 s), k1 d 3 from k5 d 4 "
          f"(capped: 15 predicted), k2 d 3 not run (k6 d 3 never failed), k4 and k3 for the longest: {runs}")
    check(st[(2, 3)] == "blind" and any(n.startswith("blind: k2 XRET d 3") for n in notes)
          and st[(1, 3)] == "weak", f"plan: k2 d 3 blind (k6 d 3 0 in 600 s, k0's rate predicted 5), k1 d 3 weak: {st}")
    res = {"sweep": {d: dict(v, iters=1) for d, v in sw.items()}, "controls": ctl,
           "power": [run(k, d, s, 0) for k, d, s, _ in runs]}
    word, lines = tr.verdict(res)
    check(word == "weak" and "k2 XRET d 3: blind" in lines, f"verdict with d 3 capped and blind: weak ({word})")
    # review I2's scenario: every k0 failure from its load after the multiply
    sw = {str(d): {"secs": 120, "failures": 0} for d in range(1, 9)}
    sw["2"] = {"secs": 120, "failures": 12}
    ctl = [run(5, 3, 120, 0), run(6, 2, 120, 12)]
    runs, notes, st = tr.plan(sw, ctl)
    check([(k, d) for k, d, _, _ in runs] == [(2, 2), (4, 2), (3, 2)] and st[(1, 2)] == "blind",
          f"k0's failures all after the multiply: k1 not run, blind (its 0 would say nothing): {runs}, {st}")
    res = {"sweep": {d: dict(v, iters=1) for d, v in sw.items()}, "controls": ctl,
           "power": [run(k, d, s, 0) for k, d, s, _ in runs]}
    word, lines = tr.verdict(res)
    check(word == "weak" and "k1 XCALL d 2: blind" in lines and "k2 XRET d 2: powered" in lines,
          f"verdict: never powered with k1 blind ({word})")
    sw = {str(d): {"secs": 120, "failures": 0} for d in range(1, 9)}
    sw["1"] = {"secs": 120, "failures": 40}
    ctl = [run(5, 2, 120, 0)]
    runs, notes, st = tr.plan(sw, ctl)
    res = {"sweep": {d: dict(v, iters=1) for d, v in sw.items()}, "controls": ctl,
           "power": [run(k, d, s, 0) for k, d, s, _ in runs]}
    word, _ = tr.verdict(res)
    check(word == "blind" and st == {(1, 1): "blind", (4, 1): "planned"} and any("k2 at d 1" in n for n in notes),
          f"k0 failing at d 1 only, k5 at d 2 never: k1 blind, no k2 shape at d 1 (said): blind ({word}, {st})")
    # k1 at d from k5 at d + 1 (its distance in time), not d
    sw = {str(d): {"secs": 120, "failures": 0} for d in range(1, 9)}
    sw["2"] = {"secs": 120, "failures": 12}
    ctl = [run(5, 2, 120, 60), run(5, 3, 120, 12), run(6, 2, 120, 12)]
    runs, notes, st = tr.plan(sw, ctl)
    check(runs[0][:3] == (1, 2, 300) and round(runs[0][3], 1) == 30.0, f"k1 d 2 planned from k5 d 3 (300 s), not k5 d 2 (60 s): {runs[0]}")
    res = {"sweep": {d: dict(v, iters=1) for d, v in sw.items()}, "controls": ctl,
           "power": [run(k, d, s, 0) for k, d, s, _ in runs]}
    word, lines = tr.verdict(res)
    check(word == "powered" and [(k, d) for k, d, _, _ in runs] == [(1, 2), (2, 2), (4, 2), (3, 2)],
          f"both directions failing, every run done: powered, k3 scheduled with k4 (review M2) ({word}, {runs})")
    res["power"] = res["power"][:2] + res["power"][3:]
    word, _ = tr.verdict(res)
    check(word == "weak", f"verdict with k4's run missing: not powered ({word})")
    runs, notes, st = tr.plan(sw, ctl[:2])
    check(st[(2, 2)] == "missing" and any(n.startswith("missing: k6 K0A d 2") for n in notes),
          f"a control not run: its kernel missing ({st})")
    res = {"sweep": {d: dict(v, iters=1) for d, v in sw.items()}, "controls": ctl,
           "power": [run(k, d, s, 2 if k == 1 else 0) for k, d, s, _ in tr.plan(sw, ctl)[0]]}
    word, lines = tr.verdict(res)
    check(any(n.startswith("FOUND: k1 XCALL d 2 failed 2") for n in lines), f"a k1 failure is FOUND ({lines[-3:]})")
    short = [dict(r, secs_run=100) if r["k"] == 2 else r for r in res["power"]]
    word, lines = tr.verdict(dict(res, power=[dict(r, failures=0) for r in short]))
    check(word == "weak" and any(n.startswith("weak: k2 XRET d 2: 100 s run") for n in lines),
          f"a power run cut short (100 of 300 s): weak ({word})")
    sw["6"] = {"secs": 120, "failures": 1}
    word, lines = tr.verdict({"sweep": {d: dict(v, iters=1) for d, v in sw.items()}})
    check(any(n.startswith("W: k0 failed at d 6 > 4") for n in lines), f"a k0 failure past W flagged (review M3)")


def control_rule():
    """(up U12e fix2, re-review N2) a direction control runs until k0's rate at that d predicts >= 5 failures (at least
    120 s, at most CAP_S); a control's 0 is "blind" only when k0's rate predicted >= 5 for the seconds it ran, else
    "inconclusive"; the note says what was seen ("never failed in N s"), not a cause"""
    sw = {str(d): {"secs": 120, "failures": 0} for d in range(1, 9)}
    sw["2"], sw["3"] = {"secs": 120, "failures": 12}, {"secs": 120, "failures": 1}
    sw["5"] = {"secs": 1200, "failures": 1}
    cr = tr.control_runs(sw)
    check(cr == [(5, 3, 120), (5, 4, 600), (5, 6, 1800), (6, 2, 120), (6, 3, 600), (6, 5, 1800)],
          f"the controls' seconds: 5 / r0(d), at least 120 s, capped at {tr.CAP_S} s: {cr}")
    ctl = [run(5, 3, 120, 12), run(5, 4, 600, 0), run(6, 2, 120, 6), run(6, 3, 120, 0), run(5, 6, 1800, 0),
           run(6, 5, 1800, 0)]
    runs, notes, st = tr.plan(sw, ctl)
    nb = [n for n in notes if n.startswith("blind: k1 XCALL d 3")]
    ni = [n for n in notes if n.startswith("inconclusive: k2 XRET d 3")]
    check(st[(1, 3)] == "blind" and nb and "never failed in 600 s" in nb[0] and "came from" not in nb[0]
          and "predicted 5.0" in nb[0], f"k5 d 4: 0 in 600 s, k0's rate at d 3 predicted 5: blind, said as seen: {nb}")
    check(st[(2, 3)] == "inconclusive" and ni and "predicted 1.0" in ni[0] and "600 s" in ni[0]
          and (2, 3) not in [(k, d) for k, d, _, _ in runs],
          f"k6 d 3: 0 in 120 s, k0's rate predicted 1 (< 5): inconclusive, not run, its control's time said: {ni}")
    check(st[(1, 5)] == "inconclusive" and st[(2, 5)] == "inconclusive",
          f"k0 at d 5 1 in 1,200 s: its controls capped at 1,800 s predict 1.5: inconclusive ({st})")
    todo = tr.controls_todo(sw, ctl)
    check(todo == [(6, 3, 600)], f"a 0 control shorter than its seconds is run again (the older 120 s): {todo}")
    todo = tr.controls_todo(sw, [run(5, 4, 120, 1) if (c["k"], c["d"]) == (5, 4) else c for c in ctl])
    check(todo == [(6, 3, 600)], f"a shorter control that failed is not run again (its rate is measured): {todo}")
    res = {"sweep": {d: dict(v, iters=1) for d, v in sw.items()}, "controls": ctl,
           "power": [run(k, d, s, 0) for k, d, s, _ in runs]}
    word, lines = tr.verdict(res)
    check(word == "weak" and "k2 XRET d 3: inconclusive" in lines,
          f"verdict with an inconclusive control: weak ({word})")
    sw = {str(d): {"secs": 120, "failures": 0} for d in range(1, 9)}
    sw["2"] = {"secs": 120, "failures": 1}
    ctl = [run(5, 3, 600, 0), run(6, 2, 120, 0)]
    runs, notes, st = tr.plan(sw, ctl)
    res = {"sweep": {d: dict(v, iters=1) for d, v in sw.items()}, "controls": ctl,
           "power": [run(k, d, s, 0) for k, d, s, _ in runs]}
    word, _ = tr.verdict(res)
    check(st == {(1, 2): "blind", (2, 2): "inconclusive", (4, 2): "weak"} and word == "weak",
          f"one direction blind, the other inconclusive: weak, never blind ({word}, {st})")


def superseded():
    """(up U12 tidy, U12e fix2 review M2) a control run again (controls_todo) is printed once as the control: the older
    run is marked superseded, never a bare "0 failures in 120 s" beside its rerun"""
    sw = {str(d): {"secs": 120, "failures": 0, "iters": 1} for d in range(1, 9)}
    sw["2"], sw["3"] = {"secs": 120, "failures": 12, "iters": 1}, {"secs": 120, "failures": 1, "iters": 1}
    ctl = [run(5, 3, 120, 12), run(5, 4, 600, 6), run(6, 2, 120, 6), run(6, 3, 120, 0), run(6, 3, 600, 4)]
    todo = tr.controls_todo(sw, ctl)
    check(todo == [], f"the rerun is the control in use: nothing to run ({todo})")
    runs = tr.plan(sw, ctl)[0]
    word, lines = tr.verdict({"sweep": sw, "controls": ctl, "power": [run(k, d, s, 0) for k, d, s, _ in runs]})
    k63 = [ln for ln in lines if ln.startswith("k6 K0A d 3 (control")]
    cur = [ln for ln in k63 if "superseded" not in ln]
    old = [ln for ln in k63 if "superseded" in ln]
    check(len(k63) == 2 and cur == ["k6 K0A d 3 (control): 4 failures in 600 s"] and len(old) == 1
          and "0 failures in 120 s" in old[0],
          f"the older 0-in-120-s control marked superseded, the rerun the one control line: {k63}")
    other = [ln for ln in lines if "(control" in ln and not ln.startswith("k6 K0A d 3")]
    check(len(other) == 3 and not any("superseded" in ln for ln in other),
          f"controls run once are printed as before: {other}")


def found_last():
    """(up U12e fix2, re-review N3) a FOUND is on the verdict's last line"""
    import contextlib
    import io
    import json
    import tempfile
    sw = {str(d): {"secs": 120, "failures": 0, "iters": 1} for d in range(1, 9)}
    sw["2"] = {"secs": 120, "failures": 12, "iters": 1}
    ctl = [run(5, 3, 120, 12), run(6, 2, 120, 12)]
    runs = tr.plan(sw, ctl)[0]

    def last(power):
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "res.json"
            p.write_text(json.dumps({"sweep": sw, "controls": ctl, "power": power}))
            o = io.StringIO()
            with contextlib.redirect_stdout(o):
                tr.main(["verdict", str(p)])
        return o.getvalue().rstrip("\n").splitlines()[-1]
    a = last([run(k, d, s, 2 if k == 1 else 0) for k, d, s, _ in runs])
    b = last([run(k, d, s, 1 if k in (2, 4) else 0) for k, d, s, _ in runs])
    c = last([run(k, d, s, 0) for k, d, s, _ in runs])
    check(a == "verdict: powered; FOUND: k1 XCALL d 2 (2 failures)", f"a k1 failure on the last line: {a!r}")
    check(b == "verdict: powered; FOUND: k2 XRET d 2 (1 failure), k4 NEGATIVE d 2 (1 failure)",
          f"k2 and k4 failures on the last line: {b!r}")
    check(c == "verdict: powered", f"no failure: the last line {c!r}")
    e = last([run(k, d, s, 3 if k == 3 else 0) for k, d, s, _ in runs])
    check(e == "verdict: powered", f"k3 (reported as is) is no FOUND: the last line {e!r}")


def source():
    p = ROOT / "app" / "selftest_mul.c"
    s = p.read_text() if p.exists() else ""
    m = re.search(r"#else\n#define STM_SLICE_TICKS (\d+)u", s)
    check(m is not None and int(m[1]) <= 24000000, f"the device's slice bound: {m[1] if m else '?'} ticks of 24 MHz "
          f"(at most 1 s)")
    m = re.search(r"#else\n#define STM_SLICE_TICKS \d+u[^\n]*\n#define STM_SLICE_BLKS (0x[0-9A-Fa-f]+|\d+)u", s)
    check(m is not None and int(m[1], 0) <= 0x140000, f"the device's backstop: {m[1] if m else '?'} blocks (at ~0.8 us "
          f"a block at most ~1 s, under the ~8 s watchdog; review M1)")
    check(len(re.findall(r"for \(; n && n <= STM_BLK; n--", s)) == 2 and "if (left || stm.ctr_n)" in s,
          "the kernels' loops (the device's and the host's) stop when the counter leaves 1..STM_BLK, and the counter "
          "they return is checked (review M1)")
    m = re.search(r"#define STM_MIN_MS (\d+)u", s)
    check(m is not None and int(m[1]) > 30000, f"TORTURE refused for the boot's first {m[1] if m else '?'} ms "
          f"(main_fm1.c clears a start's pending failure after 30,000)")
    asm = [str(p.relative_to(ROOT)) for p in sorted((ROOT / "app").rglob("*.[ch]"))
           if "build" not in p.parts and re.search(r"__asm__\s*(volatile\s*)?\(\s*\"[^\"]", p.read_text())]
    check(asm == ["app/selftest_mul.c"], f"inline assembly with instructions in the app: {asm}")
    t = (ROOT / "app" / "selftest.c").read_text()
    check('#include "selftest_mul.c"' in t and (ROOT / "app" / "app.c").read_text().count('#include "selftest.c"') == 1,
          "selftest_mul.c is in selftest.c alone (XY_SELFTEST builds only)")


def main(argv):
    source()
    guarded(power_rule)
    guarded(resume)
    guarded(usb_drop)
    guarded(control_rule)
    guarded(found_last)
    guarded(wdt_hang)
    guarded(t_go_pin)
    guarded(superseded)
    w, host = tree()
    scenario_main(w, host)
    scenario_slice(w, host)
    scenario_restart(w, host)
    print(f"torture_test: {FAILS} failures")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
