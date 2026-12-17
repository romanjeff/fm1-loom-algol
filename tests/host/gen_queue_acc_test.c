/* SPDX-License-Identifier: GPL-3.0-only */
/* The look-ahead queue budget's accepted counts (addendum 10.3, 11.4a): eight aligned tracks, stub engines asking for K notes a
 * call, call by call against the recurrence of the addendum (literal 128), for sigma 1 and 2, P = 1, 2, 3 and held notes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#define GEN_ENG_QUAL                  /* the engine table is writable: the tests plug their stub engines into it */
#include "seq.c"
#include "gen_harness.h"

#if GEN_NOTE_MAX < 64
#error "build with -DGEN_NOTE_MAX=65535: this test isolates the queue budget from the note budget"
#endif

#define SPEC_Q 128                    /* the addendum's budget, not the macro: a build without the budget must fail this test */
#define MINI(a, b) ((a) < (b) ? (a) : (b))

static int qa_k, qa_gate, qa_req;
static int qa_n[NTRK];
static int qa_ok_at[128];
static uint32_t qa_cell[NTRK];
static uint8_t qa_prev[NTRK][16];
static int qa_prev_n[NTRK];

static void qa_nop(seq_t *s, int t) { (void)s; (void)t; }
static void qa_call(seq_t *s, int t, const seq_sink_t *o)
{
    int i, ok = 0, c = qa_n[t]++;
    if (qa_gate == 0) {                       /* a held note ends when the next call comes (a Life cell that died) */
        for (i = 0; i < qa_prev_n[t]; i++)
            gen_kill_tag(s, t, TAG_GEN | qa_prev[t][i], o);
        qa_prev_n[t] = 0;
    }
    for (i = 0; i < qa_k; i++) {
        uint32_t cell = qa_cell[t]++ & 127u;
        int r;
        qa_req++;
        r = gen_play_note(s, t, TAG_GEN | cell, 40 + t * 3 + (int)(cell & 15u), 100, qa_gate, o);
        ok += r;
        if (r && qa_gate == 0)
            qa_prev[t][qa_prev_n[t]++] = (uint8_t)cell;
    }
    if (c < 128)
        qa_ok_at[c] += ok;
}
static void qa_setup(int sigma, int k, int gate)
{
    int t;
    gen_eng_t e;
    gen_t g;
    tg_reset();
    e.compile = qa_nop;
    e.init = qa_nop;
    e.call = qa_call;
    e.release = 0;
    GEN_ENG[PL_TURING - PL_STARS] = e;
    qa_k = k;
    qa_gate = gate;
    qa_req = 0;
    memset(qa_n, 0, sizeof qa_n);
    memset(qa_ok_at, 0, sizeof qa_ok_at);
    memset(qa_cell, 0, sizeof qa_cell);
    memset(qa_prev_n, 0, sizeof qa_prev_n);
    tg_S.send_notes = (uint8_t)(sigma == 2);                   /* MIDI out on every track: gen_side 2 */
    gen_defaults(&g, GK_TURING, 0);
    for (t = 0; t < NTRK; t++) {
        TG_CHECK(gen_store(&tg_P, t, &g) == 0);
        tg_par[t][TP_PLAYER] = PL_TURING;
        tg_par[t][TP_CHAN] = (uint8_t)(sigma == 2 ? t + 1 : 0);
    }
}

/* the addendum's recurrence, written apart from seq.c */
static void model(int sigma, int req, int P, int held, int *n, int calls)
{
    int c, j, pend, left;
    for (c = 0; c < calls; c++) {
        pend = 0;
        if (!held)
            for (j = 1; j <= P && j <= c; j++)
                pend += n[c - j];
        left = SPEC_Q - sigma * pend;
        n[c] = left <= 0 ? 0 : MINI(req, left / (sigma * (2 + held)));
    }
}

static void run_case(int sigma, int k, int gate)
{
    static char what[64];
    int P = gate / 24, held = gate == 0, req = 8 * k, c, b, calls, peak = 0, sum = 0, sum8 = 0, pin, fixed;
    int mdl[128];
    snprintf(what, sizeof what, "sigma %d K %d gate %d", sigma, k, gate);
    tg_cur = what;
    qa_setup(sigma, k, gate);
    tg_start();
    for (b = 0; b < (int)(24u * TG_L16 / 256u); b++) {
        tg_run(256);
        if (tg_S.gen_q > peak)
            peak = tg_S.gen_q;
    }
    calls = qa_n[0];
    TG_CHECK(calls >= 22 && calls <= 25);
    model(sigma, req, P, held, mdl, calls);
    for (c = 0; c < calls; c++) {
        TG_CHECK(qa_ok_at[c] == mdl[c]);                         /* call by call, the settling included */
        sum += qa_ok_at[c];
    }
    for (c = calls - 8; c < calls; c++)
        sum8 += qa_ok_at[c];
    fixed = held ? SPEC_Q / (3 * sigma) : SPEC_Q / (sigma * (2 + P));   /* the steady state of the recurrence */
    pin = MINI(req, fixed);
    TG_CHECK(sum8 >= 8 * pin - 16 && sum8 <= 8 * pin + 16);       /* the addendum's rows: within two notes a call */
    TG_CHECK(qa_req - sum == (int)seq_gen_dropped(&tg_S));        /* every refusal is the queue budget's ... */
    TG_CHECK(seq_gen_budget_dropped(&tg_S) == 0 && seq_gen_off_dropped(&tg_S) == 0);   /* ... and nothing else's */
    TG_CHECK(peak <= GEN_Q_MAX);                                  /* gen_q never above the budget */
    tg_stop();
    {
        int i, ons = 0, offs = 0;
        for (i = 0; i < tg_nev; i++) {
            ons += tg_ev[i].kind == E_ON && GEN_IS_TAG(tg_ev[i].tag);
            offs += tg_ev[i].kind == E_OFF && GEN_IS_TAG(tg_ev[i].tag);
        }
        TG_CHECK(ons == sum && offs == ons);                      /* every accepted note has its off */
    }
    printf("   %-24s accepted: first %d %d %d %d, last %d, steady %d (pin %d), refused %d\n", what, qa_ok_at[0], qa_ok_at[1],
           qa_ok_at[2], qa_ok_at[3], qa_ok_at[calls - 1], sum8 / 8, pin, qa_req - sum);
}

int main(void)
{
    static const int Ks[2] = {3, 4}, Gs[4] = {36, 60, 84, 0};
    int sigma, ki, gi;
    for (sigma = 1; sigma <= 2; sigma++)
        for (ki = 0; ki < 2; ki++)
            for (gi = 0; gi < 4; gi++)
                run_case(sigma, Ks[ki], Gs[gi]);
    printf("gen_queue_acc: all ok\n");
    return 0;
}
