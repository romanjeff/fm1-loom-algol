/* SPDX-License-Identifier: GPL-3.0-only */
/* The fugue machine's core (fugue plan 2026-11-16 Tasks 2-4, 7-8; design 2026-11-16 DRAFT section 2): the subject, its
 * harmonisation and the tonal answer (Task 2), the scorer and the countersubject (Task 3), the bar table, the exposition
 * and the slice API (Task 4). Pure, as song.c: no state of its own, no seq_t, no allocation, no float; every random draw
 * is sg_rng(seed, n, salt) (song.h), so the same parameters give the same score on the host and on the FM-1. Built in
 * the unity build (app.c, under MOD_FUGUE); its host test links it with song.c (tests/host/fugue_test.sh).
 *
 * Units. Pitch is a scale degree from the tonic (signed: -1 is the 7th below, 7 the octave) of the voice's line scale:
 * the project's scale (seq.h BS_* index), the chromatic one read as major. Time is in sixteenths. A theme of L bars
 * (1 or 2) spans 16 L sixteenths and has 2 L half-bars. */
#pragma once
#include <stdint.h>

#define FG_NEV 32                     /* a line's events, at most (2 bars of sixteenths) */
#define FG_DEG0 64                    /* fg_ev_t.deg_off of degree 0 (the tonic) */
typedef struct {
    uint8_t step;                     /* its onset, sixteenths from the line's start */
    uint8_t len;                      /* sixteenths, 1.. */
    uint8_t deg_off;                  /* the signed degree + FG_DEG0 */
    uint8_t alt;                      /* bit 0, 1: raised a semitone (minor's raised 7th, the Picardy third; the deferred
                                       * real answer's raised 4). The subject carries none; the answer only in natural
                                       * minor (its degree 5, the dominant's 2nd: fg_answer); a free voice only as the
                                       * raised V's tone in its half-bar (fg_voice_line). The other bits mean one thing in
                                       * a target (the caller's line: fg_voice_line's target) and another in a line's
                                       * events (fg_voice_line's out); the two arrays never mix. In a target: bit 1
                                       * FG_EV_HEAD, a head note; bit 2 a note held over the bar line, bit 3 a moved
                                       * line's note, bit 4 its first (fugue.c FG_EV_HELD, FG_EV_MOVED, FG_EV_FIRST). In an
                                       * event (T8 fix 2, fix 3): bit 1 lowered a semitone (harmonic minor's b7; fugue.c
                                       * FG_EV_LOW, with bit 0 clear), bit 3 an accidental (fugue.c FG_EV_ACC: a moved
                                       * line's note in its other melodic-minor form, or a note repeating one) */
} fg_ev_t;
static inline int fg_deg(const fg_ev_t *e) { return (int)e->deg_off - FG_DEG0; }

/* the score's parameters: the scene's (Strictness, ENTRY, key, scale) and each voice's (track 1..4 = voice 0..3) */
typedef struct {
    uint16_t seed[4];                 /* each voice's stored seed (0 auto); the theme draws from seed[0] alone */
    uint8_t L;                        /* THEME: 0 auto (fg_theme_bars), 1 or 2 bars */
    uint8_t key, scale;               /* 0..11, BS_* (seq.h) */
    uint8_t strict;                   /* Strictness 0..100 */
    uint8_t dev;                      /* ENTRY: 0 exposition, 1 development */
    uint8_t nvoice, vmask;            /* the voice set: its count and its bits (voice v = bit v) */
    uint8_t busy[4];                  /* BUSY 1..3 (low, mid, high) */
    uint8_t ent[4];                   /* entropy 0..100 */
    int8_t oct[4];                    /* OCTAVE -1..+1 */
    uint8_t lead;                     /* T8 fix 1: the leader's voice (the glue's lowest fugue track's, whose seed is
                                       * seed[0]): the S16 redraw reads its entropy. In no stamp: it follows the tracks,
                                       * which the glue's slots compare (fug_t.tvm) */
} fg_par_t;

/* the draws' salts (sg_rng's third argument): distinct, and clear of song.c's (101..131) and seq.c's (8..31) */
#define FG_SALT_SUBJ 200              /* the subject's tries */
#define FG_SALT_THEME 201             /* THEME auto's length */
#define FG_SALT_HARM 202              /* the harmonisation */
#define FG_SALT_DACAPO 203            /* the toss-up after a development cycle (Task 7) */
#define FG_SALT_S16 204               /* the structure redraws (Task 8) */
#define FG_SALT_ORN 205               /* the ornaments (Task 8) */
#define FG_SALT_ORDER 206             /* the entry order (Task 4) */
#define FG_SALT_LINE 207              /* a voice's line in a bar: its rhythm cells and its picks (Task 3) */
#define FG_SALT_CS 208                /* the countersubject's rhythm and picks (Task 3) */
#define FG_SALT_ROLE 209              /* the roles' survival draws (Task 4) */
#define FG_SALTS {FG_SALT_SUBJ, FG_SALT_THEME, FG_SALT_HARM, FG_SALT_DACAPO, FG_SALT_S16, FG_SALT_ORN, FG_SALT_ORDER, \
                  FG_SALT_LINE, FG_SALT_CS, FG_SALT_ROLE}

#define FG_TRIES 5                    /* a subject's draws before the fallback (the design's "retries up to 4 times") */
#define FG_THEME2_PCT 60              /* THEME auto: 2 bars with this chance */

/* the theme's length in bars: THEME 1 or 2 as set, else (auto, or out of range) 2 with FG_THEME2_PCT % by seed[0] */
int fg_theme_bars(const fg_par_t *p);
/* semitones over the tonic of degree d of scale's line (BS_*; chromatic: major's; out of range: major) */
int fg_deg_semi(int scale, int d);

/* The subject, drawn from seed[0] alone (never Strictness, BUSY, entropy or OCTAVE: turning a knob keeps the theme),
 * L = fg_theme_bars bars. The rules it keeps (each one a test, tests/host/fugue_test.c):
 *  - rhythm: per beat, cells of quarters, 8ths and 16th pairs (the first beat may open on an 8th rest); 6..14 notes at
 *    L 2, 4..8 at L 1, legato; the final note on the last bar's beat 3 (a strong beat), held to the end;
 *  - pitch: the first note the tonic (70 %) or the dominant at L 2 (degree 4; a pentatonic scale's 3), the dominant
 *    at L 1 (the V-I rule below leaves a one-bar subject no tonic start); one of three head shapes (a leap up
 *    filled back by step, a turn then a climb, a triad outline then a descent); the final degree 0 or the third (2 in
 *    a seven-note scale), in either octave, reached by step from above or below (the plan's test; the design's
 *    "descends by step" is not enforced: T2 fix 1, a controller call);
 *  - range at most a 10th (16 semitones); one climax (the highest note, once), in the first two thirds;
 *  - no tritone, no 7th, no leap wider than an octave, no augmented 2nd (seven-note scales), and a step back after a
 *    leap of a 4th or more; the answer (fg_answer) keeps the same interval rules;
 *  - the harmonisation's rule (fg_harmonise): the penultimate half-bar's structural note is a tone of V.
 * Up to FG_TRIES draws, then the fallback (the tonic held, then the tonic on beat 3: about 0.1 % of subjects; it
 * keeps only the final's rhythm rule). The count of events (FG_NEV at most). A one-bar theme has few shapes (607-1,336 distinct over the 65,536
 * seeds, per scale; two seeds give the same subject 1.5-2.6 % of the time): THEME 1 and NEW THEME (Task 12) should
 * expect repeats */
int fg_subject(const fg_par_t *p, fg_ev_t out[FG_NEV]);

/* The harmonisation: one triad a half-bar, as its root's degree in the harmony's scale (the project's; a pentatonic's
 * parent, chromatic's major), never a diminished or augmented one. Each holds its half-bar's structural note (the
 * note sounding on the half-bar's first sixteenth; a rest there: the half-bar's first note). The last is I (0) and the
 * one before it V (4); at L 2 the first is I too (the theme opens on the tonic: a subject's first note is the tonic or
 * the dominant), the second by root motion (a fifth down strongest) to the V. At L 1 the two are V I, so a one-bar
 * theme opens on V (a controller call is pending: T2 fix 1 report). The half-bars past the theme (L 1: chords[2], [3])
 * read I.
 * FG_CH_ALT on the V, always, in natural minor and phrygian (never in another scale): V as the cadence plays it, natural
 * minor's third 10 -> 11 (G B D over C, a major V), phrygian's fifth 1 -> 2 (G Bb D, its diminished v made minor). The
 * subject never plays the unraised tone in that half-bar (fg_subject's rule); a caller harmonising another line (Task 7)
 * must keep that rule itself, else the line sounds against the raised tone. fg_voice_line and fg_countersubject keep it
 * (fg_chord_pcs's clash nibble: T3 fix 1) */
#define FG_CH_DEG 7u                  /* the root's degree 0..6 */
#define FG_CH_ALT 0x80u               /* V as the cadence plays it (see above: natural minor's third, phrygian's fifth) */
void fg_harmonise(const fg_par_t *p, const fg_ev_t *subj, int n, uint8_t chords[4]);

/* The answer: the subject transposed diatonically up 4 degrees, with the tonal mutation in the major, the minors and
 * the chromatic scale: when the head (the subject's first notes that are degrees 0 or 4, octaves included) holds a 4,
 * those 0s become 4 (+4) and those 4s become 0 (+3), so the tonic answers the dominant. The modal scales (dorian,
 * mixolydian, lydian, phrygian): scalar, +4 with no mutation; the pentatonic ones +3 steps. Natural minor raises the
 * answer's degree 5 (alt 1: A, not Ab, over C), so past the head its answer is the subject's exact transposition into
 * the dominant's natural minor (a whole step stays one; T2 fix 1); no other scale raises a note. The rhythm is the
 * subject's. The count (n, clamped to 0..FG_NEV) */
int fg_answer(const fg_par_t *p, const fg_ev_t *subj, int n, fg_ev_t out[FG_NEV]);

/* ------------------------------------------------------------------- Task 3: the scorer and the countersubject --- */
/* A voice's line in one bar, chosen note by note against the voices already placed (the design's section 2 scorer).
 * Pitch here is MIDI: degree d of the line's scale sounds at 60 + key + fg_deg_semi(scale, d) (+1 with alt bit 0).
 * Voice v is a register: 0 soprano 60-81, 1 alto 53-74, 2 tenor 45-67, 3 bass 36-60, each +12 OCTAVE; a lower index is
 * the higher voice (crossing). Sixteenth k of the bar is strong when k % 4 == 0 (a beat).
 *
 * The rules, by Strictness s (FG_HARD a hard rule's cost at s >= 50; below 50 a cost of 8 s / 100, parallel 8ves at
 * least 1; the soft costs weigh s / 100; one cost unit is 16):
 *  - hard: parallel 5ths and 8ves (both voices move, the same perfect interval mod 12, against the pitch each sounds a
 *    sixteenth before; across the bar line the carry, fg_ctx_t.last); voice crossing at any sixteenth both sound; a
 *    strong-beat dissonance where either note is attacked (2nds, 7ths, the tritone; the 4th unless neither note is the
 *    lowest sounding of the placed voices and this one); a doubled leading tone (pitch class key + 11) at any sixteenth
 *    either voice attacks; a tritone, 7th, past-the-octave or augmented-2nd move; a non-chord tone (fg_ctx_t.ch) on a
 *    weak sixteenth not approached by step; a non-chord tone attacked (or tied) on a half-bar's downbeat (k % 8 == 0);
 *    the raised V's clashing tone (fg_chord_pcs: natural minor's 7th, phrygian's 2nd) sounding in its half-bar; an
 *    obligation not kept (below);
 *  - a non-chord tone attacked (or tied) on beat 2 or 4: 16 units at s >= 50 (above the widest entropy window: only
 *    when no chord tone is legal, as under the theme's own passing tone, where none is consonant with it), a hard
 *    rule's cost below 50 (the downbeat's too, once relaxed: below);
 *  - soft: a repeated pitch, a leap past a major 3rd, a fifth step in one direction, spacing past an octave between
 *    adjacent upper voices, overlap (past an adjacent voice's previous pitch), direct 5ths and 8ves between soprano and
 *    bass; contrary motion against the bass or a theme voice (fg_ctx_t.theme) earns one unit back.
 *  - a target's own note keeps none of the chord rules (the theme is the harmony's: its notes never bend to it).
 *  - obligations (no lookahead): a weak non-chord tone binds the next onset to a step; a leap of a 4th or more binds it
 *    to a step back. They carry across the bar line (fg_scr_t.obo into the next bar's fg_ctx_t.oblig). Never dropped.
 * Candidates: the line's scale tones 4 degrees either side of the last note, within 7 semitones of it and inside the
 * register (the line's first note, with no carry: around the register's centre), plus the target's note; in a FG_CH_ALT half-bar the clashing tone's candidate is the raised tone
 * (alt 1: the leading tone in minor). The choice: the least cost, then a uniform pick among the candidates within it +
 * entropy / 10 units (entropy 0: the least, ties broken by the seed; a target's onset picks at entropy 0). At the bar's
 * last onset a note that would bind the next bar's first is hard.
 * A dead end (every candidate at FG_HARD or more; the soft costs never reach it, so the design's "relax the soft
 * costs" cannot end one), in order (T3 fix 1):
 *  1. re-pick: the note before is chosen again as a note that binds nothing, if it bound this onset and is not exact
 *     (once an onset; if none fits there, that onset goes on down this list);
 *  2. split: a note of a beat or more becomes two halves (the onset redone; not a target's);
 *  3. relax: a half-bar downbeat's non-chord tone costs 16 units, not FG_HARD;
 *  4. tie: the bar's note before held on, if that breaks no hard rule;
 *  5. rest (a rest clears the obligation and the carry: the next onset starts fresh).
 * (fugue FS2: T3 fix 1's step that dropped a carry outside the register at a dead end, and with it T4's parallels from
 * the dropped carry, are gone. In its place fg_voice_line drops a carry at the bar line when no pitch of the register
 * lies within 7 semitones of it, as after an OCTAVE turn; a carry within reach whose candidates are all hard rests)
 * A target note that is exact is placed whatever it costs: a fixed note is never dropped.
 * Rhythm: a free voice's is a cell per half-bar (8 cells, 1 to 8 onsets, each opening on the half-bar), the one nearest
 * its activity (base S 4, A 3, T 3, B 2; BUSY low -2, high +2; entropy / 50) with the least overlap with the placed
 * voices' onsets (2 per onset off the activity, 3 per shared onset; ties by the seed). A target's rhythm is its own. */
#define FG_EV_HEAD 2u                 /* fg_ev_t.alt bit 1, in a target only: a head note, exact at Strictness >= 50 */
#define FG_TW_EXACT (-1)              /* a target weight: every target note exact */
#define FG_HARD 1024                  /* a hard rule's cost (s >= 50); a dead end at or above it */
typedef struct {
    uint8_t n, pc[7];                 /* a scale's tones: their pitch classes over the tonic, ascending */
} fg_line_t;
/* the bar so far: the voices already placed (the caller's: fug_t in firmware) */
typedef struct {
    uint8_t pitch[4][16];             /* each voice's sounding MIDI pitch per sixteenth, 0 silent */
    uint16_t on[4];                   /* each voice's onsets (bit k: one at sixteenth k) */
    uint8_t theme;                    /* the placed voices that hold a theme role (contrary motion against them) */
    uint8_t placed;                   /* the voices placed (bit v) */
    uint16_t ch[2];                   /* each half-bar's chord, its pitch classes (bit pc; fg_chord_pcs, with its
                                       * clash nibble), 0 any */
    uint8_t last[4];                  /* each voice's pitch sounding just before the bar (the carry), 0 none */
    int8_t oblig[4];                  /* each voice's obligation into the bar: 0 none, -1 a step down, 1 up, 2 either */
    uint16_t am[4];                   /* T8 fix 3: each voice's accidentals (bit k: one sounds at sixteenth k; fg_ev_t's
                                       * bit 3 in its line): another voice is costed off their other form there */
} fg_ctx_t;
/* a line's walk between two calls (fugue Task 5b: a bar's line in two slices; fugue.c fg_run) */
#define FG_RS_TOK 0x5AC3u             /* fg_rs_t.tok: a walk begun and not ended */
/* The first slice of a line walks onsets while the walk's work (fg_rs_t.wk: the onsets tried so far, each costed once
 * by fg_costs: about 4-6k host instructions each, whatever its length) is under its share, the second the rest (T5b fix
 * 1: a split at a fixed sixteenth put a line's dead ends, its re-picks and splits, all in one half: 9 was the best, and
 * its worst halves read 1.01-1.06 x the reference on the review's wide sweep, while a whole line's worst is about
 * 1.45 x). The walk is the same wherever it stops. FG_WK_CS: the countersubject's bar (4 costs a candidate; its first
 * slice has the bar's context and rhythm too); FG_WK_V: a free voice's (fg_ctx and fg_vbegin first). FG_WK_ALL: no
 * limit.
 * Fugue T6b (R4a, the two-bar pipeline: a bar's build has up to 32 sixteenths): a free voice's line in FG_NPART parts,
 * part h walking while the work is under FG_WK_V + h FG_WK_VN (the last: the rest); the countersubject's bar in
 * FG_CS_NPART parts, part h under (h + 1) FG_WK_CS */
#ifndef FG_WK_CS
#define FG_WK_CS 5
#endif
#ifndef FG_CS_NPART
#define FG_CS_NPART 3
#endif
#ifndef FG_WK_V
#define FG_WK_V 8
#endif
#ifndef FG_WK_VN
#define FG_WK_VN 8
#endif
#ifndef FG_NPART
#define FG_NPART 3
#endif
#define FG_WK_ALL 255
typedef struct {
    uint32_t r;                       /* the line's draws */
    uint16_t on, tok;                 /* its onsets (bit k); FG_RS_TOK while it walks */
    int8_t t, bk;                     /* the sixteenth it goes on from; the last onset a re-pick left */
    uint8_t n, end, rp, t0, base;     /* the events so far, the end of the last; a re-pick's onset; the first sixteenth's
                                       * step; the first event's index in the caller's array (the countersubject's) */
    uint8_t wk;                       /* the walk's work so far (at most FG_WK_ALL - 1) */
} fg_rs_t;
/* the scorer's scratch (the caller's, as fg_ctx_t: nothing large is a local; contents on entry do not matter) */
typedef struct {
    /* (field order: the most read fields first, the arrays last, so the pi32v2's 2-byte loads reach them: an
     * unsigned byte at offset 0..15 of a low register; fugue FS) */
    int8_t cd[10];                    /* the candidates' degrees */
    int16_t cost[10];                 /* the candidates' costs */
    uint8_t pp;                       /* the pitch sounding a sixteenth before (0 none) */
    fg_line_t ln;                     /* the line's scale */
    uint8_t s, t, len;                /* the rules' Strictness, the onset, its length */
    uint8_t cs, nob, tie, xt;         /* the countersubject's scoring; a note that binds the next one charged (a
                                       * re-pick, the bar's last onset); a tie's try; the target's own note (no chord
                                       * rules) */
    int16_t tw;                       /* the target's weight (q8; FG_TW_EXACT) */
    uint8_t cq[2];                    /* the countersubject's pitch before, per form (0 none) */
    uint16_t ca;                      /* the candidates raised (bit j: cd[j] is the raised V's tone, alt 1) */
    struct {
        int8_t d, ob, run;
        uint8_t pp, end, x;
    } bs;                            /* fg_run: the line's state before its last note (x: not known), for a re-pick */
    uint8_t tgt;                      /* the onset has a target note */
    int8_t d;                         /* the last note's degree */
    int8_t obo;                       /* out: the obligation into the next bar */
    int8_t ob;                        /* the obligation on this onset */
    uint16_t pd;                      /* the candidates that are a downbeat's non-chord tone (fg_costs) */
    uint8_t base;                     /* the tonic's pitch */
    int8_t run;                       /* steps one way so far */
    uint8_t sh;                       /* the answer's shift (fg_countersubject) */
    int8_t ta;                        /* the target note's alteration (T8 fix 2: -1, lowered: fg_bend's b7) */
    uint8_t ra;                       /* fg_countersubject: the answer raises its degree 5 (natural minor) */
    uint8_t v;                        /* the voice */
    uint8_t lo, hi;                   /* the register */
    uint8_t last;                     /* out: the pitch sounding at the bar's end, 0 none (the next bar's carry) */
    uint8_t e;                        /* the entropy */
    uint8_t nl;                       /* Task 7: no leap binds the next note (a da capo's final chord: the next bar holds
                                       * it, then an exposition from its bar 0) */
    uint8_t bq;                       /* T8 fix 2: a bent note's target pitch (fg_run: the candidates' distance from it
                                       * and a move against its direction cost), 0 none */
    int8_t ac;                        /* T8 fix 3: the accidental on degree d (the last note's, while it sounds: -1
                                       * lowered, 1 raised; 0 none): a candidate of that degree repeats it */
    uint8_t xa;                       /* T8 fix 3: the pitch costed is an accidental (fg_cost: no cross relation) */
    uint16_t xm;                      /* T8 fix 3: the candidates that are accidentals (bit j: fg_costs; the target's,
                                       * fg_bend's) */
    fg_rs_t rs;                       /* the line's walk (fg_run: resumable at the half-bar) */
    fg_ctx_t cx[2];                   /* fg_countersubject: the subject's and the answer's bar, in slot 2 */
} fg_scr_t;

/* a theme note's weight by Strictness (q8): exact (FG_TW_EXACT) at s >= 80, else 4 s / 80 cost units. Head notes
 * (FG_EV_HEAD) stay exact at s >= 50 whatever the weight */
int fg_theme_w(int strict);
/* chord (fg_harmonise's byte), its root moved up shift degrees of the harmony's scale: its pitch classes (bit pc, the
 * key's), 0 for a diminished or augmented triad (any note is then a chord tone). FG_CH_ALT counts at shift 0 only, and
 * then bits 12-15 hold the raised tone's clashing pitch class + 1 (natural minor's 7th, phrygian's 2nd; fg_ctx_t.ch) */
unsigned fg_chord_pcs(const fg_par_t *p, int chord, int shift);
/* Voice v's line in bar `bar` (its draws: sg_rng(seed[v], bar, FG_SALT_LINE)) against the voices placed in c: the
 * events (steps 0..15 of the bar, degrees of the line's scale), their count (16 at most). target: ntarget notes the
 * line follows (their steps 0..15 its rhythm, their pitches pulled with target_weight_q8 a note: a candidate other than
 * the target's costs that much; FG_TW_EXACT, or FG_EV_HEAD at Strictness >= 50: exact), or none (0: a free voice;
 * BUSY and entropy set its rhythm). The carry: c->last[v] and c->oblig[v] in, w->last and w->obo out */
int fg_voice_line(const fg_par_t *p, int v, int bar, const fg_ctx_t *c, fg_scr_t *w, const fg_ev_t *target,
                  int ntarget, int target_weight_q8, fg_ev_t out[16]);
/* The countersubject (its draws: sg_rng(seed[0], 0, FG_SALT_CS)), over the theme's L bars, in degrees of the subject's
 * frame: against the subject it sounds as written; against the answer +4 degrees (a pentatonic scale's +3), natural
 * minor's degree 5 raised (as fg_answer's real part). Every note is costed against both forms, in both placements (as
 * written, above the theme; an octave down, below it) at Strictness 100, and takes the worst of the four; at every
 * strong sixteenth where either attacks no dissonance, so no 5th (it inverts to a 4th): invertible at the octave, so it
 * stays within an octave over the theme (fugue FS2: held strong sixteenths and the unison's cost are no longer checked;
 * 0.03 % of its strong sixteenths are then dissonant in the other placement); the chord rules are fg_voice_line's (each form against its own chords: the answer's the subject's up 4
 * degrees, with no FG_CH_ALT), and so are its dead ends. Rhythm: a cell per half-bar at mid activity with the least
 * overlap with the theme's onsets (it moves where the theme holds). The count (FG_NEV at most) */
int fg_countersubject(const fg_par_t *p, const fg_ev_t *subj, int ns, const fg_ev_t *ans, int na, fg_scr_t *w,
                      fg_ev_t out[FG_NEV]);

/* ------------------------------------------------ Task 4: the bar table, the exposition, the slice API --- */
/* (Task 7: the development cycle, below this block's exposition) */
/* The score (fg_score_t: the scene-start precompute plus the carry) and the bar table (fg_bar_t), built one piece at a
 * time so the sequencer's interrupt can run one slice a sixteenth (fugue_glue.c, Task 5b): fg_score_step k 0..3, then a
 * bar's fixed material (fg_bar_fixed) and its free voices one each (fg_bar_voice, in the order bass, soprano, alto,
 * tenor: FG_SLICE). Each bar is a pure function of the parameters, the voice set (vmask; nvoice is not read), the bar
 * index from the fugue's origin and the carry (the pitch and obligation each voice leaves at the bar's end); the carry is
 * cut where fg_form says (bar 0: the exposition's start; the cycle's from Task 7). T8 fix 1: and of its cycle's S16
 * redraw as the score latched it at the cycle's first bar (the same as the parameters' unless the leader's entropy was
 * edited inside the cycle).
 *
 * The exposition (fg_form's FG_SE_EXPO; none in a development scene, p->dev): an entry every L bars, the voices in one
 * of 4 orders drawn from seed[0] (FG_SALT_ORDER: entry i is voice i ^ order: S A T B, A S B T, T B S A or B T A S, each
 * pair of entries adjacent voices), the absent voices skipped. Entries alternate subject and answer. A voice rests before
 * its entry, states the theme, plays the countersubject against the next entry, then free material. One voice: the
 * subject, then free. Past it, the development cycle (FG_SE_CYCLE, 8 slots of L bars: Task 7, fugue.c's cycle block).
 * Each theme sits in its voice at the octave whose middle lies nearest the register's centre (OCTAVE included); the
 * countersubject at its theme's octave when its voice is above the theme's, an octave lower when below, plus the two
 * voices' OCTAVE difference: as fg_countersubject costed it (invertible). The bar's harmony: the entry's theme's (the
 * answer's: the subject's moved up 4 degrees); in the cycle its slot's (fugue.c fg_cch).
 *
 * Roles survive by Strictness s: an entry when its draw < 1.5 s (%), the countersubject when its draw < s (both
 * sg_rng(seed[0], the entry, FG_SALT_ROLE)); else that voice plays FREE there. The staggered entries always stand (a
 * free voice still rests before its entry). A theme (and the countersubject) is a target: exact at s >= 80
 * (fg_theme_w), else weighted, a theme's first half-bar (its head) exact at s >= 50. Fixed material is placed first
 * (the themes, then the countersubject), then the free voices, each against the voices placed before it.
 * Bar 0 of an exposition (fugue T6b, R1: the controller's CPU ruling) is the leader's subject, exact, alone at every
 * Strictness: its entry's role stands whatever its draw, and its notes are the subject's first bar written as they are
 * (no candidate costed), the others resting; so it needs the score's steps 0 and 1 only (fugue_glue.c builds it at a
 * line in one slice after them). From bar 1 on the rules above (an L 2 subject's second bar keeps its draw and weight). */
/* fg_bar_t.role (Task 7 appends the cycle's: SEQ an episode's sequence, the leader's model or the follower's imitation;
 * ROOT the bass on the chords' roots, or the dominant pedal; CAD the cadence's top voice, 2-1 or 7-8 into the final
 * chord; HOLD a tone of the final chord held) */
enum { FG_RO_REST, FG_RO_THEME, FG_RO_ANSWER, FG_RO_CS, FG_RO_FREE, FG_RO_SEQ, FG_RO_ROOT, FG_RO_CAD, FG_RO_HOLD };
enum { FG_SE_EXPO, FG_SE_CYCLE };     /* fg_pos_t.sect */
#define FG_TIE 0x80u                  /* fg_bar_t.note: the note sounding over the bar line, held on (no new attack) */
/* Task 8, the S16 redraw (the design's entropy above 60): once a cycle, the leader's entropy e (T8 fix 1: the voice
 * fg_par_t.lead names; it was voice 1's) over 60 redraws cycle k's structure with chance (e - 60) 38 / 40 % (38 % at
 * e 100), from sg_rng(seed[0], k, FG_SALT_S16) and its next numbers alone (so a cycle replays as it was, and every
 * cycle not redrawn is the plan's): the key plan (each middle entry's key from the related keys: the major's vi IV ii
 * iii, the minors' III iv VI v, the two apart; the modes and the pentatonics have none), the episodes' material (the
 * subject's head, or its inversion, or at THEME 2 its second half-bar), the sequences' direction (down, by 5ths down;
 * or up, by 5ths up), the middle entries' voices (the entry order moved on by rot), and one middle entry inverted (its
 * degrees negated about its first note, harmonised again, no countersubject; MOD_FUGUE_LEAN). The subject never
 * changes. T8 fix 1: the redraw is drawn at the cycle's first bar (with the entropy then), where the carry is cut, and
 * the score latches it for the cycle's other bars (fg_score_t.rk, rl; fg_form), so an entropy edit made inside a cycle
 * is heard at the next cycle's first bar, and one made before a cycle's first bar is built (or before it is built
 * again) in that cycle. The latch is the score's: a new score, a jump back or an ENTRY turned (the form walked again
 * from bar 0) draws again where it is next read. T8 fix 2 (the contract, accepted by the 2026-11-27 ruling): a bar plays
 * the redraw as the score latched it. A score reused by another scene with the same stamp (the glue's cue lane: scenes
 * that share a score but not the leader's entropy, which no stamp holds) keeps the latch of the scene that drew it, so
 * that cycle plays the redraw the first scene's entropy drew until the next cycle's first bar draws again (rare: two
 * scenes differing only in the leader's entropy across 60, switched inside a cycle) */
typedef struct {                      /* (2 bytes: it rides in fg_pos_t, which the frames hold; fugue_test.sh's 128 B) */
    uint8_t k0 : 2, k1 : 2;           /* middle entries 1 and 2: their keys, indexes 0..3 into the scale's related keys */
    uint8_t mat : 2;                  /* the episodes' model: bit 0 inverted, bit 1 (THEME 2) the second half-bar */
    uint8_t up : 1;                   /* the sequences rise */
    uint8_t rot : 2;                  /* the middle entries' voices: the entry order moved on (mod the voices) */
    uint8_t inv : 2;                  /* the middle entry inverted: 1 or 2, 0 none */
} fg_rd_t;
/* cycle k's redraw into d (the defaults when none: k0 0, k1 1, the rest 0): 1 when it is redrawn */
int fg_s16(const fg_par_t *p, int k, fg_rd_t *d);
typedef struct {
    uint8_t sect, slot, sbar;         /* the section; its slot (the exposition's entry, the cycle's slot 0..7); the bar
                                       * in the slot (0..L-1) */
    uint8_t dc;                       /* Task 7, a cycle's: its toss came up da capo (fg_toss) */
    uint16_t k, rb;                   /* the cycle's index (an exposition's: the next cycle's), the bar in the section */
    fg_rd_t rd;                       /* Task 8, a cycle's: its redraw (fg_s16 of k; an exposition's is not read) */
} fg_pos_t;
typedef struct {
    uint8_t note[4][16];              /* each voice's notes: MIDI at its onset sixteenth (| FG_TIE: held over), 0 none */
    uint8_t len[4][16];               /* their lengths in sixteenths, to the bar's end at most */
    uint8_t role[4];                  /* FG_RO_* */
    uint8_t sect, slot;               /* fg_pos_t's */
    uint8_t ch[2];                    /* each half-bar's chord: a fg_harmonise byte (fg_chord_pcs(p, ch, 0)) */
    uint8_t placed;                   /* the voices placed so far (bit v; the resting ones from fg_bar_fixed on) */
    uint8_t last[4];                  /* the carry into the bar: each voice's pitch sounding before it, 0 none */
    int8_t ob[4];                     /* ... and its obligation */
    uint8_t acc;                      /* Task 7, the articulation: the voices whose notes are accented (an entry at
                                       * Strictness >= 50: +8 velocity) */
} fg_bar_t;
typedef struct {
    /* (field order: the most read fields first, the arrays last, so the pi32v2's 2-byte loads reach them: an
     * unsigned byte at offset 0..15 of a low register; fugue FS) */
    uint8_t ord[4];                   /* the voices present, in entry order */
    uint8_t nc, L, order, ns, nv;     /* the countersubject's count; the theme's bars; the entry order (0..3); the
                                       * subject's count; the voices present */
    uint8_t last[4];                  /* the carry: each voice's pitch at the end of the bar it was last placed in */
    int8_t ob[4];                     /* ... and its obligation */
    uint8_t na;                       /* the answer's count */
    uint8_t harm[4];                  /* the subject's harmonisation (fg_harmonise) */
    uint16_t stamp;                   /* the score stamp it was built for (fg_stamp(p, 0)) */
    uint8_t pv, pnt;                  /* the voice whose first half-bar is walked (fg_bar_step), 0xFF none; its targets */
    int16_t ptw;                      /* ... and their weight */
    uint16_t fb0, fk;                 /* Task 7, the form's cache (fg_seek): the section's first bar, the next cycle's
                                       * index (the section's own, a cycle's) */
    uint8_t fkd, fdv, fok;            /* ... the section's kind (FG_SE_*), the ENTRY it was walked for, FG_FOK valid */
    fg_rd_t rl;                       /* T8 fix 1, the S16 latch (fg_form): cycle rk - 1's redraw, drawn at its first
                                       * bar */
    uint16_t rk;                      /* ... its cycle + 1 (0: none; cleared where the form is walked from bar 0) */
    uint16_t am[4];                   /* T8 fix 3: the bar's accidentals so far, each voice's (fg_ctx_t.am) */
    fg_ev_t ans[FG_NEV];              /* the answer */
    fg_scr_t w;                       /* the scorer's scratch (its cx[0]: the bar's context) */
    fg_ev_t tg[16];                   /* a voice's targets (scratch) */
    fg_ev_t subj[FG_NEV], cs[FG_NEV]; /* the subject, the countersubject (subject's frame) */
    fg_ev_t o[16];                    /* a voice's line (scratch) */
} fg_score_t;
/* the stamps: the score's (bar 0: seed[0], THEME, key, scale, the voice set; only its change re-runs the precompute)
 * and the bar's (bar 1: Strictness, ENTRY, the other seeds, BUSY, entropy, OCTAVE) */
uint16_t fg_stamp(const fg_par_t *p, int bar);
/* the score's precompute, step k: 0 the subject, its harmonisation and the entry order (the carry cleared); 1 the
 * answer; 2 + FG_CS_NPART b + h the countersubject's bar b's part h, split by its work (FG_WK_CS; nothing for bar 1 at
 * L 1; fugue Task 5b: one bar of it is more than a sixteenth's slice). The next step that has work (fugue T6b: a part
 * whose bar's walk ended in an earlier part, and an L 1 subject's second bar, are skipped; running them does nothing),
 * FG_SC_STEPS when done. A step out of order stays inside the arrays (a later part whose walk was not begun, or has
 * ended, does nothing) */
#define FG_SC_STEPS (2 + 2 * FG_CS_NPART)
#define FG_SC_SUBJ 2                  /* the steps the subject, its harmonisation, the order and the answer need (0, 1):
                                       * an exposition's bar 0 needs no more (R1) */
int fg_score_step(fg_score_t *sc, const fg_par_t *p, int k);
void fg_score_init(fg_score_t *sc, const fg_par_t *p);           /* the steps in a row */
/* Task 7, the form: sections from the fugue's bar 0, an exposition (nv L bars: none first in a development scene) then a
 * development cycle (8 slots of L bars), after each cycle k its toss (fg_toss): da capo, a full exposition again and
 * then cycle k + 1; else cycle k + 1 at once. A da capo makes a bar's place depend on every toss before it, so there is
 * no closed form: the walk is cached in the score (fb0, fk, fkd: the section holding the bar last asked for) and
 * advanced a section at a time (fg_seek); a bar before the cache's section (the fugue's bar 0 moved, a jump back), an
 * ENTRY turned or a new score (fg_score_step 0) walks again from bar 0 */
#define FG_FOK 0xA5u                  /* fg_score_t.fok: the cache is valid */
#define FG_WALK 256                   /* a section walk's cap a call (fugue_glue.c: a slice's; T7 fix 1: 32 -> 256, a
                                       * slice of it about 14.7k instructions at -Os on the host, under a bar step's) */
int fg_toss(const fg_par_t *p, int k);   /* cycle k's toss: 1 da capo (sg_rng(seed[0], k, FG_SALT_DACAPO) >> 31) */
/* the cache walked toward bar, at most cap sections: 1 when it holds bar's section (0: call again) */
int fg_seek(fg_score_t *sc, const fg_par_t *p, int bar, int cap);
/* bar's place in the form (bar >= 0; the walk not capped); 1 when the carry is cut there: an exposition's first bar, a
 * cycle's first bar (Task 7: fixed register-centre pitches, so cycle k equals cycle 1 at entropy <= 60) */
int fg_form(fg_score_t *sc, const fg_par_t *p, int bar, fg_pos_t *pos);
/* bar's fixed material into out (cleared first): the form, the chords, the roles, the resting voices, then the theme
 * and countersubject roles placed */
void fg_bar_fixed(fg_score_t *sc, const fg_par_t *p, int bar, fg_bar_t *out);
/* free voice v of bar (after fg_bar_fixed): placed against the voices out holds; nothing for a voice placed already */
void fg_bar_voice(fg_score_t *sc, const fg_par_t *p, int bar, int v, fg_bar_t *out);
#define FG_SLICE(i) (((i) + 3) & 3)   /* the free voices' slice order, i 0..3: bass, soprano, alto, tenor */
/* Task 8, the ornaments (after every voice is placed, so the lines are the same with or without them: fugue.c's block):
 * passing tones filling 3rds (e % of them) and neighbour tones (e / 2 %), e each voice's entropy, every hard rule kept;
 * none on a theme, answer or countersubject note at Strictness >= 50, nor in an exposition's bar 0 */
void fg_bar_orn(fg_score_t *sc, const fg_par_t *p, int bar, fg_bar_t *out);
void fg_bar(fg_score_t *sc, const fg_par_t *p, int bar, fg_bar_t *out);   /* fg_bar_fixed, every voice, the ornaments */
/* The bar in the interrupt's slices (fugue Task 5b: a whole voice's bar is more than a sixteenth's slice), step k: 0 the
 * fixed material's first pass (out cleared, the roles, the theme), 1 + h its second's part h (the countersubject; fugue
 * T6b: FG_NPART parts), then 1 + FG_NPART (i + 1) + h free voice FG_SLICE(i)'s part h (fugue T6b: FG_NPART parts; part h
 * walks its onsets while the work is under FG_WK_V + h FG_WK_VN, the last the rest; its notes written where its line
 * ends), then (Task 8) the ornaments (fg_bar_orn). The steps in order give exactly fg_bar's table. The next step that has
 * work (fugue T6b: the countersubject's with no countersubject role, a voice placed already, a part after its line
 * ended, are skipped; Task 8: the ornaments' when no voice has entropy, or in an exposition's bar 0; running them does
 * nothing), FG_BAR_STEPS when done. An exact note is not costed (T6b: its costs were never read) */
#define FG_BAR_STEPS (2 + 5 * FG_NPART)
int fg_bar_step(fg_score_t *sc, const fg_par_t *p, int bar, int k, fg_bar_t *out);

#ifdef FG_TEST
extern int fg_test_no_orn;            /* host tests only (Task 8): 1, no ornament placed (the lines as the scorer left them) */
extern int fg_test_fail;              /* host tests only: this many of a subject's draws fail as if they broke a rule */
extern int fg_test_fallbacks;         /* host tests only: the subjects that fell back */
#define FG_TEST_ACC 1
extern long fg_test_acc[4];           /* host tests only (T8 fix 3): fg_bend's accidentals held, other forms taken, bends,
                                       * and bends for a cross relation alone */
extern int fg_test_cs_forms;          /* host tests only: the forms the countersubject is costed against (bit 0 the
                                       * subject, bit 1 the answer; 3) */
/* host tests only: the scorer's cost of degree d (unraised) in voice v over sixteenths t .. t + len - 1, the line's
 * last pitch pp (0 none) and degree dp and its run of steps, against c's placed voices at p->strict (as fg_run costs a
 * candidate: no obligation, not a tie, not a target) */
int fg_test_cost(const fg_par_t *p, int v, const fg_ctx_t *c, fg_scr_t *w, int t, int len, int pp, int dp, int run,
                 int d);
#endif
#ifdef FG_STATS
typedef struct {
    uint32_t onsets, dead, back, split, relax, tie, rest;   /* the scored onsets (not exact), the dead ends, and how
                                                             * they went on: a re-pick of the note before (back), a
                                                             * split, the downbeat's chord tone relaxed, a tie, a
                                                             * rest */
} fg_stats_t;
extern fg_stats_t fg_stats;           /* host only (FG_STATS): the scorer's counts */
#endif
