/* SPDX-License-Identifier: GPL-3.0-only */
/* LOOM-8's Players pages (the ARP button's group): which page each slot of the group is, for every player on every
 * kind of track, and what the knobs and PRESET mean there. Plain integer tables, so the host tests walk them and
 * pages.c, ui.c and seq.c share one rule. A slot is a place in the group; pages.c maps it to its page id. */
#ifndef PLPAGES_H
#define PLPAGES_H
#include <stdint.h>
#include "../dsp/synth.h"
#include "mach.h"

enum { PLK_SYNTH, PLK_KIT, PLK_AUX };                 /* the track's kind */
enum { PLS_P1, PLS_P2, PLS_P3, PLS_P4 };              /* P_PLAYERS, P_PLAYERS2, P_PLAYERS3, and P_WEAVE's place (the Weave
                                                      * page, cut 2026-11-04): the Chords player's fourth page (song
                                                      * machine Task 12: S8's knobs, the variation page and the notes'
                                                      * probabilities do not fit three); unreachable for every other player */
enum { PLP_NONE, PLP_SOUND, PLP_GEN };                /* what PRESET does on a page */
enum { PLR_LEGACY, PLR_NONE, PLR_PLAYER, PLR_TP };    /* tp_page_param: the old rows, no TP_* knob, K1 = TP_PLAYER;
                                                      * PLR_TP + n: the knob is TP_* n (random's own rows) */

/* PL_RAND (4) is upstream's random player (LOOM-8 v0.12): it plays from merge Task 5 on (1). At 0 it read as OFF and no
 * picker offered it. Our generators follow it, EUCLID .. GRIDS = 5 .. 9, numbered in the picker's order (owner 2026-11-04:
 * euclid, stars, nebula, turing, grids; K1 walks them in number order; Life, 9 before, was cut and Grids took its number). */
#define PLP_HAS_RAND 1
/* PL_NEBULA (7): its record, number and pages are in (Nebula round Task 6); offered on a synth from Task 12, when its
 * particles, drone, pulse and picture all work (only working features exposed, F11). At 0 a stored 7 would show on a synth
 * (plp_eff) and load as OFF (plp_load) */
#define PLP_HAS_NEBULA 1
/* PL_TURING (8) and PL_GRIDS (9): offered only once their engines, pages and pictures work (G6: the Turing/Grids round's Tasks 7
 * and 13 set them). At 0 a stored 8 or 9 loads as OFF (plp_load); tests reach them through a stored byte (param T player V) */
#define PLP_HAS_TURING 0
#define PLP_HAS_GRIDS 0
/* PL_BASS (10), PL_CHORDS (11): a synth's; PL_GROOVE (12): a kit's. The song machine's players (song machine plan Task 3
 * on): offered and in force only while the song machine is live (mods.h SONG_LIVE, the owner's listening: G6). Held
 * back, a stored 10..12 reads as OFF (plp_eff) and loads as OFF (plp_load), and no picker offers it */
#define PLP_HAS_SONG SONG_LIVE
/* PL_FUGUE (13, a synth's; fugue Task 5a): numbered only with the fugue module (MOD_FUGUE); offered and in force only while
 * the fugue machine is live (mods.h FUGUE_LIVE, which needs SONG_LIVE: tools/mods.py). Held back, a stored 13 reads OFF
 * (plp_eff), loads as OFF (plp_load), no picker offers it, and TP_PLAYER's range stops below it (synth.c PLAYER_HI_SYNTH) */
#if MOD_FUGUE
#define PLP_HAS_FUGUE (FUGUE_LIVE && SONG_LIVE)
#else
#define PLP_HAS_FUGUE 0
#endif
/* the numbering (the one test of it): the generators are contiguous after the reserved slot, so the offset tables
 * (seq.c GEN_ENG[pl - PL_STARS], pages.c [pl - PL_EUCLID]) index them */
_Static_assert(PL_RAND == 4, "slot 4 is upstream's random player");
_Static_assert(PL_EUCLID == 5, "the generators start at 5");
_Static_assert(PL_STARS == PL_EUCLID + 1 && PL_NEBULA == PL_EUCLID + 2 && PL_TURING == PL_EUCLID + 3 &&
               PL_GRIDS == PL_EUCLID + 4 && PL_GRIDS == 9,
               "the generators are contiguous, in picker order: euclid, stars, nebula, turing, grids (5 .. 9)");
_Static_assert(PL_BASS == PL_GRIDS + 1 && PL_CHORDS == PL_GRIDS + 2 && PL_GROOVE == PL_GRIDS + 3 && PL_GROOVE == 12,
               "the song machine's players follow, contiguous: bass, chords, groove (10 .. 12)");
#if MOD_FUGUE
_Static_assert(PL_FUGUE == PL_GROOVE + 1 && PL_FUGUE - PL_STARS == 7 && PL_FUGUE == 13,
               "the fugue's voice follows the song machine's players (13): seq.c GEN_ENG's eighth row");
_Static_assert(NPL == PL_FUGUE + 1, "the fugue is the last player");
_Static_assert(MACH_PL_FUGUE == PL_FUGUE, "mach.h's copy of the fugue's number");
#else
_Static_assert(NPL == PL_GROOVE + 1, "groove is the last player");
#endif
_Static_assert(MACH_PL_OFF == PL_OFF && MACH_PL_ARP == PL_ARP && MACH_PL_STARS == PL_STARS && MACH_PL_NEBULA == PL_NEBULA &&
               MACH_PL_BASS == PL_BASS && MACH_PL_CHORDS == PL_CHORDS && MACH_PL_GROOVE == PL_GROOVE,
               "mach.h's copies of the players' numbers");

#if MOD_FUGUE
static inline int plp_is_gen(int pl) { return pl >= PL_EUCLID && pl <= PL_FUGUE; }    /* euclid .. grids, bass, chords, groove,
                                                                                       * fugue */
#else
static inline int plp_is_gen(int pl) { return pl >= PL_EUCLID && pl <= PL_GROOVE; }   /* euclid .. grids, bass, chords, groove */
#endif
/* keys play as they are (seq.c key_in's default branch): off, random and every generator */
static inline int plp_direct(int pl) { return pl == PL_OFF || pl == PL_RAND || plp_is_gen(pl); }
static inline int plp_runs(int pl) { return plp_is_gen(pl); }                        /* the players the sequencer ticks live (G7: euclid too) */
/* the Euclid player (the sequencer's own path for it: its tick, its grid, its compiled cells) */
static inline int plp_is_euclid(int pl) { return pl == PL_EUCLID; }
/* a generator that leaves the track's steps playing under it (G7 OVERLAY: euclid): the steps' silencing and the same-pitch rule */
static inline int plp_layers_steps(int pl) { return pl == PL_EUCLID; }
/* a generator whose first note waits for its grid when it is entered or PRESET-restarted (no immediate call): euclid's cells
 * and the stars' and nebula's crossings are locked to song position, so an off-grid call could never be baked or reproduced; the
 * groove's bars are the scene's (song machine Task 10: counted from the scene's line); the fugue's are its bar table's (it
 * waits for its bar line: fugue Task 5a) */
static inline int plp_on_grid(int pl)
{
    return pl == PL_EUCLID || pl == PL_STARS || pl == PL_NEBULA ||
           (PLP_HAS_SONG && (pl == PL_GROOVE || pl == PL_BASS || pl == PL_CHORDS))
#if MOD_FUGUE
           || (PLP_HAS_FUGUE && pl == PL_FUGUE)
#endif
           ;
}
static inline int plp_kit_sounds(int pl) { return pl == PL_STARS || pl == PL_TURING; }   /* Players page 3 of a kit: black keys toggle sounds (not nebula: a synth's only) */

/* the player in force: aux tracks read OFF; a kit keeps EUCLID .. GRIDS and GROOVE but NEBULA, BASS and CHORDS (a synth's
 * players) and reads ARP, STRUM, HOLD, RAND, NEBULA, BASS and CHORDS as OFF; a synth (and an EG_MIDI track) reads GRIDS and
 * GROOVE as OFF, and RAND while it does not play (PLP_HAS_RAND); a synth's stored NEBULA is in force whatever PLP_HAS_NEBULA
 * says (only the picker hides it); BASS, CHORDS and GROOVE read OFF while the song machine is held back (PLP_HAS_SONG). Any
 * stored byte is taken modulo NPL. FUGUE (with the fugue module) is a synth's: a kit reads it as OFF, and every kind does
 * while the fugue machine is held back (PLP_HAS_FUGUE). The ONE rule for the pages, the UI and the sequencer (a machine scene's player is
 * mach_pl's, before this rule: seq.c gen_eff, pages.c pl_type) */
static inline int plp_eff(int kind, int stored)
{
    int v;
    if (kind == PLK_AUX)
        return PL_OFF;
    v = (stored % NPL + NPL) % NPL;
    if (v >= PL_BASS && !PLP_HAS_SONG)
        return PL_OFF;
#if MOD_FUGUE
    if (v == PL_FUGUE && (kind == PLK_KIT || !PLP_HAS_FUGUE))
        return PL_OFF;
#endif
    if (kind == PLK_KIT)
        return v >= PL_EUCLID && v != PL_NEBULA && v != PL_BASS && v != PL_CHORDS ? v : PL_OFF;   /* (v < NPL: a generator) */
    return v == PL_GRIDS || v == PL_GROOVE || (v == PL_RAND && !PLP_HAS_RAND) ? PL_OFF : v;
}
int plp_n(int kind, int pl);                          /* pages in the group (the dots): OFF 1, strum, hold and groove 2, the
                                                      * arp, random and the other generators 3, chords 4, the fugue 2 (fugue Task 5a); an aux track 1, page-less
                                                      * (no Players group: ARP does nothing there, ui.c; never 0, so
                                                      * "% n" is safe) */
int plp_slot(int kind, int pl, int i);                /* the i-th page's slot (i wraps both ways) */
int plp_index(int kind, int pl, int slot);            /* a slot's place in the group, -1 not in it */
/* the ONE picker predicate (product-line section 5 rule 2: only working features exposed): a synth offers off, arp, strum,
 * hold, euclid, stars (and rand when it plays, nebula when PLP_HAS_NEBULA, turing when PLP_HAS_TURING, bass and chords when
 * PLP_HAS_SONG; fugue when PLP_HAS_FUGUE); a kit off, euclid, stars (turing, grids under their flags, groove under PLP_HAS_SONG); an aux track off.
 * G6: turing and grids are not, until their flags are 1; the song machine's players not while it is held back */
int plp_selectable(int kind, int pl);
int plp_load(int kind, int stored);                   /* what a stored TP_PLAYER loads as (settings_valid): itself if selectable, else OFF */
int plp_kit_step(int pl, int d);                      /* a kit's K1: off, euclid, stars (clamped, one step a call) */
int plp_synth_step(int pl, int d);                    /* a synth's K1: its selectable list from plp_eff's player (clamped, one step a call) */
int plp_presses(int kind, int pl, int i);             /* ARP then SELECT clicks to reach the i-th page, shortest way */
int plp_preset(int kind, int pl, int slot);           /* PRESET's target on the Players page `slot` */
int plp_tp_rule(int kind, int pl, int slot, int k);   /* tp_page_param's row for knob k of a Players page */
#endif
