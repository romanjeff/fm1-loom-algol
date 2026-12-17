/* SPDX-License-Identifier: GPL-3.0-only */
/* Song machine Task 17: the pictures' view of the players (seq.c seq_sg_view). The main loop draws the Groove, Bass and Chords
 * pictures (machpages.c pic_groove, pic_bass, pic_chords) and HOME page 1's chord from one consistent copy of the words the
 * sequencer keeps (the interrupt's): the copy read twice with a compiler barrier before each read, equal or tried again, at
 * most four times, else none (the last frame stays). Its fields against the words they come from.
 *   t_view_none       no view before the players have built a bar, for a track with another player, out of range
 *   t_view_groove     the Groove's bar: each hit in its lane and step, its velocity class and roll strokes; the step, the bar's
 *                     kind, the bar in the fill period; the family's swing (lanes, amount)
 *   t_view_bass       the Bass's bar (notes, lengths and classes), the chord its bar plays (root, quality, degree: bas_chord),
 *                     the next one, the bar in the progression, the chord's word
 *   t_view_chords     the voicing sounding (low to high), its inversion; the chord's name from the Bass's progression; without a
 *                     Bass, the conductor's chord the voicing is of (no numeral); the stab sounding on the player's step
 *   t_view_chords_speed  (fix round 1) at 1/2x and 2x: the step lit and the stab sounding are chd_call's player step
 *                     (ticks from the scene's line over tps), not the track's sixteenth
 *   t_view_conductor  trk -1: the conductor's chord (its notes, root, quality) and track 1's beat
 *   t_view_stopped    stopped: the words kept (the last bar), no step (SGV_NONE), nothing sounding
 *   t_view_torn       the interrupt writing between the two reads each time: none (0) after four tries; once: the second
 *                     try's copy (1) */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
static void sv_snap_hook(void);
#define GEN_SNAP_HOOK() sv_snap_hook()
#include "seq.c"
#include "gen_harness.h"

#if !(MOD_SONG && SONG_LIVE)
int main(void)
{
    printf("gen_sgview: skipped (the song machine is not live in this build)\n");
    return 0;
}
#else
#define KEY 9                         /* A minor */
#define SCALE BS_MINOR
static void (*sv_hook)(void);
static int sv_hooks;
static void sv_snap_hook(void)
{
    sv_hooks++;
    if (sv_hook)
        sv_hook();
}

static int sv_chd_speed;               /* the Chords' SPEED for sv_setup (1..3 = 1/2x, 1x, 2x; 0 the default) */
/* track 1 (index 0) a kit with the Groove, 2 the Bass (when bass), 3 the Chords; A minor, the Bass the conductor's source */
static void sv_setup(int bass, int ent)
{
    gen_t g;
    tg_reset();
    tg_S.bpm = 120.0f;
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    tg_par[0][TP_PLAYER] = PL_GROOVE;
    gen_defaults(&g, GK_GROOVE, 1);
    g.gv.style = ST_HIPHOP;
    g.gv.ent = (uint8_t)ent;
    g.gv.seed = 11;
    TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
    if (bass) {
        tg_par[1][TP_PLAYER] = PL_BASS;
        gen_defaults(&g, GK_BASS, 0);
        g.bs.style = ST_HIPHOP;
        g.bs.fam = 1;
        g.bs.len = 2;                 /* (4 bars) */
        g.bs.ent = 0;
        g.bs.seed = 707;
        TG_CHECK(gen_store(&tg_P, 1, &g) == 0);
    }
    tg_par[2][TP_PLAYER] = PL_CHORDS;
    tg_par[2][TP_OCT] = 2;
    gen_defaults(&g, GK_CHORDS, 0);
    g.ch.style = ST_HIPHOP;
    g.ch.hold = 30;
    g.ch.seed = 77;
    if (sv_chd_speed)
        g.ch.speed = (uint8_t)sv_chd_speed;
    TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
    tg_par[AUX_BRAIN][TP_E1] = (uint8_t)(bass ? 2 : 6);   /* FOLLOW the Bass; without one track 6 (its steps) */
    tg_par[AUX_BRAIN][TP_E2] = KEY;
    tg_par[AUX_BRAIN][TP_E3] = SCALE;
    if (!bass) {                      /* track 6's steps: a note a bar (A), the conductor's chord */
        tg_P.pat[5][0].st[0].note[0] = 45;
        tg_P.pat[5][0].st[0].vel = 100;
        tg_P.pat[5][0].len = 16;
    }
}
static uint32_t sv_six;               /* sixteenths run since the start (sv_start) */
static void sv_start(void)
{
    tg_start();
    sv_six = 0;
}
static void sv_run16(int n)           /* n sixteenths on at 120 BPM (5512.5 samples each), to a tick into the last */
{
    uint32_t to = (sv_six += (uint32_t)n) * 11025u / 2u + 120u;
    if (to > tg_now)
        tg_run_blocks(to - tg_now);
}

static void t_view_none(void)
{
    sg_view_t v;
    tg_cur = "t_view_none";
    sv_setup(1, 0);
    TG_CHECK(seq_sg_view(&tg_S, 0, &v) == 0);   /* (not started: no words) */
    TG_CHECK(seq_sg_view(&tg_S, 1, &v) == 0);
    TG_CHECK(seq_sg_view(&tg_S, 2, &v) == 0);
    sv_start();
    sv_run16(20);
    TG_CHECK(seq_sg_view(&tg_S, 0, &v) == 1);
    TG_CHECK(seq_sg_view(&tg_S, 4, &v) == 0);   /* (track 5: no player) */
    TG_CHECK(seq_sg_view(&tg_S, NTRK, &v) == 0);
    TG_CHECK(seq_sg_view(&tg_S, -2, &v) == 0);
    printf("  ok t_view_none\n");
}

static void t_view_groove(void)
{
    sg_view_t v;
    const gen_grv_t *g = &tg_S.gen[0].grv;
    const sty_fam_t *f;
    int seen[NSL][16] = {{0}}, cells = 0, n = 0;
    tg_cur = "t_view_groove";
    sv_setup(1, 100);
    sv_start();
    sv_run16(16 * 3 + 7);             /* bar 4, step 8 */
    TG_CHECK(seq_sg_view(&tg_S, 0, &v) == 1);
    TG_CHECK(v.pl == PL_GROOVE);
    TG_CHECK(v.step == g->step % 16u);
    TG_CHECK(v.step == 7);
    TG_CHECK(v.bar_kind == g->kind);
    TG_CHECK(v.bars == (g->fill ? g->fill : 8u));
    TG_CHECK(v.bar == g->bar % v.bars);
    TG_CHECK(v.bar == 3);
    TG_CHECK(v.sty == g->sty && v.fam == g->fam);
    f = &STYLE[g->sty].fam[g->fam % STY_NFAM];
    TG_CHECK(v.swl == f->swing_lanes);
    TG_CHECK(v.sw == (g->tps ? (unsigned)g->sw * 256u / g->tps : 0u));
    for (int i = 0; i < g->n; i++) {
        unsigned h = g->hit[i], st = h & 15u, ln = h >> 4 & 7u, vel = h >> 7 & 127u, rl = h >> 14 & 3u;
        if (ln >= NSL)
            continue;
        TG_CHECK((v.cell[ln][st] & 15) == sg_vel_class((int)vel));
        TG_CHECK((v.cell[ln][st] >> 4) == (rl ? rl + 1u : 0u));
        seen[ln][st] = 1;
        n++;
    }
    TG_CHECK(n > 8);
    for (int l = 0; l < NSL; l++)
        for (int s = 0; s < 16; s++) {
            TG_CHECK(!v.cell[l][s] == !seen[l][s]);   /* (a cell lit only by a hit) */
            cells += v.cell[l][s] != 0;
        }
    TG_CHECK(cells > 8);
    sv_run16(3);
    TG_CHECK(seq_sg_view(&tg_S, 0, &v) == 1 && v.step == 10);   /* (it follows the bar) */
    printf("  ok t_view_groove (%d hits)\n", n);
}

static void t_view_bass(void)
{
    sg_view_t v;
    const gen_bas_t *b = &tg_S.gen[1].bas;
    int first, ci, nx;
    tg_cur = "t_view_bass";
    sv_setup(1, 0);
    sv_start();
    for (int bar = 0; bar < 6; bar++) {
        sv_run16(bar ? 16 : 5);       /* step 5 (0-based) of bars 1..6 */
        TG_CHECK(seq_sg_view(&tg_S, 1, &v) == 1);
        TG_CHECK(v.pl == PL_BASS);
        TG_CHECK(v.step == b->step % 16u && v.step == 5);
        TG_CHECK(!memcmp(v.note, b->note, 16) && !memcmp(v.meta, b->meta, 16));
        ci = bas_chord(b, b->bar, &first);
        TG_CHECK(ci >= 0);
        {
            sg_chord_t c = {b->prd[ci], b->prq[ci], b->prb[ci]};
            TG_CHECK(v.chord_root == sg_chord_root(&c, KEY) % 12);
        }
        TG_CHECK(v.chord_q == b->prq[ci] && v.chord_deg == b->prd[ci]);
        TG_CHECK(v.cw == b->cw[ci]);
        nx = (ci + 1) % b->np;
        if (b->np > 1) {
            sg_chord_t c = {b->prd[nx], b->prq[nx], b->prb[nx]};
            TG_CHECK(v.next_root == sg_chord_root(&c, KEY) % 12 && v.next_q == b->prq[nx]);
        } else
            TG_CHECK(v.next_q == SGV_NONE);
        TG_CHECK(v.bars == b->len && v.bar == b->bar % b->len);
        TG_CHECK(v.bar == (unsigned)bar % b->len);
    }
    printf("  ok t_view_bass (%d chords)\n", b->np);
}

static int sv_unpack(uint32_t w, uint8_t *n)
{
    int k = 0;
    for (int i = 0; i < 4; i++)
        if (w >> (8 * i) & 0xFFu)
            n[k++] = (uint8_t)(w >> (8 * i) & 0xFFu);
    return k;
}
static int sv_sounding(const gen_chd_t *c, int st)
{
    if (c->held)
        return 1;
    for (int i = 0; i < 16; i++)
        if ((c->on >> i & 1u) && st >= i && st < i + (c->len[i] & 0x7F))
            return 1;
    return 0;
}
static void t_view_chords(void)
{
    sg_view_t v, w;
    const gen_chd_t *c = &tg_S.gen[2].chd;
    uint8_t nt[4];
    int k, snd = 0, quiet = 0;
    tg_cur = "t_view_chords";
    sv_setup(1, 0);
    sv_start();
    sv_run16(16 + 2);
    for (int i = 0; i < 40; i++, sv_run16(1)) {
        TG_CHECK(seq_sg_view(&tg_S, 2, &v) == 1);
        TG_CHECK(v.pl == PL_CHORDS);
        k = sv_unpack(c->tr && c->tw ? c->tw : c->vw, nt);
        TG_CHECK(v.nn == k && !memcmp(v.notes, nt, (size_t)k));
        TG_CHECK(v.inv == (c->vinv & 3u));
        TG_CHECK(!!(v.flags & SGV_PASS) == !!c->tr);
        TG_CHECK(v.step == (tg_S.gt[2].s & 15u));
        TG_CHECK(!!(v.flags & SGV_SOUND) == sv_sounding(c, v.step));
        snd += !!(v.flags & SGV_SOUND);
        quiet += !(v.flags & SGV_SOUND);
        TG_CHECK(seq_sg_view(&tg_S, 1, &w) == 1);   /* (the chord: the Bass's) */
        TG_CHECK(v.chord_root == w.chord_root && v.chord_q == w.chord_q && v.chord_deg == w.chord_deg);
        TG_CHECK(v.next_root == w.next_root && v.next_q == w.next_q);
    }
    TG_CHECK(snd > 0 && quiet > 0);   /* (hold 30: stabs and gaps) */
    /* without a Bass: the conductor's chord the voicing is of, no numeral, no next */
    sv_setup(0, 0);
    sv_start();
    sv_run16(16 + 2);
    TG_CHECK(seq_sg_view(&tg_S, 2, &v) == 1);
    TG_CHECK(c->cc != 0);
    TG_CHECK(v.chord_root == (c->cc & 0xFFu) % 12u);
    TG_CHECK(v.chord_q == (c->cq ? c->cq - 1u : (unsigned)SQ_MAJ));
    TG_CHECK(v.chord_deg == SGV_NONE && v.next_q == SGV_NONE);
    printf("  ok t_view_chords (%d sounding, %d between)\n", snd, quiet);
}

/* the Chords at 1/2x and 2x: the step the view lights and whether a stab sounds are chd_call's player step (its ticks
 * from the scene's line over its tps), not the track's sixteenth */
static void t_view_chords_speed(void)
{
    static const int SPD[2] = {1, 3};
    for (int k = 0; k < 2; k++) {
        sg_view_t v;
        const gen_chd_t *c = &tg_S.gen[2].chd;
        int snd = 0, quiet = 0, moved = 0, last = -1, odd = 0;
        tg_cur = SPD[k] == 1 ? "t_view_chords_speed 1/2x" : "t_view_chords_speed 2x";
        sv_chd_speed = SPD[k];
        sv_setup(1, 0);
        sv_chd_speed = 0;
        sv_start();
        sv_run16(16 + 1);
        TG_CHECK(c->tps == (SPD[k] == 1 ? 48 : 12));
        for (int i = 0; i < 96; i++) {       /* (each half sixteenth: a tick in, then mid-sixteenth, tick 12 on: 2x's odd steps) */
            uint32_t to = sv_six * 11025u / 2u + (uint32_t)i * 11025u / 4u + 120u;
            int32_t rel;
            int st;
            if (to > tg_now)
                tg_run_blocks(to - tg_now);
            rel = bas_rel(&tg_S, tg_S.gt[2].s * GEN_TICKS + tg_S.gt[2].k);
            st = (int)((uint32_t)rel / c->tps & 15u);   /* (chd_call's st: the step started last) */
            TG_CHECK(rel >= 0);
            if (i & 1)
                TG_CHECK(tg_S.gt[2].k >= GEN_TICKS / 2);
            odd += st & 1;
            TG_CHECK(seq_sg_view(&tg_S, 2, &v) == 1);
            TG_CHECK(v.step == st);
            TG_CHECK(!!(v.flags & SGV_SOUND) == sv_sounding(c, st));
            snd += !!(v.flags & SGV_SOUND);
            quiet += !(v.flags & SGV_SOUND);
            moved += v.step != last;
            last = v.step;
        }
        TG_CHECK(snd > 0 && quiet > 0);
        TG_CHECK(moved >= (SPD[k] == 1 ? 20 : 80));   /* (1/2x: a step every two sixteenths; 2x: two a sixteenth, 16 a bar) */
        TG_CHECK(odd >= (SPD[k] == 1 ? 20 : 40));     /* (the odd player steps seen: 2x's mid-sixteenth ones) */
        printf("  ok %s (%d sounding, %d between, %d odd steps)\n", tg_cur, snd, quiet, odd);
    }
}

static void t_view_conductor(void)
{
    sg_view_t v;
    uint8_t nt[4];
    int k;
    tg_cur = "t_view_conductor";
    sv_setup(1, 0);
    TG_CHECK(seq_sg_view(&tg_S, SGV_CONDUCTOR, &v) == 0);   /* (no chord yet) */
    sv_start();
    sv_run16(16 + 6);
    TG_CHECK(tg_S.brain_chord != 0);
    TG_CHECK(seq_sg_view(&tg_S, SGV_CONDUCTOR, &v) == 1);
    k = sv_unpack(tg_S.brain_chord, nt);
    TG_CHECK(v.nn == k && !memcmp(v.notes, nt, (size_t)k));
    TG_CHECK(v.chord_root == (tg_S.brain_chord & 0xFFu) % 12u);
    TG_CHECK(v.chord_q == (tg_S.brain_q ? tg_S.brain_q - 1u : (unsigned)SQ_MAJ));
    TG_CHECK(v.step == (tg_S.gt[0].s & 15u) && v.step == 6 && v.tick == tg_S.gt[0].k);
    printf("  ok t_view_conductor\n");
}

static void t_view_stopped(void)
{
    sg_view_t v, w;
    tg_cur = "t_view_stopped";
    sv_setup(1, 0);
    sv_start();
    sv_run16(16 + 9);
    TG_CHECK(seq_sg_view(&tg_S, 1, &v) == 1 && v.step == 9);
    tg_stop();
    TG_CHECK(seq_sg_view(&tg_S, 1, &w) == 1);
    TG_CHECK(w.step == SGV_NONE);
    TG_CHECK(!memcmp(w.note, v.note, 16) && w.chord_root == v.chord_root);   /* (the last bar kept) */
    TG_CHECK(seq_sg_view(&tg_S, 2, &w) == 1);
    TG_CHECK(w.step == SGV_NONE && !(w.flags & SGV_SOUND));
    TG_CHECK(seq_sg_view(&tg_S, 0, &w) == 1 && w.step == SGV_NONE);
    printf("  ok t_view_stopped\n");
}

static int sv_flips;
static void sv_flip_always(void) { tg_S.gen[1].bas.note[3] ^= 1u; sv_flips++; }
static void sv_flip_once(void)
{
    if (!sv_flips++)
        tg_S.gen[1].bas.note[3] = 99;
}
static void t_view_torn(void)
{
    sg_view_t v;
    tg_cur = "t_view_torn";
    sv_setup(1, 0);
    sv_start();
    sv_run16(16 + 3);
    sv_flips = sv_hooks = 0;
    sv_hook = sv_flip_always;
    TG_CHECK(seq_sg_view(&tg_S, 1, &v) == 0);   /* (torn every time: none) */
    TG_CHECK(sv_hooks == 4);
    sv_flips = sv_hooks = 0;
    sv_hook = sv_flip_once;
    TG_CHECK(seq_sg_view(&tg_S, 1, &v) == 1);   /* (torn once: the second try's) */
    TG_CHECK(sv_hooks == 2 && v.note[3] == 99);
    sv_hook = 0;
    printf("  ok t_view_torn\n");
}

int main(void)
{
    t_view_none();
    t_view_groove();
    t_view_bass();
    t_view_chords();
    t_view_chords_speed();
    t_view_conductor();
    t_view_stopped();
    t_view_torn();
    printf("gen_sgview: all ok\n");
    return 0;
}
#endif
