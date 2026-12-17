/* SPDX-License-Identifier: GPL-3.0-only */
/* EUCLID SUB (addendum 7): out[G] = p[G] & ~OR(p[others]) for G the lowest enabled generator, nothing for the others. The oracle
 * is the property on the uint64 prototype, run over the golden table's configurations and a fuzz, plus properties and a bake. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "euclid.h"
#include "euclid_ref.h"

static int bad;
#define CHECK(c) do { if (!(c)) { if (bad++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint64_t w64(eu64_t m) { return ((uint64_t)m.hi << 32) | m.lo; }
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
static void oracle(const gen_eg_t g[GEN_NEU], int total, uint64_t out[GEN_NEU])
{
    uint64_t p[GEN_NEU], others = 0;
    int i, first = -1;
    for (i = 0; i < GEN_NEU; i++) {
        eref_gen_t r;
        r.enabled = g[i].en;
        r.pulses = g[i].pulses;
        r.steps = g[i].steps;
        r.rot = g[i].rot;
        r.pitch = 0;
        r.vel = 0;
        p[i] = g[i].en ? eref_gen_pattern(&r, total) : 0;
        out[i] = 0;
        if (g[i].en && first < 0)
            first = i;
    }
    if (first < 0)
        return;
    for (i = first + 1; i < GEN_NEU; i++)
        if (g[i].en)
            others |= p[i];
    out[first] = p[first] & ~others;
}
static int same(const gen_eg_t g[GEN_NEU], int total)
{
    eu64_t got[GEN_NEU];
    uint64_t want[GEN_NEU];
    int i, ok = 1;
    euclid_combine(g, EL_SUB, total, got);
    oracle(g, total, want);
    for (i = 0; i < GEN_NEU; i++)
        ok &= w64(got[i]) == want[i];
    return ok;
}

static int golden(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[512];
    long n = 0, ok = 0;
    if (!f) {
        perror(path);
        return 2;
    }
    while (fgets(line, sizeof line, f)) {
        int total, lg, i, off, en, p, s, r;
        gen_eg_t g[GEN_NEU];
        char *c = line + 2;
        if (line[0] != 'C')
            continue;
        if (sscanf(c, "%d %d%n", &total, &lg, &off) != 2)
            return 3;
        c += off;
        for (i = 0; i < GEN_NEU; i++) {
            if (sscanf(c, "%d %d %d %d%n", &en, &p, &s, &r, &off) != 4)
                return 3;
            c += off;
            g[i] = eg(en, p, s, r, 40 + i, 90 + i);
        }
        n++;
        ok += same(g, total);
    }
    fclose(f);
    printf("sub over the golden configurations: %ld / %ld\n", ok, n);
    CHECK(n > 100 && ok == n);
    return 0;
}

static uint32_t rs = 0x5EED1234u;
static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }

static void fuzz(void)
{
    long n, ok = 0;
    int en_count[GEN_NEU + 1] = {0, 0, 0, 0, 0};
    for (n = 0; n < 200000; n++) {
        gen_eg_t g[GEN_NEU];
        eu64_t out[GEN_NEU];
        int total = rr(1, 64), i, first = -1, ne = 0, good = 1;
        for (i = 0; i < GEN_NEU; i++) {
            int s = rr(1, 64);
            g[i] = eg(rr(0, 9) < 7, rr(0, s), s, rr(-127, 127), 40 + i, 90 + i);
            if (g[i].en) {
                ne++;
                if (first < 0)
                    first = i;
            }
        }
        en_count[ne]++;
        good &= same(g, total);
        euclid_combine(g, EL_SUB, total, out);
        for (i = 0; i < GEN_NEU; i++) {
            if (i != first)
                good &= out[i].lo == 0 && out[i].hi == 0;                          /* only the lowest enabled sounds */
            else {
                eu64_t own = euclid_gen_pattern(&g[i], total);
                int j;
                good &= w64(out[i]) == (w64(own) & w64(out[i]));                   /* a subset of its own cells */
                for (j = i + 1; j < GEN_NEU; j++)
                    if (g[j].en)
                        good &= (w64(out[i]) & w64(euclid_gen_pattern(&g[j], total))) == 0;   /* none of the others' cells */
                if (ne == 1)
                    good &= w64(out[i]) == w64(own);                               /* alone, it is itself */
            }
        }
        ok += good;
    }
    printf("sub fuzz: %ld / 200000 (enabled counts 0..4: %d %d %d %d %d)\n", ok, en_count[0], en_count[1], en_count[2], en_count[3], en_count[4]);
    CHECK(ok == 200000);
    CHECK(en_count[1] > 1000 && en_count[2] > 1000 && en_count[3] > 1000 && en_count[4] > 1000);   /* every case was exercised */
}

static int has(const step_t *st, int note)
{
    int k;
    for (k = 0; k < SN; k++)
        if (st->note[k] == note)
            return 1;
    return 0;
}

/* hand cases: generator 0 loses what generator 1 has; generator 0 disabled: generator 1 is the first; the bake writes only G */
static void hand(void)
{
    gen_eg_t g[GEN_NEU];
    eu64_t o[GEN_NEU];
    gen_eu_t c;
    euclid_stats_t stt;
    step_t st[NSTEP];
    int i;
    g[0] = eg(1, 4, 16, 0, 60, 100);                    /* cells 0 4 8 12 */
    g[1] = eg(1, 2, 16, 0, 62, 100);                    /* cells 0 8 */
    g[2] = eg(0, 9, 9, 0, 64, 100);
    g[3] = eg(0, 9, 9, 0, 65, 100);
    euclid_combine(g, EL_SUB, 16, o);
    CHECK(w64(o[0]) == 0x1010u && w64(o[1]) == 0 && w64(o[2]) == 0 && w64(o[3]) == 0);   /* 4 and 12 */
    g[0].en = 0;                                        /* generator 1 is now the first: alone, it is itself */
    euclid_combine(g, EL_SUB, 16, o);
    CHECK(w64(o[0]) == 0 && w64(o[1]) == 0x0101u);
    g[2].en = 1;                                        /* and generator 2 (9 in 9: every cell of 9) takes its cells off generator 1 */
    euclid_combine(g, EL_SUB, 16, o);
    CHECK(w64(o[1]) == (0x0101u & ~0x01FFu) && w64(o[2]) == 0);
    g[0].en = g[1].en = g[2].en = 0;                    /* nothing enabled: nothing */
    euclid_combine(g, EL_SUB, 16, o);
    for (i = 0; i < GEN_NEU; i++)
        CHECK(w64(o[i]) == 0);
    CHECK(EL_SUB == 5 && EL_N == 6 && EL_NAND == 4);   /* the saved numbers of the five older joins do not move */
    memset(&c, 0, sizeof c);                            /* the bake: only generator 0 writes, and only 4 and 12 */
    c.logic = EL_SUB;
    c.g[0] = eg(1, 4, 16, 0, 60, 100);
    c.g[1] = eg(1, 2, 16, 0, 62, 100);
    c.g[2] = eg(0, 4, 16, 0, 64, 100);
    c.g[3] = eg(0, 4, 16, 0, 65, 100);
    memset(st, 0, sizeof st);
    euclid_bake(st, 0, 16, &c, 0, 0, &stt);
    CHECK(has(&st[4], 60) && has(&st[12], 60) && !has(&st[0], 60) && !has(&st[8], 60));
    CHECK(!has(&st[0], 62) && !has(&st[8], 62) && !has(&st[4], 62));          /* generator 1 sounds nothing under SUB */
    CHECK(stt.added == 2);
    printf("ok hand\n");
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s golden.txt\n", argv[0]);
        return 2;
    }
    hand();
    bad |= golden(argv[1]) != 0;
    fuzz();
    printf(bad ? "euclid_sub: FAILED\n" : "euclid_sub: all ok\n");
    return bad != 0;
}
