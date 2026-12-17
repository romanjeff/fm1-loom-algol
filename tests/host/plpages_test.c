/* SPDX-License-Identifier: GPL-3.0-only */
/* The Players group's page tables, the kit K1 list, the tp_page_param rule and the PRESET rule (spec section 4). */
#include <stdio.h>
#include "plpages.h"

static int fails;
/* the fugue's number in the checks below (fugue T5a fix 1): PL_FUGUE exists only with its module; without it PLP_HAS_FUGUE
 * is 0 and the 13 is never compared */
#if MOD_FUGUE
#define T_FUGUE PL_FUGUE
#else
#define T_FUGUE 13
#endif
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* (the numbering itself is plpages.h's static asserts: PL_RAND 4, EUCLID .. GRIDS 5 .. 9 in picker order, the song machine's
 * BASS, CHORDS, GROOVE 10 .. 12, NPL 13; Life cut) */

/* the Weave page is gone (stubbed 2026-11-04, the Turing/Grids round Task 1B): OFF one page, strum and hold two, the arp,
 * random and every generator three; an aux track has no Players group (one page-less slot, so no "% n" divides by 0:
 * ARP there does nothing, ui.c page_button) */
static const struct { int kind, pl, n, slot[4], presses[4]; } TAB[] = {
    {PLK_SYNTH, PL_OFF,    1, {PLS_P1, 0, 0, 0},           {1, 0, 0, 0}},
    {PLK_SYNTH, PL_STRUM,  2, {PLS_P1, PLS_P2, 0, 0},      {1, 2, 0, 0}},
    {PLK_SYNTH, PL_HOLD,   2, {PLS_P1, PLS_P2, 0, 0},      {1, 2, 0, 0}},
    {PLK_SYNTH, PL_ARP,    3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_SYNTH, PL_RAND,   3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},   /* random: upstream's ARPP, page 3 its octaves */
    {PLK_KIT,   PL_RAND,   1, {PLS_P1, 0, 0, 0},           {1, 0, 0, 0}},   /* a kit's 4 reads OFF */
    {PLK_SYNTH, PL_EUCLID, 3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_SYNTH, PL_STARS,  3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_KIT,   PL_OFF,    1, {PLS_P1, 0, 0, 0},           {1, 0, 0, 0}},
    {PLK_KIT,   PL_EUCLID, 3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_KIT,   PL_STARS,  3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_SYNTH, PL_TURING, 3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_SYNTH, PL_GRIDS,  1, {PLS_P1, 0, 0, 0},           {1, 0, 0, 0}},   /* stale on a synth: reads OFF */
    {PLK_KIT,   PL_TURING, 3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_KIT,   PL_GRIDS,  3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},
    {PLK_SYNTH, PL_NEBULA, 3, {PLS_P1, PLS_P2, PLS_P3, 0}, {1, 2, 2, 0}},   /* a stored 7 on a synth: its pages */
    {PLK_KIT,   PL_NEBULA, 1, {PLS_P1, 0, 0, 0},           {1, 0, 0, 0}},   /* a kit reads it OFF */
    {PLK_AUX,   PL_OFF,    1, {PLS_P1, 0, 0, 0},           {1, 0, 0, 0}},   /* (no group: ARP does nothing there) */
};
#define NTAB ((int)(sizeof TAB / sizeof TAB[0]))

static void t_tables(void)
{
    for (int t = 0; t < NTAB; t++) {
        int n = TAB[t].n;
        CHECK(plp_n(TAB[t].kind, TAB[t].pl) == n);
        CHECK(plp_slot(TAB[t].kind, TAB[t].pl, n - 1) <= PLS_P3);               /* no Weave page (cut) */
        for (int i = 0; i < n; i++) {
            CHECK(plp_slot(TAB[t].kind, TAB[t].pl, i) == TAB[t].slot[i]);
            CHECK(plp_slot(TAB[t].kind, TAB[t].pl, i + n) == TAB[t].slot[i]);   /* SELECT wraps both ways */
            CHECK(plp_slot(TAB[t].kind, TAB[t].pl, i - n) == TAB[t].slot[i]);
            CHECK(plp_index(TAB[t].kind, TAB[t].pl, TAB[t].slot[i]) == i);
            CHECK(plp_presses(TAB[t].kind, TAB[t].pl, i) == TAB[t].presses[i]);
            for (int j = i + 1; j < n; j++)
                CHECK(TAB[t].slot[i] != TAB[t].slot[j]);
        }
    }
    CHECK(plp_index(PLK_SYNTH, PL_OFF, PLS_P2) == -1);                          /* a page the group does not have */
    CHECK(plp_index(PLK_SYNTH, PL_STRUM, PLS_P3) == -1);
    printf("ok tables\n");
}

static void t_stale(void)
{
    CHECK(plp_eff(PLK_KIT, PL_ARP) == PL_OFF && plp_eff(PLK_KIT, PL_STRUM) == PL_OFF && plp_eff(PLK_KIT, PL_HOLD) == PL_OFF);
    CHECK(plp_eff(PLK_KIT, PL_EUCLID) == PL_EUCLID && plp_eff(PLK_KIT, PL_STARS) == PL_STARS && plp_eff(PLK_KIT, 0) == PL_OFF);
    CHECK(plp_eff(PLK_SYNTH, PL_STARS) == PL_STARS && plp_eff(PLK_SYNTH, PL_HOLD) == PL_HOLD);
    CHECK(plp_eff(PLK_SYNTH, NPL) == PL_OFF && plp_eff(PLK_SYNTH, NPL + 1) == PL_ARP);     /* the old '% NPL' */
    CHECK(plp_eff(PLK_AUX, PL_STARS) == PL_OFF);
    /* a stale kit value still gets the OFF page set */
    CHECK(plp_n(PLK_KIT, PL_HOLD) == 1 && plp_slot(PLK_KIT, PL_HOLD, 1) == PLS_P1);
    CHECK(plp_eff(PLK_KIT, PL_TURING) == PL_TURING && plp_eff(PLK_KIT, PL_GRIDS) == PL_GRIDS);
    CHECK(plp_eff(PLK_SYNTH, PL_TURING) == PL_TURING);
    CHECK(plp_eff(PLK_SYNTH, PL_GRIDS) == PL_OFF);                              /* a stale GRIDS on a synth reads OFF */
    CHECK(plp_eff(PLK_AUX, PL_GRIDS) == PL_OFF && plp_eff(PLK_AUX, PL_TURING) == PL_OFF);
    CHECK(plp_eff(PLK_SYNTH, NPL + PL_GRIDS) == PL_OFF && plp_eff(PLK_KIT, NPL + PL_GRIDS) == PL_GRIDS);   /* the modulus */
    CHECK(plp_eff(PLK_SYNTH, PL_EUCLID) == PL_EUCLID && plp_eff(PLK_SYNTH, 5) == PL_EUCLID);   /* EUCLID is 5 now */
    printf("ok stale\n");
}

static void t_kit_step(void)
{
    int v = PL_OFF;
    v = plp_kit_step(v, 1);  CHECK(v == PL_EUCLID);
    v = plp_kit_step(v, 1);  CHECK(v == PL_STARS);
    v = plp_kit_step(v, 1);  CHECK(v == PL_STARS);                              /* G6: the walk ends at STARS (clamps) */
    v = plp_kit_step(v, -1); CHECK(v == PL_EUCLID);
    v = plp_kit_step(v, -1); CHECK(v == PL_OFF);
    v = plp_kit_step(v, -1); CHECK(v == PL_OFF);
    CHECK(plp_kit_step(PL_STRUM, 1) == PL_EUCLID);                              /* a stale 2 reads OFF, then one step */
    CHECK(plp_kit_step(PL_HOLD, -1) == PL_OFF);
    printf("ok kit_step\n");
}

/* slot 4 is upstream's random player, in force from merge Task 5 (PLP_HAS_RAND 1): a synth reads it as itself, a kit and
 * an aux track as OFF. It is not a generator and the sequencer does not tick it (it plays the steps' slots); its keys play
 * as pressed (seq.c key_in's default branch), so it is direct: a track switch and a change of player end them */
static void t_rand_in_force(void)
{
    CHECK(PL_RAND == 4 && PLP_HAS_RAND == 1);
    CHECK(plp_eff(PLK_SYNTH, PL_RAND) == PL_RAND && plp_eff(PLK_SYNTH, NPL + PL_RAND) == PL_RAND);
    CHECK(plp_eff(PLK_KIT, PL_RAND) == PL_OFF && plp_eff(PLK_AUX, PL_RAND) == PL_OFF);
    CHECK(!plp_is_gen(PL_RAND) && !plp_runs(PL_RAND) && !plp_is_euclid(PL_RAND) && !plp_layers_steps(PL_RAND));
    CHECK(plp_direct(PL_RAND));
    CHECK(plp_selectable(PLK_SYNTH, PL_RAND) && !plp_selectable(PLK_KIT, PL_RAND) && !plp_selectable(PLK_AUX, PL_RAND));
    CHECK(plp_load(PLK_SYNTH, PL_RAND) == PL_RAND && plp_load(PLK_KIT, PL_RAND) == PL_OFF);
    CHECK(plp_preset(PLK_SYNTH, PL_RAND, PLS_P1) == PLP_SOUND);                 /* PRESET is the sound's, as on ARP */
    CHECK(plp_tp_rule(PLK_SYNTH, PL_RAND, PLS_P1, 1) == PLR_TP + TP_P1);        /* its knobs are TP_* (its own rows, t_rand_selectable) */
    printf("ok rand_in_force\n");
}

/* random's Players pages (merge Task 7): a synth picks it (K1 between HOLD and EUCLID), a kit never; four pages
 * (upstream's ARPP: Players, Players 2, Players 3 = its octaves); its knobs are TP_* rows of its own */
static void t_rand_selectable(void)
{
    CHECK(plp_selectable(PLK_SYNTH, PL_RAND));
    CHECK(!plp_selectable(PLK_KIT, PL_RAND));
    CHECK(plp_synth_step(PL_HOLD, 1) == PL_RAND);
    CHECK(plp_synth_step(PL_RAND, 1) == PL_EUCLID);
    CHECK(plp_n(PLK_SYNTH, PL_RAND) == 3);
    CHECK(plp_slot(PLK_SYNTH, PL_RAND, 2) == PLS_P3 && plp_slot(PLK_SYNTH, PL_RAND, 3) == PLS_P1);
    for (int k = 0; k < 4; k++) {
        CHECK(plp_tp_rule(PLK_SYNTH, PL_RAND, PLS_P1, k) == (k == 0 ? PLR_PLAYER : PLR_TP + TP_PLAYER + k));   /* P1..P3 */
        CHECK(plp_tp_rule(PLK_SYNTH, PL_RAND, PLS_P2, k) == PLR_TP + TP_AP1 + k);   /* time, length, vel, gate */
        CHECK(plp_tp_rule(PLK_SYNTH, PL_RAND, PLS_P3, k) ==
              (k == 0 ? PLR_TP + TP_P4 : k == 1 ? PLR_TP + TP_RUP : PLR_NONE));   /* the octaves down and up */
        CHECK(plp_tp_rule(PLK_KIT, PL_RAND, PLS_P2, k) == PLR_NONE);              /* a kit's 4 reads OFF */
    }
    CHECK(plp_tp_rule(PLK_SYNTH, PL_RAND, PLS_P3 + 1, 0) == PLR_LEGACY);         /* (past the Players slots) */
    CHECK(PLR_TP + TP_RUP > PLR_TP && PLR_TP > PLR_PLAYER);                      /* (a TP_* row never collides with a code) */
    printf("ok rand_selectable\n");
}

/* the one picker predicate (product-line section 5 rule 2): only the working players */
static void t_selectable(void)
{
    for (int pl = -1; pl <= NPL; pl++) {
        int syn = pl == PL_OFF || pl == PL_ARP || pl == PL_STRUM || pl == PL_HOLD || pl == PL_EUCLID || pl == PL_STARS ||
                  (PLP_HAS_RAND && pl == PL_RAND) || pl == PL_NEBULA || (PLP_HAS_TURING && pl == PL_TURING) ||
                  (PLP_HAS_SONG && (pl == PL_BASS || pl == PL_CHORDS)) || (PLP_HAS_FUGUE && pl == T_FUGUE);
        CHECK(plp_selectable(PLK_SYNTH, pl) == syn);
        CHECK(plp_selectable(PLK_KIT, pl) == (pl == PL_OFF || pl == PL_EUCLID || pl == PL_STARS ||
                                              (PLP_HAS_TURING && pl == PL_TURING) || (PLP_HAS_GRIDS && pl == PL_GRIDS) ||
                                              (PLP_HAS_SONG && pl == PL_GROOVE)));
        CHECK(plp_selectable(PLK_AUX, pl) == (pl == PL_OFF));
    }
    printf("ok selectable\n");
}

/* a synth's K1 on the Players page: off, arp, strum, hold, rand, euclid, stars, nebula (clamped) */
static void t_synth_step(void)
{
    static const int WALK[] = {PL_ARP, PL_STRUM, PL_HOLD, PL_RAND, PL_EUCLID, PL_STARS, PL_NEBULA, PL_NEBULA};
    int v = PL_OFF;
    for (int i = 0; i < 8; i++) {
        v = plp_synth_step(v, 1);
        CHECK(v == WALK[i]);
    }
    CHECK(plp_synth_step(PL_HOLD, 1) == PL_RAND);
    CHECK(plp_synth_step(PL_RAND, 1) == PL_EUCLID);
    CHECK(plp_synth_step(PL_EUCLID, -1) == PL_RAND);
    CHECK(plp_synth_step(PL_RAND, -1) == PL_HOLD);
    CHECK(plp_synth_step(PL_STARS, 1) == PL_NEBULA);
    CHECK(plp_synth_step(PL_NEBULA, 1) == PL_NEBULA);
    CHECK(plp_synth_step(PL_OFF, -1) == PL_OFF);
    CHECK(plp_synth_step(PL_GRIDS, 1) == PL_ARP);                               /* a stale GRIDS reads OFF, then one step */
    CHECK(plp_synth_step(PL_HOLD, 3) == PL_RAND);                               /* one step per call, whatever the detents */
    printf("ok synth_step\n");
}

static void t_direct(void)
{
    CHECK(plp_direct(PL_OFF) && plp_direct(PL_EUCLID) && plp_direct(PL_STARS));
    CHECK(plp_direct(PL_TURING) && plp_direct(PL_GRIDS));   /* keys play as pressed under the new players */
    CHECK(!plp_direct(PL_ARP) && !plp_direct(PL_STRUM) && !plp_direct(PL_HOLD));
    CHECK(plp_is_gen(PL_EUCLID) && plp_is_gen(PL_STARS) && !plp_is_gen(PL_OFF) && !plp_is_gen(PL_HOLD));
    CHECK(plp_is_gen(PL_TURING) && plp_is_gen(PL_GRIDS) && !plp_is_gen(NPL) && !plp_is_gen(-1));
    for (int pl = -1; pl <= NPL; pl++)                                          /* (random: key_in's default branch too) */
        CHECK(plp_direct(pl) == (pl == PL_OFF || pl == PL_RAND || (pl >= PL_EUCLID && pl <= PL_GROOVE + MOD_FUGUE)));
    printf("ok direct\n");
}

/* runs live: EUCLID (G7: a layer over the steps), STARS, NEBULA, TURING, GRIDS; the black keys toggle sounds under STARS,
 * TURING. Only EUCLID leaves the steps playing (overlay); EUCLID and STARS wait for their grid when entered (no
 * immediate call) */
static void t_runs(void)
{
    for (int pl = -1; pl <= NPL; pl++) {
        CHECK(plp_runs(pl) == (pl >= PL_EUCLID && pl <= PL_GROOVE + MOD_FUGUE));   /* (13: the fugue's, with its module) */
        CHECK(plp_is_gen(pl) == (pl >= PL_EUCLID && pl <= PL_GROOVE + MOD_FUGUE));
        CHECK(plp_kit_sounds(pl) == (pl == PL_STARS || pl == PL_TURING));
        CHECK(plp_layers_steps(pl) == (pl == PL_EUCLID));
        CHECK(plp_is_euclid(pl) == (pl == PL_EUCLID));
        CHECK(plp_on_grid(pl) == (pl == PL_EUCLID || pl == PL_STARS || pl == PL_NEBULA ||
                                  (PLP_HAS_SONG && (pl == PL_GROOVE || pl == PL_BASS))));
    }
    CHECK(plp_runs(PL_EUCLID) && plp_is_gen(PL_EUCLID));
    printf("ok runs\n");
}

static void t_tp_rule(void)
{
    for (int k = 0; k < 4; k++) {
        for (int pl = PL_EUCLID; pl <= PL_GRIDS; pl++)
            for (int slot = PLS_P1; slot <= PLS_P3; slot++) {
                int want = slot == PLS_P1 && k == 0 ? PLR_PLAYER : PLR_NONE;    /* generator knobs are not TP_* */
                if (pl != PL_GRIDS)                                             /* (GRIDS on a synth reads OFF: the old rows) */
                    CHECK(plp_tp_rule(PLK_SYNTH, pl, slot, k) == want);
                CHECK(plp_tp_rule(PLK_KIT, pl, slot, k) == want);
            }
        for (int slot = PLS_P1; slot <= PLS_P3; slot++)
            CHECK(plp_tp_rule(PLK_KIT, PL_OFF, slot, k) == (slot == PLS_P1 && k == 0 ? PLR_PLAYER : PLR_NONE));
        for (int pl = PL_OFF; pl <= PL_HOLD; pl++)                              /* the old rows run as they did */
            for (int slot = PLS_P1; slot <= PLS_P3; slot++)
                CHECK(plp_tp_rule(PLK_SYNTH, pl, slot, k) == (slot == PLS_P1 && k == 0 ? PLR_PLAYER : PLR_LEGACY));
        CHECK(plp_tp_rule(PLK_AUX, PL_OFF, PLS_P1, k) == PLR_LEGACY);
    }
    CHECK(plp_tp_rule(PLK_SYNTH, PL_STARS, PLS_P3 + 1, 0) == PLR_LEGACY);       /* (past the Players slots) */
    printf("ok tp_rule\n");
}

/* the PRESET rule: on a generator page PRESET is the generator's; everywhere else it is the sound's as before */
static void t_preset_rule(void)
{
    for (int kind = PLK_SYNTH; kind <= PLK_KIT; kind++)
        for (int pl = PL_OFF; pl < NPL; pl++) {
            int eff = plp_eff(kind, pl);
            for (int slot = PLS_P1; slot <= PLS_P3; slot++)
                CHECK(plp_preset(kind, pl, slot) == (plp_is_gen(eff) ? PLP_GEN : PLP_SOUND));
            CHECK(plp_preset(kind, pl, PLS_P4) == (eff == PL_CHORDS && PLP_HAS_SONG ? PLP_GEN : PLP_NONE));   /* (the Chords'
                                                       * fourth page, Task 12; no one else's) */
            CHECK(plp_preset(kind, pl, PLS_P4 + 1) == PLP_NONE);
        }
    for (int pl = PL_OFF; pl < NPL; pl++)
        for (int slot = PLS_P1; slot <= PLS_P4 + 1; slot++)
            CHECK(plp_preset(PLK_AUX, pl, slot) == PLP_NONE);
    CHECK(plp_preset(PLK_KIT, PL_ARP, PLS_P1) == PLP_SOUND);                    /* a stale kit ARP reads OFF: sound */
    printf("ok preset_rule\n");
}

/* the song machine's players (song machine Task 3): BASS 10 and CHORDS 11 a synth's, GROOVE 12 a kit's; generators the
 * sequencer ticks (stubs until Tasks 10..12). While the song machine is held back (SONG_LIVE 0, every build today: G6) a
 * stored 10..12 reads OFF on every kind of track, loads as OFF and no K1 walk reaches it; live, each is in force and
 * offered on its own kind of track only */
static void t_song_players(void)
{
    CHECK(PL_BASS == 10 && PL_CHORDS == 11 && PL_GROOVE == 12 && NPL == 13 + MOD_FUGUE && PLP_HAS_SONG == SONG_LIVE);
    for (int pl = PL_BASS; pl <= PL_GROOVE; pl++) {
        int syn = pl != PL_GROOVE, live = PLP_HAS_SONG;
        CHECK(plp_is_gen(pl) && plp_runs(pl) && plp_direct(pl) && plp_on_grid(pl) == live &&
              !plp_kit_sounds(pl));                    /* (on the grid: Groove, Task 10; Bass, Task 11; Chords, Task 12) */
        CHECK(plp_n(PLK_KIT, pl) == (live && !syn ? 2 : 1));   /* (groove: Groove and Groove 2, Task 10) */
        CHECK(plp_n(PLK_SYNTH, pl) == (live && syn ? (pl == PL_CHORDS ? 4 : 3) : 1));   /* (chords: four pages, Task 12) */
        CHECK(plp_eff(PLK_SYNTH, pl) == (live && syn ? pl : PL_OFF));
        CHECK(plp_eff(PLK_KIT, pl) == (live && !syn ? pl : PL_OFF));
        CHECK(plp_eff(PLK_AUX, pl) == PL_OFF && plp_eff(PLK_SYNTH, NPL + pl) == plp_eff(PLK_SYNTH, pl));
        CHECK(plp_selectable(PLK_SYNTH, pl) == (live && syn) && plp_selectable(PLK_KIT, pl) == (live && !syn));
        CHECK(plp_load(PLK_SYNTH, pl) == (live && syn ? pl : PL_OFF) && plp_load(PLK_KIT, pl) == (live && !syn ? pl : PL_OFF));
    }
    CHECK(plp_synth_step(PL_NEBULA, 1) == (PLP_HAS_SONG ? PL_BASS : PL_NEBULA));   /* (turing, grids skipped: stubs) */
    CHECK(plp_synth_step(PL_CHORDS, 1) == (PLP_HAS_FUGUE ? T_FUGUE : PLP_HAS_SONG ? PL_CHORDS : PL_ARP));   /* (held back:
                                                       * a stored 11 reads OFF; the fugue live: on to it, fugue T5a fix 1) */
    if (PLP_HAS_FUGUE) {                               /* (the walk ends at the fugue, back to Chords; a kit's never reaches it) */
        CHECK(plp_synth_step(T_FUGUE, 1) == T_FUGUE && plp_synth_step(T_FUGUE, -1) == PL_CHORDS);
        CHECK(plp_kit_step(PL_GROOVE, 1) == PL_GROOVE);
    }
    CHECK(PLS_P4 == PLS_P3 + 1);                       /* (the Weave page's place: the Chords' fourth, Task 12) */
    if (PLP_HAS_SONG) {
        for (int i = 0; i < 4; i++)
            CHECK(plp_slot(PLK_SYNTH, PL_CHORDS, i) == PLS_P1 + i && plp_index(PLK_SYNTH, PL_CHORDS, PLS_P1 + i) == i);
        CHECK(plp_tp_rule(PLK_SYNTH, PL_CHORDS, PLS_P4, 1) == PLR_NONE && plp_tp_rule(PLK_SYNTH, PL_CHORDS, PLS_P4, 0) == PLR_NONE);
    }
    CHECK(plp_kit_step(PL_STARS, 1) == (PLP_HAS_SONG ? PL_GROOVE : PL_STARS));
    printf("ok song_players\n");
}

/* Nebula (Nebula round Task 6): numbered in picker order after Stars (owner, 2026-11-04), selectable on a synth from Task 12 */
static void t_neb_number(void)
{
    CHECK(PL_EUCLID == 5 && PL_STARS == 6 && PL_NEBULA == 7 && PL_TURING == 8 && PL_GRIDS == 9 && NPL == 13 + MOD_FUGUE);
    CHECK(plp_is_gen(PL_NEBULA) && plp_runs(PL_NEBULA) && plp_direct(PL_NEBULA));
    CHECK(plp_eff(PLK_KIT, PL_NEBULA) == PL_OFF && plp_eff(PLK_KIT, NPL + PL_NEBULA) == PL_OFF);
    CHECK(plp_eff(PLK_SYNTH, PL_NEBULA) == PL_NEBULA && plp_eff(PLK_AUX, PL_NEBULA) == PL_OFF);
    CHECK(plp_selectable(PLK_SYNTH, PL_NEBULA) == PLP_HAS_NEBULA && !plp_selectable(PLK_KIT, PL_NEBULA));
    CHECK(PLP_HAS_NEBULA == 1);                                                 /* (F11: Task 12 flipped it) */
    CHECK(plp_load(PLK_SYNTH, PL_NEBULA) == (PLP_HAS_NEBULA ? PL_NEBULA : PL_OFF));
    CHECK(plp_on_grid(PL_NEBULA) && !plp_kit_sounds(PL_NEBULA) && !plp_layers_steps(PL_NEBULA));
    CHECK(plp_preset(PLK_SYNTH, PL_NEBULA, PLS_P1) == PLP_GEN && plp_preset(PLK_KIT, PL_NEBULA, PLS_P1) == PLP_SOUND);
    CHECK(plp_synth_step(PL_STARS, 1) == (PLP_HAS_NEBULA ? PL_NEBULA : PL_STARS));
    CHECK(plp_synth_step(PL_NEBULA, -1) == PL_STARS);                           /* a stored 7 shows; K1 walks back from it */
    CHECK(plp_kit_step(PL_STARS, 1) == PL_STARS);
    printf("ok neb_number\n");
}

/* Task 12: Nebula is offered on a synth (it plays, drones, pulses and draws), never on a kit or an aux track; a stored 7 loads
 * as itself on a synth. K1 walks off .. euclid, stars, nebula and stops there (turing, life, grids hidden: G6) */
static void t_neb_selectable(void)
{
    static const int WALK[9] = {PL_OFF, PL_ARP, PL_STRUM, PL_HOLD, PL_RAND, PL_EUCLID, PL_STARS, PL_NEBULA, PL_NEBULA};
    int pl = PL_OFF;
    CHECK(plp_selectable(PLK_SYNTH, PL_NEBULA) && !plp_selectable(PLK_KIT, PL_NEBULA) && !plp_selectable(PLK_AUX, PL_NEBULA));
    CHECK(plp_load(PLK_SYNTH, PL_NEBULA) == PL_NEBULA && plp_load(PLK_KIT, PL_NEBULA) == PL_OFF);
    for (int i = 1; i < 9; i++) {
        pl = plp_synth_step(pl, 1);
        CHECK(pl == WALK[i]);
    }
    for (int i = 7; i >= 0; i--) {
        pl = plp_synth_step(pl, -1);
        CHECK(pl == WALK[i > 0 ? i - 1 : 0]);
    }
    CHECK(plp_kit_step(PL_STARS, 1) == PL_STARS);                               /* a kit's walk ends at stars */
    printf("ok neb_selectable\n");
}

/* t_plp_no_weave (Task 1B): every kind and stored player: the group's pages are Players 1..3 only (OFF 1, strum and hold 2,
 * the arp, random and the generators 3; an aux track 1, page-less, never 0: plp_slot, plp_presses and ui.c take "% n"),
 * and plp_presses agrees with plp_index (the shortest way from Players to each page lands on it) */
static void t_plp_no_weave(void)
{
    for (int kind = PLK_SYNTH; kind <= PLK_AUX; kind++)
        for (int pl = -NPL; pl < 3 * NPL; pl++) {
            int eff = plp_eff(kind, pl), n = plp_n(kind, pl);
            int want = kind == PLK_AUX || eff == PL_OFF ? 1 : eff == PL_STRUM || eff == PL_HOLD || eff == PL_GROOVE ||
                                                                (PLP_HAS_FUGUE && eff == T_FUGUE) ? 2
                     : eff == PL_CHORDS ? 4 : 3;
            CHECK(n == want);
            for (int i = -4; i < 8; i++) {
                int sl = plp_slot(kind, pl, i);
                CHECK(sl >= PLS_P1 && sl <= (eff == PL_CHORDS ? PLS_P4 : PLS_P3));   /* (the Weave page's place: the Chords' alone) */
            }
            for (int i = 0; i < n; i++) {
                int sl = plp_slot(kind, pl, i), pr = plp_presses(kind, pl, i);
                CHECK(plp_index(kind, pl, sl) == i);
                CHECK(pr >= 1 && pr <= 1 + n / 2);
                CHECK(plp_slot(kind, pl, pr - 1) == sl || plp_slot(kind, pl, n - (pr - 1)) == sl);
            }
        }
    printf("ok plp_no_weave\n");
}

/* t_tg_numbers (Task 1C): Life (9) is cut and Grids renumbered 10 -> 9 (owner: straight numbering in picker order):
 * EUCLID 5, STARS 6, NEBULA 7, TURING 8, GRIDS 9, NPL 10; Turing and Grids hidden (G6) until their engines land; a synth's
 * 9 (Grids) and a kit's 7 (Nebula) read OFF; plp_eff's modulus is 10 (only bytes plp_load already rejects move) */
static void t_tg_numbers(void)
{
    CHECK(PL_EUCLID == 5 && PL_STARS == 6 && PL_NEBULA == 7 && PL_TURING == 8 && PL_GRIDS == 9 && NPL == 13 + MOD_FUGUE);
#if defined(PLP_HAS_TURING) && defined(PLP_HAS_GRIDS)
    CHECK(PLP_HAS_TURING == 0 && PLP_HAS_GRIDS == 0);
    CHECK(plp_selectable(PLK_SYNTH, 8) == PLP_HAS_TURING && plp_selectable(PLK_KIT, 8) == PLP_HAS_TURING);
    CHECK(plp_selectable(PLK_KIT, 9) == PLP_HAS_GRIDS && !plp_selectable(PLK_SYNTH, 9));
#else
    CHECK(!"PLP_HAS_TURING and PLP_HAS_GRIDS defined");
#endif
    CHECK(plp_eff(PLK_SYNTH, 9) == PL_OFF && plp_eff(PLK_KIT, 7) == PL_OFF);
    CHECK(plp_eff(PLK_KIT, 9) == 9 && plp_eff(PLK_KIT, 8) == 8 && plp_eff(PLK_SYNTH, 8) == 8);
    CHECK(plp_eff(PLK_SYNTH, NPL) == PL_OFF && plp_eff(PLK_KIT, NPL) == PL_OFF);   /* (modulo NPL) */
    CHECK(plp_eff(PLK_KIT, 13) == PL_OFF && plp_eff(PLK_SYNTH, 13) == (MOD_FUGUE && FUGUE_LIVE && SONG_LIVE ? 13 : PL_OFF));
                                                  /* (13: no player, or the fugue's while it is live: a synth's) */
    CHECK(plp_load(PLK_SYNTH, 8) == PL_OFF && plp_load(PLK_KIT, 9) == PL_OFF && plp_load(PLK_KIT, 8) == PL_OFF);
    CHECK(plp_kit_sounds(PL_STARS) && plp_kit_sounds(8) && !plp_kit_sounds(9) && !plp_kit_sounds(PL_NEBULA));
    CHECK(plp_is_gen(9) && plp_is_gen(12) && plp_is_gen(13) == MOD_FUGUE && !plp_is_gen(NPL) && plp_runs(9));   /* (10..12:
                                                  * the song machine's; 13 the fugue's, with its module) */
    CHECK(plp_synth_step(PL_NEBULA, 1) == PL_NEBULA && plp_kit_step(PL_STARS, 1) == PL_STARS);   /* (the walks stop: hidden) */
    printf("ok tg_numbers\n");
}

int main(void)
{
    t_song_players();
    if (PLP_HAS_SONG) {                       /* (the song machine live: the walks go on past nebula and stars; the rest is
                                               * the held-back build's, every build today) */
        t_selectable();
        t_plp_no_weave();
        t_preset_rule();
        return fails ? 1 : 0;
    }
    t_tg_numbers();
    t_plp_no_weave();
    t_neb_number();
    t_neb_selectable();
    t_tables();
    t_stale();
    t_kit_step();
    t_rand_in_force();
    t_rand_selectable();
    t_selectable();
    t_synth_step();
    t_direct();
    t_runs();
    t_tp_rule();
    t_preset_rule();
    if (fails)
        printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
