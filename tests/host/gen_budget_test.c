/* SPDX-License-Identifier: GPL-3.0-only */
/* The shared per-block note budget GEN_NOTE_MAX (addendum 3.2, D-CPU): stub engines ask for K moving notes (or kit hits) on
 * every track at every call; eight aligned tracks fire in one block. At the shipped constant (6) and at 5 (the formula's value
 * at 320 MHz; the script builds both) exactly GEN_NOTE_MAX are accepted per block, the rest are dropped whole and counted, the
 * losers rotate with step_tick mod 8, and a replay from the top is identical. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#define GEN_ENG_QUAL                  /* the engine table is writable: the tests plug their stub engines into it */
#include "seq.c"
#include "gen_harness.h"

#define MINI(a, b) ((a) < (b) ? (a) : (b))

static int bs_k, bs_gate;
static int bs_req, bs_ok;
static uint32_t bs_cell[NTRK];
static int bs_n[NTRK];                 /* calls so far, per track */
static int bs_ok_at[256];              /* accepted notes of the c-th call, all tracks together */
static uint8_t bs_ok_t[NTRK][256];     /* accepted notes of track t at its c-th call */

static void bs_nop(seq_t *s, int t) { (void)s; (void)t; }
static void bs_done(int t, int ok)
{
    int c = bs_n[t]++;
    bs_ok += ok;
    if (c < 256) {
        bs_ok_at[c] += ok;
        bs_ok_t[t][c] = (uint8_t)ok;
    }
}
static void bs_call(seq_t *s, int t, const seq_sink_t *o)        /* bs_k notes on moving cells (distinct tags) */
{
    int i, ok = 0;
    for (i = 0; i < bs_k; i++) {
        uint32_t cell = bs_cell[t]++ & 127u;
        bs_req++;
        ok += gen_play_note(s, t, TAG_GEN | cell, 40 + t * 3 + (int)(cell & 15u), 100, bs_gate, o);
    }
    bs_done(t, ok);
}
static void bk_call(seq_t *s, int t, const seq_sink_t *o)        /* bs_k kit hits on moving sounds */
{
    int i, ok = 0;
    for (i = 0; i < bs_k; i++) {
        uint32_t cell = bs_cell[t]++;
        bs_req++;
        ok += gen_play_hit(s, t, (int)(cell % NDRUM), 100, bs_gate, o);
    }
    bs_done(t, ok);
}
/* tracks 0..tracks-1 run TURING (synth, or kit) with the stub; k notes a call; gate in ticks (0 holds) */
static void bs_setup(int kit, int tracks, int k, int gate)
{
    int t;
    gen_eng_t e;
    gen_t g;
    tg_reset();
    e.compile = bs_nop;
    e.init = bs_nop;
    e.call = kit ? bk_call : bs_call;
    e.release = 0;
    GEN_ENG[PL_TURING - PL_STARS] = e;
    bs_k = k;
    bs_gate = gate;
    bs_req = bs_ok = 0;
    memset(bs_cell, 0, sizeof bs_cell);
    memset(bs_n, 0, sizeof bs_n);
    memset(bs_ok_at, 0, sizeof bs_ok_at);
    memset(bs_ok_t, 0, sizeof bs_ok_t);
    gen_defaults(&g, GK_TURING, kit);
    for (t = 0; t < tracks; t++) {
        if (kit)
            tg_par[t][TP_ENGINE] = EG_DRUMLINE;
        TG_CHECK(gen_store(&tg_P, t, &g) == 0);
        tg_par[t][TP_PLAYER] = PL_TURING;
    }
}
static int gen_ons(void)
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_ON && GEN_IS_TAG(tg_ev[i].tag);
    return n;
}
static int gen_offs(void)
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_OFF && GEN_IS_TAG(tg_ev[i].tag);
    return n;
}
static int disp_sum(void)
{
    int t, n = 0;
    for (t = 0; t < NTRK; t++)
        n += seq_gen_notes_dropped(&tg_S, t);
    return n;
}

/* exactly min(requested, GEN_NOTE_MAX) are accepted in every block; the rest are dropped whole and counted; no note-on without its off */
static void t_cap(void)
{
    static const int cfg[3][2] = {{8, 3}, {2, 3}, {4, 3}};         /* tracks, notes per track and call */
    int i, c, t, calls;
    tg_cur = "cap";
    for (i = 0; i < 3; i++) {
        int req = cfg[i][0] * cfg[i][1], want = MINI(req, GEN_NOTE_MAX);
        bs_setup(0, cfg[i][0], cfg[i][1], 36);
        tg_start();
        tg_run_blocks(24u * TG_L16);
        calls = bs_n[0];
        TG_CHECK(calls >= 22 && calls <= 25);
        for (c = 0; c < calls; c++)
            TG_CHECK(bs_ok_at[c] == want);                          /* the budget starts again every block */
        TG_CHECK(bs_req == req * calls && bs_ok == want * calls);
        TG_CHECK(bs_req - bs_ok == (int)seq_gen_budget_dropped(&tg_S));
        TG_CHECK(seq_gen_dropped(&tg_S) == 0 && seq_gen_off_dropped(&tg_S) == 0);   /* nothing else refused */
        TG_CHECK(disp_sum() == bs_req - bs_ok);                      /* and shown, per track */
        TG_CHECK(gen_ons() == bs_ok);
        TG_CHECK(tg_S.gen_n <= GEN_NOTE_MAX);
        tg_stop();
        TG_CHECK(gen_offs() == gen_ons());                           /* a dropped note has no on and no off, an accepted one has both */
        for (t = 0; t < NTRK; t++)
            TG_CHECK(tg_S.t[t].off_mask == 0);
        TG_CHECK(seq_gen_budget_dropped(&tg_S) == bs_req - bs_ok && disp_sum() == bs_req - bs_ok);   /* (a stop keeps the counts) */
        for (t = 0; t < NTRK; t++)
            tg_par[t][TP_PLAYER] = PL_OFF;                           /* no calls at the restart: only the reset is seen */
        tg_start();                                                  /* the display counts clear at play-from-top, the totals do not */
        TG_CHECK(disp_sum() == 0 && seq_gen_budget_dropped(&tg_S) == bs_req - bs_ok);
    }
    printf("ok %s (GEN_NOTE_MAX %d)\n", tg_cur, GEN_NOTE_MAX);
}

/* the losers rotate: over any 8 consecutive calls every track wins exactly GEN_NOTE_MAX times (8 if the budget covers them all);
 * a replay from the top gives the same accepted pattern */
static void t_rotation(void)
{
    static uint8_t first[NTRK][256];
    int c, t, w, sum, calls, want;
    tg_cur = "rotation";
    bs_setup(0, 8, 1, 36);
    tg_start();
    tg_run_blocks(24u * TG_L16);
    calls = bs_n[0];
    want = MINI(8, GEN_NOTE_MAX);
    TG_CHECK(calls >= 22);
    for (c = 0; c < calls; c++)
        TG_CHECK(bs_ok_at[c] == want);
    for (w = 0; w < 2; w++)
        for (t = 0; t < NTRK; t++) {
            sum = 0;
            for (c = 8 * w; c < 8 * w + 8; c++)
                sum += bs_ok_t[t][c];
            TG_CHECK(sum == want);
        }
    memcpy(first, bs_ok_t, sizeof first);
    bs_setup(0, 8, 1, 36);
    tg_start();
    tg_run_blocks(24u * TG_L16);
    TG_CHECK(bs_n[0] == calls && memcmp(first, bs_ok_t, sizeof first) == 0);
    printf("ok %s\n", tg_cur);
}

/* kit hits count one unit each, merged or not: eight kits, two hits each */
static void t_kit(void)
{
    int c, calls, want;
    tg_cur = "kit";
    bs_setup(1, 8, 2, 12);
    tg_start();
    tg_run_blocks(24u * TG_L16);
    calls = bs_n[0];
    want = MINI(16, GEN_NOTE_MAX);
    TG_CHECK(calls >= 22);
    for (c = 0; c < calls; c++)
        TG_CHECK(bs_ok_at[c] == want);
    TG_CHECK(tg_count(E_DRUM, -1) == bs_ok && bs_req - bs_ok == (int)seq_gen_budget_dropped(&tg_S));
    tg_stop();
    TG_CHECK(tg_count(E_DOFF, -1) == tg_count(E_DRUM, -1));           /* every accepted hit ended once */
    printf("ok %s\n", tg_cur);
}

/* fairness at every division and with fewer than eight tracks (review finding: a start at step_tick mod 8 starved the last
 * tracks at half and bar divisions, and biased three tracks at a sixteenth): over 120 calls, a whole number of rotations for
 * 3, 5 and 8 tracks, the accepted notes per track differ by at most K and no track is starved */
static void t_fair(void)
{
    static const int ntr[3] = {3, 5, 8};
    static char what[64];
    int a, d, k, t, c;
    for (a = 0; a < 3; a++)
        for (d = 0; d <= 4; d++)
            for (k = 1; k <= 3; k++) {
                const int calls = 120;
                int tot, mn = 1 << 30, mx = 0, sum = 0, want = MINI(ntr[a] * k, GEN_NOTE_MAX);
                uint32_t tps = GEN_DIV_TICKS[d];
                snprintf(what, sizeof what, "fair: %d tracks, division %d, K %d", ntr[a], d, k);
                tg_cur = what;
                bs_setup(0, ntr[a], k, 12);
                for (t = 0; t < ntr[a]; t++)
                    gen_fd_put(tg_P.gen.rec[t], GK_TURING, GFT_DIV, (uint32_t)d);
                tg_start();
                tg_run_blocks((uint32_t)calls * (tps / 24u) * TG_L16 + TG_L16 / 2u);
                TG_CHECK(bs_n[0] >= calls);
                for (t = 0; t < ntr[a]; t++) {
                    tot = 0;
                    for (c = 0; c < calls; c++)
                        tot += bs_ok_t[t][c];
                    sum += tot;
                    mn = tot < mn ? tot : mn;
                    mx = tot > mx ? tot : mx;
                }
                TG_CHECK(sum == want * calls);                      /* the budget is used in full ... */
                TG_CHECK(mn > 0 && mx - mn <= k);                   /* ... and shared: nobody starves, nobody is favoured */
            }
    printf("ok fair (GEN_NOTE_MAX %d)\n", GEN_NOTE_MAX);
}

#ifdef GB_NEB
#ifndef CON_COUNT
#error "the Nebula build counts ops: -DGB_NEB -DCON_COUNT"
#endif
/* ---- Nebula (the Nebula round, Task 11): the speed cap and the particle loop's cost, on the engine alone ---- */
#include "con_spin_inputs.h"                  /* the cost model's inputs (pinned by tests/fixtures/con_spin_inputs.txt) */
#define NB_TPB (BLOCK_FRAMES / SAMPLE_RATE / (60.0 / (BPM_WORST * 96.0)))   /* ticks a block at 300 BPM: 2.786 */
static void nb_cfg(neb_cfg_t *c, int n, int rate, int sigma, int dens, int poly)
{
    neb_params_t p;
    memset(&p, 0, sizeof p);
    p.n = (uint8_t)n;
    p.rate = (uint8_t)rate;
    p.sigma_pct = (uint8_t)sigma;
    p.dens = (uint8_t)dens;
    p.octs = 3;
    p.oct = 4;
    p.trk = 1;
    p.scale_mask = 0xFFFu;
    p.vcap = (uint8_t)poly;                   /* (no drone: the particles' poly is the voice cap, at most NEB_POLY) */
    neb_cfg_build(c, &p);
}

/* the cap (neb_rate_cap: about 3 expected fires a block at 300 BPM): at the top speed request, the effective index's mean
 * particle fires (crossings past the density gate, before the polyphony cap) a block at 300 BPM is <= 3, at (64, 100) and
 * across counts, densities and spreads. 256k ticks: every particle crosses hundreds of times at the capped speeds. */
static void t_neb_expected_fires(void)
{
    static const int N[] = {64, 48, 32, 16, 8, 1}, D[] = {100, 75, 50, 10};
    static const int S[] = {0, 30, 50};
    unsigned a, b, k;
    double worst = 0.0, at64 = 0.0;
    tg_cur = "neb_expected_fires";
    for (a = 0; a < sizeof N / sizeof N[0]; a++)
        for (b = 0; b < sizeof D / sizeof D[0]; b++)
            for (k = 0; k < sizeof S / sizeof S[0]; k++) {
                static neb_state_t st;
                neb_cfg_t c;
                neb_event_t ev[NEB_POLY];
                uint32_t cr[2], rng = 1, tick;
                const uint32_t T = 1u << 18;
                long fires = 0;
                double per_block;
                nb_cfg(&c, N[a], NEB_RATE_N - 1, S[k], D[b], NVOICE_TRK);
                neb_reset(&st);
                for (tick = 0; tick < T; tick++) {
                    uint32_t m;
                    neb_tick(&st, &c, tick, &rng, ev, cr);
                    for (m = cr[0]; m; m &= m - 1u) fires++;
                    for (m = cr[1]; m; m &= m - 1u) fires++;
                }
                per_block = (double)fires / (double)T * NB_TPB;
                if (per_block > worst)
                    worst = per_block;
                if (N[a] == 64 && D[b] == 100) {
                    if (per_block > at64)
                        at64 = per_block;
                    printf("  (64, 100) spread %2d: idx_eff %u, %.3f fires a block at 300 BPM\n", S[k], (unsigned)c.idx_eff, per_block);
                }
                TG_CHECK(per_block <= 3.0);
            }
    printf("ok %s (64 particles at 100 %%: %.3f a block at most; %.3f over the sweep)\n", tg_cur, at64, worst);
}

/* neb_tick's cost: the con_cnt counters (Task 5's CNT(), constellation.c's cost model) weighted as the model's nominal row
 * (seq-port/constellation/cost_model.py scenario B: mul 3, load 2, alu 1, store 1, branch 2, x 1.3, the row that gives
 * con_spin_inputs.h TICK_CYCLES), cold = x TICK_COLD. 64 particles at the top speed request (capped), spread 50, density 100,
 * poly NEB_POLY (no drone: the most events a tick), 64 bars of ticks. The envelope (controller ruling, Task 11; the profile's 3,200
 * was a model estimate, measured 4,097 mean / 5,983 worst): <= 4,300 cycles a track-tick cold on average, <= 6,300 worst
 * (64 particles); the worst block (three ticks: 2.79 a block at 300 BPM) is printed.
 * [MEASURED-LATER: tools/perf_read.py PR_SEQ on the unit; these are host op counts through the plan-time weights.] */
static double nb_cyc(const uint32_t d[5]) { return (3.0 * d[0] + d[1] + 2.0 * d[2] + d[3] + 2.0 * d[4]) * 1.3 * TICK_COLD; }
static void t_neb_cpu_ops(void)
{
    static const int C[3][4] = {{64, NEB_RATE_N - 1, 50, 100}, {16, NEB_RATE_N - 1, 50, 100}, {16, NEB_RATE_DEF, 30, 75}};
    double mean64 = 0.0, worst64 = 0.0;
    unsigned a;
    tg_cur = "neb_cpu_ops";
    {   /* the weights are the model's: its UI-max busy Stars row (cost_model.txt) gives TICK_CYCLES */
        static const double ROW[5] = {48.1, 229.3, 64.6, 31.3, 56.7};
        double c = (3.0 * ROW[0] + ROW[1] + 2.0 * ROW[2] + ROW[3] + 2.0 * ROW[4]) * 1.3;
        TG_CHECK(c > TICK_CYCLES - 0.5 && c < TICK_CYCLES + 0.5);
    }
    for (a = 0; a < 3; a++) {
        static neb_state_t st;
        neb_cfg_t c;
        neb_event_t ev[NEB_POLY];
        uint32_t cr[2], rng = 1, tick, before[5], d[5];
        const uint32_t T = 64u * 16u * 24u;
        double sum = 0.0, worst = 0.0, best = 1e9, w3 = 0.0, last[3] = {0.0, 0.0, 0.0}, mean, blk_pct;
        int j, evs = 0;
        nb_cfg(&c, C[a][0], C[a][1], C[a][2], C[a][3], NEB_POLY);
        TG_CHECK(c.poly == NEB_POLY);
        neb_reset(&st);
        for (tick = 0; tick < T; tick++) {
            double cyc;
            memcpy(before, con_cnt, sizeof before);
            evs += neb_tick(&st, &c, tick, &rng, ev, cr);
            for (j = 0; j < 5; j++)
                d[j] = con_cnt[j] - before[j];
            cyc = nb_cyc(d);
            sum += cyc;
            worst = cyc > worst ? cyc : worst;
            best = cyc < best ? cyc : best;
            last[tick % 3u] = cyc;
            if (last[0] + last[1] + last[2] > w3)
                w3 = last[0] + last[1] + last[2];
        }
        mean = sum / (double)T;
        blk_pct = 100.0 * mean * NB_TPB / (BLOCK_FRAMES / SAMPLE_RATE * CORE_MHZ * 1e6);
        printf("  %d particles, speed %d (idx_eff %u), spread %d, density %d (%d events): cycles a tick cold: mean %.0f, fewest %.0f, "
               "worst %.0f, worst 3 ticks %.0f; %.3f %% of a block a track at 300 BPM, %.0f MHz\n", C[a][0], C[a][1],
               (unsigned)c.idx_eff, C[a][2], C[a][3], evs, mean, best, worst, w3, blk_pct, CORE_MHZ);
        TG_CHECK(evs > 0);
        if (a == 0)
            mean64 = mean, worst64 = worst;
    }
    TG_CHECK(mean64 <= 4300.0 && worst64 <= 6300.0);   /* the envelope (ruling, Task 11): 0.6 % of a block a track at 300 BPM */
    printf("ok %s (64 particles: %.0f cycles a tick cold on average, %.0f worst)\n", tg_cur, mean64, worst64);
}
#endif

int main(void)
{
#ifdef GB_NEB                                 /* (the Nebula build: -DGB_NEB -DCON_COUNT, gen_budget_test.sh) */
    t_neb_expected_fires();
    t_neb_cpu_ops();
    printf("gen_budget: nebula ok\n");
#else
    t_cap();
    t_rotation();
    t_fair();
    t_kit();
    printf("gen_budget: all ok (GEN_NOTE_MAX %d)\n", GEN_NOTE_MAX);
#endif
    return 0;
}
