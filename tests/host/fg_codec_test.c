/* SPDX-License-Identifier: GPL-3.0-only */
/* Fugue Task 1 (the design's risk 6): the generator record's sub-kind 7 (the fugue's), the "not EXTENDED" sentinel moved
 * from 7 to 0xFF (GX_NONE), and the machine scene's rsv byte (Strictness + ENTRY). Built three times by
 * tests/host/fg_codec_test.sh, with mods.h from tools/gen_mods.py: no fugue module (MOD_FUGUE 0: Deep Hauser, BeatNick,
 * Algol), the module held back (MOD_FUGUE 1, FUGUE_LIVE 0: the Loom-Roman Edition, the default simulator), and live.
 *   t_subkind_roundtrip_all  every kind's defaults and random records encode and decode as before: the old kinds' bits
 *                            byte-identical to d73a81b's encoder (tests/host/fg_codec_golden.h); the fugue's record (with
 *                            the module) round-trips, STRICT raw 0 reads 80, BUSY raw 0 reads mid
 *   t_sentinel               gen_x_sub of a kind with no sub-kind (none, Euclid, Stars, out of range) is GX_NONE; gen_is_x 0
 *   t_stored7_heldback       a stored sub-kind 7 reads as none and gen_clamp zeroes it, unless the fugue is live
 *   t_stored7_live           live: the same record survives gen_clamp
 *   t_clamp_golden           random generator blocks through gen_clamp: d73a81b's bytes (live: but the sub-kind 7 records)
 *   t_rsv_default            mach_strict / mach_entry_dev / mach_rsv_put; mach_clamp's range clamp (no module: zeroed)
 *   t_clamp_mode             mach_clamp: the fugue mode reads compose unless live; kept when live
 *   sh tests/host/fg_codec_test.sh */
#include <stdio.h>
#include <string.h>
#include "mods.h"
#include "pattern.h"
#include "mach.h"
#include "fg_codec_cases.h"
#include "fg_codec_golden.h"

#define FG_LIVE (MOD_FUGUE && FUGUE_LIVE)
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static patterns_t P;

static void unhex(const char *s, uint8_t *b)
{
    for (int i = 0; i < GEN_B; i++) {
        unsigned v = 0;
        sscanf(s + 2 * i, "%2x", &v);
        b[i] = (uint8_t)v;
    }
}
static int eq_hex(const uint8_t *b, const char *s)
{
    uint8_t g[GEN_B];
    unhex(s, g);
    return !memcmp(b, g, GEN_B);
}
static void rec_fg(uint8_t r[GEN_B], unsigned sub, unsigned payload_bit)   /* tag 3, sub-kind sub, one payload bit set */
{
    memset(r, 0, GEN_B);
    r[0] = (uint8_t)(GX_TAG | sub << GX_SUB);
    r[payload_bit >> 3] |= (uint8_t)(1u << (payload_bit & 7u));
}

static void t_subkind_roundtrip_all(void)
{
    gen_t g, h;
    uint8_t r[GEN_B], o[GEN_B], o2[GEN_B];
    for (int k = FGC_OLD_LO; k <= FGC_OLD_HI; k++) {
        for (int kit = 0; kit < 2; kit++) {                     /* the defaults: d73a81b's bits, and back */
            gen_defaults(&g, k, kit);
            gen_pack(&g, o);
            CHECK(eq_hex(o, FGG_DEF[k - 1][kit]));
            CHECK(gen_unpack(o, k, kit, &h) == 1 && h.kind == k);
            gen_pack(&h, o2);
            CHECK(!memcmp(o, o2, GEN_B));
            if (k != GK_STARS)                                  /* (Stars keeps raw kit-view fields: compared by bits) */
                CHECK(!memcmp(&g, &h, sizeof g));
        }
        for (int i = 0; i < FGC_RAND; i++) {                    /* random records: what d73a81b made of them */
            fgc_rand_rec(k, i, r);
            CHECK(gen_unpack(r, k, i & 1, &g) == FGG_RT_RET[k - 1][i]);
            gen_pack(&g, o);
            CHECK(eq_hex(o, FGG_RT[k - 1][i]));
            gen_unpack(o, k, i & 1, &h);                        /* ... and a second pass changes nothing */
            gen_pack(&h, o2);
            CHECK(!memcmp(o, o2, GEN_B));
        }
    }
    CHECK(GK_GROOVE == 8);
#if MOD_FUGUE
    CHECK(GK_FUGUE == 9 && GK_N == 10 && gen_x_sub(GK_FUGUE) == 7u && gen_is_x(GK_FUGUE));
    CHECK(GFFG_N == 7 && gen_fd_count(GK_FUGUE) == GFFG_N);
    gen_defaults(&g, GK_FUGUE, 0);
    CHECK(g.kind == GK_FUGUE && g.fg.theme == 0 && g.fg.oct == 1 && g.fg.strict == 0 && g.fg.busy == 2 &&
          g.fg.ent == GEN_FG_ENT_DEF && g.fg.seed == 0 && g.fg.vel == GEN_FG_VEL_DEF);
    CHECK(gen_fg_strict(&g.fg) == 80 && gen_fg_oct(&g.fg) == 0);
    gen_pack(&g, o);
    CHECK((o[0] & 3u) == GX_TAG && (o[0] >> GX_SUB & 7u) == 7u && (o[0] & 0xE0u) | o[1] | o[2] | o[3] | o[4] | o[5]);   /* (a
                                                       * written record's payload is never zero: BUSY excludes 0) */
    CHECK(gen_unpack(o, GK_FUGUE, 0, &h) == 1 && !memcmp(&g, &h, sizeof g));
    for (int i = 0; i < 400; i++) {                            /* every field through its range, packed and back */
        gen_defaults(&g, GK_FUGUE, i & 1);
        g.fg.theme = (uint8_t)(i % 3);
        g.fg.oct = (uint8_t)(i / 3 % 3);
        g.fg.strict = (uint8_t)(i * 7 % 102);
        g.fg.vel = (uint8_t)(1 + i * 13 % 127);
        g.fg.busy = (uint8_t)(1 + i % 3);
        g.fg.ent = (uint8_t)(i * 11 % 101);
        g.fg.seed = (uint16_t)(i * 2654435761u >> 16);
        gen_pack(&g, o);
        CHECK(gen_unpack(o, GK_FUGUE, i & 1, &h) == 1 && !memcmp(&g, &h, sizeof g));
        CHECK(gen_fg_strict(&h.fg) == (g.fg.strict ? g.fg.strict - 1 : 80));
        for (int b = 48; b < 8 * GEN_B; b++)                    /* (the spare bits written 0) */
            CHECK(!(o[b >> 3] >> (b & 7) & 1));
        CHECK(gen_unpack(o, GK_BASS, 0, &h) == 0 && h.kind == GK_BASS);   /* (another kind's want: its defaults) */
    }
    rec_fg(r, 7, 5);                                            /* THEME 1, everything else raw 0 */
    CHECK(gen_unpack(r, GK_FUGUE, 0, &g) == 1);
    CHECK(g.fg.theme == 1 && g.fg.strict == 0 && gen_fg_strict(&g.fg) == 80 && g.fg.busy == 2 && g.fg.oct == 0 &&
          g.fg.vel == 1 && g.fg.ent == 0);                      /* STRICT raw 0 -> 80, BUSY raw 0 -> mid; VEL 0 -> 1 */
    CHECK(gen_fd_get(r, GK_FUGUE, GFFG_BUSY) == 2 && gen_fd_get(r, GK_FUGUE, GFFG_STRICT) == 0);
    gen_fd_put(r, GK_FUGUE, GFFG_STRICT, 1);                    /* raw 1 = Strictness 0 */
    CHECK(gen_unpack(r, GK_FUGUE, 0, &g) == 1 && gen_fg_strict(&g.fg) == 0);
    gen_fd_put(r, GK_FUGUE, GFFG_STRICT, 101);
    CHECK(gen_unpack(r, GK_FUGUE, 0, &g) == 1 && gen_fg_strict(&g.fg) == 100);
    for (unsigned v = 102; v < 128; v++) {                      /* stored past 101: the default (raw 0), as rsv */
        r[1] = (uint8_t)((r[1] & 1u) | (v << 1 & 0xFEu));
        CHECK(gen_unpack(r, GK_FUGUE, 0, &g) == 1 && g.fg.strict == 0 && gen_fg_strict(&g.fg) == 80);
    }
    memset(r, 0, GEN_B);                                        /* a zero payload: the defaults */
    r[0] = (uint8_t)(GX_TAG | 7u << GX_SUB);
    gen_defaults(&h, GK_FUGUE, 0);
    CHECK(gen_unpack(r, GK_FUGUE, 0, &g) == 1 && !memcmp(&g, &h, sizeof g));
    r[2] |= 3u << 7 & 0xFFu;                                    /* BUSY stored 3 at bits 23-24 (bit 23 = byte 2 bit 7) */
    r[3] |= 1u;
    CHECK(gen_unpack(r, GK_FUGUE, 0, &g) == 1 && g.fg.busy == 3);
#else
    CHECK(GK_N == 9);
#endif
    printf("ok subkind_roundtrip_all\n");
}

static void t_sentinel(void)
{
    CHECK(GX_NONE == (MOD_FUGUE ? 0xFFu : 7u));
    for (int k = -3; k <= GK_N + 3; k++) {
        int x = k == GK_NEBULA || k == GK_TURING || k == GK_GRIDS || k == GK_BASS || k == GK_CHORDS || k == GK_GROOVE;
#if MOD_FUGUE
        x |= k == GK_FUGUE;
#endif
        CHECK(gen_is_x(k) == x);
        CHECK(x ? gen_x_sub(k) < 8u : gen_x_sub(k) == GX_NONE);
    }
    CHECK(gen_x_sub(GK_STARS) == GX_NONE && !gen_is_x(GK_STARS) && gen_x_sub(GK_EUCLID) == GX_NONE && !gen_is_x(GK_EUCLID));
    CHECK(gen_x_sub(GK_NONE) == GX_NONE && gen_x_sub(GK_N) == GX_NONE && gen_x_sub(200) == GX_NONE);
    CHECK(gen_x_sub(GK_TURING) == 0 && gen_x_sub(GK_GRIDS) == 2 && gen_x_sub(GK_NEBULA) == 3 && gen_x_sub(GK_BASS) == 4 &&
          gen_x_sub(GK_CHORDS) == 5 && gen_x_sub(GK_GROOVE) == 6);   /* (the stored numbers never move: M4) */
    for (unsigned s = 0; s < 8; s++) {
        int k = gen_x_kind(s);
        CHECK(k == GK_NONE ? s == 1 || s == 7 : gen_x_sub(k) == s);
    }
    printf("ok sentinel\n");
}

static void t_stored7_heldback(void)
{
    uint8_t r[GEN_B];
    gen_t g;
#if !FG_LIVE
    CHECK(gen_x_kind(7) == GK_NONE);
#endif
    CHECK(gen_x_kind(1) == GK_NONE);
    for (unsigned sub = 1; sub < 8; sub += 6) {
        for (unsigned bit = 5; bit < 48; bit += 3) {
            memset(&P, 0, sizeof P);
            P.gen.ver = GEN_VER;
            rec_fg(r, sub, bit);
            memcpy(P.gen.rec[3], r, GEN_B);
            gen_clamp(&P);
            for (int i = 0; i < GEN_B; i++)
                CHECK(FG_LIVE && sub == 7 ? 1 : !P.gen.rec[3][i]);   /* (held, or Life's 1: none, zeroed) */
        }
    }
    rec_fg(r, 7, 9);
    for (int k = GK_EUCLID; k < GK_N; k++)                     /* a stored 7 is no old kind's record */
        if (k <= GK_GROOVE)
            CHECK(gen_unpack(r, k, 0, &g) == 0);
    printf("ok stored7_heldback\n");
}

static void t_stored7_live(void)
{
#if FG_LIVE
    uint8_t r[GEN_B], o[GEN_B];
    gen_t g;
    CHECK(gen_x_kind(7) == GK_FUGUE);
    for (int i = 0; i < 50; i++) {
        gen_defaults(&g, GK_FUGUE, 0);
        g.fg.strict = (uint8_t)(i * 2);
        g.fg.busy = (uint8_t)(1 + i % 3);
        g.fg.seed = (uint16_t)(i * 977);
        gen_pack(&g, r);
        memset(&P, 0, sizeof P);
        P.gen.ver = GEN_VER;
        memcpy(P.gen.rec[i & 7], r, GEN_B);
        gen_clamp(&P);
        CHECK(!memcmp(P.gen.rec[i & 7], r, GEN_B));            /* a written fugue record survives a load byte-equal */
    }
    rec_fg(o, 7, 23);                                          /* a raw one (BUSY stored 1, the rest 0): normalised, kept */
    memset(&P, 0, sizeof P);
    P.gen.ver = GEN_VER;
    memcpy(P.gen.rec[0], o, GEN_B);
    gen_clamp(&P);
    CHECK((P.gen.rec[0][0] & 0x1Fu) == (GX_TAG | 7u << GX_SUB) && gen_fd_get(P.gen.rec[0], GK_FUGUE, GFFG_BUSY) == 1);
    printf("ok stored7_live\n");
#else
    printf("ok stored7_live (not live: skipped)\n");
#endif
}

static void t_clamp_golden(void)
{
    for (int j = 0; j < FGC_BLOCKS; j++) {
        int sub7[NTRK];
        fgc_rand_block(j, &P.gen);
        for (int t = 0; t < NTRK; t++)
            sub7[t] = (P.gen.rec[t][0] & 0x1Fu) == (GX_TAG | 7u << GX_SUB);
        gen_clamp(&P);
        CHECK(P.gen.ver == GEN_VER && P.gen.rsv == 0);
        for (int t = 0; t < NTRK; t++) {
            if (FG_LIVE && sub7[t])                             /* (live: the fugue's record kept, normalised) */
                CHECK((P.gen.rec[t][0] & 0x1Fu) == (GX_TAG | 7u << GX_SUB));
            else
                CHECK(eq_hex(P.gen.rec[t], FGG_CLAMP[j][t]));
        }
    }
    printf("ok clamp_golden\n");
}

static void t_rsv_default(void)
{
    mach_sc_t c;
    memset(&c, 0, sizeof c);
    CHECK(mach_strict(&c) == 80 && !mach_entry_dev(&c));        /* every scene before the fugue: strict 80, exposition */
    c.rsv = 1;
    CHECK(mach_strict(&c) == 0 && !mach_entry_dev(&c));
    c.rsv = 101;
    CHECK(mach_strict(&c) == 100);
    c.rsv = 0x80;
    CHECK(mach_strict(&c) == 80 && mach_entry_dev(&c));
    c.rsv = 0x80 | 51;
    CHECK(mach_strict(&c) == 50 && mach_entry_dev(&c));
    for (int s = 0; s <= 100; s++)
        for (int d = 0; d < 2; d++) {
            c.rsv = mach_rsv_put(s, d);
            CHECK(mach_strict(&c) == s && mach_entry_dev(&c) == d && (c.rsv & 0x7Fu) == (unsigned)s + 1u);
        }
    c.rsv = mach_rsv_put(-5, 0);
    CHECK(mach_strict(&c) == 0);
    c.rsv = mach_rsv_put(300, 1);
    CHECK(mach_strict(&c) == 100 && mach_entry_dev(&c));
    for (unsigned v = 102; v < 128; v++) {                      /* past 101 reads the default before the clamp too */
        c.rsv = (uint8_t)v;
        CHECK(mach_strict(&c) == 80);
    }
    for (unsigned v = 0; v < 256; v++) {                        /* the load's clamp of a used scene's byte */
        static mach_block_t m;
        memset(&m, 0, sizeof m);
        m.ver = MACH_VER;
        m.rsv = (uint8_t)v;
        m.sc[4].used = 1;
        m.sc[4].rsv = (uint8_t)v;
        m.sc[5].rsv = (uint8_t)v;                               /* (a scene not used: zeroed whole) */
        mach_clamp(&m);
        CHECK(m.rsv == 0 && m.sc[5].rsv == 0);                  /* (the block's own rsv stays reserved) */
#if MOD_FUGUE
        CHECK(m.sc[4].rsv == ((v & 0x7Fu) > 101u ? v & 0x80u : v));   /* bits 0-6 past 101: the default; bit 7 kept */
#else
        CHECK(m.sc[4].rsv == 0);                                /* (no fugue module: d73a81b's clamp, zeroed) */
#endif
        mach_clamp(&m);                                         /* (idempotent) */
#if MOD_FUGUE
        CHECK(m.sc[4].rsv == ((v & 0x7Fu) > 101u ? v & 0x80u : v));
#endif
    }
    printf("ok rsv_default\n");
}

static void t_clamp_mode(void)
{
    static mach_block_t m;
    memset(&m, 0, sizeof m);
    m.ver = MACH_VER;
    m.mode = MODE_FUGUE;
    mach_clamp(&m);
#if FG_LIVE
    CHECK(m.mode == MODE_FUGUE);                                /* t_clamp_mode_live */
#else
    CHECK(m.mode == MODE_COMPOSE);
#endif
    m.mode = MODE_SONG;
    mach_clamp(&m);
    CHECK(m.mode == (SONG_LIVE ? MODE_SONG : MODE_COMPOSE));
    m.mode = NMODE;
    mach_clamp(&m);
    CHECK(m.mode == MODE_COMPOSE);
    CHECK(MACH_PL_FUGUE == 13);
    printf("ok clamp_mode (MOD_FUGUE %d FUGUE_LIVE %d SONG_LIVE %d)\n", MOD_FUGUE, FUGUE_LIVE, SONG_LIVE);
}

int main(void)
{
    t_subkind_roundtrip_all();
    t_sentinel();
    t_stored7_heldback();
    t_stored7_live();
    t_clamp_golden();
    t_rsv_default();
    t_clamp_mode();
    if (fails) {
        printf("fg_codec_test: %d FAILED\n", fails);
        return 1;
    }
    printf("fg_codec_test: all passed\n");
    return 0;
}
