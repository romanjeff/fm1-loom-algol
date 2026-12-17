/* SPDX-License-Identifier: GPL-3.0-only */
/* The fault-class torture kernels (up U12e; a dev build only: XY_SELFTEST=1, included by app/selftest.c). felucca-bsp
 * docs/CPU.md: on the FM-1 a 32x32->64-bit multiply (`r9_r8 = r6 * r7 (s)`) among 16-bit loads now and then leaves a
 * register a bit off. base/tools/build.py's LLVM package gate blocks such code by a static rule (mul64_xscan: a 16-bit
 * load within W = 4 instructions of the multiply, across calls and returns too); W and the call boundary are heuristics.
 * These kernels measure them on the device, each shape exactly as written (inline pi32 assembly: the instructions
 * between the multiply and the load are the test, so no compiler may move them; build.py's mmio_check lets this file
 * alone carry inline assembly, and its mul64 gate exempts these functions' sites, both only under XY_SELFTEST):
 *   k0 POSITIVE  selftest_mul_k0: a 64-bit multiply inline with a 16-bit load d instructions before it and another d
 *                after it (CPU.md's failing shape; the scan: HIT for d <= 4)
 *   k1 XCALL     selftest_mul_k1: a 16-bit load d instructions before a call of selftest_mul_h1, whose multiply is its
 *                first instruction (mod12's -O2 shape; the scan: XHIT on h1 for d <= 4; the call not counted)
 *   k2 XRET      selftest_mul_k2: selftest_mul_h2's multiply 1 before its return, a 16-bit load the (d-1)th instruction
 *                after the call (the scan's distance d, the return counted: d >= 2; XHIT on h2 for d <= 4)
 *   k3 NEAR32    selftest_mul_k3: k0 with 32-bit loads (the scan: near32 for d <= 4)
 *   k4 NEGATIVE  selftest_mul_k4: k0 with a 32-bit multiply in its place (no 64-bit multiply: the scan sees none)
 *   k5 K0B       selftest_mul_k5: k0 with the load before only (its load after a filler: d = 1..9, the scan: HIT for
 *                d <= 4): the positive control of k1's direction (up U12e fix, review I2; k1 at d is d + 1 from its
 *                load in time, the call between: tools/torture_read.py plans k1 at d from k5 at d + 1)
 *   k6 K0A       selftest_mul_k6: k0 with the load after only (its load before a filler; HIT for d <= 4): the positive
 *                control of k2's direction (k2 at d from k6 at d)
 * Distances are the scan's (base/tools/build.py mul64_xscan): instructions from the multiply to the load, the load
 * counted, a call not counted, a return counted. A block is one asm statement: 9 instructions with no load first (the
 * operands in, the filler count zeroed, 6 fillers: whatever the compiler put before is at least 9 + d away), then
 * STM_U shapes, each followed by 8 fillers and the four stores of its results (the stores use the product: the
 * multiply is done by then), then the filler count and sp stored. A filler is `r5 = r5 + 1` (no load, nothing of the
 * product's): the block's count of them is checked too, as a register the fault could hit. k1 and k2 keep rets on the
 * stack around the block (their calls write it), popped after everything else (a pop is a 32-bit load: 9 or more
 * after the last multiply).
 * Every result is checked against a 32-bit recomputation (stm_ref: 16-bit limbs, no 64-bit multiply) made before the
 * run; the loaded values against the tables; the filler count; sp against the first block's (its shadow); the
 * kernel's loop counter and pair index against shadow copies kept in memory (stm_check, every block). A crash or a
 * restart counts as a failure too: tools/torture_read.py reads the boot count (stm_boots, .noinit) and the crash
 * history before and after a run.
 * SysEx (app/samples.c TORTURE 30, F0 7D 46 4C 1E ... F7; the self-test boot only, never in its first 31 s):
 *   1E k d s_lo s_hi -> 1E 0 k d rc, the boot count (5), uptime ms (5), the run's number (2): kernel k (0..6) at d
 *                       (1..8; k2 2..8; k5 1..9) for s seconds (14 bits, 1..16383), in slices of at most 1 s
 *                       (STM_SLICE_TICKS: 0.5 s; STM_SLICE_BLKS a backstop under 1 s; the main loop between them: the
 *                       platform feeds the watchdog, USB polled). rc 0 started,
 *                       1 not a self-test boot, 2 the boot's first 31 s (main_fm1.c: a crash then is a failed start),
 *                       3 bad k / d / s, 4 a run going on. The self-test's cases wait while a run goes on.
 *   (at its end)     -> 1E 1 k d, s (2), iterations, mismatches, the first failing iteration, then the mismatches by
 *                       kind: product, load, filler count, sp, loop counter, then slices, the longest slice's ticks
 *                       (24 MHz), the boot count (5 x 7 bits each), the run's number (2)
 *   1E 127           -> 1E 2 state (0 a normal boot, 1 a self-test boot with no run yet, 2 running, 3 the last run
 *                       done), k, d, s (2), elapsed ms (5), then as 1E 1 from iterations to the boot count, uptime ms
 *                       (5), the run's number (2), the self-test's cases done and their number (2 each)
 * An iteration is one checked multiply (a shape); the first failing iteration counts from 0. */

#define STM_NK 7
#define STM_DMAX 8                             /* (k5: 9, k1's distance in time at its d 8) */
#define STM_U 2                                /* shapes a block */
#define STM_NP 64                              /* operand pairs */
#define STM_BLK 128u                           /* blocks a kernel call (~0.1 ms) */
#define STM_MIN_MS 31000u                      /* main_fm1.c clears a start's pending failure after 30 s */
#define STM_BOOTS_MAGIC 0x54424F4Fu            /* "OOBT" */
#ifdef PLAT_HOST
static uint32_t stm_slice_ticks = 50000000u;   /* (the host's plat_cycles: ns / 10; host command torture_slice) */
static uint32_t stm_slice_blks = 1024u;        /* (and a cap: plat_cycles is 0 under LOOM_LOAD) */
#define STM_SLICE_TICKS stm_slice_ticks
#define STM_SLICE_BLKS stm_slice_blks
#else
#define STM_SLICE_TICKS 12000000u              /* 0.5 s of plat_cycles' 24 MHz */
#define STM_SLICE_BLKS 0x00100000u             /* the backstop (up U12e fix, review M1): ~0.85 s of blocks at ~0.8 us,
                                                * under the ~8 s watchdog should plat_cycles stop */
#endif

typedef struct { uint32_t v[STM_U][4]; uint32_t fill, sp; } stm_out_t;   /* a shape: lo, hi, the load before, after */
_Static_assert(sizeof(stm_out_t) == 40, "the asm's offsets: 16 a shape, the filler count at 32, sp at 36");
static STX_BSS struct {
    int32_t a[STM_NP], b[STM_NP];
    uint32_t lo[STM_NP], hi[STM_NP];           /* stm_ref's: the products, 32 bits at a time */
    uint32_t w[16];                            /* k3's 32-bit loads */
    uint16_t h[16];                            /* the 16-bit loads */
    stm_out_t o;                               /* a block's results (the asm's stores) */
    uint32_t sp0, ctr_n, ctr_j, fill_want, j;
    uint8_t on, state, k, d;
    uint32_t secs, t0, slices, slice_max, runs;
    uint64_t iters, first;
    uint32_t mism, bad[5];                     /* product, load, filler count, sp, loop counter */
} stm;
static STX_BSS uint32_t stm_nrun;              /* the runs of this boot (a start's memset of stm forgets its own) */
static volatile struct { uint32_t magic, n; } stm_boots STX_NOINIT;   /* the boots of this power-on (a warm restart keeps
                                                                     * it: a crash, a watchdog, plat_restart) */
#ifdef PLAT_HOST
static uint32_t stm_inj_what, stm_inj_at = 0xFFFFFFFFu;   /* (host: torture_inject: one fault at an iteration) */
#endif

/* ---- the kernels' text ---- */
#define STM_S_(x) #x
#define STM_S(x) STM_S_(x)
#define STM_FILL(n) ".rept " n "\n\tr5 = r5 + 1\n\t.endr\n\t"
#define STM_HEAD "r6 = %[a]\n\tr7 = %[b]\n\tr5 = 0\n\t" STM_FILL("6")
#define STM_TAIL "r13 = sp\n\t[%[o]+32] = r5\n\t[%[o]+36] = r13\n\t"
#define STM_ST(s) "[%[o]+(" #s ")*16] = r8\n\t[%[o]+(" #s ")*16+4] = r9\n\t[%[o]+(" #s ")*16+8] = r10\n\t" \
                  "[%[o]+(" #s ")*16+12] = r11\n\t"
#define STM_LH(r, s) r " = h[%[h]+(" #s ")*2] (u)\n\t"           /* stm.h[s] */
#define STM_LW(r, s) r " = [%[w]+(" #s ")*4]\n\t"                 /* stm.w[s] */
#define STM_M64 "r9_r8 = r6 * r7 (s)\n\t"
#define STM_K0S(D, s) STM_LH("r10", s) STM_FILL(#D "-1") STM_M64 STM_FILL(#D "-1") STM_LH("r11", s + 4) STM_FILL("8") STM_ST(s)
#define STM_K1S(D, s) STM_LH("r10", s) STM_FILL(#D "-1") "call selftest_mul_h1\n\t" STM_FILL("8") STM_ST(s)
#define STM_K2S(D, s) "call selftest_mul_h2\n\t" STM_FILL(#D "-2") STM_LH("r11", s + 4) STM_FILL("8") STM_ST(s)
#define STM_K3S(D, s) STM_LW("r10", s) STM_FILL(#D "-1") STM_M64 STM_FILL(#D "-1") STM_LW("r11", s + 4) STM_FILL("8") STM_ST(s)
#define STM_K4S(D, s) STM_LH("r10", s) STM_FILL(#D "-1") "r8 = r6 * r7\n\t" STM_FILL(#D "-1") STM_LH("r11", s + 4) \
                      STM_FILL("8") STM_ST(s)
/* k5 / k6: k0 with one of its loads a filler (the same instructions in the same places otherwise) */
#define STM_K5S(D, s) STM_LH("r10", s) STM_FILL(#D "-1") STM_M64 STM_FILL(#D) STM_FILL("8") STM_ST(s)
#define STM_K6S(D, s) STM_FILL(#D) STM_M64 STM_FILL(#D "-1") STM_LH("r11", s + 4) STM_FILL("8") STM_ST(s)
#define STM_PUSH "[--sp] = {rets}\n\t"
#define STM_POP "{rets} = [sp++]\n\t"
#define STM_K0(D) STM_HEAD STM_K0S(D, 0) STM_K0S(D, 1) STM_TAIL
#define STM_K1(D) STM_PUSH STM_HEAD STM_K1S(D, 0) STM_K1S(D, 1) STM_TAIL STM_POP
#define STM_K2(D) STM_PUSH STM_HEAD STM_K2S(D, 0) STM_K2S(D, 1) STM_TAIL STM_POP
#define STM_K3(D) STM_HEAD STM_K3S(D, 0) STM_K3S(D, 1) STM_TAIL
#define STM_K4(D) STM_HEAD STM_K4S(D, 0) STM_K4S(D, 1) STM_TAIL
#define STM_K5(D) STM_HEAD STM_K5S(D, 0) STM_K5S(D, 1) STM_TAIL
#define STM_K6(D) STM_HEAD STM_K6S(D, 0) STM_K6S(D, 1) STM_TAIL
_Static_assert(STM_U == 2, "STM_K*: two shapes a block");
/* the fillers a block: the head's 6, then each shape's */
static uint32_t stm_fills(uint32_t k, uint32_t d)
{
    uint32_t s = k == 1 ? d - 1u + 8u : k == 2 ? d - 2u + 8u : k >= 5u ? 2u * (d - 1u) + 1u + 8u : 2u * (d - 1u) + 8u;
    return 6u + STM_U * s;
}
static uint32_t stm_dmin(uint32_t k) { return k == 2u ? 2u : 1u; }
static uint32_t stm_dmax(uint32_t k) { return k == 5u ? STM_DMAX + 1u : STM_DMAX; }

static __attribute__((noinline)) void stm_check(uint32_t j, uint32_t n);
#ifndef PLAT_HOST
/* the helpers (the scan: their multiply 0 and 1 instructions from their start and end) */
__asm__(".section .text.selftest_mul_h1,\"ax\",@progbits\n"
        "\t.globl selftest_mul_h1\n"
        "\t.type selftest_mul_h1,@function\n"
        "selftest_mul_h1:\n"
        "\tr9_r8 = r6 * r7 (s)\n"
        "\trts\n"
        "\t.size selftest_mul_h1, .-selftest_mul_h1\n"
        "\t.previous\n");
__asm__(".section .text.selftest_mul_h2,\"ax\",@progbits\n"
        "\t.globl selftest_mul_h2\n"
        "\t.type selftest_mul_h2,@function\n"
        "selftest_mul_h2:\n"
        "\tr9_r8 = r6 * r7 (s)\n"
        "\trts\n"
        "\t.size selftest_mul_h2, .-selftest_mul_h2\n"
        "\t.previous\n");
#define STM_IN [a] "r"(stm.a[j]), [b] "r"(stm.b[j]), [h] "r"(stm.h), [w] "r"(stm.w), [o] "r"(&stm.o)
#define STM_CLOB "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r13", "memory"
/* (up U12e fix, review M1: n <= STM_BLK bounds a call when the fault hits the counter, CPU.md's + 0x00800000; the
 * kernel returns n, which stm_slice checks is 0) */
#define STM_RUN(TEXT)                                                                                          \
    for (; n && n <= STM_BLK; n--, j = (j + 1u) & (STM_NP - 1u)) {                                             \
        __asm__ volatile(TEXT : : STM_IN : STM_CLOB);                                                          \
        stm_check(j, n);                                                                                       \
    }
#else
/* the host: the same results computed in C (no pi32 there), one fault injected where torture_inject asks */
static void stm_emul(uint32_t k, uint32_t d, uint32_t j)
{
    for (uint32_t s = 0; s < STM_U; s++) {
        int64_t p = (int64_t)stm.a[j] * stm.b[j];
        uint32_t *v = stm.o.v[s];
        v[0] = k == 4 ? (uint32_t)stm.a[j] * (uint32_t)stm.b[j] : (uint32_t)(uint64_t)p;
        v[1] = (uint32_t)((uint64_t)p >> 32);
        v[2] = k == 3 ? stm.w[s] : k == 2 || k == 6 ? 0u : stm.h[s];          /* (k2, k6: no load before) */
        v[3] = k == 3 ? stm.w[s + 4] : k == 1 || k == 5 ? 0u : stm.h[s + 4];  /* (k1, k5: no load after) */
        if (stm.iters + s == stm_inj_at && stm_inj_what == 1)
            v[0] ^= 1u << 5;
        if (stm.iters + s == stm_inj_at && stm_inj_what == 6)
            v[1] ^= 1u << 23;                  /* (the product's high word) */
        if (stm.iters + s == stm_inj_at && stm_inj_what == 2)
            v[k == 2 || k == 6 ? 3 : 2] ^= 1u;
    }
    stm.o.fill = stm_fills(k, d) + (stm_inj_what == 3 && stm.iters <= stm_inj_at && stm_inj_at < stm.iters + STM_U);
    stm.o.sp = 0x01C40000u + 4u * (stm_inj_what == 4 && stm.iters <= stm_inj_at && stm_inj_at < stm.iters + STM_U);
    if (stm_inj_what == 5 && stm.iters <= stm_inj_at && stm_inj_at < stm.iters + STM_U)
        stm.ctr_n ^= 0x00800000u;              /* (CPU.md's: a counter off by bit 23; here its shadow) */
}
#define STM_RUN(K)                                                                                             \
    for (; n && n <= STM_BLK; n--, j = (j + 1u) & (STM_NP - 1u)) {                                             \
        stm_emul(K, d, j);                                                                                     \
        stm_check(j, n);                                                                                       \
        if (stm_inj_what == 7 && stm.iters - STM_U <= stm_inj_at && stm_inj_at < stm.iters)                    \
            n += 0x00800000u;                  /* (7: CPU.md's counter fault on the kernel's own counter) */    \
    }
#endif
#ifndef PLAT_HOST
#define STM_CASES(K)                                                                                           \
    switch (d) {                                                                                               \
    case 1: STM_RUN(K(1)) break;                                                                               \
    case 2: STM_RUN(K(2)) break;                                                                               \
    case 3: STM_RUN(K(3)) break;                                                                               \
    case 4: STM_RUN(K(4)) break;                                                                               \
    case 5: STM_RUN(K(5)) break;                                                                               \
    case 6: STM_RUN(K(6)) break;                                                                               \
    case 7: STM_RUN(K(7)) break;                                                                               \
    case 8: STM_RUN(K(8)) break;                                                                               \
    default: break;                                                                                            \
    }
#define STM_CASES2(K)                                                                                          \
    switch (d) {                                                                                               \
    case 2: STM_RUN(K(2)) break;                                                                               \
    case 3: STM_RUN(K(3)) break;                                                                               \
    case 4: STM_RUN(K(4)) break;                                                                               \
    case 5: STM_RUN(K(5)) break;                                                                               \
    case 6: STM_RUN(K(6)) break;                                                                               \
    case 7: STM_RUN(K(7)) break;                                                                               \
    case 8: STM_RUN(K(8)) break;                                                                               \
    default: break;                                                                                            \
    }
#define STM_CASES9(K)                                                                                          \
    switch (d) {                                                                                               \
    case 1: STM_RUN(K(1)) break;                                                                               \
    case 2: STM_RUN(K(2)) break;                                                                               \
    case 3: STM_RUN(K(3)) break;                                                                               \
    case 4: STM_RUN(K(4)) break;                                                                               \
    case 5: STM_RUN(K(5)) break;                                                                               \
    case 6: STM_RUN(K(6)) break;                                                                               \
    case 7: STM_RUN(K(7)) break;                                                                               \
    case 8: STM_RUN(K(8)) break;                                                                               \
    case 9: STM_RUN(K(9)) break;                                                                               \
    default: break;                                                                                            \
    }
#define STM_KFN(name, cases, K, kn) \
    __attribute__((noinline)) uint32_t name(uint32_t d, uint32_t n, uint32_t j) { cases(K) return n; }
#else
#define STM_KFN(name, cases, K, kn) \
    __attribute__((noinline)) uint32_t name(uint32_t d, uint32_t n, uint32_t j) { STM_RUN(kn) return n; }
#endif
uint32_t selftest_mul_k0(uint32_t d, uint32_t n, uint32_t j);   /* (each returns its counter: 0 when it ran n blocks) */
uint32_t selftest_mul_k1(uint32_t d, uint32_t n, uint32_t j);
uint32_t selftest_mul_k2(uint32_t d, uint32_t n, uint32_t j);
uint32_t selftest_mul_k3(uint32_t d, uint32_t n, uint32_t j);
uint32_t selftest_mul_k4(uint32_t d, uint32_t n, uint32_t j);
uint32_t selftest_mul_k5(uint32_t d, uint32_t n, uint32_t j);
uint32_t selftest_mul_k6(uint32_t d, uint32_t n, uint32_t j);
STM_KFN(selftest_mul_k0, STM_CASES, STM_K0, 0)
STM_KFN(selftest_mul_k1, STM_CASES, STM_K1, 1)
STM_KFN(selftest_mul_k2, STM_CASES2, STM_K2, 2)
STM_KFN(selftest_mul_k3, STM_CASES, STM_K3, 3)
STM_KFN(selftest_mul_k4, STM_CASES, STM_K4, 4)
STM_KFN(selftest_mul_k5, STM_CASES9, STM_K5, 5)
STM_KFN(selftest_mul_k6, STM_CASES, STM_K6, 6)

/* ---- the checks ---- */
static void stm_fail(uint32_t kind, uint32_t s)
{
    if (!stm.mism)
        stm.first = stm.iters + s;
    stm.mism++;
    stm.bad[kind]++;
}
static __attribute__((noinline)) void stm_check(uint32_t j, uint32_t n)
{
    const stm_out_t *o = &stm.o;
    for (uint32_t s = 0; s < STM_U; s++) {
        if (o->v[s][0] != stm.lo[j] || (stm.k != 4 && o->v[s][1] != stm.hi[j]))
            stm_fail(0, s);
        if ((stm.k != 2 && stm.k != 6 && o->v[s][2] != (stm.k == 3 ? stm.w[s] : stm.h[s])) ||
            (stm.k != 1 && stm.k != 5 && o->v[s][3] != (stm.k == 3 ? stm.w[s + 4] : stm.h[s + 4])))
            stm_fail(1, s);
    }
    if (o->fill != stm.fill_want)
        stm_fail(2, 0);
    if (!stm.sp0)
        stm.sp0 = o->sp;                       /* (the shadow: the first block's) */
    else if (o->sp != stm.sp0)
        stm_fail(3, 0);
    if (n != stm.ctr_n || j != stm.ctr_j)
        stm_fail(4, 0);
    stm.ctr_n = n - 1u;
    stm.ctr_j = (j + 1u) & (STM_NP - 1u);
    stm.iters += STM_U;
}

/* a * b, signed, from 16-bit limbs (no 64-bit multiply: the reference must not share the fault; volatile limbs keep
 * the optimiser from folding the ladder back into one) */
static void stm_ref(int32_t a, int32_t b, uint32_t *lo, uint32_t *hi)
{
    volatile uint32_t q[4];
    uint32_t ua = a < 0 ? 0u - (uint32_t)a : (uint32_t)a, ub = b < 0 ? 0u - (uint32_t)b : (uint32_t)b;
    uint32_t p00, p01, p10, p11, mid, l, h;
    q[0] = ua & 0xFFFFu, q[1] = ua >> 16, q[2] = ub & 0xFFFFu, q[3] = ub >> 16;
    p00 = q[0] * q[2], p01 = q[0] * q[3], p10 = q[1] * q[2], p11 = q[1] * q[3];
    mid = (p00 >> 16) + (p01 & 0xFFFFu) + (p10 & 0xFFFFu);
    l = (p00 & 0xFFFFu) | mid << 16;
    h = p11 + (p01 >> 16) + (p10 >> 16) + (mid >> 16);
    if ((a < 0) != (b < 0)) {
        l = ~l + 1u;
        h = ~h + (l == 0u);
    }
    *lo = l, *hi = h;
}
static void stm_setup(void)                    /* the run's tables: operands with every sign and width, the loads' values */
{
    uint32_t x = 0x2545F491u;
    for (int i = 0; i < STM_NP; i++) {
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        stm.a[i] = (int32_t)(i & 1 ? x : x >> (i & 31));
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        stm.b[i] = (int32_t)(i & 2 ? x | 0x80000000u : x >> (i >> 1 & 31));
        stm_ref(stm.a[i], stm.b[i], &stm.lo[i], &stm.hi[i]);
    }
    for (int i = 0; i < 16; i++) {
        x ^= x << 13, x ^= x >> 17, x ^= x << 5;
        stm.h[i] = (uint16_t)(x | 0x8001u);    /* (a high bit set: a sign-extended load would differ) */
        stm.w[i] = x;
    }
}

/* ---- the run ---- */
static void stm_boot(void)                     /* app_init, every boot of this build (stx_boot_check) */
{
    if (stm_boots.magic != STM_BOOTS_MAGIC) {
        stm_boots.magic = STM_BOOTS_MAGIC;
        stm_boots.n = 0;
    }
    stm_boots.n++;
    memset(&stm, 0, sizeof stm);               /* (the device's .bss is zero; the host's restart keeps its RAM) */
    stm_nrun = 0;
}
static void stm_num64(uint64_t v)              /* 5 x 7 bits, saturated */
{
    uint64_t m = ((uint64_t)1 << 35) - 1u;
    v = v > m ? m : v;
    rp_num((uint32_t)v, 4);
    rp_byte((uint32_t)(v >> 28));
}
static void stm_results(void)                  /* 1E 1's and 1E 2's common part */
{
    stm_num64(stm.iters);
    rp_num(stm.mism, 5);
    stm_num64(stm.first);
    for (int i = 0; i < 5; i++)
        rp_num(stm.bad[i], 5);
    rp_num(stm.slices, 5);
    rp_num(stm.slice_max, 5);
    rp_num(stm_boots.n, 5);
}
static void stm_slice(void)                    /* stx_frame: a slice of the run (at most ~0.5 s), then back to the loop */
{
    uint32_t t0 = plat_cycles(), nb = 0, dt, left;
    do {
        stm.ctr_n = STM_BLK;
        stm.ctr_j = stm.j;
        switch (stm.k) {
        case 0: left = selftest_mul_k0(stm.d, STM_BLK, stm.j); break;
        case 1: left = selftest_mul_k1(stm.d, STM_BLK, stm.j); break;
        case 2: left = selftest_mul_k2(stm.d, STM_BLK, stm.j); break;
        case 3: left = selftest_mul_k3(stm.d, STM_BLK, stm.j); break;
        case 5: left = selftest_mul_k5(stm.d, STM_BLK, stm.j); break;
        case 6: left = selftest_mul_k6(stm.d, STM_BLK, stm.j); break;
        default: left = selftest_mul_k4(stm.d, STM_BLK, stm.j); break;
        }
        if (left || stm.ctr_n)                 /* (the call ended early or late: its counter was hit) */
            stm_fail(4, 0);
        stm.j = (stm.j + STM_BLK) & (STM_NP - 1u);
        nb += STM_BLK;
        dt = plat_cycles() - t0;
    } while (dt < STM_SLICE_TICKS && nb < STM_SLICE_BLKS);
    stm.slices++;
    if (dt > stm.slice_max)
        stm.slice_max = dt;
    if (plat_ms() - stm.t0 >= stm.secs * 1000u) {
        stm.on = 0;
        stm.state = 3;
        rp_start(SB_TORTURE);                  /* (the run's answer, now) */
        rp_byte(1);
        rp_byte(stm.k);
        rp_byte(stm.d);
        rp_num(stm.secs, 2);
        stm_results();
        rp_num(stm.runs, 2);
        rp_end();
    }
}
static uint32_t stm_start(const uint8_t *a, uint32_t na)
{
    uint32_t k = na ? a[0] : 127u, d = na > 1u ? a[1] : 0u, s = na > 3u ? (uint32_t)a[2] | (uint32_t)a[3] << 7 : 0u;
    if (!stx_boot)
        return 1;
    if (na < 4u || k >= STM_NK || d < stm_dmin(k) || d > stm_dmax(k) || !s)
        return 3;
    if (plat_ms() < STM_MIN_MS)
        return 2;
    if (stm.on)
        return 4;
    memset(&stm, 0, sizeof stm);
    stm_setup();
    stm.k = (uint8_t)k, stm.d = (uint8_t)d, stm.secs = s;
    stm.fill_want = stm_fills(k, d);
    stm.on = 1;
    stm.state = 2;
    stm.t0 = plat_ms();
    return 0;
}
static void stm_sysex(const uint8_t *a, uint32_t na)   /* TORTURE 30 (samples.c smp_frame, its reply begun) */
{
    uint32_t k = na ? a[0] : 127u;
    if (k == 127u) {
        rp_byte(2);
        rp_byte(!stx_boot ? 0u : stm.on ? 2u : stm.state == 3u ? 3u : 1u);
        rp_byte(stm.k);
        rp_byte(stm.d);
        rp_num(stm.secs, 2);
        rp_num(stm.on || stm.state == 3u ? plat_ms() - stm.t0 : 0u, 5);
        stm_results();
        rp_num(plat_ms(), 5);
        rp_num(stm_nrun, 2);
        rp_num((uint32_t)(stx_next < stx_n ? stx_next : stx_n), 2);
        rp_num((uint32_t)stx_n, 2);
        return;
    }
    {
        uint32_t rc = stm_start(a, na);
        if (!rc)
            stm.runs = ++stm_nrun;
        rp_byte(0);
        rp_byte(k);
        rp_byte(na > 1u ? a[1] : 0u);
        rp_byte(rc);
        rp_num(stm_boots.n, 5);
        rp_num(plat_ms(), 5);
        rp_num(stm_nrun, 2);
    }
}
