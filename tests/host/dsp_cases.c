/* SPDX-License-Identifier: MPL-2.0 */
/* The DSP's fingerprint cases (dsp_cases.h; up U12d: dsp_hash.c's list, apart from its driver, so the FM-1's self-test
 * runs the same): every synth engine through every filter type and character type, every factory preset, every drum
 * model through every key filter and the dynamic filter, every send effect and reverb mode, the master at its EQ /
 * compressor's settings, the packs' models. Each case renders into the driver's buffers (dc_mem_t) and hands every block
 * to case_out, then case_end; the driver hashes (dsp_hash.c: a 64-bit FNV-1a of the float bits, as before; --h32 and
 * the device: a 32-bit one). No stdio here: the names are made by hand, exactly as dsp_hash's snprintf made them.
 * Nothing here plays audio.
 *
 * One case at a time (dc_run, the device's slices): the list is walked from the start each time, every case before the
 * one asked for passed over (its name made, nothing rendered), so the cases' state carries as in one pass (dc_run_all)
 * when they are asked for in order. */
#if __has_include(<string.h>)
#include <string.h>
#else
/* the firmware toolchain is freestanding (app/seq/pattern.c): no string.h; the BSP links these two */
#include <stddef.h>
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
#endif
#include <stdint.h>
#include "dsp_cases.h"
#include "synth.h"
#include "drumline.h"
#include "fx.h"
#include "fastmath.h"
#include "bass303.h"                          /* the acid engine, on its own */
#include "d909.h"                             /* d909_res_get: the 909 cymbals' samples */
#include "pack.h"                             /* the pack voice's own cases (ps P2) */
#include "pack_photo.h"                       /* PhotoSynthesis' recipes' cases (ps P4) */
#define SMP_PKC_ONLY
#include "samples.h"                          /* PKC_* */

/* a call into the FM-1's RAM code (tools/size_fns.py: master_process, synth_note_on; a direct call from the flash does not
 * reach it): the device's driver defines it as engine.c's DSP_FAR; the host calls directly */
#ifndef DC_FAR
#define DC_FAR(fn) fn
#endif

#define N DC_N
static dc_mem_t M;
#define L (M.f[0])
#define R (M.f[1])
#define S1 (M.f[2])
#define S2 (M.f[3])
#define in (M.f[4])
#define P1 (M.f[5])
#define P2 (M.f[6])
#define M1 (M.f[7])
#define M2 (M.f[8])
#define BLK (N * (int)sizeof(float))

typedef struct {
    uint8_t par[NTRK + 1][NTP];               /* (+ the conductor's row: the shared LFO, off) */
    uint8_t dpar[NTP];
    bass303_t acid;
    smp_cache_t pkc, psc;                     /* (pk_case's, ps_case's: each its own, as their statics were) */
} dc_small_t;
#define SM ((dc_small_t *)M.small)
#define PAR (SM->par)
#define DPAR (SM->dpar)
#define ACID (SM->acid)
uint32_t dc_small_bytes(void) { return (uint32_t)sizeof(dc_small_t); }
#define S ((synth_t *)(void *)M.smem)
#define dl ((drumline_t *)(void *)M.dbuf)
#define fx ((fxslot_t *)(void *)M.fxb)
#define ms ((master_t *)(void *)M.msb)

/* ---- the walk: which case runs (dc_run) ---- */
enum { DC_ALL, DC_ONE, DC_COUNT, DC_NAME };
static int dc_mode, dc_want, dc_at;
static char dc_found[64];
static int dc_take(const char *name)          /* 1: this case runs now */
{
    int k = dc_at++;
    if (dc_mode == DC_ALL)
        return 1;
    if (dc_mode == DC_ONE)
        return k == dc_want;
    if (dc_mode == DC_NAME && k == dc_want) {
        size_t i;
        for (i = 0; name[i] && i + 1 < sizeof dc_found; i++)
            dc_found[i] = name[i];
        dc_found[i] = 0;
    }
    return 0;
}
static void out(const char *name) { case_end(name); }
static int dc_eq(const char *a, const char *b)   /* (the firmware's freestanding library has no string compare) */
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static int dc_pre(const char *s, const char *pre)
{
    while (*pre && *s == *pre)
        s++, pre++;
    return !*pre;
}
static void hash_buf(const char *name, const float *x, int n) { case_out(name, x, n); }

/* a division the compiler cannot turn into a 64-bit multiply by the reciprocal (the divisor read back through a volatile):
 * the device self-test's image keeps no 64-bit multiply of its own (the mul64 rule, base/tools/build.py; up U12d) */
static unsigned dc_div(unsigned a, unsigned b)
{
    volatile unsigned v = b;
    return a / v;
}
static unsigned dc_mod(unsigned a, unsigned b) { return a - b * dc_div(a, b); }

/* ---- names, as snprintf made them ---- */
static char nb[64];
static int nn;
static void nm_0(void) { nn = 0; nb[0] = 0; }
static void nm_s(const char *s)
{
    while (s && *s && nn + 1 < (int)sizeof nb)
        nb[nn++] = *s++;
    nb[nn] = 0;
}
static void nm_d(int v)                       /* %d */
{
    char t[12];
    int k = 0;
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    if (v < 0)
        nm_s("-");
    do {
        unsigned q = dc_div(u, 10u);
        t[k++] = (char)('0' + (u - 10u * q));
        u = q;
    } while (u && k < 11);
    while (k--) {
        char c[2] = {t[k], 0};
        nm_s(c);
    }
}

static uint32_t rng = 12345;
static float noise(void)
{
    rng = rng * 1664525u + 1013904223u;
    return (float)(int32_t)rng * (1.0f / 2147483648.0f);
}

/* ---- the synth ---- */
static void synth_blocks(const char *name, int nb_)
{
    int b;
    for (b = 0; b < nb_; b++) {
        memset(L, 0, BLK); memset(R, 0, BLK); memset(S1, 0, BLK); memset(S2, 0, BLK);
        synth_prepare(S, N);
        synth_render(S, NVOICE / 2, NVOICE, L, R, S1, S2, N);   /* (two ranges, as the two cores) */
        synth_render(S, 0, NVOICE / 2, L, R, S1, S2, N);
        hash_buf(name, L, N); hash_buf(name, R, N); hash_buf(name, S1, N); hash_buf(name, S2, N);
    }
}
static void synth_case(const char *name)
{
    int t;
    synth_init(S, PAR);
    synth_tempo(S, 120.0f);
    DC_FAR(synth_note_on)(S, 0, 48, 100, 0, 1);
    DC_FAR(synth_note_on)(S, 0, 55, 90, 0, 2);
    DC_FAR(synth_note_on)(S, 0, 63, 110, 0, 3);
    DC_FAR(synth_note_on)(S, 1, 36, 120, 0, 4);
    synth_blocks(name, 30);
    synth_lock(S, 0, TP_CUT, 20);                 /* a lock moves the filter */
    DC_FAR(synth_note_on)(S, 0, 72, 64, 0, 5);    /* a steal-free fifth note */
    synth_blocks(name, 20);
    synth_lock(S, 0, TP_CUT, LOCK_NONE);
    for (t = 1; t <= 5; t++)
        synth_note_off(S, t == 4 ? 1 : 0, (uint32_t)t);
    synth_blocks(name, 30);
    out(name);
}
/* a factory preset added after the cases were pinned (the song machine's, plan Task 8): left out of the pairs (their order
 * would shift every case after it), a case of its own instead */
static int preset_later(const char *name)
{
    static const char *const LATER[] = {"trap bass", "supersaw", "pumped sub"};
    for (unsigned i = 0; i < sizeof LATER / sizeof LATER[0]; i++)
        if (dc_eq(name, LATER[i]))
            return 1;
    return 0;
}
static void synth_cases(void)
{
    int e, ft, ct, k, nl, LL[NPRESETS];
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e) || eg_gone(e))       /* (sample and slice: removed, cut 1) */
            continue;
        for (ft = 0; ft < NFT; ft++)
            for (ct = 0; ct < NCT; ct++) {
                int t;
                if (ct_gone(ct))              /* (4, the ring: cut 2026-11-15, Task 18d; its 42 cases gone) */
                    continue;
                nm_0(); nm_s("synth "); nm_s(EG_NAME[e]); nm_s(" "); nm_d(ft); nm_s(" "); nm_d(ct);
                if (!dc_take(nb))
                    continue;
                for (t = 0; t < NTRK; t++)
                    sound_default(PAR[t], e);
                PAR[0][TP_FTYPE] = (uint8_t)ft;
                PAR[0][TP_RES] = 90;
                PAR[0][TP_FENV] = 100;
                PAR[0][TP_E1] = 90; PAR[0][TP_E2] = 30; PAR[0][TP_E3] = 100; PAR[0][TP_E4] = 110;
                PAR[0][TP_CTYPE] = (uint8_t)ct;
                PAR[0][TP_CAMT] = 90; PAR[0][TP_CTONE] = 70; PAR[0][TP_CMIX] = 110;
                PAR[0][TP_LTYPE] = LT_WAVE; PAR[0][TP_LDEST] = LD_FILTER; PAR[0][TP_LAMT] = 100;
                PAR[0][TP_SEND1] = 60; PAR[0][TP_SEND2] = 30;
                PAR[1][TP_FTYPE] = (uint8_t)dc_mod((unsigned)ft + 1u, NFT);
                synth_case(nb);
            }
    }
    /* the presets of the engines still offered (LL: every one since cut 1 removed sample and slice, 2026-11-04), each
     * paired with LL[(k + 7) % |LL|]: the pairing and the names by LL, so the cut moves no case */
    for (k = 0, nl = 0; k < NPRESETS; k++)
        if (!eg_gone(PRESETS[k].par[TP_ENGINE]) && !preset_later(PRESETS[k].name))
            LL[nl++] = k;
    for (k = 0; k < nl; k++) {
        int t;
        nm_0(); nm_s("preset "); nm_d(k); nm_s(" "); nm_s(PRESETS[LL[k]].name);
        if (!dc_take(nb))
            continue;
        for (t = 0; t < NTRK; t++)
            sound_default(PAR[t], EG_KNIT);
        memcpy(PAR[0], PRESETS[LL[k]].par, NTP_SOUND);
        memcpy(PAR[1], PRESETS[LL[(k + 7) % nl]].par, NTP_SOUND);
        synth_case(nb);
    }
    /* the presets added since (preset_later): each a case of its own after those, paired with LL[0], so no case above moves */
    for (k = 0; k < NPRESETS; k++) {
        int t;
        if (!preset_later(PRESETS[k].name))
            continue;
        nm_0(); nm_s("preset later "); nm_s(PRESETS[k].name);
        if (!dc_take(nb))
            continue;
        for (t = 0; t < NTRK; t++)
            sound_default(PAR[t], EG_KNIT);
        memcpy(PAR[0], PRESETS[k].par, NTP_SOUND);
        memcpy(PAR[1], PRESETS[LL[0]].par, NTP_SOUND);
        synth_case(nb);
    }
}

/* one knit track, eight notes started 10 ms apart with lengths 400, 80, 300, 60, 500, 200, 100, 250 ms: more than
 * NVOICE_TRK (6) at once, so the 7th and 8th starts take a voice from the others. The sequencer's G3 makes room by
 * the soonest end (its order of cuts); this case pins what the synth does with each note-on and note-off it gets, in
 * that time order, so a change to the steal choice moves the hash. Events fire at the block they fall in. */
static void steal_case(const char *name)
{
    static const int LEN[8] = {400, 80, 300, 60, 500, 200, 100, 250};
    int i, b, t;
    int done_on = 0, done_off = 0, off_t[8];
    if (!dc_take(name))
        return;
    for (t = 0; t < NTRK; t++)
        sound_default(PAR[t], EG_KNIT);
    synth_init(S, PAR);
    synth_tempo(S, 120.0f);
    for (i = 0; i < 8; i++)
        off_t[i] = 10 * i + LEN[i];
    for (b = 0; b < 200; b++) {                           /* 200 blocks of 256 at 44.1 kHz: about 1.16 s */
        int msn = (int)((float)b * (float)N * 1000.0f / SY_SR);
        while (done_on < 8 && 10 * done_on <= msn) {
            DC_FAR(synth_note_on)(S, 0, 48 + 3 * done_on, 100, 0, (uint32_t)done_on + 1u);
            done_on++;
        }
        for (i = 0; i < 8; i++)                           /* (an end before its start never fires: the lengths are >= 60) */
            if (i < done_on && off_t[i] >= 0 && off_t[i] <= msn) {
                synth_note_off(S, 0, (uint32_t)i + 1u);
                off_t[i] = -1;
                done_off++;
            }
        synth_blocks(name, 1);
    }
    (void)done_off;
    out(name);
}

/* ---- the drumline ---- */
static void drum_blocks(const char *name, int nb_)
{
    int b;
    for (b = 0; b < nb_; b++) {
        memset(L, 0, BLK); memset(R, 0, BLK); memset(S1, 0, BLK); memset(S2, 0, BLK);
        drumline_render(dl, L, R, S1, S2, 64);
        hash_buf(name, L, 64); hash_buf(name, R, 64); hash_buf(name, S1, 64); hash_buf(name, S2, 64);
    }
}
static void drum_cases(void)
{
    int m, f, s, k;
    for (m = 0; m < NDM; m++)
        for (f = 0; f < NDF + 1; f++) {
            nm_0(); nm_s("drum "); nm_s(DM_NAME[dm_row(m)]); nm_s(" "); nm_d(f);
            if (!dc_take(nb))
                continue;
            memset(DPAR, 0, sizeof DPAR);
            for (s = 0; s < DL_NSOUND; s++)
                for (k = 0; k < DP_N; k++)
                    DPAR[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
            DPAR[TP_R] = 64; DPAR[TP_S] = 20;
            for (s = 0; s < DL_NSOUND; s++) {         /* (the keys' own sends) */
                DPAR[TP_DRUM(s, DP_SEND1)] = 64;
                DPAR[TP_DRUM(s, DP_SEND2)] = 32;
            }
            DPAR[TP_DRUM(0, DP_MODEL)] = (uint8_t)m;
            for (k = 0; k < 4; k++)
                DPAR[TP_DRUM(0, DP_K1 + k)] = DM_DEFAULT[dm_row(m)][k];
            if (f < NDF) {
                DPAR[TP_DRUM(0, DP_FTYPE)] = (uint8_t)f;
                DPAR[TP_DRUM(0, DP_CUT)] = 60; DPAR[TP_DRUM(0, DP_RES)] = 80;
                DPAR[TP_DRUM(0, DP_FENV)] = 90; DPAR[TP_DRUM(0, DP_DRIVE)] = 70;
                DPAR[TP_DRUM(0, DP_ATTACK)] = 10; DPAR[TP_DRUM(0, DP_DECAY)] = 60;
            }
            drumline_init(dl, DPAR);
            if (f == NDF)
                drumline_filter(dl, FT_DYNAMIC, 40, 80, 70, 100);
            drumline_hit(dl, 0, 120, 0, 0, 0);
            drum_blocks(nb, 40);
            drumline_hit(dl, 0, 70, 5, 1, 0);
            drumline_hit(dl, 1, 100, 0, 0, 0);
            drumline_hit(dl, 2, 90, 0, 0, 1);
            drum_blocks(nb, 80);
            out(nb);
        }
}

/* ---- the effects and the master ---- */
/* the acid engine (dsp/bass303.c) on its own: each knob at its ends with the rest at their defaults, both waves,
 * the drives, the overload guard's lite mode, the pitch multiplier; a phrase of notes with accents and slides, a
 * rest long enough to go idle, a note after it */
static void acid_phrase(const char *name, int lite)
{
    static const int8_t NOTE[] = {36, 48, 39, 41, 36, 43, 46, 48}, ACC[] = {1, 0, 0, 1, 0, 0, 1, 0},
                        SLD[] = {0, 1, 0, 0, 1, 1, 0, 0};
    int i, b;
    float *abuf = M.abuf;
    bass303_set_lite(&ACID, lite);
    for (i = 0; i < 8; i++) {
        bass303_note_on(&ACID, NOTE[i], ACC[i], SLD[i]);
        for (b = 0; b < 20; b++) {
            if (b == 14 && !SLD[(i + 1) & 7])
                bass303_note_off(&ACID);
            bass303_render(&ACID, abuf, b & 1 ? 37 : 91);   /* (blocks not a multiple of the sub-blocks) */
            hash_buf(name, abuf, b & 1 ? 37 : 91);
        }
    }
    bass303_note_off(&ACID);
    for (b = 0; b < 200; b++) {                           /* past the idle hold-off (500 ms) */
        bass303_render(&ACID, abuf, 128);
        hash_buf(name, abuf, 128);
    }
    bass303_note_on(&ACID, 40, 1, 0);
    for (b = 0; b < 40; b++) {
        bass303_render(&ACID, abuf, 128);
        hash_buf(name, abuf, 128);
    }
}
static void acid_case(const char *name, int k, int v, int wave, int drv, float pmul)
{
    char nm[64];
    int lite;
    for (lite = 0; lite < 2; lite++) {
        nm_0(); nm_s("acid "); nm_s(name); nm_s(lite ? " lite" : "");
        memcpy(nm, nb, sizeof nm);
        if (!dc_take(nm))
            continue;
        bass303_init(&ACID);
        bass303_set(&ACID, BASS303_WAVE, wave);
        bass303_set(&ACID, BASS303_DRVTYPE, drv);
        bass303_set(&ACID, BASS303_DRIVE, drv ? 90 : 0);
        if (k >= 0)
            bass303_set(&ACID, k, v);
        bass303_pitch(&ACID, pmul);
        acid_phrase(nm, lite);
        out(nm);
    }
}
static void acid_cases(void)
{
    static const char *const DRV[] = {"off", "soft", "rat"};
    char name[64];
    int w, d, k;
    for (w = 0; w < 2; w++)
        for (d = 0; d < 3; d++) {
            nm_0(); nm_s(w ? "sqr" : "saw"); nm_s(" "); nm_s(DRV[d]);
            memcpy(name, nb, sizeof name);
            acid_case(name, -1, 0, w, d, 1.0f);
            for (k = 0; k < BASS303_NPARAMS; k++) {
                if (k == BASS303_WAVE || k == BASS303_DRVTYPE)
                    continue;
                nm_0(); nm_s(w ? "sqr" : "saw"); nm_s(" "); nm_s(DRV[d]); nm_s(" k"); nm_d(k); nm_s(" 0");
                memcpy(name, nb, sizeof name);
                acid_case(name, k, 0, w, d, 1.0f);
                nm_0(); nm_s(w ? "sqr" : "saw"); nm_s(" "); nm_s(DRV[d]); nm_s(" k"); nm_d(k); nm_s(" max");
                memcpy(name, nb, sizeof name);
                acid_case(name, k, bass303_max(k), w, d, 1.0f);
            }
            nm_0(); nm_s(w ? "sqr" : "saw"); nm_s(" "); nm_s(DRV[d]); nm_s(" pitch 0.5");
            memcpy(name, nb, sizeof name);
            acid_case(name, -1, 0, w, d, 0.5f);
            nm_0(); nm_s(w ? "sqr" : "saw"); nm_s(" "); nm_s(DRV[d]); nm_s(" pitch 1.5");
            memcpy(name, nb, sizeof name);
            acid_case(name, -1, 0, w, d, 1.4983f);
        }
}

/* the 909 cymbals on their samples (the resource region as the FM-1 holds it: the driver's reader, dc_mem_t res909):
 * each through every shape, with and without drive, at the pitch's ends and middle, to past its envelope's end and hit
 * again */
static void smp_cases(void)
{
    static const uint8_t PITCH[] = {0, 64, 127}, DRIVE[] = {0, 90};
    int m, sh, d, pt, s, k;
    d909_res_get = M.res909;
    for (m = DM_909CH; m <= DM_909CRASH; m++)
        for (sh = 0; sh < 7; sh++)
            for (d = 0; d < 2; d++)
                for (pt = 0; pt < 3; pt++) {
                    nm_0(); nm_s("909 "); nm_s(DM_NAME[dm_row(m)]); nm_s(" shape "); nm_d(sh); nm_s(" drive ");
                    nm_d(DRIVE[d]); nm_s(" pitch "); nm_d(PITCH[pt]);
                    if (!dc_take(nb))
                        continue;
                    memset(DPAR, 0, sizeof DPAR);
                    for (s = 0; s < DL_NSOUND; s++)
                        for (k = 0; k < DP_N; k++)
                            DPAR[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
                    DPAR[TP_R] = 64;                  /* (the kit's length 1x) */
                    DPAR[TP_DRUM(0, DP_MODEL)] = (uint8_t)m;
                    DPAR[TP_DRUM(0, DP_K1)] = PITCH[pt];
                    DPAR[TP_DRUM(0, DP_K2)] = DM_DEFAULT[dm_row(m)][1];
                    DPAR[TP_DRUM(0, DP_K3)] = DRIVE[d];
                    DPAR[TP_DRUM(0, DP_K4)] = (uint8_t)sh;   /* (a list: its index) */
                    drumline_init(dl, DPAR);
                    drumline_hit(dl, 0, 120, 0, 0, 0);
                    drum_blocks(nb, m >= DM_909RIDE ? 2200 : 700);
                    drumline_hit(dl, 0, 90, 0, 0, 0);
                    drum_blocks(nb, 300);
                    out(nb);
                }
    d909_res_get = 0;
}

static void fx_cases(void)
{
    int t, b, i, v;
    static const uint8_t mid[4] = {64, 64, 64, 64}, hi[4] = {120, 110, 20, 100};
    for (t = 0; t < NFXPICK; t++)
        for (v = 0; v < 3 && t != FXT_PHASER; v++) {     /* (the phaser: cut 2026-11-04, its pick loads as the chorus) */
            nm_0(); nm_s("fx "); nm_s(fx_pick_name(t)); nm_s(" "); nm_d(v);
            if (!dc_take(nb))
                continue;
            fx_init(fx, M.dly_l, M.dly_r, M.rv);
            fx_tempo(fx, 120.0f);
            fx_set(fx, t, v == 0 ? (t >= FXT_REVERB ? RV_SPU_DEFAULT : FXT_DEFAULT[t]) : v == 1 ? mid : hi);
            if (v == 2)
                fx_filter(fx, 30, 90);
            rng = 777;
            for (b = 0; b < 320; b++) {                 /* (an SPU mode clears its area first) */
                for (i = 0; i < N; i++)
                    in[i] = b >= 150 && b < 170 ? 0.4f * noise() : 0.0f;
                memset(L, 0, BLK); memset(R, 0, BLK);
                fx_process(fx, in, L, R, dc_mod((unsigned)b, 3u) ? N : 100);
                hash_buf(nb, L, N); hash_buf(nb, R, N);
            }
            out(nb);
        }
}
static void master_case(const char *name, const int *set)
{
    int b, i;
    if (!dc_take(name))
        return;
    master_init(ms);
    for (i = 0; set[i] >= 0; i += 2)
        master_set(ms, set[i], set[i + 1]);
    rng = 99;
    for (b = 0; b < 200; b++) {
        float g = b < 100 ? 0.5f : b < 150 ? 1.5f : 0.05f;      /* quiet, loud (the limiter), soft */
        for (i = 0; i < N; i++) {
            P1[i] = g * noise(); P2[i] = g * noise();
            M1[i] = g * fm_sin_turns((float)(b * N + i) * (110.0f / 44100.0f)); M2[i] = g * noise();
        }
        memset(L, 0, BLK); memset(R, 0, BLK);    /* (a short block leaves the rest: not the last case's) */
        DC_FAR(master_process)(ms, P1, P2, M1, M2, L, R, dc_mod((unsigned)b, 5u) ? N : 77);
        hash_buf(name, L, N); hash_buf(name, R, N);
    }
    out(name);
}
static void master_cases(void)
{
    static const int off[] = {-1};
    static const int full[] = {MS_EQ_LO, 100, MS_EQ_MID, 20, MS_EQ_HI, 90, MS_COMP, 127,
                               MS_PERC, 80, MS_MEL, 120, MS_LEVEL, 110, -1};
    static const int eq[] = {MS_EQ_LO, 80, MS_COMP, 80, -1};
    static const int lev[] = {MS_PERC, 30, MS_MEL, 127, MS_LEVEL, 127, MS_COMP, 40, -1};
    master_case("master off", off);
    master_case("master eq comp levels 127", full);
    master_case("master eq comp", eq);
    master_case("master levels comp", lev);
    {   /* (up U15d: the colour's types, before c9c4274's tape wow; upstream's dsp_hash cases) */
        static const int tape[] = {MS_CTYPE, MC_TAPE, MS_CAMT, 90, MS_CTONE, 60, MS_CMIX, 127, -1};
        static const int tape2[] = {MS_CTYPE, MC_TAPE, MS_CAMT, 20, MS_CTONE, 110, MS_CMIX, 70, MS_COMP, 50, -1};
        static const int smp[] = {MS_CTYPE, MC_SAMPLER, MS_CAMT, 90, MS_CTONE, 40, MS_CMIX, 127, -1};
        static const int smp2[] = {MS_CTYPE, MC_SAMPLER, MS_CAMT, 30, MS_CTONE, 100, MS_CMIX, 64, -1};
        master_case("master color tape", tape);
        master_case("master color tape 2", tape2);
        master_case("master color sampler", smp);
        master_case("master color sampler 2", smp2);
    }
}

/* ---- the packs' models (appended: Fiber Art Task 5 on; built live, dsp_hash.sh): the sewing machine on key 0 (gated
 * unless said), its defaults or a corner, held 0.8 s at 120 BPM then released, the kit's other keys hit beside it ---- */
#if MOD_FIBER && FIBER_LIVE
static void sew_case(const char *name, int mode, int rate, int sync, int hum, int click, int weight, int wobble, int pitch,
                     int sg, int choke)
{
    int s, k;
    if (!dc_take(name))
        return;
    memset(DPAR, 0, sizeof DPAR);
    for (s = 0; s < DL_NSOUND; s++)
        for (k = 0; k < DP_N; k++)
            DPAR[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
    DPAR[TP_R] = 64; DPAR[TP_S] = 20;
    DPAR[TP_DRUM(0, DP_MODEL)] = DM_SEW;
    DPAR[TP_DRUM(0, DP_MODE)] = (uint8_t)mode;
    DPAR[TP_DRUM(0, DP_K1)] = (uint8_t)rate;
    DPAR[TP_DRUM(0, DP_K2)] = (uint8_t)sync;
    DPAR[TP_DRUM(0, DP_K3)] = (uint8_t)hum;
    DPAR[TP_DRUM(0, DP_K4)] = (uint8_t)click;
    DPAR[TP_DRUMX(0, 0)] = (uint8_t)weight;
    DPAR[TP_DRUMX(0, 1)] = (uint8_t)wobble;
    DPAR[TP_DRUMX(0, 2)] = (uint8_t)pitch;
    drumline_tempo(120.0f);
    drumline_init(dl, DPAR);
    drumline_hit(dl, 0, 120, 0, sg, 0);
    drum_blocks(name, 200);
    drumline_hit(dl, 1, 100, 0, 0, 0);
    drum_blocks(name, 350);
    if (choke)
        drumline_choke(dl);
    else
        drumline_release(dl, 0);
    drum_blocks(name, 300);
    out(name);
}
/* (appended: Fiber Art Task 6) the scissors, the punch, the knitting needles on key 0: the mode and knobs 1..4 as
 * given, hit, the kit's snare beside it, released at 0.3 s, 1.2 s in all */
static void fa_case_sg(const char *name, int model, int mode, int k1, int k2, int k3, int k4, int sg)
{
    int s, k;
    if (!dc_take(name))
        return;
    memset(DPAR, 0, sizeof DPAR);
    for (s = 0; s < DL_NSOUND; s++)
        for (k = 0; k < DP_N; k++)
            DPAR[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
    DPAR[TP_R] = 64; DPAR[TP_S] = 20;
    DPAR[TP_DRUM(0, DP_MODEL)] = (uint8_t)model;
    DPAR[TP_DRUM(0, DP_MODE)] = (uint8_t)mode;
    DPAR[TP_DRUM(0, DP_K1)] = (uint8_t)k1;
    DPAR[TP_DRUM(0, DP_K2)] = (uint8_t)k2;
    DPAR[TP_DRUM(0, DP_K3)] = (uint8_t)k3;
    DPAR[TP_DRUM(0, DP_K4)] = (uint8_t)k4;
    drumline_tempo(120.0f);
    drumline_init(dl, DPAR);
    drumline_hit(dl, 0, 120, 0, sg, 0);
    drum_blocks(name, 100);
    drumline_hit(dl, 1, 100, 0, 0, 0);
    drum_blocks(name, 107);
    drumline_release(dl, 0);
    drum_blocks(name, 620);
    out(name);
}
static void fa_case(const char *name, int model, int mode, int k1, int k2, int k3, int k4)
{
    fa_case_sg(name, model, mode, k1, k2, k3, k4, 0);
}
static void pack_cases6(void)
{
    fa_case("scissors defaults", DM_SCISSORS, PM_ONESHOT, 0, 64, 64, 64);
    fa_case("scissors long cut", DM_SCISSORS, PM_ONESHOT, 127, 64, 64, 64);
    fa_case("scissors silk bright", DM_SCISSORS, PM_ONESHOT, 40, 127, 0, 64);
    fa_case("scissors denim dull low", DM_SCISSORS, PM_ONESHOT, 40, 0, 127, 0);
    fa_case("scissors corners hi", DM_SCISSORS, PM_GATED, 127, 127, 127, 127);
    fa_case("punch defaults", DM_PUNCH, PM_ONESHOT, 64, 64, 32, 64);
    fa_case("punch no crack", DM_PUNCH, PM_ONESHOT, 64, 0, 32, 64);
    fa_case("punch corners hi", DM_PUNCH, PM_ONESHOT, 127, 127, 127, 127);
    fa_case("punch corners lo", DM_PUNCH, PM_ONESHOT, 0, 0, 0, 0);
    fa_case("punch loop", DM_PUNCH, PM_LOOP, 64, 64, 32, 64);
    fa_case("knit defaults", DM_KNIT, PM_ONESHOT, 64, 64, 0, 64);
    fa_case("knit wood pair slow", DM_KNIT, PM_ONESHOT, 0, 0, 1, 64);
    fa_case("knit metal pair fast", DM_KNIT, PM_ONESHOT, 127, 127, 1, 127);
    fa_case("knit corners lo", DM_KNIT, PM_ONESHOT, 0, 0, 0, 0);
    fa_case_sg("scissors long cut short step", DM_SCISSORS, PM_GATED, 127, 100, 64, 30, DL_HIT_SHORT);   /* (fix 1) */
    fa_case_sg("knit pair generator", DM_KNIT, PM_LOOP, 64, 0, 1, 64, DL_HIT_GEN);
    /* (appended: P3) held scissors cut at their speed, held needles knit, until the release at 0.3 s */
    fa_case("scissors held slow", DM_SCISSORS, PM_GATED, 0, 64, 64, 64);
    fa_case("scissors held fast low", DM_SCISSORS, PM_GATED, 127, 100, 96, 0);
    fa_case_sg("scissors loop generator", DM_SCISSORS, PM_LOOP, 64, 64, 64, 64, DL_HIT_GEN);
    fa_case("knit single held", DM_KNIT, PM_GATED, 64, 127, 0, 64);
    fa_case("knit pair held fast", DM_KNIT, PM_LOOP, 127, 0, 1, 64);
}
static void pack_cases(void)
{
    sew_case("sew defaults", PM_GATED, 64, 0, 64, 64, 64, 16, 64, 0, 0);
    sew_case("sew heavy", PM_GATED, 64, 0, 64, 64, 0, 16, 64, 0, 0);
    sew_case("sew light fast", PM_GATED, 110, 0, 90, 100, 127, 40, 64, 0, 0);
    sew_case("sew sync 1/16", PM_GATED, 40, 1, 64, 64, 64, 16, 64, 0, 0);
    sew_case("sew sync 1/8T", PM_GATED, 88, 1, 64, 64, 0, 127, 0, 0, 0);
    sew_case("sew one-shot", PM_ONESHOT, 64, 0, 64, 64, 64, 16, 64, 0, 0);
    sew_case("sew short", PM_GATED, 64, 0, 64, 64, 64, 16, 64, DL_HIT_SHORT, 0);
    sew_case("sew generator", PM_GATED, 127, 0, 64, 64, 64, 16, 64, DL_HIT_GEN, 0);
    sew_case("sew corners hi", PM_LOOP, 127, 0, 127, 127, 127, 127, 127, 0, 0);
    sew_case("sew corners lo", PM_GATED, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    sew_case("sew choke", PM_GATED, 98, 0, 64, 64, 64, 16, 64, 0, 1);
    pack_cases6();
}
/* (appended: ps P2) the pack voice's own features (pack.h: swing, lastb, laststrike, the motor's glide from
 * motor_hz0, pk_release_last, the long divisions), on a bare voice: 1.5 s of 64-sample blocks, held for the first
 * 0.8 s (pk_release_last there when asked), the cache its own */
static void pk_case(const char *name, const pk_patch_t *p, int rel)
{
    smp_cache_t *c = &SM->pkc;
    pk_voice_t v;
    float x[64];
    if (!dc_take(name))
        return;
    smp_cache_reset(c);
    pk_start(&v, p, 120.0f, 7);
    for (int b = 0; b < 1034; b++) {
        if (rel && b == 551)
            pk_release_last(&v);
        memset(x, 0, sizeof x);
        pk_render(&v, c, 120.0f, b < 551, x, 64);
        hash_buf(name, x, 64);
    }
    out(name);
}
static pk_patch_t pk_base(void)
{
    pk_patch_t p;
    memset(&p, 0, sizeof p);
    p.core_a = PKC_STITCH_H;
    p.core_b = PKC_STITCH_L;
    p.core_gain = 0.5f;
    p.b_gain = 1.0f;
    p.train.rate_hz = 6.0f;
    p.motor_hz = 300.0f;
    p.res_hz = 2500.0f;
    p.res_q = 20.0f;
    p.noise_hz = 4000.0f;
    p.noise_bw = 0.5f;
    p.noise_len = 0.02f;
    p.thump_hz = 120.0f;
    p.thump_drop = 1.5f;
    p.thump_len = 0.06f;
    return p;
}
static void pk_feature_cases(void)
{
    pk_patch_t p = pk_base();
    p.train.alt = 1;                              /* a motor-drive burst: frames at 6 Hz, a to b a fifth of it */
    p.swing = 0.2f;
    p.thump_gain = 0.2f;
    pk_case("pk swing burst", &p, 0);
    p.train.div = 2;                              /* synced: 1/8 frames, b at 0.7 */
    p.swing = 0.7f;
    pk_case("pk swing sync", &p, 0);
    p = pk_base();                                /* the flash: pop, the whine gliding up through the gap, silent b */
    p.core_b = -1;
    p.lastb = 1;
    p.train.count = 2;
    p.train.rate_hz = 1.25f;
    p.motor_gain = 0.25f;
    p.motor_hz = 6500.0f;
    p.motor_hz0 = 1600.0f;
    p.mglide_s = 0.27f;
    p.motor_rel = 0.08f;
    pk_case("pk flash whine", &p, 0);
    p.train.div = 9;                              /* synced to 2 beats, let go at 0.8 s: the whine ends early */
    pk_case("pk flash 2 beats released", &p, 1);
    p.train.div = 10;
    pk_case("pk flash 4 beats", &p, 0);
    p = pk_base();                                /* the film advance: ratchet clicks, the stop and the tink last */
    p.core_b = PKC_PUNCH_A;
    p.lastb = 1;
    p.laststrike = 1;
    p.train.count = 12;
    p.train.rate_hz = 35.0f;
    p.train.jitter = 0.1f;
    p.noise_gain = 0.15f;
    p.res_gain = 0.2f;
    p.thump_gain = 0.15f;
    p.motor_gain = 0.1f;
    pk_case("pk advance lastb laststrike", &p, 0);
    p = pk_base();                                /* the rewind: a held crank, released: the zip within 5 ms */
    p.core_b = PKC_PUNCH_A;
    p.lastb = 1;
    p.train.rate_hz = 3.2f;
    p.noise_gain = 0.2f;
    p.motor_gain = 0.15f;
    p.motor_hz = 400.0f;
    p.motor_hz0 = 220.0f;
    p.mglide_s = 1.0f;
    pk_case("pk rewind release_last", &p, 1);
}
#endif

/* (appended: ps P4) PhotoSynthesis' shutter and flash recipes (pack_photo.c photo_patch) on a bare voice, as the
 * drumline plays them (built here with PhotoSynthesis held: its glue copied): 1.5 s of 64-sample blocks at 120 BPM,
 * the cache its own; held: let go at 0.8 s (the shutter's pk_finish_pair, the bulb's and the gated flash's
 * pk_release_last, drumline.c photo_release); the flash's patch again at its whine (photo_pre_s, drumline.c
 * photo_whine). (appended: ps P5) the advance and the rewind: a hit not held the unit (drumline.c start: the rewind's
 * lastb off), the advance's gaps (drumline.c photo_adv, photo_adv_gap: the draw 11; synced too since ps P5 fix 1), the
 * rewind's zip at the release (drumline_release: its patch again not held, then pk_release_last with lastb) */
#if MOD_PHOTO
static void ps_case(const char *name, int model, const int kn[8], int vel, int held)
{
    smp_cache_t *c = &SM->psc;
    pk_voice_t v;
    pk_patch_t p;
    float k[8], x[64];
    photo_cx_t cx = {120.0f, 0.0f, (uint8_t)vel, (uint8_t)held};
    uint32_t pre;
    uint8_t key[DP_N] = {0}, kx[4];
    if (!dc_take(name))
        return;
    for (int i = 0; i < 8; i++)
        k[i] = (float)kn[i] * (1.0f / 127.0f);
    for (int i = 0; i < 4; i++) {
        key[DP_K1 + i] = (uint8_t)kn[i];
        kx[i] = (uint8_t)kn[4 + i];
    }
    photo_patch(model, k, 0.0f, &cx, &p);
    if (!held && !p.train.count) {               /* (ps P5: the unit hit; the rewind's one half-turn, no zip) */
        p.train.count = p.train.unit ? p.train.unit : 1;
        if (model == DM_REWIND)
            p.lastb = 0;
    }
    smp_cache_reset(c);
    pk_start(&v, &p, 120.0f, 11);
    pre = (uint32_t)(photo_pre_s(v.per * (1.0f / 44100.0f)) * 44100.0f);
    for (int b = 0; b < 1034; b++) {
        uint32_t t = (uint32_t)b * 64u;
        if (model == DM_FLASH && t < pre && t + 64u >= pre && (v.flags & PKF_TRAIN)) {
            cx.t = (float)pre * (1.0f / 44100.0f);
            photo_patch(model, k, 0.0f, &cx, &p);
            pk_update(&v, &p, 120.0f);
        }
        if (model == DM_ADVANCE && pk_onset_due(&v, 64))
            v.per = photo_adv_gap(key, kx, v.events + 1, v.count, 11u, 120.0f, ((float)t + v.left) * (1.0f / 44100.0f)) *
                    44100.0f;
        if (held && b == 551) {
            if (model == DM_REWIND && (v.shape & PKS_LASTB)) {   /* (ps P5 fix 1: the patch again, not held) */
                cx.held = 0;
                cx.t = (float)t * (1.0f / 44100.0f);
                photo_patch(model, k, 0.0f, &cx, &p);
                pk_update(&v, &p, 120.0f);
                pk_release_last(&v);
            } else if (model == DM_FLASH)
                pk_release_last(&v);
            else if (model == DM_SHUTTER) {
                pk_finish_pair(&v);
                if (photo_speed_band(kn[0]) == PS_BULB && (v.flags & PKF_BNEXT))
                    pk_release_last(&v);
            }
        }
        memset(x, 0, sizeof x);
        pk_render(&v, c, 120.0f, held && b < 551, x, 64);
        hash_buf(name, x, 64);
    }
    out(name);
}
static void ps_cases(void)
{
    static const int SLR[8] = {48, 110, 90, 64, 48, 0, 0, 0}, RF[8] = {30, 20, 0, 72, 48, 0, 0, 0};
    static const int SYNC[8] = {48, 110, 90, 64, 40, 1, 0, 0}, BULB[8] = {127, 110, 90, 64, 48, 0, 0, 0};
    static const int SPEED[8] = {96, 76, 80, 0, 64, 0, 0, 0}, FSYNC[8] = {96, 40, 80, 0, 64, 1, 0, 0};
    static const int FBULB[8] = {0, 76, 100, 90, 58, 0, 0, 0}, CHI[8] = {127, 127, 127, 127, 127, 1, 127, 127};
    ps_case("ps shutter SLR 1/60", DM_SHUTTER, SLR, 120, 0);
    ps_case("ps shutter rangefinder 1/250", DM_SHUTTER, RF, 120, 0);
    ps_case("ps shutter SLR vel 40", DM_SHUTTER, SLR, 40, 0);
    ps_case("ps shutter burst 5 fps", DM_SHUTTER, SLR, 120, 1);
    ps_case("ps shutter burst sync 1/16", DM_SHUTTER, SYNC, 120, 1);
    ps_case("ps shutter bulb", DM_SHUTTER, BULB, 120, 1);
    ps_case("ps shutter corners hi held", DM_SHUTTER, CHI, 127, 1);
    ps_case("ps flash speedlight", DM_FLASH, SPEED, 120, 0);
    ps_case("ps flash speedlight vel 40", DM_FLASH, SPEED, 40, 0);
    ps_case("ps flash sync 1/4 gated", DM_FLASH, FSYNC, 120, 1);
    ps_case("ps flash bulb", DM_FLASH, FBULB, 120, 0);
    ps_case("ps flash corners hi", DM_FLASH, CHI, 127, 0);
    {   /* (ps P5) the spec's variants: thumb lever, motor winder; hand crank, motor rewind (synced) */
        static const int ADV[8] = {56, 64, 80, 64, 0, 0, 0, 0}, WIND[8] = {21, 117, 30, 75, 90, 0, 0, 0};
        static const int RUFF[8] = {56, 48, 80, 64, 0, 1, 0, 0}, CRANK[8] = {49, 0, 80, 100, 0, 30, 64, 0};
        static const int MREW[8] = {40, 1, 40, 90, 85, 16, 80, 0}, REL0[8] = {49, 0, 80, 0, 0, 30, 64, 0};
        ps_case("ps advance thumb lever", DM_ADVANCE, ADV, 120, 0);
        ps_case("ps advance thumb lever vel 40", DM_ADVANCE, ADV, 40, 0);
        ps_case("ps advance motor winder", DM_ADVANCE, WIND, 120, 0);
        ps_case("ps advance synced 1/8", DM_ADVANCE, RUFF, 120, 0);
        ps_case("ps advance corners hi", DM_ADVANCE, CHI, 127, 0);
        ps_case("ps rewind hand crank held", DM_REWIND, CRANK, 120, 1);
        ps_case("ps rewind motor rewind held", DM_REWIND, MREW, 120, 1);
        ps_case("ps rewind release 0 held", DM_REWIND, REL0, 120, 1);
        ps_case("ps rewind tap", DM_REWIND, CRANK, 120, 0);
        ps_case("ps rewind corners hi held", DM_REWIND, CHI, 127, 1);
    }
}
#endif

/* up U6-U7 fix (U7 review M2): the cane same-pitch re-strike (upstream fdd1379, up U7). The cane preset on track 0,
 * note 60 held, struck again at 120 ms (the old voice choked: its 8 ms release; the new note a voice of its own), both let
 * go at 800 ms, 1.2 s in all. Appended after every other case, so none of them moves (the ref gains this one line) */
static void cane_restrike_case(const char *name)
{
    int t, k, b, nbk = (int)(1.2f * SY_SR) / N, b2 = (int)(0.120f * SY_SR) / N, b3 = (int)(0.800f * SY_SR) / N;
    if (!dc_take(name))
        return;
    for (t = 0; t < NTRK; t++)
        sound_default(PAR[t], EG_KNIT);
    for (k = 0; k < NPRESETS && !dc_eq(PRESETS[k].name, "cane"); k++)
        ;
    if (k == NPRESETS) {
        case_note(name, "no cane preset");
        return;
    }
    memcpy(PAR[0], PRESETS[k].par, NTP_SOUND);
    synth_init(S, PAR);
    synth_tempo(S, 120.0f);
    DC_FAR(synth_note_on)(S, 0, 60, 100, 0, 1);
    for (b = 0; b < nbk; b++) {
        if (b == b2)
            DC_FAR(synth_note_on)(S, 0, 60, 100, 0, 2);
        if (b == b3) {
            synth_note_off(S, 0, 1);
            synth_note_off(S, 0, 2);
        }
        synth_blocks(name, 1);
    }
    out(name);
}

/* up U12d (tests/host/dsp_hash.c --ulp: the divergence list): the state a case's DSP carries from block to block, by
 * the case's name (0, 0: on the stack, out of reach: the pack voices') */
void dc_state(const char *name, void **p, uint32_t *n)
{
    static const struct { const char *pre; int what; } K[] = {{"synth ", 0}, {"preset ", 0}, {"steal", 0},
        {"drum ", 1}, {"909 ", 1}, {"sew ", 1}, {"scissors ", 1}, {"punch ", 1}, {"knit ", 1}, {"acid ", 2},
        {"fx ", 3}, {"master ", 4}};
    *p = 0;
    *n = 0;
    for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++)
        if (dc_pre(name, K[i].pre)) {
            switch (K[i].what) {
            case 0: *p = M.smem, *n = SYNTH_BYTES; break;
            case 1: *p = M.dbuf, *n = DRUMLINE_BYTES; break;
            case 2: *p = &ACID, *n = (uint32_t)sizeof ACID; break;
            case 3: *p = M.fxb, *n = FXSLOT_BYTES; break;
            default: *p = M.msb, *n = MASTER_BYTES; break;
            }
            return;
        }
}

/* the list, in dsp_hash's order */
static void dc_walk(void)
{
    dc_at = 0;
    d909_res_get = 0;                            /* (as a fresh dsp_hash: the reader is smp_cases' alone) */
    synth_cases();
    steal_case("steal");
    drum_cases();
    smp_cases();
    acid_cases();
    fx_cases();
    master_cases();
#if MOD_FIBER && FIBER_LIVE
    pack_cases();
    pk_feature_cases();
#endif
#if MOD_PHOTO
    ps_cases();
#endif
    cane_restrike_case("synth cane restrike");   /* (up U6-U7 fix: last, a listed addition) */
}

static int dc_n = -1;
int dc_count(void)
{
    if (dc_n < 0) {
        dc_mode = DC_COUNT;
        dc_walk();
        dc_n = dc_at;
    }
    return dc_n;
}
const char *dc_name(int k)
{
    dc_found[0] = 0;
    if (k < 0 || k >= dc_count())
        return 0;
    dc_mode = DC_NAME;
    dc_want = k;
    dc_walk();
    return dc_found;
}
int dc_run(const dc_mem_t *m, int k)
{
    if (k < 0 || k >= dc_count())
        return -1;
    M = *m;
    dc_mode = DC_ONE;
    dc_want = k;
    dc_walk();
    return 0;
}
void dc_run_all(const dc_mem_t *m)
{
    M = *m;
    dc_mode = DC_ALL;
    dc_walk();
}
