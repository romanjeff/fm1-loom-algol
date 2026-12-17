# SPDX-License-Identifier: MPL-2.0
"""tests/host/seq_lvl_host.py LEVEL [build.py's options]: the host simulator (base/tools/build.py app --host, unchanged)
with each unit of builds/deephauser.toml's final_os (seq/seq.c, and since sm S1b the other seq/* units) built as the
firmware's IR route builds it (base/tools/build.py build_app): the front end at -O2 with the optimiser off into text IR,
then app/fm1.toml's ir_pass over it (tools/size_fns.py: the COLD functions minsize, UNIT the unit), then the IR at LEVEL
(O2: as every build; Os: as the manifest's final_os, builds/BASE_CHANGES.md); every other unit as build.py builds it.
For eng_bench.sh seq's comparison (song machine plan Task 20): the host's x86 instructions, not the FM-1's. Each of
those units' one compile is split here; anything else (one not found, or one twice) stops the build."""
import runpy
import subprocess
import sys
import tomllib

LVL = sys.argv[1] if len(sys.argv) > 1 else ""
if LVL not in ("O2", "Os"):
    raise SystemExit("seq_lvl_host.py: LEVEL is O2 or Os")
IR = tomllib.loads(open("app/fm1.toml").read()).get("ir_pass")
if not IR:
    raise SystemExit("seq_lvl_host.py: app/fm1.toml has no ir_pass")
UNITS = tomllib.loads(open("builds/deephauser.toml").read()).get("final_os") or ["seq/seq.c"]
real = subprocess.run
split = {}


def unit_of(cmd):
    """the final_os unit this compile builds, or None"""
    hit = [u for u in UNITS if any(str(x).endswith("/" + u) for x in cmd)]
    return hit[0] if len(hit) == 1 else None


def run(cmd, *a, **k):
    u = unit_of(cmd) if isinstance(cmd, list) and "-c" in cmd and "-o" in cmd else None
    if u:
        o = cmd[cmd.index("-o") + 1]
        ll, pll = o + ".ll", o + ".pass.ll"
        fe = [cmd[0], "-S", "-emit-llvm", "-Xclang", "-disable-llvm-optzns", *cmd[1:cmd.index("-o")], "-o", ll]
        r = real(fe, *a, **k)
        if r.returncode:
            return r
        r = real([sys.executable, f"app/{IR}", ll, pll, u], *a, **k)   # (as build.py's ir_pass: the unit, relative to app/)
        if r.returncode:
            return r
        fl = [f"-{LVL}" if x == "-O2" else x for x in cmd[1:cmd.index("-c")] if x.startswith(("-O", "-f", "-m"))]
        split.setdefault(u, []).append(" ".join(fl))
        return real([cmd[0], *fl, "-c", pll, "-o", o], *a, **k)
    return real(cmd, *a, **k)


subprocess.run = run
sys.argv = ["base/tools/build.py", "app", "--host", *sys.argv[2:]]
try:
    runpy.run_path("base/tools/build.py", run_name="__main__")
except SystemExit as e:
    if e.code not in (None, 0):
        raise
bad = [u for u in UNITS if len(split.get(u, [])) != 1]
if bad:
    raise SystemExit(f"seq_lvl_host.py: {bad[0]} compiled {len(split.get(bad[0], []))} times through the split (base/tools/build.py changed?)")
flags = {f for v in split.values() for f in v}
print(f"seq_lvl_host: {', '.join(UNITS)} front end -O2 (optimiser off), then {IR}, then {' | '.join(sorted(flags))}")
