/* SPDX-License-Identifier: GPL-3.0-only */
/* The per-track generator record (pattern.h gen_*): the spec's bit layout against an independent encoder, round
 * trips, defaults, the kind tag, ranges for any bytes, the kit view and the load normalisation. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "pattern.h"
#include "con_tables.h"

typedef char sz_pats[(sizeof(patterns_t) == 72230u) ? 1 : -1];            /* format 22: 71,332 (12 to 17), 240 of hit settings (18 to 20), 154 more (21), the machine block's 504 */
typedef char sz_off[(offsetof(patterns_t, gen) == 71572u) ? 1 : -1];     /* the block starts where format 18's stream ended */

static uint32_t rs = 0x2468ACE1u;
static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }
static int bad;
#define CHECK(c) do { if (!(c)) { if (bad++ < 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int bit(const uint8_t *b, unsigned i) { return (b[i / 8] >> (i % 8)) & 1; }
static int tail_zero(const uint8_t *b, unsigned from)
{
    unsigned i;
    for (i = from; i < GEN_B * 8u; i++)
        if (bit(b, i))
            return 0;
    return 1;
}

static gen_t rnd_euclid(void)
{
    gen_t g;
    int i;
    memset(&g, 0, sizeof g);
    g.kind = GK_EUCLID;
    g.eu.logic = (uint8_t)rr(0, EL_N - 1);
    g.eu.replace = (uint8_t)rr(0, 1);
    g.eu.quirk = (uint8_t)rr(0, 1);
    for (i = 0; i < GEN_NEU; i++) {
        g.eu.g[i].en = (uint8_t)rr(0, 1);
        g.eu.g[i].steps = (uint8_t)rr(1, 64);
        g.eu.g[i].pulses = (uint8_t)rr(0, 64);
        g.eu.g[i].rot = (int8_t)rr(-63, 63);
        g.eu.g[i].note = (uint8_t)rr(0, 127);
        g.eu.g[i].vel = (uint8_t)rr(1, 127);
    }
    return g;
}
static gen_t rnd_stars(void)
{
    gen_t g;
    memset(&g, 0, sizeof g);
    g.kind = GK_STARS;
    g.st.catalog = (uint8_t)rr(0, CON_NUM_CATALOGS - 1);
    g.st.spin = (uint8_t)rr(0, 255);
    g.st.tilt = (uint8_t)rr(0, 127);
    g.st.density = (uint8_t)rr(0, 100);
    g.st.spread = (uint8_t)rr(1, 8);
    g.st.vel = (uint8_t)rr(1, 127);
    g.st.entropy = (uint8_t)rr(0, 100);
    g.st.gate = (uint8_t)rr(1, 100);
    g.st.poly = (uint8_t)rr(1, CON_MAX_STARS);
    g.st.prob = (uint8_t)rr(0, 100);
    g.st.oct_raw = (uint8_t)rr(0, 15);
    g.st.own = (uint8_t)rr(0, 1);
    g.st.scale_raw = (uint8_t)rr(0, 15);
    g.st.root_raw = (uint8_t)rr(0, 15);
    return g;
}
static int ranges_ok(const gen_t *g)
{
    int i;
    if (g->kind == GK_EUCLID) {
        if (g->eu.logic > EL_SUB || g->eu.replace > 1 || g->eu.quirk > 1)
            return 0;
        for (i = 0; i < GEN_NEU; i++) {
            const gen_eg_t *e = &g->eu.g[i];
            if (e->en > 1 || e->steps < 1 || e->steps > 64 || e->pulses > 64 || e->rot < -63 || e->rot > 63 || e->note > 127 ||
                e->vel < 1 || e->vel > 127)
                return 0;
        }
        return 1;
    }
    if (g->kind == GK_STARS) {
        const gen_st_t *s = &g->st;
        return s->catalog <= CON_NUM_CATALOGS - 1 && s->tilt <= 127 && s->density <= 100 && s->spread >= 1 && s->spread <= 8 && s->vel >= 1 &&
               s->vel <= 127 && s->entropy <= 100 && s->gate >= 1 && s->gate <= 100 && s->poly >= 1 && s->poly <= CON_MAX_STARS &&
               s->prob <= 100 && s->oct_raw <= 15 && s->own <= 1 && s->scale_raw <= 15 && s->root_raw <= 15;
    }
    return 0;
}

/* the spec's table, literally (section 7), with an encoder of its own */
static void tput(uint8_t *b, unsigned pos, unsigned n, uint32_t v)
{
    unsigned i;
    for (i = 0; i < n; i++, pos++)
        if ((v >> i) & 1u)
            b[pos / 8] = (uint8_t)(b[pos / 8] | (1u << (pos % 8)));
}
static void spec_euclid(const gen_t *g, uint8_t b[GEN_B])
{
    unsigned i, p;
    memset(b, 0, GEN_B);
    tput(b, 0, 2, 1);                                 /* kind 0-1 */
    tput(b, 2, 3, g->eu.logic);                       /* logic 2-4 */
    tput(b, 5, 1, g->eu.replace);                     /* bake-replace 5 */
    for (i = 0; i < 4; i++) {                         /* generators 6-145, 35 bits each */
        const gen_eg_t *e = &g->eu.g[i];
        p = 6 + 35 * i;
        tput(b, p, 1, e->en);
        tput(b, p + 1, 6, (uint32_t)(e->steps - 1));
        tput(b, p + 7, 7, e->pulses);
        tput(b, p + 14, 7, (uint32_t)(e->rot + 64));
        tput(b, p + 21, 7, e->note);
        tput(b, p + 28, 7, e->vel);
    }
    tput(b, 146, 1, g->eu.quirk);                     /* quirk flag 146 */
}
static void spec_stars(const gen_t *g, uint8_t b[GEN_B])
{
    const gen_st_t *s = &g->st;
    memset(b, 0, GEN_B);
    tput(b, 0, 2, 2);                                 /* kind 0-1 */
    tput(b, 2, 5, s->catalog);                        /* catalog 2-6 */
    tput(b, 7, 8, s->spin);                           /* spin 7-14 */
    tput(b, 15, 7, s->tilt);                          /* tilt z 15-21 */
    tput(b, 22, 7, s->density);                       /* density 22-28 */
    tput(b, 29, 3, (uint32_t)(s->spread - 1));        /* spread-1 29-31 */
    tput(b, 32, 7, s->vel);                           /* base velocity 32-38 */
    tput(b, 39, 7, s->entropy);                       /* entropy 39-45 */
    tput(b, 46, 8, s->gate);                          /* gate 46-53 */
    tput(b, 54, 3, (uint32_t)(s->poly - 1));          /* polyphony-1 54-56 */
    tput(b, 57, 4, s->oct_raw);                       /* octave+1 57-60 */
    tput(b, 61, 7, s->prob);                          /* note probability 61-67 */
    tput(b, 68, 1, s->own);                           /* own-scale 68 */
    tput(b, 69, 4, s->scale_raw);                     /* scale 69-72 */
    tput(b, 73, 4, s->root_raw);                      /* root 73-76 */
    tput(b, 77, 1, (uint32_t)(s->poly - 1) >> 3);     /* polyphony-1 bit 3 at 77 (16 stars) */
}

static void t_layout(void)
{
    int n;
    gen_t g;
    uint8_t got[GEN_B], want[GEN_B];
    for (n = 0; n < 100000; n++) {
        g = rnd_euclid();
        gen_pack(&g, got);
        spec_euclid(&g, want);
        CHECK(memcmp(got, want, GEN_B) == 0);
        g = rnd_stars();
        gen_pack(&g, got);
        spec_stars(&g, want);
        CHECK(memcmp(got, want, GEN_B) == 0);
    }
}

static void t_roundtrip(void)
{
    int n;
    gen_t g, h;
    uint8_t rec[GEN_B], rec2[GEN_B];
    for (n = 0; n < 200000; n++) {
        g = (n & 1) ? rnd_stars() : rnd_euclid();
        gen_pack(&g, rec);
        CHECK(gen_unpack(rec, g.kind, rr(0, 1), &h) == 1);
        CHECK(memcmp(&g, &h, sizeof g) == 0);
        gen_pack(&h, rec2);
        CHECK(memcmp(rec, rec2, GEN_B) == 0);
        CHECK(tail_zero(rec, g.kind == GK_EUCLID ? 147 : 78));
    }
}

static void t_defaults(void)
{
    uint8_t zero[GEN_B];
    gen_t g;
    int i, kit;
    memset(zero, 0, sizeof zero);
    for (kit = 0; kit < 2; kit++) {
        CHECK(gen_unpack(zero, GK_EUCLID, kit, &g) == 0);
        CHECK(g.kind == GK_EUCLID && g.eu.logic == EL_OR && g.eu.replace == 0 && g.eu.quirk == 0);
        for (i = 0; i < GEN_NEU; i++) {
            CHECK(g.eu.g[i].en == 0 && g.eu.g[i].steps == 16 && g.eu.g[i].pulses == 4 && g.eu.g[i].rot == 0);
            CHECK(g.eu.g[i].vel == 100 && g.eu.g[i].note == (kit ? i + 1 : 60));   /* a kit: sounds 1 to 4 */
        }
        CHECK(gen_unpack(zero, GK_STARS, kit, &g) == 0);
        CHECK(g.kind == GK_STARS && g.st.catalog == 0 && g.st.spin == GEN_SPIN_DEF && g.st.tilt == GEN_TILT_DEF);
        CHECK(g.st.density == 100 && g.st.vel == 100 && g.st.entropy == 0 && g.st.gate == 50 && g.st.poly == 3 &&
              g.st.prob == 100);
        CHECK(g.st.own == 0 && g.st.scale_raw == 0 && g.st.root_raw == 0);
        if (kit) {                                    /* the kit view of the default: DRUMS8, HEIGHT */
            CHECK(g.st.oct_raw == 0 && g.st.spread == 1);
            CHECK(gen_kit_mask(&g.st) == GEN_DRUMS8 && gen_kit_map(&g.st) == KMAP_HEIGHT);
        } else {                                      /* the synth view: octave 4, spread 3 */
            CHECK(g.st.oct_raw == 5 && g.st.spread == 3 && gen_oct(&g.st) == 4);
        }
    }
}

static void t_kind(void)
{
    gen_t g, d, h;
    uint8_t rec[GEN_B];
    int i;
    g = rnd_euclid();
    gen_pack(&g, rec);
    CHECK((rec[0] & 3) == 1);
    CHECK(gen_unpack(rec, GK_STARS, 0, &h) == 0);     /* the other kind: defaults, whatever the bytes say */
    gen_defaults(&d, GK_STARS, 0);
    CHECK(memcmp(&h, &d, sizeof h) == 0);
    g = rnd_stars();
    gen_pack(&g, rec);
    CHECK((rec[0] & 3) == 2);
    CHECK(gen_unpack(rec, GK_EUCLID, 1, &h) == 0);
    gen_defaults(&d, GK_EUCLID, 1);
    CHECK(memcmp(&h, &d, sizeof h) == 0);
    rec[0] |= 3;                                      /* tag 3 is an EXTENDED record: neither Euclid nor Stars */
    CHECK(gen_unpack(rec, GK_EUCLID, 0, &h) == 0);
    CHECK(gen_unpack(rec, GK_STARS, 0, &h) == 0);
    CHECK(gen_unpack(rec, GK_NONE, 0, &h) == 0 && h.kind == GK_NONE);
    CHECK(gen_unpack(rec, GK_N, 0, &h) == 0 && h.kind == GK_NONE);
    memset(&g, 0, sizeof g);                          /* kind none packs to zeros */
    memset(rec, 0xFF, sizeof rec);
    gen_pack(&g, rec);
    for (i = 0; i < GEN_B; i++)
        CHECK(rec[i] == 0);
}

static void t_ranges(void)
{
    int n, want, i;
    uint8_t rec[GEN_B], r2[GEN_B], r3[GEN_B];
    gen_t g, h;
    for (n = 0; n < 200000; n++) {                    /* any bytes with the right tag: every field in range */
        for (i = 0; i < GEN_B; i++)
            rec[i] = (uint8_t)rnd();
        want = 1 + (n & 1);
        rec[0] = (uint8_t)((rec[0] & ~3u) | (unsigned)want);
        CHECK(gen_unpack(rec, want, (n >> 1) & 1, &g) == 1);
        CHECK(g.kind == want && ranges_ok(&g));
        gen_pack(&g, r2);
        CHECK(gen_unpack(r2, want, 0, &h) == 1 && memcmp(&g, &h, sizeof g) == 0);   /* normalising again changes nothing */
        gen_pack(&h, r3);
        CHECK(memcmp(r2, r3, GEN_B) == 0);
        CHECK(tail_zero(r2, want == GK_EUCLID ? 147 : 78));
    }
}

static void t_kit_view(void)
{
    static const unsigned mbit[11] = {57, 58, 59, 60, 68, 69, 70, 71, 72, 73, 74};   /* mask bit k = record bit mbit[k] */
    static const uint32_t preset[6] = {GKS_DRUMS8, GKS_ALL11, GKS_BASIC5, GKS_KSH, GKS_PERC, GKS_TONAL};
    static patterns_t P;
    uint32_t mask;
    int map, k, n;
    gen_t g, h;
    uint8_t rec[GEN_B], rec2[GEN_B];
    patterns_init(&P);
    P.gen.ver = GEN_VER;
    for (mask = 1; mask <= 0x7FFu; mask++)
        for (map = 0; map < 2; map++) {
            gen_defaults(&g, GK_STARS, 1);
            gen_kit_set(&g.st, mask, map);
            gen_pack(&g, rec);
            for (k = 0; k < 11; k++)                  /* the spec's positions of the mask bits */
                CHECK(bit(rec, mbit[k]) == (int)((mask >> k) & 1u));
            CHECK(bit(rec, 29) == map && bit(rec, 30) == 0 && bit(rec, 31) == 0);   /* the map selector, 31 spare */
            CHECK(bit(rec, 75) == 0 && bit(rec, 76) == 0);                          /* spare */
            CHECK(gen_unpack(rec, GK_STARS, 1, &h) == 1);
            CHECK(gen_kit_mask(&h.st) == mask && gen_kit_map(&h.st) == map);
            gen_pack(&h, rec2);
            CHECK(memcmp(rec, rec2, GEN_B) == 0);     /* unpack then pack keeps the record byte for byte */
            memcpy(P.gen.rec[3], rec, GEN_B);
            gen_clamp(&P);                            /* ... and so does the load normalisation */
            CHECK(memcmp(P.gen.rec[3], rec, GEN_B) == 0);
        }
    for (k = 0; k < 6; k++) {                         /* the SOUNDS presets */
        gen_defaults(&g, GK_STARS, 1);
        gen_kit_set(&g.st, preset[k], KMAP_HEIGHT);
        CHECK(gen_kit_mask(&g.st) == preset[k]);
    }
    gen_defaults(&g, GK_STARS, 1);                    /* the defect: PERC's scale bits are 15, a clamp at load made them 9 */
    gen_kit_set(&g.st, GKS_PERC, KMAP_HEIGHT);
    CHECK(g.st.scale_raw == 15 && gen_scale(&g.st) == 9 && gen_kit_mask(&g.st) == GKS_PERC);
    for (n = 0; n < 20000; n++) {                     /* any Stars record, whatever its raw fields hold, survives the load */
        g = rnd_stars();
        gen_pack(&g, rec);
        memcpy(P.gen.rec[n & 7], rec, GEN_B);
        gen_clamp(&P);
        CHECK(memcmp(P.gen.rec[n & 7], rec, GEN_B) == 0);
    }
    memset(rec, 0, sizeof rec);                       /* a mask of 0 reads as DRUMS8 */
    rec[0] = 2;
    CHECK(gen_unpack(rec, GK_STARS, 1, &h) == 1 && gen_kit_mask(&h.st) == GEN_DRUMS8 && gen_kit_map(&h.st) == KMAP_HEIGHT);
    h.st.spread = 2;                                  /* (spread - 1) & 3 is the map: 1 is STAR, 0 HEIGHT, 2 and 3 are not maps */
    CHECK(gen_kit_map(&h.st) == KMAP_STAR);
    h.st.spread = 3;
    CHECK(gen_kit_map(&h.st) == KMAP_HEIGHT);
    h.st.spread = 4;
    CHECK(gen_kit_map(&h.st) == KMAP_HEIGHT);
    h.st.spread = 5;                                  /* the spare bit 31 set, the map field 0 */
    CHECK(gen_kit_map(&h.st) == KMAP_HEIGHT);
}

static void t_use(void)
{
    gen_st_t s;
    int raw;
    memset(&s, 0, sizeof s);
    for (raw = 0; raw < 16; raw++) {                  /* every raw value reads in range */
        s.oct_raw = (uint8_t)raw;
        s.scale_raw = (uint8_t)raw;
        s.root_raw = (uint8_t)raw;
        CHECK(gen_oct(&s) >= -1 && gen_oct(&s) <= 9);
        CHECK(gen_scale(&s) >= 0 && gen_scale(&s) <= 9);
        CHECK(gen_root(&s) >= 0 && gen_root(&s) <= 11);
    }
    s.oct_raw = 0;
    CHECK(gen_oct(&s) == -1);
    s.oct_raw = 10;
    CHECK(gen_oct(&s) == 9);
    s.oct_raw = 11;
    CHECK(gen_oct(&s) == 9);
    s.scale_raw = 9;
    CHECK(gen_scale(&s) == 9);
    s.scale_raw = 15;
    CHECK(gen_scale(&s) == 9);
    s.root_raw = 11;
    CHECK(gen_root(&s) == 11);
    s.root_raw = 12;
    CHECK(gen_root(&s) == 11);
    CHECK(gen_note_use(0, 1) == 1 && gen_note_use(5, 1) == 5 && gen_note_use(11, 1) == 11 && gen_note_use(12, 1) == 11 &&
          gen_note_use(127, 1) == 11);
    CHECK(gen_note_use(0, 0) == 0 && gen_note_use(60, 0) == 60 && gen_note_use(127, 0) == 127 && gen_note_use(200, 0) == 127);
    s.gate = 1;
    CHECK(gen_gate_use(&s, 1) == 4 && gen_gate_use(&s, 0) == 1);
    s.gate = 100;
    CHECK(gen_gate_use(&s, 1) == 99 && gen_gate_use(&s, 0) == 100);
    s.gate = 50;
    CHECK(gen_gate_use(&s, 1) == 50 && gen_gate_use(&s, 0) == 50);
}

static int block_zero(const patterns_t *P)
{
    const uint8_t *b = (const uint8_t *)&P->gen;
    unsigned i;
    for (i = 0; i < sizeof P->gen; i++)
        if (b[i])
            return 0;
    return 1;
}

static void t_block(void)
{
    static patterns_t P;
    gen_t g, h, d;
    patterns_init(&P);
    CHECK(block_zero(&P) && sizeof P.gen == 154);     /* a new project, and an old stream's missing tail, are all zero */
    CHECK(gen_load(&P, 0, GK_EUCLID, 0, &g) == 0);    /* zero reads as defaults */
    gen_defaults(&d, GK_EUCLID, 0);
    CHECK(memcmp(&g, &d, sizeof g) == 0);
    g.eu.g[1].en = 1;
    g.eu.g[1].note = 64;
    CHECK(gen_store(&P, 2, &g) == 0 && P.gen.ver == GEN_VER);
    CHECK(gen_load(&P, 2, GK_EUCLID, 0, &h) == 1 && memcmp(&g, &h, sizeof g) == 0);
    CHECK(gen_load(&P, 3, GK_EUCLID, 0, &h) == 0);    /* another track: untouched */
    CHECK(gen_load(&P, 2, GK_STARS, 0, &h) == 0);     /* the other kind reads defaults ... */
    gen_defaults(&d, GK_STARS, 0);
    CHECK(memcmp(&h, &d, sizeof h) == 0);
    CHECK(gen_load(&P, 2, GK_EUCLID, 0, &h) == 1);    /* ... and the stored record is still there (lazy overwrite) */
    CHECK(gen_store(&P, -1, &g) == -1 && gen_store(&P, NTRK, &g) == -1);
    CHECK(gen_load(&P, NTRK, GK_STARS, 0, &h) == 0 && gen_load(&P, -1, GK_STARS, 0, &h) == 0);
    P.gen.ver = 7;                                    /* a version from the future: ignored, zeroed by the load clamp */
    CHECK(gen_load(&P, 2, GK_EUCLID, 0, &h) == 0);
    gen_clamp(&P);
    CHECK(block_zero(&P));
    P.gen.rec[1][4] = 0x55;                           /* bytes under version 0: zeroed */
    P.gen.rsv = 9;
    gen_clamp(&P);
    CHECK(block_zero(&P));
    g = rnd_stars();                                  /* a valid block stays as it is */
    CHECK(gen_store(&P, 5, &g) == 0);
    gen_clamp(&P);
    CHECK(gen_load(&P, 5, GK_STARS, 0, &h) == 1 && memcmp(&g, &h, sizeof g) == 0 && P.gen.ver == GEN_VER);
}

static void t_fuzz_clamp(void)
{
    static patterns_t P;
    gen_block_t copy;
    gen_t g;
    int n, t, i, kind;
    patterns_init(&P);
    for (n = 0; n < 20000; n++) {
        P.gen.ver = (n % 8 == 0) ? (uint8_t)rnd() : GEN_VER;
        P.gen.rsv = (uint8_t)rnd();
        for (t = 0; t < NTRK; t++)
            for (i = 0; i < GEN_B; i++)
                P.gen.rec[t][i] = (uint8_t)rnd();
        gen_clamp(&P);
        copy = P.gen;
        gen_clamp(&P);
        CHECK(memcmp(&copy, &P.gen, sizeof copy) == 0);                 /* idempotent */
        CHECK(P.gen.ver == 0 || P.gen.ver == GEN_VER);
        CHECK(P.gen.rsv == 0);
        for (t = 0; t < NTRK; t++) {
            kind = P.gen.rec[t][0] & 3;
            if (kind == 3) {                                  /* EXTENDED: only the sub-kinds 0..6 (Groove's 6, song machine Task 10;
                                                               * Bass's 4, Task 11; Chords' 5, Task 12) survive the load (gen_ext_test.c
                                                               * checks their fields) */
                CHECK(((P.gen.rec[t][0] >> 2) & 7) <= 6 ||
                      (((P.gen.rec[t][0] >> 2) & 7) == 7 && MOD_FUGUE && FUGUE_LIVE));   /* (7: the fugue's, live only) */
                continue;
            }
            if (kind == GK_NONE) {
                CHECK(tail_zero(P.gen.rec[t], 0));
            } else {
                CHECK(gen_unpack(P.gen.rec[t], kind, 0, &g) == 1 && ranges_ok(&g));
                CHECK(tail_zero(P.gen.rec[t], kind == GK_EUCLID ? 147 : 78));
            }
        }
    }
}

int main(void)
{
    t_layout();
    t_roundtrip();
    t_defaults();
    t_kind();
    t_ranges();
    t_kit_view();
    t_use();
    t_block();
    t_fuzz_clamp();
    if (bad)
        printf("gen: FAILED (%d checks)\n", bad);
    else
        printf("gen: all ok\n");
    return bad != 0;
}
