/* SPDX-License-Identifier: GPL-3.0-only */
/* The project stream, pure part (see projstream_test.sh). */
#include <stdio.h>
#include <string.h>
#include "pattern.h"
#include "lz.c"
#include "bt_bits.h"
#include "plpages.h"

/* PLAT_STORE_MAX (base/include/plat.h:215) and PROJ_NOBJ (app/app.h) are read from their files by projstream_test.sh and
 * passed with -D: a change in either changes STREAM_CAP and fails t_layout, with the new number in its message */
#ifndef PLAT_STORE_MAX
#error "PLAT_STORE_MAX: build with projstream_test.sh (it reads base/include/plat.h)"
#endif
#ifndef PROJ_NOBJ
#error "PROJ_NOBJ: build with projstream_test.sh (it reads app/app.h)"
#endif
#define NSTREAM (PROJ_NOBJ - 1u)           /* the objects that hold the stream (the first is the settings) */
#define STREAM_HDR 16u
#define STREAM_CAP (NSTREAM * (PLAT_STORE_MAX - 4u) - (STREAM_HDR - 4u))

static int fails;
#define CHECK(c) do { if (!(c) && fails++ < 30) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

static uint32_t rng_s = 1;
static uint32_t rnd(void)
{
    rng_s ^= rng_s << 13;
    rng_s ^= rng_s >> 17;
    rng_s ^= rng_s << 5;
    return rng_s;
}

static int all_zero(const void *p, uint32_t n)
{
    const uint8_t *b = p;
    while (n--)
        if (*b++)
            return 0;
    return 1;
}

/* ---- the packer, as project.c's measure pass uses it ---- */
typedef struct { uint32_t total, cap; } count_t;
static int count_put(void *ctx, const uint8_t *p, uint32_t n)
{
    count_t *c = ctx;
    (void)p;
    c->total += n;
    return c->total > c->cap ? -1 : 0;           /* st_put, measure pass: refused past the slot's capacity */
}
static long packed(const void *raw, uint32_t n, uint32_t cap)    /* packed bytes, -1 = would not fit (MEMORY FULL) */
{
    count_t c = {0, cap};
    lz_sink_t sink = {count_put, &c};
    return lz_compress(raw, n, &sink) ? -1 : (long)c.total;
}

typedef struct { uint8_t *b; uint32_t n; } wr_t;
static int wr_put(void *x, const uint8_t *p, uint32_t n)
{
    wr_t *w = x;
    memcpy(w->b + w->n, p, n);
    w->n += n;
    return 0;
}
typedef struct { const uint8_t *b; uint32_t n, i; } rd_t;
static int rd_get(void *x)
{
    rd_t *r = x;
    return r->i < r->n ? r->b[r->i++] : -1;
}
static uint8_t pack_buf[sizeof(patterns_t) + 4096];

/* ---- sources ---- */
static void fill_steps(patterns_t *P, uint32_t nsteps)   /* the first nsteps steps random (incompressible), the rest empty */
{
    uint32_t i, b;
    rng_s = 12345u;
    patterns_init(P);
    for (i = 0; i < nsteps; i++) {
        uint32_t pi = i / NSTEP;
        uint8_t *x = (uint8_t *)&P->pat[pi / NPATT][pi % NPATT].st[i % NSTEP];
        for (b = 0; b < sizeof(step_t); b++)
            x[b] = (uint8_t)rnd();
    }
}

static void make_scenes(patterns_t *P)    /* recognisable scenes and song */
{
    int s, t, k;
    patterns_init(P);
    for (s = 0; s < NSCENE; s++) {
        scene_t *sc = &P->scene[s];
        for (t = 0; t < NSEQT; t++)
            sc->pat[t] = (uint8_t)((s + t) % NPATT);
        sc->used = (uint8_t)(s & 1);
        sc->mute = (uint16_t)(s * 37 + 1);
        sc->brain_key = (uint8_t)(s % 12);
        sc->brain_scale = (uint8_t)(s % 10);
        sc->brain_deg = (uint8_t)(s * 7);
        sc->weave = (uint8_t)(s % NPATT);
        for (k = 0; k < NKITM; k++)
            sc->kmute[k] = (uint16_t)(0x0100 + s);      /* the same for every kit: format 11 holds one mask */
    }
    P->song.len = 7;
    P->song.loop = 1;
    for (k = 0; k < NSONG; k++) {
        P->song.slot[k].scene = (uint8_t)(k % NSCENE);
        P->song.slot[k].rep = (uint8_t)(1 + k % 5);
    }
}

/* ---- tests ---- */
static void t_layout(void)
{
    patterns_t P;
    CHECK(sizeof(gen_block_t) == 154);
    CHECK(sizeof(patterns_t) == 72230 && PAT_RAW_LEN == 72230u && PAT_RAW_LEN21 == 71726u && PAT_RAW_LEN18 == 71572u);
    CHECK(PAT_RAW_LEN_PRE == 71332u && PAT_RAW_LEN11 == 71140u && PAT_RAW_LEN10 == 70788u);
    CHECK(PAT_RAW_LEN_PRE + NHIT * sizeof(hit_t) == PAT_RAW_LEN18 && PAT_RAW_LEN18 + sizeof(gen_block_t) == PAT_RAW_LEN21);
    CHECK(PAT_RAW_LEN21 + sizeof(mach_block_t) == PAT_RAW_LEN);
    CHECK((const uint8_t *)P.hit == (const uint8_t *)&P + PAT_RAW_LEN_PRE);         /* format 18's hit settings after 12..17's stream */
    CHECK((const uint8_t *)&P.gen == (const uint8_t *)&P + PAT_RAW_LEN18);          /* format 21's generators after 18..20's */
    CHECK((const uint8_t *)&P.mach == (const uint8_t *)&P + PAT_RAW_LEN21);         /* last member: older streams are prefixes */
    CHECK(PAT_RAW_LEN10 < PAT_RAW_LEN11 && PAT_RAW_LEN11 < PAT_RAW_LEN_PRE && PAT_RAW_LEN_PRE < PAT_RAW_LEN18 &&
          PAT_RAW_LEN18 < PAT_RAW_LEN21 && PAT_RAW_LEN21 < PAT_RAW_LEN);
    if (STREAM_CAP != 23004u)
        printf("STREAM_CAP is %u (PLAT_STORE_MAX %u, PROJ_NOBJ %u): the base changed; re-derive the slot budget\n",
               (unsigned)STREAM_CAP, (unsigned)PLAT_STORE_MAX, (unsigned)PROJ_NOBJ);
    CHECK(STREAM_CAP == 23004u);
}

static void t_kind(void)
{
    static const uint32_t bad[] = {0, 1, 70787, 70789, 71139, 71141, 71331, 71333, 71486, 71571, 71573, 71725, 71727, 100000,
                                   0xFFFFFFFFu};   /* (71486: the v0.8 port's own format 18, never released: not a layout here) */
    unsigned i;
    CHECK(patterns_stream_kind(PAT_RAW_LEN) == PS_CUR);
    CHECK(patterns_stream_kind(PAT_RAW_LEN18) == PS_F18);
    CHECK(patterns_stream_kind(PAT_RAW_LEN_PRE) == PS_PRE);
    CHECK(patterns_stream_kind(PAT_RAW_LEN11) == PS_F11);
    CHECK(patterns_stream_kind(PAT_RAW_LEN10) == PS_F10);
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++)
        CHECK(patterns_stream_kind(bad[i]) == PS_BAD);
}

static void t_upgrade_same_and_prefix_pre(void)
{
    static patterns_t src, dst;
    uint8_t *s = (uint8_t *)&src;
    uint32_t i;

    rng_s = 777u;
    patterns_init(&src);
    for (i = 0; i < sizeof src; i++)
        s[i] = (uint8_t)rnd();
    memcpy(&dst, &src, sizeof dst);
    patterns_upgrade(&dst, PAT_RAW_LEN);                     /* the current layout: untouched */
    CHECK(memcmp(&dst, &src, sizeof dst) == 0);

    memset(&dst, 0xA5, sizeof dst);                          /* a stream of formats 12 to 17: the generator block is zeroed */
    memcpy(&dst, &src, PAT_RAW_LEN_PRE);                       /* (0xA5 = what a failed longer first attempt left behind) */
    patterns_upgrade(&dst, PAT_RAW_LEN_PRE);
    CHECK(memcmp(&dst, &src, PAT_RAW_LEN_PRE) == 0);
    CHECK(all_zero(dst.hit, sizeof dst.hit) && all_zero(&dst.gen, sizeof dst.gen));   /* neither block */

    memset(&dst, 0xA5, sizeof dst);                          /* a format 18 stream (upstream 0.10 on): its hit settings kept, */
    memcpy(&dst, &src, PAT_RAW_LEN18);                         /* the generator block zeroed */
    patterns_upgrade(&dst, PAT_RAW_LEN18);
    CHECK(memcmp(&dst, &src, PAT_RAW_LEN18) == 0 && memcmp(dst.hit, src.hit, sizeof dst.hit) == 0);
    CHECK(all_zero(&dst.gen, sizeof dst.gen));
}

static void t_upgrade_old(int fmt)
{
    static patterns_t src, dst;
    static uint8_t img[sizeof(patterns_t)];
    const uint32_t osz = fmt == 10 ? sizeof(scene10_t) : sizeof(scene11_t);
    const uint32_t on = fmt == 10 ? NSCENE10 : NSCENE;
    const uint32_t off = (uint32_t)((const uint8_t *)&src.scene - (const uint8_t *)&src);
    uint32_t i, len;
    int s, k;

    make_scenes(&src);
    fill_steps(&dst, 200);                                   /* some steps in the prefix, to see it kept */
    memcpy(&src, &dst, off);
    memcpy(img, &src, off);
    for (i = 0; i < on; i++) {
        scene11_t o;
        memset(&o, 0, sizeof o);
        memcpy(o.pat, src.scene[i].pat, NSEQT);
        o.used = src.scene[i].used;
        o.mute = src.scene[i].mute;
        o.brain_key = src.scene[i].brain_key;
        o.brain_scale = src.scene[i].brain_scale;
        o.brain_deg = src.scene[i].brain_deg;
        o.weave = src.scene[i].weave;
        o.kmute = src.scene[i].kmute[0];
        memcpy(img + off + i * osz, &o, osz);                /* format 10's scene is the first 18 bytes of format 11's */
    }
    memcpy(img + off + on * osz, &src.song, sizeof src.song);
    len = off + on * osz + (uint32_t)sizeof src.song;
    CHECK(len == (fmt == 10 ? PAT_RAW_LEN10 : PAT_RAW_LEN11));

    memset(&dst, 0xA5, sizeof dst);                          /* garbage past the stream, as after a failed longer attempt */
    memcpy(&dst, img, len);
    patterns_upgrade(&dst, len);

    CHECK(memcmp(&dst, &src, off) == 0);                     /* patterns, weave and lanes as saved */
    for (s = 0; s < NSCENE; s++) {
        const scene_t *d = &dst.scene[s], *r = &src.scene[s];
        if ((uint32_t)s < on) {
            CHECK(memcmp(d->pat, r->pat, NSEQT) == 0 && d->used == r->used && d->mute == r->mute);
            CHECK(d->brain_key == r->brain_key && d->brain_scale == r->brain_scale && d->brain_deg == r->brain_deg);
            CHECK(d->weave == r->weave);
            for (k = 0; k < NKITM; k++)
                CHECK(d->kmute[k] == (fmt == 10 ? 0 : r->kmute[0]));   /* 11: the one mask for every kit; 10: none */
        } else {
            CHECK(all_zero(d, sizeof *d));                   /* format 10's other 16 scenes: empty */
        }
    }
    CHECK(memcmp(&dst.song, &src.song, sizeof src.song) == 0);
    CHECK(all_zero(&dst.gen, sizeof dst.gen));
}

static void t_roundtrip_and_bad_tail(void)
{
    static patterns_t P, U;
    wr_t w = {pack_buf, 0};
    lz_sink_t sink = {wr_put, &w};
    rd_t r = {pack_buf, 0, 0};
    lz_src_t src = {rd_get, &r};
    uint32_t i;

    fill_steps(&P, 300);
    P.gen.ver = GEN_VER;
    for (i = 0; i < sizeof P.gen.rec; i++)
        ((uint8_t *)P.gen.rec)[i] = (uint8_t)rnd();
    for (i = 0; i < sizeof P.mach; i++)                      /* (and the machine block after it: format 22's last bytes) */
        ((uint8_t *)&P.mach)[i] = (uint8_t)rnd();
    CHECK(lz_compress((const uint8_t *)&P, PAT_RAW_LEN, &sink) == 0);
    r.n = w.n;
    memset(&U, 0xA5, sizeof U);
    CHECK(lz_decompress(&src, (uint8_t *)&U, PAT_RAW_LEN) == 0);
    CHECK(memcmp(&U, &P, sizeof P) == 0);                    /* the blocks ride in the stream */

    r.n = w.n - 1;                                           /* a stream cut short: refused by the decoder */
    r.i = 0;
    memset(&U, 0xA5, sizeof U);
    CHECK(lz_decompress(&src, (uint8_t *)&U, PAT_RAW_LEN) != 0);

    r.n = w.n;                                               /* its last byte changed: decodes or not, never equal (project.c's CRC) */
    r.i = 0;
    pack_buf[w.n - 1] ^= 0xFF;
    memset(&U, 0xA5, sizeof U);
    CHECK(lz_decompress(&src, (uint8_t *)&U, PAT_RAW_LEN) != 0 || memcmp(&U, &P, sizeof P) != 0);
}

static uint32_t largest_fill(long budget)   /* the most random steps whose prefix stream (format 18: no generator block) packs within budget */
{
    static patterns_t P;
    uint32_t lo = 0, hi = NSEQT * NPATT * NSTEP;
    while (lo < hi) {
        uint32_t mid = (lo + hi + 1) / 2;
        long n;
        fill_steps(&P, mid);
        n = packed(&P, PAT_RAW_LEN18, STREAM_CAP);
        if (n >= 0 && n <= budget)
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo;
}

static void t_pack_capacity(void)
{
    static patterns_t P;
    uint32_t n156 = largest_fill((long)STREAM_CAP - 156), ncap = largest_fill((long)STREAM_CAP);
    long base, base156, zero_tail, rand_tail, valid_tail;
    uint32_t i;
    int t;

    fill_steps(&P, n156);                                    /* a project 156 bytes below the cap before the block */
    base = packed(&P, PAT_RAW_LEN18, STREAM_CAP);   /* (before the block: format 18's stream, the hit settings in it) */
    CHECK(base > 0 && base <= (long)STREAM_CAP - 156 && base > (long)STREAM_CAP - 156 - 20);
    base156 = base;

    memset(&P.gen, 0, sizeof P.gen);                         /* generators off: a few bytes (a zero run) */
    memset(&P.mach, 0, sizeof P.mach);                       /* (this test is format 21's stream: the generator block last) */
    zero_tail = packed(&P, PAT_RAW_LEN21, STREAM_CAP);
    CHECK(zero_tail >= base && zero_tail - base <= 12);

    P.gen.ver = GEN_VER;                                     /* the worst case: 154 incompressible bytes */
    for (i = 0; i < sizeof P.gen.rec; i++)
        ((uint8_t *)P.gen.rec)[i] = (uint8_t)rnd();
    rand_tail = packed(&P, PAT_RAW_LEN21, STREAM_CAP);
    CHECK(rand_tail > 0 && rand_tail <= (long)STREAM_CAP);
    CHECK(rand_tail - base >= 150 && rand_tail - base <= 156);     /* 154 bytes and 1 or 2 literal control bytes */

    for (t = 0; t < NTRK; t++) {                             /* eight valid Euclid records with random generators */
        gen_t g;
        int j;
        gen_defaults(&g, GK_EUCLID, 0);
        g.eu.logic = (uint8_t)(rnd() % EL_N);
        g.eu.replace = (uint8_t)(rnd() & 1u);
        for (j = 0; j < GEN_NEU; j++) {
            g.eu.g[j].en = (uint8_t)(rnd() & 1u);
            g.eu.g[j].steps = (uint8_t)(1 + rnd() % 64u);
            g.eu.g[j].pulses = (uint8_t)(rnd() % 65u);
            g.eu.g[j].rot = (int8_t)((int)(rnd() % 127u) - 63);
            g.eu.g[j].note = (uint8_t)(rnd() % 128u);
            g.eu.g[j].vel = (uint8_t)(1 + rnd() % 127u);
        }
        CHECK(gen_store(&P, t, &g) == 0);
    }
    valid_tail = packed(&P, PAT_RAW_LEN21, STREAM_CAP);
    CHECK(valid_tail > 0 && valid_tail - base <= 156 && valid_tail <= (long)STREAM_CAP);

    fill_steps(&P, ncap);                                    /* a project packing right up to the cap: the block does not fit */
    base = packed(&P, PAT_RAW_LEN18, STREAM_CAP);   /* (before the block: format 18's stream, the hit settings in it) */
    CHECK(base > (long)STREAM_CAP - 20 && base <= (long)STREAM_CAP);       /* it saved as a format 12 to 17 stream */
    P.gen.ver = GEN_VER;
    for (i = 0; i < sizeof P.gen.rec; i++)
        ((uint8_t *)P.gen.rec)[i] = (uint8_t)rnd();
    CHECK(packed(&P, PAT_RAW_LEN21, STREAM_CAP) == -1);      /* MEMORY FULL: nothing written (project_save returns -7) */
    printf("projstream: cap %u, a project at %ld before the block: zero block +%ld, random block +%ld, valid records +%ld\n",
           (unsigned)STREAM_CAP, base156, zero_tail - base156, rand_tail - base156, valid_tail - base156);
}

/* format 22's machine block (song machine Task 3) in the slot: none (the zero block of a project that never used the
 * machine: a zero run, a few bytes), and every one of its 11 scenes made (mach_scene_new: their seeds, the rest repeats) */
static void t_pack_mach(void)
{
    static patterns_t P;
    long base, zero, full;
    fill_steps(&P, 300);
    memset(&P.mach, 0, sizeof P.mach);
    base = packed(&P, PAT_RAW_LEN21, STREAM_CAP);
    zero = packed(&P, PAT_RAW_LEN, STREAM_CAP);
    CHECK(base > 0 && zero >= base && zero - base <= 12);
    for (int s = 0; s < MACH_NSC; s++)
        mach_scene_new(&P.mach, s, -1, rnd());
    full = packed(&P, PAT_RAW_LEN, STREAM_CAP);
    CHECK(full > zero && full - base <= 520);         /* (at worst the 504 bytes and their literal markers) */
    printf("projstream: the machine block: none +%ld, 11 scenes +%ld\n", zero - base, full - base);
}

static void t_kind_tags_and_clamp(void)
{
    static patterns_t P, U;
    static uint8_t kit_rec[GEN_B] = {0x8e, 0x1e, 0x20, 0x39, 0x64, 0x80, 0x8c, 0x9e, 0xfc, 0x07};   /* a Stars record, kit view */
    wr_t w = {pack_buf, 0};
    lz_sink_t sink = {wr_put, &w};
    rd_t r = {pack_buf, 0, 0};
    lz_src_t src = {rd_get, &r};
    gen_t g, h, d;

    patterns_init(&P);
    gen_defaults(&g, GK_STARS, 0);
    g.st.catalog = 3;
    g.st.spin = 99;
    CHECK(gen_store(&P, 2, &g) == 0);                        /* track 3: Stars */
    gen_defaults(&g, GK_EUCLID, 0);
    g.eu.g[0].en = 1;
    g.eu.g[0].pulses = 5;
    CHECK(gen_store(&P, 3, &g) == 0);                        /* track 4: Euclid */
    memcpy(P.gen.rec[7], kit_rec, GEN_B);                    /* track 8: a kit-view record: sound-mask bits where a synth keeps its scale */
    P.gen.rec[4][0] = 0x01;                                  /* track 5, 6: a tag and no payload */
    P.gen.rec[5][0] = 0x02;
    P.gen.rec[6][0] = 0x03;                                  /* track 7: tag 3, sub-kind 0 (TURING), a zero payload */

    CHECK(lz_compress((const uint8_t *)&P, PAT_RAW_LEN, &sink) == 0);        /* save */
    r.n = w.n;
    memset(&U, 0xA5, sizeof U);
    CHECK(lz_decompress(&src, (uint8_t *)&U, PAT_RAW_LEN) == 0);             /* load */
    patterns_upgrade(&U, PAT_RAW_LEN);
    gen_clamp(&U);

    CHECK(memcmp(U.gen.rec[2], P.gen.rec[2], GEN_B) == 0 && memcmp(U.gen.rec[3], P.gen.rec[3], GEN_B) == 0);
    CHECK(memcmp(U.gen.rec[7], kit_rec, GEN_B) == 0);                         /* kit-view bits survive load and clamp */
    /* a tag with no payload is normalised by gen_clamp (steps >= 1, vel/gate >= 1: Part 1's gen_unpack/gen_pack), the tag is kept */
    CHECK((U.gen.rec[4][0] & 3) == 1 && (U.gen.rec[5][0] & 3) == 2);
    {                                                                         /* an EXTENDED record with a zero payload loads as its defaults (addendum 9.5) */
        uint8_t want[GEN_B];
        gen_defaults(&d, GK_TURING, 0);
        gen_pack(&d, want);
        CHECK(memcmp(U.gen.rec[6], want, GEN_B) == 0);
    }

    memset(&g, 0, sizeof g);                                 /* the kind tag decides what a record means */
    memset(&h, 0, sizeof h);
    memset(&d, 0, sizeof d);
    CHECK(gen_load(&U, 2, GK_STARS, 0, &g) == 1 && g.st.catalog == 3 && g.st.spin == 99);
    CHECK(gen_load(&U, 2, GK_EUCLID, 0, &h) == 0);                            /* a Stars record read as Euclid: defaults */
    gen_defaults(&d, GK_EUCLID, 0);
    CHECK(memcmp(&h, &d, sizeof h) == 0);
    memset(&h, 0, sizeof h);
    CHECK(gen_load(&U, 3, GK_STARS, 0, &h) == 0);                             /* and the other way */
    gen_defaults(&d, GK_STARS, 0);
    CHECK(memcmp(&h, &d, sizeof h) == 0);

    {   /* clamp is idempotent; a block of an unknown version reads as defaults whatever the records hold */
        static patterns_t V;
        memcpy(&V, &U, sizeof V);
        gen_clamp(&V);
        CHECK(memcmp(&V, &U, sizeof V) == 0);
        V.gen.ver = 0x7F;
        gen_clamp(&V);
        memset(&g, 0, sizeof g);
        CHECK(gen_load(&V, 2, GK_STARS, 0, &g) == 0);
    }
}

/* ---- 16 stars: polyphony 1..16, bit 77 (GS_POLY_HI) the high bit of poly - 1; an old record reads as it did ---- */
static void t_poly16_roundtrip(void)
{
    gen_t g, h;
    uint8_t b[GEN_B];
    int p;
    for (p = 1; p <= 16; p++) {
        gen_defaults(&g, GK_STARS, 0);
        g.st.poly = (uint8_t)p;
        gen_pack(&g, b);
        CHECK((b[77 >> 3] >> (77 & 7) & 1) == (p > 8));                          /* bit 3 of poly - 1 */
        CHECK(((b[6] | b[7] << 8) >> 6 & 7) == ((p - 1) & 7));                     /* bits 54..56 (bytes 6, 7): the low three */
        memset(&h, 0, sizeof h);
        CHECK(gen_unpack(b, GK_STARS, 0, &h) == 1 && h.st.poly == p);
    }
    gen_defaults(&g, GK_STARS, 0);
    g.st.poly = 40;                                                               /* past the top: packed as 16 */
    gen_pack(&g, b);
    CHECK(gen_unpack(b, GK_STARS, 0, &h) == 1 && h.st.poly == 16);
    printf("ok poly16_roundtrip\n");
}

/* Stars records packed by the build before 16 stars (tests/fixtures/gen_stars_f19.txt) unpack to the same fields, and pack
 * back to the same bytes */
static void t_old_record_same(void)
{
    static const gen_st_t want[2] = {{20, 201, 37, 73, 5, 99, 41, 66, 8, 87, 7, 1, 9, 5},
                                     {0, 0, 127, 0, 8, 1, 100, 100, 1, 0, 15, 0, 15, 15}};
    char line[256];
    int n = 0;
    FILE *f = fopen("tests/fixtures/gen_stars_f19.txt", "r");
    CHECK(f != 0);
    while (f && fgets(line, sizeof line, f)) {
        uint8_t b[GEN_B], b2[GEN_B];
        unsigned v[GEN_B];
        gen_t g;
        int i;
        if (line[0] == '#')
            continue;
        if (n >= 2 || sscanf(line, "%x %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x", &v[0], &v[1], &v[2], &v[3], &v[4],
                             &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12], &v[13], &v[14], &v[15], &v[16], &v[17],
                             &v[18]) != GEN_B) {
            CHECK(!"a fixture line of 19 hex bytes, two of them");
            break;
        }
        for (i = 0; i < GEN_B; i++)
            b[i] = (uint8_t)v[i];
        memset(&g, 0, sizeof g);
        CHECK(gen_unpack(b, GK_STARS, 0, &g) == 1);
        CHECK(memcmp(&g.st, &want[n], sizeof g.st) == 0);
        gen_pack(&g, b2);
        CHECK(memcmp(b, b2, GEN_B) == 0);
        n++;
    }
    if (f)
        fclose(f);
    CHECK(n == 2);
    printf("ok old_record_same\n");
}

/* proj.rsv[2]'s Bluetooth bits through bt_keep's rule (app/bt_bits.h): on a build without Bluetooth MIDI (FM1B_BLE_MIDI
 * 0) a project saved by a build with it, its BT MIDI switched off, keeps that bit through every audio setting and so
 * saves it back unchanged; the other bits are untouched. On a build with Bluetooth MIDI the bit is the player's. (The
 * rule only, pure: rsv[2] is in the settings record, not this stream. The load, save and reboot round trip with the bit
 * set is tests/scenarios/bt_audio.xy's, expect btmidioff) */
static void t_rsv_bit_rule(void)
{
    const unsigned BT = BT_MIDI_OFF | BT_AUDIO_ON;
    for (unsigned r = 0; r < 256u; r++)
        for (int audio = 0; audio < 2; audio++)
            for (int midi = 0; midi < 2; midi++) {
                unsigned o = bt_rsv2((uint8_t)r, audio, midi, 0), m = bt_rsv2((uint8_t)r, audio, midi, 1);
                CHECK((o & BT_MIDI_OFF) == (r & BT_MIDI_OFF));
                CHECK((o & BT_AUDIO_ON) == (audio ? BT_AUDIO_ON : 0u));
                CHECK((o & ~BT) == (r & ~BT));
                CHECK((m & BT_MIDI_OFF) == (midi ? 0u : BT_MIDI_OFF));
                CHECK((m & ~BT) == (r & ~BT));
            }
    CHECK(bt_rsv2(BT_MIDI_OFF | 4u, 1, 1, 0) == (BT_MIDI_OFF | BT_AUDIO_ON | 4u));   /* (AUTOSAVE_OFF beside it) */
    printf("ok rsv_bit_rule\n");
}

/* format 21 (ours: upstream's 20 plus the generator block) beside upstream's 19 and 20: the stream's raw length tells
 * them apart, and our builds' old 19 (the generator block's 71,726 bytes under the number upstream gave TP_RUP) from
 * upstream's (71,572). proj_len_ok: the length a format 19..21 save writes; proj_ours_old: our old 19, refused;
 * proj_stream_ok: what a load takes beside a format's settings (an older layout's prefix too: a torn save) */
static void t_proj_len_rules(void)
{
    static const uint32_t F[4] = {18u, 19u, 20u, 21u}, L[2] = {71572u, 71726u};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 2; j++) {
            uint32_t f = F[i], n = L[j];
            CHECK(proj_ours_old(f, n) == (f == 19u && n == 71726u));
            CHECK(proj_len_ok(f, n) == ((f == 19u || f == 20u) ? n == 71572u : f == 21u ? n == 71726u : 0));
        }
    CHECK(PAT_RAW_LEN21 == 71726u && PAT_RAW_LEN18 == 71572u);
    CHECK(proj_stream_ok(19u, 71572u) && proj_stream_ok(20u, 71572u) && proj_stream_ok(21u, 71726u));
    CHECK(!proj_stream_ok(19u, 71726u) && !proj_stream_ok(20u, 71726u));          /* never a generator block under 19, 20 */
    CHECK(proj_stream_ok(21u, 71572u) && proj_stream_ok(21u, PAT_RAW_LEN_PRE));    /* a torn save: an older prefix */
    CHECK(proj_stream_ok(19u, PAT_RAW_LEN_PRE) && proj_stream_ok(18u, 71572u) && proj_stream_ok(17u, PAT_RAW_LEN_PRE));
    CHECK(!proj_stream_ok(21u, 0u) && !proj_stream_ok(19u, 0u) && !proj_stream_ok(21u, 71727u) && !proj_stream_ok(25u, 71726u));   /* (fg D-FMT: 24 now ours) */
    CHECK(!proj_stream_ok(9u, PAT_RAW_LEN10));
    printf("ok proj_len_rules\n");
}

/* format 22 (the song machine's block after the generators, song machine Task 3): a save writes 72,230 bytes; a format 21
 * stream (71,726) beside 22's settings is a torn save, its prefix (it loads, the block zero: compose mode); 22's stream
 * beside older settings (a torn save the other way: 21's, 14's) loads by its own length, as 21's did (genpersist.xy);
 * never under 19 or 20 (their old ambiguity); 21's own rules unchanged */
static void t_len_ok_22(void)
{
    CHECK(PAT_RAW_LEN == 72230u && PAT_RAW_LEN21 == 71726u);
    CHECK(proj_len_ok(22u, 72230u) && !proj_len_ok(22u, 71726u) && !proj_len_ok(21u, 72230u) && proj_len_ok(21u, 71726u));
    CHECK(proj_stream_ok(22u, 72230u));
    CHECK(proj_stream_ok(22u, 71726u) && proj_stream_ok(22u, 71572u) && proj_stream_ok(22u, PAT_RAW_LEN_PRE));   /* torn: prefixes */
    CHECK(proj_stream_ok(21u, 72230u) && proj_stream_ok(14u, 72230u) && proj_stream_ok(18u, 72230u));
    CHECK(!proj_stream_ok(20u, 72230u) && !proj_stream_ok(19u, 72230u));
    CHECK(!proj_ours_old(19u, 72230u) && !proj_ours_old(22u, 71726u) && proj_ours_old(19u, 71726u));
    CHECK(!proj_stream_ok(25u, 72230u) && !proj_stream_ok(22u, 72231u) && !proj_stream_ok(22u, 0u));   /* (fg D-FMT: 25 the
                                                         * first format past this build's) */
    /* format 23 (sm B3: the delay's note values, the arp's dotted speeds): 22's stream, its rules 22's */
    CHECK(proj_len_ok(23u, 72230u) && !proj_len_ok(23u, 71726u) && proj_stream_ok(23u, 72230u) &&
          proj_stream_ok(23u, 71726u) && proj_stream_ok(23u, 71572u) && !proj_stream_ok(23u, 72231u) && !proj_ours_old(23u, 71726u));
    /* format 24 (fg D-FMT, the owner's (a)): 23 with a new number, its stream 22's, its rules 23's */
    CHECK(proj_len_ok(24u, 72230u) && !proj_len_ok(24u, 71726u) && proj_stream_ok(24u, 72230u) &&
          proj_stream_ok(24u, 71726u) && proj_stream_ok(24u, 71572u) && !proj_stream_ok(24u, 72231u) && !proj_ours_old(24u, 71726u));
    {                                                    /* the torn save's prefix: the block zeroed past it (garbage first) */
        static patterns_t P, U;
        uint8_t *b = (uint8_t *)&P;
        for (uint32_t i = 0; i < sizeof P; i++)
            b[i] = (uint8_t)rnd();
        memcpy(&U, &P, sizeof U);
        patterns_upgrade(&U, PAT_RAW_LEN21);
        CHECK(memcmp(&U, &P, PAT_RAW_LEN21) == 0 && all_zero(&U.mach, sizeof U.mach));
        memcpy(&U, &P, sizeof U);
        patterns_upgrade(&U, PAT_RAW_LEN);               /* 22's own: untouched */
        CHECK(memcmp(&U, &P, sizeof U) == 0);
    }
    printf("ok len_ok_22\n");
}

/* the settings' tracks are NTP bytes of par[] from format 19 on, upstream's and ours alike: our 21 reads upstream's 19
 * and 20 at its own width. 318 is upstream 105c70e's NTP (TP_RUP 317 its last parameter). A TP_* of ours past TP_RUP
 * would make the widths differ: this fails first */
static void t_ntp_matches_upstream(void)
{
    CHECK(NTP == 318 && TP_RUP == 317 && TP_RUP == NTP - 1);
    printf("ok ntp_matches_upstream\n");
}

int main(void)
{
    t_layout();
    t_kind();
    t_upgrade_same_and_prefix_pre();
    t_upgrade_old(10);
    t_upgrade_old(11);
    t_roundtrip_and_bad_tail();
    t_pack_capacity();
    t_pack_mach();
    t_kind_tags_and_clamp();
    t_poly16_roundtrip();
    t_old_record_same();
    t_rsv_bit_rule();
    t_proj_len_rules();
    t_len_ok_22();
    t_ntp_matches_upstream();
    printf("projstream: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
