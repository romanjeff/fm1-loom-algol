/* SPDX-License-Identifier: GPL-3.0-only */
/* The Nebula round, Task 7: Nebula's particles play live in the sequencer (seq.c gen_neb_tick), sharing Stars' quantize queue
 * by position (gen_q_due / gen_q_push, factored out of gen_stars_tick). Selectable on a synth from Task 12; the tests
 * store PL_NEBULA (7) in TP_PLAYER directly.
 *
 * The builds (gen_neb_test.sh):
 *   - the main build (the shipped GEN_NOTE_MAX): the transport tests;
 *   - -DNT_ARITH -DGEN_NOTE_MAX=65535: t_neb_quant100 and t_neb_queued_gate, which drive gen_neb_tick straight with the
 *     budgets cleared each call (as gen_quant_test's arithmetic build), so only the quantize queue decides;
 *   - -DNT_BUDGET1 -DGEN_NOTE_MAX=1: t_neb_budget_wait only;
 *   - -DNT_REF: t_stars_queue_unchanged only, printing the Stars event-log hash (how its reference was recorded, on the
 *     seq.c from before the refactor). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
static void nt_trace(const seq_t *s, int t, const gtrk_t *g);
#define GEN_TRACE(s, t, g) nt_trace((s), (t), (g))
static void nt_snap_hook(void);
#define GEN_SNAP_HOOK() nt_snap_hook()
#define TG_QUANT 0                            /* notes at their crossing tick unless a test sets QUANT */
#include "seq.c"
#include "gen_harness.h"
#include "con_tables.h"                       /* (the stress test picks the catalog with the most stars) */

#if defined(NT_ARITH) && GEN_NOTE_MAX < 64
#error "build with -DGEN_NOTE_MAX=65535: the arithmetic tests isolate the quantize queue from the note budget"
#endif

/* the trace: each generator tick, its song position and where the event log stood when it fired (its events follow) */
static int nt_tick_nev[TG_NTICK];
static uint32_t nt_tick_n[TG_NTICK];
static uint8_t nt_tick_dr[TG_NTICK];   /* a Nebula track's drone voices sounding before the tick (0: no state yet: the tick builds it) */
static void nt_trace(const seq_t *s, int t, const gtrk_t *g)
{
    nt_tick_nev[tg_ntick] = tg_nev;
    nt_tick_n[tg_ntick] = g->s * GEN_TICKS + g->k;
    nt_tick_dr[tg_ntick] = (uint8_t)(s->gen[t].ready && s->gen[t].pl == PL_NEBULA ? s->gen[t].dr_on : 0u);
    tg_trace(s, t, g);
}

static uint32_t nt_fold(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t nt_hash_log(uint32_t h)
{
    int i;
    for (i = 0; i < tg_nev; i++) {
        const tg_ev_t *e = &tg_ev[i];
        h = nt_fold(h, (uint32_t)e->kind);
        h = nt_fold(h, e->t);
        h = nt_fold(h, (uint32_t)e->trk);
        h = nt_fold(h, (uint32_t)e->a);
        h = nt_fold(h, (uint32_t)e->b);
        h = nt_fold(h, (uint32_t)e->c);
        h = nt_fold(h, e->tag);
    }
    return h;
}

/* ---- t_stars_queue_unchanged: gen_stars_tick over Stars traces gives the event log it gave before the refactor ---- */
/* Recorded with -DNT_REF on the seq.c of Task 6 (scratch 28e8c45), before gen_q_due / gen_q_push existed (fix round 1: with
 * the 6-voice sink, a fill window and a groove amount added). */
#define NT_STARS_REF 0xedbb5ccau
typedef struct { int spin, quant, gate, entropy, kit, extra; } nt_sc_t;
static unsigned nt_sdrops;   /* the budget refusals over the traces (the shared budgets were spent: due entries waited) */
/* a sink with a 6-voice cap (G3 on, as the device), and the harness's split-at-events run through any sink */
static int nt_voices6(void *x, int trk) { (void)x; (void)trk; return NVOICE_TRK; }
static seq_sink_t nt_sink6;
static void nt_run_o(uint32_t n, const seq_sink_t *o)
{
    seq_advance(&tg_S, 0, o);
    while (n) {
        uint32_t k = seq_until_event(&tg_S, n);
        tg_now += k;
        tg_adv++;
        seq_advance(&tg_S, k, o);
        n -= k;
    }
}
static void nt_run_blocks_o(uint32_t n, const seq_sink_t *o)
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u;
        nt_run_o(b, o);
        n -= b;
    }
}
static uint32_t nt_stars_traces(void)
{
    static const nt_sc_t C[] = {
        {120, 0, 50, 0, 0, 0},  {120, 100, 50, 0, 0, 0}, {165, 50, 50, 30, 0, 0}, {165, 100, 100, 0, 0, 0},
        {200, 100, 50, 0, 1, 0}, {200, 70, 100, 30, 0, 0},
        /* extra: the 6-voice sink (G3's make-room), the project's groove at amount 60 (the velocity groove at the sounding
         * tick, the timing on the lines) and a fill window (BUILD on track 1: due entries sound nothing) */
        {165, 100, 50, 0, 0, 1}, {200, 50, 100, 30, 0, 1}, {200, 100, 50, 0, 1, 1},
    };
    uint32_t h = 2166136261u;
    unsigned c;
    nt_sink6 = tg_sink;
    nt_sink6.voices = nt_voices6;
    for (c = 0; c < sizeof C / sizeof C[0]; c++) {
        int t, k;
        const seq_sink_t *o = C[c].extra ? &nt_sink6 : &tg_sink;
        tg_reset();
        if (C[c].extra)
            tg_S.groove_type = 1;
        for (t = 0; t < 4; t++) {             /* four Stars tracks: the shipped GEN_NOTE_MAX makes due entries wait */
            tg_sp_t p = TG_SP0;
            p.catalog = 20 + t;
            p.spin = C[c].spin - 10 * t;
            p.gate = C[c].gate;
            p.entropy = C[c].entropy;
            p.poly = 8;
            tg_par[t][TP_PLAYER] = PL_STARS;
            if (C[c].kit && t == 0) {
                gen_t g;
                tg_par[t][TP_ENGINE] = EG_DRUMLINE;
                gen_defaults(&g, GK_STARS, 1);
                tg_fill(&g, &p);
                TG_CHECK(gen_store(&tg_P, t, &g) == 0);
            } else
                tg_stars(t, &p);
            for (k = 0; k < NPATT; k++) {
                tg_P.pat[t][k].quant = (uint8_t)C[c].quant;
                if (C[c].extra)
                    tg_P.pat[t][k].groove = 60;
            }
        }
        tg_start();
        nt_run_blocks_o(6u * 16u * TG_L16, o);
        if (C[c].extra)
            seq_punch_key(&tg_S, PX_BUILD, 1, 1);   /* a fill window on track 1 */
        nt_run_blocks_o(2u * 16u * TG_L16, o);
        if (C[c].extra)
            seq_punch_key(&tg_S, PX_BUILD, 0, 1);
        tg_S.mute |= 1u;                      /* the mute path: the queue stays, its entries are ghosts when due */
        nt_run_blocks_o(2u * 16u * TG_L16, o);
        tg_S.mute &= (uint16_t)~1u;
        nt_run_blocks_o(6u * 16u * TG_L16, o);
        tg_stop();
        TG_CHECK(tg_count(E_ON, -1) + tg_count(E_DRUM, -1) > 200);
        nt_sdrops += seq_gen_budget_dropped(&tg_S);
        h = nt_fold(nt_hash_log(h), (uint32_t)tg_nev);
    }
    return h;
}
static void t_stars_queue_unchanged(void)
{
    uint32_t h;
    tg_cur = "stars_queue_unchanged";
    h = nt_stars_traces();
#ifdef NT_REF
    printf("NT_STARS_REF 0x%08xu\n", (unsigned)h);
#else
    TG_CHECK(h == NT_STARS_REF);
#endif
    printf("ok %s (0x%08x, %u budget refusals)\n", tg_cur, (unsigned)h, nt_sdrops);
}

#ifndef NT_REF
/* ---- Nebula ---- */
#define NT_TRK 1                              /* T2 */
typedef struct { int count, rate, spread, dens, octs, oct; } nt_np_t;   /* oct as stored (0..10: shown -1..9) */
/* the drone's knobs (Task 10): level 0..100, chord 0..14, degree 0..11, inversion, pulse 0..5 */
typedef struct { int level, chord, degree, inv, pulse; } nt_dr_t;
static const nt_dr_t NT_NODRONE = {0, 0, 0, 0, 0};
static void nt_neb_rec_d(int trk, const nt_np_t *p, const nt_dr_t *d)
{
    gen_t g;
    gen_defaults(&g, GK_NEBULA, 0);
    g.ne.drone = (uint8_t)d->level;
    g.ne.chord = (uint8_t)d->chord;
    g.ne.degree = (uint8_t)d->degree;
    g.ne.inv = (uint8_t)d->inv;
    g.ne.pulse = (uint8_t)d->pulse;
    if (p) {
        g.ne.count = (uint8_t)p->count;
        g.ne.rate = (uint8_t)p->rate;
        g.ne.spread = (uint8_t)p->spread;
        g.ne.dens = (uint8_t)p->dens;
        g.ne.octs = (uint8_t)p->octs;
        g.ne.oct = (uint8_t)p->oct;
    }
    TG_CHECK(gen_store(&tg_P, trk, &g) == 0);
}
/* the particle tests run without the drone (its default level is 70: the drone tests below turn it on) */
static void nt_neb_rec(int trk, const nt_np_t *p) { nt_neb_rec_d(trk, p, &NT_NODRONE); }
static void nt_quant(int trk, int q)
{
    int k;
    for (k = 0; k < NPATT; k++)
        tg_P.pat[trk][k].quant = (uint8_t)q;
}
/* the engine's configuration built here from the record, apart from seq.c's compile (the defaults: key C, scale 0) */
static void nt_cfg(int trk, int vcap, neb_cfg_t *c)
{
    gen_t g;
    neb_params_t p;
    gen_load(&tg_P, trk, GK_NEBULA, 0, &g);
    memset(&p, 0, sizeof p);
    p.n = g.ne.count;
    p.rate = g.ne.rate;
    p.sigma_pct = g.ne.spread;
    p.dens = g.ne.dens;
    p.octs = g.ne.octs;
    p.oct = (int8_t)(g.ne.oct - 1);
    p.root = (uint8_t)(tg_S.brain_key % 12);
    p.trk = (uint8_t)trk;
    p.scale_mask = BRAIN_SCALE[tg_S.brain_scale < NBS ? tg_S.brain_scale : 0];
    p.drone_n = 0;
    p.vcap = (uint8_t)vcap;
    neb_cfg_build(c, &p);
}
static void nt_setup(const nt_np_t *p, int quant)
{
    tg_reset();
    tg_par[NT_TRK][TP_PLAYER] = PL_NEBULA;
    nt_neb_rec(NT_TRK, p);
    nt_quant(NT_TRK, quant);
}
static int nt_pop(uint32_t m) { int n = 0; for (; m; m &= m - 1u) n++; return n; }

/* the defaults, 64 bars at 120 BPM: the note-ons are a direct neb_tick run's events (pitch, vel, particle, tick) and each
 * note-off comes neb_gate x tq later */
static void t_neb_plays_engine(void)
{
    static neb_state_t st;
    neb_cfg_t c;
    uint32_t rng = NT_TRK, n_expect = 0, tq;
    int i, j, total = 0, offs = 0, m;
    tg_cur = "neb_plays_engine";
    nt_setup(0, 0);
    tg_start();
    tg_run_blocks(64u * 16u * TG_L16);
    nt_cfg(NT_TRK, NVOICE_TRK, &c);
    neb_reset(&st);
    tq = gen_tq(&tg_S);
    for (i = 0, m = 0; i < tg_ntick; i++) {
        neb_event_t ev[NEB_POLY];
        uint32_t cr[2];
        int cnt, e, k = 0, end;
        if (tg_tick[i].t != NT_TRK)
            continue;
        TG_CHECK(nt_tick_n[i] == n_expect);   /* the song positions from 0, one a tick */
        cnt = neb_tick(&st, &c, n_expect, &rng, ev, cr);
        n_expect++;
        end = tg_nev;
        for (j = i + 1; j < tg_ntick; j++)
            if (tg_tick[j].t == NT_TRK) {
                end = nt_tick_nev[j];
                break;
            }
        for (e = nt_tick_nev[i]; e < end; e++) {
            const tg_ev_t *x = &tg_ev[e];
            if (x->kind != E_ON || x->trk != NT_TRK)
                continue;
            TG_CHECK(k < cnt);
            TG_CHECK(x->tag == (TAG_GEN | ev[k].i) && x->a == ev[k].pitch && x->b == ev[k].vel);
            {   /* its off: neb_gate x tq after its on (Q8 samples; the log is in whole samples, a note-on is logged at the end
                 * of the advance that served its tick and an off at the block it falls in) */
                int f;
                int64_t tick_q8 = (int64_t)tg_tick[i].now * 256 + tg_tick[i].next;   /* the tick's time (the trace: now + next) */
                TG_CHECK((int64_t)x->t * 256 >= tick_q8 - (int64_t)SEQ_DUE && (int64_t)x->t * 256 <= tick_q8 + 257 * 256);
                for (f = e + 1; f < tg_nev; f++)
                    if (tg_ev[f].kind == E_OFF && tg_ev[f].trk == NT_TRK && tg_ev[f].tag == x->tag)
                        break;
                if (f < tg_nev) {
                    int64_t late = (int64_t)tg_ev[f].t * 256 - (int64_t)x->t * 256 - (int64_t)neb_gate(c.idx_eff, neb_k(&c, c.ofs + ev[k].i)) * tq;
                    TG_CHECK(late >= -(int64_t)SEQ_DUE && late <= 257 * 256);   /* (served at the block it falls in, SEQ_NEAR early at most) */
                    offs++;
                }
            }
            k++;
        }
        TG_CHECK(k == cnt);
        total += cnt;
        m++;
    }
    TG_CHECK(m > 64 * 16 * 24 - 48 && total > 30);
    TG_CHECK(offs >= total - 8);
    TG_CHECK(tg_count(E_ON, NT_TRK) == total);
    printf("ok %s (%d ticks, %d notes, %d offs)\n", tg_cur, m, total, offs);
}

/* ---- the direct drive (as gen_quant_test): one gen_neb_tick a call at song position n, the budgets cleared each call
 * unless asked; at density 100 the cloud moves the same whatever n is ---- */
static int nt_clear_budget = 1;
static void nt_tick(int trk, uint32_t n, const seq_sink_t *o)
{
    tg_now = n;
    if (nt_clear_budget) {
        tg_S.gen_n = 0;
        tg_S.gen_q = 0;
    }
    gen_neb_tick(&tg_S, trk, n, o);
}
static const nt_np_t NT_FAST = {64, 106, 30, 100, 3, 5};   /* (speed 106: under the cap of 64 particles at 100 %) */
#define NT_REFN 20000
typedef struct { uint32_t n, tag; int note, vel; } nt_note_t;
static nt_note_t nr[NT_REFN], rf[NT_REFN];
static int nr_n, rf_n;
static void nt_collect(int trk)
{
    int i;
    nr_n = 0;
    for (i = 0; i < tg_nev && nr_n < NT_REFN; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == trk) {
            nr[nr_n].n = tg_ev[i].t;
            nr[nr_n].tag = tg_ev[i].tag;
            nr[nr_n].note = tg_ev[i].a;
            nr[nr_n].vel = tg_ev[i].b;
            nr_n++;
        }
}
/* the drives use the 6-voice sink (nt_sink6): G3 (gen_make_room) keeps the pending offs under R-OFF as on the device */
static void nt_drive(const nt_np_t *p, int quant, uint32_t n0, int calls)
{
    int i;
    nt_sink6 = tg_sink;
    nt_sink6.voices = nt_voices6;
    nt_setup(p, quant);
    tg_S.gen_six = 24u * 230u << 8;
    for (i = 0; i < calls; i++)
        nt_tick(NT_TRK, n0 + (uint32_t)i, &nt_sink6);
    nt_collect(NT_TRK);
}

/* QUANT 100: every note on a step line (the next at or after its crossing) and none lost; with GEN_QN (6) waiting, a crossing
 * plays at its own tick. A model of the queue over the QUANT 0 reference gives each note's tick exactly. */
static void t_neb_quant100(void)
{
    static uint32_t qd[GEN_QN];
    int i, qn = 0, qr = 0, k = 0, moved = 0, over = 0, calls = 80 * 24;
    tg_cur = "neb_quant100";
    nt_drive(&NT_FAST, 0, 0, calls);
    memcpy(rf, nr, sizeof rf);
    rf_n = nr_n;
    TG_CHECK(rf_n > 200);
    nt_drive(&NT_FAST, 100, 0, calls + 1);   /* crossings at n < calls (a line) have all sounded by n = calls, whose own */
    TG_CHECK(seq_gen_notes_dropped(&tg_S, NT_TRK) == 0 && tg_S.gen[NT_TRK].q_n == 0);   /* crossings sound at once */
    /* the model: entries due at or before n pop first (the budgets are cleared), a crossing off the line waits for the next
     * line unless GEN_QN wait already; the reference's ticks are in order */
    {
        static nt_note_t want[NT_REFN];
        static int wi[GEN_QN];
        int wn = 0, r = 0;
        uint32_t n;
        for (n = 0; n <= (uint32_t)calls; n++) {
            while (qn && qd[qr] <= n) {
                want[wn] = rf[wi[qr]];
                want[wn++].n = n;
                qr = (qr + 1) % GEN_QN;
                qn--;
            }
            for (; r < rf_n && rf[r].n == n; r++) {
                uint32_t d = (24u - n % 24u) % 24u;
                if (qn >= GEN_QN || !d) {
                    want[wn] = rf[r];
                    want[wn++].n = n;
                    over += d != 0;
                } else {
                    int w = (qr + qn++) % GEN_QN;
                    qd[w] = n + d;
                    wi[w] = r;
                    moved++;
                }
            }
        }
        TG_CHECK(r == rf_n && qn == 0 && wn == rf_n);
        TG_CHECK(nr_n >= wn);
        for (i = 0; i < wn; i++)
            TG_CHECK(nr[i].n == want[i].n && nr[i].tag == want[i].tag && nr[i].note == want[i].note && nr[i].vel == want[i].vel);
        for (i = wn; i < nr_n; i++)
            TG_CHECK(nr[i].n == (uint32_t)calls);   /* (n = calls's own crossings, on the line) */
        for (i = 0; i < wn; i++)
            k += nr[i].n % 24u == 0;
        nr_n = wn;
    }
    TG_CHECK(moved > 50 && over > 0 && k == nr_n - over);
    printf("ok %s (%d notes, %d moved, %d at their crossing with the queue full)\n", tg_cur, nr_n, moved, over);
}

/* at QUANT 100, a note queued before a speed edit sounds with the new gate: the queue keeps idx, pitch and vel only */
static void t_neb_queued_gate(void)
{
    nt_np_t p = {16, 60, 0, 100, 3, 5};
    uint32_t n, tq, n_on = 0, tag = 0, at = 0;
    int i, found = 0;
    gen_t g;
    tg_cur = "neb_queued_gate";
    nt_setup(&p, 100);
    tg_S.gen_six = 24u * 230u << 8;
    tq = gen_tq(&tg_S);
    for (n = 0; n < 20000 && !found; n++) {
        nt_tick(NT_TRK, n, &tg_sink);
        if (tg_S.gen[NT_TRK].q_n && n % 24u < 20u)
            found = 1;                         /* a crossing waits for the line */
    }
    TG_CHECK(found);
    tag = TAG_GEN | tg_S.gen[NT_TRK].q[tg_S.gen[NT_TRK].q_r].star;
    gen_load(&tg_P, NT_TRK, GK_NEBULA, 0, &g);   /* the speed edit: 60 -> 20 (a slower particle: a longer gate) */
    g.ne.rate = 20;
    TG_CHECK(gen_store(&tg_P, NT_TRK, &g) == 0);
    for (i = 0; i < 24; i++, n++) {
        int e0 = tg_nev, e;
        nt_tick(NT_TRK, n, &tg_sink);
        for (e = e0; e < tg_nev; e++)
            if (tg_ev[e].kind == E_ON && tg_ev[e].tag == tag && !n_on) {
                n_on = n;
                at = (uint32_t)e;
            }
        if (n_on)
            break;
    }
    TG_CHECK(n_on && n_on % 24u == 0);
    {   /* its pending off: the new gate x tq (the drive does not move time, so off_at is still the length it was given) */
        neb_cfg_t c;
        uint32_t gate;
        int found_off = 0;
        (void)at;
        nt_cfg(NT_TRK, NVOICE_TRK, &c);
        TG_CHECK(c.idx_eff == 20);
        gate = neb_gate(c.idx_eff, neb_k(&c, (int)(c.ofs + (tag & 63u))));
        TG_CHECK(gate != neb_gate(60, neb_k(&c, (int)(c.ofs + (tag & 63u)))));
        for (i = 0; i < SEQ_PENDING; i++)
            if (tg_S.t[NT_TRK].off[i].used && tg_S.t[NT_TRK].off[i].tag == tag) {
                TG_CHECK(tg_S.t[NT_TRK].off[i].off_at == gate * tq);
                found_off = 1;
            }
        TG_CHECK(found_off);
    }
    printf("ok %s\n", tg_cur);
}

/* seq_gen_recent lists the played notes; a crossing past cfg.poly sets its nofl bit (and a later noted crossing clears it) */
static int nt_voices1(void *x, int trk) { (void)x; (void)trk; return 1; }
static void t_neb_recent_nofl(void)
{
    static neb_state_t st;
    neb_cfg_t c;
    seq_sink_t o = tg_sink;
    uint32_t rng = NT_TRK, n, nofl[2] = {0, 0};
    int past = 0, cleared = 0;
    tg_cur = "neb_recent_nofl";
    o.voices = nt_voices1;                    /* vcap 1: cfg.poly 1 */
    nt_setup(&NT_FAST, 0);
    tg_S.gen_six = 24u * 230u << 8;
    nt_cfg(NT_TRK, 1, &c);
    TG_CHECK(c.poly == 1);
    neb_reset(&st);
    for (n = 0; n < 3000; n++) {
        neb_event_t ev[NEB_POLY];
        uint32_t cr[2], nd[2] = {0, 0}, old0 = nofl[0], old1 = nofl[1];
        uint8_t b[NEB_SNAP_B];
        int cnt, i;
        nt_tick(NT_TRK, n, &o);
        cnt = neb_tick(&st, &c, n, &rng, ev, cr);
        for (i = 0; i < cnt; i++)
            nd[ev[i].i >> 5] |= 1u << (ev[i].i & 31u);
        for (i = 0; i < 2; i++)
            nofl[i] = (nofl[i] & ~cr[i]) | (cr[i] & ~nd[i]);
        TG_CHECK(tg_S.gen[NT_TRK].nst.nofl[0] == nofl[0] && tg_S.gen[NT_TRK].nst.nofl[1] == nofl[1]);
        TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b) == 1);
        TG_CHECK(b[36] == (uint8_t)nofl[0] && b[39] == (uint8_t)(nofl[0] >> 24) && b[43] == (uint8_t)(nofl[1] >> 24));
        past += nt_pop(cr[0]) + nt_pop(cr[1]) > cnt;
        cleared += nt_pop((old0 & ~nofl[0]) | (old1 & ~nofl[1])) > 0;
    }
    TG_CHECK(past > 10 && cleared > 10);
    {
        gen_recent_t r[6];
        uint8_t stamp;
        int k = seq_gen_recent(&tg_S, NT_TRK, r, &stamp), i;
        tg_ev_t *e;
        TG_CHECK(k == 6);
        for (i = 0; i < k; i++) {
            e = tg_nth(E_ON, NT_TRK, tg_count(E_ON, NT_TRK) - 1 - i);
            TG_CHECK(r[i].trk == NT_TRK && r[i].note == e->a && r[i].vel == e->b && !r[i].kit);
        }
    }
    printf("ok %s (%d ticks past poly, %d cleared)\n", tg_cur, past, cleared);
}

/* seq_neb_snap: 0 before the track ticks; a copy equal to the state; with the "interrupt" writing between the two reads it
 * returns 0 or a consistent copy, never a torn one */
static int nt_tears, nt_tear_what;
static void nt_snap_hook(void)
{
    if (nt_tears > 0) {
        nt_tears--;
        if (nt_tear_what == 0)
            tg_S.gen[NT_TRK].nst.A ^= 0x00010000u;
        else if (nt_tear_what == 1)
            tg_S.gen[NT_TRK].nst.age[5] ^= 0x01u;
        else
            tg_S.gen[NT_TRK].nst.nofl[1] ^= 0x0100u;
    }
}
static void t_neb_snap_tearfree(void)
{
    uint8_t b[NEB_SNAP_B], b0[NEB_SNAP_B];
    const neb_state_t *st;
    int i, w;
    tg_cur = "neb_snap_tearfree";
    TG_CHECK(NEB_SNAP_B == 4 + NEB_MAX / 2 + 8 + 2);
    nt_setup(&NT_FAST, 100);
    TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b) == 0);   /* nothing has ticked yet */
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    st = &tg_S.gen[NT_TRK].nst;
    TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b) == 1);
    TG_CHECK((uint32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24) == st->A && st->A != 0);
    for (i = 0; i < NEB_MAX / 2; i++)
        TG_CHECK(b[4 + i] == st->age[i]);
    for (i = 0; i < 8; i++)
        TG_CHECK(b[36 + i] == (uint8_t)(st->nofl[i >> 2] >> (8 * (i & 3))));
    TG_CHECK(b[45] == tg_S.gen[NT_TRK].dr_on);
    TG_CHECK(seq_neb_snap(&tg_S, 0, b) == 0 && seq_neb_snap(&tg_S, -1, b) == 0 && seq_neb_snap(&tg_S, NTRK, b) == 0);
    TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b0) == 1);
    for (w = 0; w < 3; w++) {
        nt_tear_what = w;
        nt_tears = 1;                         /* one torn read, then the retry is consistent: the changed copy */
        TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b) == 1 && memcmp(b, b0, sizeof b) != 0);
        TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b0) == 1 && memcmp(b, b0, sizeof b) == 0);
        nt_tears = 100;                       /* every read torn: none */
        TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b) == 0);
        nt_tears = 0;
        TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b0) == 1);
    }
    printf("ok %s\n", tg_cur);
}

/* a new start resets the cloud (A = 0, from tick 0 again: the same notes); SEL reset (seq_gen_restart) sets A = 0 */
static void t_neb_start_resets(void)
{
    int n1, i;
    static struct { uint32_t tag; int note, vel; } a[400];
    tg_cur = "neb_start_resets";
    nt_setup(&NT_FAST, 0);
    tg_start();
    tg_run_blocks(4u * 16u * TG_L16);
    n1 = tg_count(E_ON, NT_TRK);
    TG_CHECK(n1 > 20 && n1 <= 400);
    for (i = 0; i < n1; i++) {
        tg_ev_t *e = tg_nth(E_ON, NT_TRK, i);
        a[i].tag = e->tag;
        a[i].note = e->a;
        a[i].vel = e->b;
    }
    TG_CHECK(tg_S.gen[NT_TRK].nst.A != 0);
    tg_stop();
    tg_nev = 0;
    tg_start();
    TG_CHECK(!tg_S.gen[NT_TRK].ready || tg_S.gen[NT_TRK].nst.A <= 2u * ((tg_S.gen[NT_TRK].ncfg.dA >> 16) + 1u));   /* (tick 0 may have run) */
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(tg_count(E_ON, NT_TRK) == n1);
    for (i = 0; i < n1; i++) {
        tg_ev_t *e = tg_nth(E_ON, NT_TRK, i);
        TG_CHECK(e->tag == a[i].tag && e->a == a[i].note && e->b == a[i].vel);
    }
    printf("ok %s (%d notes again)\n", tg_cur, n1);
}
static void t_neb_sel_reset(void)
{
    uint32_t A0;
    tg_cur = "neb_sel_reset";
    nt_setup(&NT_FAST, 0);
    tg_start();
    tg_run_blocks(4u * 16u * TG_L16);
    A0 = tg_S.gen[NT_TRK].nst.A;
    TG_CHECK(A0 != 0);
    seq_gen_restart(&tg_S, NT_TRK, 0);
    tg_run(1);                                /* the next pass serves the request: the state is built again at the next tick */
    tg_run_blocks(64);
    TG_CHECK(tg_S.gen[NT_TRK].ready && tg_S.gen[NT_TRK].pl == PL_NEBULA);
    TG_CHECK(tg_S.gen[NT_TRK].nst.A < A0 / 16u);   /* restarted from 0: a tick or so of advance */
    TG_CHECK(tg_S.gen[NT_TRK].fire_now == 0);
    printf("ok %s\n", tg_cur);
}

/* switching to OFF ends every Nebula note at once */
static void t_neb_player_change_releases(void)
{
    int i, ons, offs = 0, e0;
    tg_cur = "neb_player_change_releases";
    nt_setup(&NT_FAST, 0);
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(tg_S.t[NT_TRK].off_mask != 0);   /* notes sound */
    tg_par[NT_TRK][TP_PLAYER] = PL_OFF;
    e0 = tg_nev;
    tg_run(1);
    for (i = 0; i < SEQ_PENDING; i++)
        TG_CHECK(!(tg_S.t[NT_TRK].off[i].used && GEN_IS_TAG(tg_S.t[NT_TRK].off[i].tag)));
    for (i = e0; i < tg_nev; i++)
        offs += tg_ev[i].kind == E_OFF && tg_ev[i].trk == NT_TRK;
    TG_CHECK(offs > 0 && tg_S.gen[NT_TRK].q_n == 0);
    ons = tg_count(E_ON, NT_TRK);
    tg_run_blocks(16u * TG_L16);
    TG_CHECK(tg_count(E_ON, NT_TRK) == ons);
    printf("ok %s (%d offs at once)\n", tg_cur, offs);
}

/* Nebula -> Stars (fix round 1, I1): Stars' compiled cfg is exactly a fresh compile (gen_held_clear by a stale PL_NEBULA must
 * not clear dr_on / dr_pend, which are Stars' cfg bytes), and the notes after the switch are a fresh Stars run's. Three ways
 * in: a switch mid-play, a switch while stopped then a start, and a project load (the patterns and the player written while
 * stopped) onto a track that last ran Nebula. Then Stars -> Nebula: Stars' queue is not played by Nebula, A from 0. */
typedef struct { uint32_t tag; int note, vel; } nt_nv_t;
static int nt_notes_from(int e0, int trk, nt_nv_t *out, int cap)
{
    int i, n = 0;
    for (i = e0; i < tg_nev && n < cap; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == trk) {
            out[n].tag = tg_ev[i].tag;
            out[n].note = tg_ev[i].a;
            out[n].vel = tg_ev[i].b;
            n++;
        }
    return n;
}
static void nt_stars_rec(int trk)
{
    tg_sp_t p = TG_SP0;
    p.catalog = 20;
    p.spin = 150;
    p.poly = 8;
    tg_stars(trk, &p);                        /* (Nebula reads a Stars record as its defaults) */
}
static void nt_check_stars_cfg(void)
{
    con_cfg_t fresh;
    seq_gen_cfg(&tg_S, NT_TRK, &fresh);
    TG_CHECK(tg_S.gen[NT_TRK].pl == PL_STARS && tg_S.gen[NT_TRK].ready);
    TG_CHECK(memcmp(&tg_S.gen[NT_TRK].cfg, &fresh, sizeof fresh) == 0);
}
static void t_neb_to_stars(void)
{
    static nt_nv_t ref[64], got[64];
    static patterns_t loaded;
    int nref, n, e0, way;
    tg_cur = "neb_to_stars";
    tg_reset();                               /* the reference: Stars from the start */
    tg_par[NT_TRK][TP_PLAYER] = PL_STARS;
    nt_stars_rec(NT_TRK);
    tg_start();
    tg_run_blocks(4u * 16u * TG_L16);
    nref = nt_notes_from(0, NT_TRK, ref, 64);
    TG_CHECK(nref >= 32);
    for (way = 0; way < 3; way++) {
        tg_reset();
        tg_par[NT_TRK][TP_PLAYER] = PL_NEBULA;
        nt_stars_rec(NT_TRK);
        tg_S.brain_scale = 0;
        tg_start();
        tg_run_blocks(2u * 16u * TG_L16);
        TG_CHECK(tg_S.gen[NT_TRK].pl == PL_NEBULA);
        tg_S.gen[NT_TRK].dr_on = 0x0F;        /* (as a sounding drone would leave them: Task 10) */
        tg_S.gen[NT_TRK].dr_pend = 1;
        if (way == 0) {                       /* mid-play */
            tg_par[NT_TRK][TP_PLAYER] = PL_STARS;
        } else {
            tg_stop();
            if (way == 1)
                tg_par[NT_TRK][TP_PLAYER] = PL_STARS;
            else {                            /* a project load: the patterns and the parameters written while stopped */
                patterns_init(&loaded);
                tg_P = loaded;
                nt_quant(NT_TRK, TG_QUANT);   /* (as tg_reset: the reference ran at QUANT 0) */
                nt_stars_rec(NT_TRK);
                tg_par[NT_TRK][TP_PLAYER] = PL_STARS;
            }
            tg_start();
        }
        e0 = tg_nev;
        tg_run_blocks(4u * 16u * TG_L16);
        nt_check_stars_cfg();
        n = nt_notes_from(e0, NT_TRK, got, 32);
        TG_CHECK(n == 32);
        TG_CHECK(memcmp(got, ref, 32 * sizeof got[0]) == 0);
    }
    /* Stars -> Nebula: Stars' waiting crossings are not Nebula's; the cloud starts from A = 0 */
    tg_reset();
    tg_par[NT_TRK][TP_PLAYER] = PL_STARS;
    nt_stars_rec(NT_TRK);
    nt_quant(NT_TRK, 100);
    tg_start();
    while (tg_S.gen[NT_TRK].q_n == 0 && tg_now < 64u * 16u * TG_L16)
        tg_run(64);
    TG_CHECK(tg_S.gen[NT_TRK].q_n > 0);
    tg_par[NT_TRK][TP_PLAYER] = PL_NEBULA;
    e0 = tg_nev;
    tg_run(1);                                /* the change is seen: the old player's notes end */
    while (tg_S.gen[NT_TRK].pl != PL_NEBULA)
        tg_run(16);
    TG_CHECK(tg_S.gen[NT_TRK].q_n == 0 && tg_S.gen[NT_TRK].nst.A <= 2u * ((tg_S.gen[NT_TRK].ncfg.dA >> 16) + 1u));
    tg_run_blocks(2u * 16u * TG_L16);
    for (n = e0; n < tg_nev; n++)             /* no Stars star number sounded after the switch: Nebula's are its particles' and */
        if (tg_ev[n].kind == E_ON && tg_ev[n].trk == NT_TRK)   /* its drone's (the defaults: level 70, one voice, Task 10) */
            TG_CHECK(tg_ev[n].tag >= TAG_GEN && tg_ev[n].tag < TAG_GEN + NEB_MAX + 4u);
    printf("ok %s\n", tg_cur);
}

/* the held bookkeeping (F10): gen_held_clear and gen_rt_reset clear the queue and the drone's flags of a Nebula track */
static void t_neb_held_clear(void)
{
    gen_rt_t *g;
    tg_cur = "neb_held_clear";
    nt_setup(&NT_FAST, 100);
    tg_start();
    tg_run_blocks(16u * TG_L16);
    g = &tg_S.gen[NT_TRK];
    TG_CHECK(g->pl == PL_NEBULA);
    g->q_n = 3;
    g->q_r = 2;
    g->dr_on = 0x0F;
    g->dr_pend = 1;
    gen_held_clear(&tg_S, NT_TRK);
    TG_CHECK(g->q_n == 0 && g->q_r == 0 && g->dr_on == 0 && g->dr_pend == 0);
    g->q_n = 3;
    g->dr_on = 0x0F;
    g->dr_pend = 1;
    gen_rt_reset(&tg_S, NT_TRK);
    TG_CHECK(g->q_n == 0 && g->dr_on == 0 && g->dr_pend == 0 && !g->ready);
    printf("ok %s\n", tg_cur);
}

/* the layout: Nebula's part ends at or before Stars' queue, which it shares by position */
static void t_neb_layout(void)
{
    tg_cur = "neb_layout";
    TG_CHECK(sizeof(gen_neb_t) <= offsetof(gen_stars_t, q));
    TG_CHECK((const char *)&tg_S.gen[0].q == (const char *)&tg_S.gen[0].st + offsetof(gen_stars_t, q));
    TG_CHECK((const char *)&tg_S.gen[0].nst == (const char *)tg_S.gen[0].eng);
    TG_CHECK(GEN_ENG[PL_NEBULA - PL_STARS].call == 0 && GEN_ENG[PL_NEBULA - PL_STARS].compile == 0);
    printf("ok %s (%u of %u B before the queue)\n", tg_cur, (unsigned)sizeof(gen_neb_t), (unsigned)offsetof(gen_stars_t, q));
}

/* ---- the drone (Task 10): held notes, tag TAG_GEN | 0x40 | v, len NEVER; struck once, again only when what it should play
 * changes; released on stop, mute, a player change and panic, and struck again on the next play or unmute ---- */
#define NT_DTAG(v) (TAG_GEN | 0x40u | (uint32_t)(v))
static const nt_np_t NT_QUIETP = {1, 0, 0, 100, 1, 5};   /* one particle at the slowest speed: about no particle notes */
static int nt_vcap = NVOICE_TRK;
static int nt_voicesN(void *x, int trk) { (void)x; (void)trk; return nt_vcap; }
static int nt_is_dtag(uint32_t tag) { return tag >= NT_DTAG(0) && tag <= NT_DTAG(3); }
static int nt_dcount(int kind, int e0)     /* drone events of NT_TRK from event e0 */
{
    int i, n = 0;
    for (i = e0; i < tg_nev; i++)
        n += tg_ev[i].kind == kind && tg_ev[i].trk == NT_TRK && nt_is_dtag(tg_ev[i].tag);
    return n;
}
static int nt_dheld(void)                   /* the drone's pending offs (NEVER) of NT_TRK */
{
    int i, n = 0;
    for (i = 0; i < SEQ_PENDING; i++)
        n += tg_S.t[NT_TRK].off[i].used && nt_is_dtag(tg_S.t[NT_TRK].off[i].tag) && tg_S.t[NT_TRK].off[i].off_at == NEVER;
    return n;
}
static void nt_dsetup(const nt_np_t *p, const nt_dr_t *d)
{
    tg_reset();
    tg_par[NT_TRK][TP_PLAYER] = PL_NEBULA;
    nt_neb_rec_d(NT_TRK, p ? p : &NT_QUIETP, d);
    nt_quant(NT_TRK, 0);
    tg_S.gen_six = 24u * 230u << 8;           /* (the direct drives' sixteenth, as nt_drive: a start sets its own) */
}
static const nt_dr_t NT_TRIAD = {70, 5, 0, 0, 0};       /* I-III-V at level 70 */

static void t_drone_struck_once(void)
{
    tg_cur = "drone_struck_once";
    nt_dsetup(0, &NT_TRIAD);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, 0) == 3 && nt_dcount(E_OFF, 0) == 0);
    TG_CHECK(nt_dheld() == 3 && tg_S.gen[NT_TRK].dr_on == 7u && tg_S.gen[NT_TRK].dr_pend == 0);
    TG_CHECK(tg_S.gen[NT_TRK].ncfg.poly == 3);   /* (6 voices - 3 of the drone) */
    printf("ok %s\n", tg_cur);
}

/* I-III-V, inversion 1, key D, octave 3: F#3 A3 D4 (D major: on the scale) */
static void t_drone_chord_inversion(void)
{
    nt_dr_t d = NT_TRIAD;
    nt_np_t p = NT_QUIETP;
    int i, got[3], k = 0;
    tg_cur = "drone_chord_inversion";
    d.inv = 1;
    p.oct = 4;                                /* (stored: shown 3) */
    nt_dsetup(&p, &d);
    tg_S.brain_key = 2;
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    for (i = 0; i < tg_nev && k < 3; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == NT_TRK && nt_is_dtag(tg_ev[i].tag)) {
            TG_CHECK(tg_ev[i].tag == NT_DTAG(k));
            got[k++] = tg_ev[i].a;
        }
    TG_CHECK(k == 3 && got[0] == 42 && got[1] == 45 && got[2] == 50);
    printf("ok %s\n", tg_cur);
}

/* a key change ends the drone and strikes it at the new pitches; a level change too (at the new velocity); an edit that
 * leaves the drone as it is (the density) strikes nothing */
static void t_drone_key_moves(void)
{
    gen_t g;
    int e0, i;
    tg_cur = "drone_key_moves";
    nt_dsetup(0, &NT_TRIAD);
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, 0) == 3);
    e0 = tg_nev;
    tg_S.brain_key = 3;
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_OFF, e0) == 3 && nt_dcount(E_ON, e0) == 3 && nt_dheld() == 3);
    for (i = e0; i < tg_nev; i++)             /* the old ones end first */
        if (tg_ev[i].trk == NT_TRK && nt_is_dtag(tg_ev[i].tag)) {
            TG_CHECK(tg_ev[i].kind == E_OFF);
            break;
        }
    {   /* the new pitches: octave 4 (48) + 3: Eb G Bb (Eb major, root position) */
        int k = 0;
        for (i = e0; i < tg_nev; i++)
            if (tg_ev[i].kind == E_ON && tg_ev[i].trk == NT_TRK && nt_is_dtag(tg_ev[i].tag)) {
                static const int W[3] = {51, 55, 58};
                TG_CHECK(tg_ev[i].a == W[k] && tg_ev[i].b == 70);
                k++;
            }
    }
    e0 = tg_nev;                              /* the level: 70 -> 50 */
    gen_load(&tg_P, NT_TRK, GK_NEBULA, 0, &g);
    g.ne.drone = 50;
    TG_CHECK(gen_store(&tg_P, NT_TRK, &g) == 0);
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_OFF, e0) == 3 && nt_dcount(E_ON, e0) == 3);
    for (i = e0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == NT_TRK && nt_is_dtag(tg_ev[i].tag))
            TG_CHECK(tg_ev[i].b == 50);
    e0 = tg_nev;                              /* the density: the drone stays */
    gen_load(&tg_P, NT_TRK, GK_NEBULA, 0, &g);
    g.ne.dens = 50;
    TG_CHECK(gen_store(&tg_P, NT_TRK, &g) == 0);
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_OFF, e0) == 0 && nt_dcount(E_ON, e0) == 0 && nt_dheld() == 3);
    printf("ok %s\n", tg_cur);
}

/* released: no NEVER off of the drone left, its flags cleared (Task 7), and struck again on the next play or unmute */
static void nt_released_check(int e0)
{
    TG_CHECK(nt_dheld() == 0 && nt_dcount(E_OFF, e0) == 3);
    TG_CHECK(tg_S.gen[NT_TRK].dr_on == 0 && tg_S.gen[NT_TRK].dr_pend == 0);
}
static void t_drone_released_stop(void)
{
    int e0;
    tg_cur = "drone_released_stop";
    nt_dsetup(0, &NT_TRIAD);
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dheld() == 3);
    e0 = tg_nev;
    tg_stop();
    tg_run_blocks(4u * 16u * TG_L16);
    nt_released_check(e0);
    TG_CHECK(nt_dcount(E_ON, e0) == 0);       /* stopped: nothing strikes */
    e0 = tg_nev;
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 3 && nt_dheld() == 3);
    printf("ok %s\n", tg_cur);
}
static void t_drone_released_mute(void)
{
    int e0;
    tg_cur = "drone_released_mute";
    nt_dsetup(0, &NT_TRIAD);
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    e0 = tg_nev;
    tg_S.mute |= 1u << NT_TRK;
    tg_run_blocks(4u * 16u * TG_L16);
    nt_released_check(e0);
    TG_CHECK(nt_dcount(E_ON, e0) == 0);       /* quiet: nothing strikes */
    e0 = tg_nev;
    tg_S.mute &= (uint16_t)~(1u << NT_TRK);
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 3 && nt_dheld() == 3 && tg_S.gen[NT_TRK].dr_on == 7u);
    printf("ok %s\n", tg_cur);
}
static void t_drone_released_player_change(void)
{
    int e0;
    tg_cur = "drone_released_player_change";
    nt_dsetup(0, &NT_TRIAD);
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    e0 = tg_nev;
    tg_par[NT_TRK][TP_PLAYER] = PL_OFF;
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dheld() == 0 && nt_dcount(E_OFF, e0) == 3 && nt_dcount(E_ON, e0) == 0);
    e0 = tg_nev;
    tg_par[NT_TRK][TP_PLAYER] = PL_NEBULA;
    tg_run_blocks(2u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 3 && nt_dheld() == 3);
    printf("ok %s\n", tg_cur);
}
/* a panic ends the drone at once (the pass that serves it) and hushes it (dr_pend bit 7, fix round 1 ruling I3): nothing is
 * struck while the transport plays on, across a mute and unmute, a key change and a pulse-only edit; a drone edit (the chord,
 * the level), a player change and a new start wake it */
static void nt_panic(void)
{
    seq_key_panic(&tg_S, NT_TRK);
    seq_keys_live(&tg_S, 0, &tg_sink);        /* (the live side serves the key queue: the panic asks for the release) */
    gens_release_req(&tg_S, &tg_sink);        /* (what the next seq_advance does first, before time moves) */
}
static void nt_drone_edit(int chord, int level, int pulse)
{
    gen_t g;
    gen_load(&tg_P, NT_TRK, GK_NEBULA, 0, &g);
    g.ne.chord = (uint8_t)chord;
    g.ne.drone = (uint8_t)level;
    g.ne.pulse = (uint8_t)pulse;
    TG_CHECK(gen_store(&tg_P, NT_TRK, &g) == 0);
}
static void t_drone_released_panic(void)
{
    int e0;
    tg_cur = "drone_released_panic";
    nt_dsetup(0, &NT_TRIAD);
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    e0 = tg_nev;
    nt_panic();
    TG_CHECK(nt_dheld() == 0 && nt_dcount(E_OFF, e0) == 3 && nt_dcount(E_ON, e0) == 0);
    TG_CHECK(tg_S.gen[NT_TRK].dr_on == 0 && tg_S.gen[NT_TRK].dr_pend == 0x80u);
    tg_run_blocks(8u * 16u * TG_L16);         /* two bars playing: hushed */
    TG_CHECK(nt_dcount(E_ON, e0) == 0 && nt_dheld() == 0);
    tg_S.mute |= 1u << NT_TRK;                /* a mute and unmute: still hushed */
    tg_run_blocks(4u * 16u * TG_L16);
    tg_S.mute &= (uint16_t)~(1u << NT_TRK);
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 0 && tg_S.gen[NT_TRK].dr_pend == 0x80u);
    tg_S.brain_key = 4;                       /* the conductor's key: still hushed (the notes it would play move) */
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 0 && tg_S.gen[NT_TRK].dr_pend == 0x80u);
    nt_drone_edit(5, 70, 3);                  /* a pulse-only edit: still hushed (and no pulse) */
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 0 && tg_S.gen[NT_TRK].dr_pend == 0x80u);
    seq_gen_release(&tg_S, NT_TRK);           /* a sound preset loaded meanwhile (I2's release): still hushed */
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 0 && tg_S.gen[NT_TRK].dr_pend == 0x80u);
    nt_drone_edit(8, 70, 0);                  /* a chord edit wakes it: four voices */
    tg_run_blocks(16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 4 && nt_dheld() == 4 && tg_S.gen[NT_TRK].dr_pend == 0);
    e0 = tg_nev;                              /* a level edit wakes it */
    nt_panic();
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 0);
    nt_drone_edit(8, 60, 0);
    tg_run_blocks(16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 4 && nt_dheld() == 4);
    e0 = tg_nev;                              /* a player change wakes it */
    nt_panic();
    tg_run_blocks(4u * 16u * TG_L16);
    tg_par[NT_TRK][TP_PLAYER] = PL_OFF;
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 0);
    tg_par[NT_TRK][TP_PLAYER] = PL_NEBULA;
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 4 && nt_dheld() == 4);
    e0 = tg_nev;                              /* a new start wakes it */
    nt_panic();
    tg_run_blocks(4u * 16u * TG_L16);
    tg_stop();
    tg_start();
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, e0) == 4 && nt_dheld() == 4);
    printf("ok %s\n", tg_cur);
}

/* the sound under the track reset (a preset or an engine: engine.c apply_all kills the track's voices, ruling I2): the
 * sequencer is told (seq_gen_release, not the panic: no hush) and the next tick strikes the drone again */
static void t_drone_sound_reset(void)
{
    int e0, i, first_on = -1, last_off = -1;
    tg_cur = "drone_sound_reset";
    nt_dsetup(0, &NT_TRIAD);
    tg_start();
    tg_run_blocks(2u * 16u * TG_L16);
    e0 = tg_nev;
    seq_gen_release(&tg_S, NT_TRK);
    tg_run_blocks(16u * TG_L16);
    TG_CHECK(nt_dcount(E_OFF, e0) == 3 && nt_dcount(E_ON, e0) == 3 && nt_dheld() == 3);
    TG_CHECK(tg_S.gen[NT_TRK].dr_on == 7u && tg_S.gen[NT_TRK].dr_pend == 0);
    for (i = e0; i < tg_nev; i++)             /* the offs went first */
        if (tg_ev[i].trk == NT_TRK && nt_is_dtag(tg_ev[i].tag)) {
            if (tg_ev[i].kind == E_OFF) last_off = i;
            else if (tg_ev[i].kind == E_ON && first_on < 0) first_on = i;
        }
    TG_CHECK(last_off >= 0 && first_on > last_off);
    printf("ok %s\n", tg_cur);
}

/* the voice cap: at most vcap - 1 drone voices (one left for the particles); none at cap 1 (mono, legato, acid) */
static void t_drone_vcap(void)
{
    static const int CAP[4] = {CN_SLOTS, 5, 2, 6};   /* cane, knit at unison 7 and more (knit_cap), and two more */
    nt_dr_t d = NT_TRIAD;
    seq_sink_t o = tg_sink;
    int c;
    tg_cur = "drone_vcap";
    o.voices = nt_voicesN;
    d.chord = 8;                              /* four voices */
    for (c = 0; c < 4; c++) {
        int want = CAP[c] - 1 < 4 ? CAP[c] - 1 : 4;
        uint32_t n;
        nt_vcap = CAP[c];
        nt_dsetup(0, &d);
        for (n = 0; n < 200; n++)
            nt_tick(NT_TRK, n, &o);
        TG_CHECK(nt_dcount(E_ON, 0) == want && nt_dheld() == want);
        TG_CHECK(tg_S.gen[NT_TRK].ncfg.poly == (CAP[c] - want > NEB_POLY ? NEB_POLY : CAP[c] - want));
    }
    nt_vcap = NVOICE_TRK;
    printf("ok %s\n", tg_cur);
}
static void t_drone_mono_off(void)
{
    nt_dr_t d = NT_TRIAD;
    seq_sink_t o = tg_sink;
    uint32_t n;
    tg_cur = "drone_mono_off";
    o.voices = nt_voices1;
    nt_dsetup(&NT_FAST, &d);
    for (n = 0; n < 2000; n++)
        nt_tick(NT_TRK, n, &o);
    TG_CHECK(nt_dcount(E_ON, 0) == 0 && nt_dheld() == 0 && tg_S.gen[NT_TRK].dr_on == 0);
    TG_CHECK(tg_count(E_ON, NT_TRK) > 20 && tg_S.gen[NT_TRK].ncfg.poly == 1);   /* the particles play */
    printf("ok %s\n", tg_cur);
}

/* level 70 strikes at velocity 70 (no groove on the drone); level 1 at 1; the snapshot carries the velocity */
static void t_drone_vel(void)
{
    nt_dr_t d = NT_TRIAD;
    int i, lv;
    tg_cur = "drone_vel";
    for (lv = 0; lv < 2; lv++) {
        uint8_t b[NEB_SNAP_B];
        d.level = lv ? 1 : 70;
        nt_dsetup(0, &d);
        tg_S.groove_type = 1;
        nt_quant(NT_TRK, 0);
        for (i = 0; i < NPATT; i++)
            tg_P.pat[NT_TRK][i].groove = 60;
        tg_start();
        tg_run_blocks(2u * 16u * TG_L16);
        TG_CHECK(nt_dcount(E_ON, 0) == 3);
        for (i = 0; i < tg_nev; i++)
            if (tg_ev[i].kind == E_ON && nt_is_dtag(tg_ev[i].tag))
                TG_CHECK(tg_ev[i].b == d.level);
        TG_CHECK(seq_neb_snap(&tg_S, NT_TRK, b) == 1 && b[44] == d.level && b[45] == 7u);
    }
    printf("ok %s\n", tg_cur);
}

/* pulse 1 beat: every 96 ticks each sounding voice ends and is struck again (one re-attack per voice a beat) */
static void t_drone_pulse_1beat(void)
{
    nt_dr_t d = NT_TRIAD;
    int v, i;
    tg_cur = "drone_pulse_1beat";
    d.pulse = 3;                              /* 1 beat */
    nt_dsetup(0, &d);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16 - TG_L16 / 2u);   /* 32 beats less half a sixteenth: the strike at tick 0, 31 re-attacks */
    for (v = 0; v < 3; v++) {
        uint32_t last = 0;
        int ons = 0, offs = 0;
        for (i = 0; i < tg_nev; i++) {
            if (tg_ev[i].trk != NT_TRK || tg_ev[i].tag != NT_DTAG(v))
                continue;
            if (tg_ev[i].kind == E_OFF)
                offs++;
            else if (tg_ev[i].kind == E_ON) {
                if (ons) {                    /* a beat (4 sixteenths) after the last: 22050 samples at 120 BPM; its old note */
                    TG_CHECK(tg_ev[i].t - last >= 22050u - 300u && tg_ev[i].t - last <= 22050u + 300u);   /* ended first */
                    TG_CHECK(tg_ev[i - 1].kind == E_OFF && tg_ev[i - 1].tag == NT_DTAG(v) && offs == ons);
                }
                last = tg_ev[i].t;
                ons++;
                TG_CHECK(tg_ev[i].b == 70);
            }
        }
        TG_CHECK(ons == 32 && offs == 31);
    }
    TG_CHECK(nt_dheld() == 3);
    printf("ok %s\n", tg_cur);
}

/* a strike refused by GEN_NOTE_MAX (the block's budget spent) waits for the next tick: dr_pend says so */
static void t_drone_retry(void)
{
    tg_cur = "drone_retry";
    nt_dsetup(0, &NT_TRIAD);
    nt_clear_budget = 0;
    tg_S.gen_n = GEN_NOTE_MAX;                /* the block's budget is spent */
    tg_S.gen_q = 0;
    nt_tick(NT_TRK, 0, &tg_sink);
    TG_CHECK(nt_dcount(E_ON, 0) == 0 && tg_S.gen[NT_TRK].dr_on == 0 && tg_S.gen[NT_TRK].dr_pend != 0);
    tg_S.gen_n = 0;                           /* the next block */
    tg_S.gen_q = 0;
    nt_tick(NT_TRK, 1, &tg_sink);
    TG_CHECK(nt_dcount(E_ON, 0) == 3 && tg_S.gen[NT_TRK].dr_on == 7u && tg_S.gen[NT_TRK].dr_pend == 0);
    tg_S.gen_n = GEN_NOTE_MAX - 1;            /* room for one: the first voice, the rest the tick after */
    tg_S.brain_key = 5;
    nt_tick(NT_TRK, 2, &tg_sink);
    TG_CHECK(nt_dcount(E_ON, 0) == 4 && tg_S.gen[NT_TRK].dr_on == 1u && tg_S.gen[NT_TRK].dr_pend == 6u);
    tg_S.gen_n = 0;
    nt_tick(NT_TRK, 3, &tg_sink);
    TG_CHECK(nt_dcount(E_ON, 0) == 6 && tg_S.gen[NT_TRK].dr_on == 7u && tg_S.gen[NT_TRK].dr_pend == 0 && nt_dheld() == 3);
    nt_clear_budget = 1;
    printf("ok %s\n", tg_cur);
}

static void t_drone_level0_off(void)
{
    nt_dr_t d = NT_TRIAD;
    tg_cur = "drone_level0_off";
    d.level = 0;
    nt_dsetup(&NT_FAST, &d);
    tg_start();
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(nt_dcount(E_ON, 0) == 0 && nt_dheld() == 0 && tg_S.gen[NT_TRK].ncfg.poly == NEB_POLY);
    TG_CHECK(tg_count(E_ON, NT_TRK) > 20);
    printf("ok %s\n", tg_cur);
}

/* G3: 64 particles at the top speed on a 6-voice track; the drone's voices are never stolen (a NEVER note ranks last) */
static void t_drone_survives_particles(void)
{
    nt_dr_t d = NT_TRIAD;
    nt_np_t p = {64, 127, 50, 100, 3, 5};
    int parts = 0, i;
    tg_cur = "drone_survives_particles";
    d.chord = 8;                              /* four voices: two left to the particles */
    nt_sink6 = tg_sink;
    nt_sink6.voices = nt_voices6;
    nt_dsetup(&p, &d);
    tg_start();
    nt_run_blocks_o(8u * 16u * TG_L16, &nt_sink6);
    TG_CHECK(nt_dcount(E_ON, 0) == 4 && nt_dcount(E_OFF, 0) == 0 && nt_dheld() == 4);
    for (i = 0; i < tg_nev; i++)
        parts += tg_ev[i].kind == E_ON && tg_ev[i].trk == NT_TRK && !nt_is_dtag(tg_ev[i].tag);
    TG_CHECK(parts > 500 && tg_S.gen[NT_TRK].ncfg.poly == 2);
    printf("ok %s (%d particle notes)\n", tg_cur, parts);
}

/* ---- t_neb_stars_stress (Task 11): Nebula beside Stars (and Euclid) at the worst settings ----
 * T2 Nebula: 64 particles, the top speed (capped: neb_rate_cap), spread 50, density 100, a 4-voice drone (two voices left
 * to the particles). T3 Stars at CON_SPIN_MAX_SYNTH on the catalog with the most stars, density 100, poly 16. Optionally T1
 * Euclid: four generators, every step, four notes a cell (exempt from GEN_NOTE_MAX). 300 BPM, 64 bars, QUANT 0 and 100, the
 * 6-voice sink (G3). Checked:
 *   - no stuck note: per track and tag every on has its off, never two ons open; the drone's four offs come at the stop
 *     (none before it); every off table empty after it;
 *   - T2's off table is never full (SEQ_PENDING 16, the drone's 4 NEVER among them) and R-OFF refuses nothing;
 *   - every refusal is counted: on T2 the engine's events (a neb_tick replay over the trace's song positions) plus the drone's
 *     strikes (the voices not sounding before each tick) = the note-ons + the track's refusals + the queue left at the stop;
 *     on T3 the same sum equals the solo run's;
 *   - Stars' events match its solo run, except those the shared budget refused: at QUANT 0 the shared note-ons (tick, tag,
 *     pitch, velocity) are a subsequence of the solo ones; at QUANT 100 (a refused budget makes due entries wait) each is
 *     matched to a solo one of the same tag, pitch and velocity at or before its tick;
 *   - at most GEN_NOTE_MAX budgeted notes a block. */
#define NS_SIX 2205u                          /* a sixteenth at 300 BPM: 44100 * 60 / 4 / 300 samples */
#define NS_STARS 2                            /* T3 */
#define NS_EU 0                               /* T1 */
#define NS_MAXN 40000
typedef struct { uint32_t n, tag; int note, vel; } ns_note_t;
typedef struct {
    int ons[NTRK], disp[NTRK], qn[NTRK], made, dr_att, maxoff, maxpend[NTRK], maxblk, maxblk_all, blocks, nn;
    unsigned idx_eff;
} ns_res_t;
static ns_note_t ns_solo[NS_MAXN], ns_shared[NS_MAXN];
static int ns_cat(void)                       /* the catalog with the most stars */
{
    int c, best = 0;
    for (c = 1; c < CON_NUM_CATALOGS; c++)
        if (con_cat_start[c + 1] - con_cat_start[c] > con_cat_start[best + 1] - con_cat_start[best])
            best = c;
    return best;
}
/* the song position of event e: the latest traced tick at or before it (it must be a tick of track trk) */
static uint32_t ns_pos(int e, int trk, int *i)
{
    while (*i + 1 < tg_ntick && nt_tick_nev[*i + 1] <= e)
        (*i)++;
    TG_CHECK(*i < tg_ntick && nt_tick_nev[*i] <= e && tg_tick[*i].t == trk);
    return nt_tick_n[*i];
}
static int ns_notes(int trk, ns_note_t *out)
{
    int e, i = 0, n = 0;
    for (e = 0; e < tg_nev; e++)
        if (tg_ev[e].kind == E_ON && tg_ev[e].trk == trk && GEN_IS_TAG(tg_ev[e].tag)) {
            TG_CHECK(n < NS_MAXN);
            out[n].n = ns_pos(e, trk, &i);
            out[n].tag = tg_ev[e].tag;
            out[n].note = tg_ev[e].a;
            out[n].vel = tg_ev[e].b;
            n++;
        }
    return n;
}
static void ns_run(int neb, int stars, int eu, int quant, ns_res_t *r)
{
    static int8_t open[NTRK][256];
    uint32_t b, nb = 64u * 16u * NS_SIX / 256u;
    int t, i, e0, stop_ev;
    memset(r, 0, sizeof *r);
    nt_sink6 = tg_sink;
    nt_sink6.voices = nt_voices6;
    tg_reset();
    tg_S.bpm = 300.0f;
    if (eu) {
        gen_t g;
        gen_defaults(&g, GK_EUCLID, 0);
        g.eu.replace = 1;
        for (i = 0; i < GEN_NEU; i++) {
            g.eu.g[i].en = 1;
            g.eu.g[i].steps = 16;
            g.eu.g[i].pulses = 16;
            g.eu.g[i].rot = 0;
            g.eu.g[i].note = (uint8_t)(60 + 4 * i);
            g.eu.g[i].vel = 100;
        }
        TG_CHECK(gen_store(&tg_P, NS_EU, &g) == 0);
        tg_par[NS_EU][TP_PLAYER] = PL_EUCLID;
        nt_quant(NS_EU, quant);
    }
    if (neb) {
        static const nt_np_t P = {64, 127, 50, 100, 3, 5};
        static const nt_dr_t D = {70, 8, 0, 0, 0};    /* I-III-V-VIII (four voices) at level 70 */
        tg_par[NT_TRK][TP_PLAYER] = PL_NEBULA;
        nt_neb_rec_d(NT_TRK, &P, &D);
        nt_quant(NT_TRK, quant);
    }
    if (stars) {
        tg_sp_t p = TG_SP0;
        p.catalog = ns_cat();
        p.spin = (int)CON_SPIN_MAX_SYNTH;
        p.density = 100;
        p.poly = CON_MAX_STARS;
        tg_par[NS_STARS][TP_PLAYER] = PL_STARS;
        tg_stars(NS_STARS, &p);
        nt_quant(NS_STARS, quant);
    }
    tg_now = 0;
    seq_start(&tg_S, 1);
    seq_advance(&tg_S, 0, &nt_sink6);
    for (b = 0; b < nb; b++) {
        int k = 0, all = 0;
        e0 = tg_nev;
        nt_run_o(256u, &nt_sink6);
        for (i = e0; i < tg_nev; i++)
            if (tg_ev[i].kind == E_ON && GEN_IS_TAG(tg_ev[i].tag)) {
                all++;
                k += tg_ev[i].trk != NS_EU || !eu;   /* (Euclid is exempt from the budget) */
            }
        r->maxblk = k > r->maxblk ? k : r->maxblk;
        r->maxblk_all = all > r->maxblk_all ? all : r->maxblk_all;
        r->maxoff = nt_pop(tg_S.t[NT_TRK].off_mask) > r->maxoff ? nt_pop(tg_S.t[NT_TRK].off_mask) : r->maxoff;
        for (t = 0; t < NTRK; t++) {
            int p = 0;
            uint32_t m;
            for (m = tg_S.t[t].off_mask; m; m &= m - 1u)
                p += tg_S.t[t].off[__builtin_ctz(m)].kind == OFF_NOTE;
            r->maxpend[t] = p > r->maxpend[t] ? p : r->maxpend[t];
        }
    }
    r->blocks = (int)nb;
    if (neb)
        TG_CHECK(nt_dheld() == 4 && tg_S.gen[NT_TRK].dr_on == 15u);   /* the drone sounds to the end */
    for (t = 0; t < NTRK; t++) {
        r->disp[t] = seq_gen_notes_dropped(&tg_S, t);
        r->qn[t] = tg_S.gen[t].q_n;
    }
    r->idx_eff = tg_S.gen[NT_TRK].ncfg.idx_eff;
    if (neb) {                                /* the replay: what T2's engine made, and the drone's strikes */
        static neb_state_t st;
        neb_cfg_t c;
        uint32_t rng = NT_TRK;
        seq_neb_cfg_vcap(&tg_S, NT_TRK, NVOICE_TRK, &c);
        TG_CHECK(c.poly == 2 && c.n == 64);
        neb_reset(&st);
        for (i = 0; i < tg_ntick; i++) {
            neb_event_t ev[NEB_POLY];
            uint32_t cr[2];
            if (tg_tick[i].t != NT_TRK)
                continue;
            r->made += neb_tick(&st, &c, nt_tick_n[i], &rng, ev, cr);
            r->dr_att += nt_pop(15u & ~(uint32_t)nt_tick_dr[i]);
        }
    }
    stop_ev = tg_nev;
    seq_stop(&tg_S);
    seq_advance(&tg_S, 0, &nt_sink6);
    nt_run_o(256u, &nt_sink6);
    memset(open, 0, sizeof open);
    for (i = 0; i < tg_nev; i++) {
        const tg_ev_t *x = &tg_ev[i];
        if ((x->kind != E_ON && x->kind != E_OFF) || !GEN_IS_TAG(x->tag) || x->trk < 0 || x->trk >= NTRK)
            continue;
        if (x->kind == E_ON) {
            TG_CHECK(open[x->trk][x->tag & 0xFFu] == 0);   /* (the previous note of the tag ended first) */
            open[x->trk][x->tag & 0xFFu]++;
            r->ons[x->trk]++;
        } else {
            TG_CHECK(open[x->trk][x->tag & 0xFFu] > 0);
            open[x->trk][x->tag & 0xFFu]--;
            if (x->trk == NT_TRK && nt_is_dtag(x->tag))
                TG_CHECK(i >= stop_ev);       /* the drone's offs: at the stop, none before */
        }
    }
    for (t = 0; t < NTRK; t++) {
        for (i = 0; i < 256; i++)
            TG_CHECK(open[t][i] == 0);        /* no stuck note */
        TG_CHECK(tg_S.t[t].off_mask == 0);
    }
    if (neb)
        TG_CHECK(nt_dcount(E_OFF, stop_ev) == 4);
}
/* `a` (the shared run) against `b` (solo): QUANT 0, a subsequence (tick, tag, pitch, velocity); otherwise each of `a` matched
 * to a distinct one of `b` with the same tag, pitch and velocity at or before its tick. Returns the matches. */
static int ns_match(const ns_note_t *a, int na, const ns_note_t *b, int nb, int quant)
{
    static uint8_t used[NS_MAXN];
    int i, j = 0, m = 0, lo = 0;
    if (!quant) {
        for (i = 0; i < na; i++) {
            while (j < nb && !(b[j].n == a[i].n && b[j].tag == a[i].tag && b[j].note == a[i].note && b[j].vel == a[i].vel))
                j++;
            if (j == nb)
                break;
            j++;
            m++;
        }
        return m;
    }
    memset(used, 0, sizeof used);
    for (i = 0; i < na; i++) {
        while (lo < nb && used[lo])
            lo++;
        for (j = lo; j < nb && b[j].n <= a[i].n; j++)
            if (!used[j] && b[j].tag == a[i].tag && b[j].note == a[i].note && b[j].vel == a[i].vel) {
                used[j] = 1;
                m++;
                break;
            }
    }
    return m;
}
static void t_neb_stars_stress(void)
{
    static ns_res_t solo, sh;
    static const int Q[2] = {0, 100};
    int qi, eu, ns, nh, m;
    tg_cur = "neb_stars_stress";
    for (qi = 0; qi < 2; qi++) {
        ns_run(0, 1, 0, Q[qi], &solo);
        ns = ns_notes(NS_STARS, ns_solo);
        TG_CHECK(ns == solo.ons[NS_STARS] && ns > 1000);
        for (eu = 0; eu < 2; eu++) {
            ns_run(1, 1, eu, Q[qi], &sh);
            nh = ns_notes(NS_STARS, ns_shared);
            TG_CHECK(nh == sh.ons[NS_STARS]);
            TG_CHECK(sh.maxblk <= GEN_NOTE_MAX);
            TG_CHECK(sh.maxoff < SEQ_PENDING && seq_gen_off_dropped(&tg_S) == 0);   /* T2's off table never full: no R-OFF */
            TG_CHECK(seq_gen_dropped(&tg_S) == 0);                                   /* (nor the queue budget) */
            /* every refusal counted */
            TG_CHECK(sh.ons[NT_TRK] + sh.disp[NT_TRK] + sh.qn[NT_TRK] == sh.made + sh.dr_att);
            TG_CHECK(sh.ons[NS_STARS] + sh.disp[NS_STARS] + sh.qn[NS_STARS] ==
                     solo.ons[NS_STARS] + solo.disp[NS_STARS] + solo.qn[NS_STARS]);
            TG_CHECK(sh.disp[NT_TRK] + sh.disp[NS_STARS] + (eu ? sh.disp[NS_EU] : 0) == (int)seq_gen_budget_dropped(&tg_S));
            /* Stars as solo, less the refused */
            m = ns_match(ns_shared, nh, ns_solo, ns, Q[qi]);
            TG_CHECK(m == nh);
            TG_CHECK(solo.disp[NS_STARS] > 0 || ns - nh == sh.disp[NS_STARS] + sh.qn[NS_STARS] - solo.qn[NS_STARS]);
            printf("  QUANT %3d%s: idx_eff %u; T2 %d notes (%d made + %d drone strikes, %d refused, %d queued), T3 %d of %d solo "
                   "(%d refused, solo %d); most a block: %d budgeted, %d all; T2 off slots %d of %d; pending notes T2 %d T3 %d\n",
                   Q[qi], eu ? " +Euclid" : "", sh.idx_eff, sh.ons[NT_TRK], sh.made, sh.dr_att, sh.disp[NT_TRK], sh.qn[NT_TRK],
                   nh, ns, sh.disp[NS_STARS], solo.disp[NS_STARS], sh.maxblk, sh.maxblk_all, sh.maxoff, SEQ_PENDING,
                   sh.maxpend[NT_TRK], sh.maxpend[NS_STARS]);
            if (eu)
                printf("            T1 Euclid %d notes, %d refused, pending %d\n", sh.ons[NS_EU], sh.disp[NS_EU], sh.maxpend[NS_EU]);
        }
    }
    printf("ok %s (%u blocks a run)\n", tg_cur, (unsigned)sh.blocks);
}
#endif /* !NT_REF */

#ifdef NT_REF
static void nt_snap_hook(void) { }
#endif

#ifdef NT_BUDGET1
/* at GEN_NOTE_MAX 1, due queue entries wait and none is dropped from the queue: every event the engine made either sounded,
 * was refused at its own tick (counted: a crossing that plays at once), or still waits in the queue */
static void t_neb_budget_wait(void)
{
    static neb_state_t st;
    nt_np_t p = {64, 98, 30, 100, 3, 5};
    neb_cfg_t c;
    int waited = 0, made = 0, calls = 80 * 24;
    uint32_t n, rng = NT_TRK;
    tg_cur = "neb_budget_wait";
    TG_CHECK(GEN_NOTE_MAX == 1);
    nt_sink6 = tg_sink;
    nt_sink6.voices = nt_voices6;
    nt_setup(&p, 100);
    tg_S.gen_six = 24u * 230u << 8;
    nt_cfg(NT_TRK, NVOICE_TRK, &c);
    neb_reset(&st);
    nt_clear_budget = 0;
    for (n = 0; n < (uint32_t)calls; n++) {
        neb_event_t ev[NEB_POLY];
        uint32_t cr[2];
        const gen_rt_t *g = &tg_S.gen[NT_TRK];
        tg_S.gen_n = 0;                       /* one block a tick: one note a tick */
        tg_S.gen_q = 0;
        nt_tick(NT_TRK, n, &nt_sink6);
        made += neb_tick(&st, &c, n, &rng, ev, cr);
        waited += g->q_n && (int16_t)(uint16_t)(n - g->q[g->q_r].due) >= 0;   /* due, but the budget was spent */
    }
    nt_collect(NT_TRK);
    TG_CHECK(seq_gen_dropped(&tg_S) == 0 && seq_gen_off_dropped(&tg_S) == 0);
    TG_CHECK(waited > 20 && made > 300);
    TG_CHECK(nr_n + (int)seq_gen_budget_dropped(&tg_S) + tg_S.gen[NT_TRK].q_n == made);
    printf("ok %s (%d events: %d sounded, %u refused at their crossing, %u waiting; %d ticks with due entries waiting)\n", tg_cur,
           made, nr_n, (unsigned)seq_gen_budget_dropped(&tg_S), (unsigned)tg_S.gen[NT_TRK].q_n, waited);
}
#endif

int main(void)
{
#if defined(NT_REF)
    t_stars_queue_unchanged();
#elif defined(NT_BUDGET1)
    t_neb_budget_wait();
#elif defined(NT_ARITH)
    t_neb_quant100();
    t_neb_queued_gate();
#else
    t_stars_queue_unchanged();
    t_neb_layout();
    t_neb_plays_engine();
    t_neb_recent_nofl();
    t_neb_snap_tearfree();
    t_neb_start_resets();
    t_neb_sel_reset();
    t_neb_player_change_releases();
    t_neb_held_clear();
    t_neb_to_stars();
    t_drone_struck_once();
    t_drone_chord_inversion();
    t_drone_key_moves();
    t_drone_released_stop();
    t_drone_released_mute();
    t_drone_released_player_change();
    t_drone_released_panic();
    t_drone_sound_reset();
    t_drone_vcap();
    t_drone_vel();
    t_drone_pulse_1beat();
    t_drone_mono_off();
    t_drone_retry();
    t_drone_level0_off();
    t_drone_survives_particles();
    t_neb_stars_stress();
#endif
    printf("all nebula sequencer tests passed\n");
    return 0;
}
