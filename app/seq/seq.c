/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 sequencer; see seq.h for the model.
 *
 * Time. Every timer is a count of samples left in Q8 (a 24.8 fixed point: the fraction keeps the
 * tempo exact across steps, X0X's trick), counted down by seq_advance and due when under SEQ_DUE. NEVER
 * means no event. The sixteenth timer is the master: it drives the metronome, the count-in, the bar
 * (scene cues, the song) and the punch fills; the tracks run their own step timers from the same
 * tempo, so they stay in phase with it. A track's step fires on its grid plus an offset (the groove
 * and the step's nudge); the offset is folded into the time to the next step, as X0X folds swing,
 * so no event needs a look-ahead.
 *
 * Keys. The main loop's keys (seq_key and friends, the punch keys too) go into a small ring and are
 * played inside the interrupt at the next seq_advance, so the players, the brain, the punch state
 * and the recording all run in one context and the sink is only ever called from the interrupt.
 *
 * Components. A step's two components both run; the three skips gate the trigger, the step's locks or
 * the step's other component by the pass count. The step's condition (a chance, A:B) and its skip trigger
 * decide whether the step happens at all, its jump included; a jump back or stay starts a new pass. The components in force on a step are resolved once
 * when the step is reached (tr->act) and reused by its pulse repeats and ratchets.
 *
 * Locks. A lane's value at a step is sent before the step's notes; it lasts until the next step that plays
 * without a lock of its own on the lane, which gets the knob back (LOCK_NONE): a lock is its step's (and the
 * empty steps' after it). With shape > 0 the lane is a line instead: the value holds until the lane's next
 * locked step and moves toward it across the gap, flat for (100 - shape) % of the gap, then a straight line
 * (a pattern start does not restore the knob then). The knob gets its lane back too when the track leaves the
 * pattern, and when the transport stops.
 *
 * Grooves. The project's type (seq.groove_type) picks a timing table (ticks a sixteenth) and a
 * velocity table over the bar's sixteenths; a pattern's signed amount scales them (a negative amount
 * mirrors the timing: early instead of late, narrow instead of wide). The random types roll each hit
 * within their table's range.
 *
 * Throws (punch-in FX) that change the sequence run here (mute, stutter, repeat, echo, the fills, octave,
 * chop and ring); the engine gets the union of held and sequenced FX through the sink (and seq_punch_mask per
 * track) and does the rest (wobble, pan). */
#include "seq.h"
#include "plpages.h"                  /* plp_direct: OFF, RAND and the generators */
#include "genrng.h"                   /* the engines' per-track random numbers */
#if MOD_SONG && SONG_LIVE
#include "song.h"                     /* the song machine's core: the Groove player's bars (seq.c grv_*) */
#endif
#if MOD_SONG
/* the barrier between the cores (fm1-base plat.h plat_cpu2_sync: the device's csync), around the un-bakes' landing (seq.h
 * ub_busy); weak, so the units' own tests, built without the platform, have the compiler's barrier alone */
extern void plat_cpu2_sync(void) __attribute__((weak));
static void ub_fence(void)
{
    __asm__ volatile("" ::: "memory");
    if (plat_cpu2_sync)
        plat_cpu2_sync();
}
#endif

#define NEVER 0xFFFFFFFFu
/* due: an event fires when its timer is under SEQ_DUE, so the events of the next few samples fire together at the
 * first one's sample, up to SEQ_NEAR samples early (a timer's successor still counts from its exact time: the carry is
 * the whole remainder). One stretch for them all, not one each (the steps, the sixteenth and a note's off often fall a
 * sample or two apart: each stretch costs the render ~6 % of a block on the FM-1) */
#ifndef SEQ_NEAR
#define SEQ_NEAR 8u
#endif
#define SEQ_DUE (SEQ_NEAR << 8)
#define TAG_KEY 0x100u                /* live keys: TAG_KEY | note */
#define TAG_ARP 0x200u
#define TAG_PLAYER 0x300u             /* maestro / hold: TAG_PLAYER | note */
#define TAG_FILL 0x400u               /* punch fills: TAG_FILL | note */
#define TAG_STEP (1u << 16)            /* steps: TAG_STEP | step * 16 + note index + ratchet * 1024 */
#define TAG_GEN 0x500u                 /* generators: TAG_GEN | star (a kit's hit: TAG_GEN | sound, emit_drum ORs it in) */
#define GEN_IS_TAG(tag) ((tag) >= TAG_GEN && (tag) < TAG_GEN + 0x100u)
#define TAG_DRONE (TAG_GEN | 0x40u)    /* Nebula's drone voice v: TAG_DRONE | v, v 0..3 (its particles: TAG_GEN | 0..63) */
_Static_assert(TAG_DRONE == SY_TAG_DRONE, "the synth's pool steals the drone's tags last (synth.c v_rank)");
#define FILL_VEL 100
#define RAMP_MAX 8                    /* lock lanes ramping at once, per track */
#define ECHO_DECAY 179                /* the echo loop's velocity each pass, Q8 (x 0.7) */

/* a track scale in half sixteenths: TS_HALF .. TS_16 */
static const uint8_t TS_HALVES[NTS] = {1, 2, 4, 6, 8, 10, 12, 16, 32};
static const uint8_t SC_VEL[9] = {4, 8, 16, 32, 64, 100, 112, 127, 0};
static const uint8_t GM_DRUM[NDRUM] = {36, 38, 42, 46, 39, 45, 50, 63, 70, 67, 75};
/* grooves: for each type a timing offset in ticks (PPS = 24 a sixteenth, late when positive) and a velocity
 * offset for each sixteenth of the bar (0-based: 0 = beat 1, 2 = its "and", 4 = beat 2 ...), at the full amount
 * (99). For the types in GROOVE_RND_T / GROOVE_RND_V the table entry is a range: the hit rolls a value in -x..x.
 * Swing at +50 puts the upbeats a quarter sixteenth late (the old swing 75 %); at +99 half a sixteenth. */
static const int8_t GROOVE_T[NGROOVE][16] = {
    {0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12},     /* swing: every upbeat */
    {0, 6, 0, 4, 0, 6, 0, 4, 0, 6, 0, 4, 0, 6, 0, 4},             /* lilt: lighter */
    {0, 0, 8, 0, 0, 0, -4, 0, 0, 0, 8, 0, 0, 0, -4, 0},           /* weave: the "and" of 1 and 3 late, of 2 and 4 early */
    {0, 0, 0, 0, -2, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0},            /* stretch: 2 a touch early, 4 later: an uneven lean */
    {4, 6, 4, 6, 4, 6, 4, 6, 4, 6, 4, 6, 4, 6, 4, 6},             /* drunk: random, every beat */
    {2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3},             /* jitter: a subtle random wobble */
    {0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1},             /* accent: subtle off grid */
    {0, 1, 0, 1, 2, 1, 0, 1, 0, 1, 0, 1, 2, 1, 0, 1},             /* lazy: 2 and 4 laid back */
    {0, -2, 5, -2, 0, -2, 5, -2, 0, -2, 5, -2, 0, -2, 5, -2},     /* push pull: the "e" pushed, the "and" pulled */
    {5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5},             /* sway: random push and pull */
    {0, 4, 0, 4, 0, 4, 0, 4, 0, 4, 0, 4, 0, 4, 0, 4},             /* swell: a subtle swing */
};
static const int8_t GROOVE_V[NGROOVE][16] = {
    {0},                                                          /* swing: velocity unchanged */
    {4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4},             /* lilt: variable */
    {0, 0, 6, 0, 0, 0, -6, 0, 0, 0, 6, 0, 0, 0, -6, 0},           /* weave: the late ones over, the early ones under */
    {0, 0, 0, 0, 10, 0, 0, 0, 0, 0, 0, 0, 10, 0, 0, 0},           /* stretch: 2 and 4 louder */
    {20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20},   /* drunk: aggressive random */
    {24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24},   /* jitter: a wide random range */
    {20, -6, -6, -6, 10, -6, -6, -6, 20, -6, -6, -6, 10, -6, -6, -6},   /* accent: the key beats */
    {-10, -16, -10, -16, -10, -16, -10, -16, -10, -16, -10, -16, -10, -16, -10, -16},   /* lazy: low */
    {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},   /* push pull: high random variation */
    {8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},             /* sway: some random variation */
    {-20, -7, 7, 20, -20, -7, 7, 20, -20, -7, 7, 20, -20, -7, 7, 20},   /* swell: ramps across the beat */
};
#define GROOVE_RND_T ((1u << GR_DRUNK) | (1u << GR_JITTER) | (1u << GR_SWAY))
#define GROOVE_RND_V ((1u << GR_LILT) | (1u << GR_DRUNK) | (1u << GR_JITTER) | (1u << GR_PUSHPULL) | (1u << GR_SWAY))
static const int8_t SIN32[32] = {0, 25, 49, 71, 90, 106, 117, 125, 127, 125, 117, 106, 90, 71, 49, 25,
                                 0, -25, -49, -71, -90, -106, -117, -125, -127, -125, -117, -106, -90, -71, -49, -25};
/* the arp's speeds: the period in sixteenths as NUM / DEN */
static const uint8_t ARP_NUM[NARPSPD] = {4, 3, 8, 2, 3, 4, 1, 2, 1, 1, 1},   /* (1/4 1/8D 1/4T 1/8 1/16D 1/8T 1/16 1/16T */
                     ARP_DEN[NARPSPD] = {1, 1, 3, 1, 2, 3, 1, 3, 2, 3, 4};   /*  1/32 1/32T 1/64: format 23) */

const char *const PUNCH_NAME[NPUNCH] = {"mute", "stutter", "repeat", "echo", "build", "floor", "jumble",
                                        "warble", "pan", "octave", "chop", "ring"};
/* an octave's keys in chromatic order (F F# G G# A A# B C C# D D# E) to their effect */
static const uint8_t KEY2PX[12] = {PX_MUTE, PX_WARBLE, PX_STUTTER, PX_PAN, PX_REPEAT, PX_OCTAVE, PX_ECHO,
                                   PX_BUILD, PX_CHOP, PX_FLOOR, PX_RING, PX_JUMBLE};
const char *const BS_NAME[NBS] = {"major", "minor", "dorian", "mixolyd", "lydian", "phrygian", "harm min",
                                  "penta", "penta min", "chrom"};
const uint16_t BRAIN_SCALE[NBS] = {
    0x0AB5, /* major      C D E F G A B  */
    0x05AD, /* minor      C D Eb F G Ab Bb */
    0x06AD, /* dorian     C D Eb F G A Bb */
    0x06B5, /* mixolydian C D E F G A Bb */
    0x0AD5, /* lydian     C D E F# G A B */
    0x05AB, /* phrygian   C Db Eb F G Ab Bb */
    0x09AD, /* harm minor C D Eb F G Ab B */
    0x0295, /* penta      C D E G A */
    0x04A9, /* penta min  C Eb F G Bb */
    0x0FFF, /* chromatic */
};

int punch_of_key(int key)
{
    if (key < 0 || key >= 24)
        return -1;
    return KEY2PX[key % 12] + (key >= 12 ? PX_MEL : 0);
}

int punch_key_of(int fx)
{
    int k;
    if (!PX_VALID(fx))
        return -1;
    for (k = 0; k < 12; k++)
        if (KEY2PX[k] == (fx & 15))
            return k + (fx >= PX_MEL ? 12 : 0);
    return -1;
}

/* ------------------------------------------------------------- scales --- */
static int mask_len(uint16_t m)
{
    int n = 0;
    while (m) {
        n += m & 1u;
        m >>= 1;
    }
    return n;
}

static int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
/* a division by 12 out of line (the scales', every few notes; fm1-loom ceab2db): the open pi32v2 LLVM makes it a
 * 64-bit multiply, and inlined among the scale masks' 16-bit loads that now and then leaves a register a bit off
 * (felucca-bsp docs/CPU.md). Out of line only under it (build.py toolchain = "llvm": FM1B_TOOLCHAIN_LLVM); JieLi's
 * compiler divides, so there each is the expression its sites had, and JieLi's images stay byte for byte (up U10).
 * m12u: a plain % 12, for a value never negative at its sites */
#if FM1B_TOOLCHAIN_LLVM
static __attribute__((noinline)) int mod12(int x) { return (x % 12 + 12) % 12; }
static __attribute__((noinline)) int m12u(int x) { return x % 12; }
static __attribute__((noinline)) int fdiv12(int x) { return floor_div(x, 12); }
#else
#define mod12(x) (((x) % 12 + 12) % 12)
#define m12u(x) ((x) % 12)
#define fdiv12(x) floor_div((x), 12)
#endif
/* the same for more divisions by a constant (up U10 follow-up; the 64-bit multiply scan's two HITs on the open
 * LLVM's images, builds/LLVM_TRIAL.md section 3): gt_time's by GEN_TICKS (inlined in gt_step, beside the slope's 16-bit
 * v0 / v1; and its slope's by 99, which the -O2 build then put there) and the random lengths' % 9u (skip_plays,
 * inlined in resolve_set, and the ratchet, flam and gap draws).
 * Functions under the open LLVM only; under JieLi the expressions their sites had */
#if FM1B_TOOLCHAIN_LLVM
static __attribute__((noinline)) int32_t gtdiv(int32_t x) { return x / GEN_TICKS; }
static __attribute__((noinline)) uint32_t gtudiv(uint32_t x) { return x / GEN_TICKS; }
static __attribute__((noinline)) uint32_t mod9u(uint32_t x) { return x % 9u; }
static __attribute__((noinline)) int32_t gtd99(int32_t x) { return x / 99; }
#else
#define gtdiv(x) ((x) / GEN_TICKS)
#define gtudiv(x) ((x) / GEN_TICKS)
#define mod9u(x) ((x) % 9u)
#define gtd99(x) ((x) / 99)
#endif   /* (the out-of-line divisions end here: tests/host/seq_divs_test.sh reads floor_div .. this line) */

/* the note's degree (octave * scale length + index) from the key's tonic, snapping a note outside the
 * scale to the nearest scale note (ties go down) */
static int note_to_deg(int note, int key, uint16_t mask)
{
    int pc = mod12(note - key), d, idx = 0, i, oct;
    if (!(mask >> pc & 1u)) {
        for (d = 1; d < 12; d++) {
            if (mask >> m12u(pc - d + 12) & 1u) {
                note -= d;
                break;
            }
            if (mask >> m12u(pc + d) & 1u) {
                note += d;
                break;
            }
        }
        pc = mod12(note - key);
    }
    for (i = 0; i < pc; i++)
        idx += mask >> i & 1u;
    oct = fdiv12(note - key);
    return oct * mask_len(mask) + idx;
}

static int deg_to_note(int deg, int key, uint16_t mask)
{
    int len = mask_len(mask), oct = floor_div(deg, len), idx = deg - oct * len, pc = 0, i;
    for (i = 0; i < 12; i++)
        if (mask >> i & 1u) {
            if (idx == 0) {
                pc = i;
                break;
            }
            idx--;
        }
    return key + oct * 12 + pc;
}

static int clamp_note(int n) { return n < 0 ? 0 : n > 127 ? 127 : n; }
static uint16_t scale_mask(int scale) { return BRAIN_SCALE[scale >= 0 && scale < NBS ? scale : BS_CHROMATIC]; }
static int in_scale(int note, int key, uint16_t mask) { return mask >> mod12(note - key) & 1u; }

int scale_step(int note, int key, int scale, int steps)
{
    uint16_t mask = scale_mask(scale);
    key = mod12(key);
    return clamp_note(deg_to_note(note_to_deg(note, key, mask) + steps, key, mask));
}

int scale_snap(int note, int key, int scale) { return scale_step(note, key, scale, 0); }

int brain_shift(int note, int key, int scale, int degree, int mode)
{
    uint16_t mask;
    int d0;
    if (mode == 0 || degree == 0)
        return note;
    if (mode == 1)
        return scale_step(note, key, scale, degree);
    mask = scale_mask(scale);
    key = mod12(key);
    d0 = note_to_deg(60 + key, key, mask);    /* transpose only: the degree's distance from the tonic, in semitones */
    return clamp_note(note + deg_to_note(d0 + degree, key, mask) - deg_to_note(d0, key, mask));
}

/* ------------------------------------------------------------ helpers --- */
static uint32_t rng_next(uint32_t *r)
{
    uint32_t x = *r ? *r : 1;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *r = x;
}

static void midi(const seq_sink_t *o, uint8_t st, uint8_t d1, uint8_t d2)
{
    if (o->midi)
        o->midi(o->ctx, st, d1, d2);
}

static tpat_t *tpat(const seq_t *s, int t) { return &s->P->pat[t][s->ppat[t] < NPATT ? s->ppat[t] : 0]; }
static int pat_len(const tpat_t *p) { return p->len < 1 ? 1 : p->len > NSTEP ? NSTEP : p->len; }
/* the pattern's loop (a crop of it: pat_loop): its steps, and the one after p (wrapping at the loop's end) */
static int loop_len(const tpat_t *p)
{
    int f, e;
    pat_loop(p, &f, &e);
    return e - f;
}
static int loop_after(const tpat_t *p, int pos, int *wrapped)
{
    int f, e, n = pos + 1;
    pat_loop(p, &f, &e);
    if (n >= e || n < f) {
        n = f;
        if (wrapped)
            *wrapped = 1;
    }
    return n;
}
static int loop_before(const tpat_t *p, int pos)   /* the step before pos in the loop (wrapping at its start) */
{
    int f, e;
    pat_loop(p, &f, &e);
    return pos <= f || pos >= e ? e - 1 : pos - 1;
}
static int loop_from(const tpat_t *p)
{
    int f, e;
    pat_loop(p, &f, &e);
    return f;
}
static int is_drum(const seq_t *s, int t) { return t < NTRK && s->par[t][TP_ENGINE] == EG_DRUMLINE; }
/* a percussive track for the throws: the kit (the slice track that also was one went with cut 1, 2026-11-04) */
static int is_perc(const seq_t *s, int t) { return is_drum(s, t); }
static int ts_halves(const tpat_t *p) { return TS_HALVES[p->scale < NTS ? p->scale : TS_1]; }

float seq_tempo(const seq_t *s) { return s->ext ? s->ext_held : s->bpm; }

/* samples per sixteenth, Q8 */
static uint32_t six_q8(const seq_t *s)
{
    float bpm = s->ext ? s->ext_bpm : s->bpm, q;    /* (a clock in: its tick-by-tick tempo, not seq_tempo's steady one:
                                                     * the arps stay in phase with its ticks; up U6) */
    if (bpm < 20.0f)
        bpm = 20.0f;
    if (bpm > 300.0f)
        bpm = 300.0f;
    q = (float)SEQ_FS * 60.0f / bpm / 4.0f;
    return (uint32_t)(q * 256.0f);
}

uint32_t seq_step_q8(const seq_t *s, int trk)
{
    int sc = trk >= 0 && trk < NSEQT ? tpat(s, trk)->scale : TS_1;
    if (sc >= NTS)
        sc = TS_1;
    return six_q8(s) / 2u * TS_HALVES[sc];
}

int seq_bar_step(const seq_t *s) { return s->bar16 & 15; }

/* ----------------------------------------------------------- punch-in --- */
int punch_group_of(const seq_t *s, int trk) { return is_perc(s, trk) ? 0 : 1; }
static int grp_oct(const seq_t *s, int t) { return is_perc(s, t) ? 0 : PX_MEL; }

/* a punch-in effect in force on track t: sequenced ones reach the whole group, held ones the group or
 * the track they are aimed at */
static int fx_on(const seq_t *s, int t, int px)
{
    int bit;
    uint32_t b;
    if (t >= NTRK)
        return 0;
    bit = px + grp_oct(s, t);
    b = 1u << bit;
    if (s->punch_seq & b)
        return 1;
    if (!(s->punch_keys & b))
        return 0;
    return s->punch_tgt[bit] == 0xFF || s->punch_tgt[bit] == t;
}

uint32_t seq_punch_mask(const seq_t *s, int trk)
{
    uint32_t m = 0;
    int px;
    if (trk < 0 || trk >= NTRK)
        return 0;
    for (px = 0; px < NPUNCH; px++)
        if (fx_on(s, trk, px))
            m |= 1u << px;
    return m;
}

static int punch_muted(const seq_t *s, int t) { return fx_on(s, t, PX_MUTE); }

/* the sixteenth of the bar a step of track t falls on (its scale), or -1 between sixteenths */
static int step_six(const tpat_t *p, int step)
{
    int h = ts_halves(p) * step;
    return (h & 1) ? -1 : (h >> 1) & 15;
}

/* ------------------------------------------------------------- grooves --- */
static int groove_amount(const tpat_t *tp)
{
    int a = tp->groove;
    return a < -99 ? -99 : a > 99 ? 99 : a;
}

static int groove_roll(seq_t *s, int t, int range)   /* -range .. range */
{
    if (range <= 0)
        return 0;
    return (int)(rng_next(&s->t[t].rng) % (uint32_t)(2 * range + 1)) - range;
}

/* the step's timing offset, Q8: the groove's ticks on its sixteenth scaled by the pattern's amount, plus its nudge */
static int32_t step_off(seq_t *s, int t, int p, uint32_t L)
{
    const tpat_t *tp = tpat(s, t);
    const step_t *st = &tp->st[p];
    int32_t off = (int32_t)(L / PPS) * st->nudge;
    int six, amt, g = s->groove_type < NGROOVE ? s->groove_type : 0, tk;
    if (ts_halves(tp) == 1)
        off /= 2;                     /* a half-sixteenth step: a full nudge would swallow it */
    six = step_six(tp, p);
    amt = groove_amount(tp);
    if (six < 0 || !amt)
        return off;
    tk = GROOVE_T[g][six];
    if (GROOVE_RND_T >> g & 1u)
        tk = groove_roll(s, t, tk);
    off += (int32_t)(six_q8(s) / PPS) * tk * amt / 99;
    return off;
}

static int groove_vel(seq_t *s, int t, int p, int vel)
{
    const tpat_t *tp = tpat(s, t);
    int six = step_six(tp, p), amt = groove_amount(tp), g = s->groove_type < NGROOVE ? s->groove_type : 0, v;
    if (six >= 0 && amt) {
        v = GROOVE_V[g][six];
        if (GROOVE_RND_V >> g & 1u)
            v = groove_roll(s, t, v);
        vel += v * (amt < 0 ? -amt : amt) / 99;
    }
    return vel < 1 ? 1 : vel > 127 ? 127 : vel;
}

/* groove_vel on a Euclid pulse merged into the step (G7 same-pitch rule): the fixed tables only; a random type (it would
 * roll the track's generator again) leaves the pulse as it is */
static int groove_vel_fixed(seq_t *s, int t, int p, int vel)
{
    int g = s->groove_type < NGROOVE ? s->groove_type : 0;
    return GROOVE_RND_V >> g & 1u ? vel : groove_vel(s, t, p, vel);
}

/* ------------------------------------------------------------ MIDI notes --- */
/* a note on out on the track's channel, with MIDI OUT on (NOTES and the track's; a MIDI track's always: its notes
 * sound nowhere else), unless a key from MIDI in (or its player) is playing it: s->quiet */
static void midi_on(seq_t *s, int t, int note, int vel, const seq_sink_t *o)
{
    uint32_t *w, b = 1u << (note & 31);
    if (t >= NTRK || s->quiet ||
        (s->par[t][TP_ENGINE] != EG_MIDI && (!s->send_notes || !s->par[t][TP_CHAN])))
        return;
    for (int i = 0; i < SEQ_PENDING; i++) {      /* the same note's off pending: it no longer ends the new one */
        seq_off_t *e = &s->t[t].off[i];
        if (e->used && e->kind == OFF_NOTE && e->note == note)
            e->note = 0;                         /* (its off still ends the voice; no MIDI off from it) */
    }
    w = &s->player[t].sent[note >> 5 & 3];
    if (*w & b)                                  /* still on out there (a key, a step, a ratchet): off first, so a
                                                  * receiver hears two notes and each on has its off */
        midi(o, (uint8_t)(0x80 | (t & 15)), (uint8_t)note, 0);
    *w |= b;
    midi(o, (uint8_t)(0x90 | (t & 15)), (uint8_t)note, (uint8_t)vel);
}

/* its off: if its on went out (whatever MIDI OUT says now: a receiver never keeps a note hanging) */
static void midi_off(seq_t *s, int t, int note, const seq_sink_t *o)
{
    uint32_t *w, b = 1u << (note & 31);
    if (t >= NTRK)
        return;
    w = &s->player[t].sent[note >> 5 & 3];
    if (*w & b) {
        *w &= ~b;
        midi(o, (uint8_t)(0x80 | (t & 15)), (uint8_t)note, 0);
    }
}

/* --------------------------------------------------------- note offs --- */
static void fire_off(seq_t *s, int t, seq_off_t *e, const seq_sink_t *o)
{
    e->used = 0;
    s->t[t].off_mask &= (uint16_t)~(1u << (e - s->t[t].off));
    switch (e->kind) {
    case OFF_PUNCH:
        s->punch_seq &= ~(1u << e->tag);
        break;
    case OFF_DRUM:
        if (o->drum_off)
            o->drum_off(o->ctx, t, (int)e->note - 1);
        if (e->note >= 1 && e->note <= NDRUM)   /* its MIDI note ends with it (midi_off: if it went out) */
            midi_off(s, t, GM_DRUM[e->note - 1], o);
        break;
    default:
        if (o->note_off)
            o->note_off(o->ctx, t, e->tag);
        if (e->note)
            midi_off(s, t, e->note, o);
        break;
    }
}

static void add_off(seq_t *s, int t, uint32_t tag, int kind, int note, uint32_t at_q8, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    seq_off_t *e = 0, *soon = 0;
    uint32_t m;
    for (m = tr->off_mask; m; m &= m - 1u) {   /* the pending ones (off_mask: their used flags) */
        seq_off_t *c = &tr->off[__builtin_ctz(m)];
        if (c->tag == tag && c->kind == kind) {   /* the same note again: its off moves */
            e = c;
            break;
        }
        if (!soon || c->off_at < soon->off_at)
            soon = c;
    }
    if (!e && (~(uint32_t)tr->off_mask & ((1u << SEQ_PENDING) - 1u)))   /* else the first free one */
        e = &tr->off[__builtin_ctz(~(uint32_t)tr->off_mask)];
    if (!e) {                         /* full: the soonest goes now */
        fire_off(s, t, soon, o);
        e = soon;
    }
    e->off_at = at_q8 < SEQ_DUE ? SEQ_DUE : at_q8;
    e->tag = tag;
    e->kind = (uint8_t)kind;
    e->note = (uint8_t)note;
    e->used = 1;
    tr->off_mask |= (uint16_t)(1u << (e - tr->off));
    tr->off_ahead |= (uint16_t)(1u << (e - tr->off));
}

static void cancel_offs(seq_t *s, int t, const seq_sink_t *o)   /* everything pending goes off now */
{
    uint32_t m;
    while ((m = s->t[t].off_mask) != 0u)      /* (lowest first, as they were scanned) */
        fire_off(s, t, &s->t[t].off[__builtin_ctz(m)], o);
}

/* ----------------------------------------------------------- the brain --- */
static int brain_deg(const seq_t *s) { return (int8_t)s->brain_deg; }

static int low_note(const uint8_t *nt, int n)   /* the lowest of n notes (0s skipped), 0 none */
{
    int lo = 0;
    for (int i = 0; i < n; i++)
        if (nt[i] && (!lo || nt[i] < lo))
            lo = nt[i];
    return lo;
}
/* the track the conductor takes its chords from (FOLLOW), -1 none */
static int brain_src(const seq_t *s) { return s->brain_src >= 1 && s->brain_src <= NTRK ? s->brain_src - 1 : -1; }
#if MOD_SONG && SONG_LIVE
#define BRAIN_Q0(s) ((s)->brain_q = 0u)   /* a chord set from notes, a root, the key: no player's quality (seq.h brain_q) */
#else
#define BRAIN_Q0(s) ((void)0)
#endif
/* a track follows: routed, and not the track the chords come from (it would move itself) */
static int brain_follows(const seq_t *s, int t) { return t < NTRK && s->par[t][TP_BRAIN] && t != brain_src(s); }

/* ------------------------------------------------------- the chord --- */
/* the active chord is up to SN notes packed in one word, ascending, 0 = none (seq.h brain_chord) */
static int chord_n(uint32_t w)
{
    int n = 0;
    for (int i = 0; i < SN; i++)
        n += (w >> (8 * i) & 0xFFu) != 0u;
    return n;
}
static uint32_t chord_word(const uint8_t *nt, int n)   /* ascending, no duplicates, packed (a write's whole value) */
{
    uint8_t t[SN];
    int m = 0, k = 0;
    uint32_t w = 0;
    for (int i = 0; i < n && m < SN; i++)
        if (nt[i])
            t[m++] = nt[i];
    for (int i = 1; i < m; i++) {
        uint8_t v = t[i];
        int j = i;
        while (j > 0 && t[j - 1] > v)
            t[j] = t[j - 1], j--;
        t[j] = v;
    }
    for (int i = 0; i < m; i++)
        if (!k || t[i] != t[k - 1])
            t[k++] = t[i];
    for (int i = 0; i < k; i++)
        w |= (uint32_t)t[i] << (8 * i);
    return w;
}
/* the chord a single root sets: the root and its third and fifth in the conductor's scale (a diatonic triad) */
static void brain_chord_of_root(seq_t *s, int root)
{
    uint8_t t[3];
    BRAIN_Q0(s);
    if (root < 1 || root > 127) {
        s->brain_chord = 0;
        return;
    }
    t[0] = (uint8_t)root;
    t[1] = (uint8_t)scale_step(root, s->brain_key, s->brain_scale, 2);
    t[2] = (uint8_t)scale_step(root, s->brain_key, s->brain_scale, 4);
    s->brain_chord = chord_word(t, 3);
}
/* the chord the conductor's own state implies (a scene stores no chord): the triad on its degree */
static void brain_chord_from_deg(seq_t *s)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int key = s->brain_key % 12, base = note_to_deg(60 + key, key, mask);
    brain_chord_of_root(s, deg_to_note(base + brain_deg(s), key, mask));
}
/* the chord an event sets: 2..SN notes are the chord as played; one note is its diatonic triad */
static void brain_set_chord(seq_t *s, const uint8_t *nt, int n)
{
    int m = 0, root = 0;
    for (int i = 0; i < n && i < SN; i++)
        if (nt[i]) {
            if (!m)
                root = nt[i];
            m++;
        }
    if (!m)
        return;                          /* (a rest keeps the chord it heard: as the degree does) */
    if (m == 1)
        brain_chord_of_root(s, root);
    else {
        BRAIN_Q0(s);
        s->brain_chord = chord_word(nt, n);
    }
}

/* harmony: a note onto the active chord */
static int chord_snap(int note, uint32_t w)          /* the nearest tone, register kept, ties down */
{
    int best = note, bd = 128;
    for (int i = 0; i < SN; i++) {
        int t = (int)(w >> (8 * i) & 0xFFu), c;
        if (!t)
            continue;
        c = note - mod12(note - t);      /* the tone at or under the note */
        for (int k = 0; k < 2; k++, c += 12) {
            int d = c > note ? c - note : note - c;
            if (d < bd || (d == bd && c < best))
                best = c, bd = d;
        }
    }
    return clamp_note(best);
}
static int chord_deg(int note, uint32_t w, int key, int scale)   /* the scale's degree picks a chord tone */
{
    uint16_t mask = scale_mask(scale);
    int n = chord_n(w), len = mask_len(mask), idx, tone;
    if (n < 1)
        return note;
    if (len < 1)
        len = 1;
    idx = note_to_deg(note, key % 12, mask) % len;
    if (idx < 0)
        idx += len;
    tone = (int)(w >> (8 * (idx % n)) & 0xFFu);
    return clamp_note(tone + 12 * floor_div(note - tone + 6, 12));   /* the octave nearest the note */
}

/* a routed track's note through the brain (steps and live keys alike) */
static int brain_note(const seq_t *s, int t, int note)
{
    int mode = brain_follows(s, t) ? s->par[t][TP_BRAIN] : 0;
    if (!mode)
        return note;
    if (mode >= BM_HARMONY) {
        uint32_t w = s->brain_chord;                  /* (one read: a chord never changes halfway through) */
        if (w)
            return mode == BM_HARMONY ? chord_snap(note, w)
                                      : chord_deg(note, w, s->brain_key, s->brain_scale);
        mode = BM_DIATONIC;                           /* no chord yet: as before harmony */
    }
    return brain_shift(note, s->brain_key, s->brain_scale, brain_deg(s), mode);
}

#ifdef PLAT_HOST
int seq_brain_note(const seq_t *s, int t, int note) { return brain_note(s, t, note); }   /* (host.c: expect brainnote) */
#endif
/* the degree a chord root sets: its distance in scale degrees from the tonic in middle C's octave */
static void brain_set_root(seq_t *s, int root)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int d = note_to_deg(root, s->brain_key, mask) - note_to_deg(60 + s->brain_key, s->brain_key, mask);
    d = d < -64 ? -64 : d > 63 ? 63 : d;
    s->brain_deg = (uint8_t)(int8_t)d;
}

/* the degree a FOLLOW track's note sets: its place in the scale whatever its octave, the nearer way (in C major a
 * G is 4 down, an F 3 up), so a bass line moves the others as little as a chord would */
static void brain_set_near(seq_t *s, int root)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int n = mask_len(mask), d = note_to_deg(root, s->brain_key, mask) - note_to_deg(60 + s->brain_key, s->brain_key, mask);
    if (n < 1)
        n = 7;
    d = ((d % n) + n) % n;
    if (d > n / 2)
        d -= n;
    s->brain_deg = (uint8_t)(int8_t)d;
}

/* a player's chord change (its harmony hook, gen_eng_t): the degree from the root, the nearer way (brain_set_near), the chord
 * as given, one aligned write (a listener reads it whole), and its quality q (style.h SQ_*: brain_q = q + 1; -1 none), so the
 * Chords player colours it at its own complexity (the word's lowest note is the root). (The Bass's hook: unused where the
 * song machine is held back) */
static __attribute__((unused)) void brain_set_prog(seq_t *s, int root, uint32_t chord_word, int q)
{
    brain_set_near(s, root);
#if MOD_SONG && SONG_LIVE
    s->brain_q = (uint8_t)(q >= 0 && q < NSQ ? q + 1 : 0);
#else
    (void)q;
#endif
    s->brain_chord = chord_word;
}
#if SEQ_FUGUE
void seq_brain_prog(seq_t *s, int root, uint32_t w, int q) { brain_set_prog(s, root, w, q); }   /* (the fugue's hook, fugue_glue.c) */
#endif

/* the lowest SN keys of a held set (bit note), ascending: what a held chord plays */
static int held_notes(const uint32_t *phys, uint8_t *out)
{
    int n = 0;
    for (int w = 0; w < 4 && n < SN; w++)
        for (int i = 0; i < 32 && n < SN; i++)
            if (phys[w] >> i & 1u)
                out[n++] = (uint8_t)(w * 32 + i);
    return n;
}

/* an event that sets the chord from a root or from the notes played: the degree stays the lowest note's */
static void brain_set_root_notes(seq_t *s, const uint8_t *nt, int n)
{
    int lo = low_note(nt, n);
    if (!lo)
        return;
    brain_set_root(s, lo);
    brain_set_chord(s, nt, n);
}
static void brain_set_near_notes(seq_t *s, const uint8_t *nt, int n)
{
    int lo = low_note(nt, n);
    if (!lo)
        return;
    brain_set_near(s, lo);
    brain_set_chord(s, nt, n);
}

/* the BRAIN track's knobs: key / scale taken when they change (a scene may have set the sequencer's own); E1 the
 * FOLLOW track (0 off, 1..8: its notes set the chords), E4 the link track (0 off, 1..8) */
static void brain_follow_par(seq_t *s)
{
    const uint8_t *e = &s->par[AUX_BRAIN][TP_E1];
    uint16_t route = 0;
    int t;
    s->brain_src = e[0] <= NTRK ? e[0] : 0;
    s->brain_link = e[3] <= NTRK ? e[3] : 0;
    if (e[1] != s->brain_seen[1])
        s->brain_key = (uint8_t)(e[1] % 12);
    if (e[2] != s->brain_seen[2])
        s->brain_scale = e[2] < NBS ? e[2] : BS_MAJOR;
    if (e[1] != s->brain_seen[1] || e[2] != s->brain_seen[2] || !s->brain_chord)
        brain_chord_from_deg(s);              /* a key or scale change moves the harmony with it */
    for (t = 0; t < 4; t++)
        s->brain_seen[t] = e[t];
    for (t = 0; t < NTRK; t++)
        if (brain_follows(s, t) && !is_drum(s, t))
            route |= (uint16_t)(1u << t);
    s->brain_route = route;
}

/* the tonality component on a note (tv = the option 0..9; 0 and 1 are the brain's business, see fire_notes) */
static int tonal(seq_t *s, int t, int note, int tv)
{
    int key = s->brain_key, sc = s->brain_scale < NBS ? s->brain_scale : BS_MAJOR, n;
    uint16_t mask = scale_mask(sc);
    switch (tv) {
    case 2: return note + 12;                                           /* octave up */
    case 3: return in_scale(note + 7, key, mask) ? note + 7 : scale_snap(note + 7, key, sc);   /* fifth up */
    case 4:                                                             /* third up: 4 or 3 by the scale */
        if (in_scale(note + 4, key, mask))
            return note + 4;
        if (in_scale(note + 3, key, mask))
            return note + 3;
        return scale_snap(note + 4, key, sc);
    case 5: return note + 1;
    case 6: return note - 1;
    case 7: case 8: case 9:                                             /* quantize 33 / 66 / 100 % */
        n = tv == 9 ? 100 : tv == 8 ? 66 : 33;
        if ((int)(rng_next(&s->t[t].rng) % 100u) < n)
            return scale_snap(note, key, sc);
        return note;
    default: return note;
    }
}

/* the pitch a step's note sounds now on synth track t (fire_notes' transforms: the TONALITY trick and the brain, with the
 * chord in force now), without the OCTAVE throw (a Euclid pulse takes it too), a ramp, a skip or a quantize roll: the Euclid
 * bake's same-pitch rule (main loop) */
int seq_step_pitch(const seq_t *s, int t, const step_t *st, int note)
{
    int tv = st->comp == SC_TONALITY ? st->cval : st->comp2 == SC_TONALITY ? st->cval2 : -1;
    if (t < 0 || t >= NSEQT)
        return note;
    if (tv == 1)
        note = brain_follows(s, t) ? brain_shift(note, s->brain_key, s->brain_scale, brain_deg(s), 2) : note;
    else if (tv != 0)
        note = brain_note(s, t, note);
    if (tv >= 2 && tv <= 6)                 /* (the fixed ones: 7..9 roll, and tonal's rng is not touched for these) */
        note = tonal((seq_t *)s, t, note, tv);
    return clamp_note(note);
}

/* ------------------------------------------------------------- emitting --- */
/* ALL NOTES OFF: every note still on out there ends (a key let go on a track that turned into a kit, an off the key
 * ring dropped: nothing else would end them) */
static void midi_flush(seq_t *s, const seq_sink_t *o)
{
    for (int t = 0; t < NTRK; t++)
        for (int w = 0; w < 4; w++)
            for (int i = 0; s->player[t].sent[w] && i < 32; i++)
                if (s->player[t].sent[w] >> i & 1u)
                    midi_off(s, t, w * 32 + i, o);
}

/* a note of a synth track with a scheduled off */
static void emit_note(seq_t *s, int t, int note, int vel, int glide_ms, uint32_t tag, uint32_t len_q8,
                      const seq_sink_t *o)
{
    if (o->note_on)
        o->note_on(o->ctx, t, note, vel, glide_ms, tag);
    midi_on(s, t, note, vel, o);
    add_off(s, t, tag, OFF_NOTE, note, len_q8, o);
}

/* the player in force on track t: the pages' rule (plpages.h plp_eff), so a stale GRIDS on a synth or ARP on a kit reads OFF
 * here too. Every player read of the sequencer goes through these (random, the generators, the keys) */
static int gen_pl(const seq_t *s, int t, int stored) { return plp_eff(t < NTRK && is_drum(s, t) ? PLK_KIT : PLK_SYNTH, stored); }
#if MOD_SONG
/* (the song machine: a machine scene's player for tracks 1-4, seq/mach.h mach_pl, read from the block at use; the scene
 * playing is the one in force, so a cued scene's player starts on its bar line's sixteenth) */
static __attribute__((noinline)) int gen_eff(const seq_t *s, int t)   /* (out of line: ~20 callers; inlined it cost ~3 KB) */
{
    return t >= 0 && t < NTRK ? gen_pl(s, t, mach_pl(&s->P->mach, s->scene, t, s->par[t][TP_PLAYER])) : PL_OFF;
}
/* the machine scene's settings of track t in force over its record's (speed, entropy, seed), 0 none: a compose scene, a
 * track past 4 */
static const mach_trk_t *gen_mtrk(const seq_t *s, int t)
{
    int sc = s->scene;
    return t >= 0 && t < MACH_NTRK && mach_scene(&s->P->mach, sc) ? &s->P->mach.sc[sc].trk[t] : 0;
}
#else
static __attribute__((noinline)) int gen_eff(const seq_t *s, int t) { return t >= 0 && t < NTRK ? gen_pl(s, t, s->par[t][TP_PLAYER]) : PL_OFF; }
#endif

/* a player's knob as it plays (sm B5): a lock's value over the track's own. The players read the track's parameters, and a
 * lock reaches the engine only (the sink's lock: synth_lock, which no player reads), so lock_put keeps the players' here too:
 * the arp's and the strum's knobs and random's (TP_P1..TP_AP4, TP_RUP). TP_PLAYER is no lock's (ui.c: a player change is not
 * motion, the lock editor has no Players page) */
_Static_assert(TP_AP4 - TP_P1 + 2 == SEQ_NPLK, "the players' lockable knobs: TP_P1..TP_AP4, then TP_RUP");
static int plk_slot(int p) { return p >= TP_P1 && p <= TP_AP4 ? p - TP_P1 : p == TP_RUP ? SEQ_NPLK - 1 : -1; }
static __attribute__((noinline)) int pl_par(const seq_t *s, int t, int p)
{
    int k = plk_slot(p);
    return k >= 0 && t >= 0 && t < NTRK && s->plk[t][k] ? s->plk[t][k] - 1 : s->par[t][p];
}
static void plk_set(seq_t *s, int t, int p, int v)   /* (lock_put, lane_forget: as the engine's lock, LOCK_NONE the knob's) */
{
    int k = plk_slot(p);
    if (k >= 0 && t >= 0 && t < NTRK)
        s->plk[t][k] = (uint8_t)(v == LOCK_NONE ? 0 : v + 1);
}

/* ---------------------------------------------------------------- random --- */
/* a track whose player is PL_RAND (its steps generate notes; seq.c rand_notes): a synth's, as plp_eff reads it (a kit reads
 * a stored 4 as OFF) */
static int rand_track(const seq_t *s, int t) { return gen_eff(s, t) == PL_RAND; }
/* streams of a step's draws: independent numbers from the same seed and step */
enum { ST_NOTE, ST_PITCH, ST_OCT, ST_TIME, ST_TIME2, ST_VEL, ST_VEL2, ST_GATE, ST_GATE2 };
static uint32_t st_hash(uint32_t x)              /* a 32-bit avalanche (splitmix's) */
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
/* the phrase is a function of the seed and the generator step only: a frozen seed repeats exactly */
static uint32_t st_rand(uint32_t seed, uint8_t step, int stream)
{
    return st_hash(seed ^ st_hash((uint32_t)step * 0x9E3779B9u + (uint32_t)stream * 0x85EBCA6Bu));
}
/* a 0..100 chance (the knobs are 0..127: the same reading as PK_PCT's display) */
static int st_pct(int v) { return (v * 100 + 63) / 127; }
/* the pool a random track's pattern picks its pitches from (pattern.h LANE_POOL), cached by lane_epoch */
static uint16_t rand_pool(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int pat = s->ppat[t] < NPATT ? s->ppat[t] : 0;
    if (tr->st_pool_lane != 0xFF && tr->st_pool_epoch == lane_epoch) {
        const lane_t *l = &s->P->lane[tr->st_pool_lane];
        if (l->used && l->param == LANE_POOL && l->trk == t && l->pat == pat)
            return (uint16_t)(l->val[0] | (uint16_t)(l->val[1] & 0x0Fu) << 8);
    }
    {
        int k = lane_find(s->P->lane, t, pat, LANE_POOL);
        tr->st_pool_lane = (uint8_t)(k < 0 ? 0xFF : k);
        tr->st_pool_epoch = lane_epoch;
        return k < 0 ? 0u : lane_pool_get(s->P->lane, t, pat);
    }
}
/* a generator cycle ends: the phrase seeds move on, each at its knob's chance; 0 % keeps them, so it repeats */
static void rand_wrap(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    tr->st_cyc = 0;
    tr->st_cycle++;
    if (st_hash(tr->st_seed_pit + tr->st_cycle * 0x9E3779B9u) % 100u < (uint32_t)st_pct(pl_par(s, t, TP_P2)))
        tr->st_seed_pit = st_hash(tr->st_seed_pit ^ 0xA5A5A5A5u ^ tr->st_cycle);
    if (st_hash(tr->st_seed_rh + tr->st_cycle * 0x85EBCA6Bu) % 100u < (uint32_t)st_pct(pl_par(s, t, TP_P3)))
        tr->st_seed_rh = st_hash(tr->st_seed_rh ^ 0x5A5A5A5Au ^ tr->st_cycle);
}
/* the generator's step: begin is before the step fires, end after it (rests and mutes move it too) */
static void rand_begin(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int len = pl_par(s, t, TP_AP2);
    if (len < 1) len = 1;
    if (len > NSTEP) len = NSTEP;
    if (tr->st_cyc >= len)                    /* (the length may have been turned down while it played) */
        rand_wrap(s, t);
    tr->st_step = tr->st_cyc;
}
static void rand_end(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int len = pl_par(s, t, TP_AP2);
    if (len < 1) len = 1;
    if (len > NSTEP) len = NSTEP;
    if (++tr->st_cyc >= len)
        rand_wrap(s, t);
}
/* random's phrase from its start: the seeds of track t, the generator step, no pool lane cached, no covered note (a reset
 * track, and a track entering or leaving random). Only seq_trk_t's st_* fields: a generator's state is seq.gen[t] */
static void rand_rt_reset(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    tr->st_seed_pit = st_hash(0x1234567u ^ (uint32_t)(t + 1) * 0x9E3779B9u);
    tr->st_seed_rh = st_hash(0x89ABCDEFu ^ (uint32_t)(t + 1) * 0x85EBCA6Bu);
    tr->st_cycle = 0;
    tr->st_cyc = 0;
    tr->st_step = 0;
    tr->st_pool_epoch = 0;
    tr->st_pool_lane = 0xFF;
    tr->st_cover = 0;
    tr->st_last_note = 0;
}
/* track t leaves the random player (seq.h): its phrase state reset and its pools (pattern.h LANE_POOL, one lane a pattern)
 * freed, so no lane stays taken that nothing shows. The ONE leave-random reset: players_follow_par calls it when the
 * player in force stops being random (the UI's player write, an engine turned kit, a preset); the UI may call it too
 * (a second call finds nothing to free) */
void seq_rand_leave(seq_t *s, int t)
{
    if (t < 0 || t >= NTRK)
        return;
    rand_rt_reset(s, t);
    lane_pool_free(s->P->lane, t);
}
/* a random step's note: one pitch class from the pool, an octave in the range, the knobs' velocity and gate */
/* a step's note as it plays: its ramp, the step's tonality option tv (0 ignores the progression, 1 transposes only,
 * 2.. the brain then a move by the scale), the octave throw; a written note and a random step's the same way */
static int step_note(seq_t *s, int t, int note, int tv)
{
    const seq_trk_t *tr = &s->t[t];
    if (tr->ramp_deg)
        note = scale_step(note, s->brain_key, s->brain_scale, tr->ramp_deg);
    if (tv == 1)                      /* transpose only: chromatic by the brain's degree (a routed track) */
        note = brain_follows(s, t) ? brain_shift(note, s->brain_key, s->brain_scale, brain_deg(s), 2) : note;
    else if (tv != 0)                 /* 0 = ignore the progression: this step sits out the brain */
        note = brain_note(s, t, note);
    if (tv >= 2)
        note = tonal(s, t, note, tv);
    if (fx_on(s, t, PX_OCTAVE))
        note -= 12;
    return clamp_note(note);
}
static void rand_notes(seq_t *s, int t, const step_t *st, int p, int ratchet, int vel, uint32_t len_q8, int glide,
                       int tv, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    int src = st->note[0] ? st->note[0] : 60, pc = -1, lo, oct, note;
    uint32_t tag;
    if (tr->st_cover) {                       /* a pulse's covered step: the note that fired stays */
        if (!tr->st_last_note)
            return;
        note = tr->st_last_note;
        vel = tr->st_last_vel;
        len_q8 = tr->st_last_len;
    } else {
        uint16_t pool = rand_pool(s, t);
        if (st_hash(tr->st_seed_rh + (uint32_t)tr->st_step * 0x9E3779B9u) % 100u >= (uint32_t)st_pct(pl_par(s, t, TP_P1))) {
            tr->st_last_note = 0;             /* a rest: a pulse over it stays silent */
            return;
        }
        if (!pool)
            pool = 0x0FFFu;                   /* no pool picked: every pitch class */
        {
            int n = __builtin_popcount(pool & 0x0FFFu);
            uint32_t idx = st_rand(tr->st_seed_pit, tr->st_step, ST_PITCH) % (uint32_t)(n ? n : 1);
            for (int b = 0; b < 12; b++)
                if (pool >> b & 1u) {
                    if (!idx--) {
                        pc = b;
                        break;
                    }
                }
        }
        if (pc < 0)
            pc = src % 12;
        lo = rand_oct_lo(pl_par(s, t, TP_P4));
        oct = (int)(st_rand(tr->st_seed_pit, tr->st_step, ST_OCT) % (uint32_t)(lo + rand_oct_hi(pl_par(s, t, TP_RUP)) + 1)) - lo;
        note = clamp_note((src / 12 + oct) * 12 + pc);   /* the slot's note sets the register (C4 for an implicit one) */
        note = step_note(s, t, note, tv);     /* the step's options, as a written note's */
        if (vel < 1)
            vel = 100;
        if (!len_q8)
            len_q8 = tr->step_q8 / 2u;
        if (st_rand(tr->st_seed_rh, tr->st_step, ST_VEL) % 100u < (uint32_t)st_pct(pl_par(s, t, TP_AP3))) {
            vel = vel * (int)(50u + st_rand(tr->st_seed_rh, tr->st_step, ST_VEL2) % 101u) / 100;
            vel = vel < 1 ? 1 : vel > 127 ? 127 : vel;
        }
        if (st_rand(tr->st_seed_rh, tr->st_step, ST_GATE) % 100u < (uint32_t)st_pct(pl_par(s, t, TP_AP4))) {
            len_q8 = len_q8 / 100u * (10u + st_rand(tr->st_seed_rh, tr->st_step, ST_GATE2) % 191u);
            if (!len_q8)
                len_q8 = 1;
        }
        if (!len_q8)
            len_q8 = 1;
        tr->st_last_note = (uint8_t)note;     /* a pulse's covered steps repeat these */
        tr->st_last_vel = (uint8_t)vel;
        tr->st_last_len = len_q8;
    }
    tag = TAG_STEP | (uint32_t)(p * 16 + ratchet * 1024);
    emit_note(s, t, note, vel, glide, tag, len_q8, o);
    tr->last_note[0] = (uint8_t)note;
    tr->last_step = (uint8_t)p;
    tr->last_vel = (uint8_t)vel;
    tr->last_glide = (uint8_t)(glide > 255 ? 255 : glide);
    if (!ratchet && t == brain_src(s))
        brain_set_near_notes(s, tr->last_note, 1);   /* a random FOLLOW source still sets the chords */
}

/* a drum hit semi semitones from its key's pitch (a step's note), through the drum punch-in FX (pitch, short, long); len_q8 > 0 schedules its drum_off (the gated and
 * loop play modes end with it; a hit of the same sound under the same tag moves the off), 0 = the key holds it */
/* a kit track's place among the kits (its scene mutes: kmute[kit_slot]), -1 past NKITM */
static int kit_slot(const seq_t *s, int t)
{
    int k = 0;
    for (int i = 0; i < t; i++)
        k += is_drum(s, i);
    return k < NKITM ? k : -1;
}
static int kit_muted(const seq_t *s, int t, int sound)
{
    int k = kit_slot(s, t);
    return k >= 0 && (s->kmute[k] >> sound & 1u);
}
static void emit_drum(seq_t *s, int t, int sound, int vel, int semi, uint32_t tag, uint32_t len_q8, const seq_sink_t *o)
{
    if (sound < 0 || sound >= NDRUM)
        return;
    if (tag != TAG_KEY && kit_muted(s, t, sound)) {   /* a kit sound the scene mutes: the pump hears it, nothing sounds */
        if (o->ghost)
            o->ghost(o->ctx, t, sound, vel);
        return;
    }
    if (o->drum)
        o->drum(o->ctx, t, sound, vel, semi + (fx_on(s, t, PX_OCTAVE) ? 12 : 0),
                (fx_on(s, t, PX_CHOP) ? SEQ_SG_SHORT : 0) | (tag == TAG_GEN ? s->gen_sg : 0),
                fx_on(s, t, PX_RING));
    midi_on(s, t, GM_DRUM[sound], vel, o);   /* the MIDI note: off with the hit's (fire_off), or with its key */
    if (!len_q8 && tag != TAG_KEY)
        midi_off(s, t, GM_DRUM[sound], o);
    if (len_q8)
        add_off(s, t, tag | (uint32_t)sound, OFF_DRUM, sound + 1, len_q8, o);
}

/* ------------------------------------------------------------ generators --- */
/* The STARS player (constellation.h): a tick train of 24 ticks a sixteenth (96 PPQN) for each track that has it. The ticks
 * are NOT in seq_until_event: they are caught up in seq_advance (gen_ticks), so a generator splits no render block and a
 * note starts 0 to one stretch late. Each track has its own cursor (sixteenth s, tick k) and a signed Q8 countdown (dec()
 * would saturate a late tick's lateness away). The time of tick k of sixteenth s is recomputed from the sixteenth timer
 * every time the cursor steps, so nothing accumulates:
 *     T(s,k) = B(s) + k * tq + o0 + (o1 - o0) * k / 24
 * B(s) the start of sixteenth s, tq a tick, o0 and o1 the groove offsets of sixteenths s and s + 1 (step_off's own
 * expression): interpolating across the sixteenth keeps the ticks in order even at swing +99. */
#ifndef GEN_TRACE
#define GEN_TRACE(s, t, g) ((void)0)           /* the tests hook it (tests/host/gen_harness.h) */
#endif

/* (gen_pl, gen_eff: the player in force, above the random player) */
static int gen_runs(const seq_t *s, int t) { return plp_runs(gen_eff(s, t)); }
/* the track's steps make no notes, ghosts or pulses (G1: the jumps, the locks and the playhead go on): a running generator
 * supersedes them, except a EUCLID layer (G7), whose steps play under it unless it REPLACEs them with a generator on (eu_repl,
 * kept current by gen_eu_sync, which fire_step calls first) */
#if MOD_SONG && SONG_LIVE
/* an unbaked machine scene holds no pattern (spec section 3): track t's (1-4) pattern there makes no notes, whatever the
 * player (live, off, the arp lead), and its locks and lock lanes are not applied (apply_locks); its jumps and playhead run.
 * A baked track's pattern plays (song machine Task 14; Task 3 concern 2; review I2) */
static int mach_nopat(const seq_t *s, int t)
{
    const mach_trk_t *m = gen_mtrk(s, t);
    return m && !m->baked;
}
#else
#define mach_nopat(s, t) 0
#endif
static int gen_steps_off(const seq_t *s, int t)
{
    int pl = gen_eff(s, t);
    if (mach_nopat(s, t))
        return 1;
    if (!plp_runs(pl))
        return 0;
    if (!plp_layers_steps(pl))
        return 1;
    return s->gen[t].ready && s->gen[t].pl == pl && s->gen[t].eu_repl;
}

#define GEN_UNUSED __attribute__((unused))   /* a helper the next part starts calling */

/* The engines the sequencer runs besides STARS, one table row each (Parts B to D fill their row; the rows below are stubs).
 *   compile: the track's record into the engine's parameters; called on the first due tick and whenever the signature (record,
 *            key, scale, kit) changed. It may clear ready to ask for init. ready is 0 when there are no
 *            parameters yet: it must then ignore whatever the engine words hold.
 *   init:    the state from the parameters and the seed (RESET and RESTART); acc is not its business.
 *   call:    one due call: a division boundary, a PRESET's fire_now, or for GRIDS a 32nd (cursor tick 0 and 12).
 *   release: the engine's own held-note bookkeeping is gone (gen_held_clear); 0 when it keeps none.
 *   harmony: the player sets the conductor's chord itself (brain_set_prog) when its track is the FOLLOW source: called once per
 *            song position n before any track's tick n is served (gens_harmony), so its notes then set no chord; 0 when its
 *            notes set the chord, as a step's do. Bounded work: a chord changes at a boundary, not per tick. */
typedef void (*gen_harm_fn)(seq_t *s, int t, uint32_t n);
typedef struct {
    void (*compile)(seq_t *s, int t);
    void (*init)(seq_t *s, int t);
    void (*call)(seq_t *s, int t, const seq_sink_t *o);
    void (*release)(seq_t *s, int t);
    void (*harmony)(seq_t *s, int t, uint32_t n);
} gen_eng_t;
static void gen_stub_compile(seq_t *s, int t) { (void)s; (void)t; }
static void gen_stub_init(seq_t *s, int t) { (void)s; (void)t; }
static void gen_stub_call(seq_t *s, int t, const seq_sink_t *o) { (void)s; (void)t; (void)o; }
#if MOD_SONG && SONG_LIVE
static void grv_compile(seq_t *s, int t);   /* (the GROOVE row: below gen_play_hit) */
static void grv_init(seq_t *s, int t);
static void grv_call(seq_t *s, int t, const seq_sink_t *o);
#define GRV_ROW {grv_compile, grv_init, grv_call, 0, 0}
static void bas_compile(seq_t *s, int t);   /* (the BASS row: below the Groove's) */
static void bas_init(seq_t *s, int t);
static void bas_call(seq_t *s, int t, const seq_sink_t *o);
static void bas_harmony(seq_t *s, int t, uint32_t n);
#define BAS_ROW {bas_compile, bas_init, bas_call, 0, bas_harmony}
static void chd_compile(seq_t *s, int t);   /* (the CHORDS row: below the Bass's) */
static void chd_init(seq_t *s, int t);
static void chd_call(seq_t *s, int t, const seq_sink_t *o);
static void chd_release(seq_t *s, int t);
#define CHD_ROW {chd_compile, chd_init, chd_call, chd_release, 0}
#else
#define GRV_ROW {gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0}   /* (held back: a stored 12 reads OFF, no call reaches it) */
#define BAS_ROW {gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0}   /* (held back: a stored 10 reads OFF) */
#define CHD_ROW {gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0}   /* (held back: a stored 11 reads OFF) */
#endif
#if SEQ_FUGUE
static void fug_compile(seq_t *s, int t);   /* (the FUGUE row: below fg_due; fugue Task 5b) */
static void fug_init(seq_t *s, int t);
static void fug_call(seq_t *s, int t, const seq_sink_t *o);
static void fug_release(seq_t *s, int t);
#define FUG_ROW {fug_compile, fug_init, fug_call, fug_release, fug_harmony}   /* (its hook: fugue_glue.c, Task 6) */
#elif MOD_FUGUE
#define FUG_ROW {gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0}   /* (held back: a stored 13 reads OFF, plp_eff; no call
                                                      * reaches it) */
#endif
#ifndef GEN_ENG_QUAL
#define GEN_ENG_QUAL const            /* the tests that plug stub engines in define it empty before they include this file */
#endif
/* indexed pl - PL_STARS: STARS .. GROOVE (.. FUGUE, with the fugue module) are contiguous, in picker order (plpages.h's static
 * asserts); the three offset sites are gen_held_clear, gen_sync_eng and gen_tick's call (gen_harm reaches every row, the song
 * players' too) */
#if MOD_FUGUE
_Static_assert(GEN_ENG_N == PL_FUGUE - PL_STARS + 1, "GEN_ENG: one engine a player, STARS .. FUGUE");
_Static_assert(PL_NEBULA - PL_STARS == 1 && PL_TURING - PL_STARS == 2 && PL_GRIDS - PL_STARS == 3 && PL_BASS - PL_STARS == 4 &&
               PL_CHORDS - PL_STARS == 5 && PL_GROOVE - PL_STARS == 6 && PL_FUGUE - PL_STARS == 7, "GEN_ENG's rows");
#else
_Static_assert(GEN_ENG_N == PL_GROOVE - PL_STARS + 1, "GEN_ENG: one engine a player, STARS .. GROOVE");
_Static_assert(PL_NEBULA - PL_STARS == 1 && PL_TURING - PL_STARS == 2 && PL_GRIDS - PL_STARS == 3 && PL_BASS - PL_STARS == 4 &&
               PL_CHORDS - PL_STARS == 5 && PL_GROOVE - PL_STARS == 6, "GEN_ENG's rows");
#endif
static GEN_ENG_QUAL gen_eng_t GEN_ENG[GEN_ENG_N] = {
    {0, 0, 0, 0, 0},                                                /* STARS: its own path (gen_stars_tick) */
    {0, 0, 0, 0, 0},                                                /* NEBULA: its own path (gen_neb_tick) */
    {gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0},         /* TURING (Part B) */
    {gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0},         /* GRIDS (Part D) */
    BAS_ROW,                                                        /* BASS (Task 11) */
    CHD_ROW,                                                        /* CHORDS (Task 12) */
    GRV_ROW,                                                        /* GROOVE (Task 10) */
#if MOD_FUGUE
    FUG_ROW,                                                        /* FUGUE (fugue Tasks 5a, 5b) */
#endif
};

/* the track's held-note bookkeeping is gone: Stars' and Nebula's bits and quantize queue (its notes never sound), Nebula's
 * drone flags (F10: a released drone would otherwise read as still sounding and never be struck again), the engine's own
 * list, a pending immediate call */
static void gen_held_clear(seq_t *s, int t)
{
    gen_rt_t *g = &s->gen[t];
    g->sus_on = 0;
    g->hold_n = 0;
    g->fire_now = 0;
    if (g->pl == PL_STARS || g->pl == PL_NEBULA)   /* (the queue's words are theirs only then) */
        g->q_n = g->q_r = 0;
    if (g->pl == PL_NEBULA)
        g->dr_on = g->dr_pend = 0;
    if (g->pl > PL_STARS && g->pl < PL_STARS + GEN_ENG_N && GEN_ENG[g->pl - PL_STARS].release)   /* (offset site: STARS .. GROOVE
                                              * (.. FUGUE) are contiguous, plpages.h asserts it: every row's release) */
        GEN_ENG[g->pl - PL_STARS].release(s, t);
}
/* the engine's state is gone: the next due tick compiles and builds it again, from tick 0 */
static void gen_rt_reset(seq_t *s, int t)
{
    gen_rt_t *g = &s->gen[t];
    int i;
    g->ready = 0;
    s->gen_nofl[t] = 0;
    g->acc = 0;
    g->fire_now = 0;
    g->sus_on = 0;
    g->hold_n = 0;
    for (i = 0; i < GEN_ENG_WORDS; i++)
        g->eng[i] = 0;
    g->q_n = g->q_r = 0;                      /* (inside the words on the target; past them on the 64-bit host). Nebula's drone
                                               * flags (F10) are inside the words on both */
}

/* every generator note of the track ends now (panic, a mute, a player change, a new start): timed and held ones */
static void gen_release(seq_t *s, int t, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    int i;
    for (i = 0; i < SEQ_PENDING && tr->off_mask; i++)
        if (tr->off[i].used && GEN_IS_TAG(tr->off[i].tag))
            fire_off(s, t, &tr->off[i], o);
    gen_held_clear(s, t);
}

/* the panic's release (gen_rel_req) and a killed sound's (gen_drop_req, seq_gen_release), in the sequencer pass that owns the
 * notes. The panic hushes Nebula's drone (DR_HUSH): nothing strikes it until a start, a player change or a drone edit; a killed
 * sound keeps a hush it found (else the drone is struck again at the next tick) */
static void gens_release_req(seq_t *s, const seq_sink_t *o)
{
    uint8_t m = s->gen_rel_req, d = s->gen_drop_req;
    int t;
    if (!(m | d))
        return;
    s->gen_rel_req = s->gen_drop_req = 0;
    for (t = 0; t < NTRK; t++)
        if ((m | d) >> t & 1u) {
            gen_rt_t *g = &s->gen[t];
            int neb = g->pl == PL_NEBULA;     /* (the words are Nebula's) */
            uint8_t hush = (uint8_t)(neb && ((m >> t & 1u) || (g->dr_pend & DR_HUSH)) ? DR_HUSH : 0u);
            gen_release(s, t, o);
            if (hush)
                g->dr_pend = hush;
        }
}
void seq_gen_release(seq_t *s, int trk)
{
    if (trk >= 0 && trk < NTRK)
        s->gen_drop_req = (uint8_t)(s->gen_drop_req | 1u << trk);
}

/* a restart asked by the UI (PRESET, RESET GENERATORS): the engine of a running player is rebuilt in this pass and its notes are
 * released; acc and the cursor are not touched; a PRESET also makes the next tick call the engine once. A stopped transport
 * keeps the request (a start from the top drops it: gens_reset). */
static void gens_restart_req(seq_t *s, const seq_sink_t *o)
{
    uint8_t m = s->gen_restart_req, now = s->gen_restart_now;
    int t;
    if (!m || !s->playing)
        return;
    s->gen_restart_req = (uint8_t)(s->gen_restart_req & ~m);
    s->gen_restart_now = (uint8_t)(s->gen_restart_now & ~m);
    for (t = 0; t < NTRK; t++)
        if ((m >> t & 1u) && gen_runs(s, t)) {
            gen_release(s, t, o);                      /* (this clears fire_now: set after) */
            s->gen[t].ready = 0;
            s->gen[t].fire_now = (uint8_t)((now >> t & 1u) && !plp_on_grid(gen_eff(s, t)));
        }
}

static void gen_off(seq_t *s, int t, const seq_sink_t *o)   /* the track stops generating */
{
    s->gt[t].next = GEN_NONE;
    s->gen_mask &= (uint16_t)~(1u << t);
    gen_release(s, t, o);
}

/* a stateless roll for the random groove types: nothing is stored, so a replay from the top is bit-identical, a look
 * one sixteenth ahead disturbs nothing, and neither the steps' generator (tr->rng) nor the Constellation's is drawn from */
static uint32_t gh3(uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (c + 0x165667B1u) * 0xC2B2AE35u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
static int gh_roll(uint32_t h, int range) { return range <= 0 ? 0 : (int)(h % (uint32_t)(2 * range + 1)) - range; }

/* the groove of sixteenth sx of the bar: the timing offset (ticks) x the amount of the track's current pattern, 1/99
 * tick. A random type rolls once a sixteenth (hash of track and sixteenth). Amount 0: nothing, no hash. */
static int16_t gt_v(const seq_t *s, int t, uint32_t sx)
{
    int amt = groove_amount(tpat(s, t)), g = s->groove_type < NGROOVE ? s->groove_type : 0, tk;
    if (!amt)
        return 0;
#if MOD_SONG && SONG_LIVE
    if (gen_eff(s, t) == PL_GROOVE || gen_eff(s, t) == PL_BASS)
        return 0;                     /* the Groove swings its own hits (song.h sg_groove_bar's ticks: the style's swing, on its
                                       * lanes), the Bass its odd steps: the track's GROOVE amount would swing them twice (Task 9
                                       * review M8) */
#endif
    tk = GROOVE_T[g][sx & 15];
    if (GROOVE_RND_T >> g & 1u)
        tk = gh_roll(gh3((uint32_t)t, sx, 1u), tk);
    return (int16_t)(tk * amt);
}

/* the slope floor: a type or amount change at the latch steps the offset down by up to 20 ticks (the shipped tables
 * never need more: test G6); 24 would put two ticks at one instant */
static int16_t gt_floor(int16_t v0, int16_t v1) { return v1 < v0 - 20 * 99 ? (int16_t)(v0 - 20 * 99) : v1; }

static int32_t gt_time(const seq_t *s, const gtrk_t *g)     /* Q8 samples from now to the cursor's tick */
{
    int32_t six = (int32_t)s->gen_six, tq = gtdiv(six), o0 = gtd99(tq * g->v0), o1 = gtd99(tq * g->v1);
    int32_t b = (int32_t)s->six_to_next + ((int32_t)g->s - (int32_t)s->step_tick) * six;
    return b + (int32_t)g->k * tq + o0 + gtdiv((o1 - o0) * (int32_t)g->k);
}

static void gt_go(seq_t *s, int t, uint32_t sx)             /* arm the cursor on tick 0 of sixteenth sx, at a boundary */
{
    gtrk_t *g = &s->gt[t];
    g->s = sx;
    g->k = 0;
    if (s->ext) {                                           /* external clock: no groove, as for steps; due now */
        g->v0 = g->v1 = 0;
        g->next = 0;
        return;
    }
    g->v0 = gt_v(s, t, sx);
    g->v1 = gt_floor(g->v0, gt_v(s, t, sx + 1u));
    g->next = gt_time(s, g);
}

static void gt_step(seq_t *s, int t)                        /* the cursor moves to the next tick */
{
    gtrk_t *g = &s->gt[t];
    if (s->ext) {                                           /* ticks follow the pulses' tempo; idle after tick 23 */
        g->next = ++g->k >= GEN_TICKS ? GEN_NONE : g->next + (int32_t)gtudiv(s->gen_six);
        return;
    }
    if (++g->k >= GEN_TICKS) {
        g->k = 0;
        g->s++;
        g->v0 = g->v1;
        g->v1 = gt_floor(g->v0, gt_v(s, t, g->s + 1u));
    }
    g->next = gt_time(s, g);
}

static uint32_t gen_tq(const seq_t *s) { return s->gen_six / GEN_TICKS; }   /* a tick, Q8 */

static int sus_count(uint16_t m)          /* (no popcount builtin: the device links no compiler-rt) */
{
    int n = 0;
    for (; m; m >>= 1)
        n += (int)(m & 1u);
    return n;
}

#if MOD_SONG
/* a machine scene's speed on a log-indexed rate (Stars' spin: 24 an octave; Nebula's rate: 13): v moved by its octaves from
 * 1x (index 2: 1/4x .. 4x = -2 .. +2 octaves), clamped to 0..hi */
static int gen_mach_rate(int v, int idx, int per_oct, int hi)
{
    v += ((idx > 4 ? 4 : idx) - MACH_SPEED_DEF) * per_oct;
    return v < 0 ? 0 : v > hi ? hi : v;
}
#endif

/* the track's Stars record compiled for the engine: the one place that maps Part 1's record to Part 2's con_params_t.
 * Own-scale 0 follows the conductor's key and scale; a kit's fixed configuration (spread 8, octave 0, no snap, a gate
 * of 4..99 ticks' worth) is con_cfg_build's. A record of another kind (or none, or a bad version) reads as the defaults.
 * In a machine scene (tracks 1-4) the scene's speed moves the spin and its entropy is in force (seq/mach.h). */
static void gen_cfg_compile(const seq_t *s, int t, int kit, con_cfg_t *cfg, gen_rt_t *g)
{
    gen_t gd;
    con_params_t pr;
    int own, sc = s->brain_scale < NBS ? s->brain_scale : 0;
    gen_load(s->P, t, GK_STARS, kit, &gd);
    own = gd.st.own != 0;
    pr.catalog = gd.st.catalog;
    pr.spin = gd.st.spin;
    pr.tilt = gd.st.tilt;
    pr.density = gd.st.density;
    pr.spread = gd.st.spread;                    /* (a kit's field is its map: con_cfg_build ignores it there) */
    pr.vel = gd.st.vel;
    pr.entropy = gd.st.entropy;
    pr.gate = (uint8_t)gen_gate_use(&gd.st, kit);
    pr.poly = gd.st.poly;
    pr.oct = (int8_t)gen_oct(&gd.st);
    pr.root = (uint8_t)(own ? gen_root(&gd.st) : s->brain_key % 12);
    pr.kit = (uint8_t)kit;
    pr.scale_mask = BRAIN_SCALE[own ? gen_scale(&gd.st) : sc];
#if MOD_SONG
    {
        const mach_trk_t *m = gen_mtrk(s, t);
        if (m) {
            pr.spin = (uint8_t)gen_mach_rate(pr.spin, m->speed, 24, 255);   /* (constellation.h: 2^(spin / 24); the kind's ceiling at use) */
            pr.entropy = m->entropy;
        }
    }
#endif
    con_cfg_build(cfg, &pr);
    g->kmask = (uint16_t)gen_kit_mask(&gd.st);
    g->kmap = (uint8_t)gen_kit_map(&gd.st);
    g->prob = gd.st.prob > 100 ? 100 : gd.st.prob;
    if (kit && cfg->gate_ticks == 0)             /* a kit never holds: a NEVER off would pin an off[] slot a sound */
        cfg->gate_ticks = con_gate_ticks(99);
}

void seq_gen_cfg(const seq_t *s, int trk, con_cfg_t *c)   /* for the UI's plot (main loop): what the sequencer would run now */
{
    gen_rt_t tmp;
    gen_cfg_compile(s, trk, trk >= 0 && trk < NTRK && is_drum(s, trk), c, &tmp);
}

static uint32_t gen_sig(const seq_t *s, int t, int kit)    /* what gen_cfg_compile reads */
{
    const uint8_t *r = s->P->gen.rec[t];
    uint32_t h = 2166136261u, i;
    for (i = 0; i < GEN_B; i++)
        h = (h ^ r[i]) * 16777619u;
    h = (h ^ s->P->gen.ver) * 16777619u;
    h = (h ^ s->brain_key) * 16777619u;
    h = (h ^ s->brain_scale) * 16777619u;
    h = (h ^ (uint32_t)kit) * 16777619u;
#if MOD_SONG
    {                                             /* a machine scene's settings over the record's: an edit, or another
                                                   * machine scene's, recompiles hot (a compose scene's signature as before) */
        const mach_trk_t *m = gen_mtrk(s, t);
        if (m) {
            h = (h ^ m->pl) * 16777619u;
            h = (h ^ m->speed) * 16777619u;
            h = (h ^ m->entropy) * 16777619u;
            h = (h ^ m->seed) * 16777619u;
            h = (h ^ s->P->mach.sc[s->scene].style) * 16777619u;   /* (the scene's style and pin: the Groove's, Task 10) */
            h = (h ^ s->P->mach.sc[s->scene].fam) * 16777619u;
            if (m->pl == MACH_PL_BASS || m->pl == MACH_PL_GROOVE || m->pl == MACH_PL_CHORDS) {   /* (only the players that read
                                                      * them: a track-1 reroll recompiles no Stars or Nebula: Task 11 M3) */
                h = (h ^ s->P->mach.sc[s->scene].trk[0].seed) * 16777619u;   /* (track 1's seed and speed: the family's and
                                                                              * the sections', on tracks 2-4: the Bass's) */
                h = (h ^ (uint32_t)mach_t1_speed(&s->P->mach.sc[s->scene])) * 16777619u;   /* (a fugue track 1's: its BUSY,
                                                                                          * read as 1x: mach.h) */
                h = (h ^ s->P->mach.sc[s->scene].trk[0].entropy) * 16777619u;   /* (and its entropy: the sections', I2) */
            }
        }
    }
#endif
    return h;
}

/* recompile when the record or the key moved; a new catalog (or a track that became a kit, or the first tick) resets
 * the rotation and lets go of what sounds */
static void gen_sync(seq_t *s, int t, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    int kit = is_drum(s, t);
    uint32_t sg = gen_sig(s, t, kit);
    const con_star_t *old;
    int old_n;
    if (g->ready && g->pl == PL_STARS && sg == g->sig)
        return;
    if (g->pl != PL_STARS) {                               /* the words held another engine's state: its release runs first (by
                                                            * g->pl: Nebula's clears dr_on / dr_pend, Stars' cfg bytes), then
                                                            * the words are Stars' (the order gen_sync_eng uses) */
        gen_release(s, t, o);
        g->ready = 0;
        g->pl = PL_STARS;
    }
    old = g->cfg.stars;
    old_n = g->cfg.n_stars;
    gen_cfg_compile(s, t, kit, &g->cfg, g);
    if (!g->ready || g->kit != kit || g->cfg.stars != old || g->cfg.n_stars != old_n) {
        gen_release(s, t, o);
        con_reset(&g->st, &g->cfg, (uint32_t)t);
        g->q_n = g->q_r = 0;                               /* (gen_release left another engine's words alone) */
    }
    g->kit = (uint8_t)kit;
    g->sig = sg;
    g->pl = PL_STARS;
    g->ready = 1;
}

/* a generator note's pending off goes now (its refire, a sustain cap): any tag, no bookkeeping of Stars' */
#if MOD_SONG
/* ---- the per-scene bake's recorder (seq.h seq_bake_arm): the armed track's notes, as they sound, into its pattern ----
 * The hooks: gen_emit_note and gen_emit_hit (every generator note and hit that sounds: bake_note, bake_hit; the tail's are
 * kept silent: bake_tail), gen_kill_tag (a held note's end: bake_end), six_tick (the start, the bar line that lands it, the
 * losses: bake_six, bake_land), do_stop and do_start (lost). The tick of an onset is the generator cursor's being served
 * (gt[t]: its sixteenth and tick), so the window follows the song's ticks whatever the groove's lateness of the service. */
/* the recorder's tracks (fugue Task 13, BAKE FUGUE: a mask of voices, each its pattern and player; without it the one
 * track, as before): track t recorded, its pattern, its player when armed */
#if FUG_BAKE
#define BK_HAS(s, t) ((unsigned)(t) < MACH_NTRK && ((s)->bk_mask >> (t) & 1u))
#define BK_PAT(s, t) ((s)->bk_mp[(t) & 3])
#define BK_PL(s, t) ((s)->bk_mpl[(t) & 3])
#else
#define BK_HAS(s, t) ((t) == (s)->bk_trk)
#define BK_PAT(s, t) ((s)->bk_pat)
#define BK_PL(s, t) ((s)->bk_pl)
#endif
/* the recording still stands: the scene and the player it was armed in (another: lost, nothing lands) */
static int bake_holds(seq_t *s, int t)
{
    if (s->scene == s->bk_sc && gen_eff(s, t) == BK_PL(s, t))
        return 1;
    s->bk_st = BK_LOST;
    return 0;
}
/* the step of the tick being served on track t (step j: tick 13 of sixteenth j - 1 to tick 12 of its own) and its nudge;
 * -1 before the window, bk_steps past it (the tail: the next cycle's step 1) */
static int bake_at(const seq_t *s, int t, int *nudge)
{
    int32_t j = (int32_t)(s->gt[t].s - s->bk_s0);
    int k = s->gt[t].k;
    if (k > PPS / 2) {
        j++;
        k -= GEN_TICKS;
    }
    *nudge = k;
    return j < 0 ? -1 : j > s->bk_steps ? s->bk_steps : (int)j;
}
/* a note or hit of track t is the tail's (tick 13 on of the cycle's last sixteenth): silent, as step 1 of the pattern that
 * lands at the bar line plays it (recorded from the window's start) */
#if SIG_BUILT
static uint8_t grv_sig_now;                   /* (1 while grv_hit plays a pack lane's hit on track 5: SIG1) */
/* a pack lane's hit on track 5 (grv_sig_now) while track 1's bake takes them (bk_p5): recorded with track 1's window */
#define BAKE_SIG(s, t) ((t) == MACH_SIG_TRK && grv_sig_now && (s)->bk_p5 && !(s)->bk_trk)
#else
#define BAKE_SIG(s, t) 0
#endif
static int bake_tail(const seq_t *s, int t)
{
    int nu;
    if (BAKE_SIG(s, t))
        t = 0;
    return BK_HAS(s, t) && bake_at(s, t, &nu) >= s->bk_steps;
}
static uint32_t bake_now(const seq_t *s, int t) { return s->gt[t].s * GEN_TICKS + s->gt[t].k; }   /* (song ticks) */
/* the step an onset of track t goes to now (0 none: not the bake's, outside the window); a step's first onset sets its nudge */
static __attribute__((noinline)) step_t *bake_step(seq_t *s, int t, int *p)
{
    int nu, j, i, w = t;
    step_t *st;
    if (BAKE_SIG(s, t))
        w = 0;                                /* (track 1's window and holding: the pack lanes are its Groove's) */
    if (!BK_HAS(s, w) || !bake_holds(s, w))
        return 0;
    j = bake_at(s, w, &nu);
    if (j < 0 || j >= s->bk_steps)
        return 0;
#if SIG_BUILT
    if (w != t) {                             /* (track 5's pattern: its own counts, bake_hit) */
        st = &s->P->pat[t][(s->bk_p5 - 1) % NPATT].st[j];
        if (step_empty(st))
            st->nudge = (int8_t)nu;
        *p = j;
        return st;
    }
#endif
    st = &s->P->pat[t][BK_PAT(s, t)].st[j];
    if (j != s->bk_cur) {                     /* (onsets come in step order: the hit counts are this step's) */
        s->bk_cur = (uint8_t)j;
        for (i = 0; i < NDRUM; i++)
            s->bk_cnt[i] = 0;
    }
    if (step_empty(st))
        st->nudge = (int8_t)nu;
    *p = j;
    return st;
}
static void bake_len(step_t *st, uint32_t q, int steps)   /* the step's length: its longest note's, in quarter steps */
{
    uint32_t most = (uint32_t)steps * 4u;
    q = q < 1u ? 1u : q > most ? most : q;
    if ((int)q > step_len_q(st->len))
        st->len = (uint8_t)step_len_code((int)q);
}
static uint32_t bake_end_tick(const seq_t *s) { return (s->bk_s0 + s->bk_steps - 1u) * GEN_TICKS + PPS / 2u + 1u; }
/* a synth note that sounded: into a free slot (the same pitch once; a fifth dropped), the loudest velocity; its length now
 * (len: Q8 samples) or, held (NEVER), when it ends (bk_ho; no room to follow it: to the window's end) */
static __attribute__((noinline)) void bake_note(seq_t *s, int t, uint32_t tag, int note, int vel, uint32_t len)
{
    int p, i;
    step_t *st = bake_step(s, t, &p);
    if (!st || note < 1)
        return;
    for (i = 0; i < SN && st->note[i] && st->note[i] != note; i++)
        ;
    if (i == SN) {
        if (s->bk_drop < 0xFFFFu)
            s->bk_drop++;
        return;
    }
    st->note[i] = (uint8_t)note;
    if (vel > st->vel)
        st->vel = (uint8_t)vel;
#if FUG_BAKE
    if (s->bk_fg || brain_follows(s, t)) {   /* (fugue Task 13: BAKE FUGUE's steps stamped whatever the voice follows: the
                                              * fugue's notes are its own harmony, never the conductor's) */
#else
    if (brain_follows(s, t)) {                /* (a player's notes never followed the conductor: the steps ignore it too) */
#endif
        st->comp = SC_TONALITY;
        st->cval = 0;
    }
    if (len != NEVER) {
        uint32_t l4 = s->gen_six / 4u;
        bake_len(st, l4 ? (len + l4 / 2u) / l4 : 1u, s->bk_steps);
        return;
    }
    for (i = 0; i < SN && s->bk_ho[i].used; i++)
        ;
    if (i == SN) {
        bake_len(st, (bake_end_tick(s) - bake_now(s, t) + 3u) / 6u, s->bk_steps);
        return;
    }
    s->bk_ho[i].tag = tag;
    s->bk_ho[i].on = bake_now(s, t);
    s->bk_ho[i].step = (uint8_t)p;
    s->bk_ho[i].used = 1;
#if FUG_BAKE
    s->bk_hot[i] = (uint8_t)t;
#endif
}
/* a held note recorded ends (its tag killed): its length */
static __attribute__((noinline)) void bake_end(seq_t *s, int t, uint32_t tag)
{
    for (int i = 0; i < SN; i++)
#if FUG_BAKE
        if (s->bk_ho[i].used == 1 && s->bk_ho[i].tag == tag && s->bk_hot[i] == t) {   /* (the track's own; a fugue
                                                      * voice's tie entry, used 2, is bake_fug's) */
#else
        if (s->bk_ho[i].used && s->bk_ho[i].tag == tag) {
#endif
            s->bk_ho[i].used = 0;
            bake_len(&s->P->pat[t][BK_PAT(s, t)].st[s->bk_ho[i].step], (bake_now(s, t) - s->bk_ho[i].on + 3u) / 6u,
                     s->bk_steps);
        }
}
#if FUG_BAKE
/* fugue Task 13: a BAKE FUGUE voice's note, after its onset sounded (fug_call; bake_note took its step): the step's length
 * is the note's as it sounds, q ticks (to the line for one that reaches the bar's end: the FUGUE row gives it a sixteenth
 * more for the tie, which the line ends or moves on), and the voice's tie entry (bk_ho used 2, its track bk_hot) is this
 * note; tie: the note held over the line (FG_TIE), its step's length moved on to q ticks past this line. Track t's entry
 * only: every voice's notes have the tag TAG_GEN */
static __attribute__((noinline)) void bake_fug(seq_t *s, int t, int tie, uint32_t q)
{
    int i, p, nu;
    uint32_t l;
    if (!s->bk_fg || !BK_HAS(s, t) || !bake_holds(s, t))
        return;
    for (i = 0; i < SN && !(s->bk_ho[i].used == 2 && s->bk_hot[i] == t); i++)
        ;
    if (tie) {
        if (i < SN && s->bk_ho[i].tag == TAG_GEN) {
            l = (bake_now(s, t) + q - s->bk_ho[i].on + 3u) / 6u;
            p = s->bk_ho[i].step;
            s->P->pat[t][BK_PAT(s, t)].st[p].len = (uint8_t)step_len_code((int)(l < 1u ? 1u : l > s->bk_steps * 4u ?
                                                                                 s->bk_steps * 4u : l));
        }
        return;
    }
    p = bake_at(s, t, &nu);
    if (p < 0 || p >= s->bk_steps)
        return;
    l = (q + 3u) / 6u;
    s->P->pat[t][BK_PAT(s, t)].st[p].len = (uint8_t)step_len_code((int)(l < 1u ? 1u : l > s->bk_steps * 4u ?
                                                                         s->bk_steps * 4u : l));
    if (i == SN)
        for (i = 0; i < SN && s->bk_ho[i].used; i++)
            ;
    if (i < SN) {
        s->bk_ho[i].tag = TAG_GEN, s->bk_ho[i].on = bake_now(s, t), s->bk_ho[i].step = (uint8_t)p;
        s->bk_ho[i].used = 2, s->bk_hot[i] = (uint8_t)t;
    }
}
#endif
/* a sound's roll (its k-th hit in one step, k 2..9) as its own hit setting, multiply k (the LANE_HIT0 lane and the entry
 * found at the arm), so the step's other sounds hit once; no lane or entry: the step's multiply while the sound is alone on
 * the step, else the extra hit is dropped (bk_drop). 1: written */
static int bake_roll(seq_t *s, step_t *st, int p, int snd, int k)
{
    int ln = s->bk_hl[snd], h = s->bk_hix[k - 2];
    if (ln >= 0 && h >= 0) {
        s->P->lane[ln].val[p] = (uint8_t)h;
        return 1;
    }
    if (kit_mask(st) == 1u << snd) {
        if (st->comp != SC_MULTIPLY || st->cval < k - 1) {
            st->comp = SC_MULTIPLY;
            st->cval = (uint8_t)(k - 1);
        }
        return 1;
    }
    if (s->bk_drop < 0xFFFFu)
        s->bk_drop++;
    return 0;
}
/* a kit hit (sound snd 0..10) that sounded: its bit; the step's velocity from its first hit, a sound's own where it differs
 * (its LANE_VEL0 lane, found at the arm; none: bk_full); a sound's further hits in the step: a roll (bake_roll). A new sound
 * on a step whose lone sound took the step's multiply: that roll moves to the sound's own setting, or is dropped */
static __attribute__((noinline)) void bake_hit(seq_t *s, int t, int snd, int vel)
{
    int p, k;
    step_t *st = bake_step(s, t, &p);
    if (!st)
        return;
#if SIG_BUILT
    if (t != s->bk_trk) {                     /* a pack lane's hit into track 5's pattern (bake_step), a copy of the scene's
                                               * track-5 pattern repeated over the cycle (ui.c bake_sig_arm). On a step of
                                               * that pattern's own (bk_own5: as copied at the arm, fix 3; never the live
                                               * pattern) the key joins it as the step is (its velocity, nudge and tricks),
                                               * on a plain step without that key, else dropped (bk_drop). On a step of
                                               * none: the step's velocity its first hit's, a key's further hits in the step
                                               * its multiply while it is alone there, else dropped; no lanes of its own */
        s->bk_p5 = (uint8_t)(s->bk_p5 | BK_P5_REC);
        if (s->bk_own5[p >> 5] >> (p & 31) & 1u) {
            if (!kit_has(st, snd + 1) && st->comp == SC_NONE && st->comp2 == SC_NONE && !st->cond)
                kit_add(st, snd + 1);
            else if (s->bk_drop < 0xFFFFu)
                s->bk_drop++;
            return;
        }
        if (kit_has(st, snd + 1)) {
            if (kit_mask(st) == 1u << snd && (st->comp == SC_NONE || st->comp == SC_MULTIPLY) && st->cval < 8) {
                st->comp = SC_MULTIPLY;
                st->cval++;
            } else if (s->bk_drop < 0xFFFFu)
                s->bk_drop++;
            return;
        }
        if (st->comp == SC_MULTIPLY) {        /* (another key joins: the roll was the first key's alone) */
            s->bk_drop = (uint16_t)(s->bk_drop + st->cval < 0xFFFF ? s->bk_drop + st->cval : 0xFFFF);
            st->comp = SC_NONE;
            st->cval = 0;
        }
        if (!kit_mask(st))
            st->vel = (uint8_t)vel;
        kit_add(st, snd + 1);
        return;
    }
#endif
    if (kit_has(st, snd + 1)) {
        k = s->bk_cnt[snd] < 9 ? ++s->bk_cnt[snd] : 9;
        bake_roll(s, st, p, snd, k);
        return;
    }
    if (st->comp == SC_MULTIPLY) {               /* (another sound joins: the multiply is the first sound's alone) */
        int r = kit_first(st) - 1, n = st->cval + 1;
        st->comp = SC_NONE;
        st->cval = 0;
        if (s->bk_hl[r] >= 0 && s->bk_hix[n - 2] >= 0)
            s->P->lane[s->bk_hl[r]].val[p] = (uint8_t)s->bk_hix[n - 2];
        else
            s->bk_drop = (uint16_t)(s->bk_drop + n - 1 < 0xFFFF ? s->bk_drop + n - 1 : 0xFFFF);
    }
    if (!kit_mask(st))
        st->vel = (uint8_t)vel;
    else if (vel != st->vel) {
        if ((k = s->bk_vl[snd]) >= 0)
            s->P->lane[k].val[p] = (uint8_t)vel;
        else
            s->bk_full = 1;
    }
    kit_add(st, snd + 1);
    s->bk_cnt[snd] = 1;
}
/* each sixteenth (six_tick, after the bar line's switches): armed, recording starts at tick 13 of the sixteenth before the
 * track's next cycle start (the scene's sixteenth a multiple of the cycle); the scene or the player gone: lost */
static __attribute__((noinline)) void bake_six(seq_t *s)
{
#if FUG_BAKE
    if (s->bk_st != BK_ARMED && s->bk_st != BK_REC)
        return;
    for (int t = 0; t < MACH_NTRK; t++)              /* (fugue Task 13: every voice's scene and player) */
        if (BK_HAS(s, t) && !bake_holds(s, t))
            return;
    if (s->bk_st == BK_ARMED && s->bk_fg) {          /* (BAKE FUGUE: its window's explicit start, bk_s0) */
        if (s->step_tick + 1u == s->bk_s0)
            s->bk_st = BK_REC;
        else if ((int32_t)(s->step_tick + 1u - s->bk_s0) > 0)
            s->bk_st = BK_LOST;                      /* (the window's start passed unseen) */
        return;
    }
#else
    if ((s->bk_st != BK_ARMED && s->bk_st != BK_REC) || !bake_holds(s, s->bk_trk))
        return;
#endif
    if (s->bk_st == BK_ARMED && ((uint32_t)s->sc_bar * 16u + (s->step_tick & 15u) + 1u) % s->bk_steps == 0u) {
        s->bk_s0 = s->step_tick + 1u;
        s->bk_st = BK_REC;
    }
}
/* the bar line that ends the cycle (six_tick, before the switches restart the tracks): the held notes end at the window's
 * end, the scene's baked byte is set (its player off there from this sixteenth on, this scene only) and, the scene still
 * playing, the track switches to the pattern. Returns the track's bit when it switched */
static __attribute__((noinline)) uint32_t bake_land(seq_t *s)
{
#if FUG_BAKE
    uint32_t ch = 0;                                 /* (fugue Task 13: every voice of the mask, the one-track bake's
                                                      * bit alone) */
    for (int i = 0; i < SN; i++)
        if (s->bk_ho[i].used) {
            int u = s->bk_hot[i] & 3;
            if (s->bk_ho[i].used == 1)               /* (a held note: to the window's end; a tie entry has its own) */
                bake_len(&s->P->pat[u][BK_PAT(s, u)].st[s->bk_ho[i].step], (bake_end_tick(s) - s->bk_ho[i].on + 3u) / 6u,
                         s->bk_steps);
            s->bk_ho[i].used = 0;
        }
    for (int t = 0; t < MACH_NTRK; t++) {
        if (!BK_HAS(s, t))
            continue;
        s->bk_msp[t] = s->P->scene[s->bk_sc].pat[t];
        s->P->scene[s->bk_sc].pat[t] = BK_PAT(s, t);
        s->P->mach.sc[s->bk_sc].trk[t].baked = (uint8_t)(BK_PAT(s, t) + 1u);
        if (BK_PL(s, t) == PL_GROOVE || BK_PL(s, t) == PL_BASS)
            s->P->pat[t][BK_PAT(s, t)].groove = 0;
        if (s->scene == s->bk_sc) {
            s->ppat[t] = BK_PAT(s, t);
            s->pcue[t] = 0xFF;
            ch |= 1u << t;
        }
    }
    s->bk_spat = s->bk_msp[s->bk_trk & 3];           /* (the one-track bake's undo reads it) */
    s->bk_st = BK_DONE;
#if SIG_BUILT
    s->bk_sp5 = 0xFF;                                /* (fugue merge: SIG1's track-5 landing, as the one-track
                                                      * recorder's below; bk_p5 is set by a signature scene's
                                                      * track-1 bake alone, never by BAKE FUGUE) */
    if (s->bk_p5 & BK_P5_REC) {
        int p5 = (s->bk_p5 - 1) % NPATT;
        s->bk_sp5 = s->P->scene[s->bk_sc].pat[MACH_SIG_TRK];
        s->P->scene[s->bk_sc].pat[MACH_SIG_TRK] = (uint8_t)p5;
        if (s->scene == s->bk_sc) {
            s->ppat[MACH_SIG_TRK] = (uint8_t)p5;
            s->pcue[MACH_SIG_TRK] = 0xFF;
            ch |= 1u << MACH_SIG_TRK;
        }
    }
#endif
    return ch;
#else
    int t = s->bk_trk;
    for (int i = 0; i < SN; i++)
        if (s->bk_ho[i].used) {
            s->bk_ho[i].used = 0;
            bake_len(&s->P->pat[t][s->bk_pat].st[s->bk_ho[i].step], (bake_end_tick(s) - s->bk_ho[i].on + 3u) / 6u, s->bk_steps);
        }
    s->bk_spat = s->P->scene[s->bk_sc].pat[t];   /* (the scene's pattern before: the undo's) */
    s->P->scene[s->bk_sc].pat[t] = s->bk_pat;   /* (a byte each: the scene and its baked byte agree from this line on) */
    s->P->mach.sc[s->bk_sc].trk[t].baked = (uint8_t)(s->bk_pat + 1u);   /* (one byte; the main loop stages its undo) */
    if (s->bk_pl == PL_GROOVE || s->bk_pl == PL_BASS)
        s->P->pat[t][s->bk_pat].groove = 0;   /* (the Groove's and the Bass's swing is in the nudges: a GROOVE amount set while
                                               * it played would swing them again) */
    s->bk_st = BK_DONE;
#if SIG_BUILT
    uint32_t m5 = 0;
    s->bk_sp5 = 0xFF;
    if (s->bk_p5 & BK_P5_REC) {               /* (the pack lanes recorded: track 5 plays them in the scene from this line,
                                               * with track 1's own landing below: fix 1, review C1) */
        int p5 = (s->bk_p5 - 1) % NPATT;
        s->bk_sp5 = s->P->scene[s->bk_sc].pat[MACH_SIG_TRK];
        s->P->scene[s->bk_sc].pat[MACH_SIG_TRK] = (uint8_t)p5;
        if (s->scene == s->bk_sc) {
            s->ppat[MACH_SIG_TRK] = (uint8_t)p5;
            s->pcue[MACH_SIG_TRK] = 0xFF;
            m5 = 1u << MACH_SIG_TRK;
        }
    }
#endif
    if (s->scene != s->bk_sc)
        return 0;
    s->ppat[t] = s->bk_pat;
    s->pcue[t] = 0xFF;
#if SIG_BUILT
    return 1u << t | m5;
#else
    return 1u << t;
#endif
#endif                                           /* (FUG_BAKE's #else: the one-track recorder) */
}
#endif
static void gen_kill_tag(seq_t *s, int t, uint32_t tag, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    int i;
#if MOD_SONG
    if (s->bk_st == BK_REC && BK_HAS(s, t))
        bake_end(s, t, tag);                  /* (a held note recorded: its length) */
#endif
    for (i = 0; i < SEQ_PENDING && tr->off_mask; i++)
        if (tr->off[i].used && tr->off[i].tag == tag && tr->off[i].kind == OFF_NOTE)
            fire_off(s, t, &tr->off[i], o);
}
/* a star's pending off goes now (its refire, the sustain cap): Stars' tags are 0..15, bit tag & 15 of sus_on is its held flag */
static void gen_kill(seq_t *s, int t, uint32_t tag, const seq_sink_t *o)
{
    gen_kill_tag(s, t, tag, o);
    s->gen[t].sus_on &= (uint16_t)~(1u << (tag & 15u));
}

/* the look-ahead queue budget (seq.h GEN_Q_MAX). One side of a note (its on, or its off) is one queue entry plus one MIDI entry
 * when MIDI out is on for the track or the engine is EG_MIDI (midi_on's own condition). A note reserves its whole pair at
 * note-on time (plus one more side for a held note: its kill of the oldest star), or is dropped whole and counted; an off
 * is never refused. The offs of EARLIER notes that land in this block were reserved in their own block, so each block starts
 * by charging the timed generator offs still pending (gen_q_pending, at seq_advance(0)): the entries of a block, the offs
 * landing from before included, stay inside the budget. */
static int gen_side(const seq_t *s, int t)
{
    return 1 + (t < NTRK && (s->par[t][TP_ENGINE] == EG_MIDI || (s->send_notes && s->par[t][TP_CHAN])));
}
/* a refusal, counted: in the cause's own total (saturating) and in the track's display count (the UI's header tag and message) */
static void gen_drop_count(seq_t *s, int t, uint16_t *total)
{
    if (*total < 0xFFFFu)
        (*total)++;
    if (t >= 0 && t < NTRK && s->gen_disp[t] < 0xFFFFu)
        s->gen_disp[t]++;
}
static uint16_t gen_q_pending(const seq_t *s)
{
    uint32_t n = 0;
    int t;
    for (t = 0; t < NTRK; t++) {
        uint32_t m;
        for (m = s->t[t].off_mask; m; m &= m - 1u) {
            const seq_off_t *e = &s->t[t].off[__builtin_ctz(m)];
            if (GEN_IS_TAG(e->tag) && e->off_at != NEVER)
                n += (uint32_t)gen_side(s, t);
        }
    }
    return (uint16_t)(n > 0xFFFFu ? 0xFFFFu : n);
}
static int gen_q_take(seq_t *s, int t, int held)
{
    int cost = gen_side(s, t) * (2 + held);
    if (s->gen_q + cost > GEN_Q_MAX) {
        gen_drop_count(s, t, &s->gen_q_drop);
        return 0;
    }
    s->gen_q = (uint16_t)(s->gen_q + cost);
    return 1;
}
uint16_t seq_gen_dropped(const seq_t *s) { return s->gen_q_drop; }
uint16_t seq_gen_budget_dropped(const seq_t *s) { return s->gen_n_drop; }
uint16_t seq_gen_off_dropped(const seq_t *s) { return s->gen_off_drop; }
uint16_t seq_gen_notes_dropped(const seq_t *s, int trk) { return trk >= 0 && trk < NTRK ? s->gen_disp[trk] : 0u; }
#if SEQ_FUGUE
void seq_fug_restart(seq_t *s, int scn) { s->fug_restart_req = (uint8_t)(scn + 1); }
#endif
void seq_gen_restart(seq_t *s, int trk, int fire_now)
{
    if (trk < 0 || trk >= NTRK)
        return;
    s->gen_restart_req = (uint8_t)(s->gen_restart_req | (1u << trk));
    if (fire_now)
        s->gen_restart_now = (uint8_t)(s->gen_restart_now | (1u << trk));
}

/* R-OFF: a track's pending-off table (SEQ_PENDING slots, shared with every other note source) must have a free slot, or an entry
 * of the same tag and kind that add_off will reuse, so that add_off never takes its eviction path for a generator's note (that
 * path fires the soonest off early and takes its slot). The same two cases add_off itself tests. */
static int gen_off_slot(const seq_t *s, int t, uint32_t tag, int kind)
{
    const seq_trk_t *tr = &s->t[t];
    uint32_t m;
    if (~(uint32_t)tr->off_mask & ((1u << SEQ_PENDING) - 1u))
        return 1;
    for (m = tr->off_mask; m; m &= m - 1u) {
        const seq_off_t *c = &tr->off[__builtin_ctz(m)];
        if (c->tag == tag && c->kind == kind)
            return 1;
    }
    return 0;
}

/* A generator note on track t is admitted only if every budget allows it, all checked together and before anything is changed (a
 * refusal leaves the previous note of the tag ringing until its own off): the block's note budget GEN_NOTE_MAX (the CPU guard,
 * addendum 3.2) the pending-off table (R-OFF, gen_off_slot) and the look-ahead queue budget (gen_q_take). held: the note has no timed off
 * (one more queue side). tag and kind (OFF_NOTE or OFF_DRUM) identify the pending-off entry the note will use. EUCLID is exempt
 * from GEN_NOTE_MAX (G7, controller ruling for Generators 2a): its pulses are what a bake writes, at most four a track and cell,
 * on the grid; R-OFF, the queue budget, G3's voice room, mute and fill still apply. Its notes are not counted in gen_n either.
 * A Groove's K and S hits (grv_hit: grv_ks_now) are exempt from GEN_NOTE_MAX too (the plan's risk 5, song machine Task 18's
 * stress: the other tracks' notes, served before the kit in the budget's rotation, could spend the block's budget before the
 * kick). Not capped (fix 1, review m5): a Groove track plays a kit key at most once a tick (grv_play's done mask), so at
 * most 4 exempt hits a tick (the K and S keys and a layer key each), 12 a render block in steady play up to 300 BPM (a 256-
 * frame block holds at most 3 ticks; 3 strokes of one key in 3 ticks only for a roll squeezed by swing) and 32 in a block
 * that serves a GEN_CAP catch-up (20 ticks: at most 8 strokes a key at 2x). All tracks together (eight kits on the Groove
 * in compose): within the queue budget, at most GEN_Q_MAX / 2 = 64 admitted notes a block of any kind. Measured: at most 3
 * exempt hits in a block (gen_n at most 7) in the Deep Hauser stress. They count in gen_n, so the other hits and notes
 * after them yield */
#if MOD_SONG && SONG_LIVE
static uint8_t grv_ks_now;                            /* (1 while grv_hit plays a K or S hit) */
#else
#define grv_ks_now 0
#endif
#ifdef PLAT_HOST
uint32_t seq_host_ks_refused;                         /* (the host's expect ksrefused: a Groove's K or S hit a budget refused;
                                                       * never: song machine Task 18's stress) */
#define KS_REFUSED() (seq_host_ks_refused += grv_ks_now)
#else
#define KS_REFUSED() ((void)0)
#endif
#ifdef PLAT_HOST
/* (the host's expect ksmissB, ksplanB: track 1's Groove K and S strokes due, by the song bar they are meant for and the kit
 * key, counted in grv_play before grv_hit; engine.c s_drum counts the hits that reach the drum sink the same way, so a
 * stroke due that never sounds shows as a key due more often than it was heard. Song machine Task 18 fix 1, review m4) */
uint16_t seq_host_ks_plan[SEQ_HOST_KS_BARS][NDRUM], seq_host_ks_heard[SEQ_HOST_KS_BARS][NDRUM];
void seq_host_ks_hit(int snd, uint32_t tick, int heard)   /* kit sound snd (0..NDRUM-1) at song tick tick (24 a sixteenth) */
{
    uint32_t bar = tick / (16u * GEN_TICKS);
    if (snd >= 0 && snd < NDRUM && bar < SEQ_HOST_KS_BARS) {
        uint16_t *c = heard ? &seq_host_ks_heard[bar][snd] : &seq_host_ks_plan[bar][snd];
        if (*c < 0xFFFFu)
            (*c)++;
    }
}
#define KS_PLAN(s, t, key) ((t) == 0 && (s)->host_gen_n ? seq_host_ks_hit((key) - 1, (s)->host_gen_n - 1u, 0) : (void)0)
#else
#define KS_PLAN(s, t, key) ((void)0)
#endif
static int gen_admit(seq_t *s, int t, uint32_t tag, int kind, int held)
{
    int eu = t >= 0 && t < NTRK && plp_is_euclid(gen_eff(s, t));
#if SIG_BUILT
    eu = eu && !grv_sig_now;                           /* (a pack lane's hit on track 5 is track 1's Groove's: counted
                                                        * whatever player track 5 has; fix 1, review M3) */
#endif
    if (!eu && !grv_ks_now && s->gen_n >= GEN_NOTE_MAX) {
        gen_drop_count(s, t, &s->gen_n_drop);
        s->gen_rot_due = 1;
        KS_REFUSED();
        return 0;
    }
    if (!gen_off_slot(s, t, tag, kind)) {              /* R-OFF: drop the note whole rather than evict an older one */
        gen_drop_count(s, t, &s->gen_off_drop);
        KS_REFUSED();
        return 0;
    }
    if (!gen_q_take(s, t, held)) {
        s->gen_rot_due = 1;
        KS_REFUSED();
        return 0;
    }
    if (!eu)
        s->gen_n++;
    return 1;
}

/* G3 (spec 2026-10-30): on a generator track at its voice cap a note-on first ends the track's soonest timed note, so the
 * synth's cap takes that voice (find_voice: a releasing one first) and not a held one. Open notes: the pending OFF_NOTE entries
 * (a held note's too: its off_at is NEVER, so sus_on and hold_n are already in them) and the keys down. All held: nothing goes
 * here, the synth takes its oldest voice. A held note stolen that way keeps its NEVER entry, counted until that tag's next off, so
 * meanwhile G3 may end a timed note early. A mono or legato track (cap 1) is left to its own stack. On the live key path under the
 * look-ahead (live_lead) the offs the ahead pass filled are skipped: their note-ons are still queued (off_ahead) */
static void gen_make_room(seq_t *s, int t, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    seq_off_t *soon = 0;
    uint32_t m;
    int cap, n;
    if (!o->voices || !gen_runs(s, t) || (cap = o->voices(o->ctx, t)) <= 1)
        return;
    n = s->player[t].nphys;
    for (m = tr->off_mask; m; m &= m - 1u) {
        seq_off_t *c = &tr->off[__builtin_ctz(m)];
        if (c->kind != OFF_NOTE)
            continue;
        n++;
        if (c->off_at != NEVER && !(s->live_lead && (tr->off_ahead >> (c - tr->off) & 1u)) &&
            (!soon || c->off_at < soon->off_at))
            soon = c;
    }
    if (n >= cap && soon)
        fire_off(s, t, soon, o);
}

/* the per-track lists of sounded generator notes (seq.h recent[]): written where a note or hit has gone to the sink, never for a
 * ghost, a refusal or a queued note; vel is kept at 1 or more so vk 0 can mean empty */
static void gen_recent_add(seq_t *s, int t, int note, int vel, int kit)
{
    uint8_t w = s->recent_w[t];
    s->recent[t][w].note = (uint8_t)note;
    s->recent[t][w].vk = (uint8_t)((vel < 1 ? 1 : vel > 127 ? 127 : vel) | kit << 7);
    s->recent_w[t] = (uint8_t)(w + 1u < GEN_RECENT ? w + 1u : 0u);
    s->recent_st[t]++;
}
/* a track's list is empty (stop, start, a player change); the stamp moves so the UI redraws */
static void gen_recent_clear(seq_t *s, int t)
{
    int i;
    for (i = 0; i < GEN_RECENT; i++)
        s->recent[t][i].vk = 0;
    s->recent_w[t] = 0;
    s->recent_st[t]++;
}

/* a synth note the player of track t decided in the tick being served, sounding or not (muted, in a fill, refused by a budget:
 * a FOLLOW track muted still sets the chords, as fire_step's): kept for the chord when t is the FOLLOW source (gen_tick_track),
 * the player's pitch. Called where the player decides, before the mute, the fill and the budgets. */
static __attribute__((noinline)) void gen_fol_add(seq_t *s, int t, int note)
{
    if (t == brain_src(s) && s->fol_n < SN)
        s->fol_nt[s->fol_n++] = (uint8_t)clamp_note(note);
}
/* One note of a synth or MIDI track: admitted, the previous note of the tag ended, on and off queued. len is the gate in Q8
 * samples, NEVER holds the note. The engine's final pitch (the OCTAVE throw only). Returns 1 when it sounds, 0 when a budget
 * refused it; the caller's own bookkeeping (Stars' sus_on bit, an engine's held list) follows the return value. */
static int gen_emit_note(seq_t *s, int t, uint32_t tag, int note, int vel, uint32_t len, const seq_sink_t *o)
{
#if MOD_SONG
    int heard = clamp_note(note);             /* (the player's pitch: a bake records it before the OCTAVE throw, as a step's) */
    if (s->bk_st == BK_REC && bake_tail(s, t))
        return 0;                             /* (the bake's tail: silent, step 1 of the pattern landing at the bar line plays it) */
#endif
    if (!gen_admit(s, t, tag, OFF_NOTE, len == NEVER))
        return 0;
    gen_kill_tag(s, t, tag, o);
    gen_make_room(s, t, o);                   /* G3: after its own refire, which may have made the room */
    if (fx_on(s, t, PX_OCTAVE))
        note -= 12;
    emit_note(s, t, clamp_note(note), vel, 0, tag, len, o);
    gen_recent_add(s, t, clamp_note(note), vel, 0);
#if MOD_SONG
    if (s->bk_st == BK_REC)
        bake_note(s, t, tag, heard, vel, len);
#endif
    return 1;
}
/* One kit hit (emit_drum ORs the sound into the tag, so TAG_GEN alone is passed; its pending off is keyed TAG_GEN | sound);
 * len is its drum_off in Q8 samples. Returns 1 when it sounds. */
static int gen_emit_hit(seq_t *s, int t, int snd, int vel, uint32_t len, const seq_sink_t *o)
{
    if (snd < 0 || snd >= NDRUM)
        return 0;
#if MOD_SONG
    if (s->bk_st == BK_REC && bake_tail(s, t))
        return 0;
#endif
    if (!gen_admit(s, t, TAG_GEN | (uint32_t)snd, OFF_DRUM, 0))
        return 0;
    emit_drum(s, t, snd, vel, 0, TAG_GEN, len, o);
    if (!kit_muted(s, t, snd)) {              /* (a scene-muted sound is a ghost in emit_drum) */
        gen_recent_add(s, t, snd, vel, 1);
#if MOD_SONG
        if (s->bk_st == BK_REC)
            bake_hit(s, t, snd, vel);
#endif
    }
    return 1;
}

/* a synth track's STARS event as a note: the gate in off[], the oldest held star over the polyphony cap ends */
static void gen_note(seq_t *s, int t, const con_event_t *e, int vel, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    uint32_t tag = TAG_GEN | e->star, len = NEVER;
    int cap = g->cfg.poly < NVOICE_TRK ? g->cfg.poly : NVOICE_TRK;
    if (cap < 1)
        cap = 1;
    if (g->cfg.gate_ticks)
        len = (uint32_t)g->cfg.gate_ticks * gen_tq(s);
    if (!gen_emit_note(s, t, tag, e->pitch, vel, len, o))
        return;
    g->sus_on &= (uint16_t)~(1u << e->star);
    if (len != NEVER)
        return;
    g->sus_on |= (uint16_t)(1u << e->star);
    while (sus_count(g->sus_on) > cap) {       /* the oldest by fire age goes (the synth would steal abruptly) */
        int i, old = -1;
        for (i = 0; i < CON_MAX_STARS; i++)
            if ((g->sus_on >> i & 1u) && (old < 0 || g->st.age[i] > g->st.age[old]))
                old = i;
        if (old < 0)
            break;
        gen_kill(s, t, TAG_GEN | (uint32_t)old, o);
    }
}

/* the velocity of a generator note: the groove's velocity table interpolated across the sixteenth like the timing
 * (a note on tick 12 gets half the next sixteenth's accent), random types by hash; amount 0 returns at once */
static int gt_vel(const seq_t *s, int t, const gtrk_t *g, int vel)
{
    int amt = groove_amount(tpat(s, t)), gr = s->groove_type < NGROOVE ? s->groove_type : 0, r;
    if (!amt)
        return vel;
    r = (GROOVE_V[gr][g->s & 15] * (GEN_TICKS - g->k) + GROOVE_V[gr][(g->s + 1u) & 15] * g->k) / GEN_TICKS;
    if (GROOVE_RND_V >> gr & 1u)
        r = gh_roll(gh3((uint32_t)t, g->s * GEN_TICKS + g->k, 2u), r);
    vel += r * (amt < 0 ? -amt : amt) / 99;
    return vel < 1 ? 1 : vel > 127 ? 127 : vel;
}

/* the sound of a kit event (pattern.c gen_kit_pick); a stored mask of 0 reads as the default eight */
static int kit_pick(const gen_rt_t *g, const con_event_t *e)
{
    return (int)gen_kit_pick(g->kmask, g->kmap, e->star, e->pitch);
}

/* a kit's hit: TAG_GEN alone (emit_drum ORs the sound in, so a star number would collide), gated, never held */
static void gen_hit_kit(seq_t *s, int t, int snd, int vel, const seq_sink_t *o)
{
    (void)gen_emit_hit(s, t, snd, vel, (uint32_t)s->gen[t].cfg.gate_ticks * gen_tq(s), o);
}

/* The UI's consistent copies of a generator's picture state (seq_gen_snap: Stars; seq_neb_snap: Nebula): byte spans of the
 * interrupt's state read twice until equal, a compiler barrier before each read so both come from memory (the interrupt runs
 * to completion: two equal reads were not torn), at most four tries. Nothing is published. The spans are copied as stored: the words come out little-endian on a
 * little-endian target (the device and the host), as the layouts in seq.h say. */
#ifndef GEN_SNAP_HOOK
#define GEN_SNAP_HOOK() ((void)0)              /* the tests land an "interrupt" between the two reads */
#endif
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__)
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "the snapshots copy words as stored: little-endian");
#endif
typedef struct { const uint8_t *p; uint8_t n; } gen_span_t;
static int gen_snap_read(const gen_span_t *sp, int nsp, uint8_t *out)
{
    int tries, i, k, m, same;
    for (tries = 0; tries < 4; tries++) {
        __asm__ volatile("" ::: "memory");
        for (i = m = 0; i < nsp; i++)
            for (k = 0; k < sp[i].n; k++)
                out[m++] = sp[i].p[k];
        GEN_SNAP_HOOK();
        __asm__ volatile("" ::: "memory");
        for (i = m = 0, same = 1; i < nsp; i++)
            for (k = 0; k < sp[i].n; k++)
                same &= sp[i].p[k] == out[m++];
        if (same)
            return 1;
    }
    return 0;
}
/* Stars: three phases (12 B), sixteen fire ages, gen_nofl (2 B) */
int seq_gen_snap(const seq_t *s, int trk, uint8_t out[GEN_SNAP_B])
{
    gen_span_t sp[3];
    if (trk < 0 || trk >= NTRK || !s->gen[trk].ready || s->gen[trk].pl != PL_STARS)
        return 0;
    sp[0].p = (const uint8_t *)s->gen[trk].st.ph;
    sp[0].n = 12;
    sp[1].p = (const uint8_t *)s->gen[trk].st.age;
    sp[1].n = CON_MAX_STARS;
    sp[2].p = (const uint8_t *)&s->gen_nofl[trk];   /* (the interrupt writes it with the ages) */
    sp[2].n = 2;
    return gen_snap_read(sp, 3, out);
}
/* Nebula (seq.h NEB_SNAP_B): A, the 32 age bytes and nofl (contiguous in neb_state_t), the drone's velocity (0: none), dr_on */
int seq_neb_snap(const seq_t *s, int trk, uint8_t out[NEB_SNAP_B])
{
    const neb_state_t *c;
    gen_span_t sp[4];
    if (trk < 0 || trk >= NTRK || !s->gen[trk].ready || s->gen[trk].pl != PL_NEBULA)
        return 0;
    c = &s->gen[trk].nst;
    sp[0].p = (const uint8_t *)&c->A;
    sp[0].n = 4;
    sp[1].p = (const uint8_t *)c->age;   /* age[32] then nofl[2] */
    sp[1].n = NEB_MAX / 2 + 8;
    sp[2].p = &s->gen[trk].dr_vel;
    sp[2].n = 1;
    sp[3].p = &s->gen[trk].dr_on;
    sp[3].n = 1;
    return gen_snap_read(sp, 4, out);
}
typedef char neb_snap_spans[offsetof(neb_state_t, nofl) == offsetof(neb_state_t, age) + NEB_MAX / 2 ? 1 : -1];

/* the main loop's copy of a track's list: the track's stamp read before and after (a barrier between), one retry if the
 * interrupt wrote meanwhile, none (0) if the retry tears too */
int seq_gen_recent(const seq_t *s, int trk, gen_recent_t out[6], uint8_t *stamp)
{
    const volatile uint8_t *st, *wp;
    int tries, i, n;
    uint8_t s0 = 0;
    *stamp = 0;
    if (trk < 0 || trk >= NTRK)
        return 0;
    st = &s->recent_st[trk];
    wp = &s->recent_w[trk];
    for (tries = 0; tries < 2; tries++) {
        uint8_t w;
        s0 = *st;
        w = *wp;
        n = 0;
        for (i = 1; i <= GEN_RECENT; i++) {
            gen_rc_t r = s->recent[trk][(w + GEN_RECENT - (unsigned)i) % GEN_RECENT];
            if (!r.vk)
                break;                            /* (newest first: the first empty slot ends the list) */
            out[n].trk = (uint8_t)trk;
            out[n].note = r.note;
            out[n].vel = r.vk & 0x7Fu;
            out[n].kit = r.vk >> 7;
            n++;
        }
        __asm__ volatile("" ::: "memory");
        if (*st == s0) {
            *stamp = s0;
            return n;
        }
    }
    *stamp = s0;
    return 0;
}

static int gen_quiet(const seq_t *s, int t) { return (s->mute >> t & 1u) || punch_muted(s, t); }

/* one crossing of a STARS track sounds now: the velocity groove of this tick; a muted track's is a ghost (nothing sounds; the
 * pump hears it, as for a muted step), a track in a fill plays none. snd: the kit's sound (a synth track: -1) */
static void gen_stars_play(seq_t *s, int t, const con_event_t *e, int snd, int quiet, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    int vel = gt_vel(s, t, &s->gt[t], e->vel);
    if (!g->kit)
        gen_fol_add(s, t, e->pitch);
    if (quiet) {
        if (o->ghost)
            o->ghost(o->ctx, t, snd, vel);
    } else if (!s->t[t].fill_on) {
        if (g->kit)
            gen_hit_kit(s, t, snd, vel, o);
        else
            gen_note(s, t, e, vel, o);
    }
}

/* the shared budgets gen_admit charges first (GEN_NOTE_MAX, then GEN_Q_MAX) have room for one more note of track t in this
 * block; held: the note has no timed off. R-OFF is the track's own and is left to gen_admit. */
static int gen_room(const seq_t *s, int t, int held)
{
    return s->gen_n < GEN_NOTE_MAX && s->gen_q + gen_side(s, t) * (2 + held) <= GEN_Q_MAX;
}

/* ---- the quantize queue, shared by STARS and NEBULA (q, q_n, q_r of Stars' layout; Nebula's part ends before it: seq.h
 * gen_neb_fit) ----
 * QUANT (owner decision 2026-10-30): the track's current pattern's live-record quantise pulls a crossing between the track's
 * step lines (G = 12 x ts_halves ticks of the song) toward the next line, delay only: d = ceil(gap x quant / 100) ticks. A
 * delayed crossing waits in the FIFO q (GEN_QN deep); the mute, the fill and the velocity groove are the sounding tick's. The
 * ticks lie on the groove (gt_time), so a note delayed onto a line takes that step's swing. A QUANT, SCALE or pattern change
 * applies to later crossings; the queued ones keep their due tick.
 * Due entries sound only while the block's shared budgets have room (gen_room): the rest wait for the next ticks, never
 * dropped by the queue, and an on-line crossing (d 0) goes behind them while they wait. A crossing that finds the queue full
 * sounds at its own tick, as unquantized (owner ruling, Task 5 review). Otherwise a d 0 crossing sounds at once even while
 * earlier crossings wait for a later due tick (after a QUANT or SCALE change mid-cell), so the order can differ from the
 * crossings' then. An entry holds the item (star or particle), the pitch, the velocity and a kit's sound: the play function
 * rebuilds the rest from the cfg in force when it sounds. */
typedef void (*gen_q_play_fn)(seq_t *s, int t, const con_event_t *e, int snd, int quiet, const seq_sink_t *o);
/* the entries due at song position n sound through play while the budgets have room; returns wait: an entry is due but a
 * shared budget is spent (a crossing of this tick then queues behind it). held: the track's notes have no timed off.
 * Bounded: at most GEN_QN entries. */
static int gen_q_due(seq_t *s, int t, uint32_t n, int quiet, int held, gen_q_play_fn play, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    while (g->q_n && (int16_t)(uint16_t)(n - g->q[g->q_r].due) >= 0) {
        con_event_t e;
        int snd;
        if (!quiet && !s->t[t].fill_on && !gen_room(s, t, held)) {
            s->gen_rot_due = 1;       /* (a shared budget is spent: the service order rotates, as on a refusal) */
            return 1;
        }
        e.star = g->q[g->q_r].star;
        e.pitch = g->q[g->q_r].pitch;
        e.vel = g->q[g->q_r].vel;
        snd = g->q[g->q_r].kit_snd;
        g->q_r = (uint8_t)((g->q_r + 1u) % GEN_QN);
        g->q_n--;
        play(s, t, &e, g->kit ? snd : -1, quiet, o);
    }
    return 0;
}
/* a crossing of this tick: it sounds now through play when `now` (no QUANT delay and nothing waits) or when the queue is full
 * (it is never lost), else it waits until song position `due` (its low 16 bits) */
static void gen_q_cross(seq_t *s, int t, const con_event_t *e, int snd, int quiet, int now, uint32_t due, gen_q_play_fn play,
                        const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    int w;
    if (now || g->q_n >= GEN_QN) {
        play(s, t, e, snd, quiet, o);
        return;
    }
    w = (g->q_r + g->q_n++) % GEN_QN;
    g->q[w].due = (uint16_t)due;
    g->q[w].star = e->star;
    g->q[w].pitch = e->pitch;
    g->q[w].vel = e->vel;
    g->q[w].kit_snd = (uint8_t)(snd < 0 ? 0 : snd);
}
/* a muted track keeps ticking (the rotation goes on) and lets its held notes go; its queued crossings stay (they are ghosts
 * when due) */
static void gen_mute_release(seq_t *s, int t, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    uint8_t qn = g->q_n, qr = g->q_r, hush = (uint8_t)(g->pl == PL_NEBULA ? g->dr_pend & DR_HUSH : 0u);
    gen_release(s, t, o);
    g->q_n = qn;
    g->q_r = qr;
    if (hush)                                 /* (a panic's hush outlives the mute) */
        g->dr_pend = hush;
}
/* the QUANT delay of a crossing at song position n: the ticks to the track's next step line x quant / 100, rounded up */
static uint32_t gen_q_delay(const seq_t *s, int t, uint32_t n)
{
    const tpat_t *tp = tpat(s, t);
    uint32_t q = tp->quant > 100 ? 100u : tp->quant, G = 12u * (uint32_t)ts_halves(tp);
    return ((G - n % G) % G * q + 99u) / 100u;
}

/* One tick of one STARS track at song position n: the due queue entries (gen_q_due), then the rotation's crossings, quantized
 * as above; the probability is drawn at the crossing. */
static void gen_stars_tick(seq_t *s, int t, uint32_t n, const seq_sink_t *o)
{
    gen_rt_t *g;
    con_event_t ev[CON_MAX_STARS];
    int cnt, i, quiet, held, wait;
    uint32_t d = 0;
    uint16_t crossed, noted = 0;
    gen_sync(s, t, o);
    g = &s->gen[t];
    quiet = gen_quiet(s, t);
    if (quiet && g->sus_on)
        gen_mute_release(s, t, o);
    held = !g->kit && !g->cfg.gate_ticks;
    wait = gen_q_due(s, t, n, quiet, held, gen_stars_play, o);
    cnt = con_tick(&g->st, &g->cfg, n, ev);
    for (i = 0, crossed = 0; i < g->cfg.n_stars && i < CON_MAX_STARS; i++)   /* the crossings of this tick: age 0 (a crossing past */
        crossed |= (uint16_t)((g->st.age[i] == 0) << i);                   /* the polyphony cap has no event) */
    if (cnt)
        d = gen_q_delay(s, t, n);
    for (i = 0; i < cnt; i++) {
        int snd = -1;
        if (g->prob < 100 && gh3((uint32_t)t, n, 3u | (uint32_t)ev[i].star << 4) % 100u >= (unsigned)g->prob)
            continue;
        noted |= (uint16_t)(1u << (ev[i].star & 15u));   /* (sounding now or queued: the picture flashes it) */
        if (g->kit)
            snd = kit_pick(g, &ev[i]);
        gen_q_cross(s, t, &ev[i], snd, quiet, !d && !wait, n + d, gen_stars_play, o);
    }
    s->gen_nofl[t] = (uint16_t)((s->gen_nofl[t] & ~crossed) | (crossed & ~noted));
}

/* ---- NEBULA (the Nebula round, Tasks 7 and 10; seq/nebula.h): the particles and the drone play live. Synth tracks only
 * (plp_eff reads a kit's 7 as OFF); no bake. Not exempt from GEN_NOTE_MAX (gen_admit). ---- */
/* the track's voice cap as the engine counts it (neb_params_t.vcap): the sink's (G3: synth_voice_cap); none, or 0 (not a synth:
 * a MIDI track), reads as NVOICE_TRK */
static int gen_neb_vcap(int t, const seq_sink_t *o)
{
    int v = o && o->voices ? o->voices(o->ctx, t) : 0;
    return v > 0 ? v : NVOICE_TRK;
}
/* the track's Nebula record compiled for the engine (setup path): the key and scale are the conductor's (as Stars' non-own
 * path); a record of another kind (or none) reads as the defaults. The drone's voices (Task 10): the chord's, at most vcap - 1
 * (one is left to the particles; none on a track of cap 1: mono, legato, acid), none at level 0 or on a kit (a kit never holds
 * a note). The record is left in *gd (gen_load's fields are in range: the chord below NEB_NCHORD); returns the drone's voices.
 * (vcap past NVOICE_TRK: neb_cfg_build takes 6, and the drone is at most 4 voices anyway) */
static int gen_neb_load(const seq_t *s, int t, int vcap, neb_cfg_t *c, gen_t *gd)
{
    neb_params_t p;
    int sc = s->brain_scale < NBS ? s->brain_scale : 0, dn;
    gen_load(s->P, t, GK_NEBULA, 0, gd);
    dn = gd->ne.drone && !is_drum(s, t) ? neb_chord_n[gd->ne.chord] : 0;
    if (dn > vcap - 1)
        dn = vcap > 1 ? vcap - 1 : 0;
    p.n = gd->ne.count;
    p.rate = gd->ne.rate;
#if MOD_SONG
    {
        const mach_trk_t *m = gen_mtrk(s, t);         /* a machine scene's speed (nebula.h: 2^(idx / 13)) */
        if (m)
            p.rate = (uint8_t)gen_mach_rate(p.rate, m->speed, 13, NEB_RATE_N - 1);
    }
#endif
    p.sigma_pct = gd->ne.spread;
    p.dens = gd->ne.dens;
    p.octs = gd->ne.octs;
    p.oct = (int8_t)(gd->ne.oct - 1);            /* stored 0..10, shown -1..9 */
    p.root = (uint8_t)(s->brain_key % 12);
    p.trk = (uint8_t)t;
    p.scale_mask = BRAIN_SCALE[sc];
    p.drone_n = (uint8_t)dn;                     /* (the particles' poly: the voice cap less the drone's) */
    p.vcap = (uint8_t)(vcap > 255 ? 255 : vcap);
    neb_cfg_build(c, &p);
    return dn;
}
void seq_neb_cfg_vcap(const seq_t *s, int t, int vcap, neb_cfg_t *c)   /* (the UI's copy: the Nebula picture, the tests) */
{
    gen_t gd;
    (void)gen_neb_load(s, t, vcap, c, &gd);
}
/* The drone the record and the key ask for now (at each recompile, gen_neb_sync), dn voices. When the notes, the level or the
 * voices differ from the ones compiled before, the sounding voices end first and the next tick strikes the new ones
 * (gen_neb_drone_tick strikes every voice that does not sound). A drone edit (the level, chord, degree, inversion, octave:
 * dr_vel and dr_sig) also wakes a panic's hush; the conductor's key or scale, the voice cap and the pulse do not. */
static void gen_neb_drone(seq_t *s, int t, const gen_ne_t *ne, int dn, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    uint8_t nb[4] = {0, 0, 0, 0};
    uint16_t sig = (uint16_t)(ne->chord | ne->degree << 4 | ne->inv << 8 | ne->oct << 10);   /* (4 + 4 + 2 + 4 bits) */
    uint32_t note;
    unsigned v, edit = sig != g->dr_sig || ne->drone != g->dr_vel;
    g->dr_pulse = ne->pulse;
    if (dn)
        (void)neb_drone_notes(ne->oct - 1, ne->chord, ne->degree, ne->inv, s->brain_key % 12, g->ncfg.snap, nb);
    note = nb[0] | (uint32_t)nb[1] << 8 | (uint32_t)nb[2] << 16 | (uint32_t)nb[3] << 24;
    if (!edit && dn == g->dr_n && note == g->dr_note)
        return;
    for (v = 0; v < 4; v++)
        if (g->dr_on >> v & 1u)
            gen_kill_tag(s, t, TAG_DRONE | v, o);
    g->dr_on = 0;
    if (t == brain_src(s))
        s->fol_dr = 0;                        /* (the new drone leads at its first strike, muted too) */
    g->dr_pend = (uint8_t)(edit ? 0u : g->dr_pend & DR_HUSH);
    g->dr_note = note;
    g->dr_vel = ne->drone;                    /* (the velocity: with dn > 0 the level is 1..100, max(1, level)) */
    g->dr_n = (uint8_t)dn;
    g->dr_sig = sig;
}
/* The drone's strikes on tick n of a track that sounds (not quiet; gen_neb_drone_tick is the per-tick guard, gen_neb_strike the
 * work, cold): every voice not sounding (the first tick, after a release or a change) is struck and held (len NEVER: it ends
 * through gen_release or gen_neb_drone only); one a budget refuses sets its dr_pend bit and is tried again on the next tick.
 * On a pulse tick (n a multiple of 24 << (5 - pulse): 4 beats .. 1/4 beat; the codec keeps the pulse 0..5) every voice that
 * sounded is struck again, gen_emit_note ending it first (a re-attack; refused, it rings on). Nothing strikes while hushed
 * (DR_HUSH: a panic) or in a fill (as the particles). Bounded: four voices. */
static void gen_neb_strike(seq_t *s, int t, unsigned re, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    unsigned v;
    for (v = 0; v < g->dr_n; v++) {
        unsigned b = 1u << v;
        if ((g->dr_on & b) && !(re & b))
            continue;
        gen_fol_add(s, t, (uint8_t)(g->dr_note >> 8u * v));
        if (gen_emit_note(s, t, TAG_DRONE | v, (uint8_t)(g->dr_note >> 8u * v), g->dr_vel, NEVER, o)) {
            g->dr_on = (uint8_t)(g->dr_on | b);
            g->dr_pend = (uint8_t)(g->dr_pend & ~b);
        } else if (!(g->dr_on & b))
            g->dr_pend = (uint8_t)(g->dr_pend | b);
    }
}
static void gen_neb_drone_tick(seq_t *s, int t, uint32_t n, const seq_sink_t *o)
{
    const gen_rt_t *g = &s->gen[t];
    unsigned re = 0u;
    if (g->dr_pend & DR_HUSH)
        return;
    if (g->dr_pulse && n % (24u << (5u - g->dr_pulse)) == 0u)
        re = g->dr_on;
    if ((g->dr_on != (1u << g->dr_n) - 1u || re) && !s->t[t].fill_on)
        gen_neb_strike(s, t, re, o);
}
/* the FOLLOW source muted: the drone voices it would strike on tick n (gen_neb_drone_tick's rule, fol_dr standing in for
 * dr_on) lead as if struck, so a muted drone drives the chords as a sounding one does */
static void gen_neb_drone_lead(seq_t *s, int t, uint32_t n)
{
    const gen_rt_t *g = &s->gen[t];
    unsigned v, all = (1u << g->dr_n) - 1u, b = all & ~(unsigned)s->fol_dr;
    if (t != brain_src(s) || (g->dr_pend & DR_HUSH))
        return;
    if (g->dr_pulse && n % (24u << (5u - g->dr_pulse)) == 0u)
        b = all;
    for (v = 0; v < g->dr_n; v++)
        if (b >> v & 1u)
            gen_fol_add(s, t, (uint8_t)(g->dr_note >> 8u * v));
    s->fol_dr = (uint8_t)all;
}
/* recompile when the record, the key, the scale or the voice cap moved (a hot edit: A goes on, so a speed edit is continuous
 * and a spread edit moves every particle's phase by dk x A at once: F20); build the state when it is gone (a new start, SEL
 * reset, another engine's words): A = 0, the twinkle seeded from the track index */
static void gen_neb_sync(seq_t *s, int t, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    gen_t gd;
    int kit = is_drum(s, t), vcap = gen_neb_vcap(t, o);
    uint32_t sg = (gen_sig(s, t, kit) ^ (uint32_t)vcap) * 16777619u;
    if (g->ready && g->pl == PL_NEBULA && g->kit == kit && sg == g->sig)
        return;
    if (g->pl != PL_NEBULA || g->kit != kit)
        g->ready = 0;                            /* the words held another engine's state */
    if (!g->ready) {
        gen_release(s, t, o);                    /* (gen_held_clear by g->pl: the old engine's queue and flags) */
        gen_rt_reset(s, t);                      /* (the words, the queue, acc: built again below) */
        neb_reset(&g->nst);
        g->rng = (uint32_t)t;
    }
    gen_neb_drone(s, t, &gd.ne, gen_neb_load(s, t, vcap, &g->ncfg, &gd), o);   /* (the cfg first: the drone takes its snap) */
    g->kit = (uint8_t)kit;
    g->sig = sg;
    g->pl = PL_NEBULA;
    g->ready = 1;
}
/* one particle's note sounds now (from the tick or from the queue): the velocity groove of this tick; a muted track's is a
 * ghost, a track in a fill plays none. The gate is rebuilt from the cfg in force now (neb_gate of the capped speed and the
 * particle's k): a speed or spread edit while a note waits in the queue changes that note's gate. Accepted: the queue entry
 * stays Stars' 6 B (t_neb_queued_gate). */
static void gen_neb_play(seq_t *s, int t, const con_event_t *e, int snd, int quiet, const seq_sink_t *o)
{
    const neb_cfg_t *c = &s->gen[t].ncfg;
    int vel = gt_vel(s, t, &s->gt[t], e->vel);
    uint32_t gate;
    (void)snd;
    gen_fol_add(s, t, e->pitch);
    if (quiet) {
        if (o->ghost)
            o->ghost(o->ctx, t, -1, vel);
        return;
    }
    if (s->t[t].fill_on)
        return;
    gate = neb_gate(c->idx_eff, neb_k(c, (int)c->ofs + (int)e->star));
    (void)gen_emit_note(s, t, TAG_GEN | (uint32_t)(e->star & (NEB_MAX - 1u)), e->pitch, vel, gate * gen_tq(s), o);
}
/* One tick of one NEBULA track at song position n: the due queue entries, then the particles' crossings (neb_tick: at most
 * cfg.poly events), quantized as Stars'. No probability. nofl: bit i, particle i's latest crossing (past the density gate) made
 * no note (past cfg.poly). Bounded: GEN_QN pops, one neb_tick over at most NEB_MAX particles, at most NEB_POLY notes. */
static void gen_neb_tick(seq_t *s, int t, uint32_t n, const seq_sink_t *o)
{
    gen_rt_t *g;
    neb_event_t ev[NEB_POLY];
    uint32_t crossed[2], noted[2] = {0, 0}, d = 0;
    int cnt, i, quiet, wait;
    gen_neb_sync(s, t, o);
    g = &s->gen[t];
    quiet = gen_quiet(s, t);
    if (quiet && (g->sus_on || g->dr_on)) {  /* (a mute lets the drone go: unmuted, the next tick strikes it again) */
        if (t == brain_src(s))
            s->fol_dr = g->dr_on;             /* (what sounded has led already) */
        gen_mute_release(s, t, o);
    }
    if (quiet && g->dr_n)
        gen_neb_drone_lead(s, t, n);
    else if (!quiet && g->dr_n)
        gen_neb_drone_tick(s, t, n, o);       /* (before the particles: Calc III's drone events lead) */
    wait = gen_q_due(s, t, n, quiet, 0, gen_neb_play, o);
    cnt = neb_tick(&g->nst, &g->ncfg, n, &g->rng, ev, crossed);
    if (cnt)
        d = gen_q_delay(s, t, n);
    for (i = 0; i < cnt; i++) {
        con_event_t e;
        e.star = ev[i].i;
        e.pitch = ev[i].pitch;
        e.vel = ev[i].vel;
        noted[e.star >> 5] |= 1u << (e.star & 31u);   /* (sounding now or queued: the picture flashes it) */
        gen_q_cross(s, t, &e, -1, quiet, !d && !wait, n + d, gen_neb_play, o);
    }
    for (i = 0; i < 2; i++)
        g->nst.nofl[i] = (g->nst.nofl[i] & ~crossed[i]) | (crossed[i] & ~noted[i]);
}

/* ticks of the track's division: the record's index straight from its bits, every tick, so a division edit moves the phase at once
 * (addendum 3); a record of another kind, or an unwritten block, reads as the sixteenth */
static uint32_t gen_tps(const seq_t *s, int t, int pl)
{
    int kind = pl == PL_TURING ? GK_TURING : GK_NONE;
    if (plp_is_euclid(pl))                         /* EUCLID (G7): one cell is one track step at the pattern's SCALE */
        return 12u * (uint32_t)ts_halves(tpat(s, t));
    return gen_div_ticks(s->P->gen.ver == GEN_VER ? gen_rec_div(s->P->gen.rec[t], kind) : 0u);
}

/* the engine's parameters and state are current: compile when the record, the key, the scale or the kit changed (a hot edit: no
 * reset); build the state when it is gone (RESET, RESTART, a new engine or kind of track). Called on due ticks only. */
static void gen_sync_eng(seq_t *s, int t, int pl, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    const gen_eng_t *e = &GEN_ENG[pl - PL_STARS];    /* (offset site: STARS .. GRIDS are contiguous, plpages.h asserts it) */
    int kit = is_drum(s, t);
    uint32_t sg = gen_sig(s, t, kit);
    if (g->ready && g->pl == pl && g->kit == kit && sg == g->sig)
        return;
    if (g->pl != pl) {                                     /* another engine's state: its own release first, then its words go */
        int i;
        if (g->ready)
            gen_release(s, t, o);                          /* (gen_held_clear runs g->pl's release hook: the old engine's) */
        for (i = 0; i < GEN_ENG_WORDS; i++)
            g->eng[i] = 0;
        g->ready = 0;
    } else if (g->kit != kit)
        g->ready = 0;                                      /* the same engine on another kind of track: built again */
    e->compile(s, t);
    g->pl = (uint8_t)pl;
    g->kit = (uint8_t)kit;
    g->sig = sg;
    if (!g->ready) {                                       /* (compile may have cleared it too) */
        gen_release(s, t, o);
        e->init(s, t);
        g->ready = 1;
    }
}

/* the velocity of an engine's note after the project's velocity groove, at the tick being served */
static GEN_UNUSED int gen_vel(const seq_t *s, int t, int vel) { return gt_vel(s, t, &s->gt[t], vel); }
/* the track's random stream restarted from the record's seed (0 = auto = the track index): an engine's init calls it */
static GEN_UNUSED void gen_rng_reset(seq_t *s, int t, unsigned stored_seed)
{
    s->gen[t].rng = genrng_init(genrng_eff_seed(stored_seed, t));
}

/* What an engine calls to sound a note: a muted track's note is a ghost (the pump hears it, nothing sounds: the same call a
 * muted STARS track makes), a track in a fill plays none, otherwise the note goes through gen_emit_note. vel is already through
 * gen_vel. gate_ticks 0 holds the note. Returns 1 when a note started. */
static GEN_UNUSED int gen_play_note(seq_t *s, int t, uint32_t tag, int note, int vel, int gate_ticks, const seq_sink_t *o)
{
    gen_fol_add(s, t, note);
    if (gen_quiet(s, t)) {
        if (o->ghost)
            o->ghost(o->ctx, t, -1, vel);
        return 0;
    }
    if (s->t[t].fill_on)
        return 0;
    return gen_emit_note(s, t, tag, note, vel, gate_ticks ? (uint32_t)gate_ticks * gen_tq(s) : NEVER, o);
}
/* the same for a kit hit of sound snd (0..10); the gate is never held (4 ticks at least is the engine's rule) */
static GEN_UNUSED int gen_play_hit(seq_t *s, int t, int snd, int vel, int gate_ticks, const seq_sink_t *o)
{
    if (gen_quiet(s, t)) {
        if (o->ghost)
            o->ghost(o->ctx, t, snd, vel);
        return 0;
    }
    if (s->t[t].fill_on)
        return 0;
    return gen_emit_hit(s, t, snd, vel, (uint32_t)gate_ticks * gen_tq(s), o);
}

#if MOD_SONG && SONG_LIVE
/* ---- the GROOVE player (song machine Task 10; spec S6, S6a, S16, section 3 "Players"): the scene's style's drums, live ----
 * Its grid is the player's step: a sixteenth at 1x, two at 1/2x, half of one at 2x (tps ticks), counted from the scene's
 * line (seq.h sc_bar), so its bars are the scene's and a scene sounds the same each time it plays. At a bar's first step it
 * builds that bar once (sg_groove_bar: the phrase's family, the bar kind, the entropy's ornaments, drawn from the seed and
 * the bar) into its words (gen_grv_t); the phrase's family (sg_phrase_family: S16's sections above entropy 60, the tempo
 * times the speed's band) is drawn once a phrase. Each step plays that step's hits: at the step's start K and S first (the
 * budget's refusals fall on the others: the plan's risk 5), then the others; a hit's swing (the family's, on its swinging
 * lanes, in the hit's tick: the track's GROOVE amount is not applied, gt_v) and a roll's strokes come later in the step, on
 * the ticks they are due (nextk: the per-tick work is one compare). A crash (kit key 10) on step 1 of the scene's first bar,
 * after a fill and at a section's start (the family's STF_CRASH, the record's CRASH on); the bar before a section change
 * drops its kicks (STF_DROP). Every hit through gen_play_hit (mute: a ghost to the pump; a fill: nothing; the budgets; the
 * bake's recorder). On track 1 of a machine scene a change of family is posted for the main loop (seq.h grv_post): the
 * scene's sounds follow (ui.c style_sounds_follow_fam), a step before the phrase line it comes at. */
_Static_assert(GRV_NHIT == SG_NHIT, "a Groove bar's hits: song.h's");
#define GRV_NONE 0xFFFFFFFFu
#define GRV_CRASH_KEY 10              /* the kit key a crash plays (the style reference: an event, not a lane) */
#define GRV_PROG_BARS 4               /* the progression's bars a phrase is at least: the Bass record's length is 1, 2 or 4 and the
                                       * fill 4, 8 or 16, so the phrase is the fill whatever it is (sg_phrase_len; Task 11's bas_plen) */
#define GRV_GATE 4                    /* ticks: a hit's gate (a kit never holds) */
#define GRV_BLOCK_Q8 (256u << 8)      /* a render block (app.h APP_BLOCK), Q8 samples: the budget's span */
/* the parameters in force: the record's; on tracks 1-4 of a machine scene its style, pin, speed, entropy and seed, and the
 * family and sections from its track 1's seed and speed (the triple ui.c style_sounds_follow keys on: on any track the
 * Groove plays the scene's family), the ornaments from the track's own seed */
static void grv_par(const seq_t *s, int t, gen_grv_t *v)
{
    gen_t gd;
    const mach_trk_t *m = gen_mtrk(s, t);
    int spd, fspd, lo, hi;
    gen_load(s->P, t, GK_GROOVE, 1, &gd);
    v->sty = gd.gv.style;
    v->pin = gd.gv.fam;
    v->ent = gd.gv.ent;
    v->seed = v->sseed = gd.gv.seed;
    spd = fspd = gd.gv.speed;
    v->fill = (uint8_t)gen_gv_fill(gd.gv.fill);
    v->crash = gd.gv.crash;
    v->sent = v->ent;
    if (m) {
        const mach_sc_t *c = &s->P->mach.sc[s->scene];
        v->sty = (uint8_t)(c->style < NSTYLE ? c->style : 0);
        v->pin = c->fam;
        v->ent = (uint8_t)(m->entropy > 100 ? 100 : m->entropy);
        v->seed = m->seed;
        v->sseed = c->trk[0].seed;
        v->sent = (uint8_t)(c->trk[0].entropy > 100 ? 100 : c->trk[0].entropy);   /* (the sections: track 1's, review I2) */
        spd = m->speed;
        mach_speed_range(c->trk[0].pl, &lo, &hi);    /* (ui.c sty_bpm: machpages.c mach_spd of track 1) */
        fspd = mach_t1_speed(c) < lo ? lo : mach_t1_speed(c) > hi ? hi : mach_t1_speed(c);   /* (a fugue track 1: 1x) */
    }
    spd = spd < 1 ? 1 : spd > 3 ? 3 : spd;           /* (mach.h mach_speed_range: Groove's 1/2x .. 2x) */
    v->tps = (uint8_t)(GEN_TICKS * 4 / mach_speed_q2(spd));
    v->fq2 = (uint8_t)mach_speed_q2(m ? fspd : spd);
}
/* a hot edit: from the next step on (the bar built again there). The phrase's family is drawn again only when what it is
 * drawn from changed (style, pin, seed, entropy, speed, fill): a key or a crash edit leaves it to the phrase's line, as a
 * tempo change does */
static void grv_compile(seq_t *s, int t)
{
    gen_grv_t *v = &s->gen[t].grv;
    uint32_t was;
    if (!s->gen[t].ready) {
        int i;
        for (i = 0; i < GEN_ENG_WORDS; i++)          /* (ready 0: the words are another engine's) */
            s->gen[t].eng[i] = 0;
    }
    was = (uint32_t)v->sty | (uint32_t)v->pin << 4 | (uint32_t)v->fq2 << 8 | (uint32_t)v->fill << 16 | (uint32_t)v->ent << 24;
    was ^= (uint32_t)v->sseed * 2654435761u ^ (uint32_t)v->sent * 40503u;
    grv_par(s, t, v);
    if (was != (((uint32_t)v->sty | (uint32_t)v->pin << 4 | (uint32_t)v->fq2 << 8 | (uint32_t)v->fill << 16 |
                 (uint32_t)v->ent << 24) ^ (uint32_t)v->sseed * 2654435761u ^ (uint32_t)v->sent * 40503u))
        v->ph = GRV_NONE;
    v->bar = GRV_NONE;
    v->nextk = 0;
}
static void grv_init(seq_t *s, int t)
{
    gen_grv_t *v = &s->gen[t].grv;
    v->bar = v->ph = GRV_NONE;
    v->n = 0;
    v->nextk = 0;
    v->scn = 0;
}
/* the tempo times the family's speed (BPM: the families' bands), exactly as the main loop's (ui.c sty_bpm: whole BPM x the
 * speed of track 1) */
static int grv_bpm(const seq_t *s, const gen_grv_t *v)
{
    int x10 = (int)(s->bpm * 10.0f + 0.5f);
    return x10 / 10 * v->fq2 / 4;
}
static int grv_family(const seq_t *s, const gen_grv_t *v, uint32_t ph)
{
    return sg_phrase_family(&STYLE[v->sty], v->pin, v->sseed, grv_bpm(s, v), v->sent, ph);
}
/* the family post (seq.h grv_post): a machine scene's Groove (tracks 1-4: the scene's family, whichever track), a family other
 * than the last posted */
static void grv_post(seq_t *s, int t, int fam)
{
    uint16_t key = (uint16_t)((unsigned)(fam + 1) << 8 | (unsigned)(s->scene + 1));
    if (!gen_mtrk(s, t) || key == s->grv_last)
        return;
    s->grv_last = key;
    s->grv_post = ((s->grv_post >> 16) + 1u) << 16 | key;
}
/* the K and S sounds (a layered key counts two) on step st of the bar held */
static int grv_ks_on(const gen_grv_t *v, int st)
{
    int i, k = 0;
    const sty_fam_t *f = &STYLE[v->sty].fam[v->fam];
    for (i = 0; i < v->n; i++)
        if ((v->hit[i] & 15u) == (unsigned)st && (v->hit[i] >> 4 & 7u) <= SL_S)
            k += 1 + ((f->key[v->hit[i] >> 4 & 7u] >> 4) != 0);
    return k;
}
/* bar `bar` (the player's, from the scene's line): its phrase's family (once a phrase), kind, hits, crash */
static void grv_bar(seq_t *s, int t, uint32_t bar)
{
    gen_grv_t *v = &s->gen[t].grv;
    const style_t *st = &STYLE[v->sty];
    sg_hit_t h[SG_NHIT];
    uint32_t plen = (uint32_t)sg_phrase_len(GRV_PROG_BARS, v->fill), ph = bar / plen;
    int i, n, drop = 0, sect = 0, fl;
    if (ph != v->ph || v->scn != s->scene + 1u) {
        v->fam = (uint8_t)grv_family(s, v, ph);
        v->ph = ph;
        grv_post(s, t, v->fam);
    }
    fl = st->fam[v->fam].flags;
    if (v->sent > SG_ENT_STRUCT && (fl & (STF_CRASH | STF_DROP))) {   /* (at most two section draws a bar, when they can differ) */
        if ((fl & STF_DROP) && bar % plen == plen - 1u)
            drop = sg_section(v->sseed, v->sent, ph + 1u) != sg_section(v->sseed, v->sent, ph);
        if (ph && bar % plen == 0u)
            sect = sg_section(v->sseed, v->sent, ph) != sg_section(v->sseed, v->sent, ph - 1u);
    }
    v->sw = (uint8_t)((sg_swing_tick(1, st->fam[v->fam].swing) - GEN_TICKS) * v->tps / GEN_TICKS);   /* (an odd step's
                                                      * swing, once a bar: song.h's, scaled to the player's step) */
    v->kind = (uint8_t)sg_bar_kind((int)bar, v->fill, st->fam[v->fam].var);
    n = sg_groove_bar(st, v->fam, v->kind, v->ent, sg_rng(v->seed, bar, t), h);
    v->n = 0;
    for (i = 0; i < n; i++)
        if (!(drop && h[i].lane == SL_K))
            v->hit[v->n++] = (uint16_t)(h[i].step | h[i].lane << 4 | (h[i].vel & 127u) << 7 |
                                        (unsigned)(h[i].rat > 1 ? h[i].rat - 1 : 0) << 14);
    v->cr = (uint8_t)(v->crash && (fl & STF_CRASH) &&
                      (bar == 0u || sect || sg_bar_kind((int)bar - 1, v->fill, st->fam[v->fam].var) == SB_FILL));
    v->bar = bar;
    v->scn = (uint8_t)(s->scene + 1u);
}
/* the offset (ticks in the step) of stroke j of hit x: its swing (the family's, on its swinging lanes: song.h's tick, in a
 * sixteenth's 24 ticks, scaled to the player's step), the roll's strokes spread over what is left of the step */
static int grv_off(const gen_grv_t *v, const sty_fam_t *f, unsigned x, int j)
{
    int lane = (int)(x >> 4 & 7u), r = (int)(x >> 14) + 1, b = 0;
    if ((x & 1u) && (f->swing_lanes >> lane & 1u))   /* (an odd step on a swinging lane: sg_swing_tick's, kept in sw) */
        b = v->sw;
    return b + j * (v->tps - b) / r;
}
/* the next offset after `off` in step st at which a stroke is due, 0 none */
static int grv_next(const gen_grv_t *v, const sty_fam_t *f, int st, int off)
{
    int i, j, best = 0;
    for (i = 0; i < v->n; i++)
        if ((v->hit[i] & 15u) == (unsigned)st)
            for (j = 0; j <= (int)(v->hit[i] >> 14); j++) {
                int k = grv_off(v, f, v->hit[i], j);
                if (k > off && (!best || k < best))
                    best = k;
            }
    return best;
}
/* the K and S strokes (a layered key counts two) due after offset off of step st within span ticks: the rest of the step's,
 * and the next step's (ksn) when its start is that near */
static int grv_ks_due(const gen_grv_t *v, const sty_fam_t *f, int st, int off, int span)
{
    int i, j, k = 0;
    for (i = 0; i < v->n; i++) {
        unsigned x = v->hit[i];
        if ((x & 15u) != (unsigned)st || (x >> 4 & 7u) > SL_S)
            continue;
        for (j = 0; j <= (int)(x >> 14); j++) {
            int d = grv_off(v, f, x, j);
            if (d > off && d <= off + span)
                k += 1 + ((f->key[x >> 4 & 7u] >> 4) != 0);
        }
    }
    return k + (v->tps - off <= span ? v->ksn : 0);
}
/* a hit of key `key` (1..11) at vel, once a tick (*done: the keys this offset played; a lane layered on another's key, a fill's
 * tom on a lane's key, the crash on a P lane's: the first, the K and S, plays). One that is not K or S leaves the note budget
 * (GEN_NOTE_MAX: a render block's) room for the K and S strokes due within a block from now: refused so, it is counted with
 * the budget's refusals */
#if SIG_BUILT
/* the signature track in force (mach.h MACH_F_SIG): the project's SIGNATURE on, a machine scene, track 5 a kit holding the
 * pack's kit (its key 1 one of the pack's models; another kit loaded there: the lanes back on track 1) */
static int sig_on(const seq_t *s)
{
    const uint8_t *p = s->par[MACH_SIG_TRK];
    return (s->P->mach.flags & MACH_F_SIG) && gen_mtrk(s, 0) && p[TP_ENGINE] == EG_DRUMLINE &&
           (unsigned)(p[TP_DRUM(0, DP_MODEL)] - MACH_SIG_M0) < 4u;
}
#endif
/* the hit, played on track `to` (t's own; a pack lane's: track 5, sig_on), its budget, mute and fill that track's */
static void grv_hit(seq_t *s, int t, int to, int key, int vel, int ks, int st, int off, uint16_t *done,
                    const seq_sink_t *o)
{
    const gen_grv_t *v = &s->gen[t].grv;
    if (key < 1 || key > NDRUM || (*done >> key & 1u))
        return;
    *done |= (uint16_t)(1u << key);
    if (!ks && !gen_quiet(s, to) && !s->t[to].fill_on) {
        uint32_t tq = gen_tq(s);
        int span = tq ? (int)(GRV_BLOCK_Q8 / tq) : v->tps;
        if (s->gen_n + grv_ks_due(v, &STYLE[v->sty].fam[v->fam], st, off, span) >= GEN_NOTE_MAX) {
            gen_drop_count(s, to, &s->gen_n_drop);
            s->gen_rot_due = 1;
            return;
        }
    }
    grv_ks_now = (uint8_t)(ks != 0);                 /* (gen_admit: a K or S hit past the block's note budget) */
#if SIG_BUILT
    grv_sig_now = (uint8_t)(to != t);
#endif
    (void)gen_play_hit(s, to, key - 1, vel, GRV_GATE, o);
    grv_ks_now = 0;
#if SIG_BUILT
    grv_sig_now = 0;
#endif
}
/* the strokes of step st due at offset off: K and S first, then the rest; the crash after K and S on step 1 */
static void grv_play(seq_t *s, int t, int st, int off, const seq_sink_t *o)
{
    gen_grv_t *v = &s->gen[t].grv;
    const sty_fam_t *f = &STYLE[v->sty].fam[v->fam];
    int pass, i, j;
    uint16_t done = 0;
#if SIG_BUILT
    uint16_t done5 = 0;                               /* (track 5's keys this offset played: its own kit's) */
    const uint8_t *sig = t == 0 && sig_on(s) ? STYLE_SIG[v->sty][v->fam] : 0;
#endif
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < v->n; i++) {
            unsigned x = v->hit[i];
            int lane = (int)(x >> 4 & 7u), key;
            if ((x & 15u) != (unsigned)st || (lane <= SL_S) != !pass)
                continue;
            for (j = 0; j <= (int)(x >> 14) && grv_off(v, f, x, j) != off; j++)
                ;
            if (j > (int)(x >> 14))
                continue;
            key = f->key[lane] & 15;
            if (v->kind == SB_FILL && lane >= SL_P1 && f->fill_key[lane - SL_P1])
                key = f->fill_key[lane - SL_P1];
#if SIG_BUILT
            else if (sig && lane >= SL_P1 && sig[lane - SL_P1]) {   /* (a pack lane: the pack kit's key on track 5; no P
                                                      * lane is layered: tools/gen_styles.py sig_lanes) */
                grv_hit(s, t, MACH_SIG_TRK, sig[lane - SL_P1], (int)(x >> 7 & 127u), 0, st, off, &done5, o);
                continue;
            }
#endif
            if (!pass) {                              /* (the host's: the K and S strokes due, expect ksmiss) */
                KS_PLAN(s, t, key);
                if (f->key[lane] >> 4)
                    KS_PLAN(s, t, f->key[lane] >> 4);
            }
            grv_hit(s, t, t, key, (int)(x >> 7 & 127u), !pass, st, off, &done, o);
            if (f->key[lane] >> 4)
                grv_hit(s, t, t, f->key[lane] >> 4, (int)(x >> 7 & 127u), !pass, st, off, &done, o);
        }
        if (!pass && st == 0 && off == 0 && v->cr)
            grv_hit(s, t, t, GRV_CRASH_KEY, SG_VEL_ACCENT - 10, 0, st, off, &done, o);
    }
}
/* a tick is due: a step's start, a stroke's tick (nextk), or (no engine yet) a 32nd's start, the finest step */
static int grv_due(const seq_t *s, int t, uint32_t n)
{
    const gen_rt_t *g = &s->gen[t];
    uint32_t k;
    if (!g->ready || g->pl != PL_GROOVE || !g->grv.tps)
        return n % (GEN_TICKS / 2u) == 0u;
    k = n % g->grv.tps;
    return k == 0u || k == g->grv.nextk;
}
static void grv_call(seq_t *s, int t, const seq_sink_t *o)
{
    gen_grv_t *v = &s->gen[t].grv;
    uint32_t cur = s->step_tick - 1u, n = s->gt[t].s * GEN_TICKS + s->gt[t].k, p;
    int32_t rel = (int32_t)(n - ((cur & ~15u) - 16u * s->sc_bar) * GEN_TICKS);   /* ticks from the scene's line */
    int off, st;
    if (rel < 0 || !v->tps)
        return;                                      /* (a tick of the scene before, served late) */
    p = (uint32_t)rel / v->tps;
    off = (int)((uint32_t)rel % v->tps);
    st = (int)(p & 15u);
    if (off == 0) {
        uint32_t bar = p >> 4;
        if (bar != v->bar || v->scn != s->scene + 1u)
            grv_bar(s, t, bar);                      /* (a bar's first step; or entered, edited, mid-bar: from here) */
        v->step = (uint8_t)st;
        v->ksn = (uint8_t)grv_ks_on(v, (st + 1) & 15);
        grv_play(s, t, st, 0, o);
        v->nextk = (uint8_t)grv_next(v, &STYLE[v->sty].fam[v->fam], st, 0);
        if (st == 15 && (bar + 1u) % (uint32_t)sg_phrase_len(GRV_PROG_BARS, v->fill) == 0u)
            grv_post(s, t, grv_family(s, v, (bar + 1u) / (uint32_t)sg_phrase_len(GRV_PROG_BARS, v->fill)));   /* (the next
                                                      * phrase's family a step early: its sounds staged by its line) */
    } else if (st == v->step && off == v->nextk) {
        grv_play(s, t, st, off, o);
        v->nextk = (uint8_t)grv_next(v, &STYLE[v->sty].fam[v->fam], st, off);
    }
}

/* ---- the BASS player (song machine Task 11; spec S7, section 3 "Harmony"): the scene's bass, live, and its harmony ----
 * Its grid is the player's step (tps ticks: two sixteenths at 1/2x, one at 1x, half of one at 2x), counted from the scene's
 * line (seq.h sc_bar), as the Groove's. Its phrase is track 1's Groove record's FILL (sg_phrase_len: max(progression, fill)
 * = the fill; track 1 no Groove: the record's default, 8 bars), so drums and bass agree on the phrase and S16's sections.
 * Once a phrase (a change of the phrase, its length, the key, the scale, the scene or a recompile: bas_prog) it draws the
 * phrase's family (sg_phrase_family, from track 1's seed and speed: the triple the Groove and the sounds use), its seed in
 * the section (sg_phrase_seed), the progression (sg_progression: the record's length 1, 2 or 4 bars, anchoring) with its
 * chords' conductor words (sg_chord_word, BAS_CPLX) and the family's template (sg_bass_tpl). At a bar's first step it builds
 * that bar once (sg_bass_bar: the chord of the bar, S7's knobs; the structure from the phrase's seed and the bar in the
 * progression, so at entropy 0 every pass of the progression is the same; entropy's choices and passing notes from the
 * bar's own draws). Each step plays its note (one at most): on an odd step later by the family's swing (MPC, the whole
 * sixteenth grid: the track's GROOVE amount is not applied, gt_v), its length the template's (a tie overlaps the next note:
 * a slide). Its harmony hook (bas_harmony), when its track is the FOLLOW source, sets the conductor's chord at the first tick
 * of each chord's span (brain_set_prog: the root and the word compiled with the progression); the other positions return
 * at once. Its own notes are never shifted by the conductor (the source: brain_follows) and set no chord (gen_harm). */
#define BAS_NONE 0xFFFFFFFFu
#define BAS_OK 0x5Bu                  /* gen_bas_t.ok: the parameters loaded (zeroed words: not) */
#define BAS_CPLX 40                   /* the conductor word's complexity: up to its 7th, the fifth kept (sg_chord_word 25..59;
                                       * review I4): a harmony listener snaps onto 3 or 4 tones */
#define BAS_LOW 28                    /* the register (review C1): the sounding roots E1..D#2 (MIDI 28..39, 41-78 Hz) at OCTAVE 0,
                                       * whatever the key, an octave up a step of OCTAVE; the track's sound's octave (TP_OCT,
                                       * a bass preset's two down) is made up for */
#define BAS_SALT 8                    /* sg_rng's salt of a bar's own draws (entropy's), past the tracks' */
static const uint8_t BAS_VEL[3] = {72, 92, 112};   /* (sg_bass_bar's velocities: a passing note, a note, an accent) */
_Static_assert(BAS_NPROG == SG_NPROG, "a progression's chords: song.h's");
/* the parameters in force: the record's; on tracks 1-4 of a machine scene its style, pin, speed, entropy and seed, the family
 * and sections from track 1's seed and speed (as grv_par) */
static void bas_par(const seq_t *s, int t, gen_bas_t *v)
{
    gen_t gd;
    const mach_trk_t *m = gen_mtrk(s, t);
    int spd, fspd, lo, hi;
    gen_load(s->P, t, GK_BASS, 0, &gd);
    v->sty = gd.bs.style;
    v->pin = gd.bs.fam;
    v->ent = gd.bs.ent;
    v->seed = v->sseed = gd.bs.seed;
    v->sent = v->ent;
    spd = fspd = gd.bs.speed;
    v->dens = gd.bs.dens;
    v->anch = gd.bs.anch;
    v->intv = gd.bs.intv;
    v->octs = gd.bs.octs;
    v->boct = gd.bs.oct;
    v->len = (uint8_t)gen_bs_len(gd.bs.len);
    if (m) {
        const mach_sc_t *c = &s->P->mach.sc[s->scene];
        v->sty = (uint8_t)(c->style < NSTYLE ? c->style : 0);
        v->pin = c->fam;
        v->ent = (uint8_t)(m->entropy > 100 ? 100 : m->entropy);
        v->seed = m->seed;
        v->sseed = c->trk[0].seed;
        v->sent = (uint8_t)(c->trk[0].entropy > 100 ? 100 : c->trk[0].entropy);   /* (the sections: track 1's, review I2) */
        spd = m->speed;
        mach_speed_range(c->trk[0].pl, &lo, &hi);
        fspd = mach_t1_speed(c) < lo ? lo : mach_t1_speed(c) > hi ? hi : mach_t1_speed(c);   /* (a fugue track 1: 1x) */
    }
    spd = spd < 1 ? 1 : spd > 3 ? 3 : spd;
    v->tps = (uint8_t)(GEN_TICKS * 4 / mach_speed_q2(spd));
    v->fq2 = (uint8_t)mach_speed_q2(m ? fspd : spd);
    v->ok = BAS_OK;
}
/* a hot edit (the record, the key, the scale, the machine scene's settings): the bar from the next step, the progression drawn
 * again at once (the caches' key moves) */
static void bas_compile(seq_t *s, int t)
{
    gen_bas_t *v = &s->gen[t].bas;
    if (!s->gen[t].ready && v->ok != BAS_OK) {
        int i;
        for (i = 0; i < GEN_ENG_WORDS; i++)          /* (ready 0: the words may be another engine's) */
            s->gen[t].eng[i] = 0;
    }
    bas_par(s, t, v);
    v->gen++;
    v->bar = v->ph = BAS_NONE;
    v->hci = 0;
}
static void bas_init(seq_t *s, int t)
{
    gen_bas_t *v = &s->gen[t].bas;
    v->bar = v->ph = BAS_NONE;
    v->hci = 0;
    v->nk = 0;
    v->scn = 0;
}
/* ticks from the scene's line to song position n (negative: a tick of the scene before, served late) */
static int32_t gen_rel_at(uint32_t step_tick, uint32_t sc_bar, uint32_t n)   /* (from the words: seq_sg_view's copy too) */
{
    uint32_t cur = step_tick - 1u;
    return (int32_t)(n - ((cur & ~15u) - 16u * sc_bar) * GEN_TICKS);
}
static int32_t bas_rel(const seq_t *s, uint32_t n) { return gen_rel_at(s->step_tick, s->sc_bar, n); }
/* the player's step (0..15) at rel ticks from the scene's line, tps ticks a step: the one started last (-1: none). The
 * Chords' (chd_call) and its picture's (seq_sg_view: which keys sound) */
static int gen_pl_step(int32_t rel, unsigned tps) { return rel < 0 || !tps ? -1 : (int)((uint32_t)rel / tps & 15u); }
/* the phrase's bars: track 1's Groove record's fill whenever track 1 holds one (played or baked: the phrase stays; review
 * M2) (the Bass's phrase = the drums': sg_phrase_len(len, fill) = fill, as fill >= 4 >= len); none: the record's default
 * fill (gen_fd_get reads a record of another kind as the defaults) */
static int bas_plen(const seq_t *s, int len)
{
    return sg_phrase_len(len, gen_gv_fill(gen_fd_get(s->P->gen.rec[0], GK_GROOVE, GFGV_FILL)));
}
/* the progression of bar's phrase in the words: drawn again only when the phrase or what it is drawn from changed (once a
 * phrase: the family, the section's seed, the chords and their words, the template, the swing). Called at bar lines (and a
 * mid-bar entry): bounded, no loop over the song */
static __attribute__((noinline)) void bas_prog(seq_t *s, int t, uint32_t bar)
{
    gen_bas_t *v = &s->gen[t].bas;
    const style_t *st = &STYLE[v->sty < NSTYLE ? v->sty : 0];
    int plen = bas_plen(s, v->len), key = s->brain_key % 12, scale = s->brain_scale, i, n, tpl;
    uint32_t tb1 = 16u * GEN_TICKS * 4u / (v->fq2 ? v->fq2 : 4u);   /* (a bar of track 1's, in ticks: review I3) */
    uint32_t ph = bar * 16u * v->tps / tb1 / (uint32_t)plen, pk;
    sg_chord_t c[SG_NPROG];
    pk = (uint32_t)plen | (uint32_t)key << 8 | (uint32_t)(scale & 15) << 12 | (uint32_t)(s->scene + 1u) << 16 |
         (uint32_t)v->gen << 24;
    if (ph == v->ph && pk == v->pk)
        return;
    v->fam = (uint8_t)sg_phrase_family(st, v->pin, v->sseed, (int)(s->bpm * 10.0f + 0.5f) / 10 * v->fq2 / 4, v->sent, ph);
    v->pseed = sg_phrase_seed(v->seed, v->sseed, v->sent, ph);
    n = sg_progression(st, v->fam, v->pseed, key, scale, v->len, v->anch, c);
    tpl = sg_bass_tpl(st, v->fam, v->pseed);
    v->tpl = (uint8_t)(tpl < 0 ? 255 : tpl);
    v->np = (uint8_t)n;
    for (i = 0; i < n; i++) {
        v->prd[i] = c[i].root_deg;
        v->prq[i] = c[i].quality;
        v->prb[i] = c[i].bars;
        v->cw[i] = sg_chord_word(&c[i], key, scale, BAS_CPLX);
    }
    v->sw = (uint8_t)((sg_swing_tick(1, st->fam[v->fam % STY_NFAM].swing) - GEN_TICKS) * v->tps / GEN_TICKS);
    v->ph = ph;
    v->pk = pk;
    v->hci = 0;                                      /* (the chord in force is drawn again: the hook sets it) */
}
/* the chord (0-based) bar plays, whether bar is its first in *first; -1 none (no progression) */
static int bas_chord(const gen_bas_t *v, uint32_t bar, int *first)
{
    int i, at = 0, b = (int)(bar % (v->len ? v->len : 1u));
    for (i = 0; i < v->np; i++) {
        if (b < at + v->prb[i]) {
            *first = b == at;
            return i;
        }
        at += v->prb[i];
    }
    *first = 0;
    return v->np ? v->np - 1 : -1;
}
static void bas_scene(seq_t *s, gen_bas_t *v)   /* another scene: its caches go (its bars and progression from its line) */
{
    if (v->scn != s->scene + 1u) {
        v->bar = v->ph = BAS_NONE;
        v->hci = 0;
        v->scn = (uint8_t)(s->scene + 1u);
    }
}
/* bar `bar` (the player's, from the scene's line): sg_bass_bar on the bar's chord into note[] / meta[] */
static void bas_bar(seq_t *s, int t, uint32_t bar)
{
    gen_bas_t *v = &s->gen[t].bas;
    sg_ev_t ev[SG_NEV];
    sg_chord_t c;
    sg_bass_par_t p;
    int i, n, first, ci;
    bas_prog(s, t, bar);
    for (i = 0; i < 16; i++)
        v->note[i] = 0;
    v->bar = bar;
    ci = bas_chord(v, bar, &first);
    if (ci < 0 || v->tpl == 255)
        return;
    c.root_deg = v->prd[ci];
    c.quality = v->prq[ci];
    c.bars = v->prb[ci];
    p.density = v->dens;
    p.anchoring = v->anch;
    p.interval = v->intv;
    p.octave = v->octs;
    {                                                /* (the register: sounding roots from E1 + OCTAVE octaves) */
        int lw = BAS_LOW + 12 * v->boct + 12 * (2 - (s->par[t][TP_OCT] > 4 ? 2 : s->par[t][TP_OCT]));
        p.low = (uint8_t)(lw < 0 ? 0 : lw > 100 ? 100 : lw);
    }
    p.next = 0;
    if (v->np > 1 && bas_chord(v, bar + 1u, &i) != ci && i) {   /* (the next bar starts another chord: its root, for LEAP's
                                                      * approach) */
        sg_chord_t nc;
        int k = bas_chord(v, bar + 1u, &i);
        nc.root_deg = v->prd[k];
        nc.quality = v->prq[k];
        nc.bars = 1;
        p.next = (uint8_t)(1 + sg_chord_root(&nc, s->brain_key) % 12);
    }
    p.key = (uint8_t)(s->brain_key % 12);
    p.scale = s->brain_scale;
    p.entropy = v->ent;
    p.vary = sg_rng(v->pseed, bar, t + BAS_SALT);    /* (the bar's own: loop to loop they vary) */
    n = sg_bass_bar(&STYLE[v->sty < NSTYLE ? v->sty : 0], v->tpl, &c, &p, sg_rng(v->pseed, bar % v->len, t), ev);
    for (i = 0; i < n; i++) {
        int gap = (i + 1 < n ? ev[i + 1].step : 16) - ev[i].step, len = ev[i].len16 < 1 ? 1 : ev[i].len16 > 16 ? 16 : ev[i].len16;
        v->note[ev[i].step & 15] = ev[i].note;
        v->meta[ev[i].step & 15] = (uint8_t)(len | (ev[i].vel >= 112 ? 2 : ev[i].vel >= 92 ? 1 : 0) << 5 | (len > gap) << 7);
    }
}
/* step st's note: a tie its whole length (it overlaps the next note's start: a slide), a long note to just before the next,
 * a short one three quarters of a step */
static void bas_play(seq_t *s, int t, int st, const seq_sink_t *o)
{
    gen_bas_t *v = &s->gen[t].bas;
    int m = v->meta[st], len = m & 31, gate;
    if (!v->note[st])
        return;
    gate = (m & 128) ? len * v->tps : len > 1 ? len * v->tps - v->tps / 8 : v->tps * 3 / 4;
    v->tg ^= 1u;
    (void)gen_play_note(s, t, TAG_GEN | v->tg, v->note[st], gen_vel(s, t, BAS_VEL[(m >> 5 & 3) % 3]), gate < 1 ? 1 : gate, o);
}
/* a tick is due: a step's start, its swung note's tick, or (no engine yet) a 32nd's start */
static int bas_due(const seq_t *s, int t, uint32_t n)
{
    const gen_rt_t *g = &s->gen[t];
    uint32_t k;
    if (!g->ready || g->pl != PL_BASS || !g->bas.tps)
        return n % (GEN_TICKS / 2u) == 0u;
    k = n % g->bas.tps;
    return k == 0u || (g->bas.nk && k == g->bas.nk);
}
static void bas_call(seq_t *s, int t, const seq_sink_t *o)
{
    gen_bas_t *v = &s->gen[t].bas;
    int32_t rel = bas_rel(s, s->gt[t].s * GEN_TICKS + s->gt[t].k);
    uint32_t p;
    int off, st;
    if (rel < 0 || !v->tps)
        return;                                      /* (a tick of the scene before, served late) */
    bas_scene(s, v);
    p = (uint32_t)rel / v->tps;
    off = (int)((uint32_t)rel % v->tps);
    st = (int)(p & 15u);
    if (off == 0) {
        if (p >> 4 != v->bar)
            bas_bar(s, t, p >> 4);                   /* (a bar's first step; or entered, edited, mid-bar: from here) */
        v->step = (uint8_t)st;
        v->nk = (uint8_t)((st & 1) && v->note[st] ? v->sw : 0);
        if (!v->nk)
            bas_play(s, t, st, o);
    } else if (st == v->step && off == v->nk) {
        bas_play(s, t, st, o);
        v->nk = 0;
    }
}
/* the harmony hook (gen_eng_t.harmony), called for every song position while the Bass's track is the FOLLOW source. A position
 * inside a bar returns at once while the chord set last still stands (a modulo and two compares); at a bar line, or when the
 * chord was moved (a key change; another source's while FOLLOW pointed there) or never set, the bar's chord: set at the first
 * tick of its span (its first bar's line), and whenever the one in force is not it. Before the engine is built (ready 0) it
 * works from the record: the parameters loaded into the words (no other engine's then: sync zeroes them on a change) */
static void bas_harmony(seq_t *s, int t, uint32_t n)
{
    gen_rt_t *g = &s->gen[t];
    gen_bas_t *v = &g->bas;
    int32_t rel;
    uint32_t bl, bar;
    int ci, first;
    if (g->ready && g->pl != PL_BASS)
        return;                                      /* (another engine's words, for the few ticks to the Bass's first) */
    if (!g->ready && (g->pl != PL_BASS || v->ok != BAS_OK)) {   /* (ready 0: another engine's stale words, or none: review M1) */
        int i;
        for (i = 0; i < GEN_ENG_WORDS; i++)
            g->eng[i] = 0;
        g->pl = PL_BASS;                             /* (the words are the Bass's now: its sync compiles and builds them) */
        bas_compile(s, t);
    }
    rel = bas_rel(s, n);
    bl = 16u * v->tps;
    if (rel < 0 || !bl || (v->scn == s->scene + 1u && (uint32_t)rel % bl && v->hci && s->brain_chord == v->cw[v->hci - 1]))
        return;
    if (v->scn != s->scene + 1u)
        bas_par(s, t, v);                            /* (a scene's line: its parameters now, the engine's sync recompiles at its
                                                      * call, after this position's pre-pass) */
    bas_scene(s, v);
    bar = (uint32_t)rel / bl;
    bas_prog(s, t, bar);
    ci = bas_chord(v, bar, &first);
    if (ci < 0)
        return;
    if ((first && (uint32_t)rel % bl == 0u) || v->hci != ci + 1 || s->brain_chord != v->cw[ci]) {
        sg_chord_t c;
        c.root_deg = v->prd[ci];
        c.quality = v->prq[ci];
        c.bars = v->prb[ci];
        brain_set_prog(s, sg_chord_root(&c, s->brain_key), v->cw[ci], v->prq[ci]);
        v->hci = (uint8_t)(ci + 1);
    }
}
/* a machine scene's baked Bass (track t: baked there, the scene's player for it the Bass), the FOLLOW source (song machine Task
 * 14 fix 2; S13: the song sounds the same after the switch). Its harmony hook (gen_harm) draws the progression the live Bass
 * would (the same words, parameters and phrase: bas_par, bas_prog, from the scene's style, family, seeds, key and scale; once
 * a progression change, bounded) and, at each of the player's bar lines, sets that bar's chord with its quality
 * (brain_set_prog) when the baked pattern's first note in the bar is the chord's root, so the Chords, the arp lead and the
 * harmony listeners hear the live chords, and busy Change Density's transitions come back (chd_next reads the same words).
 * Another first note (an edited bass): its plain triad (brain_set_near_notes). The words are the track's own (no engine runs
 * there: its player is off), compiled whenever the scene's settings change (gen_sig), as gen_sync would */
static int bas_baked(const seq_t *s, int t)
{
    const mach_trk_t *m = gen_mtrk(s, t);
    return m && m->baked && m->pl == MACH_PL_BASS && !is_drum(s, t);
}
static __attribute__((noinline)) void bas_harmony_baked(seq_t *s, int t, uint32_t n)
{
    gen_rt_t *g = &s->gen[t];
    gen_bas_t *v = &g->bas;
    const tpat_t *tp = tpat(s, t);
    uint32_t sg = gen_sig(s, t, 0), bl, bar, six, sp, len;
    int32_t rel;
    int ci, first, nt = 0, root;
    sg_chord_t c;
    if (g->pl != PL_BASS || v->ok != BAS_OK || g->sig != sg) {
        if (g->pl != PL_BASS || v->ok != BAS_OK) {   /* (another engine's words, or none: no engine runs on the track) */
            for (int i = 0; i < GEN_ENG_WORDS; i++)
                g->eng[i] = 0;
            g->ready = 0;
            g->pl = PL_BASS;
        }
        bas_compile(s, t);
        g->sig = sg;
    }
    rel = bas_rel(s, n);
    bl = 16u * v->tps;
    if (rel < 0 || bl < GEN_TICKS || (v->scn == s->scene + 1u && v->hci && (uint32_t)rel % bl))
        return;                                      /* (inside a bar: the chord set at its line stands) */
    if (v->scn != s->scene + 1u)
        bas_par(s, t, v);
    bas_scene(s, v);
    bar = (uint32_t)rel / bl;
    bas_prog(s, t, bar);
    ci = bas_chord(v, bar, &first);
    if (ci < 0)
        return;
    c.root_deg = v->prd[ci];
    c.quality = v->prq[ci];
    c.bars = v->prb[ci];
    root = sg_chord_root(&c, s->brain_key);
    six = bar * bl / GEN_TICKS;                      /* (the bar's first sixteenth from the scene's line: the baked pattern's
                                                      * phase, a bake lands on a multiple of its length from that line) */
    sp = bl / GEN_TICKS;
    len = (uint32_t)pat_len(tp);
    for (uint32_t i = 0; i < sp && i < NSTEP && !nt; i++)
        nt = low_note(tp->st[(six + i) % len].note, SN);
    if (!nt || ((nt - root) % 12 + 12) % 12 == 0)
        brain_set_prog(s, root, v->cw[ci], v->prq[ci]);
    else {
        uint8_t x = (uint8_t)nt;
        brain_set_near_notes(s, &x, 1);
    }
    v->hci = (uint8_t)(ci + 1);
}

/* ---- the CHORDS player (song machine Task 12; spec S8, S5, section 3 "Harmony"): chords following the conductor ----
 * It never draws a progression: it reads the conductor's chord (brain_chord, and brain_q, the quality a player's progression
 * gave it: the Bass's), so its root follows the bass. Its grid is the player's step (tps ticks, as the Bass's) from the
 * scene's line; its phrase clock and sections are track 1's, as the Bass's (the phrase's seed: sg_phrase_seed). Once a bar
 * (chd_bar) it plans the bar: the style's stab rhythm (one of its two, the phrase's seed's pick; a held style's: the bar's
 * first step) through Hold Density: up to 50 a stab rings from a sixteenth to a beat, never past the next stab (a held
 * style's chord from half the bar to all of it: a pad); above 50 the later stabs are tied over and the first moved to the
 * bar line, chance (hold - 50) x 2 % each (from the phrase's seed and the bar in four, so a loop repeats), the bar's last
 * note tied into the next bar with that chance (100: one tie a chord); a tie that bar does not continue ends at its bar's
 * end. Once a change of the conductor's chord (chd_call) it colours the chord at its Complexity (sg_chord_word_at on the
 * root and brain_q; another source's chord as it is) and voices it in the style's way (chd_voice: close, rootless, parallel
 * or fifths; review I3), and the notes held from the chord before end there. A hot edit (a knob) keeps what rings: the bar
 * is planned again and, for the voicing's knobs, the chord voiced again at the next onset (review I5). Busy Change Density:
 * when the FOLLOW source is a live Bass, its next chord is known (its progression: bas_chord), and with chance chg % a
 * change gets, on the last beat before it (the Bass's bar's last quarter), a transition chord (sg_transition), held until
 * the change; the arp lead follows it (tw). Each onset strikes the voicing's notes, each with its probability, its velocity,
 * length and gate varied by the variation knobs, drawn per note per hit from the loop's draws (sg_rng of the seed and the
 * bar). A voice the block's note budget would refuse waits one tick (a strum of a tick at most; review I2); a voice that
 * did not sound is not held (review I1), and the voices meant to ring sound again when the track is heard again (mute,
 * fill). Bounded: a bar's plan walks 16 steps once a bar; a voicing once a change; a step's call reads the conductor and the
 * Bass's words (no loop over the song) */
#define CHD_NONE 0xFFFFFFFFu
#define CHD_OK 0x5Cu                  /* gen_chd_t.ok: the parameters loaded */
#define CHD_SALT_S 16                 /* sg_rng's salts (past the tracks' and the Bass's): the plan's structure, */
#define CHD_SALT_V 20                 /* the loop's variation, */
#define CHD_SALT_T 24                 /* a change's transition, */
#define CHD_SALT_P 28                 /* playfulness's loop */
/* the style's own complexity (the record's 0; Task 9 review concern 5): hip hop's and house's 7ths and 9ths (m7, m9, maj7),
 * Detroit's m7 shapes; new wave, goth and trance their plain triads */
static const uint8_t CHD_CPLX[NSTYLE] = {70, 15, 15, 70, 15, 45};
static void chd_par(const seq_t *s, int t, gen_chd_t *v)
{
    gen_t gd;
    const mach_trk_t *m = gen_mtrk(s, t);
    int spd, fspd, lo, hi, i;
    gen_load(s->P, t, GK_CHORDS, 0, &gd);
    v->sty = gd.ch.style;
    v->ent = gd.ch.ent;
    v->seed = v->sseed = gd.ch.seed;
    v->sent = v->ent;
    spd = fspd = gd.ch.speed;
    v->chg = gd.ch.chg;
    v->hold = gd.ch.hold;
    v->cplx = gd.ch.cplx;
    v->play = gd.ch.play;
    v->oct = gd.ch.oct;
    v->vel = gd.ch.vel;
    v->vvar = gd.ch.vvar;
    v->lvar = gd.ch.lvar;
    v->gvar = gd.ch.gvar;
    for (i = 0; i < CHD_NV; i++)
        v->pr[i] = gd.ch.prob[i];
    if (m) {                                         /* (a machine scene's: as bas_par) */
        const mach_sc_t *c = &s->P->mach.sc[s->scene];
        v->sty = (uint8_t)(c->style < NSTYLE ? c->style : 0);
        v->ent = (uint8_t)(m->entropy > 100 ? 100 : m->entropy);
        v->seed = m->seed;
        v->sseed = c->trk[0].seed;
        v->sent = (uint8_t)(c->trk[0].entropy > 100 ? 100 : c->trk[0].entropy);
        spd = m->speed;
        mach_speed_range(c->trk[0].pl, &lo, &hi);
        fspd = mach_t1_speed(c) < lo ? lo : mach_t1_speed(c) > hi ? hi : mach_t1_speed(c);   /* (a fugue track 1: 1x) */
    }
    if (!v->cplx)
        v->cplx = CHD_CPLX[v->sty < NSTYLE ? v->sty : 0];
    spd = spd < 1 ? 1 : spd > 3 ? 3 : spd;
    v->tps = (uint8_t)(GEN_TICKS * 4 / mach_speed_q2(spd));
    v->fq2 = (uint8_t)mach_speed_q2(m ? fspd : spd);
    v->ok = CHD_OK;
}
/* the caches go: the plan, the phrase, the voicing (the next step strikes as at a change) */
static void chd_reset(gen_chd_t *v)
{
    v->bar = v->ph = CHD_NONE;
    v->cc = v->cq = v->vw = v->tx = v->tw = 0;
    v->tr = v->rv = v->tie = v->want = v->vroot = 0;
    v->kst = 0xFF;
}
/* a hot edit (the record, the key, the scale, the scene's settings): the bar planned again from the next step; what rings
 * rings on (review I5); a change of the voicing's knobs (octave, complexity, playfulness, style) voices the chord again at the
 * next onset; the others act at the next strike */
static void chd_compile(seq_t *s, int t)
{
    gen_chd_t *v = &s->gen[t].chd;
    uint32_t was = (uint32_t)v->oct | (uint32_t)v->cplx << 8 | (uint32_t)v->play << 16 | (uint32_t)v->sty << 24;
    if (!s->gen[t].ready && v->ok != CHD_OK) {
        int i;
        for (i = 0; i < GEN_ENG_WORDS; i++)          /* (ready 0: the words may be another engine's) */
            s->gen[t].eng[i] = 0;
        chd_par(s, t, v);
        chd_reset(v);
        return;
    }
    chd_par(s, t, v);
    v->bar = v->ph = CHD_NONE;
    if (was != ((uint32_t)v->oct | (uint32_t)v->cplx << 8 | (uint32_t)v->play << 16 | (uint32_t)v->sty << 24))
        v->rv = 1;
}
static void chd_init(seq_t *s, int t)
{
    gen_chd_t *v = &s->gen[t].chd;
    chd_reset(v);
    v->held = v->rp = v->mq = 0;
    v->scn = 0;
}
static void chd_release(seq_t *s, int t)             /* (gen_held_clear: the notes are gone; what is meant to ring is kept) */
{
    gen_chd_t *v = &s->gen[t].chd;
    v->held = 0;
    v->rp = 0;
}
static void chd_scene(const seq_t *s, gen_chd_t *v)  /* another scene: its caches go (its bars and phrases from its line) */
{
    if (v->scn != s->scene + 1u) {
        chd_reset(v);
        v->scn = (uint8_t)(s->scene + 1u);
    }
}
/* the phrase's seed (track 1's phrase clock and sections, as bas_prog's) and its stab rhythm */
static void chd_phrase(seq_t *s, gen_chd_t *v, uint32_t bar)
{
    uint32_t tb1 = 16u * GEN_TICKS * 4u / (v->fq2 ? v->fq2 : 4u), ph = bar * 16u * v->tps / tb1 / (uint32_t)bas_plen(s, 1);
    if (ph == v->ph)
        return;
    v->ph = ph;
    v->pseed = sg_phrase_seed(v->seed, v->sseed, v->sent, ph);
    v->mask = (uint8_t)(sg_rng(v->pseed, 0, CHD_SALT_S) >> 7 & 1u);
}
/* the stab rhythm in force (bit s: step s); a held style's (no rhythm in its table): step 1, *held set */
static unsigned chd_rhythm(const gen_chd_t *v, int *held)
{
    const style_t *st = &STYLE[v->sty < NSTYLE ? v->sty : 0];
    unsigned m = (unsigned)st->stab[v->mask & 1u][0] | (unsigned)st->stab[v->mask & 1u][1] << 8;
    if (!m)
        m = (unsigned)st->stab[!(v->mask & 1u)][0] | (unsigned)st->stab[!(v->mask & 1u)][1] << 8;
    *held = !m;
    return m ? m : 1u;
}
/* bar `bar`'s plan: the onsets and their lengths (Hold Density over the stab rhythm) and the loop's variation draws */
static __attribute__((noinline)) void chd_bar(seq_t *s, int t, uint32_t bar)
{
    gen_chd_t *v = &s->gen[t].chd;
    uint32_t r = sg_rng(v->pseed, bar & 3u, t + CHD_SALT_S);
    int hs, h = v->hold, k = h > 50 ? (h - 50) * 2 : 0, first = -1, i, j;
    unsigned m = chd_rhythm(v, &hs), on = 0;
    for (i = 0; i < 16; i++)
        if (m >> i & 1u) {
            if (first < 0)
                first = i, on |= 1u << i;
            else if (!genrng_hit(genrng_next(&r), (unsigned)k))
                on |= 1u << i;                       /* (else tied over: the stab before holds through it) */
        }
    if (first > 0 && genrng_hit(genrng_next(&r), (unsigned)k))
        on = (on & ~(1u << first)) | 1u;             /* (the bar's first on the bar line) */
    for (i = 0; i < 16; i++) {
        int gap, l;
        v->len[i] = 0;
        if (!(on >> i & 1u))
            continue;
        for (j = i + 1; j < 16 && !(on >> j & 1u); j++)
            ;
        gap = j - i;
        if (h > 50)
            l = gap;
        else if (hs)                                 /* (a held style: half the bar to all of it, a pad; review minor 2) */
            l = gap / 2 + (gap - gap / 2) * h / 50;
        else                                         /* (a stab: a sixteenth to a beat, never past the next stab) */
            l = 1 + 3 * h / 50;
        v->len[i] = (uint8_t)(l < 1 ? 1 : l > gap ? gap : l);
        if (j == 16 && k && genrng_hit(genrng_next(&r), (unsigned)k))
            v->len[i] |= 0x80u;                      /* (tied into the next bar while the chord holds) */
    }
    v->on = (uint16_t)on;
    v->vr = sg_rng(v->seed, bar, t + CHD_SALT_V);
    v->bar = bar;
}
/* a draw in -a..a (a 0..100) from the loop's draws */
static int chd_var(gen_chd_t *v, int a) { return a ? (int)(genrng_next(&v->vr) % (uint32_t)(2 * a + 1)) - a : 0; }
static int chd_ok_vel(int x) { return x < 1 ? 1 : x > 127 ? 127 : x; }
static int chd_silent(const seq_t *s, int t) { return gen_quiet(s, t) || s->t[t].fill_on; }
static void chd_hold_n(seq_t *s, int t)
{
    int n = 0;
    for (int i = 0; i < CHD_NV; i++)
        n += (int)(s->gen[t].chd.held >> i & 1u);
    s->gen[t].hold_n = (uint8_t)n;                   /* (a mute releases what is held) */
}
/* voice i's note sounded (gate in ticks, 0 held): held only when it sounds (review I1); the block's note budget spent, it waits
 * one tick (rp; review I2: counted as refused only if refused again) */
static void chd_emit(seq_t *s, int t, int i, int note, int vel, int gate, int retry, const seq_sink_t *o)   /* (retry: the
                                                      * ticks it waited; at 2 it goes whatever) */
{
    gen_chd_t *v = &s->gen[t].chd;
    uint8_t b = (uint8_t)(1u << i);
    if (retry < 2 && !chd_silent(s, t) && s->gen_n >= GEN_NOTE_MAX) {
        v->rp |= b;
        v->pn[i] = (uint8_t)note;
        v->pv[i] = (uint8_t)vel;
        v->pg[i] = (uint16_t)gate;
        return;
    }
    v->rp = (uint8_t)(v->rp & ~b);
    if (gen_play_note(s, t, TAG_GEN | (uint32_t)i, note, vel, gate, o) && !gate)
        v->held |= b;
    else
        v->held = (uint8_t)(v->held & ~b);
}
/* the voicing's notes struck: each voice with its probability, its velocity, length (len player steps) and gate varied; held
 * (no timed end) when tie; a voice that does not sound now has its held note ended */
static __attribute__((noinline)) void chd_sound(seq_t *s, int t, int len, int tie, const seq_sink_t *o)
{
    gen_chd_t *v = &s->gen[t].chd;
    int i;
    for (i = 0; i < CHD_NV; i++) {
        int note = (int)(v->vw >> (8 * i) & 0xFFu), vel, l, gt, ticks;
        uint8_t b = (uint8_t)(1u << i);
        if (!note || !genrng_hit(genrng_next(&v->vr), v->pr[i])) {
            if (v->held & b)
                gen_kill_tag(s, t, TAG_GEN | (uint32_t)i, o);
            v->held = (uint8_t)(v->held & ~b);
            v->want = (uint8_t)(v->want & ~b);
            v->rp = (uint8_t)(v->rp & ~b);
            continue;
        }
        vel = chd_ok_vel(v->vel + v->vel * chd_var(v, v->vvar) / 100);
        l = len * chd_var(v, v->lvar);
        l = len + (l >= 0 ? l + 50 : l - 50) / 100;  /* (rounded) */
        l = l < 1 ? 1 : l > 32 ? 32 : l;
        gt = l > 1 ? 94 : 75;                        /* (a stab three quarters of its step; a longer note to just before the
                                                      * next) */
        gt += gt * chd_var(v, v->gvar) / 100;
        gt = gt < 5 ? 5 : gt > 100 ? 100 : gt;
        ticks = l * v->tps * gt / 100;
        v->want = (uint8_t)(tie ? v->want | b : v->want & ~b);
        chd_emit(s, t, i, note, gen_vel(s, t, vel), tie ? 0 : ticks < 1 ? 1 : ticks, 0, o);
    }
    v->tie = (uint8_t)tie;
    chd_hold_n(s, t);
}
static __attribute__((noinline)) void chd_end(seq_t *s, int t, const seq_sink_t *o)   /* every voice ends (a change, an empty
                                                      * chord, a tie's bar end) */
{
    gen_chd_t *v = &s->gen[t].chd;
    for (int i = 0; i < CHD_NV; i++)
        gen_kill_tag(s, t, TAG_GEN | (uint32_t)i, o);
    v->held = v->rp = v->want = v->tie = 0;
    v->tr = 0;
    v->kst = 0xFF;
    s->gen[t].hold_n = 0;
}
/* a chord word's quality: its tones' intervals over its lowest (bit i: i semitones up) */
static uint16_t chd_sig(uint32_t w)
{
    uint16_t m = 0;
    for (int i = 0; i < 4; i++)
        if (w >> (8 * i) & 0xFFu)
            m = (uint16_t)(m | 1u << (((int)(w >> (8 * i) & 0xFFu) - (int)(w & 0xFFu) + 120) % 12));
    return m;
}
/* the voicing of chord word w (its lowest note the root), in the style's way (review I3): close (sg_voicing: the least
 * movement, Playfulness' other inversions and open voicings, its salt the loop's when entropy draws it), rootless (the root
 * left out of a chord of four tones or more, then close), parallel (the voicing before moved by the root's step, the nearer
 * way, kept in the octave's window: Detroit's chord memory; the first one close) or fifths (root, fifth, octave). Playfulness
 * acts on close and rootless only */
static __attribute__((noinline)) void chd_voice(gen_chd_t *v, uint32_t w, uint32_t bar, int t, int tps_o)
{
    uint8_t nt[4];
    int sv = STYLE[v->sty < NSTYLE ? v->sty : 0].voicing, base = v->oct + tps_o, B = 12 * (base + 1), r = (int)(w & 0xFFu),
        n = 0, i;
    uint32_t salt = v->ent && genrng_hit(sg_rng(v->seed, bar, t + CHD_SALT_P), v->ent) ? bar + 1u : 0u, x = 0;
    if (sv == SV_FIFTH && r) {
        int lo = B + (r - B % 12 + 120) % 12, f = 7;
        for (i = 1; i < 4; i++)                      /* (the chord's own fifth: a diminished chord's is flat) */
            if ((w >> (8 * i) & 0xFFu) && ((int)(w >> (8 * i) & 0xFFu) - r + 120) % 12 >= 6 &&
                ((int)(w >> (8 * i) & 0xFFu) - r + 120) % 12 <= 8 && f == 7)
                f = ((int)(w >> (8 * i) & 0xFFu) - r + 120) % 12;
        lo -= lo > B + 5 ? 12 : 0;
        nt[0] = (uint8_t)lo, nt[1] = (uint8_t)(lo + f), nt[2] = (uint8_t)(lo + 12);
        n = 3;
    } else if (sv == SV_PARALLEL && r && v->vw && v->vroot) {
        int d = (r - (v->vroot - 1) + 120) % 12, lo;
        d -= d > 6 ? 12 : 0;
        if (chd_sig(w) == v->vsig) {                 /* the same quality: the shape itself moved (Detroit's chord memory) */
            for (i = 0; i < CHD_NV && (v->vw >> (8 * i) & 0xFFu); i++)
                nt[n++] = (uint8_t)((int)(v->vw >> (8 * i) & 0xFFu) + d);
        } else {                                     /* another quality: the same inversion and register, of the new chord's
                                                      * own tones (diatonic parallel: in key; fix round 2) */
            int pc[4], tn = 0, k = v->vinv, tgt = (int)(v->vw & 0xFFu) + d;
            for (i = 0; i < 4; i++)
                if (w >> (8 * i) & 0xFFu)
                    pc[tn++] = (int)(w >> (8 * i) & 0xFFu) % 12;
            k = k < tn ? k : tn - 1;
            lo = tgt - ((tgt - pc[k]) % 12 + 12) % 12;   /* (the inversion's bass tone nearest the shape's moved bass) */
            lo += tgt - lo > 6 ? 12 : 0;
            nt[n++] = (uint8_t)lo;
            for (i = 1; i < tn; i++) {
                int x0 = nt[n - 1] + 1;
                nt[n] = (uint8_t)(x0 + ((pc[(k + i) % tn] - x0) % 12 + 12) % 12);
                n++;
            }
        }
        lo = nt[0];
        d = lo < B - 6 ? 12 : lo > B + 11 ? -12 : 0;   /* (back into the window: an octave, the shape kept) */
        for (i = 0; i < n; i++)
            nt[i] = (uint8_t)(nt[i] + d);
    } else {
        int k = 0;
        for (i = 0; i < 4; i++)
            k += (w >> (8 * i) & 0xFFu) != 0;
        if (sv == SV_ROOTLESS && k >= 4)
            w >>= 8;                                 /* (the root left to the bass) */
        n = sg_voicing(w, base, sv == SV_PARALLEL ? 0 : v->play, v->vw, sv == SV_PARALLEL ? 0u : salt, nt);
    }
    for (i = 0; i < n && i < CHD_NV; i++)
        x |= (uint32_t)nt[i] << (8 * i);
    v->vw = x;
    v->vroot = (uint8_t)(r ? r % 12 + 1 : 0);
    v->vsig = chd_sig(w);
    v->vinv = 0;
    for (i = 0; i < 4 && n; i++)                     /* (the inversion: the lowest voice's place in the chord) */
        if ((w >> (8 * i) & 0xFFu) && (w >> (8 * i) & 0xFFu) % 12u == (uint32_t)nt[0] % 12u)
            v->vinv = (uint8_t)i;
}
/* busy Change Density's look-ahead: the FOLLOW source a live Bass whose next bar starts another chord, and song position pos in
 * that bar's last quarter: the next chord's root (MIDI) in *nr, the change's id (the Bass's bar + 1) in *tx, the position the
 * change is due at in *at. 0 otherwise (another source: no look-ahead, busy does nothing) */
static __attribute__((noinline)) int chd_next(const seq_t *s, int t, uint32_t pos, int *nr, uint32_t *tx, uint32_t *at)
{
    int src = brain_src(s), f, ci, nci;
    const gen_bas_t *b;
    sg_chord_t c;
    int32_t rel;
    uint32_t bl, bar, in;
    if (src < 0 || src == t || (gen_eff(s, src) != PL_BASS && !bas_baked(s, src)) || s->gen[src].pl != PL_BASS)
        return 0;                                    /* (a baked Bass: its hook keeps the same words, bas_harmony_baked) */
    b = &s->gen[src].bas;
    if (b->ok != BAS_OK || b->np < 2 || !b->tps || b->ph == BAS_NONE || b->scn != s->scene + 1u)
        return 0;
    rel = bas_rel(s, pos);
    bl = 16u * b->tps;
    if (rel < 0)
        return 0;
    bar = (uint32_t)rel / bl;
    in = (uint32_t)rel % bl;
    if (in < bl - bl / 4u)
        return 0;
    ci = bas_chord(b, bar, &f);
    nci = bas_chord(b, bar + 1u, &f);
    if (nci < 0 || nci == ci || !f)
        return 0;
    c.root_deg = b->prd[nci];
    c.quality = b->prq[nci];
    c.bars = 1;
    *nr = sg_chord_root(&c, s->brain_key);
    *tx = (bar + 1u) % (b->len ? b->len : 1u) + 1u;  /* (the change's place in the progression: a loop repeats) */
    *tx |= (bar + 1u) << 8;
    *at = pos + (bl - in);
    return 1;
}
/* a tick is due: a step's start, a waiting voice's next tick (no engine yet: a 32nd's) */
static int chd_due(const seq_t *s, int t, uint32_t n)
{
    const gen_rt_t *g = &s->gen[t];
    if (!g->ready || g->pl != PL_CHORDS || !g->chd.tps)
        return n % (GEN_TICKS / 2u) == 0u;
    return n % g->chd.tps == 0u || g->chd.rp;
}
static __attribute__((noinline)) void chd_call(seq_t *s, int t, const seq_sink_t *o)
{
    gen_chd_t *v = &s->gen[t].chd;
    uint32_t pos = s->gt[t].s * GEN_TICKS + s->gt[t].k, p, bar, w, q, tx, at;
    int32_t rel = bas_rel(s, pos);
    int st, nr, i, tpo = 2 - (s->par[t][TP_OCT] > 4 ? 2 : s->par[t][TP_OCT]);   /* (the sound's octave made up for: the knob
                                                      * is where the chord sounds) */
    if (v->rp) {                                     /* the voices the budget held back: now, or (the block's budget still
                                                      * spent: a tick inside the same block) the tick after, then whatever
                                                      * (review I2: a block is 256 samples, a tick or two) */
        v->rt++;
        for (i = 0; i < CHD_NV; i++)
            if (v->rp >> i & 1u)
                chd_emit(s, t, i, v->pn[i], v->pv[i], v->pg[i] > 1 ? v->pg[i] - 1 : v->pg[i], v->rt, o);
        chd_hold_n(s, t);
    }
    if (!v->rp)
        v->rt = 0;
    if (rel < 0 || !v->tps || (uint32_t)rel % v->tps)
        return;                                      /* (a tick of the scene before, served late; off the step) */
    chd_scene(s, v);
    p = (uint32_t)rel / v->tps;
    st = gen_pl_step(rel, v->tps);
    bar = p >> 4;
    chd_phrase(s, v, bar);
    if (bar != v->bar)
        chd_bar(s, t, bar);
    w = s->brain_chord;
    q = s->brain_q;
    if (!w) {                                        /* no chord: nothing sounds */
        if (v->held || v->vw || v->want)
            chd_end(s, t, o);
        v->vw = v->cc = 0;
        return;
    }
    if (v->tr && (int32_t)(pos - v->tx_at) >= 0) {   /* (the change the transition waited for did not come: it ends) */
        chd_end(s, t, o);
        v->cc = 0;
    }
    if (w != v->cc || q != v->cq) {                  /* the conductor's chord changed: a new voicing, the old notes end */
        chd_end(s, t, o);
        chd_voice(v, q ? sg_chord_word_at((int)(w & 0xFFu), (int)q - 1, s->brain_key % 12, s->brain_scale, v->cplx) : w, bar, t,
                  tpo);
        v->cc = w;
        v->cq = q;
        v->rv = 0;
    }
    if (chd_silent(s, t))
        v->mq = 1;                                   /* (muted, in a fill: what is meant to ring waits) */
    else if (v->mq) {                                /* heard again: the voices meant to ring sound again (review I1) */
        v->mq = 0;
        for (i = 0; i < CHD_NV; i++)
            if ((v->want & ~v->held) >> i & 1u)
                chd_emit(s, t, i, (int)(v->vw >> (8 * i) & 0xFFu), gen_vel(s, t, v->vel), 0, 0, o);
        chd_hold_n(s, t);
    }
    if (v->chg && !v->tr && chd_next(s, t, pos, &nr, &tx, &at) && tx != v->tx) {
        uint32_t r = sg_rng(v->pseed, v->ent && genrng_hit(sg_rng(v->seed, bar, t + CHD_SALT_T), v->ent) ? tx : tx & 255u,
                            t + CHD_SALT_T);
        v->tx = tx;                                  /* (one draw a change) */
        if (genrng_hit(genrng_next(&r), v->chg)) {
            v->tw = sg_transition(nr, s->brain_key % 12, s->brain_scale, v->cplx, genrng_next(&r));
            chd_voice(v, v->tw, bar, t, tpo);
            chd_sound(s, t, 1, 1, o);
            v->tr = 1;
            v->tx_at = at;
            return;
        }
    }
    if (v->tr)
        return;                                      /* (a transition sounds to the change) */
    if (v->held && (st == 0 ? !v->tie : st == v->kst)) {
        chd_end(s, t, o);                            /* (a tie the bar does not carry on ends at its end: review minor 1) */
        v->cc = w;
    }
    if (!(v->on >> st & 1u))
        return;                                      /* (no onset here) */
    if (st == 0 && v->held && v->tie && !v->rv) {    /* (a tie from the bar before, the chord the same: it holds on, to this
                                                      * bar's end unless this bar ties too) */
        v->tie = (uint8_t)(v->len[0] >> 7);
        v->kst = (uint8_t)(v->tie || (v->len[0] & 0x7F) >= 16 ? 0xFF : v->len[0] & 0x7F);
        return;
    }
    if (v->rv) {                                     /* (a knob of the voicing turned: voiced again here) */
        chd_voice(v, q ? sg_chord_word_at((int)(w & 0xFFu), (int)q - 1, s->brain_key % 12, s->brain_scale, v->cplx) : w, bar, t,
                  tpo);
        v->rv = 0;
    }
    v->kst = 0xFF;
    chd_sound(s, t, v->len[st] & 0x7F, v->len[st] >> 7, o);
}
#endif

/* one tick of a TURING or GRIDS track at song position n (the cursor's sixteenth x 24 + tick). A muted track keeps ticking
 * and lets its held notes go. A call is due on the division's grid OF THE SONG (n % tps == 0: owner decision 2026-10-30, in place
 * of addendum 3's count from the entry, so a quarter falls on the beat whenever the player was entered, after a stop and a
 * continue, and on the external clock), at fire_now (entering the player, a PRESET: one call at once, off the grid), and for
 * GRIDS on cursor ticks 0 and 12 (each 32nd). acc counts every tick served since the reset (the engines' own use). */
#if MOD_FUGUE && FUGUE_LIVE && SONG_LIVE
/* the fugue's voice is due on every sixteenth, at its tick 0 (its row reads the bar table's sixteenth; fugue Task 5a): not on
 * the record's division, and never off its grid (plp_on_grid: no immediate call on entry) */
static int fg_due(const seq_t *s, int t) { return s->gt[t].k == 0; }
/* ---- the FUGUE row (fugue Task 5b): a voice of the shared bar table (seq_t.fug, built by fugue_glue.c fug_ensure) ----
 * Track t plays voice t & 3 of the slot of the bar its sixteenth is in, when that slot is valid for this bar and scene and
 * holds the track (a collision's higher track: none). On its sixteenth's tick 0 a note's onset sounds through gen_play_note
 * (mute: a ghost; a fill: none; the budgets), its gate its length; a note that reaches the bar's end is given a sixteenth
 * more, and at the next bar's line the table's FG_TIE (the same pitch held over) moves its end on instead of striking it
 * again, while an onset there strikes the next (gen_emit_note ends the old one) and nothing there ends it at once. So every
 * note has a timed end, and a release, a stop or a panic ends what sounds (gen_release). Task 7, the articulation
 * (fugue_glue.c fug_gate): a note's gate 95 % of its length, 75 % after a leap; an entry's notes +8 velocity at Strictness
 * 50 and over (fg_bar_t.acc). A bar not ready at its line (fug_t.hold: the form's walk after a jump) holds what sounds */
static void fug_compile(seq_t *s, int t)
{
    gen_t gd;
    gen_load(s->P, t, GK_FUGUE, 0, &gd);
    s->gen[t].fug.vel = (uint8_t)(gd.fg.vel ? gd.fg.vel : GEN_FG_VEL_DEF);
}
static void fug_init(seq_t *s, int t) { s->gen[t].fug.on = 0; }
static void fug_release(seq_t *s, int t) { s->gen[t].fug.on = 0; }
/* the pending off of track t's note tag ends len_q8 from now: 1; 0 when it has none (ended, or the note was refused) */
static int gen_off_move(seq_t *s, int t, uint32_t tag, uint32_t len_q8)
{
    seq_trk_t *tr = &s->t[t];
    for (uint32_t m = tr->off_mask; m; m &= m - 1u) {
        seq_off_t *c = &tr->off[__builtin_ctz(m)];
        if (c->tag == tag && c->kind == OFF_NOTE) {
            c->off_at = len_q8;
            return 1;
        }
    }
    return 0;
}
static __attribute__((noinline)) void fug_call(seq_t *s, int t, const seq_sink_t *o)
{
    gen_fug_t *g = &s->gen[t].fug;
    const fug_t *f = &s->fug;
    uint32_t sx = s->gt[t].s, bar = sx >> 4;
    int k = (int)(sx & 15u), sl = (int)(bar % FUG_NSLOT), x = 0, len = 0, gate, vel;
    int ok = f->tb[sl] == bar + 1u && f->tsc[sl] == s->scene && (f->tvm[sl] >> t & 1u);
    if (ok)
        x = f->tab[sl].note[t & 3][k], len = f->tab[sl].len[t & 3][k];
    if (!x && !ok && f->hold && g->on && gen_off_move(s, t, TAG_GEN, (uint32_t)(2 * GEN_TICKS) * gen_tq(s)))
        return;                                      /* (Task 7: not ready at its line: the note held on) */
    if (!x) {
        if (!k && g->on)                             /* (the note held past the line: it ends at the line) */
            gen_kill_tag(s, t, TAG_GEN, o);
        if (!k)
            g->on = 0;
        return;
    }
    gate = fug_gate(&f->tab[sl], t & 3, k, len);     /* (to the bar's end: a sixteenth more, for the tie) */
    if ((unsigned)x & FG_TIE && (x & 127) == g->on && gen_off_move(s, t, TAG_GEN, (uint32_t)gate * gen_tq(s))) {
#if FUG_BAKE
        if (s->bk_st == BK_REC)                      /* (BAKE FUGUE: the baked note's length moved on with it) */
            bake_fug(s, t, 1, (uint32_t)(k + len >= 16 ? len * GEN_TICKS : gate));
#endif
        return;                                      /* (held over the line, on to its new end) */
    }
    x &= 127, vel = g->vel + (f->tab[sl].acc >> (t & 3) & 1u ? 8 : 0);
    g->on = (uint8_t)(gen_play_note(s, t, TAG_GEN, x, gen_vel(s, t, vel > 127 ? 127 : vel), gate, o) ? x : 0);
#if FUG_BAKE
    if (g->on && s->bk_st == BK_REC)                 /* (BAKE FUGUE: the step's length the note's, to the line at most) */
        bake_fug(s, t, 0, (uint32_t)(k + len >= 16 ? len * GEN_TICKS : gate));
#endif
}
/* the fugue's voice set (fugue_glue.c fug_read): track t's stored player is the fugue, a machine scene's baked or not;
 * in scene scn (fugue T6b: the scene cued, R2's cue-ahead), or the scene playing */
int seq_fg_stored_in(const seq_t *s, int t, int scn)
{
    const mach_trk_t *m = t >= 0 && t < MACH_NTRK && mach_scene(&s->P->mach, scn) ? &s->P->mach.sc[scn].trk[t] : 0;
    return t >= 0 && t < NTRK && gen_pl(s, t, m ? m->pl : s->par[t][TP_PLAYER]) == PL_FUGUE;
}
int seq_fg_stored(const seq_t *s, int t) { return seq_fg_stored_in(s, t, s->scene); }
/* a machine scene's baked fugue voice (its player off there, stored the fugue): as the FOLLOW source the conductor still
 * takes the bar table's chords (the hook: gen_harm), not its baked steps (Task 6; held back, fol_span_step's half-bar span) */
static int gen_fg_baked(const seq_t *s, int t)
{
    const mach_trk_t *m = gen_mtrk(s, t);
    return m && m->baked && seq_fg_stored(s, t);
}
#endif
static void gen_eng_tick(seq_t *s, int t, int pl, uint32_t n, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    int due;
    if (gen_quiet(s, t) && (g->sus_on || g->hold_n))
        gen_release(s, t, o);
    if (pl == PL_GRIDS)
        due = s->gt[t].k == 0 || s->gt[t].k == GEN_TICKS / 2;
#if MOD_SONG && SONG_LIVE
    else if (pl == PL_GROOVE)
        due = grv_due(s, t, n);
    else if (pl == PL_BASS)
        due = bas_due(s, t, n);
    else if (pl == PL_CHORDS)
        due = chd_due(s, t, n);
#endif
#if MOD_FUGUE && FUGUE_LIVE && SONG_LIVE
    else if (pl == PL_FUGUE)
        due = fg_due(s, t);
#endif
    else
        due = g->fire_now || n % gen_tps(s, t, pl) == 0;
    if (due) {
        gen_sync_eng(s, t, pl, o);
        g->fire_now = 0;
        GEN_ENG[pl - PL_STARS].call(s, t, o);        /* (offset site: STARS .. GRIDS are contiguous, plpages.h asserts it) */
    }
    g->acc++;
}

/* EUCLID (G7): the four generators' cells over the playing pattern's loop window, compiled (euclid_combine_tiled, never per
 * tick) when the record (gen_sig), the kind of track or the window changed; the steps' path calls it too (fire_step), so the
 * REPLACE flag it keeps is current when a step decides whether it plays. The words held another engine's state when g->pl
 * differs: its notes and bookkeeping go first. */
static void gen_eu_sync(seq_t *s, int t, int pl, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    int kit = is_drum(s, t), f, e, i, on = 0;
    uint32_t sg = gen_sig(s, t, kit);
    gen_t gd;
    pat_loop(tpat(s, t), &f, &e);
    if (g->ready && g->pl == pl && g->kit == kit && g->sig == sg && g->eu_f == f && g->eu_e == e)
        return;
    if (g->ready && g->pl != pl)
        gen_release(s, t, o);
    if (!g->ready || g->pl != pl) {                /* (a record edit keeps them: the cell's notes have sounded) */
        g->eu_sq = g->eu_gq = EU_NOQ;
        g->eu_sn = g->eu_gn = 0;
        g->eu_sk = g->eu_gk = 0;
    }
    gen_load(s->P, t, GK_EUCLID, kit, &gd);
    euclid_combine_tiled(gd.eu.g, gd.eu.logic, f, e, g->eu_m);
    for (i = 0; i < GEN_NEU; i++) {
        g->eu_note[i] = (uint8_t)gen_note_use(gd.eu.g[i].note, kit);
        g->eu_vel[i] = gd.eu.g[i].vel;
        on |= gd.eu.g[i].en != 0;
    }
    g->eu_repl = (uint8_t)(gd.eu.replace && on);   /* every generator off: silent, and the steps play in either mode */
    g->eu_f = (uint8_t)f;
    g->eu_e = (uint8_t)e;
    g->pl = (uint8_t)pl;
    g->kit = (uint8_t)kit;
    g->sig = sg;
    g->ready = 1;
}

/* ---- EUCLID's song clock (G7). Its cells follow the track's own clock, not its playhead: q counts the track's steps (cells)
 * at SCALE since its step 1 (origin_h8: a pattern cue, a scene, the song's chain and the transport's start set it; a
 * half-sixteenth is 12 ticks), and the cell is first + (q + k0) % (end - first), k0 the step a start from a page began on.
 * A jump, the performance loop or a condition move the playhead and leave Euclid's phase alone. ---- */
static uint32_t now_h8(const seq_t *s);
static int32_t eu_fdiv(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int32_t gen_eu_since(const seq_t *s, int t, uint32_t n)   /* ticks of song position n since the track's step 1 */
{
    uint32_t h = s->t[t].origin_h8;
    return (int32_t)(n - (h / 256u * 12u + ((h % 256u) * 12u + 128u) / 256u));
}
static int gen_eu_cell(const seq_t *s, int t, int32_t q)        /* the loop cell of the track's q-th step */
{
    const gen_rt_t *g = &s->gen[t];
    int len = g->eu_e - g->eu_f, p0 = s->t[t].eu_p0;
    int32_t r = (q + (p0 == 0xFF ? 0 : p0 - g->eu_f)) % len;
    return g->eu_f + (int)(r < 0 ? r + len : r);
}
static int gen_eu_final(const seq_t *s, int t, int note)        /* the pitch a Euclid note sounds at (gen_emit_note's OCTAVE) */
{
    return clamp_note(fx_on(s, t, PX_OCTAVE) ? note - 12 : note);
}
static int eu_has(const uint8_t *l, int n, int v)
{
    int i;
    for (i = 0; i < n; i++)
        if (l[i] == v)
            return 1;
    return 0;
}

/* the steps' side of the same-pitch rule (G7 OVERLAY, owner-approved: a step note and a pulse of the same pitch on the same
 * cell sound once, at the louder velocity). The track is a Euclid layer under playing steps: *q and *c get the song cell the
 * sounding step falls on (to the nearest cell: a swing or a nudge leaves it there), and the steps' record moves to it. 0: not
 * a layer (another player, REPLACE, not compiled yet). */
static int gen_eu_layer_now(seq_t *s, int t, int32_t *q, int *c)
{
    gen_rt_t *g = &s->gen[t];
    int pl = gen_eff(s, t);
    uint32_t h, tps;
    if (!plp_layers_steps(pl) || !g->ready || g->pl != pl || g->eu_repl)
        return 0;
    tps = gen_tps(s, t, pl);
    h = now_h8(s);
    *q = eu_fdiv(gen_eu_since(s, t, h / 256u * 12u + (h % 256u) * 12u / 256u) + (int32_t)(tps / 2u), (int32_t)tps);
    *c = gen_eu_cell(s, t, *q);
    if (g->eu_sq != (uint32_t)*q) {
        g->eu_sq = (uint32_t)*q;
        g->eu_sn = 0;
        g->eu_sk = 0;
    }
    return 1;
}
/* the step's main hit is about to sound `pitch` (a synth: the note it sounds; a kit: the sound 0..10) on song cell q: 0 when
 * Euclid already sounded it there (a step pushed late past the grid: it gives way, losing only its louder velocity), else 1,
 * and the pitch is recorded so the cell's Euclid tick leaves it to the step */
static int gen_eu_step_take(seq_t *s, int t, int32_t q, int kit, int pitch)
{
    gen_rt_t *g = &s->gen[t];
    if (g->eu_gq == (uint32_t)q && (kit ? (g->eu_gk >> pitch & 1u) : eu_has(g->eu_gp, g->eu_gn, pitch)))
        return 0;
    if (kit)
        g->eu_sk |= (uint16_t)(1u << pitch);
    else if (g->eu_sn < SN && !eu_has(g->eu_sp, g->eu_sn, pitch))
        g->eu_sp[g->eu_sn++] = (uint8_t)pitch;
    return 1;
}
/* the loudest velocity among the generators that sound `pitch` on cell `cell` (a synth: the pitch sounded, after the OCTAVE
 * throw; a kit: the sound 1..11), 0 = none; the step takes max(its velocity, this) */
static int gen_euclid_vel_at(const seq_t *s, int t, int cell, int pitch)
{
    const gen_rt_t *g = &s->gen[t];
    int i, v = 0;
    if (cell < g->eu_f || cell >= g->eu_e || pitch < 0)
        return 0;
    for (i = 0; i < GEN_NEU; i++)
        if (eu_bit(g->eu_m[i], cell) && g->eu_note[i] && g->eu_vel[i] > v &&
            (g->kit ? g->eu_note[i] == pitch : gen_eu_final(s, t, g->eu_note[i]) == pitch))
            v = g->eu_vel[i];
    return v;
}

/* One tick of a EUCLID track at song position n (G7). A call is due on the track's step grid (tps = 12 x ts_halves: one cell
 * is one step at SCALE), counted from the track's step 1 (gen_eu_since: locked to the track's song clock; never off the grid:
 * no fire_now), on cell c = first + (q + k0) % (end - first) of the playing pattern's loop window, so every generator restarts
 * at the loop end. Each generator with cell c sounds its note at its velocity (the velocity groove of the tick), gate = the
 * pattern's NOTE length of a cell (at least a tick: never held). Generators of the same pitch on a cell sound once, at the
 * louder. OVERLAY: a pitch a step already sounded on this cell is left to it (the step loop runs before the ticks in each
 * seq_advance, so an on-grid step decides first: it took the louder velocity, gen_euclid_vel_at); what Euclid sounds is
 * recorded for a step that comes late. A kit: generator note 1..11 is sound note - 1, one hit per sound per cell. Mute (a
 * ghost), fill (nothing) and the budgets: gen_play_note / gen_play_hit, as for Stars. */
static void gen_euclid_tick(seq_t *s, int t, uint32_t n, const seq_sink_t *o)
{
    gen_rt_t *g = &s->gen[t];
    const tpat_t *tp = tpat(s, t);
    int pl = gen_eff(s, t), c, i, j, gate, d;
    uint32_t tps = gen_tps(s, t, pl);
    int32_t q, since = gen_eu_since(s, t, n);
    q = eu_fdiv(since, (int32_t)tps);
    if (since != q * (int32_t)tps)
        return;
    gen_eu_sync(s, t, pl, o);
    g->fire_now = 0;
    c = gen_eu_cell(s, t, q);
    gate = (int)(tps * (uint32_t)(tp->nlen > 100 ? 100 : tp->nlen) / 100u);
    if (gate < 1)
        gate = 1;
    if (g->eu_gq != (uint32_t)q) {
        g->eu_gq = (uint32_t)q;
        g->eu_gn = 0;
        g->eu_gk = 0;
    }
    for (i = 0; i < GEN_NEU; i++) {
        int note = g->eu_note[i], v = g->eu_vel[i], fin;
        if (!eu_bit(g->eu_m[i], c) || !note)
            continue;
        for (j = 0; j < i; j++)
            if (eu_bit(g->eu_m[j], c) && g->eu_note[j] == note)
                break;
        if (j < i)
            continue;                              /* an earlier generator sounded this pitch, at the louder velocity */
        for (j = i + 1; j < GEN_NEU; j++)
            if (eu_bit(g->eu_m[j], c) && g->eu_note[j] == note && g->eu_vel[j] > v)
                v = g->eu_vel[j];
        fin = g->kit ? note - 1 : gen_eu_final(s, t, note);
        if (!g->eu_repl && g->eu_sq == (uint32_t)q &&
            (g->kit ? (g->eu_sk >> fin & 1u) : eu_has(g->eu_sp, g->eu_sn, fin)))
            continue;                              /* OVERLAY: a step sounded it on this cell, at the louder velocity */
        if (g->kit)
            d = gen_play_hit(s, t, fin, gen_vel(s, t, v), gate, o);
        else
            d = gen_play_note(s, t, TAG_GEN | (uint32_t)i, note, gen_vel(s, t, v), gate, o);
        if (!d)
            continue;
        if (g->kit)
            g->eu_gk |= (uint16_t)(1u << fin);
        else if (g->eu_gn < GEN_NEU)
            g->eu_gp[g->eu_gn++] = (uint8_t)fin;
    }
}

/* the harmony hook of track t's player in force, 0 none (only GEN_ENG's rows have one) */
static gen_harm_fn gen_harm(const seq_t *s, int t)
{
    int pl = gen_eff(s, t);
#if MOD_SONG && SONG_LIVE
    if (pl == PL_OFF && t >= 0 && bas_baked(s, t))
        return bas_harmony_baked;                    /* (a machine scene's baked Bass: the live chords, Task 14 fix 2) */
#endif
#if SEQ_FUGUE
    if (pl == PL_OFF && gen_fg_baked(s, t))
        return fug_harmony;                          /* (a baked fugue voice: the table's chords, fugue Task 6) */
#endif
    return pl > PL_STARS && pl < PL_STARS + GEN_ENG_N ? GEN_ENG[pl - PL_STARS].harmony : 0;   /* (offset site: STARS .. GROOVE
                                              * are contiguous; the song players' rows too: Task 9) */
}

/* The conductor's harmony pre-pass for song position n: the FOLLOW source's player, when it has a harmony hook, sets the chord
 * once per position, before any track's tick n is served (gen_ticks; gens_boundary: the owed ticks, and tick 0 of the sixteenth
 * that begins, before its steps fire), so every listener on that tick hears it whatever the rotating service order. Positions run
 * forward from a start from the top (gens_reset), each once and in turn: the ones skipped since the last (the previous
 * sixteenth's last ticks, which gen_ticks serves after the boundary's call; ticks the external clock dropped) are run first, at
 * most GEN_HARM_GAP. A track served later on a position already run hears the chord as it stands: at a boundary the new
 * sixteenth's, early by up to that track's groove offset of the sixteenth (under swing up to ~40 ms at an even-to-odd
 * boundary); and in a block serving several ticks (fast tempo) a track served after another may hear n + 1's chord one tick
 * early. The hook may find the engine not built yet (ready 0, the very first tick): it then works from the record. Whether the
 * source has a hook is latched at each boundary (harm_src), so the test on every tick is one load and compare; a FOLLOW change
 * mid-sixteenth stops the hook at once and a new hooked source starts at the next boundary. */
#define GEN_HARM_GAP 48u
static __attribute__((noinline)) void gens_harmony(seq_t *s, uint32_t n)
{
    int src = brain_src(s);
    gen_harm_fn h;
    uint32_t p;
    if (!s->harm_src || s->harm_src != s->brain_src || !(h = gen_harm(s, src)))
        return;
    if (s->harm_next && (int32_t)(n - s->harm_next) < 0)
        return;                               /* (run for this position already) */
    p = s->harm_next && n - s->harm_next < GEN_HARM_GAP ? s->harm_next : n;
    for (; p != n + 1u; p++) {
        s->harm_next = p + 1u;
        h(s, src, p);
    }
}

static void gen_tick_track(seq_t *s, int t, uint32_t n, const seq_sink_t *o)   /* one tick of one track: STARS, NEBULA and EUCLID have their own paths */
{
    int pl = gen_eff(s, t);
    s->fol_n = 0;
#ifdef PLAT_HOST
    s->host_gen_n = n + 1u;                   /* (the simulator's note log: the tick a generator's note is meant for) */
#endif
    if (pl == PL_STARS)
        gen_stars_tick(s, t, n, o);
    else if (pl == PL_NEBULA)
        gen_neb_tick(s, t, n, o);
    else if (plp_is_euclid(pl))
        gen_euclid_tick(s, t, n, o);
    else
        gen_eng_tick(s, t, pl, n, o);
    if (s->fol_n && gen_steps_off(s, t) && !gen_harm(s, t))   /* the FOLLOW source's notes of this tick set the chord, as a
                                              * step's (muted too); a EUCLID OVERLAY's steps play and lead, its pulses don't */
        brain_set_near_notes(s, s->fol_nt, s->fol_n);
    s->fol_n = 0;
#ifdef PLAT_HOST
    s->host_gen_n = 0;
#endif
}

/* The tracks are served in a rotating order: aligned tracks fire in the same block, and a fixed order would let the shared
 * budgets (GEN_NOTE_MAX, GEN_Q_MAX) starve the last ones for ever (addendum 3.2). The running tracks (mask m) come first,
 * starting at the gen_rot-th of them, which moves one on after every block in which a shared budget refused a note; the others
 * follow in track order. Rotating among the running tracks only, and only when something was refused, keeps every division and
 * any number of tracks fair (a start at step_tick mod 8 starved tracks at half and bar divisions). Deterministic from the top.
 * Returns the i-th track served. */
static int gen_order(const seq_t *s, uint32_t m, int i)
{
    int t, n = 0, j;
    for (t = 0; t < NTRK; t++)
        n += (int)(m >> t & 1u);
    if (i < n)
        j = (int)((s->gen_rot + (uint32_t)i) % (uint32_t)n);
    else {
        j = i - n;
        m = ~m;
    }
    for (t = 0; t < NTRK; t++)
        if ((m >> t & 1u) && j-- == 0)
            return t;
    return i;
}

/* the due ticks of every generator track, at most GEN_CAP each: called once per seq_advance */
static void gen_ticks(seq_t *s, const seq_sink_t *o)
{
    int i, t, c;
    for (i = 0; i < NTRK; i++) {
        gtrk_t *g;
        t = gen_order(s, s->gen_mask, i);
        g = &s->gt[t];
        for (c = 0; c < GEN_CAP && g->next != GEN_NONE && g->next < (int32_t)SEQ_DUE; c++) {
            gens_harmony(s, g->s * GEN_TICKS + g->k);
            GEN_TRACE(s, t, g);
            gen_tick_track(s, t, g->s * GEN_TICKS + g->k, o);
            gt_step(s, t);
        }
    }
}

/* a sixteenth began (end of six_tick: step_tick is already its successor): latch the length, see who generates, arm */
static void gens_boundary(seq_t *s, uint32_t sq, const seq_sink_t *o)
{
    uint16_t m = 0;
    int i, t;
    s->gen_six = sq;
    for (t = 0; t < NTRK; t++)
        if (gen_runs(s, t))
            m |= (uint16_t)(1u << t);
    for (i = 0; i < NTRK; i++) {
        gtrk_t *g;
        t = gen_order(s, m, i);               /* (the same rotating order as gen_ticks: the owed ticks below fire notes too) */
        g = &s->gt[t];
        if (!(m >> t & 1u)) {
            if (g->next != GEN_NONE)
                gen_off(s, t, o);
            continue;
        }
        if (s->ext) {                 /* the pulses decide: ticks still owed from a sixteenth that ended early go now (at most GEN_CAP), the rest is dropped */
            int c;
            for (c = 0; c < GEN_CAP && g->next != GEN_NONE; c++) {
                gens_harmony(s, g->s * GEN_TICKS + g->k);
                GEN_TRACE(s, t, g);
                gen_tick_track(s, t, g->s * GEN_TICKS + g->k, o);
                gt_step(s, t);
            }
            if (g->next != GEN_NONE)      /* the ticks beyond the cap are dropped, but acc counts them: acc stays 24 times the sixteenths since the reset */
                s->gen[t].acc += (uint32_t)(GEN_TICKS - g->k);
            gt_go(s, t, s->step_tick - 1u);
        } else if (g->next == GEN_NONE)
            gt_go(s, t, s->step_tick - 1u);
    }
    s->gen_mask = m;
#if SEQ_FUGUE
    fug_ensure(s, (s->step_tick - 1u) >> 4, (int)((s->step_tick - 1u) & 15u));   /* (the fugue's slice of this sixteenth:
                                              * once, whatever its voices' players in force; before the conductor's hook) */
#endif
    t = brain_src(s);
    s->harm_src = (uint8_t)(t >= 0 && gen_harm(s, t) ? t + 1 : 0);   /* (latched: gens_harmony) */
    gens_harmony(s, (s->step_tick - 1u) * GEN_TICKS);   /* tick 0 of the sixteenth that began: before its steps and arps */
}

/* the transport starts from the top: every cursor idles (the next boundary arms it), held notes end, the engine resets */
static void gens_reset(seq_t *s, const seq_sink_t *o)
{
    int t;
    for (t = 0; t < NTRK; t++) {
        gen_off(s, t, o);
        gen_rt_reset(s, t);
        s->gen_disp[t] = 0;                   /* the UI's refusal counts start again with the run */
        gen_recent_clear(s, t);               /* and the list of sounded notes starts empty */
    }
    s->gen_restart_req = 0;                   /* the reset rebuilds every engine from its record anyway */
    s->gen_restart_now = 0;
    s->gen_rot = 0;                           /* the service order starts again from the top */
    s->gen_rot_due = 0;
    s->harm_next = 0;                         /* and the song positions of the harmony pre-pass */
    s->harm_src = 0;
    s->fol_dr = 0;
#if MOD_SONG && SONG_LIVE
    s->grv_last = 0;                          /* (the Groove posts its family again from the top) */
#endif
#if SEQ_FUGUE
    fug_reset(s);                             /* (the fugue's bar table: built again from the first bar line) */
#endif
}

/* the echo loop's velocity */
static int echo_vel(const seq_t *s, int t, int vel)
{
    const seq_trk_t *tr = &s->t[t];
    if (tr->loop_on && fx_on(s, t, PX_ECHO)) {
        vel = vel * tr->echo_gain >> 8;
        if (vel < 1)
            vel = 1;
    }
    return vel;
}

/* live recording put a note on a step that has not played yet (a key just before it): the key sounded it, so that
 * step skips it once */
static void skip_clear(seq_trk_t *tr)
{
    for (int i = 0; i < SN; i++)
        tr->skip_note[i] = 0;
    tr->skip_kit = 0;
    tr->skip_pos = 0xFF;
}
static int skip_has(const seq_trk_t *tr, int p, int note)
{
    if (tr->skip_pos != p)
        return 0;
    for (int i = 0; i < SN; i++)
        if (tr->skip_note[i] == note)
            return 1;
    return 0;
}
static void skip_add(seq_trk_t *tr, int pos, int note, int kit)
{
    if (tr->skip_pos != pos)
        skip_clear(tr);
    tr->skip_pos = (uint8_t)pos;
    if (kit) {
        tr->skip_kit |= (uint16_t)(1u << (note - 1));
        return;
    }
    for (int i = 0; i < SN; i++)
        if (!tr->skip_note[i] || tr->skip_note[i] == note) {
            tr->skip_note[i] = (uint8_t)note;
            return;
        }
}

/* ------------------------------------------------------------ the step --- */
static uint32_t len_of(uint32_t L, int len)   /* a step's len in samples Q8 (stopping short of overflowing) */
{
    uint32_t q = (uint32_t)step_len_q(len), l4 = L / 4u;
    return l4 && q > 0xF0000000u / l4 ? 0xF0000000u : l4 * q;
}
static void step_arp(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8);
static void step_strum(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8, uint32_t tag,
                       const seq_sink_t *o);
/* the step's notes (synth) or hits (drums), with the components in tr->act; ratchet = the hit's index */
/* each track's lanes (bit k: lane k used, on that track), made once a seq_advance call (lane_masks_make) instead of
 * every firing track scanning all NLANE (8 tracks firing at once were ~800 lanes looked at, the sequencer's dearest
 * part at a busy step); the lanes change only between calls (the main loop's edits) */
#define LANE_W ((NLANE + 31) / 32)
static uint32_t lane_mask[NSEQT][LANE_W];
static uint8_t lane_masks_ok, lane_in_call;
static void lane_masks_make(const seq_t *s)
{
    lane_masks_ok = lane_in_call;             /* (kept to the call's end; outside a call made at every use) */
    int k, t;
    for (t = 0; t < NSEQT; t++)
        for (k = 0; k < LANE_W; k++)
            lane_mask[t][k] = 0;
    for (k = 0; k < NLANE; k++) {
        const lane_t *l = &s->P->lane[k];
        if (l->used && l->trk < NSEQT)
            lane_mask[l->trk][k >> 5] |= 1u << (k & 31);
    }
}
/* the next lane of track t from k on (-1 none) */
static inline int lane_next(int t, int k)
{
    while (k < NLANE) {
        uint32_t m = lane_mask[t][k >> 5] >> (k & 31);
        if (m) {
            k += __builtin_ctz(m);
            return k < NLANE ? k : -1;
        }
        k = (k | 31) + 1;
    }
    return -1;
}
#if MOD_SONG && SONG_LIVE
/* The FOLLOW track's steps in a machine scene when it is one of tracks 1-4 (a baked Bass; review I3: a compose track 5-8 as
 * the source keeps a chord a note): the chord moves once a span, the span the track's bar at its scene speed (16 sixteenths
 * at 1x, 32 at 1/2x, 8 at 2x), counted from the scene's line, where the live Bass's chords change. At the span's first step the span's first note sets it: that step's, or, the step
 * empty (an offbeat bass), the next step with notes inside the span, looked ahead in the pattern (a span's steps at most;
 * the look-ahead reads the steps' notes only: their probability, conditions and jumps are not resolved ahead); the
 * span's other notes (fifths, pickups, passing tones) keep it. So a baked Bass gives the chords the live one gave (review
 * ruling, Task 11 I5 -> Task 14: "keep the chord on a chord tone" alone would follow a passing b6 and miss I -> V). A compose
 * scene: every note sets it, as always (fol_keeps 0) */
static int fol_keeps(const seq_t *s)
{
    int b = brain_src(s);
    return b >= 0 && b < MACH_NTRK && mach_scene(&s->P->mach, s->scene);
}
static __attribute__((noinline)) void fol_span_step(seq_t *s, int t, const tpat_t *tp, int p)
{
    int spd = MACH_SPEED_DEF, lf, le, n;
    uint32_t six, len, span;
    if (t < MACH_NTRK)
        spd = s->P->mach.sc[s->scene].trk[t].speed;
#if MOD_FUGUE
    if (t < MACH_NTRK && s->P->mach.sc[s->scene].trk[t].pl == MACH_PL_FUGUE)
        spd = 3;                                      /* (a baked fugue voice: its byte is BUSY; its span half a bar, the
                                                       * fugue's ruling "Track 1's speed byte is BUSY") */
#endif
    spd = spd < 1 ? 1 : spd > 3 ? 3 : spd;            /* (the Bass's range: mach.h mach_speed_range) */
    len = 64u / (uint32_t)mach_speed_q2(spd);
    six = 16u * s->sc_bar + ((s->step_tick - 1u) & 15u);
    span = six / len % 255u + 1u;
    if (s->fol_span == span)
        return;
    s->fol_span = (uint8_t)span;                      /* (claimed: a span with no note keeps the chord) */
    pat_loop(tp, &lf, &le);
    n = (int)((len - six % len) * 2u / (uint32_t)ts_halves(tp));
    for (int i = 0; i < n && i < NSTEP; i++) {
        if (!step_empty(&tp->st[p])) {
            brain_set_near_notes(s, tp->st[p].note, SN);
            return;
        }
        p = p + 1 >= le ? lf : p + 1;
    }
}
#else
#define fol_keeps(s) 0
#endif
static void fire_notes(seq_t *s, int t, const step_t *st, int p, uint32_t L, int ratchet, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    const uint8_t *act = tr->act;
    int vel = groove_vel(s, t, p, st->vel ? st->vel : 100), i, glide = 0, n = 0, tv = (int)act[SC_TONALITY] - 1, pl, eu, ec = 0;
    int32_t eq = 0;
    uint32_t len_q8;
    if (act[SC_VELOCITY]) {
        int k = act[SC_VELOCITY] - 1;
        if (k == SC_RANDOM_VAL)
            k = (int)mod9u(rng_next(&tr->rng));
        vel = SC_VEL[k < 9 ? k : 8];
        if (!vel)
            return;                   /* velocity 0: a silent step */
    }
    vel = echo_vel(s, t, vel);
    eu = !ratchet && t < NTRK && gen_eu_layer_now(s, t, &eq, &ec);   /* (the step's main hit, on a Euclid layer: G7) */
    if (tr->flam_gap && !ratchet)                 /* a flam's grace: a little over half, short */
        vel = vel * 11 / 20 > 0 ? vel * 11 / 20 : 1;
    if (st->len)
        len_q8 = len_of(L, st->len);
    else
        len_q8 = L / 100u * (tp->nlen > 100 ? 100u : tp->nlen);
    if (tr->flam_gap && !ratchet && len_q8 > L / 32u * tr->flam_gap)
        len_q8 = L / 32u * tr->flam_gap;
    if (fx_on(s, t, PX_CHOP))
        len_q8 = L / 4u;
    else if (fx_on(s, t, PX_RING))
        len_q8 = L * 2u;
    if (act[SC_HOLD])
        len_q8 = len_q8 > L * (tr->stall + 1u) ? len_q8 : L * (tr->stall + 1u);
    if (act[SC_MULTIPLY] && tr->ratchets > 1) {
        uint32_t sp = L / tr->ratchets;
        if (len_q8 > sp)
            len_q8 = sp;
    }
    if (act[SC_PORTAMENTO]) {
        int pv = act[SC_PORTAMENTO] - 1;
        if (pv == SC_RANDOM_VAL)
            pv = (int)(rng_next(&tr->rng) % 8u);
        if (pv < 8)                   /* 8 = off */
            glide = (int)((L >> 8) * (uint32_t)(pv * 10 + 10) / 4410u);   /* ms: samples * pct / 100 / 44.1 */
    }
    if (rand_track(s, t)) {          /* the random player generates the step's note */
        if (!skip_has(tr, p, st->note[0] ? st->note[0] : 60))   /* (a slot just recorded live: played already) */
            rand_notes(s, t, st, p, ratchet, vel, len_q8, glide, tv, o);
        return;
    }
    pl = gen_eff(s, t);               /* the player in force (plp_eff: ARP on a kit reads OFF) */
    for (i = 0; i < SN; i++) {
        int note = st->note[i];
        uint32_t tag;
        if (!note || skip_has(tr, p, note))
            continue;
        note = step_note(s, t, note, tv);
        tag = TAG_STEP | (uint32_t)(p * 16 + i + ratchet * 1024);
        if (pl != PL_ARP && pl != PL_STRUM) {   /* (the arp and the strum play the step's notes: below) */
            int nv = vel;
            if (eu) {                 /* G7 OVERLAY, the main hit: a pulse of the pitch it sounds on its song cell sounds once */
                int ev;
                if (!gen_eu_step_take(s, t, eq, 0, note))
                    continue;         /* (Euclid sounded it already: this step came late) */
                ev = act[SC_VELOCITY] ? 0 : gen_euclid_vel_at(s, t, ec, note);   /* (a locked velocity stays) */
                if (ev) {             /* the louder, through the same groove, echo and flam as the step's own */
                    ev = echo_vel(s, t, groove_vel_fixed(s, t, p, ev));
                    if (tr->flam_gap)
                        ev = ev * 11 / 20 > 0 ? ev * 11 / 20 : 1;
                    nv = ev > nv ? ev : nv;
                }
            }
            emit_note(s, t, note, nv, glide, tag, len_q8, o);
        }
        tr->last_note[n++] = (uint8_t)note;
    }
    if (n && !ratchet && t == brain_src(s) && !fol_keeps(s))   /* the FOLLOW track: its notes set the chord (a machine
                                                                   * scene: once a span, fire_step's fol_span_step) */
        brain_set_near_notes(s, tr->last_note, n);
    if (n && pl == PL_ARP)
        step_arp(s, t, tr->last_note, n, vel, len_q8);
    else if (n && pl == PL_STRUM)
        step_strum(s, t, tr->last_note, n, vel, len_q8, TAG_STEP | (uint32_t)(p * 16 + ratchet * 1024), o);
    tr->nlast = (uint8_t)n;
    tr->last_step = (uint8_t)p;
    tr->last_vel = (uint8_t)vel;
    tr->last_glide = (uint8_t)(glide > 255 ? 255 : glide);
}

/* a muted track's step: what it would have hit, to the sink's ghost (the master's pump), nothing sounding */
static void ghost_notes(seq_t *s, int t, const step_t *st, const seq_sink_t *o)
{
    int vel = st->vel ? st->vel : 100, i;   /* (the step's own: a groove's random velocity would draw from the
                                             * track's generator and change what it plays when unmuted) */
    if (!is_drum(s, t)) {
        o->ghost(o->ctx, t, -1, vel);
        return;
    }
    for (i = 1; i <= NDRUM; i++)
        if (kit_has(st, i))
            o->ghost(o->ctx, t, i - 1, vel);
}

/* the aux tracks' steps: brain chords, punch-in bits */
static void fire_aux(seq_t *s, int t, const step_t *st, int p, uint32_t L, const seq_sink_t *o)
{
    const tpat_t *tp = tpat(s, t);
    uint32_t len_q8 = st->len ? len_of(L, st->len) : L / 100u * (tp->nlen > 100 ? 100u : tp->nlen);
    int i;
    (void)p;
    if (t == AUX_BRAIN) {             /* the step's notes are the chord; the lowest is its root */
        if (brain_src(s) < 0)
            brain_set_root_notes(s, st->note, SN);
        return;
    }
    for (i = 0; i < SN; i++) {
        int v = (int)st->note[i] - 1;
        if (v < 0)
            continue;
        if (t == AUX_PUNCH && PX_VALID(v)) {
            s->punch_seq |= 1u << v;
            add_off(s, t, (uint32_t)v, OFF_PUNCH, 0, len_q8, o);
        }
    }
}

/* a step's (or a kit hit's) condition c: does it play on this pass? */
static int cond_plays(seq_t *s, int t, int c)
{
    seq_trk_t *tr = &s->t[t];
    if (c > 0 && c < COND_AB) {
        if (rng_next(&tr->rng) % 100u >= (uint32_t)c)
            return 0;
    } else if (c >= COND_AB && c < COND_AB + COND_NAB) {
        int a, b;
        cond_ab(c - COND_AB, &a, &b);
        if ((int)(tr->pass % (uint32_t)b) != a - 1)
            return 0;
    }
    return 1;
}

/* a skip component's verdict for this pass: a cycle of n passes (SK_N 9 = a random length each pass); mode 0
 * plays on the cycle's last pass, 1 skips the last pass and plays the others, 2 plays only the first */
static int skip_plays(seq_t *s, int t, int v)
{
    seq_trk_t *tr = &s->t[t];
    int n = SK_N(v), k;
    n = n >= 9 ? 1 + (int)mod9u(rng_next(&tr->rng)) : n + 1;
    k = (int)(tr->pass % (uint32_t)n);
    switch (SK_MODE(v)) {
    case 1: return k != n - 1;
    case 2: return k == 0;
    default: return k == n - 1;
    }
}

/* the components in force on a fresh step (or a kit hit: c0 / v0, c1 / v1): act[SC_x] = value + 1; the skips are
 * applied here (SC_SKIP_COMP gates the other component), their own verdicts come back as flags */
static void resolve_set(seq_t *s, int t, int c0, int v0, int c1, int v1, uint8_t *act, int *trig_ok, int *lock_ok)
{
    int k, c[2] = {c0, c1}, v[2] = {v0, v1}, other_ok[2] = {1, 1};
    *trig_ok = *lock_ok = 1;
    for (k = 0; k < NSC; k++)
        act[k] = 0;
    for (k = 0; k < 2; k++) {
        if (c[k] == SC_SKIP)
            *trig_ok &= skip_plays(s, t, v[k]);
        else if (c[k] == SC_SKIP_LOCK)
            *lock_ok &= skip_plays(s, t, v[k]);
        else if (c[k] == SC_SKIP_COMP)
            other_ok[1 - k] &= skip_plays(s, t, v[k]);
    }
    for (k = 0; k < 2; k++)
        if (c[k] > SC_NONE && !sc_is_skip(c[k]) && c[k] < NSC && other_ok[k])
            act[c[k]] = (uint8_t)(v[k] + 1);
}
static void resolve_comps(seq_t *s, int t, const step_t *st, int *trig_ok, int *lock_ok)
{
    resolve_set(s, t, st->comp, st->cval, st->comp2, st->cval2, s->t[t].act, trig_ok, lock_ok);
}

/* ramps and random: the degree offset for this pass. N = 2..6 iterations spread evenly over an octave (values
 * 0..4) or three octaves (5..8) of the brain's scale; the ramp resets after N passes, random picks one of the
 * N positions */
static int ramp_degree(seq_t *s, int t, int cv, int kind)
{
    seq_trk_t *tr = &s->t[t];
    int n, span, i;
    if (cv == SC_RANDOM_VAL)
        cv = (int)mod9u(rng_next(&tr->rng));
    if (cv > 8)
        cv = 8;
    n = cv % 5 + 2;
    span = mask_len(scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR)) * (cv < 5 ? 1 : 3);
    if (kind == SC_RANDOM)
        i = (int)(rng_next(&tr->rng) % (uint32_t)n);
    else
        i = (int)(tr->pass % (uint32_t)n);
    i = i * span / n;
    return kind == SC_RAMP_DOWN ? -i : i;
}

/* ------------------------------------------------------------ the locks --- */
static void arp_speed_locked(seq_t *s, int t, int old);
static void lock_put(seq_t *s, int t, const lane_t *l, lane_rt_t *r, int v, const seq_sink_t *o)
{
    if (r->applied == v)
        return;
    r->applied = (uint8_t)v;
    plk_set(s, t, l->param, v);           /* (the players' knobs: pl_par) */
    if (o->lock)
        o->lock(o->ctx, t, l->param, v);
}
/* the lane runtime r is lane l's: the same generation, track and knob (sm B5 fix 1, I2: a New Project or a load starts the
 * lanes' generations again, so a slot's next lane can carry the old one's; its track or knob tells them apart) */
static int lane_same(const lane_rt_t *r, const lane_t *l) { return r->gen == l->gen && r->trk == l->trk && r->param == l->param; }

/* a lane that is gone (cleared, or its slot reused) still had a value on the engine: send it back to the knob */
static void lane_forget(seq_t *s, lane_rt_t *r, const seq_sink_t *o)
{
    r->ramp = 0;
    if (r->applied != LOCK_NONE) {
        r->applied = LOCK_NONE;
        plk_set(s, r->trk, r->param, LOCK_NONE);
        if (o->lock)
            o->lock(o->ctx, r->trk, r->param, LOCK_NONE);
    }
}

/* the value knob p of track t will have on step q (sm B5 fix 1, M2: random's TIME % pushes the step it moves, by that
 * step's lock): its lane's lock there; unlocked, a step that plays gives the knob back (apply_locks); an empty step (or a
 * shaped pattern) keeps what holds now */
static int pl_par_at(seq_t *s, int t, int q, int p)
{
    const tpat_t *tp = tpat(s, t);
    if (!lane_masks_ok)
        lane_masks_make(s);
    for (int k = lane_next(t, 0); k >= 0 && !mach_nopat(s, t); k = lane_next(t, k + 1)) {
        const lane_t *l = &s->P->lane[k];
        if (l->used && l->trk == t && l->pat == s->ppat[t] && l->param == p) {
            if (l->val[q] != LOCK_NONE)
                return l->val[q];
            if (!tp->shape && !step_empty(&tp->st[q]))
                return s->par[t][p];
            break;
        }
    }
    return pl_par(s, t, p);
}
static void apply_locks(seq_t *s, int t, int p, uint32_t L, const seq_sink_t *o)
{
    const tpat_t *tp = tpat(s, t);
    int k, pass, len = pat_len(tp), nramp = 0, nopat = mach_nopat(s, t);   /* (nopat: no lane applies; one held goes back to
                                                                            * the knob, as at a scene change) */
    int sp0 = t < NTRK ? s->plk[t][0] : 0;   /* (the SPEED in force before: the arp realigns once, after both passes) */
    if (!lane_masks_ok)
        lane_masks_make(s);
    for (k = 0; k < NLANE; k++)       /* (sm B5 fix 2, N4) a runtime of this track holding a value whose lane left its slot
                                       * (a paste, a pattern undo: the lane may come back in a lower one) lets go first, so
                                       * locks_tick's forget cannot release the knob after the lane's new slot applies */
        if (s->lrt[k].applied != LOCK_NONE && s->lrt[k].trk == t && (!s->P->lane[k].used || !lane_same(&s->lrt[k], &s->P->lane[k])))
            lane_forget(s, &s->lrt[k], o);
    /* two passes (sm B5 fix 1, I1): the other patterns' lanes let go first, then this pattern's apply, so a knob both lock
     * ends on this pattern's value whatever their slots' order (a release after it would leave the knob's, and the
     * applied value's dedupe keep it there) */
    for (pass = 0; pass < 2; pass++)
    for (k = lane_next(t, 0); k >= 0; k = lane_next(t, k + 1)) {   /* (the track's lanes: lane_mask) */
        const lane_t *l = &s->P->lane[k];
        lane_rt_t *r = &s->lrt[k];
        int v, q, d;
        if (!l->used || l->trk != t)
            continue;
        if (!pass && !lane_same(r, l)) {
            lane_forget(s, r, o);     /* the slot was reused: the old lane's value goes back to the knob */
            r->gen = l->gen;
            r->trk = l->trk;
            r->param = l->param;
        }
        if (lane_is_note(l->param))
            continue;                 /* (a drum step's note and its sounds' velocities: fire_notes reads them) */
        if (l->pat != s->ppat[t] || nopat) {   /* another pattern's lane (or none playing): the knob has it */
            if (!pass) {
                lock_put(s, t, l, r, LOCK_NONE, o);
                r->ramp = 0;
            }
            continue;
        }
        if (!pass)
            continue;
        v = l->val[p];
        if (v == LOCK_NONE) {
            if (!tp->shape && !step_empty(&tp->st[p]))
                lock_put(s, t, l, r, LOCK_NONE, o);   /* a step that plays, unlocked: the knob's value */
            continue;                 /* (shape: holds, or keeps ramping toward the next lock) */
        }
        r->ramp = 0;
        lock_put(s, t, l, r, v, o);
        if (!tp->shape || nramp >= RAMP_MAX)
            continue;
        for (d = 1; d < len; d++) {   /* the next locked step */
            q = (p + d) % len;
            if (l->val[q] != LOCK_NONE)
                break;
        }
        if (d >= len || l->val[q] == v)
            continue;
        r->from = (uint8_t)v;
        r->to = l->val[q];
        r->len = (L >> 8) * (uint32_t)d;
        r->hold = r->len / 100u * (100u - (tp->shape > 100 ? 100u : tp->shape));
        r->age = 0;
        r->ramp = 1;
        nramp++;
    }
    if (t < NTRK && s->plk[t][0] != sp0)
        arp_speed_locked(s, t, sp0);  /* (sm B5 fix 2, N3: from the passes' end only, never between a release and a lock) */
}

static int locks_tick(seq_t *s, uint32_t k, const seq_sink_t *o)   /* -> a lane ramps still (chunk_cap) */
{
    int i, cap = 0, sp0;
    for (i = 0; i < NLANE; i++, cap |= s->lrt[i - 1].ramp) {
        lane_rt_t *r = &s->lrt[i];
        const lane_t *l;
        if (!r->ramp && r->applied == LOCK_NONE)
            continue;                 /* (at rest: forgetting it, or a ramp, would do nothing) */
        l = &s->P->lane[i];
        if (!l->used || !lane_same(r, l)) {
            lane_forget(s, r, o);
            continue;
        }
        if (!r->ramp)
            continue;
        r->age += k;
        sp0 = r->applied;
        if (r->age >= r->len) {
            lock_put(s, l->trk, l, r, r->to, o);
            r->ramp = 0;
        } else if (r->age > r->hold && r->len > r->hold) {
            int num = (int)((r->age - r->hold) >> 4), den = (int)((r->len - r->hold) >> 4);   /* samples >> 4: the product stays in an int */
            int v = (int)r->from + ((int)r->to - (int)r->from) * num / (den > 0 ? den : 1);
            lock_put(s, l->trk, l, r, tp_skip(l->param, r->from, v), o);   /* (the cut ring on a type lane: synth.h tp_skip) */
        }
        if (l->param == TP_P1 && r->applied != sp0)
            arp_speed_locked(s, l->trk, sp0 == LOCK_NONE ? 0 : sp0 + 1);   /* (a shaped SPEED lane's walk) */
    }
    return cap;
}

static void locks_release(seq_t *s, const seq_sink_t *o)
{
    int i;
    for (i = 0; i < NLANE; i++) {
        lane_rt_t *r = &s->lrt[i];
        const lane_t *l = &s->P->lane[i];
        if (l->used && lane_same(r, l)) {
            r->ramp = 0;
            lock_put(s, l->trk, l, r, LOCK_NONE, o);
        } else
            lane_forget(s, r, o);
    }
    for (i = 0; i < NTRK * SEQ_NPLK; i++)   /* (I2's net: stopped, no player's knob is locked, whatever a runtime held) */
        s->plk[i / SEQ_NPLK][i % SEQ_NPLK] = 0;
}

/* ------------------------------------------------------------- the bend --- */
static void bend_start(seq_t *s, int t, int sh, uint32_t L)
{
    seq_trk_t *tr = &s->t[t];
    tr->bend_amp = 200;
    if (sh == 8)
        sh = (int)(rng_next(&tr->rng) % 8u);
    else if (sh >= 9) {
        sh = 0;
        tr->bend_amp = (int16_t)((int)(rng_next(&tr->rng) % 401u) - 200);
    }
    tr->bend_shape = (uint8_t)sh;
    tr->bend_t = 0;
    tr->bend_len = L >> 8;
    tr->bend_on = 1;
}

static int bend_cents(const seq_trk_t *tr)
{
    uint32_t x = tr->bend_len ? tr->bend_t * 256u / tr->bend_len : 255u;
    int tri, amp = tr->bend_amp, c = 0;
    if (x > 255u)
        x = 255u;
    tri = x < 128u ? (int)x * 2 : (int)(255u - x) * 2;
    switch (tr->bend_shape) {
    case 0: c = -amp * tri / 256; break;                      /* down-up */
    case 1: c = amp * tri / 256; break;                       /* up-down */
    case 2: c = -amp * (tri * tri / 256) / 256; break;        /* bump down */
    case 3: c = amp * (tri * tri / 256) / 256; break;         /* bump up */
    case 4: c = amp * SIN32[(x * 3u >> 3) & 31u] * (int)x / (127 * 256); break;            /* spring out */
    case 5: c = amp * SIN32[(x * 3u >> 3) & 31u] * (int)(255u - x) / (127 * 256); break;   /* spring in */
    case 6: c = -amp * (int)x / 256; break;                   /* fade down */
    default: c = amp * (int)x / 256; break;                   /* fade up */
    }
    return c;
}

static void bend_tick(seq_t *s, int t, uint32_t k, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    int c;
    if (!tr->bend_on)
        return;
    tr->bend_t += k;
    if (tr->bend_t >= tr->bend_len) {
        tr->bend_on = 0;
        c = 0;
    } else
        c = bend_cents(tr);
    if (c != tr->bend_last || !tr->bend_last_set) {
        tr->bend_last = (int16_t)c;
        tr->bend_last_set = 1;
        if (o->bend)
            o->bend(o->ctx, t, c);
    }
}

/* ------------------------------------------------------------ the bar --- */
static void scene_read(seq_t *s, int k, uint8_t *next)
{
    const scene_t *sc = &s->P->scene[k];
    int t;
    for (t = 0; t < NSEQT; t++)
        next[t] = sc->pat[t] < NPATT ? sc->pat[t] : 0;
    s->mute = sc->mute;
    for (t = 0; t < NKITM; t++)
        s->kmute[t] = sc->kmute[t];
    s->brain_key = (uint8_t)(sc->brain_key % 12);
    s->brain_scale = sc->brain_scale < NBS ? sc->brain_scale : BS_MAJOR;
    s->brain_deg = sc->brain_deg;
    brain_chord_from_deg(s);              /* a scene stores the degree, not the chord: the triad on it */
    if (k != s->scene) {
        s->sc_bar = 0;                    /* (another scene: its bars from 0; the same one again, a song's next slot, counts on) */
#if SEQ_FUGUE
        s->fug.l0 = (s->step_tick + 15u) >> 4;   /* (the fugue's bar 0: the scene's first whole bar, the next line when it
                                                  * begins off one: six_tick's line is step_tick 16 b, a request between
                                                  * sixteenths the next one's; fugue_glue.c fug_begin) */
#endif
#if MOD_SONG && SONG_LIVE
        s->fol_span = 0;                  /* (its first FOLLOW note sets the chord: fol_keeps) */
#endif
    }
    s->scene = (uint8_t)k;
}

static int song_plays(const seq_t *s) { return s->song_on && s->P->song.len > 0; }

/* the start, or the bar's end: the song, a cued scene or cued patterns decide each track's next
 * pattern. Returns the tracks whose pattern changed (bit t); *end = the song (its loop off) is over */
static uint32_t bar_end(seq_t *s, int start, const seq_sink_t *o, int *end)
{
    uint8_t next[NSEQT];
    uint32_t changed = 0;
    int t, scene_now = -1;
    for (t = 0; t < NSEQT; t++)
        next[t] = s->ppat[t];
    if (song_plays(s)) {
        const song_t *sg = &s->P->song;
        int k = s->song_pos < sg->len ? s->song_pos : 0;   /* (a start: the slot song_pos names, the UI's pick) */
        if (start) {
            s->song_rep = sg->slot[k].rep ? sg->slot[k].rep : 1;
        } else if (s->song_rep > 1) {
            s->song_rep--;
        } else {
#if SEQ_FUGUE
            int sc = sg->slot[(k + 1 < sg->len ? k + 1 : 0)].scene;
            if (sc == s->scene && mach_scene(&s->P->mach, sc))   /* (fugue Task 12: the next slot the same machine scene:
                                                  * its fugue from its bar 0 again, as a slot of another scene's, its
                                                  * second pass the first's; sc_bar counts on, for the song players) */
                s->fug.l0 = (s->step_tick + 15u) >> 4;
#endif
            k = s->song_pos + 1;
            if (k >= sg->len) {
                if (!sg->loop) {
                    *end = 1;             /* (stopped at this bar line by six_tick, not a sixteenth later: up U6, d1de146) */
                    k = s->song_pos;
                } else
                    k = 0;
            }
            s->song_rep = sg->slot[k].rep ? sg->slot[k].rep : 1;
        }
        s->song_pos = (uint8_t)k;
        scene_now = sg->slot[k].scene < NSCENE ? sg->slot[k].scene : 0;
        s->cue = 0xFF;
    } else if (s->cue < NSCENE) {
        scene_now = s->cue;
        s->cue = 0xFF;
    }
    if (scene_now >= 0 && (start || scene_now != s->scene || song_plays(s))) {
        scene_read(s, scene_now, next);
        if (o->scene)
            o->scene(o->ctx, scene_now);
    }
    for (t = 0; t < NSEQT; t++)
        if (s->pcue[t] < NPATT) {
            next[t] = s->pcue[t];
            s->pcue[t] = 0xFF;
        }
    for (t = 0; t < NSEQT; t++)
        if (next[t] != s->ppat[t]) {
            s->ppat[t] = next[t];
            changed |= 1u << t;
        }
    return changed;
}

static void bar_len_update(seq_t *s)
{
    const tpat_t *p = tpat(s, 0);
    uint32_t span = (uint32_t)loop_len(p) * (uint32_t)ts_halves(p) / 2u;
    s->bar_len = span < 16u ? 16u : span;
}

static int ext_tps(const seq_t *s, int t)   /* external clock ticks a step of track t */
{
    return 3 * ts_halves(tpat(s, t));
}

static void ext_arm(seq_t *s, int t) { s->t[t].ext_ticks = (uint8_t)(ext_tps(s, t) - 1); }   /* the next tick fires */

/* now, in half-sixteenths since the start, Q8: the clock every track's phase is counted on */
static uint32_t now_h8(const seq_t *s)
{
    uint32_t six = six_q8(s) >> 9, frac = 0;            /* (six: samples a 1/512 of a sixteenth, Q8) */
    if (s->six_to_next != NEVER && six)
        frac = s->six_to_next / six;
    if (frac > 512u)
        frac = 512u;
    return (s->step_tick << 9) - frac;
}
/* half-sixteenths (Q8) to samples (Q8), without overflowing */
static uint32_t h8_to_q8(const seq_t *s, uint32_t h8)
{
    uint32_t six = six_q8(s), hi = six >> 9, lo = six & 511u;
    return h8 * hi + (h8 * lo >> 9);
}
static void origins_zero(seq_t *s)                       /* the transport (re)starts: every track's step 1 is now */
{
    for (int t = 0; t < NSEQT; t++)
        s->t[t].origin_h8 = 0;
}

static void kit_rt_clear(seq_t *s, int t)    /* no pulse, hold or ratchet running (a stop, a reset) */
{
    if (t >= NTRK)
        return;
    for (int i = 0; i < NDRUM; i++) {
        s->krt[t][i].stall = 0;
        s->krt[t][i].n = 0;
        s->krt[t][i].flam = 0;
    }
    s->ksub[t] = 0;
}
/* the scale or the length changed under a running track: put it where it would be had it always run so since
 * its step 1. On that grid now: that step plays now; between two of its steps: the next one, on time. */
static void resync(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    uint32_t h = (uint32_t)ts_halves(tp), len = (uint32_t)loop_len(tp), d = h << 8, e, g, rem, k;
    if (!tr->started || !tr->grid_h || (tr->grid_h == h && tr->grid_len == len))
        return;
    tr->grid_h = (uint8_t)h;
    tr->grid_len = (uint8_t)len;
    if (s->ext || tr->to_next == NEVER)
        return;
    e = now_h8(s) - tr->origin_h8;
    g = e / d;
    rem = e - g * d;
    k = rem < 16u ? g : g + 1u;              /* (just past one of its steps, by a block or so: that step, now) */
    tr->stall = 0;
    kit_rt_clear(s, t);
    tr->loop_on = 0;
    tr->off_q8 = 0;
    tr->jump_to = (uint8_t)(loop_from(tp) + k % len);
    {   /* timed from the next sixteenth, whose time is exact (a track's step 1 is always on a sixteenth) */
        uint32_t target = tr->origin_h8 + k * d, b6 = s->step_tick << 9, half = six_q8(s) >> 1;
        if (target >= b6)
            tr->to_next = s->six_to_next + h8_to_q8(s, target - b6);
        else
            tr->to_next = s->six_to_next > half ? s->six_to_next - half : 0u;   /* the half before it */
        if (rem < 16u)
            tr->to_next = 0;
    }
}

static void track_reset(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int k;
    tr->started = 0;
    tr->start_at = 0;
    tr->eu_p0 = 0xFF;
    if (t < NTRK && plp_is_euclid(s->gen[t].pl)) {   /* Euclid's clock restarts with the track's: its cells' records go */
        s->gen[t].eu_sq = s->gen[t].eu_gq = EU_NOQ;
        s->gen[t].eu_sn = s->gen[t].eu_gn = 0;
        s->gen[t].eu_sk = s->gen[t].eu_gk = 0;
    }
    tr->pos = 0;
    tr->grid_h = tr->grid_len = 0;
    tr->origin_h8 = now_h8(s);
    tr->pass = 0;
    rand_rt_reset(s, t);
    tr->stall = 0;
    tr->ratchet = tr->ratchets = 0;
    kit_rt_clear(s, t);
    tr->jump_to = 0xFF;
    tr->bq_go = 0xFF;
    tr->loop_on = 0;
    tr->ramp_deg = 0;
    skip_clear(tr);
    tr->sub_to_next = NEVER;
    ext_arm(s, t);                    /* the first clock is the downbeat */
    tr->off_q8 = 0;
    tr->age = 0;
    for (k = 0; k < NSC; k++)
        tr->act[k] = 0;
}

static void restart(seq_t *s, uint32_t tracks)   /* tracks whose pattern switched: from step 1 */
{
    int t;
    for (t = 0; t < NSEQT; t++) {
        if (!(tracks >> t & 1u))
            continue;
        track_reset(s, t);
        s->t[t].to_next = s->ext ? NEVER : 0;
    }
    if (tracks & 1u) {
        bar_len_update(s);
        s->bar_six = 0;
        s->bar_fresh = 1;
    }
}

/* ------------------------------------------------------------- a step --- */
/* the next step: a jump, the punch loop's span, or the next one; wrapped = a new pass begins (the
 * pattern's end, the loop going back to its start, or a jump back or stay: a jump loop counts its passes, so
 * the conditions, skips and ramps keep moving inside it) */
static int next_pos(seq_t *s, int t, int *wrapped, int commit)
{
    seq_trk_t *tr = &s->t[t];
    int len = pat_len(tpat(s, t)), p = tr->pos, n;
    *wrapped = 0;
    if (tr->bq_go != 0xFF) {                          /* a bar jump or loop waits for the bar line (every 16 steps, the loop's or the pattern's end) */
        int f, e;
        pat_loop(tpat(s, t), &f, &e);
        if ((p + 1) % 16 == 0 || p + 1 >= e) {
            tpat_t *tp = tpat(s, t);
            n = tr->bq_go % len;
            *wrapped = n <= p;
            if (!commit)
                return n;
            if (tp->lstart != tr->bq_f || tp->lend != tr->bq_e)
                s->crop_dirty = 1;
            tp->lstart = tr->bq_f;
            tp->lend = tr->bq_e;
            tr->grid_len = (uint8_t)loop_len(tp);
            tr->bq_go = 0xFF;
            tr->jump_to = 0xFF;
            return n;
        }
    }
    if (tr->jump_to != 0xFF) {
        n = tr->jump_to % len;
        tr->jump_to = 0xFF;
        *wrapped = n <= p;
        return n;
    }
    if (t < NTRK && tr->loop_on) {
        int from = tr->loop_from % len, end = from + (tr->loop_span ? tr->loop_span : 1);
        n = p + 1;
        if (n >= len || n >= end || n <= from) {
            n = from;
            *wrapped = 1;
        }
        return n;
    }
    return loop_after(tpat(s, t), p, wrapped);
}

static void jump_set(seq_t *s, int t, int cv, int p)
{
    seq_trk_t *tr = &s->t[t];
    int len = loop_len(tpat(s, t)), from = loop_from(tpat(s, t)), n, beats = (len + 3) / 4;
    if (cv == SC_RANDOM_VAL) {                                /* any beat of the pattern, or one of the five moves */
        int r = (int)(rng_next(&tr->rng) % (uint32_t)(beats + 5));
        cv = r < beats ? (r < 4 ? r : r + 6) : r - beats + 4;
    }
    switch (cv) {
    case 0: case 1: case 2: case 3: n = from + cv * 4; break;
    case 4: n = p + 2; break;                                 /* one forward: skip the next */
    case 5: n = p - 1; break;                                 /* one back */
    case 6: n = (rng_next(&tr->rng) & 1u) ? p + 2 : p - 1; break;
    case 7: n = p; break;                                     /* stay */
    case 8: {                                                 /* align: where the bar says the track would be */
        int h = ts_halves(tpat(s, t));
        n = from + (int)(((s->bar_six + 1u) * 2u) / (uint32_t)h);
        break;
    }
    default: n = from + (cv - 6) * 4; break;                         /* 10..21: to 17, 21 .. 61 */
    }
    tr->jump_to = (uint8_t)(from + (((n - from) % len) + len) % len);
}

/* a sound recorded onto a kit step it was not on: none of the settings it had there before it was taken off (its own
 * hit settings, its own velocity: it plays as played, by the step's). A byte a lane, written whole */
static void kit_rec_fresh(seq_t *s, int t, int p, int sound)
{
    for (int k = 0; k < NLANE; k++) {
        lane_t *l = &s->P->lane[k];
        if (l->used && l->trk == t && l->pat == s->ppat[t] &&
            (l->param == LANE_HIT0 + (unsigned)(sound - 1) || l->param == LANE_VEL0 + (unsigned)(sound - 1)))
            l->val[p] = LOCK_NONE;
    }
}

/* ------------------------------------------------------------ a kit's hits --- */
/* Each sound of a kit plays by its own condition and tricks when it has hit settings of its own (a LANE_HIT0 lane);
 * the step's sounds without them play by the step's, rolled once for them all (as one hit: together). A sound's
 * ratchets, flam, pulse or hold and velocity trick run in s->krt; a jump moves the track, a bend bends the kit (the
 * first of the step's to play has them); ramps, random, glide and tonality do nothing on a kit */
typedef struct { uint8_t ok, pulse, hold, mul, vel, bend, jump, flam; } kit_g_t;   /* a hit's tricks: value + 1 */
static void kit_g_of(const uint8_t *act, int ok, kit_g_t *g)
{
    g->ok = (uint8_t)ok;
    g->pulse = act[SC_PULSE];
    g->hold = act[SC_HOLD];
    g->mul = act[SC_MULTIPLY];
    g->vel = act[SC_VELOCITY];
    g->bend = act[SC_BEND];
    g->jump = act[SC_JUMP];
    g->flam = act[SC_FLAM];
}
/* the track's kit lanes on its pattern: each sound's own velocity lane (vl, -1 none) and hit settings at step p (hs,
 * 0 none), found in one pass (lane_mask) */
static void kit_lanes(seq_t *s, int t, int p, int8_t *vl, const hit_t **hs)
{
    int i;
    for (i = 0; i < NDRUM; i++) {
        vl[i] = -1;
        if (hs)
            hs[i] = 0;
    }
    if (!lane_masks_ok)
        lane_masks_make(s);
    for (i = lane_next(t, 0); i >= 0; i = lane_next(t, i + 1)) {
        const lane_t *l = &s->P->lane[i];
        if (!l->used || l->trk != t || l->pat != s->ppat[t])
            continue;
        if (l->param >= LANE_VEL0 && l->param < LANE_VEL0 + NDRUM)
            vl[l->param - LANE_VEL0] = (int8_t)i;
        else if (hs && lane_is_hit(l->param) && l->val[p] < NHIT && !hit_plain(&s->P->hit[l->val[p]]))
            hs[l->param - LANE_HIT0] = &s->P->hit[l->val[p]];
    }
}
/* the hits of the sounds in m on step p, each with its tricks in krt (its ratchet krt.i: 0 the step's own) */
static void kit_emit(seq_t *s, int t, const step_t *st, int p, uint32_t L, uint32_t m, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    kit_rt_t *R = s->krt[t];
    int base = st->vel ? st->vel : 100, g = groove_vel(s, t, p, base), semi = step_tune(s->P->lane, t, s->ppat[t], p);
    int rv = -1, i, eu = -1, ec = 0;
    int32_t eq = 0;
    int8_t vl[NDRUM];
    uint32_t len0 = st->len ? len_of(L, st->len) : L / 100u * (tp->nlen > 100 ? 100u : tp->nlen);
    kit_lanes(s, t, p, vl, 0);
    for (; m; m &= m - 1u) {
        kit_rt_t *r;
        int v = g, own;
        uint32_t len_q8 = len0;
        i = __builtin_ctz(m);
        r = &R[i];
        if (tr->skip_pos == p && (tr->skip_kit >> i & 1u))
            continue;                 /* (live recording just sounded it) */
        if (r->velk) {
            int k = r->velk - 1;
            if (k == SC_RANDOM_VAL) {
                if (rv < 0)
                    rv = (int)mod9u(rng_next(&tr->rng));
                k = rv;
            }
            v = SC_VEL[k < 9 ? k : 8];
            if (!v) {                 /* velocity 0: a silent hit */
                if (!r->i)
                    r->svel = 0;
                continue;
            }
        }
        v = echo_vel(s, t, v);
        if (r->flam && !r->i) {       /* a flam's grace: a little over half, short */
            v = v * 11 / 20 > 0 ? v * 11 / 20 : 1;
            if (len_q8 > L / 32u * r->flam)
                len_q8 = L / 32u * r->flam;
        }
        if (r->kind == SC_HOLD && r->stall && r->sp == p)   /* (a gated sound rings over the steps it covers) */
            len_q8 = len_q8 > L * (r->stall + 1u) ? len_q8 : L * (r->stall + 1u);
        if (r->n > 1 && !r->flam && len_q8 > L / r->n)
            len_q8 = L / r->n;
        own = vl[i] >= 0 ? s->P->lane[vl[i]].val[p] : LOCK_NONE;
        if (own != LOCK_NONE)         /* its own velocity: the step's groove, tricks and echo scale it alike */
            v = v * own / base;
        if (!r->i && eu < 0)          /* the step's main hit, on a Euclid layer (G7 OVERLAY): its song cell */
            eu = gen_eu_layer_now(s, t, &eq, &ec);
        if (!r->i && eu > 0) {        /* a pulse of this sound on the cell sounds once, at the louder */
            if (!gen_eu_step_take(s, t, eq, 1, i))
                continue;             /* (Euclid sounded it already: this step came late) */
            own = r->velk ? 0 : gen_euclid_vel_at(s, t, ec, i + 1);   /* (a locked velocity stays) */
            if (own) {                /* through the same groove, echo and flam as the step's own */
                own = echo_vel(s, t, groove_vel_fixed(s, t, p, own));
                if (r->flam)
                    own = own * 11 / 20 > 0 ? own * 11 / 20 : 1;
                v = own > v ? own : v;
            }
        }
        v = v < 1 ? 1 : v > 127 ? 127 : v;
        if (!r->i)
            r->svel = (uint8_t)v;
        emit_drum(s, t, i, v, semi, TAG_STEP | (uint32_t)(r->i * 1024), len_q8, o);
    }
    tr->last_vel = (uint8_t)g;
}
static void kit_sub_next(seq_t *s, int t)   /* the track's next ratchet: the soonest of its sounds' */
{
    uint32_t m = s->ksub[t], e = NEVER;
    for (; m; m &= m - 1u)
        if (s->krt[t][__builtin_ctz(m)].sub < e)
            e = s->krt[t][__builtin_ctz(m)].sub;
    s->t[t].sub_to_next = e;
}
/* one hit's sounds m (the step's sounds without settings of their own, or one with its own) by its tricks g, when it
 * happens; the jump and the bend once a step (*jumped, *bent) */
static void kit_group(seq_t *s, int t, const step_t *st, int p, uint32_t L, uint32_t carry, uint32_t m,
                      const kit_g_t *g, int happens, int *jumped, int *bent, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    kit_rt_t *R = s->krt[t];
    uint32_t b;
    int n;
    if (!happens)
        return;
    if (g->jump && !*jumped) {        /* (a jump works on an empty or muted step, which happens without playing) */
        jump_set(s, t, g->jump - 1, p);
        *jumped = 1;
    }
    if (!m || tr->fill_on)
        return;
    if ((s->mute >> t & 1u) || punch_muted(s, t)) {
        if (o->ghost)
            for (b = m; b; b &= b - 1u)
                o->ghost(o->ctx, t, __builtin_ctz(b), st->vel ? st->vel : 100);
        return;
    }
    if (g->pulse || g->hold) {        /* the trick's step: it covers the next n steps (these sounds of them) */
        int kind = g->pulse ? SC_PULSE : SC_HOLD, cv = (g->pulse ? g->pulse : g->hold) - 1;
        n = cv == SC_RANDOM_VAL ? 1 + (int)mod9u(rng_next(&tr->rng)) : cv + 1;
        for (b = m; b; b &= b - 1u) {
            kit_rt_t *r = &R[__builtin_ctz(b)];
            r->stall = (uint8_t)n;
            r->kind = (uint8_t)kind;
            r->sp = (uint8_t)p;
        }
    }
    n = 1;
    if (g->mul) {
        int cv = g->mul - 1;
        n = cv == SC_RANDOM_VAL ? 1 + (int)mod9u(rng_next(&tr->rng)) : cv + 1;
    }
    for (b = m; b; b &= b - 1u) {
        kit_rt_t *r = &R[__builtin_ctz(b)];
        r->i = 0;
        r->n = (uint8_t)n;
        r->flam = 0;
        r->velk = g->vel;
        if (n > 1)
            r->sub = carry + L / (uint32_t)n;
    }
    if (n > 1)
        s->ksub[t] |= (uint16_t)m;
    else if (g->flam) {               /* the grace now, the sound's own hit a little later */
        int cv = g->flam - 1, gap = cv >= SC_RANDOM_VAL ? 1 + (int)mod9u(rng_next(&tr->rng)) : cv + 1;
        for (b = m; b; b &= b - 1u) {
            kit_rt_t *r = &R[__builtin_ctz(b)];
            r->flam = (uint8_t)gap;
            r->n = 2;
            r->sub = carry + L / 32u * (uint32_t)gap;
        }
        s->ksub[t] |= (uint16_t)m;
    }
    if (g->bend && !*bent) {
        bend_start(s, t, g->bend - 1, L);
        *bent = 1;
    }
    kit_emit(s, t, st, p, L, m, o);
}
/* a kit track's step: the sounds a pulse or hold of their own covers give way (a pulse plays them again), the others
 * play by their hits */
static void kit_step(seq_t *s, int t, const step_t *st, int p, uint32_t L, uint32_t carry, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    kit_rt_t *R = s->krt[t];
    const hit_t *hs[NDRUM];
    int8_t vl[NDRUM];
    kit_g_t gs, gi[NDRUM];
    uint8_t act[NSC];
    uint32_t mask = kit_mask(st), cov = 0, mine = 0, b;
    int i, trig_ok, lock_ok, ok2, lk2, jumped = 0, bent = 0, quiet, gen = gen_steps_off(s, t);   /* gen: a generator plays this
                                                  * track: its steps are superseded (no hits, ghosts or pulses; the jumps,
                                                  * the locks and the playhead go on), as in fire_step */
    for (i = 0; i < NDRUM; i++)
        if (R[i].stall) {
            R[i].stall--;
            cov |= 1u << i;
        }
    mask &= ~cov;
    s->ksub[t] = 0;
    kit_lanes(s, t, p, vl, hs);
    for (b = mask; b; b &= b - 1u)
        if (hs[__builtin_ctz(b)])
            mine |= 1u << __builtin_ctz(b);
    resolve_comps(s, t, st, &trig_ok, &lock_ok);   /* the step's own (an empty step's too: its jump) */
    kit_g_of(tr->act, trig_ok, &gs);
    for (b = mine; b; b &= b - 1u) {
        const hit_t *h = hs[i = __builtin_ctz(b)];
        resolve_set(s, t, h->comp, h->cval, h->comp2, h->cval2, act, &ok2, &lk2);
        kit_g_of(act, ok2, &gi[i]);
        lock_ok &= lk2;               /* (the locks are the step's: a hit's skip lock skips them) */
    }
    if (lock_ok)
        apply_locks(s, t, p, L, o);
    if (o->step)
        o->step(o->ctx, t, p);
    kit_group(s, t, st, p, L, carry, gen ? 0u : mask & ~mine, &gs, trig_ok && cond_plays(s, t, st->cond), &jumped, &bent, o);
    for (b = mine; b; b &= b - 1u) {
        i = __builtin_ctz(b);
        kit_group(s, t, st, p, L, carry, gen ? 0u : 1u << i, &gi[i], gi[i].ok && cond_plays(s, t, hs[i]->cond), &jumped, &bent, o);
    }
    tr->ramp_deg = 0;
    quiet = (s->mute >> t & 1u) || punch_muted(s, t) || tr->fill_on || gen;
    if (!quiet)                       /* the pulses: their sounds again, on this step */
        for (b = cov; b; b &= b - 1u) {
            kit_rt_t *r = &R[i = __builtin_ctz(b)];
            if (r->kind == SC_PULSE && r->svel)
                emit_drum(s, t, i, r->svel, step_tune(s->P->lane, t, s->ppat[t], r->sp), TAG_STEP,
                          L / 100u * (tpat(s, t)->nlen > 100 ? 100u : tpat(s, t)->nlen), o);
        }
    kit_sub_next(s, t);
}

uint32_t (*seq_clock)(void);
volatile uint32_t *seq_prof;                 /* the profiler (engine.c: eng_prof PR_SIX..): [0] six_tick, [1] fire_step, [2] fire_sub */
#define SQ_T(v) uint32_t v = seq_prof ? seq_clock() : 0
#define SQ_ADD(k, v) do { if (seq_prof) seq_prof[k] += seq_clock() - (v); } while (0)
#if SIG_BUILT
/* track t is track 5 while a signature bake (bk_p5) waits or records: its pattern in the scene is the copy's source (bake_hit
 * reads it; ui.c bake_target): live recording writes nothing into track 5 meanwhile (fix 2, fix 1 re-review I-A) */
#define BAKE_SRC(s, t) ((t) == MACH_SIG_TRK && (s)->bk_p5 && ((s)->bk_st == BK_ARMED || (s)->bk_st == BK_REC))
_Static_assert(BK_P5_REC % NPATT == 0 && NPATT < BK_P5_REC, "BK_P5_REC: a multiple of NPATT, above every pattern + 1");
#else
#define BAKE_SRC(s, t) 0
#endif
static void fire_step(seq_t *s, int t, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp;
    const step_t *st;
    uint32_t L, carry = tr->to_next < SEQ_DUE ? tr->to_next : 0, nL;
    int p, wrapped = 0, retrig = 1, happens = 0, plays, np, dummy, trig_ok = 1, lock_ok = 1, kind, cover = 0, rep = 0,
        lp, drum = t < NTRK && is_drum(s, t), rnd = rand_track(s, t);
    int32_t off, noff;
    if (!tr->started) {
        tr->started = 1;
        p = tr->start_at ? tr->start_at - 1 : loop_from(tpat(s, t));
        tr->eu_p0 = (uint8_t)(tr->start_at ? p : 0xFF);   /* Euclid's cell of the track's step 1 (G7) */
        tr->start_at = 0;
        tr->stall = 0;
    } else {
        p = next_pos(s, t, &wrapped, 1);
        if (wrapped) {
            tr->pass++;
            if (tr->loop_on && fx_on(s, t, PX_ECHO))
                tr->echo_gain = (uint16_t)(tr->echo_gain * ECHO_DECAY >> 8);
        }
    }
    if (tr->stall) {                  /* pulse / hold covers this step: the playhead goes on, in time */
        tr->stall--;
        cover = 1;
    }
    if (plp_is_euclid(gen_eff(s, t)))     /* a EUCLID layer: its REPLACE flag and cells current before the step decides (G7) */
        gen_eu_sync(s, t, gen_eff(s, t), o);
    tp = tpat(s, t);
    if (s->rec && s->playing && !s->count_in && s->rec_replace && t == s->rec_target &&
        !(s->rec_written[t][p >> 5] >> (p & 31) & 1u) && !BAKE_SRC(s, t)) {
        step_t *cl = &s->P->pat[t][s->ppat[t] % NPATT].st[p];   /* replace: what the playhead passes goes, but not what was just played */
        for (int j = 0; j < SN; j++)
            cl->note[j] = 0;
    }
    s->rec_written[t][p >> 5] &= ~(1u << (p & 31));
    if (cover && !drum) {             /* the step's own notes give way: a pulse plays the trick's step again, a hold
                                       * lets its note ring on */
        rep = tr->stall_kind == SC_PULSE;
        retrig = rep;
        lp = tr->stall_p;
        st = &tp->st[lp];
    } else {                          /* (a kit's pulses and holds are its sounds': kit_step) */
        lp = p;
        st = &tp->st[p];
    }
    if (tr->skip_pos != p)
        skip_clear(tr);
    tr->pos = (uint8_t)p;
    tr->grid_h = (uint8_t)ts_halves(tp);
    tr->grid_len = (uint8_t)loop_len(tp);
    tr->age = 0;
    L = seq_step_q8(s, t);
    tr->step_q8 = L;
    tr->ratchet = 0;
    tr->ratchets = 1;
    tr->flam_gap = 0;
    tr->sub_to_next = NEVER;
    if (drum) {
        SQ_T(qc);
        kit_step(s, t, st, p, L, carry, o);
        SQ_ADD(5, qc);
        goto next;
    }
    {
        SQ_T(qa);
        if (retrig)
            resolve_comps(s, t, st, &trig_ok, &lock_ok);
        SQ_ADD(3, qa);
    }
    {
        SQ_T(qb);
        if (retrig && lock_ok)
            apply_locks(s, t, lp, L, o);
        SQ_ADD(4, qb);
    }
    if (o->step)
        o->step(o->ctx, t, p);
    /* the step happens when its chance (or A:B) and its skip trigger say so: then its tricks run, the jump too
     * (a jump works on an empty or muted step, which happens without playing) */
    if (retrig && trig_ok)
        happens = cond_plays(s, t, st->cond);
    /* a random track plays its active slots (seq.h step_slot_on), any other its steps with notes; a running generator
     * silences them unless it is a EUCLID OVERLAY (gen_steps_off, F1: not gen_runs, which would silence the overlay's steps) */
    plays = happens && !(s->mute >> t & 1u) && !punch_muted(s, t) && !tr->fill_on &&
            (rnd ? step_slot_on(tp, cover ? lp : p) : !step_empty(st)) && !gen_steps_off(s, t);
    if (happens && !plays && !drum && t == brain_src(s) && !gen_steps_off(s, t) && !fol_keeps(s))
        brain_set_near_notes(s, st->note, SN);   /* (a FOLLOW track muted still sets the chords; steps a generator
                                                  * supersedes do not: its notes do, gen_tick_track) */
#if MOD_SONG && SONG_LIVE
    if (happens && !rep && !drum && t == brain_src(s) && !gen_steps_off(s, t) && fol_keeps(s) && !bas_baked(s, t)
#if SEQ_FUGUE
        && !gen_fg_baked(s, t)                       /* (a baked fugue voice: the hook too, fugue Task 6) */
#endif
        )
        fol_span_step(s, t, tp, p);              /* (a baked Bass: its harmony hook sets the chords, bas_harmony_baked) */              /* (a machine scene: the span's first note, muted too) */
#endif
    if (happens && !rep && tr->act[SC_JUMP])
        jump_set(s, t, tr->act[SC_JUMP] - 1, p);
    kind = tr->act[SC_PULSE] ? SC_PULSE : tr->act[SC_HOLD] ? SC_HOLD : 0;
    if (rnd) {
        tr->st_cover = (uint8_t)cover;   /* a pulse's covered steps repeat the note that fired */
        rand_begin(s, t);               /* the generator's step: the same for its ratchets */
    }
    if (plays) {
        if (kind && !rep) {           /* the trick's step: it covers the next n steps (a kit: its own sounds) */
            int cv = tr->act[kind] - 1, n = cv == SC_RANDOM_VAL ? 1 + (int)mod9u(rng_next(&tr->rng)) : cv + 1;
            tr->stall = (uint8_t)n;
            tr->stall_kind = (uint8_t)kind;
            tr->stall_p = (uint8_t)p;
        }
        if (tr->act[SC_MULTIPLY]) {
            int cv = tr->act[SC_MULTIPLY] - 1;
            tr->ratchets = (uint8_t)(cv == SC_RANDOM_VAL ? 1 + (int)mod9u(rng_next(&tr->rng)) : cv + 1);
            if (tr->ratchets > 1)
                tr->sub_to_next = carry + L / tr->ratchets;
        } else if (tr->act[SC_FLAM]) {        /* the grace now, the step's own hit a little later */
            int cv = tr->act[SC_FLAM] - 1;
            tr->flam_gap = (uint8_t)(cv >= SC_RANDOM_VAL ? 1 + (int)mod9u(rng_next(&tr->rng)) : cv + 1);
            tr->ratchets = 2;
            tr->sub_to_next = carry + L / 32u * tr->flam_gap;
        }
        if (tr->act[SC_RAMP_UP])
            tr->ramp_deg = (int16_t)ramp_degree(s, t, tr->act[SC_RAMP_UP] - 1, SC_RAMP_UP);
        else if (tr->act[SC_RAMP_DOWN])
            tr->ramp_deg = (int16_t)ramp_degree(s, t, tr->act[SC_RAMP_DOWN] - 1, SC_RAMP_DOWN);
        else if (tr->act[SC_RANDOM])
            tr->ramp_deg = (int16_t)ramp_degree(s, t, tr->act[SC_RANDOM] - 1, SC_RANDOM);
        else
            tr->ramp_deg = 0;
        if (tr->act[SC_BEND])
            bend_start(s, t, tr->act[SC_BEND] - 1, L);
        SQ_T(qc);
        if (t < NTRK)
            fire_notes(s, t, st, p, L, 0, o);
        else
            fire_aux(s, t, st, p, L, o);
        SQ_ADD(5, qc);
    } else {
        tr->ramp_deg = 0;
        if (happens && t < NTRK && o->ghost && !tr->fill_on && !step_empty(st) && !gen_steps_off(s, t) &&
            ((s->mute >> t & 1u) || punch_muted(s, t)))
            ghost_notes(s, t, st, o);
    }
next:
    if (rnd)
        rand_end(s, t);              /* the generator moves on even through a rest or a mute */
    skip_clear(tr);
    if (!tr->stall)
        tr->stall_kind = 0;
    /* the next step: its grid plus its offset, less this step's */
    off = tr->off_q8;
    {
        uint8_t save_j = tr->jump_to;
        np = next_pos(s, t, &dummy, 0);  /* a peek: undo what it may have changed */
        tr->jump_to = save_j;
    }
    noff = step_off(s, t, np, L);
    if (rnd && st_rand(tr->st_seed_rh, tr->st_step, ST_TIME) % 100u < (uint32_t)st_pct(pl_par_at(s, t, np, TP_AP1)))
        noff += (int32_t)(L / 100u) * (int32_t)(st_rand(tr->st_seed_rh, tr->st_step, ST_TIME2) % 51u);
    tr->off_q8 = noff;
    if (s->ext) {
        tr->to_next = NEVER;          /* the clock arms the next one */
        return;
    }
    nL = L;
    if ((int32_t)nL + noff - off < (int32_t)SEQ_DUE)
        nL = SEQ_DUE;
    else
        nL = (uint32_t)((int32_t)nL + noff - off);
    tr->to_next = carry + nL;
}

/* a ratchet hit */
static void fire_sub(seq_t *s, int t, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    const step_t *st = &tpat(s, t)->st[tr->pos];
    uint32_t carry = tr->sub_to_next < SEQ_DUE ? tr->sub_to_next : 0;
    if (t < NTRK && is_drum(s, t)) {  /* a kit: the sounds whose ratchet is due, each by its own count */
        uint32_t due = 0, m;
        for (m = s->ksub[t]; m; m &= m - 1u)
            if (s->krt[t][__builtin_ctz(m)].sub < SEQ_DUE) {
                due |= 1u << __builtin_ctz(m);
                s->krt[t][__builtin_ctz(m)].i++;
            }
        kit_emit(s, t, st, tr->pos, tr->step_q8, due, o);
        for (m = due; m; m &= m - 1u) {
            kit_rt_t *r = &s->krt[t][__builtin_ctz(m)];
            uint32_t c = r->sub < SEQ_DUE ? r->sub : 0;
            if (!r->flam && r->i + 1 < r->n)
                r->sub = c + tr->step_q8 / r->n;
            else
                s->ksub[t] &= (uint16_t)~(1u << __builtin_ctz(m));
        }
        kit_sub_next(s, t);
        return;
    }
    tr->ratchet++;
    if (t < NTRK && (tr->act[SC_MULTIPLY] || tr->flam_gap))
        fire_notes(s, t, st, tr->pos, tr->step_q8, tr->ratchet, o);
    tr->sub_to_next = !tr->flam_gap && tr->ratchet + 1 < tr->ratchets ? carry + tr->step_q8 / tr->ratchets : NEVER;
}

/* ----------------------------------------------------------- the fills --- */
/* a synth track's fill notes: every distinct note of its pattern, sorted (up to 16) */
static void fill_collect(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    int len = pat_len(tp), p, i, j, k;
    tr->nfill = 0;
    for (p = 0; p < len; p++)
        for (i = 0; i < SN; i++) {
            int n = tp->st[p].note[i];
            if (!n)
                continue;
            for (j = 0; j < tr->nfill && tr->fill_notes[j] < n; j++)
                ;
            if (j < tr->nfill && tr->fill_notes[j] == n)
                continue;
            if (tr->nfill >= 16)
                continue;
            for (k = tr->nfill; k > j; k--)
                tr->fill_notes[k] = tr->fill_notes[k - 1];
            tr->fill_notes[j] = (uint8_t)n;
            tr->nfill++;
        }
}

/* a drum fill's hit: the kit's sound (0 kick, 1 snare, 2 hat) */
static void fill_hit(seq_t *s, int t, int sound, int vel, const seq_sink_t *o)
{
    emit_drum(s, t, sound, vel, 0, TAG_FILL, six_q8(s) / 2u, o);
}

/* the punch fills on this sixteenth of the bar, for every track in a fill */
static void fire_fills(seq_t *s, const seq_sink_t *o)
{
    int t, b = s->bar16 & 15;
    for (t = 0; t < NTRK; t++) {
        seq_trk_t *tr = &s->t[t];
        uint32_t r;
        int note, vel;
        if (!tr->fill_on || (s->mute >> t & 1u) || punch_muted(s, t))
            continue;
        if (is_perc(s, t)) {
            if (fx_on(s, t, PX_BUILD)) {              /* snares: eighths, then sixteenths */
                if (b >= 8 || !(b & 1))
                    fill_hit(s, t, 1, echo_vel(s, t, b >= 8 ? 110 : 100), o);
            } else if (fx_on(s, t, PX_FLOOR)) {       /* a kick on the beats, hats in sixteenths */
                if (!(b & 3))
                    fill_hit(s, t, 0, echo_vel(s, t, 110), o);
                fill_hit(s, t, 2, echo_vel(s, t, 90), o);
            } else {
                r = rng_next(&tr->rng);
                if (r % 4u)
                    fill_hit(s, t, (int)(r >> 2 & 0xFFu) % 3, echo_vel(s, t, 70 + (int)(r >> 10) % 41), o);
            }
            continue;
        }
        if (!tr->nfill)
            continue;
        vel = FILL_VEL;
        if (fx_on(s, t, PX_BUILD)) {                  /* climbing */
            note = tr->fill_notes[tr->fill_i++ % tr->nfill];
        } else if (fx_on(s, t, PX_FLOOR)) {           /* low, high, next low, next high ... */
            int i = tr->fill_i++ % tr->nfill;
            note = (i & 1) ? tr->fill_notes[tr->nfill - 1 - i / 2] : tr->fill_notes[i / 2];
        } else {
            r = rng_next(&tr->rng);
            if (!(r % 4u))
                continue;
            note = tr->fill_notes[(r >> 2) % tr->nfill];
            vel = 70 + (int)(r >> 10) % 41;
        }
        note = brain_note(s, t, note);
        if (!brain_follows(s, t) || s->par[t][TP_BRAIN] < BM_HARMONY || !s->brain_chord)
            note = scale_snap(note, s->brain_key, s->brain_scale);   /* (a chord tone is no scale note) */
        if (fx_on(s, t, PX_OCTAVE))
            note -= 12;
        note = clamp_note(note);
        emit_note(s, t, note, echo_vel(s, t, vel), 0, TAG_FILL | (uint32_t)note, six_q8(s) / 2u, o);
    }
}

/* ---------------------------------------------------------- the players --- */
static void player_note_on(seq_t *s, int t, int note, int vel, int glide_ms, uint32_t tag, const seq_sink_t *o)
{
    if (o->note_on)
        o->note_on(o->ctx, t, note, vel, glide_ms, tag);
    midi_on(s, t, note, vel, o);
}

static void player_note_off(seq_t *s, int t, int note, uint32_t tag, const seq_sink_t *o)
{
    if (o->note_off)
        o->note_off(o->ctx, t, tag);
    midi_off(s, t, note, o);
}

static void sounding_add(player_t *pl, int note)
{
    if (pl->nsounding < 16)
        pl->sounding[pl->nsounding++] = (uint8_t)note;
}

static void sounding_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i;
    for (i = 0; i < pl->nsounding; i++)
        player_note_off(s, t, pl->sounding[i], TAG_PLAYER | pl->sounding[i], o);
    pl->nsounding = 0;
    pl->roll_to_next = NEVER;
    pl->nroll = 0;
    pl->maestro_root = 0;
}

static void arp_pan(seq_t *s, int t, int pan, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    if (pan == pl->pan_sent)
        return;
    pl->pan_sent = (int8_t)pan;
    if (o->pan)
        o->pan(o->ctx, t, pan);
}

/* a countdown a live key sets (seq_keys_live), from the sound's now: the sequencer's is live_lead later (one due
 * sooner than that: at once, the next time it looks) */
static uint32_t live_less(const seq_t *s, uint32_t v)
{
    if (v == NEVER || !s->live_lead)
        return v;
    return v > s->live_lead ? v - s->live_lead : 0;
}

static void arp_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    if (pl->arp_note) {
        player_note_off(s, t, pl->arp_note, TAG_ARP | pl->arp_note, o);
        pl->arp_note = 0;
    }
    pl->arp_to_off = NEVER;
}

static void arp_stop(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    arp_off(s, t, o);
    pl->arp_to_next = NEVER;
    pl->arp_i = 0;
    pl->arp_oct = 0;
    pl->arp_dir = 0;
    pl->arp_side = 0;
    pl->nheld = 0;
    pl->latched = 0;
    pl->nsq = 0;
    pl->sq_to_off = NEVER;
    arp_pan(s, t, 0, o);
}

static void held_add(player_t *pl, int note)
{
    int i;
    for (i = 0; i < pl->nheld; i++)
        if (pl->held[i] == note)
            return;
    if (pl->nheld < 16)
        pl->held[pl->nheld++] = (uint8_t)note;
}

static void held_remove(player_t *pl, int note)
{
    int i, j;
    for (i = 0; i < pl->nheld; i++)
        if (pl->held[i] == note) {
            for (j = i; j < pl->nheld - 1; j++)
                pl->held[j] = pl->held[j + 1];
            pl->nheld--;
            return;
        }
}

#if MOD_SONG && SONG_LIVE
/* the arp lead (song machine Task 12; spec S5): a machine scene's arp (tracks 1-4) follows the chords: with no key held and no
 * step's notes it arps the conductor's chord (the Chords' transition chord while one sounds), from a beat line (arp_lead_six),
 * an octave above the Chords' register plus the style's lead octave (arp_lead_notes), on the style's lead grid times the
 * scene's speed (arp_period) and in its per-beat cell (arp_fire), resting as the style's lead rests; silent while the live
 * family's lead role is none (Berlin); a scene bake records it (arp_bake). Review I4 */
static int arp_lead(const seq_t *s, int t) { return gen_mtrk(s, t) && gen_eff(s, t) == PL_ARP; }
static const style_t *arp_style(const seq_t *s)
{
    int c = s->P->mach.sc[s->scene].style;
    return &STYLE[c < NSTYLE ? c : 0];
}
/* the lead's role in the family playing (track 1's live Groove's; else the pinned one; else the style's) */
static __attribute__((noinline)) int arp_lead_role(const seq_t *s)
{
    const style_t *st = arp_style(s);
    int f = s->P->mach.sc[s->scene].fam ? s->P->mach.sc[s->scene].fam - 1 : -1, r;
    if (gen_eff(s, 0) == PL_GROOVE && s->gen[0].ready && s->gen[0].pl == PL_GROOVE)
        f = s->gen[0].grv.fam;
    r = f >= 0 && f < STY_NFAM ? st->fam[f].lead : STY_NONE;
    return r == STY_NONE ? st->ld.role : r;
}
/* the lead's chord, ascending in out (its count): the conductor's (the Chords' transition while one sounds), its lowest note the
 * lowest at or over the register line, an octave up (twice at most) while at or under the Chords' highest note as it sounds
 * (fix round 2's rule), the lead sound's own octave made up for, folded an octave down (up) where it would leave 0..127
 * (Task 16c fix 1, M5: not clamped into one pitch). The Chords' top is the voicing they strike for the chord in force:
 * struck, or, before they strike it, the one they will (arp_chd_top: Task 16c fix 1, F1; the voicing struck alone was not
 * there before their first strike, nor at a bar line their stab comes later in: the arp an octave low there) */
static uint32_t arp_tick_in(const seq_t *s, int rnd);
/* a voicing word's highest note as it sounds (tpo: the sound's octave made up for, chd_call's) */
static int arp_vw_top(uint32_t vw, int tpo)
{
    int top = 0;
    for (int i = 0; i < CHD_NV; i++)
        if ((int)(vw >> (8 * i) & 0xFFu) - 12 * tpo > top)
            top = (int)(vw >> (8 * i) & 0xFFu) - 12 * tpo;
    return top;
}
/* the Chords' (track k's) highest note, as it sounds, for the conductor's chord: their voicing of it when struck; not yet
 * (not compiled, the chord changed, a knob turned, another scene's caches: chd_call's chd_scene resets them on a scene's
 * entry, Task 16c fix 2), voiced here as chd_call will (a copy of their state through the same chd_scene, or of their
 * record: the same voice leading, the same bar's draws). A knob turned on a chord that still rings (rv, the chord the
 * same): the higher of what rings and what the next onset strikes (fix 2, m1) */
static __attribute__((noinline)) int arp_chd_top(const seq_t *s, int k)
{
    gen_chd_t v;
    const gen_rt_t *g = &s->gen[k];
    const gen_chd_t *c = &g->chd;
    uint32_t w = s->brain_chord, q = s->brain_q;
    int top = 0, tpo = 2 - (s->par[k][TP_OCT] > 4 ? 2 : s->par[k][TP_OCT]);
    int live = g->ready && g->pl == PL_CHORDS && c->ok == CHD_OK, here = live && c->scn == s->scene + 1u;
    int same = here && c->vw && (c->tr || (c->cc == w && c->cq == q));   /* (the chord in force, struck) */
    if (!w)
        return 0;
    if (same)
        top = arp_vw_top(c->vw, tpo);
    if (!same || (!c->tr && c->rv)) {
        int32_t rel = bas_rel(s, (s->step_tick - 1u) * GEN_TICKS + arp_tick_in(s, 1));
        if (live) {
            v = *c;
            chd_scene(s, &v);                        /* (as chd_call: another scene's caches go) */
        } else {
            chd_par(s, k, &v);
            chd_reset(&v);
        }
        chd_voice(&v, q ? sg_chord_word_at((int)(w & 0xFFu), (int)q - 1, s->brain_key % 12, s->brain_scale, v.cplx) : w,
                  rel >= 0 && v.tps ? (uint32_t)rel / v.tps >> 4 : 0u, k, tpo);
        if (arp_vw_top(v.vw, tpo) > top)
            top = arp_vw_top(v.vw, tpo);
    }
    return top;
}
/* (arp_lead_reg: that chord's word; B the register line: an octave over the Chords' OCTAVE as recorded (the track playing
 * them; none: track 3's record, C4 by default: C5), plus the style's lead octave; the record's, never the runtime (not
 * compiled yet in the scene's first bar: the 16b re-review), Chords played or not. The melodic lead's register too. top
 * non-null: the Chords' highest note as it sounds (arp_chd_top), 0 none; col non-null: the chord as the Chords colour it,
 * 0 no Chords) */
static __attribute__((noinline)) uint32_t arp_lead_reg(const seq_t *s, int t, int *B, int *top, uint32_t *col)
{
    uint32_t w = s->brain_chord;
    int kc = 2;
    if (col)
        *col = 0;
    if (top)
        *top = 0;
    for (int k = 0; k < MACH_NTRK; k++)
        if (gen_eff(s, k) == PL_CHORDS) {
            const gen_rt_t *g = &s->gen[k];
            kc = k;
            if (g->ready && g->pl == PL_CHORDS) {
                if (g->chd.tr && g->chd.tw)
                    w = g->chd.tw;
                if (col)                             /* (chd_call's colour: the conductor's quality at their complexity) */
                    *col = w != s->brain_chord || !s->brain_q ? w : sg_chord_word_at((int)(w & 0xFFu), s->brain_q - 1,
                                                                                    s->brain_key % 12, s->brain_scale, g->chd.cplx);
            }
            if (top)
                *top = arp_chd_top(s, k);
            break;
        }
    *B = 12 * ((int)gen_fd_get(s->P->gen.rec[kc], GK_CHORDS, GFCH_OCT) + 2 + arp_style(s)->ld.oct) +
         12 * (2 - (s->par[t][TP_OCT] > 4 ? 2 : s->par[t][TP_OCT]));
    return w;
}
static __attribute__((noinline)) int arp_lead_notes(const seq_t *s, int t, uint8_t *out)
{
    int n = 0, k, B, sh, top, so = 12 * ((s->par[t][TP_OCT] > 4 ? 2 : s->par[t][TP_OCT]) - 2);
    uint32_t w = arp_lead_reg(s, t, &B, &top, 0);
    for (k = 0; k < SN; k++)
        if (w >> (8 * k) & 0xFFu)
            out[n++] = (uint8_t)(w >> (8 * k) & 0xFFu);
    if (!n)
        return 0;
    sh = 12 * floor_div(B - out[0] + 11, 12);        /* (its lowest note in B .. B + 11) */
    for (k = 0; k < 2 && top && out[0] + sh + so <= top; k++)
        sh += 12;                                    /* (and over the Chords' highest note: fix round 2) */
    while (out[n - 1] + sh > 127 && out[0] + sh >= 12)
        sh -= 12;                                    /* (inside the notes: the chord's shape kept) */
    while (out[0] + sh < 0)
        sh += 12;
    for (k = 0; k < n; k++)
        out[k] = (uint8_t)clamp_note(out[k] + sh);
    return n;
}
/* the lead's note slot arp_i in its style's per-beat cell (1-5-8-5, 1-3-5-8, 8-5-3-5) over the chord list[n] (its lowest the
 * root): the note; -1 a rest (the style's rest share); -2 no cell (the arp's own pattern) */
static int arp_lead_pick(const seq_t *s, int t, const uint8_t *list, int n, uint32_t i)
{
    static const uint8_t CELL[3][4] = {{1, 5, 8, 5}, {1, 3, 5, 8}, {8, 5, 3, 5}};
    const sty_lead_t *ld = &arp_style(s)->ld;
    int npb = ld->grid == SLG_8TH ? 2 : ld->grid == SLG_TRIPLET ? 3 : 4, d, k;
    if (ld->rest && (int)(gh3((uint32_t)t, s->step_tick, i) % 100u) < ld->rest)
        return -1;
    if (!ld->cell || ld->cell > 3)
        return -2;
    d = CELL[ld->cell - 1][(int)(i % (uint32_t)npb) * 4 / npb];
    if (d == 8)
        return list[0] + 12;
    if (d == 3)
        return list[n > 1 ? 1 : 0];
    if (d == 5) {
        for (k = 1; k < n; k++)
            if ((list[k] - list[0]) % 12 == 7)
                return list[k];
        return list[n > 2 ? 2 : n - 1];
    }
    return list[0];
}
/* an arp lead's note into the scene bake: bake_note's, at the arp's own tick (the sixteenth playing, the tick into it, set on
 * the track's cursor for the call); 1: the bake's tail (the note stays silent: step 1 of the pattern landing plays it) */
/* the ticks (24 a sixteenth) the arp's time is into the sixteenth playing: rounded down, or (rnd) to the nearest */
static uint32_t arp_tick_in(const seq_t *s, int rnd)
{
    uint32_t six = six_q8(s), into = s->six_to_next < six ? six - s->six_to_next : 0, tq = six / GEN_TICKS ? six / GEN_TICKS : 1u;
    return (into + (rnd ? tq / 2u : 0u)) / tq;
}
static __attribute__((noinline)) int arp_bake(seq_t *s, int t, int note, int vel, uint32_t len)
{
    uint32_t ss = s->gt[t].s, k = arp_tick_in(s, 0);
    uint8_t sk = s->gt[t].k;
    int tail;
    s->gt[t].s = s->step_tick - 1u;
    s->gt[t].k = (uint8_t)(k < GEN_TICKS ? k : GEN_TICKS - 1u);
    tail = bake_tail(s, t);
    if (!tail)
        bake_note(s, t, TAG_ARP | (uint32_t)note, note, vel, len);
    s->gt[t].s = ss;
    s->gt[t].k = sk;
    return tail;
}
/* ---- the melodic lead (song machine Task 16b; spec S17): an arp lead whose role (arp_lead_role) is MOTIF, RIFF or 303 plays
 * sg_lead_bar's bar instead of arping the chord. Its clock is the arp's, a player step (a sixteenth times the scene's speed);
 * each step looks its note up by its place from the scene's line (bas_rel), so a scene replays the same from its start. The
 * bar is built once (mel_build: the phrase's seed in its section, sg_phrase_seed, so a section draws a new motif; track 1's
 * phrase and sections, as the Bass's), and again when the conductor's chord changes inside it (its strong steps snap to the
 * new chord); the conductor's hook has run for the sixteenth (gens_boundary), so a bar's first note hears the bar's chord.
 * Register (review ruling 3, key-independent): MOTIF and RIFF from the lowest scale tone at or over arp_lead_reg's line (an
 * octave over the Chords' OCTAVE plus the style's lead octave: C5 at OCTAVE 4), the 303 two octaves under it (C3); not pushed
 * by the voicing's top as the arp is (that top moves with the voice leading: the motif would move an octave phrase to
 * phrase). The Chords' colour of the chord (arp_lead_reg's col) sounds with it: no lead note a semitone against either
 * (sg_lead_bar). A slide (303, on the Acid engine) glides from the note before, which lets go after the new one starts; a
 * rest lets the note before ring to its own end. A switch to an arp family (S16's excursions) ends the melody and starts the
 * arp on the next beat line. A scene bake records it (arp_bake) */
#define MEL_OK 0x4Du
#define MEL_SALT 9                    /* sg_rng's salt of a bar's entropy draws */
#define MEL_GLIDE 60                  /* ms: a slide's glide, on the Acid engine only (it slides on any glide) */
static int mel_role(int r) { return r == SLR_MOTIF || r == SLR_RIFF || r == SLR_303; }
static uint32_t arp_period(const seq_t *s, int t);
/* the player's bar `bar` (its first step at song position at, ticks a step tps) on chord word w */
static __attribute__((noinline)) void mel_build(seq_t *s, int t, uint32_t bar, uint32_t at, uint32_t tps, uint32_t w, int role)
{
    gen_mel_t *v = &s->gen[t].mel;
    const style_t *st = arp_style(s);
    const mach_sc_t *c = &s->P->mach.sc[s->scene];
    sg_lead_par_t p;
    sg_ev_t ev[SG_NEV];
    int B, i, n, nr, plen = bas_plen(s, GRV_PROG_BARS), x = mach_t1_speed(c);
    uint32_t tx, ta, ph, col;
    int32_t rel = bas_rel(s, at);
    (void)arp_lead_reg(s, t, &B, 0, &col);           /* (its line, not pushed over the voicing's top: that moves with the voice
                                                      * leading, and the motif would move an octave phrase to phrase) */
    p.sound = 0;
    for (i = 0; i < 4; i++)                          /* (the Chords' colour: a semitone against it is avoided too) */
        if (col >> (8 * i) & 0xFFu)
            p.sound |= (uint16_t)(1u << (col >> (8 * i) & 0xFFu) % 12u);
    p.role = (uint8_t)role;
    p.grid = st->ld.grid;
    p.density = st->ld.density;
    p.rest = st->ld.rest;
    p.bars = st->ld.bars;
    p.key = (uint8_t)(s->brain_key % 12);
    p.scale = s->brain_scale;
    p.low = (uint8_t)(B < 0 ? 0 : B > 120 ? 120 : B);
    p.entropy = c->trk[t].entropy;
    p.bar = (uint8_t)(bar % (uint32_t)plen);
    p.plen = (uint8_t)plen;
    p.next = (uint8_t)(chd_next(s, t, at + 13u * tps, &nr, &tx, &ta) ? nr % 12 + 1 : 0);
    p.chord = w;
    p.vary = sg_rng(c->trk[t].seed, bar, MEL_SALT);
    ph = (uint32_t)(rel > 0 ? rel : 0) / (16u * GEN_TICKS * 4u / (uint32_t)mach_speed_q2(x < 1 ? 1 : x > 3 ? 3 : x)) /
         (uint32_t)plen;                             /* (the phrase in track 1's bars: the sections' and the drums') */
    n = sg_lead_bar(sg_phrase_seed(c->trk[t].seed, c->trk[0].seed, c->trk[0].entropy > 100 ? 100 : c->trk[0].entropy, ph),
                    &p, ev);
    for (i = 0; i < 16; i++)
        v->note[i] = 0;
    for (i = 0; i < n; i++) {
        int gap = (i + 1 < n ? ev[i + 1].step : 16) - ev[i].step;
        v->note[ev[i].step] = ev[i].note;
        v->vel[ev[i].step] = ev[i].vel;
        v->len[ev[i].step] = (uint8_t)(ev[i].len16 > gap ? 128 | gap : ev[i].len16);   /* (a tie: to the next, sliding) */
    }
    v->bar = bar + 1u;
    v->cw = w;
    v->scn = (uint8_t)(s->scene + 1u);
}
/* a player step of the melodic lead (arp_fire's, its period one step) */
static __attribute__((noinline)) void mel_fire(seq_t *s, int t, int role, uint32_t carry, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    gen_mel_t *v = &s->gen[t].mel;
    gen_rt_t *g = &s->gen[t];
    uint32_t P = arp_period(s, t), pos, tps, p, w, gate;
    int x = gen_mtrk(s, t)->speed, B, st, note, len, old = pl->arp_note;
    int32_t rel;
    pl->arp_to_next = live_less(s, carry + P);
    tps = GEN_TICKS * 4u / (uint32_t)mach_speed_q2(x < 1 ? 1 : x > 3 ? 3 : x);
    pos = (s->step_tick - 1u) * GEN_TICKS + arp_tick_in(s, 1);
    w = arp_lead_reg(s, t, &B, 0, 0);
    rel = bas_rel(s, pos);
    if (!w) {                                        /* (no chord: silent, from a step line again with one) */
        arp_off(s, t, o);
        pl->arp_to_next = NEVER;
        return;
    }
    if (rel < 0)
        return;
    if (g->pl || v->ok != MEL_OK) {                  /* (the words: this lead's now; another engine's left first, its notes
                                                      * and its own release, as gen_sync does at a player change) */
        gen_release(s, t, o);
        g->pl = 0;
        g->ready = 0;
        v->ok = MEL_OK;
        v->bar = 0;
        v->slide = 0;
    }
    p = ((uint32_t)rel + tps / 2u) / tps;
    st = (int)(p & 15u);
    if (v->bar != (p >> 4) + 1u || v->scn != s->scene + 1u || v->cw != w)
        mel_build(s, t, p >> 4, pos - (uint32_t)st * tps, tps, w, role);
    if (!(note = v->note[st]))
        return;
    len = v->len[st];
    gate = (len & 128) ? (uint32_t)(len & 31) * P + P / 2u : (uint32_t)(len & 31) * P - P / 10u;
    if (s->bk_st == BK_REC && t == s->bk_trk && arp_bake(s, t, note, v->vel[st], gate))
        return;
    arp_pan(s, t, 0, o);
    if (v->slide && old && s->par[t][TP_ENGINE] == EG_ACID) {   /* (slid into, on the 303: the new note glides, then the old
                                                      * one lets go; another engine plays it as any note) */
        if (old != note) {
            player_note_on(s, t, note, v->vel[st], MEL_GLIDE, TAG_ARP | (uint32_t)note, o);
            player_note_off(s, t, old, TAG_ARP | (uint32_t)old, o);
        }
    } else {
        arp_off(s, t, o);
        player_note_on(s, t, note, v->vel[st], 0, TAG_ARP | (uint32_t)note, o);
    }
    v->slide = (uint8_t)(len >> 7);
    pl->arp_note = (uint8_t)note;
    pl->arp_to_off = live_less(s, carry + gate);
}
/* at a sixteenth's start (six_tick): an arp lead with nothing to play starts on a beat line while the conductor holds a chord */
static __attribute__((noinline)) void arp_lead_six(seq_t *s)
{
    for (int t = 0; t < MACH_NTRK; t++) {
        player_t *pl = &s->player[t];
        if (pl->arp_to_next == NEVER && !pl->nheld && !pl->nsq && s->brain_chord && !(s->step_tick & 3u) && arp_lead(s, t) &&
            arp_lead_role(s) != SLR_NONE) {
            pl->arp_i = 0;
            pl->arp_to_next = 0;
        }
    }
}
#endif
/* the arp's period in samples Q8 from P1 (the arp lead: the style's lead grid, an eighth, a sixteenth or an eighth triplet,
 * times the scene's speed) */
static uint32_t arp_period_sp(const seq_t *s, int t, int sp)
{
    (void)t;                          /* (a build without the song machine: the lead's track unused) */
    if (sp > NARPSPD - 1)
        sp = NARPSPD - 1;
#if MOD_SONG && SONG_LIVE
    if (arp_lead(s, t)) {             /* (a melodic lead's: a step, sg_lead_bar's grid) */
        int x = gen_mtrk(s, t)->speed, g = arp_style(s)->ld.grid;
        uint32_t six = six_q8(s);
        if (!s->player[t].nheld && !s->player[t].nsq && mel_role(arp_lead_role(s)))
            g = SLG_16TH;
        return (g == SLG_8TH ? 2u * six : g == SLG_TRIPLET ? six / 3u * 4u : six) * 4u /
               (uint32_t)mach_speed_q2(x < 1 ? 1 : x > 3 ? 3 : x);
    }
#endif
    return six_q8(s) / ARP_DEN[sp] * ARP_NUM[sp];
}
static uint32_t arp_period(const seq_t *s, int t) { return arp_period_sp(s, t, pl_par(s, t, TP_P1)); }

/* the playhead's place in the arps' grid cycle, Q8 samples (sm B5 fix 2, N2; fix 3): the sixteenth in progress is
 * step_tick - 1 (six_tick ends with step_tick++), plus the time into it (six_since: since its tick, under the internal
 * clock or an external one). Before the first tick, and while REC waits for its first key, the playhead is on step 1's
 * line. During a count-in, the count-in's own grid, counted back from the take's downbeat (a line of every speed): the
 * count-in's sixteenth in progress is countin_six - 1 of its bar, count_in bars still to go. The cycle is 192 sixteenths
 * (12 bars: 64's 4 bars times 3), so the dotted periods (3 and 1.5 sixteenths) keep their phase; every other period
 * divides 64 sixteenths, and so 192 */
#define ARP_CYC 192u
static uint32_t arp_pos(const seq_t *s)
{
    uint32_t six = six_q8(s), into, rem;
    into = s->six_cur && s->six_cur != six ? (uint32_t)((uint64_t)s->six_since * six / s->six_cur) : s->six_since;
    if (into >= six)                  /* (sm B5 fix 4, Q5: a sixteenth begun at another tempo is its own length, scaled to
                                       * today's: the lines inside it where they fall) */
        into = six - 1u;
    if (s->rec_wait)
        return 0;
    if (s->count_in) {
        if (!s->countin_six)
            into = 0;
        rem = (uint32_t)s->count_in * 16u - (s->countin_six ? s->countin_six - 1u : 0u);   /* (sixteenths to the downbeat) */
        return (ARP_CYC - rem % ARP_CYC) % ARP_CYC * six + into;
    }
    if (!s->step_tick)
        return 0;
    return (s->step_tick - 1u) % ARP_CYC * six + into;
}
/* a wait on the grid (Q8 samples of today's sixteenth) as samples (sm B5 fix 4, Q5): inside a sixteenth that began at
 * another tempo (its own length six_cur, the internal clock's: an external clock's is its estimate) the grid runs at that
 * length; past it, at today's */
static uint32_t arp_real(const seq_t *s, uint32_t w)
{
    uint32_t six = six_q8(s), into, left;
    if (!s->six_cur || s->six_cur == six || s->ext || s->count_in || s->rec_wait || !s->step_tick)
        return w;
    into = (uint32_t)((uint64_t)s->six_since * six / s->six_cur);
    left = into < six ? six - into : 0;                   /* (today's units to the sixteenth's end) */
    if (w <= left)
        return (uint32_t)((uint64_t)w * s->six_cur / six);
    return (s->six_cur > s->six_since ? s->six_cur - s->six_since : 0) + (w - left);
}
/* the grid distance r back from now as samples (arp_real's other way): inside the sixteenth in progress at its own length,
 * before it at today's */
static uint32_t arp_back(const seq_t *s, uint32_t r)
{
    uint32_t six = six_q8(s), into;
    if (!s->six_cur || s->six_cur == six || s->ext || s->count_in || s->rec_wait || !s->step_tick)
        return r;
    into = (uint32_t)((uint64_t)s->six_since * six / s->six_cur);
    if (r <= into)
        return (uint32_t)((uint64_t)r * s->six_cur / six);
    return s->six_since + (r - into);
}
/* THE arp's schedule (sm B5 fix 3: one rule for a SPEED change, arp_speed_locked, and a key's start, arp_align, and
 * since fix 4 every other change of the grid under a running arp, arp_resched; the
 * invariant of review/b5-fix3-findings.md): samples Q8 from now to its next note, which lands on a line of the speed now
 * in force (1: arp_pos's grid). Now only within an eighth of the period past a line (the playhead exactly on it too: 5),
 * and only if the arp has not played since that line (2, by arp_since: samples, so a jittering external clock or a tempo
 * change cannot fool it: 4); else the next line (2). A note fired r past its line has its successor on the line after
 * (arp_lag, arp_fire: 3). No two notes closer than the gap floor m (a near double only): a now that would be is the next
 * line, a line that would be the one after. Stopped: at once, as ever */
static uint32_t arp_sched(seq_t *s, int t, uint32_t P0)
{
    player_t *pl = &s->player[t];
    uint32_t P = arp_period(s, t), r, w, m;
    int same = P0 == P && pl->sp_note == pl_par(s, t, TP_P1);   /* (the grid moved under the same speed: a tempo, PLAY, the
                                       * count-in's end, a lock to the speed in force; and the last note was at it. P0 0: a
                                       * key's start) */
    pl->arp_lag = 0;
    if (!s->playing || !P)
        return 0;
    r = arp_pos(s) % P;               /* (since the line) */
    {                                 /* (the closest two notes may be: a quarter of the shorter period, and never more
                                       * than a twelfth of a sixteenth, the closest two different lines of any two speeds
                                       * can be, every period being a whole number of twelfths: only a near double is
                                       * refused; sm B5 fix 4, Q2. In samples of the sixteenth in progress, as arp_since:
                                       * its own length when it began at another tempo) */
        uint32_t six = six_q8(s), sx = s->six_cur && s->six_cur != six && !s->ext && !s->count_in && !s->rec_wait && s->step_tick
                                       ? s->six_cur : six;   /* (arp_real's case) */
        m = (uint32_t)((uint64_t)(P0 && P0 < P ? P0 : P) / 4u * sx / six);
        if (m > sx / 12u)
            m = sx / 12u;
        if (same)                     /* (sm B5 fix 5, S1 S2: the same speed's lines are P apart, so a note under P/2
                                       * before the one now due was that line's (fired early: a lagging external estimate,
                                       * a free arp's phase at PLAY): not again. The twelfth holds between two speeds'
                                       * lines) */
        {                             /* (half the real period: by the last sixteenth as it took, after a tempo change
                                       * the line before is the old period back; a lagging external estimate's real
                                       * sixteenth longer than it) */
            uint32_t ms = s->six_meas && s->six_meas != NEVER ? s->six_meas : sx;
            if (ms < six / 16u)       /* (sm B5 fix 6: the tempo's range, 20-300 BPM, is 15x: a drop at most that) */
                ms = six / 16u;
            if (ms > 2u * six)
                ms = 2u * six;
            m = (uint32_t)((uint64_t)(s->arp_play && P / 2u > six / 2u ? six / 2u : P / 2u) * ms / six);   /* (PLAY:
                                       * at most half a sixteenth, a flam's distance from the free arp's last note; its
                                       * downbeat an eighth after that note plays. sm B5 fix 6) */
        }
    }
    if (r < P / 8u && pl->arp_since > arp_back(s, r) + SEQ_DUE && (m <= SEQ_DUE || pl->arp_since >= m - SEQ_DUE)) {   /* (SEQ_DUE: a note and the tick of its
                                                      * line each come up to that early, carried: the same line) */
        pl->arp_lag = r;
        return 0;
    }
    w = P - r;
    while (pl->arp_since < m && pl->arp_since + arp_real(s, w) + SEQ_DUE < m)   /* (SEQ_DUE: a gap of exactly m, rounded;
                                                      * the wait in samples, as arp_since) */
        w += P;
    return arp_real(s, w);
}
/* the grid changed under a running arp (sm B5 fix 4): a SPEED lock or the knob, a tempo (six_tick), PLAY (do_start), the
 * count-in's end. Its next note is arp_sched's, the pending one replaced (P0: the period before, 0 the same). Not an arp
 * lead's (Q6): its clock is its style's and the scene's (mel_fire's own, arp_lead_six), which no SPEED or grid edit moves */
static void arp_resched(seq_t *s, int t, uint32_t P0)
{
    player_t *pl = &s->player[t];
    pl->sp_seen = (uint8_t)pl_par(s, t, TP_P1);
    if (t >= NTRK || !s->playing || gen_eff(s, t) != PL_ARP || pl->arp_to_next == NEVER)
        return;
#if MOD_SONG && SONG_LIVE
    if (arp_lead(s, t))
        return;
#endif
    pl->arp_to_next = arp_sched(s, t, P0 ? P0 : arp_period(s, t));
}
/* the external clock's tempo estimate moved (sm B5 fix 5, S1): a running arp's countdown, counted at the old estimate,
 * scaled to the new, so it does not run early (a drop) or late (a rise) while the next tick's reschedule waits */
static void arps_scale(seq_t *s, uint32_t was, uint32_t six)
{
    if (!was || was == six)
        return;
    for (int t = 0; t < NTRK; t++) {
        player_t *pl = &s->player[t];
        if (pl->arp_to_next == NEVER || gen_eff(s, t) != PL_ARP)
            continue;
#if MOD_SONG && SONG_LIVE
        if (arp_lead(s, t))
            continue;
#endif
        pl->arp_to_next = (uint32_t)((uint64_t)pl->arp_to_next * six / was);
    }
}
static void arps_resched(seq_t *s)
{
    for (int t = 0; t < NTRK; t++)
        arp_resched(s, t, 0);
}
/* a SPEED lock changed on a playing arp (apply_locks after its passes, locks_tick; sm B5 fix 1, M3; old: the plk byte
 * before, its period P0) */
static void arp_speed_locked(seq_t *s, int t, int old)
{
    if (t < NTRK)
        arp_resched(s, t, arp_period_sp(s, t, old ? old - 1 : s->par[t][TP_P1]));
}
/* a key starts the arp: its first note, arp_sched's (stopped: at once) */
static uint32_t arp_align(seq_t *s, int t) { return arp_sched(s, t, 0); }

/* the arp's base cycle: position k of the pattern's order over `total` notes (up, down, the two up-downs, as
 * played) */
static int arp_base(int pat, int k, int total)
{
    switch (pat) {
    case 1: return total - 1 - k;                                  /* down */
    case 2: return k < total ? k : 2 * total - 2 - k;              /* up-down 1: the ends once */
    case 3: return k < total ? k : 2 * total - 1 - k;              /* up-down 2: the ends repeated */
    default: return k;                                             /* up, as played */
    }
}

static int arp_cycle(int pat, int total)
{
    if (pat == 2)
        return total <= 1 ? 1 : 2 * total - 2;
    if (pat == 3)
        return 2 * total;
    return total;
}

/* the styles (TP_AP2, "a pattern within a pattern"): where in the base cycle the j-th note comes from.
 *   A: 1 2 1 3 1 4 ..  (the first note between every other)
 *   B: 1 3 2 4 3 5 ..  (pairs a third apart, climbing)
 *   C: 1 1 2 2 3 3 ..  (each note twice)
 *   D: 1 3 5 .. 2 4 6  (every other, then the ones skipped)
 *   E: 2 1 4 3 6 5 ..  (pairs reversed) */
static int arp_style_pos(int style, uint32_t j, int cyc)
{
    int k = (int)(j % (uint32_t)cyc), h;
    if (cyc <= 1)
        return 0;
    switch (style) {
    case 1: return (j & 1u) ? 1 + (int)((j >> 1) % (uint32_t)(cyc - 1)) : 0;
    case 2: return (int)(((j >> 1) + (j & 1u) * 2u) % (uint32_t)cyc);
    case 3: return (int)((j >> 1) % (uint32_t)cyc);
    case 4:
        h = (cyc + 1) / 2;
        return k < h ? 2 * k : 2 * (k - h) + 1;
    case 5: return (k ^ 1) < cyc ? k ^ 1 : k;
    default: return k;
    }
}

static void arp_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t P = arp_period(s, t), carry = pl->arp_to_next < SEQ_DUE ? pl->arp_to_next : 0, gate, lag = pl->arp_lag;
    uint8_t list[16 + SN];
    int n = 0, i, j, oct = pl_par(s, t, TP_P3), range, pat = pl_par(s, t, TP_P2), idx, note, total, cyc, style,
        len = pl_par(s, t, TP_AP1), glide = pl_par(s, t, TP_AP3), stereo = pl_par(s, t, TP_AP4);
#if MOD_SONG && SONG_LIVE
    int role;
    if (!pl->nheld && !pl->nsq && arp_lead(s, t)) {
        if (mel_role(role = arp_lead_role(s))) {
            mel_fire(s, t, role, carry, o);          /* (the melodic lead: no key held, no step's notes) */
            return;
        }
        if (s->gen[t].mel.ok == MEL_OK && !s->gen[t].pl) {   /* (the melody just ended: S16's family excursion to an arp
                                                      * family; the arp starts on the next beat line, arp_lead_six. The other
                                                      * way the melody needs no phasing: the arp's lines, an eighth's, a
                                                      * sixteenth's, a beat's, are its step lines; no style's lead grid is a
                                                      * triplet, t_lead_switch) */
            s->gen[t].mel.ok = 0;
            arp_off(s, t, o);
            pl->arp_to_next = NEVER;
            return;
        }
    }
#endif
    arp_off(s, t, o);
    for (i = 0; i < pl->nheld; i++)   /* the keys through the brain, then the step's notes (through it already) */
        list[n++] = (uint8_t)clamp_note(brain_note(s, t, pl->held[i]));
    for (i = 0; i < pl->nsq; i++) {
        for (j = 0; j < n && list[j] != pl->sq[i]; j++)
            ;
        if (j == n)
            list[n++] = pl->sq[i];
    }
#if MOD_SONG && SONG_LIVE
    int lead = 0;
    if (!n && arp_lead(s, t) && arp_lead_role(s) != SLR_NONE)   /* the arp lead: the chord is its held set */
        lead = n = arp_lead_notes(s, t, list);
#endif
    if (!n) {
        pl->arp_to_next = NEVER;
        return;
    }
#if MOD_SONG && SONG_LIVE
    if (lead) {                       /* (the style's cell, its rests) */
        int c = arp_lead_pick(s, t, list, n, pl->arp_i);
        if (c == -1) {
            pl->arp_i++;
            pl->arp_to_next = live_less(s, carry + P);
            return;
        }
        if (c >= 0) {                 /* (one note: the pattern below plays it, arp_i moves on there) */
            list[0] = (uint8_t)clamp_note(c);
            n = 1;
            oct = 1;
            pat = 0;
        }
    }
#endif
    range = oct < 1 ? 1 : oct > 4 ? 4 : oct;
    if (pat != 4)                     /* sorted, unless as played */
        for (i = 1; i < n; i++) {
            uint8_t v = list[i];
            for (j = i; j > 0 && list[j - 1] > v; j--)
                list[j] = list[j - 1];
            list[j] = v;
        }
    total = n * range;
    style = pl_par(s, t, TP_AP2);
    style = style > 5 ? 0 : style;
    if (pat == 5)                     /* random: the style has nothing to reorder */
        idx = (int)(rng_next(&s->rng) % (uint32_t)total);
    else {
        cyc = arp_cycle(pat, total);
        idx = arp_base(pat, arp_style_pos(style, pl->arp_i, cyc), total);
        pl->arp_i++;
    }
    note = clamp_note(list[idx % n] + 12 * (idx / n));
    if (stereo) {                     /* ping-pong: narrow +-20, wide +-60 */
        arp_pan(s, t, (pl->arp_side ? -1 : 1) * (stereo >= 2 ? 60 : 20), o);
        pl->arp_side ^= 1;
    } else
        arp_pan(s, t, 0, o);
    gate = len >= 2 ? P / 10u * 9u : len == 1 ? P / 2u : P / 4u;   /* long 90 %, medium 50 %, short 25 % */
    pl->arp_lag = 0;
    pl->arp_since = 0;                /* (a note: arp_sched's "played since") */
    pl->sp_note = (uint8_t)pl_par(s, t, TP_P1);
#if MOD_SONG && SONG_LIVE
    if (s->bk_st == BK_REC && t == s->bk_trk && arp_bake(s, t, note, pl->arp_vel ? pl->arp_vel : 100, gate)) {
        pl->arp_to_next = live_less(s, carry + arp_real(s, P - lag));   /* (the bake's tail: silent, as a generator's) */
        return;
    }
#endif
    player_note_on(s, t, note, pl->arp_vel ? pl->arp_vel : 100, glide >= 2 ? 120 : glide == 1 ? 30 : 0,
                   TAG_ARP | (uint32_t)note, o);
    pl->arp_note = (uint8_t)note;
    pl->arp_to_off = live_less(s, carry + gate);
    pl->arp_to_next = live_less(s, carry + arp_real(s, P - lag));   /* (lag: a now past its line, arp_sched: the successor on
                                                      * the next; arp_real: in a sixteenth begun at another tempo, at its
                                                      * length) */
}

/* the maestro: the chord moved so its lowest note is the key, in musical order (or reversed, or alternating,
 * or a random direction per strum), rolled: roll 63 = a note per sequencer step of the track, 0 = at once */
/* the remembered chord on KEY: its lowest note moved to the key and the rest by as many of the conductor's scale steps
 * (the harmonic field: a C triad gives C Dm Em F G Am Bdim on the C major keys; a note of it outside the scale keeps
 * its offset, so a learned C7 gives each degree's chord with a flat seventh); a key outside the scale, or the
 * chromatic scale: the chord as learned, moved in parallel. Returns the notes written to out (n) */
static int chord_at(const seq_t *s, const uint8_t *ch, int n, int key, uint8_t *out)
{
    int sc = s->brain_scale < NBS ? s->brain_scale : BS_MAJOR, k = s->brain_key % 12, lo = 128, i;
    uint16_t mask = scale_mask(sc);
    for (i = 0; i < n; i++)
        if (ch[i] < lo)
            lo = ch[i];
    if (sc != BS_CHROMATIC && in_scale(key, k, mask) && in_scale(lo, k, mask)) {
        int steps = note_to_deg(key, k, mask) - note_to_deg(lo, k, mask);
        for (i = 0; i < n; i++) {
            int d = note_to_deg(ch[i], k, mask);
            out[i] = (uint8_t)clamp_note(deg_to_note(d + steps, k, mask) + ch[i] - deg_to_note(d, k, mask));
        }
    } else
        for (i = 0; i < n; i++)
            out[i] = (uint8_t)clamp_note(ch[i] - lo + key);
    return n;
}
static void maestro_play(seq_t *s, int t, int key, int vel, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int n = pl->nchord, i, j, pat = pl_par(s, t, TP_P2), roll = pl_par(s, t, TP_P1), down;
    uint8_t list[SN * 2], at[SN * 2];
    sounding_off(s, t, o);
    if (!n)
        return;
    chord_at(s, pl->chord, n, key, at);
    for (i = 0; i < n; i++) {         /* the chord on the key (chord_at), sorted up */
        uint8_t v = at[i];
        for (j = i; j > 0 && list[j - 1] > v; j--)
            list[j] = list[j - 1];
        list[j] = v;
    }
    down = pat == 1 || (pat == 2 && !(pl->arp_dir ^= 1)) || (pat == 3 && (rng_next(&s->rng) & 1u));   /* up-down: up first */
    if (down)
        for (i = 0; i < n / 2; i++) {
            uint8_t v = list[i];
            list[i] = list[n - 1 - i];
            list[n - 1 - i] = v;
        }
    for (i = 0; i < n; i++)
        pl->roll[i] = list[i];
    pl->nroll = (uint8_t)n;
    pl->roll_i = 0;
    pl->roll_vel = (uint8_t)vel;
    pl->maestro_root = (uint8_t)key;
    if (!roll) {
        for (i = 0; i < n; i++) {
            player_note_on(s, t, list[i], vel, 0, TAG_PLAYER | list[i], o);
            sounding_add(pl, list[i]);
        }
        pl->nroll = 0;
        pl->roll_to_next = NEVER;
    } else
        pl->roll_to_next = 0;         /* the first note now, the rest spaced by the roll */
}

/* strum: keys held together become its chord (the lowest eight, from the bottom) and sound as held: the strum
 * the first key started stops, the held keys play */
static void strum_learn(seq_t *s, int t, int raw, int vel, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int n = 0, note;
    sounding_off(s, t, o);
    for (note = 0; note < 128 && n < SN * 2; note++)
        if (pl->phys[note >> 5] >> (note & 31) & 1u)
            pl->chord[n++] = (uint8_t)note;
    pl->nchord = (uint8_t)n;
    for (int i = 0; i < n; i++) {
        int sh = raw ? pl->chord[i] : clamp_note(brain_note(s, t, pl->chord[i]));
        player_note_on(s, t, sh, vel, 0, TAG_PLAYER | (uint32_t)sh, o);
        sounding_add(pl, sh);
    }
    pl->maestro_root = pl->chord[0];
}

static void roll_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t carry = pl->roll_to_next < SEQ_DUE ? pl->roll_to_next : 0;
    int roll = pl_par(s, t, TP_P1), note;
    if (roll > 63)
        roll = 63;
    if (pl->roll_i >= pl->nroll) {
        pl->roll_to_next = NEVER;
        pl->nroll = 0;
        return;
    }
    note = pl->roll[pl->roll_i++];
    player_note_on(s, t, note, pl->roll_vel, 0, TAG_PLAYER | (uint32_t)note, o);
    sounding_add(pl, note);
    if (pl->roll_i >= pl->nroll) {
        pl->roll_to_next = NEVER;
        pl->nroll = 0;
    } else                            /* roll / 63 of the track's step between the notes */
        pl->roll_to_next = live_less(s, carry + seq_step_q8(s, t) / 63u * (uint32_t)roll);
}

/* a step on an arp track: its notes join the keys held, for the step's length (the next step's replace them) */
static void step_arp(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8)
{
    player_t *pl = &s->player[t];
    int i;
    for (i = 0; i < n && i < SN; i++)
        pl->sq[i] = nt[i];
    pl->nsq = (uint8_t)i;
    pl->sq_to_off = len_q8 < SEQ_DUE ? SEQ_DUE : len_q8;
    if (!pl->nheld)
        pl->arp_vel = (uint8_t)vel;
    if (pl->arp_to_next == NEVER) {   /* the arp starts on the step */
        pl->arp_i = 0;
        pl->arp_to_next = 0;
    }
}

static void step_arp_end(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    pl->nsq = 0;
    pl->sq_to_off = NEVER;
    if (!pl->nheld) {
        arp_off(s, t, o);
        pl->arp_to_next = NEVER;
        pl->arp_i = 0;
    }
}

/* a step on a strum track: its chord strummed (one note: the strum's chord from it, as a key plays it), in the
 * strum's direction, rolled by its roll; every note ends with the step's length */
static void step_strum(seq_t *s, int t, const uint8_t *nt, int n, int vel, uint32_t len_q8, uint32_t tag,
                       const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i, j, m = 0, pat = pl_par(s, t, TP_P2), roll = pl_par(s, t, TP_P1), down;
    uint8_t list[SN * 2];
    if (n == 1 && pl->nchord)                     /* a step's one note: the chord on it (chord_at) */
        m = chord_at(s, pl->chord, pl->nchord, nt[0], list);
    else
        for (i = 0; i < n && m < SN * 2; i++)
            list[m++] = nt[i];
    for (i = 1; i < m; i++) {         /* sorted up */
        uint8_t v = list[i];
        for (j = i; j > 0 && list[j - 1] > v; j--)
            list[j] = list[j - 1];
        list[j] = v;
    }
    down = pat == 1 || (pat == 2 && !(pl->arp_dir ^= 1)) || (pat == 3 && (rng_next(&s->rng) & 1u));
    if (down)
        for (i = 0; i < m / 2; i++) {
            uint8_t v = list[i];
            list[i] = list[m - 1 - i];
            list[m - 1 - i] = v;
        }
    if (roll <= 0) {
        for (i = 0; i < m; i++)
            emit_note(s, t, list[i], vel, 0, tag + (uint32_t)i, len_q8, o);
        pl->nsroll = 0;
        pl->sroll_to_next = NEVER;
        return;
    }
    for (i = 0; i < m; i++)
        pl->sroll[i] = list[i];
    pl->nsroll = (uint8_t)m;
    pl->sroll_i = 0;
    pl->sroll_vel = (uint8_t)vel;
    pl->sroll_left = len_q8;
    pl->sroll_tag = tag;
    pl->sroll_to_next = 0;            /* the first note now (the players run right after the steps) */
}

static void step_roll_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t carry = pl->sroll_to_next < SEQ_DUE ? pl->sroll_to_next : 0, L = seq_step_q8(s, t), left;
    int roll = pl_par(s, t, TP_P1);
    roll = roll > 63 ? 63 : roll;
    if (pl->sroll_i >= pl->nsroll) {
        pl->sroll_to_next = NEVER;
        pl->nsroll = 0;
        return;
    }
    left = pl->sroll_left > L / 4u ? pl->sroll_left : L / 4u;   /* (a note rolled past the chord's end: short) */
    emit_note(s, t, pl->sroll[pl->sroll_i], pl->sroll_vel, 0, pl->sroll_tag + pl->sroll_i, left, o);
    if (++pl->sroll_i >= pl->nsroll) {
        pl->sroll_to_next = NEVER;
        pl->nsroll = 0;
    } else
        pl->sroll_to_next = carry + L / 63u * (uint32_t)roll;
}

/* the keys down of a player that plays them itself (plp_direct: off, random, the generators; the others' notes are in
 * sounding[]) let go: each the note its press played, whatever the conductor plays now (upstream c3c3abc) */
static void keys_direct_off(seq_t *s, int t, int player, const seq_sink_t *o)
{
    if (plp_direct(player))
        for (int n = 0; n < 128; n++)
            if (s->player[t].phys[n >> 5] >> (n & 31) & 1u)
                player_note_off(s, t, s->heard[n & 31], TAG_KEY | (uint32_t)n, o);
}
/* a track's player changed (or its latch turned off, no key down) while its notes sound: they go. The player is the one in
 * force (gen_eff; type_seen holds it too), so an engine turned kit under a synth's player is a change as well */
static void players_follow_par(seq_t *s, const seq_sink_t *o)
{
    int t;
    for (t = 0; t < NTRK; t++) {
        player_t *pl = &s->player[t];
        int ty = gen_eff(s, t), la = pl_par(s, t, TP_P4) != 0, sp = pl_par(s, t, TP_P1);
        if (sp != pl->sp_seen)       /* (the SPEED in force moved and no lock's reschedule saw it: the knob, Q10) */
            arp_resched(s, t, arp_period_sp(s, t, pl->sp_seen));
        if (ty != pl->type_seen) {
            int was = pl->type_seen;
            pl->arp_since = NEVER;    /* (another player: no arp note of its since any line) */
            pl->arp_lag = 0;
            if (!(plp_direct(was) && plp_direct(ty))) {   /* among OFF, RAND and the generators the held keys go on sounding */
                keys_direct_off(s, t, was, o);   /* direct keys: their notes */
                sounding_off(s, t, o);
                arp_stop(s, t, o);
                pl->nsroll = 0;
                pl->sroll_to_next = NEVER;
            }
            if (was == PL_RAND)
                seq_rand_leave(s, t);        /* leaving random: its pools go, its phrase starts again. A project load reaches this too:
                                          * it frees the pools of the newly loaded project's random tracks, which is benign,
                                          * as the phrase restarts from the track's seeds */
            else if (ty == PL_RAND)
                rand_rt_reset(s, t);         /* entering random: the phrase from the track's seeds */
            {
                int we = was, te = ty;       /* (both the players in force) */
                if (we != te)
                    gen_recent_clear(s, t);  /* a new player: the old one's notes are not its */
                if (plp_runs(we) && !plp_runs(te))
                    gen_off(s, t, o);        /* its notes end now and no tick starts a new one */
                else if (plp_runs(te) && we != te) {
                    if (plp_runs(we))
                        gen_off(s, t, o);    /* between two generators: the old one stops, the new one is armed at the next sixteenth */
                    gen_release(s, t, o);
                    if (te != PL_STARS || s->gen[t].pl != PL_STARS)
                        gen_rt_reset(s, t);  /* a new engine: acc 0, the state built again; STARS coming back keeps its rotation */
                    if (!plp_on_grid(te))
                        s->gen[t].fire_now = 1;   /* entering: one call at once (Calc III starts at once), then the song's grid;
                                                   * EUCLID and STARS wait for their grid (plpages.h plp_on_grid) */
                }
            }
            pl->type_seen = (uint8_t)ty;
            pl->latch_seen = (uint8_t)la;
        } else if (la != pl->latch_seen) {
            pl->latch_seen = (uint8_t)la;
            if (la || pl->nphys)
                continue;
            if (ty == PL_ARP && pl->latched) {
                pl->latched = 0;
                pl->nheld = 0;
                if (!pl->nsq)
                    arp_stop(s, t, o);
            } else if (ty == PL_STRUM)
                sounding_off(s, t, o);
        }
    }
}

static void phys_set(uint32_t *phys, uint8_t *nphys, int note, int on)
{
    uint32_t b = 1u << (note & 31);
    int had = (phys[note >> 5] & b) != 0;
    if (on && !had) {
        phys[note >> 5] |= b;
        if (nphys)
            (*nphys)++;
    } else if (!on && had) {
        phys[note >> 5] &= ~b;
        if (nphys)
            (*nphys)--;
    }
}

/* ----------------------------------------------------------- recording --- */
/* live recording: the key into the track's pattern at the quantised step */
static void rec_key_on(seq_t *s, int t, int note, int vel)
{
    tpat_t *tp = tpat(s, t);
    seq_trk_t *tr = &s->t[t];
    uint32_t L = tr->step_q8 ? tr->step_q8 : seq_step_q8(s, t);
    int p = tr->pos, i, q = tp->quant > 100 ? 100 : tp->quant;
    int32_t age = (int32_t)(tr->age > L ? L : tr->age) - (int32_t)s->ahead, ticks;
    int early = 0;
    step_t *st;
    if (!tr->started)
        return;
    if (age < 0) {                    /* (the look-ahead: this step has not sounded yet; the key came in the one
                                       * before, which is what the player heard) */
        p = loop_before(tp, p);
        age += (int32_t)L;
        if (age < 0)
            age = 0;
    }
    if ((uint32_t)age > L / 2u) {     /* nearer the next step */
        p = loop_after(tp, p, 0);
        age -= (int32_t)L;
        early = 1;
    }
    ticks = age * PPS / (int32_t)L;
    ticks = ticks * (100 - q) / 100;
    ticks = ticks < -12 ? -12 : ticks > 12 ? 12 : ticks;
    st = &tp->st[p];
    if (!(s->rec_written[t][p >> 5] >> (p & 31) & 1u) && (t == AUX_BRAIN || (s->rec_replace && t == s->rec_target))) {
        for (i = 0; i < SN; i++)      /* a new chord on the conductor (or replace): the step's old notes go */
            st->note[i] = 0;
    }
    s->rec_written[t][p >> 5] |= 1u << (p & 31);
    if (early && t < NTRK)            /* (the key sounds now: the step, still to come, leaves it out) */
        skip_add(tr, p, note, is_drum(s, t));
    if (is_drum(s, t)) {
        if (step_empty(st)) {
            st->vel = (uint8_t)vel;
            st->len = 0;
            st->nudge = (int8_t)ticks;
        }
        if (kit_add(st, note))
            kit_rec_fresh(s, t, p, note);
    } else if (step_empty(st)) {
        st->note[0] = (uint8_t)note;
        st->vel = (uint8_t)vel;
        st->len = 0;
        st->nudge = (int8_t)ticks;
    } else {
        for (i = 0; i < SN; i++)
            if (st->note[i] == note)
                break;
        if (i == SN)
            for (i = 0; i < SN; i++)
                if (!st->note[i]) {
                    st->note[i] = (uint8_t)note;
                    break;
                }
    }
    for (i = 0; i < 8; i++)
        if (!s->rec_note[i]) {
            s->rec_note[i] = (uint8_t)note;
            s->rec_trk[i] = (uint8_t)t;
            s->rec_step[i] = (uint8_t)p;
            s->rec_age[i] = 0;
            break;
        }
}

static void rec_key_off(seq_t *s, int t, int note)
{
    int i, j;
    for (i = 0; i < 8; i++) {
        if (s->rec_note[i] != note || s->rec_trk[i] != t)
            continue;
        if (s->rec_step[i] < NSTEP && !BAKE_SRC(s, t)) {   /* (track 5 while a signature bake reads its pattern: a key
                                               * recorded before the arm, released after, writes nothing: fix 3) */
            tpat_t *tp = tpat(s, t);
            step_t *st = &tp->st[s->rec_step[i]];
            uint32_t L = s->t[t].step_q8 ? s->t[t].step_q8 : seq_step_q8(s, t);
            int len = (int)((s->rec_age[i] + L / 8u) / (L / 4u)), most = pat_len(tp) * 4;   /* quarter steps, rounded */
            len = step_len_code(len > most ? most : len);   /* (as long as the pattern at most) */
            if (is_drum(s, t)) {
                if (kit_has(st, note))
                    st->len = (uint8_t)len;
            } else
                for (j = 0; j < SN; j++)
                    if (st->note[j] == note)
                        st->len = (uint8_t)len;
        }
        s->rec_note[i] = 0;
        return;
    }
}

static void tracks_go(seq_t *s)
{
    int t;
    for (t = 0; t < NSEQT; t++)
        s->t[t].to_next = s->ext ? NEVER : 0;
}

/* the first key after REC + PLAY: the transport starts now, with the key on step 1 of its track (the step
 * fires right after and skips this note: the key itself is its sound) */
static void rec_step1(seq_t *s, int t, int note, int vel, int nudge)   /* the note onto step 1, sounding once */
{
    tpat_t *tp = tpat(s, t);
    step_t *st = &tp->st[0];
    int i;
    if (is_drum(s, t)) {
        if (step_empty(st)) {
            st->vel = (uint8_t)vel;
            st->len = 0;
            st->nudge = (int8_t)nudge;
        }
        if (kit_add(st, note))
            kit_rec_fresh(s, t, 0, note);
    } else if (step_empty(st)) {
        st->note[0] = (uint8_t)note;
        st->vel = (uint8_t)vel;
        st->len = 0;
        st->nudge = (int8_t)nudge;
    } else {
        for (i = 0; i < SN; i++)
            if (st->note[i] == note)
                break;
        if (i == SN)
            for (i = 0; i < SN; i++)
                if (!st->note[i]) {
                    st->note[i] = (uint8_t)note;
                    break;
                }
    }
    for (i = 0; i < 8; i++)
        if (!s->rec_note[i]) {
            s->rec_note[i] = (uint8_t)note;
            s->rec_trk[i] = (uint8_t)t;
            s->rec_step[i] = 0;
            s->rec_age[i] = 0;
            break;
        }
    skip_add(&s->t[t], 0, note, is_drum(s, t));
}

static void rec_go(seq_t *s, int t, int note, int vel, const seq_sink_t *o)
{
    int i;
    s->rec_wait = 0;
    tracks_go(s);
    for (i = 0; i < NSEQT; i++)
        ext_arm(s, i);
    s->six_to_next = s->ext ? NEVER : 0;
    s->bar_six = 0;
    s->bar16 = 0;
    s->bar_fresh = 1;
    s->step_tick = 0;
    origins_zero(s);
    gens_reset(s, o);
    rec_step1(s, t, note, vel, 0);
    if (!s->ext && s->clock == SEQ_CLK_SEND)
        midi(o, 0xFA, 0, 0);
}

/* a key in the count-in's last bar, within half a step of the downbeat: it belongs to step 1 (nudged early, as
 * the quantise leaves it); the key sounds, the step skips it. Earlier keys are only heard. */
static void rec_count_in(seq_t *s, int t, int note, int vel)
{
    tpat_t *tp = tpat(s, t);
    uint32_t L = seq_step_q8(s, t), six = six_q8(s), left, q = tp->quant > 100 ? 100u : tp->quant;
    int32_t ticks;
    if (s->count_in != 1 || s->countin_six > 16 || s->ext)
        return;
    left = (s->six_to_next < SEQ_DUE ? 0u : s->six_to_next) + (16u - s->countin_six) * six;
    if (left > L / 2u)
        return;
    if (s->rec_replace && t == s->rec_target && !(s->rec_written[t][0] & 1u)) {   /* replace: step 1's old notes go */
        for (int i = 0; i < SN; i++)
            tp->st[0].note[i] = 0;
    }
    s->rec_written[t][0] |= 1u;
    ticks = -(int32_t)(left * PPS / L);
    ticks = ticks * (int32_t)(100u - q) / 100;
    rec_step1(s, t, note, vel, ticks < -12 ? -12 : ticks);
}

/* a key on an instrument track, inside the interrupt; raw = not through the brain (the link track) */
static void key_in(seq_t *s, int t, int note, int on, int vel, int raw, const seq_sink_t *o)
{
    player_t *pl;
    int player, had_phys, shifted;
    if (t < 0 || t >= NTRK || note < 1 || note > 127)
        return;
    pl = &s->player[t];
    player = gen_eff(s, t);           /* the player in force: a stale or out-of-range byte reads as the pages read it */
    had_phys = pl->nphys;
#if SIG_BUILT
    if (on && s->rec && BAKE_SRC(s, t))
        ;                             /* (track 5 while a signature bake reads its pattern: nothing recorded, fix 2) */
    else
#endif
    if (on && s->rec && s->playing && !s->count_in) {
        if (s->rec_wait)
            rec_go(s, t, note, vel, o);
        else
            rec_key_on(s, t, note, vel);
    } else if (on && s->rec && s->playing && s->count_in && !s->rec_wait) {
        rec_count_in(s, t, note, vel);
    } else if (!on)
        rec_key_off(s, t, note);      /* (a no-op unless the key was recorded) */
    if (is_drum(s, t)) {              /* a sound is held while its key is down */
        if (note > NDRUM)
            return;
        if (on) {
            pl->drums_down |= (uint16_t)(1u << (note - 1));
            emit_drum(s, t, note - 1, vel, 0, TAG_KEY, 0, o);
        } else if (pl->drums_down >> (note - 1) & 1u) {
            pl->drums_down &= (uint16_t)~(1u << (note - 1));
            if (o->drum_off)
                o->drum_off(o->ctx, t, note - 1);
            midi_off(s, t, GM_DRUM[note - 1], o);
        }
        return;
    }
    phys_set(pl->phys, &pl->nphys, note, on);
    shifted = raw ? note : clamp_note(brain_note(s, t, note));
    if (on && !s->quiet)
        s->heard[note & 31] = (uint8_t)shifted;
    else if (!on && !s->quiet)        /* (its MIDI note's off: the one its press sent) */
        shifted = s->heard[note & 31];
    switch (player) {
    case PL_ARP:
        if (on) {
            if (!had_phys && pl->latched) {   /* a new phrase replaces the latched one */
                pl->nheld = 0;
                pl->latched = 0;
            }
            held_add(pl, note);
            pl->arp_vel = (uint8_t)vel;
            if (pl->arp_to_next == NEVER) {
                pl->arp_i = 0;
                pl->arp_to_next = arp_align(s, t);
            }
        } else {
            if (pl_par(s, t, TP_P4))
                pl->latched = 1;
            else {
                held_remove(pl, note);
                if (!pl->nheld && !pl->nsq)   /* (a step's notes keep it going) */
                    arp_stop(s, t, o);
            }
        }
        break;
    case PL_STRUM:
        if (on && had_phys)           /* a second key held and more: the keys held are the chord, as they are */
            strum_learn(s, t, raw, vel, o);
        else if (on)
            maestro_play(s, t, shifted, vel, o);
        else if (!pl_par(s, t, TP_P4) && !pl->nphys)
            sounding_off(s, t, o);
        break;
    case PL_HOLD:
        if (on) {
            if (!had_phys)
                sounding_off(s, t, o);
            player_note_on(s, t, shifted, vel, 0, TAG_PLAYER | (uint32_t)shifted, o);
            sounding_add(pl, shifted);
        }
        break;
    default:
        if (on)
            player_note_on(s, t, shifted, vel, 0, TAG_KEY | (uint32_t)note, o);
        else
            player_note_off(s, t, shifted, TAG_KEY | (uint32_t)note, o);
        break;
    }
    if (on && t == brain_src(s)) {                    /* the FOLLOW track: its held keys are the chord */
        uint8_t nt[SN];
        int n = held_notes(pl->phys, nt);
        if (n)
            brain_set_near_notes(s, nt, n);
    }
}

_Static_assert(NTRK <= 8, "gen_rel_req is one byte, one bit a track");

/* panic: the request also ends the track's generator notes (owner decision N16). A plain all-keys-off (selecting another
 * track, USB lost, a stopped transport's stop) leaves them playing: only a panic, a stop or an engine change ends a pad. */
static void keys_all_off(seq_t *s, int t, int panic, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i, w;
    for (i = 0; i < NDRUM; i++)       /* a drum track's held sounds let go, their MIDI notes too */
        if (pl->drums_down >> i & 1u) {
            if (o->drum_off)
                o->drum_off(o->ctx, t, i);
            midi_off(s, t, GM_DRUM[i], o);
        }
    pl->drums_down = 0;
    if (panic)
        s->gen_rel_req |= (uint8_t)(1u << t);   /* the panic ends the generator's notes too: done in seq_advance (look-ahead) */
    keys_direct_off(s, t, gen_eff(s, t), o);   /* direct keys (key_in default branch): their notes; a player's are in sounding[] */
    for (w = 0; w < 4; w++)
        pl->phys[w] = 0;
    pl->nphys = 0;
    sounding_off(s, t, o);
    arp_stop(s, t, o);
    pl->nsroll = 0;
    pl->sroll_to_next = NEVER;
}

/* a key on the BRAIN track: the keys held are the chord (the lowest its root); the link track plays the key as
 * pressed */
static void brain_key_in(seq_t *s, int note, int on, const seq_sink_t *o)
{
    if (note < 1 || note > 127)
        return;
    phys_set(s->brain_phys, 0, note, on);
    if (s->rec && s->playing && !s->count_in && !s->rec_wait) {   /* live record: the chords go on its steps */
        if (on)
            rec_key_on(s, AUX_BRAIN, note, 100);
        else
            rec_key_off(s, AUX_BRAIN, note);
    }
    if (on) {
        uint8_t nt[SN];
        int n = held_notes(s->brain_phys, nt);
        brain_set_root(s, n ? nt[0] : note);
        brain_set_chord(s, nt, n);    /* (one key: its diatonic triad) */
    }
    if (s->brain_link >= 1 && s->brain_link <= NTRK)
        key_in(s, s->brain_link - 1, note, on, 100, 1, o);
}

/* a punch key: the bit moved to its target's octave; recorded into the PUNCH track while rec is on */
static void punch_in(seq_t *s, int fx, int on, int tgt)
{
    if (tgt >= 0 && tgt < NTRK)
        fx = (fx & 15) + grp_oct(s, tgt);
    if (!PX_VALID(fx))
        return;
    if (on) {
        s->punch_keys |= 1u << fx;
        s->punch_tgt[fx] = (uint8_t)(tgt >= 0 && tgt < NTRK ? tgt : 0xFF);
        if (s->rec && s->playing && !s->count_in && !s->rec_wait)
            rec_key_on(s, AUX_PUNCH, 1 + fx, 100);
    } else {
        s->punch_keys &= ~(1u << fx);
        rec_key_off(s, AUX_PUNCH, 1 + fx);
    }
}

/* the main loop's keys, played here */
enum { KQ_KEY, KQ_ALLOFF, KQ_BRAIN, KQ_PUNCH, KQ_MIDI, KQ_FLUSH };
static void key_queue(seq_t *s, int kind, int trk, int note, int on, int vel)
{
    uint8_t w = s->kq_w, n = (uint8_t)((w + 1) & 31);
    if (n == s->kq_r)
        return;                       /* full: the key is lost */
    s->kq[w] = (uint32_t)kind << 28 | (uint32_t)(trk & 15) << 20 | (uint32_t)(note & 127) << 8 |
               (uint32_t)(on ? 0x80 : 0) | (uint32_t)(vel & 127);
    s->kq_w = n;
}

static void keys_play(seq_t *s, const seq_sink_t *o)
{
    while (s->kq_r != s->kq_w) {
        uint32_t e = s->kq[s->kq_r];
        int kind = (int)(e >> 28), trk = (int)(e >> 20 & 15), note = (int)(e >> 8 & 127), on = (e & 0x80) != 0,
            vel = (int)(e & 127);
        s->kq_r = (uint8_t)((s->kq_r + 1) & 31);
        switch (kind) {
        case KQ_KEY: case KQ_MIDI:    /* (a key from MIDI in: quiet, and its player too till the FM-1's own key) */
            if (on && trk < NTRK)
                s->player[trk].quiet = kind == KQ_MIDI;
            if (on && trk < NTRK && note >= 1 && !(s->player[trk].phys[note >> 5 & 3] >> (note & 31) & 1u))
                gen_make_room(s, trk, o);   /* G3: a key on a generator track at its cap (not one already down);
                                             * a brain-link key (KQ_BRAIN) gets none, by ruling */
            s->quiet = kind == KQ_MIDI;
            key_in(s, trk, note, on, vel ? vel : 1, 0, o);
            s->quiet = 0;
            break;
        case KQ_ALLOFF: if (trk < NTRK) keys_all_off(s, trk, on, o); break;   /* (on: the panic flag) */
        case KQ_BRAIN: brain_key_in(s, note, on, o); break;
        case KQ_PUNCH: punch_in(s, note, on, trk == 15 ? -1 : trk); break;
        case KQ_FLUSH: midi_flush(s, o); break;
        default: break;
        }
    }
}

/* ------------------------------------------------------------ transport --- */
/* where track t's grid is, as a step count since its step 1: the step playing now (cur) or the one due next */
static uint32_t grid_index(const seq_t *s, int t, int next)
{
    const seq_trk_t *tr = &s->t[t];
    uint32_t d = (uint32_t)ts_halves(tpat(s, t)) << 8, e = now_h8(s) - tr->origin_h8, six = six_q8(s) >> 9;
    if (!next)
        return (e + d / 2u) / d;
    if (!s->ext && tr->to_next != NEVER && six)      /* (the next step's time, its offset in: the nearest grid step) */
        return (e + tr->to_next / six + d / 2u) / d;
    return e / d + 1u;                               /* (an external clock steps on its ticks: the grid's next) */
}
/* a punch loop let go: the track goes on at the step it would be at had it never looped (its timer ran on), and
 * its passes count on from the grid's (the loop counted its own) */
static void loop_release(seq_t *s, int t)
{
    if (s->loop_free)                 /* (Setup's LOOP THROWS "drift": it goes on from where the loop left it) */
        return;
    seq_trk_t *tr = &s->t[t];
    uint32_t len = (uint32_t)loop_len(tpat(s, t)), kn, pass, at;
    if (!tr->started || tr->to_next == NEVER)
        return;
    kn = grid_index(s, t, 1);
    at = (uint32_t)loop_from(tpat(s, t)) + kn % len;
    pass = (uint32_t)tr->loop_pass + kn / len - tr->loop_grid_pass;
    if (at <= tr->pos && pass)                    /* (the step after wraps: the pass counts on its own) */
        pass--;
    tr->pass = (uint16_t)pass;
    tr->jump_to = (uint8_t)at;
}

/* the punch state: the engine's masks, and the loops and fills starting or ending on each track */
static void punch_update(seq_t *s, const seq_sink_t *o)
{
    uint32_t u = s->punch_keys | s->punch_seq, d = u & 0xFFFu, m = u >> 16 & 0xFFFu;
    int t;
    if (d != s->punch_sent_d || m != s->punch_sent_m) {
        s->punch_sent_d = d;
        s->punch_sent_m = m;
        if (o->punch)
            o->punch(o->ctx, d, m);
    }
    if (!s->punch_keys && !s->punch_seq) {   /* no throw at all (fx_on is 0 for every one): what the loop would do */
        for (t = 0; t < NTRK; t++) {
            if (s->t[t].loop_on) {
                s->t[t].loop_on = 0;
                loop_release(s, t);
            }
            s->t[t].fill_on = 0;
        }
        return;
    }
    for (t = 0; t < NTRK; t++) {
        seq_trk_t *tr = &s->t[t];
        int lp = fx_on(s, t, PX_STUTTER) || fx_on(s, t, PX_REPEAT) || fx_on(s, t, PX_ECHO);
        int fl = fx_on(s, t, PX_BUILD) || fx_on(s, t, PX_FLOOR) || fx_on(s, t, PX_JUMBLE);
        if (lp) {
            int six = fx_on(s, t, PX_REPEAT) && !fx_on(s, t, PX_STUTTER) && !fx_on(s, t, PX_ECHO) ? 4 : 2, steps;
            if (!tr->loop_on) {       /* the punch-in point: the step playing */
                tr->loop_on = 1;
                tr->loop_from = tr->started ? tr->pos : 0;
                tr->echo_gain = 256;
                tr->loop_pass = tr->pass;
                tr->loop_grid_pass = (uint16_t)(grid_index(s, t, 0) / (uint32_t)loop_len(tpat(s, t)));
            }
            steps = six * 2 / ts_halves(tpat(s, t));
            tr->loop_span = (uint8_t)(steps < 1 ? 1 : steps);
        } else if (tr->loop_on) {
            tr->loop_on = 0;
            loop_release(s, t);
        }
        if (fl) {
            int kind = fx_on(s, t, PX_BUILD) ? 1 : fx_on(s, t, PX_FLOOR) ? 2 : 3;
            if (!tr->fill_on && !is_drum(s, t))
                fill_collect(s, t);
            if (!tr->fill_on || kind != tr->fill_kind)
                tr->fill_i = 0;
            tr->fill_on = 1;
            tr->fill_kind = (uint8_t)kind;
        } else
            tr->fill_on = 0;
    }
}

static void do_start(seq_t *s, int from_top, const seq_sink_t *o)
{
    int t;
    s->six_meas = NEVER;              /* (no sixteenth of this run measured yet) */
    if (from_top) {
        int at = s->req_at;
#if MOD_SONG
        if (s->bk_st == BK_ARMED || s->bk_st == BK_REC)
            s->bk_st = BK_LOST;               /* (the song's ticks start again: the window is gone) */
#endif
#if MOD_SONG && SONG_LIVE
        s->fol_span = 0;
#endif
        int end = 0;
        s->sc_bar = 0;
        bar_end(s, 1, o, &end);
        for (t = 0; t < NSEQT; t++)
            track_reset(s, t);
        s->req_at = 0;
        if (at > 0) {                 /* from a page: each track from the step it would be on, that many steps of the
                                       * track asked for in (its scale: others at other speeds, at the same time) */
            int32_t h = (int32_t)at * ts_halves(tpat(s, s->req_at_trk % NSEQT));
            for (t = 0; t < NSEQT; t++) {
                const tpat_t *tp = tpat(s, t);
                int f, e, p = (int)(h / ts_halves(tp)) % pat_len(tp);
                pat_loop(tp, &f, &e);
                if (p < f || p >= e)
                    p = f + (p - f + (e - f) * NSTEP) % (e - f);
                s->t[t].start_at = (uint8_t)(p + 1);
            }
        }
        s->bar_six = 0;
        s->bar16 = 0;
        s->step_tick = 0;
        origins_zero(s);
        gens_reset(s, o);
    }
    bar_len_update(s);
    for (t = 0; t < NSEQT; t++)
        ext_arm(s, t);
    s->six_to_next = s->ext ? NEVER : 0;
    s->ext_six = 5;
    s->bar_fresh = 1;
    s->clk_to_next = 0;
    s->playing = 1;
    s->countin_six = 0;
    for (t = 0; t < NTRK; t++)        /* (arp_since runs on: a note just before PLAY is one, sm B5 fix 4, Q1) */
        s->player[t].arp_lag = 0;
    if (!s->rec) {
        s->count_in = 0;
        s->rec_wait = 0;
    }
    if (s->count_in || s->rec_wait) {   /* nothing moves until the count-in is over / the first key comes */
        for (t = 0; t < NSEQT; t++)
            s->t[t].to_next = NEVER;
        if (s->rec_wait)
            s->six_to_next = NEVER;
    } else {
        tracks_go(s);
        if (!s->ext && s->clock == SEQ_CLK_SEND)
            midi(o, from_top ? 0xFA : 0xFB, 0, 0);
    }
    s->arp_play = 1;
    arps_resched(s);                  /* (an arp the keys ran while stopped: on the run's grid from its first line, Q4) */
    s->arp_play = 0;
}

static void do_stop(seq_t *s, const seq_sink_t *o)
{
    int t;
#if MOD_SONG
    if (s->bk_st == BK_ARMED || s->bk_st == BK_REC)
        s->bk_st = BK_LOST;                   /* (a per-scene bake stopped part way: nothing lands) */
#endif
    s->playing = 0;
    s->count_in = 0;
    s->rec_wait = 0;
    for (t = 0; t < NTRK; t++)
        s->player[t].arp_lag = 0;
    for (t = 0; t < NSEQT; t++) {
        seq_trk_t *tr = &s->t[t];
        cancel_offs(s, t, o);
        if (t < NTRK) {
            s->gt[t].next = GEN_NONE;
            gen_held_clear(s, t);         /* (cancel_offs just ended every held note) */
            gen_recent_clear(s, t);       /* stopped: no list left to show */
        }
        tr->to_next = NEVER;
        tr->sub_to_next = NEVER;
        tr->stall = 0;
        tr->loop_on = 0;
        tr->fill_on = 0;
        kit_rt_clear(s, t);
        if (tr->bend_on) {
            tr->bend_on = 0;
            if (o->bend)
                o->bend(o->ctx, t, 0);
            tr->bend_last = 0;
        }
    }
    for (t = 0; t < NTRK; t++)
        keys_all_off(s, t, 0, o);     /* (the generator's notes: cancel_offs above ended them) */
    for (t = 0; t < 8; t++)
        s->rec_note[t] = 0;
    s->punch_seq = 0;
    punch_update(s, o);
    locks_release(s, o);
    s->six_to_next = NEVER;
    if (!s->ext && s->clock == SEQ_CLK_SEND)
        midi(o, 0xFC, 0, 0);
}

/* a stop (STOP, MIDI's, the song's end: six_tick); stopped already: the players let go (hold, latched arps) */
static void stop_now(seq_t *s, const seq_sink_t *o)
{
    if (s->playing)
        do_stop(s, o);
    else
        for (int t = 0; t < NTRK; t++)
            keys_all_off(s, t, 0, o);
}

/* the sixteenth: the metronome, the count-in, the bar, the fills */
static void six_tick(seq_t *s, const seq_sink_t *o)
{
    int click = s->metronome == 2 || (s->metronome == 1 && (s->rec || s->count_in));
    uint32_t carry = s->six_to_next < SEQ_DUE ? s->six_to_next : 0, six = six_q8(s);
    int regrid = s->six_cur && (six != s->six_cur || s->six_moved);   /* (another sixteenth's length: a tempo edit, an
                                                     * external clock's tempo as it is learned; or one that passed inside
                                                     * the last: the running arps rescheduled, Q3) */
    s->six_moved = 0;
    s->six_meas = s->six_meas == NEVER ? 0u : s->six_since;   /* (the sixteenth just ended, as it took) */
    s->six_since = 0;                 /* (the sixteenth's tick: arp_pos's time into it) */
    s->six_cur = six;
    if (s->count_in) {
        if (s->countin_six >= 16) {
            s->countin_six = 0;
            s->count_in--;
        }
        if (s->count_in) {
            if (click && (s->countin_six & 3) == 0 && o->metro)
                o->metro(o->ctx, s->countin_six == 0);
            s->countin_six++;
            s->bar16 = (uint8_t)(s->countin_six & 15);
            s->six_to_next = s->ext ? NEVER : carry + six_q8(s);
            if (regrid)
                arps_resched(s);
            return;
        }
        regrid = 1;                   /* (the count-in's end: the take's grid from its downbeat, Q4) */
        tracks_go(s);                 /* the count-in is over: this sixteenth is the downbeat, recording begins */
        s->bar_six = 0;
        s->bar_fresh = 1;
        s->step_tick = 0;
        origins_zero(s);
        gens_reset(s, o);
        if (!s->ext && s->clock == SEQ_CLK_SEND)
            midi(o, 0xFA, 0, 0);
    }
    if (s->bar_six >= s->bar_len)
        s->bar_six = 0;
    {
        int top = s->bar_six == 0 && !s->bar_fresh;           /* track 1's span came round */
        int line = s->step_tick && !(s->step_tick & 15u);     /* a bar line (16 sixteenths) */
        uint32_t ch = 0;
        int end = 0;                                          /* (the song's over: bar_end) */
#if MOD_SONG
        int was = s->scene;
#endif
        if (line)
            s->sc_bar++;                                      /* (scene_read restarts it at another scene) */
        if (song_plays(s) ? line && !s->bar_fresh : top)      /* the bar: cues, the song (its slots count bars
                                                               * of 16 sixteenths, whatever track 1's length) */
            ch = bar_end(s, 0, o, &end);
        else if (line && s->cue < NSCENE && !s->cue_end)   /* a bar line inside a longer pattern: a scene cued
                                                            * to the bar starts here */
            ch = bar_end(s, 0, o, &end);
        else if (line)                /* the patterns cued per track switch here, not later */
            for (int t = 0; t < NSEQT; t++)
                if (s->pcue[t] < NPATT) {
                    if (s->pcue[t] != s->ppat[t]) {
                        s->ppat[t] = s->pcue[t];
                        ch |= 1u << t;
                    }
                    s->pcue[t] = 0xFF;
                }
#if MOD_SONG
        int landed = s->bk_st == BK_REC && (int32_t)(s->step_tick - (s->bk_s0 + s->bk_steps)) >= 0;   /* a bake's cycle ends */
        if (landed && s->step_tick != s->bk_s0 + s->bk_steps) {
            landed = 0;                       /* (past its line without landing: the line was not seen, lost) */
            s->bk_st = BK_LOST;
        } else if (landed)
            ch |= bake_land(s);
#endif
        if (ch)
            restart(s, ch);
#if MOD_SONG
        int ub = 0;                           /* the un-bakes whose cue landed (or went): live from this sixteenth */
        if (s->ub_req != s->ub_ack) {
            s->ub_busy = 1;                   /* (then the fence, then the request read: ui.c mach_waits_drop's other half) */
            ub_fence();
            for (int t = 0; t < MACH_NTRK; t++)
                if (seq_ub_waits(s, t) && s->pcue[t] >= NPATT) {
                    s->P->mach.sc[s->ub_sc % MACH_NSC].trk[t].baked = 0;
                    s->ub_ack = (uint8_t)(s->ub_ack ^ 1u << t);   /* (this side's byte alone) */
                    ub = 1;
                }
            ub_fence();
            s->ub_busy = 0;
        }
        if (landed || ub || (s->scene != was && (mach_scene(&s->P->mach, was) || mach_scene(&s->P->mach, s->scene))))
            players_follow_par(s, o);         /* a machine scene's players are in force from this sixteenth: the old ones'
                                               * notes end and the new ones arm before gens_boundary, as a player knob's
                                               * change between blocks (a compose scene's change: nothing to follow; a
                                               * bake landing: its player off) */
        bake_six(s);                          /* (an armed bake starts; a recording whose scene or player went is lost) */
        if (line && o->bar)
            o->bar(o->ctx);                   /* (the bar line, after any scene change on it: the scene in force's sounds
                                               * waiting for it land before its first sixteenth fires) */
#endif
        if (end) {                    /* the song's over (its loop off): stopped at its last bar line, before this
                                       * sixteenth's click, fills and steps (the sixteenth first in seq_advance) and
                                       * its clock: the next bar's downbeat never sounds (up U6, upstream d1de146).
                                       * After the line's own work above: a bake whose cycle ends here lands, the
                                       * un-bakes whose cue landed are acknowledged (the ub_req / ub_ack fence), as
                                       * at any bar line; then the stop */
            stop_now(s, o);
            return;
        }
    }
    s->bar_fresh = 0;
    s->bar16 = (uint8_t)(s->bar_six & 15);
    if (click && (s->bar16 & 3) == 0 && o->metro)
        o->metro(o->ctx, s->bar16 == 0);
#if MOD_SONG && SONG_LIVE
    arp_lead_six(s);                  /* (the arp lead: the conductor's chord from a beat line) */
#endif
    fire_fills(s, o);
    s->bar_six++;
    s->step_tick++;
    s->six_to_next = s->ext ? NEVER : carry + six_q8(s);
    if (regrid)
        arps_resched(s);
    gens_boundary(s, six_q8(s), o);
}

/* the clock in's tempo as seq_tempo() gives it (the display, the saved tempo, the engine's delay and LFO: what bent
 * the echoes), from one tick more (D samples after the last). A tick is seen at its block's start, so one tick's time
 * is out by up to a block (5.8 ms, a fifth of a tick at 89 BPM): the tempo is the ticks over the time since the clock
 * came (or changed tempo), halved past 8 s so a slow drift is followed, and it moves only when that leaves it by
 * 0.3 %, to a tenth of a BPM. Tick by tick it swung 88-90 BPM, and the delay, timed by it, bent its echoes (up to 4
 * semitones). A beat 3 % off the tempo is a new tempo, from that beat (up U6: upstream a024909. The sequencer's own
 * timing keeps ext_bpm, tick by tick: six_q8) */
static void ext_tempo(seq_t *s, uint32_t d)
{
    float est, raw;
    if (d >= SEQ_FS / 2u || !s->ext_lock) {  /* a new clock (or one back after a gap): count from this tick */
        s->ext_t = s->ext_beat = 0;
        s->ext_n = 0;
        s->ext_bn = 0;
        s->ext_lock = 1;
        return;
    }
    s->ext_t += d;
    s->ext_beat += d;
    s->ext_n++;
    if (!s->ext_t)
        return;
    est = (float)SEQ_FS * 60.0f * (float)s->ext_n / (24.0f * (float)s->ext_t);
    if (++s->ext_bn < 24) {
        if (s->ext_lock == 1)             /* the first beat: the tempo so far */
            s->ext_held = est;
        return;
    }
    raw = (float)SEQ_FS * 60.0f / (float)s->ext_beat;
    if (raw > est * 1.03f || raw < est * 0.97f) {
        s->ext_t = s->ext_beat;
        s->ext_n = 24;
        est = raw;
    }
    if (s->ext_t > 8u * SEQ_FS) {
        s->ext_t >>= 1;
        s->ext_n >>= 1;
    }
    s->ext_beat = 0;
    s->ext_bn = 0;
    if (s->ext_lock == 1 || est > s->ext_held * 1.003f || est < s->ext_held * 0.997f)
        s->ext_held = (float)(int32_t)(est * 10.0f + 0.5f) * 0.1f;
    s->ext_lock = 2;
}

/* external clock ticks: arm the sixteenth and the steps they complete */
static void ext_ticks(seq_t *s)
{
    uint32_t n = s->ext_pending;
    int t;
    s->ext_pending = 0;
    for (; n; n--) {
        if (s->ext_since > 0 && s->ext_since < SEQ_FS) {
            uint32_t q = s->ext_since << 8, was = six_q8(s);
            s->ext_period = s->ext_period ? s->ext_period - (s->ext_period >> 3) + (q >> 3) : q;
            s->ext_bpm = (float)SEQ_FS * 60.0f * 256.0f / (24.0f * (float)s->ext_period);
            if (s->playing)
                arps_scale(s, was, six_q8(s));
        }
        ext_tempo(s, s->ext_since);       /* (seq_tempo's, held steady) */
        s->ext_since = 0;
        if (!s->playing || s->rec_wait)
            continue;
        if (++s->ext_six >= 6) {
            s->ext_six = 0;
            s->six_to_next = 0;
        }
        if (s->count_in)
            continue;
        for (t = 0; t < NSEQT; t++) {
            seq_trk_t *tr = &s->t[t];
            if (++tr->ext_ticks < ext_tps(s, t))
                continue;
            tr->ext_ticks = 0;
            if (tr->to_next == NEVER) {
                int32_t off = tr->off_q8;   /* this step's own offset, never early */
                tr->to_next = off > 0 ? (uint32_t)off : 0;
            }
        }
    }
}

/* ------------------------------------------------------------- the API --- */
void seq_init(seq_t *s, patterns_t *P, uint8_t (*par)[NTP_ALL])
{
    uint32_t i;
    uint8_t *z = (uint8_t *)s;
    int t;
    for (i = 0; i < sizeof *s; i++)
        z[i] = 0;
    s->P = P;
    s->par = par;
    s->bpm = 120.0f;
    s->ext_bpm = 120.0f;
    s->ext_held = 120.0f;
    s->clock = SEQ_CLK_RECEIVE;
    s->cue = 0xFF;
    s->req_scene = 0xFF;
    s->rng = 0x2545F491u;
    for (i = 0; i < NPUNCH_FX; i++)
        s->punch_tgt[i] = 0xFF;
    for (t = 0; t < NSEQT; t++) {
        seq_trk_t *tr = &s->t[t];
        tr->rng = 0x9E3779B9u * (uint32_t)(t + 1);
        tr->to_next = NEVER;
        tr->sub_to_next = NEVER;
        tr->st_pool_lane = 0xFF;
        tr->jump_to = 0xFF;
        tr->bq_go = 0xFF;
        s->ppat[t] = P->scene[0].pat[t] < NPATT ? P->scene[0].pat[t] : 0;
        s->pcue[t] = 0xFF;
    }
    for (t = 0; t < NTRK; t++) {
        s->player[t].arp_to_next = NEVER;
        s->player[t].arp_to_off = NEVER;
        s->player[t].roll_to_next = NEVER;
        s->player[t].sroll_to_next = NEVER;
        s->player[t].sq_to_off = NEVER;
        s->player[t].arp_since = NEVER;
        s->player[t].chord[0] = 60;   /* strum's chord until keys held together set one: a major triad */
        s->player[t].chord[1] = 64;
        s->player[t].chord[2] = 67;
        s->player[t].nchord = 3;
    }
    for (t = 0; t < NTRK; t++)
        s->gt[t].next = GEN_NONE;     /* (all zero would be "due now") */
    for (i = 0; i < NLANE; i++)
        s->lrt[i].applied = LOCK_NONE;
    s->mute = P->scene[0].mute;
    for (int k = 0; k < NKITM; k++)
        s->kmute[k] = P->scene[0].kmute[k];
    s->brain_scale = BS_MAJOR;
    s->six_to_next = NEVER;
    s->clk_to_next = 0;
    bar_len_update(s);
}

uint32_t seq_until_event(seq_t *s, uint32_t n)
{
    uint32_t m = n, mo = NEVER, e;    /* the next event; the next off (an off may wait for an event just after it) */
    int t;
    if (s->kq_r != s->kq_w || s->req_start || s->req_cont || s->req_stop || s->req_scene != 0xFF)
        return 1;                     /* keys or requests wait: play them now */
    for (t = 0; t < NTRK; t++) {      /* the players run with the transport stopped too */
        const player_t *pl = &s->player[t];
        if (s->playing && pl->arp_to_next != NEVER && pl_par(s, t, TP_P1) != pl->sp_seen)
            return 1;                 /* (a SPEED knob's turn: the arp rescheduled at it, players_follow_par; Q10) */
        if (pl->arp_to_next != NEVER && (e = pl->arp_to_next >> 8) < m)
            m = e;
        if (pl->arp_to_off != NEVER && (e = pl->arp_to_off >> 8) < mo)
            mo = e;
        if (pl->roll_to_next != NEVER && (e = pl->roll_to_next >> 8) < m)
            m = e;
        if (pl->sroll_to_next != NEVER && (e = pl->sroll_to_next >> 8) < m)
            m = e;
        if (pl->sq_to_off != NEVER && (e = pl->sq_to_off >> 8) < mo)
            mo = e;
    }
    for (t = 0; t < NSEQT; t++) {
        const seq_trk_t *tr = &s->t[t];
        uint32_t pend;
        for (pend = tr->off_mask; pend; pend &= pend - 1u) {   /* (the pending ones: off_mask) */
            const int k = __builtin_ctz(pend);
            if (!GEN_IS_TAG(tr->off[k].tag) && (e = tr->off[k].off_at >> 8) < mo)
                mo = e;                   /* (a generator's gate ends at the end of its stretch: no split of its own) */
        }
    }
    if (s->playing) {
        for (t = 0; t < NSEQT; t++) {
            const seq_trk_t *tr = &s->t[t];
            if (tr->to_next != NEVER && (e = tr->to_next >> 8) < m)
                m = e;
            if (tr->sub_to_next != NEVER && (e = tr->sub_to_next >> 8) < m)
                m = e;
        }
        if (s->six_to_next != NEVER && (e = s->six_to_next >> 8) < m)
            m = e;
    }
    if (mo != NEVER && mo + SEQ_NEAR < m)   /* an off on its own: on time; else it joins the event after it */
        m = mo;
    if (s->chunk_cap && m > SY_CHUNK)
        m = SY_CHUNK;
    return m ? m : 1;
}

static void dec(uint32_t *v, uint32_t dq)
{
    if (*v != NEVER)
        *v = *v > dq ? *v - dq : 0;
}

void seq_advance(seq_t *s, uint32_t k, const seq_sink_t *o)
{
    uint32_t dq = k << 8;
    int t, i, i2, guard, cap = 0;
    uint32_t m;
    lane_in_call = 1;                         /* (each track's lanes made at their first use in this call: lane_mask) */
    if (!k) {
        s->gen_q = gen_q_pending(s);          /* a new block (engine_render calls seq_advance(0) first, live and ahead) */
        for (t = 0; t < NTRK; t++)
            s->t[t].off_ahead = 0;        /* (G3: the offs this pass fills are its own; seq_keys_live skips them) */
        s->gen_n = 0;
        if (s->gen_rot_due) {                 /* the last block refused a note: the next track in the rotation goes first */
            s->gen_rot = (uint16_t)(s->gen_rot + 1u >= 840u ? 0u : s->gen_rot + 1u);   /* (840: a multiple of 1..8) */
            s->gen_rot_due = 0;
        }
    }
    gens_release_req(s, o);                   /* a panic raised on the live side (seq_keys_live), served before time moves */
    gens_restart_req(s, o);                   /* PRESET and RESET GENERATORS ask here too: the pass that owns the notes rebuilds the engine */
    s->ext_since += k;
    if (s->ext_pending)
        s->ext = 1;
    else if (s->ext && (s->ext_since > SEQ_FS / 2u || s->clock != SEQ_CLK_RECEIVE)) {   /* the clock gone for 0.5 s
                                                                                          (or not followed): internal */
        s->ext = 0;
        s->ext_lock = 0;                  /* (the clock lost: the next one locks anew; up U6, Review Focus 5) */
        if (s->playing && !s->rec_wait) {
            for (t = 0; t < NSEQT; t++)
                if (s->t[t].to_next == NEVER && !s->count_in)
                    s->t[t].to_next = 0;
            if (s->six_to_next == NEVER)
                s->six_to_next = 0;
        }
    }
    brain_follow_par(s);
    if (s->req_stop) {
        s->req_stop = 0;              /* (a Start or Continue queued after the Stop survives it: seq_stop cleared the older ones) */
        stop_now(s, o);
    }
    if (s->req_start) {
        s->req_start = 0;
        do_start(s, 1, o);
    }
    if (s->req_cont) {
        s->req_cont = 0;
        do_start(s, 0, o);
    }
    if (s->req_scene != 0xFF) {       /* a scene now */
        uint8_t next[NSEQT];
        uint32_t ch = 0;
        int k2 = s->req_scene;
        s->req_scene = 0xFF;
        if (!s->playing) {            /* (stopped: what was cued when it stopped is over, so PLAY starts this scene, not the
                                       * cue: another project's, up R1, or the one a key picked over it) */
            s->cue = 0xFF;
            for (t = 0; t < NSEQT; t++)
                s->pcue[t] = s->t[t].bq_go = 0xFF;
        }
        if (k2 < NSCENE) {
            scene_read(s, k2, next);
            if (o->scene)
                o->scene(o->ctx, k2);
            for (t = 0; t < NSEQT; t++)
                if (next[t] != s->ppat[t]) {
                    s->ppat[t] = next[t];
                    ch |= 1u << t;
                }
            if (ch && s->playing)
                restart(s, ch);
            else if (ch)
                bar_len_update(s);
        }
    }
    if (s->ext_pending)
        ext_ticks(s);
    punch_update(s, o);
    players_follow_par(s, o);
    keys_play(s, o);
    gens_release_req(s, o);           /* (a panic the keys just played: released in this call, before time moves) */
    punch_update(s, o);               /* the keys just played may have started a loop or a fill */
    if (s->playing)                   /* a scale or length changed: back in phase */
        for (t = 0; t < NSEQT; t++)
            resync(s, t);
    /* move time */
    for (t = 0; t < NSEQT; t++) {
        seq_trk_t *tr = &s->t[t];
        dec(&tr->to_next, dq);
        dec(&tr->sub_to_next, dq);
        if (t < NTRK)
            for (m = s->ksub[t]; m; m &= m - 1u)
                dec(&s->krt[t][__builtin_ctz(m)].sub, dq);
        tr->age += dq;
        for (m = tr->off_mask; m; m &= m - 1u)   /* (the pending ones: off_mask) */
            dec(&tr->off[__builtin_ctz(m)].off_at, dq);
    }
    s->six_since = s->six_since < NEVER - dq ? s->six_since + dq : NEVER - 1u;
    if (s->playing && s->six_cur && !s->six_moved && six_q8(s) != s->six_cur)
        s->six_moved = 1;             /* (a tempo inside the sixteenth: its tick reschedules the arps, six_tick) */
    for (t = 0; t < NTRK; t++) {
        s->player[t].arp_since = s->player[t].arp_since < NEVER - dq ? s->player[t].arp_since + dq : NEVER;
        dec(&s->player[t].arp_to_next, dq);
        dec(&s->player[t].arp_to_off, dq);
        dec(&s->player[t].roll_to_next, dq);
        dec(&s->player[t].sroll_to_next, dq);
        dec(&s->player[t].sq_to_off, dq);
        s->player[t].sroll_left = s->player[t].sroll_left > dq ? s->player[t].sroll_left - dq : 0;
    }
    for (i = 0; i < 8; i++)
        if (s->rec_note[i])
            s->rec_age[i] += dq;
    dec(&s->six_to_next, dq);
    for (t = 0; t < NTRK; t++)        /* (signed, no saturation: a late tick keeps its lateness) */
        if (s->gt[t].next != GEN_NONE)
            s->gt[t].next -= (int32_t)dq;
    if (!s->ext && s->clock == SEQ_CLK_SEND)     /* the clock waits for a stretch's end (its byte leaves after the render anyway):
                                       * not clamped, so a late tick keeps its lateness and the next is on time */
        s->clk_to_next -= (int32_t)dq;
    /* fire what is due */
    SQ_T(qf);
    for (guard = 0; guard < 8; guard++) {
        int fired = 0;
        if (s->playing && s->six_to_next < SEQ_DUE) {   /* the sixteenth first: its bar may restart tracks */
            SQ_T(q0);
            six_tick(s, o);
            SQ_ADD(0, q0);
            fired = 1;
        }
        for (i2 = 0; i2 < NSEQT; i2++) {       /* the aux tracks first, then the FOLLOW track: their steps set what
                                                * the others hear */
            seq_trk_t *tr;
            int src = brain_src(s), k = i2 - (NSEQT - NTRK);
            t = k < 0 ? NTRK + i2 : src < 0 ? k : k == 0 ? src : k <= src ? k - 1 : k;
            tr = &s->t[t];
            for (m = tr->off_mask; m; ) {      /* note-offs before a new step at the same time (the pending ones,
                                                * lowest first; the mask read again past each: as the scan was) */
                i = __builtin_ctz(m);
                if (tr->off[i].off_at < SEQ_DUE) {
                    fire_off(s, t, &tr->off[i], o);
                    fired = 1;
                }
                m = tr->off_mask & ~((2u << i) - 1u);
            }
            if (!s->playing)
                continue;
            if (tr->to_next < SEQ_DUE) {
                SQ_T(q1);
                fire_step(s, t, o);
                SQ_ADD(1, q1);
                fired = 1;
            }
            if (tr->sub_to_next < SEQ_DUE) {
                SQ_T(q2);
                fire_sub(s, t, o);
                SQ_ADD(2, q2);
                fired = 1;
            }
        }
        for (t = 0; t < NTRK; t++) {
            player_t *pl = &s->player[t];
            if (pl->arp_to_off < SEQ_DUE) {
                arp_off(s, t, o);
                fired = 1;
            }
            if (pl->sq_to_off < SEQ_DUE) {     /* a step's notes end (before the arp's next note) */
                step_arp_end(s, t, o);
                fired = 1;
            }
            if (pl->arp_to_next < SEQ_DUE) {
                s->quiet = pl->quiet && pl->nheld;   /* keys from MIDI in: the arp's notes stay in (a step's go out) */
                arp_fire(s, t, o);
                s->quiet = 0;
                fired = 1;
            }
            if (pl->roll_to_next < SEQ_DUE) {
                s->quiet = pl->quiet;        /* (the maestro's roll: always a key's) */
                roll_fire(s, t, o);
                s->quiet = 0;
                fired = 1;
            }
            if (pl->sroll_to_next < SEQ_DUE) {
                step_roll_fire(s, t, o);
                fired = 1;
            }
        }
        if (!fired)
            break;
    }
    SQ_ADD(6, qf);
    if (s->playing && s->gen_mask)    /* after the loop: at most GEN_CAP ticks a track a call, the rest carried */
        gen_ticks(s, o);
    if (s->playing && !s->ext && s->clock == SEQ_CLK_SEND && s->clk_to_next < (int32_t)SEQ_DUE) {
        midi(o, 0xF8, 0, 0);
        s->clk_to_next += (int32_t)(six_q8(s) / 6u);   /* 24 ppqn */
    }
    /* the smooth things: bends (each stretch: the synth glides them across its chunks) and lock ramps (each chunk) */
    for (t = 0; t < NSEQT; t++)
        bend_tick(s, t, k, o);
    cap |= locks_tick(s, k, o);
    lane_masks_ok = lane_in_call = 0;
    punch_update(s, o);
    s->chunk_cap = (uint8_t)cap;
    if (!s->playing && !s->ext)
        s->clk_to_next = 0;
}

/* the players' notes due now (a key's first: an arp aligned to now, a roll's first note): seq_advance's own loop,
 * the players only */
static void players_due(seq_t *s, const seq_sink_t *o)
{
    for (int t = 0; t < NTRK; t++) {
        player_t *pl = &s->player[t];
        if (pl->arp_to_off < SEQ_DUE)
            arp_off(s, t, o);
        if (pl->sq_to_off < SEQ_DUE)
            step_arp_end(s, t, o);
        if (pl->arp_to_next < SEQ_DUE) {
            s->quiet = pl->quiet && pl->nheld;
            arp_fire(s, t, o);
            s->quiet = 0;
        }
        if (pl->roll_to_next < SEQ_DUE) {
            s->quiet = pl->quiet;
            roll_fire(s, t, o);
            s->quiet = 0;
        }
        if (pl->sroll_to_next < SEQ_DUE)
            step_roll_fire(s, t, o);
    }
}

void seq_keys_live(seq_t *s, uint32_t lead, const seq_sink_t *o)
{
    if (s->kq_r == s->kq_w)
        return;
    s->live_lead = lead;
    punch_update(s, o);
    keys_play(s, o);
    punch_update(s, o);               /* (as seq_advance: the keys may have started a loop or a fill) */
    players_due(s, o);
    s->live_lead = 0;
}

void seq_start_at(seq_t *s, int trk, int step)
{
    s->req_at_trk = (uint8_t)(trk >= 0 && trk < NSEQT ? trk : 0);
    s->req_at = (int16_t)(step > 0 && step < NSTEP ? step : 0);
    s->req_start = 1;
}
void seq_start(seq_t *s, int from_start)
{
    s->req_at = 0;
    if (from_start)
        s->req_start = 1;
    else
        s->req_cont = 1;
}
void seq_stop(seq_t *s)
{
    /* only the requests older than this Stop are cancelled: a Start or Continue queued after it, before seq_advance
     * serves the Stop (a host's Stop, Song Position and Continue in one block), survives (upstream 6d792ff) */
    s->req_start = s->req_cont = 0;
    s->req_stop = 1;
}
void seq_continue(seq_t *s) { s->req_cont = 1; }
void seq_ext_clock(seq_t *s)
{
    if (s->clock == SEQ_CLK_RECEIVE)
        s->ext_pending++;
}

void seq_cue_scene(seq_t *s, int scene, int at_end)
{
    if (scene < 0 || scene >= NSCENE)
        return;
    if (s->playing) {
        s->cue_end = (uint8_t)(at_end != 0);
        s->cue = scene == s->scene ? 0xFF : (uint8_t)scene;   /* the scene playing: no cue */
    } else
        s->req_scene = (uint8_t)scene;
}

int seq_cue_left(const seq_t *s)
{
    if (!s->playing || s->cue >= NSCENE || s->cue == s->scene || song_plays(s))
        return -1;
    if (!s->cue_end)                                  /* the sixteenths fired before the next bar line's */
        return (int)((16u - (s->step_tick & 15u)) & 15u);
    return s->bar_six >= s->bar_len ? 0 : (int)(s->bar_len - s->bar_six);
}

void seq_set_scene(seq_t *s, int scene)
{
    if (scene >= 0 && scene < NSCENE)
        s->req_scene = (uint8_t)scene;
}

void seq_cue_pattern(seq_t *s, int trk, int pat)
{
    if (trk < 0 || trk >= NSEQT || pat < 0 || pat >= NPATT)
        return;
    if (s->playing)
        s->pcue[trk] = (uint8_t)pat;
    else {
        s->pcue[trk] = 0xFF;          /* (one cued when it stopped: this pick is over it, up R1 fix) */
        s->ppat[trk] = (uint8_t)pat;
        if (trk == 0)
            bar_len_update(s);
    }
}

void seq_key(seq_t *s, int trk, int note, int on, int vel) { key_queue(s, KQ_KEY, trk, note, on, vel); }
void seq_key_midi(seq_t *s, int trk, int note, int on, int vel) { key_queue(s, KQ_MIDI, trk, note, on, vel); }
void seq_key_all_off(seq_t *s, int trk) { key_queue(s, KQ_ALLOFF, trk, 0, 0, 0); }
void seq_key_panic(seq_t *s, int trk) { key_queue(s, KQ_ALLOFF, trk, 0, 1, 0); }
void seq_midi_notes_off(seq_t *s) { key_queue(s, KQ_FLUSH, 0, 0, 0, 0); }
void seq_brain_key(seq_t *s, int note, int on) { key_queue(s, KQ_BRAIN, AUX_BRAIN, note, on, 0); }

void seq_punch_key(seq_t *s, int fx, int on, int target_trk)
{
    if (!PX_VALID(fx))
        return;
    key_queue(s, KQ_PUNCH, target_trk >= 0 && target_trk < NTRK ? target_trk : 15, fx, on, 0);
}

void seq_maestro_record(seq_t *s, int trk, const uint8_t *notes, int n)
{
    player_t *pl;
    int i;
    if (trk < 0 || trk >= NTRK)
        return;
    pl = &s->player[trk];
    if (n > SN * 2)
        n = SN * 2;
    pl->nchord = 0;
    for (i = 0; i < n; i++)
        pl->chord[i] = notes[i];
    pl->nchord = (uint8_t)n;
}

void seq_rec(seq_t *s, int on)
{
    s->rec = (uint8_t)(on != 0);
    s->rec_wait = (uint8_t)(on == 2 && !s->playing);
}

int seq_rec_pos(const seq_t *s, int trk)
{
    const seq_trk_t *tr;
    const tpat_t *tp;
    uint32_t L;
    if (trk < 0 || trk >= NSEQT)
        return 0;
    tr = &s->t[trk];
    tp = tpat(s, trk);
    if (!s->playing || !tr->started)
        return 0;
    L = tr->step_q8 ? tr->step_q8 : seq_step_q8(s, trk);
    if (tr->age < s->ahead) {         /* (the look-ahead: the step has not sounded yet; the one before is heard) */
        uint32_t age = tr->age + L - s->ahead;
        return age > L / 2u ? tr->pos : loop_before(tp, tr->pos);
    }
    return tr->age - s->ahead > L / 2u ? loop_after(tp, tr->pos, 0) : tr->pos;
}

void seq_rec_knob(seq_t *s, int trk, int param, int val)
{
    int k;
    if (trk < 0 || trk >= NSEQT || BAKE_SRC(s, trk))
        return;
    k = lane_alloc(s->P->lane, trk, s->ppat[trk], param);
    if (k < 0)
        return;
    s->P->lane[k].val[seq_rec_pos(s, trk)] = (uint8_t)(val > 254 ? 254 : val < 0 ? 0 : val);
}

int seq_step_rec(seq_t *s, int trk, int step, int note, int vel)
{
    step_t *st;
    int i;
    if (trk < 0 || trk >= NSEQT || step < 0 || step >= NSTEP || note < 1 || note > 127)
        return 0;
    st = &tpat(s, trk)->st[step];
    if (is_drum(s, trk)) {
        if (step_empty(st)) {
            st->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
            st->len = 0;
        }
        if (!kit_add(st, note))
            return 0;
        kit_rec_fresh(s, trk, step, note);
        return 1;
    }
    if (step_empty(st)) {
        st->note[0] = (uint8_t)note;
        st->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
        st->len = 0;
        return 1;
    }
    for (i = 0; i < SN; i++)
        if (st->note[i] == note)
            return 0;
    for (i = 0; i < SN; i++)
        if (!st->note[i]) {
            st->note[i] = (uint8_t)note;
            return 1;
        }
    return 0;
}

int seq_step_add_notes(seq_t *s, int trk, int step, const uint8_t *notes, int n, int vel)
{
    step_t *st;
    int i, k = 0;
    if (trk < 0 || trk >= NSEQT || step < 0 || step >= NSTEP)
        return 0;
    st = &tpat(s, trk)->st[step];
    for (i = 0; i < n; i++)
        if (is_drum(s, trk))
            kit_toggle(st, notes[i]);
        else
            step_toggle_note(st, notes[i]);
    if (vel > 0 && !step_empty(st))
        st->vel = (uint8_t)(vel > 127 ? 127 : vel);
    if (is_drum(s, trk))
        return __builtin_popcount(kit_mask(st));
    for (i = 0; i < SN; i++)
        k += st->note[i] != 0;
    return k;
}

void seq_bar_go(seq_t *s, int trk, int go, int from, int to)
{
    seq_trk_t *tr = &s->t[trk];
    tpat_t *tp = tpat(s, trk);
    if (!tr->started || tr->to_next == NEVER) {       /* stopped: the loop now */
        tr->bq_go = 0xFF;
        tp->lstart = (uint8_t)from;
        tp->lend = (uint8_t)to;
        return;
    }
    tr->bq_f = (uint8_t)from;
    tr->bq_e = (uint8_t)to;
    tr->bq_go = (uint8_t)go;
}

#if MOD_SONG
/* ---- the per-scene bake (song machine Task 4): see seq.h seq_bake_arm ---- */
int seq_bake_arm(seq_t *s, int trk, int pat, int steps)
{
    int k;
    if (s->bk_st != BK_IDLE || !s->playing || trk < 0 || trk >= MACH_NTRK || pat < 0 || pat >= NPATT || steps < 1 ||
        steps > NSTEP || !mach_scene(&s->P->mach, s->scene) || !(gen_runs(s, trk)
#if SONG_LIVE
                                                                  || arp_lead(s, trk)   /* (the arp lead: arp_bake) */
#endif
                                                                  ))
        return 0;
    s->bk_trk = (uint8_t)trk;
    s->bk_pat = (uint8_t)pat;
    s->bk_steps = (uint8_t)steps;
    s->bk_sc = s->scene;
    s->bk_pl = (uint8_t)gen_eff(s, trk);
#if FUG_BAKE
    s->bk_mask = (uint8_t)(1u << trk), s->bk_fg = 0;   /* (fugue Task 13: the mask's one-bit case) */
    s->bk_mp[trk] = (uint8_t)pat, s->bk_mpl[trk] = s->bk_pl;
#endif
    for (k = 0; k < NDRUM; k++) {
        s->bk_vl[k] = (int8_t)lane_find(s->P->lane, trk, pat, (int)(LANE_VEL0 + (unsigned)k));
        s->bk_hl[k] = (int8_t)lane_find(s->P->lane, trk, pat, (int)(LANE_HIT0 + (unsigned)k));
    }
    for (k = 0; k < 8; k++) {                 /* a roll of k + 2 hits: the entry {multiply k + 1} the caller interned */
        int h;
        for (h = 0; h < NHIT; h++) {
            const hit_t *e = &s->P->hit[h];
            if (!e->cond && e->comp == SC_MULTIPLY && e->cval == k + 1 && !e->comp2 && !e->cval2)
                break;
        }
        s->bk_hix[k] = (int8_t)(h < NHIT ? h : -1);
    }
    for (k = 0; k < SN; k++)
        s->bk_ho[k].used = 0;
    s->bk_drop = 0;
    s->bk_full = 0;
    s->bk_cur = 0xFF;
    __asm__ volatile("" ::: "memory");      /* (the fields before the state: the interrupt reads them once it sees BK_ARMED) */
    s->bk_st = BK_ARMED;
    return 1;
}
#if FUG_BAKE
int seq_bake_arm_ok(const seq_t *s, unsigned mask, uint32_t s0)
{
    if (s->bk_st != BK_IDLE || !s->playing || !mask || mask >> MACH_NTRK || !mach_scene(&s->P->mach, s->scene))
        return 0;
    for (int t = 0; t < MACH_NTRK; t++)
        if (mask >> t & 1u && (gen_eff(s, t) != PL_FUGUE || !gen_runs(s, t)))
            return BK_R_VOICE - t;                   /* (T13 fix M6: each refusal its reason; this voice) */
    if ((int32_t)(s0 - (s->step_tick + 1u)) < 0)
        return BK_R_LATE;                            /* (the window's start passed since fug_bake_at found it) */
    return 1;
}
int seq_bake_arm_mask(seq_t *s, unsigned mask, const uint8_t pat[MACH_NTRK], int steps, uint32_t s0)
{
    int r;
    if (steps < 1 || steps > NSTEP)
        return 0;
    for (int t = 0; t < MACH_NTRK; t++)
        if (mask >> t & 1u && pat[t] >= NPATT)
            return 0;
    if ((r = seq_bake_arm_ok(s, mask, s0)) != 1)
        return r;
    for (int t = 0; t < MACH_NTRK; t++)
        s->bk_mp[t] = pat[t], s->bk_mpl[t] = (uint8_t)gen_eff(s, t);
    s->bk_mask = (uint8_t)mask, s->bk_fg = 1;
    s->bk_trk = 0xFF;                                /* (no one track: the arp's and the kit's paths never match) */
    s->bk_pat = 0;
    s->bk_steps = (uint8_t)steps;
    s->bk_sc = s->scene;
    s->bk_pl = PL_FUGUE;
    s->bk_s0 = s0;
    for (int k = 0; k < SN; k++)
        s->bk_ho[k].used = 0;
    s->bk_drop = 0;
    s->bk_full = 0;
    s->bk_cur = 0xFF;
    s->bk_why = 0;
    __asm__ volatile("" ::: "memory");      /* (the fields before the state: the interrupt reads them once it sees BK_ARMED) */
    s->bk_st = BK_ARMED;
    return 1;
}
#endif
int seq_bake_state(const seq_t *s) { return s->bk_st; }
void seq_bake_clear(seq_t *s) { s->bk_st = BK_IDLE; }
#endif

#if MOD_SONG && SONG_LIVE
/* ---- the pictures' view (song machine Task 17; seq.h seq_sg_view) ----
 * One copy of the track's engine words, of a Bass's (the Chords' chord names: its progression), the conductor's chord and
 * quality, the track's cursor, the transport and the key, read as seq_gen_snap's (gen_snap_read: twice, a barrier before
 * each read, at most four tries); the view is made from the copy alone. */
typedef struct { gen_rt_t g, b; uint32_t chord, s, tick; uint16_t scb; uint8_t play, q, k, key; } sgv_raw_t;
typedef char sgv_raw_packed[offsetof(sgv_raw_t, chord) == 2 * sizeof(gen_rt_t) && offsetof(sgv_raw_t, play) ==
                            2 * sizeof(gen_rt_t) + 14u && sizeof(gen_rt_t) <= 255u ? 1 : -1];
_Static_assert(NSL == 6, "the view's lanes: style.h's");
static int sgv_unpack(uint32_t w, uint8_t *n)       /* a chord word's notes, low to high */
{
    int k = 0;
    for (int i = 0; i < 4; i++)
        if (w >> (8 * i) & 0xFFu)
            n[k++] = (uint8_t)(w >> (8 * i) & 0xFFu);
    return k;
}
/* the chord a Bass's bar plays (bas_chord), the next one, the bar in the progression */
static void sgv_chord(const gen_bas_t *b, int key, sg_view_t *o)
{
    int first, ci = bas_chord(b, b->bar, &first);
    sg_chord_t c = {b->prd[ci], b->prq[ci], b->prb[ci]};
    o->chord_root = (uint8_t)(sg_chord_root(&c, key) % 12);
    o->chord_q = b->prq[ci];
    o->chord_deg = b->prd[ci];
    o->cw = b->cw[ci];
    if (first)
        o->flags |= SGV_FIRST;
    if (b->np > 1) {
        ci = (ci + 1) % b->np;
        c = (sg_chord_t){b->prd[ci], b->prq[ci], b->prb[ci]};
        o->next_root = (uint8_t)(sg_chord_root(&c, key) % 12);
        o->next_q = b->prq[ci];
    }
    o->bars = (uint8_t)(b->len ? b->len : 1u);
    o->bar = (uint8_t)(b->bar % o->bars);
}
#ifdef SGV_HOST_TORN                                 /* (seq.h: the host's) */
int seq_sg_torn;                                     /* (host.c sgtorn 1: every copy torn, as four interrupts in a row) */
#define SGV_TORN_NOW seq_sg_torn
#else
#define SGV_TORN_NOW 0
#endif
static int sgv_bas_ok(const gen_rt_t *g) { return g->ready && g->pl == PL_BASS && g->bas.np && g->bas.bar != BAS_NONE; }
#if SEQ_FUGUE
/* the fugue's view (fugue Task 6; seq.h): one copy of the slot of the bar of track t's sixteenth (the sounding one: read
 * from the copy's own sixteenth, once more when a line passed between the slot's choice and the copy) with its tags
 * (written with it, in the slice that ends its build) and position, then packed: the notes into cell[0..3], the lengths
 * into cell[4], cell[5], note, meta (contiguous: the asserts). The transport and the scene are read as they are; the
 * chord is named in the key and scale the slot was built in (its pos[2]; fugue T6 fix 1: the hook's) */
typedef struct { uint32_t s, tb; fg_bar_t b; uint8_t tsc, tvm, pos[3]; } sgv_fug_t;
typedef char sgv_fug_packed[offsetof(sgv_fug_t, pos) == 8u + sizeof(fg_bar_t) + 2u && offsetof(sg_view_t, note) ==
                            offsetof(sg_view_t, cell) + 96u && offsetof(sg_view_t, meta) == offsetof(sg_view_t, note) + 16u
                            ? 1 : -1];
/* one consistent copy of track t's sixteenth and slot sl with its tags into r: 1, 0 torn four times */
static __attribute__((noinline)) int sgv_fug_copy(const seq_t *s, int t, unsigned sl, sgv_fug_t *r)
{
    const fug_t *f = &s->fug;
    gen_span_t sp[6];
    sp[0] = (gen_span_t){(const uint8_t *)&s->gt[t].s, 4};
    sp[1] = (gen_span_t){(const uint8_t *)&f->tb[sl], 4};
    sp[2] = (gen_span_t){(const uint8_t *)&f->tab[sl], sizeof(fg_bar_t)};
    sp[3] = (gen_span_t){&f->tsc[sl], 1};
    sp[4] = (gen_span_t){&f->tvm[sl], 1};
    sp[5] = (gen_span_t){f->tpos[sl], 3};
    return gen_snap_read(sp, 6, (uint8_t *)r) && !SGV_TORN_NOW;
}
static __attribute__((noinline)) int sgv_fugue(const seq_t *s, int t, sg_view_t *o)
{
    sgv_fug_t r;
    uint8_t *d = (uint8_t *)o + offsetof(sg_view_t, cell);
    const uint8_t *nt = (const uint8_t *)r.b.note, *ln = (const uint8_t *)r.b.len;
    unsigned sl = FUG_NSLOT;
    int q, rt, ch;
    r.s = 0;
    for (int i = 0; i < 2 && sl != (r.s >> 4) % FUG_NSLOT; i++)   /* (fugue T6b: bar b in slot b % 3) */
        if (!sgv_fug_copy(s, t, sl = (s->gt[t].s >> 4) % FUG_NSLOT, &r)) {
            o->flags = SGV_TORN;
            return 0;
        }
    if (r.tb != (r.s >> 4) + 1u || r.tsc != s->scene || !(r.tvm >> t & 1u))   /* (a slot not of the copy's bar: its tag) */
        return 0;
    o->pl = PL_FUGUE;
    if (s->playing)
        o->step = (uint8_t)(r.s & 15u);
    for (int i = 0; i < 64; i++)
        d[i] = nt[i], d[64 + i] = ln[i];
    for (int v = 0; v < 4; v++)
        o->notes[v] = r.b.role[v];
    o->nn = 4;
    o->bar_kind = r.b.sect, o->bar = r.pos[0], o->bars = r.pos[1];
    ch = r.b.ch[r.s >> 3 & 1u];
    if ((rt = fug_chord(r.pos[2] & 15, r.pos[2] >> 4, ch, &q)) >= 0)
        o->chord_root = (uint8_t)rt, o->chord_q = (uint8_t)q, o->chord_deg = (uint8_t)(ch & FG_CH_DEG);
    return 1;
}
#endif
int seq_sg_view(const seq_t *s, int trk, sg_view_t *o)
{
    sgv_raw_t r;
    gen_span_t sp[10];
    int t = trk < 0 ? 0 : trk, pl, bt = 0;
    __builtin_memset(o, 0, sizeof *o);
    o->step = o->chord_root = o->chord_q = o->chord_deg = o->next_root = o->next_q = SGV_NONE;
    if (trk < SGV_CONDUCTOR || trk >= NTRK)
        return 0;
    pl = trk < 0 ? PL_OFF : s->gen[t].pl;
#if SEQ_FUGUE
    if (trk >= 0 && pl == PL_FUGUE)
        return sgv_fugue(s, t, o);                   /* (the fugue's: the bar table's, fugue Task 6) */
#endif
    if (trk >= 0 && (!s->gen[t].ready || (pl != PL_GROOVE && pl != PL_BASS && pl != PL_CHORDS)))
        return 0;
    while (pl == PL_CHORDS && bt < NTRK - 1 && !sgv_bas_ok(&s->gen[bt]))   /* (the first Bass with a progression: track 1 if none) */
        bt++;
    sp[0] = (gen_span_t){(const uint8_t *)&s->gen[t], sizeof(gen_rt_t)};
    sp[1] = (gen_span_t){(const uint8_t *)&s->gen[bt], sizeof(gen_rt_t)};
    sp[2] = (gen_span_t){(const uint8_t *)&s->brain_chord, 4};
    sp[3] = (gen_span_t){(const uint8_t *)&s->gt[t].s, 4};
    sp[4] = (gen_span_t){(const uint8_t *)&s->step_tick, 4};   /* (the scene's line: the Chords' player step) */
    sp[5] = (gen_span_t){(const uint8_t *)&s->sc_bar, 2};
    sp[6] = (gen_span_t){(const uint8_t *)&s->playing, 1};
    sp[7] = (gen_span_t){(const uint8_t *)&s->brain_q, 1};
    sp[8] = (gen_span_t){(const uint8_t *)&s->gt[t].k, 1};
    sp[9] = (gen_span_t){(const uint8_t *)&s->brain_key, 1};
    if (!gen_snap_read(sp, 10, (uint8_t *)&r) || SGV_TORN_NOW) {
        o->flags = SGV_TORN;
        return 0;
    }
    o->pl = (uint8_t)pl;
    o->shift = (int8_t)(12 * ((int)(s->par[t][TP_OCT] % 5u) - 2));   /* (the main loop's own record) */
    if (r.play)
        o->step = (uint8_t)(r.s & 15u);
    if (trk < 0) {                                   /* the conductor */
        if (!r.chord)
            return 0;
        o->tick = r.k;
        o->shift = 0;
        o->nn = (uint8_t)sgv_unpack(r.chord, o->notes);
        o->chord_root = (uint8_t)((r.chord & 0xFFu) % 12u);
        o->chord_q = (uint8_t)(r.q ? r.q - 1u : (unsigned)SQ_MAJ);
        return 1;
    }
    if (!r.g.ready || r.g.pl != pl)
        return 0;
    if (pl == PL_GROOVE) {
        const gen_grv_t *g = &r.g.grv;
        const sty_fam_t *f = &STYLE[g->sty < NSTYLE ? g->sty : 0].fam[g->fam % STY_NFAM];
        unsigned sw = g->tps ? (unsigned)g->sw * 256u / g->tps : 0u;
        if (g->bar == GRV_NONE)
            return 0;
        for (int i = 0; i < g->n && i < GRV_NHIT; i++) {
            unsigned h = g->hit[i], ln = h >> 4 & 7u, rl = h >> 14 & 3u;
            if (ln < NSL)
                o->cell[ln][h & 15u] = (uint8_t)(sg_vel_class((int)(h >> 7 & 127u)) | (rl ? rl + 1u : 0u) << 4);
        }
        o->bar_kind = g->kind;
        o->bars = (uint8_t)(g->fill ? g->fill : 8u);
        o->bar = (uint8_t)(g->bar % o->bars);
        o->sty = g->sty;
        o->fam = g->fam;
        o->swl = f->swing_lanes;
        o->sw = (uint8_t)(sw > 255u ? 255u : sw);
        if (r.play)
            o->step = g->step & 15u;
    } else if (pl == PL_BASS) {
        if (!sgv_bas_ok(&r.g))
            return 0;
        __builtin_memcpy(o->note, r.g.bas.note, 16);
        __builtin_memcpy(o->meta, r.g.bas.meta, 16);
        sgv_chord(&r.g.bas, r.key, o);
        if (r.play)
            o->step = r.g.bas.step & 15u;
    } else {
        const gen_chd_t *c = &r.g.chd;
        if (c->bar == CHD_NONE)
            return 0;
        o->nn = (uint8_t)sgv_unpack(c->tr && c->tw ? c->tw : c->vw, o->notes);
        o->inv = c->vinv & 3u;
        o->flags = c->tr ? SGV_PASS : 0u;
        if (sgv_bas_ok(&r.b)) {                      /* the chord's name and numeral, the next: the Bass's progression */
            sgv_chord(&r.b.bas, r.key, o);
            o->bar = o->bars = 0;
            o->cw = 0;
            o->flags &= (uint8_t)~SGV_FIRST;
        } else if (c->cc) {                          /* none: the conductor's chord the voicing is of */
            o->chord_root = (uint8_t)((c->cc & 0xFFu) % 12u);
            o->chord_q = (uint8_t)(c->cq ? c->cq - 1u : (unsigned)SQ_MAJ);
        }
        o->step = SGV_NONE;
        if (r.play) {                                /* the player's step as chd_call counts it (its speed's), and the stab
                                                      * sounding on it (a held voice: on) */
            int st = gen_pl_step(gen_rel_at(r.tick, r.scb, r.s * GEN_TICKS + r.k), c->tps), on = c->held != 0;
            if (st >= 0)
                o->step = (uint8_t)st;
            for (int i = 0; i < 16 && !on && st >= 0; i++)
                on = (c->on >> i & 1u) && o->step >= i && o->step < i + (c->len[i] & 0x7F);
            if (on)
                o->flags |= SGV_SOUND;
        }
    }
    return 1;
}
#endif
