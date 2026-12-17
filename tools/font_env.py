#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The font toolchain a package's bytes depend on (Task U2 fix 1): base/tools/build.py rasterises the in-image fonts
(gen_font.py, fm1-base's and LOOM-8's) and the resource image's large faces (gen_res.py) with this Python's Pillow,
whose FreeType, raqm and HarfBuzz decide every anti-aliased pixel. Another Pillow builds without complaint but gives other
glyphs, another LFONT_RES_LEN and another -res.bin (Ubuntu's Pillow 10.2 / FreeType 2.13.2: DH song 548,864 B against
548,848 B): two units flashed from the same sources would differ, and a -res.bin from one with a .fwsc from the other
would not match. build.sh runs this first and stops on anything but the pinned versions.
  font_env.py           print the versions; exit 1 (and say why) unless they are PIN's
  font_env.py --pin     print PIN"""
import sys

# ~/fm1venv (venv.sh: Pillow 13 from PyPI, its wheel bundling the rest). HarfBuzz shapes what raqm lays out (sm B1, U2
# re-review): pinned too. fribidi (1.0.13 in the venv) is left out on purpose: it only reorders right-to-left text, and
# no generator here lays out any (the faces are Latin, the Japanese installer words are never rasterised), so it moves
# no pixel; pinning it would refuse a build for a library that cannot change the package
PIN = {"Pillow": "13.0.0", "FreeType": "2.14.3", "raqm": "0.11.0", "HarfBuzz": "14.5.0"}


def found():
    """this Python's versions (None: absent)"""
    try:
        import PIL
        from PIL import features
    except ImportError:
        return {k: None for k in PIN}
    def ver(f):
        try:
            return features.version(f)
        except Exception:                # (a feature the build lacks)
            return None
    return {"Pillow": PIL.__version__, "FreeType": ver("freetype2"), "raqm": ver("raqm"), "HarfBuzz": ver("harfbuzz")}


def wrong(got):
    """the names whose version is not the pinned one"""
    return [k for k in PIN if got.get(k) != PIN[k]]


def line(got):
    return ", ".join("%s %s" % (k, got.get(k) or "absent") for k in PIN)


def main(argv):
    if argv[1:] == ["--pin"]:
        print(line(PIN))
        return 0
    got = found()
    print("fonts: %s (%s)" % (line(got), sys.executable))
    bad = wrong(got)
    if bad:
        print("build.sh: refused: the fonts and the resource image are rasterised by Pillow, and this Python has %s; "
              "the package needs %s (%s differ). Use LOOM-8's venv (BUILDING.md: ~/fm1venv, PYTHON=~/fm1venv/bin/python)"
              % (line(got), line(PIN), ", ".join(bad)), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
