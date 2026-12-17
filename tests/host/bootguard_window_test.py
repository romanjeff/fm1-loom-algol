#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The boot-loop guard's escalation (four failed starts: the chip's own update mode), emulated on the host from the
real source (sm B4d-1): fm1_cstart and boot_image are cut out of base/device/main_fm1.c as they are and compiled with
stubs for the hardware, once with FM1B_CPU_396 = 0 and once with 1. Each emulated start runs fm1_cstart; the bootguard
record lives on across starts (.noinit, as on a warm reset). Faults are injected at the window's points:
  irq   the start of the window (fm1_irq_init, after the bootguard's decision)
  copy  the RAM copy (the load images: _rt_load read)
  dec   boot_image's decoder (a boot-packed image)
  rest  the clock's restore (fm1_clock_restore, cpu_clock = 396 only)
A fault fires while the clock is raised (a reset under a boot loader that kept PLL1 at 396, `hot`: a hang at 396)
or, in the `cold` rows, whatever the clock (a fault at stock: the window itself broken). The outcomes of a start: UBOOT
(fm1_enter_uboot; the 396 build also prints the clock then, stock or 396), APP, SAFE (fm1_main, safe mode or not),
RESET (a fault: the watchdog's reset). The app itself may crash at its start (RESET) or come up: the app clears
`pending` and `failed` after 30 s (fm1_main), safe mode only `pending` after 10 s.
  tests/host/bootguard_window_test.py [main_fm1.c]   exit 0: every scenario as expected in both builds"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r"""
#include <stdint.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FM1B_CPU2 0
#define FM1B_CACHE_RAM 0
#define BOOT_LZMA_MAGIC 0x31414D4Cu
#define BOOT_LZMA_PROBS 16u
#define BOOTGUARD_MAGIC 0x42475244u
enum { FM1_GUARD_STACK = 1, FM1_GUARD_WRITE = 2, FM1_GUARD_BUS = 4, FM1_GUARD_PC = 8 };
struct bootguard_s { uint32_t magic, failed, pending; } bootguard;
static struct { uint8_t p3_rst; uint32_t rst_src; uint8_t wdt_con; } fm1_boot;
static struct { uint32_t stage; } fm1b_dbg;
static uint32_t wdt_stage;
static uint8_t safe_mode;
enum { R_RESET = 1, R_UBOOT, R_APP, R_SAFE };
static jmp_buf jb;
static int clk396, uboot396, fault_at, fault_cold, packed, bad_image;
static const char *FP[] = {"none", "irq", "copy", "dec", "rest"};
static void fault_point(int p) { if (fault_at == p && (clk396 || fault_cold)) longjmp(jb, R_RESET); }
static void fm1_time_init(void) {}
static void fm1_reset_reason(void) {}
static void fm1_wdt_arm(int t) { (void)t; }
static void fm1_irq_init(void) { fault_point(1); }
static void fm1_mailbox_clear(void) {}
static void fm1_guard_enable(int w) { (void)w; }
static void fm1_clock_restore(void) { fault_point(4); clk396 = 0; }
static void fm1_enter_uboot(void) { uboot396 = clk396; longjmp(jb, R_UBOOT); }
static void fm1_main(void) { longjmp(jb, safe_mode ? R_SAFE : R_APP); }
static uint32_t bss_a[4], data_a[4], datal_a[4], rt_a[8], rtl_a[8], pool_a[4];
static uint8_t xip_end_a[1];
static int boot_lzma(uint8_t *d, uint32_t n, const uint8_t *s, uint32_t p, uint16_t *t)
{ (void)d; (void)n; (void)s; (void)p; (void)t; fault_point(3); return !bad_image; }
static uint32_t *rt_load_of(void)                  /* (packed: two records, .ram_text's 32 bytes then .data's 16) */
{
    static const uint32_t P[8] = {BOOT_LZMA_MAGIC, 0, 32, 0, BOOT_LZMA_MAGIC, 0, 16, 0};
    fault_point(2);
    if (packed)
        memcpy(rtl_a, P, sizeof P);
    else
        memset(rtl_a, 0, sizeof rtl_a);
    return rtl_a;
}
#define _bss_start bss_a
#define _bss_end (bss_a + 4)
#define _data_start data_a
#define _data_end (data_a + 4)
#define _data_load datal_a
#define _rt_start rt_a
#define _rt_end (rt_a + 8)
#define _rt_load (rt_load_of())
#define _pool_start pool_a
#define _pool_end (pool_a + 4)
#define _app_xip_end ((uint8_t *)(uintptr_t)-1)
/* ---- the source, as it is ---- */
@SOURCE@
/* ---- the scenario driver: one start per line of stdin: "HOT FAULT APPCRASH PACKED BAD COLD" (0/1, a point's number);
 * prints the outcome, the clock at UBOOT, the record after */
int main(void)
{
    int hot, fa, crash, pk, bad, cold;
    bootguard.magic = 0;
    while (scanf("%d %d %d %d %d %d", &hot, &fa, &crash, &pk, &bad, &cold) == 6) {
        int r;
        clk396 = hot, fault_at = fa, packed = pk, bad_image = bad, fault_cold = cold, uboot396 = -1;
        if (!(r = setjmp(jb)))
            fm1_cstart();
        if ((r == R_APP || r == R_SAFE) && !crash) { /* up: a crash at its start keeps the counters; else */
            bootguard.pending = 0;                   /* (safe mode's 10 s rule) */
            if (r == R_APP)
                bootguard.failed = 0;                /* (fm1_main's 30 s rule: pending and failed) */
        }
        printf("%s %d %u %u\n", r == R_RESET ? "RESET" : r == R_UBOOT ? "UBOOT" : r == R_APP ? "APP" : r == R_SAFE ? "SAFE" : "?",
               uboot396, (unsigned)bootguard.failed, (unsigned)bootguard.pending);
    }
    return 0;
}
"""


def source_part(text):
    """from boot_image's comment (boot_image, its helpers) through fm1_cstart's closing brace"""
    a = text.index("/* one boot-packed load image")          # (its comment: what goes with it, boot_bad, after it)
    text.index("static __attribute__((noinline)) const uint32_t *boot_image(", a)
    b = text.index("\nvoid fm1_cstart(void)\n", a)
    c = text.index("\n}\n", b)
    return text[a:c + 3]


def build(main_text, cpu396, work):
    c = Path(work) / f"bg{cpu396}.c"
    exe = Path(work) / f"bg{cpu396}"
    c.write_text(f"#define FM1B_CPU_396 {cpu396}\n" + HARNESS.replace("@SOURCE@", source_part(main_text)))
    r = subprocess.run(["cc", "-O1", "-w", "-o", str(exe), str(c)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit("bootguard harness does not compile:\n" + r.stderr[-3000:])
    return exe


def run(exe, starts):
    """starts: [(hot, fault, appcrash, packed, bad[, cold])]: [(outcome, clock at uboot, failed, pending)]"""
    inp = "".join(" ".join(str(x) for x in (tuple(s) + (0,) * (6 - len(s)))) + "\n" for s in starts)
    out = subprocess.run([str(exe)], input=inp, capture_output=True, text=True, check=True).stdout.split("\n")
    return [tuple(int(x) if i else x for i, x in enumerate(ln.split())) for ln in out if ln.strip()]


IRQ, COPY, DEC, REST = 1, 2, 3, 4


def first_uboot(res):
    """(the start's number from 1, the clock then) of the first UBOOT, or None"""
    for i, r in enumerate(res):
        if r[0] == "UBOOT":
            return i + 1, r[1]
    return None


def scenarios(exe, cpu396):
    """[(name, ok, detail)]"""
    out = []

    def check(name, ok, res):
        u = first_uboot(res)
        clk = (f", clock {'396' if u[1] == 1 else 'stock'}" if cpu396 else "") if u else ""
        at = f" [first UBOOT: start {u[0]}{clk}]" if u else " [no UBOOT]"
        out.append((name, ok, " ".join(r[0] for r in res[:12]) + (" ..." if len(res) > 12 else "") + at))

    # 1. the app (and then safe mode) crashes at every start: update mode at the fifth, at the stock clock
    for hot in (0, 1) if cpu396 else (0,):           # (hot: only a cpu_clock = 396 build raises the clock)
        res = run(exe, [(hot, 0, 1, 0, 0)] * 8)
        u = first_uboot(res)
        check(f"crash every start ({'hot' if hot else 'cold'}): UBOOT at start 5, stock", u == (5, 0), res)
    # 2. a good app: never update mode
    res = run(exe, [(1, 0, 0, 0, 0)] * 8)
    check("good app: no UBOOT", first_uboot(res) is None and all(r[0] == "APP" for r in res), res)
    # 3. a fault inside the window at every start (hot: a hang at 396 in the RAM copy, the decoder, the restore):
    #    update mode still comes, in a few starts (the escalation is not lost)
    for fa, packed in ((IRQ, 0), (COPY, 0), (DEC, 1), (REST, 0)):
        res = run(exe, [(1, fa, 1, packed, 0)] * 40)
        u = first_uboot(res)
        check(f"fault in the window every start ({['', 'irq', 'copy', 'dec', 'rest'][fa]}): UBOOT within 6 starts",
              u is not None and u[0] <= 6, res)
    #    ... and at stock (cold: the window broken whatever the clock): the same
    for fa, packed in ((IRQ, 0), (COPY, 0), (DEC, 1), (REST, 0)):
        res = run(exe, [(0, fa, 1, packed, 0, 1)] * 40)
        u = first_uboot(res)
        check(f"fault at stock in the window every start ({['', 'irq', 'copy', 'dec', 'rest'][fa]}): UBOOT within 6 "
              f"starts", u is not None and u[0] <= 6 and (not cpu396 or u[1] == 0), res)
    # 4. one fault in the window at the start that escalates, then none: update mode at the next start
    res = run(exe, [(1, 0, 1, 0, 0)] * 4 + [(1, COPY, 1, 0, 0)] + [(1, 0, 1, 0, 0)] * 6)
    u = first_uboot(res)
    check("one fault in the window at start 5: UBOOT at start 6", u is not None and u[0] <= 6, res)
    # 5. after update mode (the record kept, a warm reset), a good app starts as the app: the counters were cleared
    for name, pre in (("escalation", [(1, 0, 1, 0, 0)] * 5),
                      ("window fault", [(1, COPY, 1, 0, 0)] * 6),
                      ("bad packed image while due", [(1, 0, 1, 0, 0)] * 4 + [(1, 0, 1, 1, 1)])):
        res = run(exe, pre + [(1, 0, 0, 0, 0)] * 3)
        u = first_uboot(res)
        tail = res[len(pre):]
        check(f"after UBOOT ({name}): the next start is the app", u is not None and u[0] <= len(pre)
              and all(r[0] == "APP" for r in tail), res)
    # 6. a packed image that does not unpack: update mode at once
    res = run(exe, [(0, 0, 0, 1, 1)])
    check("bad packed image: UBOOT at start 1", first_uboot(res) == (1, 0), res)
    # 6b. one failed start, then a damaged image (update mode at once), then a good image installed (the record kept):
    #     the 396 build's boot_bad clears the counters (an update mode chosen, not a failed start), so the app starts;
    #     the stock build (BOOT_BAD() is fm1_enter_uboot, as it always was) counts the start that went to update mode
    res = run(exe, [(0, 0, 1, 0, 0)] + [(0, 0, 0, 1, 1)] + [(0, 0, 0, 0, 0)] * 2)
    want = ["APP", "UBOOT", "APP", "APP"] if cpu396 else ["APP", "UBOOT", "SAFE", "SAFE"]
    check("a failed start, a damaged image, a reinstall: " + " ".join(want[2:]), [r[0] for r in res] == want, res)
    # 7. two failed starts: safe mode at the third (unchanged)
    res = run(exe, [(0, 0, 1, 0, 0)] * 3)
    check("two failed starts: SAFE at start 3", [r[0] for r in res] == ["APP", "APP", "SAFE"], res)
    return out


def main(argv):
    path = Path(argv[1]) if len(argv) > 1 else ROOT / "base" / "device" / "main_fm1.c"
    text = path.read_text()
    fails = 0
    with tempfile.TemporaryDirectory() as work:
        for cpu396 in (0, 1):
            exe = build(text, cpu396, work)
            for name, ok, detail in scenarios(exe, cpu396):
                print(f"  {'ok  ' if ok else 'FAIL'} FM1B_CPU_396={cpu396} {name}: {detail}")
                fails += not ok
    print("bootguard window: " + ("FAILED" if fails else "ok"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
