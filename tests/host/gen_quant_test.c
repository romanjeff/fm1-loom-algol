/* SPDX-License-Identifier: GPL-3.0-only */
/* Task 5 (phase 1): Stars quantize from the SEQ page's QUANT (the track's current pattern's live-record quantise), delay only.
 * A crossing between the track's grid lines (G = 12 x ts_halves ticks of song position) waits d = ceil(gap x quant / 100)
 * ticks in the track's FIFO (GEN_QN deep) and sounds through the normal path when due and the block's shared budgets have
 * room; a crossing that finds the FIFO full sounds at its own tick, unquantized.
 *
 * Two builds (gen_quant_test.sh). The arithmetic build (-DGEN_NOTE_MAX=65535) drives gen_stars_tick straight, one call per
 * tick, with the song position n chosen by the test: the rotation advances one step a call whatever n is (n only seeds the
 * entropy and density hashes, both off here: entropy 0, density 100), so a crossing found at call k of a reference run lands
 * at any n the test wants by starting n at n0 = n - k. t_quant0_same checks that premise (two offsets, the same stars). The
 * budgets are cleared before each call, so only the quantize queue decides. t_quant_flush, t_quant_to_turing and
 * t_quant_groove run the real transport (seq_advance). The load build (-DQT_LOAD, the shipped GEN_NOTE_MAX) runs the real
 * transport against the shipped budgets: quantizing must not lose notes to them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
static void qt_trace(const seq_t *s, int t, const gtrk_t *g);
#define GEN_TRACE(s, t, g) qt_trace((s), (t), (g))
#include "seq.c"
#include "gen_harness.h"

#if !defined(QT_LOAD) && GEN_NOTE_MAX < 64
#error "build with -DGEN_NOTE_MAX=65535: the arithmetic tests isolate the quantize queue from the note budget"
#endif
#if defined(QT_LOAD) && GEN_NOTE_MAX > 64
#error "the load build runs the shipped GEN_NOTE_MAX"
#endif

/* the trace: each generator tick, and where the event log stood when it fired (its events follow) */
static int qt_tick_nev[TG_NTICK];
static void qt_trace(const seq_t *s, int t, const gtrk_t *g)
{
    qt_tick_nev[tg_ntick] = tg_nev;
    tg_trace(s, t, g);
}

#define QT_N 4800
static struct { uint32_t n, tag; int note; } qr[QT_N * 2];   /* a run's note-ons: n, tag (TAG_GEN | star), note */
static int qr_n;

/* track 0 a knit track running STARS on catalog cat at spin, its pattern's QUANT and SCALE as given */
static void qt_setup(int cat, int spin, int quant, int scale)
{
    tg_sp_t p = TG_SP0;
    p.catalog = cat;
    p.spin = spin;
    p.poly = 8;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_S.gen_six = 24u * 230u << 8;           /* a tick of 230 samples (120 BPM) */
    tg_stars(0, &p);
    tg_P.pat[0][0].quant = (uint8_t)quant;
    tg_P.pat[0][0].scale = (uint8_t)scale;
}
static void qt_tick(uint32_t n)               /* one tick at song position n; tg_now holds n, so an event's t is its tick */
{
    tg_now = n;
    tg_S.gen_n = 0;
    tg_S.gen_q = 0;
    gen_stars_tick(&tg_S, 0, n, &tg_sink);
}
static void qt_collect(int from)              /* the note-ons logged since event `from` into qr[] */
{
    int i;
    qr_n = 0;
    for (i = from; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0) {
            qr[qr_n].n = tg_ev[i].t;
            qr[qr_n].tag = tg_ev[i].tag;
            qr[qr_n].note = tg_ev[i].a;
            qr_n++;
        }
}
/* calls ticks n0 .. n0 + calls - 1 and collects their note-ons */
static void qt_run(int cat, int spin, int quant, int scale, uint32_t n0, int calls)
{
    int i;
    qt_setup(cat, spin, quant, scale);
    for (i = 0; i < calls; i++)
        qt_tick(n0 + (uint32_t)i);
    qt_collect(0);
}
static unsigned qt_qn(void) { return tg_S.gen[0].q_n; }

/* the reference: quant 0 from n = 0 (its n is the call index); the copy in ref[] */
static struct { uint32_t n, tag; int note; } ref[QT_N * 2];
static int ref_n;
static void qt_ref(int cat, int spin, int calls)
{
    qt_run(cat, spin, 0, TS_1, 0, calls);
    memcpy(ref, qr, sizeof ref);
    ref_n = qr_n;
}

#define CAT 20                                /* 16 stars; spin 120: at most 6 crossings inside a 24-tick cell, 165: up to 9 */

/* quant 0: the note stream is today's: every crossing sounds at its own tick, star for star and pitch for pitch, the stars
 * that con_tick itself reports on a copy of the state (the stream before Task 5 was exactly that); the queue is never used,
 * whatever the scale. And the drive premise: another start n gives the same stars at the same calls. */
static void t_quant0_same(void)
{
    static con_state_t st;
    static con_cfg_t cfg;
    int i, j, k = 0, sc;
    tg_cur = "quant0_same";
    for (sc = 0; sc < 2; sc++) {
        qt_setup(CAT, 120, 0, sc ? TS_16 : TS_1);
        gen_sync(&tg_S, 0, &tg_sink);
        st = tg_S.gen[0].st;
        cfg = tg_S.gen[0].cfg;
        k = 0;
        for (i = 0; i < 2000; i++) {
            con_event_t ev[CON_MAX_STARS];
            int c, n0 = tg_nev, m = 0;
            qt_tick((uint32_t)i);
            c = con_tick(&st, &cfg, (uint32_t)i, ev);
            TG_CHECK(qt_qn() == 0);
            for (j = n0; j < tg_nev; j++) {
                if (tg_ev[j].kind != E_ON)
                    continue;
                TG_CHECK(m < c && tg_ev[j].tag == (TAG_GEN | ev[m].star) && tg_ev[j].a == ev[m].pitch);
                m++;
            }
            TG_CHECK(m == c);
            k += c;
        }
        TG_CHECK(k > 100);
    }
    qt_ref(CAT, 120, 2000);
    qt_run(CAT, 120, 0, TS_1, 7, 2000);
    TG_CHECK(qr_n == ref_n);
    for (i = 0; i < qr_n; i++)
        TG_CHECK(qr[i].n == ref[i].n + 7 && qr[i].tag == ref[i].tag && qr[i].note == ref[i].note);
    printf("ok %s (%d notes)\n", tg_cur, k);
}

/* quant 100: every note-on on the grid, the next grid line at or after its crossing, nothing lost or reordered */
static void t_quant100_on_grid(void)
{
    int i, off = 0;
    tg_cur = "quant100_on_grid";
    qt_ref(CAT, 120, 83 * 24);                /* crossings at n < 1992 ... */
    qt_run(CAT, 120, 100, TS_1, 0, 83 * 24 + 1);   /* ... have all sounded by 1992 (whose own crossings sound at once) */
    TG_CHECK(seq_gen_notes_dropped(&tg_S, 0) == 0);
    TG_CHECK(qr_n >= ref_n && qt_qn() == 0);
    for (i = ref_n; i < qr_n; i++)
        TG_CHECK(qr[i].n == 83u * 24u);
    for (i = 0; i < ref_n; i++) {
        TG_CHECK(qr[i].n % 24u == 0 && qr[i].n >= ref[i].n && qr[i].n == (ref[i].n + 23u) / 24u * 24u);
        TG_CHECK(qr[i].tag == ref[i].tag && qr[i].note == ref[i].note);
        off += ref[i].n % 24u != 0;
    }
    TG_CHECK(off > 50);                       /* the reference had crossings off the grid: they moved */
    printf("ok %s (%d notes, %d moved)\n", tg_cur, qr_n, off);
}

/* a start n that puts the reference's first crossing (call k) at n = at + a multiple of 48 (so at 30 for G 24 and 48) */
static uint32_t qt_n0(uint32_t at)
{
    uint32_t k = ref[0].n;
    return at + 48u * (k / 48u + 1u) - k;
}
/* the first crossing at n0 + k sounds at `want` (and not before), as the reference's first note */
static void qt_first_at(int quant, int scale, uint32_t at, uint32_t want)
{
    uint32_t n0;
    qt_ref(CAT, 120, 400);
    TG_CHECK(ref_n > 0);
    n0 = qt_n0(at);
    qt_run(CAT, 120, quant, scale, n0, (int)(ref[0].n + 60u));
    TG_CHECK(qr_n > 0);
    TG_CHECK(qr[0].n == want + (n0 + ref[0].n - at) && qr[0].tag == ref[0].tag && qr[0].note == ref[0].note);
}
/* quant 50: a crossing at n = 30 (gap 18 to 48) waits d = (18 x 50 + 99) / 100 = 9: it sounds at 39 */
static void t_quant50_halfway(void)
{
    tg_cur = "quant50_halfway";
    qt_first_at(50, TS_1, 30, 39);
    printf("ok %s\n", tg_cur);
}
/* SCALE "2" (G 48), quant 100: a crossing at n = 30 sounds at 48 */
static void t_quant_scale(void)
{
    tg_cur = "quant_scale";
    qt_first_at(100, TS_2, 30, 48);
    printf("ok %s\n", tg_cur);
}

/* the first 24-tick cell of the reference holding at least `need` crossings strictly inside it (n % 24 != 0, at least two
 * ticks): its first and last reference index, or -1 */
static int qt_cell(int need, int *last)
{
    int i = 0;
    while (i < ref_n) {
        uint32_t c = ref[i].n / 24u;
        int j = i, ticks = 1;
        if (ref[i].n % 24u == 0) {
            i++;
            continue;
        }
        while (j + 1 < ref_n && ref[j + 1].n / 24u == c) {
            ticks += ref[j + 1].n != ref[j].n;
            j++;
        }
        if (j - i + 1 >= need && ticks >= 2) {
            *last = j;
            return i;
        }
        i = j + 1;
    }
    return -1;
}

/* quant 100: three crossings at different ticks of one cell sound together on the next grid line, in crossing order */
static void t_quant_order(void)
{
    int a, b, i, j, k = 0, n0;
    uint32_t g;
    tg_cur = "quant_order";
    qt_ref(CAT, 120, 2000);
    a = qt_cell(3, &b);
    TG_CHECK(a >= 0);
    g = (ref[a].n / 24u + 1u) * 24u;
    qt_setup(CAT, 120, 100, TS_1);
    for (i = 0; i < (int)g; i++)
        qt_tick((uint32_t)i);
    n0 = tg_nev;
    qt_tick(g);
    for (j = n0; j < tg_nev; j++)
        if (tg_ev[j].kind == E_ON) {
            if (k <= b - a)
                TG_CHECK(tg_ev[j].tag == ref[a + k].tag && tg_ev[j].a == ref[a + k].note);
            k++;
        }
    TG_CHECK(k >= b - a + 1);
    printf("ok %s (%d crossings at ticks %u..%u sound at %u)\n", tg_cur, b - a + 1, ref[a].n, ref[b].n, g);
}

/* quant 100: a cell with 7 or more crossings inside: six wait; the seventh, finding the queue full, sounds at its own tick
 * (unquantized: owner ruling, Task 5 review), as does each one after while the queue is full; nothing is dropped */
static void t_quant_full_now(void)
{
    int a, b, seen = 0, ons = 0, j, n0, late = 0;
    uint32_t g, n;
    tg_cur = "quant_full_now";
    qt_ref(CAT, 165, 4000);
    a = qt_cell(GEN_QN + 1, &b);
    TG_CHECK(a >= 0);
    g = (ref[a].n / 24u + 1u) * 24u;
    qt_setup(CAT, 165, 100, TS_1);
    for (n = 0; n < g; n++) {
        n0 = tg_nev;
        qt_tick(n);
        if (n < ref[a].n)
            continue;
        for (j = n0; j < tg_nev; j++)         /* this call's note-ons: exactly its crossings that found the queue full */
            if (tg_ev[j].kind == E_ON) {
                while (seen <= b - a && ref[a + seen].n == n && seen < GEN_QN)
                    seen++;
                TG_CHECK(seen <= b - a && ref[a + seen].n == n && tg_ev[j].tag == ref[a + seen].tag);
                seen++;
                late++;
            }
        while (seen <= b - a && ref[a + seen].n == n) {
            TG_CHECK(seen < GEN_QN);          /* (a crossing past the sixth that did not sound at once) */
            seen++;
        }
        TG_CHECK(qt_qn() == (unsigned)(seen < GEN_QN ? seen : GEN_QN));
        TG_CHECK(seq_gen_notes_dropped(&tg_S, 0) == 0);
    }
    TG_CHECK(seen == b - a + 1 && seen > GEN_QN && late == seen - GEN_QN);
    n0 = tg_nev;
    qt_tick(g);                               /* the six sound, the first six crossings, in order */
    for (j = n0; j < tg_nev; j++)
        if (tg_ev[j].kind == E_ON) {
            if (ons < GEN_QN)
                TG_CHECK(tg_ev[j].tag == ref[a + ons].tag);
            ons++;
        }
    TG_CHECK(ons >= GEN_QN && qt_qn() == 0 && seq_gen_notes_dropped(&tg_S, 0) == 0);
    printf("ok %s (%d crossings in the cell, %d sounded at their own tick)\n", tg_cur, seen, late);
}

/* a muted track's queued notes are ghosts when due (the mute is decided at sounding time) */
static void t_quant_mute(void)
{
    int a, b, i, n0;
    uint32_t g;
    tg_cur = "quant_mute";
    qt_ref(CAT, 120, 2000);
    a = qt_cell(2, &b);
    TG_CHECK(a >= 0);
    g = (ref[a].n / 24u + 1u) * 24u;
    qt_setup(CAT, 120, 100, TS_1);
    for (i = 0; i < (int)g; i++)
        qt_tick((uint32_t)i);
    TG_CHECK(qt_qn() == (unsigned)(b - a + 1));
    tg_S.mute = 1;
    n0 = tg_nev;
    qt_tick(g);
    TG_CHECK(qt_qn() == 0);
    for (i = n0; i < tg_nev; i++)
        TG_CHECK(tg_ev[i].kind != E_ON);
    {
        int gh = 0;
        for (i = n0; i < tg_nev; i++)
            gh += tg_ev[i].kind == E_GHOST;
        TG_CHECK(gh >= b - a + 1);
    }
    printf("ok %s\n", tg_cur);
}

/* the real transport: tracks 0 .. ntr-1 run STARS on catalog CAT at spin, their patterns' QUANT and SCALE as given */
static void qt_live_setup(int ntr, int spin, int quant, int scale)
{
    tg_sp_t p = TG_SP0;
    int t;
    p.catalog = CAT;
    p.spin = spin;
    p.poly = 8;
    tg_reset();
    tg_S.bpm = 120.0f;
    for (t = 0; t < ntr; t++) {
        tg_par[t][TP_PLAYER] = PL_STARS;
        tg_stars(t, &p);
        tg_P.pat[t][0].quant = (uint8_t)quant;
        tg_P.pat[t][0].scale = (uint8_t)scale;
    }
    tg_start();
}
static int qt_ons_from(int n0)
{
    int i, k = 0;
    for (i = n0; i < tg_nev; i++)
        k += tg_ev[i].kind == E_ON && tg_ev[i].trk == 0;
    return k;
}

#ifndef QT_LOAD

/* Task 6: the recently sounded notes (seq_gen_recent), for the picture's note list */
static void qt_recent_stars(int trk)          /* STARS on catalog CAT at spin 120, quant 0 unless set after */
{
    tg_sp_t p = TG_SP0;
    p.catalog = CAT;
    p.spin = 120;
    p.poly = 8;
    tg_par[trk][TP_PLAYER] = PL_STARS;
    tg_stars(trk, &p);
}
static int qt_ons_of(int trk, int *note, int max)   /* the note-ons of track trk in the event log, in order */
{
    int i, k = 0;
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == trk) {
            if (k < max)
                note[k] = tg_ev[i].a;
            k++;
        }
    return k;
}
/* three notes sound on track 2 and one on track 3: the list of track 2 holds the three, newest first, track 3's its one */
static void t_recent_sounded(void)
{
    gen_recent_t r[6];
    int n3[8], n2[8], c2, c3, i, n, k;
    uint8_t st;
    tg_cur = "recent_sounded";
    tg_reset();
    qt_recent_stars(3);
    qt_recent_stars(2);
    tg_S.gen_six = 24u * 230u << 8;
    TG_CHECK(seq_gen_recent(&tg_S, 2, r, &st) == 0 && st == 0);
    for (n = 0; qt_ons_of(3, n3, 8) < 1 && n < 2000; n++) {   /* track 3 first */
        tg_now = (uint32_t)n;
        tg_S.gen_n = tg_S.gen_q = 0;
        gen_stars_tick(&tg_S, 3, (uint32_t)n, &tg_sink);
    }
    for (; qt_ons_of(2, n2, 8) < 3 && n < 4000; n++) {
        tg_now = (uint32_t)n;
        tg_S.gen_n = tg_S.gen_q = 0;
        gen_stars_tick(&tg_S, 2, (uint32_t)n, &tg_sink);
    }
    c2 = qt_ons_of(2, n2, 8);
    c3 = qt_ons_of(3, n3, 8);
    TG_CHECK(c2 >= 3 && c3 >= 1);
    k = seq_gen_recent(&tg_S, 2, r, &st);
    TG_CHECK(k == (c2 < 6 ? c2 : 6) && st == (uint8_t)c2);
    for (i = 0; i < k; i++)
        TG_CHECK(r[i].trk == 2 && !r[i].kit && r[i].vel > 0 && r[i].note == n2[c2 - 1 - i]);
    k = seq_gen_recent(&tg_S, 3, r, &st);
    TG_CHECK(k == c3 && r[0].trk == 3 && r[0].note == n3[c3 - 1]);
    TG_CHECK(seq_gen_recent(&tg_S, 4, r, &st) == 0 && seq_gen_recent(&tg_S, -1, r, &st) == 0);
    printf("ok %s (%d on track 2, %d on track 3)\n", tg_cur, c2, c3);
}
/* quant 100: a crossing waiting in the queue is not listed; its notes appear on the grid tick that sounds them */
static void t_recent_quantized_late(void)
{
    gen_recent_t r[6];
    int a, b, k, i;
    uint32_t g, n;
    uint8_t st0, st;
    tg_cur = "recent_quantized_late";
    qt_ref(CAT, 120, 2000);
    a = qt_cell(2, &b);
    TG_CHECK(a >= 0 && b - a + 1 <= GEN_QN);
    g = (ref[a].n / 24u + 1u) * 24u;
    qt_setup(CAT, 120, 100, TS_1);
    for (n = 0; n < ref[a].n; n++)
        qt_tick(n);
    (void)seq_gen_recent(&tg_S, 0, r, &st0);
    for (; n < g; n++)                        /* the cell's crossings: queued, nothing sounds */
        qt_tick(n);
    TG_CHECK(qt_qn() == (unsigned)(b - a + 1));
    TG_CHECK(seq_gen_recent(&tg_S, 0, r, &st) >= 0 && st == st0);
    qt_tick(g);                               /* the grid tick: they sound */
    k = seq_gen_recent(&tg_S, 0, r, &st);
    TG_CHECK(st == (uint8_t)(st0 + b - a + 1) && k >= (b - a + 1 < 6 ? b - a + 1 : 6));
    for (i = 0; i < b - a + 1 && i < 6; i++)
        TG_CHECK(r[i].note == ref[b - i].note);
    printf("ok %s (%d queued, listed at tick %u)\n", tg_cur, b - a + 1, (unsigned)g);
}
/* the newest min(n, 6) logged note-ons (or drum hits) of track trk, newest first, against the track's list */
static int qt_list_is_log(int trk, int kind, uint8_t *stamp)
{
    gen_recent_t r[6];
    int all[4096], n = 0, i, k;
    for (i = 0; i < tg_nev && n < 4096; i++)
        if (tg_ev[i].kind == kind && tg_ev[i].trk == trk)
            all[n++] = tg_ev[i].a;
    k = seq_gen_recent(&tg_S, trk, r, stamp);
    if (k != (n < 6 ? n : 6))
        return 0;
    for (i = 0; i < k; i++)
        if (r[i].trk != trk || r[i].note != all[n - 1 - i] || r[i].vel < 1 || r[i].kit != (kind == E_DRUM))
            return 0;
    return 1;
}
/* notes sound, the transport stops: the list is empty and its stamp moved */
static void t_recent_stale_stop(void)
{
    gen_recent_t r[6];
    uint8_t st0, st1;
    tg_cur = "recent_stale_stop";
    qt_live_setup(2, 120, 0, TS_1);
    tg_run_blocks(TG_L16 * 16);
    TG_CHECK(seq_gen_recent(&tg_S, 0, r, &st0) == 6 && seq_gen_recent(&tg_S, 1, r, &st0) == 6);
    tg_stop();
    TG_CHECK(seq_gen_recent(&tg_S, 0, r, &st1) == 0 && st1 != st0);
    TG_CHECK(seq_gen_recent(&tg_S, 1, r, &st1) == 0);
    printf("ok %s\n", tg_cur);
}
/* four busy tracks: the selected one still returns its own six, newest first */
static void t_recent_isolation(void)
{
    uint8_t st;
    int t;
    tg_cur = "recent_isolation";
    qt_live_setup(4, 165, 0, TS_1);
    tg_run_blocks(TG_L16 * 32);
    for (t = 0; t < 4; t++)
        TG_CHECK(qt_list_is_log(t, E_ON, &st));
    {
        gen_recent_t r[6];
        TG_CHECK(seq_gen_recent(&tg_S, 2, r, &st) == 6);
    }
    printf("ok %s\n", tg_cur);
}
/* more than six notes on one track: the newest six, in order (the stamp counts every note) */
static void t_recent_wrap(void)
{
    gen_recent_t r0[6];
    uint8_t st, st0;
    int ons;
    tg_cur = "recent_wrap";
    qt_live_setup(1, 120, 0, TS_1);
    (void)seq_gen_recent(&tg_S, 0, r0, &st0);
    tg_run_blocks(TG_L16 * 32);
    ons = tg_count(E_ON, 0);
    TG_CHECK(ons > 12 && qt_list_is_log(0, E_ON, &st) && st == (uint8_t)(st0 + ons));
    printf("ok %s (%d notes)\n", tg_cur, ons);
}
/* a kit's hit is recorded as a drum (kit 1, the sound index); a sound the scene mutes is not (it is a ghost) */
static void qt_kit_setup(void)
{
    tg_sp_t p = TG_SP0;
    p.catalog = CAT;
    p.spin = 120;
    p.poly = 8;
    tg_reset();
    tg_S.bpm = 120.0f;
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_kit(0, &p, 0x0FFu, 0);
    tg_P.pat[0][0].quant = 0;
}
static void t_recent_kit(void)
{
    gen_recent_t r[6];
    uint8_t st, st0;
    int i, k, x, hits_x = 0, hits = 0;
    tg_cur = "recent_kit";
    qt_kit_setup();
    tg_start();
    tg_run_blocks(TG_L16 * 16);
    TG_CHECK(tg_count(E_DRUM, 0) > 6 && qt_list_is_log(0, E_DRUM, &st));
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_DRUM)
            break;
    x = tg_ev[i].a;                           /* the first sound heard */
    qt_kit_setup();
    tg_start();
    tg_S.kmute[0] = (uint16_t)(1u << x);
    (void)seq_gen_recent(&tg_S, 0, r, &st0);
    tg_run_blocks(TG_L16 * 16);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_DRUM) {
            hits++;
            hits_x += tg_ev[i].a == x;
        }
    k = seq_gen_recent(&tg_S, 0, r, &st);
    TG_CHECK(hits > 0 && hits_x == 0 && k > 0 && qt_list_is_log(0, E_DRUM, &st));
    for (i = 0; i < k; i++)
        TG_CHECK(r[i].kit == 1 && r[i].note != x);
    TG_CHECK(st == (uint8_t)(st0 + hits));            /* (the stamp counts the recorded hits only: no ghost moved it) */
    printf("ok %s (sound %d muted: %d hits recorded, none of it)\n", tg_cur, x, hits);
}
/* a player change clears that track's list and no other's */
static void t_recent_player_change(void)
{
    gen_recent_t r[6];
    uint8_t st0, st1;
    tg_cur = "recent_player_change";
    qt_live_setup(2, 120, 0, TS_1);
    tg_run_blocks(TG_L16 * 16);
    TG_CHECK(seq_gen_recent(&tg_S, 0, r, &st0) == 6 && seq_gen_recent(&tg_S, 1, r, &st1) == 6);
    tg_par[0][TP_PLAYER] = PL_TURING;
    tg_run(64);
    TG_CHECK(seq_gen_recent(&tg_S, 0, r, &st0) == 0);
    TG_CHECK(seq_gen_recent(&tg_S, 1, r, &st0) == 6);
    printf("ok %s\n", tg_cur);
}
/* quant 100, until track 0 holds two queued notes */
static void qt_live_until2(void)
{
    int i;
    qt_live_setup(1, 120, 100, TS_1);
    for (i = 0; i < 20000 && qt_qn() < 2; i++)
        tg_run(32);
    TG_CHECK(qt_qn() >= 2);
}
/* stop, a player change, RESET GENERATORS, a start from the top: the queued notes vanish, nothing sounds, no off is left */
static void t_quant_flush(void)
{
    static uint32_t ft[4096], ftag[4096];
    int n0, i, fn = 0, k = 0;
    uint32_t t0;
    tg_cur = "quant_flush";
    qt_live_until2();                         /* stop */
    n0 = tg_nev;
    tg_stop();
    TG_CHECK(qt_qn() == 0 && tg_S.t[0].off_mask == 0);
    tg_run_blocks(TG_L16 * 8u);
    TG_CHECK(qt_ons_from(n0) == 0 && tg_S.t[0].off_mask == 0 && qt_qn() == 0);

    qt_live_until2();                         /* a player change: STARS to OFF */
    n0 = tg_nev;
    tg_par[0][TP_PLAYER] = 0;
    tg_run(32);
    TG_CHECK(qt_qn() == 0);
    tg_run_blocks(TG_L16 * 8u);
    TG_CHECK(qt_ons_from(n0) == 0 && tg_S.t[0].off_mask == 0 && qt_qn() == 0);

    qt_live_until2();                         /* RESET GENERATORS: the engine is rebuilt in the next pass, the queue with it */
    seq_gen_restart(&tg_S, 0, 0);
    n0 = tg_nev;
    tg_run(1);
    TG_CHECK(qt_qn() == 0 && qt_ons_from(n0) == 0);

    /* a start from the top (gens_reset): what follows is exactly a fresh start's stream, so no queued note sounds */
    qt_live_setup(1, 120, 100, TS_1);
    tg_run_blocks(TG_L16 * 8u);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && fn < 4096) {
            ft[fn] = tg_ev[i].t;
            ftag[fn++] = tg_ev[i].tag;
        }
    TG_CHECK(fn > 5);
    qt_live_until2();
    n0 = tg_nev;
    t0 = tg_now;
    seq_start(&tg_S, 1);
    tg_step_once(0);
    TG_CHECK(qt_qn() == 0);
    tg_run_blocks(TG_L16 * 8u);
    for (i = n0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON) {
            TG_CHECK(k < fn && tg_ev[i].t - t0 == ft[k] && tg_ev[i].tag == ftag[k]);
            k++;
        }
    TG_CHECK(k == fn);
    printf("ok %s\n", tg_cur);
}

/* a player change STARS to TURING while notes wait: none sounds, no off is left, and the new engine's words start clean */
static void t_quant_to_turing(void)
{
    int n0, i, dirty = 0;
    tg_cur = "quant_to_turing";
    qt_live_until2();
    n0 = tg_nev;
    tg_par[0][TP_PLAYER] = PL_TURING;
    tg_run(32);
    for (i = 0; i < GEN_ENG_WORDS; i++)
        dirty |= tg_S.gen[0].eng[i] != 0;
    TG_CHECK(!dirty && tg_S.t[0].off_mask == 0);
    tg_run_blocks(TG_L16 * 8u);
    TG_CHECK(tg_S.gen[0].pl == PL_TURING);    /* (the engine took over: its due ticks ran) */
    TG_CHECK(qt_ons_from(n0) == 0 && tg_S.t[0].off_mask == 0);   /* (TURING's engine is a stub until Part B: silent) */
    for (i = 0; i < GEN_ENG_WORDS; i++)
        dirty |= tg_S.gen[0].eng[i] != 0;
    TG_CHECK(!dirty);
    printf("ok %s\n", tg_cur);
}
#endif

/* GROOVE 50 (swing), quant 100: a delayed note sounds at the instant of tick 0 of its sixteenth (gt_time), the step's swing */
static void qt_groove_run(int quant)
{
    tg_sp_t p = TG_SP0;
    p.catalog = CAT;
    p.spin = 120;
    p.poly = 8;
    tg_reset();
    tg_S.bpm = 120.0f;
    tg_S.groove_type = GR_SWING;
    tg_P.pat[0][0].groove = 50;
    tg_P.pat[0][0].quant = (uint8_t)quant;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(TG_L16 * 64u);
}
static void t_quant_groove(void)
{
    int i, j, ons = 0, swung = 0, offk = 0;
    tg_cur = "quant_groove";
    qt_groove_run(0);                         /* the check is live: unquantized notes fall off tick 0 */
    for (i = 0; i < tg_ntick; i++)
        for (j = qt_tick_nev[i]; j < (i + 1 < tg_ntick ? qt_tick_nev[i + 1] : tg_nev); j++)
            offk += tg_ev[j].kind == E_ON && tg_tick[i].k != 0;
    TG_CHECK(offk > 0);
    qt_groove_run(100);
    for (i = 0; i < tg_ntick; i++) {
        const tg_tick_t *e = &tg_tick[i];
        int end = i + 1 < tg_ntick ? qt_tick_nev[i + 1] : tg_nev;
        for (j = qt_tick_nev[i]; j < end; j++) {
            if (tg_ev[j].kind != E_ON)
                continue;
            TG_CHECK(e->t == 0 && e->k == 0 && tg_ev[j].t == e->now);
            ons++;
            swung += e->v0 != 0;
        }
    }
    TG_CHECK(ons > 20 && swung > 0);
    printf("ok %s (%d notes on tick 0, %d of them swung; %d off tick 0 unquantized)\n", tg_cur, ons, swung, offk);
}

#ifdef QT_LOAD
/* the shipped budgets. A direct drive: the line tick finds the block's note budget spent; the due notes wait (nothing is
 * dropped, the line's own crossings go behind them) and sound on the next tick, in crossing order */
static void t_quant_budget_wait(void)
{
    int a, b, i, j, k = 0, n0, line = 0;
    uint32_t g;
    tg_cur = "quant_budget_wait";
    qt_ref(CAT, 120, 2000);
    a = qt_cell(2, &b);
    TG_CHECK(a >= 0);
    g = (ref[a].n / 24u + 1u) * 24u;
    for (i = b + 1; i < ref_n && ref[i].n == g; i++)
        line++;
    qt_setup(CAT, 120, 100, TS_1);
    for (i = 0; i < (int)g; i++)
        qt_tick((uint32_t)i);
    TG_CHECK(qt_qn() == (unsigned)(b - a + 1));
    n0 = tg_nev;
    tg_now = g;
    tg_S.gen_n = GEN_NOTE_MAX;                /* another track spent this block's notes */
    tg_S.gen_q = 0;
    gen_stars_tick(&tg_S, 0, g, &tg_sink);
    TG_CHECK(qt_ons_from(n0) == 0 && qt_qn() == (unsigned)(b - a + 1 + line) && seq_gen_notes_dropped(&tg_S, 0) == 0);
    n0 = tg_nev;
    qt_tick(g + 1u);                          /* the next block */
    for (j = n0; j < tg_nev; j++)
        if (tg_ev[j].kind == E_ON) {
            TG_CHECK(k < b - a + 1 + line && tg_ev[j].tag == ref[a + k].tag);
            k++;
        }
    TG_CHECK(k == b - a + 1 + line && qt_qn() == 0 && seq_gen_notes_dropped(&tg_S, 0) == 0);
    printf("ok %s (%d waited a tick)\n", tg_cur, k);
}

/* a real run: note-ons per track and star with their song ticks (from the trace), the notes still queued, the refusals */
#define QT_LS 64u                             /* sixteenths a run lasts */
typedef struct { int ons, queued; unsigned drops; } qt_load_t;
static uint32_t ql_tick[2][NTRK][CON_MAX_STARS][2048];
static int ql_n[2][NTRK][CON_MAX_STARS];
static qt_load_t qt_load_run(int slot, int ntr, int spin, int quant, int scale)
{
    qt_load_t r = {0, 0, 0};
    int i, j, t;
    qt_live_setup(ntr, spin, quant, scale);
    tg_run_blocks(TG_L16 * QT_LS);
    memset(ql_n[slot], 0, sizeof ql_n[slot]);
    for (i = 0; i < tg_ntick; i++) {
        int end = i + 1 < tg_ntick ? qt_tick_nev[i + 1] : tg_nev;
        for (j = qt_tick_nev[i]; j < end; j++)
            if (tg_ev[j].kind == E_ON && tg_ev[j].trk == tg_tick[i].t) {
                int st = (int)(tg_ev[j].tag & 15u), *c = &ql_n[slot][tg_ev[j].trk][st];
                TG_CHECK(*c < 2048);
                ql_tick[slot][tg_ev[j].trk][st][(*c)++] = tg_tick[i].s * GEN_TICKS + tg_tick[i].k;
                r.ons++;
            }
    }
    TG_CHECK(r.ons == tg_count(E_ON, -1));    /* (every note-on fell inside a traced tick of its own track) */
    for (t = 0; t < ntr; t++) {
        r.queued += tg_S.gen[t].q_n;
        r.drops += seq_gen_notes_dropped(&tg_S, t);
    }
    return r;
}
/* the crossings of the run just made, into slot 0: con_tick replayed on a fresh copy of each track's state (what gen_sync
 * builds: seq_gen_cfg, con_reset) over the ticks the trace saw, so they hold every crossing, whatever a budget refused */
static int qt_crossings(int ntr)
{
    static con_state_t st[NTRK];
    static con_cfg_t cfg[NTRK];
    con_event_t ev[CON_MAX_STARS];
    int i, j, t, c, tot = 0;
    memset(ql_n[0], 0, sizeof ql_n[0]);
    for (t = 0; t < ntr; t++) {
        seq_gen_cfg(&tg_S, t, &cfg[t]);
        con_reset(&st[t], &cfg[t], (uint32_t)t);
    }
    for (i = 0; i < tg_ntick; i++) {
        uint32_t n = tg_tick[i].s * GEN_TICKS + tg_tick[i].k;
        t = tg_tick[i].t;
        if (t >= ntr)
            continue;
        c = con_tick(&st[t], &cfg[t], n, ev);
        for (j = 0; j < c; j++) {
            int *k = &ql_n[0][t][ev[j].star];
            TG_CHECK(*k < 2048);
            ql_tick[0][t][ev[j].star][(*k)++] = n;
            tot++;
        }
    }
    return tot;
}

/* delay only: per track and star, the i-th note-on (slot 1) is at or after the i-th crossing (slot 0, qt_crossings), and none more */
static void qt_delay_only(int ntr)
{
    int t, st, i;
    (void)qt_crossings(ntr);
    for (t = 0; t < ntr; t++)
        for (st = 0; st < CON_MAX_STARS; st++) {
            TG_CHECK(ql_n[1][t][st] <= ql_n[0][t][st]);
            for (i = 0; i < ql_n[1][t][st]; i++)
                TG_CHECK(ql_tick[1][t][st][i] >= ql_tick[0][t][st][i]);
        }
}
static void t_load_one(void)
{
    static const int SC[2] = {TS_2, TS_16}, QU[2] = {100, 50};
    qt_load_t z, r;
    int i, j;
    tg_cur = "load_one";
    z = qt_load_run(0, 1, 120, 0, TS_1);
    TG_CHECK(z.queued == 0 && z.drops == 0 && z.ons > 100);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++) {
            r = qt_load_run(1, 1, 120, QU[j], SC[i]);
            printf("   scale %s quant %d: %d notes + %d still queued, %u refused (quant 0: %d)\n", SC[i] == TS_2 ? "2" : "16",
                   QU[j], r.ons, r.queued, r.drops, z.ons);
            TG_CHECK(r.drops == 0 && r.ons + r.queued == z.ons && qt_crossings(1) == z.ons);
            qt_delay_only(1);
        }
    printf("ok %s\n", tg_cur);
}
static void t_load_four(void)
{
    qt_load_t z, r;
    tg_cur = "load_four";
    z = qt_load_run(0, 4, 120, 0, TS_1);
    r = qt_load_run(1, 4, 120, 100, TS_1);
    printf("   four tracks: quant 0 %d notes, %u refused; quant 100 %d notes + %d still queued, %u refused\n", z.ons, z.drops,
           r.ons, r.queued, r.drops);
    TG_CHECK(r.ons + r.queued >= z.ons);
    qt_delay_only(4);
    printf("ok %s\n", tg_cur);
}
#endif

#ifdef QT_LOAD
static const struct { const char *name; void (*fn)(void); } QT_TESTS[] = {
    {"quant_budget_wait", t_quant_budget_wait}, {"load_one", t_load_one}, {"load_four", t_load_four},
};
#else
static const struct { const char *name; void (*fn)(void); } QT_TESTS[] = {
    {"quant0_same", t_quant0_same}, {"quant100_on_grid", t_quant100_on_grid}, {"quant50_halfway", t_quant50_halfway},
    {"quant_order", t_quant_order}, {"quant_full_now", t_quant_full_now}, {"quant_mute", t_quant_mute},
    {"quant_flush", t_quant_flush}, {"quant_to_turing", t_quant_to_turing}, {"quant_scale", t_quant_scale},
    {"quant_groove", t_quant_groove}, {"recent_sounded", t_recent_sounded}, {"recent_quantized_late", t_recent_quantized_late}, {"recent_stale_stop", t_recent_stale_stop}, {"recent_isolation", t_recent_isolation}, {"recent_wrap", t_recent_wrap}, {"recent_kit", t_recent_kit}, {"recent_player_change", t_recent_player_change},
};
#endif
int main(int argc, char **argv)               /* a name runs that test alone */
{
    unsigned i;
    for (i = 0; i < sizeof QT_TESTS / sizeof QT_TESTS[0]; i++)
        if (argc < 2 || !strcmp(argv[1], QT_TESTS[i].name))
            QT_TESTS[i].fn();
#ifdef QT_LOAD
    printf("gen_quant (load): all ok\n");
#else
    printf("gen_quant: all ok\n");
#endif
    return 0;
}
