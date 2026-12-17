#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""fm1.toml cpu_clock = 396, checked on the source (sm B4c fix 1, hardened in fix 2 and B4d-2). A source check is a
guard against plain slips, not the proof: the compiled IR's check, tests/host/cpu396_ir_check.py, is the real one (the
trial build of the clk package runs it, and withdraws the package if it fails).
  - in base/device/main_fm1.c every fm1_clock_pll1(...) call is inside a bare `#if FM1B_CPU_396` block (not one that
    ORs in another condition: `#if FM1B_CPU_396 || defined(APP_FLASH_ID)` is in every LOOM-8 build) and inside the braces
    that `if (FM1B_CPU396_PART_OK(fm1b_jedec)) {` opens, those braces only, to their matching close (character by
    character, comments and strings masked: so `if (gate) {} {`, `if (gate) { } else {` and an empty gate fail);
  - fm1b_jedec is assigned exactly once: `fm1b_jedec = FL_FAR(fl_jedec_ram)();`;
  - with FM1B_CPU_396, fm1_cstart has an update-mode entry (fm1_enter_uboot, or its helpers enter_uboot, boot_bad,
    BOOT_BAD) and reaches one only after fm1_clock_restore, except on the escalation's own branch
    (`if (bootguard.failed >= 5u) {`, to the line that closes it: the deferred update mode did not get there, sm B4d-1),
    and radio.c's shim_reboot calls fm1_clock_restore before fm1_reboot (sm B4c fix 2).
The part rule itself (0x856014 only) is base/tests/flash_ok_test.c's.
  tests/host/cpu396_gate_test.py [main_fm1.c [radio.c]]
  tests/host/cpu396_gate_test.py --self-test   the check on small fixtures (each fault refused)"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GATE = "if (FM1B_CPU396_PART_OK(fm1b_jedec)) {"
ENTRY = re.compile(r"\b(fm1_enter_uboot|enter_uboot|boot_bad|BOOT_BAD)\s*\(")   # (update mode, B4d fix 1)
ESCALATE = "if (bootguard.failed >= 5u) {"          # (fm1_cstart's update mode at once: sm B4d-1)


def code_of(ln):
    """a line without its comments (one-line /* */ and //)"""
    return re.sub(r"/\*.*?\*/|//.*$|/\*.*$", "", ln)


def cpu396_view(text):
    """the lines as an FM1B_CPU_396 build sees them, as far as `#if FM1B_CPU_396 / #else / #endif` go (other
    conditionals kept whole); line numbers kept (dropped lines blank)"""
    out, stack = [], []
    for ln in text.splitlines():
        s = ln.strip()
        if re.match(r"#\s*if", s):
            stack.append("cpu" if re.match(r"#\s*if\s+FM1B_CPU_396\b", s) else "other")
            out.append("")
        elif re.match(r"#\s*else\b", s) and stack:
            stack[-1] = "cpu_else" if stack[-1] == "cpu" else stack[-1]
            out.append("")
        elif re.match(r"#\s*endif\b", s) and stack:
            stack.pop()
            out.append("")
        else:
            out.append("" if "cpu_else" in stack else ln)
    return out


def body_of(lines, head):
    """the lines of the function whose definition line starts with head, to its closing brace at column 0"""
    for i, ln in enumerate(lines):
        if ln.startswith(head):
            j = i + 1
            while j < len(lines) and lines[j] != "}":
                j += 1
            return lines[i:j + 1]
    return None


def masked(text):
    """text with its comments and string / character literals blanked (same length, newlines kept)"""
    def blank(m):
        return re.sub(r"[^\n]", " ", m.group(0))
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|' + r"'(?:\\.|[^'\\\n])*'", blank, text, flags=re.S)


def gated_spans(code):
    """[(open, close)]: the offsets of the brace each GATE opens (the `{` that ends GATE) and of the one matching it"""
    spans = []
    for m in re.finditer(re.escape(GATE), code):
        depth = 0
        for j in range(m.end() - 1, len(code)):
            if code[j] == "{":
                depth += 1
            elif code[j] == "}":
                depth -= 1
                if depth == 0:
                    spans.append((m.end() - 1, j))
                    break
    return spans


def problems(main_text, radio_text):
    bad = []
    lines = main_text.splitlines()
    blocks = [(m.start(), m.end()) for m in                       # (bare: `#if FM1B_CPU_396` and a comment at most)
              re.finditer(r"^#if FM1B_CPU_396[ \t]*(?:/\*[^\n]*)?$.*?^#endif", main_text, re.M | re.S)]
    code = masked(main_text)
    spans = gated_spans(code)
    for m in re.finditer(r"\bfm1_clock_pll1\s*\(", code):
        n = code.count("\n", 0, m.start()) + 1
        if not any(a <= m.start() < b for a, b in blocks):
            bad.append(f"main_fm1.c:{n}: fm1_clock_pll1 outside a bare #if FM1B_CPU_396")
        if not any(a < m.start() < b for a, b in spans):
            bad.append(f"main_fm1.c:{n}: fm1_clock_pll1 not inside the braces of {GATE}")
    sets = [ln.strip() for ln in lines if re.search(r"\bfm1b_jedec\s*=[^=]", code_of(ln))]
    if len(sets) != 1 or not sets[0].startswith("fm1b_jedec = FL_FAR(fl_jedec_ram)();"):
        bad.append(f"fm1b_jedec assigned {len(sets)} time(s): {sets} (want once, the fl_jedec_ram read)")
    cs = body_of(cpu396_view(main_text), "void fm1_cstart(void)")
    if cs is None:
        bad.append("no fm1_cstart")
    else:
        restored, esc, depth, uboots = False, None, 0, 0
        for ln in cs:
            code = code_of(ln)
            if esc is None and code.strip() == ESCALATE:
                esc = depth                         # (the escalation's own branch, to its closing brace)
            depth += code.count("{") - code.count("}")
            if esc is not None and depth <= esc:
                esc = None                          # (its closing line is outside it: cleared first, B4d fix 1)
            restored = restored or "fm1_clock_restore()" in code
            if ENTRY.search(code):
                uboots += esc is None
                if not restored and esc is None:
                    bad.append(f"fm1_cstart (cpu_clock = 396): `{ln.strip()}` before fm1_clock_restore")
        if not uboots:
            bad.append("fm1_cstart (cpu_clock = 396): no fm1_enter_uboot() after the restore (the deferred update "
                       "mode is gone)")
    rb = body_of(cpu396_view(radio_text), "void shim_reboot(void)")
    if rb is None:
        bad.append("radio.c: no shim_reboot body of its own with FM1B_CPU_396")
    else:
        code = "\n".join(code_of(ln) for ln in rb)
        r, b = code.find("fm1_clock_restore()"), code.find("fm1_reboot()")
        if r < 0 or b < 0 or r > b:
            bad.append("radio.c shim_reboot (cpu_clock = 396): fm1_clock_restore not before fm1_reboot")
    return bad


# ---------------------------------------------------------------------------------------------- self-test fixtures ---
GOOD_MAIN = """static uint32_t fm1b_jedec;
static void fm1_main(void)
{
#if FM1B_CPU_396
    fm1b_jedec = FL_FAR(fl_jedec_ram)();
#endif
#if FM1B_CPU_396
    if (FM1B_CPU396_PART_OK(fm1b_jedec)) {          /* the Puya only { */
        uint32_t f = irq_save();
        fm1_clock_pll1(297u);
        irq_restore(f);
    }
#endif
}
void fm1_cstart(void)
{
#if FM1B_CPU_396
    if (bootguard.failed >= 5u) {
        bootguard.failed = 0;
        fm1_enter_uboot();
    }
    if (bootguard.failed >= 4u)
        to_uboot = 1;
#else
    if (bootguard.failed >= 4u) {
        fm1_enter_uboot();
    }
#endif
#if FM1B_CPU_396
    fm1_clock_restore();
    if (to_uboot) {
        fm1_enter_uboot();
    }
#endif
}
"""
GOOD_RADIO = """#if FM1B_CPU_396
void shim_reboot(void)
{
    fm1_clock_restore();
    fm1_reboot();
}
#else
void shim_reboot(void) { fm1_reboot(); }
#endif
"""
RAISE = "    if (FM1B_CPU396_PART_OK(fm1b_jedec)) {          /* the Puya only { */\n        uint32_t f = irq_save();\n"
MUTANTS = {
    "if (1): the raise ungated": (RAISE, "    if (1) {\n        uint32_t f = irq_save();\n"),
    "an empty gate, then a block": (RAISE, "    if (FM1B_CPU396_PART_OK(fm1b_jedec)) ;\n    {\n        uint32_t f = irq_save();\n"),
    "`{} {`: the gate's braces empty": (RAISE, "    if (FM1B_CPU396_PART_OK(fm1b_jedec)) {} {\n        uint32_t f = irq_save();\n"),
    "`} else {`: the raise on the other parts": (RAISE, "    if (FM1B_CPU396_PART_OK(fm1b_jedec)) {\n    } else {\n        uint32_t f = irq_save();\n"),
    "the raise outside FM1B_CPU_396": ("#if FM1B_CPU_396\n    if (FM1B_CPU396_PART_OK", "#if 1\n    if (FM1B_CPU396_PART_OK"),
    "fm1b_jedec forced to the Puya": ("    fm1b_jedec = FL_FAR(fl_jedec_ram)();", "    fm1b_jedec = 0x856014u;"),
    "a second assignment": ("    fm1b_jedec = FL_FAR(fl_jedec_ram)();", "    fm1b_jedec = FL_FAR(fl_jedec_ram)();\n    fm1b_jedec = 0x856014u;"),
    "update mode before the restore": ("    fm1_clock_restore();\n    if (to_uboot) {", "    if (to_uboot) {"),
    "update mode early, outside the escalation's branch":
        ("    if (bootguard.failed >= 4u)\n        to_uboot = 1;\n#else", "    if (bootguard.failed >= 4u)\n        fm1_enter_uboot();\n#else"),
    "a raise under `#if FM1B_CPU_396 || defined(APP_FLASH_ID)`":
        ("#if FM1B_CPU_396\n    if (FM1B_CPU396_PART_OK", "#if FM1B_CPU_396 || defined(APP_FLASH_ID)\n    if (FM1B_CPU396_PART_OK"),
    "update mode through boot_bad before the restore":
        ("    if (bootguard.failed >= 4u)\n        to_uboot = 1;\n#else", "    if (bootguard.failed >= 4u)\n        boot_bad();\n#else"),
    "update mode through BOOT_BAD before the restore":
        ("    if (bootguard.failed >= 4u)\n        to_uboot = 1;\n#else", "    if (bootguard.failed >= 4u)\n        BOOT_BAD();\n#else"),
    "update mode on the escalation's closing-brace line":
        ("        fm1_enter_uboot();\n    }\n    if (bootguard.failed >= 4u)", "        ;\n    } fm1_enter_uboot();\n    if (bootguard.failed >= 4u)"),
    "no update mode in fm1_cstart": ("        fm1_enter_uboot();\n    }\n#endif\n}", "        ;\n    }\n#endif\n}"),
}
RADIO_MUTANTS = {
    "shim_reboot without the restore": ("    fm1_clock_restore();\n    fm1_reboot();", "    fm1_reboot();"),
    "no shim_reboot of its own with FM1B_CPU_396": ("#if FM1B_CPU_396\nvoid shim_reboot(void)\n{", "#if FM1B_CPU_396\nvoid shim_other(void)\n{"),
}


def self_test():
    fails = 0
    p = problems(GOOD_MAIN, GOOD_RADIO)
    print(f"  {'good':56s} {'ok' if not p else 'FAIL ' + str(p)}")
    fails += bool(p)
    for table, radio in ((MUTANTS, False), (RADIO_MUTANTS, True)):
        for name, (a, b) in table.items():
            src = GOOD_RADIO if radio else GOOD_MAIN
            assert src.count(a) == 1, name
            p = problems(GOOD_MAIN, src.replace(a, b)) if radio else problems(src.replace(a, b), GOOD_RADIO)
            print(f"  {name:56s} {'refused' if p else 'FAIL: passed'}")
            fails += not p
    print("cpu396 gate self-test: " + ("FAILED" if fails else "ok"))
    return 1 if fails else 0


def main(argv):
    if argv[1:] == ["--self-test"]:
        return self_test()
    m = Path(argv[1]) if len(argv) > 1 else ROOT / "base" / "device" / "main_fm1.c"
    r = Path(argv[2]) if len(argv) > 2 else ROOT / "base" / "device" / "radio.c"
    bad = problems(m.read_text(), r.read_text())
    for b in bad:
        print("  FAIL", b)
    print("cpu396 gate: " + ("FAILED" if bad else "ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
