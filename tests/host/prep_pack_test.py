#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tools/prep_pack.py (Fiber Art Task 4: a sound pack's recorded cores from downloads) on synthetic WAVs in a temp dir:
the cut (mono, trimmed, faded, -1 dBFS, at the core's rate), the licences it takes (CC0, pixabay, own) and refuses,
the provenance rows (SOURCES.md), and its check's 60 KB budget.
    python3 -I tests/host/prep_pack_test.py"""
import math
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "tools" / "prep_pack.py"
sys.path.insert(0, str(ROOT / "tools"))
import packs  # noqa: E402
import sampleio as sio  # noqa: E402


def wav(path, rate, frames):
    """a 16-bit WAV of frames (each a tuple of a float a channel, full scale 1.0)"""
    ch = len(frames[0])
    with wave.open(str(path), "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<%dh" % ch, *(int(v * 32767) for v in f)) for f in frames))


def tone(rate, secs, hz=440.0, amp=0.5, ch=2):
    return [tuple(amp * math.sin(2 * math.pi * hz * i / rate) * (1 if c == 0 else 0.5) for c in range(ch))
            for i in range(int(rate * secs))]


def run(d, *args):
    return subprocess.run([sys.executable, "-I", str(TOOL), *args, "--dir", str(d)], capture_output=True, text=True)


def imp(d, src, core="fa snip a", start="0.1", end="0.3", lic="CC0", extra=()):
    return run(d, "import", "--pack", "fiber", "--core", core, "--src", str(src), "--start", start, "--end", end,
               "--licence", lic, "--source", "https://freesound.org/s/1/", "--author", "someone",
               "--checked", "2026-11-05", "--id", "1", "--title", "a test", *extra)


def t_trim_mono_norm():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 44100, tone(44100, 0.5))
        r = imp(t, t / "src.wav")
        assert r.returncode == 0, r.stderr
        sr, x, _ = sio.read_any_wav(t / "fa_snip_a.wav")
        with wave.open(str(t / "fa_snip_a.wav")) as w:
            assert w.getnchannels() == 1 and w.getsampwidth() == 2, "mono, 16 bit"
        assert sr == 22050, sr
        assert abs(len(x) - 0.2 * 22050) <= 2, len(x)                  # 0.1 .. 0.3 s
        pk = max(map(abs, x))
        assert abs(20 * math.log10(pk) + 1.0) < 0.1, pk                 # -1 dBFS
        assert abs(x[0]) < 0.01 and abs(x[-1]) < 0.01, (x[0], x[-1])   # the fades
        mid = x[len(x) // 4:3 * len(x) // 4]
        assert max(map(abs, mid)) > 0.8, "the body kept"
        cuts = (t / "cuts.toml").read_text()
        assert '["fa snip a"]' in cuts and "start = 0.1" in cuts and "end = 0.3" in cuts, cuts
        # the gain: -6 dB under the peak
        r = imp(t, t / "src.wav", extra=("--gain-db", "-6"))
        assert r.returncode == 0, r.stderr
        _, x, _ = sio.read_any_wav(t / "fa_snip_a.wav")
        assert abs(20 * math.log10(max(map(abs, x))) + 7.0) < 0.1
        assert "gain_db = -6" in (t / "cuts.toml").read_text()


def t_gate_floor():
    """--gate-db G: the noise floor after the hit trimmed out (Task 10, the owner: punch b and click b): from the first
    moment after the peak that the 5 ms level falls under G dB below the peak, a --gate-ms fade (10 ms) to silence
    and the rest dropped; the gate kept in cuts.toml and the provenance's trim. Without it the cut is as before."""
    import random
    rnd = random.Random(7)
    rate = 44100
    hit = [(0.8 * math.exp(-i / (0.008 * rate)) * math.sin(2 * math.pi * 300 * i / rate),) for i in range(int(0.05 * rate))]
    floor = [(0.01 * (rnd.random() * 2 - 1),) for _ in range(int(0.25 * rate))]
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", rate, floor[:int(0.05 * rate)] + hit + floor)
        r = imp(t, t / "src.wav", start="0.05", end="0.3")
        assert r.returncode == 0, r.stderr
        _, x0, _ = sio.read_any_wav(t / "fa_snip_a.wav")
        assert abs(len(x0) - 0.25 * 22050) <= 2 and max(map(abs, x0[-2000:-200])) > 0.005, "no gate: the floor kept"
        r = imp(t, t / "src.wav", start="0.05", end="0.3", extra=("--gate-db", "-30"))
        assert r.returncode == 0, r.stderr
        _, x, _ = sio.read_any_wav(t / "fa_snip_a.wav")
        assert 0.03 * 22050 < len(x) < 0.07 * 22050, len(x) / 22050          # the hit (to ~-30 dB) and the 10 ms fade
        assert abs(20 * math.log10(max(map(abs, x))) + 1.0) < 0.1           # still -1 dBFS
        assert abs(x[-1]) < 1e-4, x[-1]
        assert max(map(abs, x[:200])) > 0.5, "the hit kept"
        cuts = (t / "cuts.toml").read_text()
        assert "gate_db = -30.0" in cuts and "gate_ms = 10.0" in cuts, cuts
        assert "gate -30 dB" in (t / "SOURCES.md").read_text()
        assert imp(t, t / "src.wav", extra=("--gate-db", "3")).returncode != 0      # (a gate under the peak only)


def t_refuse_licence():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 44100, tone(44100, 0.5))
        for lic in ("CC-BY-NC", "CC-BY-ND", "CC-BY-SA", "sampling+", "unknown"):
            r = imp(t, t / "src.wav", lic=lic)
            assert r.returncode != 0, lic
        assert imp(t, t / "src.wav", lic="CC-BY").returncode != 0, "CC-BY with no --attribution"
        assert imp(t, t / "src.wav", extra=("--attribution", "x")).returncode != 0, "an attribution on a CC0 core"
        assert sorted(p.name for p in t.iterdir()) == ["src.wav"], "nothing written"
        r = imp(t, t / "src.wav", end="0.9")                           # past the source's end: refused too
        assert r.returncode != 0 and sorted(p.name for p in t.iterdir()) == ["src.wav"]


def rows(t):
    return [ln for ln in (t / "SOURCES.md").read_text().splitlines() if ln.startswith("| `fa ")]


def t_sources_row():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 48000, tone(48000, 0.5, ch=1))
        assert imp(t, t / "src.wav").returncode == 0
        assert imp(t, t / "src.wav", core="fa snip b", start="0.2", end="0.35").returncode == 0
        assert imp(t, t / "src.wav", core="fa snip a", start="0.05", end="0.25").returncode == 0   # again: replaced
        rs = rows(t)
        assert len(rs) == 2, rs
        a = next(r for r in rs if r.startswith("| `fa snip a`"))
        for want in ("1", "a test", "someone", "https://freesound.org/s/1/", "CC0", "2026-11-05", "0.05", "0.25"):
            assert want in a, (want, a)


def t_pixabay_row():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 44100, tone(44100, 0.5))
        assert imp(t, t / "src.wav", lic="pixabay").returncode == 0
        a = rows(t)[0]
        assert "Pixabay Content License" in a and "embedded trimmed only, never the raw file" in a, a
        assert imp(t, t / "src.wav", core="fa snip b", lic="own").returncode == 0
        assert "never the raw file" not in next(r for r in rows(t) if "fa snip b" in r)


def t_check_budget():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        cores = [c.name for c in packs.PACKS["fiber"]]
        wav(t / "src.wav", 22050, tone(22050, 1.0, ch=1))
        each = 61 * 1024 / len(cores) / sio.bytes_per_second(22050) + 0.002   # 8 cores of 61 KB in all
        for c in cores[:-1]:
            assert imp(t, t / "src.wav", core=c, start="0", end=f"{each:.4f}").returncode == 0
        r = run(t, "check", "--pack", "fiber")
        assert r.returncode != 0 and "fa click b" in (r.stdout + r.stderr), "a core missing"
        assert imp(t, t / "src.wav", core=cores[-1], start="0", end=f"{each:.4f}").returncode == 0
        r = run(t, "check", "--pack", "fiber")
        assert r.returncode != 0 and "60" in (r.stdout + r.stderr), (r.stdout, r.stderr)   # over 60 KB
        small = each * 0.9
        for c in cores:
            assert imp(t, t / "src.wav", core=c, start="0", end=f"{small:.4f}").returncode == 0
        r = run(t, "check", "--pack", "fiber")
        assert r.returncode == 0, r.stdout + r.stderr
        assert "B" in r.stdout


def pimp(d, src, core="ps pop", start="0.1", end="0.3", lic="CC0", extra=()):
    """an import into the photo pack (ps P3b)"""
    return run(d, "import", "--pack", "photo", "--core", core, "--src", str(src), "--start", start, "--end", end,
               "--licence", lic, "--source", "https://freesound.org/s/2/", "--author", "someone",
               "--checked", "2026-11-17", "--id", "2", "--title", "a photo test", *extra)


def t_cc_by_row():
    """(ps P3b, the ledger's licensing ruling) CC BY 4.0 taken with its credit: the row says CC BY 4.0, the credit is
    listed under the table and kept in cuts.toml"""
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 44100, tone(44100, 0.5))
        credit = '"A crank" by someone (https://freesound.org/s/2/), CC BY 4.0; cut for LOOM-8'
        assert pimp(t, t / "src.wav", core="ps crank", lic="CC-BY", extra=("--attribution", credit)).returncode == 0
        assert pimp(t, t / "src.wav", core="ps pop").returncode == 0
        src = (t / "SOURCES.md").read_text()
        row = next(ln for ln in src.splitlines() if ln.startswith("| `ps crank`"))
        assert "CC BY 4.0" in row, row
        assert "## Credits (CC BY 4.0)" in src and f"- `ps crank`: {credit}" in src, src
        assert "ps pop`: " not in src.split("## Credits")[1], "a CC0 core in the credits"
        assert f"attribution = {json_str(credit)}" in (t / "cuts.toml").read_text()
        r = run(t, "check", "--pack", "photo")
        assert "ps crank" in r.stdout and "CC-BY" in r.stdout, r.stdout


def json_str(s):
    import json
    return json.dumps(s)


def t_fade_in():
    """(ps P3b) --fade-in-ms: a cut that starts on its onset keeps it (0.3 ms in), the fade-out its own length"""
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 22050, tone(22050, 1.0, hz=2000.0, amp=0.8, ch=1))   # (a steady tone: the fades alone shape it)
        assert pimp(t, t / "src.wav", start="0.1", end="0.2", extra=("--fade-in-ms", "1", "--fade-ms", "10")) \
            .returncode == 0
        _, x, _ = sio.read_any_wav(t / "ps_pop.wav")
        pk = max(map(abs, x))
        env = lambda a, b: max(abs(v) for v in x[a:b])                   # noqa: E731
        assert env(0, 5) < 0.35 * pk and env(30, 60) > 0.95 * pk, (env(0, 5), env(30, 60))   # in by 1 ms (3 ms: not)
        assert env(len(x) - 11, len(x)) < 0.05 * pk and env(len(x) - 115, len(x) - 105) < 0.65 * pk and \
            env(len(x) - 260, len(x) - 230) > 0.95 * pk                                       # out over the last 10 ms
        cuts = (t / "cuts.toml").read_text()
        assert "fade_in_ms = 1.0" in cuts and "fade_ms = 10.0" in cuts, cuts
        assert "fades 1 ms in, 10 ms out" in (t / "SOURCES.md").read_text()
        assert pimp(t, t / "src.wav", extra=("--fade-in-ms", "-1")).returncode != 0


def t_sha256_column():
    """(ps P3b) --sha256: the source file's sha256 in cuts.toml and a SOURCES.md column; a pack's rows without it
    get no column (Fiber's SOURCES.md as it was)"""
    import hashlib
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 44100, tone(44100, 0.5))
        h = hashlib.sha256((t / "src.wav").read_bytes()).hexdigest()
        assert pimp(t, t / "src.wav", extra=("--sha256",)).returncode == 0
        assert f'sha256 = "{h}"' in (t / "cuts.toml").read_text()
        src = (t / "SOURCES.md").read_text()
        assert "| Source sha256 |" in src and f"`{h}`" in src, src
        f = t / "fiber"
        f.mkdir()
        assert imp(f, t / "src.wav").returncode == 0
        head = [ln for ln in (f / "SOURCES.md").read_text().splitlines() if ln.startswith("| Core")]
        assert head == ["| Core | ID | Title | Author | Source | Licence | Checked | Trim | Note |"], head


def t_synth_row():
    """(ps P3b) a core made offline (tools/synth_zip.py): licence synth, the script as its source"""
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 44100, tone(44100, 0.2))
        assert pimp(t, t / "src.wav", core="ps zip", start="0", end="0.1", lic="synth").returncode == 0
        row = next(ln for ln in (t / "SOURCES.md").read_text().splitlines() if ln.startswith("| `ps zip`"))
        assert "synthesized offline" in row, row


def t_photo_budget():
    """(ps P3b) check --pack photo: the ps plan's stop, 40 KB of cores"""
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        wav(t / "src.wav", 22050, tone(22050, 1.0, ch=1))
        cores = [c.name for c in packs.PACKS["photo"]]
        each = 41 * 1024 / len(cores) / sio.bytes_per_second(22050) + 0.002
        for c in cores:
            assert pimp(t, t / "src.wav", core=c, start="0", end=f"{each:.4f}").returncode == 0
        r = run(t, "check", "--pack", "photo")
        assert r.returncode != 0 and "40 KB" in r.stdout, r.stdout
        for c in cores:
            assert pimp(t, t / "src.wav", core=c, start="0", end=f"{each * 0.9:.4f}").returncode == 0
        r = run(t, "check", "--pack", "photo")
        assert r.returncode == 0, r.stdout


def snr_db(ref, got):
    e = sum((a - b) ** 2 for a, b in zip(ref, got))
    s = sum(a * a for a in ref)
    return 10 * math.log10(s / max(e, 1e-9))


def t_round_trip():
    """(ps P3b) a cut -> the bank's IMA ADPCM -> decoded: within tolerance of the cut (as the FM-1 plays it)"""
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        rate = 44100
        hit = [(0.8 * math.exp(-i / (0.01 * rate)) * math.sin(2 * math.pi * 1800 * i / rate),) for i in range(rate // 5)]
        wav(t / "src.wav", rate, hit)
        assert pimp(t, t / "src.wav", start="0", end="0.1").returncode == 0
        sr, x, _ = sio.read_any_wav(t / "ps_pop.wav")
        s = sio.to_int16(x)
        adp, _ = sio.ima_encode(s)
        d = sio.ima_decode(adp, len(s))
        assert len(d) == len(s) and snr_db(s, d) > 20.0, snr_db(s, d)


PHOTO = ROOT / "app" / "samples" / "photo"


def t_photo_tree():
    """(ps P3b) the tree's PhotoSynthesis cores: the eight files, a provenance row each (page, author, licence, source
    sha256, cut), CC0 or the crank's CC BY 4.0 with its credit or the synthesized zip; no NC, ND or sampling+;
    check passes (40 KB); each core decodes from the bank's ADPCM within tolerance"""
    import tomllib
    r = subprocess.run([sys.executable, "-I", str(TOOL), "check", "--pack", "photo"], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    cuts = tomllib.loads((PHOTO / "cuts.toml").read_text())
    src = (PHOTO / "SOURCES.md").read_text()
    names = [c.name for c in packs.PACKS["photo"]]
    assert sorted(cuts) == sorted(names), sorted(cuts)
    lic = {n: cuts[n]["licence"] for n in names}
    assert lic == {**{n: "CC0" for n in names}, "ps crank": "CC-BY", "ps zip": "synth"}, lic
    for n in names:
        c = cuts[n]
        assert len(c["sha256"]) == 64 and c["author"] and c["source"], (n, c)
        assert c["source"].startswith("https://freesound.org/people/") or n == "ps zip", (n, c["source"])
        assert f"`{c['sha256']}`" in next(ln for ln in src.splitlines() if ln.startswith(f"| `{n}`")), n
    assert "alexdarek" in cuts["ps crank"]["attribution"] and "CC BY 4.0" in cuts["ps crank"]["attribution"]
    assert "- `ps crank`: " in src.split("## Credits (CC BY 4.0)")[1]
    for bad in ("NC", "ND", "sampling+", "Pixabay"):
        assert f"CC BY-{bad}" not in src and f"{bad} " not in "".join(lic.values()), bad
    for spec in packs.PACKS["photo"]:
        s = packs.core_audio(spec)
        adp, _ = sio.ima_encode(s)
        d = sio.ima_decode(adp, len(s))
        assert snr_db(s, d) > 10.0, (spec.name, snr_db(s, d))        # (Fiber's shipped cores: 11.9..25.2 dB)


def t_photo_onsets():
    """(ps P3b) each recorded core starts on its onset, found again in the source (tools/photo_cores.py): the same
    detector run on the core finds it at the cut's pre-roll (a wrong cut start fails here); the doc's cut rules: the
    pop <= 80 ms, the ratchet one click <= 25 ms, the crank one half-turn (<= 312 ms at 1.6 turns a second), the
    fp open and close from the 1 s exposure"""
    import photo_cores as pc
    for c in pc.CUTS:
        f = PHOTO / (c["core"].replace(" ", "_") + ".wav")
        sr, x, _ = sio.read_any_wav(f)
        got = pc.find_onset(sr, x, c["pre"], c.get("hp", 200.0), c.get("rise", pc.RISE_DB))
        assert got is not None and abs(got - c["pre"]) <= 1.0, (c["core"], got, c["pre"])
    ms = {c["core"]: c["ms"] for c in pc.CUTS}
    assert ms["ps pop"] <= 80 and ms["ps ratchet"] <= 25 and ms["ps crank"] <= 312, ms
    fp = [c for c in pc.CUTS if c["core"] in ("ps fp open", "ps fp close")]
    assert {c["src"].split("/")[1] for c in fp} == {"freesound_516489.mp3"}
    assert 990 <= fp[1]["onset"] - fp[0]["onset"] <= 1000, "the two halves of one 1 s exposure"
    # (ps P3b fix 1) each cut's reference onset and pre-roll are the samples doc's (section 1: its cut start and its
    # onset, ms on ffmpeg's timeline); the provenance note quotes that onset
    import tomllib
    import re
    notes = {n: c["note"] for n, c in tomllib.loads((PHOTO / "cuts.toml").read_text()).items()}
    bad = []
    for c in pc.CUTS:
        start, onset = DOC_CUT[c["core"]]
        q = re.match(r"onset [0-9.]+ ms [(]the doc's ([0-9.]+)[)]", notes[c["core"]])
        if c["onset"] != onset or abs(c["pre"] - (onset - start)) >= 0.05 or not q or q.group(1) != f"{onset:g}":
            bad.append((c["core"], c["onset"], c["pre"], q and q.group(1)))
    assert not bad, bad


# the samples doc's section 1 (docs/superpowers/specs/2026-11-17-photosynthesis-samples.md): each core's cut start and
# onset (ms): fp open 23662 + its 4 ms pre-roll, fp close 24655 + 5, leaf 18402 + 4.5, pop 6250-6290 (onset 6250.9),
# ratchet 1292.4-1313.4 (onset 1293.4), stop 1060.9-1131.0 (onset 1061.9: "the cut starts 1 ms before the onset"),
# crank 33940 + the tick 60 ms in
DOC_CUT = {"ps fp open": (23662.0, 23666.0), "ps fp close": (24655.0, 24660.0), "ps leaf": (18402.0, 18406.5),
           "ps pop": (6250.0, 6250.9), "ps ratchet": (1292.4, 1293.4), "ps stop": (1060.9, 1061.9),
           "ps crank": (33940.0, 34000.0)}


def t_photo_floors():
    """(ps P3b fix 1) the noise floors gated as Fiber's are: a cut whose tail is the recording's floor has a gate (the
    fp open's escapement buzz at -40 dB, the ratchet's floor between clicks at -36 dB, Fiber's click b's), with
    Fiber's 10 ms gate fade, in the tree's cuts.toml (the fp open's core ends sooner than its cut; the ratchet's floor
    starts about 10 ms into its 21 ms cut, so the gate fades it from there); the rest end on their own decay or (the
    crank) inside the stroke"""
    import tomllib
    import photo_cores as pc
    cuts = tomllib.loads((PHOTO / "cuts.toml").read_text())
    gated = {c["core"]: c.get("gate") for c in pc.CUTS if "gate" in c}
    assert gated == {"ps fp open": -40.0, "ps ratchet": -36.0}, gated
    got = {n: (c.get("gate_db"), c.get("gate_ms")) for n, c in cuts.items() if "gate_db" in c}
    assert got == {n: (g, 10.0) for n, g in gated.items()}, got


def t_clack_pick():
    """(ps P3b fix 1) tools/photo_timings.py's clack after the last ratchet click: the loudest onset in its window,
    not the first over a level; a click-level event before it (a late click or a pre-clack) is listed, not taken"""
    try:
        import numpy as np
        import photo_timings as pt
    except ImportError as e:                    # (photo_timings needs numpy and scipy: the fm1 venv, as run_tests.sh)
        raise AssertionError(f"needs the fm1 venv: {e}")
    sr = 44100
    rng = np.random.default_rng(170139)
    x = rng.normal(0.0, 10 ** (-75 / 20), int(0.30 * sr))

    def hit(at, db, ms=4.0):
        n = np.arange(int(0.020 * sr))
        b = 10 ** (db / 20) * np.exp(-n / (ms * sr / 1000)) * np.sin(2 * np.pi * 3000 * n / sr)
        x[int(at * sr):int(at * sr) + len(b)] += b
    hit(0.100, -20.0)                           # the last ratchet click
    hit(0.150, -20.0)                           # a click-level event, 50 ms later
    hit(0.165, -8.0)                            # the clack, 12 dB louder, 15 ms after it
    ons = pt.onsets(sr, x, 0.14, 0.24)
    first = next(t for t, lv in ons if lv > -30)
    assert abs(first - 0.150) < 0.002, ons      # (the old rule, the first onset over -30: the click-level event)
    t, before = pt.clack(ons)
    assert abs(t - 0.165) < 0.002, (t, ons)
    assert [round(q[0], 2) for q in before] == [0.15], before


def t_zip_synth():
    """(ps P3b) the zip core is tools/synth_zip.py's output (a fixed seed: the same bytes every run, 0 app bytes),
    through prep_pack.py as photo_cores.py imports it: the tree's file, byte for byte; three sub-impacts, the last
    loudest"""
    import synth_zip as sz
    a, b = sz.render(), sz.render()
    assert a == b, "not deterministic"
    with tempfile.TemporaryDirectory() as t:
        r = subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "photo_cores.py"), "zip", t],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        assert (Path(t) / "ps_zip.wav").read_bytes() == (PHOTO / "ps_zip.wav").read_bytes()
    pk = [max(abs(v) for v in a[int((sz.LEAD + at) * sz.SR / 1000):int((sz.LEAD + at + 5) * sz.SR / 1000)])
          for at, _, _ in sz.HITS]
    assert [h[0] for h in sz.HITS] == [0.0, 12.0, 22.0] and pk[2] > pk[1] > pk[0], pk


def t_mp3_needs_ffmpeg():
    """an MP3 goes through ffmpeg; without it on PATH, a clear refusal"""
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        (t / "src.mp3").write_bytes(b"\xff\xfb\x90\x00" * 64)
        r = subprocess.run([sys.executable, "-I", str(TOOL), "import", "--pack", "fiber", "--core", "fa snip a",
                            "--src", str(t / "src.mp3"), "--start", "0", "--end", "0.1", "--licence", "CC0",
                            "--source", "x", "--author", "y", "--checked", "2026-11-05", "--dir", str(t)],
                           capture_output=True, text=True, env={"PATH": "/nonexistent"})
        assert r.returncode != 0 and "ffmpeg" in r.stderr, r.stderr
        assert sorted(p.name for p in t.iterdir()) == ["src.mp3"]


def main():
    tests = [t_trim_mono_norm, t_gate_floor, t_refuse_licence, t_sources_row, t_pixabay_row, t_check_budget, t_mp3_needs_ffmpeg,
             t_cc_by_row, t_fade_in, t_sha256_column, t_synth_row, t_photo_budget, t_round_trip, t_photo_tree,
             t_photo_onsets, t_zip_synth, t_photo_floors, t_clack_pick]
    bad = 0
    for t in tests:
        try:
            t()
            print(f"  ok   {t.__name__}")
        except Exception as e:                          # noqa: BLE001 (a test's failure, reported)
            bad += 1
            print(f"  FAIL {t.__name__}: {type(e).__name__}: {e}")
    print(f"prep_pack: {len(tests) - bad} of {len(tests)} passed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
