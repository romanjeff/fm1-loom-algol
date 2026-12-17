#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""tools/size_fns.py's COLD helper closure (cold_helpers, up U4 from upstream 4cb74bd with three changes): a unit's
static helpers that only its COLD functions call are built for size too, to a fixed point. Never in it:
  - HOT (size_fns.HOT: voice_chunk, voice_subblock, synth_prepare, char_coefs, bass303_set, glide_d): COLD names that
    run once a chunk or a subblock; they seed nothing, so their callees (env_step, glide_to, the *_chunk models) and
    everything below those stay at -O2;
  - any SHARED name (fastmath.h's one-copy math: linkonce_odr, the linker keeps one copy for every unit, so a minsize
    mark in one unit could become every unit's copy);
  - a helper a table (a global) names, or that anything outside the closure calls;
  - a helper any body uses other than as a direct call's callee (its address stored or passed: up U4 fix, U4 review
    M-2; the pointer can reach a hot caller).
  t_cold_closure_fixture  the rules on a small IR fixture (always)
  t_main_output           size_fns.main() on the fixture as a unit with a RAM set (always): what it WRITES, not what
                          cold_helpers returns (up U4 fix, U4 review M-4): the listed names minsize + noinline, the
                          helpers minsize without noinline in groups of their own, nothing else touched; ram_place's
                          RAM code placed and its callees alwaysinline (never minsize or noinline); cold_calls' math
                          calls from the listed names and the helpers out of line (to the .cold clone where ram_place
                          made the math alwaysinline), the RAM code's left inline; every attribute group used is
                          defined, and defined once
  t_cold_closure_hot      on a build's -O2 units' IR (app/build/o2/*.ll, before the pass): for every unit with a COLD
                          entry, the closure holds none of HOT, none of HOT's transitive callees in that unit (followed
                          here independently, over every @name a body mentions), no SHARED name, no function placed in
                          a section, nothing a global names, nothing used other than as a direct callee (found here
                          independently, line by line); and the closure is not empty in the whole build
  t_llvm_ir_sample        size_fns.main() on a unit as the open pi32v2 LLVM (clang 23.1.6, build.py toolchain =
                          "llvm") writes its IR (always; up U10 Step 2): its "; Function Attrs:" comments, dso_local,
                          noundef arguments, ptr, !tbaa, f0x float literals, memory(argmem: ...) groups. What it WRITES:
                          the listed names minsize + optsize + noinline, their SHARED math calls noinline call sites,
                          the SHARED definition linkonce_odr hidden, every other line as it was, groups defined once
  t_ir_regexes            on a build's IR (O2_DIR's *.ll before the pass, and unity.ll beside it): size_fns' regexes
                          see what a looser, independent reading sees: every define (ir_bodies), every attribute group,
                          every SHARED internal definition share() makes linkonce_odr (outside the RAM code's reach),
                          every COLD_MATH call from a picked body cold_calls takes out of line. JieLi's IR (run_tests,
                          the gate) and the LLVM trial's (up U10)
  t_synth_voice_path      (always; up U15d, upstream b06215d + d11c500) synth.c's COLD list: voice_chunk and
                          voice_subblock not in it (the unit's -O2) but still in HOT (roots: their callees never join the
                          closure); eng_prep, every engine's *_prep, eng_init and knit_init in it; the module-only preps
                          (wt_prep, vo_prep) in MODULE_ONLY, the others not
  python3 -I tests/host/size_fns_test.py [O2_DIR]   (tests/run_tests.sh: the fixture cases always, the IR cases when
                                                     the device build's app/build/o2 is there; tools/gate: on sizes.sh's
                                                     DH+song tree)
  python3 -I tests/host/size_fns_test.py --ir-only O2_DIR   (t_ir_regexes alone: another build's IR, the LLVM trial's)"""
import os
import re
import sys
import tempfile

sys.path.insert(0, "tools")
import size_fns  # noqa: E402

FIXTURE = """
@tab = internal global [1 x ptr] [ptr @tabled]

define internal void @start() #0 {
  %p = alloca ptr
  call void @help_a()
  call void @env_step()
  call void @tabled()
  %x = call float @fm_db2lin(float 0.0)
  call void @help_d()
  call void @self_rec()
  call void @help_addr()
  call void @reg(ptr @help_addr)
  call void @help_st()
  store ptr @help_st, ptr %p
  ret void
}

define internal void @voice_chunk() #0 {
  call void @env_step()
  call void @help_b()
  ret void
}

define internal void @help_a() #0 {
  call void @help_e()
  %y = call float @fm_db2lin(float 1.0)
  ret void
}

define internal void @help_e() #0 {
  ret void
}

define internal void @self_rec() #0 {
  call void @self_rec()
  ret void
}

define internal void @help_b() #0 {
  call void @help_c()
  ret void
}

define internal void @help_c() #0 {
  ret void
}

define internal void @env_step() #0 {
  ret void
}

define internal void @tabled() #0 {
  ret void
}

define internal void @help_addr() #0 {
  ret void
}

define internal void @help_st() #0 {
  ret void
}

define internal void @reg(ptr %f) #0 {
  ret void
}

define internal float @fm_db2lin(float %x) #1 {
  ret float %x
}

define void @render() #0 {
  call void @help_d()
  ret void
}

define internal void @help_d() #0 {
  ret void
}

define void @master() #0 {
  call void @ram_help()
  %z = call float @fm_db2lin(float 2.0)
  ret void
}

define internal void @ram_help() #0 {
  ret void
}

define internal void @ram_fn() #0 section ".c1_text.dsp" {
  ret void
}

attributes #0 = { nounwind }
attributes #1 = { inlinehint nounwind }
"""
FIX_COLD = {"start", "voice_chunk"}
FIX_HELPERS = {"help_a", "help_e", "self_rec", "reg"}     # (help_addr: passed to reg; help_st: stored; both out)
FIX_RAM = (["master"], [])


def callees(funcs, roots):
    """every function the roots mention, transitively (a call or an address: any @name in a body)"""
    refs = {n: set(re.findall(r"@\"?([\w.]+)", b)) for n, (_, b) in funcs.items()}
    seen, todo = set(), list(roots)
    while todo:
        for r in refs.get(todo.pop(), ()):
            if r in funcs and r not in seen:
                seen.add(r)
                todo.append(r)
    return seen


CALLEE_AT = re.compile(r"(?:^|\s)(?:(?:tail|musttail|notail) )?(?:call|invoke) [^@]*$")


def not_callee(funcs):
    """every @name a body uses other than as the callee of a direct call, line by line (independent of size_fns'
    address_taken: the text before the name must end in "call|invoke <type ...> " and a "(" must follow it)"""
    out = set()
    for _, b in funcs.values():
        for line in b.split("\n"):
            for m in re.finditer(r"@\"?([\w.]+)\"?", line):
                if not (CALLEE_AT.search(line[:m.start()]) and line[m.end():m.end() + 1] == "("):
                    out.add(m.group(1))
    return out


def check(unit, funcs, glob, cold, got):
    """the closure's rules; a list of the faults"""
    bad = []
    hot = set(size_fns.HOT) & set(funcs)
    below = callees(funcs, hot)
    named = {r for v in glob.values() for r in re.findall(r"@\"?([\w.]+)", v)}
    for n, why in ((got & set(size_fns.HOT), "HOT"), (got & below, "a transitive callee of HOT"),
                   (got & set(size_fns.SHARED), "SHARED"), (got & named, "named by a global"),
                   ({x for x in got if " section " in funcs.get(x, ("", ""))[0]}, "in a section"),
                   (got & set(cold), "a COLD name itself"),
                   (got & not_callee(funcs), "used other than as a direct callee")):
        if n:
            bad.append(f"{unit}: {why} in the closure: {sorted(n)}")
    return bad


def t_cold_closure_fixture():
    funcs, glob = size_fns.ir_bodies(FIXTURE)
    got = size_fns.cold_helpers(funcs, glob, FIX_COLD)
    bad = check("fixture", funcs, glob, FIX_COLD, got)
    if got != FIX_HELPERS:
        bad.append(f"fixture: closure {sorted(got)}, want {sorted(FIX_HELPERS)}")
    return bad, f"closure {sorted(got)}"


def t_main_output():
    bad = []
    unit = "fixture.c"
    size_fns.COLD[unit] = sorted(FIX_COLD)
    size_fns.RAM_SETS[unit] = FIX_RAM
    try:
        with tempfile.TemporaryDirectory() as d:
            src, dst = os.path.join(d, "in.ll"), os.path.join(d, "out.ll")
            open(src, "w").write(FIXTURE)
            size_fns.main(src, dst, unit)
            out = open(dst).read()
    finally:
        del size_fns.COLD[unit], size_fns.RAM_SETS[unit]
    defs = re.findall(r"^attributes #(\d+) = \{ (.*) \}$", out, re.M)
    groups = dict(defs)
    dup = sorted({g for g, _ in defs if [x for x, _ in defs].count(g) > 1})
    if dup:
        bad.append(f"attribute groups defined twice: {dup}")
    used = set(re.findall(r"#(\d+)\b", "\n".join(l for l in out.split("\n") if not l.startswith("attributes"))))
    if used - set(groups):
        bad.append(f"attribute groups used but not defined: {sorted(used - set(groups))}")
    funcs, _ = size_fns.ir_bodies(out)
    g_of = {n: re.search(r" #(\d+) ", h).group(1) for n, (h, _) in funcs.items()}
    at = {n: set(groups.get(g_of[n], "").split()) for n in funcs}
    for n in sorted(FIX_COLD):
        if not {"minsize", "optsize", "noinline"} <= at[n]:
            bad.append(f"listed {n}: attributes {sorted(at[n])}, want minsize optsize noinline")
    for n in sorted(FIX_HELPERS):
        if not {"minsize", "optsize"} <= at[n] or "noinline" in at[n]:
            bad.append(f"helper {n}: attributes {sorted(at[n])}, want minsize optsize, no noinline")
    shared = {g_of[n] for n in FIX_HELPERS} & {g_of[n] for n in FIX_COLD}
    if shared:
        bad.append(f"a helper shares a listed name's group: {sorted(shared)}")
    ram_names, _ = FIX_RAM
    for n in ram_names:
        if f'section "{size_fns.RAM_SECTION}"' not in funcs[n][0]:
            bad.append(f"RAM code {n} not placed in {size_fns.RAM_SECTION}")
    for n in ("ram_help", "fm_db2lin"):           # (the RAM code's callees: always inlined into it)
        if "alwaysinline" not in at[n] or at[n] & {"minsize", "noinline"}:
            bad.append(f"RAM callee {n}: attributes {sorted(at[n])}, want alwaysinline, no minsize/noinline")
    untouched = set(funcs) - FIX_COLD - FIX_HELPERS - {"ram_help", "fm_db2lin", "fm_db2lin.cold", "ram_fn"}
    for n in sorted(untouched):
        if g_of[n] != "0":
            bad.append(f"{n} (not picked) changed group: #{g_of[n]} {sorted(at[n])}")
    # cold_calls: the listed names' and the helpers' math calls out of line, to the .cold clone (ram_place made
    # fm_db2lin alwaysinline for master); master's own call left inline
    if "fm_db2lin.cold" not in funcs:
        bad.append("no fm_db2lin.cold clone for the cold calls")
    elif "noinline" not in at["fm_db2lin.cold"] or at["fm_db2lin.cold"] & {"alwaysinline", "inlinehint"}:
        bad.append(f"fm_db2lin.cold: attributes {sorted(at['fm_db2lin.cold'])}, want noinline")
    for n in ("start", "help_a"):
        cs = re.findall(r"call float @(fm_db2lin[\w.]*)\([^\n]*?\)(?: #(\d+))?$", funcs[n][1], re.M)
        if not cs or any(c != "fm_db2lin.cold" or not g or "noinline" not in groups.get(g, "").split()
                         for c, g in cs):
            bad.append(f"{n}'s math call not out of line to fm_db2lin.cold: {cs}")
    cs = re.findall(r"call float @(fm_db2lin[\w.]*)\([^\n]*?\)(?: #(\d+))?$", funcs["master"][1], re.M)
    if cs != [("fm_db2lin", "")]:
        bad.append(f"master's (RAM code) math call changed: {cs}")
    return bad, (f"{len(groups)} groups; listed {sorted(FIX_COLD)} #{g_of['start']}, helpers #{g_of['help_a']}, "
                 f"RAM callees #{g_of['ram_help']}/#{g_of['fm_db2lin']}")


def unit_of(path):
    base = os.path.basename(path)[:-len(".ll")]
    for u in size_fns.COLD:
        if u[:-2].replace("/", "_") == base:
            return u
    return None


def t_cold_closure_hot(o2):
    bad, total, lines = [], 0, []
    lls = sorted(p for p in (os.path.join(o2, f) for f in os.listdir(o2))
                 if p.endswith(".ll") and not p.endswith(".pass.ll") and not p.endswith(".opt.ll"))
    if not lls:
        return [f"no unit IR in {o2}"], ""
    for p in lls:
        u = unit_of(p)
        if u is None:
            continue
        funcs, glob = size_fns.ir_bodies(open(p).read())
        cold = set(size_fns.COLD[u]) & set(funcs)
        got = size_fns.cold_helpers(funcs, glob, cold)
        total += len(got)
        lines.append(f"{u}: {len(got)}")
        bad += check(u, funcs, glob, cold, got)
        hot_here = sorted(set(size_fns.HOT) & set(funcs))
        if hot_here:
            lines[-1] += f" (HOT here: {', '.join(hot_here)}; their callees kept out: {len(callees(funcs, hot_here))})"
    if total == 0:
        bad.append("the closure is empty in every unit")
    return bad, f"{total} helpers; " + "; ".join(lines)


# a unit as clang 23.1.6 (pi32v2-llvm, -disable-llvm-optzns) writes it: shapes taken from the LLVM trial's
# app/build/o2/dsp_fx.ll (up U10), bodies cut short
LLVM_FIXTURE = """; ModuleID = 'app/dsp/fx.c'
source_filename = "app/dsp/fx.c"
target datalayout = "e-m:e-p:32:32-i1:32-i64:32-f64:32-n8:16:32-a:0:32-S32"
target triple = "pi32v2"

@tab = internal global [1 x ptr] [ptr @fx_render], align 4

; Function Attrs: inlinehint nounwind
define internal float @fm_expf(float noundef %0) #2 {
  %2 = alloca float, align 4
  store float %0, ptr %2, align 4, !tbaa !11
  %3 = load float, ptr %2, align 4, !tbaa !11
  %4 = fmul float %3, f0x3FB8AA3B
  ret float %4
}

; Function Attrs: nounwind
define internal float @coef_ms(float noundef %0) #0 {
  %2 = alloca float, align 4
  store float %0, ptr %2, align 4, !tbaa !11
  %3 = load float, ptr %2, align 4, !tbaa !11
  %4 = fmul float %3, 4.410000e+04
  %5 = fdiv float -1.000000e+03, %4
  %6 = call float @fm_expf(float noundef %5) #5
  ret float %6
}

; Function Attrs: nounwind
define dso_local float @master_pump_ms(i32 noundef %0) #0 {
  %2 = alloca i32, align 4
  store i32 %0, ptr %2, align 4, !tbaa !7
  %3 = load i32, ptr %2, align 4, !tbaa !7
  %4 = sitofp i32 %3 to float
  %5 = fmul float %4, f0x3D692645
  %6 = call float @fm_expf(float noundef %5) #5
  %7 = fmul float 1.000000e+01, %6
  ret float %7
}

; Function Attrs: nounwind
define dso_local void @fx_render(ptr noundef %0, i32 noundef %1) #0 {
  %3 = alloca ptr, align 4
  store ptr %0, ptr %3, align 4, !tbaa !13
  call void @llvm.lifetime.start.p0(ptr captures(none) %3) #4
  %4 = call float @fm_expf(float noundef 1.000000e+00) #5
  call void @llvm.lifetime.end.p0(ptr captures(none) %3) #4
  ret void
}

declare void @llvm.lifetime.start.p0(ptr captures(none)) #1
declare void @llvm.lifetime.end.p0(ptr captures(none)) #1

attributes #0 = { nounwind "frame-pointer"="all" "no-builtins" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "target-cpu"="r3" }
attributes #1 = { nocallback nofree nosync nounwind willreturn memory(argmem: readwrite) }
attributes #2 = { inlinehint nounwind "frame-pointer"="all" "no-builtins" "no-trapping-math"="true" "stack-protector-buffer-size"="8" "target-cpu"="r3" }
attributes #4 = { nounwind }
attributes #5 = { nobuiltin "no-builtins" }

!7 = !{!8, !8, i64 0}
!11 = !{!12, !12, i64 0}
!13 = !{!14, !14, i64 0}
"""
LLVM_COLD = {"coef_ms", "master_pump_ms"}


def t_llvm_ir_sample():
    bad = []
    unit = "llvm_fixture.c"
    size_fns.COLD[unit] = sorted(LLVM_COLD)
    try:
        with tempfile.TemporaryDirectory() as d:
            src, dst = os.path.join(d, "in.ll"), os.path.join(d, "out.ll")
            open(src, "w").write(LLVM_FIXTURE)
            size_fns.main(src, dst, unit)
            out = open(dst).read()
    finally:
        del size_fns.COLD[unit]
    defs = re.findall(r"^attributes #(\d+) = \{ (.*) \}$", out, re.M)
    groups = dict(defs)
    if len(groups) != len(defs):
        bad.append(f"attribute groups defined twice: {sorted(g for g, _ in defs)}")
    used = set(re.findall(r"#(\d+)\b", "\n".join(l for l in out.split("\n") if not l.startswith("attributes"))))
    if used - set(groups):
        bad.append(f"attribute groups used but not defined: {sorted(used - set(groups))}")
    funcs, _ = size_fns.ir_bodies(out)
    if sorted(funcs) != ["coef_ms", "fm_expf", "fx_render", "master_pump_ms"]:
        bad.append(f"ir_bodies found {sorted(funcs)}")
        return bad, ""
    g_of = {n: re.search(r" #(\d+) ", h).group(1) for n, (h, _) in funcs.items()}
    at = {n: set(groups.get(g_of[n], "").split()) for n in funcs}
    for n in sorted(LLVM_COLD):
        if not {"minsize", "optsize", "noinline"} <= at[n]:
            bad.append(f"listed {n}: attributes {sorted(at[n])}, want minsize optsize noinline")
        cs = re.findall(r"call float @(fm_expf[\w.]*)\([^\n]*?\)(?: #(\d+))?$", funcs[n][1], re.M)
        if len(cs) != 1 or cs[0][0] != "fm_expf" or "noinline" not in groups.get(cs[0][1], "").split():
            bad.append(f"{n}'s fm_expf call not a noinline call site: {cs}")
    if g_of["fx_render"] != "0" or "call float @fm_expf(float noundef 1.000000e+00) #5" not in funcs["fx_render"][1]:
        bad.append(f"fx_render (not picked) changed: #{g_of['fx_render']}")
    if not re.search(r"^define linkonce_odr hidden float @fm_expf\(float noundef %0\) #2 \{$", out, re.M):
        bad.append("share(): fm_expf not made linkonce_odr hidden")
    # every other line as it was (in order): the input's lines less the edited ones are the output's prefix less them
    edited = re.compile(r"^define .*@(coef_ms|master_pump_ms|fm_expf)\(|call float @fm_expf\(.*\) #\d+$")
    keep_in = [l for l in LLVM_FIXTURE.split("\n") if not edited.search(l)]
    keep_out = [l for l in out.split("\n") if not edited.search(l)][:len(keep_in)]
    if keep_in != keep_out:
        diff = next(i for i, (a, b) in enumerate(zip(keep_in, keep_out)) if a != b) if any(
            a != b for a, b in zip(keep_in, keep_out)) else len(keep_out)
        bad.append(f"a line not edited changed, at kept line {diff}: {keep_in[diff:diff + 1]} -> {keep_out[diff:diff + 1]}")
    return bad, (f"{len(funcs)} functions, listed #{g_of['coef_ms']}/#{g_of['master_pump_ms']}, "
                 f"fm_expf linkonce_odr hidden, fx_render as it was")


def t_ir_regexes(o2):
    """size_fns' regexes against a looser independent reading, unit by unit"""
    bad, lines = [], []
    lls = sorted(p for p in (os.path.join(o2, f) for f in os.listdir(o2))
                 if p.endswith(".ll") and not p.endswith((".pass.ll", ".opt.ll")))
    uni = os.path.join(os.path.dirname(os.path.abspath(o2)), "unity.ll")
    if os.path.exists(uni):
        lls.append(uni)
    if not lls:
        return [f"no unit IR in {o2}"], ""
    tot = {"defs": 0, "shared": 0, "calls": 0}
    for p in lls:
        ir = open(p).read()
        name = os.path.basename(p)
        heads = re.findall(r"^define [^\n]*$", ir, re.M)
        funcs, _ = size_fns.ir_bodies(ir)
        loose = {m.group(1) for h in heads for m in [re.search(r"@\"?([^\s(\"]+)\"?\(", h)] if m}
        if len(funcs) != len(heads) or set(funcs) != loose:
            bad.append(f"{name}: ir_bodies {len(funcs)} definitions, the IR has {len(heads)} "
                       f"(missing {sorted(loose - set(funcs))[:5]})")
        ag = re.findall(r"^attributes #(\d+) = \{ (.*) \}$", ir, re.M)
        if len(ag) != len(re.findall(r"^attributes #", ir, re.M)):
            bad.append(f"{name}: attribute group lines the pass's regex does not read")
        tot["defs"] += len(heads)
        # share(): every SHARED internal definition outside the RAM code's reach becomes linkonce_odr hidden
        ram, todo = set(), [n for n, (h, _) in funcs.items() if " section " in h]
        ram |= set(todo)
        while todo:
            for r in re.findall(r"@\"?([\w.]+)", funcs[todo.pop()][1]):
                if r in funcs and r not in ram:
                    ram.add(r)
                    todo.append(r)
        want = {n for n in size_fns.SHARED
                if re.search(r"^define internal [^@\n]*@" + re.escape(n) + r"\(", ir, re.M) and n not in ram}
        got = {n for n in size_fns.SHARED
               if re.search(r"^define linkonce_odr hidden [^@\n]*@" + re.escape(n) + r"\(", size_fns.share(ir), re.M)}
        if want != got:
            bad.append(f"{name}: share() made {sorted(got)} linkonce_odr, the IR has {sorted(want)} to make")
        tot["shared"] += len(got)
        # cold_calls: every call to COLD_MATH from a picked body (all bodies outside a section and not alwaysinline)
        groups = dict(ag)
        pick = {n for n, (h, _) in funcs.items() if " section " not in h and not (
            (g := re.search(r" #(\d+) ", h)) and "alwaysinline" in groups.get(g.group(1), "").split())}
        names = "|".join(map(re.escape, size_fns.COLD_MATH))
        if names:
            n_loose = sum(len(re.findall(r"\bcall\b[^@\n]*@(?:" + names + r")\(", funcs[n][1])) for n in pick)
            _, n_got = size_fns.cold_calls(ir, pick, groups)
            if n_got != n_loose:
                bad.append(f"{name}: cold_calls took {n_got} math calls out of line, the picked bodies have {n_loose}")
            tot["calls"] += n_got
        lines.append(name)
    return bad, (f"{len(lls)} units, {tot['defs']} definitions, {tot['shared']} SHARED made linkonce_odr, "
                 f"{tot['calls']} COLD_MATH calls (all picked)")


def t_synth_voice_path():
    bad = []
    cold = set(size_fns.COLD["dsp/synth.c"])
    for n in ("voice_chunk", "voice_subblock"):
        if n in cold:
            bad.append(f"{n} is COLD (b06215d: the unit's -O2)")
        if n not in size_fns.HOT:
            bad.append(f"{n} left HOT (a root: what it reaches stays -O2)")
    preps = ("eng_prep", "wt_prep", "rayon_prep", "organ_prep", "knit_prep", "cn_prep", "vo_prep", "eng_init", "knit_init")
    bad += [f"{n} not COLD (d11c500)" for n in preps if n not in cold]
    bad += [f"{n} not MODULE_ONLY (a build without its module defines none)" for n in ("wt_prep", "vo_prep")
            if n not in size_fns.MODULE_ONLY]
    bad += [f"{n} MODULE_ONLY (every build defines it: a rename would pass unseen)" for n in preps
            if n not in ("wt_prep", "vo_prep") and n in size_fns.MODULE_ONLY]
    return bad, f"{len(preps)} set-up names COLD, voice_chunk / voice_subblock -O2 roots"


def main(argv):
    fails = 0
    if argv[:1] == ["--ir-only"]:
        cases = [("t_ir_regexes", lambda: t_ir_regexes(argv[1]))]
    else:
        cases = [("t_cold_closure_fixture", t_cold_closure_fixture), ("t_main_output", t_main_output),
                 ("t_llvm_ir_sample", t_llvm_ir_sample), ("t_synth_voice_path", t_synth_voice_path)]
    if argv and argv[0] != "--ir-only":
        cases.append(("t_cold_closure_hot", lambda: t_cold_closure_hot(argv[0])))
        cases.append(("t_ir_regexes", lambda: t_ir_regexes(argv[0])))
    for name, fn in cases:
        try:
            bad, info = fn()
        except Exception as e:          # (no closure in size_fns yet: the case fails, it does not crash the run)
            bad, info = [f"{type(e).__name__}: {e}"], ""
        if bad:
            fails += 1
            print(f"FAIL {name}")
            for b in bad:
                print(f"     {b}")
        else:
            print(f"ok   {name}: {info}")
    print("size_fns_test: %s" % ("FAILED, %d case(s)" % fails if fails else "all ok"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
