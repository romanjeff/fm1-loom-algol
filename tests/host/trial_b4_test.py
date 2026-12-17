#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tools/trial_b4.sh's copies (sm RC1 fix 1), dry (B4_DRY=1: the copies prepared, nothing built), on a tree-like
temp directory whose deephauser.toml and algol.toml set cpu_clock = 396 themselves, as the tree's do (sm RC1, up R1):
  - every copy has both lines stripped: base is stock, ahead has its one option, clk has exactly one
    cpu_clock line (its marked one); the tree's own manifest is left as it was;
  - a package already in the destination is not overwritten (exit 3, said so) unless B4_FORCE=1."""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MARK = "# B4 trial variant (tools/trial_b4.sh "
DH = ('name = "deephauser"\nid_prefix = "FM-1_86"\n'
      'cpu_clock = 396   # the overclock, Deep Hauser\'s own (owner 2026-11-18)\n')
AL = 'name = "algol"\ncpu_clock = 396   # the overclock, every build\'s (OWNER 2026-12-15)\n'


def tree(d):
    (d / "tools").mkdir(parents=True)
    (d / "builds").mkdir()
    shutil.copy(ROOT / "tools" / "trial_b4.sh", d / "tools" / "trial_b4.sh")
    (d / "builds" / "deephauser.toml").write_text(DH)
    (d / "builds" / "algol.toml").write_text(AL)
    return d


def run(d, *variants, **env):
    e = {**os.environ, "B4_OUT": str(d / "out"), "B4_PKG": str(d / "pkg"), "B4_CLK_PKG": str(d / "pkg"),
         "B4_DRY": "1", **env}
    return subprocess.run(["sh", str(d / "tools" / "trial_b4.sh"), *variants], env=e, capture_output=True, text=True)


def clk_lines(d, v, b="deephauser"):
    return [ln for ln in (d / "out" / f"tree-{v}" / "builds" / f"{b}.toml").read_text().splitlines()
            if ln.lstrip().startswith("cpu_clock")]


def t_strip():
    with tempfile.TemporaryDirectory() as t:
        d = tree(Path(t) / "tree")
        r = run(d, "base", "ahead", "scan", "clk", "algol10")
        assert r.returncode == 0, r.stdout + r.stderr
        assert r.stdout.count("deephauser.toml (base = stock)") == 5 and r.stdout.count("algol.toml (base = stock)") == 5, \
            r.stdout
        for v in ("base", "ahead", "scan", "clk", "algol10"):                # (up R1: Algol's line too)
            assert clk_lines(d, v, "algol") == [], (v, clk_lines(d, v, "algol"))
        for v in ("base", "ahead", "scan", "algol10"):
            assert clk_lines(d, v) == [], (v, clk_lines(d, v))
        c = clk_lines(d, "clk")
        assert len(c) == 1 and c[0].startswith("cpu_clock = 396") and MARK + "clk)" in c[0], c
        ahead = (d / "out" / "tree-ahead" / "builds" / "deephauser.toml").read_text()
        assert "audio_ahead = true   " + MARK + "ahead)" in ahead, ahead
        assert (d / "builds" / "deephauser.toml").read_text() == DH and (d / "builds" / "algol.toml").read_text() == AL  # (the tree's own: untouched)
        assert not (d / "pkg").exists() or not list((d / "pkg").iterdir())   # (dry: nothing published)


def t_no_overwrite():
    with tempfile.TemporaryDirectory() as t:
        d = tree(Path(t) / "tree")
        (d / "pkg").mkdir()
        (d / "pkg" / "deephauser-trial-base.fwsc").write_bytes(b"published")
        r = run(d, "base")
        assert r.returncode == 3 and "not overwriting a published package" in r.stderr, (r.returncode, r.stderr)
        assert not (d / "out" / "tree-base").exists(), "a refused variant prepared its copy"
        assert (d / "pkg" / "deephauser-trial-base.fwsc").read_bytes() == b"published"
        r = run(d, "clk")                                                     # (another name: not refused)
        assert r.returncode == 0, r.stderr
        r = run(d, "base", B4_FORCE="1")
        assert r.returncode == 0 and (d / "out" / "tree-base").is_dir(), r.stderr


def t_flash_tools_refused():
    """(up U12c) a B4_PKG or B4_CLK_PKG under flash-tools: exit 2 before any copy, the path resolved (a symlink into
    flash-tools too; up U12c fix m2: in any case, Flash-Tools is the same directory on /mnt/c); the default is
    $HOME/fm1_pkg/ours"""
    with tempfile.TemporaryDirectory() as t:
        d = tree(Path(t) / "tree")
        ft = Path(t) / "flash-tools" / "pkg" / "ours"
        (Path(t) / "flash-tools" / "pkg").mkdir(parents=True)
        (Path(t) / "lnk").symlink_to(Path(t) / "flash-tools" / "pkg")
        for env in ({"B4_PKG": str(ft)}, {"B4_CLK_PKG": str(ft)}, {"B4_PKG": str(Path(t) / "x" / ".." / "flash-tools")},
                    {"B4_PKG": str(Path(t) / "lnk" / "ours")}, {"B4_PKG": str(Path(t) / "Flash-Tools" / "pkg" / "ours")},
                    {"B4_CLK_PKG": str(Path(t) / "FLASH-TOOLS" / "ours")}):
            r = run(d, "base", "clk", **env)
            assert r.returncode == 2 and "under flash-tools" in r.stderr, (env, r.returncode, r.stderr)
            assert not (d / "out").exists() and not ft.exists() and not (Path(t) / "Flash-Tools").exists() \
                and not (Path(t) / "FLASH-TOOLS").exists(), env
        r = run(d, "base")
        assert r.returncode == 0, r.stderr
    text = (ROOT / "tools" / "trial_b4.sh").read_text()
    assert "PKG=${B4_PKG:-$HOME/fm1_pkg/ours}" in text and "flash-tools/pkg/ours}" not in text, "the default PKG"


if __name__ == "__main__":
    n = 0
    for k, f in sorted(globals().items()):
        if k.startswith("t_"):
            f()
            n += 1
            print("ok", k)
    print(f"{n} passed")
