/* SPDX-License-Identifier: GPL-3.0-only */
/* The random player (upstream's PL_RAND = 4) beside our generators (EUCLID .. GRIDS = 5 .. 10), merge Task 5:
 *   - a random track plays only its pool's notes, on its active slots (none set: every step);
 *   - a random track and a Stars track each play what they play alone (separate state: seq_trk_t st_* vs seq.gen[t]);
 *   - leaving random (players_follow_par) runs seq_rand_leave: the track's pool lanes are freed, its phrase state reset;
 *     the Euclid entered after it waits for its grid;
 *   - the plays line keeps !gen_steps_off (F1): a Euclid OVERLAY leaves the steps playing;
 *   - random's keys play as pressed (key_in's default branch), so a track switch or the player's change ends them.
 *   sh tests/host/rand_gen_test.sh        (one test alone: build/host/rand_gen_test NAME) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#include "seq.c"
#include "gen_harness.h"
#include "euclid.h"

#define LOOP16 (16u * TG_L16)
#define POOL_CEG ((1u << 0) | (1u << 4) | (1u << 7))   /* C, E, G */

static int is_gen_tag(uint32_t tag) { return tag >= TAG_GEN && tag < TAG_GEN + 0x100u; }
static int cell_of(uint32_t t) { return (int)((t + TG_L16 / 2u) / TG_L16); }   /* the sixteenth nearest sample t */
static int in_pool(int note, unsigned pool) { return (pool >> (note % 12) & 1u) != 0; }

typedef struct { uint32_t t; int a, b; uint32_t tag; } on_t;
static int ons_of(int trk, on_t *out, int cap)   /* a track's note-ons, in order */
{
    int i, n = 0;
    for (i = 0; i < tg_nev && n < cap; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == trk) {
            out[n].t = tg_ev[i].t;
            out[n].a = tg_ev[i].a;
            out[n].b = tg_ev[i].b;
            out[n].tag = tg_ev[i].tag;
            n++;
        }
    return n;
}

/* a random track: every slot sounds (P1 127), the phrase locked (P2, P3 0), the slot's own octave, a 16-step cycle */
static void rand_setup(int trk, unsigned pool)
{
    tg_par[trk][TP_PLAYER] = PL_RAND;
    tg_par[trk][TP_P1] = 127;
    tg_par[trk][TP_P2] = tg_par[trk][TP_P3] = 0;
    tg_par[trk][TP_P4] = 0;
    tg_par[trk][TP_RUP] = 0;
    tg_par[trk][TP_AP2] = 16;
    if (pool)
        TG_CHECK(lane_pool_set(tg_P.lane, trk, 0, (uint16_t)pool) == 0);
}

/* a 3-note pool: only C, E, G, and only on the active slots (steps holding a note); with none set every step plays */
static void t_rand_plays(void)
{
    static on_t on[64];
    int i, n;
    tg_cur = "rand_plays";
    tg_reset();
    rand_setup(0, POOL_CEG);
    tg_P.pat[0][0].st[0].note[0] = 60;
    tg_P.pat[0][0].st[0].vel = 100;
    tg_P.pat[0][0].st[6].note[0] = 62;            /* (a D: the slot's note sets the register, the pool the pitch) */
    tg_P.pat[0][0].st[6].vel = 100;
    tg_P.pat[0][0].st[11].note[0] = 60;
    tg_P.pat[0][0].st[11].vel = 100;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    n = ons_of(0, on, 64);
    TG_CHECK(n == 3);
    TG_CHECK(cell_of(on[0].t) == 0 && cell_of(on[1].t) == 6 && cell_of(on[2].t) == 11);
    for (i = 0; i < n; i++)
        TG_CHECK(in_pool(on[i].a, POOL_CEG) && on[i].a >= 60 && on[i].a < 72 && (on[i].tag & TAG_STEP));
    tg_stop();
    /* no slot set: every step of the cycle plays, from the pool */
    tg_reset();
    rand_setup(0, POOL_CEG);
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    n = ons_of(0, on, 64);
    TG_CHECK(n == 16);
    for (i = 0; i < n; i++)
        TG_CHECK(in_pool(on[i].a, POOL_CEG) && cell_of(on[i].t) == i);
    printf("ok %s\n", tg_cur);
}

/* track 0 random, track 1 Stars, four bars: each track's note stream (time, pitch, velocity, tag) is the one it plays alone */
#define NB 2000
static on_t r_alone[NB], s_alone[NB], r_both[NB], s_both[NB];
static void beside_run(int rand_on, int stars_on)
{
    tg_reset();
    if (rand_on)
        rand_setup(0, 0x0FFFu);
    if (stars_on) {
        tg_par[1][TP_PLAYER] = PL_STARS;
        tg_stars(1, &TG_SP0);
    }
    tg_start();
    tg_run_blocks(4u * LOOP16);
}
static void t_rand_beside_stars(void)
{
    int nr, ns, nr2, ns2, i;
    tg_cur = "rand_beside_stars";
    beside_run(1, 0);
    nr = ons_of(0, r_alone, NB);
    TG_CHECK(ons_of(1, s_alone, NB) == 0);
    beside_run(0, 1);
    ns = ons_of(1, s_alone, NB);
    TG_CHECK(ons_of(0, r_alone + nr, NB - nr) == 0);
    beside_run(1, 1);
    nr2 = ons_of(0, r_both, NB);
    ns2 = ons_of(1, s_both, NB);
    TG_CHECK(nr == 64 && ns >= 8);                /* (both really play: every random step, a Stars phrase) */
    TG_CHECK(nr2 == nr && ns2 == ns);
    for (i = 0; i < nr; i++)
        TG_CHECK(r_both[i].t == r_alone[i].t && r_both[i].a == r_alone[i].a && r_both[i].b == r_alone[i].b &&
                 r_both[i].tag == r_alone[i].tag);
    for (i = 0; i < ns; i++)
        TG_CHECK(s_both[i].t == s_alone[i].t && s_both[i].a == s_alone[i].a && s_both[i].b == s_alone[i].b &&
                 s_both[i].tag == s_alone[i].tag && is_gen_tag(s_both[i].tag));
    /* the two states never share storage: random's st_* are the track runtime's, a generator's are seq.gen[t] */
    {
        const char *g0 = (const char *)&tg_S.gen[0], *g1 = (const char *)(&tg_S.gen[NTRK - 1] + 1);
        const char *r0 = (const char *)&tg_S.t[0].st_seed_pit, *r1 = (const char *)(&tg_S.t[NTRK - 1].st_last_len + 1);
        TG_CHECK(r1 <= g0 || g1 <= r0);
    }
    printf("ok %s\n", tg_cur);
}

/* the player change at a pattern change: track 0 random over patterns 0 and 1 (a pool on each), pattern 1 cued; when it
 * comes in, the player is written EUCLID (as the UI would). players_follow_par runs seq_rand_leave: no pool lane of the
 * track is left, the phrase state is back to its start; Euclid's first pulse is on its grid (song position), not at once */
static int fr_done;
static uint32_t fr_at;
static void fr_hook(void)
{
    if (!fr_done && tg_S.ppat[0] == 1) {
        tg_par[0][TP_PLAYER] = PL_EUCLID;
        fr_done = 1;
        fr_at = tg_now;
    }
}
static void t_follow_rand_to_euclid(void)
{
    gen_t g;
    eu64_t out[GEN_NEU];
    int i, k, first = -1, nrand = 0;
    tg_cur = "follow_rand_to_euclid";
    tg_reset();
    rand_setup(0, POOL_CEG);
    TG_CHECK(lane_pool_set(tg_P.lane, 0, 1, (uint16_t)POOL_CEG) == 0);
    TG_CHECK(lane_pool_set(tg_P.lane, 1, 0, 0x0FFFu) == 0);   /* (another track's pool stays) */
    gen_defaults(&g, GK_EUCLID, 0);
    g.eu.g[0].en = 1;
    g.eu.g[0].steps = 16;
    g.eu.g[0].pulses = 4;
    g.eu.g[0].rot = 1;                            /* (cell 0 is not a pulse: an immediate call would show) */
    g.eu.g[0].note = 72;
    g.eu.g[0].vel = 100;
    TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
    euclid_combine_tiled(g.eu.g, g.eu.logic, 0, 16, out);
    TG_CHECK(!eu_bit(out[0], 0));
    fr_done = 0;
    tg_start();
    seq_cue_pattern(&tg_S, 0, 1);
    tg_hook = fr_hook;
    tg_run_blocks(2u * LOOP16 - TG_L16 / 2u);
    TG_CHECK(fr_done && fr_at >= LOOP16 - TG_L16 && fr_at <= LOOP16 + TG_L16);
    for (k = 0; k < NLANE; k++)                   /* seq_rand_leave ran: the track's pool lanes are free */
        TG_CHECK(!(tg_P.lane[k].used && tg_P.lane[k].trk == 0 && lane_is_pool(tg_P.lane[k].param)));
    TG_CHECK(lane_pool_get(tg_P.lane, 1, 0) == 0x0FFFu);
    TG_CHECK(tg_S.t[0].st_pool_lane == 0xFF && tg_S.t[0].st_cycle == 0 && tg_S.t[0].st_cyc == 0);
    TG_CHECK(tg_S.t[0].st_seed_pit == st_hash(0x1234567u ^ 1u * 0x9E3779B9u));
    for (i = 0; i < tg_nev; i++) {
        if (tg_ev[i].kind != E_ON || tg_ev[i].trk != 0)
            continue;
        if (is_gen_tag(tg_ev[i].tag)) {
            int c = cell_of(tg_ev[i].t);
            TG_CHECK(tg_ev[i].t >= fr_at && c >= 16 && eu_bit(out[0], c % 16) && tg_ev[i].a == 72);
            if (first < 0)
                first = c;
        } else {
            TG_CHECK(tg_ev[i].t <= fr_at);         /* (random's last note: none after the change) */
            TG_CHECK(in_pool(tg_ev[i].a, POOL_CEG));
            nrand++;
        }
    }
    TG_CHECK(nrand >= 16 && first > 16);          /* the random bar played; Euclid waited for its first pulse */
    printf("ok %s\n", tg_cur);
}

/* F1: a Euclid OVERLAY on a track whose steps play: the step note and the pulses both sound (the plays line keeps
 * !gen_steps_off; a !gen_runs there would silence the steps) */
static void t_euclid_overlay_kept(void)
{
    gen_t g;
    int i, steps = 0, pulses = 0;
    tg_cur = "euclid_overlay_kept";
    tg_reset();
    gen_defaults(&g, GK_EUCLID, 0);
    g.eu.replace = 0;
    g.eu.g[0].en = 1;
    g.eu.g[0].steps = 16;
    g.eu.g[0].pulses = 4;
    g.eu.g[0].note = 72;
    g.eu.g[0].vel = 100;
    TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
    tg_P.pat[0][0].st[2].note[0] = 60;
    tg_P.pat[0][0].st[2].vel = 100;
    tg_par[0][TP_PLAYER] = PL_EUCLID;
    tg_start();
    tg_run_blocks(LOOP16 - TG_L16 / 2u);
    for (i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk == 0) {
            steps += (tg_ev[i].tag & TAG_STEP) != 0 && tg_ev[i].a == 60;
            pulses += is_gen_tag(tg_ev[i].tag) && tg_ev[i].a == 72;
        }
    TG_CHECK(steps == 1);
    TG_CHECK(pulses == 4);
    printf("ok %s\n", tg_cur);
}

/* random's keys play as pressed (key_in's default branch): a track switch (all keys off) ends a held one, and so does a
 * change of player while it is held (to ARP: its key-up would not end it) */
static int key_offs(int note)
{
    int i, n = 0;
    for (i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_OFF && tg_ev[i].trk == 0 && tg_ev[i].tag == (TAG_KEY | (uint32_t)note);
    return n;
}
static void t_rand_keys_release(void)
{
    tg_cur = "rand_keys_release";
    tg_reset();
    rand_setup(0, POOL_CEG);
    tg_step_once(0);
    seq_key(&tg_S, 0, 64, 1, 100);
    tg_step_once(64);
    TG_CHECK(tg_count(E_ON, 0) == 1 && tg_nth(E_ON, 0, 0)->a == 64 && tg_nth(E_ON, 0, 0)->tag == (TAG_KEY | 64u));
    seq_key_all_off(&tg_S, 0);
    tg_step_once(64);
    TG_CHECK(key_offs(64) == 1);
    /* held, then the player turns ARP */
    tg_reset();
    rand_setup(0, POOL_CEG);
    tg_step_once(0);
    seq_key(&tg_S, 0, 64, 1, 100);
    tg_step_once(64);
    TG_CHECK(tg_count(E_ON, 0) == 1);
    tg_par[0][TP_PLAYER] = PL_ARP;
    tg_step_once(64);
    TG_CHECK(key_offs(64) == 1);
    printf("ok %s\n", tg_cur);
}

static const struct { const char *name; void (*fn)(void); } RG_TESTS[] = {
    {"rand_plays", t_rand_plays},
    {"rand_beside_stars", t_rand_beside_stars},
    {"follow_rand_to_euclid", t_follow_rand_to_euclid},
    {"euclid_overlay_kept", t_euclid_overlay_kept},
    {"rand_keys_release", t_rand_keys_release},
};

int main(int argc, char **argv)               /* a name runs that test alone; without one every test runs (the first failure exits) */
{
    unsigned i;
    for (i = 0; i < sizeof RG_TESTS / sizeof RG_TESTS[0]; i++)
        if (argc < 2 || !strcmp(argv[1], RG_TESTS[i].name))
            RG_TESTS[i].fn();
    printf("rand_gen: all ok\n");
    return 0;
}
