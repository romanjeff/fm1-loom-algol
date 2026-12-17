#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The PhotoSynthesis reference timings (the ps plan's Task 3b, from the samples doc's section 3), measured again from
the round-1 recordings: they set the recipe constants of Tasks 4-5 (mirror-to-close gap, ratchet rate and count,
crank rate, the flash whine's start and ready pitch and its time constant). The doc's own scripts lived in a session
scratchpad (copied to samples/photo/analysis/, outside the tree); this is the durable one.

  $PYTHON -I tools/photo_timings.py INCOMING       (needs numpy and scipy: the fm1 venv; ffmpeg decodes the MP3s)

INCOMING is read only (untrusted downloads; each file checked against its JSON's sha256 first). Not part of the suite:
it prints the measurements for the samples doc, which records them."""
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.optimize import curve_fit
from scipy.signal import butter, find_peaks, sosfiltfilt, stft


def load(inc, rel):
    f = Path(inc) / rel
    j = json.loads(f.with_suffix(".json").read_text(encoding="utf-8"))
    if hashlib.sha256(f.read_bytes()).hexdigest() != j["downloaded_sha256"]:
        raise SystemExit(f"{rel}: sha256 differs from its JSON")
    with tempfile.TemporaryDirectory() as t:
        out = Path(t) / "x.wav"
        subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", str(f), "-ac", "1", "-c:a", "pcm_s16le", str(out)],
                       check=True)
        sr, x = wavfile.read(out)
    return sr, x.astype(float) / 32768.0


def onsets(sr, x, t0, t1, thr_db=-40.0, hp=200.0):
    """the doc's shutter/pop rule: 0.5 ms RMS after a 200 Hz HP, a 10 dB rise over 2 ms above thr, 4 ms refractory"""
    xh = sosfiltfilt(butter(2, hp, "hp", fs=sr, output="sos"), x)
    s = xh[int(t0 * sr):int(t1 * sr)]
    h = int(sr / 2000)
    n = len(s) // h
    e = 20 * np.log10(np.sqrt((s[:n * h].reshape(n, h) ** 2).mean(1)) + 1e-9)
    out, last = [], -99
    for i in range(4, n):
        if e[i] > thr_db and e[i] - e[i - 4] >= 10 and i - last > 8:
            out.append((t0 + i / 2000.0, e[i:i + 6].max()))
            last = i
    return out


def clicks(sr, x, t0, t1):
    """the doc's ratchet rule: fast-minus-slow envelope of a 2 kHz HP signal, peaks of 8 dB or more, 6 ms apart"""
    y = sosfiltfilt(butter(2, 2000, "hp", fs=sr, output="sos"), x[int(t0 * sr):int(t1 * sr)])
    h = int(sr / 1000)
    n = len(y) // h
    e = 20 * np.log10(np.sqrt((y[:n * h].reshape(n, h) ** 2).mean(1)) + 1e-9)
    slow = np.convolve(e, np.ones(15) / 15, mode="same")
    p, _ = find_peaks(e - slow, height=8, distance=6)
    return [t0 + i / 1000.0 for i in p]


def clack(ons):
    """the clack among the onsets (t, lv) after the last ratchet click: the loudest (the first over a level can be a
    click-level event, a late click or a pre-clack, as on the Spotmatic at 1413.5 ms); the onsets before it returned
    too. (None, []) when there are none"""
    if not ons:
        return None, []
    t, _ = max(ons, key=lambda q: q[1])
    return t, [q for q in ons if q[0] < t]


def whine(sr, x, ts, te, seed, hn):
    """an STFT ridge from seed Hz (harmonic hn), fitted with f(t) = f_inf - (f_inf - f0) e^(-(t - t0) / tau)"""
    f, t, z = stft(x, sr, nperseg=4096, noverlap=4096 - int(sr * 0.02))
    a = np.abs(z) + 1e-9
    df = f[1]
    cur, tt, ff = seed, [], []
    for j in np.where((t >= ts) & (t <= te))[0]:
        lo, hi = int(cur * 0.95 / df), int(cur * 1.07 / df) + 1
        k = lo + a[lo:hi, j].argmax()
        p0, p1, p2 = np.log(a[k - 1:k + 2, j])
        fk = (k + 0.5 * (p0 - p2) / (p0 - 2 * p1 + p2)) * df
        if 20 * np.log10(a[k, j] / np.median(a[max(0, lo - 40):hi + 40, j])) > 12:
            cur = fk
            tt.append(t[j])
            ff.append(fk / hn)
    tt, ff = np.array(tt), np.array(ff)
    g = lambda q, fe, fs, ta: fe - (fe - fs) * np.exp(-(q - tt[0]) / ta)  # noqa: E731
    p, _ = curve_fit(g, tt, ff, p0=[ff.max() * 1.1, ff[0], 2.0], maxfev=20000)
    return tt, ff, p, float(np.sqrt(((ff - g(tt, *p)) ** 2).mean()))


def main():
    if len(sys.argv) != 2:
        raise SystemExit("photo_timings.py INCOMING")
    inc = sys.argv[1]
    sr, x = load(inc, "fp_open/freesound_516489.mp3")
    for t0, t1, what in ((10.60, 10.99, "1/60"), (23.60, 24.80, "1 s, the cores' exposure")):
        o = onsets(sr, x, t0, t1)
        op = next(t for t, lv in o if lv > -20)                       # the open: the first strong onset
        big = max((q for q in o if q[0] > op + 0.010), key=lambda q: q[1])[0]   # the close's loudest transient
        cl = min(t for t, lv in o if big - 0.020 <= t <= big and lv > -25)   # its onset (16-18 ms before, or the same)
        print(f"shutter {what} (khenshom 516489): open {op * 1000:.1f}, close onset {cl * 1000:.1f} ms, its loudest "
              f"{big * 1000:.1f}: open to close {1000 * (cl - op):.1f} ms, to the loudest {1000 * (big - op):.1f}")
    sr, x = load(inc, "ref_lever_wind/freesound_170139.mp3")
    c = []
    for t in clicks(sr, x, 0.95, 1.40):
        if not c or t - c[-1] >= 0.012:                 # (a doubled detection of one click dropped)
            c.append(t)
    d = np.diff(c)
    print(f"ratchet (Spotmatic take 1, 0.95-1.40 s): {len(c)} clicks at {' '.join(f'{t * 1000:.0f}' for t in c)} ms; "
          f"rate {1 / np.median(d):.1f}/s (median gap {1000 * np.median(d):.1f} ms, {1000 * d.min():.0f}.."
          f"{1000 * d.max():.0f}), throw {1000 * (c[-1] - c[0]):.0f} ms")
    o = onsets(sr, x, 1.40, 1.50)
    k, pre = clack(o)
    if k is not None:
        lk = max(lv for _, lv in o)
        print(f"  the clack (the loudest onset in 1.40-1.50 s) {k * 1000:.1f} ms: {1000 * (k - c[-1]):.0f} ms after "
              f"the last click ({c[-1] * 1000:.0f})")
        for t, lv in pre:
            print(f"  before it: an event at {t * 1000:.1f} ms, {lk - lv:.1f} dB under the clack, "
                  f"{1000 * (t - c[-1]):.0f} ms after the last click; if it is a click ({len(c) + 1} clicks), the "
                  f"clack comes {1000 * (k - t):.0f} ms after it")
    sr, x = load(inc, "ps_crank/freesound_588609.mp3")
    y = sosfiltfilt(butter(4, [800, 8000], "bandpass", fs=sr, output="sos"), x[int(127.5 * sr):int(131.5 * sr)])
    h = int(0.005 * sr)
    m = len(y) // h
    lv = 20 * np.log10(np.sqrt((y[:m * h].reshape(m, h) ** 2).mean(1)) + 1e-9)
    d = lv - lv.mean()
    ac = np.correlate(d, d, "full")[len(d) - 1:]
    ac /= ac[0]
    lo, hi = int(0.06 * 200), int(0.6 * 200)
    k = lo + np.argmax(ac[lo:hi])
    print(f"crank (kulmajaba 588609, 127.5-131.5 s): envelope period {k * 5} ms (r {ac[k]:.2f}) -> {200 / k / 2:.2f} "
          f"turns/s if one period is a half-turn, {200 / k:.2f} if a full turn")
    for rel, ts, te, seed, hn, tp in (("ps_pop/freesound_148267.mp3", 6.85, 13.0, 2600.0, 1, 6.251),
                                      ("ps_pop/freesound_125326.mp3", 1.40, 4.50, 3000.0, 1, None)):
        sr, x = load(inc, rel)
        try:
            tt, ff, p, res = whine(sr, x, ts, te, seed, hn)
        except Exception as e:                          # noqa: BLE001 (a failed fit, reported)
            print(f"whine {rel}: no fit ({e})")
            continue
        print(f"whine {rel} ({ts}-{te} s, seed {seed:g} Hz): tracked {tt[0]:.2f}-{tt[-1]:.2f} s, f first {ff[0]:.0f} "
              f"last {ff[-1]:.0f} Hz; fit f_inf {p[0]:.0f}, f0 {p[1]:.0f} ({p[1] / p[0]:.2f}x), tau {p[2]:.2f} s, "
              f"residual {res:.0f} Hz" + (f"; starts {1000 * (tt[0] - tp):.0f} ms after the pop" if tp else ""))


if __name__ == "__main__":
    main()
