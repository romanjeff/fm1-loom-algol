/* SPDX-License-Identifier: GPL-3.0-only */
/* The EUCLID core on two uint32 halves: the owner's 62,169 golden cases (Calc III euclidean.py), hand-computed
 * cases at the 32/64-bit boundaries, and a sweep and a fuzz against the uint64 prototype (euclid_ref.c). */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "euclid.h"
#include "euclid_ref.h"

static int bad;

static uint64_t w64(eu64_t m) { return ((uint64_t)m.hi << 32) | m.lo; }
static void expect(const char *what, eu64_t got, uint32_t lo, uint32_t hi)
{
    if (got.lo != lo || got.hi != hi) {
        printf("FAIL %s: got %08" PRIx32 "%08" PRIx32 " want %08" PRIx32 "%08" PRIx32 "\n", what, got.hi, got.lo, hi, lo);
        bad = 1;
    }
}
static gen_eg_t eg(int en, int pulses, int steps, int rot, int note, int vel)
{
    gen_eg_t g;
    g.en = (uint8_t)en;
    g.pulses = (uint8_t)pulses;
    g.steps = (uint8_t)steps;
    g.rot = (int8_t)rot;
    g.note = (uint8_t)note;
    g.vel = (uint8_t)vel;
    return g;
}

static void unit(void)
{
    gen_eg_t g[GEN_NEU];
    eu64_t o[GEN_NEU], a, b;
    expect("E(3,8)", euclid_rhythm(3, 8, 0), 0x49u, 0);
    expect("E(4,16)", euclid_rhythm(4, 16, 0), 0x1111u, 0);
    expect("E(8,8)", euclid_rhythm(8, 8, 0), 0xFFu, 0);
    expect("E(0,8) rot 3", euclid_rhythm(0, 8, 3), 0, 0);
    expect("E(1,1) rot 5", euclid_rhythm(1, 1, 5), 1u, 0);
    expect("E(64,64)", euclid_rhythm(64, 64, 0), 0xFFFFFFFFu, 0xFFFFFFFFu);
    expect("E(1,64)", euclid_rhythm(1, 64, 0), 1u, 0);
    expect("E(1,64) rot +1", euclid_rhythm(1, 64, 1), 2u, 0);
    expect("E(1,64) rot -1", euclid_rhythm(1, 64, -1), 0, 0x80000000u);
    expect("E(1,33) rot 32", euclid_rhythm(1, 33, 32), 0, 1u);
    expect("E(1,32) rot 31", euclid_rhythm(1, 32, 31), 0x80000000u, 0);
    expect("E(32,32)", euclid_rhythm(32, 32, 0), 0xFFFFFFFFu, 0);
    expect("E(33,33)", euclid_rhythm(33, 33, 0), 0xFFFFFFFFu, 1u);
    expect("E(63,63)", euclid_rhythm(63, 63, 0), 0xFFFFFFFFu, 0x7FFFFFFFu);
    expect("E(2,64)", euclid_rhythm(2, 64, 0), 1u, 1u);
    expect("E(16,64)", euclid_rhythm(16, 64, 0), 0x11111111u, 0x11111111u);
    expect("steps 0", euclid_rhythm(3, 0, 0), 0, 0);
    expect("steps -4", euclid_rhythm(3, -4, 0), 0, 0);
    a = euclid_rhythm(5, 200, 7);
    b = euclid_rhythm(5, 64, 7);
    expect("steps 200 counts as 64", a, b.lo, b.hi);

    g[0] = eg(1, 4, 16, 0, 40, 90);
    g[1] = eg(1, 4, 16, 2, 41, 91);
    g[2] = eg(0, 4, 16, 0, 42, 92);
    g[3] = eg(0, 9, 9, 0, 43, 93);
    euclid_combine(g, EL_OR, 16, o);
    expect("OR g0", o[0], 0x1111u, 0);
    expect("OR g1", o[1], 0x4444u, 0);
    expect("OR g2 off", o[2], 0, 0);
    expect("OR g3 off", o[3], 0, 0);
    euclid_combine(g, EL_AND, 16, o);
    expect("AND g0", o[0], 0, 0);
    expect("AND g1", o[1], 0, 0);
    euclid_combine(g, EL_XOR, 16, o);
    expect("XOR g0", o[0], 0x1111u, 0);
    expect("XOR g1", o[1], 0x4444u, 0);
    euclid_combine(g, EL_NOR, 16, o);
    expect("NOR g0", o[0], 0xAAAAu, 0);
    expect("NOR g1", o[1], 0xAAAAu, 0);
    expect("NOR g2 off", o[2], 0, 0);
    euclid_combine(g, EL_NAND, 16, o);
    expect("NAND g0", o[0], 0xEEEEu, 0);
    expect("NAND g1", o[1], 0xBBBBu, 0);
    euclid_combine(g, EL_NOR, 32, o);                 /* padded, not tiled: NOR fills past the generators' steps */
    expect("NOR 32", o[0], 0xFFFFAAAAu, 0);
    euclid_combine(g, EL_NOR, 64, o);
    expect("NOR 64", o[0], 0xFFFFAAAAu, 0xFFFFFFFFu);
    g[0].en = g[1].en = 0;                            /* nothing enabled: nothing, for every logic */
    euclid_combine(g, EL_NOR, 64, o);
    expect("none enabled", o[0], 0, 0);
    expect("none enabled 1", o[1], 0, 0);
    g[0].en = 1;
    euclid_combine(g, EL_OR, 0, o);                   /* no cells */
    expect("total 0", o[0], 0, 0);
}

static int golden(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[512];
    long tot[3] = {0, 0, 0}, ok[3] = {0, 0, 0};
    int shown = 0;
    if (!f) {
        perror(path);
        return 2;
    }
    while (fgets(line, sizeof line, f)) {
        int ki;
        if (line[0] == '\n')
            continue;
        ki = line[0] == 'R' ? 0 : line[0] == 'E' ? 1 : line[0] == 'C' ? 2 : -1;
        if (ki < 0)
            return 3;
        if (ki < 2) {
            int s, p, r;
            uint64_t want, got;
            if (sscanf(line + 2, "%d %d %d %" SCNx64, &s, &p, &r, &want) != 4)
                return 3;
            got = w64(euclid_rhythm(p, s, r));
            tot[ki]++;
            if (got == want)
                ok[ki]++;
            else if (shown++ < 10)
                printf("MISMATCH %c s=%d p=%d r=%d want=%016" PRIx64 " got=%016" PRIx64 "\n", line[0], s, p, r, want, got);
        } else {
            int total, lg, i, off, en, p, s, r;
            gen_eg_t g[GEN_NEU];
            eu64_t got[GEN_NEU];
            uint64_t want[GEN_NEU];
            char *c = line + 2;
            if (sscanf(c, "%d %d%n", &total, &lg, &off) != 2)
                return 3;
            c += off;
            for (i = 0; i < GEN_NEU; i++) {
                if (sscanf(c, "%d %d %d %d%n", &en, &p, &s, &r, &off) != 4)
                    return 3;
                c += off;
                g[i] = eg(en, p, s, r, 40 + i, 90 + i);
            }
            for (i = 0; i < GEN_NEU; i++) {
                if (sscanf(c, "%" SCNx64 "%n", &want[i], &off) != 1)
                    return 3;
                c += off;
            }
            euclid_combine(g, lg, total, got);
            tot[2]++;
            if (w64(got[0]) == want[0] && w64(got[1]) == want[1] && w64(got[2]) == want[2] && w64(got[3]) == want[3])
                ok[2]++;
            else if (shown++ < 10)
                printf("MISMATCH C total=%d logic=%d line=%s", total, lg, line);
        }
    }
    fclose(f);
    printf("rhythm (in-range) : %ld / %ld\n", ok[0], tot[0]);
    printf("rhythm (clamp)    : %ld / %ld\n", ok[1], tot[1]);
    printf("combine           : %ld / %ld\n", ok[2], tot[2]);
    printf("TOTAL             : %ld / %ld\n", ok[0] + ok[1] + ok[2], tot[0] + tot[1] + tot[2]);
    return (ok[0] + ok[1] + ok[2] == tot[0] + tot[1] + tot[2]) ? 0 : 1;
}

static int sweep(void)
{
    long n = 0, ok = 0;
    int s, p, r;
    for (s = 1; s <= 64; s++)
        for (p = -3; p <= s + 3; p++)
            for (r = -130; r <= 130; r++) {
                n++;
                if (w64(euclid_rhythm(p, s, r)) == eref_rhythm(p, s, r))
                    ok++;
                else if (n - ok < 10)
                    printf("SWEEP MISMATCH s=%d p=%d r=%d\n", s, p, r);
            }
    printf("ref sweep         : %ld / %ld\n", ok, n);
    return ok != n;
}

static uint32_t rs = 0x1234ABCDu;
static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }

static int fuzz(void)
{
    long n, ok = 0;
    for (n = 0; n < 200000; n++) {
        gen_eg_t g[GEN_NEU];
        eref_gen_t rg[EREF_NGEN];
        eu64_t got[GEN_NEU];
        uint64_t want[EREF_NGEN];
        int total = rr(1, 64), lg = rr(0, 4), i, same = 1;
        for (i = 0; i < GEN_NEU; i++) {
            int en = rr(0, 9) < 7, s = rr(1, 64), p = rr(0, s), r = rr(-127, 127);
            g[i] = eg(en, p, s, r, 40 + i, 90 + i);
            rg[i].enabled = (uint8_t)en;
            rg[i].pulses = (uint8_t)p;
            rg[i].steps = (uint8_t)s;
            rg[i].rot = (int8_t)r;
            rg[i].pitch = (uint8_t)(40 + i);
            rg[i].vel = (uint8_t)(90 + i);
        }
        euclid_combine(g, lg, total, got);
        eref_combine(rg, (eref_logic_t)lg, total, want);
        for (i = 0; i < GEN_NEU; i++)
            same &= w64(got[i]) == want[i];
        ok += same;
    }
    printf("combine vs ref    : %ld / %ld\n", ok, n);
    return ok != n;
}


/* ---- G7: each generator tiles on its own length, all restart at the loop end ---- */
#define TCHK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

static void t_tile_partial(void)                    /* 5 steps, 2 pulses on a 16-step loop: 1-5, 1-5, 1-5, 1 */
{
    gen_eg_t g = eg(1, 2, 5, 0, 60, 100);
    eu64_t t = euclid_gen_tiled(&g, 0, 16), r = euclid_rhythm(2, 5, 0);
    int c;
    TCHK(eu_bit(r, 0) + eu_bit(r, 1) + eu_bit(r, 2) + eu_bit(r, 3) + eu_bit(r, 4) == 2);
    for (c = 0; c < 5; c++) {
        TCHK(eu_bit(t, c) == eu_bit(r, c));
        TCHK(eu_bit(t, c + 5) == eu_bit(r, c));
        TCHK(eu_bit(t, c + 10) == eu_bit(r, c));
    }
    TCHK(eu_bit(t, 15) == eu_bit(t, 0));             /* the fourth pass is cut at the loop end: step 1 only */
    for (c = 16; c < 64; c++)
        TCHK(eu_bit(t, c) == 0);
    g = eg(1, 3, 7, 2, 60, 100);                     /* 7 on 12, rotated: cell 7 restarts the generator */
    t = euclid_gen_tiled(&g, 0, 12);
    r = euclid_rhythm(3, 7, 2);
    for (c = 0; c < 12; c++)
        TCHK(eu_bit(t, c) == eu_bit(r, c % 7));
}
static void t_tile_loop_window(void)                /* LOOP START/END: step 1 is the loop's first step */
{
    gen_eg_t g = eg(1, 2, 5, 1, 60, 100);
    eu64_t t = euclid_gen_tiled(&g, 4, 12), r = euclid_rhythm(2, 5, 1);
    int c;
    TCHK(eu_bit(t, 4) == eu_bit(r, 0));
    for (c = 0; c < 64; c++)
        TCHK(eu_bit(t, c) == (c >= 4 && c < 12 ? eu_bit(r, (c - 4) % 5) : 0));
    g = eg(1, 40, 64, 0, 60, 100);                   /* a window across the 32-bit half boundary, longer than steps */
    t = euclid_gen_tiled(&g, 30, 64);
    r = euclid_rhythm(40, 64, 0);
    for (c = 0; c < 64; c++)
        TCHK(eu_bit(t, c) == (c >= 30 ? eu_bit(r, c - 30) : 0));
    g = eg(1, 4, 8, 0, 60, 100);                     /* the empty window, and a window past 64, are clamped */
    t = euclid_gen_tiled(&g, 9, 9);
    TCHK(t.lo == 0 && t.hi == 0);
    t = euclid_gen_tiled(&g, 60, 100);
    for (c = 0; c < 64; c++)
        TCHK(eu_bit(t, c) == (c >= 60 ? eu_bit(euclid_rhythm(4, 8, 0), c - 60) : 0));
    g = eg(1, 4, 0, 0, 60, 100);                     /* no steps: no hits */
    t = euclid_gen_tiled(&g, 0, 16);
    TCHK(t.lo == 0 && t.hi == 0);
}
static void t_tile_combine_logic(void)              /* every EL_* op against a cell-by-cell reference on the tiled patterns */
{
    static const int ops[] = {EL_OR, EL_AND, EL_XOR, EL_NOR, EL_NAND, EL_SUB};
    static const int win[][2] = {{0, 16}, {4, 12}, {0, 64}, {3, 41}, {30, 34}};
    int oi, wi, n, c, i;
    for (oi = 0; oi < 6; oi++)
        for (wi = 0; wi < 5; wi++)
            for (n = 0; n < 40; n++) {
                gen_eg_t g[GEN_NEU];
                eu64_t out[GEN_NEU], t[GEN_NEU];
                int first = win[wi][0], end = win[wi][1];
                for (i = 0; i < GEN_NEU; i++) {
                    int st = rr(1, 9);
                    g[i] = eg(rr(0, 3) != 0, rr(0, st), st, rr(-9, 9), 60 + i, 100);
                    t[i] = euclid_gen_tiled(&g[i], first, end);
                }
                euclid_combine_tiled(g, ops[oi], first, end, out);
                for (c = 0; c < 64; c++)
                    for (i = 0; i < GEN_NEU; i++) {
                        int in = c >= first && c < end, act[GEN_NEU], ne = 0, na = 0, low = -1, oth = 0, want = 0, j;
                        for (j = 0; j < GEN_NEU; j++) {
                            act[j] = g[j].en && eu_bit(t[j], c);
                            ne += g[j].en;
                            na += act[j];
                            if (g[j].en && low < 0)
                                low = j;
                            else if (g[j].en)
                                oth |= act[j];
                        }
                        if (in && g[i].en) {
                            switch (ops[oi]) {
                            case EL_AND: want = na == ne; break;
                            case EL_XOR: want = act[i] && na == 1; break;
                            case EL_NOR: want = na == 0; break;
                            case EL_NAND: want = na < ne && !act[i]; break;
                            case EL_SUB: want = i == low && act[i] && !oth; break;
                            default: want = act[i]; break;
                            }
                        }
                        if (eu_bit(out[i], c) != want) {
                            printf("FAIL combine_tiled op %d win %d..%d case %d cell %d gen %d\n", ops[oi], first, end, n, c, i);
                            bad = 1;
                            return;
                        }
                    }
            }
    printf("tiled combine     : ok\n");
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s golden.txt\n", argv[0]);
        return 2;
    }
    unit();
    bad |= golden(argv[1]);
    bad |= sweep();
    bad |= fuzz();
    t_tile_partial();
    t_tile_loop_window();
    t_tile_combine_logic();
    if (bad)
        printf("euclid: FAILED\n");
    else
        printf("euclid: all ok\n");
    return bad;
}
