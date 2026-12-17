/* SPDX-License-Identifier: GPL-3.0-only */
/* S9: the generator's end-to-end event stream under the real sequencer against the frozen prototype. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
static void tg_trace(const seq_t *s, int t, const gtrk_t *g);
#define GEN_TRACE(s, t, g) tg_trace((s), (t), (g))
#include "seq.c"
#define TG_QUANT 0                            /* the oracle: notes at their crossing tick (Stars unquantized) */
#include "gen_harness.h"
#include "gen_ref.h"

static ref_ev_t ev_ref[20000];
static tg_ev_t *ev_ons[20000];

static void t_s9_contract(void)           /* the unit meanings the tests (and the UI) rely on, through the sequencer's own compile */
{
    con_cfg_t cfg;
    gen_rt_t aux;
    tg_sp_t p = TG_SP0;
    tg_cur = "s9_contract";
    tg_reset();
    p.poly = 8;
    p.gate = 100;
    p.density = 100;
    p.prob = 100;
    tg_stars(0, &p);
    tg_cfg(0, 0, &cfg, &aux);
    TG_CHECK(cfg.poly == 8 && cfg.gate_ticks == 0 && cfg.dens_thr == 65535u && aux.prob == 100);   /* gate 100 percent holds */
    p.poly = 3;
    p.gate = 50;
    p.density = 60;
    p.prob = 40;
    tg_stars(0, &p);
    tg_cfg(0, 0, &cfg, &aux);
    TG_CHECK(cfg.poly == 3 && cfg.gate_ticks == ref_gate_ticks(50) && cfg.dens_thr == ref_dens_thr(60) && aux.prob == 40);
    TG_CHECK(cfg.n_stars > 0 && cfg.stars == &con_stars[con_cat_start[0]]);
    {                                                        /* the UI's seq_gen_cfg is the same compile */
        con_cfg_t u;
        seq_gen_cfg(&tg_S, 0, &u);
        TG_CHECK(tg_cfg_same(&u, &cfg));
    }
    printf("ok %s\n", tg_cur);
}

static void tg_synth_case(const char *name, const tg_sp_t *p, int bpm, int bars)
{
    int64_t six = tg_six_q8(bpm);
    int nref, non, i, nt;
    tg_reset();
    tg_S.bpm = (float)bpm;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, p);
    tg_start();
    tg_run_blocks((uint32_t)((int64_t)bars * 16 * six / 256));
    TG_CHECK(tg_S.gen[0].ready && !tg_S.gen[0].kit);
    nt = tg_ticks_of(0);
    nref = tg_ref(0, (uint32_t)nt, ev_ref, 20000);
    non = tg_gen_ons(0, ev_ons, 20000);
    TG_CHECK(nt > 24 * (bars * 16 - 3) && nref >= 4 && non == nref);
    for (i = 0; i < nref; i++) {
        int64_t due = tg_tnom_q8(six, ev_ref[i].tick), at = (int64_t)ev_ons[i]->t * 256;
        TG_CHECK(ev_ons[i]->a == ev_ref[i].pitch && ev_ons[i]->b == ev_ref[i].vel);
        TG_CHECK(ev_ons[i]->tag == (TAG_GEN | ev_ref[i].star));
        TG_CHECK(at + 8 * 256 >= due && at <= due + 264 * 256);     /* within one stretch of its tick */
        if (ev_ref[i].tick % 24 == 0)                                 /* tick 0 of a sixteenth coincides with the master split */
            TG_CHECK(at + 8 * 256 >= due && at <= due + 8 * 256);
    }
    if (tg_S.gen[0].cfg.gate_ticks)
        tg_gates(0, six, tg_S.gen[0].cfg.gate_ticks);
    printf("   %-8s %3d BPM: %4d events over %5d ticks\n", name, bpm, nref, nt);
}
static void t_s9_synth(void)
{
    tg_sp_t p;
    tg_cur = "s9_synth";
    tg_spins();
    p = TG_SP0;
    p.spin = tg_spin_slow;
    tg_synth_case("slow", &p, 120, 8);
    p = TG_SP0;
    p.spin = tg_spin_mid;
    tg_synth_case("mid", &p, 120, 8);
    p = TG_SP0;
    p.spin = tg_spin_fast;
    p.poly = 8;
    p.gate = 25;
    tg_synth_case("fast", &p, 200, 8);
    p = TG_SP0;
    p.spin = tg_spin_mid;
    p.entropy = 60;
    p.density = 70;
    p.gate = 75;
    p.vel = 80;
    tg_synth_case("entropy", &p, 90, 8);
    p = TG_SP0;
    p.spin = tg_spin_mid;
    p.catalog = 7;
    p.tilt = 20;
    p.poly = 1;
    tg_synth_case("catalog7", &p, 300, 8);
    printf("ok %s\n", tg_cur);
}

/* a held note (gate 100 percent): no timed off, ended by a refire of its star, by the cap (min(poly, 6), oldest
 * first) or by stop */
static void t_s9_sustain(void)
{
    tg_sp_t p = TG_SP0;
    int ons, offs, i;
    tg_cur = "s9_sustain";
    tg_spins();
    p.spin = tg_spin_fast;
    p.gate = 100;
    p.poly = 8;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(tg_S.gen[0].cfg.gate_ticks == 0 && tg_S.gen[0].cfg.poly == 8);
    TG_CHECK(tg_S.gen[0].sus_on != 0);
    tg_sus_cap(0, 6);
    for (i = 0; i < SEQ_PENDING; i++)         /* the held ones are off[] entries that never time out */
        if (tg_S.t[0].off[i].used)
            TG_CHECK(tg_S.t[0].off[i].off_at == NEVER);
    TG_CHECK(tg_count(E_OFF, 0) > 0);          /* refires and evictions happened */
    tg_stop();
    TG_CHECK(tg_S.gen[0].sus_on == 0 && tg_S.t[0].off_mask == 0);
    ons = offs = 0;
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].trk == 0 && GEN_IS_TAG(tg_ev[i].tag)) {
            ons += tg_ev[i].kind == E_ON;
            offs += tg_ev[i].kind == E_OFF;
        }
    TG_CHECK(ons > 20 && ons == offs);         /* every note ended */
    p.poly = 3;                                /* a lower cap holds fewer */
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(tg_S.gen[0].cfg.poly == 3);
    tg_sus_cap(0, 3);
    printf("ok %s (%d notes)\n", tg_cur, ons);
}

/* note probability: a subset of the prototype's events in order, about p percent of them, none at 0, all at 100;
 * the ticks go on either way */
static void t_s9_prob(void)
{
    static ref_ev_t full[20000];
    tg_sp_t p = TG_SP0;
    int nfull, nsub, i, j, nt;
    tg_cur = "s9_prob";
    tg_spins();
    p.spin = tg_spin_fast;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    nt = tg_ticks_of(0);
    nfull = tg_ref(0, (uint32_t)nt, full, 20000);
    TG_CHECK(nfull >= 150);
    p.prob = 40;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(tg_ticks_of(0) == nt);
    nsub = tg_gen_ons(0, ev_ons, 20000);
    TG_CHECK(nsub > nfull * 2 / 10 && nsub < nfull * 6 / 10);
    for (i = 0, j = 0; i < nsub; i++) {                    /* a subsequence of the full stream */
        while (j < nfull && !((unsigned)full[j].star == (ev_ons[i]->tag & 7u) && full[j].pitch == ev_ons[i]->a && full[j].vel == ev_ons[i]->b))
            j++;
        TG_CHECK(j < nfull);
        j++;
    }
    p.prob = 0;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(tg_count(E_ON, 0) == 0 && tg_count(E_GHOST, 0) == 0 && tg_ticks_of(0) == nt);
    printf("ok %s (%d of %d kept at 40 percent)\n", tg_cur, nsub, nfull);
}

/* the OCTAVE throw (held for the melodic group) sounds the generator an octave down */
static void t_s9_octave(void)
{
    tg_sp_t p = TG_SP0;
    int nref, non, i, nt;
    tg_cur = "s9_octave";
    tg_spins();
    p.spin = tg_spin_mid;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    seq_punch_key(&tg_S, PX_MEL + PX_OCTAVE, 1, -1);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    nt = tg_ticks_of(0);
    nref = tg_ref(0, (uint32_t)nt, ev_ref, 20000);
    non = tg_gen_ons(0, ev_ons, 20000);
    TG_CHECK(nref >= 20 && non == nref);
    for (i = 0; i < nref; i++)
        TG_CHECK(ev_ons[i]->a == (ev_ref[i].pitch >= 12 ? ev_ref[i].pitch - 12 : 0));
    printf("ok %s\n", tg_cur);
}

/* the stars follow the conductor's key: a new key recompiles the snap table without resetting the rotation */
static void t_s9_key(void)
{
    tg_sp_t p = TG_SP0;
    int i, n0, n1, outside = 0;
    uint32_t ph_before[3];
    tg_cur = "s9_key";
    tg_spins();
    p.spin = tg_spin_fast;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(4u * 16u * TG_L16);
    n0 = tg_gen_ons(0, ev_ons, 20000);
    for (i = 0; i < n0; i++)
        TG_CHECK(BRAIN_SCALE[BS_MAJOR] >> ((ev_ons[i]->a - 0 + 120) % 12) & 1u);
    memcpy(ph_before, tg_S.gen[0].st.ph, sizeof ph_before);
    tg_S.brain_key = 2;                                    /* D */
    tg_run_blocks(4u * 16u * TG_L16);
    TG_CHECK(tg_S.gen[0].ready && tg_ticks_of(0) > 24 * 120);
    n1 = tg_gen_ons(0, ev_ons, 20000);
    TG_CHECK(n1 > n0 + 20);
    for (i = n0; i < n1; i++) {
        TG_CHECK(BRAIN_SCALE[BS_MAJOR] >> ((ev_ons[i]->a - 2 + 120) % 12) & 1u);          /* in D major ... */
        outside += !(BRAIN_SCALE[BS_MAJOR] >> ((ev_ons[i]->a - 0 + 120) % 12) & 1u);       /* ... and not all in C major */
    }
    TG_CHECK(outside > 0);
    TG_CHECK(tg_S.gen[0].st.ph[2] == (uint32_t)tg_S.gen[0].cfg.rate[2] * (uint32_t)tg_ticks_of(0));   /* never reset: the phase is ticks x rate */
    TG_CHECK(tg_S.gen[0].st.ph[2] != ph_before[2]);
    printf("ok %s\n", tg_cur);
}

/* no extra splits: a generator track with timed gates, notes and a signature check costs the render loop no stretch */
static void t_s9_splits(void)
{
    static const int bpms[2] = {120, 300};
    tg_sp_t p = TG_SP0;
    int b, i;
    uint32_t with[2] = {0, 0}, without[2] = {0, 0};
    tg_cur = "s9_splits";
    tg_spins();
    p.spin = tg_spin_fast;
    p.gate = 40;
    for (b = 0; b < 2; b++) {
        for (i = 0; i < 2; i++) {
            tg_reset();
            tg_S.bpm = (float)bpms[b];
            if (i == 0) {
                tg_par[0][TP_PLAYER] = PL_STARS;
                tg_stars(0, &p);
            }
            tg_P.pat[1][0].st[0].note[0] = 60;             /* some other traffic */
            tg_P.pat[1][0].st[0].vel = 100;
            tg_start();
            tg_run_blocks(8u * 16u * (uint32_t)(tg_six_q8(bpms[b]) / 256));
            if (i == 0) {
                TG_CHECK(tg_count(E_ON, 0) > 40);
                with[b] = tg_stretches;
            } else
                without[b] = tg_stretches;
        }
        TG_CHECK(with[b] == without[b]);
    }
    printf("ok %s (%u and %u stretches, equal with and without a generator)\n", tg_cur, (unsigned)with[0], (unsigned)with[1]);
}

static const int TG_ORD_H[11] = {0, 5, 9, 6, 7, 1, 10, 4, 8, 3, 2};   /* kick ltom string htom conga snare fm clap shaker open hat (0-based sounds) */

/* the picker, exhaustively: every mask, every level */
static void t_k_pick(void)
{
    gen_rt_t g;
    con_event_t e;
    unsigned mask;
    int rank[11], i, level, s, k, star;
    tg_cur = "k_pick";
    memset(&g, 0, sizeof g);
    memset(&e, 0, sizeof e);
    for (i = 0; i < 11; i++)
        rank[TG_ORD_H[i]] = i;
    for (mask = 1; mask <= 0x7FFu; mask++) {
        int count[11] = {0}, last = -1, b[11], nb = 0;
        for (k = 0, i = 0; i < 11; i++)
            k += (int)(mask >> i & 1u);
        g.kmask = (uint16_t)mask;
        g.kmap = KMAP_HEIGHT;
        for (level = 0; level < 96; level++) {
            e.pitch = (uint8_t)level;
            s = kit_pick(&g, &e);
            TG_CHECK(s >= 0 && s < 11 && (mask >> s & 1u));
            TG_CHECK(rank[s] >= last);                       /* up the height order with the level */
            last = rank[s];
            count[s]++;
            {                                                /* the plot's lane: the place of the sound among the allowed ones, low to high */
                unsigned nl = 0, lane = gen_kit_lane(mask, (unsigned)s, &nl);
                int below = 0, x;
                for (x = 0; x < 11; x++)
                    below += (int)(mask >> x & 1u) && rank[x] < rank[s];
                TG_CHECK((int)lane == below && (int)nl == k);
            }
        }
        for (s = 0; s < 11; s++) {
            if (mask >> s & 1u)
                TG_CHECK(count[s] == 96 / k || count[s] == (96 + k - 1) / k);   /* floor or ceil of 96 / k levels each */
            else
                TG_CHECK(count[s] == 0);
        }
        g.kmap = KMAP_STAR;
        for (i = 0; i < 11; i++)
            if (mask >> i & 1u)
                b[nb++] = i;
        for (star = 0; star < CON_MAX_STARS; star++) {
            e.star = (uint8_t)star;
            e.pitch = 50;
            TG_CHECK(kit_pick(&g, &e) == b[star % nb]);
        }
    }
    g.kmask = 0;                                             /* a stored 0 reads as the default eight */
    g.kmap = KMAP_HEIGHT;
    e.star = 0;
    for (level = 0; level < 96; level++) {
        e.pitch = (uint8_t)level;
        TG_CHECK(0x0FFu >> kit_pick(&g, &e) & 1u);
    }
    printf("ok %s (2047 masks)\n", tg_cur);
}

static int tg_kit_sound(unsigned mask, int map, int star, int level)
{
    int list[11], k = 0, i;
    if (mask == 0)
        mask = 0x0FF;
    if (map == KMAP_STAR) {
        for (i = 0; i < 11; i++)
            if (mask >> i & 1u)
                list[k++] = i;
        return list[star % k];
    }
    for (i = 0; i < 11; i++)
        if (mask >> TG_ORD_H[i] & 1u)
            list[k++] = TG_ORD_H[i];
    return list[level * k / 96];
}
static int tg_drums(int trk, tg_ev_t **out, int cap)
{
    int i, n = 0;
    for (i = 0; i < tg_nev && n < cap; i++)
        if (tg_ev[i].kind == E_DRUM && tg_ev[i].trk == trk)
            out[n++] = &tg_ev[i];
    return n;
}
static void tg_kit_setup(const tg_sp_t *p, unsigned mask, int map, int bpm)   /* (not started: the caller may add mutes first) */
{
    tg_reset();
    tg_S.bpm = (float)bpm;
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_kit(0, p, mask, map);
}

/* kit equivalence: the prototype's events, a sound picked for each by an independent picker, the hit through the
 * real emit_drum, its drum_off a gate later (or moved by a retrigger of the same sound), nothing ever held */
static void tg_kit_case(const char *name, const tg_sp_t *p, unsigned mask, int map, int bpm)
{
    int64_t six = tg_six_q8(bpm), len;
    int nt, nref, nd, i, j, k;
    tg_kit_setup(p, mask, map, bpm);
    tg_start();
    tg_run_blocks(8u * 16u * (uint32_t)(six / 256));
    TG_CHECK(tg_S.gen[0].ready && tg_S.gen[0].kit);
    TG_CHECK(tg_S.gen[0].cfg.spread == 8 && tg_S.gen[0].cfg.base_oct == 0 && tg_S.gen[0].cfg.gate_ticks >= 4);
    len = (int64_t)tg_S.gen[0].cfg.gate_ticks * (six / GEN_TICKS);
    nt = tg_ticks_of(0);
    nref = tg_ref(0, (uint32_t)nt, ev_ref, 20000);
    nd = tg_drums(0, ev_ons, 20000);
    TG_CHECK(nref >= 8 && nd == nref);
    for (i = 0; i < nref; i++) {
        int snd = tg_kit_sound(mask, map, ev_ref[i].star, ev_ref[i].pitch);
        int64_t due = tg_tnom_q8(six, ev_ref[i].tick), at = (int64_t)ev_ons[i]->t * 256;
        TG_CHECK(ev_ref[i].pitch <= 95);
        TG_CHECK(ev_ons[i]->a == snd && ev_ons[i]->b == ev_ref[i].vel && ev_ons[i]->c == 0);
        TG_CHECK(at + 8 * 256 >= due && at <= due + 264 * 256);
    }
    for (i = 0; i < tg_nev; i++) {                           /* each hit's off: a gate later, unless the sound hit again first */
        const tg_ev_t *h = &tg_ev[i];
        int moved = 0, found = 0;
        if (h->kind != E_DRUM || h->trk != 0)
            continue;
        for (j = i + 1; j < tg_nev && !found; j++) {
            if (tg_ev[j].kind == E_DRUM && tg_ev[j].trk == 0 && tg_ev[j].a == h->a)
                moved = 1;
            if (tg_ev[j].kind == E_DOFF && tg_ev[j].trk == 0 && tg_ev[j].a == h->a) {
                int64_t dt = (int64_t)(tg_ev[j].t - h->t) * 256;
                if (!moved)
                    TG_CHECK(dt + 8 * 256 >= len && dt <= len + 264 * 256);
                found = 1;
            }
        }
        if (!found)
            TG_CHECK((int64_t)h->t * 256 + len + 264 * 256 > (int64_t)tg_now * 256 || moved);
    }
    for (k = 0; k < SEQ_PENDING; k++)
        TG_CHECK(!tg_S.t[0].off[k].used || tg_S.t[0].off[k].off_at != NEVER);   /* sustain is forbidden on a kit */
    printf("   %-8s %3d BPM: %4d hits\n", name, bpm, nref);
}
static void t_k_equiv(void)
{
    tg_sp_t p;
    tg_cur = "k_equiv";
    tg_spins();
    p = TG_SP0;
    p.spin = tg_spin_mid;
    tg_kit_case("height8", &p, 0x0FF, KMAP_HEIGHT, 120);
    p.spin = tg_spin_fast;
    tg_kit_case("star8", &p, 0x0FF, KMAP_STAR, 150);
    p.spin = tg_spin_mid;
    tg_kit_case("all11", &p, 0x7FF, KMAP_HEIGHT, 120);
    tg_kit_case("custom", &p, 0x1A5, KMAP_STAR, 100);
    p.gate = 100;                                            /* a kit asked to hold: still a timed gate */
    tg_kit_case("nohold", &p, 0x0FF, KMAP_HEIGHT, 120);
    printf("ok %s\n", tg_cur);
}

/* the track's mute, the scene's per-sound mutes and a punch fill, on a kit */
static void t_k_mutes(void)
{
    tg_sp_t p = TG_SP0;
    int nref, nt, i, msnd, nmsnd = 0, nd;
    int64_t six = tg_six_q8(120);
    tg_cur = "k_mutes";
    tg_spins();
    p.spin = tg_spin_mid;
    tg_kit_setup(&p, 0x0FF, KMAP_HEIGHT, 120);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    nt = tg_ticks_of(0);
    nref = tg_ref(0, (uint32_t)nt, ev_ref, 20000);
    TG_CHECK(nref >= 20);
    msnd = tg_kit_sound(0x0FF, KMAP_HEIGHT, ev_ref[0].star, ev_ref[0].pitch);
    for (i = 0; i < nref; i++)
        nmsnd += tg_kit_sound(0x0FF, KMAP_HEIGHT, ev_ref[i].star, ev_ref[i].pitch) == msnd;
    tg_kit_setup(&p, 0x0FF, KMAP_HEIGHT, 120);               /* the scene mutes one sound: its hits become ghosts */
    tg_S.kmute[0] = (uint16_t)(1u << msnd);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    nd = tg_count(E_DRUM, 0);
    TG_CHECK(nd == nref - nmsnd && tg_count(E_GHOST, 0) == nmsnd);
    for (i = 0; i < tg_nev; i++) {
        TG_CHECK(!(tg_ev[i].kind == E_DRUM && tg_ev[i].trk == 0 && tg_ev[i].a == msnd));
        TG_CHECK(!(tg_ev[i].kind == E_GHOST && tg_ev[i].trk == 0 && tg_ev[i].a != msnd));
    }
    tg_kit_setup(&p, 0x0FF, KMAP_HEIGHT, 120);               /* the track is muted: every hit is a ghost of its sound */
    tg_S.mute = 1u;
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(tg_count(E_DRUM, 0) == 0 && tg_count(E_GHOST, 0) == nref);
    for (i = 0; i < nref; i++)
        TG_CHECK(tg_nth(E_GHOST, 0, i)->a == tg_kit_sound(0x0FF, KMAP_HEIGHT, ev_ref[i].star, ev_ref[i].pitch));
    tg_kit_setup(&p, 0x0FF, KMAP_HEIGHT, 120);               /* a build fill (kit: snares) replaces the generator while held */
    seq_punch_key(&tg_S, PX_BUILD, 1, -1);
    tg_start();
    tg_run_blocks(2u * 16u * (uint32_t)(six / 256));
    TG_CHECK(tg_count(E_DRUM, 0) > 0);
    for (i = 0; i < tg_nev; i++)
        TG_CHECK(!(tg_ev[i].kind == E_DRUM && tg_ev[i].trk == 0 && tg_ev[i].a != 1));   /* only the fill's snares (sound 1) */
    printf("ok %s\n", tg_cur);
}

/* the engine of a track changes with the record unchanged: the kit flag in the signature makes the sequencer recompile for
 * the kit (fixed spread and octave, a gate of 4 to 99 ticks, the kit's sounds), and back */
static void t_s9_engine_change(void)
{
    tg_sp_t p = TG_SP0;
    tg_cur = "s9_engine_change";
    tg_spins();
    p.spin = tg_spin_fast;
    p.gate = 100;
    tg_reset();
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(tg_S.gen[0].ready && !tg_S.gen[0].kit && tg_S.gen[0].cfg.gate_ticks == 0);
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;                      /* the record is byte for byte the same */
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(tg_S.gen[0].kit && tg_S.gen[0].cfg.gate_ticks >= 4 && tg_S.gen[0].cfg.spread == 8 && tg_S.gen[0].cfg.base_oct == 0);
    TG_CHECK(tg_S.gen[0].kmask != 0 && tg_count(E_DRUM, 0) > 0);
    tg_par[0][TP_ENGINE] = EG_KNIT;
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(!tg_S.gen[0].kit && tg_S.gen[0].cfg.gate_ticks == 0);
    printf("ok %s\n", tg_cur);
}

/* the project's scale (not just its key): in C minor, or any scale but chromatic, every note is inside the scale, the
 * prototype (given the sequencer's own snap table) agrees event for event, and the same run in chromatic is not inside it */
static int tg_run_scale(int scale, int key, tg_ev_t **ons)
{
    tg_sp_t p = TG_SP0;
    int nt, nref, non;
    tg_spins();
    p.spin = tg_spin_fast;
    tg_reset();
    tg_S.brain_key = (uint8_t)key;
    tg_S.brain_scale = (uint8_t)scale;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    nt = tg_ticks_of(0);
    nref = tg_ref(0, (uint32_t)nt, ev_ref, 20000);
    non = tg_gen_ons(0, ons, 20000);
    TG_CHECK(nref >= 100 && non == nref);
    return non;
}
static void t_s9_scale(void)
{
    static const int sc[3] = {BS_MINOR, BS_PENTA, BS_HARM_MINOR};
    int i, k, non, outside;
    tg_cur = "s9_scale";
    for (k = 0; k < 3; k++) {
        non = tg_run_scale(sc[k], 3, ev_ons);
        for (i = 0; i < non; i++) {
            TG_CHECK(BRAIN_SCALE[sc[k]] >> ((ev_ons[i]->a - 3 + 120) % 12) & 1u);       /* inside the scale, rooted on the key */
            TG_CHECK(ev_ons[i]->a == ev_ref[i].pitch && ev_ons[i]->b == ev_ref[i].vel);
        }
    }
    non = tg_run_scale(BS_CHROMATIC, 3, ev_ons);
    for (i = 0, outside = 0; i < non; i++)
        outside += !(BRAIN_SCALE[BS_MINOR] >> ((ev_ons[i]->a - 3 + 120) % 12) & 1u);
    TG_CHECK(outside > 0);                                   /* so the check above could fail */
    printf("ok %s\n", tg_cur);
}

/* EG_MIDI is the synth path: a TAG_GEN note on, a per-star off entry, MIDI out whatever MIDI OUT says, hold and polyphony
 * as on a synth (is_drum is EG_DRUMLINE only, so no drum call) */
static void t_s9_midi_engine(void)
{
    tg_sp_t p = TG_SP0;
    int i, midi_on_n = 0, ons;
    tg_cur = "s9_midi_engine";
    tg_spins();
    p.spin = tg_spin_fast;
    p.gate = 100;
    p.poly = 3;
    tg_reset();
    tg_par[0][TP_ENGINE] = EG_MIDI;
    tg_par[0][TP_PLAYER] = PL_STARS;
    tg_S.send_notes = 0;                                     /* MIDI OUT off: a MIDI track sends regardless */
    tg_stars(0, &p);
    tg_start();
    tg_run_blocks(8u * 16u * TG_L16);
    TG_CHECK(!tg_S.gen[0].kit && tg_S.gen[0].sus_on != 0);
    ons = tg_gen_ons(0, ev_ons, 20000);
    TG_CHECK(ons > 20 && tg_count(E_DRUM, 0) == 0);
    for (i = 0; i < ons; i++)
        TG_CHECK(ev_ons[i]->tag == (TAG_GEN | (ev_ons[i]->tag & 7u)));
    for (i = 0; i < tg_nev; i++)
        midi_on_n += tg_ev[i].kind == E_MIDI && (tg_ev[i].a & 0xF0) == 0x90;
    TG_CHECK(midi_on_n >= ons);                              /* every note on went out as MIDI too */
    tg_sus_cap(0, 3);
    for (i = 0; i < SEQ_PENDING; i++)
        TG_CHECK(!tg_S.t[0].off[i].used || tg_S.t[0].off[i].off_at == NEVER);   /* held: no timed off */
    tg_stop();
    TG_CHECK(tg_S.gen[0].sus_on == 0 && tg_S.t[0].off_mask == 0);
    printf("ok %s (%d notes, %d MIDI note ons)\n", tg_cur, ons, midi_on_n);
}

int main(void)
{
    tg_spins();
    t_s9_contract();
    t_s9_synth();
    t_s9_sustain();
    t_s9_prob();
    t_s9_octave();
    t_s9_key();
    t_s9_splits();
    t_s9_engine_change();
    t_s9_scale();
    t_s9_midi_engine();
    t_k_pick();
    t_k_equiv();
    t_k_mutes();
    printf("all generator equivalence tests passed\n");
    return 0;
}
