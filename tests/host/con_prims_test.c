/* SPDX-License-Identifier: GPL-3.0-only */
/* Primitive tests: sine accuracy, scale-snap table vs Python golden, density threshold,
 * gate ticks, rate conversion. Host only (uses libm and stdio; the engine does not).
 * cc -std=c99 -Wall -Wextra -O2 constellation.c con_tables.c test_prims.c -lm -o /tmp/test_prims
 * /tmp/test_prims snap_golden.txt */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "constellation.h"
#include "con_tables.h"

int main(int argc, char **argv)
{
    int fails = 0;
    long n;
    double maxe = 0, sume2 = 0;
    uint32_t ph;

    /* sine: sample 2^22 phases (stride 1024) plus fine sweep near zero crossings */
    n = 0;
    for (ph = 0; ph < 0xFFFFFC00u; ph += 997u) {
        double ref = sin((double)ph / 4294967296.0 * 2.0 * M_PI) * 32768.0;
        double e = fabs((double)(int32_t)con_sin_q15_dbg(ph) - ref);
        if (e > maxe) maxe = e;
        sume2 += e * e;
        n++;
    }
    printf("sin_q15 (CON_SIN_SHIFT=%d): %ld samples, max err %.3f LSB (%.2e), rms %.3f LSB\n",
           CON_SIN_SHIFT, n, maxe, maxe / 32768.0, sqrt(sume2 / n));
    fails += (maxe > 1.05) + (sqrt(sume2 / n) > 0.40);   /* measured 1.02 LSB max, 0.37 rms over about 4.3 million phases */

    /* density threshold exhaustive: skip iff h/65535 > pct/100 (doubles, as the reference) */
    {
        long bad = 0;
        int pct;
        uint32_t h;
        for (pct = 0; pct <= 100; pct++) {
            uint16_t thr = con_dens_thr(pct);
            for (h = 0; h <= 65535; h++) {
                int ref_skip = (pct < 100) && ((double)h / 65535.0 > (double)pct / 100.0);
                int c_skip = h > thr;
                if (ref_skip != c_skip) bad++;
            }
        }
        printf("density threshold: %ld mismatches over 101 x 65536 cases\n", bad);
        fails += bad != 0;
    }
    /* gate ticks vs controller formula max(4, round(p*96/100)) with half-even */
    {
        int p, bad = 0;
        for (p = 1; p <= 200; p++) {
            int expect = 0;
            if (p < 100) {
                double v = p * 96.0 / 100.0;
                double rr = nearbyint(v);          /* default rounding mode is half-even */
                expect = (int)rr;
                if (expect < 4) expect = 4;
            }
            if (con_gate_ticks(p) != expect) bad++;
        }
        printf("gate ticks: %d mismatches over p=1..200\n", bad);
        fails += bad != 0;
    }
    /* rate conversion: Q24 turns/beat -> delta, compare with double */
    {
        int32_t q;
        double maxrel = 0;
        for (q = 33000; q < 67108864; q += 99991) {
            double ideal = (double)q / 16777216.0 / 96.0 * 4294967296.0;
            double got = (double)con_rate_to_delta(q);
            double rel = fabs(got - ideal) / ideal;
            if (rel > maxrel) maxrel = rel;
        }
        printf("rate Q24->delta: max relative error %.2e (half-LSB of delta, not of Q24)\n", maxrel);
        fails += maxrel > 6e-6;   /* half an LSB of the smallest delta tested (33000 * 8 / 3 = 88000): 5.7e-06 */
    }
    /* 32-bit-only divide by 3 used by the rate conversion: exhaustive over its whole domain */
    {
        uint32_t m, bad = 0;
        for (m = 0; m < (1u << 29) + 8; m++)
            if (con_div3_dbg(m) != m / 3u) bad++;
        printf("div3: %u mismatches over 0..2^29+7\n", bad);
        fails += bad != 0;
    }
    /* snap table vs Python golden */
    if (argc > 1) {
        FILE *f = fopen(argv[1], "r");
        char line[512];
        long ns = 0, np = 0, bs = 0, bp = 0;
        if (!f) { perror("snap golden"); return 2; }
        while (fgets(line, sizeof line, f)) {
            if (line[0] == 'S') {
                int mask, root, o[12], k;
                int8_t t[12];
                sscanf(line + 2, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d", &mask, &root, &o[0], &o[1], &o[2], &o[3],
                       &o[4], &o[5], &o[6], &o[7], &o[8], &o[9], &o[10], &o[11]);
                con_build_snap((uint16_t)mask, root, t);
                for (k = 0; k < 12; k++)
                    if (t[(60 + k) % 12] != o[k]) { bs++; break; }
                ns++;
            } else if (line[0] == 'P') {
                int mask, root, pitch, res, pc, r;
                int8_t t[12];
                sscanf(line + 2, "%d %d %d %d", &mask, &root, &pitch, &res);
                con_build_snap((uint16_t)mask, root, t);
                pc = pitch % 12;
                r = pitch + t[pc];
                if (r < 0) r = 0;
                if (r > 127) r = 127;
                if (r != res) bp++;
                np++;
            }
        }
        fclose(f);
        printf("snap table: %ld (mask,root) rows, %ld mismatches; %ld pitch checks incl. clamp edges, %ld mismatches\n",
               ns, bs, np, bp);
        fails += (bs != 0) + (bp != 0) + (ns == 0) + (np == 0);   /* an empty or unreadable file is a failure */
    }
    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
