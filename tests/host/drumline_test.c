/* SPDX-License-Identifier: MPL-2.0 */
/* The drumline (dsp/drumline.c) on its own: every key of the default kit hits, stays finite, peaks in
 * -20..0 dBFS at volume 0 dB and velocity 127, falls to silence within its length; every model with
 * its four knobs at their ends stays finite and in range; the play modes (gated stops on release,
 * loop repeats while held, choke groups cut); the key's random and the track's random vary hits;
 * the track envelope's lag delays the onset, attack fades in, length scales; the key's own envelope
 * (attack, hold, decay, lag) and filter (low-pass darkens, high-pass thins, resonance peaks, the envelope
 * sweeps the cutoff, drive squares it, a turned knob is heard at once), bounded and finite at every corner;
 * the sample model (plays its sample at its rate, pitch, start, reverse, an empty slot is silent); the
 * dynamic filter bounds its output and bypasses on the other types; volume in dB, pan, sends; eight voices
 * at once stay bounded; and the cost in instructions a sample (macOS: proc_pid_rusage), the key stages and
 * the sample model too. Each key's hit is written to build/host/drum_<name>.wav for inspection (nothing
 * here plays audio).
 *   tests/host/drumline_test.sh */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "drumline.h"
#include "d909.h"                                 /* d909_res_get: the 909 cymbals' samples */
#include "synth.h"
#include "fastmath.h"
#include "sample.h"
#include "pack.h"                                 /* pk_view_t (drumline_pk_view) */
#include "pack_fiber.h"                           /* fiber_patch, fiber_knob_text, fiber_switch (Fiber Art Task 6) */
#include "pack_photo.h"                           /* photo_patch, photo_knob_text, photo_cx_t (ps P4) */
#define SMP_PKC_ONLY
#include "samples.h"                              /* PKC_* (the cores a patch names) */
#ifdef DL_TEST_PHOTO_ONLY                         /* (PhotoSynthesis alone, ps P1: its own samples.h, no Fiber Art cores
                                                   * in its enum; the Fiber Art tests that name them run only with Fiber
                                                   * Art live) */
enum { PKC_PUNCH_B = -1, PKC_CLICK_A = -2, PKC_CLICK_B = -3 };
#endif
#define BANK_FACTORY 1                            /* (its entries the factory set's: the FM-1 reads no other since
                                                   * Fiber Art Task 3b) */
#include "bank.h"                                 /* a bank built in RAM */
static float gen_tone(int i) { return (float)(16000 * ((i / 20) & 1 ? 1 : -1)); }   /* a square, 20 samples a half */
#include "instr_count.h"                       /* instr_now, ns_now */

#define SR 44100
#define BLK 64
#define VOL0 76                                       /* DP_VOLUME = 0 dB */
static int bad;
static char name_buf[256];
static void check(const char *what, int ok)
{
    printf("%-72s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}

static uint8_t par[NTP];
static uint8_t dbuf[DRUMLINE_BYTES] __attribute__((aligned(8)));
static drumline_t *dl = (drumline_t *)dbuf;
static float L[BLK], R[BLK], S1[BLK], S2[BLK];

/* the project's neutral drum envelope: lag 0, attack 0, random 0, length 64 (1x) */
static void kit_default(void)
{
    int s, k;
    memset(par, 0, sizeof par);
    for (s = 0; s < DL_NSOUND; s++)
        for (k = 0; k < DP_N; k++)
            par[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
    par[TP_A] = 0;
    par[TP_D] = 0;
    par[TP_S] = 0;
    par[TP_R] = 64;
    for (s = 0; s < DL_NSOUND; s++) {                 /* (each key's own sends: a kit has no track sends) */
        par[TP_DRUM(s, DP_SEND1)] = 64;
        par[TP_DRUM(s, DP_SEND2)] = 32;
    }
}
static void key_model(int s, int model)               /* key s plays a model with its defaults (its table row) */
{
    int k, r = dm_row(model);
    par[TP_DRUM(s, DP_MODEL)] = (uint8_t)model;
    for (k = 0; k < 4; k++) {
        par[TP_DRUM(s, DP_K1 + k)] = r < 0 ? 64 : DM_DEFAULT[r][k];
        par[TP_DRUMX(s, k)] = r < 0 ? 0 : DM_DEFAULT2[r][k];   /* (knobs 5..8: a model's with eight) */
    }
}
static int knob_par(int s, int k) { return k < 4 ? TP_DRUM(s, DP_K1 + k) : TP_DRUMX(s, k - 4); }   /* knob k of 8 */
static int knob_def(int m, int k) { return k < 4 ? DM_DEFAULT[dm_row(m)][k] : DM_DEFAULT2[dm_row(m)][k - 4]; }   /* (m: a core model) */
static const char *knob_name(int m, int k)
{
    const char *n = k < 4 ? DM_KNOB[dm_row(m)][k] : DM_KNOB2[dm_row(m)][k - 4];
    return n ? n : "-";
}

static int nan_seen;
static void render(void)
{
    int i;
    memset(L, 0, sizeof L); memset(R, 0, sizeof R);
    memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
    drumline_render(dl, L, R, S1, S2, BLK);
    for (i = 0; i < BLK; i++)
        if (L[i] != L[i] || R[i] != R[i] || S1[i] != S1[i] || S2[i] != S2[i])
            nan_seen = 1;
}
static float blk_peak(void)
{
    int i;
    float pk = 0.0f;
    for (i = 0; i < BLK; i++)
        pk = fm_maxf(pk, fm_maxf(fm_fabsf(L[i]), fm_fabsf(R[i])));
    return pk;
}

static void wav_open(FILE **f, const char *name)
{
    static const uint8_t hdr[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,
        0x44,0xAC,0,0,0x88,0x58,1,0,2,0,16,0,'d','a','t','a',0,0,0,0};
    *f = fopen(name, "wb");
    if (*f)
        fwrite(hdr, 1, 44, *f);
}
static void wav_put(FILE *f, const float *l, const float *r, int n)
{
    int i;
    for (i = 0; f && i < n; i++) {
        float v = (l[i] + r[i]) * 0.7071f * 32767.0f;
        int16_t s = (int16_t)fm_clampf(v, -32767.0f, 32767.0f);
        fwrite(&s, 2, 1, f);
    }
}
static void wav_close(FILE *f)
{
    uint32_t len;
    if (!f)
        return;
    len = (uint32_t)ftell(f);
    fseek(f, 4, SEEK_SET);
    { uint32_t v = len - 8; fwrite(&v, 4, 1, f); }
    fseek(f, 40, SEEK_SET);
    { uint32_t v = len - 44; fwrite(&v, 4, 1, f); }
    fclose(f);
}

/* one hit of a key: its peak, the time it falls under -60 dB of the peak, the time it stops, the first
 * sample above -40 dBFS, the RMS of the mono mix (as the WAV) from the start to the -60 dB point */
typedef struct { float peak, t60, tend, t_on, rms; } hit_t;
static hit_t one_hit(int sound, int vel, int pitch, int sg, int lt, FILE *wav)
{
    int b, i, nb = SR * 16 / BLK, last_loud = 0, first = -1;
    float pk = 0.0f;
    double sq = 0.0, sq_loud = 0.0;
    hit_t h;
    drumline_init(dl, par);
    drumline_hit(dl, sound, vel, pitch, sg, lt);
    h.tend = -1.0f;
    for (b = 0; b < nb; b++) {
        render();
        wav_put(wav, L, R, BLK);
        for (i = 0; i < BLK; i++) {
            float a = fm_maxf(fm_fabsf(L[i]), fm_fabsf(R[i])), mono = (L[i] + R[i]) * 0.7071f;
            sq += (double)(mono * mono);
            if (a > pk)
                pk = a;
            if (a > pk * 0.001f) {
                last_loud = b * BLK + i;
                sq_loud = sq;
            }
            if (first < 0 && a > 0.01f)
                first = b * BLK + i;
        }
        if (!drumline_sounding(dl)) {
            h.tend = (float)((b + 1) * BLK) / (float)SR;
            break;
        }
    }
    h.peak = pk;
    h.t60 = (float)last_loud / (float)SR;
    h.t_on = first < 0 ? -1.0f : (float)first / (float)SR;
    h.rms = (float)sqrt(sq_loud / (double)(last_loud + 1));
    return h;
}
static float dbfs(float x) { return 20.0f * fm_log2f(x + 1e-9f) * 0.30103f; }
static float rms_of(const float *x, int n)
{
    double s = 0.0;
    int i;
    for (i = 0; i < n; i++)
        s += (double)x[i] * (double)x[i];
    return n ? (float)sqrt(s / n) : 0.0f;
}
static float peak_of(const float *x, int n)
{
    float p = 0.0f;
    int i;
    for (i = 0; i < n; i++)
        p = fm_maxf(p, fm_fabsf(x[i]));
    return p;
}
static float diff_rms(const float *x, int n)          /* the first difference's RMS: brightness */
{
    double s = 0.0;
    int i;
    for (i = 1; i < n; i++)
        s += (double)(x[i] - x[i - 1]) * (double)(x[i] - x[i - 1]);
    return n > 1 ? (float)sqrt(s / (n - 1)) : 0.0f;
}
static float mag_at(const float *x, int n, float hz)  /* |DFT| at hz over a Hann window, per sample */
{
    double re = 0.0, im = 0.0, w = 6.283185307179586 * (double)hz / SR;
    int i;
    for (i = 0; i < n; i++) {
        double hw = 0.5 - 0.5 * cos(6.283185307179586 * i / (n - 1));
        re += hw * (double)x[i] * cos(w * i);
        im -= hw * (double)x[i] * sin(w * i);
    }
    return (float)(sqrt(re * re + im * im) / n);
}
static float cut_hz(int v) { return 50.0f * fm_exp2f((float)v * (8.64385619f / 127.0f)); }   /* DP_CUT, as synth.c */
static float band_at(const float *x, int n, float hz) /* the mean |DFT| over hz +-4 % (noise: one bin varies) */
{
    float s = 0.0f;
    int k;
    for (k = -20; k <= 20; k++)
        s += mag_at(x, n, hz * (1.0f + 0.002f * (float)k));
    return s / 41.0f;
}

/* a key's pitch: its hit alone (the mono mix) from t0 to t1 seconds, through a Hann window, and the
 * strongest frequency within -4 .. +4 semitones of the target, found in steps of a cent (a DFT at each:
 * double, this is the host) */
#define PMAX (SR / 2)
static float pbuf[PMAX];
static float pitch_of(int sound, float t0, float t1, float target)
{
    int b, i, n = 0, i0 = (int)(t0 * SR), i1 = (int)(t1 * SR), c, best = 0;
    double bestm = -1.0;
    drumline_init(dl, par);
    drumline_hit(dl, sound, 127, 0, 0, 0);
    for (b = 0; b * BLK < i1 && b * BLK < PMAX; b++) {
        render();
        for (i = 0; i < BLK; i++, n++)
            if (n >= i0 && n < i1)
                pbuf[n - i0] = (L[i] + R[i]) * 0.7071f;
    }
    n = i1 - i0;
    for (c = -400; c <= 400; c++) {
        double f = (double)target * pow(2.0, (double)c / 1200.0), re = 0.0, im = 0.0, w = 6.283185307179586 * f / SR;
        for (i = 0; i < n; i++) {
            double h = 0.5 - 0.5 * cos(6.283185307179586 * (double)i / (double)(n - 1)), x = (double)pbuf[i] * h;
            re += x * cos(w * (double)i);
            im -= x * sin(w * (double)i);
        }
        if (re * re + im * im > bestm) {
            bestm = re * re + im * im;
            best = c;
        }
    }
    return target * (float)pow(2.0, (double)best / 1200.0);
}

/* the resource region as the FM-1 holds it after an update (tools/gen_909res.py: build/gen/res909.bin) */
static uint8_t res909[96 * 1024];
static uint32_t res909_len;
static const uint8_t *res_get(uint32_t *len)
{
    *len = res909_len;
    return res909_len ? res909 : 0;
}
static void res_attach(void)
{
    FILE *f = fopen("build/gen/res909.bin", "rb");
    res909_len = f ? (uint32_t)fread(res909, 1, sizeof res909, f) : 0u;
    if (f)
        fclose(f);
    d909_res_get = res_get;
}

/* a hit of key 0 on a model number, rendered 100 ms: every sample exactly zero (and no voice holds on) */
static int hit_is_silent(int model)
{
    int b, i, zero = 1;
    kit_default();
    par[TP_DRUM(0, DP_MODEL)] = (uint8_t)model;
    drumline_init(dl, par);
    drumline_hit(dl, 0, 127, 0, 0, 0);
    for (b = 0; b < SR / 10 / BLK; b++) {
        render();
        for (i = 0; i < BLK; i++)
            zero &= L[i] == 0.0f && R[i] == 0.0f && S1[i] == 0.0f && S2[i] == 0.0f;
    }
    zero &= !drumline_sounding(dl);
    kit_default();
    return zero;
}
/* a hit of key 0 on a model number: a pack voice took it (drumline_pk_view: a voice there, its train begun) */
static int photo_voice(int model)
{
    pk_view_t o;
    kit_default();
    par[TP_DRUM(0, DP_MODEL)] = (uint8_t)model;
    drumline_init(dl, par);
    drumline_hit(dl, 0, 127, 0, 0, 0);
    drumline_pk_view(dl, 0, &o);
    kit_default();
    return !(o.flags & PKV_END);
}
/* (ps P4, I3; P5: 70, 71 too) PhotoSynthesis held back (PHOTO_LIVE 0, or not built): a stored 68 .. 71 plays silent
 * whatever its knobs (the variants', every speed band and whine, B held, the rewind's release and motor), its play mode
 * and the hit's flags (a short step, a generator's), let go (no zip); no model knob, no CC, no step reaches them
 * (dm_step, dm_from_cc) */
static void t_photo_held_silent(void)
{
    int ok = 1, cc = 1;
    for (int m = DM_SHUTTER; m <= DM_REWIND; m++)
        for (int mode = PM_ONESHOT; mode <= PM_LOOP; mode++)
            for (int f = 0; f < 3; f++)
                for (int v = 0; v < 128; v += 127) {
                    int b, i;
                    kit_default();
                    par[TP_DRUM(0, DP_MODEL)] = (uint8_t)m;
                    par[TP_DRUM(0, DP_MODE)] = (uint8_t)mode;
                    for (i = 0; i < 4; i++) {
                        par[TP_DRUM(0, DP_K1 + i)] = (uint8_t)(i ? 96 : v);
                        par[TP_DRUMX(0, i)] = (uint8_t)(i == 1 ? 1 : 48);
                    }
                    drumline_init(dl, par);
                    drumline_hit(dl, 0, 127, 0, f == 2 ? DL_HIT_GEN : f, 0);
                    for (b = 0; b < SR / 4 / BLK; b++) {
                        render();
                        for (i = 0; i < BLK; i++)
                            ok &= L[i] == 0.0f && R[i] == 0.0f && S1[i] == 0.0f && S2[i] == 0.0f;
                    }
                    drumline_release(dl, 0);
                    render();
                    ok &= blk_peak() == 0.0f && !drumline_sounding(dl);
                }
    for (int v = 0; v < 128; v++)
        cc &= !DM_IS_PHOTO(dm_from_cc(v));
    for (int m = 0; m < 80; m++)
        cc &= !DM_IS_PHOTO(dm_step(m, 1)) && !DM_IS_PHOTO(dm_step(m, -1)) && !DM_IS_PHOTO(dm_step(m, 0));
    check("t_photo_held_silent: (I3) a stored 68 .. 71 silent in every mode, hit kind and knob; no route reaches them",
          ok && cc);
    kit_default();
}
/* a number with no table row (a hole, a pack this build does not play) is silent (the Fiber Art numbers:
 * t_pack_not_live_silent) */
static void t_hole_silent(void)
{
    check("t_hole_silent: key model 40 (a hole) renders zeros for 100 ms", hit_is_silent(40));
    if (!(MOD_PHOTO && PHOTO_LIVE)) {                 /* (ps P1: 68..71 on PHOTO_LIVE, as 64..67 on FIBER_LIVE) */
        check("t_hole_silent: key models 68..71 (PhotoSynthesis, not built or not live) render zeros, no pack voice",
              hit_is_silent(DM_SHUTTER) && hit_is_silent(DM_REWIND) && !photo_voice(DM_SHUTTER) &&
              !photo_voice(DM_FLASH) && !photo_voice(DM_ADVANCE) && !photo_voice(DM_REWIND));
        t_photo_held_silent();
    } else                                            /* (ps P4, P5: the four their recipes) */
        check("t_hole_silent: key models 68..71 (PhotoSynthesis live) take a pack voice and sound",
              photo_voice(DM_SHUTTER) && photo_voice(DM_FLASH) && photo_voice(DM_ADVANCE) && photo_voice(DM_REWIND) &&
              !hit_is_silent(DM_SHUTTER) && !hit_is_silent(DM_FLASH) && !hit_is_silent(DM_ADVANCE) &&
              !hit_is_silent(DM_REWIND));
    check("t_hole_silent: key model 72 and 255 render zeros", hit_is_silent(72) && hit_is_silent(255));
    if (!(MOD_FIBER && FIBER_LIVE))
        check("t_hole_silent: key model 64 (sewing, not live) renders zeros", hit_is_silent(DM_SEW));
    check("t_hole_silent: the kick still plays after a silent hit", one_hit(0, 127, 0, 0, 0, 0).peak > 0.1f);
    {   /* t_fiber_kit_keys (Task 10): the kit "Fiber Art"'s keys 9..11 are the kick at volume 0: exact zeros on every
         * output, the sends too (volume_lin(0) is 0) */
        int b, i, zero = 1;
        kit_default();
        par[TP_DRUM(8, DP_MODEL)] = DM_KICK;
        par[TP_DRUM(8, DP_VOLUME)] = 0;
        drumline_init(dl, par);
        drumline_hit(dl, 8, 127, 0, 0, 0);
        for (b = 0; b < SR / 4 / BLK; b++) {
            render();
            for (i = 0; i < BLK; i++)
                zero &= L[i] == 0.0f && R[i] == 0.0f && S1[i] == 0.0f && S2[i] == 0.0f;
        }
        check("t_fiber_kit_keys: a key at volume 0 renders exact zeros (outputs and sends)", zero);
        kit_default();
    }
    {   /* a silent hit in a choke group cuts nothing: the closed hat (key 2, choke 1) rings on past the open hat's key
         * (key 3, choke 1) hit on a hole, as a lock would set it */
        float pk0, pk1;
        int b;
        kit_default();
        par[TP_DRUM(2, DP_K2)] = 100;                 /* (a long closed hat) */
        drumline_init(dl, par);
        drumline_hit(dl, 2, 127, 0, 0, 0);
        render();
        pk0 = blk_peak();
        par[TP_DRUM(3, DP_MODEL)] = 40;
        drumline_hit(dl, 3, 127, 0, 0, 0);
        for (b = 0, pk1 = 0.0f; b < 4; b++) {         /* (a choke's fade: -40 dB within 11 ms) */
            render();
            pk1 = blk_peak();
        }
        check("t_hole_silent: a silent hit in a choke group cuts nothing", pk0 > 0.01f && pk1 > pk0 * 0.1f);
        kit_default();
    }
}
/* ---- Fiber Art's pack voice (Task 5): the sewing machine (model 64), built live ---- */
/* key s on the sewing machine (its defaults), play mode mode, rate and sync as given (rate < 0: its default) */
static void sew_key(int s, int mode, int rate, int sync)
{
    key_model(s, DM_SEW);
    par[TP_DRUM(s, DP_MODE)] = (uint8_t)mode;
    if (rate >= 0)
        par[TP_DRUM(s, DP_K1)] = (uint8_t)rate;
    par[TP_DRUM(s, DP_K2)] = (uint8_t)sync;
}
static pk_view_t pkv_of(int s)
{
    pk_view_t o;
    drumline_pk_view(dl, s, &o);
    return o;
}
/* nb blocks of the kit: the onsets of key s (the block each falls in, x BLK samples) into at[], their count; the
 * block the kit fell silent (-1: still sounding); the largest peak at or after block from */
typedef struct { int n, at[64], quiet; float peak_from; } sew_run_t;
static sew_run_t sew_run(int s, int nb, int from)
{
    sew_run_t r;
    int b, ev = pkv_of(s).events;
    r.n = 0;
    r.quiet = -1;
    r.peak_from = 0.0f;
    for (b = 0; b < nb; b++) {
        pk_view_t o;
        render();
        o = pkv_of(s);
        if (o.events > ev && r.n < 64)
            r.at[r.n++] = b * BLK;
        ev = o.events;
        if (b >= from)
            r.peak_from = fm_maxf(r.peak_from, blk_peak());
        if (r.quiet < 0 && !drumline_sounding(dl))
            r.quiet = b;
    }
    return r;
}
#define BLOCKS(sec) ((int)((sec) * SR / BLK))
static void t_sew_gated_runs(void)
{
    sew_run_t r;
    kit_default();
    sew_key(1, PM_GATED, 98, 0);                      /* 98: 20^(98/127) = 10.1 stitches a second */
    drumline_tempo(120.0f);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    r = sew_run(1, BLOCKS(1.0f), 0);
    snprintf(name_buf, sizeof name_buf, "t_sew_gated_runs: held 1 s at rate 10/s: %d onsets (9..11), peak %.1f dBFS (-16..-8)",
             r.n, (double)dbfs(r.peak_from));
    check(name_buf, r.n >= 9 && r.n <= 11 && r.quiet < 0 && dbfs(r.peak_from) > -16.0f && dbfs(r.peak_from) < -8.0f &&
                    !nan_seen);
}
static void t_sew_release_stops(void)
{
    sew_run_t r;
    kit_default();
    sew_key(1, PM_GATED, 98, 0);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    sew_run(1, BLOCKS(0.33f), 0);
    drumline_release(dl, 1);
    r = sew_run(1, BLOCKS(0.5f), BLOCKS(0.06f));
    snprintf(name_buf, sizeof name_buf, "t_sew_release_stops: silent %.1f ms after the release (< 60), no onset",
             r.quiet < 0 ? -1.0 : (double)r.quiet * BLK * 1000.0 / SR);
    check(name_buf, r.quiet >= 0 && r.quiet <= BLOCKS(0.06f) && r.peak_from < 1e-4f && r.n == 0);
}
static void t_sew_sync_1_16(void)
{
    sew_run_t r;
    int i, ok = 1;
    float worst = 0.0f;
    kit_default();
    sew_key(1, PM_GATED, 40, 1);                      /* sync on, band 3 (40 x 8 / 128 = 2, from 0): 1/16 */
    drumline_tempo(120.0f);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    r = sew_run(1, BLOCKS(1.0f), 0);
    for (i = 1; i < r.n; i++) {
        float g = (float)(r.at[i] - r.at[i - 1]) / (float)SR;
        worst = fm_maxf(worst, fm_fabsf(g - 0.125f));
        ok &= fm_fabsf(g - 0.125f) <= 0.002f;
    }
    snprintf(name_buf, sizeof name_buf, "t_sew_sync_1_16: 120 BPM, %d onsets 0.125 s apart (worst %.1f ms off)", r.n,
             (double)worst * 1000.0);
    check(name_buf, ok && r.n >= 7);
}
static void t_sew_oneshot(void)
{
    static const int MODE[2] = {PM_ONESHOT, PM_CHOKE2};
    int i;
    for (i = 0; i < 2; i++) {
        sew_run_t r;
        kit_default();
        sew_key(1, MODE[i], 98, 0);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        r = sew_run(1, BLOCKS(1.0f), 0);
        snprintf(name_buf, sizeof name_buf, "t_sew_oneshot: %s: %d onset (1), silent at %.2f s (<= 0.25)", PM_NAME[MODE[i]],
                 r.n, r.quiet < 0 ? -1.0 : (double)r.quiet * BLK / SR);
        check(name_buf, r.n == 1 && r.quiet >= 0 && r.quiet <= BLOCKS(0.25f) && r.peak_from > 0.01f);
    }
}
static void t_sew_short_gate(void)
{
    static const int SG[2] = {DL_HIT_SHORT, DL_HIT_GEN};
    int i;
    for (i = 0; i < 2; i++) {
        sew_run_t r;
        kit_default();
        sew_key(1, PM_GATED, 98, 0);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, SG[i], 0);       /* (no release comes: the stitch ends on its own) */
        r = sew_run(1, BLOCKS(1.0f), 0);
        snprintf(name_buf, sizeof name_buf, "t_sew_short_gate: %s, gated: %d stitch (1), silent at %.2f s (<= 0.2)",
                 i ? "a generator's hit" : "a short step", r.n, r.quiet < 0 ? -1.0 : (double)r.quiet * BLK / SR);
        check(name_buf, r.n == 1 && r.quiet >= 0 && r.quiet <= BLOCKS(0.2f) && r.peak_from > 0.01f);
    }
}
static void t_sew_choke_panic(void)
{
    sew_run_t r;
    float pk0;
    kit_default();
    sew_key(1, PM_GATED, 98, 0);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    r = sew_run(1, BLOCKS(0.35f), BLOCKS(0.3f));
    pk0 = r.peak_from;
    drumline_choke(dl);
    r = sew_run(1, BLOCKS(0.5f), BLOCKS(0.008f));     /* (a choke: -60 dB in 5 ms) */
    snprintf(name_buf, sizeof name_buf, "t_sew_choke_panic: after 8 ms peak %.5f (< 1e-3, was %.3f), %d onsets (0)",
             (double)r.peak_from, (double)pk0, r.n);
    check(name_buf, pk0 > 0.01f && r.peak_from < 1e-3f && r.n == 0 && r.quiet >= 0 && r.quiet <= BLOCKS(0.02f));
}
static void t_sew_steal_last(void)
{
    static const int ONE[8] = {0, 2, 4, 5, 6, 7, 8, 9};
    int i, ok = 1;
    sew_run_t r;
    kit_default();
    sew_key(1, PM_GATED, 98, 0);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    render();
    for (i = 0; i < 8; i++) {                         /* eight one-shots: the ninth voice takes the oldest one-shot */
        drumline_hit(dl, ONE[i], 127, 0, 0, 0);
        render();
    }
    r = sew_run(1, BLOCKS(0.5f), 0);
    check("t_sew_steal_last: a held sewing voice outlives eight one-shots (still running)",
          (pkv_of(1).flags & PKV_TRAIN) && r.n >= 4);
    kit_default();
    for (i = 0; i < 9; i++)
        sew_key(i, PM_GATED, 98, 0);
    drumline_init(dl, par);
    for (i = 0; i < 9; i++) {
        drumline_hit(dl, i, 127, 0, 0, 0);
        render();
    }
    for (i = 1; i < 9; i++)
        ok &= (pkv_of(i).flags & PKV_TRAIN) != 0;
    check("t_sew_steal_last: nine held sewing voices: the oldest (key 0) goes, the other eight run",
          ok && (pkv_of(0).flags & PKV_END) && drumline_voices(dl) == NDVOICE);
}
/* (up U15d, upstream 3b916e5) a 909 hit on a voice a pack voice used last: as long as on a fresh voice. The 909's
 * quiet count (d9q, the samples under -100 dB, which ends the hit at 30 ms) shares the voice union with pk_voice_t; the
 * hit's set-up zeroes the whole voice, so what the pack voice left there never shortens the hit. Every voice is first a
 * held sewing machine's (keys 0..7), let go until the kit is silent; then the 909 open hat (key 9, one-shot: its
 * cymbal sample, no noise, so the voice's own seed, which the sewing hits drew from, does not change it) on one of
 * them, against the same hit on a fresh kit: the same length to the block and the same peak. (A noise model's tail
 * hovers about -100 dB and its end moves with the seed: the clap's by up to 26 blocks, so it is not the probe.) */
static int t909_len(int reuse, float *peak)
{
    int b, s, end = -1;
    float pk = 0.0f;
    kit_default();
    for (s = 0; s < NDVOICE; s++)
        sew_key(s, PM_GATED, 98, 0);
    key_model(9, DM_909OH);
    par[TP_DRUM(9, DP_MODE)] = PM_ONESHOT;
    drumline_tempo(120.0f);
    drumline_init(dl, par);
    if (reuse) {
        for (s = 0; s < NDVOICE; s++) {
            drumline_hit(dl, s, 127, 0, 0, 0);
            render();
        }
        for (b = 0; b < BLOCKS(0.3f); b++)
            render();
        for (s = 0; s < NDVOICE; s++)
            drumline_release(dl, s);
        for (b = 0; b < BLOCKS(2.0f) && drumline_sounding(dl); b++)
            render();
        if (drumline_sounding(dl))
            return -2;
    }
    drumline_hit(dl, 9, 127, 0, 0, 0);
    for (b = 0; b < BLOCKS(4.0f); b++) {
        render();
        pk = fm_maxf(pk, blk_peak());
        if (!drumline_sounding(dl)) {
            end = b;
            break;
        }
    }
    *peak = pk;
    return end;
}
static void t_909_reused_voice(void)
{
    float p0, p1;
    int e0 = t909_len(0, &p0), e1 = t909_len(1, &p1);
    snprintf(name_buf, sizeof name_buf, "t_909_reused_voice: open hat on a fresh voice %d blocks, on a pack voice's %d (the same); "
             "peak %.1f / %.1f dBFS", e0, e1, (double)dbfs(p0), (double)dbfs(p1));
    check(name_buf, e0 > 0 && e1 == e0 && p1 == p0 && !nan_seen);
    kit_default();
}
/* (ps P5, I2) the sewing machine's release is PhotoSynthesis' glue's too (the rewind's zip in drumline_release's drone
 * path, dv_drone widened): its 30 ms stop byte for byte. Held then let go (free, synced, loop), let go in its lag, a
 * one-shot, a choke: the output's FNV-1a hash, printed; drumline_test.sh compares the Fiber-live build's (PhotoSynthesis
 * held: no photo glue built) with the both-live build's ("sewrel") */
static void t_sew_release_unchanged(void)
{
    static const struct { int mode, rate, sync, lag, rel, ch; } C[6] = {
        {PM_GATED, 98, 0, 0, 120, -1}, {PM_GATED, 40, 1, 0, 200, -1}, {PM_LOOP, 127, 0, 0, 90, -1},
        {PM_GATED, 98, 0, 127, 10, -1}, {PM_ONESHOT, 98, 0, 0, 30, -1}, {PM_GATED, 98, 0, 0, -1, 150}};
    uint32_t h = 2166136261u;
    for (int c = 0; c < 6; c++) {
        kit_default();
        sew_key(1, C[c].mode, C[c].rate, C[c].sync);
        par[TP_DRUM(1, DP_LAG)] = (uint8_t)C[c].lag;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (int b = 0; b < BLOCKS(0.8f); b++) {
            if (b == C[c].rel)
                drumline_release(dl, 1);
            if (b == C[c].ch)
                drumline_choke(dl);
            render();
            for (int i = 0; i < BLK; i++) {
                uint32_t u[2];
                memcpy(&u[0], &L[i], 4);
                memcpy(&u[1], &R[i], 4);
                for (int j = 0; j < 8; j++)
                    h = (h ^ (u[j >> 2] >> (8 * (j & 3)) & 255u)) * 16777619u;
            }
        }
        h ^= (uint32_t)drumline_sounding(dl);
    }
    printf("t_sew_release_unchanged: hash %08x\n", h);
    check("t_sew_release_unchanged: (I2) the sewing machine's release rendered (its hash: drumline_test.sh compares the "
          "builds)", !nan_seen && h != 2166136261u);
    kit_default();
}
/* five held sewing voices start together (four caches, held trains own two at most: two cores, the other three's
 * layers alone), then four sample one-shots: no held voice's cache is taken, none is switched off; the sample voices
 * have the two caches left (the first of them sounds) */
static void t_cache_held_keeps(void)
{
    int i, core0 = 0, core1 = 0, run = 1, ev = 1;
    int nv;
    kit_default();
    for (i = 0; i < 5; i++)
        sew_key(i, PM_GATED, 98, 0);
    for (i = 5; i < 9; i++) {
        key_model(i, DM_SAMPLE);
        par[TP_DRUM(i, DP_MODE)] = PM_ONESHOT;
    }
    drumline_init(dl, par);
    for (i = 0; i < 5; i++)
        drumline_hit(dl, i, 127, 0, 0, 0);
    render();
    render();
    for (i = 0; i < 5; i++)
        core0 |= (pkv_of(i).flags & PKV_CORE) ? 1 << i : 0;
    for (i = 5; i < 9; i++)
        drumline_hit(dl, i, 127, 0, 0, 0);
    render();
    render();
    nv = drumline_voices(dl);                         /* (a sample voice without a cache ends at once) */
    for (i = 0; i < 5; i++)
        core1 |= (pkv_of(i).flags & PKV_CORE) ? 1 << i : 0;
    snprintf(name_buf, sizeof name_buf, "t_cache_held_keeps: two cores sound (0x%x), still after four sample hits (0x%x)",
             core0, core1);
    check(name_buf, core0 == 0x03 && core1 == core0);
    snprintf(name_buf, sizeof name_buf, "t_cache_held_keeps: sample one-shots sound beside five held trains (%d voices)",
             nv);
    check(name_buf, nv >= 6);
    for (i = 0; i < 5; i++) {
        sew_run_t r = sew_run(i, i ? BLOCKS(0.2f) : BLOCKS(0.6f), 0);   /* (the kit renders on: 1.4 s for the last) */
        run &= (pkv_of(i).flags & PKV_TRAIN) != 0;
        ev &= r.n >= 1;
    }
    check("t_cache_held_keeps: all five held voices run on and keep stitching", run && ev && !nan_seen);
}
static void t_pack_no_core(void)
{
    pk_view_t o;
    int i;
    float pk = 0.0f;
    kit_default();
    for (i = 0; i < 5; i++)
        sew_key(i, PM_GATED, 98, 0);
    drumline_init(dl, par);
    for (i = 0; i < 5; i++)
        drumline_hit(dl, i, 127, 0, 0, 0);
    for (i = 0; i < BLOCKS(0.06f); i++) {             /* (the fifth: no cache at its first onset) */
        render();
        o = pkv_of(4);
        pk = fm_maxf(pk, (float)o.level);
        if (o.flags & PKV_CORE)
            break;
    }
    o = pkv_of(4);
    snprintf(name_buf, sizeof name_buf, "t_pack_no_core: no cache: no core, its layers sound (level %d)", (int)pk);
    check(name_buf, !(o.flags & PKV_CORE) && o.events == 1 && (o.flags & PKV_TRAIN) && pk > 0.0f && !nan_seen);
}
/* a cache only while a core sounds (F7): five held voices together, four at 1 stitch a second, the fifth at 2: the fifth
 * has no core at first; the others' cores end (100 .. 146 ms) and give their caches back, so its next onset (0.47 s,
 * before theirs) has one */
static void t_cache_freed(void)
{
    int i, b, first = 0, later = 0;
    kit_default();
    for (i = 0; i < 5; i++)
        sew_key(i, PM_GATED, i < 4 ? 0 : 32, 0);
    drumline_init(dl, par);
    for (i = 0; i < 5; i++)
        drumline_hit(dl, i, 127, 0, 0, 0);
    for (b = 0; b < BLOCKS(0.8f); b++) {
        render();
        if (b < BLOCKS(0.05f))
            first |= (pkv_of(4).flags & PKV_CORE) != 0;
        else if (pkv_of(4).events >= 2)
            later |= (pkv_of(4).flags & PKV_CORE) != 0;
    }
    check("t_cache_freed: the fifth voice: no core at first, a core at its next onset (the caches given back)",
          !first && later && pkv_of(4).events >= 2);
}
/* the cap: five held trains (all running, their onsets due) and one sample one-shot: the one-shot finds a cache */
static void t_cache_cap(void)
{
    int i, b, nv;
    kit_default();
    for (i = 0; i < 5; i++)
        sew_key(i, PM_GATED, 127, 0);
    key_model(5, DM_SAMPLE);
    par[TP_DRUM(5, DP_MODE)] = PM_ONESHOT;
    drumline_init(dl, par);
    for (i = 0; i < 5; i++)
        drumline_hit(dl, i, 127, 0, 0, 0);
    for (b = 0; b < BLOCKS(0.3f); b++)
        render();
    drumline_hit(dl, 5, 127, 0, 0, 0);
    for (b = 0; b < 4; b++)
        render();
    nv = drumline_voices(dl);                         /* (a sample voice without a cache ends at once) */
    snprintf(name_buf, sizeof name_buf, "t_cache_cap: five held trains, a sample one-shot sounds (%d voices: 6)", nv);
    check(name_buf, nv == 6 && !nan_seen);
}
/* a generator's hit (and a short step) in loop mode: one stitch, no restart */
static void t_sew_loop_gen(void)
{
    sew_run_t r;
    kit_default();
    sew_key(1, PM_LOOP, 98, 0);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, DL_HIT_GEN, 0);
    r = sew_run(1, BLOCKS(1.0f), 0);
    snprintf(name_buf, sizeof name_buf, "t_sew_loop_gen: loop mode, a generator's hit: %d stitch (1), silent at %.2f s",
             r.n, r.quiet < 0 ? -1.0 : (double)r.quiet * BLK / SR);
    check(name_buf, r.n == 1 && r.quiet >= 0 && r.quiet <= BLOCKS(0.2f));
}
/* every corner of the seven knobs, eight held voices at the end: finite, bounded */
static void t_sew_bounded(void)
{
    int c, b, i, ok = 1;
    float pk = 0.0f;
    for (c = 0; c < 128; c++) {
        kit_default();
        sew_key(1, PM_GATED, c & 1 ? 127 : 0, (c >> 1) & 1);
        for (i = 2; i < 7; i++)
            par[knob_par(1, i)] = (uint8_t)((c >> i) & 1 ? 127 : 0);
        par[TP_DRUM(1, DP_RANDOM)] = 127;
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(0.25f); b++) {
            render();
            pk = fm_maxf(pk, blk_peak());
        }
    }
    kit_default();
    for (i = 0; i < 8; i++) {
        sew_key(i, PM_GATED, 127, 0);
        par[knob_par(i, 2)] = par[knob_par(i, 3)] = 127;
    }
    drumline_init(dl, par);
    for (i = 0; i < 8; i++)
        drumline_hit(dl, i, 127, 24, 0, 0);
    for (b = 0; b < BLOCKS(0.5f); b++) {
        render();
        ok &= blk_peak() < 8.0f;
    }
    snprintf(name_buf, sizeof name_buf, "t_sew_bounded: 128 corners, one voice: peak %.3f (< 1.5); eight: finite", (double)pk);
    check(name_buf, pk < 1.5f && pk > 0.01f && ok && !nan_seen);
}
/* ---- Fiber Art Task 6: the scissors (65), the punch (66), the knitting needles (67) ---- */
/* key s on a pack model, its defaults, mode, then knobs 1..4 as given (-1: the default), the random off */
static void fa_key(int s, int model, int mode, int k1, int k2, int k3, int k4)
{
    const int kv[4] = {k1, k2, k3, k4};
    int k;
    key_model(s, model);
    par[TP_DRUM(s, DP_MODE)] = (uint8_t)mode;
    par[TP_DRUM(s, DP_RANDOM)] = 0;
    for (k = 0; k < 4; k++)
        if (kv[k] >= 0)
            par[TP_DRUM(s, DP_K1 + k)] = (uint8_t)kv[k];
}
/* a hit of key 1 alone (the kit's random off): its mono mix into pbuf (n samples at most); the time it fell silent
 * (-1: still sounding at the end); the onsets and whether each was core b's (bit i: onset i) */
typedef struct { int n, quiet, onsets, bmask, at[16]; float peak; } fa_hit_t;
static int fa_flags;                                  /* (the hit's DL_HIT_* flags: 0, a short step, a generator's) */
static fa_hit_t fa_hit(int n)
{
    fa_hit_t h;
    int b, i, ev = 0;
    memset(&h, 0, sizeof h);
    h.quiet = -1;
    par[TP_S] = 0;
    drumline_tempo(120.0f);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, fa_flags, 0);
    for (b = 0; b * BLK < n; b++) {
        pk_view_t o;
        render();
        o = pkv_of(1);
        if (o.events != ev && h.onsets < 16) {        /* (fewer: a loop's restart) */
            h.at[h.onsets] = b * BLK;
            h.bmask |= (o.flags & PKV_B) ? 1 << h.onsets : 0;
            h.onsets += o.events > ev ? o.events - ev : o.events;
        }
        ev = o.events;
        for (i = 0; i < BLK && b * BLK + i < PMAX; i++) {
            pbuf[b * BLK + i] = (L[i] + R[i]) * 0.7071f;
            h.peak = fm_maxf(h.peak, fm_maxf(fm_fabsf(L[i]), fm_fabsf(R[i])));
        }
        if (h.quiet < 0 && !drumline_sounding(dl))
            h.quiet = b * BLK;
    }
    h.n = n < PMAX ? n : PMAX;
    return h;
}
/* the power-weighted spectral centroid of pbuf[0, n), 100 Hz .. 16 kHz in 50 Hz steps (Hann) */
static float centroid(int n)
{
    double s = 0.0, sf = 0.0;
    float f;
    for (f = 100.0f; f <= 16000.0f; f += 50.0f) {
        float m = mag_at(pbuf, n, f);
        s += (double)(m * m);
        sf += (double)(m * m) * (double)f;
    }
    return s > 0.0 ? (float)(sf / s) : 0.0f;
}
/* the energy of pbuf[0, n) below hi Hz (20 Hz on, 5 Hz steps; a hit from its onset) */
static float energy_below(int n, float hi)
{
    float f, e = 0.0f;
    for (f = 20.0f; f <= hi; f += 5.0f) {
        double re = 0.0, im = 0.0, w = 6.283185307179586 * (double)f / SR;
        int i, t0 = n * 4 / 5;
        for (i = 0; i < n; i++) {             /* (flat from the onset, which rises from silence; a cosine fade over the
                                               * last fifth: a Hann window would hide a short thump at its start) */
            double hw = i < t0 ? 1.0 : 0.5 + 0.5 * cos(3.141592653589793 * (i - t0) / (double)(n - t0));
            re += hw * (double)pbuf[i] * cos(w * i);
            im -= hw * (double)pbuf[i] * sin(w * i);
        }
        e += (float)((re * re + im * im) / ((double)n * n));
    }
    return e;
}
/* the strongest band of pbuf[0, n) from 600 Hz to 8 kHz, 1/24 octave steps (each the mean over +-4 %) */
static float peak_hz(int n)
{
    float f, best = 0.0f, bf = 0.0f;
    for (f = 600.0f; f <= 8000.0f; f *= 1.0293022f) {
        float m = band_at(pbuf, n, f);
        if (m > best) {
            best = m;
            bf = f;
        }
    }
    return bf;
}
/* the patch a hit of the model makes: its defaults, knobs 1..4 as given (-1: the default), no random */
static pk_patch_t patch_of(int model, int k1, int k2, int k3, int k4)
{
    const int kv[4] = {k1, k2, k3, k4};
    float k[8];
    pk_patch_t p;
    int i, r = dm_row(model);
    for (i = 0; i < 4; i++) {
        k[i] = (float)(kv[i] >= 0 ? kv[i] : DM_DEFAULT[r][i]) * (1.0f / 127.0f);
        k[4 + i] = (float)DM_DEFAULT2[r][i] * (1.0f / 127.0f);
    }
    fiber_patch(model, k, 0.0f, &p);
    return p;
}
/* P3: held (gated), the scissors snip on at their speed, 1.5 (0) .. 12 (127) snips a second (a mean gap within 10 %),
 * alternating core a and b, whatever the pitch (at -12 st the same spacing as at 0: no longer the pitch's) */
static void t_scissors_speed(void)
{
    static const int SP[3] = {0, 127, 64}, PI[3] = {64, 64, 0};
    for (int c = 0; c < 3; c++) {
        float want = 1.0f / (1.5f * fm_exp2f(3.0f * (float)SP[c] / 127.0f)), g = -1.0f;
        int n, alt = 1;
        fa_hit_t h;
        kit_default();
        fa_key(1, DM_SCISSORS, PM_GATED, SP[c], -1, -1, PI[c]);
        h = fa_hit(SR * 2);
        n = h.onsets < 16 ? h.onsets : 16;
        if (n > 1)
            g = (float)(h.at[n - 1] - h.at[0]) / (float)(n - 1) / (float)SR;
        for (int i = 0; i < n; i++)
            alt &= ((h.bmask >> i) & 1) == (i & 1);
        snprintf(name_buf, sizeof name_buf, "t_scissors_speed: held, speed %d, pitch %d: %d snips %.0f ms apart (%.0f), a/b alternate",
                 SP[c], PI[c], h.onsets, (double)g * 1000.0, (double)want * 1000.0);
        check(name_buf, n >= 3 && fm_fabsf(g - want) <= 0.1f * want + (float)BLK / (float)SR && alt && h.quiet < 0 &&
                            !nan_seen);
    }
}
static void t_scissors_fabric(void)
{
    float c0, c1;
    kit_default();
    fa_key(1, DM_SCISSORS, PM_ONESHOT, 0, 0, 0, -1);    /* one snip, a dull blade (no ring), silk */
    fa_hit(SR / 4);
    c0 = centroid(SR / 4);
    fa_key(1, DM_SCISSORS, PM_ONESHOT, 0, 0, 127, -1);  /* denim */
    fa_hit(SR / 4);
    c1 = centroid(SR / 4);
    snprintf(name_buf, sizeof name_buf, "t_scissors_fabric: centroid silk %.0f Hz, denim %.0f Hz (>= 1 octave apart)",
             (double)c0, (double)c1);
    check(name_buf, c1 > 0.0f && c0 >= 2.0f * c1);
}
static void t_punch_thud(void)
{
    float e0, e1;
    kit_default();
    fa_key(1, DM_PUNCH, PM_ONESHOT, 0, -1, -1, -1);
    fa_hit(SR * 3 / 10);
    e0 = energy_below(SR * 3 / 10, 120.0f);
    fa_key(1, DM_PUNCH, PM_ONESHOT, 127, -1, -1, -1);
    fa_hit(SR * 3 / 10);
    e1 = energy_below(SR * 3 / 10, 120.0f);
    snprintf(name_buf, sizeof name_buf, "t_punch_thud: energy < 120 Hz, thud 127 / thud 0 = %.1f (>= 4)",
             (double)(e1 / (e0 + 1e-20f)));
    check(name_buf, e1 > 0.0f && e1 >= 4.0f * e0);
}
/* ring 0: no resonator, the hit ends by 300 ms; ring 127: its ring, the spectrum at its centre from 15 ms (past the
 * crack's flam) to 115 ms +6 dB over ring 0's at least (pack.h holds a ring to Q 60: at 1.2 kHz a 16 ms time
 * constant), and the hit rings on past the core: its centre from the press's end (fa punch b, 77 ms since Task 10's
 * gate, after the 10 ms flam) for 30 ms over ring 0's (the voice's end is the thump's in both since the gate: no
 * longer a measure of the ring) */
static void t_punch_ring(void)
{
    fa_hit_t h0, h1;
    float b0, b1, t0, t1, hz = patch_of(DM_PUNCH, -1, -1, 127, -1).res_hz, g0 = patch_of(DM_PUNCH, -1, -1, 0, -1).res_gain;
    const smp_t *pb = smp_pack(PKC_PUNCH_B);
    const int end = SR * 10 / 1000 + (pb ? (int)((float)pb->n * (float)SR / (float)pb->rate) : SR / 10);
    kit_default();
    fa_key(1, DM_PUNCH, PM_ONESHOT, -1, -1, 0, -1);
    h0 = fa_hit(SR / 2);
    b0 = mag_at(pbuf + SR * 15 / 1000, SR / 10, hz);
    t0 = mag_at(pbuf + end, SR * 30 / 1000, hz);
    fa_key(1, DM_PUNCH, PM_ONESHOT, -1, -1, 127, -1);
    h1 = fa_hit(SR / 2);
    b1 = mag_at(pbuf + SR * 15 / 1000, SR / 10, hz);
    t1 = mag_at(pbuf + end, SR * 30 / 1000, hz);
    snprintf(name_buf, sizeof name_buf, "t_punch_ring: ring 0 none (%g), silent at %.0f ms (<= 300); 127: %.0f Hz x%.1f (>= 2), "
             "past the core (%d ms) x%.1f (>= 2)", (double)g0, h0.quiet < 0 ? -1.0 : (double)h0.quiet * 1000.0 / SR,
             (double)hz, (double)(b1 / (b0 + 1e-20f)), end * 1000 / SR, (double)(t1 / (t0 + 1e-20f)));
    check(name_buf, g0 == 0.0f && h0.quiet >= 0 && h0.quiet <= SR * 3 / 10 && b1 >= 2.0f * b0 && t1 >= 2.0f * t0 &&
                    (h1.quiet < 0 || h1.quiet >= h0.quiet));
}
/* Fix round 1 (I1), P3: held cutting at the default speed pitched down an octave keeps its cores' loud part (158 ms
 * in at -12 st, inside the default 236 ms gap): its peak within 6 dB of the cut at pitch 0 (the knob at 64); dull
 * blade, silk */
static void t_scissors_pitch_core(void)
{
    fa_hit_t h0, h1;
    kit_default();
    fa_key(1, DM_SCISSORS, PM_GATED, 64, 0, 0, 64);
    h0 = fa_hit(SR * 2);
    fa_key(1, DM_SCISSORS, PM_GATED, 64, 0, 0, 0);
    h1 = fa_hit(SR * 2);
    snprintf(name_buf, sizeof name_buf, "t_scissors_pitch_core: held cut at -12 st peak %.1f dB re 0 st (> -6), %d snips (>= 7)",
             (double)(dbfs(h1.peak) - dbfs(h0.peak)), h1.onsets);
    check(name_buf, h1.onsets >= 7 && dbfs(h1.peak) > dbfs(h0.peak) - 6.0f);
}
/* (I2) the blade's ring heard: one snip, silk; blade 64 and 127 against 0: the spectrum at the ring's centre over the
 * first 30 ms +12 dB at least, and the ring struck (its strike, pack.h res_kick): the snip's level over those 30 ms
 * +3 dB at 127 */
static void t_scissors_blade(void)
{
    static const int BL[2] = {64, 127};
    float b0, b1, r0, r1;
    int i;
    for (i = 0; i < 2; i++) {
        float hz = patch_of(DM_SCISSORS, 0, BL[i], 0, -1).res_hz;
        kit_default();
        fa_key(1, DM_SCISSORS, PM_ONESHOT, 0, 0, 0, -1);
        fa_hit(SR / 10);
        b0 = mag_at(pbuf, SR * 3 / 100, hz);
        r0 = rms_of(pbuf, SR * 3 / 100);
        fa_key(1, DM_SCISSORS, PM_ONESHOT, 0, BL[i], 0, -1);
        fa_hit(SR / 10);
        b1 = mag_at(pbuf, SR * 3 / 100, hz);
        r1 = rms_of(pbuf, SR * 3 / 100);
        snprintf(name_buf, sizeof name_buf, "t_scissors_blade: blade %d at its ring (%.0f Hz) %+.1f dB (>= 12), level %+.1f dB%s",
                 BL[i], (double)hz, (double)(dbfs(b1) - dbfs(b0)), (double)(dbfs(r1) - dbfs(r0)), i ? " (>= 3)" : "");
        check(name_buf, b1 >= 4.0f * b0 && b0 > 0.0f && (!i || r1 >= 1.41f * r0));
    }
}
/* (I3, P3) a short step or a generator's hit plays one unit of a model that loops while held: one snip, one click, or
 * one click-clack of a pair (the punch its flam: t_fiber_punch_flam); gated, so the held key changes nothing */
static void t_fiber_short_one(void)
{
    static const int M[3] = {DM_SCISSORS, DM_KNIT, DM_KNIT}, PAIR[3] = {-1, 0, 1}, SG[2] = {DL_HIT_SHORT, DL_HIT_GEN};
    int mi, i;
    for (mi = 0; mi < 3; mi++)
        for (i = 0; i < 2; i++) {
            fa_hit_t h;
            int want = PAIR[mi] == 1 ? 2 : 1;
            kit_default();
            fa_key(1, M[mi], PM_GATED, M[mi] == DM_SCISSORS ? 127 : -1, -1, PAIR[mi], -1);
            fa_flags = SG[i];
            h = fa_hit(SR);
            fa_flags = 0;
            snprintf(name_buf, sizeof name_buf, "t_fiber_short_one: %s%s, %s: %d onsets (%d), ends (%d)", DM_NAME[dm_row(M[mi])],
                     PAIR[mi] == 1 ? " pair" : PAIR[mi] == 0 ? " single" : "", i ? "a generator's hit" : "a short step",
                     h.onsets, want, h.quiet);
            check(name_buf, h.onsets == want && h.quiet > 0 && h.peak > 0.01f);
        }
}
/* P3: held (gated, a key or a step) the scissors and the knitting needles loop like the sewing machine: a snip train
 * alternating a and b; the click (single) or the click-clack (pair, alternating) at the rate. 1 s held, then the
 * release: no onset after it (a pair let go after its click: its clack, P4), the voice gone within 0.4 s (no hung
 * voice). One-shot mode: one unit, nothing held */
static void t_fiber_held_loop(void)
{
    static const struct { int m, mode, k3, min, alt; const char *what; } C[4] = {
        {DM_SCISSORS, PM_GATED, -1, 4, 1, "scissors held"},   {DM_KNIT, PM_GATED, 0, 8, 0, "knit single held"},
        {DM_KNIT, PM_GATED, 1, 8, 1, "knit pair held"},      {DM_SCISSORS, PM_ONESHOT, -1, 1, 0, "scissors one-shot"}};
    for (int c = 0; c < 4; c++) {
        int b, ev = 0, n = 0, after = 0, quiet = -1, alt = 1;
        kit_default();
        fa_key(1, C[c].m, C[c].mode, 64, -1, C[c].k3, -1);
        par[TP_S] = 0;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(1.0f); b++) {
            pk_view_t o;
            render();
            o = pkv_of(1);
            if (o.events > ev) {
                alt &= !!(o.flags & PKV_B) == (C[c].alt && !(o.events & 1));
                n += o.events - ev;
            }
            ev = o.events;
        }
        drumline_release(dl, 1);
        for (b = 0; b < BLOCKS(0.6f); b++) {
            pk_view_t o;
            render();
            o = pkv_of(1);
            after += o.events > ev && !(o.flags & PKV_END);
            ev = o.events;
            if (quiet < 0 && !drumline_sounding(dl))
                quiet = b;
        }
        snprintf(name_buf, sizeof name_buf, "t_fiber_held_loop: %s: %d onsets in 1 s (%s%d), core b alternating %d; after the "
                 "release %d onsets, silent at %.2f s", C[c].what, n, C[c].mode == PM_ONESHOT ? "" : ">= ", C[c].min, alt,
                 after, quiet < 0 ? -1.0 : (double)quiet * BLK / SR);
        check(name_buf, (C[c].mode == PM_ONESHOT ? n == C[c].min : n >= C[c].min) && alt &&
                            after == (C[c].alt && C[c].m == DM_KNIT ? (n & 1) : 0) && quiet >= 0 &&
                            quiet <= BLOCKS(0.4f) && drumline_voices(dl) == 0 && !nan_seen);
    }
}
/* P4 (review I1): a gated knit pair let go mid-pair completes its clack: released 10 ms after the hit (a quick tap) and
 * mid-gap after the click, exactly 2 onsets, the second core b; a held loop let go just after a clack stops there (an
 * even count); none ring on: silent within 0.4 s */
static void t_knit_pair_release(void)
{
    static const struct { float at; const char *what; } C[3] = {{0.010f, "released 10 ms in"}, {0.050f, "released mid-gap"},
                                                                {0.0f, "released after a clack"}};
    for (int c = 0; c < 3; c++) {
        int b, ev = 0, bm = 0, quiet = -1, rel = -1;
        kit_default();
        fa_key(1, DM_KNIT, PM_GATED, 64, -1, 1, -1);  /* (rate 64: 99 ms apart) */
        par[TP_S] = 0;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(1.0f); b++) {
            pk_view_t o;
            if (rel < 0 && (C[c].at > 0.0f ? b == BLOCKS(C[c].at) : ev == 4)) {
                drumline_release(dl, 1);
                rel = ev;
            }
            render();
            o = pkv_of(1);
            if (o.events > ev && o.events <= 16)
                bm |= (o.flags & PKV_B) ? 1 << (o.events - 1) : 0;
            ev = o.events > ev ? o.events : ev;
            if (quiet < 0 && !drumline_sounding(dl))
                quiet = b;
        }
        snprintf(name_buf, sizeof name_buf, "t_knit_pair_release: a gated pair %s (at onset %d): %d onsets (%d), b mask 0x%x, "
                 "silent at %.2f s", C[c].what, rel, ev, c < 2 ? 2 : 4, bm, quiet < 0 ? -1.0 : (double)quiet * BLK / SR);
        check(name_buf, ev == (c < 2 ? 2 : 4) && bm == (c < 2 ? 2 : 0xa) && quiet >= 0 && quiet <= BLOCKS(0.6f) && !nan_seen);
    }
}
/* P4 (review minor): the needles' pair switch follows while held: single -> pair, the onsets after it alternate (core b
 * every second); pair -> single, no core b after it */
static void t_knit_pair_follow(void)
{
    for (int c = 0; c < 2; c++) {
        int b, ev, bm = 0, n = 0;
        kit_default();
        fa_key(1, DM_KNIT, PM_GATED, 64, -1, c ? 1 : 0, -1);
        par[TP_S] = 0;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(0.45f); b++)
            render();
        ev = pkv_of(1).events;
        par[TP_DRUM(1, DP_K3)] = (uint8_t)(c ? 0 : 1);
        drumline_knob(dl, TP_DRUM(1, DP_K3));
        for (b = 0; b < BLOCKS(0.6f); b++) {
            pk_view_t o;
            render();
            o = pkv_of(1);
            if (o.events > ev && n < 16)
                bm |= (o.flags & PKV_B) ? 1 << n : 0, n++;
            ev = o.events;
        }
        snprintf(name_buf, sizeof name_buf, "t_knit_pair_follow: held, %s: %d onsets after, b mask 0x%x (%s)",
                 c ? "pair -> single" : "single -> pair", n, bm, c ? "none" : "every second");
        for (b = 1, ev = 1; b < n; b++)               /* (alternating: each onset's core the other one) */
            ev &= ((bm >> b) & 1) != ((bm >> (b - 1)) & 1);
        check(name_buf, n >= 4 && (c ? bm == 0 : ev == 1));
    }
}
/* P3 with P2: a held loop follows its speed (scissors 0 -> 127) and its rate (knit 0 -> 127) without a restart: after
 * the turn the onsets come at the new spacing (a mean within 15 %), the count running on */
static void t_fiber_held_follow(void)
{
    static const int M[2] = {DM_SCISSORS, DM_KNIT};
    for (int c = 0; c < 2; c++) {
        float want = c ? 1.0f / 25.0f : 1.0f / 12.0f, g = -1.0f;
        int b, ev, ev0, n = 0, at[64];
        kit_default();
        fa_key(1, M[c], PM_GATED, 0, -1, c ? 0 : -1, -1);
        par[TP_S] = 0;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(0.9f); b++)
            render();
        ev0 = ev = pkv_of(1).events;
        par[TP_DRUM(1, DP_K1)] = 127;
        drumline_knob(dl, TP_DRUM(1, DP_K1));
        for (b = 0; b < BLOCKS(0.5f); b++) {
            pk_view_t o;
            render();
            o = pkv_of(1);
            if (o.events > ev && n < 64)
                at[n++] = b * BLK;
            ev = o.events;
        }
        if (n > 2)
            g = (float)(at[n - 1] - at[1]) / (float)(n - 2) / (float)SR;
        snprintf(name_buf, sizeof name_buf, "t_fiber_held_follow: %s 0 -> 127 held: %d onsets in 0.5 s, %.1f ms apart (%.1f), "
                 "count %d -> %d", c ? "knit rate" : "scissors speed", n, (double)g * 1000.0, (double)want * 1000.0, ev0, ev);
        check(name_buf, n >= 4 && ev > ev0 && ev0 >= 1 && fm_fabsf(g - want) <= 0.15f * want + (float)BLK / (float)SR);
    }
}
/* the punch plays both its crack and its press on every trigger, a short step or a generator's hit too: two onsets,
 * core a (the crack) then core b (the press) about 10 ms later */
static void t_fiber_punch_flam(void)
{
    static const int SG[2] = {DL_HIT_SHORT, DL_HIT_GEN};
    int i;
    for (i = 0; i < 2; i++) {
        fa_hit_t h;
        kit_default();
        fa_key(1, DM_PUNCH, PM_GATED, -1, 127, -1, -1);
        fa_flags = SG[i];
        h = fa_hit(SR);
        fa_flags = 0;
        snprintf(name_buf, sizeof name_buf, "t_fiber_punch_flam: %s: %d onsets (2), press %.1f ms after the crack (7..14), b mask %d (2)",
                 i ? "a generator's hit" : "a short step", h.onsets, h.onsets > 1 ? (double)(h.at[1] - h.at[0]) * 1000.0 / SR : -1.0,
                 h.bmask);
        check(name_buf, h.onsets == 2 && h.bmask == 2 && h.at[1] - h.at[0] >= SR * 7 / 1000 - BLK &&
                            h.at[1] - h.at[0] <= SR * 14 / 1000 + BLK && h.quiet > 0 && h.peak > 0.01f);
    }
}
/* ---- post-round fix P2: a pack voice follows its key's knobs while it sounds (drumline_knob, pack.h pk_update) ---- */
/* the largest step between two samples of key 1's mono mix over the block just rendered (x0: the last block's last) */
static float blk_step(float *x0)
{
    float w = 0.0f;
    for (int i = 0; i < BLK; i++) {
        float x = (L[i] + R[i]) * 0.7071f;
        w = fm_maxf(w, fm_fabsf(x - *x0));
        *x0 = x;
    }
    return w;
}
/* a held sewing machine (wobble 0, no random), its rate turned mid-gap: free 40 (2.6 stitches a second) to 110 (13.4),
 * and synced 1/4 to 1/16 at 120 BPM. The train goes on (its onsets count on: no restart). Free: no onset at the turn,
 * the next stitch where the gap's phase said (the rest of the gap at the new rate), then the new spacing; the hum's
 * phase continuous (the largest step between samples at the turn no larger than in the block before, plus a little).
 * Synced (P4): the grid kept, not the phase: the turn falls on a 1/16 line (2.5 quarter notes in), so the next stitch
 * at once, and every stitch after it on the 1/16 grid from the hit */
static void t_fiber_follow_rate(void)
{
    static const int SYNC[2] = {0, 1}, R0[2] = {40, 0}, R1[2] = {110, 40};
    for (int c = 0; c < 2; c++) {
        float p0 = SYNC[c] ? 0.5f : 1.0f / fm_exp2f((float)R0[c] * (4.32192809f / 127.0f));
        float p1 = SYNC[c] ? 0.125f : 1.0f / fm_exp2f((float)R1[c] * (4.32192809f / 127.0f));
        float x0 = 0.0f, w_before = 0.0f, w_at = 0.0f, first, worst = 0.0f, ph, want, grid = 0.0f;
        int at[64], n = 0, b, ev0, ev, ok = 1;
        pk_view_t o;
        kit_default();
        sew_key(1, PM_GATED, R0[c], SYNC[c]);
        par[TP_DRUM(1, DP_RANDOM)] = 0;
        par[knob_par(1, 5)] = 0;                      /* (wobble 0: the gaps exact) */
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(p0 * 2.5f); b++) {     /* two gaps and a half: mid-gap */
            render();
            w_before = blk_step(&x0);
        }
        o = pkv_of(1);
        ev0 = ev = o.events;
        ph = (float)o.phase * (1.0f / 255.0f);
        par[TP_DRUM(1, DP_K1)] = (uint8_t)R1[c];
        drumline_knob(dl, TP_DRUM(1, DP_K1));
        for (b = 0; b < BLOCKS(0.8f); b++) {
            render();
            if (!b)
                w_at = blk_step(&x0);
            o = pkv_of(1);
            if (o.events > ev && n < 64)
                at[n++] = b * BLK;
            ev = o.events;
        }
        first = n ? (float)at[0] / (float)SR : -1.0f;
        want = SYNC[c] ? 0.0f : (1.0f - ph) * p1;
        ok &= n >= 4 && fm_fabsf(first - want) <= 2.5f * BLK / (float)SR;
        if (!SYNC[c])
            ok &= at[0] > 0 && w_at <= w_before * 1.5f + 0.002f;
        for (int i = 1; i < n; i++) {
            float g = (float)(at[i] - at[i - 1]) / (float)SR;
            worst = fm_maxf(worst, fm_fabsf(g - p1));
        }
        for (int i = 0; SYNC[c] && i < n; i++) {      /* (the grid from the hit: each onset's block within 1.5 of a line) */
            float t = (float)(BLOCKS(p0 * 2.5f) * BLK + at[i]) / (float)SR, g = fmodf(t, p1);
            grid = fm_maxf(grid, fm_minf(g, p1 - g));
        }
        ok &= worst <= 1.5f * BLK / (float)SR && grid <= 1.5f * BLK / (float)SR && ev == ev0 + n;
        snprintf(name_buf, sizeof name_buf, "t_fiber_follow_rate: %s: first at %.0f ms (%.0f), %d onsets %.0f ms apart (worst %.1f ms "
                 "off%s), count %d -> %d, step %.4f / %.4f", SYNC[c] ? "1/4 -> 1/16" : "2.6 -> 13.4/s", (double)first * 1000.0,
                 (double)want * 1000.0, n, (double)p1 * 1000.0, (double)worst * 1000.0, SYNC[c] ? ", on the 1/16 grid" : "", ev0,
                 ev, (double)w_at, (double)w_before);
        if (SYNC[c])
            snprintf(name_buf + strlen(name_buf), sizeof name_buf - strlen(name_buf), " grid %.1f ms", (double)grid * 1000.0);
        check(name_buf, ok && !nan_seen);
    }
}
/* a held sewing machine, its click 0 (the hum alone), the hum 0: turned to 127 mid-hold, it is heard in the next block
 * (above -60 dBFS where the unturned voice is silent), and from 100 to 150 ms after the turn its RMS is 70 % of a hit's
 * at 127 at least (over the same stretch of its hold); the train goes on (one onset so far: no restart) */
static float blk_ss(void)                             /* the block's sum of squares (the mono mix) */
{
    float s = 0.0f;
    for (int i = 0; i < BLK; i++)
        s += (L[i] + R[i]) * (L[i] + R[i]) * 0.5f;
    return s;
}
static void t_fiber_follow_hum(void)
{
    float pk_next, ss_ref = 0.0f, ss = 0.0f;
    const int b0 = BLOCKS(0.45f), b1 = b0 + BLOCKS(0.10f), b2 = b0 + BLOCKS(0.15f);
    int b, ev;
    kit_default();
    sew_key(1, PM_GATED, 0, 0);                       /* (1 stitch a second: one onset in all) */
    par[TP_DRUM(1, DP_RANDOM)] = 0;
    par[knob_par(1, 2)] = 127;
    par[knob_par(1, 3)] = 0;
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    for (b = 0; b < b2; b++) {
        render();
        ss_ref += b >= b1 ? blk_ss() : 0.0f;
    }
    par[knob_par(1, 2)] = 0;
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    for (b = 0; b < b0; b++)
        render();
    par[knob_par(1, 2)] = 127;
    drumline_knob(dl, knob_par(1, 2));
    render();
    pk_next = blk_peak();
    for (b = b0 + 1; b < b2; b++) {
        render();
        ss += b >= b1 ? blk_ss() : 0.0f;
    }
    ev = pkv_of(1).events;
    snprintf(name_buf, sizeof name_buf, "t_fiber_follow_hum: hum 0 -> 127 held: next block %.1f dBFS (> -60), 100..150 ms RMS "
             "%.0f %% of a hit at 127 (>= 70), onsets %d (1)", (double)dbfs(pk_next),
             (double)(100.0f * fm_sqrtf(ss / (ss_ref + 1e-20f))), ev);
    check(name_buf, dbfs(pk_next) > -60.0f && ss_ref > 0.0f && ss >= 0.49f * ss_ref && ev == 1 && !nan_seen);
}
/* the other models while they ring: a punch hit with its ring 0, the ring turned to 127 5 ms in: the spectrum at its
 * centre from 15 to 115 ms twice the unturned hit's at least; and the knob of another key changes nothing */
static void t_fiber_follow_ring(void)
{
    float hz = patch_of(DM_PUNCH, -1, -1, 127, -1).res_hz, m[3];
    for (int c = 0; c < 3; c++) {
        int b;
        kit_default();
        fa_key(1, DM_PUNCH, PM_ONESHOT, -1, -1, 0, -1);
        par[TP_S] = 0;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0; b * BLK < SR / 2; b++) {
            if (b == 4 && c) {
                par[TP_DRUM(1, DP_K3)] = 127;
                drumline_knob(dl, c == 1 ? TP_DRUM(1, DP_K3) : TP_DRUM(2, DP_K3));   /* (2: another key's knob) */
            }
            render();
            for (int i = 0; i < BLK && b * BLK + i < PMAX; i++)
                pbuf[b * BLK + i] = (L[i] + R[i]) * 0.7071f;
        }
        m[c] = mag_at(pbuf + SR * 15 / 1000, SR / 10, hz);
    }
    snprintf(name_buf, sizeof name_buf, "t_fiber_follow_ring: punch ring 0 -> 127 at 5 ms: %.0f Hz x%.1f (>= 2); another key's "
             "knob x%.2f (1)", (double)hz, (double)(m[1] / (m[0] + 1e-20f)), (double)(m[2] / (m[0] + 1e-20f)));
    check(name_buf, m[1] >= 2.0f * m[0] && m[2] == m[0]);
}
/* (minor 4) the thud's lower half: at 32 (a quarter) the thump's energy (under 250 Hz: all its sweep, which starts
 * higher the lighter the thud) a fair share of the full one's (linear, it was 3 %) */
static void t_punch_thud_curve(void)
{
    float e0, eq, e1;
    kit_default();
    fa_key(1, DM_PUNCH, PM_ONESHOT, 0, -1, -1, -1);
    fa_hit(SR * 3 / 10);
    e0 = energy_below(SR * 3 / 10, 250.0f);
    fa_key(1, DM_PUNCH, PM_ONESHOT, 32, -1, -1, -1);
    fa_hit(SR * 3 / 10);
    eq = energy_below(SR * 3 / 10, 250.0f);
    fa_key(1, DM_PUNCH, PM_ONESHOT, 127, -1, -1, -1);
    fa_hit(SR * 3 / 10);
    e1 = energy_below(SR * 3 / 10, 250.0f);
    snprintf(name_buf, sizeof name_buf, "t_punch_thud_curve: thud 32's thump energy %.0f %% of 127's (>= 10)",
             (double)(100.0f * (eq - e0) / (e1 - e0)));
    check(name_buf, eq - e0 >= 0.10f * (e1 - e0));
}
static void t_knit_pair(void)
{
    static const int RATE[3] = {0, 64, 127};
    fa_hit_t h;
    int i, ok = 1;
    char gaps[64] = "";
    kit_default();
    fa_key(1, DM_KNIT, PM_ONESHOT, 64, -1, 0, -1);
    h = fa_hit(SR);
    ok &= h.onsets == 1;
    for (i = 0; i < 3; i++) {
        float want = 0.25f * fm_exp2f((float)RATE[i] * (-2.64385619f / 127.0f)), g;   /* 250 .. 40 ms */
        fa_key(1, DM_KNIT, PM_ONESHOT, RATE[i], -1, 1, -1);
        h = fa_hit(SR);
        g = h.onsets == 2 ? (float)(h.at[1] - h.at[0]) / (float)SR : -1.0f;
        ok &= h.onsets == 2 && fm_fabsf(g - want) <= 0.003f;
        snprintf(gaps + strlen(gaps), sizeof gaps - strlen(gaps), " %.0f/%.0f", (double)g * 1000.0, (double)want * 1000.0);
    }
    snprintf(name_buf, sizeof name_buf, "t_knit_pair: single 1 onset, pair 2; gap ms (got/want):%s", gaps);
    check(name_buf, ok && !nan_seen);
}
static void t_knit_material(void)
{
    float w, m;
    kit_default();
    fa_key(1, DM_KNIT, PM_ONESHOT, -1, 0, 0, -1);
    fa_hit(SR / 10);
    w = peak_hz(SR / 10);
    fa_key(1, DM_KNIT, PM_ONESHOT, -1, 127, 0, -1);
    fa_hit(SR / 10);
    m = peak_hz(SR / 10);
    snprintf(name_buf, sizeof name_buf, "t_knit_material: the peak: wood %.0f Hz (< 1500), metal %.0f Hz (> 2500)",
             (double)w, (double)m);
    check(name_buf, w > 0.0f && w < 1500.0f && m > 2500.0f);
    {   /* the patch: wood core b, its resonator under 1.5 kHz and its Q low; metal core a, over 2.5 kHz, its Q high */
        pk_patch_t pw = patch_of(DM_KNIT, -1, 0, -1, -1), pm = patch_of(DM_KNIT, -1, 127, -1, -1);
        snprintf(name_buf, sizeof name_buf, "t_knit_material: wood: core %d, %.0f Hz Q %.0f; metal: core %d, %.0f Hz Q %.0f",
                 pw.core_a, (double)pw.res_hz, (double)pw.res_q, pm.core_a, (double)pm.res_hz, (double)pm.res_q);
        check(name_buf, pw.core_a == PKC_CLICK_B && pw.res_hz < 1500.0f && pm.core_a == PKC_CLICK_A &&
                            pm.res_hz > 2500.0f && pm.res_q >= 3.0f * pw.res_q);
    }
}
/* each model, every corner of its four knobs (a switch at 0 and 1), the random at 127, three hits each: finite, at most
 * 0 dBFS at volume 0 dB */
static void t_fiber_bounded(void)
{
    static const int M[3] = {DM_SCISSORS, DM_PUNCH, DM_KNIT};
    int mi, c, h, b, k;
    for (mi = 0; mi < 3; mi++) {
        float pk = 0.0f, lo = 1.0f;
        for (c = 0; c < 16; c++) {
            float hp = 0.0f;
            kit_default();
            key_model(1, M[mi]);
            for (k = 0; k < 4; k++)
                par[TP_DRUM(1, DP_K1 + k)] = (uint8_t)((c >> k) & 1 ? (fiber_switch(M[mi], k) ? 1 : 127) : 0);
            par[TP_DRUM(1, DP_RANDOM)] = 127;
            par[TP_S] = 127;
            drumline_init(dl, par);
            for (h = 0; h < 3; h++) {
                drumline_hit(dl, 1, 127, 0, 0, 0);
                for (b = 0; b < BLOCKS(0.4f); b++) {
                    render();
                    hp = fm_maxf(hp, blk_peak());
                }
            }
            pk = fm_maxf(pk, hp);
            lo = fm_minf(lo, hp);
        }
        snprintf(name_buf, sizeof name_buf, "t_fiber_bounded: %s: 16 corners x 3 hits, peak %.2f dBFS (<= 0), quietest %.1f",
                 DM_NAME[dm_row(M[mi])], (double)dbfs(pk), (double)dbfs(lo));
        check(name_buf, pk <= 1.0f && lo > 0.001f && !nan_seen);
    }
    kit_default();
}
/* each at its defaults: about the hats' level (-16..-8 dBFS: its trim); the switch and its text; the snips' count */
static void t_fiber_defaults(void)
{
    static const int M[3] = {DM_SCISSORS, DM_PUNCH, DM_KNIT};
    int mi;
    for (mi = 0; mi < 3; mi++) {
        fa_hit_t h;
        kit_default();
        fa_key(1, M[mi], PM_ONESHOT, -1, -1, -1, -1);
        h = fa_hit(SR);
        snprintf(name_buf, sizeof name_buf, "t_fiber_defaults: %s at its defaults: peak %.1f dBFS (-16..-8), ends (%d)",
                 DM_NAME[dm_row(M[mi])], (double)dbfs(h.peak), h.quiet);
        check(name_buf, dbfs(h.peak) > -16.0f && dbfs(h.peak) < -8.0f && h.quiet > 0);
    }
    {
        static const uint8_t key[DP_N];
        const char *a = fiber_knob_text(DM_KNIT, 2, 0, key), *b = fiber_knob_text(DM_KNIT, 2, 1, key);
        char s0[8] = "", s1[8] = "";                  /* (the speed's text: one static buffer) */
        const char *t = fiber_knob_text(DM_SCISSORS, 0, 0, key);
        if (t)
            snprintf(s0, sizeof s0, "%s", t);
        t = fiber_knob_text(DM_SCISSORS, 0, 127, key);
        if (t)
            snprintf(s1, sizeof s1, "%s", t);
        snprintf(name_buf, sizeof name_buf, "t_fiber_defaults: knit's pair a switch (single / pair); the scissors' speed "
                 "%s .. %s (1.5/s .. 12/s), named speed", s0, s1);
        check(name_buf, fiber_switch(DM_KNIT, 2) && !fiber_switch(DM_KNIT, 0) && !fiber_switch(DM_PUNCH, 1) && a && b &&
                            !strcmp(a, "single") && !strcmp(b, "pair") && !strcmp(s0, "1.5/s") && !strcmp(s1, "12/s") &&
                            !strcmp(DM_KNOB[dm_row(DM_SCISSORS)][0], "speed"));
    }
}
/* a hit of a finite train (here the punch's flam, two onsets) in loop mode: from the start again while held, as every
 * drum model loops; no restart after the release, the hit ends on its own */
static void t_fiber_loop_release(void)
{
    fa_hit_t h;
    int b, ev, after = 0, quiet = -1;
    kit_default();
    fa_key(1, DM_PUNCH, PM_LOOP, -1, -1, -1, -1);
    h = fa_hit(SR);
    drumline_release(dl, 1);
    ev = pkv_of(1).events;
    for (b = 0; b < BLOCKS(0.5f); b++) {
        pk_view_t o;
        render();
        o = pkv_of(1);
        after += o.events > 0 && o.events < ev;      /* (a restart: its count from 0 again; 0: ended) */
        ev = o.events;
        if (quiet < 0 && !drumline_sounding(dl))
            quiet = b;
    }
    snprintf(name_buf, sizeof name_buf, "t_fiber_loop_release: a punch looped 1 s: %d onsets (>= 4); after the release "
             "%d restarts, silent at %.2f s", h.onsets, after, quiet < 0 ? -1.0 : (double)quiet * BLK / SR);
    check(name_buf, h.onsets >= 4 && h.quiet < 0 && after == 0 && quiet >= 0 && quiet <= BLOCKS(0.35f));
}
/* built not live: every Fiber Art number is silent (no voice, no row); built live, each sounds (Task 6: all four) */
static void t_pack_not_live_silent(void)
{
    if (!(MOD_FIBER && FIBER_LIVE)) {
        check("t_pack_not_live_silent: 64..67 render zeros (not live)",
              hit_is_silent(DM_SEW) && hit_is_silent(DM_SCISSORS) && hit_is_silent(DM_PUNCH) && hit_is_silent(DM_KNIT));
        return;
    }
    check("t_pack_not_live_silent: live 65..67 sound (Task 6)",
          !hit_is_silent(DM_SCISSORS) && !hit_is_silent(DM_PUNCH) && !hit_is_silent(DM_KNIT));
    {   /* a sounding kick on another key is not stolen or cut by a silent hit (a reserved number, live) */
        float pk;
        kit_default();
        drumline_init(dl, par);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        par[TP_DRUM(1, DP_MODEL)] = 68;
        render();
        drumline_hit(dl, 1, 127, 0, 0, 0);
        render();
        pk = blk_peak();
        check("t_pack_not_live_silent: a silent hit leaves the kick sounding", pk > 0.05f && drumline_voices(dl) == 1);
        kit_default();
    }
}
/* ---- Fiber Art Task 11: the budget under stress ---- */
#if MOD_FIBER && FIBER_LIVE
#include "kits_fiber.h"                               /* (drumline_test.sh: tools/gen_kits.py, live: GKIT "Fiber Art") */
static uint8_t par2[NTP];
static uint8_t dbuf2[DRUMLINE_BYTES] __attribute__((aligned(8)));
static drumline_t *dl2 = (drumline_t *)dbuf2;
/* the factory kit "Fiber Art" on par, as app/ui.c kit_factory lays it (over the neutral envelope); 0: no such kit */
static int fiber_kit(void)
{
    int k, key, j;
    kit_default();
    for (k = 0; k < NGKITS && strcmp(GKIT_NAME[k], "Fiber Art"); k++)
        ;
    if (k == NGKITS)
        return 0;
    for (key = 0; key < DL_NSOUND; key++) {
        const uint8_t *g = GKIT[k][key];
        par[TP_DRUM(key, DP_MODEL)] = g[0];
        for (j = 0; j < 4; j++) {
            par[TP_DRUM(key, DP_K1 + j)] = g[1 + j];
            par[TP_DRUMX(key, j)] = g[5 + j];
        }
        par[TP_DRUM(key, DP_VOLUME)] = g[9];
        par[TP_DRUM(key, DP_PAN)] = g[10];
        par[TP_DRUM(key, DP_MODE)] = g[11];
        par[TP_DRUM(key, DP_DECAY)] = g[12];
    }
#if NGKIT_FILT
    for (j = 0; j < NGKIT_FILT; j++)
        if (GKIT_FILT[j][0] == k) {
            par[TP_DRUM(GKIT_FILT[j][1], DP_FTYPE)] = GKIT_FILT[j][2];
            par[TP_DRUM(GKIT_FILT[j][1], DP_CUT)] = GKIT_FILT[j][3];
        }
#endif
    return 1;
}
/* two kit tracks at 300 BPM for 64 bars, every key of both every 1/16: track 1 the kit "Fiber Art" (keys 1, 2 the
 * sewing machines, held across four steps; 3..8 scissors, punch, knitting; 9..11 its silent places), track 2 the
 * default kit with keys 9 and 10 on the sample model (the bank's kick and snare: its caches busy too). Bars 1..32 held
 * sewing; 33..48 every hit a generator's (one stitch each); a panic at bar 49; 49..64 held sewing synced at 1/16;
 * then stop (a choke, as engine.c) and the steps' ends. Measured: each kit's voices, peak, finiteness; the held trains
 * alive at each window's end; stitches per generator hit; the pack hits' cores (the cache cap: held trains own 2 of
 * NDSC 4); the render cost a block of each kit (host ns: the unit's figure is perf_read's) */
static void t_fiber_stress(void)
{
    static float l2[BLK], r2[BLK], a2[BLK], b2[BLK];
    const int STEP = SR * 60 / 300 / 4;               /* (2,205 samples: 1/16 at 300 BPM) */
    const int NSTEP = 64 * 16;
    int st, b, s, nb, vmax1 = 0, vmax2 = 0, win = 0, win_ok = 0, gen_hits = 0, gen_over = 0, sync_win = 0, sync_ok = 0;
    int phits = 0, pcore = 0, plost = 0, panic_ok, stop_ok, next = 0;
    int ev_sew[2] = {0, 0}, sync_n[2] = {0, 0}, core_wait[DL_NSOUND], play_lv[DL_NSOUND] = {0}, playered = 0, psilent = 0;
    float pk1 = 0.0f, pk2 = 0.0f;
    uint64_t ns1 = 0, ns2 = 0;
    if (!fiber_kit()) {
        check("t_fiber_stress: the kit \"Fiber Art\" in the factory kits (live)", 0);
        return;
    }
    memcpy(par2, par, sizeof par2);                   /* (the Fiber kit, kept) */
    kit_default();
    for (s = 8; s < 10; s++) {
        key_model(s, DM_SAMPLE);
        par[TP_DRUM(s, DP_K1)] = (uint8_t)(s - 8);    /* (the factory kick, snare: bank rows 0, 1) */
    }
    {   /* (swap: par the Fiber kit for dl, par2 the default kit for dl2) */
        uint8_t t[NTP];
        memcpy(t, par, sizeof t);
        memcpy(par, par2, sizeof par);
        memcpy(par2, t, sizeof par2);
    }
    drumline_tempo(300.0f);
    drumline_init(dl, par);
    drumline_init(dl2, par2);
    nan_seen = 0;
    for (s = 0; s < DL_NSOUND; s++)
        core_wait[s] = -1;
    nb = NSTEP * STEP / BLK + 1;
    for (b = 0; b < nb; b++) {
        int t0 = b * BLK;
        uint64_t n0, d;
        while (next < NSTEP && next * STEP < t0 + BLK) {   /* (the steps that start in this block: at its start) */
            st = next++;
            int bar = st / 16, gen = bar >= 32 && bar < 48, sync = bar >= 48, held_start = !gen && st % 4 == 0;
            if (st == 48 * 16) {                      /* the panic, two sewing machines held */
                drumline_choke(dl);
                drumline_choke(dl2);
            }
            if (st == 48 * 16) {                      /* (bars 49..64: the sewing synced at 1/16) */
                par[TP_DRUM(0, DP_K1)] = par[TP_DRUM(1, DP_K1)] = 40;
                par[TP_DRUM(0, DP_K2)] = par[TP_DRUM(1, DP_K2)] = 1;
            }
            for (s = 0; s < 2; s++) {                 /* the sewing machines */
                if (!gen && st % 4 == 0 && st > 0 && (st - 1) / 16 != 47) {   /* (a window ends: still running?) */
                    win++;
                    win_ok += (pkv_of(s).flags & PKV_TRAIN) != 0;
                    if (sync && st % 4 == 0 && (st - 4) / 16 >= 48) {
                        sync_win++;
                        sync_ok += sync_n[s] >= 3 && sync_n[s] <= 5;
                    }
                }
                if (gen) {
                    drumline_hit(dl, s, 127, 0, DL_HIT_GEN, 0);
                    gen_hits++;
                    ev_sew[s] = 0;
                } else if (held_start) {
                    drumline_release(dl, s);
                    drumline_hit(dl, s, 127, 0, 0, 0);
                    sync_n[s] = ev_sew[s] = 0;
                }
            }
            for (s = 2; s < DL_NSOUND; s++) {        /* the rest of the Fiber kit: a hit every step */
                drumline_release(dl, s);
                drumline_hit(dl, s, 127, 0, gen ? DL_HIT_GEN : 0, 0);
                if (s < 8) {
                    phits++;
                    core_wait[s] = 3;                 /* (its core within three blocks: 4.4 ms) */
                }
            }
            for (s = 0; s < DL_NSOUND; s++) {        /* the default kit: every key every step */
                drumline_release(dl2, s);
                drumline_hit(dl2, s, 100 + (st & 3) * 9, 0, gen ? DL_HIT_GEN : 0, 0);
            }
        }
        memset(L, 0, sizeof L); memset(R, 0, sizeof R); memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
        memset(l2, 0, sizeof l2); memset(r2, 0, sizeof r2); memset(a2, 0, sizeof a2); memset(b2, 0, sizeof b2);
        n0 = ns_now();
        drumline_render(dl, L, R, S1, S2, BLK);
        d = ns_now() - n0;
        ns1 += d;
        n0 = ns_now();
        drumline_render(dl2, l2, r2, a2, b2, BLK);
        d = ns_now() - n0;
        ns2 += d;
        for (s = 0; s < BLK; s++) {
            if (L[s] != L[s] || R[s] != R[s] || l2[s] != l2[s] || r2[s] != r2[s] || S1[s] != S1[s] || a2[s] != a2[s])
                nan_seen = 1;
            pk2 = fm_maxf(pk2, fm_maxf(fm_fabsf(l2[s]), fm_fabsf(r2[s])));
        }
        pk1 = fm_maxf(pk1, blk_peak());
        vmax1 = drumline_voices(dl) > vmax1 ? drumline_voices(dl) : vmax1;
        vmax2 = drumline_voices(dl2) > vmax2 ? drumline_voices(dl2) : vmax2;
        for (s = 0; s < 2; s++) {
            pk_view_t o = pkv_of(s);
            if (o.events > ev_sew[s]) {
                if (next > 0 && (next - 1) / 16 >= 32 && (next - 1) / 16 < 48)
                    gen_over += o.events > 1;         /* (a generator's hit: one stitch) */
                sync_n[s] += o.events - ev_sew[s];
            }
            ev_sew[s] = o.events;
        }
        for (s = 2; s < 8; s++)
            if (core_wait[s] >= 0) {
                pk_view_t o = pkv_of(s);
                play_lv[s] |= o.level;
                if (o.flags & PKV_CORE) {
                    pcore++;
                    core_wait[s] = -1;
                    play_lv[s] = 0;
                } else if (core_wait[s]-- == 0) {
                    if (o.flags & PKV_END)
                        plost++;                      /* (no voice of it left: stolen by a later hit) */
                    else if (play_lv[s])
                        playered++;                   /* (no cache free: its layers alone) */
                    else
                        psilent++;
                    core_wait[s] = -1;
                    play_lv[s] = 0;
                }
            }
    }
    {   /* the panic: a choke of both kits with the sewing held; silent before the next step's hits */
        uint8_t keep[NTP];
        int q = -1;
        memcpy(keep, par, sizeof keep);
        drumline_init(dl, par);
        for (s = 0; s < DL_NSOUND; s++)
            drumline_hit(dl, s, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(0.3f); b++)
            render();
        drumline_choke(dl);
        for (b = 0; b < BLOCKS(0.05f) && q < 0; b++) {
            render();
            if (!drumline_sounding(dl))
                q = b;
        }
        panic_ok = q >= 0 && q * BLK <= SR / 50;
        snprintf(name_buf, sizeof name_buf, "t_fiber_stress: a panic, every key and both sewing held: silent in %.1f ms (<= 20)",
                 q < 0 ? -1.0 : (double)q * BLK * 1000.0 / SR);
        check(name_buf, panic_ok);
        memcpy(par, keep, sizeof par);
    }
    /* stop: the transport's choke, then each step's end (engine.c): nothing left after 1 s */
    drumline_choke(dl2);
    for (s = 0; s < DL_NSOUND; s++)
        drumline_release(dl2, s);
    for (b = 0; b < BLOCKS(1.0f); b++)
        drumline_render(dl2, L, R, S1, S2, BLK);
    stop_ok = !drumline_sounding(dl2) && drumline_voices(dl2) == 0;
    {   /* and the Fiber kit stopped while its sewing machines are held, without a choke: the steps' ends alone */
        drumline_init(dl, par);
        for (s = 0; s < DL_NSOUND; s++)
            drumline_hit(dl, s, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(0.5f); b++)
            render();
        for (s = 0; s < DL_NSOUND; s++)
            drumline_release(dl, s);
        for (b = 0; b < BLOCKS(1.0f); b++)
            render();
        stop_ok &= !drumline_sounding(dl) && drumline_voices(dl) == 0;
        drumline_init(dl, par);
        for (s = 0; s < DL_NSOUND; s++)
            drumline_hit(dl, s, 127, 0, 0, 0);
        for (b = 0; b < BLOCKS(0.5f); b++)
            render();
        drumline_choke(dl);
        for (b = 0; b < BLOCKS(1.0f); b++)
            render();
        stop_ok &= !drumline_sounding(dl) && drumline_voices(dl) == 0;
    }
    snprintf(name_buf, sizeof name_buf, "t_fiber_stress: 64 bars at 300 BPM, two kits: voices %d / %d (<= %d), peak %.2f / %.2f, finite",
             vmax1, vmax2, NDVOICE, (double)pk1, (double)pk2);
    check(name_buf, vmax1 <= NDVOICE && vmax2 <= NDVOICE && !nan_seen && pk1 < 4.0f && pk2 < 4.0f && pk1 > 0.01f);
    snprintf(name_buf, sizeof name_buf, "t_fiber_stress: held sewing alive at each window's end: %d of %d", win_ok, win);
    check(name_buf, win > 0 && win_ok == win);
    snprintf(name_buf, sizeof name_buf, "t_fiber_stress: %d generator hits on the sewing, %d with more than one stitch",
             gen_hits, gen_over);
    check(name_buf, gen_hits == 16 * 16 * 2 && gen_over == 0);
    snprintf(name_buf, sizeof name_buf, "t_fiber_stress: synced 1/16, 3..5 stitches a held beat: %d of %d windows", sync_ok,
             sync_win);
    check(name_buf, sync_win > 0 && sync_ok == sync_win);
    snprintf(name_buf, sizeof name_buf, "t_fiber_stress: %d pack hits: core %d, layers alone %d, stolen %d, silent %d (0)",
             phits, pcore, playered, plost, psilent);
    check(name_buf, phits > 0 && psilent == 0 && pcore + playered + plost == phits);
    check("t_fiber_stress: stop (a choke, the steps' ends): no voice left on either kit", stop_ok);
    {   /* a playing density: both sewing machines held, one of keys 3..8 on each 1/16 in turn, 120 BPM, 16 bars */
        const int ST2 = SR * 60 / 120 / 4;
        int n = 0, c = 0, w = -1, k = 0;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        for (b = 0, next = 0; b < 16 * 16 * ST2 / BLK; b++) {
            if (next * ST2 < (b + 1) * BLK) {
                if (k >= 2)
                    drumline_release(dl, k);      /* (the last step's end: its gated scissors or needles stop, P3) */
                k = 2 + next++ % 6;
                drumline_hit(dl, k, 127, 0, 0, 0);
                n++;
                w = 3;
            }
            render();
            if (w >= 0 && (pkv_of(k).flags & PKV_CORE)) {
                c++;
                w = -1;
            } else if (w >= 0)
                w--;
        }
        snprintf(name_buf, sizeof name_buf, "t_fiber_stress: sewing held, one pack hit a 1/16 at 120 BPM: a core on %d of %d",
                 c, n);
        check(name_buf, c * 100 >= n * 95 && !nan_seen);   /* (the cap: a free cache only; the misses: all four busy) */
    }
    printf("  cost a block of %d, host ns (the mean: a block's own is the host clock's tick): Fiber kit %.0f, default kit %.0f\n", BLK,
           (double)ns1 / nb, (double)ns2 / nb);
    drumline_tempo(120.0f);
    kit_default();
}
/* the cost a block (256 samples, over 2000 blocks): eight held sewing machines (rate full: the most onsets, the hum up)
 * against eight sample hits (the longest factory sample, re-hit: four sound, the caches) and the default kit's eight
 * voices; each also a sounding voice (its mean voices). Counted in instructions (instr_hw: the CPU's counter, which
 * another job's load does not move) and in host CPU time (ns_now). The unit's figure: tools/perf_read.py */
static double cost_of(int what, double *per_voice, double *ins_per_voice)
{
    static float l[256], r[256], a[256], b2[256];
    uint64_t t0, t = 0, i0, ti = 0;
    int s, blk, longest = 0;
    long nv = 0;
    for (s = 1; s < smp_factory(); s++)
        if (smp_get(s) && !smp_hidden(s) && smp_get(s)->n > smp_get(longest)->n)
            longest = s;
    kit_default();
    for (s = 0; s < 8; s++) {
        if (what == 0 || what == 3) {
            sew_key(s, PM_GATED, what == 0 ? 127 : -1, 0);   /* (0: rate and hum full, the worst; 3: the defaults) */
            if (what == 0)
                par[knob_par(s, 2)] = 127;
        } else if (what == 1) {
            key_model(s, DM_SAMPLE);
            par[TP_DRUM(s, DP_K1)] = (uint8_t)longest;
        } else
            par[TP_DRUM(s + 3, DP_K2)] = 127;         /* (long: clap .. fm, as the cost section in main) */
    }
    drumline_tempo(120.0f);
    drumline_init(dl, par);
    for (s = 0; s < 8; s++)
        drumline_hit(dl, what == 2 ? s + 3 : s, 127, 0, 0, 0);
    for (blk = 0; blk < 2000; blk++) {
        memset(l, 0, sizeof l);
        i0 = instr_hw();
        t0 = ns_now();
        drumline_render(dl, l, r, a, b2, 256);
        t += ns_now() - t0;
        ti += instr_hw() - i0;
        nv += drumline_voices(dl);
        if ((what == 1 || what == 2) && blk % 8 == 7)   /* (re-hit every 46 ms: the hits sounding all through) */
            for (s = 0; s < 8; s++)
                drumline_hit(dl, what == 2 ? s + 3 : s, 127, 0, 0, 0);
    }
    *per_voice = nv ? (double)t / (double)nv : 0.0;
    *ins_per_voice = nv ? (double)ti / (double)nv : 0.0;
    return (double)t / 2000.0;
}
/* a sewing voice's cost against a sample voice's: a regression gate (the brief's 2x is the unit's, tools/perf_read.py).
 * Where the CPU's counter is there (Linux perf_event_open, macOS), two gates:
 *   instructions, 2.1x: the same count whatever else the host runs (Task 20r: the CPU time's ratio, ~2.05x idle, went
 *     to 2.89x beside eight memory-streaming jobs; 8 of 30 runs failed). Idle the sewing voice is 1.73x a sample voice
 *     in instructions, every run, and ~2.05x (1.90..2.17) in time: 2.1x keeps the old time gate's room (1.21x over)
 *   time, a backstop, 4.0x (the lowest of three runs): over the worst seen under load, 3.19x in 120 runs beside eight
 *     memory-streaming jobs (the next 3.04x, 2.98x), so a busy host passes; a regression that costs time and few instructions
 *     (divides, sqrt, denormals, a table walked per sample: cache misses) fails once it makes the sewing voice ~1.95x
 *     slower (2.05x -> 4.0x; a pointer chase through 16 MB, a load a sample: 9.2x, FAIL).
 * The blind spot left: such a cycle-only regression between ~1.2x and ~1.95x of the sewing voice's time passes here,
 * where the old 2.5x time gate failed it idle (and failed busy hosts too). Without a counter: the time alone, 2.5x */
#define FIBER_COST_GATE_INS 2.1
#define FIBER_COST_GATE_NS 2.5
#define FIBER_COST_BACKSTOP_NS 4.0
static void t_fiber_cost(void)
{
    static const char *const WHAT[4] = {"8 held sewing, rate + hum full", "8 sample hits (4 sound)",
                                        "the default kit, 8 long voices", "8 held sewing, the defaults"};
    double blk[4], pv[4], pi[4];
    const int hw = instr_hw_ok();
    int i, w;
    for (w = 0; w < 4; w++) {
        blk[w] = 1e18;
        pi[w] = 0.0;
        for (i = 0; i < 3; i++) {                     /* (the host clock is coarse: the lowest of three runs) */
            double p, q, c = cost_of(w, &p, &q);
            if (c < blk[w]) {
                blk[w] = c;
                pv[w] = p;
            }
            if (i == 0 || q < pi[w])
                pi[w] = q;
        }
        printf("  cost, a 256-block (host ns): %-32s %7.0f, %6.0f a sounding voice", WHAT[w], blk[w], pv[w]);
        if (hw)
            printf(" (%.0f instructions)", pi[w]);
        printf("\n");
    }
    if (hw) {
        snprintf(name_buf, sizeof name_buf, "t_fiber_cost: a sewing voice %.2fx a sample voice at its worst, %.2fx at its defaults, in "
                 "instructions (gate %.1f; host time %.2fx, %.2fx, backstop %.1f)", pi[0] / pi[1], pi[3] / pi[1],
                 FIBER_COST_GATE_INS, pv[0] / pv[1], pv[3] / pv[1], FIBER_COST_BACKSTOP_NS);
        check(name_buf, pi[1] > 0.0 && pi[0] <= FIBER_COST_GATE_INS * pi[1] && pv[0] <= FIBER_COST_BACKSTOP_NS * pv[1] &&
                            !nan_seen);
    } else {
        snprintf(name_buf, sizeof name_buf, "t_fiber_cost: a sewing voice %.2fx a sample voice at its worst, %.2fx at its defaults, in "
                 "host time (no instruction counter; gate %.1f)", pv[0] / pv[1], pv[3] / pv[1], FIBER_COST_GATE_NS);
        check(name_buf, pv[0] <= FIBER_COST_GATE_NS * pv[1] && !nan_seen);   /* (host timing is noisy) */
    }
    kit_default();
}
#else
static void t_fiber_stress(void) {}
static void t_fiber_cost(void) {}
#endif
#if MOD_PHOTO && PHOTO_LIVE
/* ---- ps P4: the shutter (68) and the flash (69), PhotoSynthesis live (drumline_test_photo). The recipes' measured
 * constants are written out here (not pack_photo.h's names), so a changed constant fails: the focal plane's 40 ms, the
 * leaf's close at 0.45x, the whine from 0.4x its ready pitch, its silence 0.24 s after the pop ---- */
#define PS_MECH 0.040f
#define PS_PRE 0.24f
/* key 1 on a photo model, its defaults, mode, then knobs 1..8 as given (-1: the default), the random off */
static void ps_key(int model, int mode, const int k[8])
{
    key_model(1, model);
    par[TP_DRUM(1, DP_MODE)] = (uint8_t)mode;
    par[TP_DRUM(1, DP_RANDOM)] = 0;
    for (int i = 0; i < 8; i++)
        if (k[i] >= 0)
            par[knob_par(1, i)] = (uint8_t)k[i];
}
/* a run of key 1, a sample at a time (its onsets to the sample): hit at 0 (vel, the hit's DL_HIT_* flags), let go at
 * sample rel (-1: never), the kit choked at sample ch (-1: never), knob k (0..7) set to kv at sample at (-1: none);
 * the mono mix into ps_out; the onsets (their samples, whether each began core b); when the kit fell silent (-1) */
#define PS_MAXN (SR * 46)
#define PS_MAXON 300
static float ps_out[PS_MAXN];
typedef struct { int n, on[PS_MAXON], b[PS_MAXON], quiet; } ps_run_t;
static int ps_at = -1, ps_k, ps_kv;
static int ps_ix = 1, ps_rehit = -1;                  /* (PS-SH3) ps_run's key (0..), and a second hit at this sample (-1:
                                                       * none); both reset after each run */
static int ps_kit;                                    /* (ps P5: ps_run's choke a kit change: a machine scene's kit
                                                       * landing, drumline_hold_keys, the song module's) */
/* the render's block (1: a sample at a time, the onsets to the sample; up to 32, the firmware's SUB: the release, the
 * choke, the knob and the onsets then at their block's start). Reset to 1 after each run */
static int ps_blk = 1;
static ps_run_t ps_run(int n, int vel, int flags, int rel, int ch)
{
    ps_run_t r;
    int ev = 0, m;
    memset(&r, 0, sizeof r);
    r.quiet = -1;
    par[TP_S] = 0;
    drumline_init(dl, par);
    drumline_hit(dl, ps_ix, vel, 0, flags, 0);
    for (int i = 0; i < n && i < PS_MAXN; i += m) {
        float l[32], rr[32], a[32], b[32];
        pk_view_t o;
        m = ps_blk < 1 ? 1 : ps_blk > 32 ? 32 : ps_blk;
        m = m < n - i ? m : n - i;
        m = m < PS_MAXN - i ? m : PS_MAXN - i;
        memset(l, 0, sizeof l);
        memset(rr, 0, sizeof rr);
        if (ps_rehit >= i && ps_rehit < i + m)
            drumline_hit(dl, ps_ix, vel, 0, flags, 0);
        if (rel >= i && rel < i + m)
            drumline_release(dl, ps_ix);
        if (ch >= i && ch < i + m) {
#if MOD_SONG
            if (ps_kit)
                drumline_hold_keys(dl, par + TP_DRUM0);
            else
#endif
                drumline_choke(dl);
        }
        if (ps_at >= i && ps_at < i + m) {
            par[knob_par(ps_ix, ps_k)] = (uint8_t)ps_kv;
            drumline_knob(dl, knob_par(ps_ix, ps_k));
        }
        drumline_render(dl, l, rr, a, b, (uint32_t)m);
        for (int j = 0; j < m; j++) {
            ps_out[i + j] = (l[j] + rr[j]) * 0.7071f;
            if (l[j] != l[j] || rr[j] != rr[j])
                nan_seen = 1;
        }
        drumline_pk_view(dl, ps_ix, &o);
        if (o.events < ev)                            /* (a new hit restarted the voice: its count from 0) */
            ev = 0;
        if (o.events > ev && r.n < PS_MAXON) {
            r.on[r.n] = i;
            r.b[r.n++] = (o.flags & PKV_B) != 0;
        }
        ev = o.events;
        if (r.quiet < 0 && !drumline_sounding(dl))
            r.quiet = i;
    }
    ps_at = -1;
    ps_blk = 1;
    ps_ix = 1;
    ps_rehit = -1;
    return r;
}
static float ps_rms_db(float t0, float t1)           /* ps_out's RMS from t0 to t1 seconds, dBFS */
{
    int i0 = (int)(t0 * SR), i1 = (int)(t1 * SR);
    return dbfs(rms_of(ps_out + i0, i1 - i0));
}
static float ps_zcr(float t0, float t1)               /* ps_out's zero crossings a second from t0 to t1: 2 f (a sine
                                                       * and its second harmonic at 0.35 cross twice a period) */
{
    int i0 = (int)(t0 * SR), i1 = (int)(t1 * SR), z = 0;
    for (int i = i0 + 1; i < i1; i++)
        z += (ps_out[i - 1] < 0.0f) != (ps_out[i] < 0.0f);
    return (float)z / (t1 - t0);
}
static int ps_abs(int x) { return x < 0 ? -x : x; }
static int ps_speed(int band) { return (band * 128 + 64) / 12; }   /* a speed band's knob value (its middle) */
static const int PS_DEN[11] = {1000, 500, 250, 125, 60, 30, 15, 8, 4, 2, 1};
/* the patch a photo hit makes: knobs 1..8 as given (-1: the model's default), no random, cx as given */
static pk_patch_t ps_patch(int model, const int k[8], int vel, int held, float bpm)
{
    float kv[8];
    pk_patch_t p;
    photo_cx_t cx = {bpm, 0.0f, (uint8_t)vel, (uint8_t)held};
    int r = dm_row(model);
    for (int i = 0; i < 8; i++)
        kv[i] = (float)(k[i] >= 0 ? k[i] : i < 4 ? DM_DEFAULT[r][i] : DM_DEFAULT2[r][i - 4]) * (1.0f / 127.0f);
    photo_patch(model, kv, 0.0f, &cx, &p);
    return p;
}

/* each of the 11 timed bands, one-shot: the close (core b) at the focal plane's 40 ms + the exposure after the open, to
 * a sample; the leaf: the exposure, never under PK_PERIOD_MIN (8 ms); B tapped: 1/2 s (+ the 40 ms) */
static void t_shut_gap_per_band(void)
{
    for (int leaf = 0; leaf < 2; leaf++) {
        int bad_bands = 0, worst = 0;
        for (int band = 0; band <= 11; band++) {
            const int k[8] = {ps_speed(band), leaf ? 20 : 100, 64, 64, -1, 0, -1, -1};
            float ex = band < 11 ? 1.0f / (float)PS_DEN[band] : 0.5f, gap = leaf ? fm_maxf(ex, 0.008f) : PS_MECH + ex;
            int want = (int)(gap * SR + 0.5f), d;
            ps_run_t r;
            kit_default();
            ps_key(DM_SHUTTER, PM_ONESHOT, k);
            r = ps_run(want + SR / 2, 127, 0, -1, -1);
            d = r.n == 2 ? ps_abs(r.on[1] - r.on[0] - want) : 99999;
            if (d > 1 || !r.b[1] || r.b[0])
                bad_bands |= 1 << band;
            worst = d > worst ? d : worst;
        }
        snprintf(name_buf, sizeof name_buf, "t_shut_gap_per_band: %s, 1/1000 .. 1 s and B tapped: the close at %s the "
                 "exposure +-1 sample (bad 0x%x, worst %d)", leaf ? "leaf" : "focal plane", leaf ? "max(8 ms," : "40 ms +",
                 bad_bands, worst);
        check(name_buf, !bad_bands && !nan_seen);
    }
}
/* a short step's or a generator's hit on a held key plays one whole exposure (the open, the close), nothing held: at a
 * timed speed and on B (1/2 s) */
static void t_shut_unit_on_gen(void)
{
    static const int FL[2] = {DL_HIT_SHORT, DL_HIT_GEN};
    for (int f = 0; f < 2; f++)
        for (int bulb = 0; bulb < 2; bulb++) {
            const int k[8] = {bulb ? 127 : ps_speed(4), 100, 64, 64, 48, 0, -1, -1};
            int want = (int)((PS_MECH + (bulb ? 0.5f : 1.0f / 60.0f)) * SR + 0.5f);
            ps_run_t r;
            kit_default();
            ps_key(DM_SHUTTER, PM_GATED, k);
            r = ps_run(SR * 2, 127, FL[f], -1, -1);   /* (never let go: a held key would burst) */
            snprintf(name_buf, sizeof name_buf, "t_shut_unit_on_gen: a %s on a gated key, %s: %d onsets (2), the close "
                     "core b at %d (%d)", f ? "generator's hit" : "short step", bulb ? "B" : "1/60", r.n,
                     r.n > 1 ? r.on[1] : -1, want);
            check(name_buf, r.n == 2 && !r.b[0] && r.b[1] && ps_abs(r.on[1] - want) <= 1 && r.quiet > 0 && !nan_seen);
        }
}
/* a held burst: frames a-to-a on the frame (free: 1 / the drive + the exposure, to a sample, PS-SH3; synced: the
 * division's grid), each
 * frame's close at the pair's gap (40 ms + 1/60: the swing share's code, within its half step, 4 %), 126 of 126 */
static void ps_burst_check(const char *what, int drive, int sync, float bpm, float frame_s)
{
    const int k[8] = {ps_speed(4), 100, 64, 64, drive, sync, -1, -1};
    const float frame = frame_s * SR, gap = (PS_MECH + 1.0f / 60.0f) * SR;
    int nf = 0, ongrid = 0, gapok = 0, n = (int)(126.0f * frame);
    ps_run_t r;
    kit_default();
    ps_key(DM_SHUTTER, PM_GATED, k);
    drumline_tempo(bpm);
    r = ps_run(n + SR / 2, 127, 0, n - (int)(0.05f * SR), -1);   /* (let go in frame 126 after its close) */
    drumline_tempo(120.0f);
    for (int i = 0; i < r.n; i++) {
        if (r.b[i])
            continue;
        ongrid += fm_fabsf((float)r.on[i] - (float)nf * frame) <= 1.0f;
        gapok += i + 1 < r.n && r.b[i + 1] && fm_fabsf((float)(r.on[i + 1] - r.on[i]) - gap) <= 0.04f * gap + 1.0f;
        nf++;
    }
    snprintf(name_buf, sizeof name_buf, "%s: %d frames (126), %d on the grid, %d closes at the pair's gap", what, nf,
             ongrid, gapok);
    check(name_buf, nf == 126 && ongrid == 126 && gapok == 126 && r.n == 252 && !nan_seen);
}
static void t_shut_burst_fps(void)
{
    ps_burst_check("t_shut_burst_fps: held, 5 fps (drive 48), 1/60: frames of 1/5 s + 1/60", 48, 0, 120.0f,
                   0.2f + 1.0f / 60.0f);
}
static void t_shut_burst_sync_1_16(void)
{
    ps_burst_check("t_shut_burst_sync_1_16: held, synced 1/16 at 120 BPM, 1/60", 40, 1, 120.0f, 0.125f);
    ps_burst_check("t_shut_burst_sync_1_16: held, synced 1/16 at 93 BPM, 1/60", 40, 1, 93.0f, 15.0f / 93.0f);
}
/* a slow speed stretches the burst's frame: free, by the exposure (PS-SH3: the motor drive's frame + the exposure, the
 * pair at most 0.9 of it), 1/4 + 40 ms at 10 fps: a frame of 0.1 + 0.25 s; synced, onto a longer division of the same
 * grid (the pair at most 0.75 of it): 1/60 at 1/32 (62.5 ms at 120 BPM) on 1/16. The pair's gap kept (its share's
 * code, 4 %) */
static void t_shut_burst_stretch(void)
{
    static const struct { int speed, drive, sync; float frame, gap; const char *what; } C[2] = {
        {8, 127, 0, 0.1f + 0.25f, 0.29f, "free, 1/4 at 10 fps"}, {4, 56, 1, 0.125f, PS_MECH + 1.0f / 60.0f, "synced 1/32, 1/60"}};
    for (int c = 0; c < 2; c++) {
        const int k[8] = {ps_speed(C[c].speed), 100, 64, 64, C[c].drive, C[c].sync, -1, -1};
        const float fr = C[c].frame * SR, gp = C[c].gap * SR;
        int nf = 0, ok = 0, gok = 0;
        ps_run_t r;
        kit_default();
        ps_key(DM_SHUTTER, PM_GATED, k);
        r = ps_run(2 * SR, 127, 0, -1, -1);
        for (int i = 0; i < r.n; i++)
            if (!r.b[i]) {
                ok += fm_fabsf((float)r.on[i] - (float)nf * fr) <= 1.0f;
                gok += i + 1 < r.n && fm_fabsf((float)(r.on[i + 1] - r.on[i]) - gp) <= 0.04f * gp + 1.0f;
                nf++;
            }
        snprintf(name_buf, sizeof name_buf, "t_shut_burst_stretch: %s: %d of %d frames %.0f apart, %d pairs at %.0f",
                 C[c].what, ok, nf, (double)fr, gok, (double)gp);
        check(name_buf, nf >= 5 && ok == nf && gok >= nf - 1 && !nan_seen);
    }
}
/* a burst let go mid-exposure closes it (the close at its place, pk_finish_pair widened to the shutter), let go after
 * a close it stops there; silent after */
static void t_shut_burst_release_closes(void)
{
    static const struct { float at; int n; } C[2] = {{0.1f, 2}, {1.1f, 4}};   /* (1/4 + 40 ms: the closes at 0.29, 1.04 s) */
    for (int c = 0; c < 2; c++) {
        const int k[8] = {ps_speed(8), 100, 64, 64, 0, 0, -1, -1};      /* (2 fps: a frame of 0.5 + 0.25 s) */
        ps_run_t r;
        kit_default();
        ps_key(DM_SHUTTER, PM_GATED, k);
        r = ps_run(SR * 3, 127, 0, (int)(C[c].at * SR), -1);
        snprintf(name_buf, sizeof name_buf, "t_shut_burst_release_closes: let go at %.2f s (%s): %d onsets (%d), the last "
                 "core b, silent at %.2f s", (double)C[c].at, c ? "after a close" : "mid-exposure", r.n, C[c].n,
                 (double)r.quiet / SR);
        check(name_buf, r.n == C[c].n && r.b[r.n - 1] && r.quiet > 0 && r.quiet < (int)(2.0f * SR) && !nan_seen);
    }
}
/* (PS-SH3: below 1/15 the held bursts used to slow down again instead of speeding up) a
 * held burst at each timed band 1/1000 .. 1 s: a slower speed never makes a faster burst. Free (2, 5 and 10 fps; the
 * focal plane and the leaf): each band's frame (open to open) longer than the band before's, and the close never
 * fused with the next open (40 ms at least between them: no flam; the free rule's rest is 1 / the drive - 40 ms, 60 ms
 * at 10 fps, less the swing code's half step, up to 4 % of the exposure late: 45 ms at 10 fps, 1/2). Synced (1/32 at 120 BPM, both): the frame
 * never shorter than the band before's, the close to the next open at least 0.24 of the frame, and at 1/1000 .. 1/250
 * the frame 1/32 itself, 62.5 ms (both: the pair, 41 .. 44 ms, under PS_SYNC_SHARE's 0.75 of it; a lower share would
 * step the focal plane's to 1/16, 125 ms: PS-SH3 review M1). Each exposure whole
 * (both): every open-to-close the tap's (40 ms + the exposure; the leaf's, 8 ms at least), the swing code's 4 %. The
 * frame is the mean over the run's whole frames, the rest its shortest close-to-open, the exposures off the tap's */
static int ps_ex_off;
static int ps_frames(const int k[8], int n, float *frame, float *rest, float want)
{
    ps_run_t r;
    int a = 0, first = -1, last = -1;
    kit_default();
    ps_key(DM_SHUTTER, PM_GATED, k);
    ps_blk = 4;
    r = ps_run(n, 100, 0, -1, -1);
    *rest = 1e9f;
    for (int i = 0; i < r.n; i++)
        if (!r.b[i]) {
            first = first < 0 ? r.on[i] : first;
            last = r.on[i];
            a++;
            if (i > 0 && r.b[i - 1])
                *rest = fm_minf(*rest, (float)(r.on[i] - r.on[i - 1]) / SR);
            if (i + 1 < r.n && r.b[i + 1])
                ps_ex_off += fm_fabsf((float)(r.on[i + 1] - r.on[i]) - want * SR) > 0.04f * want * SR + 5.0f;
        }
    *frame = a > 1 ? (float)(last - first) / (float)(a - 1) / SR : 0.0f;
    return a;
}
static void t_shut_speed_curve(void)
{
    static const int DRIVE[3] = {0, 48, 127};
    for (int sync = 0; sync < 2; sync++)
        for (int leaf = 0; leaf < 2; leaf++)
            for (int d = 0; d < (sync ? 1 : 3); d++) {
                float prev = 0.0f, fr[11], rs[11], worst = 1e9f;
                int bad = 0, flam = 0, fast = 0;
                ps_ex_off = 0;
                for (int band = 0; band < 11; band++) {
                    const int k[8] = {ps_speed(band), leaf ? 20 : 100, 64, 64, sync ? 48 : DRIVE[d], sync, -1, -1};
                    const float ex = 1.0f / (float)PS_DEN[band], want = leaf ? fm_maxf(ex, 0.008f) : PS_MECH + ex;
                    int a = ps_frames(k, (int)(SR * (band >= 8 ? 4.6f : 1.6f)), &fr[band], &rs[band], want);
                    if (a < 3 || (sync ? fr[band] < prev - 2.0f / SR : fr[band] <= prev + 2.0f / SR))
                        bad |= 1 << band;
                    if (sync ? rs[band] < 0.24f * fr[band] : rs[band] < 0.04f)
                        flam |= 1 << band;
                    if (sync && band < 3 && fm_fabsf(fr[band] - 0.0625f) > 0.001f)
                        fast |= 1 << band;
                    worst = fm_minf(worst, rs[band]);
                    prev = fr[band];
                }
                snprintf(name_buf, sizeof name_buf, "t_shut_speed_curve: %s, %s%s: frames 1/1000 %.0f, 1/15 %.0f, 1/8 %.0f, "
                         "1/4 %.0f, 1s %.0f ms (%s; bad 0x%x), close to open at 1/15 %.0f, 1/8 %.0f, shortest %.0f ms "
                         "(flam 0x%x); %d exposures off the tap's; 1/1000 .. 1/250 frames %.1f %.1f %.1f ms (synced: 62.5; "
                         "off 0x%x)",
                         leaf ? "leaf" : "focal plane", sync ? "synced 1/32" : DRIVE[d] ? DRIVE[d] > 64 ? "10 fps" :
                         "5 fps" : "2 fps", "", 1e3 * (double)fr[0], 1e3 * (double)fr[6], 1e3 * (double)fr[7],
                         1e3 * (double)fr[8], 1e3 * (double)fr[10], sync ? "never shorter" : "each longer", bad,
                         1e3 * (double)rs[6], 1e3 * (double)rs[7], 1e3 * (double)worst, flam, ps_ex_off,
                         1e3 * (double)fr[0], 1e3 * (double)fr[1], 1e3 * (double)fr[2], fast);
                check(name_buf, !bad && !flam && !ps_ex_off && !fast && !nan_seen);
            }
}
/* (PS-SH3) a held leaf's pair is its tap's: at 1/1000 .. 1/125 (5 fps) each frame's close 8 ms after its open (the even
 * train's PK_PERIOD_MIN, as a tap; the swing code's half step, 4 %), never the bare exposure's 1 .. 8 ms (a gated key's
 * tap would lose its open's core to the close, 9 dB quieter) */
static void t_shut_burst_leaf_floor(void)
{
    int bad = 0, pairs = 0;
    for (int band = 0; band < 4; band++) {
        const int k[8] = {ps_speed(band), 20, 64, 64, 48, 0, -1, -1};
        ps_run_t r;
        kit_default();
        ps_key(DM_SHUTTER, PM_GATED, k);
        r = ps_run(SR, 100, 0, -1, -1);
        for (int i = 0; i + 1 < r.n; i++)
            if (!r.b[i] && r.b[i + 1]) {
                pairs++;
                bad += fm_fabsf((float)(r.on[i + 1] - r.on[i]) - 0.008f * SR) > 0.04f * 0.008f * SR + 1.0f;
            }
    }
    snprintf(name_buf, sizeof name_buf, "t_shut_burst_leaf_floor: held leaf 1/1000 .. 1/125: %d of %d closes 8 ms after "
             "their open off it", bad, pairs);
    check(name_buf, pairs >= 16 && !bad && !nan_seen);
}
/* held on B: the bulb: open until the release (1.5 s: no close before it, whatever its 1/2 s tap), then the close
 * within 5 ms; silent after */
static void t_shut_bulb_hold_release(void)
{
    const int k[8] = {127, 100, 64, 64, -1, 0, -1, -1}, rel = (int)(1.5f * SR);
    ps_run_t r;
    kit_default();
    ps_key(DM_SHUTTER, PM_GATED, k);
    r = ps_run(SR * 3, 127, 0, rel, -1);
    snprintf(name_buf, sizeof name_buf, "t_shut_bulb_hold_release: held on B 1.5 s: %d onsets (2), the close at %.4f s "
             "(1.5 .. 1.505), core b, silent at %.2f s", r.n, r.n > 1 ? (double)r.on[1] / SR : -1.0, (double)r.quiet / SR);
    check(name_buf, r.n == 2 && r.b[1] && r.on[1] >= rel && r.on[1] <= rel + (int)(0.005f * SR) + 1 && r.quiet > 0 &&
                        !nan_seen);
    {   /* let go before it opened (the key's lag: 60 ms): a tap, 1/2 s */
        kit_default();
        ps_key(DM_SHUTTER, PM_GATED, k);
        par[TP_DRUM(1, DP_LAG)] = 127;
        r = ps_run(SR * 2, 127, 0, (int)(0.01f * SR), -1);
        snprintf(name_buf, sizeof name_buf, "t_shut_bulb_hold_release: a bulb let go before it opened (the lag): a tap, "
                 "the close %.3f s after the open (0.54)", r.n > 1 ? (double)(r.on[1] - r.on[0]) / SR : -1.0);
        check(name_buf, r.n == 2 && ps_abs(r.on[1] - r.on[0] - (int)(0.54f * SR + 0.5f)) <= 1 && !nan_seen);
    }
}
/* B tapped (one-shot): the close 1/2 s (+ 40 ms, the focal plane) after the open; the leaf 1/2 s */
static void t_shut_bulb_tap_half_s(void)
{
    for (int leaf = 0; leaf < 2; leaf++) {
        const int k[8] = {127, leaf ? 20 : 100, 64, 64, -1, 0, -1, -1};
        int want = (int)(((leaf ? 0.0f : PS_MECH) + 0.5f) * SR + 0.5f);
        ps_run_t r;
        kit_default();
        ps_key(DM_SHUTTER, PM_ONESHOT, k);
        r = ps_run(SR * 2, 127, 0, -1, -1);
        snprintf(name_buf, sizeof name_buf, "t_shut_bulb_tap_half_s: B tapped, %s: the close at %d (%d)",
                 leaf ? "leaf" : "focal plane", r.n > 1 ? r.on[1] : -1, want);
        check(name_buf, r.n == 2 && r.b[1] && ps_abs(r.on[1] - want) <= 1 && !nan_seen);
    }
}
/* panic mid-exposure: the open heard (above -30 dBFS: a silent voice proves nothing, ps P4 fix 1), no close, silent
 * within 20 ms */
static void t_shut_choke_no_close(void)
{
    const int k[8] = {ps_speed(8), 100, 64, 64, 0, 0, -1, -1}, ch = (int)(0.12f * SR);
    ps_run_t r;
    float after, open;
    kit_default();
    ps_key(DM_SHUTTER, PM_GATED, k);
    r = ps_run(SR, 127, 0, -1, ch);
    open = dbfs(peak_of(ps_out, ch));
    after = ps_rms_db(0.14f, 0.5f);
    snprintf(name_buf, sizeof name_buf, "t_shut_choke_no_close: panic 0.12 s in (1/4 s exposure): the open %.0f dBFS, %d "
             "onsets (1), silent at %.3f s, %.0f dBFS after", (double)open, r.n, (double)r.quiet / SR, (double)after);
    check(name_buf, open > -30.0f && r.n == 1 && r.quiet > 0 && r.quiet <= ch + (int)(0.02f * SR) && after < -90.0f &&
                        !nan_seen);
}
/* with no cache (the core taken: the layers alone) the hit still reads as a click: its peak above -30 dBFS, within 10 dB
 * of the cored hit's (a bare voice; focal plane and leaf, the mirror on and off). The leaf, within 15 dB: its tick and
 * ring are low so its core sets its close's level (ps P4 fix 1, t_shut_leaf_close; pack.c strikes the layers alike at
 * both onsets) */
static void t_shutter_no_core(void)
{
    static smp_cache_t c;
    for (int w = 0; w < 4; w++) {
        const int k[8] = {ps_speed(4), w & 1 ? 20 : 100, w & 2 ? 0 : 64, 64, -1, 0, -1, -1};
        pk_patch_t p = ps_patch(DM_SHUTTER, k, 127, 0, 120.0f);
        float pk[2] = {0.0f, 0.0f}, x[64];
        for (int nc = 0; nc < 2; nc++) {
            pk_voice_t v;
            smp_cache_reset(&c);
            pk_start(&v, &p, 120.0f, 3);
            for (int b = 0; b < SR / 4 / 64; b++) {
                memset(x, 0, sizeof x);
                pk_render(&v, nc ? 0 : &c, 120.0f, 0, x, 64);
                pk[nc] = fm_maxf(pk[nc], peak_of(x, 64));
            }
        }
        snprintf(name_buf, sizeof name_buf, "t_shutter_no_core: %s, mirror %s: no core %.1f dBFS, cored %.1f",
                 w & 1 ? "leaf" : "focal plane", w & 2 ? "0" : "64", (double)dbfs(pk[1]), (double)dbfs(pk[0]));
        check(name_buf, dbfs(pk[1]) >= dbfs(pk[0]) - (w & 1 ? 15.0f : 10.0f) && dbfs(pk[1]) > -30.0f);
    }
}
/* velocity lifts the mirror's thump (the ps spec section 2: up to +3 dB at 127): the thump alone (the patch's other
 * layers and the core off), the mirror full, its peak at vel 127 2.5 .. 3.5 dB over vel 100's, vel 40's no louder */
static void t_shut_thump_vel(void)
{
    static const int VEL[3] = {40, 100, 127};
    const int k[8] = {ps_speed(4), 100, 127, 64, -1, 0, -1, -1};
    float pk[3];
    for (int i = 0; i < 3; i++) {
        pk_patch_t p = ps_patch(DM_SHUTTER, k, VEL[i], 0, 120.0f);
        pk_voice_t v;
        float x[64];
        p.core_a = p.core_b = -1;
        p.noise_gain = p.res_gain = 0.0f;
        p.train.count = 1;
        pk_start(&v, &p, 120.0f, 3);
        pk[i] = 0.0f;
        for (int b = 0; b < SR / 10 / 64; b++) {
            memset(x, 0, sizeof x);
            pk_render(&v, 0, 120.0f, 0, x, 64);
            pk[i] = fm_maxf(pk[i], peak_of(x, 64));
        }
    }
    snprintf(name_buf, sizeof name_buf, "t_shut_thump_vel: the mirror's thump at vel 40 / 100 / 127: %.1f / %.1f / %.1f "
             "dBFS (127: +2.5 .. +3.5 dB over 100)", (double)dbfs(pk[0]), (double)dbfs(pk[1]), (double)dbfs(pk[2]));
    check(name_buf, dbfs(pk[2]) - dbfs(pk[1]) >= 2.5f && dbfs(pk[2]) - dbfs(pk[1]) <= 3.5f && pk[0] <= pk[1] &&
                        pk[1] > 0.0f);
}
/* held on B past PK_PERIOD_MAX (20 s): the bulb closes at 20 s and the train ends there (one pair: no re-open at 40 s,
 * nothing at the release); silent after */
static void t_shut_bulb_hold_long(void)
{
    const int k[8] = {127, 100, 64, 64, -1, 0, -1, -1}, rel = 45 * SR;
    ps_run_t r;
    kit_default();
    ps_key(DM_SHUTTER, PM_GATED, k);
    ps_blk = 32;
    r = ps_run(rel + SR / 2, 127, 0, rel, -1);
    snprintf(name_buf, sizeof name_buf, "t_shut_bulb_hold_long: held on B 45 s: %d onsets (2), the close at %.3f s (20), "
             "core b, silent at %.2f s (by 21), %.0f dBFS after", r.n, r.n > 1 ? (double)r.on[1] / SR : -1.0,
             (double)r.quiet / SR, (double)ps_rms_db(21.0f, 45.4f));
    check(name_buf, r.n == 2 && r.b[1] && ps_abs(r.on[1] - 20 * SR) <= 64 && r.quiet > 0 && r.quiet < 21 * SR &&
                        ps_rms_db(21.0f, 45.4f) < -90.0f && !nan_seen);
    {   /* a held burst (1/4, 2 fps: frames of 0.75 s, the closes at 0.29, 1.04 s) turned to B after a close at 1.1 s (an
         * open next; the hit's count 0 kept), let go at 1.4 s: no open at the release (the bulb's close only when a
         * close is next) */
        const int kb[8] = {ps_speed(8), 100, 64, 64, 0, 0, -1, -1};
        kit_default();
        ps_key(DM_SHUTTER, PM_GATED, kb);
        ps_at = (int)(1.1f * SR);
        ps_k = 0;
        ps_kv = 127;
        r = ps_run(5 * SR / 2, 127, 0, (int)(1.4f * SR), -1);
        snprintf(name_buf, sizeof name_buf, "t_shut_bulb_hold_long: a burst turned to B after a close, let go at 1.4 s: %d "
                 "onsets (4), the last core b at %.2f s", r.n, (double)r.on[r.n > 0 ? r.n - 1 : 0] / SR);
        check(name_buf, r.n == 4 && r.b[3] && r.on[3] < (int)(1.1f * SR) && r.quiet > 0 && !nan_seen);
    }
}
/* (I7) the shutter's recipe never sets a motor (a swung train has none: pk_voice_t ta shares its phase's bytes): every
 * band, mechanism, drive, sync, held or not */
static void t_shut_no_motor(void)
{
    int bad_n = 0, swung = 0;
    for (int band = 0; band < 12; band++)
        for (int m = 0; m < 128; m += 127)
            for (int dr = 0; dr < 128; dr += 63)
                for (int s = 0; s < 4; s++) {
                    const int k[8] = {ps_speed(band), m, 127, 64, dr, s & 1, -1, -1};
                    pk_patch_t p = ps_patch(DM_SHUTTER, k, 127, s >> 1, 120.0f);
                    bad_n += p.motor_gain != 0.0f || p.motor_hz0 != 0.0f || p.mglide_s != 0.0f;
                    swung += p.swing > 0.0f;
                }
    snprintf(name_buf, sizeof name_buf, "t_shut_no_motor: (I7) no motor in any shutter patch (%d with one), %d swung bursts",
             bad_n, swung);
    check(name_buf, !bad_n && swung > 0);
}
/* the leaf: one core both ways, the close at 0.45x (measured: ~7 dB under the open); the focal plane: fp open, fp close,
 * the close louder (khenshom 516489: +7 dB, the "ka-chunk"). Heard (ps P4 fix 1: the layers too, not the core alone),
 * at vel 40, 100 and 127: the leaf's close at least 5 dB under its open, at 1/60 and on the Rangefinder 1/250 settings
 * (an 8 ms gap: the close's window holds the open's tail); the SLR 1/60's close 3 .. 10 dB over its open. The peaks:
 * the open from its onset to the close's, the close 30 ms */
static float ps_close_db(const int k[8], int vel)
{
    ps_run_t r;
    float po, pc;
    kit_default();
    ps_key(DM_SHUTTER, PM_ONESHOT, k);
    r = ps_run(SR / 2, vel, 0, -1, -1);
    if (r.n != 2)
        return 99.0f;
    po = peak_of(ps_out + r.on[0], r.on[1] - r.on[0]);
    pc = peak_of(ps_out + r.on[1], (int)(0.03f * SR));
    return dbfs(pc) - dbfs(po);
}
static void t_shut_leaf_close(void)
{
    static const struct { int k[8]; float lo, hi; const char *what; } C[3] = {
        {{48, 20, 0, 64, -1, 0, -1, -1}, -40.0f, -5.0f, "the leaf at 1/60"},
        {{26, 20, 0, 72, -1, 0, -1, -1}, -40.0f, -5.0f, "the Rangefinder 1/250 (leaf)"},
        {{48, 110, 90, 64, -1, 0, -1, -1}, 3.0f, 10.0f, "the SLR 1/60 (focal plane)"}};
    static const int VEL[3] = {40, 100, 127};
    const int kl[8] = {ps_speed(4), 20, 0, 64, -1, 0, -1, -1}, kf[8] = {ps_speed(4), 100, 0, 64, -1, 0, -1, -1};
    pk_patch_t l = ps_patch(DM_SHUTTER, kl, 127, 0, 120.0f), f = ps_patch(DM_SHUTTER, kf, 127, 0, 120.0f);
    check("t_shut_leaf_close: the leaf's patch: ps leaf both, b at 0.45x; the focal plane's: fp open, fp close, b over a",
          l.core_a == PKC_LEAF && l.core_b == PKC_LEAF && fm_fabsf(l.b_gain - 0.45f) < 0.005f && f.core_a == PKC_FP_OPEN &&
              f.core_b == PKC_FP_CLOSE && f.b_gain > 1.0f);
    for (int c = 0; c < 3; c++) {
        float d[3];
        int ok = 1;
        for (int v = 0; v < 3; v++) {
            d[v] = ps_close_db(C[c].k, VEL[v]);
            ok &= d[v] >= C[c].lo && d[v] <= C[c].hi;
        }
        snprintf(name_buf, sizeof name_buf, "t_shut_leaf_close: heard, %s: the close %+.1f / %+.1f / %+.1f dB against the "
                 "open at vel 40 / 100 / 127 (%+.0f .. %+.0f)", C[c].what, (double)d[0], (double)d[1], (double)d[2],
                 (double)C[c].lo, (double)C[c].hi);
        check(name_buf, ok && !nan_seen);
    }
}
/* (I6) a held burst follows its knobs (pk_update, no restart): the drive 5 -> 10 fps (the frames 4410 + 735 apart after
 * it: 1/10 s + the exposure, PS-SH3),
 * the speed 1/60 -> 1/1000 (the closes at 41 ms after it) */
static void t_shut_follow_held(void)
{
    const int k[8] = {ps_speed(4), 100, 64, 64, 48, 0, -1, -1};
    for (int c = 0; c < 2; c++) {
        ps_run_t r;
        int ok = 0, n = 0, from = (int)(1.01f * SR);
        float want = c ? (PS_MECH + 0.001f) * SR : 4410.0f + SR / 60.0f;
        kit_default();
        ps_key(DM_SHUTTER, PM_GATED, k);
        ps_at = from;
        ps_k = c ? 0 : 4;
        ps_kv = c ? ps_speed(0) : 127;
        r = ps_run(SR * 3, 127, 0, -1, -1);
        for (int i = 1; i < r.n; i++) {
            int a0;
            if (r.on[i - 1] < from + (int)(0.3f * SR))
                continue;
            if (c ? r.b[i] && !r.b[i - 1] : !r.b[i] && i >= 2) {
                a0 = c ? r.on[i - 1] : r.on[i - 2];
                ok += fm_fabsf((float)(r.on[i] - a0) - want) <= (c ? 0.04f * want + 1.0f : 1.0f);
                n++;
            }
        }
        snprintf(name_buf, sizeof name_buf, "t_shut_follow_held: held, %s turned at 1 s: %d of %d %s after it at %.0f",
                 c ? "the speed 1/60 -> 1/1000" : "the drive 5 -> 10 fps", ok, n, c ? "closes" : "frames", (double)want);
        check(name_buf, n >= 4 && ok == n && !nan_seen);
    }
}
/* a sync change keeps the grid: a synced burst at 1/16, its drive turned to 1/8 mid-burst: every open after it on the
 * 1/16 grid from the hit (a line of both), 1/8 apart */
static void t_shut_sync_change_grid(void)
{
    const int k[8] = {ps_speed(4), 100, 64, 64, 40, 1, -1, -1};
    const float f16 = 0.125f * SR;
    ps_run_t r;
    int on = 0, apart = 0, n = 0, la = -1, from = (int)(1.03f * SR);
    kit_default();
    ps_key(DM_SHUTTER, PM_GATED, k);
    ps_at = from;
    ps_k = 4;
    ps_kv = 16;                                       /* (band 1: 1/8) */
    r = ps_run(SR * 3, 127, 0, -1, -1);
    for (int i = 0; i < r.n; i++) {
        float q;
        if (r.b[i])
            continue;
        if (r.on[i] > from + (int)(0.25f * SR)) {
            q = (float)r.on[i] / f16;
            on += fm_fabsf(q - fm_floorf(q + 0.5f)) * f16 <= 1.0f;
            apart += la >= 0 && fm_fabsf((float)(r.on[i] - la) - 2.0f * f16) <= 1.0f;
            n++;
        }
        la = r.on[i];
    }
    snprintf(name_buf, sizeof name_buf, "t_shut_sync_change_grid: synced 1/16 -> 1/8 while held: %d of %d opens on the "
             "1/16 grid, %d 1/8 apart", on, n, apart);
    check(name_buf, n >= 6 && on == n && apart == n && !nan_seen);
}
/* the shutter's own texts: the speed "1/1000" .. "1/250" .. "1s", "B"; the drive "2fps" .. "5fps" .. "10fps", synced its
 * division "1/16"; the flash's whine 0 "bulb", its recharge "1.2s", synced "1/4", "1 bar" */
static void t_shutter_text(void)
{
    static const struct { int m, k, v, sync; const char *want; } C[12] = {
        {DM_SHUTTER, 0, 30, 0, "1/250"}, {DM_SHUTTER, 0, 127, 0, "B"}, {DM_SHUTTER, 0, 0, 0, "1/1000"},
        {DM_SHUTTER, 0, 112, 0, "1s"}, {DM_SHUTTER, 4, 48, 0, "5fps"}, {DM_SHUTTER, 4, 0, 0, "2fps"},
        {DM_SHUTTER, 4, 127, 0, "10fps"}, {DM_SHUTTER, 4, 40, 1, "1/16"}, {DM_FLASH, 0, 0, 0, "bulb"},
        {DM_FLASH, 1, 76, 0, "1.2s"}, {DM_FLASH, 1, 40, 1, "1/4"}, {DM_FLASH, 1, 127, 1, "1 bar"}};
    uint8_t key[DP_N] = {0}, x[4] = {0};
    int ok = 1;
    for (int i = 0; i < 12; i++) {                    /* (one buffer, the last call's: each read at once) */
        const char *t;
        x[1] = (uint8_t)C[i].sync;
        t = photo_knob_text(C[i].m, C[i].k, C[i].v, key, x);
        if (!t || strcmp(t, C[i].want)) {
            printf("    text %d: \"%s\", want \"%s\"\n", i, t ? t : "(none)", C[i].want);
            ok = 0;
        }
    }
    x[1] = 0;
    check("t_shutter_text: \"1/250\" \"B\" \"1/1000\" \"1s\"; \"5fps\" \"2fps\" \"10fps\", synced \"1/16\"; the flash's "
          "\"bulb\" \"1.2s\" \"1/4\" \"1 bar\"", ok && !photo_knob_text(DM_SHUTTER, 1, 64, key, x) &&
              !photo_knob_text(DM_FLASH, 2, 64, key, x) && !photo_knob_text(DM_FLASH, 0, 64, key, x));
}

/* the flash, the Speedlight variant: whine 96, recharge 1.2 s (76), pop 80, fizz 0, pitch 0 */
static const int PS_SPEEDLIGHT[8] = {96, 76, 80, 0, 64, 0, -1, -1};
/* the whine's floors (ps P7 fix 1): P4's -45 / -50 dBFS less 35 dB, the whine 1/60 of P4's (-35.6 dB: 20 dB under the
 * pop, the spec section 5) */
#define PS_WHINE_MIN -80.0f
#define PS_GAP 1.19f                                  /* (0.3 x 10^(76/127)) */
/* the whine: silent for 0.24 s after the pop, then from 0.4x its ready pitch rising (zero crossings a second never
 * falling, window to window) to near it; the train's silent last onset at the recharge's end; the whine gone after */
static void t_flash_whine_rises(void)
{
    pk_patch_t p = ps_patch(DM_FLASH, PS_SPEEDLIGHT, 127, 0, 120.0f);
    float ready = p.motor_hz, z0, zp = 0.0f, f0, f1, q, l, tail;
    int mono = 1;
    ps_run_t r;
    kit_default();
    ps_key(DM_FLASH, PM_ONESHOT, PS_SPEEDLIGHT);
    r = ps_run((int)(2.5f * SR), 127, 0, -1, -1);
    for (float t = PS_PRE + 0.02f; t + 0.05f < PS_GAP; t += 0.05f) {
        z0 = ps_zcr(t, t + 0.05f);
        mono &= z0 >= zp * 0.995f;
        zp = z0;
    }
    f0 = 0.5f * ps_zcr(PS_PRE + 0.002f, PS_PRE + 0.015f);
    f1 = 0.5f * ps_zcr(PS_GAP - 0.06f, PS_GAP - 0.01f);
    q = ps_rms_db(0.06f, PS_PRE - 0.01f);
    l = ps_rms_db(PS_PRE + 0.03f, PS_PRE + 0.08f);
    tail = ps_rms_db(PS_GAP + 0.4f, PS_GAP + 0.5f);
    snprintf(name_buf, sizeof name_buf, "t_flash_whine_rises: ready %.0f Hz; the whine from %.2fx (0.4) to %.2fx, rising "
             "%s; %d onsets, the last at %.3f s (%.3f)", (double)ready, (double)(f0 / ready), (double)(f1 / ready),
             mono ? "always" : "NOT always", r.n, r.n > 1 ? (double)r.on[1] / SR : -1.0, (double)PS_GAP);
    check(name_buf, ready > 6300.0f && ready < 7300.0f && fm_fabsf(f0 / ready - 0.4f) < 0.04f && f1 / ready > 0.85f &&
                        mono && r.n == 2 && ps_abs(r.on[1] - (int)(PS_GAP * SR)) <= SR / 100 && !nan_seen);
    snprintf(name_buf, sizeof name_buf, "t_flash_prewhine: silent after the pop to 0.24 s (%.0f dBFS), the whine after it "
             "(%.0f), gone 0.4 s after the recharge (%.0f)", (double)q, (double)l, (double)tail);
    check(name_buf, q < -70.0f && q < l - 30.0f && l > PS_WHINE_MIN && tail < l - 30.0f);
}
/* synced: the recharge (the train's silent last onset) a 1/4 note at 90 and 150 BPM, 1 bar (div 10: 4 beats) at 120 */
static void t_flash_whine_sync(void)
{
    static const struct { int v; float bpm, beats; } C[3] = {{40, 90.0f, 1.0f}, {40, 150.0f, 1.0f}, {127, 120.0f, 4.0f}};
    for (int c = 0; c < 3; c++) {
        int k[8] = {96, C[c].v, 80, 0, 64, 1, -1, -1}, want = (int)(60.0f / C[c].bpm * C[c].beats * SR + 0.5f);
        ps_run_t r;
        kit_default();
        ps_key(DM_FLASH, PM_ONESHOT, k);
        drumline_tempo(C[c].bpm);
        r = ps_run(want + SR / 2, 127, 0, -1, -1);
        drumline_tempo(120.0f);
        snprintf(name_buf, sizeof name_buf, "t_flash_whine_sync: synced %s at %.0f BPM: the recharge %d samples (%d)",
                 C[c].beats > 1.0f ? "1 bar" : "1/4", (double)C[c].bpm, r.n > 1 ? r.on[1] - r.on[0] : -1, want);
        check(name_buf, r.n == 2 && ps_abs(r.on[1] - r.on[0] - want) <= 1 && !nan_seen);
    }
}
/* the whine's level goes with vel squared (on top of the hit's own gain): vel 40 at least 15 dB under vel 127 */
static void t_flash_whine_vel2(void)
{
    float w[2];
    for (int c = 0; c < 2; c++) {
        kit_default();
        ps_key(DM_FLASH, PM_ONESHOT, PS_SPEEDLIGHT);
        ps_run((int)(1.2f * SR), c ? 40 : 127, 0, -1, -1);
        w[c] = ps_rms_db(PS_PRE + 0.2f, PS_GAP - 0.1f);
    }
    snprintf(name_buf, sizeof name_buf, "t_flash_whine_vel2: the whine at vel 40 %.1f dB under vel 127 (>= 15)",
             (double)(w[0] - w[1]));
    check(name_buf, w[0] - w[1] >= 15.0f && w[0] > PS_WHINE_MIN - 5.0f);
}
/* gated: the release ends the whine (its silent last onset within 5 ms, the whine's release): a key-length riser;
 * one-shot plays the full recharge */
static void t_flash_gated_release_ends_whine(void)
{
    const int rel = (int)(0.6f * SR);
    float after[2];
    ps_run_t r[2];
    for (int c = 0; c < 2; c++) {
        kit_default();
        ps_key(DM_FLASH, c ? PM_ONESHOT : PM_GATED, PS_SPEEDLIGHT);
        r[c] = ps_run(2 * SR, 127, 0, rel, -1);
        after[c] = ps_rms_db(0.95f, 1.1f);   /* (gated: 0.35 s into the whine's 80 ms release) */
    }
    snprintf(name_buf, sizeof name_buf, "t_flash_gated_release_ends_whine: gated, let go at 0.6 s: the last onset at "
             "%.4f s, %.0f dBFS at 0.95 s (one-shot: %.0f), silent at %.2f s", r[0].n > 1 ? (double)r[0].on[1] / SR : -1.0,
             (double)after[0], (double)after[1], (double)r[0].quiet / SR);
    check(name_buf, r[0].n == 2 && r[0].on[1] >= rel && r[0].on[1] <= rel + (int)(0.005f * SR) + 1 &&
                        after[0] < after[1] - 30.0f && after[1] > PS_WHINE_MIN && r[1].n == 2 && r[1].on[1] > (int)(1.1f * SR) && r[0].quiet > 0 && !nan_seen);
}
/* whine 0: the flashbulb: one onset, no motor; the pop low (-5 st), a fizz (the noise) and a glass tink (the ring) */
static void t_flash_bulb_no_motor(void)
{
    const int k[8] = {0, 76, 100, 90, 58, 0, -1, -1};
    pk_patch_t p = ps_patch(DM_FLASH, k, 127, 1, 120.0f);
    ps_run_t r;
    float fz;
    kit_default();
    ps_key(DM_FLASH, PM_GATED, k);
    r = ps_run(SR, 127, 0, (int)(0.3f * SR), -1);
    fz = ps_rms_db(0.08f, 0.2f);
    snprintf(name_buf, sizeof name_buf, "t_flash_bulb_no_motor: the bulb: count %d, unit %d, motor %.2f, semi %.1f, fizz "
             "%.2f, tink %.2f; %d onset, %.0f dBFS at 0.1 s", p.train.count, p.train.unit, (double)p.motor_gain,
             (double)p.semi, (double)p.noise_gain, (double)p.res_gain, r.n, (double)fz);
    check(name_buf, p.train.count == 1 && p.train.unit == 1 && p.motor_gain == 0.0f && p.semi < -5.0f &&
                        p.noise_gain > 0.0f && p.res_gain > 0.0f && p.core_a == PKC_POP && r.n == 1 && fz > -50.0f &&
                        !nan_seen);
}
/* (ps P4 fix 1) the whine sounds at every recharge: free 0.3 .. 3 s (knob 0..127), synced 1/8 and 1/4 at 60 .. 200 BPM
 * (5 BPM steps), vel 127: its RMS above -80 dBFS (PS_WHINE_MIN) just past its silence (pre + 0.02 .. pre + 0.05 s, pre = min(0.24, the
 * recharge / 4)) and before the recharge's end (the last 50 .. 10 ms). Rendered in 32-sample blocks (the firmware's SUB)
 * and, every fourth case, a sample at a time */
static void t_flash_whine_every_gap(void)
{
    static const char *const WHAT[3] = {"free 0.3 .. 3 s", "synced 1/8, 60 .. 200 BPM", "synced 1/4, 60 .. 200 BPM"};
    for (int c = 0; c < 3; c++) {
        int lost = 0, n = 0, first = -1;
        float worst = 0.0f;
        for (int s = 0; s < (c ? 29 : 128); s++) {
            const float bpm = c ? 60.0f + 5.0f * (float)s : 120.0f;
            const int k[8] = {96, c == 0 ? s : c == 1 ? 16 : 48, 80, 0, 64, c != 0, -1, -1};
            float gap = c ? 60.0f / bpm * (c == 1 ? 0.5f : 1.0f) : 0.3f * fm_exp2f((float)s / 127.0f * 3.3219281f);
            float pre = fm_minf(PS_PRE, 0.25f * gap), e, l;
            kit_default();
            ps_key(DM_FLASH, PM_ONESHOT, k);
            drumline_tempo(bpm);
            ps_blk = s % 4 == 3 ? 1 : 32;
            ps_run((int)((gap + 0.05f) * SR), 127, 0, -1, -1);
            drumline_tempo(120.0f);
            e = ps_rms_db(pre + 0.02f, pre + 0.05f);
            l = ps_rms_db(fm_maxf(pre + 0.03f, gap - 0.05f), gap - 0.01f);
            if (e < PS_WHINE_MIN || l < PS_WHINE_MIN) {
                lost++;
                first = first < 0 ? s : first;
            }
            worst = n ? fm_minf(worst, fm_minf(e, l)) : fm_minf(e, l);
            n++;
        }
        snprintf(name_buf, sizeof name_buf, "t_flash_whine_every_gap: %s: the whine lost in %d of %d (first %d), the "
                 "quietest window %.1f dBFS (> -80)", WHAT[c], lost, n, first, (double)worst);
        check(name_buf, !lost && !nan_seen);
    }
}
/* (ps P4 fix 1) the whine knob turned while the flash sounds. A bulb (whine 0) turned to 96 while it rings, at 0.05 s and
 * at 0.30 s: the voice still ends (by 1.5 s: no frozen resonator, pack.c's end test). A Speedlight's whine turned to 0:
 * at 0.5 s (in the recharge) the whine stops and nothing more plays (no stray onset at the 20 s period: the bulb's
 * count 1, the hit's train ended), silent by 1.5 s; before the pop (the key's lag, 60 ms: the voice started, no onset
 * yet), at 10 ms, one onset only (the bulb's) */
static void t_flash_turn_whine(void)
{
    static const int BULB[8] = {0, 76, 100, 90, 58, 0, -1, -1};
    for (int c = 0; c < 2; c++) {
        ps_run_t r;
        kit_default();
        ps_key(DM_FLASH, PM_ONESHOT, BULB);
        ps_at = (int)((c ? 0.30f : 0.05f) * SR);
        ps_k = 0;
        ps_kv = 96;
        ps_blk = 32;
        r = ps_run(4 * SR, 127, 0, -1, -1);
        snprintf(name_buf, sizeof name_buf, "t_flash_turn_whine: a bulb's whine 0 -> 96 at %.2f s: %d onset, silent at "
                 "%.2f s (by 1.5)", c ? 0.30 : 0.05, r.n, (double)r.quiet / SR);
        check(name_buf, r.quiet > 0 && r.quiet < (int)(1.5f * SR) && !nan_seen);
    }
    for (int c = 0; c < 2; c++) {
        ps_run_t r;
        float after;
        kit_default();
        ps_key(DM_FLASH, PM_ONESHOT, PS_SPEEDLIGHT);
        if (c)
            par[TP_DRUM(1, DP_LAG)] = 127;
        ps_at = (int)((c ? 0.01f : 0.5f) * SR);
        ps_k = 0;
        ps_kv = 0;
        ps_blk = 32;
        r = ps_run(21 * SR, 127, 0, -1, -1);
        after = ps_rms_db(1.5f, 20.9f);
        snprintf(name_buf, sizeof name_buf, "t_flash_turn_whine: a Speedlight's whine 96 -> 0 %s: %d onsets (1), the last "
                 "at %.2f s, silent at %.2f s (by 1.5), %.0f dBFS after", c ? "in the hit's lag" : "at 0.5 s", r.n,
                 (double)r.on[r.n > 0 ? r.n - 1 : 0] / SR, (double)r.quiet / SR, (double)after);
        check(name_buf, r.n == 1 && r.quiet > 0 && r.quiet < (int)(1.5f * SR) && after < -90.0f && !nan_seen);
    }
}
/* (ps P4 fix 1) with no cache (the core taken: the layers alone) the electronic flash's pop still reads: its first 40 ms
 * peak above -30 dBFS, within 20 dB of the cored pop's (the Speedlight, vel 127) */
static void t_flash_no_core(void)
{
    static smp_cache_t c;
    pk_patch_t p = ps_patch(DM_FLASH, PS_SPEEDLIGHT, 127, 0, 120.0f);
    float pk[2] = {0.0f, 0.0f}, x[64];
    for (int nc = 0; nc < 2; nc++) {
        pk_voice_t v;
        smp_cache_reset(&c);
        pk_start(&v, &p, 120.0f, 3);
        for (int b = 0; b < (int)(0.04f * SR) / 64; b++) {
            memset(x, 0, sizeof x);
            pk_render(&v, nc ? 0 : &c, 120.0f, 0, x, 64);
            pk[nc] = fm_maxf(pk[nc], peak_of(x, 64));
        }
    }
    snprintf(name_buf, sizeof name_buf, "t_flash_no_core: the Speedlight's pop: no core %.1f dBFS, cored %.1f",
             (double)dbfs(pk[1]), (double)dbfs(pk[0]));
    check(name_buf, dbfs(pk[1]) > -30.0f && dbfs(pk[1]) >= dbfs(pk[0]) - 20.0f);
}
/* the key's decay cuts the tail: the whine silent by 0.8 s at a 0.2 s decay (DP_DECAY 73), heard there without it */
static void t_flash_decay_cuts_tail(void)
{
    float t[2];
    for (int c = 0; c < 2; c++) {
        kit_default();
        ps_key(DM_FLASH, PM_ONESHOT, PS_SPEEDLIGHT);
        if (c)
            par[TP_DRUM(1, DP_DECAY)] = 73;
        ps_run(SR, 127, 0, -1, -1);
        t[c] = ps_rms_db(0.8f, 0.95f);
    }
    snprintf(name_buf, sizeof name_buf, "t_flash_decay_cuts_tail: at 0.8 s %.0f dBFS, with a 0.2 s decay %.0f", (double)t[0],
             (double)t[1]);
    check(name_buf, t[0] > PS_WHINE_MIN && t[1] < t[0] - 40.0f);
}
/* velocity changes the tone (photo recipes only): vel 40 -> 127, the centroid and the level of the shutter's click and
 * the flash's pop rise */
static void t_photo_vel_tone(void)
{
    const int KS[8] = {ps_speed(4), 100, 64, 64, -1, 0, -1, -1};
    for (int m = 0; m < 2; m++) {
        float c[2], lv[2];
        int n = (int)(0.03f * SR);
        for (int v = 0; v < 2; v++) {
            kit_default();
            ps_key(m ? DM_FLASH : DM_SHUTTER, PM_ONESHOT, m ? PS_SPEEDLIGHT : KS);
            ps_run(n + 64, v ? 127 : 40, 0, -1, -1);
            memcpy(pbuf, ps_out, sizeof(float) * (size_t)n);
            c[v] = centroid(n);
            lv[v] = dbfs(peak_of(ps_out, n));
        }
        snprintf(name_buf, sizeof name_buf, "t_photo_vel_tone: the %s, vel 40 -> 127: centroid %.0f -> %.0f Hz, peak %.1f -> "
                 "%.1f dBFS", m ? "flash's pop" : "shutter", (double)c[0], (double)c[1], (double)lv[0], (double)lv[1]);
        check(name_buf, c[1] > c[0] * 1.15f && lv[1] > lv[0] + 6.0f);
    }
}
/* (I6) the flash follows its knobs while it sounds (pk_update): the whine's pitch (96 -> 40) at once, its level kept at
 * the hit's velocity (vel 40: pk_follow rebuilds with the hit's kept vel, hvel, not the knob's 100) */
static void t_photo_follow(void)
{
    float z0, z1, l0, l1;
    kit_default();
    ps_key(DM_FLASH, PM_ONESHOT, PS_SPEEDLIGHT);
    ps_run((int)(1.1f * SR), 127, 0, -1, -1);
    z0 = ps_zcr(0.9f, 1.0f);
    kit_default();
    ps_key(DM_FLASH, PM_ONESHOT, PS_SPEEDLIGHT);
    ps_at = (int)(0.7f * SR);
    ps_k = 0;
    ps_kv = 40;
    ps_run((int)(1.1f * SR), 127, 0, -1, -1);
    z1 = ps_zcr(0.9f, 1.0f);
    snprintf(name_buf, sizeof name_buf, "t_photo_follow: the whine turned 96 -> 40 at 0.7 s: %.0f Hz at 0.9 s (unturned %.0f)",
             (double)z1 / 2, (double)z0 / 2);
    check(name_buf, z1 < z0 * 0.85f && !nan_seen);
    kit_default();
    ps_key(DM_FLASH, PM_ONESHOT, PS_SPEEDLIGHT);
    ps_at = (int)(0.7f * SR);
    ps_k = 2;                                         /* (the pop: no say in the whine) */
    ps_kv = 30;
    ps_run((int)(1.0f * SR), 40, 0, -1, -1);
    l0 = ps_rms_db(0.6f, 0.69f);
    l1 = ps_rms_db(0.75f, 0.85f);
    snprintf(name_buf, sizeof name_buf, "t_photo_follow: vel 40, the pop turned at 0.7 s: the whine %.1f -> %.1f dBFS (the "
             "hit's vel kept)", (double)l0, (double)l1);
    check(name_buf, fm_fabsf(l1 - l0) < 2.0f && l0 > PS_WHINE_MIN - 35.0f);   /* (vel 40) */
}
/* ---- ps P5: the film advance (70) and the roll rewind (71), PhotoSynthesis live (drumline_test_photo). The measured
 * constants are written out here (not pack_photo.h's names), so a changed constant fails: the clack 64 ms after the last
 * click (170139, the Spotmatic), the winder's whirr in the consumer range 180 .. 320 Hz, the motor rewind's 220 Hz ..
 * 1 kHz, x 1.17 as the roll empties (adcbicycle 14117) ---- */
#define PS_CLACK 0.064f
static float ps_adv_rate(int v) { return 15.0f * powf(80.0f / 15.0f, (float)v / 127.0f); }   /* clicks a second */
static int ps_adv_clicks(int v) { return 6 + (v * 18 + 63) / 127; }                          /* 6 .. 24 */
static float ps_rew_turns(int v) { return 0.7f * powf(6.0f / 0.7f, (float)v / 127.0f); }     /* turns a second */
/* key 1 on the advance: length, rate, spring, motor, sync (pitch 0) */
static void ps_adv_key(int mode, int len, int rate, int spring, int motor, int sync)
{
    const int k[8] = {len, rate, spring, 64, motor, sync, -1, -1};
    ps_key(DM_ADVANCE, mode, k);
}
/* key 1 on the rewind: rate, sync, friction, release, motor, wobble (pitch 0) */
static void ps_rew_key(int mode, int rate, int sync, int fric, int rel, int motor, int wob)
{
    const int k[8] = {rate, sync, fric, rel, motor, wob, 64, -1};
    ps_key(DM_REWIND, mode, k);
}
/* one throw (a one-shot): clicks + 1 onsets, the clicks core a, the last core b (ps stop, the cock's clack) 64 ms after
 * the last click, to a sample; the throw's clicks at the rate on the average (its ramp and the hand's jitter: 15 %) */
static void t_adv_stroke_count_last_cock(void)
{
    static const int LEN[3] = {0, 56, 127}, RATE[3] = {0, 64, 127};
    int bad_c = 0, worst = 0;
    float worst_t = 0.0f;
    for (int a = 0; a < 3; a++)
        for (int b = 0; b < 3; b++) {
            const int n = ps_adv_clicks(LEN[a]), want = (int)(PS_CLACK * SR + 0.5f);
            int d, ok;
            float thr, exp_t;
            ps_run_t r;
            kit_default();
            ps_adv_key(PM_ONESHOT, LEN[a], RATE[b], 80, 0, 0);
            r = ps_run(2 * SR, 127, 0, -1, -1);
            ok = r.n == n + 1 && r.quiet > 0;
            for (int i = 0; ok && i < n; i++)
                ok &= !r.b[i];
            ok &= ok && r.b[n];
            d = r.n == n + 1 ? ps_abs(r.on[n] - r.on[n - 1] - want) : 99999;
            exp_t = (float)(n - 1) / ps_adv_rate(RATE[b]);
            thr = r.n == n + 1 ? (float)(r.on[n - 1] - r.on[0]) / (float)SR : 0.0f;
            ok &= d <= 1 && fm_fabsf(thr / exp_t - 1.0f) <= 0.15f;
            bad_c += !ok;
            worst = d > worst ? d : worst;
            worst_t = fm_maxf(worst_t, fm_fabsf(thr / exp_t - 1.0f));
        }
    snprintf(name_buf, sizeof name_buf, "t_adv_stroke_count_last_cock: 6/14/24 clicks at 15/35/80 a second: clicks + 1 "
             "onsets, the clack core b 64 ms after the last (bad %d, worst %d samples, the throw %.0f %% off)", bad_c,
             worst, (double)worst_t * 100.0);
    check(name_buf, !bad_c && !nan_seen);
}
/* the spring (the clack's level, the tink, the thump) strikes at the last onset alone: the spring at 0 and at 127, the
 * difference before the clack the resonator's feed only (the ratchet's clicks through the tink's band), at the clack
 * the strike: at least 15 dB over */
static void t_adv_tink_last_only(void)
{
    static float a[SR];
    float db0, db1;
    int n, on;
    ps_run_t r;
    kit_default();
    ps_adv_key(PM_ONESHOT, 56, 64, 0, 0, 0);
    r = ps_run(SR, 127, 0, -1, -1);
    memcpy(a, ps_out, sizeof a);
    n = r.n;
    on = r.n ? r.on[r.n - 1] : 0;
    kit_default();
    ps_adv_key(PM_ONESHOT, 56, 64, 127, 0, 0);
    r = ps_run(SR, 127, 0, -1, -1);
    for (int i = 0; i < SR; i++)
        ps_out[i] -= a[i];
    db0 = dbfs(rms_of(ps_out, on));
    db1 = dbfs(rms_of(ps_out + on, (int)(0.03f * SR)));
    snprintf(name_buf, sizeof name_buf, "t_adv_tink_last_only: the spring's part before the clack %.1f dBFS, at the clack "
             "%.1f dBFS (>= 15 dB over)", (double)db0, (double)db1);
    check(name_buf, n == 15 && r.n == 15 && on > 0 && db1 > -40.0f && db1 >= db0 + 15.0f && !nan_seen);
}
/* the unit rule: a short step's or a generator's hit on a gated key plays the whole throw (clicks + 1, the clack last),
 * loop mode with a generator's hit one throw and no restart; a plain hit held in loop mode repeats the throw */
static void t_adv_gen_full_stroke(void)
{
    static const int FL[2] = {DL_HIT_SHORT, DL_HIT_GEN};
    ps_run_t r;
    for (int f = 0; f < 2; f++) {
        kit_default();
        ps_adv_key(PM_GATED, 56, 64, 80, 0, 0);
        r = ps_run(2 * SR, 127, FL[f], -1, -1);
        snprintf(name_buf, sizeof name_buf, "t_adv_gen_full_stroke: a %s on a gated key: %d onsets (15), the last core b",
                 f ? "generator's hit" : "short step", r.n);
        check(name_buf, r.n == 15 && r.b[14] && !r.b[13] && r.quiet > 0 && !nan_seen);
    }
    kit_default();
    ps_adv_key(PM_LOOP, 56, 64, 80, 0, 0);
    r = ps_run(2 * SR, 127, DL_HIT_GEN, -1, -1);
    snprintf(name_buf, sizeof name_buf, "t_adv_gen_full_stroke: loop mode, a generator's hit: one throw (%d onsets: 15), "
             "no restart", r.n);
    check(name_buf, r.n == 15 && r.quiet > 0);
    kit_default();
    ps_adv_key(PM_LOOP, 56, 64, 80, 0, 0);
    r = ps_run(2 * SR, 127, 0, -1, -1);
    snprintf(name_buf, sizeof name_buf, "t_adv_gen_full_stroke: loop mode held 2 s: the throw again (%d onsets, >= 30)",
             r.n);
    check(name_buf, r.n >= 30 && !nan_seen);
}
/* synced (ps P5 fix 1, finding 5): the throw spans the division (the rate knob: 1/8T, 1/8, 1/4T, 1/4), the hand's clicks
 * inside it (their gaps (span - 64 ms) / 13 on the average, 15 %), the clack on the span's line (from the first click, to
 * a sample) and 8 .. 128 ms after the last click; at 120 and 93 BPM. Then (I6, finding 2) the span turned mid-throw, 1/8
 * -> 1/4 at 60 ms: the clicks after it at the new span's gap (25 %), the clack on the new span's line */
static const float PS_SPAN_BEATS[4] = {1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 1.0f};
static void t_adv_sync_span(void)
{
    static const float BPM[2] = {120.0f, 93.0f};
    static const int RATE[2] = {40, 100};
    for (int t = 0; t < 2; t++)
        for (int s = 0; s < 2; s++) {
            const float span = 60.0f / BPM[t] * PS_SPAN_BEATS[RATE[s] * 4 / 128] * SR;
            const float g = (span - PS_CLACK * SR) / 13.0f;
            int ok, cl = -1, thr = -1;
            ps_run_t r;
            kit_default();
            ps_adv_key(PM_ONESHOT, 56, RATE[s], 80, 0, 1);
            drumline_tempo(BPM[t]);
            r = ps_run(2 * SR, 127, 0, -1, -1);
            drumline_tempo(120.0f);
            ok = r.n == 15 && r.b[14] && !r.b[13];
            if (ok) {
                cl = r.on[14] - r.on[13];
                thr = r.on[13] - r.on[0];
            }
            ok &= ok && fm_fabsf((float)(r.on[14] - r.on[0]) - span) <= 1.0f && cl >= (int)(0.008f * SR) &&
                  cl <= (int)(2.0f * PS_CLACK * SR) && fm_fabsf((float)thr / (13.0f * g) - 1.0f) <= 0.15f;
            snprintf(name_buf, sizeof name_buf, "t_adv_sync_span: synced %s at %.0f BPM: %d onsets (15), the clack %d samples "
                     "from the first (the span %.0f), %.1f ms after the last click, the clicks %.0f samples (%.0f)",
                     RATE[s] < 64 ? "1/8" : "1/4", (double)BPM[t], r.n, r.n == 15 ? r.on[14] - r.on[0] : -1, (double)span,
                     (double)cl * 1000.0 / SR, (double)thr, (double)(13.0f * g));
            check(name_buf, ok && !nan_seen);
        }
    {
        const float span = 0.5f * SR, g = (span - PS_CLACK * SR) / 13.0f;
        float sum = 0.0f;
        int n = 0, ch = (int)(0.06f * SR), ok;
        ps_run_t r;
        kit_default();
        ps_adv_key(PM_ONESHOT, 56, 40, 80, 0, 1);
        ps_at = ch;
        ps_k = 1;
        ps_kv = 100;
        r = ps_run(2 * SR, 127, 0, -1, -1);
        for (int i = 2; i + 1 < r.n - 1; i++)         /* (the gaps begun after the change, the last click's not) */
            if (r.on[i - 1] > ch) {
                sum += (float)(r.on[i] - r.on[i - 1]);
                n++;
            }
        ok = r.n == 15 && r.b[14] && n >= 4 && fm_fabsf(sum / (float)n / g - 1.0f) <= 0.25f &&
             fm_fabsf((float)(r.on[14] - r.on[0]) - span) <= 1.0f;
        snprintf(name_buf, sizeof name_buf, "t_adv_sync_span: (I6) the span turned 1/8 -> 1/4 mid-throw: %d onsets, the gaps "
                 "after it %.0f samples (%.0f), the clack %d from the first (%.0f)", r.n, (double)(n ? sum / (float)n : 0.0f),
                 (double)g, r.n == 15 ? r.on[14] - r.on[0] : -1, (double)span);
        check(name_buf, ok && !nan_seen);
    }
}
/* the hand's throw (free, no motor): its gaps not even (a tempo ramp across the throw, the hand's ~15 % jitter about it:
 * the residual about the ramp's line at least 3 % of the gap), each middle gap within 0.55 .. 1.45 of 1 / rate; over eight
 * throws (one session: each its own draw) the ramp's ends at least 15 % apart on the average and the throws not all the
 * same; the first and the last click's gaps long (ps P5 fix 1, finding 7: the Spotmatic's 48.5 and 44 ms against its
 * ~28 ms mean; 1.6x the middle's at the default) at least 1.4x the middle gaps' mean, on the average.
 * The motor winder: an even ratchet (every gap within 5 % of 1 / rate), its clack still 64 ms (+-4 %) */
static void t_adv_throw_hand(void)
{
    const float g0 = (float)SR / ps_adv_rate(64);
    float ramp = 0.0f, res_min = 1.0f, gmin = 9.0f, gmax = 0.0f, f0[8], ends = 0.0f;
    int hits = 0, diff = 0, even = 1;
    for (int motor = 0; motor < 2; motor++) {
        int ev = 0, on[64], n = 0, h = 0;
        kit_default();
        ps_adv_key(PM_ONESHOT, 56, 64, 80, motor ? 100 : 0, 0);
        par[TP_S] = 0;
        drumline_init(dl, par);
        for (int b = 0, i = 0; b < 8 * (SR / BLK); b++, i += BLK) {
            pk_view_t o;
            if (b % (SR / BLK) == 0 && h < 8) {
                drumline_hit(dl, 1, 127, 0, 0, 0);
                h++;
                ev = 0;
                n = 0;
            }
            render();
            drumline_pk_view(dl, 1, &o);
            if (o.events > ev && n < 64)
                on[n++] = i;
            ev = o.events;
            if (n == 15 && b % (SR / BLK) == SR / BLK - 1) {  /* (a throw done: its 13 click gaps, BLK's resolution) */
                float g[13], sx = 0.0f, sy = 0.0f, sxy = 0.0f, sxx = 0.0f, sl, ic, rs = 0.0f;
                for (int j = 0; j < 13; j++)
                    g[j] = (float)(on[j + 1] - on[j]) / g0;
                for (int j = motor ? 0 : 1; j < (motor ? 13 : 12); j++) {   /* (the hand's: the middle gaps) */
                    sx += (float)j;
                    sy += g[j];
                    sxy += (float)j * g[j];
                    sxx += (float)(j * j);
                    gmin = fm_minf(gmin, g[j]);
                    gmax = fm_maxf(gmax, g[j]);
                }
                {
                    const float nm = motor ? 13.0f : 11.0f;
                    sl = (nm * sxy - sx * sy) / (nm * sxx - sx * sx);
                    ic = (sy - sl * sx) / nm;
                    for (int j = motor ? 0 : 1; j < (motor ? 13 : 12); j++)
                        rs += (g[j] - ic - sl * (float)j) * (g[j] - ic - sl * (float)j);
                    rs /= nm;
                }
                if (!motor) {
                    ramp += fm_fabsf(sl * 12.0f);
                    res_min = fm_minf(res_min, fm_sqrtf(rs));
                    ends += 0.5f * (g[0] + g[12]) / (sy / 11.0f);
                    f0[hits] = g[0];
                    diff += hits && fm_fabsf(g[0] - f0[0]) > 0.02f;
                    hits++;
                } else {
                    float c = (float)(on[14] - on[13]) / ((float)SR * PS_CLACK);
                    even &= gmax - gmin <= 0.1f + 2.0f * (float)BLK / g0 && fm_fabsf(c - 1.0f) <= 0.04f + (float)BLK /
                                                                                                  (PS_CLACK * SR);
                }
                n = 0;
            }
        }
        if (!motor) {
            snprintf(name_buf, sizeof name_buf, "t_adv_throw_hand: the hand's throw: %d throws, the ramp %.2f (>= 0.15), "
                     "the residual %.3f (>= 0.03), middle gaps %.2f .. %.2f of the rate's, %d of 7 first gaps differ, the "
                     "end gaps %.2fx the middle's (>= 1.4)", hits, (double)(hits ? ramp / (float)hits : 0.0f),
                     (double)res_min, (double)gmin, (double)gmax, diff, (double)(hits ? ends / (float)hits : 0.0f));
            check(name_buf, hits == 8 && ramp / 8.0f >= 0.15f && res_min >= 0.03f && gmin >= 0.55f && gmax <= 1.45f &&
                            diff >= 3 && ends / 8.0f >= 1.4f);
            gmin = 9.0f;
            gmax = 0.0f;
        } else {
            snprintf(name_buf, sizeof name_buf, "t_adv_throw_hand: the motor winder: an even ratchet (gaps %.3f .. %.3f), "
                     "the clack 64 ms", (double)gmin, (double)gmax);
            check(name_buf, even && gmax > 0.0f && !nan_seen);
        }
    }
}
/* the winder's whirr (motor, page 2): in the consumer range at pitch 0, 180 .. 320 Hz over the knob (rising), none at 0;
 * it runs as long as the train (heard during the throw, 30 dB down 80 .. 200 ms after the clack: a bare voice, no cache) */
static void t_adv_motor_whirr(void)
{
    int ok = 1;
    float lo = 1e9f, hi = 0.0f, last = 0.0f, d0, d1;
    static float x[SR];
    pk_voice_t v;
    pk_patch_t p;
    for (int m = 0; m < 128; m++) {
        const int k[8] = {56, 64, 0, 64, m, 0, -1, -1};
        p = ps_patch(DM_ADVANCE, k, 127, 0, 120.0f);
        if (!m)
            ok &= p.motor_gain == 0.0f;
        else {
            ok &= p.motor_gain > 0.0f && p.motor_hz >= last;
            last = p.motor_hz;
            lo = fm_minf(lo, p.motor_hz);
            hi = fm_maxf(hi, p.motor_hz);
        }
    }
    {
        const int k[8] = {56, 64, 0, 64, 127, 0, -1, -1};
        p = ps_patch(DM_ADVANCE, k, 127, 0, 120.0f);
    }
    p.train.count = p.train.unit;
    memset(x, 0, sizeof x);
    pk_start(&v, &p, 120.0f, 3);
    for (int i = 0; i < SR; i += 32)
        pk_render(&v, 0, 120.0f, 0, x + i, 32);
    d0 = dbfs(rms_of(x + (int)(0.1f * SR), (int)(0.1f * SR)));
    d1 = dbfs(rms_of(x + (int)((14.0f / ps_adv_rate(64) + 0.08f) * SR), (int)(0.12f * SR)));   /* (a bare voice: its
                                                                                                * clack a period on) */
    snprintf(name_buf, sizeof name_buf, "t_adv_motor_whirr: the whirr %.0f .. %.0f Hz (180 .. 320), %.1f dBFS in the throw, "
             "%.1f 80 .. 200 ms after the clack", (double)lo, (double)hi, (double)d0, (double)d1);
    check(name_buf, ok && lo >= 179.0f && lo <= 185.0f && hi <= 321.0f && hi >= 310.0f && d0 > -45.0f && d1 < d0 - 30.0f);
}
/* held (gated): a crank train while held, two onsets a turn at the rate, no zip while held */
static void t_rew_held_runs(void)
{
    ps_run_t r;
    int b = 0;
    kit_default();
    ps_rew_key(PM_GATED, 49, 0, 64, 100, 0, 0);
    r = ps_run(3 * SR, 127, 0, -1, -1);
    for (int i = 0; i < r.n; i++)
        b += r.b[i];
    snprintf(name_buf, sizeof name_buf, "t_rew_held_runs: held 3 s at 1.6 turns a second: %d onsets (9 .. 11), %d core b, "
             "still sounding", r.n, b);
    check(name_buf, r.n >= 9 && r.n <= 11 && !b && r.quiet < 0 && r.on[0] == 0 && !nan_seen);
}
/* the rasp's length (ps P5 fix 1, findings 3 and 4): one held onset on a bare voice (no cache: the layers alone; release
 * 0, motor 0, pitch 0: the rasp alone), its time from its peak 5 ms frame to its last frame within 40 dB of it, seconds */
static float ps_rasp_s(int rate, int fric)
{
    static float x[2 * SR];
    const int k[8] = {rate, 0, fric, 0, 0, 0, 64, -1}, fr = (int)(0.005f * SR);
    pk_patch_t p = ps_patch(DM_REWIND, k, 127, 1, 120.0f);
    pk_voice_t v;
    float pk = 0.0f;
    int ipk = 0, last = 0;
    p.train.count = 1;
    memset(x, 0, sizeof x);
    pk_start(&v, &p, 120.0f, 5);
    for (int i = 0; i < 2 * SR; i += 32)
        pk_render(&v, 0, 120.0f, 1, x + i, 32);
    for (int f = 0; f + fr <= 2 * SR; f += fr) {
        float e = rms_of(x + f, fr);
        if (e > pk) {
            pk = e;
            ipk = f;
        }
    }
    for (int f = 0; f + fr <= 2 * SR; f += fr)
        if (rms_of(x + f, fr) >= pk * 0.01f)
            last = f;
    return pk > 0.0f ? (float)(last - ipk) / (float)SR : 0.0f;
}
/* the held crank winds (ps P5 fix 1, finding 4): variant A (1.6 turns a second, friction 80, release 100, wobble 30)
 * held 3 s has no 10 ms frame under -60 dBFS between its second onset and 3 s (the rasp tied to the gap, no dead air
 * between the strokes); the friction sets the rasp's length at 1.6 turns (friction 32's under 0.7x friction 127's) */
static void t_rew_held_wind(void)
{
    const int fr = (int)(0.01f * SR);
    int low = 0, nf = 0;
    float s32, s127;
    ps_run_t r;
    kit_default();
    ps_rew_key(PM_GATED, 49, 0, 80, 100, 0, 30);
    r = ps_run(3 * SR, 127, 0, -1, -1);
    for (int f = r.n > 1 ? r.on[1] : 3 * SR; f + fr <= 3 * SR; f += fr, nf++)
        low += dbfs(rms_of(ps_out + f, fr)) < -60.0f;
    s32 = ps_rasp_s(49, 32);
    s127 = ps_rasp_s(49, 127);
    snprintf(name_buf, sizeof name_buf, "t_rew_held_wind: variant A held: %d of %d frames under -60 dBFS (0); the rasp at "
             "1.6 turns %.0f ms at friction 32, %.0f at 127 (< 0.7x)", low, nf, (double)s32 * 1000.0, (double)s127 * 1000.0);
    check(name_buf, r.n >= 9 && nf > 200 && !low && s127 > 0.0f && s32 < 0.7f * s127 && !nan_seen);
}
/* the free rate: 0.7 .. 6 turns a second, two onsets a turn (wobble 0: every gap 1 / (2 turns), to a sample); the rasp's
 * length tied to the gap (ps P5 fix 1, finding 3): at rate 127 under 0.3x its length at rate 0 */
static void t_rew_rate(void)
{
    {
        const float s0 = ps_rasp_s(0, 64), s127 = ps_rasp_s(127, 64);
        snprintf(name_buf, sizeof name_buf, "t_rew_rate: the rasp %.0f ms at 0.7 turns, %.0f at 6 (< 0.3x)",
                 (double)s0 * 1000.0, (double)s127 * 1000.0);
        check(name_buf, s127 > 0.0f && s127 < 0.3f * s0);
    }
    static const int RATE[3] = {0, 49, 127};
    for (int c = 0; c < 3; c++) {
        const float want = (float)SR / (2.0f * ps_rew_turns(RATE[c]));
        int ok = 1;
        ps_run_t r;
        kit_default();
        ps_rew_key(PM_GATED, RATE[c], 0, 64, 100, 0, 0);
        r = ps_run(3 * SR, 127, 0, -1, -1);
        for (int i = 1; i < r.n; i++)
            ok &= fm_fabsf((float)(r.on[i] - r.on[i - 1]) - want) <= 1.0f;
        snprintf(name_buf, sizeof name_buf, "t_rew_rate: rate %d: %.2f turns a second, %d onsets %.0f samples apart", RATE[c],
                 (double)ps_rew_turns(RATE[c]), r.n, (double)want);
        check(name_buf, ok && r.n >= 4 && !nan_seen);
    }
}
/* synced: the sewing machine's divisions, 1/16 on the grid at 120 and 93 BPM */
static void t_rew_sync_1_16(void)
{
    static const float BPM[2] = {120.0f, 93.0f};
    for (int t = 0; t < 2; t++) {
        const float line = 60.0f / BPM[t] / 4.0f * SR;
        int on = 0;
        ps_run_t r;
        kit_default();
        ps_rew_key(PM_GATED, 40, 1, 64, 100, 0, 16);
        drumline_tempo(BPM[t]);
        r = ps_run(2 * SR, 127, 0, -1, -1);
        drumline_tempo(120.0f);
        for (int i = 0; i < r.n; i++)
            on += fm_fabsf((float)r.on[i] - (float)i * line) <= 1.0f;
        snprintf(name_buf, sizeof name_buf, "t_rew_sync_1_16: synced 1/16 at %.0f BPM: %d of %d onsets on the grid", (double)BPM[t],
                 on, r.n);
        check(name_buf, r.n >= 12 && on == r.n && !nan_seen);
    }
}
/* a sync change while held keeps the grid: 1/16 -> 1/8 at 0.55 s, every onset on the 1/16 grid, 1/8 apart after */
static void t_rew_sync_change_grid(void)
{
    const float line = 0.125f * SR;
    int on = 0, late = 0, after = 0;
    ps_run_t r;
    kit_default();
    ps_rew_key(PM_GATED, 40, 1, 64, 100, 0, 0);
    ps_at = (int)(0.55f * SR);
    ps_k = 0;
    ps_kv = 20;
    r = ps_run(2 * SR, 127, 0, -1, -1);
    for (int i = 0; i < r.n; i++) {
        float q = (float)r.on[i] / line;
        on += fm_fabsf(q - fm_floorf(q + 0.5f)) * line <= 1.0f;
        if (r.on[i] > (int)(0.7f * SR) && i) {
            after++;
            late += ps_abs(r.on[i] - r.on[i - 1] - (int)(2.0f * line + 0.5f)) <= 1;
        }
    }
    snprintf(name_buf, sizeof name_buf, "t_rew_sync_change_grid: 1/16 -> 1/8 held: %d of %d onsets on the 1/16 grid, %d of "
             "%d after it 1/8 apart", on, r.n, late, after);
    check(name_buf, on == r.n && after >= 4 && late == after && !nan_seen);
}
/* release > 0: let go, the zip (core b, ps zip) within 5 ms as the last onset (pk_release_last), heard at its level (the
 * 30 ms fade skipped: its peak over 60 ms at most 6 dB under the crank's before it, release 100), silent by 250 ms; free, at
 * the fastest rate, and synced; and (ps P5 fix 1, finding 4) the slowest at full friction (its held rasp the longest: the
 * release takes it to the tap's 120 ms). The release knob sets the zip's level (finding 3: friction 0, the zip alone; release
 * 30 against 127 the recipe's 20 log10(0.513 / 1.2) = -7.4 dB, +-2) */
static void t_rew_release_zip(void)
{
    static const struct { int rate, sync, fric; float at; } C[4] = {{49, 0, 64, 1.05f}, {127, 0, 64, 0.77f}, {40, 1, 64, 0.63f},
                                                                    {0, 0, 127, 1.5f}};
    float zl[2];
    for (int c = 0; c < 4; c++) {
        const int rel = (int)(C[c].at * SR);
        int nb = 0, after = 0, zip = -1, crank = 0;
        float pz, pc;
        ps_run_t r;
        kit_default();
        ps_rew_key(PM_GATED, C[c].rate, C[c].sync, C[c].fric, 100, 0, 16);
        r = ps_run(2 * SR, 127, 0, rel, -1);
        for (int i = 0; i < r.n; i++) {
            nb += r.b[i];
            if (r.on[i] >= rel) {
                after++;
                zip = r.on[i];
            } else
                crank = r.on[i];
        }
        pc = dbfs(peak_of(ps_out + crank, zip > crank && zip - crank < (int)(0.06f * SR) ? zip - crank : (int)(0.06f * SR)));
        pz = zip < 0 ? -180.0f : dbfs(peak_of(ps_out + zip, (int)(0.06f * SR)));
        snprintf(name_buf, sizeof name_buf, "t_rew_release_zip: %s: the zip %.2f ms after the release (<= 5), %d onset after "
                 "(1), %d core b, its peak %.1f dBFS (the crank's %.1f), silent at %.0f ms (<= 250)", c == 3 ? "0.7 turns, "
                 "friction 127" : c == 2 ? "synced 1/16" : c ? "6 turns" : "1.6 turns",
                 zip < 0 ? -1.0 : (double)(zip - rel) * 1000.0 / SR, after, nb, (double)pz, (double)pc,
                 r.quiet < 0 ? -1.0 : (double)(r.quiet - rel) * 1000.0 / SR);
        check(name_buf, after == 1 && nb == 1 && r.n > 1 && r.b[r.n - 1] && zip - rel <= (int)(0.005f * SR) + 1 &&
                        pz >= pc - 6.0f &&
                        r.quiet > rel && r.quiet - rel <= (int)(0.25f * SR) && !nan_seen);
    }
    for (int c = 0; c < 2; c++) {
        const int rel = (int)(1.05f * SR);
        int zip = -1;
        ps_run_t r;
        kit_default();
        ps_rew_key(PM_GATED, 49, 0, 0, c ? 127 : 30, 0, 0);
        r = ps_run(2 * SR, 127, 0, rel, -1);
        for (int i = 0; i < r.n; i++)
            if (r.on[i] >= rel && r.b[i])
                zip = r.on[i];
        zl[c] = zip < 0 ? -180.0f : dbfs(peak_of(ps_out + zip, (int)(0.06f * SR)));
    }
    {
        const float want = 20.0f * log10f((0.3f + 0.9f * 30.0f / 127.0f) / 1.2f);
        snprintf(name_buf, sizeof name_buf, "t_rew_release_zip: the zip at release 30 %.1f dBFS, at 127 %.1f: %.1f dB (%.1f +-2)",
                 (double)zl[0], (double)zl[1], (double)(zl[0] - zl[1]), (double)want);
        check(name_buf, zl[1] > -40.0f && fm_fabsf(zl[0] - zl[1] - want) <= 2.0f);
    }
}
/* release 0: today's 30 ms stop (the sewing machine's): no onset after the release, silent by 60 ms */
static void t_rew_release_none_30ms(void)
{
    const int rel = (int)(1.05f * SR);
    int after = 0;
    ps_run_t r;
    kit_default();
    ps_rew_key(PM_GATED, 49, 0, 64, 0, 0, 16);
    r = ps_run(2 * SR, 127, 0, rel, -1);
    for (int i = 0; i < r.n; i++)
        after += r.on[i] >= rel;
    snprintf(name_buf, sizeof name_buf, "t_rew_release_none_30ms: release 0: %d onsets after the release (0), silent at %.1f "
             "ms (<= 60)", after, r.quiet < 0 ? -1.0 : (double)(r.quiet - rel) * 1000.0 / SR);
    check(name_buf, !after && r.n >= 3 && r.quiet > rel && r.quiet - rel <= (int)(0.06f * SR) && !nan_seen);
}
/* a choke (the panic) and a kit change (a machine scene's kit landing: drumline_hold_keys, the song module; without it
 * the engine's other kit change, the track's engine, a choke) never zip: no onset after, silent within 20 ms */
static void ps_rew_choke_check(int kit)
{
    const int ch = (int)(1.05f * SR);
    int after = 0;
    ps_run_t r;
    kit_default();
    ps_rew_key(PM_GATED, 49, 0, 64, 127, 0, 16);
    ps_kit = kit;
    r = ps_run(2 * SR, 127, 0, -1, ch);
    ps_kit = 0;
    for (int i = 0; i < r.n; i++)
        after += r.on[i] >= ch;
    snprintf(name_buf, sizeof name_buf, "%s: %d onsets after (0), silent at %.1f ms (<= 20)", kit ? "t_rew_kitchange_no_zip: a "
             "kit change" : "t_rew_panic_no_zip: the panic", after, r.quiet < 0 ? -1.0 : (double)(r.quiet - ch) * 1000.0 / SR);
    check(name_buf, !after && r.n >= 3 && r.quiet > ch && r.quiet - ch <= (int)(0.02f * SR) && !nan_seen);
}
static void t_rew_panic_no_zip(void) { ps_rew_choke_check(0); }
static void t_rew_kitchange_no_zip(void) { ps_rew_choke_check(1); }
/* the unit rule (T10): a tap (one-shot), a short step and a generator's hit on a gated key, a generator's hit in loop
 * mode: one half-turn (one onset, the crank), no zip; also a tap whose knob is turned during its lag (pk_follow before
 * its onset: still no zip); and (ps P5 fix 1, finding 8) a gated key let go within its first half-turn (before its
 * second onset: at 60 ms; at 0.7 turns, at 0.5 s), a finger's tap on the variants' gated key */
static void t_rew_tap_halfturn_no_zip(void)
{
    static const struct { int mode, flags, lag, rate; float rel; const char *what; } C[8] = {
        {PM_GATED, 0, 0, 49, 0.0f, "a gated key let go at once (before its first onset)"},
        {PM_ONESHOT, 0, 0, 49, -1.0f, "a tap"}, {PM_GATED, DL_HIT_SHORT, 0, 49, -1.0f, "a short step"},
        {PM_GATED, DL_HIT_GEN, 0, 49, -1.0f, "a generator's hit"}, {PM_LOOP, DL_HIT_GEN, 0, 49, -1.0f, "a generator's hit, loop"},
        {PM_ONESHOT, 0, 127, 49, -1.0f, "a tap, its knob turned in the lag"},
        {PM_GATED, 0, 0, 49, 0.06f, "a gated key let go at 60 ms"}, {PM_GATED, 0, 0, 0, 0.5f, "a gated key, 0.7 turns, let go at 0.5 s"}};
    for (int c = 0; c < 8; c++) {
        ps_run_t r;
        kit_default();
        ps_rew_key(C[c].mode, C[c].rate, 0, 64, 127, 0, 16);
        par[TP_DRUM(1, DP_LAG)] = (uint8_t)C[c].lag;
        if (C[c].lag) {
            ps_at = 200;
            ps_k = 2;
            ps_kv = 30;
        }
        r = ps_run(2 * SR, 127, C[c].flags, C[c].rel < 0.0f ? -1 : (int)(C[c].rel * SR), -1);
        snprintf(name_buf, sizeof name_buf, "t_rew_tap_halfturn_no_zip: %s: %d onset (1), core %s, silent at %.2f s", C[c].what,
                 r.n, r.n && r.b[0] ? "b (the zip)" : "a", r.quiet < 0 ? -1.0 : (double)r.quiet / SR);
        check(name_buf, r.n == 1 && !r.b[0] && r.quiet > 0 &&
                        r.quiet < (int)((C[c].rel > 0.0f ? C[c].rel + 0.25f : 0.6f) * SR) && !nan_seen);
    }
}
/* the rewind is a drone (as the sewing machine): a held rewind outlives eight one-shots; nine held rewinds, the oldest
 * goes */
static void t_rew_steal_last(void)
{
    static const int ONE[8] = {0, 2, 4, 5, 6, 7, 8, 9};
    int i, ok = 1, ev;
    kit_default();
    ps_rew_key(PM_GATED, 127, 0, 64, 100, 0, 16);
    drumline_init(dl, par);
    drumline_hit(dl, 1, 127, 0, 0, 0);
    render();
    for (i = 0; i < 8; i++) {
        drumline_hit(dl, ONE[i], 127, 0, 0, 0);
        render();
    }
    ev = pkv_of(1).events;
    for (i = 0; i < BLOCKS(0.5f); i++)
        render();
    check("t_rew_steal_last: a held rewind outlives eight one-shots (still running)",
          (pkv_of(1).flags & PKV_TRAIN) && pkv_of(1).events >= ev + 4);
    kit_default();
    for (i = 0; i < 9; i++) {
        key_model(i, DM_REWIND);
        par[TP_DRUM(i, DP_MODE)] = PM_GATED;
    }
    drumline_init(dl, par);
    for (i = 0; i < 9; i++) {
        drumline_hit(dl, i, 127, 0, 0, 0);
        render();
    }
    for (i = 1; i < 9; i++)
        ok &= (pkv_of(i).flags & PKV_TRAIN) != 0;
    check("t_rew_steal_last: nine held rewinds: the oldest (key 0) goes, the other eight run",
          ok && (pkv_of(0).flags & PKV_END) && drumline_voices(dl) == NDVOICE);
}
/* held rewinds own NDSC - 2 caches at most: five held (their onsets due) and a sample one-shot, which sounds with its
 * core (a sample voice without a cache ends at once); two of the rewinds have a core */
static void t_rew_cache_cap(void)
{
    int i, b, nv, cores = 0;
    kit_default();
    for (i = 0; i < 5; i++) {
        key_model(i, DM_REWIND);
        par[TP_DRUM(i, DP_MODE)] = PM_GATED;
        par[TP_DRUM(i, DP_K1)] = 127;
    }
    key_model(5, DM_SAMPLE);
    par[TP_DRUM(5, DP_MODE)] = PM_ONESHOT;
    drumline_init(dl, par);
    for (i = 0; i < 5; i++)
        drumline_hit(dl, i, 127, 0, 0, 0);
    for (b = 0; b < BLOCKS(0.3f); b++)
        render();
    drumline_hit(dl, 5, 127, 0, 0, 0);
    for (b = 0; b < 4; b++)
        render();
    nv = drumline_voices(dl);
    for (i = 0; i < 5; i++)
        cores += (pkv_of(i).flags & PKV_CORE) != 0;
    snprintf(name_buf, sizeof name_buf, "t_rew_cache_cap: five held rewinds, a sample one-shot sounds (%d voices: 6), %d "
             "rewinds with a core (<= 2)", nv, cores);
    check(name_buf, nv == 6 && cores <= 2 && !nan_seen);
}
/* the motor rewind (motor, page 2): its whirr spinning up x 1.17 over ~2 s (mglide), the band it sweeps up the knob
 * 203 Hz .. 1.08 kHz, centred on ~0.85 kHz at the spec's motor 85 (0.79 -> 0.93 kHz), its level rising from 0 (a bare
 * voice: no cache, friction 0) */
static void t_rew_motor_spinup(void)
{
    static float x[3 * SR];
    pk_voice_t v;
    pk_patch_t p;
    float z0, z1, l0, l1, h1, h127, h85;
    {
        const int k1[8] = {49, 0, 0, 100, 1, 0, 64, -1}, k127[8] = {49, 0, 0, 100, 127, 0, 64, -1};
        h1 = ps_patch(DM_REWIND, k1, 127, 1, 120.0f).motor_hz0;
        h127 = ps_patch(DM_REWIND, k127, 127, 1, 120.0f).motor_hz0;
    }
    {
        const int k[8] = {49, 0, 0, 100, 85, 0, 64, -1};
        p = ps_patch(DM_REWIND, k, 127, 1, 120.0f);
    }
    h85 = p.motor_hz0;
    memset(x, 0, sizeof x);
    pk_start(&v, &p, 120.0f, 5);
    for (int i = 0; i < 3 * SR; i += 32)
        pk_render(&v, 0, 120.0f, 1, x + i, 32);
    memcpy(ps_out, x, sizeof x);
    z0 = ps_zcr(0.05f, 0.25f) * 0.5f;
    z1 = ps_zcr(2.6f, 2.9f) * 0.5f;
    l0 = dbfs(rms_of(x, (int)(0.005f * SR)));
    l1 = dbfs(rms_of(x + SR, (int)(0.1f * SR)));
    snprintf(name_buf, sizeof name_buf, "t_rew_motor_spinup: motor 1 / 85 / 127: %.0f / %.0f / %.0f Hz; at 85 %.0f Hz -> %.0f "
             "Hz (x %.2f, 1.17), level %.1f -> %.1f dBFS", (double)h1, (double)h85, (double)h127, (double)z0, (double)z1,
             (double)(z1 / z0), (double)l0, (double)l1);
    /* (ps P5 fix 1, finding 6) the spin-up centred on the ruled ~0.85 kHz: motor 85 from 775 .. 810 Hz to 905 .. 940 (adcbicycle
     * 14117: 775-800 -> 905-925), the band swept over the knob covering 220 Hz .. 1 kHz (motor 1's start at most 220, motor
     * 127's end at least 1 kHz), and no start above 1 kHz */
    check(name_buf, h1 >= 195.0f && h1 <= 220.0f && h127 <= 1000.0f && 1.17f * h127 >= 1000.0f && h85 >= 775.0f &&
                    h85 <= 810.0f && 1.17f * h85 >= 905.0f && 1.17f * h85 <= 940.0f &&
                    fm_fabsf(z0 / h85 - 1.0f) < 0.06f && fm_fabsf(z1 / (1.17f * h85) - 1.0f) < 0.04f && l1 > -40.0f &&
                    l0 < l1 - 6.0f && p.motor_hz > 1.16f * p.motor_hz0 && p.motor_hz < 1.18f * p.motor_hz0 &&
                    p.mglide_s > 0.0f);
}
/* (I6) a knob turned while held follows (pk_update): the rewind's rate (1.6 -> 3.4 turns at 1 s: the gaps after it the
 * new rate's), its friction (0 -> 127: the rasp heard, louder); the hit's vel kept (vel 40: the wobble turned, its
 * brightness the same, not vel 100's). The advance's rate turned mid-throw (15 -> 80 a second: the gaps after it the
 * new rate's), its spring turned in the clack's gap (the clack still 64 ms after the last click) */
static void t_photo_follow5(void)
{
    ps_run_t r;
    int ok = 0, n = 0;
    float c0, c1, cv;
    const float want = (float)SR / (2.0f * ps_rew_turns(100));
    for (int c = 0; c < 2; c++) {   /* (ps P5 fix 1, finding 1: I5/I6) a knob turned on a held rewind (friction, the rate)
                                     * keeps its zip: turned at 0.5 s, let go at 1.05 s, one onset after, core b, in 5 ms */
        const int rel = (int)(1.05f * SR);
        int after = 0, zip = -1;
        kit_default();
        ps_rew_key(PM_GATED, 49, 0, 64, 127, 0, 0);
        ps_at = SR / 2;
        ps_k = c ? 0 : 2;
        ps_kv = c ? 70 : 30;
        r = ps_run(2 * SR, 127, 0, rel, -1);
        for (int i = 0; i < r.n; i++)
            if (r.on[i] >= rel) {
                after++;
                zip = r.b[i] ? r.on[i] : -1;
            }
        snprintf(name_buf, sizeof name_buf, "t_photo_follow: the rewind's %s turned while held: %d onset after the release "
                 "(1), the zip %.2f ms after it (<= 5)", c ? "rate" : "friction", after,
                 zip < 0 ? -1.0 : (double)(zip - rel) * 1000.0 / SR);
        check(name_buf, after == 1 && zip >= rel && zip - rel <= (int)(0.005f * SR) + 1 && !nan_seen);
    }
    kit_default();
    ps_rew_key(PM_GATED, 49, 0, 64, 100, 0, 0);
    ps_at = SR;
    ps_k = 0;
    ps_kv = 100;
    r = ps_run(2 * SR, 127, 0, -1, -1);
    for (int i = 1; i < r.n; i++)
        if (r.on[i - 1] > (int)(1.05f * SR)) {
            n++;
            ok += fm_fabsf((float)(r.on[i] - r.on[i - 1]) - want) <= 1.0f;
        }
    snprintf(name_buf, sizeof name_buf, "t_photo_follow: the rewind's rate turned 1.6 -> %.1f turns at 1 s: %d of %d gaps after "
             "it the new rate's", (double)ps_rew_turns(100), ok, n);
    check(name_buf, n >= 4 && ok == n && !nan_seen);
    {   /* (the friction's part: the run turned less the run unturned, the same draw: nothing before the turn) */
        static float a[2 * SR];
        kit_default();
        ps_rew_key(PM_GATED, 49, 0, 0, 100, 0, 0);
        ps_run(2 * SR, 127, 0, -1, -1);
        memcpy(a, ps_out, sizeof a);
        kit_default();
        ps_rew_key(PM_GATED, 49, 0, 0, 100, 0, 0);
        ps_at = SR;
        ps_k = 2;
        ps_kv = 127;
        ps_run(2 * SR, 127, 0, -1, -1);
        for (int i = 0; i < 2 * SR; i++)
            ps_out[i] -= a[i];
        c0 = ps_rms_db(0.0f, 1.0f);
        c1 = ps_rms_db(1.05f, 1.95f);
        snprintf(name_buf, sizeof name_buf, "t_photo_follow: the rewind's friction turned 0 -> 127 at 1 s: its part %.1f dBFS "
                 "before, %.1f after (the rasp heard)", (double)c0, (double)c1);
        check(name_buf, c0 < -150.0f && c1 > -45.0f);
    }
    for (int v = 0; v < 2; v++) {   /* (friction 0: the crank's velocity alone, its rasp none; fix 1's long rasp, no
                                     * velocity of its own, would mask it) */
        float *c = v ? &cv : &c0;
        kit_default();
        ps_rew_key(PM_GATED, 49, 0, 0, 100, 0, 16);
        ps_run(SR, v ? 127 : 40, 0, -1, -1);
        memcpy(pbuf, ps_out + SR / 2, sizeof(float) * (size_t)(SR / 4));
        *c = centroid(SR / 4);
    }
    kit_default();
    ps_rew_key(PM_GATED, 49, 0, 0, 100, 0, 16);
    ps_at = SR / 4;
    ps_k = 5;
    ps_kv = 0;
    ps_run(SR, 40, 0, -1, -1);
    memcpy(pbuf, ps_out + SR / 2, sizeof(float) * (size_t)(SR / 4));
    c1 = centroid(SR / 4);
    snprintf(name_buf, sizeof name_buf, "t_photo_follow: the rewind at vel 40, the wobble turned: centroid %.0f -> %.0f Hz "
             "(vel 127: %.0f)", (double)c0, (double)c1, (double)cv);
    check(name_buf, fm_fabsf(c1 / c0 - 1.0f) < 0.1f && cv > c0 * 1.15f);
    {
        const float g = (float)SR / ps_adv_rate(127);
        int on = 0, nn = 0;
        kit_default();
        ps_adv_key(PM_ONESHOT, 127, 0, 80, 0, 0);
        ps_at = SR / 2;
        ps_k = 1;
        ps_kv = 127;
        r = ps_run(2 * SR, 127, 0, -1, -1);
        for (int i = 1; i + 2 < r.n; i++)             /* (the middle gaps: not the last click's, long, fix 1) */
            if (r.on[i - 1] > SR / 2 + (int)(0.07f * SR)) {
                nn++;
                on += fm_fabsf((float)(r.on[i] - r.on[i - 1]) / g - 1.0f) <= 0.45f;
            }
        snprintf(name_buf, sizeof name_buf, "t_photo_follow: the advance's rate turned 15 -> 80 a second mid-throw: %d of %d "
                 "gaps after it the new rate's, %d onsets (25)", on, nn, r.n);
        check(name_buf, r.n == 25 && nn >= 5 && on == nn && r.b[24]);
    }
    {
        int last;
        kit_default();
        ps_adv_key(PM_ONESHOT, 56, 64, 0, 0, 0);
        r = ps_run(SR, 127, 0, -1, -1);
        last = r.n == 15 ? r.on[13] : 0;
        kit_default();
        ps_adv_key(PM_ONESHOT, 56, 64, 0, 0, 0);
        ps_at = last + (int)(0.03f * SR);
        ps_k = 2;
        ps_kv = 127;
        r = ps_run(SR, 127, 0, -1, -1);
        snprintf(name_buf, sizeof name_buf, "t_photo_follow: the advance's spring turned in the clack's gap: the clack %d samples "
                 "after the last click (%d)", r.n == 15 ? r.on[14] - r.on[13] : -1, (int)(PS_CLACK * SR + 0.5f));
        check(name_buf, last > 0 && r.n == 15 && ps_abs(r.on[14] - r.on[13] - (int)(PS_CLACK * SR + 0.5f)) <= 1 && r.b[14]);
    }
}
/* (I7) swing is never set on a motor train (a swung train's ta shares the motor's bytes, P2r): the advance's and the
 * rewind's patches at every corner of their knobs, held or not, have no swing; with a motor they have one */
static void t_photo_no_swing_motor(void)
{
    int bad_n = 0, motors = 0;
    for (int m = DM_ADVANCE; m <= DM_REWIND; m++)
        for (int c = 0; c < 256; c++)
            for (int h = 0; h < 2; h++) {
                int k[8];
                pk_patch_t p;
                for (int i = 0; i < 8; i++)
                    k[i] = (c >> i & 1) ? 127 : 0;
                p = ps_patch(m, k, 127, h, 120.0f);
                bad_n += p.swing != 0.0f;
                motors += p.motor_gain > 0.0f;
            }
    snprintf(name_buf, sizeof name_buf, "t_photo_no_swing_motor: (I7) no swing in an advance or a rewind patch (%d with one), "
             "%d with a motor", bad_n, motors);
    check(name_buf, !bad_n && motors > 0);
}
/* every photo model, every knob at both ends (the eight: 256 corners), the random at 127, held then let go: finite, at
 * most 0 dBFS */
static void t_photo_bounded(void)
{
    int fin = 1;
    float pk = 0.0f;
    for (int m = DM_SHUTTER; m <= DM_REWIND; m++)
        for (int c = 0; c < 256; c++) {
            kit_default();
            key_model(1, m);
            par[TP_DRUM(1, DP_MODE)] = PM_GATED;
            par[TP_DRUM(1, DP_RANDOM)] = 127;
            for (int i = 0; i < 8; i++)
                par[knob_par(1, i)] = (uint8_t)((c >> i & 1) ? 127 : 0);
            drumline_init(dl, par);
            drumline_hit(dl, 1, 127, 0, 0, 0);
            for (int b = 0; b < BLOCKS(0.6f); b++) {
                if (b == BLOCKS(0.3f))
                    drumline_release(dl, 1);
                render();
                pk = fm_maxf(pk, blk_peak());
                for (int i = 0; i < BLK; i++)
                    fin &= L[i] == L[i] && fm_fabsf(L[i]) < 1e6f;
            }
        }
    snprintf(name_buf, sizeof name_buf, "t_photo_bounded: the four models, every knob at both ends, random 127: finite, peak "
             "%.2f dBFS (<= 0)", (double)dbfs(pk));
    check(name_buf, fin && pk <= 1.0f && pk > 0.0f && !nan_seen);
    kit_default();
}
/* the cost a sample a sounding voice (instructions: instr_hw; the brief's gates: the shutter ~200, the flash ~170), 2000
 * 256-blocks of eight keys: held shutter bursts at their dearest (10 fps, 1/1000, the mirror full: the most onsets),
 * flashes whining (whine 127, a 3 s recharge, hit again every 2.9 s), against eight sample hits (the longest factory
 * sample, re-hit: four sound); ps P5: advances at their dearest (24 clicks at 80 a second, the spring and the winder
 * full, hit again every 0.46 s) and held rewinds (6 turns a second, the friction, the release and the motor full).
 * eng_bench.sh photo */
static double ps_cost(int what, double *ns_voice)
{
    static float l[256], r[256], a[256], b2[256];
    static const int KS[5][8] = {{0, 127, 127, 64, 127, 0, -1, -1}, {127, 127, 64, 0, 64, 0, -1, -1}, {0},
                                 {127, 127, 127, 64, 127, 0, -1, -1}, {127, 0, 127, 127, 127, 16, 64, -1}};
    static const uint8_t MODEL[5] = {DM_SHUTTER, DM_FLASH, 0, DM_ADVANCE, DM_REWIND};
    static const uint8_t MODE[5] = {PM_GATED, PM_ONESHOT, 0, PM_ONESHOT, PM_GATED};
    uint64_t i0, ti = 0, t0, t = 0;
    long nv = 0;
    int s, blk, longest = 0;
    for (s = 1; s < smp_factory(); s++)
        if (smp_get(s) && !smp_hidden(s) && smp_get(s)->n > smp_get(longest)->n)
            longest = s;
    kit_default();
    for (s = 0; s < 8; s++) {
        if (what == 2) {
            key_model(s, DM_SAMPLE);
            par[TP_DRUM(s, DP_K1)] = (uint8_t)longest;
            continue;
        }
        key_model(s, MODEL[what]);
        par[TP_DRUM(s, DP_MODE)] = MODE[what];
        par[TP_DRUM(s, DP_RANDOM)] = 0;
        for (int i = 0; i < 8; i++)
            if (KS[what][i] >= 0)
                par[knob_par(s, i)] = (uint8_t)KS[what][i];
    }
    drumline_tempo(120.0f);
    drumline_init(dl, par);
    for (s = 0; s < 8; s++)
        drumline_hit(dl, s, 127, 0, 0, 0);
    for (blk = 0; blk < 2000; blk++) {
        memset(l, 0, sizeof l);
        i0 = instr_hw();
        t0 = ns_now();
        drumline_render(dl, l, r, a, b2, 256);
        t += ns_now() - t0;
        ti += instr_hw() - i0;
        nv += drumline_voices(dl);
        if ((what == 2 && blk % 8 == 7) || (what == 1 && blk % 500 == 499) || (what == 3 && blk % 80 == 79))
            for (s = 0; s < 8; s++)
                drumline_hit(dl, s, 127, 0, 0, 0);
    }
    *ns_voice = nv ? (double)t / (double)nv / 256.0 : 0.0;
    return nv ? (double)ti / (double)nv / 256.0 : 0.0;
}
static void ps_block_cost(void);
static void t_photo_cost(void)
{
    static const char *const WHAT[5] = {"8 held shutter bursts, the dearest", "8 flashes whining", "8 sample hits",
                                        "8 advances, the dearest", "8 held rewinds, the dearest"};
    double ins[5], ns[5];
    const int hw = instr_hw_ok();
    for (int w = 0; w < 5; w++) {
        ins[w] = 1e18;
        for (int i = 0; i < 3; i++) {                 /* (the lowest of three) */
            double n, c = ps_cost(w, &n);
            if (c < ins[w]) {
                ins[w] = c;
                ns[w] = n;
            }
        }
        printf("  cost a sample a sounding voice: %-36s %6.1f instructions, %5.1f host ns\n", WHAT[w], ins[w], ns[w]);
    }
    snprintf(name_buf, sizeof name_buf, "t_photo_cost: the shutter %.0f (~200), the flash %.0f (~170) instructions a sample "
             "a voice (%.2fx, %.2fx a sample voice)%s", ins[0], ins[1], ins[0] / ins[2], ins[1] / ins[2],
             hw ? "" : " (no instruction counter: not gated)");
    check(name_buf, !hw || (ins[0] <= 200.0 && ins[1] <= 170.0));
    snprintf(name_buf, sizeof name_buf, "t_photo_cost: the rewind %.0f (%.2fx a sample voice: <= 2.2x), the advance %.0f "
             "(%.2fx: reported; <= 2.6x, a guard) instructions a sample a voice%s", ins[4], ins[4] / ins[2], ins[3],
             ins[3] / ins[2], hw ? "" : " (no instruction counter: not gated)");
    check(name_buf, !hw || (ins[4] <= 2.2 * ins[2] && ins[3] <= 2.6 * ins[2]));
    ps_block_cost();                                  /* (ps P10: the whole block, below) */
    kit_default();
}
/* ---- ps P7: the listening variants' levels by role (the ps spec section 5; tools/packs.py VARIANTS["photo"] and
 * LEVEL_ROLE_DB, as a table: build/gen/photo_variants.h, tests/host/drumline_test.sh). The measure is tools/render_photo.c
 * levels' to the sample (its kit, its key, its 64-sample blocks): each variant alone on key 6 at velocity 127, against
 * the default kit's kick at 127 (its loudest 50 ms in 0.5 s, rms of both channels): a hit's loudest 50 ms in its first
 * second (the flash's in 0.2 s: the pop; a gated key let go at 50 ms), the held rewind's rms from 0.6 to 3.4 s. Each within
 * 2 dB of its role, or under it with its peak within 0.6 dB of full scale (peak-limited: a click whose 50 ms level cannot
 * reach the role before its peak reaches 0 dBFS); none over 0 dBFS. (ps P7 fix 1) A peak-limited variant at most
 * PD_LIM_FLOOR under its role (the branch had no floor; whether it stays is the controller's ruling, LISTEN.md asks the
 * owner); the xenon's whine (0.6 .. 1.1 s rms) PD_WHINE_DB +-3 dB against its pop (the spec section 5: ~20 dB
 * under; 148267 measured -22.9) ---- */
#include "photo_variants.h"
#define PD_LIM_FLOOR -9.0
#define PD_WHINE_DB -20.0
#define PD_N (SR * 4)
static float pd_l[PD_N], pd_r[PD_N];
static void pd_kit(void)                              /* (render_photo.c's kit_default) */
{
    memset(par, 0, sizeof par);
    for (int s = 0; s < DL_NSOUND; s++)
        for (int k = 0; k < DP_N; k++)
            par[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
    par[TP_R] = 64;
}
/* key hit at 0 at vel, let go at sample rel (-1: never), n samples (a multiple of 64) into pd_l/pd_r */
static void pd_play(int key, int vel, int rel, int n)
{
    float l[64], r[64], a[64], b[64];
    drumline_init(dl, par);
    drumline_tempo(120.0f);
    for (int t = 0; t < n; t += 64) {
        if (!t)
            drumline_hit(dl, key, vel, 0, 0, 0);
        if (rel >= t && rel < t + 64)
            drumline_release(dl, key);
        memset(l, 0, sizeof l); memset(r, 0, sizeof r); memset(a, 0, sizeof a); memset(b, 0, sizeof b);
        drumline_render(dl, l, r, a, b, 64);
        memcpy(pd_l + t, l, sizeof l);
        memcpy(pd_r + t, r, sizeof r);
    }
}
static double pd_rms(double from, double to)
{
    long a = (long)(from * SR), b = (long)(to * SR);
    double s = 0.0;
    for (long i = a; i < b; i++)
        s += (double)pd_l[i] * (double)pd_l[i] + (double)pd_r[i] * (double)pd_r[i];
    return b > a ? sqrt(s / (double)(b - a)) : 0.0;
}
static double pd_loud50(double to)
{
    double best = 0.0;
    for (double t = 0.0; t + 0.05 <= to; t += 0.01) {
        double v = pd_rms(t, t + 0.05);
        best = v > best ? v : best;
    }
    return best;
}
static double pd_db(double x) { return 20.0 * log10(x + 1e-9); }
static void t_photo_defaults(void)
{
    double ref;
    pd_kit();
    pd_play(0, 127, -1, SR / 64 * 64);
    ref = pd_loud50(0.5);
    for (int i = 0; i < PS_NVAR; i++) {
        const int held = !strcmp(PS_VAR[i].sound, "rewind"), flash = !strcmp(PS_VAR[i].sound, "flash"), s = 5;
        const int n = (int)((held ? 4.0 : 1.5) * SR) / 64 * 64;
        double l, pk = 0.0, off;
        int ok;
        pd_kit();
        par[TP_DRUM(s, DP_MODEL)] = (uint8_t)PS_VAR[i].model;
        for (int k = 0; k < 4; k++) {
            par[TP_DRUM(s, DP_K1 + k)] = (uint8_t)PS_VAR[i].k[k];
            par[TP_DRUMX(s, k)] = (uint8_t)PS_VAR[i].k[4 + k];
        }
        par[TP_DRUM(s, DP_VOLUME)] = (uint8_t)PS_VAR[i].vol;
        par[TP_DRUM(s, DP_PAN)] = (uint8_t)PS_VAR[i].pan;
        par[TP_DRUM(s, DP_MODE)] = (uint8_t)PS_VAR[i].mode;
        par[TP_DRUM(s, DP_DECAY)] = (uint8_t)PS_VAR[i].decay;
        par[TP_DRUM(s, DP_FTYPE)] = (uint8_t)PS_VAR[i].ftype;
        par[TP_DRUM(s, DP_CUT)] = (uint8_t)PS_VAR[i].cut;
        par[TP_DRUM(s, DP_SEND1)] = par[TP_DRUM(s, DP_SEND2)] = 0;
        pd_play(s, 127, held ? (int)(3.6 * SR + 0.5) : PS_VAR[i].mode == PM_GATED ? (int)(0.05 * SR + 0.5) : -1, n);
        for (int j = 0; j < n; j++) {
            pk = fabs((double)pd_l[j]) > pk ? fabs((double)pd_l[j]) : pk;
            pk = fabs((double)pd_r[j]) > pk ? fabs((double)pd_r[j]) : pk;
            if (pd_l[j] != pd_l[j] || pd_r[j] != pd_r[j])
                nan_seen = 1;
        }
        l = held ? pd_rms(0.6, 3.4) : pd_loud50(flash ? 0.2 : 1.0);
        off = pd_db(l) - pd_db(ref) - (double)PS_VAR[i].role_db;
        ok = pd_db(pk) <= 0.0 && (fabs(off) <= 2.0 || (off < -2.0 && off >= PD_LIM_FLOOR && pd_db(pk) > -0.6)) &&
             !nan_seen;
        snprintf(name_buf, sizeof name_buf, "t_photo_defaults: %s %s (volume %d): %+.1f dB against the kick, its role %+.1f "
                 "(%+.1f), peak %.1f dBFS%s", PS_VAR[i].sound, PS_VAR[i].variant, PS_VAR[i].vol, pd_db(l) - pd_db(ref),
                 (double)PS_VAR[i].role_db, off, pd_db(pk), off < -2.0 && pd_db(pk) > -0.6 ? ": peak-limited" : "");
        check(name_buf, ok);
        if (flash && PS_VAR[i].k[0]) {                /* (the spec's "whine ~20 dB under the pop", ps P7 fix 1) */
            const double w = pd_db(pd_rms(0.6, 1.1)) - pd_db(l);
            snprintf(name_buf, sizeof name_buf, "t_photo_defaults: %s %s's whine (0.6 .. 1.1 s rms) %+.1f dB against its "
                     "pop (%+.0f +-3)", PS_VAR[i].sound, PS_VAR[i].variant, w, PD_WHINE_DB);
            check(name_buf, fabs(w - PD_WHINE_DB) <= 3.0);
        }
    }
    kit_default();
}
/* ---- ps P9: the factory kit "PhotoSynthesis" (tools/gen_kits.py names it PhotoSynth: 11 characters at most), its
 * keys 1..8 the owner's checkpoint-3 variants (tools/packs.py VARIANTS["photo"]), 9..11 the kick at volume 0 ---- */
#if !(MOD_FIBER && FIBER_LIVE)
#include "kits_photo.h"                               /* (drumline_test.sh: tools/gen_kits.py, PhotoSynthesis alone and live;
                                                       * with Fiber Art live too, kits_fiber.h above has both kits) */
#endif
/* the kit on par, as app/ui.c kit_factory lays it (over the neutral envelope); 0: no such kit */
static int photo_kit(void)
{
    int k, key, j;
    kit_default();
    for (k = 0; k < NGKITS && strcmp(GKIT_NAME[k], "PhotoSynth"); k++)
        ;
    if (k == NGKITS)
        return 0;
    for (key = 0; key < DL_NSOUND; key++) {
        const uint8_t *g = GKIT[k][key];
        par[TP_DRUM(key, DP_MODEL)] = g[0];
        for (j = 0; j < 4; j++) {
            par[TP_DRUM(key, DP_K1 + j)] = g[1 + j];
            par[TP_DRUMX(key, j)] = g[5 + j];
        }
        par[TP_DRUM(key, DP_VOLUME)] = g[9];
        par[TP_DRUM(key, DP_PAN)] = g[10];
        par[TP_DRUM(key, DP_MODE)] = g[11];
        par[TP_DRUM(key, DP_DECAY)] = g[12];
    }
#if NGKIT_FILT
    for (j = 0; j < NGKIT_FILT; j++)
        if (GKIT_FILT[j][0] == k)
            return -1;                                /* (no PhotoSynthesis key has a filter of its own) */
#endif
    return 1;
}
/* keys 1..8 each sound alone, as a short step plays them (a tap: one exposure, one pop, one throw, one half-turn) and
 * end; keys 9..11 render exact zeros on every output, the sends too (volume_lin(0) is 0) */
static void t_photo_kit_keys(void)
{
    int key, b, i, sound = 1, ends = 1, models = 1, zero = 1, k = photo_kit();
    if (k != 1) {
        check(k ? "t_photo_kit_keys: no key of the kit \"PhotoSynthesis\" has a filter" :
                  "t_photo_kit_keys: the kit \"PhotoSynthesis\" (PhotoSynth) in the factory kits (live)", 0);
        kit_default();
        return;
    }
    for (key = 0; key < 8; key++) {
        hit_t h = one_hit(key, 127, 0, DL_HIT_SHORT, 0, 0);
        models &= par[TP_DRUM(key, DP_MODEL)] == DM_SHUTTER + key / 2;
        sound &= h.peak > 0.01f && !nan_seen;
        ends &= h.tend > 0.0f && h.tend < 4.0f;
    }
    for (key = 8; key < DL_NSOUND; key++) {
        drumline_init(dl, par);
        drumline_hit(dl, key, 127, 0, 0, 0);
        for (b = 0; b < SR / 4 / BLK; b++) {
            render();
            for (i = 0; i < BLK; i++)
                zero &= L[i] == 0.0f && R[i] == 0.0f && S1[i] == 0.0f && S2[i] == 0.0f;
        }
        zero &= par[TP_DRUM(key, DP_MODEL)] == DM_KICK && par[TP_DRUM(key, DP_VOLUME)] == 0;
    }
    check("t_photo_kit_keys: keys 1..8 the shutter, flash, advance and rewind, two each", models);
    check("t_photo_kit_keys: each of keys 1..8 sounds alone (peak over -40 dBFS, a short step, vel 127)", sound);
    check("t_photo_kit_keys: each of keys 1..8 ends within 4 s (a short step: one unit)", ends);
    check("t_photo_kit_keys: keys 9..11 (the kick, volume 0) render exact zeros (outputs and sends)", zero);
    kit_default();
}
/* (PS-SH3: only the first shutter retriggered, the second played once; both retrigger now, so that both can be held as
 * long sounds) the kit
 * PhotoSynth's two shutters, keys 1 and 2 as the kit lays them, each: gated; held 2 s, a burst (10 onsets or more); a new
 * hit at 0.7 s restarts it (an open at it); at 1 s held 4 s, still opening and closing after 3 s (a long sound); on B
 * held 3 s, open until the release (one exposure, the close at the release) */
static void t_photo_kit_shutters_retrigger(void)
{
    for (int key = 0; key < 2; key++) {
        const int at = (int)(0.7f * SR), rel = 3 * SR;
        int gated, burst, rehit = 0, longs, bulb, k = photo_kit();
        ps_run_t r;
        if (k != 1) {
            check("t_photo_kit_shutters_retrigger: the kit \"PhotoSynthesis\" (PhotoSynth) in the factory kits", 0);
            kit_default();
            return;
        }
        gated = par[TP_DRUM(key, DP_MODE)] == PM_GATED && par[TP_DRUM(key, DP_MODEL)] == DM_SHUTTER;
        ps_ix = key;
        ps_blk = 8;
        r = ps_run(2 * SR, 100, 0, -1, -1);
        burst = r.n;
        photo_kit();
        ps_ix = key;
        ps_blk = 8;
        ps_rehit = at;
        r = ps_run(SR, 100, 0, -1, -1);
        for (int i = 1; i < r.n; i++)
            rehit |= !r.b[i] && ps_abs(r.on[i] - at) < 8;
        photo_kit();
        par[TP_DRUM(key, DP_K1)] = (uint8_t)ps_speed(10);
        ps_ix = key;
        ps_blk = 8;
        r = ps_run(4 * SR, 100, 0, -1, -1);
        longs = r.n >= 4 && r.on[r.n - 1] > 3 * SR;
        photo_kit();
        par[TP_DRUM(key, DP_K1)] = 127;
        ps_ix = key;
        ps_blk = 8;
        r = ps_run(4 * SR, 100, 0, rel, -1);
        bulb = r.n == 2 && r.b[1] && r.on[1] >= rel - 8 && r.on[1] <= rel + (int)(0.005f * SR) + 8;
        snprintf(name_buf, sizeof name_buf, "t_photo_kit_shutters_retrigger: key %d (%s): %s; held 2 s %d onsets (>= 10); "
                 "hit again at 0.7 s %s; 1 s held 4 s %s; B held 3 s %s", key + 1, key ? "rangefinder" : "SLR",
                 gated ? "gated" : "NOT gated", burst, rehit ? "restarts" : "NO restart", longs ? "still going after 3 s" :
                 "ENDS before 3 s", bulb ? "open until the release" : "NOT held open");
        check(name_buf, gated && burst >= 10 && rehit && longs && bulb && !nan_seen);
    }
    kit_default();
}
/* ---- ps P10 (plan Task 10): the budget under stress. Two kit tracks at 300 BPM for 64 bars: track 1 the kit
 * PhotoSynth with keys 1 and 2 held across four steps (the shutter's motor-drive burst; key 2 on B, gated: a bulb held
 * open) and keys 7, 8 too (the rewinds), keys 3..6 (the flashes, the advances) and the silent 9..11 hit on every step;
 * track 2 the default kit, every key every step, keys 9 and 10 on the sample model (the bank's kick and snare: their
 * caches busy too). Bars 1..32 held; 33..48 every hit a generator's (one unit each); a panic at bar 49; 49..64 the
 * burst and the rewinds synced at 1/16; then stop. Measured: each kit's voices, peak, finiteness; the held rewinds
 * (drones) alive at each window's end and 3..5 turns a synced beat; the held burst and bulb reported (not drones: at this
 * density the 8-voice limit takes them, the oldest first); each generator's hit within its unit (a lone short step's onsets); the
 * panic's silence; stop; each pack hit's cache (a core, its layers alone, stolen, silent) here and at a playing
 * density ---- */
#define PSS_BARS 64
#define PSS_HELD(s) ((s) == 0 || (s) == 1 || (s) == 6 || (s) == 7)
static uint8_t pss_par2[NTP];
static uint8_t pss_dbuf2[DRUMLINE_BYTES] __attribute__((aligned(8)));
static drumline_t *pss_dl2 = (drumline_t *)pss_dbuf2;
/* the stress's kits: par the kit PhotoSynth, key 2 (the shutter B) a held bulb; pss_par2 the default kit, keys 9, 10
 * the sample model; 0: no kit PhotoSynth */
static int pss_kits(void)
{
    int s;
    kit_default();
    for (s = 8; s < 10; s++) {
        key_model(s, DM_SAMPLE);
        par[TP_DRUM(s, DP_K1)] = (uint8_t)(s - 8);    /* (the factory kick, snare: bank rows 0, 1) */
    }
    memcpy(pss_par2, par, sizeof pss_par2);
    if (photo_kit() != 1)
        return 0;
    par[TP_DRUM(1, DP_K1)] = 127;                     /* (speed B: the bulb, open while held) */
    par[TP_DRUM(1, DP_MODE)] = PM_GATED;
    return 1;
}
/* bar 49's turn: the burst on a 1/16 grid (drive 40, sync 1 at speed 1/60, as t_shut_burst_sync_1_16), the rewinds at
 * 1/16 (rate 40, sync 1, as t_rew_sync_1_16), the knobs followed */
static void pss_sync_on(drumline_t *d)
{
    static const int P[6][2] = {{0, 0}, {0, 1}, {6, 0}, {6, 1}, {7, 0}, {7, 1}};
    par[TP_DRUM(0, DP_K1)] = (uint8_t)ps_speed(4);
    par[TP_DRUMX(0, 0)] = 40;
    par[TP_DRUMX(0, 1)] = 1;
    for (int s = 6; s < 8; s++) {
        par[TP_DRUM(s, DP_K1)] = 40;
        par[TP_DRUM(s, DP_K2)] = 1;
    }
    drumline_knob(d, TP_DRUM(0, DP_K1));
    for (int i = 0; i < 6; i++)
        drumline_knob(d, P[i][0] == 0 ? TP_DRUMX(0, P[i][1]) : TP_DRUM(P[i][0], DP_K1 + P[i][1]));
}
/* step st's hits on the kit PhotoSynth (d) and the default kit (d2, 0: none); its kind (bit 0: a generator's, bit 1: a
 * held key restarted) */
static int pss_step(drumline_t *d, drumline_t *d2, int st)
{
    const int bar = st / 16, gen = bar >= 32 && bar < 48, held_start = !gen && st % 4 == 0;
    int s;
    if (st == 48 * 16) {                              /* the panic, the held keys running; then the sync */
        drumline_choke(d);
        if (d2)
            drumline_choke(d2);
        if (par[TP_DRUM(0, DP_MODEL)] == DM_SHUTTER)   /* (the kit PhotoSynth: ps_block_cost plays the default kit too) */
            pss_sync_on(d);
    }
    for (s = 0; s < DL_NSOUND; s++) {
        if (PSS_HELD(s) && !gen) {
            if (held_start) {
                drumline_release(d, s);
                drumline_hit(d, s, 127, 0, 0, 0);
            }
            continue;
        }
        drumline_release(d, s);
        drumline_hit(d, s, 127, 0, gen ? DL_HIT_GEN : 0, 0);
    }
    for (s = 0; d2 && s < DL_NSOUND; s++) {
        drumline_release(d2, s);
        drumline_hit(d2, s, 100 + (st & 3) * 9, 0, gen ? DL_HIT_GEN : 0, 0);
    }
    return gen | held_start << 1;
}
/* a hit (flags: a short step's, a generator's) on key s of the stress kit, alone at 300 BPM and never let go: its
 * onsets (most of 4 s; one unit) and the block its core first sounds (-1: none in 0.1 s) */
static int pss_unit(int s, int flags, int *core_at)
{
    int b, n = 0;
    drumline_init(dl, par);
    drumline_hit(dl, s, 127, 0, flags, 0);
    *core_at = -1;
    for (b = 0; b < BLOCKS(4.0f); b++) {
        pk_view_t o;
        render();
        o = pkv_of(s);
        n = o.events > n ? o.events : n;
        if (*core_at < 0 && b < BLOCKS(0.1f) && (o.flags & PKV_CORE))
            *core_at = b;
    }
    return n;
}
/* (core_wait: its core within its lone hit's block + 3: 4.4 ms) one pack hit's cache: a core, its layers alone, stolen
 * (no voice of it left), silent */
typedef struct { int hits, core, layers, lost, silent; } pss_cores_t;
static void pss_core_watch(pss_cores_t *c, int *wait, int *lv, int s)
{
    pk_view_t o;
    if (wait[s] < 0)
        return;
    o = pkv_of(s);
    lv[s] |= o.level;
    if (o.flags & PKV_CORE) {
        c->core++;
        wait[s] = -1;
    } else if (wait[s]-- == 0) {
        if (o.flags & PKV_END)
            c->lost++;
        else if (lv[s])
            c->layers++;
        else
            c->silent++;
        wait[s] = -1;
    }
    if (wait[s] < 0)
        lv[s] = 0;
}
static void t_photo_stress(void)
{
    static float l2[BLK], r2[BLK], a2[BLK], b2[BLK];
    const int STEP = SR * 60 / 300 / 4;               /* (2,205 samples: 1/16 at 300 BPM) */
    const int NSTEP = PSS_BARS * 16;
    int st = 0, b, s, nb, next = 0, kind = 0, vmax1 = 0, vmax2 = 0, win[2] = {0, 0}, win_ok[2] = {0, 0};
    int sync_win = 0, sync_ok = 0, unit[8], gunit[8], unit_ok = 1, core_at[8], c2;
    int ev[8] = {0}, evmax[8] = {0}, opens[8] = {0}, gen_hits = 0, gen_over = 0, panic_q, stop_ok;
    int wait[DL_NSOUND], lv[DL_NSOUND] = {0};
    pss_cores_t cs = {0, 0, 0, 0, 0}, cn = {0, 0, 0, 0, 0};
    float pk1 = 0.0f, pk2 = 0.0f;
    if (!pss_kits()) {
        check("t_photo_stress: the kit \"PhotoSynthesis\" (PhotoSynth) in the factory kits (live)", 0);
        kit_default();
        return;
    }
    drumline_tempo(300.0f);
    for (s = 0; s < 8; s++) {                         /* (the unit: a short step's hit; a generator's plays the same) */
        unit[s] = pss_unit(s, DL_HIT_SHORT, &core_at[s]);
        gunit[s] = pss_unit(s, DL_HIT_GEN, &c2);
        unit_ok &= unit[s] > 0 && gunit[s] == unit[s];
    }
    drumline_init(dl, par);
    drumline_init(pss_dl2, pss_par2);
    nan_seen = 0;
    for (s = 0; s < DL_NSOUND; s++)
        wait[s] = -1;
    nb = NSTEP * STEP / BLK + 1;
    for (b = 0; b < nb; b++) {
        while (next < NSTEP && next * STEP < b * BLK + BLK) {   /* (the steps that start in this block: at its start) */
            const int prev_gen = kind & 1;
            st = next++;
            for (s = 0; s < 8; s++) {                /* (the step before ends: its count, its window) */
                if (prev_gen && evmax[s] > unit[s])
                    gen_over++;
                if (PSS_HELD(s) && st % 4 == 0 && st > 0 && !prev_gen && st != 48 * 16) {
                    const int alive = !(pkv_of(s).flags & PKV_END), rw = s >= 6;
                    win[rw]++;                        /* (a window ends: still running?) */
                    win_ok[rw] += alive;
                    if (rw && st / 16 >= 48 && (st - 4) / 16 >= 48) {
                        sync_win++;
                        sync_ok += opens[s] >= 3 && opens[s] <= 5;
                    }
                }
            }
            kind = pss_step(dl, pss_dl2, st);
            for (s = 0; s < 8; s++) {
                if ((kind & 1) || !PSS_HELD(s) || (kind & 2)) {
                    ev[s] = evmax[s] = 0;
                    if (!PSS_HELD(s) || (kind & 2))
                        opens[s] = 0;
                    if (core_at[s] >= 0) {
                        cs.hits++;
                        wait[s] = core_at[s] + 3;
                        lv[s] = 0;
                    }
                }
                gen_hits += kind & 1;
            }
        }
        memset(L, 0, sizeof L); memset(R, 0, sizeof R); memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
        memset(l2, 0, sizeof l2); memset(r2, 0, sizeof r2); memset(a2, 0, sizeof a2); memset(b2, 0, sizeof b2);
        drumline_render(dl, L, R, S1, S2, BLK);
        drumline_render(pss_dl2, l2, r2, a2, b2, BLK);
        for (s = 0; s < BLK; s++) {
            if (L[s] != L[s] || R[s] != R[s] || l2[s] != l2[s] || r2[s] != r2[s] || S1[s] != S1[s] || S2[s] != S2[s] ||
                a2[s] != a2[s] || b2[s] != b2[s])
                nan_seen = 1;
            pk2 = fm_maxf(pk2, fm_maxf(fm_fabsf(l2[s]), fm_fabsf(r2[s])));
        }
        pk1 = fm_maxf(pk1, blk_peak());
        vmax1 = drumline_voices(dl) > vmax1 ? drumline_voices(dl) : vmax1;
        vmax2 = drumline_voices(pss_dl2) > vmax2 ? drumline_voices(pss_dl2) : vmax2;
        for (s = 0; s < 8; s++) {
            pk_view_t o = pkv_of(s);
            if (o.events > ev[s] && !(o.flags & PKV_B))
                opens[s] += o.events - ev[s];         /* (a frame's open, a turn: not a close) */
            ev[s] = o.events;
            evmax[s] = o.events > evmax[s] ? o.events : evmax[s];
            pss_core_watch(&cs, wait, lv, s);
        }
    }
    {   /* the panic: two bars of bars 1..32's steps on the kit alone, then a choke, no step after: silent within 10 ms */
        int q = -1;
        drumline_init(dl, par);
        for (b = 0, next = 0; b < 32 * STEP / BLK; b++) {
            while (next * STEP < b * BLK + BLK)
                pss_step(dl, 0, next++);
            render();
        }
        drumline_choke(dl);
        for (b = 0; b < BLOCKS(0.05f) && q < 0; b++) {
            render();
            if (!drumline_sounding(dl))
                q = b;
        }
        panic_q = q;
    }
    /* stop: the transport's choke, then each step's end (engine.c); and the kit stopped by the steps' ends alone, every
     * held key down: no voice left on either kit */
    drumline_choke(pss_dl2);
    for (s = 0; s < DL_NSOUND; s++)
        drumline_release(pss_dl2, s);
    for (b = 0; b < BLOCKS(1.0f); b++)
        drumline_render(pss_dl2, l2, r2, a2, b2, BLK);
    stop_ok = !drumline_sounding(pss_dl2) && drumline_voices(pss_dl2) == 0;
    for (int how = 0; how < 2; how++) {
        drumline_init(dl, par);
        for (b = 0, next = 0; b < 32 * STEP / BLK; b++) {
            while (next * STEP < b * BLK + BLK)
                pss_step(dl, 0, next++ % 16);         /* (a bar's steps, the held keys down at its end) */
            render();
        }
        if (how)
            drumline_choke(dl);
        for (s = 0; s < DL_NSOUND; s++)
            drumline_release(dl, s);
        for (b = 0; b < BLOCKS(how ? 1.0f : 5.0f); b++)
            render();
        stop_ok &= !drumline_sounding(dl) && drumline_voices(dl) == 0;
    }
    {   /* a playing density: rewind A held, one of keys 1..6 on each 1/16 in turn, 120 BPM, 16 bars */
        const int ST2 = SR * 60 / 120 / 4;
        int k = -1;
        drumline_tempo(120.0f);
        drumline_init(dl, par);
        drumline_hit(dl, 6, 127, 0, 0, 0);
        for (s = 0; s < DL_NSOUND; s++)
            wait[s] = -1;
        for (b = 0, next = 0; b < 16 * 16 * ST2 / BLK; b++) {
            if (next * ST2 < (b + 1) * BLK) {
                if (k >= 0)
                    drumline_release(dl, k);
                k = next++ % 6;
                drumline_hit(dl, k, 127, 0, 0, 0);
                if (core_at[k] >= 0) {
                    cn.hits++;
                    wait[k] = core_at[k] + 3;
                    lv[k] = 0;
                }
            }
            render();
            for (s = 0; s < 6; s++)
                pss_core_watch(&cn, wait, lv, s);
        }
    }
    printf("  t_photo_stress: a lone short step's hit, held, its onsets (its first core's block): shutter %d (%d) / bulb %d "
           "(%d), flash %d (%d) / %d (%d), advance %d (%d) / %d (%d), rewind %d (%d) / %d (%d)\n", unit[0], core_at[0],
           unit[1], core_at[1], unit[2], core_at[2], unit[3], core_at[3], unit[4], core_at[4], unit[5], core_at[5], unit[6],
           core_at[6], unit[7], core_at[7]);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: a lone generator's hit, held, plays its short step's unit on keys 1..8 "
             "(the rewinds %d, %d onsets)", gunit[6], gunit[7]);
    check(name_buf, unit_ok);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: 64 bars at 300 BPM, two kits: voices %d / %d (<= %d), peak %.2f / "
             "%.2f, finite", vmax1, vmax2, NDVOICE, (double)pk1, (double)pk2);
    check(name_buf, vmax1 <= NDVOICE && vmax2 <= NDVOICE && !nan_seen && pk1 < 4.0f && pk2 < 4.0f && pk1 > 0.01f);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: the held rewinds (drones, taken last) alive at each window's end: %d "
             "of %d", win_ok[1], win[1]);
    check(name_buf, win[1] > 0 && win_ok[1] == win[1]);
    printf("  t_photo_stress: the held burst and bulb (not drones: the oldest voice is taken first, drumline.c alloc) alive "
           "at a window's end: %d of %d\n", win_ok[0], win[0]);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: %d generator hits on keys 1..8, %d over the unit",
             gen_hits, gen_over);
    check(name_buf, gen_hits == 16 * 16 * 8 && gen_over == 0);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: synced 1/16, 3..5 turns a held beat (the rewinds): %d of %d "
             "windows", sync_ok, sync_win);
    check(name_buf, sync_win > 0 && sync_ok == sync_win);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: a panic mid-pattern, every held key down: silent in %.1f ms (<= 10)",
             panic_q < 0 ? -1.0 : (double)panic_q * BLK * 1000.0 / SR);
    check(name_buf, panic_q >= 0 && panic_q * BLK <= SR / 100);
    check("t_photo_stress: stop (a choke; the steps' ends alone, held keys down): no voice left on either kit", stop_ok);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: at stress, %d pack hits: core %d, layers alone %d, stolen %d, "
             "silent %d (0)", cs.hits, cs.core, cs.layers, cs.lost, cs.silent);
    check(name_buf, cs.hits > 0 && cs.silent == 0 && cs.core + cs.layers + cs.lost == cs.hits);
    snprintf(name_buf, sizeof name_buf, "t_photo_stress: at a playing density (a rewind held, one hit a 1/16 at 120 BPM), "
             "%d pack hits: core %d, layers alone %d, stolen %d, silent %d (core >= 95 %%)", cn.hits, cn.core, cn.layers,
             cn.lost, cn.silent);
    check(name_buf, cn.hits > 0 && cn.silent == 0 && cn.core * 100 >= cn.hits * 95 && !nan_seen);
    drumline_tempo(120.0f);
    kit_default();
}
/* eng_bench.sh photo (ps P10): the whole block, measured as the song's worst block is (app/host.c seqblocks: a 256-frame
 * block's instructions from the CPU's counter, less the count's own; the worst and the mean over the run): the stress's
 * 64 bars at 300 BPM (pss_step, its steps at their block's start), each kit's render on its own count: track 1 the kit
 * PhotoSynth, track 2 the default kit; then track 1 the default kit too (the same steps: what the photo kit replaces).
 * [HOST] x86 instructions. The stress ratio (the photo kit's block over the default kit's on the same steps: the worst
 * blocks' 1.85x at ps P10, the means' 1.78x) is a reported figure. Diagnostics only: the ratio to the song machine's worst sequencer block (eng_bench.sh
 * seq, -Os: 99,460). The 1.2x sequencer trigger is withdrawn (ps P10b ruling: it set a drum render against the
 * sequencer alone). The photo CPU gate is the song scene's total load (eng_bench.sh photo: tests/host/photo_song_bench.py),
 * with the per-voice gates of t_photo_cost; the unit's figure: perf_read.py with 8 held rewinds */
#define PSS_SONG_WORST 99460.0
static void ps_block_cost(void)
{
    static float l[256], r[256], a[256], b[256];
    const int STEP = SR * 60 / 300 / 4, NSTEP = PSS_BARS * 16, NB = NSTEP * STEP / 256 + 1;
    uint64_t ov = ~0ull;
    double m1 = 0.0, wp1 = 0.0;
    if (!instr_hw_ok()) {
        printf("  cost, a whole 256-block: no instruction counter on this host (not measured)\n");
        return;
    }
    {   /* the count's own cost */
        uint64_t x = instr_hw();
        for (int i = 0; i < 64; i++) {
            uint64_t y = instr_hw();
            ov = y - x < ov ? y - x : ov;
            x = y;
        }
    }
    for (int what = 0; what < 2; what++) {
        double w1 = 0.0, w2 = 0.0, wb = 0.0, s1 = 0.0, s2 = 0.0;
        int at = 0, next = 0;
        if (!pss_kits())
            return;
        if (what)
            memcpy(par, pss_par2, sizeof par);
        drumline_tempo(300.0f);
        drumline_init(dl, par);
        drumline_init(pss_dl2, pss_par2);
        for (int blk = 0; blk < NB; blk++) {
            uint64_t i0, i1, i2;
            double c1, c2;
            while (next < NSTEP && next * STEP < blk * 256 + 256)
                pss_step(dl, pss_dl2, next++);
            memset(l, 0, sizeof l); memset(r, 0, sizeof r); memset(a, 0, sizeof a); memset(b, 0, sizeof b);
            i0 = instr_hw();
            drumline_render(dl, l, r, a, b, 256);
            i1 = instr_hw();
            for (int i = 0; i < 256; i++)
                if (l[i] != l[i] || r[i] != r[i])
                    nan_seen = 1;
            memset(l, 0, sizeof l); memset(r, 0, sizeof r); memset(a, 0, sizeof a); memset(b, 0, sizeof b);
            i2 = instr_hw();
            drumline_render(pss_dl2, l, r, a, b, 256);
            c2 = (double)(instr_hw() - i2 - ov);
            c1 = (double)(i1 - i0 - ov);
            s1 += c1;
            s2 += c2;
            if (c1 > w1) {
                w1 = c1;
                at = next - 1;
            }
            w2 = c2 > w2 ? c2 : w2;
            wb = c1 + c2 > wb ? c1 + c2 : wb;
        }
        printf("  cost, a whole 256-block [HOST] (eng_bench photo, %d blocks): track 1 %s: worst %.0f (bar %d sixteenth %d), "
               "mean %.0f; track 2 the default kit: worst %.0f, mean %.0f; both: worst %.0f\n", NB,
               what ? "the default kit" : "the kit PhotoSynth", w1, at / 16 + 1, at % 16 + 1, s1 / NB, w2, s2 / NB, wb);
        if (!what) {
            m1 = s1 / NB;
            wp1 = w1;
            printf("  cost, diagnostic only (not a gate: the 1.2x sequencer trigger is withdrawn, ps P10b): the kit "
                   "PhotoSynth's worst whole block %.0f instructions is %.2fx the sequencer's worst block %.0f\n", w1,
                   w1 / PSS_SONG_WORST, PSS_SONG_WORST);
        } else {
            printf("  cost, the stress ratio (a reported figure, not a gate): track 1 the kit PhotoSynth against the default "
                   "kit on the same steps, the worst block %.0f / %.0f = %.2fx (ps P10's 1.85x), the mean %.0f / %.0f = "
                   "%.2fx\n", wp1, w1, wp1 / w1, m1, s1 / NB, m1 / (s1 / NB));
        }
    }
    drumline_tempo(120.0f);
    kit_default();
}
static void t_photo_tests(void)
{
    t_photo_defaults();
    drumline_tempo(120.0f);
    t_shut_gap_per_band();
    t_shut_unit_on_gen();
    t_shut_burst_fps();
    t_shut_burst_sync_1_16();
    t_shut_burst_stretch();
    t_shut_burst_release_closes();
    t_shut_speed_curve();
    t_shut_burst_leaf_floor();
    t_shut_bulb_hold_release();
    t_shut_bulb_tap_half_s();
    t_shut_choke_no_close();
    t_shutter_no_core();
    t_shut_thump_vel();
    t_shut_bulb_hold_long();
    t_shut_no_motor();
    t_shut_leaf_close();
    t_shut_follow_held();
    t_shut_sync_change_grid();
    t_shutter_text();
    t_flash_whine_rises();
    t_flash_whine_sync();
    t_flash_whine_vel2();
    t_flash_gated_release_ends_whine();
    t_flash_bulb_no_motor();
    t_flash_whine_every_gap();
    t_flash_turn_whine();
    t_flash_no_core();
    t_flash_decay_cuts_tail();
    t_photo_vel_tone();
    t_photo_follow();
    t_adv_stroke_count_last_cock();
    t_adv_tink_last_only();
    t_adv_gen_full_stroke();
    t_adv_sync_span();
    t_adv_throw_hand();
    t_adv_motor_whirr();
    t_rew_held_runs();
    t_rew_held_wind();
    t_rew_rate();
    t_rew_sync_1_16();
    t_rew_sync_change_grid();
    t_rew_release_zip();
    t_rew_release_none_30ms();
    t_rew_panic_no_zip();
    t_rew_kitchange_no_zip();
    t_rew_tap_halfturn_no_zip();
    t_rew_steal_last();
    t_rew_cache_cap();
    t_rew_motor_spinup();
    t_photo_follow5();
    t_photo_no_swing_motor();
    t_photo_bounded();
    t_photo_kit_keys();
    t_photo_kit_shutters_retrigger();
    t_photo_stress();
    t_photo_cost();
    drumline_tempo(120.0f);
    kit_default();
}
#else
static void t_photo_tests(void) {}
#endif
static void t_pack_tests(void)
{
    t_photo_tests();
    t_pack_not_live_silent();
    if (!(MOD_FIBER && FIBER_LIVE))
        return;
    t_sew_gated_runs();
    t_sew_release_stops();
    t_sew_sync_1_16();
    t_sew_oneshot();
    t_sew_short_gate();
    t_sew_choke_panic();
    t_sew_release_unchanged();
    t_sew_steal_last();
    t_909_reused_voice();
    t_cache_held_keeps();
    t_pack_no_core();
    t_cache_freed();
    t_cache_cap();
    t_sew_loop_gen();
    t_sew_bounded();
    t_scissors_speed();
    t_scissors_fabric();
    t_punch_thud();
    t_punch_ring();
    t_knit_pair();
    t_knit_material();
    t_fiber_bounded();
    t_fiber_defaults();
    t_fiber_loop_release();
    t_scissors_pitch_core();
    t_scissors_blade();
    t_fiber_short_one();
    t_fiber_held_loop();
    t_fiber_held_follow();
    t_knit_pair_release();
    t_knit_pair_follow();
    t_fiber_punch_flam();
    t_fiber_follow_rate();
    t_fiber_follow_hum();
    t_fiber_follow_ring();
    t_punch_thud_curve();
    t_fiber_stress();
    t_fiber_cost();
    drumline_tempo(120.0f);
    kit_default();
}
static void t_tempo(void)
{
    drumline_tempo(10.0f);
    check("drumline_tempo: clamps to 20..400 BPM", drumline_tempo_now() == 20.0f);
    drumline_tempo(1000.0f);
    check("drumline_tempo: 1000 is 400", drumline_tempo_now() == 400.0f);
    drumline_tempo(120.0f);
    check("drumline_tempo: 120 holds", drumline_tempo_now() == 120.0f);
}

int main(int argc, char **argv)
{
    breaks_attach();                             /* the breaks installed, as a player has them */
    res_attach();                                /* the 909 cymbals' samples there */
    int s, i, k, m;
    printf("-- the pack and hole models (MOD_FIBER %d, FIBER_LIVE %d, MOD_PHOTO %d, PHOTO_LIVE %d)\n", MOD_FIBER, FIBER_LIVE,
           MOD_PHOTO, PHOTO_LIVE);
    if (argc > 1 && !strcmp(argv[1], "sewrel")) {   /* (ps P5: the both-live build: the sewing machine's release alone) */
        if (MOD_FIBER && FIBER_LIVE)
            t_sew_release_unchanged();
        printf("%s\n", bad ? "DRUMLINE TESTS FAILED" : "drumline sewrel passed");
        return bad != 0;
    }
    t_hole_silent();
    t_pack_tests();
    t_tempo();
    if (argc > 1 && !strcmp(argv[1], "packs")) {   /* (the live build: these alone) */
        printf("%s\n", bad ? "DRUMLINE TESTS FAILED" : "drumline pack tests passed");
        return bad != 0;
    }
    hit_t h, h2;
    char name[96];
    kit_default();

    printf("-- the default kit, volume 0 dB, velocity 127 (peak dBFS, RMS dBFS to -60 dB, -60 dB at, ends at)\n");
    {
        float kpk[DL_NSOUND];
        for (s = 0; s < DL_NSOUND; s++) {
            FILE *w;
            float db;
            snprintf(name, sizeof name, "build/host/drum_%s.wav", DL_SOUND_NAME[s]);
            wav_open(&w, name);
            h = one_hit(s, 127, 0, 0, 0, w);
            wav_close(w);
            db = dbfs(h.peak);
            kpk[s] = db;
            snprintf(name, sizeof name, "  %-7s %-7s %6.1f dBFS %6.1f rms  %5.2f s  %5.2f s", DL_SOUND_NAME[s],
                     DM_NAME[DL_DEFAULT_KIT[s][0]], (double)db, (double)dbfs(h.rms), (double)h.t60, (double)h.tend);
            check(name, !nan_seen && db >= -20.0f && db <= 0.0f && h.tend > 0.0f && h.t60 < 4.0f);
        }
        {
            float top = fm_minf(kpk[0], kpk[1]), rest = -99.0f;
            for (s = 2; s < DL_NSOUND; s++)
                rest = fm_maxf(rest, kpk[s]);
            snprintf(name, sizeof name, "  balanced: kick %.1f, snare %.1f, the rest up to %.1f, hats %.1f / %.1f dBFS",
                     (double)kpk[0], (double)kpk[1], (double)rest, (double)kpk[2], (double)kpk[3]);
            check(name, top >= rest - 0.5f && kpk[2] <= top - 2.0f && kpk[3] <= top - 2.0f &&
                        fm_fabsf(kpk[0] - kpk[1]) < 2.0f);
        }
        snprintf(name, sizeof name, "  the kick's length: -60 dB at %.2f s (0.15 .. 0.22)", (double)one_hit(0, 127, 0, 0, 0, 0).t60);
        check(name, one_hit(0, 127, 0, 0, 0, 0).t60 > 0.15f && one_hit(0, 127, 0, 0, 0, 0).t60 < 0.22f);
        check("the open hat rings longer than the closed (x3)", one_hit(3, 127, 0, 0, 0, 0).t60 > 3.0f * one_hit(2, 127, 0, 0, 0, 0).t60);
    }
    check("no NaN anywhere", !nan_seen);
    check("the default kit's hats share choke group 1",
          DL_DEFAULT_KIT[2][DP_MODE] == PM_CHOKE1 && DL_DEFAULT_KIT[3][DP_MODE] == PM_CHOKE1 &&
          DL_DEFAULT_KIT[2][DP_MODEL] == DM_HIHAT && DL_DEFAULT_KIT[3][DP_MODEL] == DM_HIHAT);
    check("the kit's key 10 is a string, the tambourine has no key",
          DL_DEFAULT_KIT[9][DP_MODEL] == DM_RESO && !strcmp(DL_SOUND_NAME[9], "string"));

    printf("-- the kit is tuned to C: each pitched key's strongest frequency near its note (within 25 cents)\n");
    {
        /* the snare's body is gone in 70 ms, too short to measure under its wires: it is measured with its
         * pitch as in the kit, the length at 127 and the wires at 0 (the pitch does not depend on them) */
        static const struct { int key; float t0, t1, hz; const char *note; } PT[] = {
            {0, 0.040f, 0.160f, 49.00f, "G1"},  {1, 0.030f, 0.300f, 196.00f, "G3"}, {5, 0.060f, 0.200f, 130.81f, "C3"},
            {6, 0.060f, 0.200f, 196.00f, "G3"}, {7, 0.030f, 0.120f, 261.63f, "C4"}, {9, 0.050f, 0.300f, 130.81f, "C3"},
            {10, 0.250f, 0.450f, 523.25f, "C5"}};
        for (i = 0; i < (int)(sizeof PT / sizeof PT[0]); i++) {
            float hz;
            if (PT[i].key == 1) {
                par[TP_DRUM(1, DP_K2)] = 127;
                par[TP_DRUM(1, DP_K3)] = 0;
            }
            hz = pitch_of(PT[i].key, PT[i].t0, PT[i].t1, PT[i].hz);
            par[TP_DRUM(1, DP_K2)] = DL_DEFAULT_KIT[1][DP_K2];
            par[TP_DRUM(1, DP_K3)] = DL_DEFAULT_KIT[1][DP_K3];
            float cents = 1200.0f * fm_log2f(hz / PT[i].hz);
            snprintf(name, sizeof name, "  %-7s %-3s %7.2f Hz measured (%7.2f Hz, %+5.1f cents)", DL_SOUND_NAME[PT[i].key],
                     PT[i].note, (double)hz, (double)PT[i].hz, (double)cents);
            check(name, fm_fabsf(cents) <= 25.0f);
        }
        /* the hats: the 808's six metal oscillators times 2^((k1 - 0.73) x 2), so k1 = 93 is the 808's own set */
        {
            float ratio = fm_exp2f(((float)DL_DEFAULT_KIT[2][DP_K1] / 127.0f - 0.73f) * 2.0f);
            snprintf(name, sizeof name, "  the hats' metal at x %.4f the 808's (%+.1f cents; 540 Hz -> %.1f Hz)", (double)ratio,
                     (double)(1200.0f * fm_log2f(ratio)), (double)(540.0f * ratio));
            check(name, fm_fabsf(1200.0f * fm_log2f(ratio)) < 10.0f && DL_DEFAULT_KIT[2][DP_K1] == DL_DEFAULT_KIT[3][DP_K1]);
        }
    }

    printf("-- a short beat of the default kit (build/host/drum_beat.wav: two bars of 16ths at 120 BPM)\n");
    {
        /* per step, the keys that hit: bit k = key k */
        static const uint16_t BEAT[32] = {
            0x001 | 0x004 | 0x200, 0x100, 0x004 | 0x100, 0x100, 0x002 | 0x004 | 0x100, 0x100, 0x004 | 0x100, 0x080,
            0x001 | 0x004, 0x100, 0x001 | 0x004 | 0x100, 0x400, 0x002 | 0x010 | 0x004, 0x100, 0x008, 0x080,
            0x001 | 0x004, 0x100, 0x004 | 0x100, 0x100, 0x002 | 0x004, 0x100, 0x004 | 0x100, 0x200,
            0x001 | 0x004, 0x100, 0x001 | 0x040, 0x040, 0x002 | 0x010 | 0x020, 0x020, 0x008 | 0x020, 0x080};
        int step, nstep = SR * 60 / 120 / 4 / BLK, b, j;
        FILE *w;
        float pk = 0.0f;
        double sq = 0.0;
        long nsamp = 0;
        wav_open(&w, "build/host/drum_beat.wav");
        drumline_init(dl, par);
        for (step = 0; step < 32 + 8; step++) {
            if (step < 32)
                for (j = 0; j < DL_NSOUND; j++)
                    if (BEAT[step] >> j & 1)
                        drumline_hit(dl, j, j == 8 ? 70 : (j == 2 && (step & 3)) ? 90 : 127, 0, 0, 0);
            for (b = 0; b < nstep; b++) {
                render();
                wav_put(w, L, R, BLK);
                for (i = 0; i < BLK; i++) {
                    float mono = (L[i] + R[i]) * 0.7071f;
                    pk = fm_maxf(pk, fm_maxf(fm_fabsf(L[i]), fm_fabsf(R[i])));
                    sq += (double)(mono * mono);
                    nsamp++;
                }
            }
        }
        wav_close(w);
        snprintf(name, sizeof name, "  the beat: peak %.1f dBFS, RMS %.1f dBFS, under 0 dBFS", (double)dbfs(pk),
                 (double)dbfs((float)sqrt(sq / (double)nsamp)));
        check(name, pk < 1.0f && !nan_seen);
    }

    printf("-- every model: its defaults, then each knob at 0 and 127 (finite, -20..0 dBFS at the defaults, in range\n");
    printf("   at the ends; length 0 ends within 1.5 s, 127 within 12 s)\n");
    for (m = 0; m < NDM; m++) {
        int ok = 1;
        float db, worst_lo = 0.0f, worst_hi = 0.0f;
        key_model(0, m);
        h = one_hit(0, 127, 0, 0, 0, 0);
        db = dbfs(h.peak);
        ok = !nan_seen && db >= -20.0f && db <= 0.0f;
        for (k = 0; k < dm_knobs(m) && ok; k++) {     /* (a model with eight: all of them) */
            int e;
            for (e = 0; e <= 127; e += 127) {
                float d2;
                par[knob_par(0, k)] = (uint8_t)e;
                h2 = one_hit(0, 127, 0, 0, 0, 0);
                d2 = dbfs(h2.peak);
                if (d2 < worst_lo || k == 0)
                    worst_lo = fm_minf(worst_lo, d2);
                worst_hi = fm_maxf(worst_hi, d2);
                if (m == DM_SAMPLE && k == 0 && e >= smp_factory() + smp_user_count()) {   /* past the rows: silence */
                    if (nan_seen || h2.peak > 0.0f || h2.tend > 0.01f) {
                        printf("  sample: an empty slot plays %.1f dBFS, ends at %.3f s\n", (double)d2, (double)h2.tend);
                        ok = 0;
                    }
                    par[TP_DRUM(0, DP_K1 + k)] = DM_DEFAULT[dm_row(m)][k];
                    continue;
                }
                if (nan_seen || d2 < (m == DM_SAMPLE && k == 2 ? -120.0f : m >= DM_909CH && k == 1 && !e ? -36.0f
                                                                                       : -26.0f) || d2 > 1.0f) {
                                                       /* (the sample's start at 99 %: its tail, faded to silence; a
                                                        * 909 cymbal's shortest decay, 9W9's 15 / 20 ms tick) */
                    printf("  %s %s=%d: %.1f dBFS, nan %d\n", DM_NAME[dm_row(m)], knob_name(m, k), e, (double)d2, nan_seen);
                    ok = 0;
                }
                if (k == 1 && m != DM_SAMPLE && ((e == 0 && (h2.tend < 0.0f || h2.tend > 1.5f)) ||
                                                 (e == 127 && (h2.tend < 0.0f || h2.tend > 12.0f)))) {
                    printf("  %s length=%d ends at %.2f s\n", DM_NAME[dm_row(m)], e, (double)h2.tend);
                    ok = 0;
                }
                par[knob_par(0, k)] = (uint8_t)knob_def(m, k);
            }
        }
        snprintf(name, sizeof name, "  %-10s %s/%s/%s/%s  default %5.1f dBFS, ends %5.1f .. %5.1f", DM_NAME[dm_row(m)],
                 knob_name(m, 0), knob_name(m, 1), knob_name(m, 2), knob_name(m, 3), (double)db, (double)worst_lo,
                 (double)worst_hi);
        check(name, ok);
    }
    kit_default();
    {   /* an FM-1 without the resource region (updated, not yet written): the cymbals silent, the rest as ever */
        int quiet = 1;
        d909_res_get = 0;
        for (m = DM_909CH; m <= DM_909CRASH; m++) {
            key_model(0, m);
            h = one_hit(0, 127, 0, 0, 0, 0);
            quiet &= h.peak == 0.0f && !nan_seen;
        }
        key_model(0, DM_909KICK);
        h = one_hit(0, 127, 0, 0, 0, 0);
        check("no resource region: the 909 cymbals silent, the 909 kick plays", quiet && dbfs(h.peak) > -20.0f);
        d909_res_get = res_get;
        kit_default();
    }
    {
        par[TP_DRUM(0, DP_K2)] = 127;
        h = one_hit(0, 127, 0, 1, 0, 0);
        check("short gate: a long kick is under -60 dB by 150 ms", h.t60 < 0.15f);
        par[TP_DRUM(0, DP_K2)] = 0;
        h = one_hit(0, 127, 0, 0, 0, 0);
        h2 = one_hit(0, 127, 0, 0, 1, 0);
        check("long tail: the shortest kick rings at least twice as long", h2.t60 >= 2.0f * h.t60);
        par[TP_DRUM(0, DP_K2)] = DL_DEFAULT_KIT[0][DP_K2];
        h = one_hit(0, 127, 0, 0, 0, 0);
        h2 = one_hit(0, 127, 12, 0, 0, 0);
        check("pitch +12: still in range", h2.peak > 0.1f && h2.peak <= 1.0f);
        h2 = one_hit(0, 40, 0, 0, 0, 0);
        check("velocity 40 is quieter than 127", h2.peak < h.peak);
        h2 = one_hit(10, 127, 7, 0, 0, 0);
        check("fm: pitch +7 steps still in range", h2.peak > 0.1f && h2.peak <= 1.0f && !nan_seen);
    }

    printf("-- the shift page: volume in dB, pan\n");
    {
        float p0, p6, p20, p30;
        h = one_hit(0, 127, 0, 0, 0, 0);
        p0 = h.peak;
        par[TP_DRUM(0, DP_VOLUME)] = 127;
        p20 = one_hit(0, 127, 0, 0, 0, 0).peak;
        par[TP_DRUM(0, DP_VOLUME)] = 1;
        p30 = one_hit(0, 127, 0, 0, 0, 0).peak;
        par[TP_DRUM(0, DP_VOLUME)] = 61;                /* -6 dB */
        p6 = one_hit(0, 127, 0, 0, 0, 0).peak;
        par[TP_DRUM(0, DP_VOLUME)] = 0;
        h2 = one_hit(0, 127, 0, 0, 0, 0);
        par[TP_DRUM(0, DP_VOLUME)] = VOL0;
        snprintf(name, sizeof name, "  volume 127 = +20 dB (%.1f), 61 = -6 dB (%.1f), 1 = -30 dB (%.1f), 0 silent",
                 (double)dbfs(p20 / p0), (double)dbfs(p6 / p0), (double)dbfs(p30 / p0));
        check(name, fm_fabsf(dbfs(p20 / p0) - 20.0f) < 0.5f && fm_fabsf(dbfs(p6 / p0) + 6.0f) < 0.5f &&
              fm_fabsf(dbfs(p30 / p0) + 30.0f) < 0.5f && h2.peak == 0.0f);
    }
    {
        float sl = 0.0f, sr = 0.0f, s1 = 0.0f, s2 = 0.0f;
        int b;
        par[TP_DRUM(0, DP_PAN)] = 127;
        drumline_init(dl, par);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        for (b = 0; b < 40; b++) {
            render();
            for (i = 0; i < BLK; i++) {
                sl += L[i] * L[i]; sr += R[i] * R[i]; s1 += S1[i] * S1[i]; s2 += S2[i] * S2[i];
            }
        }
        check("pan 127: the right side only", sr > 0.0f && sl < sr * 1e-6f);
        check("sends follow the key's DP_SEND1 (64) / DP_SEND2 (32)", s1 > s2 * 3.5f && s1 < s2 * 4.5f);
        {   /* another key's sends leave this key's alone; this key's at 0: dry */
            float d = 0.0f, w1 = 0.0f, w2 = 0.0f;
            par[TP_DRUM(1, DP_SEND1)] = par[TP_DRUM(1, DP_SEND2)] = 127;
            par[TP_DRUM(0, DP_SEND1)] = par[TP_DRUM(0, DP_SEND2)] = 0;
            drumline_init(dl, par);
            drumline_hit(dl, 0, 127, 0, 0, 0);
            for (b = 0; b < 40; b++) {
                render();
                for (i = 0; i < BLK; i++) {
                    d += R[i] * R[i]; w1 += S1[i] * S1[i]; w2 += S2[i] * S2[i];
                }
            }
            check("a key's sends at 0: dry (another key's at full leave it so)", d > 0.0f && w1 == 0.0f && w2 == 0.0f);
            par[TP_DRUM(1, DP_SEND1)] = par[TP_DRUM(0, DP_SEND1)] = 64;
            par[TP_DRUM(1, DP_SEND2)] = par[TP_DRUM(0, DP_SEND2)] = 32;
        }
        par[TP_DRUM(0, DP_PAN)] = 64;
    }

    printf("-- play modes\n");
    {
        int b;
        float pk;
        /* gated: the open hat (long) stops 5 ms after its release */
        par[TP_DRUM(3, DP_MODE)] = PM_GATED;
        drumline_init(dl, par);
        drumline_hit(dl, 3, 127, 0, 0, 0);
        for (b = 0; b < 35; b++)                          /* 50 ms */
            render();
        pk = blk_peak();
        drumline_release(dl, 3);
        for (b = 0; b < 8; b++)                           /* 11 ms */
            render();
        check("gated: the open hat is -40 dB 11 ms after drumline_release", pk > 0.01f && blk_peak() < pk * 0.01f);
        for (b = 0; b < 40; b++)
            render();
        check("gated: and off within 70 ms", !drumline_sounding(dl));
        /* one-shot: a release changes nothing */
        par[TP_DRUM(3, DP_MODE)] = PM_ONESHOT;
        drumline_init(dl, par);
        drumline_hit(dl, 3, 127, 0, 0, 0);
        for (b = 0; b < 35; b++)
            render();
        pk = blk_peak();
        drumline_release(dl, 3);
        for (b = 0; b < 8; b++)
            render();
        check("one-shot: a release does not cut it", blk_peak() > pk * 0.3f);
        /* loop: the shortest kick restarts while held, so it is still sounding after a second; released, it ends */
        par[TP_DRUM(0, DP_MODE)] = PM_LOOP;
        par[TP_DRUM(0, DP_K2)] = 0;
        drumline_init(dl, par);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        {
            int hits = 0, was_quiet = 0;
            for (b = 0; b < SR / BLK; b++) {
                float p;
                render();
                p = blk_peak();
                if (p < 0.02f)
                    was_quiet = 1;
                else if (was_quiet) {
                    hits++;
                    was_quiet = 0;
                }
            }
            snprintf(name, sizeof name, "  loop: a 50 ms kick restarted %d times in a second while held", hits);
            check(name, hits >= 5 && drumline_sounding(dl));
        }
        drumline_release(dl, 0);
        for (b = 0; b < SR / BLK / 2; b++)
            render();
        check("loop: released, it finishes and stops", !drumline_sounding(dl));
        par[TP_DRUM(0, DP_MODE)] = PM_ONESHOT;
        par[TP_DRUM(0, DP_K2)] = DL_DEFAULT_KIT[0][DP_K2];
        /* choke: the open hat hard left, the closed hat hard right: the left shows the open hat alone */
        par[TP_DRUM(3, DP_MODE)] = DL_DEFAULT_KIT[3][DP_MODE];
        par[TP_DRUM(3, DP_PAN)] = 0;
        par[TP_DRUM(2, DP_PAN)] = 127;
        drumline_init(dl, par);
        drumline_hit(dl, 3, 127, 0, 0, 0);
        pk = 0.0f;
        for (b = 0; b < 70; b++) {                        /* 100 ms */
            render();
            for (i = 0; i < BLK; i++)
                pk = fm_maxf(pk, fm_fabsf(L[i]));
        }
        drumline_hit(dl, 2, 127, 0, 0, 0);
        for (b = 0; b < 8; b++)                           /* 11 ms later */
            render();
        {
            float lpk2 = 0.0f;
            for (b = 0; b < 8; b++) {
                render();
                for (i = 0; i < BLK; i++)
                    lpk2 = fm_maxf(lpk2, fm_fabsf(L[i]));
            }
            check("choke 1: the closed hat chokes the open hat (-40 dB in 11 ms)", lpk2 < pk * 0.01f && pk > 0.01f);
        }
        /* a different group does not */
        par[TP_DRUM(2, DP_MODE)] = PM_CHOKE2;
        drumline_init(dl, par);
        drumline_hit(dl, 3, 127, 0, 0, 0);
        for (b = 0; b < 70; b++)
            render();
        drumline_hit(dl, 2, 127, 0, 0, 0);
        for (b = 0; b < 16; b++)
            render();
        {
            float lpk2 = 0.0f;
            for (i = 0; i < BLK; i++)
                lpk2 = fm_maxf(lpk2, fm_fabsf(L[i]));
            check("choke 2 against choke 1: the open hat keeps ringing", lpk2 > pk * 0.05f);
        }
        par[TP_DRUM(2, DP_MODE)] = PM_CHOKE1;
        par[TP_DRUM(3, DP_PAN)] = DL_DEFAULT_KIT[3][DP_PAN];
        par[TP_DRUM(2, DP_PAN)] = DL_DEFAULT_KIT[2][DP_PAN];
    }

    printf("-- random: the key's and the track's vary the hits; the kick's pitch keeps out of the track's\n");
    {
        float t1, t2, t3, p1, p2;
        h = one_hit(1, 127, 0, 0, 0, 0);
        h2 = one_hit(1, 127, 0, 0, 0, 0);
        check("random 0: two snare hits are the same", h.peak == h2.peak && h.t60 == h2.t60);
        par[TP_DRUM(1, DP_RANDOM)] = 127;
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        {
            float a = 0.0f, b2 = 0.0f, c = 0.0f;
            int b;
            for (b = 0; b < 300; b++) { render(); a = fm_maxf(a, blk_peak()); }
            drumline_hit(dl, 1, 127, 0, 0, 0);
            for (b = 0; b < 300; b++) { render(); b2 = fm_maxf(b2, blk_peak()); }
            drumline_hit(dl, 1, 127, 0, 0, 0);
            for (b = 0; b < 300; b++) { render(); c = fm_maxf(c, blk_peak()); }
            t1 = a; t2 = b2; t3 = c;
        }
        check("key random 127: three snare hits differ", !(t1 == t2 && t2 == t3) && !nan_seen);
        par[TP_DRUM(1, DP_RANDOM)] = 0;
        par[TP_S] = 127;
        drumline_init(dl, par);
        drumline_hit(dl, 1, 127, 0, 0, 0);
        {
            float a = 0.0f, b2 = 0.0f;
            int b;
            for (b = 0; b < 300; b++) { render(); a = fm_maxf(a, blk_peak()); }
            drumline_hit(dl, 1, 127, 0, 0, 0);
            for (b = 0; b < 300; b++) { render(); b2 = fm_maxf(b2, blk_peak()); }
            check("track random 127: two snare hits differ", a != b2 && !nan_seen);
        }
        /* the kick's pitch: with the track's random its zero crossings in the body are those of random 0 */
        {
            int zc0 = 0, zc1 = 0, b;
            par[TP_S] = 0;
            par[TP_DRUM(0, DP_K3)] = 0;                   /* no click, no drive: a plain sine */
            par[TP_DRUM(0, DP_K2)] = 127;
            drumline_init(dl, par);
            drumline_hit(dl, 0, 127, 0, 0, 0);
            for (b = 0; b < 100; b++) render();
            for (b = 0; b < 300; b++) {
                render();
                for (i = 1; i < BLK; i++)
                    zc0 += (L[i] > 0.0f) != (L[i - 1] > 0.0f);
            }
            par[TP_S] = 127;
            p1 = p2 = 0.0f;
            for (k = 0; k < 4; k++) {
                drumline_init(dl, par);
                drumline_hit(dl, 0, 127, 0, 0, 0);
                for (b = 0; b < 100; b++) render();
                zc1 = 0;
                for (b = 0; b < 300; b++) {
                    render();
                    for (i = 1; i < BLK; i++)
                        zc1 += (L[i] > 0.0f) != (L[i - 1] > 0.0f);
                }
                p1 = fm_maxf(p1, fm_fabsf((float)(zc1 - zc0)));
            }
            snprintf(name, sizeof name, "  track random: the kick's pitch holds (zero crossings %d, off by at most %.0f)", zc0, (double)p1);
            check(name, zc0 > 35 && p1 <= 2.0f);
            par[TP_S] = 0;
            par[TP_DRUM(0, DP_K3)] = DL_DEFAULT_KIT[0][DP_K3];
            par[TP_DRUM(0, DP_K2)] = DL_DEFAULT_KIT[0][DP_K2];
        }
        (void)t3;
    }

    printf("-- the track envelope: lag, attack, length\n");
    {
        float on0, on1, t0;
        h = one_hit(1, 127, 0, 0, 0, 0);
        on0 = h.t_on;
        t0 = h.t60;
        par[TP_A] = 127;
        h2 = one_hit(1, 127, 0, 0, 0, 0);
        on1 = h2.t_on;
        snprintf(name, sizeof name, "  lag 127: the snare starts %.1f ms later (55..65)", (double)((on1 - on0) * 1000.0f));
        check(name, on1 - on0 > 0.055f && on1 - on0 < 0.065f && h2.peak > 0.1f);
        par[TP_A] = 0;
        {
            int b, a;
            float early[2], late[2];
            for (a = 0; a < 2; a++) {                     /* the open hat without, then with the attack */
                par[TP_D] = (uint8_t)(a ? 127 : 0);
                drumline_init(dl, par);
                drumline_hit(dl, 3, 127, 0, 0, 0);
                early[a] = late[a] = 0.0f;
                for (b = 0; b < 7; b++) { render(); early[a] = fm_maxf(early[a], blk_peak()); }   /* the first 10 ms */
                for (b = 0; b < 62; b++) render();
                for (b = 0; b < 7; b++) { render(); late[a] = fm_maxf(late[a], blk_peak()); }    /* at 100 ms */
            }
            snprintf(name, sizeof name, "  attack 127: the open hat's first 10 ms %.3f -> %.3f, at 100 ms %.3f -> %.3f",
                     (double)early[0], (double)early[1], (double)late[0], (double)late[1]);
            check(name, early[1] < early[0] * 0.25f && late[1] > late[0] * 0.7f);
        }
        par[TP_D] = 0;
        par[TP_R] = 0;
        h = one_hit(1, 127, 0, 0, 0, 0);
        par[TP_R] = 127;
        h2 = one_hit(1, 127, 0, 0, 0, 0);
        par[TP_R] = 64;
        snprintf(name, sizeof name, "  length 0 / 64 / 127: the snare's -60 dB at %.2f / %.2f / %.2f s", (double)h.t60,
                 (double)t0, (double)h2.t60);
        check(name, h.t60 < t0 * 0.5f && h2.t60 > t0 * 2.0f);
    }

    printf("-- the key's own envelope: attack, hold, decay, lag\n");
    {
        kit_default();
        par[TP_DRUM(0, DP_K2)] = 127;                     /* a long kick: 1.5 s of model */
        h = one_hit(0, 127, 0, 0, 0, 0);
        par[TP_DRUM(0, DP_DECAY)] = 64;                   /* the key's decay: about 100 ms to -60 dB */
        h2 = one_hit(0, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  decay 64: the long kick's -60 dB at %.2f -> %.2f s, it ends at %.2f s", (double)h.t60,
                 (double)h2.t60, (double)h2.tend);
        check(name, h2.t60 < 0.15f && h2.t60 > 0.05f && h2.tend > 0.0f && h2.tend < 0.2f && h.t60 > 0.8f);
        par[TP_DRUM(0, DP_DECAY)] = 90;
        h = one_hit(0, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  decay 90 rings longer than 64: %.2f s", (double)h.t60);
        check(name, h.t60 > h2.t60 * 2.0f);
        par[TP_DRUM(0, DP_HOLD)] = 70;                    /* hold ~140 ms, then the decay */
        par[TP_DRUM(0, DP_DECAY)] = 40;
        h2 = one_hit(0, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  hold 70 + decay 40: -60 dB at %.3f s (the hold's 0.16 s and a short fall)", (double)h2.t60);
        check(name, h2.t60 > 0.14f && h2.t60 < 0.2f);
        par[TP_DRUM(0, DP_HOLD)] = 0;
        par[TP_DRUM(0, DP_DECAY)] = 127;
        {   /* attack: the first 10 ms quiet, by 400 ms full */
            int b, a;
            float early[2], late[2];
            for (a = 0; a < 2; a++) {
                par[TP_DRUM(3, DP_ATTACK)] = (uint8_t)(a ? 80 : 0);   /* ~330 ms on the open hat */
                drumline_init(dl, par);
                drumline_hit(dl, 3, 127, 0, 0, 0);
                early[a] = late[a] = 0.0f;
                for (b = 0; b < 7; b++) { render(); early[a] = fm_maxf(early[a], blk_peak()); }
                for (b = 0; b < 260; b++) render();
                for (b = 0; b < 7; b++) { render(); late[a] = fm_maxf(late[a], blk_peak()); }   /* at ~400 ms */
            }
            snprintf(name, sizeof name, "  attack 80: the open hat's first 10 ms %.3f -> %.3f, at 400 ms %.4f -> %.4f",
                     (double)early[0], (double)early[1], (double)late[0], (double)late[1]);
            check(name, early[1] < early[0] * 0.1f && late[1] > late[0] * 0.5f);
            par[TP_DRUM(3, DP_ATTACK)] = 0;
        }
        h = one_hit(1, 127, 0, 0, 0, 0);
        par[TP_DRUM(1, DP_LAG)] = 127;
        h2 = one_hit(1, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  the key's lag 127: the snare starts %.1f ms later (55..65)", (double)((h2.t_on - h.t_on) * 1000.0f));
        check(name, h2.t_on - h.t_on > 0.055f && h2.t_on - h.t_on < 0.065f);
        par[TP_A] = 127;
        h2 = one_hit(1, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  and the kit's lag on top: %.1f ms later (115..125)", (double)((h2.t_on - h.t_on) * 1000.0f));
        check(name, h2.t_on - h.t_on > 0.115f && h2.t_on - h.t_on < 0.125f);
        kit_default();
    }

    printf("-- the key's own filter: type, cutoff, resonance, envelope, drive\n");
    {
        static float buf[SR];
        int n;
        float r_off, r_lp, d_off, d_lp, m0, m1, a_early, a_late;
        /* a hit's mono mix into buf (up to a second): its length */
#define GRAB(snd) do { int b_, i_; n = 0; drumline_init(dl, par); drumline_hit(dl, (snd), 127, 0, 0, 0); \
        for (b_ = 0; b_ < SR / BLK; b_++) { render(); for (i_ = 0; i_ < BLK; i_++) buf[n++] = (L[i_] + R[i_]) * 0.7071f; } } while (0)
        kit_default();
        GRAB(3);                                          /* the open hat: bright */
        r_off = rms_of(buf, n);
        d_off = diff_rms(buf, n) / r_off;
        par[TP_DRUM(3, DP_FTYPE)] = DF_LP;
        par[TP_DRUM(3, DP_CUT)] = 127;
        GRAB(3);
        snprintf(name, sizeof name, "  lp open (cutoff 127) is close to off: %.2f dB", (double)(dbfs(rms_of(buf, n)) - dbfs(r_off)));
        check(name, fm_fabsf(dbfs(rms_of(buf, n)) - dbfs(r_off)) < 1.5f && !nan_seen);
        par[TP_DRUM(3, DP_CUT)] = 60;
        GRAB(3);
        r_lp = rms_of(buf, n);
        d_lp = diff_rms(buf, n) / r_lp;
        snprintf(name, sizeof name, "  lp at %.0f Hz darkens the open hat: RMS %.1f dB, brightness %.3f -> %.3f",
                 (double)cut_hz(60), (double)(dbfs(r_lp) - dbfs(r_off)), (double)d_off, (double)d_lp);
        check(name, dbfs(r_lp) < dbfs(r_off) - 10.0f && d_lp < d_off * 0.5f);
        kit_default();
        GRAB(0);                                          /* the kick */
        r_off = rms_of(buf, n);
        par[TP_DRUM(0, DP_FTYPE)] = DF_HP;
        par[TP_DRUM(0, DP_CUT)] = 75;
        GRAB(0);
        snprintf(name, sizeof name, "  hp at %.0f Hz thins the kick: %.1f dB", (double)cut_hz(75), (double)(dbfs(rms_of(buf, n)) - dbfs(r_off)));
        check(name, dbfs(rms_of(buf, n)) < dbfs(r_off) - 15.0f);
        kit_default();
        key_model(0, DM_SHAKER);                          /* noise: the resonance's peak at the cutoff */
        par[TP_DRUM(0, DP_K2)] = 127;
        par[TP_DRUM(0, DP_FTYPE)] = DF_LP;
        par[TP_DRUM(0, DP_CUT)] = 75;
        par[TP_DRUM(0, DP_RES)] = 0;
        GRAB(0);
        m0 = band_at(buf, n, cut_hz(75)) / rms_of(buf, n);
        par[TP_DRUM(0, DP_RES)] = 127;
        GRAB(0);
        m1 = band_at(buf, n, cut_hz(75)) / rms_of(buf, n);
        snprintf(name, sizeof name, "  resonance 127 peaks at the cutoff (%.0f Hz): %.1f dB more of it in the sound",
                 (double)cut_hz(75), (double)(dbfs(m1) - dbfs(m0)));
        check(name, dbfs(m1) > dbfs(m0) + 6.0f && !nan_seen);
        par[TP_DRUM(0, DP_RES)] = 127;
        par[TP_DRUM(0, DP_FTYPE)] = DF_BP;
        GRAB(0);
        check("  band-pass at full resonance: finite, bounded", !nan_seen && peak_of(buf, n) < 1.0f && rms_of(buf, n) > 1e-4f);
        /* the envelope on the cutoff: a low cutoff opened by the envelope, the decay closing it */
        par[TP_DRUM(0, DP_FTYPE)] = DF_LP;
        par[TP_DRUM(0, DP_RES)] = 30;
        par[TP_DRUM(0, DP_CUT)] = 30;
        par[TP_DRUM(0, DP_FENV)] = 127;
        par[TP_DRUM(0, DP_DECAY)] = 85;                   /* ~0.4 s */
        GRAB(0);
        a_early = diff_rms(buf + 441, 4410) / fm_maxf(rms_of(buf + 441, 4410), 1e-9f);
        a_late = diff_rms(buf + 13230, 4410) / fm_maxf(rms_of(buf + 13230, 4410), 1e-9f);
        snprintf(name, sizeof name, "  env 127: bright at the hit, darker as the decay closes it (%.3f -> %.3f)",
                 (double)a_early, (double)a_late);
        check(name, a_early > a_late * 1.5f);
        /* drive: a quiet hit squared off, its level kept near a drum's */
        kit_default();
        {
            float c0, c1;
            GRAB(1);
            c0 = peak_of(buf, n) / rms_of(buf, n);
            par[TP_DRUM(1, DP_DRIVE)] = 127;
            GRAB(1);
            c1 = peak_of(buf, n) / rms_of(buf, n);
            snprintf(name, sizeof name, "  drive 127 squares the snare: crest %.1f -> %.1f, peak %.2f", (double)c0, (double)c1,
                     (double)peak_of(buf, n));
            check(name, c1 < c0 * 0.6f && peak_of(buf, n) < 1.0f && peak_of(buf, n) > 0.2f);
        }
        /* a knob turned on a sounding key is heard at once (read every chunk), and locks reach it (epar) */
        kit_default();
        {
            int b;
            float before, after;
            par[TP_DRUM(9, DP_K2)] = 127;                 /* the string, long */
            drumline_init(dl, par);
            drumline_hit(dl, 9, 127, 0, 0, 0);
            for (b = 0; b < 100; b++)
                render();
            for (before = 0.0f, b = 0; b < 20; b++) { render(); before += diff_rms(L, BLK); }
            par[TP_DRUM(9, DP_FTYPE)] = DF_LP;
            par[TP_DRUM(9, DP_CUT)] = 20;
            for (after = 0.0f, b = 0; b < 20; b++) { render(); after += diff_rms(L, BLK); }
            snprintf(name, sizeof name, "  the cutoff turned down on a ringing string darkens it at once (%.4f -> %.4f)",
                     (double)before, (double)after);
            check(name, after < before * 0.3f);
        }
        /* every model, every type, the corners: finite and bounded */
        {
            int ok = 1, ft, c, mdl;
            static const uint8_t CORNER[4][6] = {{0, 0, 0, 0, 0, 0}, {127, 127, 127, 127, 127, 127},
                                                 {0, 127, 0, 127, 0, 127}, {127, 0, 127, 0, 127, 0}};
            float pk = 0.0f;
            for (mdl = 0; mdl < NDM && ok; mdl++)
                for (ft = 0; ft < NDF && ok; ft++)
                    for (c = 0; c < 4 && ok; c++) {
                        kit_default();
                        key_model(0, mdl);
                        par[TP_DRUM(0, DP_FTYPE)] = (uint8_t)ft;
                        par[TP_DRUM(0, DP_CUT)] = CORNER[c][0];
                        par[TP_DRUM(0, DP_RES)] = CORNER[c][1];
                        par[TP_DRUM(0, DP_FENV)] = CORNER[c][2];
                        par[TP_DRUM(0, DP_DRIVE)] = CORNER[c][3];
                        par[TP_DRUM(0, DP_ATTACK)] = CORNER[c][4] / 2;
                        par[TP_DRUM(0, DP_DECAY)] = CORNER[c][5] ? 100 : 30;
                        nan_seen = 0;
                        h = one_hit(0, 127, 0, 0, 0, 0);
                        pk = fm_maxf(pk, h.peak);
                        if (nan_seen || h.peak > 1.5f || h.tend < 0.0f) {
                            printf("  %s, filter %d, corner %d: peak %.2f, nan %d, ends %.2f\n", DM_NAME[dm_row(mdl)], ft, c,
                                   (double)h.peak, nan_seen, (double)h.tend);
                            ok = 0;
                        }
                    }
            snprintf(name, sizeof name, "  every model x type x corner: finite, ends, peak %.2f (under 1.5)", (double)pk);
            check(name, ok);
        }
        kit_default();
#undef GRAB
    }

    printf("-- the sample model\n");
    {
        const smp_t *kick = smp_get(0);
        float t_root, t_up;
        kit_default();
        key_model(0, DM_SAMPLE);                          /* sample 0: the factory kick */
        h = one_hit(0, 127, 0, 0, 0, 0);
        t_root = h.tend;
        snprintf(name, sizeof name, "  the kick sample: peak %.1f dBFS, ends at %.3f s (its %.3f s)", (double)dbfs(h.peak),
                 (double)h.tend, (double)((float)kick->n / (float)kick->rate));
        check(name, dbfs(h.peak) > -14.0f && dbfs(h.peak) < -3.0f && fm_fabsf(h.tend - (float)kick->n / (float)kick->rate) < 0.01f);
        par[TP_DRUM(0, DP_K2)] = 76;                      /* +12 */
        h = one_hit(0, 127, 0, 0, 0, 0);
        t_up = h.tend;
        snprintf(name, sizeof name, "  pitch +12 plays it twice as fast: %.3f s", (double)t_up);
        check(name, fm_fabsf(t_up - t_root * 0.5f) < 0.01f);
        h = one_hit(0, 127, -12, 0, 0, 0);
        snprintf(name, sizeof name, "  and the hit's transpose -12 back at its rate: %.3f s", (double)h.tend);
        check(name, fm_fabsf(h.tend - t_root) < 0.01f);
        par[TP_DRUM(0, DP_K2)] = 64;
        par[TP_DRUM(0, DP_K3)] = 64;                      /* from the middle */
        h = one_hit(0, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  start 50 %%: half of it, %.3f s", (double)h.tend);
        check(name, fm_fabsf(h.tend - t_root * 0.5f) < 0.02f);
        par[TP_DRUM(0, DP_K3)] = 0;
        par[TP_DRUM(0, DP_DECAY)] = 40;
        h = one_hit(0, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  the key's decay 40 shortens it: ends at %.3f s", (double)h.tend);
        check(name, h.tend < t_root * 0.5f);
        par[TP_DRUM(0, DP_DECAY)] = 127;
        {   /* reverse: the kick backwards swells into its attack */
            static float buf[SR];
            int b, i, n = 0;
            float e0, e1;
            par[TP_DRUM(0, DP_K4)] = 1;
            drumline_init(dl, par);
            drumline_hit(dl, 0, 127, 0, 0, 0);
            for (b = 0; b < (int)(t_root * SR) / BLK; b++) {
                render();
                for (i = 0; i < BLK; i++)
                    buf[n++] = L[i];
            }
            e0 = rms_of(buf, n / 4);
            e1 = rms_of(buf + 3 * n / 4, n / 4);
            snprintf(name, sizeof name, "  reverse: quiet first, loud last (RMS %.4f -> %.4f)", (double)e0, (double)e1);
            check(name, e1 > e0 * 4.0f && !nan_seen);
            par[TP_DRUM(0, DP_K4)] = 0;
        }
        par[TP_DRUM(0, DP_K1)] = (uint8_t)(smp_factory() + 4);   /* a former user slot (user 5: none since Fiber Art
                                                                  * Task 3b) */
        h = one_hit(0, 127, 0, 0, 0, 0);
        check("  a former user slot is silent, the voice ends at once", h.peak == 0.0f && h.tend >= 0.0f && h.tend < 0.01f);
        par[TP_DRUM(0, DP_K1)] = (uint8_t)smp_slots();   /* (one past the core rows) */
        h = one_hit(0, 127, 0, 0, 0, 0);
        check("  past the core rows: silent too", h.peak == 0.0f && h.tend < 0.01f);
        {   /* a bank sample at its own rate: 0.4 s of noise-free tone at 11025 and at 32000 Hz lasts 0.4 s (the bank's
             * factory entry named as the first break plays on that row: the host builds the drums and cores in, so a
             * break's row is the one a bank entry reaches here) */
            static const int RT[2] = {11025, 32000};
            int k, ok = 1;
            for (k = 0; k < 2; k++) {
                bank_reset();
                bank_add(smp_name(SMP_BREAK), gen_tone, RT[k] * 2 / 5, 60, 0, RT[k]);
                bank_seal();
                bank_attach();
                smp_user_scan();
                par[TP_DRUM(0, DP_K1)] = (uint8_t)SMP_BREAK;
                h = one_hit(0, 127, 0, 0, 0, 0);
                if (fm_fabsf(h.tend - 0.4f) > 0.01f || h.peak < 0.05f) {
                    printf("  %d Hz: ends at %.3f s (0.400), peak %.2f\n", RT[k], (double)h.tend, (double)h.peak);
                    ok = 0;
                }
            }
            check("  a bank sample at 11025 / 32000 Hz plays its own length", ok);
            bank_detach();
            par[TP_DRUM(0, DP_K1)] = (uint8_t)smp_factory();
        }
        {   /* every factory sample, forward and back, pitched to the ends: finite, bounded (the gone rows 4..11, out of
             * the factory set since Fiber Art Task 2: silent, the voice ends at once) */
            int ok = 1, sm, rv, pt;
            for (sm = SMP_FACT_NSET; sm < SMP_BREAK; sm++) {
                par[TP_DRUM(0, DP_K1)] = (uint8_t)sm;
                h = one_hit(0, 127, 0, 0, 0, 0);
                if (h.peak != 0.0f || h.tend >= 0.01f) {
                    printf("  gone row %d (%s): peak %.2f ends %.2f\n", sm, smp_name(sm), (double)h.peak, (double)h.tend);
                    ok = 0;
                }
            }
            check("  the gone factory rows (4..11) play nothing", ok);
            ok = 1;
            for (sm = 0; sm < smp_factory(); sm++)
                for (rv = 0; rv < 2 && !(sm >= SMP_FACT_NSET && sm < SMP_BREAK); rv++)
                    for (pt = 40; pt <= 88; pt += 48) {
                        par[TP_DRUM(0, DP_K1)] = (uint8_t)sm;
                        par[TP_DRUM(0, DP_K4)] = (uint8_t)rv;
                        par[TP_DRUM(0, DP_K2)] = (uint8_t)pt;
                        nan_seen = 0;
                        h = one_hit(0, 127, 0, 0, 0, 0);
                        if (nan_seen || h.peak > 1.0f || h.peak < 0.01f || h.tend < 0.0f) {
                            printf("  sample %s reverse %d pitch %d: peak %.2f ends %.2f nan %d\n", smp_name(sm), rv, pt,
                                   (double)h.peak, (double)h.tend, nan_seen);
                            ok = 0;
                        }
                    }
            check("  every factory sample forward and reversed at -24 / +24: finite, in range, ends", ok);
        }
        kit_default();
    }

    printf("-- the dynamic filter\n");
    {
        int b;
        float pk_dry, pk_f, pk_lo, pk_hi, e_lo, e_hi;
        /* bypass: any other type leaves the sound as it was */
        h = one_hit(0, 127, 0, 0, 0, 0);
        pk_dry = h.peak;
        drumline_init(dl, par);
        drumline_filter(dl, FT_LP24, 127, 127, 127, 0);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        pk_f = 0.0f;
        for (b = 0; b < 300; b++) { render(); pk_f = fm_maxf(pk_f, blk_peak()); }
        check("type lp24 with every knob up: bypass, the kick unchanged", pk_f == pk_dry);
        /* neutral settings: close to dry */
        drumline_init(dl, par);
        drumline_filter(dl, FT_DYNAMIC, 0, 0, 0, 127);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        pk_f = 0.0f;
        for (b = 0; b < 300; b++) { render(); pk_f = fm_maxf(pk_f, blk_peak()); }
        check("dynamic at low cut 0, comp 0, drive 0, hi cut 127: within 1 dB of dry", fm_fabsf(dbfs(pk_f / pk_dry)) < 1.0f);
        /* the low cut at 2 kHz takes the kick down; the hi cut at 300 Hz takes the closed hat down */
        drumline_init(dl, par);
        drumline_filter(dl, FT_DYNAMIC, 127, 0, 0, 127);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        pk_lo = 0.0f;
        for (b = 0; b < 300; b++) { render(); pk_lo = fm_maxf(pk_lo, blk_peak()); }
        e_lo = 0.0f;
        drumline_init(dl, par);
        drumline_filter(dl, FT_DYNAMIC, 0, 0, 0, 0);
        drumline_hit(dl, 2, 127, 0, 0, 0);
        pk_hi = 0.0f;
        for (b = 0; b < 100; b++) { render(); pk_hi = fm_maxf(pk_hi, blk_peak()); }
        h2 = one_hit(2, 127, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  low cut 127 on the kick %.1f dB, hi cut 0 on the hat %.1f dB", (double)dbfs(pk_lo / pk_dry),
                 (double)dbfs(pk_hi / h2.peak));
        check(name, dbfs(pk_lo / pk_dry) < -12.0f && dbfs(pk_hi / h2.peak) < -12.0f);
        (void)e_lo; (void)e_hi;
        /* compression evens out: a velocity 40 kick and a 127 kick end up closer than 3:1 */
        drumline_init(dl, par);
        drumline_filter(dl, FT_DYNAMIC, 0, 127, 0, 127);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        pk_f = 0.0f;
        for (b = 0; b < 300; b++) { render(); pk_f = fm_maxf(pk_f, blk_peak()); }
        drumline_hit(dl, 0, 40, 0, 0, 0);
        pk_lo = 0.0f;
        for (b = 0; b < 300; b++) { render(); pk_lo = fm_maxf(pk_lo, blk_peak()); }
        h = one_hit(0, 40, 0, 0, 0, 0);
        snprintf(name, sizeof name, "  comp 127: kick 127 / 40 = %.1f dB apart (dry %.1f dB), output under 0 dBFS (%.2f)",
                 (double)dbfs(pk_f / pk_lo), (double)dbfs(pk_dry / h.peak), (double)pk_f);
        check(name, dbfs(pk_f / pk_lo) < dbfs(pk_dry / h.peak) - 3.0f && pk_f <= 1.0f && !nan_seen);
        /* drive: everything at once, eight voices, drive 127 and +20 dB on every key, stays under 1.0 */
        for (s = 0; s < DL_NSOUND; s++)
            par[TP_DRUM(s, DP_VOLUME)] = 127;
        drumline_init(dl, par);
        drumline_filter(dl, FT_DYNAMIC, 0, 127, 127, 127);
        pk_f = 0.0f;
        for (b = 0; b < 400; b++) {
            if (b % 20 == 0)
                for (s = 0; s < DL_NSOUND; s++)
                    drumline_hit(dl, s, 127, 0, 0, 0);
            render();
            pk_f = fm_maxf(pk_f, blk_peak());
        }
        snprintf(name, sizeof name, "  drive 127 + comp 127, eleven keys at +20 dB: peak %.2f, bounded by 1", (double)pk_f);
        check(name, pk_f <= 1.0f && pk_f > 0.3f && !nan_seen);
        for (s = 0; s < DL_NSOUND; s++)
            par[TP_DRUM(s, DP_VOLUME)] = VOL0;
    }

    printf("-- voices\n");
    {
        float lpk;
        int b;
        /* a retrigger uses the sound's own voice: the kick twice is one kick's level, not two */
        drumline_init(dl, par);
        drumline_hit(dl, 0, 127, 0, 0, 0);
        for (b = 0; b < 4; b++)
            render();
        drumline_hit(dl, 0, 127, 0, 0, 0);
        lpk = 0.0f;
        for (b = 0; b < 40; b++) {
            render();
            lpk = fm_maxf(lpk, blk_peak());
        }
        h = one_hit(0, 127, 0, 0, 0, 0);
        check("a sound retriggers its own voice (one kick's level)", lpk <= h.peak * 1.05f);

        /* all eleven at once, repeatedly: finite and bounded; the eighth takes the oldest voice */
        drumline_init(dl, par);
        lpk = 0.0f;
        nan_seen = 0;
        for (b = 0; b < 400; b++) {
            if (b % 20 == 0)
                for (s = 0; s < DL_NSOUND; s++)
                    drumline_hit(dl, s, 127, 0, 0, 0);
            render();
            for (i = 0; i < BLK; i++)
                lpk = fm_maxf(lpk, fm_fabsf(L[i]) + fm_fabsf(S1[i]));
        }
        printf("  eleven at once: peak %.2f\n", (double)lpk);
        check("eleven sounds hit together, 20 times: finite, under eight voices' worth", !nan_seen && lpk < 8.0f);
        drumline_choke(dl);
        for (b = 0; b < 40; b++)
            render();
        check("drumline_choke silences everything within 60 ms", !drumline_sounding(dl));
        check("drumline_hitv shows the last hit", drumline_hitv[0] == 255);
        /* two string keys share the two delay lines; a third takes the older's */
        for (s = 0; s < 3; s++)
            key_model(s, DM_RESO);
        drumline_init(dl, par);
        for (s = 0; s < 3; s++) {
            drumline_hit(dl, s, 127, s * 5, 0, 0);
            for (b = 0; b < 10; b++)
                render();
        }
        lpk = (float)drumline_sounding(dl);
        for (b = 0; b < 200; b++)
            render();
        check("three strings: finite, the third steals a delay line", !nan_seen && lpk > 0.0f);
        {   /* the strings and the 909 voices are every kit's (drumline.c dl_line, d9_slot): a second kit shares them */
            static uint8_t dbuf2[DRUMLINE_BYTES] __attribute__((aligned(8)));
            static uint8_t par2[NTP];
            drumline_t *dl2 = (drumline_t *)dbuf2;
            int n1, n2, ok;
            /* two strings on this kit, then one on the other: the oldest of this kit's ends */
            memcpy(par2, par, sizeof par2);
            drumline_init(dl, par);
            drumline_init(dl2, par2);
            drumline_hit(dl, 0, 127, 0, 0, 0);
            render();
            drumline_hit(dl, 1, 127, 5, 0, 0);
            render();
            drumline_hit(dl2, 2, 127, 10, 0, 0);
            render();
            n1 = drumline_voices(dl);
            n2 = drumline_voices(dl2);
            check("strings across kits: two at once in all, a third (another kit's) takes the oldest", n1 == 1 && n2 == 1);
            /* nine 909 hits over the two kits: eight sound, finite; then a kit set up again lets its slots go */
            kit_default();
            for (s = 0; s < 5; s++)
                key_model(s, DM_909KICK + s);
            memcpy(par2, par, sizeof par2);
            drumline_init(dl, par);
            drumline_init(dl2, par2);
            nan_seen = 0;
            for (s = 0; s < 5; s++) {
                drumline_hit(dl, s, 127, 0, 0, 0);
                drumline_hit(dl2, s, 100, 0, 0, 0);
                render();
                memset(L, 0, sizeof L); memset(R, 0, sizeof R); memset(S1, 0, sizeof S1); memset(S2, 0, sizeof S2);
                drumline_render(dl2, L, R, S1, S2, BLK);
            }
            n1 = drumline_voices(dl);
            n2 = drumline_voices(dl2);
            printf("  ten 909 hits over two kits: %d + %d sounding\n", n1, n2);
            ok = n1 + n2 == N909 && !nan_seen;
            drumline_init(dl2, par2);                     /* (its slots free: this kit's next hits take them) */
            for (s = 0; s < 2; s++)
                drumline_hit(dl, s, 127, 0, 0, 0);
            render();
            check("909s across kits: eight at once in all, finite; a kit set up again frees its slots",
                  ok && drumline_voices(dl) == 5 && !nan_seen);
            for (b = 0; b < 4 * SR / BLK; b++)          /* (the low tom's 1.7 s, the kick's 1.4) */
                render();
            check("the 909s end within 4 s", !drumline_sounding(dl));
            kit_default();
            drumline_init(dl, par);
        }
        kit_default();
    }

    printf("-- cost, instructions a sample (each model alone, then eight voices, then with the filter)\n");
    {
        static float l[256], r[256], a[256], b2[256];
        uint64_t i0, di;
        {
            int drumline_sizeof(void);
            printf("  drumline_t: %d of %d bytes\n", drumline_sizeof(), DRUMLINE_BYTES);
        }
        for (m = 0; m < NDM; m++) {
            key_model(0, m);
            if (m != DM_SAMPLE)
                par[TP_DRUM(0, DP_K2)] = 127;             /* (the sample's pitch stays at its own rate) */
            drumline_init(dl, par);
            drumline_hit(dl, 0, 127, 0, 0, 0);
            memset(l, 0, sizeof l);
            drumline_render(dl, l, r, a, b2, 256);
            i0 = instr_now();
            drumline_render(dl, l, r, a, b2, 256);
            drumline_render(dl, l, r, a, b2, 256);
            di = instr_now() - i0;
            printf("  %-10s %5.0f\n", DM_NAME[dm_row(m)], (double)di / 512.0);
        }
        kit_default();
        for (s = 0; s < DL_NSOUND; s++)
            par[TP_DRUM(s, DP_K2)] = 127;
        for (k = 0; k < 2; k++) {
            uint64_t total = 0, worst = 0;
            int blk;
            drumline_init(dl, par);
            if (k)
                drumline_filter(dl, FT_DYNAMIC, 64, 64, 64, 64);
            for (s = 0; s < 8; s++)
                drumline_hit(dl, s + 3, 127, 0, 0, 0);      /* clap .. fm, the open hat too */
            for (blk = 0; blk < 60; blk++) {
                memset(l, 0, sizeof l);
                i0 = instr_now();
                drumline_render(dl, l, r, a, b2, 256);
                di = instr_now() - i0;
                if (blk > 4) {
                    total += di;
                    if (di > worst)
                        worst = di;
                }
            }
            printf("  8 voices%s:  %5.0f mean, %5.0f worst block\n", k ? " + dynamic filter" : "",
                   (double)total / (55.0 * 256.0), (double)worst / 256.0);
            check(k ? "eight voices with the dynamic filter under 780 instructions a sample (the filter ~120)"
                    : "eight voices under 660 instructions a sample (80 a voice, the key stages neutral)",
                  total / (55 * 256) < (k ? 780u : 660u));
        }
        /* the key stages: every key through its filter (resonant, on the envelope), its drive, its decay; then
         * eight sample voices (the kick at its rate, and two octaves up) */
        int longest = 0;                                  /* (the factory row of the most samples: the stress's) */
        for (k = 1; k < smp_factory(); k++)
            if (smp_get(k) && !smp_hidden(k) && smp_get(k)->n > smp_get(longest)->n)
                longest = k;
        printf("  the longest factory sample: %s (%u samples)\n", smp_name(longest), (unsigned)smp_get(longest)->n);
        for (k = 0; k < 4; k++) {
            uint64_t total = 0, worst = 0;
            int blk;
            static const char *const WHAT[4] = {"8 voices, filter + env", "8 voices, filter + env + drive",
                                                "8 sample hits, 4 sound (at their rate)", "8 sample hits, 4 sound (+24 semitones)"};
            kit_default();
            for (s = 0; s < DL_NSOUND; s++) {
                par[TP_DRUM(s, DP_K2)] = 127;
                if (k < 2) {
                    par[TP_DRUM(s, DP_FTYPE)] = DF_LP;
                    par[TP_DRUM(s, DP_CUT)] = 70;
                    par[TP_DRUM(s, DP_RES)] = 80;
                    par[TP_DRUM(s, DP_FENV)] = 100;
                    par[TP_DRUM(s, DP_DECAY)] = 110;
                    par[TP_DRUM(s, DP_DRIVE)] = (uint8_t)(k == 1 ? 90 : 0);
                } else {
                    key_model(s, DM_SAMPLE);
                    par[TP_DRUM(s, DP_K1)] = (uint8_t)longest;   /* the longest factory sample (measured) */
                    par[TP_DRUM(s, DP_K2)] = (uint8_t)(k == 3 ? 88 : 64);
                }
            }
            drumline_init(dl, par);
            for (s = 0; s < 8; s++)
                drumline_hit(dl, s + 3, 127, 0, 0, 0);
            for (blk = 0; blk < 60; blk++) {
                memset(l, 0, sizeof l);
                i0 = instr_now();
                drumline_render(dl, l, r, a, b2, 256);
                di = instr_now() - i0;
                if (blk > 4) {
                    total += di;
                    if (di > worst)
                        worst = di;
                }
            }
            printf("  %-32s %5.0f mean, %5.0f worst block%s\n", WHAT[k], (double)total / (55.0 * 256.0),
                   (double)worst / 256.0, drumline_sounding(dl) ? "" : " (all ended)");
            if (k == 1)
                check("eight voices through filter, envelope and drive under 1000 instructions a sample",
                      total / (55 * 256) < 1000u);
            if (k == 2)
                check("sample voices (four at once: the caches) under 760 instructions a sample", total / (55 * 256) < 760u);
        }
        kit_default();
    }
    printf("%s\n", bad ? "DRUMLINE TESTS FAILED" : "drumline tests passed");
    return bad != 0;
}
