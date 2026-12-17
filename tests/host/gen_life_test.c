/* SPDX-License-Identifier: GPL-3.0-only */
/* S7 (stop, mute, scene, panic, external clock), S8 G8 (count-in, record start, continue) and S9 (players, isolation)
 * for the generator. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
static void tg_trace(const seq_t *s, int t, const gtrk_t *g);
#define GEN_TRACE(s, t, g) tg_trace((s), (t), (g))
static void tg_snap_hook(void);
#define GEN_SNAP_HOOK() tg_snap_hook()
#include "seq.c"
#include "gen_harness.h"
#include "gen_ref.h"

static int tg_count_tag(int kind, int trk, uint32_t lo, uint32_t hi)
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == kind && tg_ev[i].trk == trk && tg_ev[i].tag >= lo && tg_ev[i].tag < hi;
    return n;
}
#define TG_KEYS TAG_KEY, (TAG_KEY + 0x100u)
static void tg_fast_sustain(tg_sp_t *p)
{
    tg_spins();
    *p = TG_SP0;
    p->spin = tg_spin_fast;
    p->gate = 100;
    p->poly = 8;
}

/* the direct-key class: held keys survive a change among OFF, EUCLID and STARS, an arp takes them, and a panic (and a
 * stop) lets them go under every one of the three */
static void t_player_class(void)
{
    static const int pls[3] = {PL_OFF, PL_EUCLID, PL_STARS};
    int i;
    tg_cur = "player_class";
    tg_reset();
    seq_key(&tg_S, 0, 60, 1, 100);
    tg_run(10);
    TG_CHECK(tg_count_tag(E_ON, 0, TG_KEYS) == 1);
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_run(10);
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_run(10);
    tg_par[0][TP_PLAYER] = PL_OFF;
    tg_run(10);
    TG_CHECK(tg_count_tag(E_OFF, 0, TG_KEYS) == 0);
    tg_par[0][TP_PLAYER] = PL_ARP;
    tg_run(10);
    TG_CHECK(tg_count_tag(E_OFF, 0, TG_KEYS) == 1);
    for (i = 0; i < 3; i++) {
        tg_reset();
        tg_par[0][TP_PLAYER] = (uint8_t)pls[i];
        seq_key(&tg_S, 0, 60, 1, 100);
        seq_key(&tg_S, 0, 64, 1, 100);
        tg_run(10);
        TG_CHECK(tg_count_tag(E_ON, 0, TG_KEYS) == 2);
        seq_key_all_off(&tg_S, 0);
        tg_run(10);
        TG_CHECK(tg_count_tag(E_OFF, 0, TG_KEYS) == 2);
    }
    tg_reset();                                              /* stop lets held keys go under STARS too */
    tg_par[0][TP_PLAYER] = PL_STARS;
    seq_key(&tg_S, 0, 62, 1, 100);
    tg_start();
    tg_run(TG_L16);
    tg_stop();
    TG_CHECK(tg_count_tag(E_OFF, 0, TG_KEYS) == 1);
    printf("ok %s\n", tg_cur);
}

/* coming into STARS from OFF or EUCLID lets go of anything stale the generator holds (a note it left pending, its sustain flag) */
static void t_enter_stars(void)
{
    static const int from[2] = {PL_OFF, PL_EUCLID};
    int i;
    tg_cur = "enter_stars";
    for (i = 0; i < 2; i++) {
        tg_reset();
        tg_par[0][TP_PLAYER] = (uint8_t)from[i];
        tg_start();
        tg_run(TG_L16);
        add_off(&tg_S, 0, TAG_GEN + 5u, OFF_NOTE, 60, 0x7fffffffu, &tg_sink);   /* a stale generator note, far from due */
        tg_S.gen[0].sus_on = 1;
        TG_CHECK(tg_count_tag(E_OFF, 0, TAG_GEN, TAG_GEN + 0x100u) == 0 && tg_S.t[0].off_mask != 0);
        tg_par[0][TP_PLAYER] = PL_STARS;
        tg_run(1);
        TG_CHECK(tg_count_tag(E_OFF, 0, TAG_GEN, TAG_GEN + 0x100u) == 1);
        TG_CHECK(tg_S.t[0].off_mask == 0 && tg_S.gen[0].sus_on == 0);
    }
    printf("ok %s\n", tg_cur);
}

/* leaving STARS ends its notes at once and no note starts after; coming back starts on a boundary without a reset */
static void t_leave_stars(void)
{
    tg_sp_t p;
    int n_before, i;
    uint32_t ph;
    tg_cur = "leave_stars";
    tg_fast_sustain(&p);
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run(4u * 16u * TG_L16);
    TG_CHECK(tg_S.gen[0].sus_on != 0);
    ph = tg_S.gen[0].st.ph[2];
    tg_par[0][TP_PLAYER] = PL_OFF;
    tg_run(1);
    TG_CHECK(tg_S.gen[0].sus_on == 0 && tg_S.t[0].off_mask == 0 && tg_S.gt[0].next == GEN_NONE && !(tg_S.gen_mask & 1u));
    n_before = tg_count(E_ON, 0);
    tg_run(4u * 16u * TG_L16);
    TG_CHECK(tg_count(E_ON, 0) == n_before);
    TG_CHECK(tg_S.gen[0].st.ph[2] == ph);                    /* idle: the rotation waits */
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_run(8u * TG_L16);
    TG_CHECK(tg_count(E_ON, 0) > n_before && tg_S.gen[0].ready);
    for (i = 0; i < tg_ntick; i++)
        TG_CHECK(tg_tick[i].k < 24);
    printf("ok %s\n", tg_cur);
}

/* a muted track keeps ticking (the same stream of velocities, as notes or as ghosts), sounds nothing, and lets its
 * held notes go; so does a punch mute */
typedef struct { int vel, ghost; } tg_nv_t;
static int tg_notes_and_ghosts(int trk, tg_nv_t *out, int cap)
{
    int i, n = 0;
    for (i = 0; i < tg_nev && n < cap; i++) {
        const tg_ev_t *e = &tg_ev[i];
        if (e->trk != trk)
            continue;
        if (e->kind == E_ON && GEN_IS_TAG(e->tag)) {
            out[n].vel = e->b;
            out[n++].ghost = 0;
        } else if (e->kind == E_GHOST) {
            out[n].vel = e->b;
            out[n++].ghost = 1;
        }
    }
    return n;
}
static int tg_mute_run(int how, tg_nv_t *out, int cap, int *ons_in, int *ghosts_in)
{
    tg_sp_t p;
    int a, b, i;
    tg_fast_sustain(&p);
    p.poly = 4;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(16u * TG_L16);
    if (how == 1)
        tg_S.mute |= 1u;
    if (how == 2)
        seq_punch_key(&tg_S, PX_MEL + PX_MUTE, 1, -1);
    a = tg_nev;
    tg_run_blocks(TG_L16);                                           /* a sixteenth later every held note has gone */
    if (how)
        TG_CHECK(tg_S.gen[0].sus_on == 0);
    tg_run_blocks(31u * TG_L16);
    b = tg_nev;
    if (how == 1)
        tg_S.mute &= (uint16_t)~1u;
    if (how == 2)
        seq_punch_key(&tg_S, PX_MEL + PX_MUTE, 0, -1);
    tg_run_blocks(16u * TG_L16);
    *ons_in = *ghosts_in = 0;
    for (i = a; i < b; i++) {
        *ons_in += tg_ev[i].kind == E_ON && tg_ev[i].trk == 0 && GEN_IS_TAG(tg_ev[i].tag);
        *ghosts_in += tg_ev[i].kind == E_GHOST && tg_ev[i].trk == 0;
    }
    return tg_notes_and_ghosts(0, out, cap);
}
static void t_mute(void)
{
    static tg_nv_t va[4000], vb[4000], vc[4000];
    int na, nb, nc, i, ons, gh;
    tg_cur = "mute";
    na = tg_mute_run(0, va, 4000, &ons, &gh);
    TG_CHECK(na >= 100 && ons > 20 && gh == 0);              /* unmuted: notes in the window, no ghost */
    nb = tg_mute_run(1, vb, 4000, &ons, &gh);
    TG_CHECK(ons == 0 && gh > 10);
    nc = tg_mute_run(2, vc, 4000, &ons, &gh);
    TG_CHECK(ons == 0 && gh > 10);
    TG_CHECK(na == nb && na == nc);
    for (i = 0; i < na; i++)
        TG_CHECK(va[i].vel == vb[i].vel && va[i].vel == vc[i].vel);   /* the rotation never stopped */
    printf("ok %s (%d events, %d of them ghosts while muted)\n", tg_cur, na, gh);
}

/* a scene switch: the new pattern's groove amount is heard (from the next sixteenth or two), the ticks stay in order
 * and none is lost, the rotation is not reset; a scene whose mutes include the track silences it */
static void t_scene(void)
{
    static int64_t due[20000];
    tg_sp_t p;
    int i, n0, seen = 0, first_v0 = -1, first_v1 = -1;
    tg_cur = "scene";
    tg_spins();
    p = TG_SP0;
    p.spin = tg_spin_mid;
    p.gate = 40;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_S.groove_type = GR_SWING;
    tg_P.pat[0][1].groove = 99;
    tg_P.scene[1].used = 1;
    tg_P.scene[1].pat[0] = 1;
    tg_P.scene[2].used = 1;
    tg_P.scene[2].mute = 1u;
    tg_start();
    tg_run(2u * 16u * TG_L16);
    n0 = tg_ntick;
    seq_set_scene(&tg_S, 1);
    tg_run(3u * 16u * TG_L16);
    TG_CHECK(tg_S.scene == 1 && tg_S.ppat[0] == 1);
    for (i = 0; i < tg_ntick; i++) {
        const tg_tick_t *e = &tg_tick[i];
        due[i] = (int64_t)e->now * 256 + e->next;
        TG_CHECK((int64_t)e->s * 24 + e->k == i);
        if (i < n0)
            TG_CHECK(e->v0 == 0 && e->v1 == 0);
        if (i >= n0 && e->v1 != 0 && first_v1 < 0)
            first_v1 = i;
        if (i >= n0 && e->v0 != 0 && first_v0 < 0)
            first_v0 = i;
        seen += i >= n0 && e->v1 != 0;
    }
    /* the new amount enters the schedule (v1) at the next latch or the one after (swing is zero on even sixteenths),
     * and is the cursor's own offset (v0) one sixteenth after that: it ramps in, it never jumps */
    TG_CHECK(first_v1 > n0 && first_v1 - n0 <= 24 * 2 + 8 && first_v0 > first_v1 && first_v0 - n0 <= 24 * 3 + 8 && seen > 24);
    TG_CHECK(tg_S.gen[0].st.ph[2] == (uint32_t)tg_S.gen[0].cfg.rate[2] * (uint32_t)tg_ticks_of(0));   /* no reset */
    for (i = 1; i < tg_ntick; i++)
        TG_CHECK(due[i] > due[i - 1]);
    n0 = tg_count(E_ON, 0);
    seq_set_scene(&tg_S, 2);                                 /* scene 2 mutes T1 (and plays pattern 1 again) */
    tg_run(2u * 16u * TG_L16);
    TG_CHECK(tg_S.scene == 2 && (tg_S.mute & 1u) && tg_S.gen[0].sus_on == 0);
    TG_CHECK(tg_count(E_ON, 0) == n0 && tg_count(E_GHOST, 0) > 0);
    printf("ok %s\n", tg_cur);
}

/* a panic ends the generator's notes (held and timed), and the generator plays on. This drives the live sink straight
 * through tg_run, so it covers the path without look-ahead only; the look-ahead path is gen_la_panic_test. A plain
 * all-keys-off (selecting another track, owner decision N16) leaves the generator's notes sounding. */
static void t_panic(void)
{
    tg_sp_t p;
    int held = 0, b, before_off, before_on;
    tg_cur = "panic";
    tg_fast_sustain(&p);
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run(8u * TG_L16);
    TG_CHECK(tg_S.gen[0].sus_on != 0);
    for (b = 0; b < 8; b++)
        held += tg_S.gen[0].sus_on >> b & 1;
    before_off = tg_count(E_OFF, 0);
    before_on = tg_count(E_ON, 0);
    seq_key_all_off(&tg_S, 0);                               /* N16: not a panic, the pad sounds on */
    tg_run(2);
    TG_CHECK(tg_count_tag(E_OFF, 0, TAG_GEN, TAG_GEN + 0x100u) == 0 || tg_S.gen[0].sus_on != 0);
    TG_CHECK(tg_S.gen[0].sus_on != 0);
    before_off = tg_count(E_OFF, 0);
    seq_key_panic(&tg_S, 0);
    tg_run(4);
    TG_CHECK(tg_count(E_OFF, 0) - before_off >= held);
    TG_CHECK(tg_S.gt[0].next != GEN_NONE);
    tg_run(8u * TG_L16);
    TG_CHECK(tg_count(E_ON, 0) > before_on);
    printf("ok %s (%d held notes ended)\n", tg_cur, held);
}

/* external clock: 24 ticks a sixteenth on steady pulses; idle (no free-running) when the pulses stop; a jump to a
 * faster tempo drops ticks, never repeats or reorders them */
static void tg_ext_pulse(uint32_t gap)
{
    tg_run_blocks(gap);
    seq_ext_clock(&tg_S);
    tg_step_once(0);
}
static int tg_count_s(uint32_t s)
{
    int i, n = 0;
    for (i = 0; i < tg_ntick; i++)
        n += tg_tick[i].s == s;
    return n;
}
static void t_ext(void)
{
    static uint32_t stp[2000];
    int i, ns, n_end, n_idle;
    uint32_t s;
    tg_cur = "ext";
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_S.clock = SEQ_CLK_RECEIVE;                            /* upstream: seq_ext_clock counts only when the clock is RECEIVE */
    seq_ext_clock(&tg_S);
    tg_start();
    TG_CHECK(tg_S.ext == 1 && tg_ntick >= 1 && tg_tick[0].s == 0 && tg_tick[0].k == 0);
    for (i = 1; i <= 6 * 30; i++)                            /* 120 BPM: a pulse every 918.75 samples, six a sixteenth */
        tg_ext_pulse((i & 3) ? 919u : 918u);
    ns = tg_steps_of(1, stp, 2000);
    TG_CHECK(ns >= 30);
    for (s = 1; s < 28; s++)
        TG_CHECK(tg_count_s(s) == 24);
    for (i = 0; i < tg_ntick; i++) {
        const tg_tick_t *e = &tg_tick[i];
        if (i > 0)
            TG_CHECK(e->s * 24 + e->k > tg_tick[i - 1].s * 24 + tg_tick[i - 1].k);
        if (e->s + 1 < (uint32_t)ns) {
            TG_CHECK(e->now + 8u >= stp[e->s]);
            TG_CHECK(e->now <= stp[e->s + 1] + 264u);
        }
        TG_CHECK(e->v0 == 0 && e->v1 == 0);                  /* no groove on the external clock, as for steps */
    }
    n_end = tg_ntick;                                        /* the clock stops: the running sixteenth finishes, then silence */
    tg_run_blocks(17640u);
    TG_CHECK(tg_ntick - n_end <= 24 && tg_S.gt[0].next == GEN_NONE);
    n_idle = tg_ntick;
    tg_run_blocks(4000u);
    TG_CHECK(tg_ntick == n_idle);
    tg_reset();                                              /* a jump to twelve times the tempo */
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_S.clock = SEQ_CLK_RECEIVE;                            /* upstream: seq_ext_clock counts only when the clock is RECEIVE */
    seq_ext_clock(&tg_S);
    tg_start();
    for (i = 1; i <= 6 * 20; i++)
        tg_ext_pulse((i & 3) ? 919u : 918u);
    for (i = 1; i <= 6 * 24; i++)
        tg_ext_pulse((i % 9) < 5 ? 77u : 76u);               /* 1440 BPM: twelve times faster, so more than GEN_CAP (20) ticks are owed at the first
                                                              * boundary and some are dropped (at 240 BPM at most 12 are owed and all are flushed) */
    {
        int fewer = 0;
        uint32_t last = tg_tick[tg_ntick - 1].s;
        for (i = 1; i < tg_ntick; i++)
            TG_CHECK(tg_tick[i].s * 24 + tg_tick[i].k > tg_tick[i - 1].s * 24 + tg_tick[i - 1].k);
        for (s = 20; s + 8 < last; s++) {                  /* s = 20 is the first sixteenth of the new tempo */
            int c = tg_count_s(s);
            TG_CHECK(c <= 24);
            fewer += c < 24;
        }
        TG_CHECK(fewer > 0);                                 /* the flush and the drop happened ... */
        for (s = last - 8; s < last; s++)
            TG_CHECK(tg_count_s(s) == 24);                   /* ... and the train settled on the new tempo */
    }
    printf("ok %s\n", tg_cur);
}

/* G8: arming at the downbeat after a count-in and at the first key of a waiting record start (step_tick numbering),
 * continue keeps the rotation and the numbering, a start from the top resets it */
static void t_g8_arming(void)
{
    uint32_t m, rate;
    int n1, n2;
    tg_cur = "g8_arming";
    tg_reset();
    tg_par[2][TP_PLAYER] = PL_STARS;
    tg_S.rec = 1;
    tg_S.metronome = 1;
    tg_S.count_in = 1;
    tg_start();
    tg_run_blocks(17u * TG_L16);
    TG_CHECK(tg_ntick >= 24 && tg_tick[0].t == 2 && tg_tick[0].s == 0 && tg_tick[0].k == 0);
    TG_CHECK(tg_tick[0].now + 12u >= 16u * TG_L16 + 8u && tg_tick[0].now <= 16u * TG_L16 + 8u + 12u);   /* the downbeat, not during the count-in */
    TG_CHECK(tg_abs64((int64_t)tg_tick[0].now - (int64_t)tg_nth(E_STEP, 1, 0)->t) <= 2);                /* with the first step */
    tg_reset();                                              /* a record start that waits for the first key */
    tg_par[2][TP_PLAYER] = PL_STARS;
    seq_rec(&tg_S, 2);
    tg_start();
    tg_run_blocks(3u * TG_L16);
    TG_CHECK(tg_S.rec_wait && tg_ntick == 0);
    seq_key(&tg_S, 0, 60, 1, 100);
    tg_run_blocks(TG_L16 / 2u);
    TG_CHECK(!tg_S.rec_wait && tg_ntick >= 1 && tg_tick[0].s == 0 && tg_tick[0].k == 0);
    TG_CHECK(tg_abs64((int64_t)tg_tick[0].now - (int64_t)(3u * TG_L16 + 1u)) <= 4);
    {                                                        /* stop, continue, restart */
        tg_sp_t p;
        tg_spins();
        p = TG_SP0;
        p.spin = tg_spin_mid;
        tg_reset();
        tg_par[0][TP_PLAYER] = PL_STARS;
        tg_stars(0, &p);
        tg_start();
        tg_run_blocks(4u * 16u * TG_L16);
        n1 = tg_ntick;
        tg_stop();
        TG_CHECK(tg_S.gt[0].next == GEN_NONE);
        m = tg_S.step_tick;
        seq_start(&tg_S, 0);                                 /* continue */
        tg_step_once(0);
        tg_run_blocks(4u * 16u * TG_L16);
        rate = (uint32_t)tg_S.gen[0].cfg.rate[2];
        TG_CHECK(tg_ntick > n1 + 24 * 60 && tg_tick[n1].s == m && tg_tick[n1].k == 0);   /* numbering goes on */
        TG_CHECK(tg_S.gen[0].st.ph[2] == rate * (uint32_t)tg_ticks_of(0));                /* the rotation too */
        n2 = tg_ntick;
        tg_stop();
        tg_start();                                          /* from the top */
        tg_run_blocks(1);
        TG_CHECK(tg_ntick > n2 && tg_tick[n2].s == 0 && tg_tick[n2].k == 0);
        TG_CHECK(tg_S.gen[0].st.ph[2] == rate);              /* reset, then one tick */
    }
    printf("ok %s\n", tg_cur);
}

/* the non-generator tracks are byte-identical with and without generators (steps with a random groove, a kit, a lock
 * lane, chords), and the render loop takes the same stretches */
static int tg_iso_run(int gens, tg_ev_t *out)
{
    int p, i, n = 0, k;
    tg_sp_t sp;
    tg_fast_sustain(&sp);
    sp.gate = 45;
    tg_reset();
    tg_S.groove_type = GR_JITTER;
    tg_S.bpm = 133.0f;
    tg_par[2][TP_ENGINE] = EG_DRUMLINE;
    tg_P.pat[3][0].groove = 60;
    for (p = 0; p < 16; p += 2) {
        tg_P.pat[1][0].st[p].note[0] = 60;
        tg_P.pat[1][0].st[p].note[1] = 64;
        tg_P.pat[1][0].st[p].vel = 100;
        kit_add(&tg_P.pat[2][0].st[p], 1 + (p / 2) % 3);
        tg_P.pat[2][0].st[p].vel = 90;
        tg_P.pat[3][0].st[p + 1].note[0] = 48;
        tg_P.pat[3][0].st[p + 1].vel = 80;
    }
    k = lane_alloc(tg_P.lane, 1, 0, TP_CUT);
    tg_P.lane[k].val[0] = 30;
    tg_P.lane[k].val[4] = 90;
    if (gens) {
        tg_par[0][TP_PLAYER] = PL_STARS;
        tg_stars(0, &sp);
        tg_par[5][TP_PLAYER] = PL_STARS;
        tg_stars(5, &sp);
    }
    tg_start();
    tg_run_blocks(8u * 16u * (uint32_t)(tg_six_q8(133) / 256));
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].trk != 0 && tg_ev[i].trk != 5)
            out[n++] = tg_ev[i];
    return n;
}
static tg_ev_t iso_a[TG_NEV], iso_b[TG_NEV];
static void t_isolation(void)
{
    uint32_t s_with, s_without;
    int na, nb, i;
    tg_cur = "isolation";
    na = tg_iso_run(1, iso_a);
    s_with = tg_stretches;
    TG_CHECK(tg_count(E_ON, 0) > 20 && tg_count(E_ON, 5) > 20);      /* both generators sounded */
    nb = tg_iso_run(0, iso_b);
    s_without = tg_stretches;
    TG_CHECK(tg_count(E_ON, 0) == 0 && na > 300 && na == nb && s_with == s_without);
    for (i = 0; i < na; i++)
        TG_CHECK(iso_a[i].kind == iso_b[i].kind && iso_a[i].t == iso_b[i].t && iso_a[i].trk == iso_b[i].trk &&
                 iso_a[i].a == iso_b[i].a && iso_a[i].b == iso_b[i].b && iso_a[i].c == iso_b[i].c && iso_a[i].tag == iso_b[i].tag);
    printf("ok %s (%d events of the other tracks identical, %u stretches either way)\n", tg_cur, na, (unsigned)s_with);
}

/* the owner's rule: sound design stays separate from sequencing. The sequencer never writes a parameter: after any
 * sequence of player changes and a long run, the whole par array is what the test itself wrote */
static uint8_t par_expect[NALLTRK][NTP];
static void tg_setpl(int trk, int v)
{
    tg_par[trk][TP_PLAYER] = (uint8_t)v;
    par_expect[trk][TP_PLAYER] = (uint8_t)v;
}
static void t_par_untouched(void)
{
    static const int seqpl[7] = {PL_STARS, PL_OFF, PL_EUCLID, PL_STARS, PL_ARP, PL_STARS, PL_OFF};
    tg_sp_t p;
    int i;
    tg_cur = "par_untouched";
    tg_fast_sustain(&p);
    tg_reset();
    tg_stars(0, &p);
    tg_stars(1, &p);
    memcpy(par_expect, tg_par, sizeof par_expect);
    tg_start();
    for (i = 0; i < 7; i++) {
        tg_setpl(0, seqpl[i]);
        tg_setpl(1, seqpl[6 - i]);
        tg_run(2u * 16u * TG_L16);
    }
    seq_key_all_off(&tg_S, 0);
    tg_stop();
    TG_CHECK(memcmp(tg_par, par_expect, sizeof tg_par) == 0);
    printf("ok %s\n", tg_cur);
}

/* STARS supersedes the steps: they do not sound, the playhead and the locks go on, and leaving STARS brings them back */
static void t_u2_steps(void)
{
    tg_sp_t p;
    int k;
    tg_cur = "u2_steps";
    tg_spins();
    p = TG_SP0;
    p.spin = tg_spin_mid;
    p.prob = 0;                                              /* the generator itself is silent: only a step could sound */
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_P.pat[0][0].st[0].note[0] = 60;
    tg_P.pat[0][0].st[0].vel = 100;
    tg_P.pat[0][0].st[2].note[0] = 62;
    tg_P.pat[0][0].st[2].vel = 100;
    k = lane_alloc(tg_P.lane, 0, 0, TP_CUT);
    tg_P.lane[k].val[0] = 10;
    tg_P.lane[k].val[2] = 50;
    tg_start();
    tg_run(4u * TG_L16);
    TG_CHECK(tg_count(E_ON, 0) == 0);                        /* the steps are silent ... */
    TG_CHECK(tg_count(E_STEP, 0) >= 4);                      /* ... the playhead goes on ... */
    TG_CHECK(tg_count(E_LOCK, 0) == 2);                      /* ... and the locks still move the sound */
    tg_par[0][TP_PLAYER] = PL_OFF;
    tg_run(16u * TG_L16);
    TG_CHECK(tg_count(E_ON, 0) >= 2);                        /* leaving STARS: the steps play again */
    printf("ok %s\n", tg_cur);
}

/* a muted STARS track with a step on it: no ghost (the steps are superseded, the generator ghosts for itself); OFF brings them back */
static void t_u2_ghost(void)
{
    tg_sp_t p;
    tg_cur = "u2_ghost";
    tg_spins();
    p = TG_SP0;
    p.prob = 0;                                              /* the generator's own ghosts are out of the count */
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_P.pat[0][0].st[0].note[0] = 60;
    tg_P.pat[0][0].st[0].vel = 100;
    tg_P.pat[0][0].st[2].note[0] = 62;
    tg_P.pat[0][0].st[2].vel = 100;
    tg_S.mute = 1u;
    tg_start();
    tg_run(4u * TG_L16);
    TG_CHECK(tg_count(E_STEP, 0) >= 4);
    TG_CHECK(tg_count(E_GHOST, 0) == 0);
    tg_par[0][TP_PLAYER] = PL_OFF;
    tg_run(16u * TG_L16);
    TG_CHECK(tg_count(E_GHOST, 0) >= 2);
    printf("ok %s\n", tg_cur);
}

/* a held build fill takes the track over: the fill's notes sound, the generator's do not; releasing it brings the generator back */
static void t_u2_fill(void)
{
    tg_sp_t p;
    int before, in_fill, fills, after;
    tg_cur = "u2_fill";
    tg_spins();
    p = TG_SP0;
    p.spin = tg_spin_fast;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_P.pat[0][0].st[0].note[0] = 60;                       /* the fill climbs through the pattern's own notes */
    tg_P.pat[0][0].st[4].note[0] = 64;
    tg_P.pat[0][0].st[8].note[0] = 67;
    tg_start();
    tg_run(16u * TG_L16);
    before = tg_count_tag(E_ON, 0, TAG_GEN, TAG_GEN + 0x100u);
    TG_CHECK(before > 5);
    seq_punch_key(&tg_S, PX_MEL + PX_BUILD, 1, -1);
    tg_run(16u * TG_L16);
    in_fill = tg_count_tag(E_ON, 0, TAG_GEN, TAG_GEN + 0x100u) - before;
    fills = tg_count_tag(E_ON, 0, TAG_FILL, TAG_FILL + 0x100u);
    TG_CHECK(in_fill == 0 && fills > 8);
    seq_punch_key(&tg_S, PX_MEL + PX_BUILD, 0, -1);
    tg_run(16u * TG_L16);
    after = tg_count_tag(E_ON, 0, TAG_GEN, TAG_GEN + 0x100u) - before;
    TG_CHECK(after > 5);
    printf("ok %s (%d fill notes, none of the generator's meanwhile)\n", tg_cur, fills);
}

/* a kit's pulse repeat does not outlive the step that started it once the track is STARS */
static void t_u2_pulse(void)
{
    tg_sp_t p = TG_SP0;
    step_t *st0;
    tg_cur = "u2_pulse";
    p.prob = 0;
    tg_reset();
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    tg_kit(0, &p, 0x0FF, KMAP_HEIGHT);
    st0 = &tg_P.pat[0][0].st[0];
    kit_add(st0, 1);
    st0->vel = 100;
    st0->comp = SC_PULSE;
    st0->cval = 1;                                           /* the kick pulsed over the next steps */
    tg_start();
    tg_run(TG_L16 / 2u);
    TG_CHECK(tg_count(E_DRUM, 0) == 1);
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_run(5u * TG_L16);
    TG_CHECK(tg_count(E_DRUM, 0) == 1);                      /* the repeats are gone with the steps */
    printf("ok %s\n", tg_cur);
}

static int tg_snap_tears, tg_snap_trk, tg_snap_age_tears, tg_snap_nofl_tears;
static void tg_snap_hook(void)         /* the interrupt landing between the UI's two reads: a phase word or a fire age changes (twice flips it back) */
{
    if (tg_snap_tears > 0) {
        tg_snap_tears--;
        tg_S.gen[tg_snap_trk].st.ph[1] ^= 0x00010000u;
    }
    if (tg_snap_age_tears > 0) {
        tg_snap_age_tears--;
        tg_S.gen[tg_snap_trk].st.age[5] ^= 0x01u;
    }
    if (tg_snap_nofl_tears > 0) {
        tg_snap_nofl_tears--;
        tg_S.gen_nofl[tg_snap_trk] ^= 0x0100u;
    }
}
static void t_snap(void)
{
    tg_sp_t p, p1;
    uint8_t b[GEN_SNAP_B], b3[GEN_SNAP_B];
    uint32_t ph[3];
    uint8_t age[CON_MAX_STARS];
    int i;
    tg_cur = "snap";
    tg_spins();
    p = TG_SP0;
    p.spin = tg_spin_fast;
    p1 = TG_SP0;
    p1.spin = tg_spin_mid;
    tg_reset();
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 0);                /* nothing has ticked yet */
    tg_par[3][TP_PLAYER] = PL_STARS;
    tg_par[1][TP_PLAYER] = PL_STARS;
    tg_stars(3, &p);
    tg_stars(1, &p1);
    tg_start();
    tg_run(2u * 16u * TG_L16);
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 1);
    gen_snap_unpack(b, ph, age);
    for (i = 0; i < 3; i++)
        TG_CHECK(ph[i] == tg_S.gen[3].st.ph[i]);
    for (i = 0; i < CON_MAX_STARS; i++)
        TG_CHECK(age[i] == tg_S.gen[3].st.age[i]);
    TG_CHECK(ph[2] != 0);
    memcpy(b3, b, sizeof b3);
    TG_CHECK(seq_gen_snap(&tg_S, 1, b) == 1 && memcmp(b, b3, sizeof b) != 0);   /* another track, another rotation */
    gen_snap_unpack(b, ph, age);
    TG_CHECK(ph[2] == tg_S.gen[1].st.ph[2]);
    TG_CHECK(seq_gen_snap(&tg_S, 5, b) == 0 && seq_gen_snap(&tg_S, -1, b) == 0 && seq_gen_snap(&tg_S, 99, b) == 0);
    tg_snap_trk = 3;                                         /* two torn reads, then a good one: the same data comes back */
    tg_snap_tears = 2;
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 1 && tg_snap_tears == 0 && memcmp(b, b3, sizeof b) == 0);
    tg_snap_age_tears = 2;                                   /* only a fire age torn, twice: retried, the same bytes */
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 1 && tg_snap_age_tears == 0 && memcmp(b, b3, sizeof b) == 0);
    tg_snap_age_tears = 4;                                   /* an age torn on every try: no answer, the state back as it was */
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 0 && tg_snap_age_tears == 0);
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 1 && memcmp(b, b3, sizeof b) == 0);
    tg_snap_tears = 4;                                       /* torn on every try: no answer, and the state is back as it was */
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 0 && tg_snap_tears == 0);
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 1 && memcmp(b, b3, sizeof b) == 0);
    tg_snap_nofl_tears = 2;                                  /* only the no-note mask torn, twice: retried, the same bytes */
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 1 && tg_snap_nofl_tears == 0 && memcmp(b, b3, sizeof b) == 0);
    tg_snap_nofl_tears = 4;
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 0 && tg_snap_nofl_tears == 0);
    tg_S.gen[3].ready = 0;                                   /* a restart from the top: the rest pose until the first tick */
    TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 0);
    printf("ok %s\n", tg_cur);
}

/* the picture's no-note mask (seq.c gen_nofl): a crossing that makes no note (PROB 0, past the polyphony cap) sets its star's
 * bit, one that makes a note (sounding or queued) clears it. T3 at PROB 0: every star that crossed lately (age < 32) is
 * marked; T1 at PROB 100 with 16 voices: none ever is; T4 at one voice is counted (marked when two cross in one tick).
 * Read through seq_gen_snap, as the UI reads it. */
static void t_nofl(void)
{
    tg_sp_t p0 = TG_SP0, p1 = TG_SP0, pc = TG_SP0;
    uint8_t b[GEN_SNAP_B];
    uint32_t ph[3];
    uint8_t age[CON_MAX_STARS];
    int k, i, crossed0 = 0, crossed1 = 0, capped = 0;
    tg_cur = "nofl";
    tg_spins();
    p0.spin = p1.spin = pc.spin = tg_spin_fast;
    p0.prob = 0;
    p1.poly = 16;
    pc.poly = 1;
    tg_reset();
    tg_par[3][TP_PLAYER] = PL_STARS;
    tg_par[1][TP_PLAYER] = PL_STARS;
    tg_par[4][TP_PLAYER] = PL_STARS;
    tg_stars(3, &p0);
    tg_stars(1, &p1);
    tg_stars(4, &pc);
    tg_start();
    for (k = 0; k < 400; k++) {
        tg_run(TG_L16 / 4u);
        TG_CHECK(seq_gen_snap(&tg_S, 3, b) == 1);
        gen_snap_unpack(b, ph, age);
        for (i = 0; i < CON_MAX_STARS; i++)
            if (age[i] < 32) {
                crossed0++;
                TG_CHECK(gen_snap_nofl(b) >> i & 1u);
            }
        TG_CHECK(seq_gen_snap(&tg_S, 1, b) == 1);
        gen_snap_unpack(b, ph, age);
        for (i = 0; i < CON_MAX_STARS; i++)
            crossed1 += age[i] < 32;
        TG_CHECK(gen_snap_nofl(b) == 0);
        capped += tg_S.gen_nofl[4] != 0;
    }
    TG_CHECK(crossed0 > 0 && crossed1 > 0);
    printf("  PROB 0: %d recent crossings, all marked; PROB 100: %d, none marked; one voice: marked in %d of 400 reads\n",
           crossed0, crossed1, capped);
    tg_stop();
    printf("ok %s\n", tg_cur);
}

/* a new catalog lets go of everything the track holds (gen_sync's release); an edit that leaves the catalog alone recompiles
 * and does not. Density 0 afterwards so that no new note can hide a missing release. */
static int tg_held_gen(int trk)
{
    unsigned m = 0;
    int i, c = 0, b;
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].trk == trk && (tg_ev[i].kind == E_ON || tg_ev[i].kind == E_OFF) && GEN_IS_TAG(tg_ev[i].tag)) {
            if (tg_ev[i].kind == E_ON)
                m |= 1u << (tg_ev[i].tag & 7u);
            else
                m &= ~(1u << (tg_ev[i].tag & 7u));
        }
    for (b = 0; b < 8; b++)
        c += (int)(m >> b & 1u);
    return c;
}
static void t_catalog_release(void)
{
    tg_sp_t p;
    int held;
    tg_cur = "catalog_release";
    tg_fast_sustain(&p);
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * TG_L16);
    held = tg_held_gen(0);
    TG_CHECK(held >= 2 && tg_S.gen[0].sus_on != 0);
    p.vel = 80;                                              /* same catalog, another velocity: recompiled, nothing released */
    p.density = 0;
    tg_stars(0, &p);
    tg_run_blocks(2u * TG_L16);
    TG_CHECK(tg_S.gen[0].cfg.dens_thr == 0 && tg_held_gen(0) == held && tg_S.gen[0].sus_on != 0);
    p.catalog = 7;                                           /* a new catalog: every held note ends */
    tg_stars(0, &p);
    tg_run_blocks(2u * TG_L16);
    TG_CHECK(tg_held_gen(0) == 0 && tg_S.gen[0].sus_on == 0 && tg_S.t[0].off_mask == 0);
    printf("ok %s (%d held notes ended)\n", tg_cur, held);
}

/* UPSTREAM BUG, pinned not worked around (private notes): a muted STARS synth track sends ghost(sound -1, vel).
 * r_ghost packs (int16_t)(sound | vel << 8) and la_play decodes -1 as sound 255 and velocity 255 under the look-ahead
 * (upstream's own ghost_notes passes -1 too). This pins what seq.c sends; kits (sound >= 0) are unaffected. */
static void t_ghost_synth(void)
{
    tg_sp_t p;
    int i, n = 0;
    tg_cur = "ghost_synth";
    tg_fast_sustain(&p);
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_S.mute = 1u;
    tg_start();
    tg_run_blocks(8u * TG_L16);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_GHOST && tg_ev[i].trk == 0) {
            TG_CHECK(tg_ev[i].a == -1 && tg_ev[i].b >= 1 && tg_ev[i].b <= 127);
            n++;
        }
    TG_CHECK(n > 5 && tg_count(E_ON, 0) == 0);
    printf("ok %s (%d ghosts, sound -1)\n", tg_cur, n);
}

int main(void)
{
    tg_spins();
    t_player_class();
    t_enter_stars();
    t_leave_stars();
    t_mute();
    t_scene();
    t_panic();
    t_catalog_release();
    t_ghost_synth();
    t_ext();
    t_g8_arming();
    t_isolation();
    t_par_untouched();
    t_u2_steps();
    t_u2_ghost();
    t_u2_fill();
    t_u2_pulse();
    t_snap();
    t_nofl();
    printf("all generator lifecycle tests passed\n");
    return 0;
}
