/* SPDX-License-Identifier: GPL-3.0-only */
/* Song machine Task 10 (spec S6, S6a, S16, section 3 "Players"): the Groove player (seq.c grv_*), a kit's, plays the style's
 * drums live from the song core (song.h sg_groove_bar), counted from the scene's line. A drum is logged with the generator tick
 * being served (song position: sixteenth x 24 + tick), so the checks are in ticks, exact, whatever the block's lateness.
 *   t_groove_bar_hits        house, chicago pinned, 124 BPM, entropy 0: bar 2's hits are the table's cells (A bar) on the
 *                            family's keys, at the class velocities, swung on the family's lanes, rolls as strokes
 *   t_groove_half_double     1/2x and 2x: the steps two sixteenths and half a sixteenth apart; the kicks of four bars 8, 16, 32
 *   t_groove_fill_bar        fill every 8: bar 8 is the fill (its S roll), the others A; the crash on step 1 of bar 1 and
 *                            bar 9 (after the fill), none elsewhere; fill every 4: bar 4; crash off: none
 *   t_groove_swing           boom bap pinned (MPC 60 %): every hit on an even sixteenth at tick 29 +- 1 of its pair, the odd
 *                            ones on it; the track's GROOVE amount (99) changes nothing (not applied twice)
 *   t_groove_budget_skeleton (built with GEN_NOTE_MAX 2) trap pinned, 2x, 300 BPM, entropy 60: refusals happen, every one a
 *                            hit that is not K or S: each bar's K and S sounds are sg_groove_bar's, all of them
 *   t_groove_ks_spent        (Task 18, found by the stress) the block's note budget already spent by the other tracks (a
 *                            Chords strike, a Bass note, an arp, a Stars track before the kit in the budget's rotation):
 *                            trap pinned, 2x, 300 BPM, entropy 60: every K and S hit still plays (none refused: seq.c
 *                            seq_host_ks_refused 0), every other hit is refused
 *   t_groove_ghost_in_mute   the track muted: ghosts to the pump, nothing sounds
 *   t_groove_scene_reset     two machine scenes, each a Groove at entropy 50: scene 1's first bars sound the same when it
 *                            plays again after scene 2 (the engine reset at the scene's line, its bars the scene's)
 *   t_groove_family_post     a machine scene's Groove (hip hop, auto): 135 BPM plays trap (the one family in its band) and posts it at the start; the
 *                            tempo to 90 mid-phrase: the post and the drums keep trap until the phrase's line, the post comes
 *                            a step before it, the drums at it (boom bap or break: their kick, key 1)
 *   t_groove_cpu             (measured, printed) a bar's build and a step's call, a tick's due test: ns on this host
 *   t_groove_sig_split       (sig SIG1, a build with the signature pack: LOOM_PACKS=fiber or photo, gen_groove_play_test.sh)
 *                            every style and every family, pinned, at its band's middle, entropy 0 and 100, 16 bars with a
 *                            fill every 4: SIGNATURE on (track 5 the pack's kit) plays exactly SIGNATURE off's hits, at the
 *                            same ticks and velocities, each P lane STYLE_SIG maps on track 5 as its key (a fill bar's tom
 *                            on track 1), every other hit on track 1 (sig SIG1 I3); the flag on but track 5 not the pack's
 *                            kit (another kit, a synth): every hit on track 1, as off; track 5 muted: its hits ghosts,
 *                            track 1's unchanged
 *   t_groove_sig_budget      (sig SIG1 fix 1) a pack lane's hit at the note budget with track 5's and track 1's mutes apart:
 *                            track 5's mute decides (its ghost; refused at the K and S edge); a Euclid on track 5: counted */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "seq.h"
#ifdef GV_RED
#define GEN_ENG_QUAL                  /* (the RED run: the GROOVE row as Task 3 left it, the stubs) */
#endif
#include "seq.c"
#include "gen_harness.h"

#if !(MOD_SONG && SONG_LIVE)
int main(void)
{
    printf("gen_groove_play: skipped (the song machine is not live in this build)\n");
    return 0;
}
#else

#define T0 0                          /* the kit track */
#define BARQ (16 * GEN_TICKS)         /* a sixteenth-bar of song ticks: 384 */
static const int VEL[4] = {0, SG_VEL_GHOST, SG_VEL_HIT, SG_VEL_ACCENT};

/* the drum log: the generator tick being served as the hit's time (c), its sound (a) and velocity (b) */
static void gv_drum(void *x, int trk, int sound, int vel, int pitch, int sh, int lg)
{
    (void)x, (void)pitch, (void)sh, (void)lg;
    tg_log(E_DRUM, trk, sound, vel, (int)(tg_S.gt[trk].s * GEN_TICKS + tg_S.gt[trk].k), 0);
}
static seq_sink_t gv_sink;
static uint32_t gv_blk = 256u;            /* the render block (t_groove_swing's sample times: 16) */
static int gv_spent;                         /* (t_groove_ks_spent: each block starts with its budget spent) */
static void gv_blocks(uint32_t n)         /* blocks of gv_blk frames, split at the sequencer's events, through gv_sink */
{
    if (!gv_sink.drum) {
        gv_sink = tg_sink;
        gv_sink.drum = gv_drum;
    }
    while (n) {
        uint32_t b = n < gv_blk ? n : gv_blk, k;
        seq_advance(&tg_S, 0, &gv_sink);
        if (gv_spent)
            tg_S.gen_n = GEN_NOTE_MAX;                /* (the other tracks spent the block's budget first) */
        n -= b;
        while (b) {
            k = seq_until_event(&tg_S, b);
            tg_now += k;
            tg_adv++;
            seq_advance(&tg_S, k, &gv_sink);
            b -= k;
        }
    }
}
static void gv_start(void)
{
    if (!gv_sink.drum) {
        gv_sink = tg_sink;
        gv_sink.drum = gv_drum;
    }
    seq_start(&tg_S, 1);
    seq_advance(&tg_S, 0, &gv_sink);
}
static uint32_t gv_six(int bpm) { return (uint32_t)(tg_six_q8(bpm) / 256); }   /* a sixteenth, whole samples */
static void gv_bars(int bpm, int bars) { gv_blocks(gv_six(bpm) * 16u * (uint32_t)bars); }

/* track T0 a kit with the Groove: the record (style, family pin, fill index, crash, speed index, entropy, seed); a compose
 * scene (no machine block) */
static void gv_setup(int bpm, int sty, int pin, int fill, int crash, int spd, int ent, int seed)
{
    gen_t g;
    tg_reset();
    tg_par[T0][TP_ENGINE] = EG_DRUMLINE;
    tg_par[T0][TP_PLAYER] = PL_GROOVE;
    tg_S.bpm = (float)bpm;
    gen_defaults(&g, GK_GROOVE, 1);
    g.gv.style = (uint8_t)sty;
    g.gv.fam = (uint8_t)pin;
    g.gv.fill = (uint8_t)fill;
    g.gv.crash = (uint8_t)crash;
    g.gv.speed = (uint8_t)spd;
    g.gv.ent = (uint8_t)ent;
    g.gv.seed = (uint16_t)seed;
    TG_CHECK(gen_store(&tg_P, T0, &g) == 0);
}

typedef struct { int tk, snd, vel; } gvh_t;
static int gvh_cmp(const void *a, const void *b)
{
    const gvh_t *x = a, *y = b;
    return x->tk != y->tk ? x->tk - y->tk : x->snd != y->snd ? x->snd - y->snd : x->vel - y->vel;
}
static int hits_in(int from, int to, gvh_t *out, int cap)   /* T0's drums with tick in [from, to), sorted */
{
    int i, n = 0;
    for (i = 0; i < tg_nev && n < cap; i++)
        if (tg_ev[i].kind == E_DRUM && tg_ev[i].trk == T0 && tg_ev[i].c >= from && tg_ev[i].c < to) {
            out[n].tk = tg_ev[i].c;
            out[n].snd = tg_ev[i].a;
            out[n].vel = tg_ev[i].b;
            n++;
        }
    qsort(out, (size_t)n, sizeof *out, gvh_cmp);
    return n;
}
static int count_snd(int from, int to, int snd)
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_DRUM && tg_ev[i].trk == T0 && tg_ev[i].c >= from && tg_ev[i].c < to && tg_ev[i].a == snd;
    return n;
}
/* the table's bar (style sty, family fam 0-based, kind) as hits from tick at, at step tps ticks: entropy 0's bar, from the
 * table alone (style_cell, style_ratchet), the family's keys (a layered key two hits), its swing on its lanes */
static int table_bar(int sty, int fam, int kind, int at, int tps, gvh_t *out)
{
    const sty_fam_t *f = &STYLE[sty].fam[fam];
    int n = 0;
    for (int ln = 0; ln < NSL; ln++)
        for (int st = 0; st < 16; st++) {
            int c = style_cell(&STYLE[sty], fam, kind, ln, st), r, b = 0;
            if (!c)
                continue;
            r = style_ratchet(&STYLE[sty], fam, kind, ln, st);
            r = r ? r : 1;
            if (f->swing_lanes >> ln & 1u)
                b = (sg_swing_tick(st, f->swing) - GEN_TICKS * st) * tps / GEN_TICKS;
            for (int j = 0; j < r; j++) {
                int key = f->key[ln] & 15, tk = at + st * tps + b + j * (tps - b) / r;
                if (kind == SB_FILL && ln >= SL_P1 && f->fill_key[ln - SL_P1])
                    key = f->fill_key[ln - SL_P1];
                int dup = 0, lay = f->key[ln] >> 4;
                for (int q = 0; q < n; q++)           /* (a key once a tick: the first lane's, K and S before the rest) */
                    dup |= out[q].tk == tk && out[q].snd == key - 1;
                if (!dup)
                    out[n++] = (gvh_t){tk, key - 1, VEL[c]};
                dup = !lay;
                for (int q = 0; q < n && lay; q++)
                    dup |= out[q].tk == tk && out[q].snd == lay - 1;
                if (!dup)
                    out[n++] = (gvh_t){tk, lay - 1, VEL[c]};
            }
        }
    qsort(out, (size_t)n, sizeof *out, gvh_cmp);
    return n;
}

static void t_groove_bar_hits(void)
{
    static gvh_t got[400], want[400];
    int ng, nw;
    tg_cur = "groove_bar_hits";
    gv_setup(124, ST_HOUSE, 1, 1, 0, 2, 0, 77);
    gv_start();
    gv_bars(124, 3);
    nw = table_bar(ST_HOUSE, 0, SB_A, BARQ, GEN_TICKS, want);
    ng = hits_in(BARQ, 2 * BARQ, got, 400);
    TG_CHECK(nw > 10 && ng == nw);
    for (int i = 0; i < nw; i++)
        TG_CHECK(got[i].tk == want[i].tk && got[i].snd == want[i].snd && got[i].vel == want[i].vel);
    TG_CHECK(tg_count(E_DRUM, T0) > 2 * nw);       /* (bars 1 and 3 too) */
    printf("ok %s (%d hits a bar)\n", tg_cur, nw);
}

static void t_groove_half_double(void)
{
    static const int SPD[3] = {1, 2, 3}, KICKS[3] = {8, 16, 32}, STEP[3] = {48, 24, 12};
    tg_cur = "groove_half_double";
    for (int i = 0; i < 3; i++) {
        gvh_t h[2000];
        int n, k = 0;
        gv_setup(124, ST_HOUSE, 1, 2, 0, SPD[i], 0, 77);   /* (fill every 16: no fill in four bars) */
        gv_start();
        gv_bars(124, 4);
        n = hits_in(0, 4 * BARQ, h, 2000);
        for (int j = 0; j < n; j++)
            if (h[j].snd == 0 && h[j].vel != SG_VEL_GHOST) {   /* chicago's kick, key 1: four on the floor (bar B's quiet
                                                                * kick on 15 aside) */
                TG_CHECK(h[j].tk == k * 4 * STEP[i]);
                k++;
            }
        TG_CHECK(k == KICKS[i]);
        for (int b = 0; b < 96 / STEP[i]; b++) {           /* every bar as the table has it, at the player's step */
            gvh_t w[400];
            int nw = table_bar(ST_HOUSE, 0, sg_bar_kind(b, 16, STYLE[ST_HOUSE].fam[0].var), b * 16 * STEP[i], STEP[i], w);
            TG_CHECK(hits_in(b * 16 * STEP[i], (b + 1) * 16 * STEP[i], h, 2000) == nw);
            for (int j = 0; j < nw; j++)
                TG_CHECK(h[j].tk == w[j].tk && h[j].snd == w[j].snd && h[j].vel == w[j].vel);
        }
    }
    printf("ok %s\n", tg_cur);
}

static void t_groove_fill_bar(void)
{
    gvh_t a[400], f[400];
    int sa, sf, na, nf;
    tg_cur = "groove_fill_bar";
    na = table_bar(ST_HOUSE, 0, SB_A, 0, GEN_TICKS, a);
    nf = table_bar(ST_HOUSE, 0, SB_FILL, 0, GEN_TICKS, f);
    sa = sf = 0;
    for (int i = 0; i < na; i++)
        sa += a[i].snd == 4;                          /* (chicago's S: key 5) */
    for (int i = 0; i < nf; i++)
        sf += f[i].snd == 4;
    TG_CHECK(sf > sa && (STYLE[ST_HOUSE].fam[0].flags & STF_CRASH));
    gv_setup(124, ST_HOUSE, 1, 1, 1, 2, 0, 77);        /* fill every 8, crash on */
    gv_start();
    gv_bars(124, 10);
    for (int b = 0; b < 10; b++) {
        int s = count_snd(b * BARQ, (b + 1) * BARQ, 4), c = count_snd(b * BARQ, (b + 1) * BARQ, GRV_CRASH_KEY - 1);
        TG_CHECK(s == (b == 7 ? sf : sa));
        TG_CHECK(c == (b == 0 || b == 8));
        if (c)
            TG_CHECK(count_snd(b * BARQ, b * BARQ + 1, GRV_CRASH_KEY - 1) == 1);   /* (on step 1) */
    }
    gv_setup(124, ST_HOUSE, 1, 0, 0, 2, 0, 77);        /* fill every 4, crash off */
    gv_start();
    gv_bars(124, 8);
    for (int b = 0; b < 8; b++) {
        TG_CHECK(count_snd(b * BARQ, (b + 1) * BARQ, 4) == (b % 4 == 3 ? sf : sa));
        TG_CHECK(count_snd(b * BARQ, (b + 1) * BARQ, GRV_CRASH_KEY - 1) == 0);
    }
    printf("ok %s\n", tg_cur);
}

static void t_groove_swing(void)
{
    const sty_fam_t *f = &STYLE[ST_HIPHOP].fam[0];
    tg_cur = "groove_swing";
    TG_CHECK(f->swing == 60 && (f->swing_lanes & 0x3Fu) == 0x3Fu);   /* (boom bap: MPC 60 %, every lane) */
    gv_blk = 16u;                                     /* (sample times: a hit sounds within 16 samples of its tick) */
    for (int amt = 0; amt < 2; amt++) {
        int even = 0, bad = 0, late = 0;
        int64_t six = tg_six_q8(90), tq = six / GEN_TICKS;
        gv_setup(90, ST_HIPHOP, 1, 1, 0, 2, 50, 77);   /* (entropy 50: its ghosts on the even sixteenths too) */
        for (int k = 0; k < NPATT; k++)
            tg_P.pat[T0][k].groove = (int8_t)(amt ? 99 : 0);   /* the track's GROOVE: not applied to the Groove's hits */
        gv_start();
        gv_bars(90, 4);
        for (int i = 0; i < tg_nev; i++) {
            int w;
            if (tg_ev[i].kind != E_DRUM || tg_ev[i].trk != T0)
                continue;
            w = tg_ev[i].c % (2 * GEN_TICKS);         /* the tick in its pair of sixteenths */
            if (w >= GEN_TICKS) {
                even++;
                bad += w < 28 || w > 30;
            } else
                bad += w != 0;
            {                                         /* and when it sounds: its tick's time (no GROOVE timing on top) */
                int64_t at = (int64_t)tg_ev[i].t * 256, want = (tg_ev[i].c / GEN_TICKS) * six + (tg_ev[i].c % GEN_TICKS) * tq;
                if ((at - want < -8 * 256 || at - want > tq + 16 * 256) && late++ < 3)
                    printf("  amt %d tick %d at %lld want %lld (samples)\n", amt, tg_ev[i].c, (long long)(at / 256), (long long)(want / 256));
            }
        }
        TG_CHECK(even > 8 && bad == 0 && late == 0);
    }
    gv_blk = 256u;
    printf("ok %s (even sixteenths at tick %d of the pair)\n", tg_cur, sg_swing_tick(1, 60));
}

static void t_groove_budget_skeleton(void)
{
    const style_t *st = &STYLE[ST_HIPHOP];
    const int fam = 2, ent = 60, seed = 4242, K = (st->fam[fam].key[SL_K] & 15) - 1, S = (st->fam[fam].key[SL_S] & 15) - 1;
    int bars = 8, played = 0, want = 0;
    tg_cur = "groove_budget_skeleton";
    if (GEN_NOTE_MAX != 2) {
        printf("skip %s (GEN_NOTE_MAX %d: the 2 build runs it)\n", tg_cur, GEN_NOTE_MAX);
        return;
    }
    TG_CHECK(K != S && !(st->fam[fam].key[SL_K] >> 4) && !(st->fam[fam].key[SL_S] >> 4));
    gv_setup(300, ST_HIPHOP, fam + 1, 1, 0, 3, ent, seed);   /* trap, 2x, 300 BPM */
    gv_start();
    gv_bars(300, bars / 2 + 1);
    for (int b = 0; b < bars; b++) {
        sg_hit_t h[SG_NHIT];
        int n = sg_groove_bar(st, fam, sg_bar_kind(b, 8, st->fam[fam].var), ent, sg_rng((uint16_t)seed, (uint32_t)b, T0), h),
            wk = 0, ws = 0;
        for (int i = 0; i < n; i++) {
            int r = h[i].rat ? h[i].rat : 1;
            wk += h[i].lane == SL_K ? r : 0;
            ws += h[i].lane == SL_S ? r : 0;
            want += r;
        }
        TG_CHECK(count_snd(b * BARQ / 2, (b + 1) * BARQ / 2, K) == wk);
        TG_CHECK(count_snd(b * BARQ / 2, (b + 1) * BARQ / 2, S) == ws);
    }
    played = 0;
    for (int i = 0; i < tg_nev; i++)
        played += tg_ev[i].kind == E_DRUM && tg_ev[i].trk == T0 && tg_ev[i].c < bars * BARQ / 2;
    TG_CHECK(played < want && tg_S.gen_n_drop > 0 && tg_S.gen_disp[T0] > 0);
    printf("ok %s (%d of %d hits, %u refused, none K or S)\n", tg_cur, played, want, tg_S.gen_n_drop);
}

static void t_groove_ks_spent(void)
{
    const style_t *st = &STYLE[ST_HIPHOP];
    const int fam = 2, ent = 60, seed = 4242, K = (st->fam[fam].key[SL_K] & 15) - 1, S = (st->fam[fam].key[SL_S] & 15) - 1;
    int bars = 8, others = 0, wk = 0, ws = 0;
    tg_cur = "groove_ks_spent";
    TG_CHECK(K != S && !(st->fam[fam].key[SL_K] >> 4) && !(st->fam[fam].key[SL_S] >> 4));
    gv_setup(300, ST_HIPHOP, fam + 1, 1, 0, 3, ent, seed);   /* trap, 2x, 300 BPM */
    seq_host_ks_refused = 0;
    gv_spent = 1;
    gv_start();
    gv_bars(300, bars / 2 + 1);
    gv_spent = 0;
    for (int b = 0; b < bars; b++) {
        sg_hit_t h[SG_NHIT];
        int n = sg_groove_bar(st, fam, sg_bar_kind(b, 8, st->fam[fam].var), ent, sg_rng((uint16_t)seed, (uint32_t)b, T0), h),
            bk = 0, bs = 0;
        for (int i = 0; i < n; i++) {
            int r = h[i].rat ? h[i].rat : 1;
            bk += h[i].lane == SL_K ? r : 0;
            bs += h[i].lane == SL_S ? r : 0;
        }
        TG_CHECK(count_snd(b * BARQ / 2, (b + 1) * BARQ / 2, K) == bk);
        TG_CHECK(count_snd(b * BARQ / 2, (b + 1) * BARQ / 2, S) == bs);
        wk += bk;
        ws += bs;
    }
    for (int i = 0; i < tg_nev; i++)                  /* (from the start's own pass on: its block is not spent) */
        others += tg_ev[i].kind == E_DRUM && tg_ev[i].trk == T0 && tg_ev[i].c > 0 && tg_ev[i].c < bars * BARQ / 2 &&
                  tg_ev[i].a != K && tg_ev[i].a != S;
    TG_CHECK(seq_host_ks_refused == 0 && others == 0 && tg_S.gen_n_drop > 0 && wk > 8 && ws > 8);
    printf("ok %s (%d K, %d S played, %u others refused)\n", tg_cur, wk, ws, tg_S.gen_n_drop);
}

static void t_groove_ghost_in_mute(void)
{
    tg_cur = "groove_ghost_in_mute";
    gv_setup(124, ST_HOUSE, 1, 1, 1, 2, 30, 77);
    tg_P.scene[0].used = 1;
    tg_P.scene[0].mute = 1;                           /* (track 1 muted in the scene: the start reads it) */
    tg_S.mute = 1;
    gv_start();
    gv_bars(124, 2);
    TG_CHECK(tg_S.mute == 1);
    TG_CHECK(tg_count(E_DRUM, T0) == 0 && tg_count(E_GHOST, T0) > 16);
    printf("ok %s (%d ghosts)\n", tg_cur, tg_count(E_GHOST, T0));
}

/* machine scenes: scene sc's track 1 a Groove (style, pin 0), the other tracks off */
static void gv_mach(int sc, int sty, int ent, int seed)
{
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.sc[sc].used = 1;
    tg_P.mach.sc[sc].style = (uint8_t)sty;
    tg_P.mach.sc[sc].fam = 0;
    tg_P.scene[sc].used = 1;
    for (int t = 0; t < MACH_NTRK; t++) {
        tg_P.mach.sc[sc].trk[t].pl = (uint8_t)(t == T0 ? PL_GROOVE : PL_OFF);
        tg_P.mach.sc[sc].trk[t].entropy = (uint8_t)ent;
        tg_P.mach.sc[sc].trk[t].speed = MACH_SPEED_DEF;
        tg_P.mach.sc[sc].trk[t].seed = (uint16_t)(seed + t);
    }
}
static void t_groove_scene_reset(void)
{
    static gvh_t a[600], b[600];
    int na, nb;
    tg_cur = "groove_scene_reset";
    gv_setup(124, ST_TECHNO, 0, 1, 1, 2, 0, 0);       /* (the record: a compose scene's; the machine scenes ride over it) */
    gv_mach(0, ST_HOUSE, 50, 1111);
    gv_mach(1, ST_HOUSE, 50, 2222);
    gv_start();
    gv_bars(124, 2);
    na = hits_in(0, 2 * BARQ, a, 600);
    gv_bars(124, 1);                                  /* (bar 3: the cue lands at its end) */
    seq_cue_scene(&tg_S, 1, 0);
    gv_bars(124, 2);
    TG_CHECK(tg_S.scene == 1);
    seq_cue_scene(&tg_S, 0, 0);
    gv_bars(124, 2);
    TG_CHECK(tg_S.scene == 0 && tg_S.sc_bar <= 1);
    {
        int from = 0;
        for (int i = 0; i < tg_nev; i++)              /* scene 1 again: its line is the last E_SCENE */
            if (tg_ev[i].kind == E_SCENE && tg_ev[i].a == 0)
                from = (int)((tg_S.step_tick - 1u) & ~15u) - 16 * tg_S.sc_bar;
        gv_bars(124, 1);
        nb = hits_in(from * GEN_TICKS, from * GEN_TICKS + 2 * BARQ, b, 600);
        TG_CHECK(from > 0 && na == nb && na > 20);
        for (int i = 0; i < na; i++)
            TG_CHECK(a[i].tk + from * GEN_TICKS == b[i].tk && a[i].snd == b[i].snd && a[i].vel == b[i].vel);
    }
    printf("ok %s\n", tg_cur);
}

static void t_groove_family_post(void)
{
    const style_t *st = &STYLE[ST_HIPHOP];
    int trap = (st->fam[2].key[SL_K] & 15) - 1, bb = (st->fam[0].key[SL_K] & 15) - 1;
    uint32_t p0, p1;
    tg_cur = "groove_family_post";
    TG_CHECK(trap != bb && (st->fam[1].key[SL_K] & 15) - 1 == bb);   /* (trap's kick key 6; boom bap's and break's 1) */
    gv_setup(135, ST_HOUSE, 0, 1, 0, 2, 0, 0);
    gv_mach(0, ST_HIPHOP, 30, 3333);
    gv_start();
    gv_bars(135, 1);
    p0 = tg_S.grv_post;
    TG_CHECK((p0 & 0xFFFFu) == (3u << 8 | 1u) && p0 >> 16 == 1u);   /* (trap: family 3, scene 1, the first post) */
    TG_CHECK(count_snd(0, BARQ, trap) > 0 && count_snd(0, BARQ, bb) == 0);
    tg_S.bpm = 90.0f;                                 /* mid-phrase: the phrase keeps trap */
    while ((int)(tg_S.gt[T0].s * GEN_TICKS + tg_S.gt[T0].k) < 8 * BARQ - GEN_TICKS - 2)
        gv_blocks(64);
    TG_CHECK(tg_S.grv_post == p0);                    /* (until step 16 of bar 8) */
    gv_blocks(gv_six(90));
    p1 = tg_S.grv_post;
    TG_CHECK(p1 >> 16 == 2u && ((p1 >> 8 & 0xFFu) == 1u || (p1 >> 8 & 0xFFu) == 2u) && (p1 & 0xFFu) == 1u);
    gv_bars(90, 2);
    TG_CHECK(count_snd(BARQ, 8 * BARQ, trap) > 0 && count_snd(BARQ, 8 * BARQ, bb) == 0);
    TG_CHECK(count_snd(8 * BARQ, 9 * BARQ, trap) == 0 && count_snd(8 * BARQ, 9 * BARQ, bb) > 0);
    TG_CHECK(tg_S.grv_post == p1);                    /* (no second post: the family is the one posted) */
    printf("ok %s (post %08x then %08x)\n", tg_cur, p0, p1);
}

/* S16 at entropy 100 (house, auto at 124 BPM: its four families in the band; fill every 8: an 8-bar phrase): a seed whose
 * section changes at a known phrase p. The bar before the line drops its kicks (STF_DROP), the line's step 1 has the crash
 * (STF_CRASH), the post a step before it carries the new phrase's family; a phrase line with no section change keeps its
 * kicks; played again from the top, every hit the same */
static void t_groove_sections(void)
{
    static gvh_t a[6000], b[6000];
    const style_t *st = &STYLE[ST_HOUSE];
    int seed = -1, p = 0, q = 0, na, nb;
    tg_cur = "groove_sections";
    for (int sd = 1; sd < 4000 && seed < 0; sd++)     /* p: a change of section and of family; q < p: no change */
        for (int ph = 2; ph <= 3 && seed < 0; ph++) {
            int s0 = sg_section((uint16_t)sd, 100, (uint32_t)ph - 1u), s1 = sg_section((uint16_t)sd, 100, (uint32_t)ph);
            int f0 = sg_phrase_family(st, 0, (uint16_t)sd, 124, 100, (uint32_t)ph - 1u);
            int f1 = sg_phrase_family(st, 0, (uint16_t)sd, 124, 100, (uint32_t)ph);
            if (s0 != s1 && f0 != f1 && sg_section((uint16_t)sd, 100, 0) == sg_section((uint16_t)sd, 100, 1)) {
                seed = sd;
                p = ph;
                q = 1;
            }
        }
    TG_CHECK(seed > 0 && (st->fam[0].flags & STF_DROP) && (st->fam[0].flags & STF_CRASH));
    for (int pass = 0; pass < 2; pass++) {
        uint32_t want;
        int f1 = sg_phrase_family(st, 0, (uint16_t)seed, 124, 100, (uint32_t)p);
        gv_setup(124, ST_TECHNO, 0, 1, 1, 2, 0, 0);
        gv_mach(0, ST_HOUSE, 100, seed);
        gv_start();
        while ((int)(tg_S.gt[T0].s * GEN_TICKS + tg_S.gt[T0].k) < 8 * p * BARQ - GEN_TICKS - 2)
            gv_blocks(64);
        want = tg_S.grv_post;
        gv_blocks(gv_six(124));
        TG_CHECK(tg_S.grv_post != want && (tg_S.grv_post >> 8 & 0xFFu) == (unsigned)f1 + 1u);   /* (a step before the line) */
        gv_bars(124, 8 + 1);
        TG_CHECK(count_snd((8 * p - 1) * BARQ, 8 * p * BARQ, 0) == 0);              /* the bar before: no kick */
        TG_CHECK(count_snd((8 * q - 1) * BARQ, 8 * q * BARQ, 0) > 0);               /* no change: its kicks */
        TG_CHECK(count_snd(8 * p * BARQ, 8 * p * BARQ + 1, GRV_CRASH_KEY - 1) == 1);   /* the crash on step 1 */
        TG_CHECK(count_snd(8 * p * BARQ, (8 * p + 1) * BARQ, 0) > 0);
        if (!pass)
            na = hits_in(0, (8 * p + 8) * BARQ, a, 6000);
        else {
            nb = hits_in(0, (8 * p + 8) * BARQ, b, 6000);
            TG_CHECK(na == nb && na > 100 && !memcmp(a, b, sizeof a[0] * (size_t)na));   /* the replay: the same */
        }
    }
    printf("ok %s (seed %d: section and family change at phrase %d)\n", tg_cur, seed, p);
}

/* review minor 1: a machine scene's Groove on track 2 (a kit) plays the scene's family, from track 1's seed and speed (the
 * triple the sounds follow): hip hop at 135 BPM with track 1 at 1/2x (Stars there: its speed range) is 67, boom bap's or
 * break's band (their kick: key 1), though track 2's own speed (1x) would give trap's (key 6) */
static void t_groove_track2(void)
{
    const style_t *st = &STYLE[ST_HIPHOP];
    int n1 = 0, n6 = 0;
    tg_cur = "groove_track2";
    gv_setup(135, ST_HOUSE, 0, 1, 0, 2, 0, 0);
    tg_par[1][TP_ENGINE] = EG_DRUMLINE;
    gv_mach(0, ST_HIPHOP, 0, 500);
    tg_P.mach.sc[0].trk[0].pl = PL_STARS;
    tg_P.mach.sc[0].trk[0].speed = 1;
    tg_P.mach.sc[0].trk[1].pl = PL_GROOVE;
    TG_CHECK(sg_phrase_family(st, 0, 500, 135 * 2 / 4, 0, 0) <= 1 && sg_phrase_family(st, 0, 500, 135, 0, 0) == 2);
    gv_start();
    gv_bars(135, 2);
    for (int i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_DRUM && tg_ev[i].trk == 1) {
            n1 += tg_ev[i].a == 0;
            n6 += tg_ev[i].a == 5;
        }
    TG_CHECK(n1 >= 4 && n6 == 0);
    printf("ok %s\n", tg_cur);
}

/* review minor 3: a key sounds once a tick. Trance's classic layers its clap on key 2 (S = keys 5 and 2) and plays P2 on key
 * 2 too: where both fall on one step the table has key 2 twice; the Groove plays it once */
static void t_groove_key_once(void)
{
    const style_t *st = &STYLE[ST_TRANCE];
    int both = 0, dup = 0;
    tg_cur = "groove_key_once";
    TG_CHECK((st->fam[1].key[SL_S] >> 4) == 2 && (st->fam[1].key[SL_P2] & 15) == 2);
    for (int k = 0; k < 3; k++)
        for (int s = 0; s < 16; s++)
            both += style_cell(st, 1, k, SL_S, s) && style_cell(st, 1, k, SL_P2, s);
    gv_setup(138, ST_TRANCE, 2, 0, 1, 2, 50, 7);
    gv_start();
    gv_bars(138, 8);
    for (int i = 0; i < tg_nev; i++)
        for (int j = i + 1; j < tg_nev && tg_ev[j].t <= tg_ev[i].t + 4096u; j++)
            dup += tg_ev[i].kind == E_DRUM && tg_ev[j].kind == E_DRUM && tg_ev[i].trk == T0 && tg_ev[j].trk == T0 &&
                   tg_ev[i].c == tg_ev[j].c && tg_ev[i].a == tg_ev[j].a;
    TG_CHECK(both > 0 && dup == 0);
    printf("ok %s (%d steps with S and P2 both on key 2)\n", tg_cur, both);
}

static double now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
static void t_groove_cpu(void)
{
    enum { N = 20000 };
    static double d[N];
    double t0, bar = 0, call = 0, due = 0, worst;
    uint32_t base;
    volatile int sink = 0;
    tg_cur = "groove_cpu";
    gv_setup(124, ST_HIPHOP, 3, 1, 1, 3, 100, 99);    /* trap at 2x, entropy 100: the most ornaments and draws */
    gv_mach(0, ST_HIPHOP, 100, 99);
    gv_start();
    gv_bars(124, 1);
    tg_S.mute = 1;                                    /* (ghosts: no budget in the way of the timing) */
    for (int i = 0; i < N; i++) {
        t0 = now_ns();
        grv_bar(&tg_S, T0, (uint32_t)i);
        d[i] = now_ns() - t0;
        bar += d[i];
    }
    for (int i = 1; i < N; i++)                       /* (sorted: the 99.9th percentile, the host's own interruptions aside) */
        for (int j = i; j > 0 && d[j - 1] > d[j]; j--) {
            double x = d[j];
            d[j] = d[j - 1];
            d[j - 1] = x;
        }
    worst = d[N - N / 1000];
    base = (tg_S.step_tick - 1u) & ~15u;              /* (the bar playing: every call a step of it, a bar built each 8) */
    for (int i = 0; i < N; i++) {
        tg_S.gt[T0].s = base + (uint32_t)(i & 15);
        tg_S.gt[T0].k = 0;
        t0 = now_ns();
        grv_call(&tg_S, T0, &gv_sink);
        call += now_ns() - t0;
        tg_nev = 0;
    }
    t0 = now_ns();
    for (int i = 0; i < N; i++)
        sink += grv_due(&tg_S, T0, (uint32_t)i);
    due = now_ns() - t0;
    printf("ok %s (host -O2: a bar's build %.0f ns mean, %.0f at 99.9 %%; a step's call %.0f ns; a tick's due test %.1f ns)\n",
           tg_cur, bar / N, worst, call / N, due / N);
}

#if SIG_BUILT
/* every drum with the Groove's tick (track 1's cursor: the pack's hits are its), the track it sounds on */
static void sg_drum(void *x, int trk, int sound, int vel, int pitch, int sh, int lg)
{
    (void)x, (void)pitch, (void)sh, (void)lg;
    tg_log(E_DRUM, trk, sound, vel, (int)(tg_S.gt[T0].s * GEN_TICKS + tg_S.gt[T0].k), 0);
}
typedef struct { int tk, trk, snd, vel; } sgh_t;
static int sgh_cmp(const void *a, const void *b)
{
    const sgh_t *x = a, *y = b;
    return x->tk != y->tk ? x->tk - y->tk : x->trk != y->trk ? x->trk - y->trk : x->snd != y->snd ? x->snd - y->snd
                                                                                                    : x->vel - y->vel;
}
/* a run: machine scene 1, style sty, family fam pinned, entropy ent, at bpm, 16 bars (a fill every 4); SIGNATURE on/off,
 * track 5 as mode says (0 the pack's kit, 1 another kit, 2 a synth), muted (m5); the drums (kind) sorted into out */
static int sg_run(int sty, int fam, int ent, int bpm, int sig, int mode, int m5, int kind, sgh_t *out, int cap)
{
    static seq_sink_t sk;
    int n = 0;
    gv_setup(bpm, ST_HOUSE, 0, 0, 1, 2, 0, 0);       /* (the record: its fill every 4 and crash; the scene rides over it) */
    gv_mach(0, sty, ent, 4321 + 17 * sty + fam);
    tg_P.mach.sc[0].fam = (uint8_t)(fam + 1);
    tg_P.mach.flags = (uint8_t)(sig ? MACH_F_SIG : 0);
    tg_par[MACH_SIG_TRK][TP_ENGINE] = (uint8_t)(mode == 2 ? EG_KNIT : EG_DRUMLINE);
    tg_par[MACH_SIG_TRK][TP_DRUM(0, DP_MODEL)] = (uint8_t)(mode ? 1 : MACH_SIG_M0);
    if (m5) {
        tg_P.scene[0].mute = 1u << MACH_SIG_TRK;
        tg_S.mute = 1u << MACH_SIG_TRK;
    }
    sk = tg_sink;
    sk.drum = sg_drum;
    gv_sink = sk;                                    /* (gv_blocks and gv_start keep it: their drum is set) */
    seq_start(&tg_S, 1);
    seq_advance(&tg_S, 0, &gv_sink);
    gv_bars(bpm, 16);
    for (int i = 0; i < tg_nev && n < cap; i++)
        if (tg_ev[i].kind == kind && (tg_ev[i].trk == T0 || tg_ev[i].trk == MACH_SIG_TRK))
            out[n++] = (sgh_t){tg_ev[i].c, tg_ev[i].trk, tg_ev[i].a, tg_ev[i].b};
    qsort(out, (size_t)n, sizeof *out, sgh_cmp);
    gv_sink.drum = 0;
    return n;
}
static void t_groove_sig_split(void)
{
    static sgh_t off[4000], on[4000], want[4000];
    int runs = 0, total = 0, pack = 0, fams = 0;
    tg_cur = "groove_sig_split";
    for (int sty = 0; sty < NSTYLE; sty++)
        for (int fam = 0; fam < STYLE[sty].nfam; fam++) {
            const sty_fam_t *f = &STYLE[sty].fam[fam];
            const uint8_t *map = STYLE_SIG[sty][fam];
            int bpm = (f->bpm_lo + f->bpm_hi) / 2, mapped = 0;
            fams++;
            for (int e = 0; e < 2; e++) {
                int ent = e ? 100 : 0, no = sg_run(sty, fam, ent, bpm, 0, 0, 0, E_DRUM, off, 4000), nw = 0, nn, ok = 1;
                TG_CHECK(no > 0 && no < 4000);
                for (int i = 0; i < no; i++) {                /* (off's hits, each where SIGNATURE sends it) */
                    sgh_t h = off[i];
                    int bar = h.tk / BARQ, k = sg_bar_kind(bar, 4, f->var);
                    TG_CHECK(h.trk == T0);
                    for (int l = 0; l < 2; l++)
                        if (map[l] && h.snd == (f->key[SL_P1 + l] & 15) - 1 && !(k == SB_FILL && f->fill_key[l])) {
                            h.trk = MACH_SIG_TRK;
                            h.snd = map[l] - 1;
                            mapped++;
                            break;
                        }
                    want[nw++] = h;
                }
                qsort(want, (size_t)nw, sizeof *want, sgh_cmp);
                nn = sg_run(sty, fam, ent, bpm, 1, 0, 0, E_DRUM, on, 4000);
                ok = nn == nw;
                for (int i = 0; ok && i < nw; i++)
                    ok = !sgh_cmp(&on[i], &want[i]);
                if (!ok)
                    printf("  sig split: style %d family %d entropy %d: on %d hits, want %d\n", sty, fam, ent, nn, nw);
                TG_CHECK(ok);
                for (int i = 0; i < nn; i++)
                    pack += on[i].trk == MACH_SIG_TRK;
                total += no;
                runs++;
                for (int mode = 1; mode <= 2; mode++) {       /* the flag on, track 5 not the pack's kit: as off */
                    int nx = sg_run(sty, fam, ent, bpm, 1, mode, 0, E_DRUM, on, 4000);
                    ok = nx == no;
                    for (int i = 0; ok && i < no; i++)
                        ok = !sgh_cmp(&on[i], &off[i]);
                    TG_CHECK(ok);
                }
                if (mapped) {                                /* track 5 muted: its hits ghosts, track 1's as on */
                    int t1 = 0, g5 = 0, nm = sg_run(sty, fam, ent, bpm, 1, 0, 1, E_DRUM, on, 4000);
                    for (int i = 0; i < nw; i++)
                        t1 += want[i].trk == T0;
                    TG_CHECK(nm == t1);
                    for (int i = 0; i < nm; i++)
                        TG_CHECK(on[i].trk == T0);
                    for (int i = 0; i < tg_nev; i++)
                        g5 += tg_ev[i].kind == E_GHOST && tg_ev[i].trk == MACH_SIG_TRK;
                    TG_CHECK(g5 > 0);
                }
            }
            if (!(map[0] || map[1]))
                TG_CHECK(!mapped);
        }
    printf("ok %s (%d families, %d runs: %d hits, %d of them the pack's on track 5)\n", tg_cur, fams, runs, total, pack);
}
/* a pack lane's hit (grv_hit to track 5) at the block's note budget, track 5's mute and track 1's apart (sig SIG1 fix 1,
 * review M4): track 5 muted, track 1 not, the budget spent: the hit is track 5's ghost (its mute, not track 1's: the
 * pre-check is skipped as for any muted track); track 1 muted, track 5 not, the budget short of the K and S strokes due:
 * refused (track 5 plays: the pre-check holds). A Euclid player on track 5: the routed hit still counts against
 * GEN_NOTE_MAX (track 1's Groove's, not the Euclid's exemption: review M3) */
static void t_groove_sig_budget(void)
{
    gen_grv_t *v;
    const sty_fam_t *f;
    uint32_t tq;
    int st, off = 0, d = 0, span, g5 = 0, n0, key;
    uint16_t done, drop;
    tg_cur = "groove_sig_budget";
    gv_setup(120, ST_HOUSE, 0, 0, 1, 2, 0, 0);
    gv_mach(0, ST_TECHNO, 100, 777);
    tg_P.mach.flags = MACH_F_SIG;
    tg_par[MACH_SIG_TRK][TP_ENGINE] = EG_DRUMLINE;
    tg_par[MACH_SIG_TRK][TP_DRUM(0, DP_MODEL)] = MACH_SIG_M0;
    gv_sink = tg_sink;
    gv_sink.drum = sg_drum;
    seq_start(&tg_S, 1);
    seq_advance(&tg_S, 0, &gv_sink);
    gv_bars(120, 2);
    TG_CHECK(sig_on(&tg_S));
    v = &tg_S.gen[T0].grv;
    f = &STYLE[v->sty].fam[v->fam];
    tq = gen_tq(&tg_S);
    span = tq ? (int)(GRV_BLOCK_Q8 / tq) : v->tps;
    for (st = 0; st < 16 && d < 1; st++)              /* (an offset with K and S strokes due within the block) */
        for (off = 0; off < (int)v->tps && (d = grv_ks_due(v, f, st, off, span)) < 1; off++)
            ;
    st--;
    TG_CHECK(d >= 1 && d < GEN_NOTE_MAX);
    key = 8;
    /* track 5 muted, track 1 not, the budget spent: a ghost of track 5 */
    tg_nev = 0;
    tg_S.mute = 1u << MACH_SIG_TRK;
    tg_S.gen_n = GEN_NOTE_MAX;
    done = 0;
    grv_hit(&tg_S, T0, MACH_SIG_TRK, key, 90, 0, st, off, &done, &gv_sink);
    for (int i = 0; i < tg_nev; i++)
        g5 += tg_ev[i].kind == E_GHOST && tg_ev[i].trk == MACH_SIG_TRK;
    if (g5 != 1)
        printf("  sig budget: track 5 muted at the budget: %d ghosts, want 1\n", g5);
    TG_CHECK(g5 == 1);
    /* track 1 muted, track 5 not, room for the K and S strokes only: refused */
    tg_S.mute = 1u << T0;
    tg_S.gen_n = (uint32_t)(GEN_NOTE_MAX - d);
    drop = tg_S.gen_n_drop;
    done = 0;
    grv_hit(&tg_S, T0, MACH_SIG_TRK, key, 90, 0, st, off, &done, &gv_sink);
    if (tg_S.gen_n != (uint32_t)(GEN_NOTE_MAX - d) || tg_S.gen_n_drop != drop + 1)
        printf("  sig budget: track 1 muted at the edge: gen_n %u (want %d), drops +%d (want 1)\n", (unsigned)tg_S.gen_n,
               GEN_NOTE_MAX - d, tg_S.gen_n_drop - drop);
    TG_CHECK(tg_S.gen_n == (uint32_t)(GEN_NOTE_MAX - d) && tg_S.gen_n_drop == drop + 1);
    /* a Euclid player on track 5: the routed hit counted against the budget */
    tg_S.mute = 0;
    tg_par[MACH_SIG_TRK][TP_PLAYER] = PL_EUCLID;
    TG_CHECK(plp_is_euclid(gen_eff(&tg_S, MACH_SIG_TRK)));
    n0 = 0;
    tg_S.gen_n = (uint32_t)n0;
    done = 0;
    grv_hit(&tg_S, T0, MACH_SIG_TRK, key, 90, 0, st, off, &done, &gv_sink);
    if (tg_S.gen_n != (uint32_t)n0 + 1u)
        printf("  sig budget: Euclid on track 5: gen_n %u after the hit, want %d\n", (unsigned)tg_S.gen_n, n0 + 1);
    TG_CHECK(tg_S.gen_n == (uint32_t)n0 + 1u);
    tg_par[MACH_SIG_TRK][TP_PLAYER] = PL_OFF;
    tg_S.mute = 0;
    gv_sink.drum = 0;
    printf("ok %s (K and S due at step %d, tick %d: %d)\n", tg_cur, st + 1, off, d);
}
#endif

int main(void)
{
#ifdef GV_RED
    GEN_ENG[PL_GROOVE - PL_STARS] = (gen_eng_t){gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0};
#endif
    t_groove_bar_hits();
    t_groove_half_double();
    t_groove_fill_bar();
    t_groove_swing();
    t_groove_budget_skeleton();
    t_groove_ks_spent();
    t_groove_ghost_in_mute();
    t_groove_scene_reset();
    t_groove_family_post();
    t_groove_sections();
    t_groove_track2();
    t_groove_key_once();
    t_groove_cpu();
#if SIG_BUILT
    t_groove_sig_split();
    t_groove_sig_budget();
#endif
    printf("gen_groove_play: all ok (GEN_NOTE_MAX %d)\n", GEN_NOTE_MAX);
    return 0;
}
#endif
