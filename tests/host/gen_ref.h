/* SPDX-License-Identifier: GPL-3.0-only */
/* Reference helpers for the generator tests: the config the sequencer compiles, the prototype's events for it, the
 * choice of spin values, and the checks on gates and held notes. Included after gen_harness.h. */
#pragma once
#include "con_tables.h"
#include "ref_con.h"

static void tg_cfg(int trk, int kit, con_cfg_t *cfg, gen_rt_t *aux)   /* what gen_sync compiles, without running anything */
{
    memset(aux, 0, sizeof *aux);
    gen_cfg_compile(&tg_S, trk, kit, cfg, aux);
}
static int tg_cfg_same(const con_cfg_t *a, const con_cfg_t *b)
{
    return a->stars == b->stars && a->rate[0] == b->rate[0] && a->rate[1] == b->rate[1] && a->rate[2] == b->rate[2] &&
           a->tilt[0] == b->tilt[0] && a->tilt[1] == b->tilt[1] && a->tilt[2] == b->tilt[2] && a->dens_thr == b->dens_thr &&
           a->entropy_q15 == b->entropy_q15 && a->n_stars == b->n_stars && a->spread == b->spread && a->base_vel == b->base_vel &&
           a->poly == b->poly && a->gate_ticks == b->gate_ticks && a->base_oct == b->base_oct && memcmp(a->snap, b->snap, 12) == 0;
}
static void tg_flat(const con_cfg_t *c, ref_cfg_t *r)
{
    int i;
    memset(r, 0, sizeof *r);
    for (i = 0; i < 3; i++) {
        r->rate[i] = c->rate[i];
        r->tilt[i] = c->tilt[i];
    }
    r->dens_thr = c->dens_thr;
    r->entropy_q15 = c->entropy_q15;
    r->cat = 0xFFFFu;                                /* by catalog number: the prototype reads its own (Calc III) stars */
    for (i = 0; i < CON_NUM_CATALOGS; i++)
        if (c->stars == &con_stars[con_cat_start[i]])
            r->cat = (uint16_t)i;
    r->n_stars = c->n_stars;
    r->spread = c->spread;
    r->base_vel = c->base_vel;
    r->poly = c->poly;
    r->gate_ticks = c->gate_ticks;
    r->base_oct = c->base_oct;
    memcpy(r->snap, c->snap, sizeof r->snap);
}
/* the prototype's events for ticks 0 .. nticks - 1 under the config the sequencer ran track trk with */
static int tg_ref(int trk, uint32_t nticks, ref_ev_t *out, int cap)
{
    ref_cfg_t r;
    tg_flat(&tg_S.gen[trk].cfg, &r);
    return ref_run(&r, (uint32_t)trk, 0, nticks, out, cap);
}

/* spin indices that give a slow, a medium and a fast event rate whatever the mapping of the record's spin byte */
static int tg_spin_slow, tg_spin_mid, tg_spin_fast, tg_spins_done;
/* the engine's event count for ticks 0 .. nticks - 1 under the config the sequencer compiles. Counted with the firmware
 * engine on whatever star table the test links (not the oracle), so tests on the shipped catalogs can pick spins too; on
 * the Calc III table it equals the prototype's count (con_lock holds the engine bit-exact to it). */
static int tg_nref_for(const tg_sp_t *p, int trk, unsigned nticks)
{
    con_cfg_t cfg;
    gen_rt_t aux;
    con_state_t s;
    con_event_t ev[CON_MAX_STARS];
    unsigned k;
    int n = 0;
    tg_stars(trk, p);
    tg_cfg(trk, 0, &cfg, &aux);
    con_reset(&s, &cfg, (uint32_t)trk);
    for (k = 0; k < nticks; k++)
        n += con_tick(&s, &cfg, k, ev);
    return n;
}
static int tg_spin_near(tg_sp_t p, int trk, int want, unsigned nticks)
{
    int sp, best = 0, bn = 0, bd = 1 << 30;
    for (sp = 0; sp < 256; sp++) {
        int n, d;
        p.spin = sp;
        n = tg_nref_for(&p, trk, nticks);
        d = n > want ? n - want : want - n;
        if (d < bd) {
            bd = d;
            best = sp;
            bn = n;
        }
    }
    TG_CHECK(bn >= want / 3 && bn <= want * 3);            /* the spin byte reaches this rate at all */
    return best;
}
static void tg_spins(void)
{
    tg_sp_t p = TG_SP0;
    if (tg_spins_done)
        return;
    tg_cur = "spins";
    tg_reset();
    p.density = 100;
    p.entropy = 0;
    tg_spin_slow = tg_spin_near(p, 0, 10, 3072);
    tg_spin_mid = tg_spin_near(p, 0, 80, 3072);
    tg_spin_fast = tg_spin_near(p, 0, 300, 3072);
    tg_spins_done = 1;
    printf("   spin indices for ~10, ~80, ~300 events in 8 bars: %d %d %d\n", tg_spin_slow, tg_spin_mid, tg_spin_fast);
}

static int tg_gen_ons(int trk, tg_ev_t **out, int cap)     /* the generator's note on events of a track, in order */
{
    int i, n = 0;
    for (i = 0; i < tg_nev && n < cap; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == trk && GEN_IS_TAG(tg_ev[i].tag))
            out[n++] = &tg_ev[i];
    return n;
}
static uint32_t tg_sig(int trk)                            /* a hash of the generator's note events of a track (kind, time, fields, tag) */
{
    uint32_t h = 2166136261u;
    int i, j;
    for (i = 0; i < tg_nev; i++) {
        const tg_ev_t *e = &tg_ev[i];
        uint32_t v[5];
        if (e->trk != trk || !(e->kind == E_ON || e->kind == E_OFF || e->kind == E_GHOST))
            continue;
        v[0] = (uint32_t)e->kind;
        v[1] = e->t;
        v[2] = (uint32_t)e->a;
        v[3] = (uint32_t)e->b;
        v[4] = e->tag;
        for (j = 0; j < 5; j++) {
            h ^= v[j];
            h *= 16777619u;
        }
    }
    return h;
}
/* timed gates: each note ends gate_ticks ticks after it started to within one stretch, or by a refire of its star */
static void tg_gates(int trk, int64_t six, int gate_ticks)
{
    int i, j, checked = 0;
    int64_t len = (int64_t)gate_ticks * (six / GEN_TICKS);
    TG_CHECK(gate_ticks > 0);
    for (i = 0; i < tg_nev; i++) {
        const tg_ev_t *on = &tg_ev[i];
        if (on->kind != E_ON || on->trk != trk || !GEN_IS_TAG(on->tag))
            continue;
        for (j = i + 1; j < tg_nev; j++)
            if (tg_ev[j].kind == E_OFF && tg_ev[j].trk == trk && tg_ev[j].tag == on->tag)
                break;
        if (j >= tg_nev) {                                 /* not ended yet: its time has not come */
            TG_CHECK((int64_t)on->t * 256 + len + 264 * 256 > (int64_t)tg_now * 256);
            continue;
        }
        {
            int64_t dt = (int64_t)(tg_ev[j].t - on->t) * 256;
            if (dt + 8 * 256 < len) {                      /* early: only a refire of the same star may end it */
                int k, again = 0;
                for (k = j + 1; k < tg_nev && tg_ev[k].t == tg_ev[j].t; k++)
                    again |= tg_ev[k].kind == E_ON && tg_ev[k].tag == on->tag;
                TG_CHECK(again);
            } else
                TG_CHECK(dt <= len + 264 * 256);
            checked++;
        }
    }
    TG_CHECK(checked > 0);
}
/* held notes: at the end of every instant no more than cap stars sound */
static void tg_sus_cap(int trk, int cap)
{
    unsigned m = 0;
    int i, c, b;
    for (i = 0; i < tg_nev; i++) {
        const tg_ev_t *e = &tg_ev[i];
        if (e->trk == trk && (e->kind == E_ON || e->kind == E_OFF) && GEN_IS_TAG(e->tag)) {
            if (e->kind == E_ON)
                m |= 1u << (e->tag & 7u);
            else
                m &= ~(1u << (e->tag & 7u));
        }
        if (i + 1 == tg_nev || tg_ev[i + 1].t != e->t) {
            for (c = 0, b = 0; b < 8; b++)
                c += (int)(m >> b & 1u);
            TG_CHECK(c <= cap);
        }
    }
}
