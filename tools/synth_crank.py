#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""PhotoSynthesis's `ps crank`, synthesized offline: the A/B against the recorded core (alexdarek 721024, CC BY 4.0, a
1903 knob wind on a contact mic) that the ps ledger sends to checkpoint 3 ("crank and zip each go to checkpoint 3 as
recording vs synthesized A/B"). Not in the bank: tools/render_photo.sh renders the hand crank with it beside the
recording. If the owner picks it, tools/prep_pack.py imports its output as `ps crank` (--licence synth) and the CC BY
credit goes.

The samples doc's section 5.2: one half-turn of friction, a grainy 1-3 kHz rasp swelling over the stroke (stick-slip:
short bursts at a few ms apart, their spacing and level a little random, as the spool drags against the film), and a
detent tick near the stroke's end (a short broadband click with a faint 2.8 kHz ring). 190 ms, the recorded core's
length, so the rewind's timing is the same with either. Deterministic (a fixed seed: the same bytes every run).

  python3 -I tools/synth_crank.py OUT.wav        (22,050 Hz 16-bit mono, the core's rate, the peak at -1 dBFS)
Stdlib only."""
import math
import struct
import sys
import wave

SR = 22050
SEED = 588609                 # (fixed: the faint CC0 Canonet rewind the doc names for the grain)
MS = 190.0                    # the core's length (the recorded crank's cut)
SWELL = (10.0, 120.0, 175.0)  # ms: the rasp rises from the first to the second, falls to nothing at the third
GRAIN = (2.0, 5.5)            # ms: a stick-slip burst every 2 .. 5.5 ms
GRAIN_TAU = 0.9               # ms: each burst's decay
TICK = (150.0, 0.55, 2.0)     # (ms, amplitude against the rasp's top, decay tau ms): the detent
RING = (2800.0, 0.25, 6.0)    # (Hz, amplitude, tau ms): the tick's ring
PEAK = 10 ** (-1.0 / 20.0)


class Rng:
    """a small LCG (as tools/synth_zip.py's): the same noise everywhere"""
    def __init__(self, seed):
        self.s = seed & 0xFFFFFFFF

    def __call__(self):
        self.s = (self.s * 1664525 + 1013904223) & 0xFFFFFFFF
        return (self.s / 2147483648.0) - 1.0


def biquad(kind, hz, q=0.7071067811865476):
    """RBJ coefficients (b0, b1, b2, a1, a2) of a low-pass or high-pass"""
    w = 2.0 * math.pi * hz / SR
    al, cw = math.sin(w) / (2.0 * q), math.cos(w)
    b = ((1 - cw) / 2, 1 - cw, (1 - cw) / 2) if kind == "lp" else ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2)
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


def swell(t):
    a, b, c = SWELL
    if t < a or t >= c:
        return 0.0
    if t < b:
        return math.sin(0.5 * math.pi * (t - a) / (b - a)) ** 2
    return math.cos(0.5 * math.pi * (t - b) / (c - b)) ** 2


def render():
    n, rnd = int(round(MS * SR / 1000.0)), Rng(SEED)
    noise = [rnd() for _ in range(n)]
    band = noise
    for c in (biquad("hp", 1000.0), biquad("hp", 1000.0), biquad("lp", 3000.0), biquad("lp", 3000.0)):
        band = run(band, c)
    env = [0.0] * n                                  # the stick-slip bursts' envelope
    t = SWELL[0]
    while t < SWELL[2]:
        amp = swell(t) * (0.6 + 0.4 * abs(rnd()))
        s0 = int(t * SR / 1000.0)
        for i in range(s0, min(n, s0 + int(6 * GRAIN_TAU * SR / 1000.0))):
            env[i] += amp * math.exp(-((i - s0) * 1000.0 / SR) / GRAIN_TAU)
        t += GRAIN[0] + (GRAIN[1] - GRAIN[0]) * 0.5 * (1.0 + rnd())
    out = [band[i] * env[i] for i in range(n)]
    top = max(map(abs, out))
    hp = run(noise, biquad("hp", 2000.0))            # the detent: a broadband click and its ring
    at, amp, tau = TICK
    s0 = int(at * SR / 1000.0)
    for i in range(s0, n):
        dt = (i - s0) * 1000.0 / SR
        out[i] += top * amp * hp[i] * min(1.0, dt / 0.2) * math.exp(-dt / tau)
        out[i] += top * RING[1] * math.sin(2.0 * math.pi * RING[0] * dt / 1000.0) * math.exp(-dt / RING[2])
    fade = int(0.010 * SR)                           # (a 10 ms fade at the end, as a cut's)
    for i in range(n - fade, n):
        out[i] *= 0.5 * (1.0 + math.cos(math.pi * (i - (n - fade)) / fade))
    pk = max(map(abs, out))
    return [v * PEAK / pk for v in out]


def main():
    if len(sys.argv) != 2:
        raise SystemExit("synth_crank.py OUT.wav")
    s = render()
    with wave.open(sys.argv[1], "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(struct.pack("<%dh" % len(s), *(int(round(v * 32767)) for v in s)))


if __name__ == "__main__":
    main()
