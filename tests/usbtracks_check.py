#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8's USB audio input on ten channels, as tests/scenarios/usbtracks.xy recorded it: the master on 1 and 2, the
tracks on 3..10. With a beat on T1 and a melody on T2: their channels sound and the other six are silent; T2 panned hard
left keeps its level in its own channel (before its pan) while the master's right side loses it; T1's level 100 -> 50
moves its channel by the fader's law (-18.1 dB); T1 muted, its channel is silent and T2's unchanged.
  tests/usbtracks_check.py DIR"""
import struct
import sys
import wave
from math import log10, sqrt


def channels(path):
    w = wave.open(path)
    assert w.getnchannels() == 10 and w.getsampwidth() == 2 and w.getframerate() == 44100, path
    n = w.getnframes()
    s = struct.unpack(f"<{n * 10}h", w.readframes(n))
    return [s[c::10] for c in range(10)]


def rms(x):
    return sqrt(sum(v * v for v in x) / max(1, len(x)))


def db(x):
    return 20 * log10(max(rms(x), 1e-9) / 32768)


def main(d):
    both, panned, level, muted = (channels(f"{d}/usb_{k}.wav") for k in ("both", "panned", "level", "muted"))
    lv = lambda chs: [round(db(c), 1) for c in chs]
    print("usbtracks: dBFS by channel (master L R, T1..T8)")
    for name, chs in (("both", both), ("panned", panned), ("level", level), ("muted", muted)):
        print(f"  {name:7s}", lv(chs))
    fails = []
    if not (db(both[2]) > -50 and db(both[3]) > -50):      # (they read ~-40 dBFS; silence is -270)
        fails.append("T1 and T2 should sound")
    if any(rms(c) for c in both[4:]):
        fails.append("T3..T8 should be silent")
    if abs(db(panned[3]) - db(both[3])) > 0.3:          # (whole-loop takes: an untouched track within ~0.1 dB)
        fails.append("T2's channel should keep its level panned (before its pan)")
    if not db(panned[1]) < db(both[1]) - 1.0:
        fails.append("the master's right side should lose T2 panned left")
    # T1's level 100 -> 50 (usbtracks.xy, CC 7): the fader's cubic law, 60 log10(50 / 100) = -18.1 dB, in its channel
    # (the tap at the track's level, sm B4c fix 1). Normalised within the take (sm B4c fix 2): T1's change less T2's,
    # T2 being left alone, so what the take's window holds cancels; each take is also one whole loop (usbtracks.xy),
    # where an untouched track reads within ~0.1 dB. T1 within 0.5 dB of the law; T2 within 0.3 dB of unchanged. A tap
    # that ignores the level moves T1 by ~0 dB
    want = 60 * log10(50 / 100)
    d2 = db(level[3]) - db(both[3])
    d1 = db(level[2]) - db(both[2]) - d2
    if abs(d1 - want) > 0.5:
        fails.append(f"T1 at level 50: its channel should move {want:.2f} dB (against T2), moved {d1:.2f}")
    if abs(d2) > 0.3:
        fails.append(f"T1 at level 50: T2's channel should stay, moved {d2:.2f} dB")
    if rms(muted[2]):
        fails.append("T1 muted: its channel silent")
    if abs(db(muted[3]) - db(both[3])) > 0.3:
        fails.append("T1 muted: T2's channel unchanged")
    for f in fails:
        print("  FAIL", f)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
