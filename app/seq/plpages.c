/* SPDX-License-Identifier: GPL-3.0-only */
#include "plpages.h"

int plp_n(int kind, int pl)
{
    if (kind == PLK_AUX)
        return 1;
    pl = plp_eff(kind, pl);
#if MOD_FUGUE
    if (pl == PL_FUGUE)                               /* (plp_eff: only while it is live; Fugue and Fugue 2, Task 11b) */
        return 2;
#endif
    return pl == PL_OFF ? 1 : PLP_HAS_SONG && pl == PL_GROOVE ? 2 : PLP_HAS_SONG && pl == PL_CHORDS ? 4
         : (pl == PL_ARP || pl == PL_RAND || plp_is_gen(pl)) ? 3 : 2;   /* (random: upstream's ARPP, its page 3 the octaves;
                                                      * groove: Groove and Groove 2, gen_edit.c ge_gv_field; chords: four,
                                                      * ge_ch_field) */
}

int plp_slot(int kind, int pl, int i)
{
    int n = plp_n(kind, pl);
    return PLS_P1 + (i % n + n) % n;                  /* (the slots in order: Players, Players 2, Players 3) */
}

int plp_index(int kind, int pl, int slot)
{
    int n = plp_n(kind, pl);
    for (int i = 0; i < n; i++)
        if (plp_slot(kind, pl, i) == slot)
            return i;
    return -1;
}

int plp_selectable(int kind, int pl)
{
    if (pl == PL_OFF)
        return 1;
    if (kind == PLK_AUX)
        return 0;
    if (pl == PL_EUCLID || pl == PL_STARS || (PLP_HAS_TURING && pl == PL_TURING))   /* G6: Turing and Grids under their flags */
        return 1;
    if (kind == PLK_KIT)
        return (PLP_HAS_GRIDS && pl == PL_GRIDS) || (PLP_HAS_SONG && pl == PL_GROOVE);   /* (grids, groove: a kit's) */
    return pl == PL_ARP || pl == PL_STRUM || pl == PL_HOLD || (PLP_HAS_RAND && pl == PL_RAND) ||
           (PLP_HAS_NEBULA && pl == PL_NEBULA) ||    /* (nebula: a synth's, once it all works) */
           (PLP_HAS_SONG && (pl == PL_BASS || pl == PL_CHORDS))    /* (bass, chords: a synth's, the song machine's) */
#if MOD_FUGUE
           || (PLP_HAS_FUGUE && pl == PL_FUGUE)        /* (fugue: a synth's, while the fugue machine is live) */
#endif
           ;
}

int plp_load(int kind, int stored)
{
    return plp_selectable(kind, stored) ? stored : PL_OFF;
}

/* K1's walk over the selectable players in their number order, from the player in force, one step, clamped at both ends */
static int plp_step(int kind, int pl, int d)
{
    int v = plp_eff(kind, pl), j;
    for (j = v + (d > 0 ? 1 : -1); j >= PL_OFF && j < NPL; j += d > 0 ? 1 : -1)
        if (plp_selectable(kind, j))
            return j;
    return v;
}

int plp_kit_step(int pl, int d) { return plp_step(PLK_KIT, pl, d); }
int plp_synth_step(int pl, int d) { return plp_step(PLK_SYNTH, pl, d); }

int plp_presses(int kind, int pl, int i)
{
    int n = plp_n(kind, pl), fwd = i, back = (n - i) % n;
    return 1 + (fwd < back ? fwd : back);
}

int plp_preset(int kind, int pl, int slot)
{
    if (kind == PLK_AUX || slot < PLS_P1 || slot > (plp_n(kind, pl) > 3 ? PLS_P4 : PLS_P3))   /* (P4: the Chords' alone) */
        return PLP_NONE;
    return plp_is_gen(plp_eff(kind, pl)) ? PLP_GEN : PLP_SOUND;
}

int plp_tp_rule(int kind, int pl, int slot, int k)
{
    if (kind == PLK_AUX || slot < PLS_P1 || slot > (plp_n(kind, pl) > 3 ? PLS_P4 : PLS_P3) || k < 0 || k > 3)
        return PLR_LEGACY;
    if (slot == PLS_P1 && k == 0)
        return PLR_PLAYER;
    pl = plp_eff(kind, pl);
    if (kind == PLK_KIT || plp_is_gen(pl))
        return PLR_NONE;
    if (pl == PL_RAND)                                /* random (upstream pages.c): P1..P3; time, length, vel, gate; the
                                                      * octaves down and up */
        return slot == PLS_P1 ? PLR_TP + TP_PLAYER + k : slot == PLS_P2 ? PLR_TP + TP_AP1 + k
             : k == 0 ? PLR_TP + TP_P4 : k == 1 ? PLR_TP + TP_RUP : PLR_NONE;
    return PLR_LEGACY;
}
