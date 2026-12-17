/* SPDX-License-Identifier: GPL-3.0-only */
/* The song machine's block (app/seq/mach.h, mach.c): its size and the stream's layouts around it, the player in force per
 * scene (mach_pl), the load's clamp, a new scene. See mach_test.sh. */
#include <stdio.h>
#include <string.h>
#include "pattern.h"
#include "plpages.h"
#include "mach.h"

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

static void t_block_size(void)
{
    patterns_t P;
    CHECK(sizeof(mach_trk_t) == 10 && sizeof(mach_sc_t) == 44 && sizeof(mach_block_t) == 504);
    CHECK((const uint8_t *)&P.mach == (const uint8_t *)&P + PAT_RAW_LEN21);   /* last: format 21's stream is a prefix */
    CHECK((const uint8_t *)&P.gen + sizeof P.gen == (const uint8_t *)&P.mach);
    printf("ok block_size\n");
}

static void t_raw_lens(void)
{
    CHECK(PAT_RAW_LEN21 == 71726u && PAT_RAW_LEN == 72230u && PAT_RAW_LEN18 == 71572u);
    CHECK(PAT_RAW_LEN == PAT_RAW_LEN21 + sizeof(mach_block_t));
    CHECK(patterns_stream_kind(PAT_RAW_LEN) == PS_CUR && patterns_stream_kind(PAT_RAW_LEN21) == PS_F21);
    CHECK(patterns_stream_kind(PAT_RAW_LEN18) == PS_F18 && patterns_stream_kind(PAT_RAW_LEN_PRE) == PS_PRE);
    CHECK(patterns_stream_kind(PAT_RAW_LEN - 1u) == PS_BAD && patterns_stream_kind(PAT_RAW_LEN21 + 1u) == PS_BAD);
    printf("ok raw_lens\n");
}

static void t_mach_pl(void)
{
    static mach_block_t m;
    memset(&m, 0, sizeof m);
    m.ver = MACH_VER;
    m.sc[0].used = 1;
    m.sc[0].trk[1].pl = PL_STARS;
    m.sc[0].trk[2].pl = PL_ARP;
    m.sc[0].trk[2].baked = 3;                                /* (pattern 2) */
    CHECK(mach_scene(&m, 0) && !mach_scene(&m, 1) && !mach_scene(&m, MACH_NSC) && !mach_scene(&m, -1));
    CHECK(mach_pl(&m, 0, 1, PL_HOLD) == PL_STARS);           /* a machine scene: its player */
    CHECK(mach_pl(&m, 0, 0, PL_HOLD) == PL_OFF);             /* (its track 1 says off) */
    CHECK(mach_pl(&m, 0, 2, PL_HOLD) == PL_OFF);             /* baked: the scene's pattern plays, no player */
    CHECK(mach_pl(&m, 0, 4, PL_HOLD) == PL_HOLD);            /* track 5: the record's */
    CHECK(mach_pl(&m, 1, 1, PL_HOLD) == PL_HOLD);            /* a scene not used by the machine */
    m.sc[MACH_NSC - 1].used = 1;
    CHECK(mach_scene(&m, MACH_NSC - 1) && !mach_scene(&m, 11) && mach_pl(&m, 11, 1, PL_HOLD) == PL_HOLD);   /* scene 12: compose */
    m.ver = 0;                                               /* a block never written (format 21's tail): every scene compose */
    CHECK(!mach_scene(&m, 0) && mach_pl(&m, 0, 1, PL_HOLD) == PL_HOLD);
    m.ver = MACH_VER + 1;
    CHECK(mach_pl(&m, 0, 1, PL_HOLD) == PL_HOLD);
    printf("ok mach_pl\n");
}

static void t_speed(void)
{
    static const int Q[5] = {1, 2, 4, 8, 16};
    int lo, hi;
    for (int i = 0; i < 5; i++)
        CHECK(mach_speed_q2(i) == Q[i]);
    mach_speed_range(PL_BASS, &lo, &hi);
    CHECK(lo == 1 && hi == 3);
    mach_speed_range(PL_GROOVE, &lo, &hi);
    CHECK(lo == 1 && hi == 3);
    mach_speed_range(PL_CHORDS, &lo, &hi);
    CHECK(lo == 1 && hi == 3);
    mach_speed_range(PL_STARS, &lo, &hi);
    CHECK(lo == 0 && hi == 4);
    mach_speed_range(PL_NEBULA, &lo, &hi);
    CHECK(lo == 0 && hi == 4);
    mach_speed_range(PL_ARP, &lo, &hi);   /* (the arp lead: 1/2x .. 2x on its own rate, Task 12) */
    CHECK(lo == 1 && hi == 3);
    mach_speed_range(PL_OFF, &lo, &hi);
    CHECK(lo == 2 && hi == 2);
    mach_speed_range(PL_EUCLID, &lo, &hi);
    CHECK(lo == 2 && hi == 2);
    printf("ok speed\n");
}

static int in_range(const mach_block_t *m)
{
    int ok = m->ver == MACH_VER && m->mode < NMODE && ((MOD_FUGUE && FUGUE_LIVE) || m->mode != MODE_FUGUE) &&
             !(m->flags & ~(MACH_F_SCALE | (SIG_BUILT ? MACH_F_SIG : 0))) && !m->rsv;   /* (the fugue mode only
                                                  * while it is live: fugue Task 1; sig SIG1: its flag where built) */
    ok &= SONG_LIVE || m->mode == MODE_COMPOSE;              /* (no route to a machine mode while it is held back) */
    for (int i = 0; i < (int)sizeof m->rsv2; i++)            /* (sig SIG1: rsv2[1..6] the signature bakes' nibbles) */
        ok &= !m->rsv2[i] || (SIG_BUILT && i >= 1 && i <= MACH_NSC / 2 + 1 && !(i == MACH_NSC / 2 + 1 && m->rsv2[i] >> 4));
    for (int s = 0; s < MACH_NSC; s++)                       /* ... each a used scene's with track 1 baked, a pattern + 1 */
        ok &= !mach_sig_pre(m, s) || (m->sc[s].used && m->sc[s].trk[0].baked && mach_sig_pre(m, s) <= NPATT);
    ok &= !(m->hand[MACH_NSC >> 1] >> 4);                   /* (the hand picks: no nibble past scene 11's) */
    for (int s = 0; s < MACH_NSC; s++) {
        const mach_sc_t *c = &m->sc[s];
        int h = m->hand[s >> 1] >> (4 * (s & 1)) & 15;
        ok &= c->used <= 1 && c->style < NSTYLE && c->fam <= 4 && (MOD_FUGUE ? (c->rsv & 0x7Fu) <= 101u : !c->rsv);   /* (the
                                                             * fugue's scene byte: mach.h mach_strict; zeroed without it) */
        ok &= !(h & ~MACH_HAND_BITS) && (c->used || !h);    /* (tracks 2-4's bits only; a scene not used: none) */
        for (int t = 0; t < MACH_NTRK; t++) {
            const mach_trk_t *k = &c->trk[t];
            ok &= k->pl < NPL && (plp_selectable(PLK_SYNTH, k->pl) || plp_selectable(PLK_KIT, k->pl));
            ok &= k->speed <= 4 && k->entropy <= 100 && k->baked <= NPATT && k->eng < NENGINE && k->pre <= NPATT && (k->baked || !k->pre);
            if (!c->used) {                                  /* a scene the machine does not use holds nothing */
                const uint8_t *b = (const uint8_t *)c;
                for (unsigned i = 0; i < sizeof *c; i++)
                    ok &= !b[i];
            }
        }
    }
    return ok;
}

static void t_clamp(void)
{
    static mach_block_t m, z, w;
    memset(&z, 0, sizeof z);
    for (int r = 0; r < 200; r++) {                          /* garbage in every byte, the version right */
        uint8_t *b = (uint8_t *)&m;
        for (unsigned i = 0; i < sizeof m; i++)
            b[i] = (uint8_t)rnd();
        m.ver = MACH_VER;
        mach_clamp(&m);
        CHECK(in_range(&m));
        memcpy(&w, &m, sizeof w);                            /* idempotent */
        mach_clamp(&w);
        CHECK(memcmp(&w, &m, sizeof w) == 0);
    }
    for (int r = 0; r < 20; r++) {                           /* a wrong version: zeroed */
        uint8_t *b = (uint8_t *)&m;
        for (unsigned i = 0; i < sizeof m; i++)
            b[i] = (uint8_t)rnd();
        if (m.ver == MACH_VER)
            m.ver = 0;
        mach_clamp(&m);
        CHECK(memcmp(&m, &z, sizeof m) == 0);
    }
    memset(&m, 0, sizeof m);                                 /* format 21's tail (all zero): stays zero, ver 0 */
    mach_clamp(&m);
    CHECK(memcmp(&m, &z, sizeof m) == 0);
    memset(&m, 0, sizeof m);                                 /* fields in range pass unchanged */
    m.ver = MACH_VER;
    m.sc[2].used = 1;
    m.sc[2].style = ST_TECHNO;
    m.sc[2].fam = 3;
    m.sc[2].trk[1].pl = PL_STARS;
    m.sc[2].trk[1].speed = 4;
    m.sc[2].trk[1].entropy = 100;
    m.sc[2].trk[1].baked = NPATT;
    m.sc[2].trk[1].seed = 54321;
    m.sc[2].trk[1].snd = 7;
    m.sc[2].trk[1].eng = 3;
    memcpy(&w, &m, sizeof w);
    mach_clamp(&m);
    CHECK(memcmp(&w, &m, sizeof w) == 0);
    m.sc[2].trk[1].baked = NPATT + 1;                        /* past the patterns: live */
    m.sc[2].trk[1].pl = PL_BASS;                             /* through plp_load: off while the song machine is held back */
    mach_clamp(&m);
    CHECK(m.sc[2].trk[1].baked == 0);
    CHECK(m.sc[2].trk[1].pl == (SONG_LIVE ? PL_BASS : PL_OFF));
    m.sc[2].trk[1].pl = PL_TURING;                           /* a stub: off */
    m.sc[2].trk[1].speed = 9;
    mach_clamp(&m);
    CHECK(m.sc[2].trk[1].pl == PL_OFF && m.sc[2].trk[1].speed == 2);
    printf("ok clamp\n");
}

static void t_scene_new_copy(void)
{
    static mach_block_t m;
    memset(&m, 0, sizeof m);
    mach_scene_new(&m, 0, -1, 12345u);
    m.sc[0].style = ST_HOUSE;
    m.sc[0].fam = 2;
    m.sc[0].trk[3].pl = PL_STARS;
    m.sc[0].trk[3].speed = 3;
    m.sc[0].trk[2].entropy = 77;
    m.sc[0].trk[1].snd = 9;
    m.sc[0].trk[1].eng = 4;
    m.sc[0].trk[0].baked = 2;
    for (uint32_t r = 1; r < 400; r++) {
        mach_scene_new(&m, 5, 0, r * 2654435761u);
        CHECK(m.ver == MACH_VER && m.sc[5].used == 1);
        for (int t = 0; t < MACH_NTRK; t++) {
            mach_trk_t a = m.sc[0].trk[t], b = m.sc[5].trk[t];
            CHECK(a.seed != b.seed);                         /* fresh seeds */
            a.seed = b.seed = 0;
            CHECK(memcmp(&a, &b, sizeof a) == 0);            /* the rest as the scene it came from */
        }
        CHECK(m.sc[5].style == ST_HOUSE && m.sc[5].fam == 2 && m.sc[5].rsv == m.sc[0].rsv);
    }
    CHECK(mach_scene(&m, 0) && mach_scene(&m, 5));
    mach_scene_new(&m, MACH_NSC, 0, 1u);                     /* out of range: nothing */
    mach_scene_new(&m, 4, MACH_NSC, 1u);
    CHECK(!m.sc[4].used);
    printf("ok scene_new_copy\n");
}

static void t_scene_new_defaults(void)
{
    static mach_block_t m;
    uint16_t s0[MACH_NTRK];
    memset(&m, 0, sizeof m);
    mach_scene_new(&m, 3, -1, 99u);
    CHECK(m.ver == MACH_VER && m.mode == MODE_COMPOSE && mach_scene(&m, 3) && !mach_scene(&m, 2));
    CHECK(m.sc[3].style == ST_HIPHOP && m.sc[3].fam == 0 && m.sc[3].rsv == 0);
    CHECK(m.sc[3].trk[0].pl == PL_GROOVE && m.sc[3].trk[1].pl == PL_BASS && m.sc[3].trk[2].pl == PL_CHORDS);
    CHECK(m.sc[3].trk[3].pl == PL_ARP);                      /* the lead: hip hop's (an arp over the chords) */
    for (int t = 0; t < MACH_NTRK; t++) {
        const mach_trk_t *k = &m.sc[3].trk[t];
        CHECK(k->speed == 2 && k->entropy == 30 && k->baked == 0 && k->snd == 0 && k->eng == 0 && k->pre == 0);
        s0[t] = k->seed;
    }
    CHECK(s0[0] != s0[1] || s0[1] != s0[2] || s0[2] != s0[3]);   /* four seeds from one number, not one */
    mach_scene_new(&m, 3, -1, 100u);                         /* another number: other seeds */
    for (int t = 0; t < MACH_NTRK; t++)
        CHECK(m.sc[3].trk[t].seed != s0[t]);
    printf("ok scene_new_defaults\n");
}

/* a per-scene bake's cycle (Task 4): Bass and Chords their progression at the speed, Groove 4 bars, the others the track's
 * length; always 16..64 sixteenths */
static void t_cycle_steps(void)
{
    CHECK(mach_cycle_steps(MACH_PL_BASS, 1, 2, 16) == 16 && mach_cycle_steps(MACH_PL_BASS, 2, 2, 16) == 32);
    CHECK(mach_cycle_steps(MACH_PL_CHORDS, 4, 2, 16) == 64 && mach_cycle_steps(MACH_PL_CHORDS, 2, 1, 16) == 64);
    CHECK(mach_cycle_steps(MACH_PL_BASS, 4, 1, 16) == 64);           /* (8 bars at 1/2x: a part) */
    CHECK(mach_cycle_steps(MACH_PL_BASS, 2, 3, 64) == 16 && mach_cycle_steps(MACH_PL_BASS, 1, 3, 64) == 16);
    CHECK(mach_cycle_steps(MACH_PL_GROOVE, 1, 3, 16) == 64 && mach_cycle_steps(MACH_PL_GROOVE, 4, 1, 48) == 64);
    CHECK(mach_cycle_steps(MACH_PL_STARS, 4, 2, 24) == 24 && mach_cycle_steps(MACH_PL_ARP, 1, 2, 64) == 16);   /* (the arp
                                                       * lead: the progression's, Task 12) */
    CHECK(mach_cycle_steps(MACH_PL_ARP, 4, 2, 16) == 64 && mach_cycle_steps(MACH_PL_ARP, 2, 1, 16) == 64);
    CHECK(mach_cycle_steps(MACH_PL_NEBULA, 1, 2, 8) == 16 && mach_cycle_steps(5, 1, 2, 128) == 64);
}

/* a scene's sound reference (Task 5): 1 + FNV-1a mod 32767 of the name to NAME_LEN or its end; never 0, under SND_USER */
static void t_snd_ref(void)
{
    char a[NAME_LEN] = "knit", b[NAME_LEN] = {'k', 'n', 'i', 't', 0, 'x'}, full[NAME_LEN];
    int bad = 0;
    CHECK(snd_ref_factory(a) == 23091);                      /* (FNV-1a 32 of "knit": 1 + h % 32767) */
    CHECK(snd_ref_factory(b) == snd_ref_factory(a));         /* (stops at the end of the name) */
    memset(full, 'a', sizeof full);                          /* (a name of NAME_LEN letters, unterminated: NAME_LEN read) */
    CHECK(snd_ref_factory(full) != 0);
    for (uint32_t i = 0; i < 200000u; i++) {
        char n[NAME_LEN] = {0};
        uint32_t x = rnd();
        for (int k = 0; k < 6; k++)
            n[k] = (char)(33 + (x >> (k * 5)) % 90u);
        uint16_t r = snd_ref_factory(n);
        bad += r == 0 || r >= SND_USER;
    }
    CHECK(bad == 0);
    printf("ok snd_ref\n");
}

/* Task 13: the "scale chosen" flag survives the clamp; mach_scale_chosen writes the block's version on a block never written
 * (no scene used: compose); mach_project_empty: no step and no machine scene */
static void t_scale_flag_empty(void)
{
    static mach_block_t m;
    static patterns_t P;
    memset(&m, 0, sizeof m);
    mach_scale_chosen(&m);
    CHECK(m.ver == MACH_VER && m.flags == MACH_F_SCALE && m.mode == MODE_COMPOSE && !mach_scene(&m, 0));
    m.flags |= 0x80u;
    mach_clamp(&m);
    CHECK(m.flags == MACH_F_SCALE);
    memset(&P, 0, sizeof P);
    CHECK(mach_project_empty(&P));
    P.pat[NSEQT - 1][NPATT - 1].st[NSTEP - 1].note[SN - 1] = 60;      /* (the last byte of the last step anywhere) */
    CHECK(!mach_project_empty(&P));
    memset(&P, 0, sizeof P);
    P.pat[0][3].st[7].note[0] = 1;                                    /* (a kit's step: a sound bit) */
    CHECK(!mach_project_empty(&P));
    memset(&P, 0, sizeof P);
    P.pat[2][0].st[0].vel = 100;                                      /* (a step's other bytes alone: still empty) */
    P.gen.ver = 1;                                                    /* (the generator block's version alone: still empty) */
    CHECK(mach_project_empty(&P));
    P.lane[NLANE - 1].used = 1;                                       /* (a lock lane: review I2) */
    CHECK(!mach_project_empty(&P));
    memset(&P, 0, sizeof P);
    P.gen.rec[NTRK - 1][GEN_B - 1] = 1;                               /* (a generator record's byte: review I2) */
    CHECK(!mach_project_empty(&P));
    memset(&P, 0, sizeof P);
    mach_scene_new(&P.mach, 4, -1, 7u);                               /* (a machine scene, no step) */
    CHECK(!mach_project_empty(&P));
}

/* the hand picks (Task 16p fix 1, seq/mach.h mach_hand): a bit per scene and synth track in hand[], kept by the load's clamp
 * on a used scene (zero in a block written before: every track the style's), none on an unused one; a new scene from
 * another and a copy carry them; from the defaults none */
static void t_hand(void)
{
    static mach_block_t m, w;
    memset(&m, 0, sizeof m);
    mach_scene_new(&m, 0, -1, 5u);
    mach_scene_new(&m, 10, -1, 6u);
    for (int s = 0; s < MACH_NSC; s++)
        for (int t = 0; t < MACH_NTRK; t++)
            CHECK(!mach_hand(&m, s, t));
    mach_hand_set(&m, 0, 2, 1);
    mach_hand_set(&m, 10, 3, 1);
    mach_hand_set(&m, 10, 0, 1);                             /* (the kit: no bit) */
    mach_hand_set(&m, 3, 1, 1);                              /* (scene 4 not used: the clamp drops it) */
    CHECK(mach_hand(&m, 0, 2) && !mach_hand(&m, 0, 1) && !mach_hand(&m, 0, 3) && !mach_hand(&m, 1, 2));
    CHECK(mach_hand(&m, 10, 3) && !mach_hand(&m, 10, 0) && mach_hand(&m, 3, 1));
    CHECK(!mach_hand(&m, -1, 2) && !mach_hand(&m, MACH_NSC, 2) && !mach_hand(&m, 0, 4));
    mach_clamp(&m);                                          /* a load: kept on the used scenes */
    CHECK(mach_hand(&m, 0, 2) && mach_hand(&m, 10, 3) && !mach_hand(&m, 3, 1));
    memcpy(&w, &m, sizeof w);
    mach_clamp(&w);
    CHECK(memcmp(&w, &m, sizeof w) == 0);
    mach_scene_new(&m, 4, 0, 7u);                            /* from scene 1: its hand pick too */
    CHECK(mach_hand(&m, 4, 2) && !mach_hand(&m, 4, 1) && !mach_hand(&m, 4, 3));
    mach_scene_copy(&m, 5, 10);                              /* a copy: scene 11's */
    CHECK(mach_hand(&m, 5, 3) && !mach_hand(&m, 5, 2));
    mach_scene_new(&m, 4, -1, 8u);                           /* the defaults: none */
    CHECK(!mach_hand(&m, 4, 2));
    mach_hand_set(&m, 0, 2, 0);
    CHECK(!mach_hand(&m, 0, 2) && mach_hand(&m, 10, 3) && mach_hand(&m, 5, 3));
    printf("ok hand\n");
}

/* sig SIG1: the SIGNATURE flag (seq/mach.h MACH_F_SIG) kept where the signature track is built, zeroed by every other build's
 * clamp (a project then plays as before SIG1: no format change); a scene's signature-bake nibble (mach_sig_pre) kept on a used
 * scene with track 1 baked, zeroed otherwise; it goes with a scene copied and a new scene from another; a new scene from
 * the defaults has none */
static void t_sig(void)
{
    static mach_block_t m;
    memset(&m, 0, sizeof m);
    mach_scene_new(&m, 0, -1, 7);
    mach_scene_new(&m, 1, -1, 8);
    m.flags = MACH_F_SCALE | MACH_F_SIG;
    m.sc[0].trk[0].baked = 3;
    mach_sig_pre_put(&m, 0, 2);
    mach_sig_pre_put(&m, 1, 5);                          /* (scene 2: track 1 live: none kept) */
    mach_sig_pre_put(&m, 4, 1);                          /* (scene 5 not used) */
    mach_clamp(&m);
    CHECK(m.flags == (MACH_F_SCALE | (SIG_BUILT ? MACH_F_SIG : 0)));
    CHECK(mach_sig_pre(&m, 0) == (SIG_BUILT ? 2 : 0) && mach_sig_pre(&m, 1) == 0 && mach_sig_pre(&m, 4) == 0);
    mach_sig_pre_put(&m, 10, 9);                         /* (past the patterns + 1) */
    m.sc[10].used = 1;
    m.sc[10].trk[0].baked = 1;
    mach_clamp(&m);
    CHECK(mach_sig_pre(&m, 10) == 0);
    CHECK(mach_sig_pre(&m, -1) == 0 && mach_sig_pre(&m, MACH_NSC) == 0);
    mach_sig_pre_put(&m, 0, 2);
    m.sc[0].trk[0].baked = 3;
    mach_scene_copy(&m, 6, 0);
    CHECK(mach_sig_pre(&m, 6) == (SIG_BUILT ? 2 : 0));
    mach_scene_new(&m, 7, 0, 99);
    CHECK(mach_sig_pre(&m, 7) == (SIG_BUILT ? 2 : 0));
    mach_scene_new(&m, 0, -1, 99);
    CHECK(!SIG_BUILT || mach_sig_pre(&m, 0) == 0);              /* (another build never writes them) */
    printf("ok sig (SIG_BUILT %d)\n", SIG_BUILT);
}

int main(void)
{
    t_block_size();
    t_hand();
    t_cycle_steps();
    t_raw_lens();
    t_mach_pl();
    t_speed();
    t_clamp();
    t_scale_flag_empty();
    t_scene_new_copy();
    t_scene_new_defaults();
    t_snd_ref();
    t_sig();
    printf("mach: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
