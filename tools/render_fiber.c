/* SPDX-License-Identifier: MPL-2.0 */
/* Fiber Art's listening renders (Task 8; tools/render_fiber.sh): the pack models through the drumline engine on the host,
 * as the FM-1 runs them (every pack live, the real cores), dry L/R, 44.1 kHz stereo 16-bit WAVs in OUTDIR.
 * The variants come from tools/packs.py (VARIANTS: `packs.py variants` prints them as tab lines) in VARFILE.
 * Per sound (sewing, snip, punch, knit):
 *   <sound>_A_solo, <sound>_B_solo      each variant alone: four hits, or held 3 s (gated: the sewing machine, the
 *                                       scissors, the needles)
 *   <sound>_groove                      4 bars at 100 BPM with the default kit (kick, snare, closed and open hat):
 *                                       bar 1 variant A, bar 2 B, bars 3-4 both
 *   sewing_sync16_A / _B                the sewing machine held 4 bars, synced at 1/16, over the kit
 *   kit_only                            the same kit alone (the reference)
 * Normalised together: one gain for every file, so the loudest peak is -1 dBFS and the relative levels stay as rendered.
 * Also prints each variant's level against the kick (first 50 ms) and its tail (the noise floor); with `levels` as the
 * third argument only that table.
 *   render_fiber VARFILE OUTDIR [levels] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "drumline.h"
#include "synth.h"
#include "sample.h"

#define SR 44100
#define BLK 64
#define BPM 100.0f
#define STEP ((long)(SR * 60.0f / BPM / 4.0f))          /* a 16th */
#define KA 5                                            /* the variants sit on the toms' keys */
#define KB 6
static uint8_t par[NTP];
static _Alignas(16) uint8_t dmem[DRUMLINE_BYTES];
static drumline_t *dl = (drumline_t *)dmem;

typedef struct { char sound[16], variant[4]; int model, k[8], vol, pan, mode, decay, ftype, cut; } var_t;
static var_t V[16];
static int nv;

typedef struct { char name[64]; float *l, *r; long n; } take_t;
static take_t T[64];
static int nt;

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

/* an event: at step, key hit with vel; len > 0 releases it len steps on (a held key) */
typedef struct { int step, key, vel, len; } ev_t;

/* play events (sorted by step not required) for nsteps steps, then a tail; returns a new take */
static take_t *play(const char *name, const ev_t *ev, int nev, int nsteps, long tail, float bpm)
{
    static float l[BLK], r[BLK], a[BLK], b[BLK];
    long total = STEP * nsteps + tail, t;
    take_t *tk = &T[nt++];
    int i;
    snprintf(tk->name, sizeof tk->name, "%s", name);
    tk->l = calloc((size_t)total + BLK, sizeof(float));
    tk->r = calloc((size_t)total + BLK, sizeof(float));
    tk->n = total;
    drumline_init(dl, par);
    drumline_tempo(bpm);
    for (t = 0; t < total; t += BLK) {
        for (i = 0; i < nev; i++) {
            long on = STEP * ev[i].step, off = on + STEP * ev[i].len;
            if (on >= t && on < t + BLK)
                drumline_hit(dl, ev[i].key, ev[i].vel, 0, 0, 0);
            if (ev[i].len > 0 && off >= t && off < t + BLK)
                drumline_release(dl, ev[i].key);
        }
        memset(l, 0, sizeof l); memset(r, 0, sizeof r); memset(a, 0, sizeof a); memset(b, 0, sizeof b);
        drumline_render(dl, l, r, a, b, BLK);
        memcpy(tk->l + t, l, sizeof l);
        memcpy(tk->r + t, r, sizeof r);
    }
    return tk;
}

static double db(double x) { return 20.0 * log10(x + 1e-9); }
/* rms (mono sum, as a listener's both ears: sqrt of the mean of l^2 + r^2) of [from, to) seconds */
static double rms(const take_t *tk, double from, double to)
{
    long i, a = (long)(from * SR), b = (long)(to * SR);
    double s = 0.0;
    if (b > tk->n)
        b = tk->n;
    if (b <= a)
        return 0.0;
    for (i = a; i < b; i++)
        s += (double)tk->l[i] * tk->l[i] + (double)tk->r[i] * tk->r[i];
    return sqrt(s / (double)(b - a));
}
static double peak_of(const take_t *tk)
{
    long i;
    double p = 0.0;
    for (i = 0; i < tk->n; i++) {
        if (fabs((double)tk->l[i]) > p) p = fabs((double)tk->l[i]);
        if (fabs((double)tk->r[i]) > p) p = fabs((double)tk->r[i]);
    }
    return p;
}

/* the kit */
static void kit_events(ev_t *ev, int *n, int bars)
{
    static const int K[] = {0, 6, 10}, S[] = {4, 12}, H[] = {0, 2, 4, 6, 8, 10, 12};
    int b, i;
    for (b = 0; b < bars; b++) {
        for (i = 0; i < 3; i++) ev[(*n)++] = (ev_t){b * 16 + K[i] , 0, i == 1 ? 100 : 127, 0};
        for (i = 0; i < 2; i++) ev[(*n)++] = (ev_t){b * 16 + S[i], 1, 120, 0};
        for (i = 0; i < 7; i++) ev[(*n)++] = (ev_t){b * 16 + H[i], 2, (i & 1) ? 80 : 105, 0};
        ev[(*n)++] = (ev_t){b * 16 + 14, 3, 100, 0};
    }
}

/* the variants' parts: per bar-of-16 steps, A's and B's hits (held: len > 0) */
typedef struct { int step, len; } part_t;
typedef struct { const char *sound; part_t a[6], b[6]; } song_t;
static const song_t SONG[] = {
    {"sewing", {{0, 6}, {8, 4}, {-1, 0}}, {{6, 2}, {12, 4}, {-1, 0}}},
    {"snip",   {{2, 4}, {10, 4}, {-1, 0}}, {{6, 2}, {14, 2}, {-1, 0}}},   /* (held: A two snips, B three, P4) */
    {"punch",  {{3, 0}, {11, 0}, {-1, 0}}, {{7, 0}, {14, 0}, {-1, 0}}},
    {"knit",   {{1, 1}, {5, 1}, {9, 1}, {13, 1}, {-1, 0}}, {{3, 1}, {7, 1}, {11, 1}, {15, 1}, {-1, 0}}},   /* (a step each) */
};

static void groove(const char *sound)
{
    ev_t ev[200];
    int n = 0, bar, i;
    const song_t *sg = 0;
    char name[64];
    for (i = 0; i < 4; i++)
        if (!strcmp(SONG[i].sound, sound))
            sg = &SONG[i];
    kit_default();
    key_set(KA, var(sound, "A"));
    key_set(KB, var(sound, "B"));
    kit_events(ev, &n, 4);
    for (bar = 0; bar < 4; bar++) {
        for (i = 0; sg->a[i].step >= 0; i++)
            if (bar != 1)
                ev[n++] = (ev_t){bar * 16 + sg->a[i].step, KA, 110, sg->a[i].len};
        for (i = 0; sg->b[i].step >= 0; i++)
            if (bar != 0)
                ev[n++] = (ev_t){bar * 16 + sg->b[i].step, KB, 110, sg->b[i].len};
    }
    snprintf(name, sizeof name, "%s_groove", sound);
    play(name, ev, n, 64, SR * 2, BPM);
}

static void solo(const char *sound, const char *variant)
{
    ev_t ev[8];
    var_t *v = var(sound, variant);
    char name[64];
    int n = 0, i;
    kit_default();
    key_set(KA, v);
    snprintf(name, sizeof name, "%s_%s_solo", sound, variant);
    if (v->mode == PM_GATED) {                          /* held 3 s (sewing; since P3 scissors, needles) */
        ev[n++] = (ev_t){0, KA, 110, (int)(3.0 * SR / STEP)};
        play(name, ev, n, (int)(3.0 * SR / STEP), SR, BPM);
    } else {                                            /* four hits, 0.9 s apart, the third softer */
        static const int vel[4] = {127, 100, 70, 127};
        for (i = 0; i < 4; i++)
            ev[n++] = (ev_t){i * 6, KA, vel[i], 0};     /* (6 steps = 0.9 s at 100 BPM) */
        play(name, ev, n, 24, SR, BPM);
    }
}

static void sync16(const char *variant)
{
    ev_t ev[200];
    int n = 0;
    var_t s = *var("sewing", variant);
    char name[64];
    kit_default();
    s.k[0] = 40;                                        /* the rate's band 2 of 8: 1/16 */
    s.k[1] = 127;                                       /* sync on */
    key_set(KA, &s);
    kit_events(ev, &n, 4);
    ev[n++] = (ev_t){0, KA, 110, 62};
    snprintf(name, sizeof name, "sewing_sync16_%s", variant);
    play(name, ev, n, 64, SR * 2, BPM);
}

static void kit_only(void)
{
    ev_t ev[200];
    int n = 0;
    kit_default();
    kit_events(ev, &n, 4);
    play("kit_only", ev, n, 64, SR * 2, BPM);
}

/* the loudest 50 ms (rms, both channels) in [0, to) seconds; its start in *at */
static double loud50(const take_t *tk, double to, double *at)
{
    double best = 0.0, t;
    for (t = 0.0; t + 0.05 <= to && t * SR < (double)tk->n; t += 0.01) {
        double r = rms(tk, t, t + 0.05);
        if (r > best) { best = r; if (at) *at = t; }
    }
    return best;
}
/* the sound's end: the last sample over -100 dBFS (seconds) */
static double end_of(const take_t *tk)
{
    long i;
    for (i = tk->n - 1; i > 0; i--)
        if (fabsf(tk->l[i]) > 1e-5f || fabsf(tk->r[i]) > 1e-5f)
            break;
    return (double)i / SR;
}
/* energy under 100 Hz (two one-poles) of [from, to) against the whole there, dB */
static double lf_share(const take_t *tk, double from, double to)
{
    long i, a = (long)(from * SR), b = (long)(to * SR);
    double s1 = 0.0, s2 = 0.0, lo = 0.0, all = 0.0, c = 1.0 - exp(-2.0 * 3.14159265 * 100.0 / SR);
    if (b > tk->n) b = tk->n;
    for (i = 0; i < b; i++) {
        double x = (double)tk->l[i] + (double)tk->r[i];
        s1 += c * (x - s1);
        s2 += c * (s1 - s2);
        if (i >= a) { lo += s2 * s2; all += x * x; }
    }
    return 10.0 * log10((lo + 1e-18) / (all + 1e-18));
}

/* energy above 3 kHz (the signal less two one-poles at 3 kHz) of [from, to) against the whole there, dB */
static double hf_share(const take_t *tk, double from, double to)
{
    long i, a = (long)(from * SR), b = (long)(to * SR);
    double s1 = 0.0, s2 = 0.0, hi = 0.0, all = 0.0, c = 1.0 - exp(-2.0 * 3.14159265 * 3000.0 / SR);
    if (b > tk->n) b = tk->n;
    for (i = 0; i < b; i++) {
        double x = (double)tk->l[i] + (double)tk->r[i];
        s1 += c * (x - s1);
        s2 += c * (s1 - s2);
        if (i >= a) { hi += (x - s2) * (x - s2); all += x * x; }
    }
    return 10.0 * log10((hi + 1e-18) / (all + 1e-18));
}

/* levels: each variant alone, 127 velocity, against the kick's loudest 50 ms (the kit's role rule, tools/gen_kits.py,
 * which says the first 50 ms: these sounds peak later, so the loudest 50 ms of the first 0.5 s); the sound's floor
 * (its last 100 ms before it ends, dB under its peak), its length, the energy under 100 Hz (rumble), and for a sew the
 * hum alone and the stitches alone (a hum over the stitches masks them) */
static double sew_sus(const var_t *v, int hum, int click)
{
    var_t t = *v;
    ev_t ev = {0, KA, 127, 24};
    take_t *tk;
    double r;
    t.k[2] = hum;
    t.k[3] = click;
    kit_default();
    key_set(KA, &t);
    tk = play("part", &ev, 1, 24, SR, BPM);
    r = rms(tk, 0.6, 3.4);
    free(tk->l); free(tk->r);
    nt--;
    return r;
}
static void levels(double *ref_out)
{
    ev_t ev[2];
    take_t *tk;
    double ref, refpk;
    int i;
    kit_default();
    ev[0] = (ev_t){0, 0, 127, 0};
    tk = play("kick_ref", ev, 1, 1, SR, BPM);
    ref = loud50(tk, 0.5, 0);
    refpk = peak_of(tk);
    *ref_out = ref;
    printf("kick: loudest 50 ms rms %.1f dBFS, peak %.1f dBFS\n", db(ref), db(refpk));
    printf("%-7s %-2s %7s %7s %8s %8s %7s %7s %7s %6s | %s\n", "sound", "v", "peak", "L50", "vs kick", "floor", "len s", "<100Hz", ">3kHz", "vol", "sew: hum alone / stitches alone / total (sustain, vs kick)");
    for (i = 0; i < nv; i++) {
        int held = V[i].mode == PM_GATED;
        double pk, l50, at = 0.0, end, fl, sus = 0.0;
        kit_default();
        key_set(KA, &V[i]);
        ev[0] = (ev_t){0, KA, 127, held ? 24 : 0};      /* held 24 steps = 3.6 s */
        tk = play("lvl", ev, 1, 24, SR * 2, BPM);
        pk = peak_of(tk);
        l50 = held ? rms(tk, 0.6, 3.4) : loud50(tk, 0.5, &at);
        end = end_of(tk);
        fl = held ? 0.0 : rms(tk, end - 0.1, end - 0.01);
        printf("%-7s %-2s %7.1f %7.1f %8.1f %8.1f %7.2f %7.1f %7.1f %6d |", V[i].sound, V[i].variant, db(pk), db(l50), db(l50) - db(ref),
               held ? 0.0 : db(fl) - db(pk), end, lf_share(tk, 0.0, held ? 3.4 : end),
               hf_share(tk, 0.0, held ? 3.4 : end), V[i].vol);
        if (held)
            printf(" %.1f / %.1f / %.1f", db(sew_sus(&V[i], V[i].k[2], 0)) - db(ref), db(sew_sus(&V[i], 0, V[i].k[3])) - db(ref),
                   db(l50) - db(ref));
        printf("\n");
        (void)sus;
        free(tk->l); free(tk->r);
        nt--;
    }
    free(T[0].l); free(T[0].r);
    nt = 0;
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
        s[0] = (int16_t)fmaxf(-32767.0f, fminf(32767.0f, tk->l[i] * g * 32767.0f));
        s[1] = (int16_t)fmaxf(-32767.0f, fminf(32767.0f, tk->r[i] * g * 32767.0f));
        fwrite(s, 2, 2, f);
    }
    len = (uint32_t)ftell(f);
    fseek(f, 4, SEEK_SET);  { uint32_t v = len - 8; fwrite(&v, 4, 1, f); }
    fseek(f, 40, SEEK_SET); { uint32_t v = len - 44; fwrite(&v, 4, 1, f); }
    fclose(f);
}

int main(int argc, char **argv)
{
    static const char *const SOUND[4] = {"sewing", "snip", "punch", "knit"};
    char line[512];
    FILE *f;
    double ref, gp = 0.0;
    float g;
    int i, j;
    if (argc < 3) {
        fprintf(stderr, "render_fiber VARFILE OUTDIR [levels]\n");
        return 2;
    }
    f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    while (fgets(line, sizeof line, f) && nv < 16) {
        var_t *v = &V[nv];
        int n = sscanf(line, "%15s %3s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", v->sound, v->variant, &v->model, &v->k[0],
                       &v->k[1], &v->k[2], &v->k[3], &v->k[4], &v->k[5], &v->k[6], &v->k[7], &v->vol, &v->pan, &v->mode, &v->decay, &v->ftype, &v->cut, &i);
        if (n == 17)
            nv++;
    }
    fclose(f);
    if (nv != 8) { fprintf(stderr, "%d variants (8 expected)\n", nv); return 1; }
    levels(&ref);
    if (argc > 3 && !strcmp(argv[3], "levels"))
        return 0;
    for (i = 0; i < 4; i++) {
        solo(SOUND[i], "A");
        solo(SOUND[i], "B");
        groove(SOUND[i]);
    }
    sync16("A");
    sync16("B");
    kit_only();
    for (i = 0; i < nt; i++)
        if (peak_of(&T[i]) > gp)
            gp = peak_of(&T[i]);
    g = (float)(pow(10.0, -1.0 / 20.0) / gp);
    printf("one gain for every file: x%.3f (%.1f dB); the loudest take peaks at -1.0 dBFS\n", (double)g, db((double)g));
    for (i = 0; i < nt; i++) {
        wav_write(argv[2], &T[i], g);
        printf("%-22s %6.1f s  peak %6.1f dBFS  rms %6.1f dBFS  loudest50ms %6.1f dBFS\n", T[i].name, (double)T[i].n / SR, db(peak_of(&T[i]) * (double)g),
               db(rms(&T[i], 0.0, (double)T[i].n / SR) * (double)g), db(loud50(&T[i], (double)T[i].n / SR, 0) * (double)g));
    }
    (void)j;
    return 0;
}
