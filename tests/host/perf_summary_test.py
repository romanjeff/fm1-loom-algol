"""tools/perf_summary.py: verdicts, and a counter that goes backwards (a restart): FAIL in a B run, NOT DECIDED in an
A run.   python3 -I tests/host/perf_summary_test.py"""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "tools" / "perf_summary.py"
D = Path(tempfile.mkdtemp())


def run_file(name, worst=40, drops=None, guard=None):
    drops = drops or [0] * 60
    guard = guard or [0] * 60
    lines = [f"t {i} | worst all {worst}: note 12 subs 2 | note 3.0 | load 40 guard {guard[i]} drops {drops[i]} steals 0"
             for i in range(60)]
    p = D / name
    p.write_text("\n".join(lines) + "\n")
    return str(p)


def verdict(a, b, a2=(), extra=()):
    cmd = [sys.executable, "-I", str(TOOL), *extra, "--a", *a, "--b", *b]
    if a2:
        cmd += ["--a2", *a2]
    r = subprocess.run(cmd, capture_output=True, text=True)
    return r.returncode, r.stdout


RESTART = [5] * 30 + [0] * 30                  # a counter that goes backwards at line 30


def t_pass():
    a = [run_file(f"a{i}") for i in range(3)]
    b = [run_file(f"b{i}", worst=41) for i in range(3)]
    rc, out = verdict(a, b, [run_file("a4")])
    assert rc == 0, out


def t_b_restart_fails():
    a = [run_file(f"a{i}") for i in range(3)]
    b = [run_file("b0"), run_file("b1", drops=RESTART), run_file("b2")]
    rc, out = verdict(a, b, [run_file("a4")])
    assert rc == 1 and "went backwards" in out and "B run" in out, (rc, out)
    rc, out = verdict([run_file("sa")], [run_file("sb", guard=RESTART)], extra=["--stress"])
    assert rc == 1, (rc, out)


def t_a_restart_undecided():
    b = [run_file(f"b{i}") for i in range(3)]
    a = [run_file("a0", guard=RESTART), run_file("a1"), run_file("a2")]
    rc, out = verdict(a, b, [run_file("a4")])
    assert rc == 2 and "A run" in out, (rc, out)
    rc, out = verdict([run_file("sa", drops=RESTART)], [run_file("sb")], extra=["--stress"])
    assert rc == 2, (rc, out)


if __name__ == "__main__":
    for n, f in sorted(globals().items()):
        if n.startswith("t_"):
            f()
            print("ok", n[2:])
    print("perf_summary: ok")
