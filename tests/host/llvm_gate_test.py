#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""LOOM-8 (up U10 follow-up, U12b, U12c): base/tools/build.py's open-toolchain pieces on fixtures.
- mul64_hits, the LLVM package gate (U10 review M2): the rule of mul64_scan.py (private notes), on that
  script's own fixture (a hit 4 before and 4 after, none at 5, a near 32-bit load, a label cut, a divide), its window,
  and a seeded toy of the gt_step shape (a constant division by a 16-bit field) with a clean function beside it.
- mul64_hits(xcall=True), the gate with the cross-boundary rule (up U12b), one case for each way it blocks: a HIT; an
  XHIT (a caller's 16-bit load 3 before the call of a helper whose multiply is 1 in); an open edge site not listed
  under `edge:` (address-taken, no direct caller); a near32 function not in the list; a listed function with one site
  more than its count; a list line with no reason. Each passes once fixed or listed.
- A call inside the window (up U12b fix, review I2): a helper ending `r2 = h[..]; rts` called just before the multiply,
  and one starting with a 16-bit load called just after it, are XHITs (their twins with the load 5 away pass); an
  indirect call just after the multiply makes the site open.
- builds/llvm_near32.txt: no bad line, its functions and counts as U12b measured, no `edge:` entry.
- llvm_pkg_refusal (up U12c: LLVM_LOADER_REFUSAL lifted): no dev package without FM1B_LLVM_PKG=1 (a --release needs
  none); none while the gate has a reason, the loader differs from its JieLi twin's or the cpu396 IR check fails; a
  package when all pass; the loader and IR checks not run refuse (fail closed).
- loader_twin_refusal (one byte of ota.bin or loader.bin changed, no twin, the build's own loader/ as the twin, a
  missing file) and ir_check_refusal (the clang 23 extract tests/host/data/cpu396_clang23.ll passes; its Puya gate
  removed, --no-raise on it, no checker or no IR refuse).
- build_loader's three tool calls are JieLi's under toolchain = "llvm" (tc / tc_all jieli=True, tc's commands
  captured); build.py --release under LLVM refused without the manifest's own key, without final_os, with another
  clang.
- tools/llvm_trial.sh --pkg: no longer refused; it builds the JieLi twin and passes FM1B_LOADER_TWIN; no clang or a
  flash-tools WORKDIR: exit 2, nothing made.
- (up U12c fix, review I1) llvm_package_gate, main's package step, on a temporary app: all passing gives a package
  named NAME-llvm.fwsc and removes a stale NAME.fwsc; a twin with one ota.bin byte changed, the Puya gate removed from
  unity.ll, a HIT, no twin, no ir_pass (m3: an earlier build's unity.ll is not read) each refuse and say so in their
  llvm-check line; a --release with a reason exits non-zero and removes NAME-X.Y-llvm.fwsc, one passing returns its
  name; main calls it; a missing JIELI_TOOLCHAIN stops an LLVM build with its message. llvm_trial.sh's same_loader:
  identical passes; one byte, a missing file on either side, both missing refuse; its caller exits 5.
- llvm_tc_refusal (m1): 23.1.6-2's clang --version passes; 23.1.6 of another source commit and 22.1 refused.
- (up U12e) the device self-test's torture kernels (app/selftest_mul.c): their sites (a HIT, XHITs on the helpers,
  near32) are exempt from the gate by the exact names selftest_mul_k0..k6 (k5 / k6: up U12e fix, k0's direction
  controls) and selftest_mul_h1..h2, and only in an
  XY_SELFTEST build (mul64_hits selftest=True; llvm_package_gate takes it from XY_SELFTEST, as selftest_release_refusal
  does): the same sites block without it; a near name (k7, k9, k0x, a prefix, h3, h1_, k5a, k56) blocks with it; a site of any other
  function blocks with it; llvm_package_gate packages a kernel HIT with XY_SELFTEST=1 (saying how many sites it exempted)
  and refuses it without. mmio_check's inline-asm rule leaves app/selftest_mul.c alone (its instructions are the test),
  no other file.
- ir_optsize (final_os under LLVM): optsize on every attribute group a definition names, not on a declaration's own
  group, not on optnone, one already there left alone.
- (up U14L, the owner's switch 2026-12-06) the package's opt-in: a dev build whose manifest itself sets toolchain =
  "llvm" (build.MF_LLVM) packages without FM1B_LLVM_PKG; FM1B_LLVM_PKG=0 refuses it; without the key and the variable
  a dev build still refuses; the three checks stay blocking with the key (a HIT, a tampered twin, no twin, the Puya
  gate removed, no ir_pass; a keyed --release the same), on llvm_pkg_refusal and on llvm_package_gate; main computes
  MF_LLVM from the --manifest alone (FM1B_TOOLCHAIN=llvm without the key: a dev build refused, "no manifest key").
- (up U14L, upstream b3b8c7c) OPEN_LDFLAGS: the open ld.lld gets -O2 --icf=safe --print-icf-sections after its
  arguments and before FM1B_OPEN_LDFLAGS (so --icf=none there undoes it); the JieLi link (tc jieli=True, the loader's)
  gets none of them; no -faddrsig is added to the open clang's flags.
- (up U15d) OPEN_CFLAGS: the open clang gets -fdata-sections after its arguments and before FM1B_OPEN_CFLAGS; the
  JieLi compile (tc jieli=True, the loader's) gets none of it.
- (up U14L) llvm_final_os: final_os_units under JieLi is final_os alone, under the open toolchain final_os and
  llvm_final_os; llvm_final_os alone gives none under JieLi; a unit there that is no o2 unit stops an LLVM build;
  build.py --release under LLVM takes llvm_final_os as its final_os (refused later, on the clang).
  python3 -I tests/host/llvm_gate_test.py"""
import os
import re
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "base" / "tools"))
import build  # noqa: E402

FIXTURE = """
a_hit_before:
 2000000:    1a 60             \tr2 = h[r1+0] (u)
 2000002:    00 00             \tr0 = r0
 2000004:    00 00             \tr0 = r0
 2000006:    00 00             \tr0 = r0
 2000008:    f8 e1 20 20       \tr3_r2 = r2 * r0 (u)
b_hit_after_4:
 2000010:    fc e1 10 40       \tr5_r4 += r1 * r0 (s)
 2000014:    00 00             \tr0 = r0
 2000016:    00 00             \tr0 = r0
 2000018:    00 00             \tr0 = r0
 200001a:    51 ed 08 49       \tr4 = h[r0+408] (s)
c_miss_at_5:
 2000020:    f8 e1 20 20       \tr3_r2 = r2 * r0 (u)  #
 2000024:    00 00             \tr0 = r0
 2000026:    00 00             \tr0 = r0
 2000028:    00 00             \tr0 = r0
 200002a:    00 00             \tr0 = r0
 200002c:    1a 60             \tr2 = h[r1+0] (u)
d_near32:
 2000030:    1a 61             \tr2 = [r1+4]
 2000032:    f8 e1 20 20       \tr3_r2 = r2 * r0 (u)
 2000036:    98 60             \th[r1+0] = r0
e_label_cut:
 2000040:    f8 e1 20 20       \tr3_r2 = r2 * r0 (u)
f_after:
 2000044:    1a 60             \tr2 = h[r1+0] (u)
g_div_not_mul:
 2000050:    f8 e1 20 21       \tr3_r2 = r3_r2 / r0 (u)
 2000054:    1a 60             \tr2 = h[r1+0] (u)
h_jump_table:
 2000060:    1a 60             \tr2 = h[r1+0] (u)
.GJT.1:
 2000062:    f8 e1 20 20       \tr3_r2 = r2 * r0 (u)
"""

TOY = """
divk:
 2000100:    c2 ff ab aa aa aa \tr2 = 2863311531
 2000106:    54 ed 48 60       \tr6 = h[r0+8] (u)
 200010a:    f8 e1 10 22       \tr3_r2 = r1 * r2 (u)
 200010e:    b2 a4             \tr0 = r3 >> 2
 2000110:    5b 04             \t{pc, r11-r4} = [sp++]
clean:
 2000120:    f8 e1 10 22       \tr3_r2 = r1 * r0 (s)
 2000124:    40 61             \tr0 = [r4+0]
"""

IR = """define dso_local i32 @f(i32 noundef %0) #0 {
  ret i32 %0
}
define internal void @g() unnamed_addr #3 !dbg !7 {
  ret void
}
define void @h() #4 {
  ret void
}
declare i32 @ext(i32) #1
attributes #0 = { nounwind "frame-pointer"="all" }
attributes #1 = { "frame-pointer"="all" }
attributes #2 = { nocallback nofree }
attributes #3 = { noinline nounwind optsize "target-cpu"="r3" }
attributes #4 = { noinline nounwind optnone }
"""

fails = 0


def ck(ok, what):
    global fails
    print(("ok   " if ok else "FAIL ") + what)
    fails += not ok


h = build.mul64_hits(FIXTURE)
ck(h == ["a_hit_before", "b_hit_after_4", "h_jump_table"],
   f"mul64_hits on mul64_scan's fixture: {h} (a jump table's piece stays in its function)")
ck(build.mul64_hits(FIXTURE, 3) == ["h_jump_table"], f"mul64_hits window 3: {build.mul64_hits(FIXTURE, 3)}")
ck(build.mul64_hits(TOY) == ["divk"], f"mul64_hits on the seeded toy: {build.mul64_hits(TOY)}")
ck(build.mul64_hits("clean:\n 2000000:    00 00             \tr0 = r0\n") == [], "mul64_hits on clean code: none")

def asm(*fns):
    """a disassembly in JieLi objdump's text from (name, [instruction, ...]), 2 bytes each (4 for a multiply or a
    call); "call NAME" becomes "call 0 <NAME : addr >" (up U12b's fixtures, as mul64_scan.py's mk)"""
    addr, where, lay = 0x2000000, {}, []
    for name, body in fns:
        where[name] = addr
        for t in body:
            n = 4 if (" * " in t or t.startswith("call")) else 2
            lay.append((name, addr, n, t))
            addr += n
        addr = (addr + 0xF) & ~0xF
    out, cur = [], None
    for name, a, n, t in lay:
        if name != cur:
            out.append(f"\n{name}:")
            cur = name
        if t.startswith("call ") and t[5:] in where:
            t = f"call 0 <{t[5:]} : {where[t[5:]]:x} >"
        out.append(f" {a:x}:    {'00 ' * n:<18}\t{t}")
    return "\n".join(out) + "\n"


MUL, LD16, LD32, NOP, RET = "r3_r2 = r1 * r0 (u)", "r2 = h[r1+0] (u)", "r2 = [r1+4]", "r0 = r0", "rts"
XHIT = asm(("h", [NOP, MUL] + [NOP] * 5 + [RET]), ("c", [LD16, NOP, NOP, "call h", RET]))
XHIT_FIXED = asm(("h", [NOP, MUL] + [NOP] * 5 + [RET]), ("c", [LD16, NOP, NOP, NOP, "call h", RET]))
EDGE = asm(("h", [MUL] + [NOP] * 5 + [RET]), ("c", [NOP] * 5 + ["call h", RET]))
LONE = asm(("lone", [MUL] + [NOP] * 5 + [RET]))
NEAR = asm(("f", [NOP] * 5 + [LD32, MUL] + [NOP] * 5 + [LD32, MUL] + [NOP] * 5 + [RET]),
           ("c", [NOP] * 5 + ["call f", RET]))


def x(dis, lst="", words=()):
    return build.mul64_hits(dis, xcall=True, words=words, near32=lst)


g = x(TOY, "clean 1 # r\nedge:\nclean 1 # r\ndivk 1 # r\n")
ck(g == ["HIT divk@200010a"], f"xcall: a HIT blocks: {g}")
g = x(XHIT), x(XHIT_FIXED)
ck(g[0] == ["XHIT h@2000002"] and g[1] == [], f"xcall: an XHIT (the caller's 16-bit load 3 before the call, a = 1) "
   f"blocks: {g[0]}; 4 before passes: {g[1]}")
g = x(EDGE), x(EDGE, words={0x2000000}), x(EDGE, "edge:\nh 1 # reviewed\n", {0x2000000})
ck(g[0] == [] and g[1] == ["open edge site in h (1) not listed under edge:"] and g[2] == [],
   f"xcall: an edge site with a direct caller passes {g[0]}; address-taken (the ELF's words) it blocks {g[1]}; "
   f"listed under edge: it passes {g[2]}")
g = x(LONE), x(LONE, "edge:\nlone 1 # reviewed\n"), x(LONE, "lone 1 # not under edge:\n")
ck(g[0] == ["open edge site in lone (1) not listed under edge:"] and g[1] == [] and g[2] == g[0],
   f"xcall: no direct caller blocks {g[0]}; listed under edge: passes {g[1]}; listed above edge: still blocks {g[2]}")
g = x(NEAR), x(NEAR, "f 1 # r\n"), x(NEAR, "f 2 # r\n"), x(NEAR, "f 2\n")
ck(g[0] == ["near32 f (2) not in builds/llvm_near32.txt"] and g[1] == ["near32 f: 2 sites, listed 1"] and g[2] == []
   and g[3] == ["bad builds/llvm_near32.txt line 'f 2'", "near32 f (2) not in builds/llvm_near32.txt"],
   f"xcall: near32 not listed {g[0]}; one more than listed {g[1]}; at its count {g[2]}; no reason {g[3]}")
F5, CF = [NOP] * 5, ("c", [NOP] * 5 + ["call f", RET])
IN_HEAD = asm(("f", F5 + ["call k", MUL] + F5 + [RET]), ("k", [NOP, LD16, RET]), CF)
IN_HEAD5 = asm(("f", F5 + ["call k", MUL] + F5 + [RET]), ("k", [LD16, NOP, NOP, NOP, RET]), CF)
IN_TAIL = asm(("f", F5 + [MUL, "call k"] + F5 + [RET]), ("k", [LD16, RET]), CF)
IN_TAIL5 = asm(("f", F5 + [MUL, "call k"] + F5 + [RET]), ("k", [NOP, NOP, NOP, NOP, LD16, RET]), CF)
IN_IND = asm(("f", F5 + [MUL, "call r3"] + F5 + [RET]), CF)
g = [x(d) for d in (IN_HEAD, IN_HEAD5, IN_TAIL, IN_TAIL5, IN_IND)]
ck(g[0] == ["XHIT f@200000e"] and g[1] == [] and g[2] == ["XHIT f@200000a"] and g[3] == []
   and g[4] == ["open edge site in f (1) not listed under edge:"],
   f"xcall: a call in the window: the callee's 16-bit load 2 before (via its rts) {g[0]}, 5 before {g[1]}; its first "
   f"instruction after {g[2]}, 5 after {g[3]}; an indirect call after the multiply: open {g[4]}")
lst = (Path(__file__).resolve().parents[2] / "builds" / "llvm_near32.txt").read_text()
near, edge, bad = build.mul64_list(lst)
ck(near == {"SBC_FastIDCT8": 4, "arp_real": 2, "arp_sched": 3, "muladd": 1, "seq_advance": 1, "EncPacking": 1}
   and edge == {} and bad == [], f"builds/llvm_near32.txt: {near}, edge {edge}, bad {bad}")

# (up U12e) the torture kernels' exemption: exact names, an XY_SELFTEST build only
def xs(dis, lst="", words=()):
    return build.mul64_hits(dis, xcall=True, words=words, near32=lst, selftest=True)


def kern(name, body, helper=None):
    fns = ([(helper, [MUL, RET])] if helper else []) + [(name, body), ("c", [NOP] * 5 + [f"call {name}", RET])]
    return asm(*fns)


KHIT = kern("selftest_mul_k0", F5 + [LD16, MUL, LD16] + F5 + [RET])
KXH1 = kern("selftest_mul_k1", F5 + [LD16, "call selftest_mul_h1"] + F5 + [RET], "selftest_mul_h1")
KXH2 = kern("selftest_mul_k2", F5 + ["call selftest_mul_h2", NOP, LD16] + F5 + [RET], "selftest_mul_h2")
KN32 = kern("selftest_mul_k3", F5 + [LD32, MUL, LD32] + F5 + [RET])
g = [(x(d, lst), xs(d, lst)) for d in (KHIT, KXH1, KXH2, KN32)]
ck(all(a and b == [] for a, b in g) and g[0][0][0].startswith("HIT selftest_mul_k0@")
   and g[1][0][0].startswith("XHIT selftest_mul_h1@") and g[2][0][0].startswith("XHIT selftest_mul_h2@")
   and g[3][0] == ["near32 selftest_mul_k3 (1) not in builds/llvm_near32.txt"],
   f"xcall: the torture kernels' sites block without selftest ({[a for a, _ in g]}) and pass with it ({[b for _, b in g]})")
# (up U12e fix, review I2) k5 / k6, k0's direction-only controls: HITs, exempt the same way
KB = kern("selftest_mul_k5", F5 + [LD16, MUL] + F5 + [RET])
KA = kern("selftest_mul_k6", F5 + [MUL, LD16] + F5 + [RET])
g = [(x(d, lst), xs(d, lst)) for d in (KB, KA)]
ck(all(a and b == [] for a, b in g) and g[0][0][0].startswith("HIT selftest_mul_k5@")
   and g[1][0][0].startswith("HIT selftest_mul_k6@"),
   f"xcall: the direction controls k5 / k6 block without selftest and pass with it ({g})")
near_names = ["selftest_mul_k7", "selftest_mul_k9", "selftest_mul_k0x", "xselftest_mul_k0", "selftest_mul_h3",
              "selftest_mul_h1_", "selftest_mul_k", "selftest_mul_kk0", "selftest_mul_k5a", "selftest_mul_k56"]
g = [xs(kern(n, F5 + [LD16, MUL] + F5 + [RET]), lst) for n in near_names]
ck(all(len(b) == 1 and b[0].startswith(f"HIT {n}@") for n, b in zip(near_names, g)),
   f"xcall selftest: a name near the kernels' still blocks: {g}")
g = [(x(d, lst), xs(d, lst)) for d in (TOY, XHIT, NEAR)]
ck(all(a and a == b for a, b in g) and "HIT divk@200010a" in g[0][1] and g[1][1] == ["XHIT h@2000002"]
   and g[2][1] == ["near32 f (2) not in builds/llvm_near32.txt"],
   f"xcall selftest: any other function's HIT, XHIT and near32 block as without it: {[b for _, b in g]}")
MIX = asm(("selftest_mul_k0", F5 + [LD16, MUL] + F5 + [RET]), ("f", F5 + [LD16, MUL] + F5 + [RET]),
          ("c", [NOP] * 5 + ["call selftest_mul_k0", "call f", RET]))
g = x(MIX, lst), xs(MIX, lst)
ck(len(g[0]) == 2 and g[1] == ["HIT f@" + g[0][1].split("@")[1]] and g[0][0].startswith("HIT selftest_mul_k0@"),
   f"xcall selftest: a kernel and another function: only the other blocks: {g}")
ck(build.mul64_hits(KHIT, selftest=True) == [] and build.mul64_hits(KHIT) == ["selftest_mul_k0"],
   f"mul64_hits (no xcall) selftest: the kernel's HIT exempt: {build.mul64_hits(KHIT, selftest=True)}")
ck([build.mmio_asm_ok(Path(f)) for f in ("selftest_mul.c", "selftest.c", "dsp/selftest_mul.c", "selftest_mul.h",
                                          "app.c")] == [True, False, False, False, False],
   "mmio_check: inline assembly allowed in app/selftest_mul.c alone")

old = os.environ.pop("FM1B_LLVM_PKG", None)
LN, IN = build.LOADER_NOT_CHECKED, build.IR_NOT_CHECKED
listed = lst.replace("muladd 1", "f 2 # a fixture\nmuladd 1")
CLEAN = "clean:\n 2000000:    00 00             \tr0 = r0\n"
try:
    r1 = build.llvm_pkg_refusal(CLEAN, loader=None, ir=None)
    r1r = build.llvm_pkg_refusal(CLEAN, loader=None, ir=None, release=True)
    os.environ["FM1B_LLVM_PKG"] = "1"
    r2 = build.llvm_pkg_refusal(TOY, loader=None, ir=None)
    r3 = build.llvm_pkg_refusal(EDGE, (), "", loader=None, ir=None)
    r3d = build.llvm_pkg_refusal(EDGE, (), "")
    r3l = build.llvm_pkg_refusal(EDGE, (), "", loader="the update loader: ota.bin x differs", ir=None)
    r3i = build.llvm_pkg_refusal(EDGE, (), "", loader=None, ir="cpu396_ir_check FAILED on unity.ll: FAIL x")
    r4 = build.llvm_pkg_refusal(NEAR, (), "", loader=None, ir=None)
    r5 = build.llvm_pkg_refusal(NEAR, (), listed, loader=None, ir=None)
    r5d = build.llvm_pkg_refusal(NEAR, (), listed)
    r5g = build.llvm_pkg_refusal(NEAR, (), listed, loader=None, ir=None, gate=["XHIT f@1"])
    os.environ.pop("FM1B_LLVM_PKG", None)
    r2r = build.llvm_pkg_refusal(TOY, loader=None, ir=None, release=True)
    r3r = build.llvm_pkg_refusal(EDGE, (), "", loader="the update loader: x", ir="cpu396_ir_check FAILED: y", release=True)
finally:
    os.environ.pop("FM1B_LLVM_PKG", None)
    if old is not None:
        os.environ["FM1B_LLVM_PKG"] = old
ck(r2r is not None and "HIT divk" in r2r and "FM1B_LLVM_PKG" not in r2r,
   f"llvm_pkg_refusal under --release: the gate still applies (a HIT refuses): {r2r!r}")
ck(r3r == "the update loader: x; cpu396_ir_check FAILED: y",
   f"llvm_pkg_refusal under --release: the loader and IR checks still apply: {r3r!r}")
ck(r1 is not None and r1.startswith("FM1B_LLVM_PKG=1 not set") and 'no toolchain = "llvm"' in r1,
   f"llvm_pkg_refusal without FM1B_LLVM_PKG or the manifest's key (a dev build): {r1!r}")
ck(r1r is None, f"llvm_pkg_refusal without it under --release (the manifest's key is that opt-in), all passing: {r1r!r}")
ck(r2 is not None and "HIT divk" in r2 and LN not in r2, f"llvm_pkg_refusal with it and a hit: {r2!r}")
ck(r3 is None, f"llvm_pkg_refusal with it, the gate, the loader twin and the IR check passing: a package (up U12c "
   f"lifts LLVM_LOADER_REFUSAL): {r3!r}")
ck(r3d == f"{LN}; {IN}", f"llvm_pkg_refusal, the gate passing, the loader and IR checks not run (fail closed): {r3d!r}")
ck(r3l == "the update loader: ota.bin x differs", f"llvm_pkg_refusal, the loader twin differing: {r3l!r}")
ck(r3i == "cpu396_ir_check FAILED on unity.ll: FAIL x", f"llvm_pkg_refusal, the IR check failing: {r3i!r}")
ck(r4 is not None and "near32 f (2)" in r4, f"llvm_pkg_refusal with it, near32 sites not listed: {r4!r}")
ck(r5 is None, f"llvm_pkg_refusal with it, the same sites listed, loader and IR passing: a package: {r5!r}")
ck(r5d == f"{LN}; {IN}", f"llvm_pkg_refusal, the same sites listed, loader and IR not run: {r5d!r}")
ck(r5g is not None and "XHIT f@1" in r5g, f"llvm_pkg_refusal takes the caller's gate result: {r5g!r}")
ck(not hasattr(build, "LLVM_LOADER_REFUSAL"), "LLVM_LOADER_REFUSAL is gone (up U12c)")

# (up U14L) the manifest's own toolchain = "llvm" is a dev build's opt-in; the checks stay blocking
old = os.environ.pop("FM1B_LLVM_PKG", None)
try:
    k1 = build.llvm_pkg_refusal(CLEAN, loader=None, ir=None, keyed=True)
    k2 = build.llvm_pkg_refusal(TOY, loader=None, ir=None, keyed=True)
    k3 = build.llvm_pkg_refusal(CLEAN, keyed=True)
    k4 = build.llvm_pkg_refusal(CLEAN, loader="the update loader: ota.bin x differs", ir=None, keyed=True)
    k5 = build.llvm_pkg_refusal(CLEAN, loader=None, ir="cpu396_ir_check FAILED on unity.ll: FAIL x", keyed=True)
    k6 = build.llvm_pkg_refusal(NEAR, (), "", loader=None, ir=None, keyed=True)
    os.environ["FM1B_LLVM_PKG"] = "0"
    k7 = build.llvm_pkg_refusal(CLEAN, loader=None, ir=None, keyed=True)
    k8 = build.llvm_pkg_refusal(CLEAN, loader=None, ir=None, keyed=True, release=True)
    os.environ["FM1B_LLVM_PKG"] = "1"
    k9 = build.llvm_pkg_refusal(CLEAN, loader=None, ir=None)
finally:
    os.environ.pop("FM1B_LLVM_PKG", None)
    if old is not None:
        os.environ["FM1B_LLVM_PKG"] = old
ck(k1 is None, f"llvm_pkg_refusal keyed (the manifest's key), all passing, no FM1B_LLVM_PKG: a package: {k1!r}")
ck(k2 is not None and "HIT divk" in k2 and "FM1B_LLVM_PKG" not in k2, f"llvm_pkg_refusal keyed with a HIT: {k2!r}")
ck(k3 == f"{LN}; {IN}", f"llvm_pkg_refusal keyed, the loader and IR checks not run (fail closed): {k3!r}")
ck(k4 == "the update loader: ota.bin x differs", f"llvm_pkg_refusal keyed, the twin differing: {k4!r}")
ck(k5 == "cpu396_ir_check FAILED on unity.ll: FAIL x", f"llvm_pkg_refusal keyed, the IR check failing: {k5!r}")
ck(k6 is not None and "near32 f (2)" in k6, f"llvm_pkg_refusal keyed, near32 sites not listed: {k6!r}")
ck(k7 == "FM1B_LLVM_PKG=0", f"llvm_pkg_refusal keyed with FM1B_LLVM_PKG=0 (build_matrix's LLVM column): {k7!r}")
ck(k8 is None, f"llvm_pkg_refusal keyed --release with FM1B_LLVM_PKG=0 (a release's opt-in is the key): {k8!r}")
ck(k9 is None, f"llvm_pkg_refusal FM1B_LLVM_PKG=1 without the key (as before): {k9!r}")

# (up U12c) loader_twin_refusal: the update loader against a JieLi twin's, byte for byte
with tempfile.TemporaryDirectory() as d:
    own, twin = Path(d, "own"), Path(d, "twin")
    for p in (own, twin):
        p.mkdir()
        (p / "loader.bin").write_bytes(bytes(range(256)) * 4)
        (p / "ota.bin").write_bytes(bytes(range(255, -1, -1)) * 4)
    t = [build.loader_twin_refusal(own, twin), build.loader_twin_refusal(own, None), build.loader_twin_refusal(own, own)]
    b = bytearray((twin / "ota.bin").read_bytes())
    b[517] ^= 1
    (twin / "ota.bin").write_bytes(bytes(b))
    t.append(build.loader_twin_refusal(own, twin))
    (twin / "ota.bin").write_bytes((own / "ota.bin").read_bytes())
    b = bytearray((own / "loader.bin").read_bytes())
    b[0] ^= 0x80
    (own / "loader.bin").write_bytes(bytes(b))
    t.append(build.loader_twin_refusal(own, twin))
    (own / "loader.bin").write_bytes((twin / "loader.bin").read_bytes())
    (twin / "ota.bin").unlink()
    t.append(build.loader_twin_refusal(own, twin))
ck(t[0] is None, f"loader_twin_refusal: identical loader.bin and ota.bin pass: {t[0]!r}")
ck(t[1] is not None and "no JieLi twin" in t[1], f"loader_twin_refusal: no twin refuses: {t[1]!r}")
ck(t[2] is not None and "own loader/" in t[2], f"loader_twin_refusal: its own directory as the twin refuses: {t[2]!r}")
ck(t[3] is not None and "ota.bin" in t[3] and "differs" in t[3] and "loader.bin" not in t[3],
   f"loader_twin_refusal: one byte of ota.bin changed refuses: {t[3]!r}")
ck(t[4] is not None and "loader.bin" in t[4] and "differs" in t[4], f"loader_twin_refusal: loader.bin changed: {t[4]!r}")
ck(t[5] is not None and "no ota.bin" in t[5], f"loader_twin_refusal: the twin without ota.bin refuses: {t[5]!r}")

# (up U12c) ir_check_refusal: the tree's cpu396_ir_check.py on a unity.ll (the clang 23 extract as the IR)
HOST = Path(__file__).resolve().parent
CHK, X23 = HOST / "cpu396_ir_check.py", HOST / "data" / "cpu396_clang23.ll"
with tempfile.TemporaryDirectory() as d:
    ung = Path(d, "unity.ll")
    ung.write_text(X23.read_text().replace("  %78 = icmp eq i32 %77, 8740884\n  br i1 %78, label %79, label %82\n",
                                           "  br label %79\n"))
    i = [build.ir_check_refusal(X23, CHK, True), build.ir_check_refusal(ung, CHK, True),
         build.ir_check_refusal(X23, CHK, False), build.ir_check_refusal(X23, Path(d, "none.py"), True),
         build.ir_check_refusal(Path(d, "none.ll"), CHK, True)]
ck(i[0] is None, f"ir_check_refusal: clang 23's DH+song IR (extract) passes the full check: {i[0]!r}")
ck(i[1] is not None and "FAILED" in i[1] and "without the Puya gate" in i[1],
   f"ir_check_refusal: the same with the Puya gate removed refuses: {i[1]!r}")
ck(i[2] is not None and "--no-raise FAILED" in i[2], f"ir_check_refusal: a raise in a 360 build refuses: {i[2]!r}")
ck(i[3] is not None and i[3].startswith("no ") and "none.py" in i[3] and i[4] is not None and i[4].startswith("no ")
   and "none.ll" in i[4],
   f"ir_check_refusal: no checker, no IR refuse: {i[3]!r}, {i[4]!r}")

# (up U12c) build_loader is JieLi's under toolchain = "llvm": tc's jieli override, on every command of it
import inspect  # noqa: E402
import subprocess  # noqa: E402
src = inspect.getsource(build.build_loader)
ck(src.count("jieli=True") == 3 and "open_dis" not in src,
   f"build_loader: its 3 tool calls (compile, link, dump) with jieli=True, no open_dis: {src.count('jieli=True')}")
with tempfile.TemporaryDirectory() as d:
    jl, op = Path(d, "jieli"), Path(d, "open")
    for f in (jl / "pi32v2" / "bin" / "clang", jl / "common" / "bin" / "objdump", op / "clang", op / "ld.lld"):
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("")
    seen, real = [], build.subprocess.run
    saved = {k: os.environ.get(k) for k in ("JIELI_TOOLCHAIN", "FM1B_OPEN_TC", "JIELI_DOCKER")}
    so = (build.OPEN, build.ROOT)
    try:
        os.environ.update(JIELI_TOOLCHAIN=str(jl), FM1B_OPEN_TC=str(op), JIELI_DOCKER="0")
        build.OPEN, build.ROOT = True, Path(d)
        build.subprocess.run = lambda cmd, **k: (seen.append(cmd), subprocess.CompletedProcess(cmd, 0, "", ""))[1]
        build.tc("cc", "-c", "x.c", jieli=True)
        build.tc("common/bin/objdump", "-d", "x.elf", jieli=True)
        build.tc("cc", "-c", "x.c")
        build.tc_all(("cc", "-c", "y.c"), jieli=True)
    finally:
        build.subprocess.run = real
        build.OPEN, build.ROOT = so
        for k, v in saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
ck(len(seen) == 4 and seen[0][0] == str(jl.resolve() / "pi32v2" / "bin" / "clang") and seen[0][1:3] == ["-target", "pi32v2"]
   and seen[1][0] == str(jl.resolve() / "common" / "bin" / "objdump") and seen[2][0] == str(op.resolve() / "clang")
   and seen[3][0] == str(jl.resolve() / "pi32v2" / "bin" / "clang"),
   f"tc under OPEN: jieli=True runs JieLi's clang / objdump (tc_all too), without it the open clang: "
   f"{[c[0] for c in seen]}")

# (up U12c) build.py --release under toolchain = "llvm": refused before anything is built without the manifest's own
# key, without final_os, with another clang
with tempfile.TemporaryDirectory() as d:
    app = Path(d, "app")
    app.mkdir()
    (app / "fm1.toml").write_text('name = "t"\n')
    fake = Path(d, "tc")
    fake.mkdir()
    (fake / "clang").write_text("#!/bin/sh\necho 'clang version 22.1.0 (elsewhere)'\n")
    (fake / "clang").chmod(0o755)
    (fake / "ld.lld").write_text("")
    mfs = {"nokey": 'final_os = ["seq/seq.c"]\n', "nofinal": 'toolchain = "llvm"\n',
           "oldclang": 'toolchain = "llvm"\nfinal_os = ["seq/seq.c"]\n',
           "llvmfinal": 'toolchain = "llvm"\nllvm_final_os = ["seq/seq.c"]\n'}
    rel = {}
    for k, body in mfs.items():
        Path(d, k + ".toml").write_text(body)
        env = {kk: vv for kk, vv in os.environ.items() if kk not in ("FM1B_TOOLCHAIN", "FM1B_OPEN_TC")}
        env.update(FM1B_OPEN_TC=str(fake), **({"FM1B_TOOLCHAIN": "llvm"} if k == "nokey" else {}))
        p = subprocess.run([sys.executable, str(Path(build.__file__)), str(app), "--release", "1.0",
                            "--manifest", str(Path(d, k + ".toml"))], capture_output=True, text=True, env=env, timeout=60)
        rel[k] = (p.returncode, (p.stdout + p.stderr).strip()[-220:])
ck(rel["nokey"][0] != 0 and 'toolchain = "llvm" in its own manifest' in rel["nokey"][1],
   f"build.py --release, FM1B_TOOLCHAIN=llvm and no manifest key: refused, naming the key: {rel['nokey']}")
ck(rel["nofinal"][0] != 0 and "needs final_os" in rel["nofinal"][1],
   f"build.py --release, the key and no final_os: refused: {rel['nofinal']}")
ck(rel["oldclang"][0] != 0 and "clang version 23.1.6" in rel["oldclang"][1] and "22.1.0" in rel["oldclang"][1],
   f"build.py --release, the key and final_os, another clang: refused: {rel['oldclang']}")
ck(rel["llvmfinal"][0] != 0 and "needs final_os" not in rel["llvmfinal"][1] and "22.1.0" in rel["llvmfinal"][1],
   f"build.py --release, the key and llvm_final_os (no final_os): past the final_os check, refused on the clang (up "
   f"U14L): {rel['llvmfinal']}")

# (tools/llvm_trial.sh, up U12c: --pkg no longer refused; it builds the JieLi twin and passes its loader/; never under
# flash-tools, and no clang stops it before anything is made)
trial = Path(__file__).resolve().parents[2] / "tools" / "llvm_trial.sh"
tt = trial.read_text()
with tempfile.TemporaryDirectory() as d:
    outs = []
    env = {**os.environ, "FM1B_OPEN_TC": f"{d}/no_tc"}
    for args in (["--pkg", f"{d}/w"], ["--rev", "HEAD", "--pkg", f"{d}/w"], ["--pkg", f"{d}/flash-tools/w"],
                 ["--pkg", f"{d}/Flash-Tools/w"]):
        p = subprocess.run(["bash", str(trial)] + args, capture_output=True, text=True, timeout=60, env=env)
        outs.append((p.returncode, "no clang in FM1B_OPEN_TC" in p.stdout, "under flash-tools" in p.stdout,
                     "refused until U12c" in p.stdout, Path(d, "w").exists() or Path(d, "flash-tools").exists()
                     or Path(d, "Flash-Tools").exists()))
ck(outs[:2] == [(2, True, False, False, False)] * 2 and outs[2] == (2, False, True, False, False) == outs[3],
   f"tools/llvm_trial.sh --pkg: not refused for U12c any more; no clang: exit 2, nothing made; flash-tools (Flash-Tools "
   f"too, up U12c fix m2): exit 2: {outs}")
ck("refused until U12c" not in tt and "    export FM1B_LOADER_TWIN=$T/app/build/loader\n" in tt
   and "(cd \"$T\" && FM1B_TOOLCHAIN=jieli sh build.sh --manifest $MF)" in tt,
   "tools/llvm_trial.sh --pkg builds the JieLi twin (FM1B_TOOLCHAIN=jieli) and gives build.py its loader/ "
   "(FM1B_LOADER_TWIN)")

# (up U12c) tests/run_tests.sh LOOM_TESTS=ir, build_matrix --toolchain llvm's IR step: the cpu396 steps alone, on a
# tree holding only what they read (run_tests.sh, the checker and its data); the clang 23 extract as the build's
# unity.ll under a cpu_clock = 396 manifest passes; its Puya gate removed fails
REPO = Path(__file__).resolve().parents[2]
irm = []
with tempfile.TemporaryDirectory() as d:
    for f in ("tests/run_tests.sh", "tests/host/cpu396_ir_check.py", "tests/host/data/cpu396_clang23.ll"):
        Path(d, f).parent.mkdir(parents=True, exist_ok=True)
        Path(d, f).write_bytes((REPO / f).read_bytes())
    Path(d, "app", "build").mkdir(parents=True)
    Path(d, "m.toml").write_text("cpu_clock = 396\n")
    for ir in (X23.read_text(), Path(d, "tests/host/data/cpu396_clang23.ll").read_text().replace(
            "  %78 = icmp eq i32 %77, 8740884\n  br i1 %78, label %79, label %82\n", "  br label %79\n")):
        Path(d, "app", "build", "unity.ll").write_text(ir)
        p = subprocess.run(["sh", "tests/run_tests.sh"], cwd=d, capture_output=True, text=True, timeout=120,
                           env={**os.environ, "LOOM_TESTS": "ir", "LOOM_MANIFEST": "m.toml", "PYTHON": sys.executable})
        irm.append((p.returncode, [ln.split()[:2] for ln in p.stdout.splitlines() if ln.startswith(("  ok", "  FAIL", "  skip"))]))
ck(irm[0] == (0, [["ok", "cpu396-ir-selftest"], ["ok", "cpu396-ir"]]) and irm[1][0] == 1
   and irm[1][1] == [["ok", "cpu396-ir-selftest"], ["FAIL", "cpu396-ir"]],
   f"run_tests.sh LOOM_TESTS=ir: the cpu396 steps alone, the clang 23 IR passing, its gate removed failing: {irm}")

# (up U12c fix, review I1) llvm_package_gate: main's package step under toolchain = "llvm" on a temporary app (its
# loader/, a JieLi twin, the tree's checker, the clang 23 extract as unity.ll), the ELF's words stubbed
import contextlib  # noqa: E402
import io  # noqa: E402
import shutil  # noqa: E402
import stack_depth  # noqa: E402
pg = {}
saved = (build.APP, build.OUT, build.LDR, build.CONF, getattr(build, "NAME", None), stack_depth.elf_words,
         {k: os.environ.get(k) for k in ("FM1B_LOADER_TWIN", "FM1B_LLVM_PKG", "XY_SELFTEST")}, build.MF_LLVM)
with tempfile.TemporaryDirectory() as d:
    app = Path(d, "app")
    out, twin = app / "build", Path(d, "twin")
    for p in (out / "loader", twin):
        p.mkdir(parents=True)
        (p / "loader.bin").write_bytes(bytes(range(256)) * 4)
        (p / "ota.bin").write_bytes(bytes(range(255, -1, -1)) * 4)
    Path(d, "tests", "host").mkdir(parents=True)
    shutil.copy(CHK, Path(d, "tests", "host", "cpu396_ir_check.py"))
    (out / "unity.ll").write_text(X23.read_text())
    good_conf = {"cpu_clock": 396, "ir_pass": "tools/size_fns.py"}

    def pkg_gate(key, dis=CLEAN, name="t.fwsc", release=None, conf=good_conf, tw=str(twin), plant=()):
        build.APP, build.OUT, build.LDR, build.CONF, build.NAME = app, out, out / "loader", dict(conf), "t"
        stack_depth.elf_words = lambda p: set()
        if tw is None:
            os.environ.pop("FM1B_LOADER_TWIN", None)
        else:
            os.environ["FM1B_LOADER_TWIN"] = tw
        for f in plant:
            (out / f).write_bytes(b"an earlier build's package")
        so = io.StringIO()
        try:
            with contextlib.redirect_stdout(so):
                r = build.llvm_package_gate(dis, name, release)
        except SystemExit as e:
            r = ("exit", str(e.code))
        pg[key] = (r, so.getvalue(), sorted(f.name for f in out.glob("*.fwsc")))
        for f in out.glob("*.fwsc"):
            f.unlink()

    try:
        os.environ["FM1B_LLVM_PKG"] = "1"
        pkg_gate("ok", plant=("t.fwsc",))
        b = bytearray((twin / "ota.bin").read_bytes())
        b[517] ^= 1
        (twin / "ota.bin").write_bytes(bytes(b))
        pkg_gate("twin")
        pkg_gate("rel_twin", name="t-1.0.fwsc", release="1.0", plant=("t-1.0.fwsc", "t-1.0-llvm.fwsc"))
        (twin / "ota.bin").write_bytes((out / "loader" / "ota.bin").read_bytes())
        (out / "unity.ll").write_text(X23.read_text().replace(
            "  %78 = icmp eq i32 %77, 8740884\n  br i1 %78, label %79, label %82\n", "  br label %79\n"))
        pkg_gate("ir")
        pkg_gate("rel_ir", name="t-1.0.fwsc", release="1.0")
        (out / "unity.ll").write_text(X23.read_text())
        pkg_gate("hit", dis=TOY)
        pkg_gate("notwin", tw=None)
        pkg_gate("nopass", conf={"cpu_clock": 396})
        os.environ.pop("FM1B_LLVM_PKG", None)
        pkg_gate("dev_no_optin")
        pkg_gate("rel_ok", name="t-1.0.fwsc", release="1.0", plant=("t-1.0.fwsc",))
        os.environ["FM1B_LLVM_PKG"] = "1"      # (up U12e: the torture kernels, with XY_SELFTEST=1 and without)
        os.environ.pop("XY_SELFTEST", None)
        pkg_gate("khit", dis=KHIT)
        os.environ["XY_SELFTEST"] = "1"
        pkg_gate("khit_st", dis=KHIT)
        pkg_gate("hit_st", dis=TOY)
        os.environ.pop("XY_SELFTEST", None)
        os.environ.pop("FM1B_LLVM_PKG", None)
        build.MF_LLVM = True                   # (up U14L: the manifest's key, no FM1B_LLVM_PKG)
        pkg_gate("k_ok", plant=("t.fwsc",))
        pkg_gate("k_hit", dis=TOY)
        pkg_gate("k_notwin", tw=None)
        pkg_gate("k_nopass", conf={"cpu_clock": 396})
        b = bytearray((twin / "ota.bin").read_bytes())
        b[517] ^= 1
        (twin / "ota.bin").write_bytes(bytes(b))
        pkg_gate("k_twin")
        pkg_gate("k_rel_twin", name="t-1.0.fwsc", release="1.0", plant=("t-1.0-llvm.fwsc",))
        (twin / "ota.bin").write_bytes((out / "loader" / "ota.bin").read_bytes())
        (out / "unity.ll").write_text(X23.read_text().replace(
            "  %78 = icmp eq i32 %77, 8740884\n  br i1 %78, label %79, label %82\n", "  br label %79\n"))
        pkg_gate("k_ir")
        (out / "unity.ll").write_text(X23.read_text())
        os.environ["FM1B_LLVM_PKG"] = "0"
        pkg_gate("k_off")
        os.environ.pop("FM1B_LLVM_PKG", None)
        build.MF_LLVM = False
        pkg_gate("k_unkeyed")
    finally:
        build.MF_LLVM = saved[7]
        build.APP, build.OUT, build.LDR, build.CONF, build.NAME, stack_depth.elf_words = saved[:6]
        for k, v in saved[6].items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v


def lines(k):
    return {ln.split(":")[0][len("llvm-check "):]: ln for ln in pg[k][1].splitlines() if ln.startswith("llvm-check ")}


ck(pg["ok"][0] == (None, "t-llvm.fwsc") and pg["ok"][2] == []
   and lines("ok")["mul64"].startswith("llvm-check mul64: pass")
   and lines("ok")["loader"].startswith("llvm-check loader: identical to the JieLi twin")
   and lines("ok")["ir"].startswith("llvm-check ir: ok (cpu396_ir_check on unity.ll)"),
   f"llvm_package_gate: all passing: a package named t-llvm.fwsc, the stale t.fwsc removed, three passing lines: "
   f"{pg['ok'][0]}, left {pg['ok'][2]}, {sorted(lines('ok'))}")
ck(pg["twin"][0][0] is not None and "ota.bin" in pg["twin"][0][0] and "differs" in pg["twin"][0][0]
   and pg["twin"][0][1] == "t-llvm.fwsc" and lines("twin")["loader"].startswith("llvm-check loader: REFUSED: ")
   and lines("twin")["ir"].startswith("llvm-check ir: ok"),
   f"llvm_package_gate: a twin with one ota.bin byte changed refuses, its line REFUSED: {pg['twin'][0]}")
ck(pg["rel_twin"][0][0] == "exit" and "LLVM release 1.0: no package" in pg["rel_twin"][0][1]
   and "ota.bin" in pg["rel_twin"][0][1] and pg["rel_twin"][2] == [],
   f"llvm_package_gate --release, the twin differing: exits, no package left (t-1.0.fwsc and t-1.0-llvm.fwsc "
   f"removed): {pg['rel_twin'][0]}, left {pg['rel_twin'][2]}")
ck(pg["ir"][0][0] is not None and "cpu396_ir_check FAILED" in pg["ir"][0][0]
   and lines("ir")["ir"].startswith("llvm-check ir: FAILED: ") and lines("ir")["loader"].startswith(
       "llvm-check loader: identical"),
   f"llvm_package_gate: the Puya gate removed from unity.ll refuses, its line FAILED: {pg['ir'][0]}")
ck(pg["rel_ir"][0][0] == "exit" and "cpu396_ir_check FAILED" in pg["rel_ir"][0][1],
   f"llvm_package_gate --release, the IR check failing: exits: {pg['rel_ir'][0]}")
ck(pg["hit"][0][0] is not None and "HIT divk" in pg["hit"][0][0] and lines("hit")["mul64"].startswith(
   "llvm-check mul64: BLOCKED: "), f"llvm_package_gate: a HIT refuses, its line BLOCKED: {pg['hit'][0]}")
ck(pg["notwin"][0][0] is not None and "no JieLi twin" in pg["notwin"][0][0]
   and "twin -)" in lines("notwin")["loader"], f"llvm_package_gate: no FM1B_LOADER_TWIN refuses: {pg['notwin'][0]}")
ck(pg["nopass"][0][0] is not None and "no ir_pass" in pg["nopass"][0][0]
   and lines("nopass")["ir"].startswith("llvm-check ir: FAILED: no ir_pass"),
   f"llvm_package_gate: no ir_pass refuses though a unity.ll is there (an earlier build's; m3): {pg['nopass'][0]}")
ck(pg["dev_no_optin"][0][0].startswith("FM1B_LLVM_PKG=1 not set") and pg["dev_no_optin"][0][1] == "t-llvm.fwsc",
   f"llvm_package_gate: a dev build without FM1B_LLVM_PKG=1 refuses: {pg['dev_no_optin'][0]}")
ck(pg["rel_ok"][0] == (None, "t-1.0-llvm.fwsc") and pg["rel_ok"][2] == [],
   f"llvm_package_gate --release, all passing (no FM1B_LLVM_PKG needed): its name t-1.0-llvm.fwsc, the JieLi-named "
   f"one removed: {pg['rel_ok'][0]}, left {pg['rel_ok'][2]}")
ck(pg["khit"][0][0] is not None and "HIT selftest_mul_k0" in pg["khit"][0][0]
   and lines("khit")["mul64"].startswith("llvm-check mul64: BLOCKED: "),
   f"llvm_package_gate: a torture kernel's HIT without XY_SELFTEST refuses: {pg['khit'][0]}")
ck(pg["khit_st"][0] == (None, "t-llvm.fwsc") and lines("khit_st")["mul64"].startswith("llvm-check mul64: pass")
   and "1 site of the self-test's torture kernels exempt" in lines("khit_st")["mul64"],
   f"llvm_package_gate: the same with XY_SELFTEST=1: a package, the exemption said: {lines('khit_st')['mul64']}")
ck(pg["hit_st"][0][0] is not None and "HIT divk" in pg["hit_st"][0][0],
   f"llvm_package_gate: another function's HIT with XY_SELFTEST=1 still refuses: {pg['hit_st'][0]}")
msrc = inspect.getsource(build.main)
ck(msrc.count("llvm_package_gate(") == 1 and "        why, name = llvm_package_gate(dis, name, RELEASE)" in msrc
   and "    if why:\n        (OUT / name).unlink(missing_ok=True)" in msrc and "        pkg = None\n" in msrc,
   "build.main: under OPEN its package step is llvm_package_gate's (why, name), and a reason writes no package")
ck(build.llvm_tc_refusal("clang version 23.1.6 (https://github.com/jvitkauskas/pi32v2-llvm "
                         "ecf4f2342f853ba6e18b22ea1ea50720a9b491eb)") is None
   and "23.1.6-2" in (build.llvm_tc_refusal("clang version 23.1.6 (https://example.org/pi32v2-llvm 0123456789ab)") or "")
   and "22.1.0" in (build.llvm_tc_refusal("clang version 22.1.0 (elsewhere)") or ""),
   "llvm_tc_refusal (m1): 23.1.6-2's line passes; 23.1.6 of another source commit and 22.1 refused")
with tempfile.TemporaryDirectory() as d:
    Path(d, "app").mkdir()
    Path(d, "app", "fm1.toml").write_text('name = "t"\n')
    Path(d, "tc").mkdir()
    Path(d, "tc", "clang").write_text("#!/bin/sh\necho 'clang version 23.1.6 (x)'\n")
    Path(d, "tc", "clang").chmod(0o755)
    Path(d, "tc", "ld.lld").write_text("")
    env = {**os.environ, "FM1B_TOOLCHAIN": "llvm", "FM1B_OPEN_TC": str(Path(d, "tc")),
           "JIELI_TOOLCHAIN": str(Path(d, "none")), "JIELI_DOCKER": "0"}
    p = subprocess.run([sys.executable, str(Path(build.__file__)), str(Path(d, "app"))], capture_output=True, text=True,
                       env=env, timeout=60)
ck(p.returncode != 0 and "still builds the update loader with JieLi's toolchain" in p.stdout + p.stderr,
   f"build.py under toolchain = \"llvm\" without JIELI_TOOLCHAIN: stopped before building, saying why: "
   f"{p.returncode} {(p.stdout + p.stderr).strip()[-160:]!r}")
# llvm_trial.sh's own loader compare (its function, run alone) and the call that exits 5
fn = re.search(r"^same_loader\(\) \{.*?^\}\n", tt, re.M | re.S)
sl = []
with tempfile.TemporaryDirectory() as d:
    a, b = Path(d, "a"), Path(d, "b")
    for p in (a, b):
        p.mkdir()
        (p / "loader.bin").write_bytes(b"L" * 64)
        (p / "ota.bin").write_bytes(b"O" * 64)

    def same():
        return subprocess.run(["bash", "-c", (fn.group(0) if fn else "") + f'same_loader "{a}" "{b}"'],
                              capture_output=True, text=True, timeout=30).returncode
    sl.append(same())
    (b / "ota.bin").write_bytes(b"O" * 63 + b"P")
    sl.append(same())
    (b / "ota.bin").write_bytes(b"O" * 64)
    (a / "loader.bin").unlink()
    sl.append(same())
    (a / "loader.bin").write_bytes(b"L" * 64)
    (b / "ota.bin").unlink()
    sl.append(same())
    (a / "ota.bin").unlink()
    sl.append(same())
ck(fn is not None and sl[0] == 0 and all(x != 0 for x in sl[1:]),
   f"llvm_trial.sh same_loader: identical 0; one byte, a missing loader.bin (own), ota.bin (twin), ota.bin on both "
   f"sides (two empty hashes) refuse: {sl}")
ck('    same_loader "$B/loader" "$FM1B_LOADER_TWIN" || { echo "llvm_trial: the update loader differs from the JieLi '
   "twin's: no package\"; rm -f $B/*.fwsc; exit 5; }\n" in tt and tt.count("same_loader ") == 2,
   "llvm_trial.sh --pkg: same_loader on the build's loader/ and the twin's, exit 5 and the package removed otherwise")

with tempfile.TemporaryDirectory() as d:
    p = Path(d) / "u.pass.ll"
    p.write_text(IR)
    n = build.ir_optsize(p)
    out = p.read_text()
    ck(n == 1, f"ir_optsize changed {n} groups (want 1: #0)")
    ck('attributes #0 = { optsize nounwind "frame-pointer"="all" }' in out, "ir_optsize: #0 (a definition's) gets optsize")
    ck('attributes #1 = { "frame-pointer"="all" }' in out, "ir_optsize: #1 (a declaration's only) unchanged")
    ck('attributes #3 = { noinline nounwind optsize "target-cpu"="r3" }' in out, "ir_optsize: #3 (has it) unchanged")
    ck('attributes #4 = { noinline nounwind optnone }' in out, "ir_optsize: #4 (optnone) unchanged")
    ck(out.count("define ") == 3, "ir_optsize: the definitions as they were")
# (up U14L) the keyed llvm_package_gate cases
ck(pg["k_ok"][0] == (None, "t-llvm.fwsc") and pg["k_ok"][2] == [],
   f"llvm_package_gate keyed, all passing, no FM1B_LLVM_PKG: a package t-llvm.fwsc: {pg['k_ok'][0]}, left {pg['k_ok'][2]}")
ck(pg["k_hit"][0][0] is not None and "HIT divk" in pg["k_hit"][0][0], f"llvm_package_gate keyed, a HIT: {pg['k_hit'][0]}")
ck(pg["k_notwin"][0][0] is not None and "no JieLi twin" in pg["k_notwin"][0][0],
   f"llvm_package_gate keyed, no twin: refused: {pg['k_notwin'][0]}")
ck(pg["k_nopass"][0][0] is not None and "ir_pass" in pg["k_nopass"][0][0],
   f"llvm_package_gate keyed, no ir_pass: refused: {pg['k_nopass'][0]}")
ck(pg["k_twin"][0][0] is not None and "differs" in pg["k_twin"][0][0], f"llvm_package_gate keyed, a tampered twin: {pg['k_twin'][0]}")
ck(pg["k_rel_twin"][0][0] == "exit" and "no package" in pg["k_rel_twin"][0][1] and pg["k_rel_twin"][2] == [],
   f"llvm_package_gate keyed --release, a tampered twin: exits, nothing left: {pg['k_rel_twin'][0]}, {pg['k_rel_twin'][2]}")
ck(pg["k_ir"][0][0] is not None and "cpu396_ir_check FAILED" in pg["k_ir"][0][0],
   f"llvm_package_gate keyed, the Puya gate removed: refused: {pg['k_ir'][0]}")
ck(pg["k_off"][0][0] == "FM1B_LLVM_PKG=0", f"llvm_package_gate keyed, FM1B_LLVM_PKG=0: refused: {pg['k_off'][0]}")
ck(pg["k_unkeyed"][0][0] is not None and pg["k_unkeyed"][0][0].startswith("FM1B_LLVM_PKG=1 not set"),
   f"llvm_package_gate unkeyed, no FM1B_LLVM_PKG: refused: {pg['k_unkeyed'][0]}")
msrc = inspect.getsource(build.main)
ck('MF_LLVM = OPEN and bool(a.manifest) and read_conf(a.manifest).get("toolchain") in ("llvm", "open")' in msrc
   and "keyed=MF_LLVM" in inspect.getsource(build.llvm_package_gate),
   "main: MF_LLVM from the --manifest's own toolchain key; llvm_package_gate passes it as keyed")

# (up U14L, upstream b3b8c7c) OPEN_LDFLAGS on the open link only
with tempfile.TemporaryDirectory() as d:
    jl, op = Path(d, "jieli"), Path(d, "open")
    for f in (jl / "pi32v2" / "bin" / "ld", jl / "pi32v2" / "bin" / "clang", op / "ld.lld", op / "clang"):
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("")
    seen, real = [], build.subprocess.run
    saved = {k: os.environ.get(k) for k in ("JIELI_TOOLCHAIN", "FM1B_OPEN_TC", "JIELI_DOCKER", "FM1B_OPEN_LDFLAGS",
                                            "FM1B_OPEN_CFLAGS")}
    so = (build.OPEN, build.ROOT)
    try:
        os.environ.update(JIELI_TOOLCHAIN=str(jl), FM1B_OPEN_TC=str(op), JIELI_DOCKER="0", FM1B_OPEN_LDFLAGS="--icf=none")
        os.environ.pop("FM1B_OPEN_CFLAGS", None)
        build.OPEN, build.ROOT = True, Path(d)
        build.subprocess.run = lambda cmd, **k: (seen.append(cmd), subprocess.CompletedProcess(cmd, 0, "", ""))[1]
        build.tc("pi32v2/bin/ld", "--gc-sections", "-o", "x.elf")
        build.tc("pi32v2/bin/ld", "--gc-sections", "-o", "l.elf", jieli=True)
        build.tc("cc", "-c", "x.c")
        os.environ.pop("FM1B_OPEN_LDFLAGS")
        build.tc("pi32v2/bin/ld", "--gc-sections", "-o", "x.elf")
    finally:
        build.subprocess.run = real
        build.OPEN, build.ROOT = so
        for k, v in saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
ck(build.OPEN_LDFLAGS == ["-O2", "--icf=safe", "--print-icf-sections"], f"OPEN_LDFLAGS: {build.OPEN_LDFLAGS}")
ck(len(seen) == 4 and seen[0] == [str(op.resolve() / "ld.lld"), "--gc-sections", "-o", "x.elf", "-O2", "--icf=safe",
                                  "--print-icf-sections", "--icf=none"],
   f"the open link: its arguments, then OPEN_LDFLAGS, then FM1B_OPEN_LDFLAGS: {seen[:1]}")
ck(len(seen) == 4 and seen[1][0] == str(jl.resolve() / "pi32v2" / "bin" / "ld")
   and not any(a in seen[1] for a in ("-O2", "--icf=safe", "--print-icf-sections")),
   f"the JieLi link (jieli=True, the loader's) gets none of OPEN_LDFLAGS: {seen[1:2]}")
ck(len(seen) == 4 and "-faddrsig" not in seen[2] and seen[3][-3:] == ["-O2", "--icf=safe", "--print-icf-sections"],
   f"no -faddrsig on the open clang (its default); without FM1B_OPEN_LDFLAGS the link ends with OPEN_LDFLAGS: {seen[2:]}")
lsrc = inspect.getsource(build.build_app)
ck('(OUT / "icf.txt").unlink(missing_ok=True)' in lsrc and lsrc.count('icf.txt') == 2
   and '    if OPEN:\n        (OUT / "icf.txt").write_text(lk)' in lsrc,
   "build_app: icf.txt removed, then written from the open link's output only")

# (up U15d) OPEN_CFLAGS (-fdata-sections) on the open compiles only
with tempfile.TemporaryDirectory() as d:
    jl, op = Path(d, "jieli"), Path(d, "open")
    for f in (jl / "pi32v2" / "bin" / "clang", jl / "pi32v2" / "bin" / "ld", op / "clang", op / "ld.lld"):
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("")
    seen, real = [], build.subprocess.run
    saved = {k: os.environ.get(k) for k in ("JIELI_TOOLCHAIN", "FM1B_OPEN_TC", "JIELI_DOCKER", "FM1B_OPEN_CFLAGS",
                                            "FM1B_OPEN_UNITY_CFLAGS")}
    so = (build.OPEN, build.ROOT)
    try:
        os.environ.update(JIELI_TOOLCHAIN=str(jl), FM1B_OPEN_TC=str(op), JIELI_DOCKER="0", FM1B_OPEN_CFLAGS="-mllvm -x")
        os.environ.pop("FM1B_OPEN_UNITY_CFLAGS", None)
        build.OPEN, build.ROOT = True, Path(d)
        build.subprocess.run = lambda cmd, **k: (seen.append(cmd), subprocess.CompletedProcess(cmd, 0, "", ""))[1]
        build.tc("cc", "-Os", "-c", "x.c", "-o", "x.o")
        build.tc("cc", "-Os", "-c", "l.c", "-o", "l.o", jieli=True)
        os.environ.pop("FM1B_OPEN_CFLAGS")
        build.tc("cc", "-Os", "-c", "y.c", "-o", "y.o")
    finally:
        build.subprocess.run = real
        build.OPEN, build.ROOT = so
        for k, v in saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
ck(build.OPEN_CFLAGS == ["-fdata-sections"], f"OPEN_CFLAGS: {build.OPEN_CFLAGS}")
ck(len(seen) == 3 and seen[0] == [str(op.resolve() / "clang"), "-target", "pi32v2", "-Os", "-c", "x.c", "-o", "x.o",
                                  "-fdata-sections", "-mllvm", "-x"],
   f"the open compile: its arguments, then OPEN_CFLAGS, then FM1B_OPEN_CFLAGS: {seen[:1]}")
ck(len(seen) == 3 and "-fdata-sections" not in seen[1] and seen[1][0] != str(op.resolve() / "clang"),
   f"the JieLi compile (jieli=True, the loader's) gets none of OPEN_CFLAGS: {seen[1:2]}")
ck(len(seen) == 3 and seen[2][-1] == "-fdata-sections", f"without FM1B_OPEN_CFLAGS the compile ends with OPEN_CFLAGS: {seen[2:]}")

# (up U14L) llvm_final_os: final_os under the open toolchain only
with tempfile.TemporaryDirectory() as d:
    app = Path(d, "app")
    for u in ("seq/seq.c", "seq/song.c", "seq/mach.c"):
        Path(app, u).parent.mkdir(parents=True, exist_ok=True)
        Path(app, u).write_text("")
    so = (build.APP, build.CONF, build.OPEN)
    fo = {}
    try:
        build.APP = app
        for k, conf, op_ in (("j", {"final_os": ["seq/seq.c"], "llvm_final_os": ["seq/song.c"]}, False),
                             ("l", {"final_os": ["seq/seq.c"], "llvm_final_os": ["seq/song.c"]}, True),
                             ("j_only", {"llvm_final_os": ["seq/song.c"]}, False),
                             ("l_only", {"llvm_final_os": ["seq/song.c"]}, True),
                             ("l_bad", {"llvm_final_os": ["seq/nope.c"]}, True),
                             ("j_bad", {"llvm_final_os": ["seq/nope.c"]}, False)):
            build.CONF = {"o2": ["seq/*.c"], "ir_pass": "tools/size_fns.py", **conf}
            build.OPEN = op_
            try:
                fo[k] = build.final_os_units()
            except SystemExit as e:
                fo[k] = ("exit", str(e.code))
    finally:
        build.APP, build.CONF, build.OPEN = so
ck(fo["j"] == {"seq/seq.c"} and fo["l"] == {"seq/seq.c", "seq/song.c"},
   f"final_os_units: JieLi final_os alone, LLVM with llvm_final_os: {fo['j']}, {fo['l']}")
ck(fo["j_only"] == set() and fo["l_only"] == {"seq/song.c"},
   f"final_os_units: llvm_final_os alone: none under JieLi, its units under LLVM: {fo['j_only']}, {fo['l_only']}")
ck(fo["l_bad"][0] == "exit" and "seq/nope.c" in fo["l_bad"][1] and fo["j_bad"] == set(),
   f"final_os_units: a unit of llvm_final_os that is no o2 unit stops an LLVM build only: {fo['l_bad']}, {fo['j_bad']}")
ck("llvm_final_os" in build.KNOWN_KEYS, "KNOWN_KEYS has llvm_final_os (a manifest may set it)")

print(f"llvm_gate_test: {fails} failures")
sys.exit(1 if fails else 0)
