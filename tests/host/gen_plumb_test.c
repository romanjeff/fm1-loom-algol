/* SPDX-License-Identifier: GPL-3.0-only */
/* The shared generator plumbing of Part A (addendum 3, 3.1, 3.2, 3.3): runtime types, the effective player and the lifecycle,
 * the division accumulator and the engine dispatch (with stub engines), restart requests, the external-clock accumulator,
 * the rotating service order. The note budget has its own tests (gen_budget_test, gen_roff_test, gen_queue_acc_test). */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#define GEN_ENG_QUAL                  /* the engine table is writable: the tests plug their stub engines into it */
#include "seq.c"
#include "gen_harness.h"

/* stub engines: count the hooks, record acc at every call; plug() puts them in the three rows after tg_reset() */
static int st_compile[NTRK], st_init[NTRK], st_call[NTRK], st_rel[NTRK];
static uint32_t st_acc[NTRK][4096];
static uint8_t st_k[NTRK][4096];
static uint32_t st_n[NTRK][4096];   /* the song position (cursor sixteenth x 24 + tick) of each call */
static void s_compile(seq_t *s, int t) { (void)s; st_compile[t]++; }
static void s_init(seq_t *s, int t)
{
    (void)s;
    TG_CHECK(st_compile[t] > st_init[t]);          /* every build of the state follows a compile */
    st_init[t]++;
}
static void s_call(seq_t *s, int t, const seq_sink_t *o)
{
    (void)o;
    TG_CHECK(st_init[t] >= 1 && s->gen[t].ready);  /* a call finds the state built */
    if (st_call[t] < 4096) {
        st_acc[t][st_call[t]] = s->gen[t].acc;
        st_k[t][st_call[t]] = s->gt[t].k;
        st_n[t][st_call[t]] = s->gt[t].s * GEN_TICKS + s->gt[t].k;
    }
    st_call[t]++;
}
static void s_release(seq_t *s, int t) { (void)s; st_rel[t]++; }
static void plug(void)
{
    gen_eng_t e;
    e.compile = s_compile;
    e.init = s_init;
    e.call = s_call;
    e.release = s_release;
    GEN_ENG[PL_TURING - PL_STARS] = e;
    GEN_ENG[PL_GRIDS - PL_STARS] = e;
    memset(st_compile, 0, sizeof st_compile);
    memset(st_init, 0, sizeof st_init);
    memset(st_call, 0, sizeof st_call);
    memset(st_rel, 0, sizeof st_rel);
}
/* player pl (TURING or GRIDS) on track trk with the default record of its kind and the division index div (Turing's) */
static void set_pl(int trk, int pl, int div)
{
    gen_t g;
    int kind = pl == PL_TURING ? GK_TURING : GK_GRIDS;
    gen_defaults(&g, kind, 0);
    if (kind == GK_TURING)
        g.tu.div_idx = (uint8_t)div;
    TG_CHECK(gen_store(&tg_P, trk, &g) == 0);
    tg_par[trk][TP_PLAYER] = (uint8_t)pl;
}
static int count_tag(int kind, int trk, uint32_t lo, uint32_t hi)
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == kind && tg_ev[i].trk == trk && tg_ev[i].tag >= lo && tg_ev[i].tag < hi;
    return n;
}

/* the effective player and whether it runs live: the pages' rule (a stale GRIDS on a synth, a stale ARP on a kit read OFF) */
static void t_eff(void)
{
    static const struct { int engine, pl, eff, runs; } T[] = {
        {EG_KNIT, PL_OFF, PL_OFF, 0}, {EG_KNIT, PL_ARP, PL_ARP, 0}, {EG_KNIT, PL_HOLD, PL_HOLD, 0}, {EG_KNIT, PL_EUCLID, PL_EUCLID, 1},
        {EG_KNIT, PL_STARS, PL_STARS, 1}, {EG_KNIT, PL_TURING, PL_TURING, 1}, {EG_KNIT, PL_GRIDS, PL_OFF, 0},
        {EG_MIDI, PL_TURING, PL_TURING, 1}, {EG_MIDI, PL_GRIDS, PL_OFF, 0},
        {EG_DRUMLINE, PL_ARP, PL_OFF, 0}, {EG_DRUMLINE, PL_STRUM, PL_OFF, 0}, {EG_DRUMLINE, PL_HOLD, PL_OFF, 0},
        {EG_DRUMLINE, PL_EUCLID, PL_EUCLID, 1}, {EG_DRUMLINE, PL_STARS, PL_STARS, 1}, {EG_DRUMLINE, PL_TURING, PL_TURING, 1},
        {EG_DRUMLINE, PL_GRIDS, PL_GRIDS, 1},
        {EG_KNIT, PL_NEBULA, PL_NEBULA, 1}, {EG_MIDI, PL_NEBULA, PL_NEBULA, 1}, {EG_DRUMLINE, PL_NEBULA, PL_OFF, 0},   /* (Task 6: a synth's) */
    };
    unsigned i;
    tg_cur = "eff";
    for (i = 0; i < sizeof T / sizeof T[0]; i++) {
        tg_reset();
        tg_par[0][TP_ENGINE] = (uint8_t)T[i].engine;
        tg_par[0][TP_PLAYER] = (uint8_t)T[i].pl;
        TG_CHECK(gen_eff(&tg_S, 0) == T[i].eff && gen_runs(&tg_S, 0) == T[i].runs);
        TG_CHECK(gen_pl(&tg_S, 0, T[i].pl + NPL) == T[i].eff);          /* the modulus of plp_eff */
    }
    tg_reset();
    TG_CHECK(!gen_runs(&tg_S, AUX_BRAIN) && !gen_runs(&tg_S, AUX_WEAVE) && gen_eff(&tg_S, AUX_PUNCH) == PL_OFF);
    printf("ok %s\n", tg_cur);
}

/* player changes: leaving a running player stops it, entering one releases and arms it at the next sixteenth, between two the
 * engine is rebuilt (acc 0), a stale GRIDS on a synth is OFF */
static void t_follow(void)
{
    tg_cur = "follow";
    tg_reset();
    plug();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &TG_SP0);
    tg_start();
    tg_run(3u * TG_L16);
    TG_CHECK(tg_S.gen[0].ready && tg_S.gen_mask == 1u);
    add_off(&tg_S, 0, TAG_GEN + 5u, OFF_NOTE, 60, 0x7fffffffu, &tg_sink);       /* a stale generator note, far from due */
    tg_S.gen[0].sus_on = 1;
    set_pl(0, PL_TURING, 0);                                                  /* STARS -> TURING */
    tg_run(1);
    TG_CHECK(count_tag(E_OFF, 0, TAG_GEN, TAG_GEN + 0x100u) >= 1 && tg_S.t[0].off_mask == 0 && tg_S.gen[0].sus_on == 0);
    TG_CHECK(!tg_S.gen[0].ready && tg_S.gen[0].acc == 0 && tg_S.gt[0].next == GEN_NONE && tg_S.gen_mask == 0);
    tg_run(2u * TG_L16);                                                      /* the next boundary arms the new player's cursor */
    TG_CHECK(tg_S.gen_mask == 1u && tg_S.gt[0].next != GEN_NONE);
    tg_S.gen[0].acc = 77;
    tg_S.gen[0].ready = 1;
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;                                       /* TURING -> GRIDS (a kit's: Life, the other
                                                                               * synth engine, is cut): rebuilt, acc 0 */
    set_pl(0, PL_GRIDS, 0);
    tg_run(1);
    TG_CHECK(!tg_S.gen[0].ready && tg_S.gen[0].acc == 0 && tg_S.gt[0].next == GEN_NONE);
    tg_par[0][TP_ENGINE] = EG_KNIT;
    tg_par[0][TP_PLAYER] = PL_OFF;                                            /* -> OFF */
    tg_run(2u * TG_L16);
    TG_CHECK(tg_S.gt[0].next == GEN_NONE && tg_S.gen_mask == 0);
    set_pl(0, PL_GRIDS, 0);                                                   /* a stale GRIDS on a synth reads OFF: nothing is armed */
    tg_run(3u * TG_L16);
    TG_CHECK(tg_S.gt[0].next == GEN_NONE && tg_S.gen_mask == 0 && !tg_S.gen[0].ready);
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;                                       /* ... and GRIDS on a kit runs */
    tg_run(3u * TG_L16);
    TG_CHECK(tg_S.gen_mask == 1u && tg_S.gt[0].next != GEN_NONE);
    tg_reset();                                                               /* entering from OFF releases a stale note */
    plug();
    tg_start();
    tg_run(TG_L16);
    add_off(&tg_S, 0, TAG_GEN + 9u, OFF_NOTE, 60, 0x7fffffffu, &tg_sink);
    tg_S.gen[0].hold_n = 2;
    set_pl(0, PL_TURING, 0);
    tg_run(1);
    TG_CHECK(count_tag(E_OFF, 0, TAG_GEN, TAG_GEN + 0x100u) == 1 && tg_S.gen[0].hold_n == 0 && tg_S.t[0].off_mask == 0);
    printf("ok %s\n", tg_cur);
}

/* the held-note bookkeeping goes with a panic and a stop (the engine's release hook runs); acc, the engine and ready are kept */
static void t_release_clear(void)
{
    uint32_t acc;
    tg_cur = "release_clear";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 0);
    tg_start();
    tg_run(TG_L16);
    tg_S.gen[0].pl = PL_TURING;
    tg_S.gen[0].ready = 1;
    tg_S.gen[0].acc = 99;
    tg_S.gen[0].sus_on = 5;
    tg_S.gen[0].hold_n = 3;
    tg_S.gen[0].fire_now = 1;
    seq_key_panic(&tg_S, 0);
    tg_run(1);
    TG_CHECK(tg_S.gen[0].sus_on == 0 && tg_S.gen[0].hold_n == 0 && tg_S.gen[0].fire_now == 0 && st_rel[0] >= 1);
    TG_CHECK(tg_S.gen[0].ready && tg_S.gen[0].acc >= 99);
    tg_S.gen[0].sus_on = 5;
    tg_S.gen[0].hold_n = 3;
    tg_S.gen[0].fire_now = 1;
    acc = tg_S.gen[0].acc;
    tg_stop();
    TG_CHECK(tg_S.gen[0].sus_on == 0 && tg_S.gen[0].hold_n == 0 && tg_S.gen[0].fire_now == 0);
    TG_CHECK(tg_S.gen[0].ready && tg_S.gen[0].acc == acc);                    /* stop then continue keeps the engine and acc */
    printf("ok %s\n", tg_cur);
}

/* a restart asked by the UI: applied in the next pass while playing (ready 0, notes released, acc kept, fire_now as asked), kept
 * while stopped, dropped by a start from the top, ignored for a track that does not run */
static void t_restart(void)
{
    int c0, i0;
    tg_cur = "restart";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 4);
    tg_start();
    tg_run(2u * TG_L16);
    tg_S.gen[0].ready = 1;
    tg_S.gen[0].acc = 55;
    c0 = st_call[0];
    i0 = st_init[0];
    seq_gen_restart(&tg_S, 0, 1);
    tg_run(1);
    TG_CHECK(tg_S.gen_restart_req == 0 && tg_S.gen_restart_now == 0);
    TG_CHECK(((!tg_S.gen[0].ready && tg_S.gen[0].fire_now == 1) || (tg_S.gen[0].ready && st_init[0] > i0 && st_call[0] > c0)) &&
             tg_S.gen[0].acc >= 55);   /* waiting for the next tick, or already rebuilt (init again) and called once (Task A12) */
    tg_S.gen[0].ready = 1;
    tg_S.gen[0].fire_now = 0;
    seq_gen_restart(&tg_S, 0, 0);                                             /* without fire_now */
    tg_run(1);
    TG_CHECK(!tg_S.gen[0].ready && tg_S.gen[0].fire_now == 0);
    tg_S.gen[1].ready = 1;                                                    /* track 1 plays nothing: the request is dropped, nothing changes */
    seq_gen_restart(&tg_S, 1, 1);
    tg_run(1);
    TG_CHECK(tg_S.gen_restart_req == 0 && tg_S.gen[1].ready && tg_S.gen[1].fire_now == 0);
    tg_S.gen[0].ready = 1;                                                    /* stopped: the request waits */
    tg_stop();
    c0 = st_call[0];
    i0 = st_init[0];
    seq_gen_restart(&tg_S, 0, 1);
    tg_run(1);
    TG_CHECK(tg_S.gen_restart_req == 1u && tg_S.gen[0].ready);
    seq_start(&tg_S, 0);                                                      /* continue: applied in the first pass that plays */
    tg_step_once(0);
    tg_run(1);
    TG_CHECK(tg_S.gen_restart_req == 0 && ((!tg_S.gen[0].ready && tg_S.gen[0].fire_now == 1) || (tg_S.gen[0].ready && st_init[0] > i0 && st_call[0] > c0)));
    tg_stop();
    tg_S.gen_disp[0] = 5;                                                     /* a start from the top: requests dropped, counts cleared, engines reset */
    seq_gen_restart(&tg_S, 0, 1);
    tg_S.gen[0].ready = 1;
    tg_S.gen[0].acc = 31;
    tg_start();
    TG_CHECK(tg_S.gen_restart_req == 0 && tg_S.gen_restart_now == 0 && tg_S.gen_disp[0] == 0);
    TG_CHECK(tg_S.gen[0].acc <= 1 && tg_S.gen[0].fire_now == 0);              /* (acc 0, or 1 when tick 0 of the first sixteenth was already served) */
    printf("ok %s\n", tg_cur);
}

/* steps: a running player supersedes them, a stale player does not */
static void t_steps(void)
{
    tg_cur = "steps";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 0);
    tg_P.pat[0][0].st[0].note[0] = 60;
    tg_P.pat[0][0].st[0].vel = 100;
    tg_start();
    tg_run(4u * TG_L16);
    TG_CHECK(count_tag(E_ON, 0, TAG_STEP, TAG_STEP * 2u) == 0 && tg_count(E_STEP, 0) >= 4);   /* TURING supersedes the steps, the playhead goes on */
    tg_reset();
    plug();
    set_pl(0, PL_GRIDS, 0);                                                   /* a stale GRIDS on a synth */
    tg_P.pat[0][0].st[0].note[0] = 60;
    tg_P.pat[0][0].st[0].vel = 100;
    tg_start();
    tg_run(4u * TG_L16);
    TG_CHECK(count_tag(E_ON, 0, TAG_STEP, TAG_STEP * 2u) >= 1 && tg_S.gen_mask == 0);
    tg_reset();
    plug();
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;                                       /* a stale ARP on a kit: not a generator */
    tg_par[0][TP_PLAYER] = PL_ARP;
    tg_start();
    tg_run(4u * TG_L16);
    TG_CHECK(tg_S.gen_mask == 0 && st_call[0] == 0);
    tg_reset();                                                               /* a kit (its own step path since upstream 0.10): */
    plug();                                                                   /* a running generator supersedes its hits and ghosts */
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    set_pl(0, PL_TURING, 0);
    tg_P.pat[0][0].st[0].note[0] = 1;                                         /* (kit steps: sounds 1 and 2) */
    tg_P.pat[0][0].st[0].vel = 100;
    tg_P.pat[0][0].st[4].note[0] = 2;
    tg_P.pat[0][0].st[4].vel = 100;
    tg_start();
    tg_run(8u * TG_L16);
    TG_CHECK(tg_count(E_DRUM, 0) == 0 && tg_count(E_STEP, 0) >= 8 && tg_S.gen_mask == 1u);   /* (the stub plays nothing) */
    tg_S.mute = 1u;
    tg_run(8u * TG_L16);
    TG_CHECK(tg_count(E_GHOST, 0) == 0 && tg_count(E_DRUM, 0) == 0);
    tg_reset();                                                               /* the control: the same kit without a generator plays */
    plug();
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    tg_P.pat[0][0].st[0].note[0] = 1;
    tg_P.pat[0][0].st[0].vel = 100;
    tg_start();
    tg_run(8u * TG_L16);
    TG_CHECK(tg_count(E_DRUM, 0) >= 1);
    printf("ok %s\n", tg_cur);
}

/* the division accumulator: calls at acc = 0, tps, 2 tps ... for every division; the engine is compiled once and built once */
static void t_acc(void)
{
    int div, i;
    tg_cur = "acc";
    for (div = 0; div < 12; div++) {
        uint32_t tps = GEN_DIV_TICKS[div], acc;
        int n;
        tg_reset();
        plug();
        set_pl(0, PL_TURING, div);
        tg_start();
        tg_run_blocks(32u * TG_L16);
        acc = tg_S.gen[0].acc;
        n = st_call[0];
        TG_CHECK(acc >= 24u * 30u && acc <= 24u * 33u);                  /* 24 ticks a sixteenth, nothing dropped on the internal clock */
        TG_CHECK(n >= 1 && (uint32_t)n == (acc + tps - 1u) / tps);       /* a call at acc 0, tps, 2 tps ... */
        for (i = 0; i < n && i < 4096; i++)
            TG_CHECK(st_acc[0][i] == (uint32_t)i * tps);
        TG_CHECK(st_init[0] == 1 && st_compile[0] == 1 && st_call[1] == 0 && st_compile[1] == 0);
        TG_CHECK(tg_S.gen[0].pl == PL_TURING && tg_S.gen[0].ready);
    }
    printf("ok %s\n", tg_cur);
}

/* a hot edit recompiles and rebuilds nothing; the division moves the phase at once and resets nothing */
static void t_hot_edit(void)
{
    uint8_t *rec;
    int n0, i;
    tg_cur = "hot_edit";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 0);
    rec = tg_P.gen.rec[0];
    tg_start();
    tg_run_blocks(8u * TG_L16);
    TG_CHECK(st_compile[0] == 1 && st_init[0] == 1);
    gen_fd_put(rec, GK_TURING, GFT_WRITE, 77);
    tg_run_blocks(2u * TG_L16);
    TG_CHECK(st_compile[0] == 2 && st_init[0] == 1);                    /* recompiled, not rebuilt */
    gen_fd_put(rec, GK_TURING, GFT_DIV, 1);                              /* 48 ticks */
    n0 = st_call[0];
    tg_run_blocks(6u * TG_L16);
    TG_CHECK(st_call[0] > n0 && st_compile[0] == 3 && st_init[0] == 1);
    for (i = n0; i < st_call[0]; i++)
        TG_CHECK(st_acc[0][i] % 48u == 0);                               /* every call after the edit is on the new grid */
    gen_fd_put(rec, GK_TURING, GFT_NLEN, 99);                            /* a field the stub does not read: still a recompile */
    tg_run_blocks(3u * TG_L16);                                          /* (72 ticks: at least one due tick of the 48-tick grid) */
    TG_CHECK(st_compile[0] == 4 && st_init[0] == 1);
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;                                  /* the track became a kit: the state is built again */
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(st_init[0] == 2 && tg_S.gen[0].kit == 1);
    printf("ok %s\n", tg_cur);
}

/* fire_now: one call off the grid at the next tick, then the grid goes on */
static void t_fire_now(void)
{
    tg_cur = "fire_now";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 4);                                             /* a bar: 384 ticks */
    tg_start();
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(st_call[0] == 1 && st_acc[0][0] == 0);                      /* only the call at acc 0 so far */
    tg_S.gen[0].fire_now = 1;
    tg_run_blocks(TG_L16);
    TG_CHECK(st_call[0] == 2 && st_acc[0][1] % 384u != 0 && tg_S.gen[0].fire_now == 0);
    tg_run_blocks(20u * TG_L16);                                         /* past acc 384 */
    TG_CHECK(st_call[0] == 3 && st_acc[0][2] == 384u);
    printf("ok %s\n", tg_cur);
}

/* a muted track keeps ticking and calling (the engine decides to ghost), and lets held notes go */
static void t_mute(void)
{
    int n;
    uint32_t acc;
    tg_cur = "mute";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 0);
    tg_start();
    tg_run_blocks(2u * TG_L16);
    n = st_call[0];
    acc = tg_S.gen[0].acc;
    tg_S.mute = 1u;
    tg_S.gen[0].hold_n = 2;
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(tg_S.gen[0].hold_n == 0 && st_rel[0] >= 1);
    TG_CHECK(st_call[0] >= n + 3 && tg_S.gen[0].acc >= acc + 24u * 3u);   /* still ticking, still calling */
    printf("ok %s\n", tg_cur);
}

/* GRIDS acts on cursor ticks 0 and 12: a call every 32nd */
static void t_grids_due(void)
{
    int n, i;
    tg_cur = "grids_due";
    tg_reset();
    plug();
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    set_pl(0, PL_GRIDS, 0);
    tg_start();
    tg_run_blocks(16u * TG_L16);
    n = st_call[0];
    TG_CHECK(n >= 31 && n <= 33);
    for (i = 0; i < n; i++)
        TG_CHECK(st_k[0][i] == (i & 1 ? 12 : 0));
    printf("ok %s\n", tg_cur);
}

/* RESET (a start from the top) builds the engine again from acc 0; stop then continue keeps the engine and acc */
static void t_reset_continue(void)
{
    int n_old, init_old;
    uint32_t acc;
    tg_cur = "reset_continue";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 0);
    tg_start();
    tg_run_blocks(6u * TG_L16);
    tg_stop();
    acc = tg_S.gen[0].acc;
    init_old = st_init[0];
    seq_start(&tg_S, 0);                                                 /* continue */
    tg_step_once(0);
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(st_init[0] == init_old && tg_S.gen[0].acc > acc);           /* kept */
    tg_stop();
    n_old = st_call[0];
    tg_start();                                                          /* from the top */
    tg_run_blocks(3u * TG_L16);
    TG_CHECK(st_init[0] == init_old + 1 && st_call[0] > n_old && st_acc[0][n_old] == 0);
    printf("ok %s\n", tg_cur);
}

/* the external clock: acc counts the ticks dropped at a boundary too, so acc == 24 * s + k holds after every pass and a bar
 * division keeps its phase through a jump to twelve times the tempo (more than GEN_CAP ticks owed at the boundary) */
static void ext_pulse(uint32_t gap)
{
    tg_run_blocks(gap);
    seq_ext_clock(&tg_S);
    tg_step_once(0);
}
static void t_ext_acc(void)
{
    int i, off = 0;
    tg_cur = "ext_acc";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 4);                                              /* a bar: 384 ticks */
    tg_S.clock = SEQ_CLK_RECEIVE;                                         /* seq_ext_clock counts only when the clock is RECEIVE */
    seq_ext_clock(&tg_S);
    tg_start();
    TG_CHECK(tg_S.ext == 1);
    for (i = 1; i <= 6 * 20; i++) {                                       /* 120 BPM: a pulse every 918.75 samples, six a sixteenth */
        ext_pulse((i & 3) ? 919u : 918u);
        off += tg_S.gen[0].acc != tg_S.gt[0].s * 24u + tg_S.gt[0].k;
    }
    TG_CHECK(off == 0);
    for (i = 1; i <= 6 * 24; i++) {                                       /* 1440 BPM: twelve times faster, ticks are dropped at the boundaries */
        ext_pulse((i % 9) < 5 ? 77u : 76u);
        off += tg_S.gen[0].acc != tg_S.gt[0].s * 24u + tg_S.gt[0].k;
    }
    TG_CHECK(off == 0);
    TG_CHECK(tg_S.gen[0].acc >= 24u * 40u && st_call[0] >= 3);
    for (i = 0; i < st_call[0]; i++)
        TG_CHECK(st_acc[0][i] % 384u == 0);                               /* the calls stay on the bar grid */
    printf("ok %s\n", tg_cur);
}

/* the service order: aligned tracks are served from track step_tick mod 8, cyclically ascending, one step further each sixteenth */
static uint8_t ord_t[2048];
static uint32_t ord_step[2048];
static int ord_n;
static void o_call(seq_t *s, int t, const seq_sink_t *o)
{
    (void)o;
    if (ord_n < 2048) {
        ord_t[ord_n] = (uint8_t)t;
        ord_step[ord_n] = s->step_tick;
    }
    ord_n++;
}
static void run_order(void)
{
    int t;
    tg_reset();
    plug();
    GEN_ENG[PL_TURING - PL_STARS].call = o_call;
    for (t = 0; t < NTRK; t++)
        set_pl(t, PL_TURING, 0);
    ord_n = 0;
    tg_start();
    tg_run_blocks(20u * TG_L16);
}
static void t_order(void)
{
    static uint8_t first[2048];
    int j, i, groups, n1;
    tg_cur = "order";
    run_order();
    n1 = ord_n;
    memcpy(first, ord_t, sizeof first);
    TG_CHECK(n1 >= 8 * 18 && n1 % 8 == 0);                                /* eight tracks, one call each, every sixteenth */
    groups = n1 / 8;
    for (j = 0; j < groups; j++) {
        for (i = 0; i < 8; i++) {
            TG_CHECK(ord_t[8 * j + i] == (ord_t[8 * j] + i) % 8);        /* cyclically ascending */
            TG_CHECK(ord_step[8 * j + i] == ord_step[8 * j]);             /* all served under one step_tick */
        }
        TG_CHECK(ord_t[8 * j] == 0);                                      /* the stub plays nothing, so no budget refuses and the
                                                                           * rotation stays put (it moves after a refusing block:
                                                                           * gen_budget_test t_fair) */
    }
    run_order();                                                          /* a replay from the top: the same order */
    TG_CHECK(ord_n == n1 && memcmp(first, ord_t, sizeof first) == 0);
    printf("ok %s\n", tg_cur);
}

/* a change of engine without a player change (a stale GRIDS on a synth becomes effective when the track turns into a kit):
 * the OLD engine's release hook runs and the new engine compiles over cleared words, not the old engine's state (review) */
static int sw_tu_rel, sw_gr_rel;
static uint32_t sw_seen = 0xFFFFFFFFu;
static void sw_tu_init(seq_t *s, int t) { st_init[t]++; s->gen[t].eng[0] = 0xDEADu; }
static void sw_tu_release(seq_t *s, int t) { (void)s; (void)t; sw_tu_rel++; }
static void sw_gr_release(seq_t *s, int t) { (void)s; (void)t; sw_gr_rel++; }
static void sw_gr_compile(seq_t *s, int t) { st_compile[t]++; sw_seen = s->gen[t].eng[0]; }
static void t_engine_switch(void)
{
    int tu0, gr0;
    tg_cur = "engine_switch";
    tg_reset();
    plug();
    GEN_ENG[PL_TURING - PL_STARS].init = sw_tu_init;
    GEN_ENG[PL_TURING - PL_STARS].release = sw_tu_release;
    GEN_ENG[PL_GRIDS - PL_STARS].compile = sw_gr_compile;
    GEN_ENG[PL_GRIDS - PL_STARS].release = sw_gr_release;
    set_pl(0, PL_TURING, 0);
    tg_start();
    tg_run_blocks(2u * TG_L16);
    TG_CHECK(tg_S.gen[0].pl == PL_TURING && tg_S.gen[0].ready && tg_S.gen[0].eng[0] == 0xDEADu);
    set_pl(0, PL_GRIDS, 0);                                               /* stored GRIDS on a synth: reads OFF */
    tg_run_blocks(2u * TG_L16);
    TG_CHECK(tg_S.gen[0].pl == PL_TURING);                                /* (the state still belongs to TURING) */
    tu0 = sw_tu_rel;
    gr0 = sw_gr_rel;
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;                                   /* a kit: GRIDS is in force, no player change */
    tg_run_blocks(2u * TG_L16);
    TG_CHECK(tg_S.gen[0].pl == PL_GRIDS && tg_S.gen[0].ready);
    TG_CHECK(sw_tu_rel > tu0);                                            /* TURING let its own bookkeeping go */
    TG_CHECK(sw_seen == 0u);                                              /* GRIDS compiled over cleared words */
    (void)gr0;
    printf("ok %s\n", tg_cur);
}

/* divisions lock to the song position (owner decision 2026-10-30, replacing the entry-relative acc of addendum 3): entering a
 * player mid-bar makes one call at once, then the calls fall on the division's grid of the song (n % tps == 0); a stop in the
 * middle of a sixteenth and a continue keep that grid */
static void t_entry_phase(void)
{
    int i;
    tg_cur = "entry_phase";
    tg_reset();
    plug();
    tg_start();
    tg_run_blocks(2u * TG_L16);
    set_pl(0, PL_TURING, 2);                                              /* a quarter (96 ticks), entered off the beat */
    tg_run_blocks(20u * TG_L16);
    TG_CHECK(st_call[0] >= 4);
    TG_CHECK(st_n[0][0] % 96u != 0);                                      /* the first call at once, where the player was entered */
    for (i = 1; i < st_call[0] && i < 4096; i++) {
        TG_CHECK(st_n[0][i] % 96u == 0);                                  /* then on the song's quarters */
        if (i > 1)
            TG_CHECK(st_n[0][i] - st_n[0][i - 1] == 96u);
    }
    printf("ok %s\n", tg_cur);
}
static void t_continue_phase(void)
{
    int i, n0;
    tg_cur = "continue_phase";
    tg_reset();
    plug();
    set_pl(0, PL_TURING, 2);
    tg_start();
    tg_run_blocks(6u * TG_L16 + TG_L16 / 2u);                             /* stop in the middle of a sixteenth */
    tg_stop();
    n0 = st_call[0];
    seq_start(&tg_S, 0);                                                  /* continue */
    tg_step_once(0);
    tg_run_blocks(12u * TG_L16);
    TG_CHECK(st_call[0] > n0);
    for (i = 0; i < st_call[0] && i < 4096; i++)
        TG_CHECK(st_n[0][i] % 96u == 0);                                  /* every call on the song's quarters, before and after */
    printf("ok %s\n", tg_cur);
}

static void t_types(void)
{
    int t;
    tg_cur = "types";
    TG_CHECK(GEN_NOTE_MAX == 6 && GEN_ENG_WORDS == 32 && GEN_ENG_N == 7 + MOD_FUGUE && GEN_Q_MAX == 128);   /* (8: the
                                                  * fugue's row, with its module) */   /* (5: Nebula's stub, Task 6) */
    TG_CHECK(sizeof(((gen_rt_t *)0)->eng) == 128);
    TG_CHECK(offsetof(gen_rt_t, eng) == 0 && offsetof(gen_rt_t, st) == 0 && offsetof(gen_rt_t, cfg) >= sizeof(con_state_t));
    tg_reset();
    TG_CHECK(seq_gen_dropped(&tg_S) == 0 && seq_gen_budget_dropped(&tg_S) == 0 && seq_gen_off_dropped(&tg_S) == 0);
    for (t = -2; t < NTRK + 2; t++)
        TG_CHECK(seq_gen_notes_dropped(&tg_S, t) == 0);
    TG_CHECK(tg_S.gen_n == 0 && tg_S.gen_restart_req == 0 && tg_S.gen_restart_now == 0);
    for (t = 0; t < NTRK; t++)
        TG_CHECK(tg_S.gen[t].acc == 0 && tg_S.gen[t].pl == 0 && !tg_S.gen[t].ready && !tg_S.gen[t].fire_now && !tg_S.gen[t].hold_n);
    seq_gen_restart(&tg_S, 3, 1);
    TG_CHECK(tg_S.gen_restart_req == 8u && tg_S.gen_restart_now == 8u);
    seq_gen_restart(&tg_S, 5, 0);
    TG_CHECK(tg_S.gen_restart_req == 0x28u && tg_S.gen_restart_now == 8u);
    seq_gen_restart(&tg_S, -1, 1);
    seq_gen_restart(&tg_S, NTRK, 1);
    TG_CHECK(tg_S.gen_restart_req == 0x28u && tg_S.gen_restart_now == 8u);   /* a bad track is ignored */
    printf("ok %s\n", tg_cur);
}

int main(void)
{
    t_types();
    t_eff();
    t_follow();
    t_release_clear();
    t_restart();
    t_steps();
    t_acc();
    t_hot_edit();
    t_fire_now();
    t_mute();
    t_grids_due();
    t_reset_continue();
    t_ext_acc();
    t_order();
    t_engine_switch();
    t_entry_phase();
    t_continue_phase();
    printf("gen_plumb: all ok\n");
    return 0;
}
