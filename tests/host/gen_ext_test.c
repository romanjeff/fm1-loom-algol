/* SPDX-License-Identifier: GPL-3.0-only */
/* EXTENDED generator records (tag 3: TURING, GRIDS, NEBULA; LIFE's sub-kind 1 cut 2026-11-04, read as none), addendum
 * sections 9.1 to 9.5: the bit layouts against an
 * encoder written apart from pattern.c, the field tables, defaults, round trips, zero payloads, one-bit payloads, sub-kinds
 * 3..7, fuzz. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "pattern.h"

static uint32_t rs = 0x13572468u;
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

static void tput(uint8_t *b, unsigned pos, unsigned n, uint32_t v)
{
    unsigned i;
    for (i = 0; i < n; i++, pos++)
        if ((v >> i) & 1u)
            b[pos / 8] = (uint8_t)(b[pos / 8] | (1u << (pos % 8)));
}

static const int XK[2] = {GK_TURING, GK_GRIDS};      /* the EXTENDED kinds with a table of their own besides Nebula's */
static gen_t rnd_tu(void)
{
    gen_t g;
    int i;
    memset(&g, 0, sizeof g);
    g.kind = GK_TURING;
    g.tu.len = (uint8_t)rr(4, 32);
    g.tu.write = (uint8_t)rr(0, 100);
    g.tu.pb = (uint8_t)rr(1, 8);
    g.tu.vb = (uint8_t)rr(1, 4);
    g.tu.gb = (uint8_t)rr(1, 2);
    g.tu.thr = (uint8_t)rr(0, (1 << g.tu.gb) - 1);
    g.tu.range = (uint8_t)rr(1, 48);
    g.tu.vmin = (uint8_t)rr(1, 127);
    g.tu.vmax = (uint8_t)rr(g.tu.vmin, 127);
    g.tu.spf = (uint8_t)rr(1, 32);
    g.tu.div_idx = (uint8_t)rr(0, 11);
    g.tu.nlen = (uint8_t)rr(1, 100);
    g.tu.seed = (uint16_t)rnd();
    g.tu.init = rnd();
    for (i = 0; i < 4; i++)
        g.tu.pool[i] = (uint8_t)rr(0, 127);
    g.tu.kmask = (uint16_t)(rnd() & 0x7FFu);
    return g;
}
static gen_t rnd_gr(void)
{
    gen_t g;
    int i;
    memset(&g, 0, sizeof g);
    g.kind = GK_GRIDS;
    g.gr.x = (uint8_t)rr(0, 255);
    g.gr.y = (uint8_t)rr(0, 255);
    g.gr.chaos = (uint8_t)rr(0, 255);
    for (i = 0; i < 3; i++) {
        g.gr.dens[i] = (uint8_t)rr(0, 255);
        g.gr.snd[i] = (uint8_t)rr(0, 11);
    }
    g.gr.vel_n = (uint8_t)rr(1, 127);
    g.gr.vel_a = (uint8_t)rr(1, 127);
    g.gr.gate = (uint8_t)rr(4, 99);
    return g;
}

/* the addendum's tables, literally (9.2 to 9.4), with an encoder of its own */
static void spec_tu(const gen_t *g, uint8_t b[GEN_B])
{
    const gen_tu_t *t = &g->tu;
    int i;
    memset(b, 0, GEN_B);
    tput(b, 0, 2, 3);                                 /* kind 0-1 = 3 */
    tput(b, 2, 3, 0);                                 /* sub-kind 2-4 = 0 */
    tput(b, 5, 5, (uint32_t)(t->len - 4));            /* register length - 4: 5-9 */
    tput(b, 10, 7, t->write);                         /* write percent 10-16 */
    tput(b, 17, 3, (uint32_t)(t->pb - 1));            /* pitch bits - 1: 17-19 */
    tput(b, 20, 2, (uint32_t)(t->vb - 1));            /* velocity bits - 1: 20-21 */
    tput(b, 22, 1, (uint32_t)(t->gb - 1));            /* gate bits - 1: 22 */
    tput(b, 23, 2, t->thr);                           /* gate threshold 23-24 */
    tput(b, 25, 6, (uint32_t)(t->range - 1));         /* pitch range - 1: 25-30 */
    tput(b, 31, 7, t->vmin);                          /* 31-37 */
    tput(b, 38, 7, t->vmax);                          /* 38-44 */
    tput(b, 45, 5, (uint32_t)(t->spf - 1));           /* steps per fire - 1: 45-49 */
    tput(b, 50, 4, t->div_idx);                       /* division 50-53 */
    tput(b, 54, 7, t->nlen);                          /* note length percent 54-60 */
    tput(b, 61, 16, t->seed);                         /* seed 61-76 */
    tput(b, 77, 32, t->init);                         /* register init 77-108 */
    for (i = 0; i < 4; i++)
        tput(b, 109 + 7u * (unsigned)i, 7, t->pool[i]);   /* note pool 109-136 */
    tput(b, 137, 11, t->kmask);                       /* kit sound mask 137-147; 148-151 spare */
}
static void spec_gr(const gen_t *g, uint8_t b[GEN_B])
{
    const gen_gr_t *r = &g->gr;
    memset(b, 0, GEN_B);
    tput(b, 0, 2, 3);
    tput(b, 2, 3, 2);                                 /* sub-kind 2 */
    tput(b, 5, 8, r->x);                              /* 5-12 */
    tput(b, 13, 8, r->y);                             /* 13-20 */
    tput(b, 21, 8, r->chaos);                         /* 21-28 */
    tput(b, 29, 8, r->dens[0]);                       /* 29-36 */
    tput(b, 37, 8, r->dens[1]);                       /* 37-44 */
    tput(b, 45, 8, r->dens[2]);                       /* 45-52 */
    tput(b, 53, 4, r->snd[0]);                        /* 53-56 */
    tput(b, 57, 4, r->snd[1]);                        /* 57-60 */
    tput(b, 61, 4, r->snd[2]);                        /* 61-64 */
    tput(b, 65, 7, r->vel_n);                         /* 65-71 */
    tput(b, 72, 7, r->vel_a);                         /* 72-78 */
    tput(b, 79, 7, r->gate);                          /* 79-85; 86-151 spare */
}

static void t_consts(void)
{
    CHECK(GK_NONE == 0 && GK_EUCLID == 1 && GK_STARS == 2 && GK_NEBULA == 3 && GK_TURING == 4 && GK_GRIDS == 5 &&
          GK_BASS == 6 && GK_CHORDS == 7 && GK_GROOVE == 8 && GK_N == (MOD_FUGUE ? 10 : 9));   /* (the players' order; Life cut,
                                                       * Grids renumbered: 2026-11-04; the song machine's appended, Groove's
                                                       * record: Task 10; the fugue's GK_FUGUE 9 with its module: fugue Task 1) */
    CHECK(gen_x_sub(GK_TURING) == 0 && gen_x_sub(GK_GRIDS) == 2 && gen_x_sub(GK_NEBULA) == 3 && gen_x_sub(GK_GROOVE) == 6);
    CHECK(gen_x_sub(GK_BASS) == 4 && gen_x_sub(GK_CHORDS) == 5 && gen_is_x(GK_BASS) && gen_is_x(GK_CHORDS) &&
          gen_is_x(GK_GROOVE));   /* (Bass's record: Task 11; Chords': Task 12) */
    CHECK(gen_x_kind(0) == GK_TURING && gen_x_kind(1) == GK_NONE && gen_x_kind(2) == GK_GRIDS && gen_x_kind(3) == GK_NEBULA);
    CHECK(gen_x_kind(4) == GK_BASS && gen_x_kind(5) == GK_CHORDS && gen_x_kind(6) == GK_GROOVE);
#if MOD_FUGUE && FUGUE_LIVE
    CHECK(gen_x_kind(7) == GK_FUGUE);                     /* (fugue Task 1: sub-kind 7, read only while the fugue is live) */
#else
    CHECK(gen_x_kind(7) == GK_NONE);
#endif
    CHECK(GX_TAG == 3u && GX_SUB == 2u && GX_PAY == 5u && GEN_B == 19);
    CHECK(sizeof(gen_block_t) == 154 && sizeof(patterns_t) == 72230u);       /* the block and the stream do not grow */
    CHECK(sizeof(gen_tu_t) <= 32 && sizeof(gen_gr_t) <= 12);
    printf("ok consts\n");
}

/* GROOVE's record (Task 10): its defaults, a round trip of every field, the ranges, a zero payload as the defaults, and a
 * written record's payload never zero (the speed excludes 0) */
static void t_groove_rec(void)
{
    gen_t g, h;
    uint8_t b[GEN_B];
    CHECK(gen_fd_count(GK_GROOVE) == GFGV_N && GFGV_N == 7);
    gen_defaults(&g, GK_GROOVE, 1);
    CHECK(g.kind == GK_GROOVE && g.gv.fam == 0 && g.gv.fill == 1 && g.gv.crash == 1 && g.gv.style == 0 && g.gv.speed == 2 &&
          g.gv.ent == 30 && g.gv.seed == 0);
    CHECK(gen_gv_fill(0) == 4 && gen_gv_fill(1) == 8 && gen_gv_fill(2) == 16);
    g.gv.fam = 4, g.gv.fill = 2, g.gv.crash = 0, g.gv.style = 5, g.gv.speed = 1, g.gv.ent = 0, g.gv.seed = 65535;
    gen_pack(&g, b);
    CHECK((b[0] & 3u) == GX_TAG && (b[0] >> 2 & 7u) == 6u && !(b[4] & 0x80u) && !b[5]);   /* (bits 5..38: the rest zero) */
    CHECK(gen_unpack(b, GK_GROOVE, 1, &h) == 1);
    CHECK(h.gv.fam == 4 && h.gv.fill == 2 && h.gv.crash == 0 && h.gv.style == 5 && h.gv.speed == 1 && h.gv.ent == 0 &&
          h.gv.seed == 65535);
    CHECK(gen_unpack(b, GK_GRIDS, 1, &h) == 0 && h.kind == GK_GRIDS);   /* (another kind: its defaults) */
    g.gv.fam = 9, g.gv.fill = 3, g.gv.style = 7, g.gv.speed = 0, g.gv.ent = 120;
    gen_pack(&g, b);
    gen_unpack(b, GK_GROOVE, 0, &h);
    CHECK(h.gv.fam == 4 && h.gv.fill == 1 && h.gv.style == 0 && h.gv.speed == 1 && h.gv.ent == 100);
    memset(b, 0, sizeof b);
    b[0] = (uint8_t)(GX_TAG | 6u << 2);               /* a zero payload: the defaults */
    CHECK(gen_unpack(b, GK_GROOVE, 1, &h) == 1 && h.gv.speed == 2 && h.gv.fill == 1 && h.gv.ent == 30);
    printf("ok groove_rec\n");
}

/* BASS's record (Task 11, sub-kind 4): its defaults, a round trip of every field, the ranges, a zero payload as the defaults,
 * the speed the field that excludes 0 */
static void t_bass_rec(void)
{
    gen_t g, h;
    uint8_t b[GEN_B];
    CHECK(gen_fd_count(GK_BASS) == GFBS_N && GFBS_N == 11);
    gen_defaults(&g, GK_BASS, 0);
    CHECK(g.kind == GK_BASS && g.bs.dens == 50 && g.bs.anch == 50 && g.bs.intv == 2 && g.bs.octs == 0 && g.bs.len == 2 &&
          g.bs.oct == 0 && g.bs.style == 0 && g.bs.fam == 0 && g.bs.speed == 2 && g.bs.ent == 30 && g.bs.seed == 0);   /* (the
                                                   * template as written; the roots E1..D#2: review I1, C1) */
    CHECK(gen_bs_len(0) == 1 && gen_bs_len(1) == 2 && gen_bs_len(2) == 4 && gen_bs_len(3) == 4);
    g.bs.dens = 0, g.bs.anch = 100, g.bs.intv = 7, g.bs.octs = 2, g.bs.len = 0, g.bs.oct = 3, g.bs.style = 5, g.bs.fam = 4;
    g.bs.speed = 1, g.bs.ent = 100, g.bs.seed = 65535;
    gen_pack(&g, b);
    CHECK((b[0] & 0x1Fu) == (GX_TAG | 4u << GX_SUB));
    CHECK(gen_unpack(b, GK_BASS, 0, &h) == 1 && !memcmp(&g.bs, &h.bs, sizeof g.bs));
    g.bs.intv = 1, g.bs.octs = 0, g.bs.oct = 0, g.bs.style = 0, g.bs.fam = 0, g.bs.speed = 3, g.bs.ent = 0, g.bs.seed = 0, g.bs.dens = 0;
    g.bs.anch = 0;
    gen_pack(&g, b);                                   /* (every knob at its lowest: the speed keeps the payload non-zero) */
    CHECK(gen_unpack(b, GK_BASS, 0, &h) == 1 && !memcmp(&g.bs, &h.bs, sizeof g.bs));
    memset(b, 0, sizeof b);
    b[0] = (uint8_t)(GX_TAG | 4u << GX_SUB);
    CHECK(gen_unpack(b, GK_BASS, 0, &h) == 1 && h.bs.len == 2 && h.bs.speed == 2 && h.bs.dens == 50);   /* zero payload */
    tput(b, 22, 2, 3);                                 /* octaves 3, length 3, octave 7, style 7, family 7, speed 0 */
    tput(b, 24, 2, 3);
    tput(b, 26, 3, 7);
    tput(b, 29, 3, 7);
    tput(b, 32, 3, 7);
    tput(b, 35, 2, 0);
    tput(b, 5, 7, 50);                                 /* (a payload) */
    CHECK(gen_unpack(b, GK_BASS, 0, &h) == 1 && h.bs.len == 2 && h.bs.octs == 2 && h.bs.oct == 3 && h.bs.style == 0 &&
          h.bs.fam == 4 && h.bs.speed == 1);           /* stored past the ranges: len 3 reads 4 bars, the others clamp/reset */
    printf("ok bass_rec\n");
}

/* CHORDS' record (Task 12, sub-kind 5): its defaults, a round trip of every field, the ranges, a zero payload as the
 * defaults, the speed and the velocity the fields that exclude 0 */
static int tail_zero(const uint8_t *b, unsigned from);
static void t_chords_rec(void)
{
    gen_t g, h;
    uint8_t b[GEN_B];
    CHECK(gen_fd_count(GK_CHORDS) == GFCH_N && GFCH_N == 17);
    gen_defaults(&g, GK_CHORDS, 0);
    CHECK(g.kind == GK_CHORDS && g.ch.chg == 0 && g.ch.hold == 30 && g.ch.cplx == 0 && g.ch.play == 30 && g.ch.oct == 4 &&
          g.ch.vel == 96 && g.ch.vvar == 0 && g.ch.lvar == 0 && g.ch.gvar == 0 && g.ch.style == 0 && g.ch.speed == 2 &&
          g.ch.ent == 30 && g.ch.seed == 0);
    for (int i = 0; i < 4; i++)
        CHECK(g.ch.prob[i] == 100);
    g.ch.chg = 100, g.ch.hold = 0, g.ch.cplx = 100, g.ch.play = 0, g.ch.oct = 6, g.ch.vel = 127, g.ch.vvar = 100;
    g.ch.lvar = 1, g.ch.gvar = 99, g.ch.prob[0] = 0, g.ch.prob[1] = 50, g.ch.prob[2] = 100, g.ch.prob[3] = 7, g.ch.style = 5;
    g.ch.speed = 1, g.ch.ent = 100, g.ch.seed = 65535;
    gen_pack(&g, b);
    CHECK((b[0] & 0x1Fu) == (GX_TAG | 5u << GX_SUB) && tail_zero(b, 120));
    CHECK(gen_unpack(b, GK_CHORDS, 0, &h) == 1 && !memcmp(&g.ch, &h.ch, sizeof g.ch));
    CHECK(gen_unpack(b, GK_BASS, 0, &h) == 0 && h.kind == GK_BASS);   /* (another kind: its defaults) */
    memset(b, 0, sizeof b);
    b[0] = (uint8_t)(GX_TAG | 5u << GX_SUB);
    CHECK(gen_unpack(b, GK_CHORDS, 0, &h) == 1 && h.ch.hold == 30 && h.ch.speed == 2 && h.ch.vel == 96);   /* zero payload */
    tput(b, 33, 3, 0);                                 /* octave 0, speed 0, style 7, velocity 0: past the ranges */
    tput(b, 95, 2, 0);
    tput(b, 92, 3, 7);
    tput(b, 36, 7, 0);
    tput(b, 5, 7, 120);                                /* (a payload: change 120) */
    CHECK(gen_unpack(b, GK_CHORDS, 0, &h) == 1 && h.ch.oct == 2 && h.ch.speed == 1 && h.ch.style == 0 && h.ch.vel == 1 &&
          h.ch.chg == 100);
    printf("ok chords_rec\n");
}

/* the tables: counts, no overlap, inside the payload, the used bits the addendum counts (148, 86 with the 5 tag bits) */
static void t_tables(void)
{
    static const int kinds[2] = {GK_TURING, GK_GRIDS};
    static const unsigned counts[2] = {19, 12}, used[2] = {148, 86};
    int k;
    unsigned i;
    CHECK(gen_fd_count(GK_TURING) == GFT_N && gen_fd_count(GK_GRIDS) == GFG_N);
    CHECK(gen_fd_count(GK_EUCLID) == 0 && gen_fd_count(GK_STARS) == 0 && gen_fd_count(GK_NONE) == 0 && gen_fd_count(GK_N) == 0);
    for (k = 0; k < 2; k++) {
        uint8_t map[GEN_B];
        unsigned bits = GX_PAY;
        memset(map, 0, sizeof map);
        CHECK(gen_fd_count(kinds[k]) == counts[k]);
        CHECK(gen_fd(kinds[k], -1) == 0 && gen_fd(kinds[k], (int)counts[k]) == 0);
        for (i = 0; i < counts[k]; i++) {
            const gen_fd_t *d = gen_fd(kinds[k], (int)i);
            unsigned b, pos, w, sz;
            CHECK(d != 0);
            if (!d)
                continue;
            pos = d->pos;
            w = d->width;
            sz = d->sz;
            CHECK(w >= 1 && w <= 32 && pos >= GX_PAY && pos + w <= GEN_B * 8u);
            CHECK(sz == 1 || sz == 2 || sz == 4);
            CHECK(sz * 8u >= w || d->policy != GFD_RAW);
            for (b = pos; b < pos + w && b < GEN_B * 8u; b++) {
                CHECK(!(map[b / 8] >> (b % 8) & 1));          /* no two fields share a bit */
                map[b / 8] = (uint8_t)(map[b / 8] | (1u << (b % 8)));
            }
            bits += w;
        }
        CHECK(bits == used[k]);
    }
    printf("ok tables\n");
}

static void t_layout(void)
{
    int n;
    gen_t g;
    uint8_t got[GEN_B], want[GEN_B];
    for (n = 0; n < 50000; n++) {
        g = rnd_tu();
        memset(got, 0xFF, sizeof got);                /* pack writes all 19 bytes */
        gen_pack(&g, got);
        spec_tu(&g, want);
        CHECK(memcmp(got, want, GEN_B) == 0);
        g = rnd_gr();
        memset(got, 0xFF, sizeof got);
        gen_pack(&g, got);
        spec_gr(&g, want);
        CHECK(memcmp(got, want, GEN_B) == 0);
    }
    printf("ok layout\n");
}

static int payload_zero(const uint8_t *b)
{
    int i;
    if (b[0] & 0xE0u)
        return 0;
    for (i = 1; i < GEN_B; i++)
        if (b[i])
            return 0;
    return 1;
}

static void t_defaults(void)
{
    gen_t g;
    uint8_t rec[GEN_B];
    int kit;
    for (kit = 0; kit < 2; kit++) {
        gen_defaults(&g, GK_TURING, kit);
        CHECK(g.kind == GK_TURING && g.tu.len == 16 && g.tu.write == 5 && g.tu.pb == 5 && g.tu.vb == 3 && g.tu.gb == 1 && g.tu.thr == 0);
        CHECK(g.tu.range == 24 && g.tu.vmin == 50 && g.tu.vmax == 110 && g.tu.spf == 1 && g.tu.div_idx == 0 && g.tu.nlen == 50);
        CHECK(g.tu.seed == 0 && g.tu.init == 0 && g.tu.pool[0] == 0 && g.tu.pool[1] == 0 && g.tu.pool[2] == 0 && g.tu.pool[3] == 0 &&
              g.tu.kmask == 0);
        gen_pack(&g, rec);
        CHECK((rec[0] & 3) == 3 && ((rec[0] >> 2) & 7) == 0 && !payload_zero(rec));
        gen_defaults(&g, GK_GRIDS, kit);
        CHECK(g.kind == GK_GRIDS && g.gr.x == 128 && g.gr.y == 128 && g.gr.chaos == 0);
        CHECK(g.gr.dens[0] == 128 && g.gr.dens[1] == 128 && g.gr.dens[2] == 128 && g.gr.snd[0] == 0 && g.gr.snd[1] == 0 && g.gr.snd[2] == 0);
        CHECK(g.gr.vel_n == 80 && g.gr.vel_a == 127 && g.gr.gate == 50);
        gen_pack(&g, rec);
        CHECK((rec[0] & 3) == 3 && ((rec[0] >> 2) & 7) == 2 && !payload_zero(rec));
    }
    printf("ok defaults\n");
}

static unsigned spare_from(int kind)
{
#if MOD_FUGUE
    if (kind == GK_FUGUE)
        return 48u;                                      /* (fugue Task 1: bits 5..47) */
#endif
    return kind == GK_TURING ? 148u : kind == GK_NEBULA ? 59u : kind == GK_GROOVE ? 39u : kind == GK_BASS ? 60u
         : kind == GK_CHORDS ? 120u : 86u;
}
static int tail_zero(const uint8_t *b, unsigned from)
{
    unsigned i;
    for (i = from; i < GEN_B * 8u; i++)
        if ((b[i / 8] >> (i % 8)) & 1)
            return 0;
    return 1;
}
static gen_t rnd_of(int kind) { return kind == GK_TURING ? rnd_tu() : rnd_gr(); }

/* every decoded field inside its range, and the rules between fields */
static int ranges_ok(const gen_t *g)
{
    int i;
    if (g->kind == GK_TURING) {
        const gen_tu_t *t = &g->tu;
        if (t->len < 4 || t->len > 32 || t->write > 100 || t->pb < 1 || t->pb > 8 || t->vb < 1 || t->vb > 4 || t->gb < 1 || t->gb > 2)
            return 0;
        if ((unsigned)t->thr > (1u << t->gb) - 1u)
            return 0;
        if (t->range < 1 || t->range > 48 || t->vmin < 1 || t->vmin > 127 || t->vmax < t->vmin || t->vmax > 127)
            return 0;
        if (t->spf < 1 || t->spf > 32 || t->div_idx > 11 || t->nlen < 1 || t->nlen > 100)
            return 0;
        for (i = 0; i < 4; i++)
            if (t->pool[i] > 127)
                return 0;
        return t->kmask <= 0x7FF;
    }
    if (g->kind == GK_NEBULA) {
        const gen_ne_t *e = &g->ne;
        return e->count >= 1 && e->count <= 64 && e->rate <= 127 && e->spread <= 50 && e->dens <= 100 && e->octs >= 1 &&
               e->octs <= 8 && e->oct <= 10 && e->drone <= 100 && e->chord <= 14 && e->degree <= 11 && e->inv <= 3 && e->pulse <= 5 && e->set == 1;
    }
    if (g->kind == GK_GRIDS) {
        const gen_gr_t *r = &g->gr;
        for (i = 0; i < 3; i++)
            if (r->snd[i] > 11)
                return 0;
        return r->vel_n >= 1 && r->vel_n <= 127 && r->vel_a >= 1 && r->vel_a <= 127 && r->gate >= 4 && r->gate <= 99;
    }
    if (g->kind == GK_GROOVE) {
        const gen_gv_t *v = &g->gv;
        return v->fam <= 4 && v->fill <= 2 && v->crash <= 1 && v->style < NSTYLE && v->speed >= 1 && v->speed <= 3 && v->ent <= 100;
    }
    if (g->kind == GK_BASS) {
        const gen_bs_t *v = &g->bs;
        return v->dens <= 100 && v->anch <= 100 && v->intv >= 1 && v->intv <= 7 && v->octs <= 2 && v->len <= 2 && v->oct <= 3 &&
               v->style < NSTYLE && v->fam <= 4 && v->speed >= 1 && v->speed <= 3 && v->ent <= 100;
    }
    if (g->kind == GK_CHORDS) {
        const gen_ch_t *v = &g->ch;
        for (i = 0; i < 4; i++)
            if (v->prob[i] > 100)
                return 0;
        return v->chg <= 100 && v->hold <= 100 && v->cplx <= 100 && v->play <= 100 && v->oct >= 2 && v->oct <= 6 && v->vel >= 1 &&
               v->vel <= 127 && v->vvar <= 100 && v->lvar <= 100 && v->gvar <= 100 && v->style < NSTYLE && v->speed >= 1 &&
               v->speed <= 3 && v->ent <= 100;
    }
#if MOD_FUGUE
    if (g->kind == GK_FUGUE) {                        /* (the fugue's record, sub-kind 7: fugue Task 1 fix 1; kept only live) */
        const gen_fg_t *v = &g->fg;
        return v->theme <= 2 && v->oct <= 2 && v->strict <= 101 && v->vel >= 1 && v->vel <= 127 && v->busy >= 1 &&
               v->busy <= 3 && v->ent <= 100;
    }
#endif
    return 0;
}

static void t_roundtrip(void)
{
    int n;
    gen_t g, h;
    uint8_t rec[GEN_B], rec2[GEN_B];
    for (n = 0; n < 60000; n++) {
        int kind = XK[n % 2];
        g = rnd_of(kind);
        gen_pack(&g, rec);
        CHECK(gen_unpack(rec, kind, rr(0, 1), &h) == 1);
        CHECK(memcmp(&g, &h, sizeof g) == 0);                  /* every in-range struct comes back identical */
        gen_pack(&h, rec2);
        CHECK(memcmp(rec, rec2, GEN_B) == 0);
        CHECK(tail_zero(rec, spare_from(kind)));              /* spare bits are written 0 */
        CHECK(ranges_ok(&h));
    }
    printf("ok roundtrip\n");
}

static void t_kind_and_zero(void)
{
    uint8_t rec[GEN_B];
    gen_t h, d;
    int kind, other, kit;
    for (kind = GK_TURING; kind <= GK_GRIDS; kind++)
        for (kit = 0; kit < 2; kit++) {
            memset(rec, 0, sizeof rec);
            rec[0] = (uint8_t)(GX_TAG | (gen_x_sub(kind) << GX_SUB));
            CHECK(gen_unpack(rec, kind, kit, &h) == 1);          /* the right sub-kind with a zero payload: decoded as the defaults */
            gen_defaults(&d, kind, kit);
            CHECK(memcmp(&h, &d, sizeof h) == 0);
            for (other = GK_EUCLID; other <= GK_GRIDS; other++) {   /* any other wanted kind: defaults, return 0 */
                if (other == kind)
                    continue;
                CHECK(gen_unpack(rec, other, kit, &h) == 0);
                gen_defaults(&d, other, kit);
                CHECK(memcmp(&h, &d, sizeof h) == 0);
            }
            memset(rec, 0, sizeof rec);                         /* an all-zero record (kind none): defaults, return 0 */
            CHECK(gen_unpack(rec, kind, kit, &h) == 0);
            gen_defaults(&d, kind, kit);
            CHECK(memcmp(&h, &d, sizeof h) == 0);
        }
    memset(rec, 0, sizeof rec);                                 /* a sub-kind 4..7 reads as none for every wanted kind */
    for (kind = 4; kind <= 7; kind++) {
        rec[0] = (uint8_t)(GX_TAG | ((unsigned)kind << GX_SUB));
        rec[5] = 0x55;
        for (other = GK_EUCLID; other <= GK_GRIDS; other++)
            CHECK(gen_unpack(rec, other, 0, &h) == 0);
    }
    rec[0] = (uint8_t)GX_TAG;
    CHECK(gen_unpack(rec, GK_N, 0, &h) == 0 && h.kind == GK_NONE);   /* a wanted kind out of range is none */
    CHECK(gen_unpack(rec, GK_NONE, 0, &h) == 0 && h.kind == GK_NONE);
    printf("ok kind_and_zero\n");
}

static uint32_t field_of(const gen_t *g, const gen_fd_t *d)
{
    const uint8_t *p = (const uint8_t *)&g->tu + d->ofs;
    return d->sz == 1 ? *p : d->sz == 2 ? (uint32_t)(p[0] | p[1] << 8) : (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* a payload of one set bit, for every bit of every payload (spare ones too): in range, stable, and each field decodes to the
 * value its table row says (the rules between fields excepted) */
static void t_one_bit(void)
{
    int kind;
    unsigned bitn, i;
    for (kind = GK_TURING; kind <= GK_GRIDS; kind++)
        for (bitn = GX_PAY; bitn < GEN_B * 8u; bitn++) {
            uint8_t rec[GEN_B], r2[GEN_B];
            gen_t h, h2;
            memset(rec, 0, sizeof rec);
            rec[0] = (uint8_t)(GX_TAG | (gen_x_sub(kind) << GX_SUB));
            rec[bitn / 8] = (uint8_t)(rec[bitn / 8] | (1u << (bitn % 8)));
            CHECK(gen_unpack(rec, kind, 0, &h) == 1);
            CHECK(ranges_ok(&h));
            gen_pack(&h, r2);
            CHECK(gen_unpack(r2, kind, 0, &h2) == 1 && memcmp(&h, &h2, sizeof h) == 0);
            CHECK(tail_zero(r2, spare_from(kind)));
            for (i = 0; i < gen_fd_count(kind); i++) {
                const gen_fd_t *d = gen_fd(kind, (int)i);
                uint32_t stored, want;
                int relational = (kind == GK_TURING && (i == GFT_THR || i == GFT_VMAX));
                if (relational || bitn < d->pos || bitn >= (unsigned)d->pos + d->width)
                    continue;
                stored = 1u << (bitn - d->pos);
                want = stored + d->bias;
                if (d->policy != GFD_RAW && (want < d->lo || want > d->hi))
                    want = d->policy == GFD_RESET ? d->def : (want < d->lo ? d->lo : d->hi);
                CHECK(field_of(&h, d) == want);
            }
        }
    printf("ok one_bit\n");
}

/* the three range policies on stored values that only a hand-made record can hold */
static void t_policies(void)
{
    uint8_t rec[GEN_B];
    gen_t g, h;
    g = rnd_tu();
    spec_tu(&g, rec);
    rec[0] = (uint8_t)(rec[0] | 0xE0u);                       /* register length stored 31: reads 32 (CLAMP) */
    rec[1] = (uint8_t)(rec[1] | 0x03u);
    rec[6] = (uint8_t)(rec[6] | 0x3Cu);                       /* division stored 15: reads 0 (RESET) */
    CHECK(gen_unpack(rec, GK_TURING, 0, &h) == 1 && h.tu.len == 32 && h.tu.div_idx == 0);
    g = rnd_gr();
    spec_gr(&g, rec);
    rec[6] = (uint8_t)(rec[6] | 0xE0u);                       /* sound 1 stored 15: reads 11 (CLAMP) */
    rec[7] = (uint8_t)(rec[7] | 0x01u);
    CHECK(gen_unpack(rec, GK_GRIDS, 0, &h) == 1 && h.gr.snd[0] == 11);
    printf("ok policies\n");
}

static void t_ranges_and_kit(void)
{
    int n, i, kind;
    uint8_t rec[GEN_B], r2[GEN_B];
    gen_t g, h, k1;
    for (n = 0; n < 100000; n++) {
        kind = XK[n % 2];
        for (i = 0; i < GEN_B; i++)
            rec[i] = (uint8_t)rnd();
        rec[0] = (uint8_t)((rec[0] & ~0x1Fu) | GX_TAG | (gen_x_sub(kind) << GX_SUB));
        CHECK(gen_unpack(rec, kind, 0, &g) == 1);
        CHECK(ranges_ok(&g));
        CHECK(gen_unpack(rec, kind, 1, &k1) == 1 && memcmp(&g, &k1, sizeof g) == 0);   /* the kit flag changes nothing: raw fields stay raw */
        gen_pack(&g, r2);
        CHECK(gen_unpack(r2, kind, 0, &h) == 1 && memcmp(&g, &h, sizeof g) == 0);       /* normalising again changes nothing */
        CHECK(tail_zero(r2, spare_from(kind)));
        CHECK(((r2[0] >> 2) & 7) == gen_x_sub(kind) && (r2[0] & 3) == 3);
    }
    printf("ok ranges_and_kit\n");
}

static int block_zero(const patterns_t *P)
{
    unsigned i;
    const uint8_t *b = (const uint8_t *)&P->gen;
    for (i = 0; i < sizeof P->gen; i++)
        if (b[i])
            return 0;
    return 1;
}

/* the load normalisation: valid EXTENDED records pass, spare sub-kinds and tag 0 are zeroed, a zero payload becomes the defaults */
/* t_sub1_reads_none (Task 1C): Life is cut; its stored sub-kind 1 is reserved: a tag-3 record with sub-kind 1 reads as none
 * for every kind and gen_clamp zeroes it. The stored numbers of the others keep their meaning: records written by the build
 * before the cut (the bytes below: Turing on a synth, Grids on a kit, Nebula on a synth, each off its defaults) decode to
 * the same values, pack back to the same bytes and pass gen_clamp unchanged */
static void t_sub1_reads_none(void)
{
    static const uint8_t TU[GEN_B] = {0x03, 0x86, 0x26, 0x2e, 0x99, 0x1b, 0x80, 0x4c, 0x9a, 0x00, 0x00, 0x00, 0x00, 0x00,
                                      0x00, 0x00, 0x00, 0xaa, 0x02};
    static const uint8_t GR[GEN_B] = {0x4b, 0x01, 0xf9, 0x40, 0x86, 0xc7, 0x08, 0x00, 0xb4, 0x7f, 0x0f, 0x00, 0x00, 0x00,
                                      0x00, 0x00, 0x00, 0x00, 0x00};
    static const uint8_t NE[GEN_B] = {0xef, 0x42, 0xc9, 0x4b, 0x94, 0xb1, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                      0x00, 0x00, 0x00, 0x00, 0x00};
    static patterns_t P;
    uint8_t rec[GEN_B];
    gen_t g;
    int kind, n, i, none = 1;
    CHECK(gen_x_kind(1) == GK_NONE);
    CHECK(gen_x_kind(0) == GK_TURING && gen_x_kind(2) == GK_GRIDS && gen_x_kind(3) == GK_NEBULA);
    CHECK(gen_x_sub(GK_TURING) == 0 && gen_x_sub(GK_GRIDS) == 2 && gen_x_sub(GK_NEBULA) == 3);
    patterns_init(&P);
    P.gen.ver = GEN_VER;
    for (n = 0; n < 500; n++) {
        for (i = 0; i < GEN_B; i++)
            rec[i] = (uint8_t)rnd();
        rec[0] = (uint8_t)((rec[0] & ~0x1Fu) | GX_TAG | (1u << GX_SUB));
        for (kind = GK_EUCLID; kind < GK_N; kind++)
            none &= gen_unpack(rec, kind, n & 1, &g) == 0;
        memcpy(P.gen.rec[n & 7], rec, GEN_B);
        gen_clamp(&P);
        for (i = 0; i < GEN_B; i++)
            CHECK(P.gen.rec[n & 7][i] == 0);
    }
    CHECK(none);
    CHECK(gen_unpack(TU, GK_TURING, 0, &g) == 1 && g.tu.len == 20 && g.tu.write == 33 && g.tu.pb == 4 && g.tu.seed == 1234 &&
          g.tu.kmask == 0x155);
    gen_pack(&g, rec);
    CHECK(memcmp(rec, TU, GEN_B) == 0);
    CHECK(gen_unpack(GR, GK_GRIDS, 1, &g) == 1 && g.gr.x == 10 && g.gr.y == 200 && g.gr.chaos == 7 && g.gr.dens[2] == 70 &&
          g.gr.vel_n == 90 && g.gr.gate == 30);
    gen_pack(&g, rec);
    CHECK(memcmp(rec, GR, GEN_B) == 0);
    CHECK(gen_unpack(NE, GK_NEBULA, 0, &g) == 1 && g.ne.count == 24 && g.ne.rate == 40 && g.ne.chord == 5);
    gen_pack(&g, rec);
    CHECK(memcmp(rec, NE, GEN_B) == 0);
    memset(P.gen.rec, 0, sizeof P.gen.rec);
    memcpy(P.gen.rec[1], TU, GEN_B);
    memcpy(P.gen.rec[2], GR, GEN_B);
    memcpy(P.gen.rec[3], NE, GEN_B);
    gen_clamp(&P);
    CHECK(memcmp(P.gen.rec[1], TU, GEN_B) == 0 && memcmp(P.gen.rec[2], GR, GEN_B) == 0 && memcmp(P.gen.rec[3], NE, GEN_B) == 0);
    printf("ok sub1_reads_none\n");
}

static void t_clamp(void)
{
    static patterns_t P;
    uint8_t rec[GEN_B], want[GEN_B];
    gen_t g, d;
    int kind, sub, i, n;
    patterns_init(&P);
    P.gen.ver = GEN_VER;
    for (n = 0; n < 3000; n++) {                                   /* a valid record is not changed */
        kind = XK[n % 2];
        g = rnd_of(kind);
        gen_pack(&g, rec);
        memcpy(P.gen.rec[n & 7], rec, GEN_B);
        gen_clamp(&P);
        CHECK(memcmp(P.gen.rec[n & 7], rec, GEN_B) == 0);
    }
    for (sub = 4; sub <= 7; sub++) {                               /* sub-kinds 4..7: zeroed, whatever the payload */
        for (i = 0; i < GEN_B; i++)
            P.gen.rec[sub][i] = (uint8_t)rnd();
        P.gen.rec[sub][0] = (uint8_t)((P.gen.rec[sub][0] & ~0x1Fu) | GX_TAG | ((unsigned)sub << GX_SUB));
    }
    gen_clamp(&P);
    for (sub = 4; sub <= 7; sub++) {                               /* (6 is Groove's since Task 10, 4 Bass's since Task 11, 5
                                                                    * Chords' since Task 12: clamped, kept, their spare bits
                                                                    * zero) */
        if ((sub >= 4 && sub <= 6) || (sub == 7 && MOD_FUGUE && FUGUE_LIVE)) {   /* (7: the fugue's, live: fugue Task 1) */
            CHECK((P.gen.rec[sub][0] & 0x1Fu) == (GX_TAG | (unsigned)sub << GX_SUB) &&
                  tail_zero(P.gen.rec[sub], spare_from(gen_x_kind((unsigned)sub))));
            continue;
        }
        for (i = 0; i < GEN_B; i++)
            CHECK(P.gen.rec[sub][i] == 0);
    }
    for (kind = GK_TURING; kind <= GK_GRIDS; kind++) {             /* a valid sub-kind with a zero payload: the defaults, repacked */
        memset(P.gen.rec[0], 0, GEN_B);
        P.gen.rec[0][0] = (uint8_t)(GX_TAG | (gen_x_sub(kind) << GX_SUB));
        gen_clamp(&P);
        gen_defaults(&d, kind, 0);
        gen_pack(&d, want);
        CHECK(memcmp(P.gen.rec[0], want, GEN_B) == 0);
    }
    for (i = 0; i < GEN_B; i++)                                    /* tag 0 with bytes: zeroed (the unchanged rule) */
        P.gen.rec[1][i] = (uint8_t)(i ? rnd() : rnd() & ~3u);
    gen_clamp(&P);
    for (i = 0; i < GEN_B; i++)
        CHECK(P.gen.rec[1][i] == 0);
    P.gen.ver = 7;                                                 /* a version that is not ours: the whole block is zeroed */
    for (i = 0; i < GEN_B; i++)
        P.gen.rec[2][i] = 0x55;
    gen_clamp(&P);
    CHECK(block_zero(&P));
    printf("ok clamp\n");
}

static void t_fuzz_clamp(void)
{
    static patterns_t P;
    gen_block_t copy;
    int n, t, i, tag, kind;
    gen_t g;
    patterns_init(&P);
    for (n = 0; n < 20000; n++) {
        P.gen.ver = GEN_VER;
        P.gen.rsv = (uint8_t)rnd();
        for (t = 0; t < NTRK; t++)
            for (i = 0; i < GEN_B; i++)
                P.gen.rec[t][i] = (uint8_t)rnd();
        for (t = 0; t < NTRK; t += 2)                              /* half of them EXTENDED, so the interesting tag is common */
            P.gen.rec[t][0] = (uint8_t)((P.gen.rec[t][0] & ~3u) | GX_TAG);
        gen_clamp(&P);
        copy = P.gen;
        gen_clamp(&P);
        CHECK(memcmp(&copy, &P.gen, sizeof copy) == 0);            /* idempotent */
        CHECK(P.gen.rsv == 0);
        for (t = 0; t < NTRK; t++) {
            tag = P.gen.rec[t][0] & 3;
            if (tag == (int)GX_TAG) {
                kind = gen_x_kind((P.gen.rec[t][0] >> 2) & 7u);
                CHECK(kind != GK_NONE);                            /* a spare sub-kind never survives */
                CHECK(gen_unpack(P.gen.rec[t], kind, 0, &g) == 1 && ranges_ok(&g));
                CHECK(tail_zero(P.gen.rec[t], spare_from(kind)));
            }
        }
    }
    printf("ok fuzz_clamp\n");
}

/* The build before the EXTENDED kinds (pattern.c's gen_clamp): any tag but 1 and 2 zeroed the record. A record written by
 * this build, read by that one, loses its EXTENDED generators and keeps Euclid and Stars (addendum 9.5: no PROJ_FORMAT bump). */
static void old_clamp_rec(uint8_t *rec)
{
    unsigned tag = rec[0] & 3u;
    if (tag != 1u && tag != 2u)
        memset(rec, 0, GEN_B);
}
static void t_old_build(void)
{
    uint8_t rec[GEN_B], was[GEN_B];
    gen_t g;
    int kind, n;
    for (n = 0; n < 3000; n++) {
        kind = XK[n % 2];
        g = rnd_of(kind);
        gen_pack(&g, rec);
        old_clamp_rec(rec);
        CHECK(payload_zero(rec) && rec[0] == 0);                   /* gone, as an unknown tag */
    }
    for (n = 0; n < 3000; n++) {                                   /* Euclid and Stars records: the same bytes through either build */
        memset(&g, 0, sizeof g);
        g.kind = (uint8_t)(1 + n % 2);
        gen_defaults(&g, g.kind, n & 1);
        gen_pack(&g, rec);
        memcpy(was, rec, GEN_B);
        old_clamp_rec(rec);
        CHECK(memcmp(rec, was, GEN_B) == 0);
    }
    printf("ok old_build\n");
}

/* the kit mask of TURING (bits 137-147) is a raw contiguous field: every value survives pack, unpack with
 * either kit flag, and the load normalisation; 0 is stored as 0 and read as DRUMS8 */
static void t_kit_mask(void)
{
    static patterns_t P;
    uint32_t m;
    int kind;
    gen_t g, h;
    uint8_t rec[GEN_B];
    patterns_init(&P);
    P.gen.ver = GEN_VER;
    CHECK(gen_mask_use(0) == GEN_DRUMS8 && gen_mask_use(0x800u) == GEN_DRUMS8 && gen_mask_use(0x7FFu) == 0x7FFu && gen_mask_use(5) == 5);
    for (kind = GK_TURING; kind <= GK_TURING; kind++)
        for (m = 0; m <= 0x7FFu; m++) {
            gen_defaults(&g, kind, 1);
            g.tu.kmask = (uint16_t)m;
            gen_pack(&g, rec);
            CHECK(gen_unpack(rec, kind, 1, &h) == 1);
            CHECK(memcmp(&g, &h, sizeof g) == 0);
            memcpy(P.gen.rec[3], rec, GEN_B);
            gen_clamp(&P);
            CHECK(memcmp(P.gen.rec[3], rec, GEN_B) == 0);
        }
    printf("ok kit_mask\n");
}

/* independent expectation of what put then get returns for a field */
static uint32_t expect_put(const gen_fd_t *d, uint32_t v)
{
    uint32_t mask = d->width >= 32 ? 0xFFFFFFFFu : (1u << d->width) - 1u;
    if (d->policy == GFD_RAW)
        return v & mask;                                           /* the stored bits are the value */
    if (v < d->lo || v > d->hi)
        v = d->policy == GFD_RESET ? d->def : (v < d->lo ? d->lo : d->hi);
    return v;
}

static void t_fd_access(void)
{
    uint8_t rec[GEN_B], r2[GEN_B], other[GEN_B];
    gen_t g, h;
    int kind, n;
    unsigned i, b;
    for (n = 0; n < 30000; n++) {
        kind = XK[n % 2];
        g = rnd_of(kind);
        gen_pack(&g, rec);
        CHECK(gen_unpack(rec, kind, 0, &h) == 1);
        for (i = 0; i < gen_fd_count(kind); i++) {                  /* get = the decoded struct's field (fields without rules between them) */
            const gen_fd_t *d = gen_fd(kind, (int)i);
            int relational = (kind == GK_TURING && (i == GFT_THR || i == GFT_VMAX));
            if (!relational)
                CHECK(gen_fd_get(rec, kind, (int)i) == field_of(&h, d));
        }
        i = (unsigned)rr(0, (int)gen_fd_count(kind) - 1);           /* put a random value into a random field */
        {
            const gen_fd_t *d = gen_fd(kind, (int)i);
            uint32_t v = rnd() >> rr(0, 31);
            memcpy(r2, rec, GEN_B);
            gen_fd_put(r2, kind, (int)i, v);
            CHECK(gen_fd_get(r2, kind, (int)i) == expect_put(d, v));
            for (b = 0; b < GEN_B * 8u; b++)                        /* nothing but that field's bits moved */
                if (b < d->pos || b >= (unsigned)d->pos + d->width)
                    CHECK(((rec[b / 8] >> (b % 8)) & 1) == ((r2[b / 8] >> (b % 8)) & 1));
        }
    }
    gen_defaults(&g, GK_TURING, 0);                                 /* anchors */
    gen_pack(&g, rec);
    gen_fd_put(rec, GK_TURING, GFT_LEN, 100);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_LEN) == 32);
    gen_fd_put(rec, GK_TURING, GFT_LEN, 2);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_LEN) == 4);
    gen_fd_put(rec, GK_TURING, GFT_WRITE, 200);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_WRITE) == 100);
    gen_fd_put(rec, GK_TURING, GFT_DIV, 12);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_DIV) == 0);
    gen_fd_put(rec, GK_TURING, GFT_DIV, 11);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_DIV) == 11);
    gen_fd_put(rec, GK_TURING, GFT_SEED, 70000);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_SEED) == (70000u & 0xFFFFu));
    gen_fd_put(rec, GK_TURING, GFT_INIT, 0xDEADBEEFu);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_INIT) == 0xDEADBEEFu);
    gen_fd_put(rec, GK_TURING, GFT_NLEN, 0);
    CHECK(gen_fd_get(rec, GK_TURING, GFT_NLEN) == 1);                /* 1..100: a zero cannot be written */
    gen_defaults(&g, GK_GRIDS, 0);
    gen_pack(&g, rec);
    gen_fd_put(rec, GK_GRIDS, GFG_GATE, 200);
    CHECK(gen_fd_get(rec, GK_GRIDS, GFG_GATE) == 99);
    gen_fd_put(rec, GK_GRIDS, GFG_GATE, 0);
    CHECK(gen_fd_get(rec, GK_GRIDS, GFG_GATE) == 4);
    gen_fd_put(rec, GK_GRIDS, GFG_S2, 15);
    CHECK(gen_fd_get(rec, GK_GRIDS, GFG_S2) == 11);
    /* a record that is not of the sub-kind, or whose payload is zero, gives the defaults; a bad field gives 0 */
    memset(other, 0, sizeof other);
    CHECK(gen_fd_get(other, GK_TURING, GFT_LEN) == 16 && gen_fd_get(other, GK_GRIDS, GFG_X) == 128);
    other[0] = (uint8_t)GX_TAG;
    CHECK(gen_fd_get(other, GK_TURING, GFT_NLEN) == 50 && gen_fd_get(other, GK_GRIDS, GFG_GATE) == 50);   /* sub-kind 0 is Turing */
    CHECK(gen_fd_get(rec, GK_TURING, GFT_LEN) == 16);                /* rec is a GRIDS record: Turing's default */
    CHECK(gen_fd_get(rec, GK_TURING, 99) == 0 && gen_fd_get(rec, GK_STARS, 0) == 0);
    gen_fd_put(rec, GK_STARS, 0, 5);                                  /* no table: nothing happens (no crash, no change) */
    printf("ok fd_access\n");
}

static void t_division(void)
{
    static const unsigned T[12] = {24, 48, 96, 192, 384, 12, 16, 32, 64, 36, 72, 144};
    uint8_t rec[GEN_B];
    gen_t g;
    unsigned i;
    for (i = 0; i < 12; i++) {
        CHECK(GEN_DIV_TICKS[i] == T[i] && gen_div_ticks(i) == T[i]);
        gen_defaults(&g, GK_TURING, 0);
        g.tu.div_idx = (uint8_t)i;
        gen_pack(&g, rec);
        CHECK(gen_rec_div(rec, GK_TURING) == i);
        CHECK(gen_rec_div(rec, GK_GRIDS) == 0);                      /* another kind (Grids has no division): 0 */
    }
    for (i = 12; i < 16; i++)
        CHECK(gen_div_ticks(i) == 24);                               /* stored 12..15 reads as the sixteenth */
    CHECK(gen_div_ticks(1000) == 24);
    gen_defaults(&g, GK_TURING, 0);
    gen_pack(&g, rec);
    rec[6] = (uint8_t)(rec[6] | 0x3Cu);                                /* stored 15 */
    CHECK(gen_rec_div(rec, GK_TURING) == 0);
    memset(rec, 0, sizeof rec);
    CHECK(gen_rec_div(rec, GK_TURING) == 0 && gen_rec_div(rec, GK_STARS) == 0 && gen_rec_div(rec, GK_GRIDS) == 0);
    printf("ok division\n");
}

/* ---- NEBULA (Nebula round Task 6): EXTENDED sub-kind 3, the payload of the plan's table ---- */
static gen_t rnd_ne(void)
{
    gen_t g;
    memset(&g, 0, sizeof g);
    g.kind = GK_NEBULA;
    g.ne.count = (uint8_t)rr(1, 64);
    g.ne.rate = (uint8_t)rr(0, 127);
    g.ne.spread = (uint8_t)rr(0, 50);
    g.ne.dens = (uint8_t)rr(0, 100);
    g.ne.octs = (uint8_t)rr(1, 8);
    g.ne.oct = (uint8_t)rr(0, 10);
    g.ne.drone = (uint8_t)rr(0, 100);
    g.ne.chord = (uint8_t)rr(0, 14);
    g.ne.degree = (uint8_t)rr(0, 11);
    g.ne.inv = (uint8_t)rr(0, 3);
    g.ne.pulse = (uint8_t)rr(0, 5);
    g.ne.set = 1;
    return g;
}
static void spec_ne(const gen_t *g, uint8_t b[GEN_B])   /* the plan's table, written apart from pattern.c */
{
    const gen_ne_t *e = &g->ne;
    memset(b, 0, GEN_B);
    tput(b, 0, 2, 3);                                 /* tag: EXTENDED */
    tput(b, 2, 3, 3);                                 /* sub-kind 3: NEBULA (the m12 build reads it as none) */
    tput(b, 5, 6, e->count - 1u);
    tput(b, 11, 7, e->rate);
    tput(b, 18, 6, e->spread);
    tput(b, 24, 7, e->dens);
    tput(b, 31, 3, e->octs - 1u);
    tput(b, 34, 4, e->oct);
    tput(b, 38, 7, e->drone);
    tput(b, 45, 4, e->chord);
    tput(b, 49, 4, e->degree);
    tput(b, 53, 2, e->inv);
    tput(b, 55, 3, e->pulse);
    tput(b, 58, 1, 1);                                /* the marker (fix round 1); 59-151 spare */
}
static int rec_zero(const uint8_t *b)
{
    for (unsigned i = 0; i < GEN_B; i++)
        if (b[i])
            return 0;
    return 1;
}
static void t_neb_record_roundtrip(void)
{
    static const struct { uint8_t pos, w, bias, pol; uint16_t lo, hi, def; } T[GFNB_N] = {
        {5, 6, 1, GFD_CLAMP, 1, 64, 16},   {11, 7, 0, GFD_CLAMP, 0, 127, 35}, {18, 6, 0, GFD_CLAMP, 0, 50, 50},
        {24, 7, 0, GFD_CLAMP, 0, 100, 75}, {31, 3, 1, GFD_CLAMP, 1, 8, 1},    {34, 4, 0, GFD_CLAMP, 0, 10, 5},
        {38, 7, 0, GFD_CLAMP, 0, 100, 70}, {45, 4, 0, GFD_CLAMP, 0, 14, 0},   {49, 4, 0, GFD_CLAMP, 0, 11, 0},
        {53, 2, 0, GFD_CLAMP, 0, 3, 0},    {55, 3, 0, GFD_RESET, 0, 5, 0},    {58, 1, 0, GFD_CLAMP, 1, 1, 1}};
    static patterns_t P;
    uint8_t rec[GEN_B], r2[GEN_B], want[GEN_B];
    gen_t g, h, d;
    unsigned i, bits = GX_PAY, k;
    int n, kind;
    CHECK(GFNB_N == 12 && GFNB_SET == 11 && gen_fd_count(GK_NEBULA) == GFNB_N && sizeof(gen_ne_t) == 12);
    for (i = 0; i < GFNB_N; i++) {                    /* the table is the plan's */
        const gen_fd_t *f = gen_fd(GK_NEBULA, (int)i);
        CHECK(f && f->pos == T[i].pos && f->width == T[i].w && f->bias == T[i].bias && f->policy == T[i].pol &&
              f->lo == T[i].lo && f->hi == T[i].hi && f->def == T[i].def && f->sz == 1);
        bits += T[i].w;
    }
    CHECK(bits == 59);
    gen_defaults(&d, GK_NEBULA, 0);
    CHECK(d.kind == GK_NEBULA && d.ne.count == 16 && d.ne.rate == 35 && d.ne.spread == 50 && d.ne.dens == 75 && d.ne.octs == 1 &&
          d.ne.oct == 5 && d.ne.drone == 70 && d.ne.chord == 0 && d.ne.degree == 0 && d.ne.inv == 0 && d.ne.pulse == 0 &&
          d.ne.set == 1);
    for (i = 0; i < GFNB_N; i++) {                    /* every field at lo, hi and def packs and unpacks */
        const gen_fd_t *f = gen_fd(GK_NEBULA, (int)i);
        uint16_t vs[3];
        if (!f)
            continue;
        vs[0] = f->lo, vs[1] = f->hi, vs[2] = f->def;
        for (k = 0; k < 3; k++) {
            g = d;
            ((uint8_t *)&g.ne)[f->ofs] = (uint8_t)vs[k];
            gen_pack(&g, rec);
            spec_ne(&g, want);
            CHECK(memcmp(rec, want, GEN_B) == 0);
            CHECK(gen_unpack(rec, GK_NEBULA, 0, &h) == 1 && memcmp(&g, &h, sizeof g) == 0);
            CHECK(gen_fd_get(rec, GK_NEBULA, (int)i) == vs[k]);
            memcpy(r2, rec, GEN_B);
            gen_fd_put(r2, GK_NEBULA, (int)i, f->def);  /* one field written: only its bits move */
            gen_fd_put(r2, GK_NEBULA, (int)i, vs[k]);
            CHECK(memcmp(r2, rec, GEN_B) == 0);
        }
    }
    for (n = 0; n < 20000; n++) {                     /* random in-range records: the layout, the round trip */
        g = rnd_ne();
        gen_pack(&g, rec);
        spec_ne(&g, want);
        CHECK(memcmp(rec, want, GEN_B) == 0);
        CHECK(gen_unpack(rec, GK_NEBULA, n & 1, &h) == 1 && memcmp(&g, &h, sizeof g) == 0 && ranges_ok(&h));
        CHECK(tail_zero(rec, 59u));
    }
    memset(rec, 0, sizeof rec);                       /* a zero payload decodes to the defaults */
    rec[0] = (uint8_t)(GX_TAG | 3u << GX_SUB);
    CHECK(gen_unpack(rec, GK_NEBULA, 0, &h) == 1 && memcmp(&h, &d, sizeof h) == 0);
    for (i = 0; i < GFNB_N; i++)
        CHECK(gen_fd_get(rec, GK_NEBULA, (int)i) == T[i].def);
    for (kind = GK_EUCLID; kind <= GK_GRIDS; kind++)  /* a Nebula record is no other kind's; theirs are not Nebula's */
        if (kind != GK_NEBULA) {
            gen_defaults(&g, kind, 0);
            gen_pack(&g, r2);
            CHECK(gen_unpack(rec, kind, 0, &h) == 0);
            CHECK(gen_unpack(r2, GK_NEBULA, 0, &h) == 0 && memcmp(&h, &d, sizeof h) == 0);
        }
    for (k = 4; k <= 7; k++) {                        /* sub-kinds 4..7 read none */
        rec[0] = (uint8_t)(GX_TAG | k << GX_SUB);
        rec[3] = 0x5A;
        for (kind = GK_EUCLID; kind <= GK_GRIDS; kind++)
            CHECK(gen_unpack(rec, kind, 0, &h) == 0);
    }
    patterns_init(&P);                                /* the load normalisation: Nebula, Turing, Grids, Stars and Euclid
                                                       * records come out byte-identical; a spare sub-kind is zeroed */
    P.gen.ver = GEN_VER;
    for (n = 0; n < 2000; n++) {
        uint8_t was[NTRK][GEN_B];
        g = rnd_ne();
        gen_pack(&g, P.gen.rec[0]);
        g = rnd_tu();
        gen_pack(&g, P.gen.rec[1]);
        memset(P.gen.rec[2], 0, GEN_B);                              /* (Life's T3: cut) */
        g = rnd_gr();
        gen_pack(&g, P.gen.rec[3]);
        gen_defaults(&g, GK_STARS, n & 1);
        g.st.catalog = (uint8_t)rr(0, 3), g.st.spin = (uint8_t)rnd(), g.st.tilt = (uint8_t)rr(0, 127);
        g.st.density = (uint8_t)rr(0, 100), g.st.poly = (uint8_t)rr(1, 16), g.st.oct_raw = (uint8_t)rr(0, 15);
        gen_pack(&g, P.gen.rec[4]);
        gen_defaults(&g, GK_EUCLID, n & 1);
        g.eu.g[n & 3].en = 1, g.eu.g[n & 3].pulses = (uint8_t)rr(0, 16), g.eu.logic = (uint8_t)rr(0, EL_N - 1);
        gen_pack(&g, P.gen.rec[5]);
        for (i = 0; i < GEN_B; i++)
            P.gen.rec[6][i] = (uint8_t)rnd();
        {
#if MOD_FUGUE && FUGUE_LIVE
            static const unsigned SPARE[2] = {1, 1};      /* (7 is the fugue's while it is live: fugue Task 1 fix 1) */
#else
            static const unsigned SPARE[2] = {1, 7};      /* (6 is Groove's since Task 10, 4 Bass's since Task 11, 5 Chords'
                                                           * since Task 12; 1 Life's, cut; 7 the fugue's, read only live) */
#endif
            P.gen.rec[6][0] = (uint8_t)((P.gen.rec[6][0] & ~0x1Fu) | GX_TAG | SPARE[rr(0, 1)] << GX_SUB);
        }
        memset(P.gen.rec[7], 0, GEN_B);
        memcpy(was, P.gen.rec, sizeof was);
        gen_clamp(&P);
        CHECK(memcmp(P.gen.rec, was, 6 * GEN_B) == 0);
        CHECK(rec_zero(P.gen.rec[6]) && rec_zero(P.gen.rec[7]));
    }
    {                                                 /* fix 1 (I1): every knob at its lowest is a setting, not the defaults */
        gen_t m;
        gen_defaults(&m, GK_NEBULA, 0);
        m.ne.count = 1, m.ne.rate = 0, m.ne.spread = 0, m.ne.dens = 0, m.ne.octs = 1, m.ne.oct = 0, m.ne.drone = 0;
        m.ne.chord = 0, m.ne.degree = 0, m.ne.inv = 0, m.ne.pulse = 0;
        patterns_init(&P);
        P.gen.ver = GEN_VER;
        gen_pack(&m, P.gen.rec[2]);
        memcpy(rec, P.gen.rec[2], GEN_B);
        CHECK(!payload_zero(rec));                    /* the marker bit: a write never leaves a zero payload */
        gen_clamp(&P);
        CHECK(memcmp(P.gen.rec[2], rec, GEN_B) == 0);
        CHECK(gen_unpack(P.gen.rec[2], GK_NEBULA, 0, &h) == 1 && memcmp(&h, &m, sizeof h) == 0);
        CHECK(gen_fd_get(P.gen.rec[2], GK_NEBULA, GFNB_COUNT) == 1 && gen_fd_get(P.gen.rec[2], GK_NEBULA, GFNB_DRONE) == 0);
    }
    printf("ok neb_record_roundtrip\n");
}

int main(void)
{
    t_sub1_reads_none();
    t_neb_record_roundtrip();
    t_consts();
    t_groove_rec();
    t_bass_rec();
    t_chords_rec();
    t_tables();
    t_layout();
    t_defaults();
    t_roundtrip();
    t_kind_and_zero();
    t_one_bit();
    t_policies();
    t_ranges_and_kit();
    t_clamp();
    t_fuzz_clamp();
    t_old_build();
    t_kit_mask();
    t_fd_access();
    t_division();
    if (bad)
        printf("gen_ext: %d failures\n", bad);
    else
        printf("gen_ext: all ok\n");
    return bad != 0;
}
