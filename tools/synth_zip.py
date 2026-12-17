#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""PhotoSynthesis's `ps zip` core, synthesized offline (the ps plan's Task 3b; the samples doc's section 5.1): the
film leader leaving the cassette's lips at the end of a rewind. No recording convinces (the doc's section 1), so the
core is made here, deterministically (a fixed seed: the same bytes every run), and costs the firmware 0 bytes of code:
tools/photo_cores.py imports its output through tools/prep_pack.py like a recording.

Its timbral target is the 649339 cut (isaacburkevideo, a Canon AE-1's rewind flick; the A/B at checkpoint 3): three
accelerating sub-impacts (0, +12, +22 ms, the last loudest) of band-passed noise (2-8 kHz), a short downward-swept
flap after the last, a faint metal ring (3, 4.5, 6 kHz) falling to about -55 dB by 90 ms.

  python3 -I tools/synth_zip.py OUT.wav        (22,050 Hz 16-bit mono, the core's rate)
Stdlib only."""
import math
import struct
import sys
import wave

SR = 22050                    # (the core's own rate: prep_pack.py then resamples nothing, so the bytes are the same
                              # under any Python, numpy or not; the band ends at 8 kHz)
SEED = 649339                 # (fixed: the A/B recording's id)
MS = 95.0                     # the core's length (the 649339 cut's)
LEAD = 2.0                    # ms of silence before the first sub-impact
HITS = [(0.0, 0.45, 2.5), (12.0, 0.65, 3.0), (22.0, 1.0, 4.5)]    # (ms after the lead, amplitude, decay tau ms)
FLAP = (22.0, 0.30, 6000.0, 1500.0, 25.0, 7.0)   # (start ms after the lead, amplitude, from Hz, to Hz, sweep ms, tau ms)
RING = [(3000.0, 0.060), (4500.0, 0.045), (6000.0, 0.035)]        # (Hz, amplitude at the last hit)
RING_TAU = 16.0               # ms: -35 dB over the 66 ms from the last hit (about -55 dB under the peak by 90 ms)
PEAK = 0.9


class Rng:
    """a small LCG (as tools/gen_samples.py's): the same noise everywhere"""
    def __init__(self, seed):
        self.s = seed & 0xFFFFFFFF

    def __call__(self):
        self.s = (self.s * 1664525 + 1013904223) & 0xFFFFFFFF
        return (self.s / 2147483648.0) - 1.0


def biquad(kind, hz, q=0.7071067811865476):
    """RBJ coefficients (b0, b1, b2, a1, a2) of a low-pass, high-pass or band-pass (constant 0 dB peak)"""
    w = 2.0 * math.pi * hz / SR
    al, cw = math.sin(w) / (2.0 * q), math.cos(w)
    if kind == "lp":
        b = ((1 - cw) / 2, 1 - cw, (1 - cw) / 2)
    elif kind == "hp":
        b = ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2)
    else:
        b = (al, 0.0, -al)
    a0 = 1 + al
    return b[0] / a0, b[1] / a0, b[2] / a0, -2 * cw / a0, (1 - al) / a0


def run(x, c):
    b0, b1, b2, a1, a2 = c
    y, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
    for v in x:
        o = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, v, y1, o
        y.append(o)
    return y


def length():
    return int(round(MS * SR / 1000.0))


def render():
    n, rnd = length(), Rng(SEED)
    noise = [rnd() for _ in range(n)]
    band = noise
    for c in (biquad("hp", 2000.0), biquad("hp", 2000.0), biquad("lp", 8000.0), biquad("lp", 8000.0)):
        band = run(band, c)
    out = [0.0] * n
    for at, amp, tau in HITS:                       # the three sub-impacts: a 0.3 ms attack, an exponential decay
        s0 = int((LEAD + at) * SR / 1000.0)
        for i in range(s0, n):
            t = (i - s0) * 1000.0 / SR
            out[i] += amp * band[i] * min(1.0, t / 0.3) * math.exp(-t / tau)
    at, amp, f0, f1, sweep, tau = FLAP              # the flap: noise through a band-pass swept down
    s0 = int((LEAD + at) * SR / 1000.0)
    x1 = x2 = y1 = y2 = 0.0
    for i in range(s0, n):
        t = (i - s0) * 1000.0 / SR
        hz = f0 * (f1 / f0) ** min(1.0, t / sweep)
        b0, b1, b2, a1, a2 = biquad("bp", hz, 4.0)
        v = noise[i]
        o = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, v, y1, o
        out[i] += amp * 4.0 * o * min(1.0, t / 0.5) * math.exp(-t / tau)
    s0 = int((LEAD + HITS[-1][0]) * SR / 1000.0)    # the ring from the last hit
    for i in range(s0, n):
        t = (i - s0) / SR
        g = math.exp(-t * 1000.0 / RING_TAU)
        out[i] += g * sum(a * math.sin(2.0 * math.pi * hz * t + k) for k, (hz, a) in enumerate(RING))
    pk = max(map(abs, out))
    return [v * PEAK / pk for v in out]


def main():
    if len(sys.argv) != 2:
        raise SystemExit("synth_zip.py OUT.wav")
    s = render()
    with wave.open(sys.argv[1], "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(struct.pack("<%dh" % len(s), *(int(round(v * 32767)) for v in s)))


if __name__ == "__main__":
    main()
