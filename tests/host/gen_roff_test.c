/* SPDX-License-Identifier: GPL-3.0-only */
/* R-OFF (addendum 5.3): a generator never takes add_off's eviction path. A stub engine asks for K moving notes (or kit hits) at
 * every call. The grid: {synth, MIDI, kit} x K {1, 3, 8} x gate {4, 12, 36, 48, 60, 72, 95 ticks, hold} x all 12 divisions,
 * 16 calls each. Per cell: every note-on has exactly one note-off, none ends early (an eviction would), none ends more than a call
 * late, the refusals counted equal requested minus accepted, none when the demand fits 16 slots, some when it cannot.
 * The note budget is off (-DGEN_NOTE_MAX=65535): this test isolates the pending-off table. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#define GEN_ENG_QUAL                  /* the engine table is writable: the tests plug their stub engines into it */
#include "seq.c"
#include "gen_harness.h"

#if GEN_NOTE_MAX < 64
#error "build with -DGEN_NOTE_MAX=65535: this test isolates the pending-off requirement from the note budget"
#endif

static int rf_k, rf_gate, rf_kind, rf_req, rf_prev_n;
static uint32_t rf_cell;
static uint8_t rf_prev[16];

static void rf_nop(seq_t *s, int t) { (void)s; (void)t; }
static void rf_call(seq_t *s, int t, const seq_sink_t *o)
{
    int i;
    if (rf_gate == 0) {                       /* a held note ends when the next call comes (a Life cell that died) */
        for (i = 0; i < rf_prev_n; i++)
            gen_kill_tag(s, t, TAG_GEN | rf_prev[i], o);
        rf_prev_n = 0;
        s->gen[t].hold_n = 0;
    }
    for (i = 0; i < rf_k; i++) {
        uint32_t cell = rf_cell++;
        rf_req++;
        if (rf_kind == 2) {
            (void)gen_play_hit(s, t, (int)(cell % NDRUM), 100, rf_gate, o);
        } else if (gen_play_note(s, t, TAG_GEN | (cell & 127u), 40 + (int)(cell & 31u), 100, rf_gate, o) && rf_gate == 0) {
            rf_prev[rf_prev_n++] = (uint8_t)(cell & 127u);
            s->gen[t].hold_n = (uint8_t)rf_prev_n;
        }
    }
}
static void rf_setup(int kind, int k, int gate, int div)
{
    gen_eng_t e;
    gen_t g;
    tg_reset();
    e.compile = rf_nop;
    e.init = rf_nop;
    e.call = rf_call;
    e.release = 0;
    GEN_ENG[PL_TURING - PL_STARS] = e;
    rf_kind = kind;
    rf_k = k;
    rf_gate = gate;
    rf_req = 0;
    rf_cell = 0;
    rf_prev_n = 0;
    tg_par[0][TP_ENGINE] = (uint8_t)(kind == 0 ? EG_KNIT : kind == 1 ? EG_MIDI : EG_DRUMLINE);
    gen_defaults(&g, GK_TURING, kind == 2);
    g.tu.div_idx = (uint8_t)div;
    TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
    tg_par[0][TP_PLAYER] = PL_TURING;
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
static int match_off(int i)                   /* the first note-off after event i with the same track and tag, -1 none */
{
    int j;
    for (j = i + 1; j < tg_nev; j++)
        if (tg_ev[j].kind == E_OFF && tg_ev[j].trk == tg_ev[i].trk && tg_ev[j].tag == tg_ev[i].tag)
            return j;
    return -1;
}

static int last_off_drop;
static void cell_run(int kind, int K, int G, int div)
{
    uint32_t tps = GEN_DIV_TICKS[div], stop_t;
    int acc, i, j, pmin, pmax, dmin, dmax;
    const int TQ = 230;                       /* a tick in samples at 120 BPM (5512.5 / 24, rounded) */
    static char what[64];
    snprintf(what, sizeof what, "kind %d K %d gate %d div %d", kind, K, G, div);
    tg_cur = what;
    rf_setup(kind, K, G, div);
    tg_start();
    tg_run_blocks(16u * tps * (uint32_t)TQ);
    stop_t = tg_now;
    tg_stop();
    acc = kind == 2 ? tg_count(E_DRUM, 0) : gen_ons();
    last_off_drop = (int)seq_gen_off_dropped(&tg_S);
    TG_CHECK(rf_req - acc == last_off_drop);                                   /* refusals = requested - accepted */
    TG_CHECK(seq_gen_dropped(&tg_S) == 0 && seq_gen_budget_dropped(&tg_S) == 0);   /* nothing else refused */
    TG_CHECK(seq_gen_notes_dropped(&tg_S, 0) == last_off_drop);
    TG_CHECK(tg_S.t[0].off_mask == 0);
    if (kind == 2 || G == 0) {
        TG_CHECK(last_off_drop == 0);                                          /* at most 11 sounds, or K held notes: always fits 16 slots */
    } else {
        pmin = G >= (int)tps + 2 ? (G - 2) / (int)tps : 0;                    /* calls certainly still pending at a call (the off lands at +-1 tick of its call) */
        pmax = G + 1 >= (int)tps ? (G + 1) / (int)tps : 0;                    /* calls possibly still pending */
        dmin = K * (1 + pmin);
        dmax = K * (1 + pmax);
        if (dmax <= 16)
            TG_CHECK(last_off_drop == 0);
        if (dmin > 16)
            TG_CHECK(last_off_drop > 0);
    }
    if (kind == 2) {
        TG_CHECK(acc >= 1 && tg_count(E_DOFF, 0) >= 1);
        return;
    }
    TG_CHECK(gen_ons() == gen_offs());                                         /* every note-on has exactly one note-off */
    for (i = 0; i < tg_nev; i++) {
        long dt, want;
        if (tg_ev[i].kind != E_ON || !GEN_IS_TAG(tg_ev[i].tag))
            continue;
        j = match_off(i);
        TG_CHECK(j >= 0);
        if (j < 0 || tg_ev[j].t >= stop_t)
            continue;                                                          /* ended by the stop */
        dt = (long)tg_ev[j].t - (long)tg_ev[i].t;
        want = (long)(G ? G : (int)tps) * TQ;                                  /* the gate; a held note ends at the next call */
        TG_CHECK(dt + 800 >= want);                                            /* never early: an eviction would be */
        TG_CHECK(dt <= want + (long)tps * TQ + 800);                           /* at most one call late */
    }
}

/* the slot test, by hand: a full table refuses a new tag, reuses an equal tag and kind, and a refusal changes nothing */
static void t_slot(void)
{
    int i;
    uint16_t n0, q0;
    tg_cur = "slot";
    tg_reset();
    for (i = 0; i < SEQ_PENDING; i++)
        add_off(&tg_S, 0, TAG_KEY + (uint32_t)i, OFF_NOTE, 60, 0x7fffffffu, &tg_sink);
    TG_CHECK(tg_S.t[0].off_mask == 0xFFFFu);
    TG_CHECK(gen_off_slot(&tg_S, 0, TAG_GEN + 1u, OFF_NOTE) == 0);           /* full, no entry of that tag */
    TG_CHECK(gen_off_slot(&tg_S, 0, TAG_KEY + 3u, OFF_NOTE) == 1);           /* full, but an entry of that tag and kind: reused */
    TG_CHECK(gen_off_slot(&tg_S, 0, TAG_KEY + 3u, OFF_DRUM) == 0);           /* the same tag of another kind is another entry */
    n0 = tg_S.gen_n;
    q0 = tg_S.gen_q;
    TG_CHECK(gen_emit_note(&tg_S, 0, TAG_GEN + 1u, 60, 100, 1000u << 8, &tg_sink) == 0);
    TG_CHECK(tg_S.gen_n == n0 && tg_S.gen_q == q0 && seq_gen_off_dropped(&tg_S) == 1 && seq_gen_notes_dropped(&tg_S, 0) == 1);
    TG_CHECK(tg_count(E_ON, 0) == 0 && tg_count(E_OFF, 0) == 0 && tg_S.t[0].off_mask == 0xFFFFu);   /* nothing sounded, nothing was cut */
    fire_off(&tg_S, 0, &tg_S.t[0].off[0], &tg_sink);                         /* a slot frees up: the note is admitted */
    TG_CHECK(gen_emit_note(&tg_S, 0, TAG_GEN + 1u, 60, 100, 1000u << 8, &tg_sink) == 1);
    TG_CHECK(tg_S.gen_n == n0 + 1 && tg_count(E_ON, 0) == 1);
    printf("ok %s\n", tg_cur);
}

int main(void)
{
    static const int Ks[3] = {1, 3, 8}, Gs[8] = {4, 12, 36, 48, 60, 72, 95, 0};
    int kind, ki, gi, div, cells = 0;
    t_slot();
    for (kind = 0; kind < 3; kind++)
        for (ki = 0; ki < 3; ki++)
            for (gi = 0; gi < 8; gi++)
                for (div = 0; div < 12; div++) {
                    if (kind == 2 && Gs[gi] == 0)
                        continue;                                              /* a kit's hits are never held */
                    cell_run(kind, Ks[ki], Gs[gi], div);
                    cells++;
                }
    printf("ok grid (%d cells)\n", cells);
    cell_run(0, 8, 95, 0);                                                     /* the named points of the addendum: cap 8, gate 99 %, sixteenth */
    TG_CHECK(last_off_drop > 0);
    printf("   cap 8 gate 95 ticks sixteenth: %d refused\n", last_off_drop);
    cell_run(0, 3, 72, 5);                                                     /* cap 3, gate 75 %, thirty-second (72 ticks) */
    TG_CHECK(last_off_drop > 0);
    printf("   cap 3 gate 72 ticks thirty-second: %d refused\n", last_off_drop);
    cell_run(0, 8, 48, 0);                                                     /* cap 8, gate 50 %, sixteenth: on the edge of 16, either way is right */
    printf("   cap 8 gate 48 ticks sixteenth: %d refused (on the edge)\n", last_off_drop);
    printf("gen_roff: all ok\n");
    return 0;
}
