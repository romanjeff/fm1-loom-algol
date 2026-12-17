/* SPDX-License-Identifier: GPL-3.0-only */
/* The song machine's core (song machine plan Task 9; spec 2026-11-07-song-fugue-machine-design.md S6-S8, section 3
 * "Harmony"): the progression a scene's bass carries, the chord the conductor holds, a chord's voicing, the bass line's
 * bar and the drum player's bar, all from the style tables (style.h) and the scene's seeds. Pure: no state, no seq_t;
 * main loop and sequencer alike. Every random draw comes from a genrng state the caller seeds by (seed, scene bar or
 * loop, track): sg_rng. The players (Groove, Bass, Chords: Tasks 10-12) call it once per change (a bar, a chord
 * boundary), never per tick: every function does a fixed, bounded amount of work (no loop over the song).
 *
 * Spelling. A chord's root is a degree against the major scale with a flat flag (style.h SCH_DEG | SCH_FLAT << 3, the
 * style tables' own: bVII is degree 6 flat), so a borrowed chord and a diatonic one read alike; its quality is SQ_*.
 * key 0..11 is the tonic's pitch class (C 0), scale a seq.h BS_* index (0 major .. 9 chromatic). The harmony of the
 * pentatonic scales is their parent's (penta: major, penta min: minor), the chromatic scale's the major's: their
 * melody stays pentatonic (the bass's scale steps), their chords are the parent's triads. */
#pragma once
#include <stdint.h>
#include "style.h"

typedef struct {
    uint8_t root_deg;                 /* SCH_DEG | SCH_FLAT << 3: against the major scale */
    uint8_t quality;                  /* SQ_*: the chord's full colour (sg_chord_word plays as much as complexity asks) */
    uint8_t bars;                     /* its length in bars, 1.. (a progression's add up to its len_bars) */
} sg_chord_t;
/* S7's knobs (Task 11 review I1): each acts on every template, and at its neutral value the template plays as written */
#define SG_NOTES_DEF 50               /* density: 50 as written */
#define SG_ANCH_DEF 50                /* anchoring: up to 50 the beats as written */
#define SG_LEAP_DEF 2                 /* interval: 2 (root, octave, fifth); 3 and up adds the approach tone */
#define SG_OCTS_DEF 0                 /* octave spread: 0 no jumps */
typedef struct {
    uint8_t density;                  /* 0..100 NOTES: 50 the template as written; below, (50 - density) x 2 % of its
                                       * unaccented notes dropped, weakest first (sixteenths, eighths, then the beats; step 1
                                       * never); above, (density - 50) x 2 % of its rests filled, eighth off-beats first,
                                       * then sixteenths, then beats (never inside a tie), with the note before or its
                                       * octave at velocity 72. A "player's choice" step sounds with chance density */
    uint8_t anchoring;                /* 0..100 ANCHOR: above 50 a beat's degree (steps 1, 5, 9, 13) becomes the root with
                                       * chance (anchoring - 50) x 2 %; at any value the choices are pulled to the root */
    uint8_t interval;                 /* 1..7 LEAP: the choices' set (the "player's choice" steps, the passing notes) in the
                                       * reference's weight order: 1 the root and its octaves, 2 + the fifth, 3 + the 7th
                                       * and third, 4..7 + the scale's tones within that many scale steps of the note
                                       * before; at 3 and up the bar's last note may approach the next chord's root (next) */
    uint8_t octave;                   /* 0..2 OCTAVES: 0 no jumps; 1, 2: a non-beat root jumps up 1..octave octaves with
                                       * chance octave x 25 % (the template's own octave always plays); the choices' window
                                       * is octave + 1 octaves from the root */
    uint8_t low;                      /* the register: the root is the lowest note of its pitch class at or above low */
    uint8_t key, scale;               /* the project's (seq.h brain_key, BS_*) */
    uint8_t entropy;                  /* 0..100: the share of the choices and passing notes drawn from vary */
    uint32_t vary;                    /* the loop's state (sg_rng of the loop): entropy's draws, so that loop to loop
                                       * the choices vary while the structure (rng's) stays */
    uint8_t next;                     /* the next bar's chord root's pitch class + 1 when it is another chord (0: none) */
} sg_bass_par_t;
typedef struct {
    uint8_t step;                     /* 0..15 */
    uint8_t tick;                     /* ticks (24 a sixteenth) late within its step: 0 (the player swings it) */
    uint8_t note;                     /* MIDI */
    uint8_t vel;                      /* 1..127 */
    uint8_t len16;                    /* sixteenths, 1..16: a tie's reaches one past the next note's start (a slide) */
} sg_ev_t;
typedef struct {
    uint8_t step;                     /* 0..15 */
    uint8_t tick;                     /* ticks late within its step (the family's swing on its swinging lanes), 0..12 */
    uint8_t lane;                     /* SL_*: the kit key is the family's key[lane] (fill_key[] on the fill's P1/P2) */
    uint8_t vel;                      /* in its class's band (sg_vel_class) */
    uint8_t rat;                      /* 0, or the hit rolls: 2..4 strokes within the step */
} sg_hit_t;
#define SG_NPROG 4                    /* chords a progression, at most */
#define SG_NEV 16                     /* a bass bar's events, at most (one a step) */
#define SG_NHIT 48                    /* a groove bar's hits, at most (K and S first: never the ones cut) */
/* a hit's velocity class (style.h SCL_*): the bands entropy's humanising keeps every hit within */
#define SG_VEL_GHOST 44
#define SG_VEL_HIT 96
#define SG_VEL_ACCENT 120
static inline int sg_vel_class(int vel) { return vel <= 0 ? SCL_REST : vel < 70 ? SCL_GHOST : vel < 110 ? SCL_HIT : SCL_ACCENT; }

/* the state of the draws for (seed, n: a scene bar or loop count, trk: the track, or any small salt), never 0 */
uint32_t sg_rng(uint16_t seed, uint32_t n, int trk);
/* the scene's progression for family fam (0-based; -1 any): 1..SG_NPROG chords whose bars add up to len_bars (1..16;
 * the Bass record's 1, 2, 4), drawn from seed. Either (70 %, half that at anchoring 100) one of the style's listed
 * progressions that suit fam (SPH_FAMS; none suits: all) and fit the scale (at most one chord borrowed), or a walk by
 * functional weights over a major tonic's I, ii, IV, V, vi (V->I strong, IV->V, ii->V; V->IV weak) or a minor tonic's
 * i, iv, v, bVI, bVII, bIII (bVI->bVII->i, iv->bVII, v->i); the walk never plays a diminished triad (that function takes
 * the subtonic, else bIII, IV, the second) and takes its chord count from a listed progression's (techno's single
 * chord). The walk's chords are coloured with the style's qualities where they fit the scale. A progression of one chord
 * is the tonic's (as the walk colours it). anchoring 0..100 pulls
 * toward I: the chance the cycle starts on I (a listed one then one that does), the extra weight of every step back to
 * I, the chance of a turnaround as the last chord (from I: V or IV, minor also bVII; else back to I), fewer listed
 * progressions. A chord repeated next to itself is one, its bars summed. The chord count; 0 only for no style */
int sg_progression(const style_t *st, int fam, uint16_t seed, int key, int scale, int len_bars, int anchoring,
                   sg_chord_t out[4]);
/* the chord's root note (MIDI 48..59: the octave the conductor's word holds), for brain_set_prog */
int sg_chord_root(const sg_chord_t *c, int key);
/* the conductor's word (seq.h brain_chord: up to 4 MIDI notes ascending, 0 none) of chord c, by complexity 0..100:
 * 0..24 the plain triad of its quality (a sus chord: the scale's third instead of the 2nd/4th); 25..59 up to its 7th
 * (a 9th or 11th chord as its 7th chord, add9 as the triad); 60..84 its whole quality (9ths, 11ths, sus, add9); 85..100
 * its whole quality, and a plain major or minor triad gains the 7th the scale has over its root. Five tones (9th, 11th
 * chords): the fifth left out */
uint32_t sg_chord_word(const sg_chord_t *c, int key, int scale, int complexity);
/* the same of the chord on the MIDI note root (any octave: its pitch class over key) of quality q (SQ_*): the Chords player's
 * colour of the conductor's chord (seq.h brain_q), at its own complexity */
uint32_t sg_chord_word_at(int root, int quality, int key, int scale, int complexity);
/* the Chords player's transition chord before a change to the chord on next_root (S8's busy Change Density), by draw: bit 0
 * clear, the next chord's V (a dominant 7th: its 7th from complexity 25); set, a passing chord a scale step above (bit 1) or
 * below it, the diatonic triad there (none, diminished: the V). As a word (sg_chord_word_at at complexity) */
uint32_t sg_transition(int next_root, int key, int scale, int complexity, uint32_t draw);
/* a voicing of the word's tones near octave base_oct (its lowest note in 12 x (base_oct + 1) - 6 .. + 11): the close
 * inversion whose voices move least from prev, the voicing before (its notes packed as a chord word; 0 none: root
 * position); playfulness 0..100 the chance (a hash of the chord, prev and salt: the player's loop count, so the same
 * change voices the same within a loop and may differ the next) of the next-nearest inversion or an open (drop-2)
 * voicing instead. The notes, ascending; their count (0: an empty word).
 * (The plan named the top note alone, prev_top: from the top alone a triad's other voices are a guess, and 4-5 % of
 * the changes moved more than 7 semitones in all; the whole voicing holds the top too) */
int sg_voicing(uint32_t chord, int base_oct, int playfulness, uint32_t prev, uint32_t salt, uint8_t out[4]);
/* the bass template family fam's line plays (the seed's pick among the ones that suit it; none suits: the seed's
 * among all), 0-based; -1 for a style with none */
int sg_bass_tpl(const style_t *st, int fam, uint16_t seed);
/* one bar of the bass line: template tpl's rhythm, its degree codes against chord c (the root, octave, the chord's
 * fifth and third, the 7th, 6th and 2nd of the scale above the root), then S7's knobs as sg_bass_par_t says (at their
 * neutral values, SG_*_DEF, the template as written); entropy's passing notes on empty off-beat sixteenths, never
 * inside a held (long or tied) note. The events in step order, their count (0..SG_NEV) */
int sg_bass_bar(const style_t *st, int tpl, const sg_chord_t *c, const sg_bass_par_t *p, uint32_t rng, sg_ev_t out[16]);
/* one bar of the drums: family fam's bar bar_kind (SB_*) as the table has it, then entropy 0..100's ornaments: ghosts
 * on empty H and S steps, a K pickup on an empty one of steps 11, 15, 16, a roll's count moved by one, a closed hat
 * that rolls, the velocities humanised within their class. The table's K and S hits are never removed, moved or
 * re-classed. K and S hits first in out; their count (0..SG_NHIT) */
int sg_groove_bar(const style_t *st, int fam, int bar_kind, int entropy, uint32_t rng, sg_hit_t out[48]);
/* the bar kind (SB_*) of bar (0-based, from the scene's start): the fill on every fill_every'th (0: none), else the
 * variation on the family's rule (sty_fam_t.var: bar (var >> 4) of every (var & 15)), else the main bar */
int sg_bar_kind(int bar, int fill_every, int var_rule);
/* S16 (owner, 2026-11-08; reshaped by the Task 9 review): high entropy changes the structure now and then. A scene has
 * three fixed sections: home (its own seeds), B and C (each seed xor a constant: sg_section_seed). The structural
 * phrase is max(progression length, fill every) bars (sg_phrase_len; phrase = the scene's bar / it, 0 at the scene's
 * start). Entropy 0..60: always home. Above, each phrase's draw (from the scene's seed, track 1's, and the phrase
 * index) fires with chance (entropy - 60) x SG_STRUCT_MAX / 40 % and then names a section (home one of the three); the
 * section in force is the latest fired draw's within SG_LOOK phrases back (none: home), so a change sticks for a while
 * and sections recur. Bounded: at most SG_LOOK draws a call. A scene played from its start replays the same. The
 * family: style_family on the section's seed (in the tempo's band only: none other in band, no change; a pin holds).
 * The Bass player draws its progression from sg_phrase_seed (its own seed in the section) with sg_phrase_family's
 * family (its lists and template follow the section); the conductor follows the bass. The Groove player plays
 * sg_phrase_family's family and, when it changes, has the sounds follow (ui.c style_sounds_follow_fam) */
#define SG_ENT_STRUCT 60
#define SG_STRUCT_MAX 38              /* % a phrase, at entropy 100 */
#define SG_NSECT 3
int sg_phrase_len(int len_bars, int fill_every);
/* the section (0 home, 1 B, 2 C) phrase plays */
int sg_section(uint16_t scene_seed, int entropy, uint32_t phrase);
uint16_t sg_section_seed(uint16_t seed, int section);
/* a track's seed in phrase: seed in the section sg_section(scene_seed, ...) names */
uint16_t sg_phrase_seed(uint16_t seed, uint16_t scene_seed, int entropy, uint32_t phrase);
/* the family (0-based) phrase plays */
int sg_phrase_family(const style_t *st, int fam_pin, uint16_t scene_seed, int bpm_x_speed, int entropy, uint32_t phrase);
/* MPC swing: the tick within the bar (24 a sixteenth) step 0..15 starts on at pct 50..75 % (the even sixteenth of a
 * pair 48 x pct / 100 ticks after the odd one, rounded) */
int sg_swing_tick(int step, int pct);
/* S17 (owner, 2026-11-09): the melodic lead. One bar of the style's lead role: MOTIF a sparse phrase of 2..4 notes a bar
 * (density / 30 + 1, + 1 by the seed) with rests, at least one on step 1 or 9, call and answer over the motif's bars (the
 * answer ends on the chord's root), on the lead's grid (an 8th's: even steps); RIFF a one-bar figure (fewer notes as rest
 * grows) repeated bar to bar, its last beat changed on the phrase's last bar; 303 a 16th line (rest / 2 % rests) with
 * accents, slides (a tie: len16 one past the next note's start) and octave jumps, its last beat changed on the phrase's
 * last bar. The shape (rhythm, contour: arch, rise or fall, the figure) comes from seed alone, so at entropy 0 every pass
 * of the phrase plays the same notes over the same chords. Notes are the scale's; steps 1 and 9 (0, 8) take the nearest
 * tone of the bar's chord, the others the scale tone of the contour (passing tones), so the motif moves onto each chord;
 * the bar's last note may approach the next chord's root (next). Never a semitone against a sounding tone (the chord's,
 * and sound's): such a note becomes the nearest chord tone that is not (a borrowed chord's own: V in minor's leading tone).
 * A slide onto the same note is one note. entropy 0..100 varies, from vary, a weak note by a scale step (entropy / 4 %),
 * adds a pickup (/ 6) and moves a weak onset a step late (/ 8). The events in step order, their count (0 none: another
 * role, no chord) */
typedef struct {
    uint8_t role, grid;               /* SLR_MOTIF, SLR_RIFF, SLR_303 (others: no notes); SLG_* */
    uint8_t density, rest, bars;      /* the style's lead (sty_lead_t): 0..100, 0..100, a motif's bars 1..4 */
    uint8_t key, scale;               /* the conductor's (key 0..11, BS_*) */
    uint8_t low;                      /* the register line: MOTIF, RIFF from the lowest scale tone at or above it, the 303
                                       * two octaves under it, 14 semitones up (and a 303's octave jumps) */
    uint8_t entropy;                  /* 0..100 */
    uint8_t bar, plen;                /* the bar in its phrase (0..plen - 1), the phrase's bars */
    uint8_t next;                     /* the next bar's chord root's pitch class + 1 when it is another chord (0: none) */
    uint16_t sound;                   /* the other pitch classes sounding with the chord (bit pc: the Chords' colour), 0 none */
    uint32_t chord;                   /* the bar's chord word (notes ascending, the root first: brain_chord) */
    uint32_t vary;                    /* entropy's draws (sg_rng of the bar) */
} sg_lead_par_t;
int sg_lead_bar(uint16_t seed, const sg_lead_par_t *p, sg_ev_t out[16]);
