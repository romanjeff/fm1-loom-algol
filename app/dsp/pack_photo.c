/* SPDX-License-Identifier: MPL-2.0 */
/* PhotoSynthesis' models as patches of the packs' voice (pack_photo.h, pack.h): the shutter (68) and the flash (69)
 * since the ps plan's Task 4, the film advance (70) and the roll rewind (71) since its Task 5. The bodies are built in
 * every build, whatever its packs (the COLD names must exist in each, tests/host/cold_check.py); only a build with
 * PhotoSynthesis live calls them. The layers' gains at their maxima sum to 1 at most (pk_start's normalisation does not
 * engage). Velocity (the ps spec section 2; vel 100 the knobs' sound, the hit's own gain the drumline's): the core's
 * low-pass up to an octave more at 127 (vel_oct), the mirror's thump +3 dB, the flash's whine with vel squared.
 * pitch: +-12 semitones (64 = 0) on the core and every pitched layer.
 *
 * shutter (68): an alternating pair, the open (core a) and the close (core b). Never a motor (a swung train has none:
 * pk_voice_t ta).
 *   speed   1/1000 .. 1 s in stops (11 bands), then B. The gap a to b: the focal plane's PS_MECH_S (the mirror and the
 *           first curtain, measured) + the exposure; the leaf's the exposure (PK_PERIOD_MIN at least, the even train's
 *           floor). B tapped (a one-shot, a short step, a generator's hit): 1/2 s
 *   mech    leaf (< 64: ps leaf both ways, the close at PS_LEAF_B; a high-Q blade ring) .. focal plane (fp open, fp close;
 *           the wider body ring, lower and broader as the knob rises)
 *   mirror  the mirror's slap, the thump at both onsets (150 Hz, drop 1.5, 40 .. 70 ms; 0..0.25: 0 a rangefinder)
 *   drive   (page 2) held: the motor-drive burst, 2 .. 10 frames a second at the fastest speeds, each frame longer by
 *           its exposure (PS-SH3: a slower speed a slower burst, the close to the next open the same at every speed);
 *           synced its division. Each frame a pair, the pair's gap (8 ms at least, a tap's) its swing share (at most
 *           0.9; synced, past 0.75 onto a longer division of the same grid). Held on B: the bulb, one pair, open until the release (drumline.c photo_release)
 *           or PK_PERIOD_MAX (20 s), whichever is first
 *   sync    (page 2) off / on (a switch)
 * The noise: a 5 ms tick at 4 kHz, so a hit still reads as a click when the cache takes the core (t_shutter_no_core).
 *
 * flash (69): xenon (whine > 0): the pop (core a, a 4 ms tick on it), then the inverter's whine (the motor: sine + H2, no wander) rising
 * from PS_WHINE0 of its ready pitch on the capacitor's curve (the glide, the rest of the recharge / 3), a silent last
 * onset (lastb, no core b) at the recharge's end, the whine's 80 ms release after it. Between the pop and the whine
 * PS_PRE_S of silence (photo_pre_s; knob-free): the motor at -90 dB, its glide at its slowest, until the drumline's
 * refresh at cx->t past it (drumline.c photo_whine). A flashbulb (whine 0): one onset, the pop 5 semitones down, a fizz
 * (the noise) and a glass tink (the ring); no motor. A flash turned to the bulb while its train runs plays the bulb's
 * one onset (drumline.c photo_settle).
 *   whine    0 the bulb; 1..127 the ready pitch 3 .. 8.8 kHz (96: ~6.7 kHz) and the whine's level
 *   recharge 0.3 .. 3 s (exponential), or synced 1/8, 1/4, 1/2 note, 1 bar (pack.h div 2, 1, 9, 10)
 *   pop      the pop's size: its level, its low-pass (2.5 kHz .. open), a slight pitch drop (0 .. -1.5 st)
 *   fizz     the bulb's fizz: its level and length (0.2 .. 0.6 s)
 *   pitch    (page 2) +-12
 *   sync     (page 2) off / on
 *
 * advance (70): a lever's throw, one-shot (every trigger the whole throw; loop mode again while held): the pawl over the
 * ratchet (ps ratchet, core a), a short friction burst a click (the noise, 3 kHz), then the cock's clack (ps stop, core
 * b: lastb) PS_CLACK_S after the last click, alone striking the spring's tink (the resonator, 2.5 .. 4 kHz, Q 20 .. 40)
 * and the clack's thump (laststrike). The hand's throw (the drumline's gaps, photo_adv_gap: long first and last gaps, a
 * ramp and a jitter); with the winder an even ratchet. Never a swing (a motor's train: pk_voice_t ta)
 *   length   6 .. 24 clicks (the onsets: the clicks + 1, the clack)
 *   rate     15 .. 80 clicks a second (exponential; 64: ~35), or synced the throw's span: 1/8T, 1/8, 1/4T, 1/4, the
 *            clicks inside it and the clack on its line (ps P5 fix 1; the spec's 1/16 .. 1/32T ruff was a slow tick train)
 *   spring   the clack's level (0.8 .. 2x a click's), the tink's level and Q, the thump's
 *   pitch    +-12
 *   motor    (page 2) the winder: its whirr (the motor: 180 .. 320 Hz up the knob, the consumer winder's, the samples
 *            doc 3.3; its level) for as long as the train, and an even ratchet (a 3 % wander); 0 none, the hand
 *   sync     (page 2) off / on
 *
 * rewind (71), held: the crank turned while the key or the step is held (the sewing machine's drone: drumline.c
 * dv_drone), two onsets a turn, each the crank's half-turn (ps crank) and the friction's rasp (the noise, 1.8 kHz, its
 * length tied to the gap while held: the gap x (0.5 + 3.5 friction) to -60 dB (1 s at most), a wind with no dead air between the
 * strokes; not held, 120 ms at most, so the zip ends within 250 ms: ps P5 fix 1). A tap, a short step, a generator's hit,
 * a gated key let go within its first half-turn: one half-turn, no zip (the drumline's unit hit). Let go: the zip (ps
 * zip, core b) within 5 ms (drumline_release: pk_release_last), release 0 the sewing machine's 30 ms stop
 *   rate     0.7 .. 6 turns a second (exponential; 49: 1.6, the hand crank measured), or synced the sewing machine's eight
 *            divisions (pack_kit.h pack_band)
 *   sync     off / on (a switch)
 *   friction the rasp's level (0 .. 0.18) and length, the crank's low-pass (12 kHz .. 4 kHz)
 *   release  the zip's level (0: none, the 30 ms stop; 0.3 .. 1.2x the crank's)
 *   motor    (page 2) the motor rewind's whirr: 0 none; spinning up x 1.17 over ~2 s (the glide: the roll emptying,
 *            adcbicycle 14117's +17 %), centred on 220 Hz .. 1 kHz up the knob (on a square root), so from 203 Hz .. 925 Hz
 *            to 238 Hz .. 1.08 kHz; at 85 0.79 -> 0.93 kHz about the ruled ~0.85 kHz (the measured compact camera's
 *            0.78-0.8 -> 0.91-0.93 kHz; ps P5 fix 1); its level 0.04 .. 0.12
 *   wobble   (page 2) the rate's and the whirr's wander, 0 .. 8 %
 *   pitch    (page 2) +-12 */
#include "drumline.h"
#include "pack.h"
#include "pack_photo.h"
#include "pack_kit.h"                                 /* (the divisions' band and names) */
#include "fastmath.h"
#define SMP_PKC_ONLY                                  /* (samples.h: the cores' enum, PKC_*, not the tables) */
#include "samples.h"

#if MOD_PHOTO                                         /* (a build without the pack has no cores, and no voice) */
#define CORE(c) ((int8_t)(c))
#else
#define CORE(c) ((int8_t)-1)
#endif
#define PS_SHARE 0.9f                                 /* the burst's pair at most this share of its frame */
#define PS_SYNC_SHARE 0.75f                           /* synced, the pair's most before the frame steps up a division: the
                                                       * close to the next open a quarter of the frame at least, never a
                                                       * flam (PS-SH3) */
#define PS_HOLD_S 7.67f                               /* the slowest glide (pack.c mglide 255: 5 ms x 2^(254 / 24)) */
#define PS_QUIET (2.0f / 65535.0f)                    /* the whine before its time: -90 dB, its motor running (q16 2) */
#define LOG2_10 3.32192809f

static const uint16_t SPEED_DEN[PS_BULB] = {1000, 500, 250, 125, 60, 30, 15, 8, 4, 2, 1};
static const uint8_t FLASH_DIV[4] = {2, 1, 9, 10};      /* (pack.h div: 1/8, 1/4, 1/2 note, 1 bar) */
static const char *const FLASH_DIV_N[4] = {"1/8", "1/4", "1/2", "1 bar"};
/* a coarser division of the same grid than div (1..PK_NDIV_X): the next a burst's frame steps onto; 0: none */
static const uint8_t DIV_UP[PK_NDIV_X] = {9, 1, 2, 3, 9, 5, 6, 7, 10, 0};

/* (pack.h div: the synced advance's span, 1/8T, 1/8, 1/4T, 1/4: 167 .. 500 ms at 120 BPM, a lever's 0.2-0.4 s throw;
 * ps P5 fix 1) */
static const uint8_t ADV_DIV[4] = {6, 2, 5, 1};
#ifndef PS_RASP0                                      /* (#ifndef: pack_photo.h, the host's A/B renders) */
#define PS_RASP0 0.5f                                 /* the held rasp's length: the gap x (PS_RASP0 + PS_RASP1 friction) */
#define PS_RASP1 3.5f
#endif
#ifndef PS_WHINE_LO
#define PS_WHINE_LO 0.0013333f                        /* the flash's whine: PS_WHINE_LO + PS_WHINE_HI x the knob (flash_patch); */
#define PS_WHINE_HI 0.002f                            /* P4's 0.08 / 0.12 x 1/60: the Speedlight's whine 20 dB under its pop
                                                       * (the spec section 5; 148267 -22.9; P4's was +15.6 over it: ps P7 fix 1) */
#endif
#define PS_RASP_TAP 0.12f                             /* not held (a tap, let go: the zip's), at most this: the zip ends
                                                       * within 250 ms */

static float clamp01(float x) { return fm_clampf(x, 0.0f, 1.0f); }
static int raw(float k) { return (int)(k * 127.0f + 0.5f); }
static float semi_of(float k) { return fm_clampf((float)(raw(k) - 64) * (12.0f / 63.0f), -12.0f, 12.0f); }
static int drive_fps(int v) { return 2 + (v * 8 + 63) / 127; }   /* the shutter's drive: 2 .. 10 frames a second */
static float recharge_s(float k) { return 0.3f * fm_exp2f(k * LOG2_10); }   /* the flash's free recharge: 0.3 .. 3 s */
static int adv_clicks(int v) { return 6 + (v * 18 + 63) / 127; }   /* the advance's length: 6 .. 24 clicks */
static float adv_rate(float k) { return 15.0f * fm_exp2f(k * 2.4150375f); }   /* its rate: 15 .. 80 clicks a second */
static float rew_turns(float k) { return 0.7f * fm_exp2f(k * 3.0995356f); }   /* the rewind's: 0.7 .. 6 turns a second */
/* the velocity's octaves past vel 100 (the knobs' sound): +1 at 127, -2.2 at 40 */
static float vel_oct(const photo_cx_t *cx) { return ((float)(cx ? cx->vel : 100) - 100.0f) * (1.0f / 27.0f); }

/* the shutter: the focal plane's core 0.28, its close x PS_FP_B (0.56), thump 0.25 (+3 dB at vel 127: 0.35), ring 0.08,
 * tick 0.2 (1.2 at most: pk_start's normalisation engages only near the mirror's and the velocity's tops, by 0.84 at
 * most); the leaf's core 0.4, ring 0.036, tick 0.10 (x PS_LEAF_L: the core sets its close's level, ps P4 fix 1). Below vel
 * 100 the tick and the ring fall with it, an octave of the core's low-pass a halving (as the darkened core does: the
 * close stays under the open, the leaf's, over it, the focal plane's, at a ghost note too) */
static void shutter_patch(const float k[8], float rnd, const photo_cx_t *cx, float pr, pk_patch_t *p)
{
    const int band = photo_speed_band(raw(k[0])), focal = raw(k[1]) >= 64;
    const float vo = vel_oct(cx), mir = clamp01(k[2]), lv = fm_exp2f(fm_minf(vo, 0.0f));
    const float ex = band < PS_BULB ? 1.0f / (float)SPEED_DEN[band] : 0.5f;   /* the exposure (B tapped: 1/2 s) */
    float m = clamp01((focal ? 2.0f * k[1] - 1.0f : 2.0f * k[1]) + 0.05f * rnd);   /* (within its half) */
    float gap = ex + (focal ? PS_MECH_S : 0.0f);
    p->core_a = CORE(focal ? PKC_FP_OPEN : PKC_LEAF);
    p->core_b = CORE(focal ? PKC_FP_CLOSE : PKC_LEAF);
    p->core_gain = focal ? 0.28f : 0.4f;
    p->b_gain = focal ? PS_FP_B : PS_LEAF_B;
    p->core_lp = 9000.0f * fm_exp2f(vo);
    p->train.alt = 1;
    p->train.unit = 2;
    if (!(cx && cx->held))                            /* a tap: one exposure */
        p->train.count = 2;
    else if (band == PS_BULB) {                       /* held on B: the bulb, open until the release, or 20 s at most */
        gap = PK_PERIOD_MAX;                          /* (one pair: the close at the release or at PK_PERIOD_MAX, the */
        p->train.count = 2;                           /* train's end; never a re-open, ps P4 fix 1) */
    } else {                                            /* the motor-drive burst: frames, the pair's gap their share */
        float frame;
        pk_train_t t = {0.0f, 0, 0, 0, 0.0f, 0};
        gap = fm_maxf(gap, PK_PERIOD_MIN);            /* (each frame's pair the tap's: the leaf's close 8 ms on at the
                                                       * fast speeds, as a tap's even train floors it; PS-SH3) */
        if (k[5] > 0.0f) {
            t.div = (uint8_t)(pack_band(raw(k[4])) + 1);
            frame = pk_period_s(&t, cx->bpm);
            while (gap > PS_SYNC_SHARE * frame && DIV_UP[t.div - 1]) {
                t.div = DIV_UP[t.div - 1];
                frame = pk_period_s(&t, cx->bpm);
            }
            p->train.div = t.div;
        } else {
            /* the motor drive's cycle: its frame and the exposure (a camera's transport, then the exposure: the close to
             * the next open the same at every speed, a slower speed a slower burst; PS-SH3) */
            frame = fm_maxf(1.0f / (float)drive_fps(raw(k[4])) + ex, gap * (1.0f / PS_SHARE));
            p->train.rate_hz = 1.0f / frame;
        }
        p->swing = fm_minf(gap / frame, PS_SHARE);
        gap = 0.0f;
    }
    if (gap > 0.0f)
        p->train.rate_hz = 1.0f / gap;
    p->thump_hz = 150.0f * pr;
    p->thump_drop = 1.5f;
    p->thump_gain = 0.25f * mir * fm_exp2f(0.5f * fm_minf(vo, 1.0f));
    p->thump_len = 0.04f + 0.03f * mir;
    p->res_hz = (focal ? 3000.0f * fm_exp2f(-m) : 4500.0f * fm_exp2f(-0.4f * m)) * pr;
    p->res_q = focal ? 12.0f - 6.0f * m : 30.0f;
    p->res_gain = (focal ? 0.08f : 0.06f * PS_LEAF_L) * lv;
    p->res_kick = focal ? 2.5f : 1.0f;                /* (struck: x 6 the usual, the body; the leaf's light, x 3) */
    p->noise_hz = 4000.0f * pr;
    p->noise_bw = 1.5f;
    p->noise_len = 0.005f;
    p->noise_gain = (focal ? 0.2f : 0.17f * PS_LEAF_L) * lv;
}

/* the flash: pop 0.3 .. 0.54; the xenon's tick 0.14 (the pop, onset a: the silent last strikes nothing), so a hit whose
 * core the cache took still pops (ps P4 fix 1); the whine 0.0013 .. 0.0033 x (vel / 100)^2 (0.0054 at most); the bulb's fizz
 * 0.22, tink 0.12 */
static void flash_patch(const float k[8], float rnd, const photo_cx_t *cx, float semi, pk_patch_t *p)
{
    const int w = raw(k[0]);
    const float pop = clamp01(k[2] + 0.1f * rnd), pr = fm_exp2f(semi * (1.0f / 12.0f));
    p->core_a = CORE(PKC_POP);
    p->core_gain = 0.3f + 0.24f * pop;
    p->core_lp = 2500.0f * fm_exp2f(3.0f * pop + vel_oct(cx));
    p->semi = semi - 1.5f * pop;
    if (!w) {                                         /* the flashbulb: one onset, a fizz and a tink */
        const float fz = clamp01(k[3] + 0.1f * rnd);
        p->semi -= 5.0f;
        p->train.count = p->train.unit = 1;
        p->noise_hz = 4500.0f * pr;
        p->noise_bw = 0.8f;
        p->noise_len = 0.2f + 0.4f * fz;
        p->noise_gain = 0.22f * fz;
        p->res_hz = 5000.0f * pr;
        p->res_q = 30.0f;
        p->res_gain = 0.12f;
        p->res_kick = 1.0f;
        return;
    }
    {
        const float v = (float)(cx ? cx->vel : 100) * 0.01f, bpm = cx ? cx->bpm : 120.0f;
        float gap, pre, ready = 3000.0f * fm_exp2f((float)(w - 1) * (1.5525f / 126.0f)) * (1.0f + 0.02f * rnd) * pr;
        p->train.count = p->train.unit = 2;
        p->lastb = 1;                                 /* (core b none: the last onset silent, the train's end) */
        p->noise_hz = 2500.0f * pr;                   /* the tick: 4 ms, broad, about 2.5 kHz */
        p->noise_bw = 2.0f;
        p->noise_len = 0.004f;
        p->noise_gain = 0.14f;
        if (k[5] > 0.0f)
            p->train.div = FLASH_DIV[raw(k[1]) * 4 / 128];
        else
            p->train.rate_hz = 1.0f / recharge_s(k[1]);
        gap = pk_period_s(&p->train, bpm);
        pre = photo_pre_s(gap);
        p->motor_hz = ready;
        /* (its start so that the hold's slow glide leaves it at PS_WHINE0 of the target at pre) */
        p->motor_hz0 = ready * (1.0f - (1.0f - PS_WHINE0) * fm_expf(pre * (1.0f / PS_HOLD_S)));
        if (cx && cx->t + 0.5f / PK_SR >= pre) {      /* (half a sample's grace: the drumline's time is in samples) */
            p->motor_gain = (PS_WHINE_LO + PS_WHINE_HI * (float)(w - 1) * (1.0f / 126.0f)) * v * v;
            p->mglide_s = (gap - pre) * (1.0f / 3.0f);
        } else {
            p->motor_gain = PS_QUIET;
            p->mglide_s = PS_HOLD_S;
        }
        p->motor_att = 0.02f;
        p->motor_rel = 0.08f;
    }
}

/* the advance: the click 0.34, the clack x 0.8 .. 2 (0.68 at most), the tink 0.1, the thump 0.06 (+3 dB at vel 127),
 * the friction 0.05, the whirr 0.1 (0.99 at most) */
static void adv_patch(const float k[8], float rnd, const photo_cx_t *cx, float pr, pk_patch_t *p)
{
    const float sp = clamp01(k[2] + 0.1f * rnd), mo = clamp01(k[4]), vo = vel_oct(cx);
    p->core_a = CORE(PKC_RATCHET);
    p->core_b = CORE(PKC_STOP);
    p->core_gain = 0.34f;
    p->b_gain = 0.8f + 1.2f * sp;
    p->core_lp = 8000.0f * fm_exp2f(vo);
    p->train.count = p->train.unit = (uint8_t)(adv_clicks(raw(k[0])) + 1);
    p->lastb = p->laststrike = 1;
    p->train.rate_hz = adv_rate(k[1]);                /* (free, synced too: the drumline's gaps, photo_adv_gap) */
    p->noise_hz = 3000.0f * pr;
    p->noise_bw = 1.0f;
    p->noise_len = 0.006f;
    p->noise_gain = 0.05f;
    p->res_hz = 2500.0f * fm_exp2f(0.68f * sp) * pr;
    p->res_q = 20.0f + 20.0f * sp;
    p->res_gain = 0.1f * sp;
    p->res_kick = 2.0f;
    p->thump_hz = 120.0f * pr;
    p->thump_drop = 1.0f;
    p->thump_gain = 0.06f * sp * fm_exp2f(0.5f * fm_minf(vo, 1.0f));
    p->thump_len = 0.05f;
    if (raw(k[4]) > 0) {                              /* the winder: its whirr, an even ratchet */
        p->motor_hz = 180.0f * fm_exp2f(0.830075f * mo) * pr;
        p->motor_gain = 0.1f * mo;
        p->motor_att = 0.015f;
        p->motor_rel = 0.015f;
        p->train.jitter = 0.03f;
    }
}

/* the rewind: the crank 0.45, the zip x 0.3 .. 1.2 (0.54 at most), the rasp 0.18, the whirr 0.12 (0.84 at most) */
static void rew_patch(const float k[8], float rnd, const photo_cx_t *cx, pk_patch_t *p)
{
    const float fr = clamp01(k[2] + 0.1f * rnd), mo = clamp01(k[4]), semi = semi_of(k[6]) + 0.3f * rnd;
    const float pr = fm_exp2f(semi * (1.0f / 12.0f));
    p->core_a = CORE(PKC_CRANK);
    p->core_gain = 0.45f;
    p->core_lp = 12000.0f * fm_exp2f(vel_oct(cx) - 1.5f * fr);
    p->semi = semi;
    if (raw(k[3]) > 0) {                              /* the zip at the release (lastb: the drumline's pk_release_last) */
        p->core_b = CORE(PKC_ZIP);
        p->b_gain = 0.3f + 0.9f * clamp01(k[3]);
        p->lastb = 1;
    }
    p->train.unit = 1;                                /* (count 0: held; the drumline's unit hit, one half-turn) */
    if (k[1] > 0.0f)
        p->train.div = (uint8_t)(pack_band(raw(k[0])) + 1);
    else
        p->train.rate_hz = 2.0f * rew_turns(k[0]);
    p->train.jitter = 0.08f * clamp01(k[5] + 0.3f * fm_fabsf(rnd));
    p->noise_hz = 1800.0f * pr;
    p->noise_bw = 1.2f;
    p->noise_len = pk_period_s(&p->train, cx ? cx->bpm : 120.0f) * (PS_RASP0 + PS_RASP1 * fr);
    if (!(cx && cx->held))                            /* (a tap's; the zip's: drumline_release takes the patch again) */
        p->noise_len = fm_minf(p->noise_len, PS_RASP_TAP);
    p->noise_gain = 0.18f * fr;
    if (raw(k[4]) > 0) {                              /* the motor rewind: spinning up as the roll empties (from / to
                                                       * 1.17^-+0.5 of the knob's 220 Hz .. 1 kHz: centred there) */
        p->motor_hz0 = (220.0f + 780.0f * fm_sqrtf((float)(raw(k[4]) - 1) * (1.0f / 126.0f))) * (0.9245003f * pr);
        p->motor_hz = 1.17f * p->motor_hz0;
        p->mglide_s = 0.6f;
        p->motor_gain = 0.04f + 0.08f * mo;
        p->motor_att = 0.05f;
        p->motor_rel = 0.015f;
    }
}

float photo_adv_gap(const uint8_t *key, const uint8_t *x, int e, int count, uint32_t h, float bpm, float t)
{
    const float n = (float)(count - 2), m = fm_maxf((n - 2.0f * PS_ADV_END) / (n - 2.0f), 0.8f);
    float g, u, j, span = 0.0f;
    uint32_t r;
    if (x[1]) {                                       /* synced: the throw spans the division */
        pk_train_t s = {0.0f, 0, 0, 0, 0.0f, 0};
        s.div = ADV_DIV[key[DP_K2] >> 5 & 3];
        span = pk_period_s(&s, bpm);
        g = fm_maxf((span - PS_CLACK_S) / n, PK_PERIOD_MIN);
    } else
        g = 1.0f / adv_rate((float)key[DP_K2] * (1.0f / 127.0f));
    if (e + 1 >= count)                               /* (the clack next: synced, on the span's first line PK_PERIOD_MIN
                                                       * or more on) */
        return x[1] ? -span * fm_floorf(-(t + PK_PERIOD_MIN) / span) - t : PS_CLACK_S;
    if (x[0])                                         /* (the winder: even; the voice's own 3 % wander) */
        return g;
    u = 1.0f - 2.0f * (float)(e - 1) / (float)(count > 3 ? count - 3 : 1);   /* (+1 .. -1 across the clicks' gaps) */
    r = (h ^ (uint32_t)e * 2654435761u) * 1664525u + 1013904223u;
    j = (float)(int32_t)(r * 1664525u + 1013904223u) * (1.0f / 2147483648.0f);
    /* the first and the last click's gaps PS_ADV_END, the middle's m (0.8 at least): n gaps of 1 / rate on the average */
    g *= e == 1 || e + 2 == count ? 0.5f * (n - (n - 2.0f) * m) : m;
    return g * (1.0f + ((int32_t)h < 0 ? PS_ADV_RAMP : -PS_ADV_RAMP) * u) * (1.0f + PS_ADV_JIT * j);
}

void photo_patch(int model, const float k[8], float rnd, const photo_cx_t *cx, pk_patch_t *out)
{
    uint8_t *z = (uint8_t *)out;
    float semi;
    for (unsigned i = 0; i < sizeof *out; i++)
        z[i] = 0;
    out->core_a = out->core_b = -1;
    rnd = fm_clampf(rnd, -1.0f, 1.0f);
    if (model == DM_FLASH)
        flash_patch(k, rnd, cx, semi_of(k[4]) + 0.3f * rnd, out);
    else if (model == DM_REWIND)
        rew_patch(k, rnd, cx, out);
    else {                                            /* (the shutter, the advance: the pitch on page 1) */
        semi = semi_of(k[3]) + 0.3f * rnd;
        out->semi = semi;
        semi = fm_exp2f(semi * (1.0f / 12.0f));
        if (model == DM_SHUTTER)
            shutter_patch(k, rnd, cx, semi, out);
        else if (model == DM_ADVANCE)
            adv_patch(k, rnd, cx, semi, out);
    }
}

/* pre, then n (0..9999), then post: "1/250", "5fps", "12.0s" (one buffer, the last call's) */
static char *num_text(const char *pre, int n, const char *post)
{
    static char t[12];
    char *o = t;
    int d = n >= 1000 ? 1000 : n >= 100 ? 100 : n >= 10 ? 10 : 1;
    while (*pre)
        *o++ = *pre++;
    for (; d; d /= 10)
        *o++ = (char)('0' + n / d % 10);
    while (*post)
        *o++ = *post++;
    *o = 0;
    return t;
}

const char *photo_knob_text(int model, int k, int v, const uint8_t *key, const uint8_t *x)
{
    const float kv = (float)v * (1.0f / 127.0f);
    if (model == DM_ADVANCE && k == 0)
        return num_text("", adv_clicks(v), "");
    if (model == DM_ADVANCE && k == 1)
        return x[1] ? PACK_DIV_N[ADV_DIV[(v < 0 ? 0 : v > 127 ? 127 : v) * 4 / 128] - 1] : pack_rate_text(adv_rate(kv));
    if (model == DM_REWIND && k == 0)
        return key[DP_K2] ? PACK_DIV_N[pack_band(v)] : pack_rate_text(rew_turns(kv));
    if (model == DM_SHUTTER && k == 0) {
        int b = photo_speed_band(v);
        return b == PS_BULB ? "B" : SPEED_DEN[b] == 1 ? "1s" : num_text("1/", SPEED_DEN[b], "");
    }
    if (model == DM_SHUTTER && k == 4)
        return x[1] ? PACK_DIV_N[pack_band(v)] : num_text("", drive_fps(v), "fps");
    if (model == DM_FLASH && k == 0 && !v)
        return "bulb";
    if (model == DM_FLASH && k == 1) {
        int d;
        char *t;
        if (x[1])
            return FLASH_DIV_N[(v < 0 ? 0 : v > 127 ? 127 : v) * 4 / 128];
        d = (int)(recharge_s(kv) * 10.0f + 0.5f);   /* (tenths: 3 .. 30) */
        t = num_text("", d / 10, ".0s");
        t[2] = (char)('0' + d % 10);
        return t;
    }
    return 0;
}

int photo_switch(int model, int k)
{
    return (k == 5 && model >= DM_SHUTTER && model <= DM_ADVANCE) || (model == DM_REWIND && k == 1);
}
