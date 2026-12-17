/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 data model: tracks, patterns, steps, lanes (parameter locks), scenes and the song.
 *
 * Plain data, no pointers, so a pattern copies with an assignment and the project stores the bytes
 * (X0X's rule). The UI edits these in place from the main loop while the sequencer reads them in the
 * audio interrupt: every field the sequencer reads is a single byte or an aligned 32-bit word, so a
 * read never sees half a write. */
#pragma once
#include <stdint.h>
#include "mach.h"                     /* the song machine's block (patterns_t's last member) */
#include "mods.h"                     /* MOD_FUGUE, FUGUE_LIVE: the fugue's sub-kind 7 (tools/gen_mods.py) */

/* The code keeps its first names; the screen and the manual say: AUX_BRAIN the conductor (COND), AUX_PUNCH the
 * throws (THROW), components (SC_*) tricks, the drumline engine the kit, the maestro player strum. */
#define NTRK 8                        /* instrument tracks 1-8 */
enum { AUX_BRAIN = NTRK, AUX_PUNCH, AUX_FX1, AUX_FX2, AUX_WEAVE, NALLTRK };   /* (WEAVE: stored, unused since
                                                                            * 2026-11-04: the weave is stubbed) */
#define NSEQT (AUX_PUNCH + 1)         /* sequenced tracks: 1-8, brain, punch */
#define NPATT 8                       /* patterns per track */
#define NSTEP 64                      /* 4 bars of 16 */
#define NBAR 4
#define SN 4                          /* notes a step may hold */
#define NKITM 4                       /* kit tracks a scene keeps sound mutes for (the first four kits) */
#define NSCENE 32                     /* two pages of the 16 white keys (OCT on Arrange and Song) */
#define NSONG 64                      /* scene slots in the song */
#define SONG_BARS 64                  /* the most bars a song slot plays */
#define NLANE 96                      /* parameter lock lanes (the whole project) */
#define NDRUM 11                      /* drumline keys: the black keys (a model instance each) */
#define PPS 24                        /* ticks a step (a sixteenth at scale 1): nudge and lengths count in these */

/* step components: the OP-XY's 14, in the cheat sheet's order, then LOOM-8's flam (append only: saved with the
 * project); 0 = none. Values 0..8 = the black keys 1-9, 9 = black key 10 (random, where the OP-XY prints rnd). A step
 * carries up to two (comp / comp2). Defaults when a component is added (the notebook p. 139): SC_DEFAULT[]. */
enum { SC_NONE, SC_PULSE, SC_HOLD, SC_MULTIPLY, SC_VELOCITY, SC_RAMP_UP, SC_RAMP_DOWN, SC_RANDOM,
       SC_PORTAMENTO, SC_BEND, SC_TONALITY, SC_JUMP, SC_SKIP_LOCK, SC_SKIP_COMP, SC_SKIP, SC_FLAM, NSC };
static inline int sc_is_skip(int c) { return c >= SC_SKIP_LOCK && c <= SC_SKIP; }   /* (the flam is after them) */
#define SC_RANDOM_VAL 9
#define JUMP_LAST 21                       /* SC_JUMP's values run 0..21 (see below) */
extern const uint8_t SC_DEFAULT[NSC];      /* pulse 3 (= 4), hold 3, multiply 1, velocity 4, ramps 3, random 3,
                                            * portamento 3, bend 0, tonality 3, jump 3, skips 1, flam 3 (0-based
                                            * values) */
/* SC_FLAM: a grace hit on the step (a little over half its velocity, short), then the step's own hit 1..9 32nds of
 * a step later (values 0..8), random */
/* SC_PULSE / SC_HOLD: 1..9 repeats (the total count includes the original trigger), random
 * SC_MULTIPLY: 1..9 ratchets within the step, random
 * SC_VELOCITY: 4 8 16 32 64 100 112 127 0, random
 * SC_RAMP_* / SC_RANDOM: 2..6 pitch iterations across one octave (0..4), across three octaves (5..8), random:
 *   the notes are spread evenly over the span in the brain's scale and the ramp resets after each cycle
 * SC_PORTAMENTO: 10..80 % (0..7), off (8), random
 * SC_BEND: down-up, up-down, bump-down, bump-up, spring-out, spring-in, fade-down, fade-up, random 1, random 2
 * SC_TONALITY: ignore progression, transpose only, octave up, fifth up, third up (by the scale), chromatic up,
 *   chromatic down, quantize 33 %, 66 %, 100 %
 * SC_JUMP: to 1, 5, 9, 13 (0..3), forward (skips the next step), back, forward-or-back, stay, align, random (4..9),
 *   then to 17, 21 .. 61 (10..21: a longer pattern's beats; the knob turns through the beats the pattern has first)
 * SC_SKIP_LOCK / SC_SKIP_COMP / SC_SKIP: a cycle of 1..9 passes (random); which passes play is the cycle's
 *   mode in the value's upper bits: SK_MODE(v) 0 = play on the last pass of the cycle, 1 = skip the last pass,
 *   2 = play only on the first; SK_N(v) = the cycle length value 0..9 */
#define SK_N(v) ((v) & 15u)
#define SK_MODE(v) (((v) >> 4) & 3u)
#define SK_VAL(n, mode) ((uint8_t)(((mode) << 4) | (n)))

/* a step's condition: 0 always; 1..99 that chance in %; COND_AB + k = the A:B cycle k (X0X's order
 * 1:2 2:2 1:3 2:3 3:3 1:4 ... 8:8: on the A-th of every B passes of the pattern) */
#define COND_AB 100
#define COND_NAB 35

typedef struct {
    uint8_t note[SN];                 /* MIDI notes, 0 = none (a kit track: its sounds as bits, seq.h kit_*) */
    uint8_t vel;                      /* 1..127 */
    uint8_t len;                      /* 0 = the pattern's note length; 1..64 quarter steps; 65..112 = 17..64 whole
                                       * steps (a note as long as the pattern: step_len_q) */
    int8_t nudge;                     /* ticks, -12..12 */
    uint8_t comp;                     /* SC_* */
    uint8_t cval;                     /* the component's value 0..9 (skips: SK_VAL) */
    uint8_t cond;                     /* see COND_* */
    uint8_t comp2, cval2;             /* a second component on the same step (SC_NONE = none) */
} step_t;                             /* 12 bytes */
/* a kit track's step: any of its NDRUM sounds (1..11), a bit each (bit k: sound k + 1) in note[0] (sounds 1-8) and
 * note[1] (9-11); note[2] and note[3] stay 0, so step_empty holds */
#define KIT_ALL ((1u << NDRUM) - 1u)
#define LEN_MAX (NSTEP + 48)          /* a step's longest len: 64 steps */
static inline int step_len_q(int len) { return len <= 64 ? len : (len > LEN_MAX ? NSTEP : len - 48) * 4; }   /* quarter steps */
static inline int step_len_code(int q)   /* quarter steps (1..NSTEP * 4) to a len: past 16 steps, whole steps up */
{
    return q <= 64 ? (q < 1 ? 1 : q) : (q + 3) / 4 + 48 > LEN_MAX ? LEN_MAX : (q + 3) / 4 + 48;
}
static inline uint32_t kit_mask(const step_t *st) { return ((uint32_t)st->note[0] | (uint32_t)st->note[1] << 8) & KIT_ALL; }
static inline int kit_has(const step_t *st, int sound) { return sound >= 1 && sound <= NDRUM && (kit_mask(st) >> (sound - 1) & 1u); }
void kit_set(step_t *st, uint32_t mask);
void kit_toggle(step_t *st, int sound);           /* on or off; a fresh step's velocity 100 */
int kit_add(step_t *st, int sound);               /* 1: added (0: there already, or not a sound) */
int kit_first(const step_t *st);                  /* the lowest sound on the step, 0 none */

enum { TS_HALF, TS_1, TS_2, TS_3, TS_4, TS_5, TS_6, TS_8, TS_16, NTS };   /* track scale: sixteenths a step */
/* groove types (the project's): swing, lilt, weave, stretch, drunk, jitter, accent, lazy, push pull, sway, swell
 * (the index is saved with the project: append, never reorder); a track's amount -99..99 scales its timing and
 * velocity tables (negative = early / narrow), the random ones roll per hit */
enum { GR_SWING, GR_LILT, GR_WEAVE, GR_STRETCH, GR_DRUNK, GR_JITTER, GR_ACCENT, GR_LAZY, GR_PUSHPULL,
       GR_SWAY, GR_SWELL, NGROOVE };
extern const char *const GR_NAME[NGROOVE];   /* "swing", "lilt", .. */

typedef struct {
    step_t st[NSTEP];
    uint8_t len;                      /* steps 1..64 */
    uint8_t scale;                    /* TS_* */
    int8_t groove;                    /* this track's groove amount -99..99 (the type is the project's) */
    uint8_t quant;                    /* live record quantise 0..100 */
    uint8_t nlen;                     /* note length 0..100 % of a step (50 = half a step, the default) */
    uint8_t shape;                    /* lock smoothing 0..100 */
    uint8_t lstart;                   /* the loop: the first step it plays, 0-based (0 = the first) */
    uint8_t lend;                     /* and where it ends: the last step + 1 (0 = the pattern's end) */
} tpat_t;                             /* 776 bytes */
/* the loop the pattern plays, cropped to its length: steps from .. to - 1 (a pattern never plays outside it) */
static inline void pat_loop(const tpat_t *p, int *from, int *to)
{
    int len = p->len < 1 ? 1 : p->len > NSTEP ? NSTEP : p->len, f = p->lstart < len ? p->lstart : len - 1, e = p->lend;
    *from = f;
    *to = e > f && e < len ? e : len;
}

/* a parameter lock lane: a value for each step of one track pattern, LOCK_NONE = the knob's own */
#define LOCK_NONE 0xFFu
/* a lane that is no parameter: a drum step's note, the semitones its hits play away from the key's pitch (TUNE_0 =
 * none; held step + KNOB 4). It is not a lock: no knob gets it, no red dot shows it, SAVE's clear leaves it */
#define LANE_TUNE 0xFFFEu                     /* (past every parameter: synth.h NTP) */
#define LANE_VEL0 0xFF00u                     /* a kit step's own velocity for sound k: lane LANE_VEL0 + k (k 0..10; none:
                                               * the step's velocity), only where a sound of a step has its own */
/* a kit step's sound with its own chance and tricks: lane LANE_HIT0 + k (sound k + 1, k 0..10) holds an index into the
 * project's hit settings (patterns_t hit[]) for each step; none (LOCK_NONE): the step's own cond and tricks. A sound
 * with its own plays by them alone; the step's sounds without their own play by the step's, together, as before */
#define LANE_HIT0 0xFF10u
#define LANE_POOL 0xFFFDu                     /* a random track's pattern: its pitch-class pool, val[0] | val[1] << 8
                                               * (12 bits), one lane for the whole pattern (seq.c rand_pool) */
static inline int lane_is_step_note(unsigned param)   /* a lane of a step's notes (a kit's tunes, its sounds' velocities
                                                       * and hit settings) */
{
    return param == LANE_TUNE || (param >= LANE_VEL0 && param < LANE_VEL0 + 32u);
}
static inline int lane_is_hit(unsigned param) { return param >= LANE_HIT0 && param < LANE_HIT0 + NDRUM; }
static inline int lane_is_pool(unsigned param) { return param == LANE_POOL; }
static inline int lane_is_note(unsigned param)   /* a lane of notes, not locks (project keeps these) */
{
    return lane_is_step_note(param) || lane_is_pool(param);
}
#define TUNE_0 64
#define TUNE_MAX 24
typedef struct {
    uint8_t used, gen;                /* gen: bumped when the slot is reused (the interrupt resets its runtime) */
    uint8_t trk, pat;                 /* the track and pattern */
    uint16_t param;                   /* the parameter (synth.h TP_*: past a byte, the kit's keys), or LANE_TUNE */
    uint8_t val[NSTEP];
} lane_t;                             /* 70 bytes */

typedef struct {
    uint8_t pat[NSEQT];               /* each sequenced track's pattern */
    uint8_t used;                     /* 1 = the scene exists */
    uint16_t mute;                    /* bit t = track t muted (NSEQT bits) */
    uint8_t brain_key, brain_scale, brain_deg;   /* the brain's state in this scene */
    uint8_t weave;                    /* the WEAVE track's pattern (stored, unused since 2026-11-04) */
    uint16_t kmute[NKITM];            /* each kit track's sounds muted (bit k: sound k + 1): the first kit track (by
                                       * track number) in kmute[0], the next in [1] ... (kit_slot) */
} scene_t;                            /* 26 bytes */
/* format 11's scene (one mute mask for every kit), read by project.c's migration */
typedef struct {
    uint8_t pat[NSEQT];
    uint8_t used;
    uint16_t mute;
    uint8_t brain_key, brain_scale, brain_deg;
    uint8_t weave;
    uint16_t kmute;
} scene11_t;                          /* 20 bytes */
/* format 10's scene (0.5-beta's: 16 of them, no kit mutes), read by project.c's migration */
typedef struct {
    uint8_t pat[NSEQT];
    uint8_t used;
    uint16_t mute;
    uint8_t brain_key, brain_scale, brain_deg;
    uint8_t weave;
} scene10_t;                          /* 18 bytes */
#define NSCENE10 16
/* the WEAVE track's step: the tracks it weaves (a bit each: T1-T8, COND, THROW) and for how long, in sixteenths
 * (0 = one); its pattern: steps on the sequencer's sixteenths, len of them (16, 32, 48 or 64). Stored, unused since
 * 2026-11-04 (the weave is stubbed: hidden everywhere, nothing plays woven; format 21 keeps the bytes, a project's
 * weaves come back unchanged in every save) */
typedef struct {
    uint8_t m0, m1, len;
} wv_step_t;
static inline uint32_t wv_mask(const wv_step_t *w) { return (uint32_t)w->m0 | (uint32_t)w->m1 << 8; }
typedef struct {
    uint8_t len, rsv[3];
    wv_step_t st[NSTEP];
} wvpat_t;                            /* 18 bytes */

typedef struct {
    uint8_t scene;                    /* 0..15 */
    uint8_t rep;                      /* 1..SONG_BARS bars (16 sixteenths each, whatever the patterns' lengths; a project
                                       * saved before counted track 1's spans: its value now reads as bars) */
} song_slot_t;

typedef struct {
    uint8_t len;                      /* slots used, 0 = empty */
    uint8_t loop;                     /* 1 = loop, 0 = stop at the end */
    uint8_t rsv[2];
    song_slot_t slot[NSONG];
} song_t;

/* ---- generators: the per-track EUCLID record as the UI edits it (the packed form, gen_block_t, is below) ---- */
#define GEN_NEU 4                     /* Euclid generators a track has */
enum { EL_OR, EL_AND, EL_XOR, EL_NOR, EL_NAND, EL_SUB, EL_N };   /* how the enabled generators combine (saved: append only); SUB: the first enabled less the others */
typedef struct {
    uint8_t en;                       /* 0 or 1 */
    uint8_t steps;                    /* 1..64 */
    uint8_t pulses;                   /* 0..64 (more than steps: every step) */
    int8_t rot;                       /* -63..63, kept raw so a later steps edit keeps Calc III's modulo */
    uint8_t note;                     /* 0..127 as saved: a MIDI note, on a kit a sound 1..NDRUM (gen_note_use) */
    uint8_t vel;                      /* 1..127 */
} gen_eg_t;
typedef struct {
    uint8_t logic;                    /* EL_* */
    uint8_t replace;                  /* LAYER (the knob; was bake mode): 0 overlay (the steps and Euclid), 1 replace (Euclid alone) */
    uint8_t quirk;                    /* 1: Calc III's ownership rule; inert since G7 (the bake keeps what is heard), kept for the format */
    gen_eg_t g[GEN_NEU];
} gen_eu_t;
/* the note a generator plays: a kit's sound 1..NDRUM (a stale value clamps), a synth's note (0 = none) */
static inline int gen_note_use(int raw, int kit)
{
    if (kit)
        return raw < 1 ? 1 : raw > NDRUM ? NDRUM : raw;
    return raw < 0 ? 0 : raw > 127 ? 127 : raw;
}

/* ---- the per-track generator record: 19 bytes, LSB first (design spec section 7). Bits 0-1 are the content tag: an
 * all-zero record, or one of the other kind, reads as defaults. The player byte (settings) decides what runs. ---- */
#define GEN_B 19
#define GEN_VER 1                     /* the block's own layout version (PROJ_FORMAT is separate) */
/* the kinds, numbered as the players (GK = pl - PL_EUCLID + GK_EUCLID: pages.c and gen_edit.c assert it; the Nebula round put
 * NEBULA after STARS, owner 2026-11-04; Life was cut and GRIDS renumbered on 2026-11-04, the Turing/Grids round). GK_NEBULA..
 * are stored as tag GX_TAG with a sub-kind (gen_x_sub): the STORED numbers keep their meaning (TURING 0, GRIDS 2 as before,
 * NEBULA 3; 1 was Life's: reserved, it reads as none). The song machine's players follow (2026-11-08): GROOVE is stored
 * sub-kind 6 (Task 10), BASS 4 (Task 11), CHORDS 5 (Task 12) */
#if MOD_FUGUE
enum { GK_NONE, GK_EUCLID, GK_STARS, GK_NEBULA, GK_TURING, GK_GRIDS, GK_BASS, GK_CHORDS, GK_GROOVE, GK_FUGUE, GK_N };
#else
enum { GK_NONE, GK_EUCLID, GK_STARS, GK_NEBULA, GK_TURING, GK_GRIDS, GK_BASS, GK_CHORDS, GK_GROOVE, GK_N };
#endif
#define GX_TAG 3u                     /* the stored tag of an EXTENDED record (bits 0-1) */
#define GX_SUB 2u                     /* its sub-kind: 3 bits from bit 2 (0 TURING, 1 reserved (Life, cut 2026-11-04), 2 GRIDS,
                                       * 3 NEBULA, 4 BASS, 5 CHORDS, 6 GROOVE, 7 FUGUE (fugue Task 1); 1 reads as none, and 7
                                       * too unless the fugue is live (MOD_FUGUE && FUGUE_LIVE): gen_clamp zeroes them. After 7
                                       * the 3-bit space is full but for 1 (Life's): a later EXTENDED player needs 1 or a new
                                       * scheme) */
#define GX_PAY 5u                     /* the payload starts at bit 5 */
/* gen_x_sub's "not an EXTENDED kind": 7 was it until the fugue took sub-kind 7 (fugue Task 1, the design's risk 6), now 0xFF
 * where the fugue module is built; a build without it keeps 7 (no stored 7 is ever its kind: d73a81b's codec, byte for
 * byte) */
#if MOD_FUGUE
#define GX_NONE 0xFFu
#else
#define GX_NONE 7u
#endif
static inline unsigned gen_x_sub(int kind)   /* an EXTENDED kind's stored sub-kind (GX_NONE: not an EXTENDED kind) */
{
#if MOD_FUGUE
    static const uint8_t SUB[GK_N] = {GX_NONE, GX_NONE, GX_NONE, 3, 0, 2, 4, 5, 6, 7};   /* NONE EUCLID STARS NEBULA TURING
                                                                                         * GRIDS BASS CHORDS GROOVE FUGUE */
#else
    static const uint8_t SUB[GK_N] = {GX_NONE, GX_NONE, GX_NONE, 3, 0, 2, 4, 5, 6};   /* NONE EUCLID STARS NEBULA TURING GRIDS BASS CHORDS GROOVE */
#endif
    return kind >= 0 && kind < GK_N ? SUB[kind] : GX_NONE;
}
static inline int gen_x_kind(unsigned sub)   /* a stored sub-kind's kind; GK_NONE for 1 (Life's, cut), and for 7 unless the
                                              * fugue is live (G6: a held-back build reads a stored fugue record as none) */
{
#if MOD_FUGUE && FUGUE_LIVE
    static const uint8_t KIND[8] = {GK_TURING, GK_NONE, GK_GRIDS, GK_NEBULA, GK_BASS, GK_CHORDS, GK_GROOVE, GK_FUGUE};
#else
    static const uint8_t KIND[8] = {GK_TURING, GK_NONE, GK_GRIDS, GK_NEBULA, GK_BASS, GK_CHORDS, GK_GROOVE, GK_NONE};
#endif
    return KIND[sub & 7u];
}
static inline int gen_is_x(int kind) { return gen_x_sub(kind) != GX_NONE; }   /* an EXTENDED kind: one with a stored sub-kind */
typedef struct {                      /* STARS. Fields a kit reinterprets are kept raw: use gen_oct/scale/root/kit_* */
    uint8_t catalog;                  /* 0..CON_NUM_CATALOGS - 1 (con_tables.h) */
    uint8_t spin;                     /* 0..255, the log index of the common spin factor */
    uint8_t tilt;                     /* 0..127 over -pi..pi (tilt z) */
    uint8_t density;                  /* 0..100 % */
    uint8_t spread;                   /* 1..8 octaves; on a kit (spread - 1) & 3 is the star-to-sound map */
    uint8_t vel;                      /* 1..127 */
    uint8_t entropy;                  /* 0..100 % */
    uint8_t gate;                     /* 1..100 % (100 = hold, on a synth) */
    uint8_t poly;                     /* 1..16: bits 54..56 and bit 77 of the record (an older record: 1..8) */
    uint8_t prob;                     /* note probability 0..100 % */
    uint8_t oct_raw;                  /* base octave + 1 as stored, 0..15; a kit's sound mask bits 0-3 */
    uint8_t own;                      /* own scale 0/1; a kit's mask bit 4 */
    uint8_t scale_raw;                /* 0..15 as stored; a kit's mask bits 5-8 */
    uint8_t root_raw;                 /* 0..15 as stored; a kit's mask bits 9-10 (bits 2-3: spare there) */
} gen_st_t;
/* ---- EXTENDED records (addendum 9.2 to 9.4): the decoded forms. Every field is in range after gen_unpack; the record is
 * described by the tables in pattern.c (gen_fd_t), so the editor, the sequencer and the codec read the same positions. ---- */
typedef struct {                      /* TURING */
    uint8_t len;                      /* register length 4..32 */
    uint8_t write;                    /* write percent 0..100 */
    uint8_t pb, vb, gb;               /* pitch bits 1..8, velocity bits 1..4, gate bits 1..2 */
    uint8_t thr;                      /* gate threshold 0..2^gb - 1 */
    uint8_t range;                    /* pitch range 1..48 semitones */
    uint8_t vmin, vmax;               /* velocity pair 1..127, vmax >= vmin */
    uint8_t spf;                      /* steps per fire 1..32 */
    uint8_t div_idx;                  /* division index 0..11 (GEN_DIV_TICKS) */
    uint8_t nlen;                     /* note length, percent of the division 1..100 */
    uint16_t seed;                    /* 0 = auto (the track index), else the seed */
    uint32_t init;                    /* register init, 0 = from the seed */
    uint8_t pool[4];                  /* note pool, 0 = empty slot */
    uint16_t kmask;                   /* kit sound mask, 11 bits as stored (0 reads as GEN_DRUMS8: gen_mask_use) */
} gen_tu_t;
typedef struct {                      /* NEBULA (the Nebula round, Task 6): seq/nebula.h's parameters as stored */
    uint8_t count;                    /* particles 1..64 */
    uint8_t rate;                     /* the speed index 0..127 (nebula.h NEB_RATE_N; shown capped: neb_rate_cap) */
    uint8_t spread;                   /* sigma 0..50 = 0.00..0.50 */
    uint8_t dens;                     /* density 0..100 % */
    uint8_t octs;                     /* octaves 1..8 */
    uint8_t oct;                      /* base octave 0..10, shown -1..9 */
    uint8_t drone;                    /* the drone's level 0..100 (0 = off) */
    uint8_t chord;                    /* 0..NEB_NCHORD - 1 (neb_chord_name) */
    uint8_t degree;                   /* semitones above the key root 0..11 */
    uint8_t inv;                      /* inversion 0..3 (used up to the chord's voices - 1) */
    uint8_t pulse;                    /* the drone's retrigger: 0 off, 4 beats, 2 beats, 1 beat, 1/2, 1/4 */
    uint8_t set;                      /* always 1 (bit 58): a written record's payload is never zero (no knob; fix round 1) */
} gen_ne_t;
typedef struct {                      /* GROOVE (song machine Task 10). On tracks 1-4 of a machine scene the scene's style, pin,
                                       * speed, entropy and seed ride over these (seq.c grv_par) */
    uint8_t fam;                      /* the family pinned: 0 auto (the seed picks in the tempo's band), 1..4 */
    uint8_t fill;                     /* a fill every 4, 8, 16 bars: index 0..2 (gen_gv_fill) */
    uint8_t crash;                    /* 0/1: a crash on step 1 at the scene's start, after a fill, at a section's start (a
                                       * family with STF_CRASH) */
    uint8_t style;                    /* ST_* (mach.h) */
    uint8_t speed;                    /* the speed index 1..3 = 1/2x, 1x, 2x (mach.h's numbering) */
    uint8_t ent;                      /* entropy 0..100 % */
    uint16_t seed;                    /* 0 = auto (the track index), else the seed */
} gen_gv_t;
static inline int gen_gv_fill(unsigned idx) { return 4 << (idx > 2u ? 1u : idx); }   /* fill index -> bars: 4, 8, 16 */
#define GEN_GV_FILL_DEF 1u            /* the record's default fill index (8 bars, pattern.c FD_GV): the Bass's phrase when track 1
                                       * plays no Groove (the style's default fill: Task 10 review) */
typedef struct {                      /* BASS (song machine Task 11; spec S7). On tracks 1-4 of a machine scene the scene's style,
                                       * pin, speed, entropy and seed ride over these (seq.c bas_par) */
    uint8_t dens;                     /* note density 0..100 %: the template's "player's choice" steps that sound */
    uint8_t anch;                     /* anchoring density 0..100 %: the beats on the root, the choices pulled back to it */
    uint8_t intv;                     /* interval spread 1..7: the largest leap of a choice, in scale steps */
    uint8_t octs;                     /* octave spread 0..2: the octaves above the root's the choices may use */
    uint8_t len;                      /* the progression's length: index 0..2 = 1, 2, 4 bars (gen_bs_len) */
    uint8_t oct;                      /* the register 0..3: the sounding roots E(1 + oct)..D#(2 + oct) (seq.c BAS_LOW) */
    uint8_t style;                    /* ST_* (mach.h) */
    uint8_t fam;                      /* the family pinned: 0 auto, 1..4 */
    uint8_t speed;                    /* the speed index 1..3 = 1/2x, 1x, 2x */
    uint8_t ent;                      /* entropy 0..100 % */
    uint16_t seed;                    /* as stored (0 is a seed too, as the Groove's) */
} gen_bs_t;
static inline int gen_bs_len(unsigned idx) { return 1 << (idx > 2u ? 2u : idx); }   /* length index -> bars: 1, 2, 4 */
typedef struct {                      /* CHORDS (song machine Task 12; spec S8). On tracks 1-4 of a machine scene the scene's
                                       * style, speed, entropy and seed ride over these (seq.c chd_par) */
    uint8_t chg;                      /* change density 0..100: the chance a change gets a transition chord on its last beat */
    uint8_t hold;                     /* hold density 0..100: 0 short stabs on the style's stab rhythm .. 100 one tie a chord */
    uint8_t cplx;                     /* complexity 0..100 (song.h sg_chord_word's bands); 0: the style's own (seq.c CHD_CPLX) */
    uint8_t play;                     /* playfulness 0..100: the chance of another inversion or an open voicing (sg_voicing) */
    uint8_t oct;                      /* the base octave 2..6: the voicing's lowest note near C(oct) (sg_voicing) */
    uint8_t vel;                      /* the velocity 1..127 */
    uint8_t vvar, lvar, gvar;         /* velocity, length and gate variation 0..100 %: drawn per note per hit */
    uint8_t prob[4];                  /* each chord note's probability 0..100 % (the voicing's notes from the lowest) */
    uint8_t style;                    /* ST_* (mach.h) */
    uint8_t speed;                    /* the speed index 1..3 = 1/2x, 1x, 2x */
    uint8_t ent;                      /* entropy 0..100 % */
    uint16_t seed;                    /* as stored (0 is a seed too, as the Groove's) */
} gen_ch_t;
typedef struct {                      /* FUGUE (fugue Task 1, sub-kind 7): one voice's record; in a fugue scene the scene's
                                       * byte (mach.h mach_strict) and the voice's speed (BUSY), entropy and seed ride over
                                       * these. Present in every build's struct (no code): only MOD_FUGUE builds code it */
    uint8_t theme;                    /* the subject's length: 0 auto, 1 or 2 bars (THEME; voice 1's record leads) */
    uint8_t oct;                      /* OCTAVE + 1: 0..2 = -1..+1 (gen_fg_oct) */
    uint8_t strict;                   /* STRICT offset-coded as the scene's rsv: 0 the default (80), 1..101 = 0..100
                                       * (gen_fg_strict; the compose fallback) */
    uint8_t vel;                      /* the velocity 1..127 */
    uint8_t busy;                     /* BUSY 1..3 = low, mid, high (how many notes the voice plays; stored 0 reads mid) */
    uint8_t ent;                      /* entropy 0..100 % */
    uint16_t seed;                    /* 0 = auto (the track index), else the seed */
} gen_fg_t;
#define GEN_FG_VEL_DEF 100
#define GEN_FG_ENT_DEF 20             /* (below the song's 30, so the imitation is recognisable: the design's defaults) */
static inline int gen_fg_strict(const gen_fg_t *f) { return mach_strict_of(f->strict); }   /* Strictness 0..100 */
static inline int gen_fg_oct(const gen_fg_t *f) { return (f->oct > 2 ? 2 : (int)f->oct) - 1; }   /* -1..+1 */
typedef struct {                      /* GRIDS */
    uint8_t x, y, chaos;              /* map position and chaos, 0..255 */
    uint8_t dens[3];                  /* density of part 1..3, 0..255 */
    uint8_t snd[3];                   /* sound of part 1..3: 0 = the default (1, 2, 3), else 1..11 */
    uint8_t vel_n, vel_a;             /* normal and accent velocity 1..127 */
    uint8_t gate;                     /* percent of a 32nd, 4..99 */
} gen_gr_t;

/* The field tables. A field of the record is: its bits [pos, pos + width), decoded = stored + bias, and what a decoded
 * value outside lo..hi becomes: GFD_CLAMP the nearest end, GFD_RESET the default, GFD_RAW nothing (the stored bits are the
 * value; lo and hi are not used). ofs and sz say where the decoded field lives in its struct. */
enum { GFD_CLAMP, GFD_RESET, GFD_RAW };
typedef struct {
    uint8_t pos;                      /* first bit in the 152-bit record */
    uint8_t width;                    /* bits, 1..32 */
    uint8_t bias;                     /* decoded = stored + bias */
    uint8_t policy;                   /* GFD_* */
    uint8_t ofs;                      /* offsetof the field in gen_tu_t / gen_gr_t / gen_ne_t */
    uint8_t sz;                       /* bytes of that field: 1, 2 or 4 */
    uint16_t lo, hi, def;             /* decoded range and default */
} gen_fd_t;
enum { GFT_LEN, GFT_WRITE, GFT_PB, GFT_VB, GFT_GB, GFT_THR, GFT_RANGE, GFT_VMIN, GFT_VMAX, GFT_SPF, GFT_DIV, GFT_NLEN,
       GFT_SEED, GFT_INIT, GFT_POOL0, GFT_POOL1, GFT_POOL2, GFT_POOL3, GFT_KMASK, GFT_N };   /* TURING's fields, in record order */
enum { GFG_X, GFG_Y, GFG_CHAOS, GFG_D1, GFG_D2, GFG_D3, GFG_S1, GFG_S2, GFG_S3, GFG_VELN, GFG_VELA, GFG_GATE, GFG_N };   /* GRIDS' */
enum { GFGV_FAM, GFGV_FILL, GFGV_CRASH, GFGV_STYLE, GFGV_SPEED, GFGV_ENT, GFGV_SEED, GFGV_N };   /* GROOVE's (bits 5..38) */
enum { GFBS_NOTE, GFBS_ANCHOR, GFBS_INTERVAL, GFBS_OCTAVE, GFBS_LEN, GFBS_OCT, GFBS_STYLE, GFBS_FAM, GFBS_SPEED, GFBS_ENT,
       GFBS_SEED, GFBS_N };           /* BASS's (bits 5..59) */
enum { GFCH_CHANGE, GFCH_HOLD, GFCH_CPLX, GFCH_PLAY, GFCH_OCT, GFCH_VEL, GFCH_VVAR, GFCH_LVAR, GFCH_GVAR, GFCH_P1, GFCH_P2,
       GFCH_P3, GFCH_P4, GFCH_STYLE, GFCH_SPEED, GFCH_ENT, GFCH_SEED, GFCH_N };   /* CHORDS' (bits 5..119) */
enum { GFFG_THEME, GFFG_OCT, GFFG_STRICT, GFFG_VEL, GFFG_BUSY, GFFG_ENT, GFFG_SEED, GFFG_N };   /* FUGUE's (bits 5..47) */
enum { GFNB_COUNT, GFNB_RATE, GFNB_SPREAD, GFNB_DENS, GFNB_OCTS, GFNB_OCT, GFNB_DRONE, GFNB_CHORD, GFNB_DEGREE, GFNB_INV,
       GFNB_PULSE, GFNB_SET, GFNB_N };   /* NEBULA's, in record order (bits 5..58; GFNB_SET: the marker, no knob) */

typedef struct {
    uint8_t kind;                     /* GK_*: which part is valid */
    gen_eu_t eu;
    gen_st_t st;
    union {                           /* NEBULA, TURING or GRIDS (kind says which); an anonymous union: the host and the firmware compilers take it */
        gen_tu_t tu;
        gen_gr_t gr;
        gen_ne_t ne;
        gen_gv_t gv;
        gen_bs_t bs;
        gen_ch_t ch;
        gen_fg_t fg;
    };
} gen_t;
typedef struct {
    uint8_t ver, rsv;                 /* ver 0: never written */
    uint8_t rec[NTRK][GEN_B];
} gen_block_t;                        /* 154 bytes: the last member of patterns_t */
typedef char gen_block_size[(sizeof(gen_block_t) == 154) ? 1 : -1];

#define GEN_SPIN_DEF 61               /* default spin log index: constellation.h CON_SPIN_DEFAULT (cross-checked by tests/host/con_cfg_test.c) */
#define GEN_TILT_DEF 64               /* them; tests/host/gen_test.c pins the values */
#define GEN_DRUMS8 0x0FFu             /* the kit sounds a mask of 0 stands for: kick, snare, hats, clap, toms, conga */
static inline uint32_t gen_mask_use(uint32_t raw)   /* an EXTENDED record's kit mask as stored (11 bits); 0 reads as DRUMS8 */
{
    raw &= 0x7FFu;
    return raw ? raw : GEN_DRUMS8;
}
#define GKS_DRUMS8 0x0FFu             /* the SOUNDS presets (bit k = sound k + 1) */
#define GKS_ALL11 0x7FFu
#define GKS_BASIC5 0x01Fu
#define GKS_KSH 0x007u
#define GKS_PERC 0x1E0u
#define GKS_TONAL 0x600u
enum { KMAP_HEIGHT, KMAP_STAR };      /* the kit's star-to-sound map */
static inline int gen_oct(const gen_st_t *s) { int o = (int)s->oct_raw - 1; return o > 9 ? 9 : o; }   /* -1..9 */
static inline int gen_scale(const gen_st_t *s) { return s->scale_raw > 9 ? 9 : (int)s->scale_raw; }
static inline int gen_root(const gen_st_t *s) { return s->root_raw > 11 ? 11 : (int)s->root_raw; }
static inline uint32_t gen_kit_mask(const gen_st_t *s)   /* a stored 0 reads as DRUMS8 */
{
    uint32_t m = ((uint32_t)(s->oct_raw & 15u)) | ((uint32_t)(s->own & 1u) << 4) | ((uint32_t)(s->scale_raw & 15u) << 5) |
                 ((uint32_t)(s->root_raw & 3u) << 9);
    return m ? m : GEN_DRUMS8;
}
static inline int gen_kit_map(const gen_st_t *s) { return (((int)s->spread - 1) & 3) == 1 ? KMAP_STAR : KMAP_HEIGHT; }
static inline void gen_kit_set(gen_st_t *s, uint32_t mask, int map)
{
    mask &= 0x7FFu;
    s->oct_raw = (uint8_t)(mask & 15u);
    s->own = (uint8_t)((mask >> 4) & 1u);
    s->scale_raw = (uint8_t)((mask >> 5) & 15u);
    s->root_raw = (uint8_t)((mask >> 9) & 3u);
    s->spread = (uint8_t)((map == KMAP_STAR ? 1 : 0) + 1);
}
static inline int gen_gate_use(const gen_st_t *s, int kit)   /* a kit's hits never hold: 4..99 */
{
    int g = s->gate;
    if (kit)
        return g < 4 ? 4 : g > 99 ? 99 : g;
    return g < 1 ? 1 : g > 100 ? 100 : g;
}

void gen_defaults(gen_t *g, int kind, int kit);            /* GK_EUCLID .. GK_GROOVE (.. GK_FUGUE with the module); anything else zeroes g */
const gen_fd_t *gen_fd(int kind, int field);               /* the descriptor of field `field` of GK_NEBULA / GK_TURING / GK_GRIDS / GK_BASS / GK_CHORDS / GK_GROOVE (/ GK_FUGUE), 0 for any other */
unsigned gen_fd_count(int kind);                           /* GFNB_N, GFT_N, GFG_N, else 0 */
/* One field of an EXTENDED record, decoded and in range by the table's rules (the rules BETWEEN fields, thr <= 2^gb - 1 and
 * vmax >= vmin, are gen_unpack's). A record that is not of that sub-kind, or whose payload is zero, gives the field's default; a
 * bad kind or field gives 0. */
uint32_t gen_fd_get(const uint8_t b[GEN_B], int kind, int field);
/* One field written: v is brought into the field's range (a GFD_RAW field keeps its low `width` bits) and only that field's
 * bits change. The record must already be of this sub-kind (the editor writes the defaults first: the lazy overwrite). */
void gen_fd_put(uint8_t b[GEN_B], int kind, int field, uint32_t v);
/* Ticks (96 PPQN) of a division, index 0..11: sixteenth, eighth, quarter, half, bar, thirty-second, sixteenth triplet, eighth
 * triplet, quarter triplet, dotted sixteenth, dotted eighth, dotted quarter. Stored 12..15 reads as the sixteenth. */
extern const uint16_t GEN_DIV_TICKS[12];
unsigned gen_div_ticks(unsigned idx);
unsigned gen_rec_div(const uint8_t b[GEN_B], int kind);    /* the division index of a TURING record straight from its bits (0..11; 0 for any other kind of record) */
void gen_pack(const gen_t *g, uint8_t b[GEN_B]);           /* g->kind picks the layout; GK_NONE writes zeros */
/* a kit event's sound 0..10: HEIGHT indexes the allowed sounds, low to high (kick ltom string htom conga snare fm clap
 * shaker open hat), by the level 0..95 (each allowed sound owns floor or ceil of 96 / k levels); STAR takes them in
 * sound-number order by star modulo k. A mask of 0 reads as DRUMS8. */
unsigned gen_kit_pick(uint32_t mask, int map, unsigned star, unsigned level);
/* the dot plot's row of a sound: its place among the allowed sounds in HEIGHT order (0 = lowest); *lanes = how many are allowed */
unsigned gen_kit_lane(uint32_t mask, unsigned sound, unsigned *lanes);
int gen_unpack(const uint8_t b[GEN_B], int want, int kit, gen_t *g);   /* 1 decoded (an EXTENDED record of the wanted sub-kind with a zero payload decodes as that sub-kind's defaults); 0 the stored kind differs: defaults */
/* a kit hit's own condition and tricks (as a step's: cond, comp / cval, comp2 / cval2); the project keeps the distinct
 * ones (patterns_t hit[]), the LANE_HIT0 lanes point at them. All zero: a free entry (a hit as plain is no entry) */
typedef struct {
    uint8_t cond, comp, cval, comp2, cval2;
} hit_t;                              /* 5 bytes */
#define NHIT 48
static inline int hit_plain(const hit_t *h) { return !h->cond && !h->comp && !h->comp2; }

/* the whole pattern store: the project's (in the pool) */
typedef struct {
    tpat_t pat[NSEQT][NPATT];
    wvpat_t weave[NPATT];             /* the WEAVE track's patterns (stored, unused since 2026-11-04) */
    lane_t lane[NLANE];
    scene_t scene[NSCENE];
    song_t song;
    hit_t hit[NHIT];                  /* the kits' hit settings (format 18 on; an older store: none) */
    gen_block_t gen;                  /* the per-track generator records (format 19 on) */
    mach_block_t mach;                /* the song machine's mode and scenes (format 22 on, mach.h): LAST, so an older (shorter) stream is a prefix */
} patterns_t;
/* no step in any pattern, lock lane, generator record byte or machine scene (seq/mach.c; song machine Task 13, S13: a machine mode chosen on a project
 * not empty asks first whether to start a new one) */
int mach_project_empty(const patterns_t *P);

/* The raw stream's length says its layout (project.c load_stream). The machine block is the last member, the generator
 * block before it, so every older layout is a prefix of the newer ones, the tail zero (all-zero records = generators off;
 * a zero machine block = no machine scene, compose mode). Upstream's formats 19 and 20 (TP_RUP, PING WIDTH: the settings)
 * kept 18's stream; ours, 21, is upstream's 20 plus the generator block; 22 adds the machine block. Our builds' old 19 had
 * the generator block too, so its 71,726 bytes beside a 19 tell it from upstream's 19 (71,572): proj_ours_old */
#define PAT_RAW_LEN ((uint32_t)sizeof(patterns_t))                                  /* format 22: the generator block, then the machine block */
#define PAT_RAW_LEN21 ((uint32_t)(sizeof(patterns_t) - sizeof(mach_block_t)))         /* format 21 (and our old 19): the hit settings, then the generator block */
#define PAT_RAW_LEN18 (PAT_RAW_LEN21 - (uint32_t)sizeof(gen_block_t))                 /* formats 18 to 20 (upstream LOOM-8 0.10 to 0.12): the hit settings, no generator block */
#define PAT_RAW_LEN_PRE (PAT_RAW_LEN18 - NHIT * (uint32_t)sizeof(hit_t))              /* formats 12 to 17: neither */
#define PAT_RAW_LEN11 (PAT_RAW_LEN_PRE - NSCENE * (uint32_t)sizeof(scene_t) + NSCENE * (uint32_t)sizeof(scene11_t))    /* 11 */
#define PAT_RAW_LEN10 (PAT_RAW_LEN_PRE - NSCENE * (uint32_t)sizeof(scene_t) + NSCENE10 * (uint32_t)sizeof(scene10_t))  /* 10 */
typedef char pat_raw_lens[(PAT_RAW_LEN_PRE == 71332u && PAT_RAW_LEN11 == 71140u && PAT_RAW_LEN10 == 70788u &&
                           PAT_RAW_LEN18 == 71572u && PAT_RAW_LEN21 == 71726u && PAT_RAW_LEN == 72230u &&
                           PAT_RAW_LEN18 == PAT_RAW_LEN_PRE + 240u && PAT_RAW_LEN21 == PAT_RAW_LEN18 + 154u &&
                           PAT_RAW_LEN == PAT_RAW_LEN21 + 504u) ? 1 : -1];   /* (the older layouts as they were released: upstream's 71,572 for 18..20, ours 71,726 for 21, 72,230 for 22) */
enum { PS_BAD, PS_F10, PS_F11, PS_PRE, PS_CUR, PS_F18, PS_F21 };   /* PS_PRE: formats 12 to 17; PS_F18: 18 to 20 (hit settings, no generators);
                                                                   * PS_F21: 21 (the generators, no machine block); PS_CUR: 22 */
int patterns_stream_kind(uint32_t len);               /* which layout a raw length is, PS_BAD for none */
void patterns_upgrade(patterns_t *P, uint32_t len);   /* P holds an older stream's len bytes at its start (decompressed in place):
                                                       * the rest is zeroed (a failed longer attempt may have left garbage there),
                                                       * formats 10 and 11 are migrated to this layout */
void patterns_migrate(patterns_t *P, int fmt);        /* 10 or 11: the scenes spread to their new size, the song moved after them */
/* a project's settings format beside its stream's raw length (project.c project_load, before the settings are read) */
int proj_len_ok(uint32_t fmt, uint32_t raw_len);      /* the length a save of format 19..24 writes: 19, 20 71,572; 21 71,726; 22..24 72,230 (else 0).
                                                       * Test-only (projstream_test pins the lengths); the loader uses
                                                       * proj_ours_old / proj_stream_ok */
int proj_ours_old(uint32_t fmt, uint32_t raw_len);    /* our builds' old format 19 (19 beside 71,726): refused, not converted */
int proj_stream_ok(uint32_t fmt, uint32_t raw_len);   /* a load takes this stream beside these settings: a known layout no
                                                       * longer than the format's own (an older prefix: a torn save; never
                                                       * a generator block or machine block under 19 or 20); formats 10..23
                                                       * (23: 22's stream, its arp-speed locks' values moved: project.c) */
typedef char patterns_size[(sizeof(patterns_t) == 72230u) ? 1 : -1];

void pattern_init(tpat_t *p);         /* empty, 16 steps, scale 1, no groove, note length half a step */
void patterns_init(patterns_t *P);    /* everything empty, scene 1 used with pattern 1 on every track */
void gen_clamp(patterns_t *P);        /* load normalisation of P->gen: a wrong version zeroes it, each record goes through unpack
                                       * and pack (a kit's sound mask and map pass unchanged), a tag 0 record and an EXTENDED record of a sub-kind
                                       * this build reads as none (gen_x_kind: 1, and 7 unless the fugue is live) are zeroed, an
                                       * EXTENDED record with a zero payload becomes its defaults */
int gen_load(const patterns_t *P, int trk, int want, int kit, gen_t *g);   /* gen_unpack of track trk's record; a bad trk or
                                       * version gives the defaults and 0 */
int gen_store(patterns_t *P, int trk, const gen_t *g);   /* pack into track trk's record, ver = GEN_VER; -1 on a bad trk */
/* lanes */
int lane_find(const lane_t *L, int trk, int pat, int param);     /* lane index, -1 */
int lane_alloc(lane_t *L, int trk, int pat, int param);          /* -1 = full */
void lane_clear(lane_t *L, int k);
int lane_count(const lane_t *L);
int step_has_lock(const lane_t *L, int trk, int pat, int step);
void step_clear_locks(lane_t *L, int trk, int pat, int step);
int step_tune(const lane_t *L, int trk, int pat, int step);       /* a drum step's note: semitones, 0 = none */
int step_vel(const lane_t *L, int trk, int pat, int step, int sound);   /* a kit step's sound's own velocity, 0 = none */
/* a kit step's sound (0..10)'s own hit settings, 0 = none (it plays by the step's) */
const hit_t *step_hit(const patterns_t *P, int trk, int pat, int step, int sound);
uint16_t lane_pool_get(const lane_t *L, int trk, int pat);              /* a random pattern's pool mask, 0 none */
int lane_pool_set(lane_t *L, int trk, int pat, uint16_t mask);          /* -1 = no lane free */
void lane_pool_free(lane_t *L, int trk);
extern volatile uint16_t lane_epoch;     /* bumped when a lane is allocated or freed (the ISR's pool cache) */
void pattern_clear_locks(lane_t *L, int trk, int pat);   /* (not the kit tune lane: that is notes) */
void cond_ab(int k, int *a, int *b);  /* COND_AB + k -> A:B */
