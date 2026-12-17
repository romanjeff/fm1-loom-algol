/* SPDX-License-Identifier: GPL-3.0-only */
/* EUCLID: Bjorklund rhythms, the combine of up to four generators and the bake into steps. Pure C99. The 64 cells
 * of a rhythm are two uint32 halves, never a 64-bit type: the pi32v2 compiler may lower 64-bit shifts to library
 * calls and the firmware links none. Bit s of a pattern is step s (step 1 = bit 0). */
#pragma once
#include <stdint.h>
#include "pattern.h"

#define EUCLID_MAX 64
typedef struct { uint32_t lo, hi; } eu64_t;          /* cell s: bit s of lo (s < 32) or bit s - 32 of hi */
static inline int eu_bit(eu64_t m, int s) { return s < 32 ? (int)((m.lo >> s) & 1u) : (int)((m.hi >> (s - 32)) & 1u); }

/* Bjorklund, unrotated then rotated right by rot steps (Python's non-negative modulo, any int32). pulses are
 * clamped to 0..steps, steps above 64 count as 64, steps below 1 give no hits. */
eu64_t euclid_rhythm(int pulses, int steps, int32_t rot);
/* one generator over total cells (1..64): its own steps cut to total, zero-padded (never tiled) */
eu64_t euclid_gen_pattern(const gen_eg_t *g, int total);
/* The G7 cycle (live play and bake use only this): generator g tiles on its own length. Bit c (first <= c < end, window
 * clamped to 0..64) is set when g's rhythm, rotation included, hits at its own step (c - first) % g->steps; bits outside
 * the window are 0. A 5-step generator on a 16-step loop plays 1-5, 1-5, 1-5, 1, then restarts at the loop end. */
eu64_t euclid_gen_tiled(const gen_eg_t *g, int first, int end);
/* out[i]: the cells where generator i sounds, over the enabled generators only: OR the active ones; AND all
 * enabled active; XOR exactly one active; NOR none active, then all enabled play; NAND not all active, then the
 * inactive ones play; SUB the lowest enabled generator without the cells of the other enabled ones (the others give nothing).
 * Disabled generators give nothing. */
void euclid_combine(const gen_eg_t g[GEN_NEU], int logic, int total, eu64_t out[GEN_NEU]);

/* euclid_combine's logic over the tiled patterns of the window [first, end) (NOR/NAND fill only inside the window) */
void euclid_combine_tiled(const gen_eg_t g[GEN_NEU], int logic, int first, int end, eu64_t out[GEN_NEU]);

/* ---- the bake (G7): what is heard, frozen into a pattern's steps (main loop only, never the interrupt) ---- */
typedef struct { uint32_t removed, added, dropped, merged, pulses; } euclid_stats_t;
void euclid_masks(const gen_eu_t *c, int first, int end, eu64_t out[GEN_NEU]);   /* the tiled combine over the loop window */
int euclid_any_enabled(const gen_eu_t *c);
/* the bake's options (NULL: none). fin (or NULL: the note itself): the pitch a step's note sounds on cell `cell` (the
 * sequencer's brain and TONALITY transforms with the chord in force, as seq_step_pitch: no ramp, skip or quantize roll, and no
 * OCTAVE throw, which pulses take too), for the same-pitch rule,
 * which live decides on what sounds. dry: count the stats only, st is not written (the UI's NOTHING TO BAKE check). */
typedef struct { int (*fin)(void *ctx, int cell, const step_t *st, int note); void *ctx; int dry; } euclid_bake_opt_t;
/* Bakes c into the loop window [first, end) of st (pat_loop of the pattern; 0, 64 = every cell; cells outside it are not
 * heard and stay untouched), each generator tiled on its own length (euclid_gen_tiled), exactly as the live layer plays it:
 * OVERLAY: the step's notes stay and each pulse joins them; a pulse of the pitch a step note sounds (opt->fin), or another
 * generator's pulse of the same pitch, is that one note, at the louder velocity; another pitch joins at the step's
 * velocity while SN notes allow (stats->dropped: the rest). A step without notes becomes a fresh step: the pulses at the
 * loudest velocity, the pattern's length and, on a synth, the TONALITY trick "ignore progression" (live pulses never pass
 * the brain). REPLACE (a generator enabled): Euclid alone: each cell is emptied, or a fresh pulse step.
 * Limits (inherent: a step holds one velocity, one length, one pair of tricks, one condition and SN notes): a pulse that
 * joins a step of the user's notes takes the step's velocity, length, condition and tricks (on a FOLLOW-routed track it
 * then follows the brain, which the live pulse does not); pulses of different velocities on one step sound at the
 * loudest; more than SN notes are dropped; a pulse step on the FOLLOW source track sets the chord as any step does. The
 * timing (groove offsets included: the generator ticks lie on the steps' groove) and the fixed velocity grooves match
 * live exactly; a random groove type rolls the step and the live pulse separately.
 * kit: 1 for a drumline track (the note byte is a sound number, the cell holds sound bits). One finished cell assigned at a
 * time. stats (may be NULL): notes removed (REPLACE) and added, pulses dropped and merged, and the pulses sounding in the
 * window (0 with nothing removed: nothing to bake). */
void euclid_bake(step_t st[NSTEP], int first, int end, const gen_eu_t *c, int kit, const euclid_bake_opt_t *opt, euclid_stats_t *stats);
