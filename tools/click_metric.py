#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A click's measure (song machine Task 5, tests/host/stage_click_test.sh): the largest sample-to-sample step of a
16-bit WAV (either channel), in full scale (1.0 = 32768), within +-MS ms of frame AT; and, for scale, the signal's peak
over the 80 ms before that window (AT - MS - 80 ms .. AT - MS: what was sounding).
  click_metric.py FILE.wav AT [MS]   prints "step S at F peak P" (S, P to 4 places; F the frame of the largest step)
Stdlib only."""
import struct
import sys
import wave


def step(path, at, ms=20.0):
    """(the largest |x[n] - x[n-1]| / 32768 within +-ms of frame at, its frame, the peak / 32768 in the 80 ms before)"""
    with wave.open(path, "rb") as w:
        if w.getsampwidth() != 2:
            raise SystemExit(f"{path}: 16-bit only")
        ch, rate, n = w.getnchannels(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    x = struct.unpack(f"<{len(raw) // 2}h", raw)
    half, pre = int(rate * ms / 1000.0), int(rate * 0.08)
    lo, hi = max(1, at - half), min(n - 1, at + half)
    if lo > hi:
        raise SystemExit(f"{path}: frame {at} outside its {n} frames")
    best, where = 0, lo
    for f in range(lo, hi + 1):
        for c in range(ch):
            d = abs(x[f * ch + c] - x[(f - 1) * ch + c])
            if d > best:
                best, where = d, f
    seg = x[max(0, lo - pre) * ch:lo * ch]
    peak = max((abs(v) for v in seg), default=0)
    return best / 32768.0, where, peak / 32768.0


if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) not in (2, 3):
        raise SystemExit(__doc__)
    s, f, p = step(a[0], int(a[1]), float(a[2]) if len(a) > 2 else 20.0)
    print(f"step {s:.4f} at {f} peak {p:.4f}")
