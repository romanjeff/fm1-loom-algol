#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fm1.toml cpu_clock = 396, checked on the compiled IR of a build with it (app/build/unity.ll; sm B4c fix 2):
  1. the gate: every call that raises the clock (fm1_clock_pll1 with an argument other than the stock 270) is reached
     only through the true edge of a branch on `icmp eq (load @fm1b_jedec), 8740884` (0x856014, the Puya); no other
     function than fm1_clock_pll1 names fm1_clock_pll1_ram; no raise with a non-constant argument;
  2. the ID: @fm1b_jedec is stored exactly once, with the result of the call through fl_far(@fl_jedec_ram);
  3. stock before update mode: fm1_cstart calls fm1_clock_restore and enters update mode (neither inlined away: a
     check with no subject fails), and every update-mode entry comes after a fm1_clock_restore call on every path from
     the entry, except in the block whose one predecessor is the escalation's true edge (`icmp uge (load
     bootguard.failed), 5`: the deferred update mode did not get there, update mode at once; sm B4d-1). An entry is a
     call to fm1_enter_uboot or to any function whose calls reach it (a helper such as boot_bad: B4d fix 1); boot_image
     is the one exception (an image that does not unpack: before the RAM code is whole, it cannot restore);
  4. stock before the shim's reset: shim_reboot calls fm1_clock_restore before fm1_reboot on every path (both calls
     there). A build without the radio shim (radio.c not compiled: no @shim_* function defined, nothing names
     @shim_reboot) has no shim_reboot: that absence is checked and reported, not passed silently (sm B4d-2). In the
     Deep Hauser images the shim is compiled (so checked here) but its shim_reboot is not linked.
  tests/host/cpu396_ir_check.py UNITY.ll      exit 0: all hold (what each of 3 and 4 found is printed)
  tests/host/cpu396_ir_check.py --no-raise UNITY.ll   a build without cpu_clock = 396: no fm1_clock_pll1 call with
                                              any argument but the stock 270, nothing else names fm1_clock_pll1_ram
                                              (run_tests cpu396-ir on every build that has its unity.ll: B4d fix 1)
  tests/host/cpu396_ir_check.py --self-test   the checker on small IR fixtures (each fault refused)
Both IR forms are read (LOOM-8 up U12c): JieLi's LLVM 4 typed pointers (`i32* @x`, `i8* bitcast (...)`, struct
field GEPs) and the open pi32v2 clang 23's opaque pointers (`ptr @x`, the fl_far result called as it is, byte GEPs
`getelementptr inbounds nuw (i8, ptr @bootguard, i32 4)` whose offset is the field's, from the struct's type line),
with `noundef` and the other parameter attributes before a call's operand. The self-test runs every fixture and
mutant in both forms, and on an extract of clang 23's DH+song unity.ll (tests/host/data/cpu396_clang23.ll)."""
import re
import sys
from pathlib import Path

PUYA = 0x856014                                   # 8740884
STOCK_MUL = 270
PTR32 = r"(?:i32\*|ptr)"                          # a pointer to an i32: typed (JieLi's LLVM 4) or opaque (clang 23)
GEP = r"getelementptr (?:inbounds |nuw |nusw )*\("  # a constant GEP, with clang 23's flags


def operand(s):
    """a call operand's value: the last word (`i32 noundef 297` -> 297; parameter attributes come before it)"""
    return s.split()[-1] if s.split() else s


def field_offset(ir, struct, k):
    """the byte offset of field k of %struct.<struct> from its type line (i8 / i16 / i32 / i64 / float / double /
    pointers, natural alignment), None when the line is missing or holds another type (a byte GEP then matches
    nothing: the check fails, never passes on a guess)"""
    m = re.search(rf"^%struct\.{re.escape(struct)} = type \{{ (.*?) \}}$", ir, re.M)
    if not m:
        return None
    size = {"i8": 1, "i16": 2, "i32": 4, "float": 4, "ptr": 4, "i64": 8, "double": 8}
    off = 0
    for i, t in enumerate(x.strip() for x in m.group(1).split(",")):
        a = 4 if t.endswith("*") else size.get(t)
        if a is None:
            return None
        off = (off + a - 1) // a * a
        if i == k:
            return off
        off += a
    return None


def functions(ir):
    """{name: [lines]} of every define"""
    out, cur, body = {}, None, []
    for ln in ir.splitlines():
        if cur is None:
            m = re.match(r"define\b.*?@([\w.$]+)\(", ln)
            if m:
                cur, body = m.group(1), []
            continue
        if ln == "}":
            out[cur] = body
            cur = None
        else:
            body.append(ln)
    return out


def blocks(body):
    """[(label, [lines])], the entry first (label 'entry')"""
    out, label, cur = [], "entry", []
    for ln in body:
        m = re.match(r"([\w.$]+):(\s|$)", ln) or re.match(r"; <label>:([\w.$]+):?(\s|$)", ln)   # (both LLVMs' forms)
        if m and not ln.startswith(" "):
            out.append((label, cur))
            label, cur = m.group(1), []
        else:
            cur.append(ln)
    out.append((label, cur))
    return out


def terminator(lines):
    """the block's last instruction (a switch's lines joined)"""
    text = [ln.strip() for ln in lines if ln.strip() and not ln.strip().startswith(";")]
    for i, ln in enumerate(text):
        if ln.startswith("switch "):
            return " ".join(text[i:])
    return text[-1] if text else ""


def gate_names(body):
    """the SSA names that hold `icmp eq (load @fm1b_jedec), PUYA`"""
    loads = {m.group(1) for ln in body for m in [re.match(rf"\s*(%[\w.]+) = load i32, {PTR32} @fm1b_jedec\b", ln)] if m}
    gates = set()
    for ln in body:
        m = re.match(r"\s*(%[\w.]+) = icmp eq i32 (%[\w.]+|-?\d+), (%[\w.]+|-?\d+)", ln)
        if m and {m.group(2), m.group(3)} & loads and str(PUYA) in (m.group(2), m.group(3)):
            gates.add(m.group(1))
    return gates


def ungated(body, is_target):
    """the instructions is_target picks that the entry reaches without taking a gate's true edge"""
    bl = blocks(body)
    by = {lab: lines for lab, lines in bl}
    gates = gate_names(body)
    seen, todo, hits = set(), ["entry"], []
    while todo:
        lab = todo.pop()
        if lab in seen or lab not in by:
            continue
        seen.add(lab)
        hits += [ln for ln in by[lab] if is_target(ln)]
        t = terminator(by[lab])
        m = re.match(r"br i1 (%[\w.]+), label %([\w.$]+), label %([\w.$]+)", t)
        if m and m.group(1) in gates:
            todo.append(m.group(3))                 # (the gate's false edge only)
        else:
            todo += re.findall(r"label %([\w.$]+)", t)
    return hits


def raises(ln):
    m = re.search(r"call void @fm1_clock_pll1\(i32 ([^)]*)\)", ln)
    return bool(m) and operand(m.group(1)) != str(STOCK_MUL)


def escalations(body, off=None):
    """the SSA names that hold `icmp uge (load bootguard.failed), 5` (or ugt 4): the deferred update mode missed.
    failed is field 1: typed `getelementptr inbounds (%struct.bootguard_s, %struct.bootguard_s* @bootguard, i32 0,
    i32 1)`, the same with `ptr @bootguard`, or clang 23's byte GEP at off (field_offset: 4)"""
    forms = [rf"{GEP}%struct\.bootguard_s, (?:%struct\.bootguard_s\*|ptr) @bootguard, i32 0, i32 1\)"]
    if off is not None:
        forms.append(rf"{GEP}i8, ptr @bootguard, i(?:32|64) {off}\)")
    loads = {m.group(1) for ln in body for m in [re.match(
        rf"\s*(%[\w.]+) = load i32, {PTR32} (?:{'|'.join(forms)})", ln)] if m}
    out = set()
    for ln in body:
        m = re.match(r"\s*(%[\w.]+) = icmp (uge|ugt) i32 (%[\w.]+), (\d+)$", ln.split(", !")[0].rstrip())
        if m and m.group(3) in loads and (m.group(2), m.group(4)) in (("uge", "5"), ("ugt", "4")):
            out.add(m.group(1))
    return out


def true_targets(body, names):
    """the labels of the blocks the true edge of a branch on one of names enters, when that edge is their only way in
    (one predecessor, entered once: an `||` shape that also leads there does not count)"""
    bl = blocks(body)
    preds = {}
    for lab, lines in bl:
        for t in re.findall(r"label %([\w.$]+)", terminator(lines)):
            preds.setdefault(t, []).append(lab)
    out = set()
    for lab, lines in bl:
        m = re.match(r"br i1 (%[\w.]+), label %([\w.$]+), label %([\w.$]+)", terminator(lines))
        if m and m.group(1) in names and preds.get(m.group(2)) == [lab] and m.group(2) != m.group(3):
            out.add(m.group(2))
    return out


def callees(body):
    return set(re.findall(r"call [^@]*@([\w.$]+)\(", "\n".join(body)))


def reaching(fns, target):
    """the functions whose calls reach target (target itself too)"""
    graph = {n: callees(b) for n, b in fns.items()}
    out, grew = {target}, True
    while grew:
        grew = False
        for n, cs in graph.items():
            if n not in out and cs & out:
                out.add(n)
                grew = True
    return out


def before_on_every_path(body, first, then, exempt=frozenset()):
    """lines matching `then` the entry reaches with no `first` before them on the way; a block entered by the true
    edge of a branch on one of `exempt` may have them (its own lines only)"""
    by = dict(blocks(body))
    allowed = true_targets(body, exempt)
    seen, todo, bad = set(), ["entry"], []
    while todo:
        lab = todo.pop()
        if lab in seen or lab not in by:
            continue
        seen.add(lab)
        done = False
        for ln in by[lab]:
            if first(ln):
                done = True
                break
            if then(ln) and lab not in allowed:
                bad.append(ln.strip())
        if not done:
            todo += re.findall(r"label %([\w.$]+)", terminator(by[lab]))
    return bad


RESTORE = "call void @fm1_clock_restore()"
UBOOT = "call void @fm1_enter_uboot()"
REBOOT = "call void @fm1_reboot()"


def calls(body, what):
    return sum(what in ln for ln in body)


def problems(ir, found=None):
    """the faults (each a line); found, a list, gets what items 3 and 4 found (the report)"""
    bad = []
    found = [] if found is None else found
    fns = functions(ir)
    for name, body in fns.items():
        for ln in body:
            if "@fm1_clock_pll1_ram" in ln and name != "fm1_clock_pll1":
                bad.append(f"{name} names fm1_clock_pll1_ram itself")
            m = re.search(r"call void @fm1_clock_pll1\(i32 ([^)]*)\)", ln)
            if m and not re.fullmatch(r"-?\d+", operand(m.group(1))):
                bad.append(f"{name}: a raise with a non-constant argument ({m.group(1)})")
        for ln in ungated(body, raises):
            bad.append(f"{name}: {ln.strip()} reached without the Puya gate")
    store = rf"store i32 ([^,]+), {PTR32} @fm1b_jedec\b"
    stores = [(n, ln) for n, body in fns.items() for ln in body if re.search(store, ln)]
    if len(stores) != 1:
        bad.append(f"@fm1b_jedec stored {len(stores)} times (want 1)")
    for n, ln in stores:
        v = operand(re.search(store, ln).group(1).strip())
        body = fns[n]
        # v = call i32 %p(); typed: %p = bitcast i8* %s to i32 ()*, %s = call i8* @fl_far(i8* bitcast (i32 ()*
        # @fl_jedec_ram to i8*)); opaque (clang 23): %p is fl_far's result itself, %p = call ptr @fl_far(ptr noundef
        # @fl_jedec_ram)
        call = next((x for x in body if re.match(rf"\s*{re.escape(v)} = call i32 (%[\w.]+)\(\)", x)), None)
        ptr = call and re.match(rf"\s*{re.escape(v)} = call i32 (%[\w.]+)\(\)", call).group(1)
        far = ptr and next((x for x in body if re.match(rf"\s*{re.escape(ptr)} = bitcast i8\* (%[\w.]+) to", x)), None)
        src = re.match(rf"\s*{re.escape(ptr)} = bitcast i8\* (%[\w.]+) to", far).group(1) if far else ptr
        ok = src and any(re.match(rf"\s*{re.escape(src)} = call (?:i8\* @fl_far\(i8\* bitcast \(i32 \(\)\* @fl_jedec_ram "
                                  rf"to i8\*\)\)|ptr @fl_far\(ptr (?:\w+ )*@fl_jedec_ram\))", x) for x in body)
        if not ok:
            bad.append(f"@fm1b_jedec stored from {v}, not the fl_jedec_ram read")
    if "fm1_cstart" not in fns:
        bad.append("no fm1_cstart")
    else:
        cs = fns["fm1_cstart"]
        esc = escalations(cs, field_offset(ir, "bootguard_s", 1))
        at_once = true_targets(cs, esc)
        enters = reaching(fns, "fm1_enter_uboot") - {"boot_image"}

        def entry(ln):
            m = re.search(r"call [^@]*@([\w.$]+)\(", ln)
            return bool(m) and m.group(1) in enters

        nr = calls(cs, RESTORE)
        nu = sum(entry(ln) for lab, lines in blocks(cs) if lab not in at_once for ln in lines)
        ne = sum(entry(ln) for lab, lines in blocks(cs) if lab in at_once for ln in lines)
        if not nr:
            bad.append("fm1_cstart: no call to fm1_clock_restore (inlined or gone: nothing to check against)")
        if not nu:
            bad.append("fm1_cstart: no update-mode entry outside the escalation's block (inlined or gone: the update "
                       "mode's order unchecked)")
        for ln in before_on_every_path(cs, lambda x: RESTORE in x, entry, esc):
            bad.append(f"fm1_cstart: {ln} before the clock is back to stock")
        found.append(f"3. fm1_cstart: {nr} fm1_clock_restore, {nu} update-mode entr(y/ies) after it, {ne} in the "
                     f"escalation's block (failed >= 5, at once); entries through {len(enters) - 1} function(s) "
                     f"reaching fm1_enter_uboot, boot_image excepted")
    shim_defs = sorted(n for n in fns if n.startswith("shim_"))
    if "shim_reboot" in fns:
        rb = fns["shim_reboot"]
        nr, nb = calls(rb, RESTORE), calls(rb, REBOOT)
        if not nr:
            bad.append("shim_reboot: no call to fm1_clock_restore")
        if not nb:
            bad.append("shim_reboot: no call to fm1_reboot (inlined or gone: the order unchecked)")
        for ln in before_on_every_path(rb, lambda x: RESTORE in x, lambda x: REBOOT in x):
            bad.append(f"shim_reboot: {ln} before the clock is back to stock")
        found.append(f"4. shim_reboot: in the IR, {nr} fm1_clock_restore before {nb} fm1_reboot call(s)")
    elif shim_defs:
        bad.append(f"shim_reboot: not defined, but the radio shim is ({', '.join(shim_defs[:4])}...): inlined or gone")
    elif "@shim_reboot" in ir:
        bad.append("shim_reboot: named but not defined in this module (not checkable)")
    else:
        found.append("4. shim_reboot: absent, and so is the radio shim (no @shim_* function, nothing names "
                     "@shim_reboot): nothing to check")
    return bad


def no_raise_problems(ir, found=None):
    """a build without cpu_clock = 396: nothing raises the clock"""
    bad, n = [], 0
    found = [] if found is None else found
    for name, body in functions(ir).items():
        for ln in body:
            if "@fm1_clock_pll1_ram" in ln and name != "fm1_clock_pll1":
                bad.append(f"{name} names fm1_clock_pll1_ram itself")
            m = re.search(r"call void @fm1_clock_pll1\(i32 ([^)]*)\)", ln)
            if m:
                n += 1
                if operand(m.group(1)) != str(STOCK_MUL):
                    bad.append(f"{name}: {ln.strip()} (a build without cpu_clock = 396 raises the clock)")
    found.append(f"1. no raise: {n} fm1_clock_pll1 call(s), each with the stock {STOCK_MUL}")
    return bad


# ---------------------------------------------------------------------------------------------- self-test fixtures ---
GOOD = """define internal i32 @fl_jedec_ram() #3 section ".ram_text" {
  ret i32 0
}
define internal void @fm1_clock_pll1(i32) #2 {
  %3 = call i8* @fl_far(i8* bitcast (void (i32)* @fm1_clock_pll1_ram to i8*)) #9
  ret void
}
define internal void @fm1_clock_restore() #2 {
  call void @fm1_clock_pll1(i32 270) #9
  ret void
}
define void @fm1_cstart() #2 {
  %e1 = load i32, i32* getelementptr inbounds (%struct.bootguard_s, %struct.bootguard_s* @bootguard, i32 0, i32 1), align 4, !tbaa !610
  %e2 = icmp uge i32 %e1, 5
  br i1 %e2, label %e3, label %e4

e3:                                               ; preds = %0
  store i32 0, i32* getelementptr inbounds (%struct.bootguard_s, %struct.bootguard_s* @bootguard, i32 0, i32 1), align 4
  call void @fm1_enter_uboot() #9
  br label %e4

e4:                                               ; preds = %e3, %0
  %bi = call i32* @boot_image(i32* @_rt_load) #9
  %1 = load i32, i32* @x, align 4
  %2 = icmp uge i32 %1, 4
  br i1 %2, label %3, label %4

3:                                                ; preds = %0
  store i32 1, i32* %u, align 4
  br label %4

4:                                                ; preds = %3, %0
  call void @fm1_clock_restore() #9
  %5 = load i32, i32* %u, align 4
  %6 = icmp ne i32 %5, 0
  br i1 %6, label %7, label %8

7:                                                ; preds = %4
  call void @fm1_enter_uboot() #9
  br label %8

8:                                                ; preds = %7, %4
  ret void
}
define void @shim_reboot() #2 {
  call void @fm1_clock_restore() #9
  call void @fm1_reboot() #9
  unreachable
}
define internal void @boot_bad() #2 {
  call void @fm1_enter_uboot() #9
  ret void
}
define internal i32* @boot_image(i32*) #2 {
  call void @boot_bad() #9
  ret i32* %0
}
define internal void @fm1_main() #2 {
  %45 = call i8* @fl_far(i8* bitcast (i32 ()* @fl_jedec_ram to i8*)) #9
  %46 = bitcast i8* %45 to i32 ()*
  %47 = call i32 %46() #9
  store i32 %47, i32* @fm1b_jedec, align 4, !tbaa !9
  %83 = load i32, i32* @fm1b_jedec, align 4, !tbaa !9
  %84 = icmp eq i32 %83, 8740884
  br i1 %84, label %85, label %87

85:                                               ; preds = %0
  call void @fm1_clock_pll1(i32 297) #9
  br label %87

87:                                               ; preds = %85, %0
  ret void
}
"""
MUTANTS = {
    "if (1): the raise ungated": ("  %84 = icmp eq i32 %83, 8740884\n  br i1 %84, label %85, label %87",
                                   "  br label %85"),
    "an empty gate, then the raise": ("  br i1 %84, label %85, label %87\n\n85:",
                                      "  br i1 %84, label %86, label %86\n\n86:                                               ; preds = %0\n  br label %85\n\n85:"),
    "fm1b_jedec forced to the Puya": ("  store i32 %47, i32* @fm1b_jedec", "  store i32 8740884, i32* @fm1b_jedec"),
    "a second store": ("  %83 = load i32", "  store i32 %47, i32* @fm1b_jedec, align 4\n  %83 = load i32"),
    "the gate on another part": ("icmp eq i32 %83, 8740884", "icmp eq i32 %83, 11755540"),
    "update mode before the clock is stock": ("4:                                                ; preds = %3, %0\n  call void @fm1_clock_restore() #9",
                                              "4:                                                ; preds = %3, %0"),
    "shim_reboot without the restore": ("  call void @fm1_clock_restore() #9\n  call void @fm1_reboot()",
                                        "  call void @fm1_reboot()"),
    "fm1_enter_uboot inlined (no call left in fm1_cstart)":
        ("7:                                                ; preds = %4\n  call void @fm1_enter_uboot() #9",
         "7:                                                ; preds = %4\n  store i32 1, i32* @mailbox, align 4"),
    "fm1_clock_restore inlined in fm1_cstart":
        ("4:                                                ; preds = %3, %0\n  call void @fm1_clock_restore() #9",
         "4:                                                ; preds = %3, %0\n  store i32 1, i32* @pll1, align 4"),
    "shim_reboot absent, the radio shim there": ("define void @shim_reboot() #2 {", "define void @shim_delay_us() #2 {"),
    "shim_reboot's fm1_reboot inlined": ("  call void @fm1_clock_restore() #9\n  call void @fm1_reboot() #9",
                                         "  call void @fm1_clock_restore() #9\n  store i32 16, i32* @p33, align 4"),
    "shim_reboot named, not defined": ("define void @shim_reboot() #2 {\n  call void @fm1_clock_restore() #9\n"
                                       "  call void @fm1_reboot() #9\n  unreachable\n}\n",
                                       "@hook = global void ()* @shim_reboot\n"),
    "update mode at failed >= 4 before the restore": ("  %e2 = icmp uge i32 %e1, 5", "  %e2 = icmp uge i32 %e1, 4"),
    "the escalation on another field": ("  %e1 = load i32, i32* getelementptr inbounds (%struct.bootguard_s, "
                                        "%struct.bootguard_s* @bootguard, i32 0, i32 1)",
                                        "  %e1 = load i32, i32* getelementptr inbounds (%struct.bootguard_s, "
                                        "%struct.bootguard_s* @bootguard, i32 0, i32 2)"),
    "update mode after the escalation's block, before the restore":
        ("  call void @fm1_enter_uboot() #9\n  br label %e4\n\ne4:                                               ; preds = %e3, %0\n",
         "  br label %e4\n\ne4:                                               ; preds = %e3, %0\n  call void @fm1_enter_uboot() #9\n"),
}
MUTANTS.update({
    "update mode through a helper (boot_bad) before the restore":
        ("  %bi = call i32* @boot_image(i32* @_rt_load) #9\n", "  call void @boot_bad() #9\n"),
    "an `||` shape: another path into the escalation's block":
        ("  %1 = load i32, i32* @x, align 4\n  %2 = icmp uge i32 %1, 4\n  br i1 %2, label %3, label %4",
         "  %1 = load i32, i32* @x, align 4\n  %2 = icmp uge i32 %1, 4\n  br i1 %2, label %e3, label %4"),
})
NO_RAISE_CUT = ("  call void @fm1_clock_pll1(i32 297) #9\n", "")   # (a build without cpu_clock = 396: no raise)
NO_SHIM = ("define void @shim_reboot() #2 {\n  call void @fm1_clock_restore() #9\n  call void @fm1_reboot() #9\n"
           "  unreachable\n}\n", "")    # (a build without the radio shim: absent, reported, passes)


BOOTGUARD_TYPE = "%struct.bootguard_s = type { i32, i32, i32 }\n"


def opaque(s):
    """a typed-pointer fixture text (GOOD, a mutant's piece) in clang 23's opaque-pointer form (LOOM-8 up U12c), as
    the open pi32v2 clang writes the same code (its DH+song unity.ll: tests/host/data/cpu396_clang23.ll): fl_far's
    result called as it is, `ptr`, byte GEPs into bootguard, `noundef` before a constant operand"""
    s = re.sub(r"(%\w+) = call i8\* @fl_far\(i8\* bitcast \(i32 \(\)\* @fl_jedec_ram to i8\*\)\)( #\d+)?\n"
               r"  (%\w+) = bitcast i8\* \1 to i32 \(\)\*\n  (%\w+) = call i32 \3\(\)",
               r"\1 = call ptr @fl_far(ptr noundef @fl_jedec_ram)\2\n  \4 = call i32 \1()", s)
    s = s.replace("call i8* @fl_far(i8* bitcast (void (i32)* @fm1_clock_pll1_ram to i8*))",
                  "call ptr @fl_far(ptr noundef @fm1_clock_pll1_ram)")
    s = re.sub(r"i32\* getelementptr inbounds \(%struct\.bootguard_s, %struct\.bootguard_s\* @bootguard, i32 0, i32 (\d)\)",
               lambda m: "ptr @bootguard" if m.group(1) == "0" else
               f"ptr getelementptr inbounds nuw (i8, ptr @bootguard, i32 {4 * int(m.group(1))})", s)
    s = re.sub(r"call void @fm1_clock_pll1\(i32 (-?\d+)\)", r"call void @fm1_clock_pll1(i32 noundef \1)", s)
    return s.replace("void ()* @", "ptr @").replace("i32* ", "ptr ").replace("i32*)", "ptr)")


GOOD_OPAQUE = BOOTGUARD_TYPE + opaque(GOOD)
# (opaque only: the byte GEP's field comes from the struct's type line)
OPAQUE_ONLY = {
    "opaque: offset 4 is another field (a layout where failed is at 2)":
        (BOOTGUARD_TYPE, "%struct.bootguard_s = type { i16, i16, i32 }\n"),
    "opaque: no type line for bootguard_s (the offset unknown)": (BOOTGUARD_TYPE, ""),
    "opaque: the jedec read through another RAM function":
        ("call ptr @fl_far(ptr noundef @fl_jedec_ram)", "call ptr @fl_far(ptr noundef @fl_uid_ram)"),
}
CLANG23 = Path(__file__).resolve().parent / "data" / "cpu396_clang23.ll"
# (the extract's Puya gate on fm1_main's first raise removed: the raise reached on every path)
CLANG23_UNGATED = ("  %78 = icmp eq i32 %77, 8740884\n  br i1 %78, label %79, label %82\n", "  br label %79\n")
CLANG23_FOUND = ["3. fm1_cstart: 1 fm1_clock_restore, 2 update-mode entr(y/ies) after it, 1 in the escalation's block "
                 "(failed >= 5, at once); entries through 5 function(s) reaching fm1_enter_uboot, boot_image excepted",
                 "4. shim_reboot: in the IR, 1 fm1_clock_restore before 1 fm1_reboot call(s)"]


def self_test():
    fails = 0
    for form, good, conv in (("typed", GOOD, lambda s: s), ("opaque", GOOD_OPAQUE, opaque)):
        p = problems(good)
        print(f"  {form + ': good':60s} {'ok' if not p else 'FAIL ' + str(p)}")
        fails += bool(p)
        assert good.count(conv(NO_SHIM[0])) == 1, form
        found = []
        p = problems(good.replace(conv(NO_SHIM[0]), NO_SHIM[1]), found)
        ok = not p and any("absent" in f for f in found)
        print(f"  {form + ': good, no radio shim (its absence reported)':60s} {'ok' if ok else 'FAIL ' + str(p or found)}")
        fails += not ok
        for name, (a, b) in [*MUTANTS.items(), *(OPAQUE_ONLY.items() if form == "opaque" else [])]:
            a, b = (a, b) if name in OPAQUE_ONLY else (conv(a), conv(b))
            assert a != b and good.count(a) == 1, (form, name)
            p = problems(good.replace(a, b))
            print(f"  {form + ': ' + name:60s} {'refused' if p else 'FAIL: passed'}")
            fails += not p
        a = conv(NO_RAISE_CUT[0])
        assert good.count(a) == 1, form
        p = no_raise_problems(good.replace(a, NO_RAISE_CUT[1]))
        print(f"  {form + ': --no-raise: a build without the raise':60s} {'ok' if not p else 'FAIL ' + str(p)}")
        fails += bool(p)
        p = no_raise_problems(good)
        print(f"  {form + ': --no-raise: a raise (297) in a stock build':60s} {'refused' if p else 'FAIL: passed'}")
        fails += not p
    ir = CLANG23.read_text()
    found = []
    p = problems(ir, found)
    ok = not p and found == CLANG23_FOUND
    print(f"  {'clang 23 DH+song extract (' + CLANG23.name + ')':60s} {'ok' if ok else 'FAIL ' + str(p or found)}")
    fails += not ok
    assert ir.count(CLANG23_UNGATED[0]) == 1
    p = problems(ir.replace(*CLANG23_UNGATED))
    print(f"  {'clang 23 extract, its Puya gate removed':60s} {'refused' if p else 'FAIL: passed'}")
    fails += not p
    p = no_raise_problems(ir)
    print(f"  {'clang 23 extract under --no-raise (it raises)':60s} {'refused' if p else 'FAIL: passed'}")
    fails += not p
    print("cpu396 IR check self-test: " + ("FAILED" if fails else "ok"))
    return 1 if fails else 0


def main(argv):
    if argv[1:] == ["--self-test"]:
        return self_test()
    if argv[1:2] == ["--no-raise"]:
        found = []
        bad = no_raise_problems(open(argv[2]).read(), found)
        for f in found + ["FAIL " + b for b in bad]:
            print("  " + f)
        print(f"cpu396 IR check --no-raise {argv[2]}: " + ("FAILED" if bad else "ok"))
        return 1 if bad else 0
    found = []
    bad = problems(open(argv[1]).read(), found)
    for f in found:
        print("  " + f)
    for b in bad:
        print("  FAIL", b)
    print(f"cpu396 IR check {argv[1]}: " + ("FAILED" if bad else "ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
