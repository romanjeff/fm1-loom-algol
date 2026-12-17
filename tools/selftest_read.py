#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's device self-test (up U12d; a dev build with XY_SELFTEST=1: app/selftest.c) over USB-MIDI SysEx
(F0 7D 46 4C 1D ...): the host's fingerprint cases run on the FM-1, read back as the host's drivers print them, for
tools/selftest_cmp.py.

  tools/selftest_read.py run OUT          1D 0 (the FM-1 restarts into the self-test boot: its screen says SELF-TEST n / N),
                                          wait for it to finish, then every case into OUT
  tools/selftest_read.py read OUT         the cases of a self-test boot already finished (no restart)
  tools/selftest_read.py status           where the self-test boot is (state, cases done of N, the slowest case)
  tools/selftest_read.py samples K OUT    case K's output (its floats or words as hashed, little-endian) into OUT, raw
                                          (1D 2: the case run again on the FM-1; a warning when that run hashed otherwise)
  tools/selftest_read.py leave            1D 3: a normal boot again (a power cycle does it too)
  tools/selftest_read.py decode LOG OUT   (tests) a host simulator's sysex_log of 1D 1 replies into OUT

OUT, a line per case, tab-separated: "h32", the name, the h32 (8 hex), the energy's and the peak's float bits (8 hex each),
the values hashed (decimal), then the FM-1's ticks for the case (24 MHz) and its flags (bit 0 run, 1 over 2 s, 2 not run,
3 words, 4 a stream's second run hashed otherwise); a case not run: "h32", the name, "not run". The first five columns
are dsp_hash --h32's and seq_cases --h32's (tools/selftest_host.sh).
Needs mido + python-rtmidi (perf_read.py's Port: the FM-1's USB-MIDI ports by name), not for decode."""
import sys
import time

HDR = [0x7D, 0x46, 0x4C]
CMD = 0x1D
TICK_HZ = 24e6


def num(d, i, groups):
    """a number in groups of seven bits, the lowest first"""
    return sum(d[i + j] << (7 * j) for j in range(groups))


def unpack78(d, n):
    """samples.c's packing (SMP_READ, app/selftest.c stx_pack): groups of up to eight, the first the high bits"""
    out = bytearray()
    i = 0
    while len(out) < n and i < len(d):
        m = d[i]
        k = 0
        while k < 7 and len(out) < n and i + 1 + k < len(d):
            out.append(d[i + 1 + k] | ((m >> k) & 1) << 7)
            k += 1
        i += 1 + k
    return bytes(out)


def decode_case(d):
    """a 1D 1 reply's data (after F0 7D 46 4C): {state, k, n, done, flags, h32, eb, pb, count, ticks, slow, name}"""
    if len(d) < 2 or d[0] != CMD or d[1] != 1:
        raise ValueError("not a SELFTEST 1D 1 reply")
    r = {"state": d[2], "k": num(d, 3, 2), "n": num(d, 5, 2), "done": num(d, 7, 2), "flags": d[9]}
    for i, f in enumerate(["h32", "eb", "pb", "count", "ticks", "slow"]):
        r[f] = num(d, 10 + 5 * i, 5) & 0xFFFFFFFF
    z = d.index(0, 40)
    r["name"] = bytes(d[40:z]).decode()
    return r


def line(r):
    if r["flags"] & 4 or not r["flags"] & 1:
        return f"h32\t{r['name']}\tnot run"
    return (f"h32\t{r['name']}\t{r['h32']:08x}\t{r['eb']:08x}\t{r['pb']:08x}\t{r['count']}\t{r['ticks']}"
            f"\t{r['flags']}")


def decode_stream(d):
    """a 1D 2 reply's data: (k, off, rc, bytes, total)"""
    if len(d) < 2 or d[0] != CMD or d[1] != 2:
        raise ValueError("not a SELFTEST 1D 2 reply")
    k, off, rc, n, total = num(d, 2, 2), num(d, 4, 3), d[7], num(d, 8, 2), num(d, 10, 5)
    return k, off, rc, unpack78(d[15:], n), total


class Dev:
    def __init__(self):
        sys.path.insert(0, __file__.rsplit("/", 1)[0] if "/" in __file__ else ".")
        from perf_read import Port
        self.Port = Port
        self.port = Port()

    def reopen(self, timeout=40.0):
        """after a restart: the FM-1 back on USB (its ports again) and answering PING"""
        import mido
        t0 = time.time()
        while time.time() - t0 < timeout:
            try:
                self.port = self.Port()
                self.port.out.send(mido.Message("sysex", data=HDR + [25]))
                t1 = time.time()
                while time.time() - t1 < 1.0:
                    for m in self.port.inp.iter_pending():
                        if m.type == "sysex" and list(m.data[:4]) == HDR + [25]:
                            return
                    time.sleep(0.01)
            except SystemExit:
                pass
            time.sleep(1.0)
        sys.exit("selftest_read: the FM-1 did not come back on USB")

    def ask(self, args, sub, timeout=3.0, tries=3):
        import mido
        for _ in range(tries):
            self.port.out.send(mido.Message("sysex", data=HDR + [CMD] + args))
            t0 = time.time()
            while time.time() - t0 < timeout:
                for m in self.port.inp.iter_pending():
                    d = list(m.data) if m.type == "sysex" else []
                    if d[:4] == HDR + [CMD] and len(d) > 4 and d[4] == sub:
                        return d[3:]
                time.sleep(0.002)
        raise TimeoutError(f"selftest_read: no reply to 1D {sub} (a build with XY_SELFTEST=1?)")

    def case(self, k):
        return decode_case(self.ask([1, k & 127, k >> 7 & 127], 1))


def read_all(dev, out):
    first = dev.case(0)
    if first["state"] != 3:
        sys.exit(f"selftest_read: not a finished self-test boot (state {first['state']}, {first['done']} of {first['n']})")
    with open(out, "w") as f:
        for k in range(first["n"]):
            f.write(line(dev.case(k)) + "\n")
    print(f"selftest_read: {first['n']} cases into {out}; the slowest {first['slow'] / TICK_HZ:.2f} s")


def main(argv):
    if len(argv) >= 3 and argv[0] == "decode":
        rows, raw = {}, open(argv[1], "rb").read()
        for fr in raw.split(b"\xf0")[1:]:
            d = list(fr.split(b"\xf7")[0])
            if d[:4] == HDR + [CMD] and len(d) > 5 and d[4] == 1:
                r = decode_case(d[3:])
                rows[r["k"]] = r
        with open(argv[2], "w") as f:
            for k in sorted(rows):
                f.write(line(rows[k]) + "\n")
        print(f"selftest_read: {len(rows)} cases decoded into {argv[2]}")
        return 0
    if not argv or argv[0] not in ("run", "read", "status", "samples", "leave"):
        print(__doc__)
        return 2
    dev = Dev()
    if argv[0] == "leave":
        dev.ask([3], 3)
        print("selftest_read: the FM-1 restarts into a normal boot")
        return 0
    if argv[0] == "status":
        r = dev.case(0)
        print(f"state {r['state']} (0 a normal boot, 1 starting, 2 running, 3 done): {r['done']} of {r['n']} cases, "
              f"the slowest {r['slow'] / TICK_HZ:.2f} s")
        return 0
    if argv[0] == "samples":
        k, data, off, total = int(argv[1]), bytearray(), 0, None
        while total is None or len(data) < total:
            kk, o, rc, b, total = decode_stream(dev.ask([2, k & 127, k >> 7 & 127, off & 127, off >> 7 & 127,
                                                         off >> 14 & 127], 2, timeout=10.0))
            if rc in (1, 2, 3) or kk != k or o != off:
                sys.exit(f"selftest_read: case {k} frame {off}: rc {rc}")
            if rc == 4 and off == 0:
                print(f"selftest_read: WARNING: case {k} run again hashed otherwise than its first run (state it "
                      f"carries): these bytes are the second run's")
            data += b
            off += 1
        open(argv[2], "wb").write(bytes(data))
        print(f"selftest_read: case {k}: {len(data)} bytes into {argv[2]}")
        return 0
    if argv[0] == "run":
        rc = dev.ask([0], 0)
        if rc[2]:
            sys.exit("selftest_read: refused (a release build has no self-test)")
        print("selftest_read: the FM-1 restarts into the self-test")
        time.sleep(3.0)
        dev.reopen()
        last = -1
        while True:
            r = dev.case(0)
            if r["state"] == 0:
                sys.exit("selftest_read: the FM-1 came back in a normal boot (the self-test boot ended: a crash?)")
            if r["done"] != last:
                print(f"  {r['done']} of {r['n']}", flush=True)
                last = r["done"]
            if r["state"] == 3:
                break
            time.sleep(2.0)
    read_all(dev, argv[1])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
