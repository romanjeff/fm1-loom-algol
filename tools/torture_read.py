#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's fault-class torture (up U12e; a dev build with XY_SELFTEST=1: app/selftest_mul.c) over USB-MIDI SysEx
(F0 7D 46 4C 1E ...): felucca-bsp docs/CPU.md's 64-bit multiply fault, measured on the FM-1 by kernels whose
instruction shapes are fixed (inline assembly):
  k0 POSITIVE  a 64-bit multiply with a 16-bit load d instructions before and after it (CPU.md's failing shape)
  k1 XCALL     a 16-bit load d before a call of a helper whose multiply is its first instruction
  k2 XRET      a helper's multiply 1 before its return, a 16-bit load at distance d after the call (d >= 2)
  k3 NEAR32    k0 with 32-bit loads
  k4 NEGATIVE  k0 with a 32-bit multiply (no 64-bit multiply)
  k5 K0B       k0 with the load before only (d 1..9): k1's direction's positive control
  k6 K0A       k0 with the load after only: k2's direction's positive control
Every result is checked on the FM-1 (the product against a 32-bit recomputation, the loaded values, the filler count,
sp and the loop counter against shadows). A crash or restart counts too: this tool reads the boot count and the crash
history before and after each run and counts a restart as one failure of the kernel that was running.

A run that a restart cuts short is resumed (up U12e fix, review I1): the FM-1 goes back into the self-test boot and the
same kernel runs the seconds left, piece by piece, until they are run or MAX_RESTARTS restarts have been counted (the
run then stops early: its rate is already known). The pieces are summed: the mismatches each piece's last status had
before its restart, one failure a restart, and the torture seconds actually run. A cut piece's seconds (up U12e fix2,
re-review N1) are the least of its planned seconds, its last status's elapsed time plus the time to the poll that found
the restart, and the time from its start command to the new boot's start (the clock when the first status of the new
boot came back less that boot's uptime `ms`). The last term leaves out what a real restart adds after the crash: the
status's timeout while the FM-1 is off USB (Dev.ask's 3 x 3 s) and the re-enumeration. A fourth (up U12 tidy, U12e fix2
review M1): when a status timed out, its last status's elapsed time plus the time to the start of that status, plus
SLICE_S (a running torture answers a status between two slices, each at most 1 s); this bounds a hang that ends in a
watchdog reset (the FM-1 answers nothing from the hang on, and its new boot starts ~8 s later). Every term counts from
before the start command (t_go) when no status of the run came back. It is an upper bound that exceeds the torture time
by the reboot's latency before the new boot's clock starts or, after a timed-out status, by at most a poll interval +
SLICE_S, whichever is less (plus a status's USB latency). Every rate is failures / the seconds actually run, never the
planned seconds.

  tools/torture_read.py run K D SECS [OUT.json]   one run (the FM-1 restarted into the self-test boot first when it is
                                                  not in it; TORTURE waits for the boot's first 31 s)
  tools/torture_read.py sweep [SECS] [OUT.json]   k0 at d = 1..8, SECS each (default 120): r0(d), its failure rate
  tools/torture_read.py controls RES.json [OUT]   the direction controls (up U12e fix, review I2) for each d where k0
                                                  failed: k5 (load before) at d + 1 and k6 (load after) at d, each for
                                                  5 / r0(d) s, at least 120 s, capped at 1,800 s (fix2, re-review N2);
                                                  a control that never failed in fewer seconds than that is run again
  tools/torture_read.py plan RES.json             the power rule's runs (no device): the controls still to run, then
                                                  k1 at each d where k0 failed for 30 / rB s, rB = k5's rate at d + 1
                                                  (k1's load is d + 1 from the multiply in time: the call between), k2
                                                  for 30 / rA s, rA = k6's rate at d, each capped at 1,800 s; k4 (and
                                                  k3, reported as is) for the longest, at least 30 / r0
  tools/torture_read.py power RES.json [OUT.json] the controls still missing, then that plan, then the verdict
  tools/torture_read.py verdict RES.json          the verdict of a sweep, its controls and its power runs (no device)
  tools/torture_read.py status                    where the FM-1's torture is
  tools/torture_read.py decode LOG                (tests) a host simulator's sysex_log of 1E replies, as JSON lines

The verdict (the plan's U12e power rule, with the review's direction controls): "blind" when k0 never failed at any d
(the test cannot see the fault: 0 failures elsewhere mean nothing), or when every k1 / k2 is "blind": its direction
control never failed in a time in which k0's rate at that d predicted at least 5 failures (said as seen, "never failed
in N s"; not run: its 0 could not be told from a test that cannot see the fault there). A control that never failed in
a time in which k0's rate predicted fewer than 5 is "inconclusive" (fix2, re-review N2; not run; `controls` runs it
again for its full seconds). "weak" when a k1 / k2 / k4 run's predicted failures are under 30 (the cap, or a run cut
short), a planned run or control is missing, a kernel is inconclusive, or one kernel is blind and another not; else
"powered". With, for each kernel and d, its failures and the failures its control's rate predicted. A failure of k1, k2
or k4 is printed as FOUND, and on the verdict's last line (fix2, re-review N3: "verdict: powered; FOUND: k1 XCALL d 2
(2 failures)"). A k0 failure at d > 4 says U12b's window W must grow. Never "0 errors, PASS" on its own.
Needs mido + python-rtmidi (perf_read.py's Port: the FM-1's USB-MIDI ports by name), not for plan / verdict / decode."""
import json
import math
import sys
import time

HDR = [0x7D, 0x46, 0x4C]
CMD = 0x1E
TICK_HZ = 24e6
CAP_S = 1800                                   # a power run's cap (30 minutes)
WANT = 30                                      # failures the control's rate must predict
CTRL_S = 120                                   # a direction control's shortest run
CTRL_WANT = 5                                  # failures k0's rate must predict in a control's time for its 0 to count
MAX_RESTARTS = 10                              # a run stops early after this many restarts (its rate is known)
SLICE_S = 1.0                                  # a running torture answers a status within one slice (<= 1 s)
W = 4                                          # U12b's window
KNAMES = ["k0 POSITIVE", "k1 XCALL", "k2 XRET", "k3 NEAR32", "k4 NEGATIVE", "k5 K0B", "k6 K0A"]
CTRL = {1: 5, 2: 6}                            # a cross-boundary kernel's direction control
BAD = ["product", "load", "fill", "sp", "counter"]
RC = {0: "started", 1: "not a self-test boot", 2: "the boot's first 31 s", 3: "bad k / d / secs", 4: "a run going on"}
BLIND_K0 = ("blind: k0 never failed at any d: the test cannot see the fault, so 0 failures elsewhere mean nothing")


def num(d, i, groups):
    return sum(d[i + j] << (7 * j) for j in range(groups))


def _results(d, i):
    r = {"iters": num(d, i, 5), "mism": num(d, i + 5, 5), "first": num(d, i + 10, 5)}
    i += 15
    r["bad"] = {b: num(d, i + 5 * n, 5) for n, b in enumerate(BAD)}
    i += 25
    r["slices"], r["slice_max"], r["boots"] = num(d, i, 5), num(d, i + 5, 5), num(d, i + 10, 5)
    return r, i + 15


def decode(d):
    """a 1E reply's data from the command byte on (d[0] == 0x1E) -> a dict with "kind": ack / done / status"""
    if len(d) < 2 or d[0] != CMD:
        raise ValueError("not a TORTURE reply")
    if d[1] == 0:
        return {"kind": "ack", "k": d[2], "d": d[3], "rc": d[4], "why": RC.get(d[4], "?"), "boots": num(d, 5, 5),
                "ms": num(d, 10, 5), "run": num(d, 15, 2)}
    if d[1] == 1:
        r, i = _results(d, 6)
        return {"kind": "done", "k": d[2], "d": d[3], "secs": num(d, 4, 2), **r, "run": num(d, i, 2)}
    if d[1] == 2:
        r, i = _results(d, 12)
        return {"kind": "status", "state": d[2], "k": d[3], "d": d[4], "secs": num(d, 5, 2), "elapsed": num(d, 7, 5),
                **r, "ms": num(d, i, 5), "run": num(d, i + 5, 2), "cases_done": num(d, i + 7, 2),
                "cases": num(d, i + 9, 2)}
    raise ValueError(f"TORTURE reply {d[1]}?")


def frames(raw):
    """a sysex_log's bytes -> the data of each F0 .. F7 frame (without F0 / F7)"""
    return [list(fr.split(b"\xf7")[0]) for fr in raw.split(b"\xf0")[1:]]


def account(k, before, after, done=None, crashes_before=None, crashes_after=None, last=None):
    """one run's (or piece's) failures: the kernel's mismatches (the done reply's, or the last status's of that run)
    plus one for each restart between before and after (the boot count up; a power cycle loses the count: it went
    down, one restart counted, never none). before / after: status dicts. last (up U12e fix, review I1): the last
    status polled while the run was going (same boot, same run): its mismatches count when a restart ended the run
    before its answer. -> dict"""
    restarts = 0
    if after["boots"] > before["boots"]:
        restarts = after["boots"] - before["boots"]
    elif after["boots"] < before["boots"] or after["ms"] < before["ms"]:
        restarts = 1
    res = done if done is not None else (after if after["state"] == 3 and after["run"] == before["run"] + 1 else None)
    partial = False
    if (res is None and last is not None and last.get("run") == before["run"] + 1
            and last.get("boots") == before["boots"]):
        res, partial = last, True
    mism = res["mism"] if res else 0
    out = {"k": k, "restarts": restarts, "mism": mism, "failures": mism + restarts,
           "iters": res["iters"] if res else 0, "first": res["first"] if res and mism else None,
           "bad": res["bad"] if res else {}, "complete": res is not None and restarts == 0 and not partial,
           "slice_max_s": (res["slice_max"] / TICK_HZ) if res else None}
    if crashes_before is not None and crashes_after is not None:
        out["new_crash_records"] = max(0, crashes_after - crashes_before)
    return out


def secs_of(r):
    """the torture seconds a run actually ran (an older result without secs_run: its planned seconds)"""
    return r.get("secs_run", r["secs"])


def rate(r):
    s = secs_of(r)
    return r["failures"] / s if s > 0 else 0.0


def k0_rates(sweep):
    return {int(d): rate(r) for d, r in sweep.items() if r["failures"] > 0 and secs_of(r) > 0}


def ctrl_d(k, d):
    """the control's d for kernel k at d: k1's load is d + 1 from the multiply in time (the call runs between: D4)"""
    return d + 1 if k == 1 else d


def _secs(want):
    return int(min(CAP_S, max(1, math.ceil(want - 1e-9))))


def ctrl_secs(r0):
    """a direction control's seconds (up U12e fix2, re-review N2): until k0's rate at its d predicts CTRL_WANT failures,
    at least CTRL_S, capped at CAP_S"""
    return min(CAP_S, max(CTRL_S, _secs(CTRL_WANT / r0)))


def control_runs(sweep):
    """the direction controls the sweep calls for: [(k, d, secs)]: k5 at d + 1 and k6 at d (d >= 2: k2's range) for each
    d where k0 failed, each for ctrl_secs(r0(d))"""
    out = set()
    for d, r0 in k0_rates(sweep).items():
        out.add((5, d + 1, ctrl_secs(r0)))
        if d >= 2:
            out.add((6, d, ctrl_secs(r0)))
    return sorted(out)


def find(runs, k, d):
    m = [r for r in runs if r["k"] == k and int(r["d"]) == d]
    return m[-1] if m else None


def controls_todo(sweep, controls):
    """the controls still to run: those not run, and (fix2) those that never failed in fewer seconds than they call for
    (an older, shorter control: run again for the full seconds)"""
    out = []
    for k, d, s in control_runs(sweep):
        c = find(controls, k, d)
        if c is None or (c["failures"] == 0 and secs_of(c) < s - 1e-6):
            out.append((k, d, s))
    return out


def plan(sweep, controls=()):
    """the power rule: sweep {d: run} (d an int or its string; a run's failures and seconds), controls the direction
    controls' runs -> (runs, notes, status): runs a list of (k, d, secs, predicted) for k1 at each d where k0 failed
    (from its control k5 at d + 1), k2 (from k6 at d), each for 30 / that rate s capped at CAP_S; then k4 at the d of
    k0's highest rate for the longest of those, at least 30 / r0 (capped), and k3 beside it (predicted None: reported
    as is). A kernel whose control never failed is not run: "blind" when k0's rate at d predicted >= CTRL_WANT failures
    in the control's seconds, else "inconclusive" (fix2); one whose control is missing is "missing".
    status {(k, d): "planned" | "weak" | "blind" | "inconclusive" | "missing"}"""
    rates = k0_rates(sweep)
    if not rates:
        return [], [BLIND_K0], {}
    runs, notes, status, longest = [], [], {}, 0
    for d in sorted(rates):
        for k in (1, 2):
            if k == 2 and d < 2:
                notes.append("k2 at d 1: no such shape (a return lies between the helper's multiply and the load)")
                continue
            ck, cd = CTRL[k], ctrl_d(k, d)
            c = find(controls, ck, cd)
            if c is None:
                status[(k, d)] = "missing"
                notes.append(f"missing: {KNAMES[ck]} d {cd} (the control of {KNAMES[k]} d {d}) not run")
                continue
            rc = rate(c)
            if rc <= 0:
                pc = rates[d] * secs_of(c)
                if pc >= CTRL_WANT - 1e-6:
                    status[(k, d)] = "blind"
                    notes.append(f"blind: {KNAMES[k]} d {d}: its direction's control {KNAMES[ck]} d {cd} never failed "
                                 f"in {secs_of(c):.0f} s, where k0's rate at d {d} predicted {pc:.1f} failures (>= "
                                 f"{CTRL_WANT}): a 0 of {KNAMES[k]} could not be told from a test that cannot see the "
                                 f"fault there (not run)")
                else:
                    status[(k, d)] = "inconclusive"
                    cs = ctrl_secs(rates[d])
                    more = (f"`controls` runs it again for {cs} s" if secs_of(c) < cs - 1e-6 else
                            f"it ran its cap of {CAP_S} s: k0's rate at d {d} is too low for a control to say")
                    notes.append(f"inconclusive: {KNAMES[k]} d {d}: its direction's control {KNAMES[ck]} d {cd} never "
                                 f"failed in {secs_of(c):.0f} s, where k0's rate at d {d} predicted {pc:.1f} failures "
                                 f"(< {CTRL_WANT}): too short to say ({more}) (not run)")
                continue
            want = WANT / rc
            secs = _secs(want)
            longest = max(longest, secs)
            runs.append((k, d, secs, rc * secs))
            status[(k, d)] = "planned"
            if rc * secs < WANT - 1e-6:
                status[(k, d)] = "weak"
                notes.append(f"weak: {KNAMES[k]} d {d}: capped at {secs} s, {KNAMES[ck]} d {cd}'s rate predicts "
                             f"{rc * secs:.1f} failures (< {WANT})")
    dk4 = max(rates, key=lambda x: rates[x])
    secs4 = max(longest, _secs(WANT / rates[dk4]))
    runs.append((4, dk4, secs4, rates[dk4] * secs4))
    status[(4, dk4)] = "planned"
    if rates[dk4] * secs4 < WANT - 1e-6:
        status[(4, dk4)] = "weak"
        notes.append(f"weak: {KNAMES[4]} d {dk4}: capped at {secs4} s, k0's rate predicts {rates[dk4] * secs4:.1f} "
                     f"failures (< {WANT})")
    runs.append((3, dk4, secs4, None))
    return runs, notes, status


def w_notes(sweep):
    """(review M3) a k0 failure beyond U12b's window"""
    return [f"W: k0 failed at d {d} > {W} (U12b's window): raise W in a follow-up and rerun every scan (the plan's "
            f"U12h; disposition M I4)" for d in sorted(k0_rates(sweep)) if d > W]


def verdict(results):
    """results: {"sweep": {d: run}, "controls": [run], "power": [run]} -> (word, lines)"""
    sweep = results.get("sweep", {})
    controls = results.get("controls", [])
    power = results.get("power", [])
    runs, pnotes, status = plan(sweep, controls)
    lines = [f"k0 d {d}: {r['failures']} failures in {secs_of(r):.0f} s"
             + (f" (planned {r['secs']} s)" if secs_of(r) != r["secs"] else "") + f" ({r['iters']} iterations)"
             for d, r in sorted(sweep.items(), key=lambda x: int(x[0]))]
    notes = w_notes(sweep)
    if not runs:
        return "blind", lines + pnotes + notes
    for c in controls:
        old = find(controls, c["k"], int(c["d"])) is not c     # (U12 tidy, fix2 review M2: run again since)
        lines.append(f"{KNAMES[c['k']]} d {c['d']} (control" + (", superseded by its rerun below" if old else "")
                     + f"): {c['failures']} failures in {secs_of(c):.0f} s")
    rates = k0_rates(sweep)
    notes += [n for n in pnotes if not n.startswith("weak")]
    for r in power:
        k, d = r["k"], int(r["d"])
        if k == 3:
            lines.append(f"{KNAMES[3]} d {d}: {r['failures']} failures in {secs_of(r):.0f} s (reported as is)")
            continue
        if k == 4:
            pred = max(rates.values()) * secs_of(r)
            src = "k0's rate"
        else:
            c = find(controls, CTRL[k], ctrl_d(k, d))
            pred = (rate(c) if c else 0.0) * secs_of(r)
            src = f"{KNAMES[CTRL[k]]} d {ctrl_d(k, d)}'s rate"
        lines.append(f"{KNAMES[k]} d {d}: {r['failures']} failures in {secs_of(r):.0f} s; {src} predicts {pred:.1f}")
        if r["failures"] > 0:
            notes.append(f"FOUND: {KNAMES[k]} d {d} failed {r['failures']} times ({r.get('mism', 0)} mismatches, "
                         f"{r.get('restarts', 0)} restarts)")
        if pred < WANT - 1e-6:
            if (k, d) in status:
                status[(k, d)] = "weak"
            notes.append(f"weak: {KNAMES[k]} d {d}: {secs_of(r):.0f} s run, {src} predicts {pred:.1f} failures "
                         f"(< {WANT})")
    done = {(r["k"], int(r["d"])) for r in power}
    missing = [(k, d) for k, d, _, _ in runs if (k, d) not in done]
    for k, d in missing:
        if (k, d) in status:
            status[(k, d)] = "missing"
    if missing:
        notes.append(f"incomplete: not run {missing}")
    for (k, d), s in sorted(status.items()):
        if s == "planned":
            status[(k, d)] = "powered"
    cross = [s for (k, _), s in status.items() if k in (1, 2)]
    lines += [f"{KNAMES[k]} d {d}: {s}" for (k, d), s in sorted(status.items())]
    if cross and all(s == "blind" for s in cross):
        word = "blind"
    elif all(s == "powered" for s in status.values()):
        word = "powered"
    else:
        word = "weak"
    return word, lines + notes


def found(results):
    """the power runs of k1, k2 and k4 that failed: [(k, d, failures)]"""
    return [(r["k"], int(r["d"]), r["failures"]) for r in results.get("power", [])
            if r["k"] in (1, 2, 4) and r["failures"] > 0]


def verdict_line(word, results):
    """the verdict's last line (fix2, re-review N3): the word, and every FOUND on it ("verdict: powered" alone says the
    test's power, not a pass)"""
    f = found(results)
    return f"verdict: {word}" + ("; FOUND: " + ", ".join(f"{KNAMES[k]} d {d} ({n} failure{'' if n == 1 else 's'})"
                                                        for k, d, n in f) if f else "")


class Dev:
    def __init__(self):
        sys.path.insert(0, __file__.rsplit("/", 1)[0] if "/" in __file__ else ".")
        import selftest_read
        self.st = selftest_read
        self.dev = selftest_read.Dev()

    def ask(self, args, sub, timeout=3.0, tries=3):
        import mido
        for _ in range(tries):
            self.dev.port.out.send(mido.Message("sysex", data=HDR + [CMD] + args))
            t0 = time.time()
            while time.time() - t0 < timeout:
                for m in self.dev.port.inp.iter_pending():
                    d = list(m.data) if m.type == "sysex" else []
                    if d[:4] == HDR + [CMD] and len(d) > 4 and d[4] == sub:
                        return decode(d[3:])
                time.sleep(0.002)
        raise TimeoutError(f"torture_read: no reply to 1E (sub {sub}) (a build with XY_SELFTEST=1?)")

    def status(self):
        return self.ask([127], 2)

    def start(self, k, d, secs):
        return self.ask([k, d, secs & 127, secs >> 7 & 127], 0)

    def reopen(self, timeout=60.0):
        self.dev.reopen(timeout=timeout)

    def crashes(self, timeout=4.0):
        """the crash history's records (F0 7D 4C 48 F7, device/crashlog.c): their number, None when no answer"""
        import mido
        sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parents[1] / "base" / "tools"))
        import fm1_remote
        self.dev.port.out.send(mido.Message("sysex", data=[0x7D, 0x4C, 0x48]))
        texts, t0 = [], time.time()
        while time.time() - t0 < timeout:
            for m in self.dev.port.inp.iter_pending():
                d = list(m.data) if m.type == "sysex" else []
                if d[:3] == [0x7D, 0x4C, 0x48]:
                    texts.append(bytes(d[3:]))
                    recs, end = fm1_remote.parse_crash_frames(texts)
                    if end is not None:
                        return len(recs)
            time.sleep(0.01)
        return None

    def selftest_boot(self):
        """into the self-test boot (1D 0, the restart), then wait out its first 31 s"""
        s = self.status()
        if s["state"] == 0:
            self.dev.ask([0], 0)
            print("torture_read: restarting into the self-test boot", flush=True)
            time.sleep(3.0)
            self.dev.reopen()
            s = self.status()
            if s["state"] == 0:
                sys.exit("torture_read: still a normal boot after 1D 0")
        while s["ms"] < 31500:
            time.sleep((31500 - s["ms"]) / 1000.0 + 0.2)
            s = self.status()
        return s


def run_piece(dev, k, d, secs, clock=time.time, sleep=time.sleep):
    """one TORTURE start, followed to its end or to a restart -> account()'s dict plus secs_run (the torture seconds
    run: secs when it ended on time; a cut piece (fix2, re-review N1): the least of secs, its last status's elapsed +
    the time to the poll that found the restart, and the time from the start command to the new boot's start (that
    poll's clock less the new boot's uptime ms): the status timeout and the re-enumeration of a restart are not counted;
    (U12 tidy, fix2 review M1) when that poll's status timed out, also its last status's elapsed + the time to that
    status's start + SLICE_S (a hang ending in a watchdog reset is not counted either); with no status of the run, the
    elapsed is 0 from t_go (fix2 review M3: before the start command, never t_ack); an upper bound by the reboot's
    latency before the new boot's clock starts, or by a poll interval + SLICE_S after a timed-out status)"""
    before = dev.selftest_boot()
    cb = dev.crashes()
    t_go = clock()                             # (before the start command: the run starts after it)
    ack = dev.start(k, d, secs)
    if ack["rc"]:
        sys.exit(f"torture_read: k{k} d {d} {secs} s refused: rc {ack['rc']} ({ack['why']})")
    t_ack = clock()
    iv = min(5.0, max(0.5, secs / 20.0))
    t_end, done, after, last, t_last = t_ack + secs + 20.0, None, None, None, t_go
    t_try = None
    while clock() < t_end:
        sleep(iv)
        t_q, t_try = clock(), None
        try:
            after = dev.status()
        except TimeoutError:
            t_try = t_q                        # (no answer: torture had stopped by t_q + SLICE_S)
            dev.reopen(timeout=60.0)           # (a restart: the FM-1 off the bus for a moment)
            after = dev.status()
        if after["boots"] != before["boots"] or after["state"] in (0, 3):
            break
        if after["state"] == 2 and after["run"] == ack["run"]:
            last, t_last = after, clock()
    t_found = clock()                          # (after the status `after` came back: its ms was read before it)
    if after is None or (after["state"] == 2 and after["boots"] == before["boots"]):
        sys.exit("torture_read: the run did not end in its time (secs + 20 s)")
    if after["state"] == 3 and after["boots"] == before["boots"]:
        done = after
    ca = dev.crashes()
    r = account(k, {**before, "run": ack["run"] - 1}, after, done, cb, ca, last)
    if r["restarts"]:
        boot = t_found - after["ms"] / 1000.0  # (the new boot started at or before this: a crash came before it)
        e0 = last["elapsed"] / 1000.0 if last else 0.0
        hang = e0 + (t_try - t_last) + SLICE_S if t_try is not None else float(secs)
        r["secs_run"] = max(0.0, min(float(secs), e0 + (t_found - t_last), boot - t_go, hang))
    else:
        r["secs_run"] = float(secs)
    r.update({"d": d, "secs": secs})
    return r


def combine(k, d, secs, pieces, stopped):
    """a run's pieces summed"""
    it, first, bad = 0, None, {}
    for p in pieces:
        if first is None and p["first"] is not None:
            first = it + p["first"]
        it += p["iters"]
        for b, v in p["bad"].items():
            bad[b] = bad.get(b, 0) + v
    sm = [p["slice_max_s"] for p in pieces if p["slice_max_s"] is not None]
    r = {"k": k, "d": d, "secs": secs, "secs_run": round(sum(p["secs_run"] for p in pieces), 3),
         "failures": sum(p["failures"] for p in pieces), "mism": sum(p["mism"] for p in pieces),
         "restarts": sum(p["restarts"] for p in pieces), "iters": it, "first": first, "bad": bad,
         "complete": all(p["complete"] for p in pieces), "stopped_early": stopped,
         "slice_max_s": max(sm) if sm else None,
         "pieces": [{x: p[x] for x in ("secs", "secs_run", "failures", "mism", "restarts")} for p in pieces]}
    nc = [p["new_crash_records"] for p in pieces if p.get("new_crash_records") is not None]
    if nc:
        r["new_crash_records"] = sum(nc)
    return r


def run_one(dev, k, d, secs, max_restarts=MAX_RESTARTS, clock=time.time, sleep=time.sleep, quiet=False):
    """one run of kernel k at d for secs torture seconds, resumed after each restart (review I1) until the seconds are
    run or max_restarts restarts are counted -> combine()'s dict"""
    pieces, left, stopped = [], float(secs), False
    while True:
        n = max(1, int(math.ceil(left - 1e-9)))
        if not quiet:
            print(f"torture_read: {KNAMES[k]} d {d} for {n} s" + (f" (piece {len(pieces) + 1})" if pieces else ""),
                  flush=True)
        p = run_piece(dev, k, d, n, clock, sleep)
        pieces.append(p)
        left -= p["secs_run"]
        if not p["restarts"] or left < 1.0:
            break
        if sum(x["restarts"] for x in pieces) >= max_restarts:
            stopped = True
            break
    r = combine(k, d, secs, pieces, stopped)
    if not quiet:
        print(f"  {r['failures']} failures ({r['mism']} mismatches {r['bad']}, {r['restarts']} restarts, "
              f"{r.get('new_crash_records')} new crash records) in {r['secs_run']:.1f} s, {r['iters']} iterations"
              + (f", the first failing {r['first']}" if r["first"] is not None else "")
              + (f", the longest slice {r['slice_max_s']:.2f} s" if r["slice_max_s"] is not None else "")
              + (f"; stopped early after {r['restarts']} restarts" if stopped else ""), flush=True)
        if r["slice_max_s"] is not None and r["slice_max_s"] > 1.0:
            print("  WARNING: a slice over 1 s (the watchdog's margin)")
    return r


def run_controls(dev, res, out):
    res.setdefault("controls", [])
    for k, d, secs in controls_todo(res["sweep"], res["controls"]):
        res["controls"].append(run_one(dev, k, d, secs))
        json.dump(res, open(out, "w"), indent=1)


def main(argv):
    if len(argv) >= 2 and argv[0] == "decode":
        for d in frames(open(argv[1], "rb").read()):
            if d[:4] == HDR + [CMD]:
                print(json.dumps(decode(d[3:])))
        return 0
    if len(argv) >= 2 and argv[0] in ("plan", "verdict"):
        res = json.load(open(argv[1]))
        if argv[0] == "plan":
            sweep, controls = res.get("sweep", res), res.get("controls", [])
            todo = controls_todo(sweep, controls)
            for k, d, s in todo:
                print(f"control {KNAMES[k]} d {d}: {s} s (to run first)")
            runs, notes, _ = plan(sweep, controls)
            for k, d, secs, pred in runs:
                print(f"{KNAMES[k]} d {d}: {secs} s"
                      + (f" (its control's rate predicts {pred:.1f} failures)" if pred is not None else " (as is)"))
            tot = sum(s for _, _, s in todo) + sum(s for _, _, s, _ in runs)
            print(f"torture time {tot / 3600:.2f} h (+ about 40 s a run to restart into the self-test boot)")
            for n in notes + w_notes(sweep):
                print(n)
            return 0
        word, lines = verdict(res)
        print("\n".join(lines))
        print(verdict_line(word, res))
        return 0
    if not argv or argv[0] not in ("run", "sweep", "controls", "power", "status"):
        print(__doc__)
        return 2
    dev = Dev()
    if argv[0] == "status":
        print(json.dumps(dev.status()))
        return 0
    if argv[0] == "run":
        r = run_one(dev, int(argv[1]), int(argv[2]), int(argv[3]))
        if len(argv) > 4:
            json.dump(r, open(argv[4], "w"), indent=1)
        return 0
    if argv[0] == "sweep":
        secs = int(argv[1]) if len(argv) > 1 else 120
        out = argv[2] if len(argv) > 2 else "torture_sweep.json"
        res = {"sweep": {}}
        for d in range(1, 9):
            res["sweep"][str(d)] = run_one(dev, 0, d, secs)
            json.dump(res, open(out, "w"), indent=1)
        word, lines = verdict(res)
        print("\n".join(lines))
        return 0
    res = json.load(open(argv[1]))
    out = argv[2] if len(argv) > 2 else argv[1]
    run_controls(dev, res, out)
    if argv[0] == "controls":
        return 0
    runs, notes, _ = plan(res["sweep"], res["controls"])
    res.setdefault("power", [])
    for k, d, secs, _ in runs:
        if find(res["power"], k, d) is None:
            res["power"].append(run_one(dev, k, d, secs))
            json.dump(res, open(out, "w"), indent=1)
    word, lines = verdict(res)
    print("\n".join(lines))
    print(verdict_line(word, res))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
