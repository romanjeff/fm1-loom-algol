/* SPDX-License-Identifier: MPL-2.0 */
/* PhotoSynthesis' listening renders (the ps plan's Task 7, owner checkpoint 3; tools/render_photo.sh): the pack's models
 * through the drumline engine on the host, as BeatNick runs them (PhotoSynthesis alone and live, the real cores), dry L/R,
 * 44.1 kHz stereo 16-bit WAVs in OUTDIR. The variants come from tools/packs.py (VARIANTS["photo"]: `packs.py variants
 * photo` prints them as tab lines) in VARFILE.
 *   render_photo VARFILE OUTDIR SET [GAIN]
 * SET main: every render of the plan's list (the variants alone, a sweep per knob, a velocity sweep per sound, the
 * shutter's 12 bands, the bulb held, the 5 fps burst, the flash's whine free and synced, the rewind's rates and synced
 * releases, the 4-bar grooves at 90, 120 and 174 BPM beside the default kit, the A sides of the checkpoint-3 questions
 * and the recipe sides of the reference A/Bs); the level table (each variant against the kick, by role) in
 * OUTDIR/roles.tsv; one gain for every file (the loudest take at -1 dBFS), printed as "GAIN g". Every other SET is a B
 * side rendered by a binary built with another constant or other cores (render_photo.sh), written with the main set's
 * GAIN: clack15 (PS_CLACK_S 15 ms: the Spotmatic's event a 15th click), pre0 (PS_PRE_S 0: the whine straight after
 * the pop), end10 (PS_ADV_END 1.0: the plain ramp), rasp (PS_RASP0/1 0.3/0.9: P5's rasp), cores_old (the ratchet and the stop as P3b part 2 cut them, the zip the
 * 649339 recording), crank_synth (tools/synth_crank.py's crank), whine10 (PS_WHINE_LO/HI x sqrt 10: the flash's whine
 * ~10 dB under its pop), whine_p4 (PS_WHINE_LO/HI 0.08/0.12: P4's whine, ~16 dB over its pop; the firmware's since ps P7
 * fix 1 is the spec's ~20 dB under). levels: the level table only; check: the same, exit 1 when a variant is more than
 * 2 dB from its role (or peak-limited more than 9 dB under it) or the xenon's whine is not 20 +-3 dB under its pop;
 * probe: the measures the questions quote.
 * Each file's peak, loudest 50 ms and LUFS-I (BS.1770-4, K-weighted, gated) go to OUTDIR/files.tsv (appended). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "drumline.h"
#include "synth.h"
#include "sample.h"

#define SR 44100
#define BLK 64
#define KA 5                                            /* the variants sit on the toms' keys */
#define KB 6
static uint8_t par[NTP];
static _Alignas(16) uint8_t dmem[DRUMLINE_BYTES];
static drumline_t *dl = (drumline_t *)dmem;

typedef struct { char sound[16], variant[4]; int model, k[8], vol, pan, mode, decay, ftype, cut; } var_t;
static var_t V[16];
static int nv;

typedef struct { char name[80]; float *l, *r; long n, cap; } take_t;
static take_t T[200];
static int nt;

/* an event: at sample at, key hit with vel; len > 0: let go len samples on (a held key); 0: never let go */
typedef struct { long at; int key, vel; long len; } ev_t;

static var_t *var(const char *sound, const char *variant)
{
    int i;
    for (i = 0; i < nv; i++)
        if (!strcmp(V[i].sound, sound) && !strcmp(V[i].variant, variant))
            return &V[i];
    fprintf(stderr, "no variant %s %s\n", sound, variant);
    exit(1);
}
static void kit_default(void)
{
    int s, k;
    memset(par, 0, sizeof par);
    for (s = 0; s < DL_NSOUND; s++)
        for (k = 0; k < DP_N; k++)
            par[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
    par[TP_R] = 64;
}
static void key_set(int s, const var_t *v)
{
    int k;
    par[TP_DRUM(s, DP_MODEL)] = (uint8_t)v->model;
    for (k = 0; k < 4; k++) {
        par[TP_DRUM(s, DP_K1 + k)] = (uint8_t)v->k[k];
        par[TP_DRUMX(s, k)] = (uint8_t)v->k[4 + k];
    }
    par[TP_DRUM(s, DP_VOLUME)] = (uint8_t)v->vol;
    par[TP_DRUM(s, DP_PAN)] = (uint8_t)v->pan;
    par[TP_DRUM(s, DP_MODE)] = (uint8_t)v->mode;
    par[TP_DRUM(s, DP_DECAY)] = (uint8_t)v->decay;
    par[TP_DRUM(s, DP_FTYPE)] = (uint8_t)v->ftype;
    par[TP_DRUM(s, DP_CUT)] = (uint8_t)v->cut;
    par[TP_DRUM(s, DP_SEND1)] = par[TP_DRUM(s, DP_SEND2)] = 0;
}

static take_t *take_new(const char *name)
{
    take_t *tk = &T[nt++];
    memset(tk, 0, sizeof *tk);
    snprintf(tk->name, sizeof tk->name, "%s", name);
    return tk;
}
/* play events for total samples at bpm onto the end of tk (a fresh engine: each segment from silence) */
static void play(take_t *tk, const ev_t *ev, int nev, long total, float bpm)
{
    static float l[BLK], r[BLK], a[BLK], b[BLK];
    long t, at = tk->n;
    int i;
    total = (total + BLK - 1) / BLK * BLK;
    if (tk->n + total > tk->cap) {
        tk->cap = tk->n + total + SR;
        tk->l = realloc(tk->l, (size_t)tk->cap * sizeof(float));
        tk->r = realloc(tk->r, (size_t)tk->cap * sizeof(float));
        if (!tk->l || !tk->r) { fprintf(stderr, "out of memory\n"); exit(1); }
    }
    drumline_init(dl, par);
    drumline_tempo(bpm);
    for (t = 0; t < total; t += BLK) {
        for (i = 0; i < nev; i++)
            if (ev[i].at >= t && ev[i].at < t + BLK)
                drumline_hit(dl, ev[i].key, ev[i].vel, 0, 0, 0);
        for (i = 0; i < nev; i++) {
            long off = ev[i].at + ev[i].len;
            if (ev[i].len > 0 && off >= t && off < t + BLK)
                drumline_release(dl, ev[i].key);
        }
        memset(l, 0, sizeof l); memset(r, 0, sizeof r); memset(a, 0, sizeof a); memset(b, 0, sizeof b);
        drumline_render(dl, l, r, a, b, BLK);
        memcpy(tk->l + at + t, l, sizeof l);
        memcpy(tk->r + at + t, r, sizeof r);
    }
    tk->n += total;
}
static long S(double sec) { return (long)(sec * SR + 0.5); }
static long step_len(float bpm) { return (long)(SR * 60.0f / bpm / 4.0f); }   /* a 16th */

static double db(double x) { return 20.0 * log10(x + 1e-9); }
/* rms (both ears: sqrt of the mean of l^2 + r^2) of [from, to) seconds */
static double rms(const take_t *tk, double from, double to)
{
    long i, a = (long)(from * SR), b = (long)(to * SR);
    double s = 0.0;
    if (a < 0) a = 0;
    if (b > tk->n) b = tk->n;
    if (b <= a) return 0.0;
    for (i = a; i < b; i++)
        s += (double)tk->l[i] * tk->l[i] + (double)tk->r[i] * tk->r[i];
    return sqrt(s / (double)(b - a));
}
static double peak_in(const take_t *tk, double from, double to)
{
    long i, a = (long)(from * SR), b = (long)(to * SR);
    double p = 0.0;
    if (a < 0) a = 0;
    if (b > tk->n) b = tk->n;
    for (i = a; i < b; i++) {
        if (fabs((double)tk->l[i]) > p) p = fabs((double)tk->l[i]);
        if (fabs((double)tk->r[i]) > p) p = fabs((double)tk->r[i]);
    }
    return p;
}
static double peak_of(const take_t *tk) { return peak_in(tk, 0.0, (double)tk->n / SR); }
/* the loudest 50 ms (rms, both channels, 10 ms hops) in [from, to) seconds */
static double loud50(const take_t *tk, double from, double to)
{
    double best = 0.0, t;
    for (t = from; t + 0.05 <= to && t * SR < (double)tk->n; t += 0.01) {
        double r = rms(tk, t, t + 0.05);
        if (r > best) best = r;
    }
    return best;
}
/* LUFS-I (ITU-R BS.1770-4): the K-weighting (its shelf and high-pass at 44.1 kHz from the analog prototypes, as
 * pyloudnorm), 400 ms blocks every 100 ms, the -70 LUFS absolute and -10 LU relative gates; g the file's gain */
static double lufs(const take_t *tk, double g)
{
    const double PI = 3.14159265358979323846;
    double c[2][5], K, Vh, Vb, a0, *z;
    long nb, i, j;
    double *ms, sum = 0.0, lim;
    int ch, cnt = 0;
    float *x;
    K = tan(PI * 1681.974450955533 / SR); Vh = pow(10.0, 3.999843853973347 / 20.0); Vb = pow(Vh, 0.4996667741545416);
    a0 = 1.0 + K / 0.7071752369554196 + K * K;
    c[0][0] = (Vh + Vb * K / 0.7071752369554196 + K * K) / a0; c[0][1] = 2.0 * (K * K - Vh) / a0;
    c[0][2] = (Vh - Vb * K / 0.7071752369554196 + K * K) / a0; c[0][3] = 2.0 * (K * K - 1.0) / a0;
    c[0][4] = (1.0 - K / 0.7071752369554196 + K * K) / a0;
    K = tan(PI * 38.13547087602444 / SR);
    a0 = 1.0 + K / 0.5003270373238773 + K * K;
    c[1][0] = 1.0; c[1][1] = -2.0; c[1][2] = 1.0; c[1][3] = 2.0 * (K * K - 1.0) / a0;
    c[1][4] = (1.0 - K / 0.5003270373238773 + K * K) / a0;
    z = calloc((size_t)tk->n, sizeof(double));
    nb = tk->n < S(0.4) ? 0 : (tk->n - S(0.4)) / S(0.1) + 1;
    ms = calloc((size_t)(nb + 1), sizeof(double));
    for (ch = 0; ch < 2; ch++) {
        double s1[2][4] = {{0}};
        x = ch ? tk->r : tk->l;
        for (i = 0; i < tk->n; i++) {
            double v = (double)x[i] * g;
            int st;
            for (st = 0; st < 2; st++) {      /* (direct form I) */
                double o = c[st][0] * v + c[st][1] * s1[st][0] + c[st][2] * s1[st][1] - c[st][3] * s1[st][2] - c[st][4] * s1[st][3];
                s1[st][1] = s1[st][0]; s1[st][0] = v; s1[st][3] = s1[st][2]; s1[st][2] = o;
                v = o;
            }
            z[i] += v * v;
        }
    }
    for (j = 0; j < nb; j++) {
        double s = 0.0;
        for (i = j * S(0.1); i < j * S(0.1) + S(0.4); i++)
            s += z[i];
        ms[j] = s / (double)S(0.4);
    }
    for (j = 0; j < nb; j++)
        if (-0.691 + 10.0 * log10(ms[j] + 1e-30) > -70.0) { sum += ms[j]; cnt++; }
    if (!cnt) { free(z); free(ms); return -99.0; }
    lim = -0.691 + 10.0 * log10(sum / cnt) - 10.0;
    sum = 0.0; cnt = 0;
    for (j = 0; j < nb; j++)
        if (-0.691 + 10.0 * log10(ms[j] + 1e-30) > -70.0 && -0.691 + 10.0 * log10(ms[j] + 1e-30) > lim) { sum += ms[j]; cnt++; }
    free(z); free(ms);
    return cnt ? -0.691 + 10.0 * log10(sum / cnt) : -99.0;
}

/* ---- the kit: kick, snare, closed and open hat (the default kit's), bars of 16 steps from step 0 ---- */
static int kit_events(ev_t *ev, int n, int bars, float bpm)
{
    static const int K[] = {0, 6, 10}, SN[] = {4, 12}, H[] = {0, 2, 4, 6, 8, 10, 12};
    const long st = step_len(bpm);
    int b, i;
    for (b = 0; b < bars; b++) {
        for (i = 0; i < 3; i++) ev[n++] = (ev_t){(b * 16 + K[i]) * st, 0, i == 1 ? 100 : 127, 0};
        for (i = 0; i < 2; i++) ev[n++] = (ev_t){(b * 16 + SN[i]) * st, 1, 120, 0};
        for (i = 0; i < 7; i++) ev[n++] = (ev_t){(b * 16 + H[i]) * st, 2, (i & 1) ? 80 : 105, 0};
        ev[n++] = (ev_t){(b * 16 + 14) * st, 3, 100, 0};
    }
    return n;
}

/* a tap on a key: a one-shot's hit, a gated key let go 50 ms on (a finger's tap) */
static ev_t tap(long at, int key, int vel, const var_t *v) { return (ev_t){at, key, vel, v->mode == PM_GATED ? S(0.05) : 0}; }

/* ---- the variants alone ---- */
static void solo(const char *sound, const char *variant)
{
    ev_t ev[8];
    var_t *v = var(sound, variant);
    char name[80];
    take_t *tk;
    int n = 0, i;
    static const int VEL[4] = {127, 100, 70, 127};
    kit_default();
    key_set(KA, v);
    snprintf(name, sizeof name, "%s_%s_solo", sound, variant);
    tk = take_new(name);
    if (!strcmp(sound, "rewind")) {                    /* held 3 s, let go: the zip */
        ev[n++] = (ev_t){0, KA, 110, S(3.0)};
        play(tk, ev, n, S(4.0), 120.0f);
        return;
    }
    {
        const double gap = !strcmp(sound, "flash") && !strcmp(variant, "A") ? 2.0 : 0.9;
        for (i = 0; i < 4; i++)
            ev[n++] = tap(S(i * gap), KA, VEL[i], v);
        play(tk, ev, n, S(4 * gap + 0.8), 120.0f);
    }
}

/* ---- a sweep of one knob (0..7) on the variant's settings, a hit (or a hold) at each value ---- */
static const char *const KNOB[4][8] = {
    {"speed", "mech", "mirror", "pitch", "drive", "sync", 0, 0},
    {"whine", "recharge", "pop", "fizz", "pitch", "sync", 0, 0},
    {"length", "rate", "spring", "pitch", "motor", "sync", 0, 0},
    {"rate", "sync", "friction", "release", "motor", "wobble", "pitch", 0}};
static const char *const SOUND[4] = {"shutter", "flash", "advance", "rewind"};
static void sweep(int m, int k)
{
    static const int VAL[5] = {0, 32, 64, 96, 127}, SW[2] = {0, 127};
    const int sw = (m < 3 && k == 5) || (m == 3 && k == 1);
    const int *val = sw ? SW : VAL, nval = sw ? 2 : 5;
    const var_t *base = var(SOUND[m], m == 1 && k == 3 ? "B" : "A");   /* (the fizz: the bulb's) */
    char name[80];
    take_t *tk;
    int i;
    snprintf(name, sizeof name, "sweep_%s_%s", SOUND[m], KNOB[m][k]);
    tk = take_new(name);
    for (i = 0; i < nval; i++) {
        var_t v = *base;
        ev_t ev;
        double len;
        v.k[k] = val[i];
        kit_default();
        key_set(KA, &v);
        if (m == 3) {                                   /* the rewind: held 1.5 s, let go */
            ev = (ev_t){0, KA, 110, S(1.5)};
            len = 2.1;
        } else if (m == 0 && (k == 4 || k == 5)) {      /* the shutter's drive and sync: a held burst */
            ev = (ev_t){0, KA, 110, S(1.5)};
            len = 2.0;
        } else if (m == 1) {                            /* the flash: its recharge rings out */
            ev = tap(0, KA, 110, &v);
            len = k == 1 ? 3.6 : 2.0;
        } else {
            ev = tap(0, KA, 110, &v);
            len = m == 0 && k == 0 ? 1.4 : 1.0;
        }
        play(tk, &ev, 1, S(len), 120.0f);
    }
}

/* ---- a velocity sweep per sound: variant A at 20, 40, 60, 80, 100, 127 ---- */
static void vel_sweep(int m)
{
    static const int VEL[6] = {20, 40, 60, 80, 100, 127};
    const var_t *v = var(SOUND[m], "A");
    char name[80];
    take_t *tk;
    int i;
    snprintf(name, sizeof name, "vel_%s", SOUND[m]);
    tk = take_new(name);
    for (i = 0; i < 6; i++) {
        ev_t ev = m == 3 ? (ev_t){0, KA, VEL[i], S(1.2)} : tap(0, KA, VEL[i], v);
        kit_default();
        key_set(KA, v);
        play(tk, &ev, 1, S(m == 1 ? 2.0 : m == 3 ? 1.6 : 0.9), 120.0f);
    }
}

/* ---- the shutter at its 12 bands (1/1000 .. 1 s, then B tapped: 1/2 s), a tap each ---- */
static void bands(const char *variant)
{
    char name[80];
    take_t *tk;
    int b;
    snprintf(name, sizeof name, "shutter_bands_%s", variant);
    tk = take_new(name);
    for (b = 0; b < 12; b++) {
        var_t v = *var("shutter", variant);
        ev_t ev;
        v.k[0] = (b * 128 + 64) / 12;                   /* (the band's middle) */
        kit_default();
        key_set(KA, &v);
        ev = tap(0, KA, 110, &v);
        play(tk, &ev, 1, S(b >= 9 ? 1.6 : 0.6), 120.0f);
    }
}

/* one variant (its settings changed by f) held or tapped as given, a take of its own */
static void one(const char *name, const var_t *v, const ev_t *ev, int nev, double len, float bpm)
{
    take_t *tk = take_new(name);
    kit_default();
    key_set(KA, v);
    play(tk, ev, nev, S(len), bpm);
}

/* ---- the grooves: 4 bars beside the default kit, bar 1 variant A alone, bar 2 B alone, bars 3-4 both ---- */
typedef struct { int step, len; } part_t;
typedef struct { const char *sound; part_t a[5], b[5]; } song_t;
static const song_t SONG[4] = {
    {"shutter", {{4, 0}, {12, 0}, {-1, 0}}, {{7, 0}, {15, 0}, {-1, 0}}},            /* (the backbeat; B the off-beats) */
    {"flash",   {{0, 0}, {-1, 0}}, {{8, 0}, {-1, 0}}},                              /* (a pop and its whine a bar) */
    {"advance", {{2, 0}, {10, 0}, {-1, 0}}, {{6, 0}, {14, 0}, {-1, 0}}},
    {"rewind",  {{0, 8}, {-1, 0}}, {{8, 8}, {-1, 0}}}};                             /* (held half a bar each) */
static void groove(int m, float bpm, const char *prefix, const var_t *va, const var_t *vb)
{
    ev_t ev[256];
    const long st = step_len(bpm);
    const song_t *sg = &SONG[m];
    char name[80];
    take_t *tk;
    int n = 0, bar, i;
    kit_default();
    key_set(KA, va);
    key_set(KB, vb);
    n = kit_events(ev, n, 4, bpm);
    for (bar = 0; bar < 4; bar++) {
        for (i = 0; sg->a[i].step >= 0; i++)
            if (bar != 1)
                ev[n++] = (ev_t){(bar * 16 + sg->a[i].step) * st, KA, 110, sg->a[i].len ? sg->a[i].len * st
                                                                         : va->mode == PM_GATED ? S(0.05) : 0};
        for (i = 0; sg->b[i].step >= 0; i++)
            if (bar != 0)
                ev[n++] = (ev_t){(bar * 16 + sg->b[i].step) * st, KB, 110, sg->b[i].len ? sg->b[i].len * st
                                                                         : vb->mode == PM_GATED ? S(0.05) : 0};
    }
    snprintf(name, sizeof name, "%s%s_%d", prefix, SOUND[m], (int)bpm);
    tk = take_new(name);
    play(tk, ev, n, 64 * st + S(2.0), bpm);
}
static void kit_only(float bpm)
{
    ev_t ev[200];
    char name[80];
    take_t *tk;
    int n;
    kit_default();
    n = kit_events(ev, 0, 4, bpm);
    snprintf(name, sizeof name, "kit_only_%d", (int)bpm);
    tk = take_new(name);
    play(tk, ev, n, 64 * step_len(bpm) + S(2.0), bpm);
}

/* ---- the flash's whine synced (1/2 note: recharge 64, sync on) beside the kit, a pop on beats 1 and 3, 4 bars ---- */
static void flash_sync(float bpm)
{
    ev_t ev[256];
    var_t v = *var("flash", "A");
    const long st = step_len(bpm);
    char name[80];
    take_t *tk;
    int n, b;
    v.k[1] = 64;
    v.k[5] = 127;
    kit_default();
    key_set(KA, &v);
    n = kit_events(ev, 0, 4, bpm);
    for (b = 0; b < 8; b++)
        ev[n++] = (ev_t){b * 8 * st, KA, 110, 0};
    snprintf(name, sizeof name, "flash_sync_half_%d", (int)bpm);
    tk = take_new(name);
    play(tk, ev, n, 64 * st + S(2.0), bpm);
}
/* ---- the motor rewind (variant B: synced 1/16) held 6 steps short of 2 bars beside the kit, let go: the zip ---- */
static void rewind_sync(float bpm)
{
    ev_t ev[256];
    const long st = step_len(bpm);
    char name[80];
    take_t *tk;
    int n;
    kit_default();
    key_set(KA, var("rewind", "B"));
    n = kit_events(ev, 0, 3, bpm);
    ev[n++] = (ev_t){0, KA, 110, 26 * st};
    snprintf(name, sizeof name, "rewind_sync16_B_%d", (int)bpm);
    tk = take_new(name);
    play(tk, ev, n, 48 * st + S(1.0), bpm);
}

/* ---- the measures the questions quote (probe) ---- */
static double shut_close_db(int vel)                  /* the SLR's close against its open (heard: drumline_test.c's) */
{
    take_t *tk = take_new("probe");
    var_t v = *var("shutter", "A");
    ev_t ev = {0, KA, vel, S(0.05)};
    double po, pc;
    kit_default();
    key_set(KA, &v);
    play(tk, &ev, 1, S(0.4), 120.0f);
    po = peak_in(tk, 0.0, 0.0567);                     /* (the close 56.7 ms on: 40 ms + 1/60) */
    pc = peak_in(tk, 0.0567, 0.0867);
    free(tk->l); free(tk->r); nt--;
    return db(pc) - db(po);
}
static void probe(void)
{
    take_t *tk;
    var_t v;
    ev_t ev;
    printf("probe: the SLR 1/60's close against its open (heard): %+.1f / %+.1f / %+.1f dB at vel 40 / 100 / 127\n",
           shut_close_db(40), shut_close_db(100), shut_close_db(127));
    tk = take_new("probe");
    v = *var("rewind", "A");
    kit_default();
    key_set(KA, &v);
    ev = (ev_t){0, KA, 110, S(2.0)};
    play(tk, &ev, 1, S(2.5), 120.0f);
    printf("probe: the hand crank's zip (release %d) against the crank's strokes, peaks: %+.1f dB (zip %.1f, crank %.1f dBFS)\n",
           v.k[3], db(peak_in(tk, 2.0, 2.1)) - db(peak_in(tk, 1.0, 2.0)), db(peak_in(tk, 2.0, 2.1)), db(peak_in(tk, 1.0, 2.0)));
    free(tk->l); free(tk->r); nt--;
    tk = take_new("probe");
    v = *var("flash", "A");
    kit_default();
    key_set(KA, &v);
    ev = (ev_t){0, KA, 127, 0};
    play(tk, &ev, 1, S(2.0), 120.0f);
    printf("probe: the speedlight's whine (0.6 .. 1.1 s, rms) against its pop (its loudest 50 ms in 0.2 s), vel 127: %+.1f dB\n",
           db(rms(tk, 0.6, 1.1)) - db(loud50(tk, 0.0, 0.2)));
    free(tk->l); free(tk->r); nt--;
}

/* ---- levels: each variant alone at velocity 127 against the kick's loudest 50 ms (render_fiber.c's measure, the kit's
 * role rule: tools/gen_kits.py): a hit's loudest 50 ms in its first second (a gated key tapped: let go at 50 ms; the
 * flash's in its first 0.2 s: the pop, before the whine), a held rewind's rms from 0.6 to 3.4 s (held 3.6 s). The role:
 * tools/packs.py LEVEL_ROLE_DB, by the variant's sound; within 2 dB of it, or under it with the peak at full scale (within
 * 0.6 dB: a click whose 50 ms level cannot reach its role before its peak reaches 0 dBFS, "peak-limited"); no peak over
 * 0 dBFS. tests/host/drumline_test.c t_photo_defaults checks the same ---- */
static int levels(const char *dir, const char *roles_file)
{
    ev_t ev;
    take_t *tk;
    double ref;
    int i, bad = 0;
    FILE *f = 0, *rf = fopen(roles_file, "r");
    char line[128];
    struct { char sound[16]; double db; } role[16];
    int nr = 0;
    while (rf && fgets(line, sizeof line, rf) && nr < 16)
        if (sscanf(line, "%15s %lf", role[nr].sound, &role[nr].db) == 2)
            nr++;
    if (rf) fclose(rf);
    if (dir) {
        char p[512];
        snprintf(p, sizeof p, "%s/roles.tsv", dir);
        f = fopen(p, "w");
    }
    kit_default();
    tk = take_new("kick");
    ev = (ev_t){0, 0, 127, 0};
    play(tk, &ev, 1, S(1.0), 120.0f);
    ref = loud50(tk, 0.0, 0.5);
    printf("kick: loudest 50 ms rms %.1f dBFS, peak %.1f dBFS\n", db(ref), db(peak_of(tk)));
    free(tk->l); free(tk->r); nt--;
    printf("%-8s %-2s %6s %7s %7s %8s %6s %6s %s\n", "sound", "v", "vol", "peak", "L50", "vs kick", "role", "off", "");
    if (f) fprintf(f, "sound\tvariant\tvolume\tpeak_dbfs\tlevel_dbfs\tvs_kick_db\trole_db\toff_db\tverdict\n");
    for (i = 0; i < nv; i++) {
        const int held = !strcmp(V[i].sound, "rewind"), flash = !strcmp(V[i].sound, "flash");
        double l, pk, r = 99.0, off;
        int j, lim;
        for (j = 0; j < nr; j++)
            if (!strcmp(role[j].sound, V[i].sound))
                r = role[j].db;
        kit_default();
        key_set(KA, &V[i]);
        tk = take_new("lvl");
        ev = held ? (ev_t){0, KA, 127, S(3.6)} : tap(0, KA, 127, &V[i]);
        play(tk, &ev, 1, S(held ? 4.0 : 1.5), 120.0f);
        pk = peak_of(tk);
        l = held ? rms(tk, 0.6, 3.4) : loud50(tk, 0.0, flash ? 0.2 : 1.0);
        off = db(l) - db(ref) - r;
        lim = off < -2.0 && db(pk) > -0.6;
        bad += fabs(off) > 2.0 && !(lim && off >= -9.0);   /* (peak-limited at most 9 dB under: ps P7 fix 1) */
        bad += db(pk) > 0.0;
        printf("%-8s %-2s %6d %7.1f %7.1f %8.1f %6.1f %+6.1f %s", V[i].sound, V[i].variant, V[i].vol, db(pk), db(l),
               db(l) - db(ref), r, off, db(pk) > 0.0 ? "OVER 0 dBFS" : lim ? "under its role: peak-limited" : fabs(off) > 2.0 ? "OUT (+-2 dB)" : "ok");
        if (flash && V[i].k[0]) {                       /* (the xenon: its whine, 0.6 .. 1.1 s rms, against the pop: the
                                                         * spec's ~20 dB under, +-3; ps P7 fix 1) */
            const double w = db(rms(tk, 0.6, 1.1)) - db(l);
            bad += fabs(w + 20.0) > 3.0;
            printf("  (whine %+.1f dB against the pop%s)", w, fabs(w + 20.0) > 3.0 ? ": OUT, -20 +-3" : "");
        }
        printf("\n");
        if (f)
            fprintf(f, "%s\t%s\t%d\t%.1f\t%.1f\t%.1f\t%.1f\t%+.1f\t%s\n", V[i].sound, V[i].variant, V[i].vol, db(pk), db(l),
                    db(l) - db(ref), r, off, lim ? "peak-limited" : fabs(off) > 2.0 ? "out" : "ok");
        free(tk->l); free(tk->r); nt--;
    }
    if (f) fclose(f);
    return bad;
}

static void wav_write(const char *dir, const take_t *tk, float g)
{
    static const uint8_t hdr[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,
        0x44,0xAC,0,0,0x10,0xB1,2,0,4,0,16,0,'d','a','t','a',0,0,0,0};
    char path[512];
    FILE *f;
    long i;
    uint32_t len;
    snprintf(path, sizeof path, "%s/%s.wav", dir, tk->name);
    f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fwrite(hdr, 1, 44, f);
    for (i = 0; i < tk->n; i++) {
        int16_t s[2];
        s[0] = (int16_t)lrintf(fmaxf(-32767.0f, fminf(32767.0f, tk->l[i] * g * 32767.0f)));
        s[1] = (int16_t)lrintf(fmaxf(-32767.0f, fminf(32767.0f, tk->r[i] * g * 32767.0f)));
        fwrite(s, 2, 2, f);
    }
    len = (uint32_t)ftell(f);
    fseek(f, 4, SEEK_SET);  { uint32_t v = len - 8; fwrite(&v, 4, 1, f); }
    fseek(f, 40, SEEK_SET); { uint32_t v = len - 44; fwrite(&v, 4, 1, f); }
    fclose(f);
}

/* ---- the A sides of the checkpoint-3 questions, and the recipe sides of the reference A/Bs (main); the B sides
 * (the other binaries: SET) ---- */
static void three_throws(const char *name, var_t v)
{
    ev_t ev[3] = {{0, KA, 110, 0}, {S(1.0), KA, 110, 0}, {S(2.0), KA, 110, 0}};
    one(name, &v, ev, 3, 2.8, 120.0f);
}
static void slr_taps(const char *name)
{
    var_t v = *var("shutter", "A");
    ev_t ev[3] = {{0, KA, 100, S(0.05)}, {S(0.8), KA, 100, S(0.05)}, {S(1.6), KA, 100, S(0.05)}};
    one(name, &v, ev, 3, 2.2, 120.0f);
}
static void flash_two(const char *name)
{
    var_t v = *var("flash", "A");
    ev_t ev[2] = {{0, KA, 110, 0}, {S(2.0), KA, 110, 0}};
    one(name, &v, ev, 2, 4.0, 120.0f);
}
static void crank_held(const char *name, var_t v, double hold)
{
    ev_t ev = {0, KA, 110, S(hold)};
    one(name, &v, &ev, 1, hold + 0.8, 120.0f);
}
static void span_groove(const char *name, int sync)
{
    ev_t ev[256];
    var_t v = *var("advance", "A");
    const long st = step_len(120.0f);
    take_t *tk;
    int n, b;
    if (sync) {
        v.k[1] = 48;                                   /* (rate 32..63 synced: the span 1/8) */
        v.k[5] = 127;
    }
    kit_default();
    key_set(KA, &v);
    n = kit_events(ev, 0, 4, 120.0f);
    for (b = 0; b < 4; b++) {
        ev[n++] = (ev_t){(b * 16 + 2) * st, KA, 110, 0};
        ev[n++] = (ev_t){(b * 16 + 10) * st, KA, 110, 0};
    }
    tk = take_new(name);
    play(tk, ev, n, 64 * st + S(1.5), 120.0f);
}
static void questions_b(const char *set)
{
    if (!strcmp(set, "clack15")) {                    /* q1 B: the 1413.5 ms event a 15th click, the clack 15 ms on */
        var_t v = *var("advance", "A");
        v.k[0] = 62;                                   /* (15 clicks) */
        three_throws("q1_clack_B_15clicks_15ms", v);
        {
            ev_t ev = {0, KA, 100, 0};
            one("ref_advance_recipe_B_15clicks", &v, &ev, 1, 0.7, 120.0f);
        }
    } else if (!strcmp(set, "cores_old")) {           /* q2 B: P3b part 2's ratchet (ungated) and stop (2.6 ms of the
                                                       * swell); the zip B: the 649339 recording */
        three_throws("q2_cores_B_p3b_part2", *var("advance", "A"));
        {
            var_t v = *var("rewind", "A");
            ev_t ev[2] = {{0, KA, 110, S(1.0)}, {S(2.0), KA, 110, S(1.0)}};
            one("zip_B_recorded_649339", &v, ev, 2, 3.8, 120.0f);
        }
    } else if (!strcmp(set, "whine10")) {             /* q9 B: the whine ~10 dB under the pop (A, now: the spec's 20) */
        flash_two("q9_whine_B_10db_under_pop");
        groove(1, 120.0f, "q9_whine_B_", var("flash", "A"), var("flash", "B"));
        probe();
    } else if (!strcmp(set, "whine_p4")) {            /* q9 C: P4's whine, ~16 dB over the pop (before ps P7 fix 1) */
        flash_two("q9_whine_C_p4_16db_over_pop");
        groove(1, 120.0f, "q9_whine_C_", var("flash", "A"), var("flash", "B"));
        probe();
    } else if (!strcmp(set, "pre0")) {                 /* q4 B: the whine straight after the pop */
        flash_two("q4_prewhine_B_0s");
    } else if (!strcmp(set, "end10")) {                /* q5 B: the plain ramp */
        three_throws("q5_end_B_linear", *var("advance", "A"));
    } else if (!strcmp(set, "rasp")) {                 /* q7 B: P5's rasp, 0.3 + 0.9 friction gaps (dead air) */
        crank_held("q7_rasp_B_p5", *var("rewind", "A"), 3.0);
    } else if (!strcmp(set, "crank_synth")) {         /* the crank B: synthesized (tools/synth_crank.py) */
        var_t v = *var("rewind", "A");
        ev_t ev[2] = {{0, KA, 110, S(3.0)}, {S(4.0), KA, 110, S(0.05)}};
        one("crank_B_synth", &v, ev, 2, 4.8, 120.0f);
    } else {
        fprintf(stderr, "no set %s\n", set);
        exit(2);
    }
}
static void main_set(void)
{
    int m, k, i;
    static const float GBPM[3] = {90.0f, 120.0f, 174.0f}, SBPM[3] = {90.0f, 120.0f, 160.0f};
    for (m = 0; m < 4; m++) {
        solo(SOUND[m], "A");
        solo(SOUND[m], "B");
    }
    for (m = 0; m < 4; m++)
        for (k = 0; k < 8; k++)
            if (KNOB[m][k] && !(m == 0 && k == 0))     /* (the shutter's speed: shutter_bands_*) */
                sweep(m, k);
    for (m = 0; m < 4; m++)
        vel_sweep(m);
    bands("A");
    bands("B");
    {
        var_t v = *var("shutter", "A");
        ev_t ev = {0, KA, 110, S(2.0)};
        v.k[0] = 127;                                  /* (B: the bulb, held 2 s) */
        one("shutter_bulb_held_2s", &v, &ev, 1, 2.8, 120.0f);
        ev = (ev_t){0, KA, 110, S(3.0)};
        one("shutter_burst_5fps", var("shutter", "A"), &ev, 1, 3.6, 120.0f);
    }
    {
        ev_t ev[2] = {{0, KA, 110, 0}, {S(2.0), KA, 70, 0}};
        one("flash_whine_free", var("flash", "A"), ev, 2, 4.0, 120.0f);
    }
    for (i = 0; i < 3; i++)
        flash_sync(SBPM[i]);
    {
        static const int RATE[3] = {0, 49, 96};       /* 0.7, 1.6, 3.6 turns a second */
        static const char *const RN[3] = {"rewind_rate_0.7", "rewind_rate_1.6", "rewind_rate_3.6"};
        for (i = 0; i < 3; i++) {
            var_t v = *var("rewind", "A");
            v.k[0] = RATE[i];
            crank_held(RN[i], v, 3.0);
        }
    }
    for (i = 0; i < 3; i++)
        rewind_sync(SBPM[i]);
    for (i = 0; i < 3; i++) {
        kit_only(GBPM[i]);
        for (m = 0; m < 4; m++)
            groove(m, GBPM[i], "groove_", var(SOUND[m], "A"), var(SOUND[m], "B"));
    }
    /* the checkpoint-3 questions' A sides (the defaults) */
    three_throws("q1_clack_A_14clicks_64ms", *var("advance", "A"));
    three_throws("q2_cores_A_now", *var("advance", "A"));
    slr_taps("q3_close_A_now");
    flash_two("q9_whine_A_now");
    flash_two("q4_prewhine_A_0.24s");
    three_throws("q5_end_A_1.6", *var("advance", "A"));
    {
        var_t v = *var("rewind", "A");
        ev_t ev[2] = {{0, KA, 110, S(1.0)}, {S(2.0), KA, 110, S(1.0)}};
        one("q6_zip_A_release100", &v, ev, 2, 3.8, 120.0f);
        one("zip_A_synth", &v, ev, 2, 3.8, 120.0f);
        v.k[3] = 29;                                   /* (the zip 6 dB down: 0.3 + 0.9 x 29/127 = 0.505 of 1.009) */
        one("q6_zip_B_release29", &v, ev, 2, 3.8, 120.0f);
    }
    crank_held("q7_rasp_A_now", *var("rewind", "A"), 3.0);
    span_groove("q8_span_A_synced_1_8", 1);
    span_groove("q8_span_B_free", 0);
    {
        var_t v = *var("rewind", "A");
        ev_t ev[2] = {{0, KA, 110, S(3.0)}, {S(4.0), KA, 110, S(0.05)}};
        one("crank_A_recorded", &v, ev, 2, 4.8, 120.0f);
    }
    /* the recipe sides of the reference A/Bs, at the reference's settings, centred (pan 64: the excerpts are mono on both
     * sides; ps P7 fix 1) */
    {
        var_t v = *var("shutter", "A");
        ev_t ev = {0, KA, 100, S(0.05)};
        v.pan = 64;
        one("ref_shutter_recipe_1_60", &v, &ev, 1, 0.6, 120.0f);
        v.k[0] = (10 * 128 + 64) / 12;                 /* (1 s) */
        one("ref_shutter_recipe_1s", &v, &ev, 1, 1.6, 120.0f);
        v = *var("shutter", "B");
        v.pan = 64;
        v.k[0] = (9 * 128 + 64) / 12;                  /* (1/2: the leaf reference's gap is ~0.4 s) */
        v.k[3] = 64;
        ev.len = 0;
        one("ref_leaf_recipe_1_2", &v, &ev, 1, 1.0, 120.0f);
        v = *var("flash", "A");
        v.pan = 64;
        v.k[0] = 93;                                   /* (ready ~6.6 kHz: 148267's 6,564 Hz) */
        v.k[1] = 127;                                  /* (3 s: the knob's longest; the real 5-14 s compressed) */
        one("ref_flash_recipe", &v, &ev, 1, 5.0, 120.0f);
        v = *var("advance", "A");
        v.pan = 64;
        one("ref_advance_recipe_A_14clicks", &v, &ev, 1, 0.7, 120.0f);
        v = *var("rewind", "A");
        v.pan = 64;
        ev.len = S(4.0);
        one("ref_crank_recipe", &v, &ev, 1, 4.6, 120.0f);
        {
            ev_t ez[2] = {{0, KA, 110, S(1.0)}, {S(2.0), KA, 110, S(1.0)}};
            one("ref_zip_recipe", &v, ez, 2, 3.8, 120.0f);   /* (zip_A_synth centred) */
        }
        v = *var("rewind", "B");
        v.pan = 64;
        v.k[1] = 0;                                    /* (free: the recording's motor runs at its own rate) */
        v.k[0] = 80;
        ev.len = S(2.5);
        one("ref_motor_rewind_recipe", &v, &ev, 1, 3.0, 120.0f);
    }
}

int main(int argc, char **argv)
{
    char line[512];
    FILE *f;
    double gp = 0.0;
    float g;
    int i, main_run;
    if (argc < 4) {
        fprintf(stderr, "render_photo VARFILE OUTDIR SET [GAIN]  (SET: main levels check probe clack15 cores_old pre0 end10 rasp crank_synth whine10 whine_p4)\n");
        return 2;
    }
    f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    while (fgets(line, sizeof line, f) && nv < 16) {
        var_t *v = &V[nv];
        int n = sscanf(line, "%15s %3s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", v->sound, v->variant, &v->model, &v->k[0],
                       &v->k[1], &v->k[2], &v->k[3], &v->k[4], &v->k[5], &v->k[6], &v->k[7], &v->vol, &v->pan, &v->mode,
                       &v->decay, &v->ftype, &v->cut);
        if (n == 17)
            nv++;
    }
    fclose(f);
    if (nv != 8) { fprintf(stderr, "%d variants (8 expected)\n", nv); return 1; }
    if (!strcmp(argv[3], "levels") || !strcmp(argv[3], "check")) {
        int bad = levels(0, argc > 4 ? argv[4] : "build/host/photo_roles.tsv");
        if (!strcmp(argv[3], "check"))
            printf("%s\n", bad ? "render_photo check: a variant more than 2 dB from its role (or 9 peak-limited), or the whine off -20 dB" : "render_photo check: every variant within 2 dB of its role or peak-limited (9 at most), none over 0 dBFS, the whine 20 +-3 dB under its pop");
        return !strcmp(argv[3], "check") && bad;
    }
    if (!strcmp(argv[3], "probe")) {
        probe();
        return 0;
    }
    main_run = !strcmp(argv[3], "main");
    if (main_run) {
        levels(argv[2], argc > 4 ? argv[4] : "build/host/photo_roles.tsv");
        probe();
        main_set();
    } else
        questions_b(argv[3]);
    for (i = 0; i < nt; i++)
        if (peak_of(&T[i]) > gp)
            gp = peak_of(&T[i]);
    if (main_run) {
        g = (float)(pow(10.0, -1.0 / 20.0) / gp);
        printf("GAIN %.6f\n", (double)g);
        printf("one gain for every file: x%.3f (%.1f dB); the loudest take peaks at -1.0 dBFS\n", (double)g, db((double)g));
    } else {
        if (argc < 5) { fprintf(stderr, "a B set needs the main set's GAIN\n"); return 2; }
        g = (float)atof(argv[4]);
        if (gp * g > 1.0)
            printf("WARNING: %s peaks at %+.1f dBFS with the main gain: clipped\n", argv[3], db(gp * g));
    }
    {
        char p[512];
        FILE *ft;
        snprintf(p, sizeof p, "%s/files.tsv", argv[2]);
        ft = fopen(p, main_run ? "w" : "a");
        if (main_run && ft)
            fprintf(ft, "file\tseconds\tpeak_dbfs\tloudest50ms_dbfs\tlufs_i\tset\n");
        for (i = 0; i < nt; i++) {
            double pk = db(peak_of(&T[i]) * (double)g), l5 = db(loud50(&T[i], 0.0, (double)T[i].n / SR) * (double)g);
            double lu = lufs(&T[i], (double)g);
            wav_write(argv[2], &T[i], g);
            printf("%-34s %6.1f s  peak %6.1f dBFS  loudest50ms %6.1f dBFS  %6.1f LUFS\n", T[i].name, (double)T[i].n / SR,
                   pk, l5, lu);
            if (ft)
                fprintf(ft, "%s\t%.2f\t%.1f\t%.1f\t%.1f\t%s\n", T[i].name, (double)T[i].n / SR, pk, l5, lu, argv[3]);
        }
        if (ft) fclose(ft);
    }
    return 0;
}
