#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The bank-size edge for tests/scenarios/bank_edge.xy and run_tests.sh's bank-too-big: a bank image of exactly the
bank's size (136 KB: its last sample's data reaching as far as the windows allow, the rest 0xFF) and the same plus one
byte.
  tests/host/bank_edge_img.py OUT_EXACT OUT_PLUS1"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import sampleio as sio  # noqa: E402


def tone(n):
    return [int(20000 * math.sin(2 * math.pi * 300 * i / 22050)) for i in range(n)]


lo, hi = 1000, int(sio.BANK_MAX_DATA / sio.bytes_per_second(22050) * 22050)
while lo < hi:                                   # the longest one sample that the windows take
    mid = (lo + hi + 1) // 2
    try:
        sio.user_bank([("edge", tone(mid), 60, None, 0, 22050, sio.E_FACTORY)])
        lo = mid
    except ValueError:
        hi = mid - 1
img = sio.user_bank([("edge", tone(lo), 60, None, 0, 22050, sio.E_FACTORY)])   # (a factory entry: the FM-1 ignores any other since Fiber Art Task 3b)
exact = bytes(img) + b"\xFF" * (sio.BANK_SIZE - len(img))
assert len(exact) == sio.BANK_SIZE == 136 * 1024
Path(sys.argv[1]).write_bytes(exact)
Path(sys.argv[2]).write_bytes(exact + b"\xFF")
print(f"bank edge: one sample of {lo} at 22050 Hz, {len(img)} B used of {sio.BANK_SIZE}")
