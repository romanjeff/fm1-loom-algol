#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""A sound pack's recorded cores from downloads (Fiber Art Task 4): one import path for every core, whatever its
source, so each shipped file is cut the same way and carries its provenance.

  prep_pack.py import --pack {fiber,photo} --core NAME --src FILE --start S --end S [--fade-ms 3] [--fade-in-ms F]
                      [--gain-db G] [--rate R] [--gate-db T [--gate-ms 10]]
                      --licence {CC0,CC-BY,pixabay,own,synth} [--attribution TEXT] --source URL-or-owner --author A
                      --checked YYYY-MM-DD [--sha256] [--id ID] [--title T] [--note N] [--dir DIR]
      FILE: a WAV (any width, any channels) read directly, anything else (MP3, FLAC, ...) decoded by ffmpeg (refused
      with a message if it is not on PATH). The cut: mixed to mono, S..E seconds of the source, its DC taken out,
      resampled to R (the core's rate in tools/packs.py; 22050), raised-cosine fades of fade-ms at both ends, the peak
      at -1 dBFS (+ G, G <= 0). --gate-db T (T < 0): the recording's noise floor after the hit trimmed out: from
      the first moment after the peak that the level (5 ms RMS) falls under T dB below the peak, a raised-cosine fade
      of gate-ms to silence, the rest dropped. Writes DIR/<core, spaces as _>.wav (16-bit mono), the core's table in DIR/cuts.toml
      (every parameter, so a cut can be redone) and DIR/SOURCES.md (made from cuts.toml: ID, title, author, URL,
      licence, date checked, trim; a pixabay row says "embedded trimmed only, never the raw file"). Any other licence
      is refused, nothing written. DIR: app/samples/<pack>/. (ps P3b, the ps ledger's licensing ruling:)
      --fade-in-ms F: the fade-in alone (a cut that starts on its onset; default fade-ms). CC-BY (CC BY 4.0) needs
      --attribution TEXT (the credit, short wording of our own), listed under SOURCES.md's table (the manual's
      credits carry it too); synth: a core made offline by a script of tools/ (FILE its output, --source the script
      and its seed). --sha256: the source file's sha256 in cuts.toml and a SOURCES.md column (only a pack whose rows
      have it gets the column: Fiber's file stays as it was). tools/photo_cores.py drives PhotoSynthesis's imports.
  prep_pack.py check --pack {fiber,photo} [--dir DIR]
      every core of the pack (tools/packs.py) has its file and a row with an allowed licence (a CC-BY row its
      attribution); the pack's bank bytes (IMA ADPCM and checkpoints: sampleio.sample_bytes) at most 60 KB (photo:
      40 KB, the ps plan's stop); prints the total.

The downloads are untrusted data: they stay outside the tree (samples/<pack>/incoming/); run this
from tools/ with python3 -I, the paths as arguments. Stdlib only (ffmpeg for what is not a WAV)."""
import argparse
import hashlib
import json
import math
import shutil
import struct
import subprocess
import sys
import tempfile
import tomllib
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import packs  # noqa: E402
import sampleio as sio  # noqa: E402

LICENCES = {"CC0": "CC0 1.0 (public domain)",
            "CC-BY": "CC BY 4.0 (attribution: below, and in the manual's credits)",
            "pixabay": "Pixabay Content License (embedded trimmed only, never the raw file)",
            "own": "the owner's own recording",
            "synth": "synthesized offline (no recording: the script and its seed are the source)"}
BUDGET = 60 * 1024                    # B: a pack's cores in the bank (the plan's cap)
PACK_BUDGET = {"photo": 40 * 1024}    # (the ps plan's stop: PhotoSynthesis's cores above 40 KB)
PEAK_DB = -1.0
KEYS = ("src", "sha256", "start", "end", "fade_ms", "fade_in_ms", "gain_db", "gate_db", "gate_ms", "rate", "licence",
        "id", "title", "author", "source", "checked", "attribution", "note")


def fail(msg):
    sys.stderr.write(f"prep_pack: {msg}\n")
    sys.exit(1)


def read_source(src):
    """(rate, mono floats) of a WAV, or of anything ffmpeg decodes"""
    if src.suffix.lower() == ".wav":
        sr, x, _ = sio.read_any_wav(src)
        return sr, x
    ff = shutil.which("ffmpeg")
    if not ff:
        fail(f"{src.name}: not a WAV, and no ffmpeg on PATH to decode it (WSL: sudo apt-get install -y ffmpeg)")
    with tempfile.TemporaryDirectory() as t:
        out = Path(t) / "dec.wav"
        r = subprocess.run([ff, "-nostdin", "-v", "error", "-i", str(src), "-ac", "1", "-c:a", "pcm_s16le", "-f", "wav",
                            str(out)], capture_output=True, text=True)
        if r.returncode or not out.exists():
            fail(f"{src.name}: ffmpeg could not decode it: {r.stderr.strip()[:200]}")
        sr, x, _ = sio.read_any_wav(out)
    return sr, x


def gate(y, rate, gate_db, gate_ms):
    """the floor after the hit out: from the first sample past the peak whose 5 ms RMS (the window ending there) is
    under gate_db below the peak, a raised-cosine fade of gate_ms to 0, the rest dropped"""
    pk = max(map(abs, y))
    thr = (pk * 10.0 ** (gate_db / 20.0)) ** 2
    w = max(1, round(0.005 * rate))
    at = max(range(len(y)), key=lambda i: abs(y[i]))
    sq = [0.0]
    for v in y:
        sq.append(sq[-1] + v * v)
    end = next((i for i in range(at + w, len(y) + 1) if (sq[i] - sq[i - w]) / w < thr), len(y))
    nf = round(gate_ms * rate / 1000.0)
    out = y[:end + nf]
    for i in range(end, len(out)):
        out[i] *= 0.5 + 0.5 * math.cos(math.pi * (i - end + 1) / nf)
    return out


def cut(sr, x, start, end, rate, fade_ms, gain_db, gate_db=None, gate_ms=10.0, fade_in_ms=None):
    """the core: S..E s of x, DC out, at rate, its floor gated out (gate_db), faded (fade_in_ms in, None: fade_ms;
    fade_ms out), the peak at PEAK_DB + gain_db"""
    s0, s1 = round(start * sr), round(end * sr)
    if not 0 <= s0 < s1 <= len(x):
        fail(f"the cut {start}..{end} s is not inside the source (0..{len(x) / sr:.3f} s)")
    seg = x[s0:s1]
    dc = sum(seg) / len(seg)
    y = sio.resample([v - dc for v in seg], sr, rate)
    if gate_db is not None:
        y = gate(y, rate, gate_db, gate_ms)
    nout = min(len(y) // 2, round(fade_ms * rate / 1000.0))
    nin = nout if fade_in_ms is None else min(len(y) // 2, round(fade_in_ms * rate / 1000.0))
    for nf, at in ((nin, lambda i: i), (nout, lambda i: -1 - i)):
        for i in range(nf):
            y[at(i)] *= 0.5 - 0.5 * math.cos(math.pi * i / nf)
    pk = max(map(abs, y))
    if pk <= 0.0:
        fail("the cut is silent")
    k = 10.0 ** ((PEAK_DB + gain_db) / 20.0) / pk
    return [max(-32767, min(32767, int(round(v * k * 32767)))) for v in y]


def write_wav(path, rate, s):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(struct.pack("<%dh" % len(s), *s))


def load_cuts(d):
    f = d / "cuts.toml"
    return tomllib.loads(f.read_text()) if f.exists() else {}


def order(pack, cuts):
    names = [c.name for c in packs.PACKS.get(pack, [])]
    return [n for n in names if n in cuts] + sorted(n for n in cuts if n not in names)


def toml_val(v):
    return repr(float(v)) if isinstance(v, float) else str(v) if isinstance(v, int) else json.dumps(v)


def save_cuts(d, pack, cuts):
    out = ["# generated by tools/prep_pack.py import: each core's cut (source file, seconds of it, fades, gain, rate)",
           "# and its provenance; tools/prep_pack.py makes SOURCES.md from this. The sources stay outside the tree.", ""]
    for n in order(pack, cuts):
        out.append(f"[{json.dumps(n)}]")
        out += [f"{k} = {toml_val(cuts[n][k])}" for k in KEYS if k in cuts[n]]
        out.append("")
    (d / "cuts.toml").write_text("\n".join(out))


def save_sources(d, pack, cuts):
    esc = lambda s: str(s).replace("|", "\\|")
    names = order(pack, cuts)
    sha = any("sha256" in cuts[n] for n in names)      # (a column only where a row has it: Fiber's file as it was)
    by = [n for n in names if cuts[n]["licence"] == "CC-BY"]
    out = [f"# The {pack} pack's cores: where each comes from",
           "",
           "Generated by `tools/prep_pack.py` from `cuts.toml` (do not edit by hand). Each core is a short trimmed slice",
           "of the source, mono, re-encoded (IMA ADPCM) into the FM-1's sample bank (the factory set); the raw downloads",
           "are not part of this tree, the site or any package. CC0 needs no credit; the authors are named anyway."
           + (" A CC BY 4.0 core's credit is under the table (and in the manual's credits)." if by else ""),
           "",
           "| Core | ID | Title | Author | Source | Licence | Checked | " + ("Source sha256 | " if sha else "")
           + "Trim | Note |",
           "|---|---|---|---|---|---|---|---|---|" + ("---|" if sha else "")]
    for n in names:
        c = cuts[n]
        fades = (f"fades {c['fade_ms']:g} ms" if "fade_in_ms" not in c else
                 f"fades {c['fade_in_ms']:g} ms in, {c['fade_ms']:g} ms out")
        trim = (f"{c['src']}: {c['start']:g}–{c['end']:g} s, {fades}, gain {c['gain_db']:g} dB, "
                + (f"gate {c['gate_db']:g} dB ({c['gate_ms']:g} ms), " if "gate_db" in c else "") + f"{c['rate']} Hz")
        out.append("| " + " | ".join(esc(v) for v in (
            f"`{n}`", c.get("id", ""), c.get("title", ""), c["author"], c["source"], LICENCES[c["licence"]],
            c["checked"], *((f"`{c.get('sha256', '')}`",) if sha else ()), trim, c.get("note", ""))) + " |")
    if by:
        out += ["", "## Credits (CC BY 4.0)", ""] + [f"- `{n}`: {cuts[n]['attribution']}" for n in by]
    (d / "SOURCES.md").write_text("\n".join(out) + "\n")


def spec_of(pack, core):
    for c in packs.PACKS.get(pack, []):
        if c.name == core:
            return c
    fail(f"no core {core!r} in the pack {pack!r} (tools/packs.py)")


def do_import(a):
    spec = spec_of(a.pack, a.core)
    if a.gain_db > 0:
        fail("--gain-db only lowers the level (the peak is -1 dBFS)")
    if a.gate_db is not None and not (a.gate_db < 0 and a.gate_ms > 0):
        fail("--gate-db: a level under the peak (< 0 dB), --gate-ms > 0")
    rate = a.rate or spec.rate
    if not sio.RATE_MIN <= rate <= sio.RATE_MAX:
        fail(f"--rate {rate}: the FM-1 plays {sio.RATE_MIN}..{sio.RATE_MAX} Hz")
    if (a.licence == "CC-BY") != bool(a.attribution):
        fail("--attribution: the credit text a CC BY 4.0 core needs (and only such a core)")
    if a.fade_in_ms is not None and a.fade_in_ms < 0:
        fail("--fade-in-ms: 0 or more")
    src = Path(a.src)
    if not src.is_file():
        fail(f"{src}: no such file")
    digest = hashlib.sha256(src.read_bytes()).hexdigest() if a.sha256 else None
    sr, x = read_source(src)
    s = cut(sr, x, a.start, a.end, rate, a.fade_ms, a.gain_db, a.gate_db, a.gate_ms, a.fade_in_ms)
    d = Path(a.dir) if a.dir else packs.SAMPLE_DIR / a.pack
    d.mkdir(parents=True, exist_ok=True)
    cuts = load_cuts(d)
    cuts[a.core] = {"src": src.name, **({"sha256": digest} if digest else {}),
                    "start": float(a.start), "end": float(a.end), "fade_ms": float(a.fade_ms),
                    **({"fade_in_ms": float(a.fade_in_ms)} if a.fade_in_ms is not None else {}),
                    "gain_db": float(a.gain_db),
                    **({"gate_db": float(a.gate_db), "gate_ms": float(a.gate_ms)} if a.gate_db is not None else {}),
                    "rate": rate, "licence": a.licence, "id": a.id or "",
                    "title": a.title or "", "author": a.author, "source": a.source, "checked": a.checked,
                    **({"attribution": a.attribution} if a.attribution else {}),
                    "note": a.note or ""}
    write_wav(d / (spec.file or spec.name.replace(" ", "_") + ".wav"), rate, s)
    save_cuts(d, a.pack, cuts)
    save_sources(d, a.pack, cuts)
    print(f"{a.core}: {len(s)} samples, {1000 * len(s) / rate:.0f} ms, {sio.sample_bytes(len(s))} B in the bank")


def do_check(a):
    d = Path(a.dir) if a.dir else packs.SAMPLE_DIR / a.pack
    cuts, bad, total, secs = load_cuts(d), [], 0, 0.0
    srcs = (d / "SOURCES.md").read_text() if (d / "SOURCES.md").exists() else ""
    for spec in packs.PACKS.get(a.pack, []):
        f = d / (spec.file or spec.name.replace(" ", "_") + ".wav")
        c = cuts.get(spec.name)
        if not f.exists():
            bad.append(f"{spec.name}: no file {f.name}")
            continue
        if not c or c.get("licence") not in LICENCES or f"| `{spec.name}` |" not in srcs:
            bad.append(f"{spec.name}: no provenance row with an allowed licence")
        if c and c.get("licence") == "CC-BY" and not c.get("attribution"):
            bad.append(f"{spec.name}: CC BY 4.0 with no attribution")
        sr, x, _ = sio.read_any_wav(f)
        n = len(sio.resample(x, sr, spec.rate)) if sr != spec.rate else len(x)
        total += sio.sample_bytes(n)
        secs += n / spec.rate
        print(f"  {spec.name:12s} {1000 * n / spec.rate:5.0f} ms  {sio.sample_bytes(n):6d} B  "
              f"{c.get('licence', '?') if c else '?'}")
    cap = PACK_BUDGET.get(a.pack, BUDGET)
    print(f"{a.pack}: {total} B in the bank ({secs:.2f} s), the cap {cap} B ({cap // 1024} KB)")
    if total > cap:
        bad.append(f"{total} B: over the {cap // 1024} KB cap")
    for b in bad:
        print(f"FAIL {b}")
    sys.exit(1 if bad else 0)


def main():
    p = argparse.ArgumentParser(prog="prep_pack.py", description=__doc__.split("\n\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    i = sub.add_parser("import")
    i.add_argument("--pack", required=True, choices=list(packs.PACKS))
    i.add_argument("--core", required=True)
    i.add_argument("--src", required=True)
    i.add_argument("--start", required=True, type=float)
    i.add_argument("--end", required=True, type=float)
    i.add_argument("--fade-ms", type=float, default=3.0)
    i.add_argument("--gain-db", type=float, default=0.0)
    i.add_argument("--rate", type=int, default=0)
    i.add_argument("--gate-db", type=float)
    i.add_argument("--gate-ms", type=float, default=10.0)
    i.add_argument("--fade-in-ms", type=float)
    i.add_argument("--attribution")
    i.add_argument("--sha256", action="store_true")
    i.add_argument("--licence", required=True, choices=list(LICENCES))
    i.add_argument("--source", required=True)
    i.add_argument("--author", required=True)
    i.add_argument("--checked", required=True)
    i.add_argument("--id")
    i.add_argument("--title")
    i.add_argument("--note")
    i.add_argument("--dir")
    c = sub.add_parser("check")
    c.add_argument("--pack", required=True, choices=list(packs.PACKS))
    c.add_argument("--dir")
    a = p.parse_args()
    do_import(a) if a.cmd == "import" else do_check(a)


if __name__ == "__main__":
    main()
