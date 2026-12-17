/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 sequencer: runs in the audio interrupt, sample accurate (X0X's shape):
 *
 *     while (n) {
 *         k = seq_until_event(&seq, n);        // samples until the next due event (>= 1)
 *         render k samples;
 *         seq_advance(&seq, k, &sink);         // moves time, fires what is due
 *         n -= k;
 *     }
 *
 * Ten sequenced tracks (1-8, brain, punch), each on its own pattern (the scene's), with its
 * own step counter, length and scale. A cued scene starts at the next bar line (16 sixteenths of the
 * transport) or, cued to the end, when track 1's pattern wraps (or every 16 steps if it is shorter): with the
 * tracks phasing there is no common end, so track 1's pattern is the scene's length. The song counts bars. Time is counted in
 * ticks (PPS a sixteenth) at the tempo, swung and grooved per track.
 *
 * Step components run here: pulse and hold stall the counter, multiply ratchets, velocity fixes,
 * ramps and random move the note along the brain's scale pass by pass, portamento glides, bend writes
 * the track's perf pitch over the step, jump moves the counter, skip (and the condition) decide
 * whether the step fires. Parameter locks: before a step fires, each lane of the pattern sets its
 * value (ramped toward the next lock when the pattern's shape says so) through the sink.
 *
 * Players: the keys reach the engine through seq_key(): arp (clocked here), maestro (the recorded
 * chord, transposed, rolled), hold; the brain shifts routed tracks' notes diatonically (its degree
 * from its keys or its steps; its link track plays its keys in parallel). Punch-in FX are a bit mask
 * per group, from held keys (seq_punch_key, group-wide or aimed at one track) or the punch track's
 * steps; the sequencer runs the ones that change the sequence (mute, stutter, repeat, echo, the fills,
 * octave, chop, ring) and hands the engine the masks for the rest (warble, pan).
 *
 * Clock: internal (BPM) or MIDI clock in (24 ppqn, seq_ext_clock); clock and transport out through
 * the sink. SEQ_CLK_* (the project's byte: 0 and 1 were off and on): internal neither follows nor sends, send sends
 * and ignores a clock in, receive follows one (its own tempo when none comes) and sends none. Everything the main loop changes is a flag or a byte, picked up at the next block. */
#pragma once
#include <stddef.h>                  /* offsetof (gen_neb_fit) */
#include <stdint.h>
#include "pattern.h"
#include "../dsp/synth.h"
#include "constellation.h"
#include "euclid.h"
#include "nebula.h"
#if MOD_FUGUE && FUGUE_LIVE && SONG_LIVE
#define SEQ_FUGUE 1                   /* the fugue machine live (fugue Task 5b): its bar table (seq_t.fug), fugue_glue.c */
#include "fugue.h"
#else
#define SEQ_FUGUE 0
#endif
#if SEQ_FUGUE && MOD_FUGUE_BAKE
#define FUG_BAKE 1                    /* BAKE FUGUE (fugue Task 13): the per-scene bake's recorder takes a mask of voices */
#else
#define FUG_BAKE 0
#endif
#define NTP_ALL NTP                   /* aux tracks use the same parameter array as the instrument tracks */

#define SEQ_FS 44100u
enum { SEQ_CLK_INTERNAL, SEQ_CLK_SEND, SEQ_CLK_RECEIVE, SEQ_NCLK };
/* throws (punch-in FX): twelve, the same in both octaves. White keys 1..7 of an octave: mute, stutter (a
 * two-sixteenth loop), repeat (a four-sixteenth loop), echo (a fading loop), build, floor, jumble (fills); its
 * black keys 1..5: warble (a vibrato; on drums a high-pass too), pan (an auto-pan), octave (drums up, melodic
 * down), chop (short notes), ring (long notes and tails). The bit order is stored in throw steps: keep it. Bits 0..11 = the lower octave (percussive tracks: the kit),
 * 16..27 = the upper
 * (melodic tracks). On the FM-1 the lower octave is keys F3..E4, the upper F4..E5 (F5, F#5, G5 idle). */
#define NPUNCH_FX 32
#define NPUNCH 12
enum { PX_MUTE, PX_STUTTER, PX_REPEAT, PX_ECHO, PX_BUILD, PX_FLOOR, PX_JUMBLE, PX_WARBLE, PX_PAN, PX_OCTAVE,
       PX_CHOP, PX_RING };
#define PX_MEL 16                     /* + PX_* = the melodic octave's bit */
#define PX_VALID(fx) ((fx) >= 0 && (fx) < NPUNCH_FX && ((fx) & 15) < NPUNCH)   /* a real bit: 0..11, 16..27 */
extern const char *const PUNCH_NAME[NPUNCH];          /* "mute", "stutter", ... */
/* a key number 0..26 (F3 = 0) to its punch bit, -1 for the idle keys; and back */
int punch_of_key(int key);
int punch_key_of(int fx);
/* What each effect does here (the engine does warble and pan from the masks):
 *   mute      the group's (or the track's) steps and keys do not sound (mute wins over everything)
 *   stutter   the step playing at the punch-in and the next ones over two sixteenths repeat while held
 *   repeat    the same over a beat (four sixteenths)
 *   echo      stutter's span, its velocity falling to 70 % every pass
 *   build     drums: snares in eighths over the first half of the bar, sixteenths over the second;
 *             synths: the pattern's own notes (every distinct note it holds, sorted) climbing in sixteenths
 *   floor     drums: a kick on every beat and hats in sixteenths; synths: the notes alternating low / high
 *   jumble    drums: a random one of sounds 1..3 on three sixteenths in four; synths: a random pattern note
 *             on three sixteenths in four. The fills replace the track's own steps while held, and
 *             play on the bar's sixteenths whatever the track's scale (an empty synth pattern is silent).
 *   octave    drums an octave up (pitch_semi 12 on the drum call), synths an
 *             octave down (the note)
 *   chop      drums: short_gate on the drum call; synths: the gate is 25 % of the step
 *   ring      drums: long_tail on the drum call; synths: the gate is 200 % of the step
 * The PUNCH track's steps hold an effect as note[0] = 1 + its bit: 1..12 the percussive octave, 17..28 the
 * melodic one (the UI writes the same); a step's length is how long it holds. Live recording writes held
 * punch keys there (seq_punch_key with rec on while playing), per-track ones included. */

/* brain scales (the key's), 12-bit masks in BRAIN_SCALE[] */
enum { BS_MAJOR, BS_MINOR, BS_DORIAN, BS_MIXO, BS_LYDIAN, BS_PHRYGIAN, BS_HARM_MINOR, BS_PENTA, BS_PENTA_MIN,
       BS_CHROMATIC, NBS };
extern const char *const BS_NAME[NBS];
extern const uint16_t BRAIN_SCALE[NBS];
int brain_shift(int note, int key, int scale, int degree, int mode);   /* the note moved `degree` scale steps
                                                                        * (mode: TP_BRAIN 1 diatonic, 2 transpose) */
int scale_step(int note, int key, int scale, int steps);               /* a note `steps` degrees along the scale */
int scale_snap(int note, int key, int scale);                          /* the nearest scale note (ties go down) */

typedef struct {
    void (*note_on)(void *ctx, int trk, int note, int vel, int glide_ms, uint32_t tag);
    void (*note_off)(void *ctx, int trk, uint32_t tag);
    void (*drum)(void *ctx, int trk, int sound, int vel, int pitch_semi, int short_gate, int long_tail);   /* short_gate:
                                                                    * SEQ_SG_* bits */
    void (*lock)(void *ctx, int trk, int param, int val);          /* LOCK_NONE = back to the knob */
    void (*bend)(void *ctx, int trk, int cents);                   /* the bend component, each chunk */
    void (*punch)(void *ctx, uint32_t drum_mask, uint32_t mel_mask);   /* the live FX state changed */
    void (*midi)(void *ctx, uint8_t status, uint8_t d1, uint8_t d2);
    void (*step)(void *ctx, int trk, int step);                    /* UI playheads */
    void (*scene)(void *ctx, int scene);                           /* a scene started */
    void (*metro)(void *ctx, int accent);                          /* a metronome click (accent: the bar) */
    void (*pan)(void *ctx, int trk, int pan);                      /* the arp's stereo: the track's pan offset
                                                                    * -64..63 for its next notes (0 = centre) */
    void (*drum_off)(void *ctx, int trk, int sound);               /* a drum's key / step ends (gated and loop play
                                                                    * modes stop; the engine's drumline_release) */
    void (*ghost)(void *ctx, int trk, int sound, int vel);         /* a muted track's step that would have played (the
                                                                    * scene's mute or a mute throw): each drum sound of it
                                                                    * (sound 0..), or once for a melodic track (sound -1),
                                                                    * at the step's velocity. Nothing sounds: it keys the
                                                                    * master's pump (a silent kick can drive it) */
    int (*voices)(void *ctx, int trk);                             /* the track's voice cap (0 not a synth, 1 mono or
                                                                    * legato): G3 makes room under it on a generator
                                                                    * track. NULL: no limit, G3 off */
    void *ctx;
    void (*bar)(void *ctx);                                        /* a bar line of the scene playing (the song module: a
                                                                    * machine scene's sound staged for it lands, engine.h
                                                                    * eng_stage_sound at_bar). Last: NULL in the tests'
                                                                    * positional sinks */
} seq_sink_t;
#define SEQ_SG_SHORT 1                /* drum short_gate: the chop throw (a short step) */
#define SEQ_SG_GEN 2                  /* a generator's hit (Euclid, Stars): the kit's held pack models play it once
                                       * (drumline.h DL_HIT_GEN) */

#define SEQ_PENDING 16                /* note-offs a track may have waiting */
typedef struct {
    uint32_t off_at;                  /* samples left, Q8 (counted down; due under SEQ_DUE: seq.c) */
    uint32_t tag;
    uint8_t used;
    uint8_t kind;                     /* OFF_NOTE: sink note_off; OFF_PUNCH: clear a punch_seq bit;
                                       * OFF_DRUM: sink drum_off (note = the sound + 1) */
    uint8_t note;                     /* the MIDI note echoed, 0 none */
} seq_off_t;
enum { OFF_NOTE, OFF_PUNCH, OFF_DRUM };

typedef struct {                      /* one track's runtime (interrupt only) */
    uint8_t pos;                      /* the step playing */
    uint8_t started;
    uint8_t grid_h, grid_len;         /* the scale (half-sixteenths a step) and length it last stepped with */
    uint32_t origin_h8;               /* when its step 1 began: half-sixteenths since start, Q8 (the phase) */
    uint8_t stall;                    /* pulse / hold: steps it still covers (the playhead goes on, in time) */
    uint8_t ratchet, ratchets;        /* multiply: hits done, hits wanted */
    uint8_t flam_gap;                 /* flam: 32nds of a step to the step's own hit after the grace (0 none) */
    uint16_t pass;                    /* passes of the pattern since start (conditions, skips, ramps) */
    /* random (PL_RAND), interrupt only: the phrase seeds, re-rolled at a generator cycle's wrap, and the
     * pool lane's cache (pattern.h LANE_POOL) */
    uint32_t st_seed_pit, st_seed_rh;
    uint16_t st_cycle, st_pool_epoch;
    uint8_t st_cyc, st_step, st_pool_lane;   /* the generator step, the step firing (ratchets reuse it), cached lane */
    uint8_t st_cover, st_last_note, st_last_vel;   /* a pulse's covered steps repeat the note that fired */
    uint32_t st_last_len;
    uint32_t to_next;                 /* samples to the next step, Q8 */
    uint32_t step_q8;                 /* the current step's length (ratchets, bends) */
    uint32_t rng;
    int16_t ramp_deg;                 /* ramp / random: the degree offset this pass */
    uint8_t bend_shape, bend_on;
    uint32_t bend_t, bend_len;        /* samples into the bend, its length */
    seq_off_t off[SEQ_PENDING];
    uint16_t off_mask;                /* bit i: off[i].used (the scans skip a track with none) */
    uint16_t off_ahead;               /* bit i: off[i] filled since the block's seq_advance(0): under the look-ahead, a note
                                       * whose on is still queued (G3 on the live key path leaves it: seq.c gen_make_room) */
    uint8_t last_note[SN];            /* the notes sounding (step mode: one step at a time) */
    uint8_t act[NSC];                 /* the step's components in force: act[SC_x] = value + 1, 0 = absent */
    uint8_t loop_on;                  /* a punch loop runs: steps loop_from .. loop_from + loop_span - 1 */
    uint8_t loop_from, loop_span;
    uint16_t loop_pass, loop_grid_pass;   /* at the punch-in: the pass count, and the grid's pass (loop_release) */
    uint16_t echo_gain;               /* the loop's velocity, Q8 (echo: x 0.7 a pass) */
    uint8_t stall_kind;               /* SC_PULSE or SC_HOLD while stall > 0 */
    uint8_t stall_p;                  /* the trick's step (a pulse plays it again) */
    uint8_t jump_to;                  /* the jump component's next step, 0xFF none */
    uint8_t start_at;                 /* the first step after a start from a page (seq_start_at): step + 1, 0 none */
    uint8_t eu_p0;                    /* the step its step 1 was (a start from a page), 0xFF the loop's first: Euclid's phase (G7) */
    volatile uint8_t bq_go, bq_f, bq_e;   /* a bar jump / loop queued for the next bar line: go to step bq_go (0xFF none), the loop bq_f .. bq_e (0 = all) */
    uint8_t nlast;                    /* notes in last_note[] */
    uint8_t last_step;                /* the step last_note[] came from */
    uint8_t last_vel, last_glide;     /* for retriggers (ratchets) */
    uint8_t ext_ticks;                /* external clock: ticks into this step */
    uint8_t fill_on;                  /* a punch fill runs: the pattern's steps are silent */
    uint8_t fill_i;                   /* the fill's note counter */
    uint8_t fill_kind;                /* 1 build, 2 floor, 3 jumble: the counter restarts when it changes */
    uint8_t nfill;                    /* synth fills: the pattern's distinct notes, sorted */
    uint8_t fill_notes[16];
    uint8_t skip_note[SN];            /* notes live recording put on step skip_pos just before it plays (the key already sounded them):
                                       * that step does not sound them again */
    uint16_t skip_kit;                /* a kit's sounds (bit k: sound k + 1), the same */
    uint8_t skip_pos;                 /* the step the skips are for, 0xFF none */
    uint8_t bend_last_set;
    int16_t bend_last;                /* cents last sent */
    int16_t bend_amp;                 /* random 2: the amplitude rolled */
    uint32_t sub_to_next;             /* ratchets: samples to the next hit, Q8 (NEVER none) */
    uint32_t age;                     /* samples since the step fired, Q8 (live record quantise) */
    int32_t off_q8;                   /* the current step's timing offset (groove, nudge), Q8 */
} seq_trk_t;

/* a kit sound's tricks as it plays (seq.c kit_step): each sound of a kit its own ratchets or flam, its pulse or hold, its
 * velocity trick (the sounds without hit settings of their own share the step's, rolled once for them all) */
typedef struct {
    uint32_t sub;                     /* samples to its next ratchet (or the flam's own hit), Q8 */
    uint8_t n, i;                     /* ratchets: hits wanted (1 none), done */
    uint8_t flam;                     /* flam: 32nds of a step from the grace to its own hit (0 none) */
    uint8_t velk;                     /* its velocity trick's value + 1 (0 none) */
    uint8_t stall, kind;              /* pulse / hold: steps it still covers, SC_PULSE or SC_HOLD */
    uint8_t svel, sp;                 /* a pulse's repeats: the hit's velocity (0 a silent one), the trick's step */
} kit_rt_t;                           /* 12 bytes */

typedef struct {
    uint8_t gen, applied;             /* lane runtime: the value last applied (LOCK_NONE = none) */
    uint8_t from, to;                 /* the ramp across this step (shape) */
    uint8_t ramp;                     /* ramping toward `to` */
    uint8_t trk;                      /* whose value is applied: a cleared lane is released through them */
    uint16_t param;
    uint32_t age, len, hold;          /* samples into the gap, its length, the part held flat before the ramp */
} lane_rt_t;
#define SEQ_NPLK 9                    /* the players' knobs a lock reaches: TP_P1..TP_AP4 and TP_RUP (seq.c plk_slot) */

typedef struct {                      /* a player (per track; the arp's clock runs here) */
    uint8_t held[16], nheld;          /* the keys down, in order */
    uint8_t latched;                  /* hold: notes stay */
    uint8_t arp_oct, arp_dir;
    uint32_t arp_i;                   /* the arp's position in its cycle */
    uint8_t arp_note;                 /* sounding arp note, 0 none */
    uint8_t arp_vel;                  /* the last key's velocity: the arp's */
    uint8_t arp_side;                 /* stereo: the side of the next note */
    int8_t pan_sent;                  /* the pan last sent through the sink */
    uint32_t arp_to_next, arp_to_off; /* Q8 */
    uint8_t chord[SN * 2], nchord;    /* maestro: the recorded chord (up to 8 notes) */
    uint8_t maestro_root;             /* the key playing it, 0 none */
    uint8_t roll_i; uint32_t roll_to_next;
    uint8_t sounding[16], nsounding;  /* notes the player holds on the engine (for their offs) */
    uint32_t phys[4];                 /* the keys physically down (bit note) */
    uint8_t nphys;
    uint8_t roll[SN * 2], nroll;      /* maestro: the strum in its order */
    uint8_t roll_vel;
    uint8_t arp_wait;                 /* the first arp note waits for the grid */
    uint32_t arp_since;               /* samples Q8 since its last note (NEVER: none since a start, a stop, a player
                                       * change), advanced with the other counters: arp_sched's "played since the line" */
    uint32_t arp_lag;                 /* a note arp_sched let fire this far past its line: its successor is on the line's
                                       * next one (arp_fire), so the delay does not carry into the phase */
    uint16_t drums_down;              /* a drum track: bit sound = its key is down (released through drum_off) */
    uint8_t type_seen, latch_seen;    /* TP_PLAYER and TP_P4 last seen: a change lets the old player's notes go */
    uint8_t sp_seen;                  /* the arp's SPEED in force last seen (pl_par): a knob's turn reschedules it */
    uint8_t sp_note;                  /* the SPEED its last note played at (sm B5 fix 5: the same-speed floor's) */
    uint8_t quiet;                    /* the last key came in over MIDI: what the player plays from it is not sent */
    uint8_t sq[SN], nsq;              /* arp: the step's notes, held with the keys for the step's length */
    uint32_t sq_to_off;               /* Q8, NEVER none */
    uint8_t sroll[SN * 2], nsroll;    /* strum: a step's chord in its order, rolled */
    uint8_t sroll_i, sroll_vel;
    uint32_t sroll_to_next, sroll_left;   /* Q8: to the next note; to the chord's end (each note's off) */
    uint32_t sroll_tag;               /* TAG_STEP | the step's: a note's tag adds its index */
    uint32_t sent[4];                 /* the MIDI notes on out on the track's channel (bit note): their offs follow
                                       * them, MIDI OUT turned off meanwhile or not */
} player_t;

/* ---- generators: the STARS player (constellation.h). One tick train per track, caught up in seq_advance and not
 * in seq_until_event, so a generator splits no render block (seq.c gens_*). ---- */
#define GEN_TICKS 24                  /* 96 PPQN: ticks a sixteenth */
#define GEN_NONE 0x7FFFFFFF           /* a cursor with no tick to wait for */
#ifndef GEN_Q_MAX
#define GEN_Q_MAX 128                 /* look-ahead queue entries the generators may add per block, all tracks together (a proposal:
                                       * G4, Task 61, measures engine_lookahead_most/lost; measured on the unit) */
#endif
#define GEN_CAP 20                    /* ticks one track fires per seq_advance call; the rest is carried */
#ifndef GEN_NOTE_MAX
#define GEN_NOTE_MAX 6                /* generator notes (a kit hit counts one) the block may start, all tracks together: the CPU guard of
                                       * addendum 3.2, besides GEN_Q_MAX. [MEASURED-LATER: G4 and device profiling; the formula gives 5 at
                                       * 320 MHz and 6 at 360 MHz for 8 points of headroom; the owner chose 6 on 2026-10-26] */
#endif
#define GEN_ENG_WORDS 32              /* 32-bit words of engine state a track keeps for NEBULA, TURING and GRIDS (shared with Stars' state and configuration) */
#if MOD_FUGUE
#define GEN_ENG_N 8                   /* the engines the sequencer runs: STARS, NEBULA, TURING, GRIDS, BASS, CHORDS, GROOVE, FUGUE (index = player - PL_STARS) */
#else
#define GEN_ENG_N 7                   /* the engines the sequencer runs: STARS, NEBULA, TURING, GRIDS, BASS, CHORDS, GROOVE (index = player - PL_STARS) */
#endif
typedef struct {                      /* one track's tick cursor (interrupt only) */
    int32_t next;                     /* Q8 samples to the cursor's tick, signed: a late tick keeps its lateness */
    uint32_t s;                       /* the cursor's sixteenth (step_tick numbering: the first sixteenth is 0) */
    int16_t v0, v1;                   /* the groove of sixteenth s and of s + 1: the tick offset x the amount (1/99 tick) */
    uint8_t k;                        /* tick 0..23 */
    uint8_t pad[3];
} gtrk_t;
/* STARS' pair: the members of gen_stars_t and of gen_rt_t's anonymous struct, from one list (C has no anonymous member of a
 * named struct type), so the named type measures what the union holds */
#define GEN_QN 6                      /* crossings a STARS track's quantize queue holds (the QUANT delay: seq.c gen_stars_tick) */
/* cfg: compiled from the track's record by gen_sync. q: the crossings waiting for their due tick (song position, low 16 bits),
 * a FIFO of q_n entries from q_r; kit_snd is the kit's sound (a synth track: unused) */
#define GEN_STARS_MEMBERS                                                                  \
    con_state_t st;                                                                        \
    con_cfg_t cfg;                                                                         \
    struct { uint16_t due; uint8_t star, pitch, vel, kit_snd; } q[GEN_QN];                 \
    uint8_t q_n, q_r;
typedef struct {
    GEN_STARS_MEMBERS
} gen_stars_t;
/* NEBULA's part (the Nebula round, Task 7), from one list as Stars': its state (A, the fire ages, nofl), its compiled cfg and the
 * drone (Task 10, seq.c gen_neb_drone): compiled with the cfg, dr_note its notes (voice v in bits 8v..8v+7, low to high; 0
 * past dr_n), dr_vel the record's level (the velocity; 0: off), dr_n the voices, dr_pulse the record's pulse (0 off, 1..5: a
 * re-attack every 24 << (5 - dr_pulse) ticks), dr_sig the record's other drone fields (chord, degree, inversion, octave: an edit
 * of them or of the level wakes a hush); played, dr_on bit v voice v sounds, dr_pend bit v its strike was refused and waits,
 * bit 7 the panic's hush (nothing strikes until a start, a player change or a drone edit). It ends before Stars' q
 * (gen_neb_fit): Nebula uses q, q_n and q_r of Stars' layout, one queue shared by position (seq.c gen_q_due) */
#define DR_HUSH 0x80u
#define GEN_NEB_MEMBERS                                                                    \
    neb_state_t nst;                                                                       \
    neb_cfg_t ncfg;                                                                        \
    uint32_t dr_note;                                                                      \
    uint8_t dr_on, dr_pend, dr_vel, dr_n, dr_pulse;                                        \
    uint16_t dr_sig;
typedef struct {
    GEN_NEB_MEMBERS
} gen_neb_t;
#if MOD_SONG && SONG_LIVE             /* (the song machine's players' words: held back, none; Task 11 re-review) */
/* GROOVE's words (song machine Task 10, seq.c grv_*): the bar sg_groove_bar built at its first step (K and S first), the
 * phrase's family, and the parameters compiled from the record (a machine scene's over it) */
#define GRV_NHIT 48                   /* song.h SG_NHIT */
typedef struct {
    uint16_t hit[GRV_NHIT];           /* step | lane << 4 | vel << 7 | (roll strokes - 1, 0 none) << 14 */
    uint32_t bar;                     /* the player's bar (from the scene's line) hit[] holds; GRV_NONE none */
    uint32_t ph;                      /* the phrase fam is that of; GRV_NONE none */
    uint16_t seed;                    /* compiled: the seed in force (the ornaments') */
    uint16_t sseed;                   /* compiled: the scene's seed (a machine scene's track 1's; else seed): the family's,
                                       * the sections' */
    uint8_t n;                        /* hits in hit[] */
    uint8_t fam, kind;                /* the phrase's family (0-based), the bar's kind (SB_*) */
    uint8_t sty, pin, ent, fill, crash;   /* compiled: style, pin (0 auto), entropy, fill every (bars), crash on */
    uint8_t tps;                      /* compiled: ticks a player step (48, 24, 12: 1/2x, 1x, 2x) */
    uint8_t cr;                       /* a crash on this bar's step 1 */
    uint8_t step, nextk;              /* the step started last; the offset in it the next stroke is due at (0: none) */
    uint8_t ksn;                      /* K and S sounds on the next step: the budget room a later hit leaves them */
    uint8_t scn;                      /* the scene the bar was built in, + 1 */
    uint8_t fq2;                      /* compiled: the family's speed (x4: mach_speed_q2; a machine scene's track 1's) */
    uint8_t sw;                       /* the bar's family's swing on an odd step, in the player's ticks (grv_bar) */
    uint8_t sent;                     /* compiled: the sections' and family's entropy (a machine scene's track 1's; else ent) */
} gen_grv_t;
/* BASS's words (song machine Task 11, seq.c bas_*): the bar sg_bass_bar built at its first step (by step: one note at most), the
 * phrase's progression and its conductor words (compiled once a change: seq.c bas_prog), the parameters compiled from the record
 * (a machine scene's over it) */
#define BAS_NPROG 4                   /* song.h SG_NPROG */
typedef struct {
    uint8_t note[16];                 /* the bar's note on step s, 0 none */
    uint8_t meta[16];                 /* its length in player steps (1..16) | velocity class << 5 (0 72, 1 92, 2 112) | a tie
                                       * (it slides into the next) << 7 */
    uint32_t cw[BAS_NPROG];           /* the progression's chords as the conductor's words (sg_chord_word) */
    uint8_t prd[BAS_NPROG], prq[BAS_NPROG], prb[BAS_NPROG];   /* its chords: root degree, quality, bars (song.h sg_chord_t) */
    uint32_t bar;                     /* the player's bar (from the scene's line) note[] holds; BAS_NONE none */
    uint32_t ph;                      /* the phrase the progression is of; BAS_NONE none */
    uint32_t pk;                      /* what else it was drawn for: phrase length, key, scale, scene, compile count */
    uint16_t seed, sseed;             /* compiled: the seed in force (the line's), the scene's (track 1's: family, sections) */
    uint16_t pseed;                   /* the phrase's seed (sg_phrase_seed: the section's) */
    uint8_t sty, pin, ent, fq2, tps;  /* compiled: style, pin (0 auto), entropy, the family's speed (x4), ticks a player step */
    uint8_t dens, anch, intv, octs, boct, len;   /* compiled: S7's knobs, the register (OCTAVE: its window's octave, 0 = the
                                       * sounding roots E1..D#2), the progression's bars (1, 2, 4) */
    uint8_t sent;                     /* compiled: the sections' and family's entropy (a machine scene's track 1's; else ent) */
    uint8_t np, fam, tpl;             /* the progression's chords, the phrase's family, its bass template (-1: 255) */
    uint8_t scn;                      /* the scene the caches are of, + 1 */
    uint8_t hci;                      /* the harmony hook: the chord set last + 1, 0 none */
    uint8_t step, nk;                 /* the step started last; the offset in it its note is due at (its swing; 0 at the start) */
    uint8_t sw;                       /* the family's swing on an odd step, in the player's ticks */
    uint8_t tg;                       /* the tag's low bit, alternating: a tie's note outlives the next one's start */
    uint8_t gen;                      /* compile count (pk) */
    uint8_t ok;                       /* BAS_OK: the parameters are loaded (the hook may run before the engine is built) */
} gen_bas_t;
/* CHORDS' words (song machine Task 12, seq.c chd_*; spec S8): the bar's plan (its onsets and lengths: the style's stab mask
 * through Hold Density, built once a bar), the voicing sounding (sg_voicing of the conductor's chord: once a change), the
 * phrase's seed, the parameters compiled from the record (a machine scene's over it) */
#define CHD_NV 4                      /* voices, at most (a chord word's notes) */
typedef struct {
    uint32_t bar;                     /* the player's bar (from the scene's line) the plan is of; CHD_NONE none */
    uint32_t ph;                      /* the phrase pseed is of; CHD_NONE none */
    uint32_t cc;                      /* the conductor's chord (brain_chord) the voicing is of, 0 none */
    uint32_t cq;                      /* and its quality byte (brain_q) */
    uint32_t vw;                      /* the voicing sounding (its notes ascending, packed as a chord word), 0 none */
    uint32_t vr;                      /* the bar's variation draws (sg_rng of the loop: velocity, length, gate, the notes'
                                       * probabilities, per note per hit) */
    uint32_t tx;                      /* the change the transition was decided for (chd_next's id), 0 none */
    uint32_t tx_at;                   /* the song position that change is due at (the transition ends there whatever) */
    uint16_t on;                      /* the plan: an onset on step s (bit s) */
    uint8_t len[16];                  /* its length in player steps (1..16); bit 7: it ties into the next bar */
    uint16_t seed, sseed, pseed;      /* compiled: the seed in force, the scene's (track 1's: sections); the phrase's */
    uint8_t sty, ent, sent, tps, fq2; /* compiled: style, entropy, the sections' entropy, ticks a player step, track 1's speed */
    uint8_t chg, hold, cplx, play, oct, vel, vvar, lvar, gvar;   /* compiled: S8's knobs (cplx: 1..100, the style's for 0) */
    uint8_t pr[CHD_NV];               /* compiled: each voice's probability 0..100 */
    uint8_t mask;                     /* the phrase's stab rhythm: the style's first or second (0, 1) */
    uint8_t scn;                      /* the scene the caches are of, + 1 */
    uint8_t held;                     /* bit v: voice v is held (it sounded, with no timed end: a tie, a transition) */
    uint8_t want;                     /* bit v: voice v is meant to ring held (struck as a tie; muted or refused: not held) */
    uint8_t tie;                      /* the held notes tie into the next bar */
    uint8_t kst;                      /* the step of this bar a continued tie ends at (0xFF none) */
    uint8_t tr;                       /* a transition chord sounds (until the change) */
    uint8_t rv;                       /* a knob of the voicing was turned: voiced again at the next onset (review I5) */
    uint8_t mq;                       /* the track was silent (muted, a fill) at the last step: heard again, `want` sounds */
    uint8_t vroot;                    /* the voicing's root pitch class + 1 (a parallel voicing's step), 0 none */
    uint8_t vinv;                     /* its inversion: its lowest voice's place in the chord word */
    uint16_t vsig;                    /* its chord's quality (seq.c chd_sig): a parallel shape moves as it is only to the same */
    uint8_t rp;                       /* bit v: voice v waits a tick for the block's note budget (review I2) */
    uint8_t rt;                       /* the ticks they waited (2: they go, refused or not) */
    uint8_t pn[CHD_NV], pv[CHD_NV];   /* its note and velocity */
    uint16_t pg[CHD_NV];              /* its gate in ticks (0 held) */
    uint32_t tw;                      /* the transition chord's word while one sounds (the arp lead follows it), 0 none */
    uint8_t ok;                       /* CHD_OK: the parameters are loaded */
} gen_chd_t;
/* the melodic lead's words (song machine Task 16b; spec S17, seq.c mel_*): the arp lead of a machine scene whose role is
 * MOTIF, RIFF or 303 plays the bar sg_lead_bar built (once a bar, again when the conductor's chord changes in it). The arp
 * is no engine: these words of its track's engine union are its own while it plays (ok, and the keys below, say so) */
typedef struct {
    uint8_t note[16];                 /* the bar's note on player step s, 0 none */
    uint8_t len[16];                  /* its length in steps (1..16) | it slides into the next (128) */
    uint8_t vel[16];
    uint32_t bar;                     /* the player's bar (from the scene's line) + 1 the notes are of, 0 none */
    uint32_t cw;                      /* the chord word they were built on */
    uint8_t scn;                      /* the scene, + 1 */
    uint8_t slide;                    /* the note sounding slides into the next */
    uint8_t ok;                       /* MEL_OK */
} gen_mel_t;
#endif
#if SEQ_FUGUE
/* a fugue voice's words (fugue Task 5b, seq.c fug_*): it plays its voice (track & 3) of the shared bar table (seq_t.fug);
 * its notes have timed ends (a note to the bar's end a sixteenth past it, until the next bar's tie moves its end) */
typedef struct {
    uint8_t on;                       /* the pitch it sounds (as the table wrote it), 0 none */
    uint8_t vel;                      /* compiled: the record's velocity */
} gen_fug_t;
#endif
#if SEQ_FUGUE
/* The fugue's shared state (fugue Task 5b; app/seq/fugue_glue.c builds it, the interrupt only: the main loop never writes
 * it). One score for the scene (fg_score_t: the precompute, the carry, every scratch array) and a bar table of three
 * slots (bar b in tab[b % 3]; fugue T6b, R4a: the two-bar pipeline): while bar b sounds, bar b + 1 is built and bar b + 2
 * is being built, in slices, one a sixteenth (fug_ensure, from gens_boundary), and each voice's track plays its row of
 * the slot of the bar it is in (seq.c fug_call). A slot is valid for one bar of the song (tb: its position + 1) and the
 * scene (tsc) it was built in; its stamps, fugue bar and tracks say what it was built from (fugue_glue.c checks them
 * against the parameters every sixteenth). Fugue T6 fix 1: a second lane (ln[1], its score and the slot FUG_NSLOT)
 * builds the bar a cued scene begins with, so the playing scene's slots and score stay whole until the cue lands (a
 * cancelled cue costs nothing); at the cue's line it is moved into lane 0 and the bar's slot (fugue_glue.c fug_land). */
#define FUG_NSLOT 3                   /* the slots (bar b in tab[b % FUG_NSLOT]; tab[FUG_NSLOT]: the cue lane's bar) */
typedef struct {                      /* a build lane: its score and the build in progress */
    fg_score_t sc;                    /* the score (sc.stamp: the score stamp it holds; sk: how far) */
    fg_par_t par;                     /* the parameters the build in progress reads (latched at its start) */
    uint32_t bb;                      /* the song bar + 1 being built, 0 none */
    uint16_t fb;                      /* the fugue's bar being built (from bar0, or l0) */
    uint16_t bs0, bs1;                /* the build's score and bar stamps (fg_stamp 0, 1) */
    uint8_t k;                        /* the build's next bar step (fugue.h fg_bar_step) */
    uint8_t sk;                       /* the score's next step (fg_score_step; FG_SC_STEPS: whole, for sc.stamp) */
    uint8_t stale;                    /* the build in progress makes a new score */
    uint8_t bsc;                      /* the scene the build in progress is of */
    uint8_t vm;                       /* the tracks of the build in progress */
    uint8_t wk;                       /* T7 fix 1: the form's walk took a slice and the lane is behind since: a late line
                                       * holds (fugue_glue.c fug_ensure). Lane 0: cleared once both bars ahead are built.
                                       * Lane 1 (T7d): cleared when a build begins (fug_begin) and when it lands, its wk
                                       * going into lane 0 with the build (fug_land) */
    uint8_t rs;                       /* Task 12 (lane 1): the build is the scene playing's fugue bar 0 again (a restart:
                                       * NEW THEME, the song's next slot the same scene), landed only at a restart's line */
} fug_ln_t;
typedef struct {
    fug_ln_t ln[2];                   /* lane 0: the scene playing's bars (slot b % 3); lane 1: a cued scene's first
                                       * (slot FUG_NSLOT) */
    fg_bar_t tab[FUG_NSLOT + 1];
    uint32_t tb[FUG_NSLOT + 1];       /* the song bar (sixteenth / 16) + 1 each slot holds, 0 none */
    uint32_t bar0;                    /* compose: the song bar of the fugue's bar 0 (the line where the voice set last became
                                       * non-empty) */
    uint32_t l0;                      /* a machine scene's: the song bar of its first whole bar (seq.c scene_read; T5b fix
                                       * 1: sc_bar 0 is a part bar when the scene began off a line) */
    uint16_t ts0[FUG_NSLOT + 1], ts1[FUG_NSLOT + 1], tfb[FUG_NSLOT + 1];   /* each slot's stamps and fugue bar */
    uint16_t late;                    /* fug_late: the bar lines that found their bar's build unfinished (finished there, or
                                       * held: Task 7, hold) */
    uint8_t tsc[FUG_NSLOT + 1];       /* the scene each slot is of */
    uint8_t tvm[FUG_NSLOT + 1];       /* each slot's tracks (bit t: track t plays voice t & 3 from it) */
    uint8_t coll;                     /* the tracks refused for a collision (a lower track holds their voice), as last read:
                                       * each refusal counted once, when it begins (gen_disp) */
    uint8_t nofg;                     /* compose: no fugue voice in the bars before (bar0 is set again when one comes) */
    uint8_t lsc;                      /* the scene playing at the last bar line (T6c: a scene changed at a line; T6d, F1: a
                                       * SCENE_NOW mid-bar counts at the line after it) */
    uint16_t ls0;                     /* ... and its score stamp (fg_stamp 0) */
    uint8_t hold;                     /* Task 7: this bar's build was not ready at its line (the form's walk, after a jump,
                                       * not done; T7 fix 1: or done, but it took the build's window): the voices hold
                                       * the notes they sound until the next line */
    uint8_t tcl[FUG_NSLOT + 1][4];    /* each slot's carry out (fix 1: the carry into bar B is bar B - 1's slot's): each
                                       * voice's pitch at the bar's end ... */
    int8_t tco[FUG_NSLOT + 1][4];     /* ... and its obligation */
    uint8_t tpos[FUG_NSLOT + 1][3];   /* each slot's bar in its section and the section's bars (Task 6: the view's), and
                                       * the key and scale it was built in (key | scale << 4; fix 1: the hook's and the
                                       * view's chord) */
    uint32_t hp, hw;                  /* the harmony hook (fugue_glue.c fug_harmony): the half-bar + 1 whose chord it set
                                       * last (0 none), and that word */
} fug_t;
_Static_assert(NBS <= 16, "a slot's scale fits its tpos nibble");
#endif
typedef struct {                      /* one track's engine (interrupt only) */
    union {                           /* the state of the player that runs: STARS' pair, or the other engines' words (an anonymous union) */
#if MOD_SONG && SONG_LIVE
        gen_grv_t grv;                /* GROOVE */
        gen_bas_t bas;                /* BASS */
        gen_chd_t chd;                /* CHORDS */
        gen_mel_t mel;                /* the melodic lead (an arp lead: no engine) */
#endif
#if SEQ_FUGUE
        gen_fug_t fug;                /* FUGUE (its voice; the table is seq_t.fug's) */
#endif
        struct {
            GEN_STARS_MEMBERS
        };
        struct {                      /* NEBULA: its part, then Stars' q, q_n, q_r (above) by position */
            GEN_NEB_MEMBERS
        };
        uint32_t eng[GEN_ENG_WORDS];  /* TURING, GRIDS: their pure engines' state and compiled parameters */
        struct {                      /* EUCLID (G7): compiled when the record or the loop window changes (seq.c gen_eu_sync) */
            eu64_t eu_m[GEN_NEU];     /* the cells where generator i sounds over the window (euclid_combine_tiled) */
            uint8_t eu_f, eu_e;       /* the loop window [eu_f, eu_e) they were compiled for */
            uint8_t eu_repl;          /* the steps are silent: REPLACE with a generator on */
            uint8_t eu_pad;
            uint8_t eu_note[GEN_NEU]; /* each generator's note (gen_note_use: a kit's sound 1..11; a synth's, 0 = none) */
            uint8_t eu_vel[GEN_NEU];
            /* the same-pitch rule (G7 OVERLAY), decided on what sounded: on song cell eu_sq the steps sounded eu_sp[0..eu_sn)
             * (a kit: the sounds of eu_sk), on song cell eu_gq Euclid sounded eu_gp[0..eu_gn) (a kit: eu_gk). The cells are
             * counted from the track's step 1 (EU_NOQ: none) */
            uint32_t eu_sq, eu_gq;
            uint16_t eu_sk, eu_gk;
            uint8_t eu_sp[SN], eu_gp[GEN_NEU];
            uint8_t eu_sn, eu_gn;
        };
    };
    uint32_t sig;                     /* what cfg (or the engine's parameters) was compiled from */
    uint32_t acc;                     /* TURING: ticks served since the last reset (24 a sixteenth): a call is due when acc % tps == 0 */
    uint32_t rng;                     /* TURING, GRIDS: genrng.h state */
    uint16_t kmask;                   /* a kit: the sounds that may fire (bit k = sound k + 1) */
    uint8_t kmap;                     /* a kit: 0 height, 1 star */
    uint8_t prob;                     /* note probability 0..100 */
    uint16_t sus_on;                  /* bit star (0..15): a held (gate 100) note sounds */
    uint8_t hold_n;                   /* notes an engine holds in its own list: nonzero asks for the mute release */
    uint8_t ready;                    /* the state and the parameters are valid */
    uint8_t kit;                      /* the track was a kit when the parameters were compiled */
    uint8_t pl;                       /* the player (PL_EUCLID .. PL_GRIDS: euclid, stars, nebula, turing, grids) the state belongs to; 0 before the first sync */
    uint8_t fire_now;                 /* the next tick makes one engine call off the division grid (a PRESET restart) */
} gen_rt_t;
#define EU_NOQ 0x80000000u           /* no song cell recorded */
typedef char gen_eu_fits[(sizeof(eu64_t) * GEN_NEU + 4u + 2u * GEN_NEU + 12u + SN + GEN_NEU + 2u <= GEN_ENG_WORDS * 4u) ? 1 : -1];   /* 66 of 128 B */
typedef char gen_eng_fits[(sizeof(con_state_t) + sizeof(con_cfg_t) <= GEN_ENG_WORDS * 4u) ? 1 : -1];
#if MOD_SONG && SONG_LIVE
typedef char gen_grv_fits[(sizeof(gen_grv_t) <= GEN_ENG_WORDS * 4u) ? 1 : -1];   /* 124 of 128 B */
typedef char gen_bas_fits[(sizeof(gen_bas_t) == 104u && sizeof(gen_bas_t) <= GEN_ENG_WORDS * 4u) ? 1 : -1];   /* 104 of 128 B */
typedef char gen_chd_fits[(sizeof(gen_chd_t) <= GEN_ENG_WORDS * 4u) ? 1 : -1];
typedef char gen_mel_fits[(sizeof(gen_mel_t) <= GEN_ENG_WORDS * 4u) ? 1 : -1];
#endif
/* the 32-bit target only: on the 64-bit host cfg's pointer is 8 B and the union may grow, which is harmless. At 16 stars
 * con_state_t 36 B + con_cfg_t 52 B + the quantize queue 38 B = 126 of 128 B */
typedef char gen_stars_fit[(sizeof(void *) != 4u || sizeof(gen_stars_t) <= GEN_ENG_WORDS * 4u) ? 1 : -1];
/* Nebula's part ends at or before Stars' q (87 of 88 B on the target, 88 with its padding): the queue is shared by position */
typedef char gen_neb_fit[(sizeof(void *) != 4u || sizeof(gen_neb_t) <= offsetof(gen_stars_t, q)) ? 1 : -1];

#define GEN_RECENT 6
typedef struct { uint8_t note, vk; } gen_rc_t;   /* the stored entry: vk = vel (1..127) | kit << 7; 0 = empty */
typedef struct { uint8_t trk, note, vel, kit; } gen_recent_t;   /* what seq_gen_recent returns: kit 1 = note is a drum sound index */

typedef struct {
    patterns_t *P;                    /* the project's patterns, lanes, scenes, song */
    uint8_t (*par)[NTP_ALL];          /* each track's parameters (NALLTRK of them): TP_PLAYER.., TP_BRAIN, mutes */
    volatile uint8_t playing;
    volatile uint8_t scene;           /* the scene playing */
    volatile uint8_t cue;             /* the scene cued, 0xFF none */
    volatile uint8_t cue_end;         /* it waits for track 1's pattern to end, not the next bar line */
    volatile uint8_t song_on;         /* the song decides the scenes */
    volatile uint8_t song_pos, song_rep;
    volatile uint8_t ppat[NSEQT];     /* each track's pattern (the scene's, or cued per track) */
    volatile uint16_t mute;           /* bit t */
    volatile uint8_t ext, clock, send_notes;   /* clock: SEQ_CLK_* */
    volatile uint8_t metronome;       /* 0 off, 1 while recording, 2 on */
    volatile uint8_t rec;             /* live recording: the keys write steps */
    volatile uint8_t rec_wait;        /* seq_rec(2): the transport waits for the first key, which lands on step 1 */
    volatile uint8_t count_in;        /* bars of count-in left before rec */
    volatile uint8_t groove_type;     /* the project's groove GR_* (the UI / engine writes); each pattern's
                                       * signed `groove` is its amount */
    float bpm, ext_bpm;
    /* the brain */
    volatile uint8_t brain_key, brain_scale, brain_deg;
    volatile uint8_t brain_src;       /* 0 off, 1..8 = track t + 1 FOLLOW: its notes set the chords (it follows nothing):
                                       * its steps' notes, its keys, and a live player's notes (muted too); a player with a
                                       * harmony hook (seq.c gen_eng_t) sets the chords itself, before any track's tick */
    volatile uint8_t brain_link;      /* 0 off, 1..8 = instrument track t + 1 played from the brain's keys too */
    volatile uint16_t brain_route;    /* bit t = track t follows */
    uint32_t brain_phys[4];           /* the brain's keys down (bit note): the lowest is the chord's root */
    volatile uint32_t brain_chord;    /* the active chord: up to SN (4) MIDI notes in its bytes, ascending, 0 = none.
                                       * One aligned word, so the interrupt reads it whole (see pattern.h) */
#if MOD_SONG && SONG_LIVE
    uint8_t brain_q;                  /* the chord's quality (style.h SQ_*) + 1 when a player's progression set it (seq.c
                                       * brain_set_prog: the Bass's; its word's lowest note is the root), 0 any other source:
                                       * the Chords player colours it itself (song machine Task 12) */
    uint8_t fol_span;                 /* a machine scene's FOLLOW steps (a baked Bass): the span (the track's bar at its scene
                                       * speed, from the scene's line) whose first note set the chord, + 1 mod 255; 0 none yet
                                       * (seq.c fol_keeps: the span's other notes keep it, as the live Bass's chord; Task 14) */
#endif
    /* punch-in */
    uint32_t punch_keys;              /* bits NPUNCH_FX: held keys (set from the key ring, in the interrupt) */
    uint8_t punch_tgt[NPUNCH_FX];     /* each held key's target: 0xFF = its octave's group, else one track */
    uint32_t punch_seq;               /* from the punch track's steps */
    /* runtime */
    seq_trk_t t[NSEQT];
    kit_rt_t krt[NTRK][NDRUM];        /* the kit tracks' sounds' tricks (seq.c kit_step) */
    uint16_t ksub[NTRK];              /* bit i: sound i of track t has ratchets to come (krt[t][i].sub) */
    lane_rt_t lrt[NLANE];
    player_t player[NTRK];
    uint8_t plk[NTRK][SEQ_NPLK];      /* the players' knobs a lock holds now, value + 1, 0 none (seq.c pl_par: sm B5) */
    uint32_t bar_to_next;             /* Q8 */
    int32_t clk_to_next;              /* Q8; the MIDI clock's goes below 0 when it waits for a stretch to end */
    uint32_t ext_since, ext_period;   /* samples since the last clock tick; its tick period, smoothed (Q8) */
    volatile uint32_t ext_pending;
    volatile uint8_t req_start, req_stop, req_cont, req_from_start;
    volatile int16_t req_at;          /* seq_start_at: the step the start is from (0: step 1) */
    volatile uint8_t req_at_trk;      /* and the track whose step it is (its scale: the others' steps at that time) */
    uint32_t rng;
    uint32_t step_tick;               /* sixteenths since start (the metronome, the arp grid) */
    uint8_t arp_play;                 /* PLAY's reschedule in progress (sm B5 fix 6: the same-speed window's cap) */
    uint8_t six_moved;                /* the tempo moved off six_cur inside this sixteenth (seq.c seq_advance): its tick
                                       * reschedules the running arps even when it came back */
    uint32_t six_meas;                /* the last sixteenth's real length, Q8 (its ticks apart; 0 none yet, NEVER the run's
                                       * first tick to come): the same-speed floor's (sm B5 fix 5) */
    uint32_t six_cur;                 /* the sixteenth in progress's length, Q8 (its tick's six_q8): arp_pos scales the time
                                       * into it by it; a new one at a tick is a tempo change (seq.c six_tick: arps rescheduled) */
    uint32_t six_since;               /* samples Q8 since the last sixteenth's tick, internal clock or external (seq.c
                                       * arp_pos: the time into the sixteenth) */
    uint8_t metro_beat;
    /* added runtime */
    volatile uint16_t kmute[NKITM];   /* the scene's kit sounds muted, per kit track (pattern.h scene_t) */
    volatile uint8_t loop_free;       /* a loop throw let go: the track goes on from where the loop left it (0: back in
                                       * time, where it would be had it never looped) */
    volatile uint8_t crop_dirty;      /* a queued loop was applied to a pattern: the main loop marks the project unsaved */
    volatile uint8_t pcue[NSEQT];     /* a pattern cued per track, 0xFF none */
    volatile uint8_t req_scene;       /* seq_set_scene: apply now, 0xFF none */
    volatile uint32_t kq[32];         /* the keys from the main loop, played in the interrupt */
    volatile uint8_t kq_w, kq_r;
    uint8_t heard[32];                /* (interrupt) a key of the FM-1's: the note its press played, through the
                                       * conductor, which its release ends (upstream c3c3abc). By note % 32: its 27 keys
                                       * differ within one octave setting; two keys held 32+ apart (the octave moved with
                                       * a key down) share a slot, the known limit (seq_test heldkeys-conductor K) */
    uint8_t quiet;                    /* (interrupt) a key from MIDI in, or its player, is playing: no MIDI notes on */
    uint32_t six_to_next;             /* samples to the next sixteenth, Q8 */
    uint32_t bar_six;                 /* sixteenths since the bar count started */
    uint32_t bar_len;                 /* the bar in sixteenths (track 1's span, at least 16) */
    uint8_t bar16;                    /* the sixteenth of the bar, 0..15 */
    uint8_t countin_six;
    uint8_t bar_fresh;                /* the bar count just restarted: the next sixteenth is not a bar's end */
    uint16_t sc_bar;                  /* bars (16 sixteenths) since the scene playing began: 0 from its first bar line (a start
                                       * from the top, another scene); the song machine's players' bar index */
    uint8_t ext_six;                  /* external clock: ticks into the sixteenth */
    uint8_t chunk_cap;                /* a lock ramp runs: advance in chunks */
    uint8_t brain_seen[4];            /* the BRAIN track's E1..E4 last read */
    uint32_t punch_sent_d, punch_sent_m;
    uint8_t rec_note[8], rec_trk[8], rec_step[8];   /* live record: keys down and the steps they took */
    volatile uint8_t rec_replace;     /* live record replaces: the steps the playhead passes on rec_target are
                                       * cleared, unless written in this pass (the UI's MODE) */
    volatile uint8_t rec_target;      /* the track the keys record into (the UI's) */
    uint32_t rec_written[NSEQT][2];   /* steps written since the playhead last passed them */
    uint32_t rec_age[8];
    /* the look-ahead (engine.c): the sequencer run a block ahead of the sound, its calls queued and played at their
     * frames. ahead: how far ahead it is now (samples Q8, 0 when live); live_lead: the same while seq_keys_live plays
     * the keys, which happen at the sound's time: what they set counting from now counts from that much earlier */
    volatile uint32_t ahead;
    uint32_t live_lead;
    /* generators (STARS), see seq.c */
    uint32_t gen_six;                 /* the sixteenth latched at the last boundary, Q8 (a tempo change follows at the next) */
    uint16_t gen_q;                   /* queue entries the generators reserved this block (reset by seq_advance(0)) */
    uint16_t gen_q_drop;              /* generator notes the queue budget refused since the start (saturating) */
    uint32_t gen_n;                   /* generator notes admitted this block (reset with gen_q by seq_advance(0)); 32 bits so a
                                       * test may switch the budget off with any GEN_NOTE_MAX */
    uint16_t gen_rot;                 /* the service order's rotation among the running tracks (gen_order), 0..839 */
    uint8_t gen_rot_due;              /* a shared budget refused a note in this block: rotate at the next block */
    uint16_t gen_n_drop;              /* notes the note budget GEN_NOTE_MAX refused since the start (saturating) */
    uint16_t gen_off_drop;            /* notes refused for want of a free pending-off slot (R-OFF) since the start (saturating) */
    uint16_t gen_disp[NTRK];          /* per track: every refusal (note budget, queue budget, off slot) since the last start from the top: the UI's count */
    uint16_t gen_nofl[NTRK];          /* per STARS track: bit i, star i's latest crossing made no note (the polyphony cap, the
                                       * probability): the picture does not flash it (seq_gen_snap carries it) */
    volatile uint8_t gen_restart_req; /* bit t: rebuild track t's engine in the next sequencer pass (seq_gen_restart) */
    volatile uint8_t gen_restart_now; /* bit t: and make one call at once (fire_now): a PRESET */
    uint8_t gen_rel_req;              /* bit t: release track t's generator notes in the next sequencer pass (a panic raised
                                       * on the live side: the notes are queued a block ahead, so only the pass that made them
                                       * may end them; seq.c gens_release_req). It hushes Nebula's drone */
    uint8_t gen_drop_req;             /* the same without the hush: the sound under track t was reset and its voices killed
                                       * (seq_gen_release: a preset, an engine), so what the sequencer holds is let go and
                                       * struck again (the drone at the next tick) */
    uint8_t gen_sg;                   /* the short_gate bits a generator's kit hit carries (SEQ_SG_GEN: the engine sets
                                       * it; 0 after seq_init: the drum calls as before, the host tests' logs) */
    uint16_t gen_mask;                /* bit t: track t generates (set at each boundary from the players) */
    uint32_t harm_next;               /* the conductor's harmony pre-pass (seq.c gens_harmony): the song position after the
                                       * last one it ran for, 0 none since the start from the top */
    uint8_t harm_src;                 /* brain_src's value at the last boundary when that track's player had a harmony hook,
                                       * 0 none: the pre-pass's per-tick test (gens_harmony) */
    uint8_t fol_nt[SN], fol_n;        /* the notes the FOLLOW source's player decided in the tick being served, sounding or
                                       * not (seq.c gen_fol_add): they set the chord after the tick, as a step's notes do */
    uint8_t fol_dr;                   /* the FOLLOW source's Nebula drone voices struck while muted, as if sounding (bit v) */
    gen_rc_t recent[NTRK][GEN_RECENT];   /* per track: the last 6 generator notes and hits that sounded (the interrupt writes; vk 0 = empty) */
    uint8_t recent_w[NTRK];           /* per track: the slot the next one goes to (0..5) */
    uint8_t recent_st[NTRK];          /* per track: a stamp, free running, moves with every change of the list (a note, a clear) */
    gtrk_t gt[NTRK];
    gen_rt_t gen[NTRK];
#ifdef PLAT_HOST
    uint32_t host_gen_n;              /* the simulator's: the song tick + 1 a generator's tick is being served at, 0 none (its
                                       * note log, engine.c host_pos) */
#endif
#if MOD_SONG
    /* the per-scene bake (song machine; seq_bake_arm below): the main loop writes the fields, then bk_st last; the interrupt
     * records while bk_st is BK_REC and lands it (BK_DONE) or gives it up (BK_LOST) */
    volatile uint8_t bk_st;           /* BK_* */
    uint8_t bk_trk, bk_pat, bk_steps; /* the track (0..3), the pattern recorded into, the cycle in sixteenths (1..64) */
    uint8_t bk_sc, bk_pl;             /* the scene and the player in force when armed: another of either loses the bake */
    uint8_t bk_full;                  /* a sound's own velocity found no lane (the UI's BAKED, LOCKS FULL) */
#if SIG_BUILT
    uint8_t bk_p5;                    /* a signature scene's track-1 bake (mach.h MACH_F_SIG): the pattern of track 5 its pack
                                       * lanes are recorded into + 1, 0 none (the main loop's, before the arm; seq.c bake_hit),
                                       * BK_P5_REC set once a pack hit was recorded (the interrupt's; bake_land) */
#define BK_P5_REC 0x80u               /* (a multiple of NPATT: (bk_p5 - 1) % NPATT is the pattern either way: seq.c's
                                       * _Static_assert) */
#endif
    /* the Groove's family for the main loop (song machine Task 10): when a machine scene's track 1 Groove changes family (a
     * phrase's, S16; the tempo's band) it posts count << 16 | (family + 1) << 8 | (scene + 1), one aligned word; the main
     * loop has the scene's sounds follow (ui.c grv_poll: style_sounds_follow_fam). grv_last: the last posted, 0 none since
     * the start. The song machine live only */
#if SONG_LIVE
    volatile uint32_t grv_post;
    uint16_t grv_last;
#endif
    uint8_t bk_cur;                   /* the step the last onset went to (0xFF none): bk_cnt counts its hits */
    uint8_t bk_cnt[NDRUM];            /* a kit: each sound's hits on step bk_cur (a roll: SC_MULTIPLY) */
    int8_t bk_vl[NDRUM];              /* a kit: the lane of sound k's own velocity on the pattern (-1 none), found at the arm */
    int8_t bk_hl[NDRUM];              /* a kit: the lane of sound k's own hit settings (LANE_HIT0 + k, -1 none): its roll */
    int8_t bk_hix[8];                 /* the hit entry (patterns_t hit[]) of a roll of k + 2 hits (multiply k + 1), -1 none */
    uint8_t bk_spat;                  /* the scene's pattern for the track before the land (the undo's) */
#if SIG_BUILT
    uint8_t bk_sp5;                   /* ... and track 5's, when its pack pattern landed with it (bk_p5); 0xFF: none landed */
#endif
    uint16_t bk_drop;                 /* notes a full step (SN) dropped */
#if SIG_BUILT
    uint32_t bk_own5[2];              /* a signature bake's (bk_p5): the steps of track 5's copy that are steps of its own,
                                       * bit j (j >> 5, j & 31) step j + 1 of the cycle, taken at the arm from the copy as
                                       * made (the main loop's, before the arm; ui.c bake_sig_arm): bake_hit reads this,
                                       * never the live source pattern, so no edit path can change what it decides (fix 3,
                                       * fix 2 re-review I-1) */
#endif
    uint32_t bk_s0;                   /* the cycle's first sixteenth (step_tick numbering): step 1, whose window opens at
                                       * tick 13 of the sixteenth before */
    struct { uint32_t tag, on; uint8_t step, used; } bk_ho[SN];   /* the held notes recorded (no gate), their onset tick:
                                       * their length when they end */
    /* un-bakes while playing (the UI's player knob on a baked machine-scene track, an un-bake's redo): each track's pattern
     * cued back, its baked byte cleared by the sequencer when that cue lands, so the player and the pattern change on the
     * same sixteenth. A request/acknowledge pair, each byte written by one side only (no read-modify-write of the other's,
     * whatever core or interrupt runs the sequencer): track t's un-bake waits while bit t of ub_req and ub_ack differ. The
     * main loop writes ub_sc, then toggles ub_req's bit (a request, a withdrawal); the sequencer toggles ub_ack's when it
     * lands one. seq_ub_waits reads it */
    uint8_t ub_sc;                    /* the machine scene (the one playing) */
    volatile uint8_t ub_req;          /* the main loop's */
    volatile uint8_t ub_ack;          /* the sequencer's */
    volatile uint8_t ub_busy;         /* the sequencer's: 1 while it lands un-bakes (set, fence, then it reads the request);
                                       * the main loop, after withdrawing them (write, fence, then it reads this), waits
                                       * while it is 1, so no landing that read an old request is still to write */
#endif
    /* the clock in's tempo (up U6, upstream a024909; at the end, so no field before moves): seq_tempo() is ext_held,
     * held steady (seq.c ext_tempo); the sequencer's own timing (six_q8: the arps keep the clock's phase) is ext_bpm in
     * its old slot, from ext_period tick by tick (up U6-U7 fix: six_q8's code as before U6) */
    float ext_held;
    uint32_t ext_t, ext_beat;         /* samples over ext_n ticks since the clock came, and this beat's (ext_bn ticks) */
    uint16_t ext_n;
    uint8_t ext_bn, ext_lock;         /* lock: 0 no clock (none yet, or gone: 0.5 s without a tick), 1 its first
                                       * beat, 2 a beat measured */
#if SEQ_FUGUE
    fug_t fug;                        /* the fugue's score and bar table (fugue Task 5b) */
    fg_score_t fug_pre;               /* fugue T12 fix (I-1): the score's steps 0 and 1 (the subject, its harmonisation and
                                       * order, the answer) of a scene about to be cued or set, made by the main loop
                                       * (fug_cue_prep, engine_scene's) for the parameters in fug_prp; the interrupt takes
                                       * it into a lane's build of that score (fugue_glue.c fug_take) instead of making
                                       * it. Never fug_t */
    fg_par_t fug_prp;                 /* ... the parameters it was made for (the score's: THEME, key, scale, the voice
                                       * set, the leader's seed) */
    volatile uint8_t fug_pre_ok;      /* the main loop's: 1 while fug_pre is whole (cleared, fence, the writes, fence,
                                       * set) */
    volatile uint8_t fug_pre_busy;    /* the interrupt's: 1 while it reads fug_pre (set, fence, then it reads the flag;
                                       * seq.c ub_busy's handshake): the main loop waits while it is 1 */
    volatile uint8_t fug_restart_req; /* fugue Task 12, NEW THEME: machine scene + 1 whose fugue restarts from its bar 0
                                       * (the exposition) at the next bar line, 0 none. The main loop's (seq_fug_restart,
                                       * after the scene's new seeds); the interrupt reads it ahead (the cue lane builds
                                       * that bar 0) and consumes it at the line, where it alone writes fug_t.l0 */
#endif
#if FUG_BAKE
    /* the per-scene bake's voices (fugue Task 13, BAKE FUGUE: seq_bake_arm_mask; the one-track bake, seq_bake_arm, is its
     * one-bit case): written by the main loop before bk_st, as the fields above */
    uint8_t bk_mask;                  /* the tracks recorded (bit t, 0-3) */
    uint8_t bk_fg;                    /* 1: a BAKE FUGUE (every voice's steps stamped TONALITY 0; its start explicit) */
    uint8_t bk_mp[MACH_NTRK];         /* each voice's pattern */
    uint8_t bk_msp[MACH_NTRK];        /* the scene's pattern for it before the land (the undo's) */
    uint8_t bk_mpl[MACH_NTRK];        /* its player in force when armed: another loses the bake */
    uint8_t bk_hot[SN];               /* bk_ho[i]'s track (two voices can hold the same tag: the fugue's TAG_GEN) */
    /* fg T13 fix (review I-1): the fugue the window was found in (fug_bake_at, the main loop's, before the arm): its bar 0
     * (fug_t.l0), its score stamp (fg_stamp(p, 0)), Strictness and ENTRY. The interrupt's read of the scene playing, every
     * sixteenth (fugue_glue.c fug_want), loses an armed or recording BAKE FUGUE when one of them is another: a restart (a
     * song slot repeating the scene, NEW THEME's line), a THEME, key, scale, voice set, leader's seed, Strictness or ENTRY
     * edit. bk_why: the loss's reason for the UI (1: the fugue changed) */
    uint32_t bk_fl0;
    uint16_t bk_fs0;
    uint8_t bk_fst, bk_fdv, bk_why;
#endif
} seq_t;

void seq_init(seq_t *s, patterns_t *P, uint8_t (*par)[NTP_ALL]);
#if SEQ_FUGUE
/* the fugue's bar rate (fugue_glue.c, the interrupt; fugue Task 5b): once a sixteenth from gens_boundary, internal and
 * external clock alike, bar the song bar (sixteenth / 16) and sixteenth 0..15 the one that began; the stopped transport's
 * state gone (gens_reset). seq_fg_stored (seq.c): track t's STORED player is the fugue (a machine scene's track 1-4 baked
 * or not, else TP_PLAYER; a kit's reads OFF), the voice set's rule; seq_fg_stored_in: in scene scn (fugue T6b, R2: the
 * scene cued) */
void fug_ensure(seq_t *s, uint32_t bar, int sixteenth);
void fug_reset(seq_t *s);
void seq_fug_restart(seq_t *s, int scn);          /* (Task 12) the main loop's NEW THEME: scene scn's fugue restarts at
                                                      * the next bar line (seq_t.fug_restart_req; nothing else written) */
void fug_cue_prep(seq_t *s, int scn);             /* (T12 fix, I-1) the main loop's, before scene scn is cued or set
                                                      * (engine_scene): its score's first steps into seq_t.fug_pre */
#if FUG_BAKE
/* BAKE FUGUE's window (fugue Task 13): the first song bar after now_bar that is a development cycle's slot 5 (1-based;
 * fugue.h fg_pos_t slot 4), its first bar, for the fugue whose bar 0 is song bar bar0 with the parameters par. Pure: it
 * walks fg_form from bar 0 in scratch sc (the caller's; the main loop's seq_t.fug_pre, the made-ahead score dropped
 * first: fug_bake_at), resumable at FG_WALK sections a call as the interrupt's walk, never its form cache. 0: none within
 * FUG_BAKE_LOOK bars */
#define FUG_BAKE_LOOK 96u
uint32_t fug_bake_start(fg_score_t *sc, const fg_par_t *par, uint32_t bar0, uint32_t now_bar);
/* fg T14 fix (the owner's seam rule): from the designed window w0 (fug_bake_start's, in sc), the first 4-bar window whose
 * wrap (its 4th bar's end into its 1st bar's first sixteenth, as the baked loop plays it) has no parallel 5th or 8ve
 * between any two voices. The bound: a window starts at the latest on the last bar of w0's development cycle (slots 5-8
 * at THEME 1: at most 3 bars later; at THEME 2 at most 7), and none reaches into a da capo's exposition. The bars as the
 * interrupt builds them (fg_bar from the cycle's first bar: at most 8 L + 3 of them, the main loop's). FUG_BAKE_DIRTY:
 * none clean (a window bar is at least 4) */
#define FUG_BAKE_DIRTY 1u
uint32_t fug_bake_clean(fg_score_t *sc, const fg_par_t *par, uint32_t bar0, uint32_t w0);
uint32_t fug_bake_at(seq_t *s);                   /* the main loop's: the scene playing's window bar (fug_bake_start, then
                                                      * fug_bake_clean), 0 none, FUG_BAKE_DIRTY none clean */
#endif
int seq_fg_stored(const seq_t *s, int t);
int seq_fg_stored_in(const seq_t *s, int t, int scn);
/* (fugue Task 6) the FUGUE row's harmony hook (fugue_glue.c: each half-bar the harmonisation's chord, by quality, while a
 * fugue voice's track is the FOLLOW source); seq_brain_prog (seq.c): the players' chord change, brain_set_prog: the
 * degree from root (MIDI), the conductor's word w, its quality q (style.h SQ_*; -1 none) */
void fug_harmony(seq_t *s, int t, uint32_t n);
void seq_brain_prog(seq_t *s, int root, uint32_t w, int q);
int fug_chord(int key, int scale, int ch, int *q);   /* a fg_bar_t.ch's triad: its root's pitch class (q its SQ_MAJ or
                                                      * SQ_MIN), -1 none (the hook's, the view's) */
int fug_gate(const fg_bar_t *b, int v, int k, int len);   /* (Task 7) a note's gate, ticks: the articulation */
#endif
#if MOD_SONG
static inline int seq_ub_waits(const seq_t *s, int t) { return (int)((unsigned)(s->ub_req ^ s->ub_ack) >> t & 1u); }
#endif
uint32_t seq_until_event(seq_t *s, uint32_t n);
void seq_advance(seq_t *s, uint32_t k, const seq_sink_t *o);
/* the look-ahead: the keys (and what they make due now: a player's first note) played at once through o, while the
 * sequencer is lead (samples Q8) ahead of the sound; seq_advance then finds none */
void seq_keys_live(seq_t *s, uint32_t lead, const seq_sink_t *o);
/* the UI's view of a generator track (main loop; Tasks 38 and 42 define them) */
/* the state read is the sequencer's, a block (5.8 ms) ahead of the sound under the look-ahead; negligible against the planned
 * 50 ms display lag. */
#define GEN_SNAP_B 30                 /* ph[0..2] as little-endian words (12 B), then age[0..15], then gen_nofl (LE, 2 B) */
typedef char gen_snap_fits[GEN_SNAP_B == 12 + CON_MAX_STARS + 2 ? 1 : -1];
int seq_gen_snap(const seq_t *s, int trk, uint8_t out[GEN_SNAP_B]);   /* 1: a consistent copy; 0: none (the track has not ticked since the start) */
/* the track's recently sounded generator notes (main loop): up to 6 into out, newest first, returns how many (0 if torn twice).
 * *stamp is the track's own: it moves with every note and every clear (stop, start, a player change). trk is filled in. */
int seq_gen_recent(const seq_t *s, int trk, gen_recent_t out[6], uint8_t *stamp);
int seq_step_pitch(const seq_t *s, int t, const step_t *st, int note);   /* a step note's pitch now (brain, TONALITY; no OCTAVE): the Euclid bake */
void seq_gen_cfg(const seq_t *s, int trk, con_cfg_t *c);              /* the engine configuration of the track's record as the sequencer compiles it now */
/* Nebula's picture (main loop), as seq_gen_snap: A (LE 4 B), the 32 age bytes (two 4-bit ages a byte), nofl (LE 8 B: bit i,
 * particle i's latest crossing made no note), the drone's velocity (dr_vel: 0 no drone) and dr_on. 1: a consistent copy; 0: none */
typedef char neb_snap_fits[NEB_SNAP_B == 4 + NEB_MAX / 2 + 8 + 2 ? 1 : -1];
int seq_neb_snap(const seq_t *s, int trk, uint8_t out[NEB_SNAP_B]);
void seq_neb_cfg_vcap(const seq_t *s, int trk, int vcap, neb_cfg_t *c);   /* Nebula's cfg of the track's record as the sequencer compiles it at voice cap vcap */
static inline void seq_neb_cfg(const seq_t *s, int trk, neb_cfg_t *c) { seq_neb_cfg_vcap(s, trk, NVOICE_TRK, c); }   /* the UI's (the picture uses no poly) */
#if MOD_SONG && SONG_LIVE
/* the song machine's pictures (Task 17; machpages.c pic_groove, pic_bass, pic_chords, HOME page 1's chord), main loop: what
 * a player keeps, from one consistent copy of the sequencer's words (seq_sg_view, as seq_gen_snap: read twice, a compiler
 * barrier before each read, at most four tries). The pictures read nothing else of the sequencer's state */
#define SGV_NONE 0xFFu                /* no step (stopped), no chord, no degree */
#define SGV_CONDUCTOR (-1)            /* seq_sg_view's trk for the conductor's chord (brain_chord, brain_q) and track 1's beat */
#define SGV_PASS 1u                   /* flags: the Chords' transition chord sounds */
#define SGV_SOUND 2u                  /* flags: the Chords' stab sounds on the step */
#define SGV_FIRST 4u                  /* flags: the Bass's bar is its chord's first (a change) */
#define SGV_TORN 0x80u                /* flags, seq_sg_view 0: the copy was torn four times (the last frame stays) */
typedef struct {
    uint8_t pl;                       /* the player the words are of: PL_GROOVE, PL_BASS, PL_CHORDS, PL_FUGUE (below; the
                                       * conductor: PL_OFF) */
    uint8_t step;                     /* the player's step started last, 0..15 (the Chords, the conductor: the track's sixteenth);
                                       * SGV_NONE stopped */
    uint8_t tick;                     /* the conductor: track 1's tick in the sixteenth, 0..23 (the beat's phase) */
    uint8_t bar_kind;                 /* the Groove: the bar's kind (SB_A, SB_B, SB_FILL) */
    uint8_t bar, bars;                /* the bar (0-based) in the Groove's fill period or the Bass's progression; of how many */
    uint8_t chord_root, chord_q;      /* the chord now: root pitch class, quality SQ_* (SGV_NONE: none) */
    uint8_t chord_deg;                /* its root degree (style.h SCH_*: the numeral), SGV_NONE: not from a progression */
    uint8_t next_root, next_q;        /* the progression's next chord (next_q SGV_NONE: none) */
    uint8_t sty, fam;                 /* the Groove: the style, the phrase's family (0-based) */
    uint8_t swl, sw;                  /* the Groove: the lanes that swing (bit l); the swing of an odd step, 1/256 of a step */
    uint8_t notes[4], nn;             /* the Chords: the voicing sounding (a transition's while one sounds), low to high; the
                                       * conductor: its chord's notes */
    uint8_t inv, flags;               /* the Chords: the voicing's inversion; SGV_* */
    int8_t shift;                     /* the track's OCTAVE as it sounds, semitones (its notes' names: note + shift) */
    uint8_t cell[6][16];              /* the Groove: lane l (style.h SL_*), step s: the velocity class (SCL_*) | roll strokes << 4 */
    uint8_t note[16], meta[16];       /* the Bass: the bar's notes and their meta (gen_bas_t's) */
    uint32_t cw;                      /* the Bass: the chord's word (its tones, sg_chord_word) */
} sg_view_t;
/* The fugue's view (pl PL_FUGUE, any of its voices' tracks; fugue Task 6): the bar table's slot SOUNDING (the bar of the
 * track's sixteenth; the slot being built is never copied), all four voices, in the same bytes (the struct does not
 * grow): cell[v][k] voice v's note at sixteenth k (MIDI as it sounds, | FG_TIE held over the line, 0 none), cell[4][k]
 * and cell[5][k] voices 0 and 1's lengths, note[k] voice 2's, meta[k] voice 3's (sixteenths); notes[v] voice v's role
 * (fugue.h FG_RO_*), nn 4; bar_kind the section (FG_SE_*), bar / bars its bar in the section of how many ("bar 5 of
 * 16"); chord_root / chord_q the half-bar's chord (the harmony hook's: SGV_NONE none), chord_deg its root's degree;
 * step the sixteenth; shift 0 (the notes are the sounding pitches). 0: no slot of this bar and scene */
#define SGV_SIZE 156u
_Static_assert(sizeof(sg_view_t) == SGV_SIZE, "sg_view_t does not grow (the fugue's view packs into it)");
/* track trk's view (or SGV_CONDUCTOR's); 1: one consistent copy, 0: none (no bar built yet, no such player, torn four times) */
int seq_sg_view(const seq_t *s, int trk, sg_view_t *o);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
#define SGV_HOST_TORN 1               /* the host's test switch (seq.c defines it, host.c sgtorn sets it: one guard) */
extern int seq_sg_torn;               /* 1: every copy torn (seq_sg_view 0, SGV_TORN) */
#endif
#endif
#ifdef PLAT_HOST
extern uint32_t seq_host_ks_refused;  /* (seq.c gen_admit: the Groove's K and S hits a budget refused; the host's expect
                                       * ksrefused, song machine Task 18) */
#define SEQ_HOST_KS_BARS 128          /* (seq.c: track 1's Groove K and S strokes due and the kit hits heard, by song bar and
                                       * kit sound: the host's expect ksmissB, ksplanB; song machine Task 18 fix 1) */
extern uint16_t seq_host_ks_plan[SEQ_HOST_KS_BARS][NDRUM], seq_host_ks_heard[SEQ_HOST_KS_BARS][NDRUM];
void seq_host_ks_hit(int snd, uint32_t tick, int heard);
#endif
static inline void gen_snap_unpack(const uint8_t b[GEN_SNAP_B], uint32_t ph[3], uint8_t age[CON_MAX_STARS])   /* for con_view */
{
    int i;
    for (i = 0; i < 3; i++)
        ph[i] = (uint32_t)b[4 * i] | (uint32_t)b[4 * i + 1] << 8 | (uint32_t)b[4 * i + 2] << 16 | (uint32_t)b[4 * i + 3] << 24;
    for (i = 0; i < CON_MAX_STARS; i++)
        age[i] = b[12 + i];
}
static inline uint16_t gen_snap_nofl(const uint8_t b[GEN_SNAP_B])   /* bit i: star i's latest crossing made no note (no flash) */
{
    return (uint16_t)(b[12 + CON_MAX_STARS] | b[13 + CON_MAX_STARS] << 8);
}

/* main loop / MIDI side (flag writes, picked up at the next block) */
void seq_start(seq_t *s, int from_start);
void seq_start_at(seq_t *s, int trk, int step);   /* from the top, but from track trk's step (0..): every track from
                                                  * the step it would be on then, in its loop */
void seq_stop(seq_t *s);
void seq_continue(seq_t *s);
void seq_ext_clock(seq_t *s);                  /* one 24-ppqn tick */
void seq_cue_scene(seq_t *s, int scene, int at_end);   /* at the next bar line, or at the end of track 1's
                                                          * pattern (now, if stopped) */
int seq_cue_left(const seq_t *s);              /* sixteenths before the cued scene's (0: the next), -1 none */
void seq_set_scene(seq_t *s, int scene);       /* now: the scene's patterns, mutes, brain */
void seq_bar_go(seq_t *s, int trk, int go, int from, int to);   /* jump to step GO and play the loop FROM .. TO (to 0 = all), at the next bar line (at once while stopped) */
void seq_cue_pattern(seq_t *s, int trk, int pat);   /* one track's pattern at its wrap */
float seq_tempo(const seq_t *s);
uint32_t seq_step_q8(const seq_t *s, int trk);     /* a step of track trk in samples Q8 (its scale, no groove) */
int seq_bar_step(const seq_t *s);                   /* 0..15: the sixteenth of the bar (UI, metronome) */

/* the keys (main loop): through the track's player and the brain, to the engine; tag = the key */
void seq_key(seq_t *s, int trk, int note, int on, int vel);
/* a key that came in over MIDI: played and recorded as seq_key's, but nothing of it goes back out (its notes, and
 * what a player makes of it: a DAW monitoring the FM-1 would loop) */
void seq_key_midi(seq_t *s, int trk, int note, int on, int vel);
uint16_t seq_gen_dropped(const seq_t *s);    /* notes the generators' queue budget refused (GEN_Q_MAX) */
uint16_t seq_gen_budget_dropped(const seq_t *s);   /* notes the per-block note budget refused (GEN_NOTE_MAX) */
uint16_t seq_gen_off_dropped(const seq_t *s);      /* notes refused for want of a free pending-off slot (R-OFF) */
uint16_t seq_gen_notes_dropped(const seq_t *s, int trk);   /* the UI's count: all refusals on track trk since the last start from the top (0 for a bad track) */
/* ask for a rebuild of the track's engine in the next sequencer pass (main loop: sets a bit; the pass that owns the notes does
 * the work, in ahead and live modes alike); fire_now: and one call at once, off the division grid (a PRESET). A stopped transport
 * keeps the request until the next start; a start from the top applies a reset anyway. */
void seq_gen_restart(seq_t *s, int trk, int fire_now);
/* the track's voices were killed under the sequencer (engine.c apply_all: a preset load, an engine change): its generator notes
 * are released in the next pass (their offs and bookkeeping), so the held ones (Nebula's drone) are struck again. Interrupt
 * side (the command queue's pass), as the sequencer */
void seq_gen_release(seq_t *s, int trk);
/* track trk leaves the random player (PL_RAND): its phrase state reset, its pool lanes (pattern.h LANE_POOL) freed. The
 * sequencer calls it itself when the player in force stops being random; the UI's player write and load_preset may too */
void seq_rand_leave(seq_t *s, int trk);
#ifdef PLAT_HOST
int seq_brain_note(const seq_t *s, int t, int note);   /* a note of track t through the conductor as it follows it now */
#endif
void seq_key_all_off(seq_t *s, int trk);     /* held keys, arps, drums: NOT the generator's notes (a track switch) */
void seq_key_panic(seq_t *s, int trk);       /* seq_key_all_off, and the generator's notes too (C_PANIC; released in the next sequencer pass) */
/* ALL NOTES OFF's last word: an off for every MIDI note still on out there (after the tracks' seq_key_all_off) */
void seq_midi_notes_off(seq_t *s);
void seq_maestro_record(seq_t *s, int trk, const uint8_t *notes, int n);   /* the maestro's chord (up to 8) */
/* a key on the BRAIN track: the lowest key held is the chord's root, its pitch class against the key's tonic
 * (in the octave of middle C) sets the degree; the link track plays the key as pressed, in parallel */
void seq_brain_key(seq_t *s, int note, int on);
/* a punch-in key: fx = the bit (0..11 the percussive octave, 16..27 the melodic one); target_trk -1 = every
 * track of that octave's group, t = that track only (the bit is moved to the track's own octave). With rec on
 * while playing the key is recorded into the PUNCH track's pattern. The latch (PUNCH track E1) is the UI's:
 * it sends on / off as the latched state changes */
void seq_punch_key(seq_t *s, int fx, int on, int target_trk);
int punch_group_of(const seq_t *s, int trk);        /* 0 percussive (a drumline), 1 melodic */
uint32_t seq_punch_mask(const seq_t *s, int trk);   /* the 12 PX_* bits in force on track trk now (held keys aimed at
                                                     * it or its group, and the sequenced ones); the engine's per-track
                                                     * view, finer than the two masks the punch sink gets */

/* live / step recording (main loop) */
/* on: 0 off; 1 the keys write steps (quantised) while playing (momentary: on while REC is held); 2 the same,
 * and if the transport is started afterwards it waits for the first key, which lands on step 1 (the OP-XY's
 * live recording); count_in (bars) stays as an option on top */
void seq_rec(seq_t *s, int on);
#if MOD_SONG
/* The per-scene bake (song machine; spec S4 and section 3 "Bake"): the next cycle of a machine scene's track recorded from its
 * player's notes into pattern pat, which the caller has cleared and sized (len = steps, scale TS_1; a kit: its LANE_VEL0 + k
 * lanes allocated, found here). Recording starts at tick 13 of the sixteenth before the track's next cycle start (the scene's
 * sixteenth a multiple of steps), so step j holds the onsets from tick 13 of sixteenth j - 1 to tick 12 of sixteenth j: tick
 * k <= 12 of sixteenth j is step j nudged k, a later one step j + 1 nudged k - 24. Synth: notes into the step's free slots
 * (a fifth dropped, counted in bk_drop), the loudest velocity, the longest length (quarter steps; a held note's when it
 * ends, else to the window's end), "ignore the progression" (SC_TONALITY 0) where the track follows the conductor (a
 * player's notes never did). Kit: the sound's bit, the step's velocity from its first hit, a sound's own as its lane's value
 * where it differs (no lane: bk_full), a sound's further hits in the step as its own hit setting, multiply (their count;
 * the caller interns the entries {multiply 1..8} and allocates the LANE_HIT0 + k lanes; none: the step's multiply while
 * the sound is alone there, else the extra hits dropped into bk_drop). From tick 13 of the
 * last sixteenth the player is silent (those notes are step 1's); at the bar line that ends the cycle the interrupt sets
 * the scene's baked byte (pat + 1: its player off there, this scene only) and, the scene still playing, switches the track
 * to pat (BK_DONE). A scene change, a stop or a start from the top, or another player meanwhile: BK_LOST (nothing landed;
 * the pattern holds a part: the caller puts it back). A panic keeps the bake (the notes it ends keep the length recorded so
 * far, or run to the window's end). Returns 0 (refused): one armed or recording already, the transport
 * stopped, trk not 1-4, not a machine scene, no generator running there, pat or steps out of range */
enum { BK_IDLE, BK_ARMED, BK_REC, BK_DONE, BK_LOST };
int seq_bake_arm(seq_t *s, int trk, int pat, int steps);
#if FUG_BAKE
/* BAKE FUGUE (fugue Task 13): the scene's fugue voices on tracks mask (bit t, 0-3) recorded together, each into pat[t]
 * (cleared and sized by the caller), over the window of steps sixteenths from s0 (its first sixteenth, step_tick
 * numbering: the window opens at tick 13 of the sixteenth before; fug_bake_start's bar, times 16), every voice's steps
 * stamped TONALITY 0 whatever it follows; at the line that closes it every voice's baked byte and scene pattern are set
 * (BK_DONE, as the one-track bake's), a lost check per voice (its player), BK_LOST when the window was missed or (T13
 * fix I-1) the fugue it was found in changed (seq_t.bk_fl0: fug_bake_at). Returns 1 armed; 0 (refused) as seq_bake_arm;
 * T13 fix M6, each refusal its reason: BK_R_VOICE - t, voice t (0-3) not playing the fugue; BK_R_LATE, s0 not ahead of
 * the next sixteenth (the window passed) */
#define BK_R_VOICE (-1)
#define BK_R_LATE (-8)
int seq_bake_arm_mask(seq_t *s, unsigned mask, const uint8_t pat[MACH_NTRK], int steps, uint32_t s0);
/* fg T15 fix (review m-3): seq_bake_arm_mask's own refusals for mask and s0, nothing armed (the patterns aside): 1 it
 * would arm now, else its refusal (0, BK_R_VOICE - t, BK_R_LATE) */
int seq_bake_arm_ok(const seq_t *s, unsigned mask, uint32_t s0);
#endif
int seq_bake_state(const seq_t *s);
void seq_bake_clear(seq_t *s);                /* the main loop has taken BK_DONE or BK_LOST (or drops the bake): BK_IDLE */
#endif
void seq_rec_knob(seq_t *s, int trk, int param, int val);   /* REC held + a knob: a lock on the step playing */
int seq_rec_pos(const seq_t *s, int trk);           /* the step live keys land on now */
int seq_step_rec(seq_t *s, int trk, int step, int note, int vel);   /* step record: the note into the step of the
                                                     * track's pattern (overdubs; the UI moves its cursor); 1 = written */
int seq_step_add_notes(seq_t *s, int trk, int step, const uint8_t *notes, int n, int vel);   /* a step held + keys:
                                                     * each note toggled on the step; returns the notes it holds after */
/* step helpers (main loop) */
void step_set_notes(step_t *st, const uint8_t *notes, int n, int vel);
void step_toggle_note(step_t *st, int note);
int step_empty(const step_t *st);
/* a random track's active slots: the steps holding a note or a trick; when none is set, every step plays */
static inline int step_slot_set(const tpat_t *p, int s)
{
    return !step_empty(&p->st[s]) || p->st[s].comp || p->st[s].comp2 || p->st[s].cond;
}
static inline int step_slot_on(const tpat_t *p, int s)
{
    int from, to, any = 0;
    pat_loop(p, &from, &to);
    for (int i = from; i < to && !any; i++)
        any = step_slot_set(p, i);
    return !any || step_slot_set(p, s);
}
