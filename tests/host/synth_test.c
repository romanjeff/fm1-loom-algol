/* SPDX-License-Identifier: MPL-2.0 */
/* The voices (dsp/synth.c) on their own: the parameter tables and their texts (the engines' plain
 * defaults, "2:1", "809Hz", the organ's eight models, the nine tables, the LFO's knobs per type, the
 * names of the filters, the LFO types and the arp); every engine and preset renders a note that stays
 * finite and at a sensible level and dies in its release; weft's knobs each move its spectrum; the six
 * filter types; the voice modes' retrigger rules; the pool's limit and stealing; locks; the LFO
 * (regular vs free, the wobble's envelope and shapes, the drift's unipolar amount, the pump's hold and
 * release); the character stage (every type bounded and finite, drive and fold keep the level, crush
 * quantises, the cut ring (4) plays as off, mix 0 is a bypass, locks and the LFO reach the amount); the sample bank
 * (a user bank built in RAM is read, a bad one refused: the kit's sample model reads it); cut 1 (sample and slice gone:
 * a voice started with either plays knit); and that
 * splitting a block by voices or by frames changes no sample. Then a benchmark: instructions per sample
 * per voice, 16 voices of each engine and of each character type (macOS: the task's own instruction count,
 * as fm1-sph's sophie_bench.c; elsewhere clock()).
 *   build/host/synth_test            (tests/host/synth_test.sh builds it) */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include "synth.h"
#include "drumline.h"
#include "sample.h"
#include "bass303.h"                          /* bass303_cutoff_hz */
#include "../seq/plpages.h"                   /* PLP_HAS_RAND (tp_info_par reads the player through plp_eff) */

static int bad;
static void check(const char *what, int ok)
{
    printf("%-64s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}

#define N 256
static uint8_t par[NTRK + 1][NTP];          /* (+ the conductor's row: the shared LFO, off) */
static _Alignas(16) uint8_t mem[SYNTH_BYTES];
static synth_t *S = (synth_t *)mem;
static float L[N], R[N], S1[N], S2[N];
static float last_rms;                           /* the last block's RMS (left) */

static int finite_f(float x) { return x == x && x < 1e30f && x > -1e30f; }
static float fabs_f(float x) { return x < 0.0f ? -x : x; }
static float fm_fmaxf_t(float a, float b) { return a > b ? a : b; }

/* render n frames in one range, return the block's peak and whether all was finite */
static float block(uint32_t n, int *finite)
{
    uint32_t i;
    float pk = 0.0f;
    memset(L, 0, sizeof L);
    memset(R, 0, sizeof R);
    memset(S1, 0, sizeof S1);
    memset(S2, 0, sizeof S2);
    synth_prepare(S, n);
    synth_render(S, 0, NVOICE, L, R, S1, S2, n);
    last_rms = 0.0f;
    for (i = 0; i < n; i++) {
        if (!finite_f(L[i]) || !finite_f(R[i]) || !finite_f(S1[i]))
            *finite = 0;
        if (fabs_f(L[i]) > pk)
            pk = fabs_f(L[i]);
        if (fabs_f(R[i]) > pk)
            pk = fabs_f(R[i]);
        last_rms += L[i] * L[i];
    }
    last_rms = (float)sqrt((double)(last_rms / (float)n));
    return pk;
}

static void reset(void)
{
    int t;
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], EG_KNIT);
    synth_init(S, par);
    synth_tempo(S, 120.0f);
}

static void load_preset(int t, int k)
{
    memcpy(par[t], PRESETS[k].par, NTP_SOUND);
}

static float db(float x) { return x > 0.0f ? 20.0f * (float)log10((double)x) : -200.0f; }

/* a one-second note, then its release: peak in range, finite, silent at the end */
static int note_test(const char *name, int t, float *peak_out, int level_check)
{
    int finite = 1, b, ok;
    float pk = 0.0f, tail = 0.0f;
    synth_all_off(S, -1);
    for (b = 0; b < 20; b++)
        block(N, &finite);                       /* let any old release die */
    synth_note_on(S, t, 60, 100, 0, 1);
    for (b = 0; b < 172; b++) {                  /* 1 s */
        float p = block(N, &finite);
        if (p > pk)
            pk = p;
    }
    synth_note_off(S, t, 1);
    for (b = 0; b < 172 * 12; b++) {             /* up to 12 s of release (10 s is the longest) */
        int i;
        block(N, &finite);
        if (!synth_sounding(S, 0, NVOICE)) {     /* the end of the last block: silence by then */
            tail = 0.0f;
            for (i = N - 16; i < N; i++)
                if (fabs_f(L[i]) > tail)
                    tail = fabs_f(L[i]);
            break;
        }
    }
    ok = finite && (pk > 0.0316f || !level_check) && pk <= 1.0f && !synth_sounding(S, 0, NVOICE) && tail < 1e-3f;
    if (!ok)
        printf("    %s: peak %.1f dBFS finite %d sounding %d tail %g\n", name, (double)db(pk), finite,
               synth_sounding(S, 0, NVOICE), (double)tail);
    *peak_out = pk;
    return ok;
}

/* the level swing (max / min block RMS) over nblocks of a held note, after skipping some */
static float swing(int skip, int nblocks, int *finite)
{
    int b;
    float mn = 1e9f, mx = 0.0f;
    for (b = 0; b < skip; b++)
        block(N, finite);
    for (b = 0; b < nblocks; b++) {
        float p;
        block(N, finite);
        p = last_rms;
        if (p < mn)
            mn = p;
        if (p > mx)
            mx = p;
    }
    return mn > 0.0f ? mx / mn : 1e9f;
}

/* the first block's samples of a one-note render into out[N] (a fingerprint of the sound) */
static void fingerprint(int t, float *out)
{
    int finite = 1, b;
    synth_all_off(S, -1);
    for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
    synth_note_on(S, t, 60, 100, 0, 1);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    memcpy(out, L, sizeof L);
    synth_note_off(S, t, 1);
}
/* cut 1 (2026-11-04): engines 6 (sample) and 7 (slice) are gone. A voice started with one (a byte no loader turned
 * into knit: a raw write, a lock) plays knit with the same knobs, whatever its track's other bytes */
#define GONE_NB 40
static float gone_buf[2][GONE_NB * N];
static void gone_render(int engine, float *out)
{
    int t, b, finite = 1;
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], EG_KNIT);
    par[0][TP_E1] = 1; par[0][TP_E2] = 40; par[0][TP_E3] = 3; par[0][TP_E4] = 90;   /* (knit: wave, detune, voices, width) */
    par[0][TP_X1] = 70; par[0][TP_X2] = 60;      /* (its second page: osc 2 up, its level) */
    par[0][TP_VMODE] = VM_POLY;
    par[0][TP_ENGINE] = (uint8_t)engine;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, 60, 100, 0, 1);
    synth_note_on(S, 0, 67, 90, 0, 2);
    for (b = 0; b < GONE_NB; b++) {
        if (b == 25) {
            synth_note_off(S, 0, 1);
            synth_note_on(S, 0, 72, 110, 0, 3);  /* (mono or poly alike: a retrigger path too) */
        }
        block(N, &finite);
        memcpy(out + b * N, L, sizeof L);
    }
    synth_all_off(S, -1);
}
static void cut_tests(void)
{
    int e, i, same, k, gone = 0;
    float en = 0.0f;
    printf("-- cut 1: sample (6) and slice (7) gone\n");
    gone_render(EG_KNIT, gone_buf[0]);
    for (i = 0; i < GONE_NB * N; i++)
        en += gone_buf[0][i] * gone_buf[0][i];
    for (e = EG_SAMPLE; e <= EG_SLICE; e++) {
        char what[96];
        gone_render(e, gone_buf[1]);
        for (i = 0, same = 1; i < GONE_NB * N; i++)
            if (gone_buf[0][i] != gone_buf[1][i])
                same = 0;
        sprintf(what, "t_voice_gone_engine_plays_knit: engine %d renders as knit (knit energy %.1f)", e, (double)en);
        check(what, same && en > 1.0f);
    }
    check("eg_gone: 6 and 7 only", eg_gone(EG_SAMPLE) && eg_gone(EG_SLICE) && !eg_gone(EG_KNIT) && !eg_gone(EG_VOILE) &&
                                       !eg_gone(EG_DRUMLINE) && !eg_gone(EG_ACID) && EG_SAMPLE == 6 && EG_SLICE == 7 &&
                                       EG_DRUMLINE == 8 && EG_ACID == 10 && NENGINE == 11);
    check("the names of 6 and 7: \"-\" (no name, no knobs)", !strcmp(EG_NAME[EG_SAMPLE], "-") &&
                                                           !strcmp(EG_NAME[EG_SLICE], "-") &&
                                                           !strcmp(EG_KNOB[EG_SAMPLE][0], "-") &&
                                                           !strcmp(EG_KNOB[EG_SLICE][3], "-"));
    for (k = 0; k < NPRESETS; k++)
        gone += eg_gone(PRESETS[k].par[TP_ENGINE]);
    /* (samples.c SB_SOUND answers 127/0 for a preset holding a gone engine: none is left to ask for) */
    check("t_sb_sound_refuses_gone: no factory preset holds a gone engine; 67 presets (the song machine's two since Task 8, its pumped sub since Task 11)", !gone && NPRESETS == 67);
    reset();
}

static int differ(const float *a, const float *b)
{
    int i;
    for (i = 0; i < N; i++)
        if (fabs_f(a[i] - b[i]) > 1e-4f)
            return 1;
    return 0;
}

#include "instr_count.h"                       /* instr_now, ns_now */

/* 16 voices of weft, mono (spread 0): variant 1 saw .. pulse, 2 the resonant half; mean instructions per
 * sample per voice after 20 blocks, and the worst block's */
static double bench_weft(int variant, double *worst_out)
{
    int t, b, finite = 1;
    uint64_t total = 0, worst = 0;
    reset();
    for (t = 0; t < NTRK; t++) {
        sound_default(par[t], EG_KNIT);
        par[t][TP_FTYPE] = FT_LP24;
        par[t][TP_E1] = 90;
        par[t][TP_E2] = (uint8_t)(variant == 1 ? 40 : 110);
        par[t][TP_E3] = 60;
        par[t][TP_E4] = 0;
        par[t][TP_LTYPE] = LT_WAVE;
        par[t][TP_LDEST] = LD_FILTER;
        par[t][TP_LX] = 0;
    }
    for (t = 0; t < NVOICE; t++)
        synth_note_on(S, t % NTRK, 48 + t * 2, 100, 0, (uint32_t)t);
    for (b = 0; b < 400; b++) {
        uint64_t i0 = instr_now(), di;
        block(N, &finite);
        di = instr_now() - i0;
        if (b >= 20) {
            total += di;
            if (di > worst)
                worst = di;
        }
    }
    *worst_out = (double)worst / (double)(N * NVOICE);
    return (double)total / (380.0 * N * NVOICE);
}



static float rms_d(const float *x, int n)
{
    double s = 0.0;
    int i;
    for (i = 0; i < n; i++)
        s += (double)x[i] * (double)x[i];
    return n ? (float)sqrt(s / n) : 0.0f;
}
static int period_of(const float *x, int n, int lo, int hi)   /* the autocorrelation's best lag in lo..hi */
{
    int lag, best = lo, i;
    double bv = -1e30;
    for (lag = lo; lag <= hi; lag++) {
        double s = 0.0;
        for (i = 0; i + lag < n; i++)
            s += (double)x[i] * (double)x[i + lag];
        if (s > bv) {
            bv = s;
            best = lag;
        }
    }
    return best;
}
#define BANK_FACTORY 1                           /* (its entries the factory set's: the FM-1 reads no other since
                                                  * Fiber Art Task 3b) */
#include "bank.h"                                /* a bank built in RAM, its windows apart */
static float gen_hz;
static int gen_rate = SMP_RATE;
static float gen_sine(int i) { return (float)(20000.0 * sin(6.283185307179586 * (double)gen_hz * i / gen_rate)); }
/* one sample (gen(i): its values, int16 scale), as the bank's only entry, its bars stated, at SMP_RATE */
static void bank_gen(float (*gen)(int), int n, int root, int bars)
{
    bank_reset();
    bank_add("sine", gen, n, root, bars, SMP_RATE);
    bank_seal();
    bank_attach();
}
static void bank_sine(float hz, int n, int root)       /* one sample, a sine, as the bank's only entry */
{
    gen_hz = hz;
    gen_rate = SMP_RATE;
    bank_gen(gen_sine, n, root, 0);
}

static float peak_of(const float *x, int n)
{
    float m = 0.0f;
    int i;
    for (i = 0; i < n; i++)
        m = fabs_f(x[i]) > m ? fabs_f(x[i]) : m;
    return m;
}

/* the sample bank (dsp/sample.c: the kit's sample model reads it), built in RAM: read, refused when it is wrong; its
 * entries read through smp_entry (no user slots since Fiber Art Task 3b). (The chromatic sample engine that played
 * these through the voices went with cut 1, 2026-11-04) */
static void bank_tests(void)
{
    char what[120];
    printf("-- the sample bank\n");
    {   /* a bank in RAM: a 441 Hz sine, its root A4 */
        bank_sine(441.0f, 8000, 69);
        check("a bank: read, one sample, named", smp_user_scan() == 1 && smp_entry(0) && !strcmp(smp_entry(0)->name, "sine"));
        smp_user_drop();
        check("a dropped bank: its samples gone at once", !smp_entry(0));
        bank_attach();
        smp_user_scan();
        bank[SMP_BANK_HDR + 100] ^= 0x55;          /* a flipped byte: the CRC refuses it */
        bank_attach();
        check("a bank whose data does not match its CRC is refused", smp_user_scan() == 0 && !smp_entry(0));
        bank[SMP_BANK_HDR + 100] ^= 0x55;
        bank[SMP_ENT0 + 20] = 0xFF;                /* a sample longer than the data */
        bank[SMP_ENT0 + 21] = 0xFF;
        bank[SMP_ENT0 + 22] = 0x01;
        bank_attach();
        check("an entry pointing past the data is refused", smp_user_scan() == 0);
        bank_detach();
    }
    {   /* each sample its own rate, read as stated */
        static const int RT[4] = {11025, 16000, 22050, 32000};
        int k, ok = 1;
        for (k = 0; k < 4; k++) {
            int ns = RT[k] * 2 / 5;
            gen_hz = 441.0f;
            gen_rate = RT[k];
            bank_reset();
            bank_add("sine", gen_sine, ns, 69, 0, RT[k]);
            bank_seal();
            bank_attach();
            if (smp_user_scan() != 1 || smp_entry(0)->rate != RT[k] || smp_entry(0)->n != (uint32_t)ns) {
                printf("    %d Hz: not read\n", RT[k]);
                ok = 0;
            }
        }
        check("11025 / 16000 / 22050 / 32000 Hz: each sample's rate and length as stated", ok);
        gen_rate = SMP_RATE;
        bank_detach();
    }
    {   /* the windows: a sample running from the first into the second, one in the last; every sample decoded as
         * encoded, forwards and through the voice's reads backwards */
        static float fwd[40000];
        int i, ok2 = 1;
        uint32_t at = smp_reg_v(1) - 4096u;          /* its checkpoints 4 KB before the seam: its ADPCM across it */
        const smp_t *sm;
        smp_cache_t c;
        gen_hz = 300.0f;
        gen_rate = 16000;
        bank_reset();
        bank_add_at("seam", gen_sine, 30000, 60, 0, 16000, at);
        for (i = 0; i < 30000; i++)
            fwd[i] = (float)bank_pcm[i] * (1.0f / 32768.0f);
        gen_hz = 500.0f;
        bank_add_at("last", gen_sine, 8000, 60, 0, 11025, smp_reg_v(2) + 64u);
        bank_seal();
        bank_attach();
        check("a bank over the three windows: read, two samples", smp_user_scan() == 2);
        sm = smp_entry(0);
        sprintf(what, "the seam's sample runs on into the next window (split at %u of %u)", sm ? sm->split : 0u,
                sm ? sm->n : 0u);
        check(what, sm && sm->adp2 && sm->split > 0u && sm->split < sm->n && !(sm->split & 1u));
        smp_cache_reset(&c);
        for (i = 0; sm && i < 30000; i++)
            if (smp_one(&c, sm, i) != fwd[i]) {
                printf("    sample %d: %f, encoded %f\n", i, (double)smp_one(&c, sm, i), (double)fwd[i]);
                ok2 = 0;
                break;
            }
        smp_cache_reset(&c);
        for (i = 29999; sm && ok2 && i >= 0; i--)    /* backwards: each window again from its checkpoint */
            if (smp_one(&c, sm, i) != fwd[i]) {
                printf("    backwards, sample %d differs\n", i);
                ok2 = 0;
            }
        check("across the seam: every sample as encoded, forwards and backwards", ok2);
        {   /* a version 2 bank (a checkpoint every 64, before 0.8): read as it is, backwards too */
            int ok3 = 1;
            const smp_t *s2;
            smp_cache_t c2;
            bank_blk = SMP_BLK_V2;
            gen_hz = 300.0f;
            bank_reset();
            bank_add_at("seam", gen_sine, 30000, 60, 0, 16000, at);
            bank_seal();
            bank_attach();
            s2 = smp_user_scan() == 1 ? smp_entry(0) : 0;
            smp_cache_reset(&c2);
            for (i = 29999; i >= 0 && s2; i--)
                if (smp_one(&c2, s2, i) != fwd[i]) {
                    printf("    version 2, backwards, sample %d differs\n", i);
                    ok3 = 0;
                    break;
                }
            check("a version 2 bank (a checkpoint every 64): every sample as encoded, backwards", s2 && ok3);
            bank_blk = SMP_BLK;
            gen_hz = 500.0f;
            bank_reset();
            gen_hz = 300.0f;
            bank_add_at("seam", gen_sine, 30000, 60, 0, 16000, at);
            gen_hz = 500.0f;
            bank_add_at("last", gen_sine, 8000, 60, 0, 11025, smp_reg_v(2) + 64u);
            bank_seal();
            bank_attach();
            smp_user_scan();
        }
        sm = smp_entry(1);
        check("a sample in the last window (PLAT_XDATA0) at 11025 Hz", sm && sm->rate == 11025 && sm->n == 8000 &&
                                                                   !sm->adp2);
        /* bounds: checkpoints across a seam, three windows for one sample, too long, the wrong size or version */
        bank_reset();
        bank_add_at("x", gen_sine, 8000, 60, 0, 16000, smp_reg_v(1) - 64u);   /* 500 B of checkpoints, 64 left */
        bank_seal();
        bank_attach();
        check("a sample whose checkpoints cross a window's end is refused", smp_user_scan() == 0);
        bank_reset();
        /* (its 6 KB of checkpoints before the first seam, its ADPCM on past the second window's end) */
        bank_add_at("x", gen_sine, 2 * (int)SMP_REG1_SIZE + 4096, 60, 0, 16000,
                    smp_reg_v(1) - 1000u - (uint32_t)((2 * SMP_REG1_SIZE + 4096 + SMP_BLK - 1) / SMP_BLK) * 4u);
        bank_seal();
        bank_attach();
        check("a sample over three windows (two seams) is refused", smp_user_scan() == 0);
        bank_reset();
        bank_add("x", gen_sine, 8000, 60, 0, 16000);
        bank_seal();
        put32(bank + 8, SMP_BANK_SIZE - SMP_BANK_HDR + 4u);
        bank_attach();
        check("a bank longer than its windows is refused", smp_user_scan() == 0);
        bank_seal();
        put32(bank + 16, 0xD000u);
        bank_attach();
        check("a bank made for other windows is refused", smp_user_scan() == 0);
        bank_seal();
        put32(bank + 16, SMP_BANK_SIZE_216);
        bank_attach();
        check("a bank made for the 216 KB windows (before 0.12 merge) reads: its data where both layouts agree",
              smp_user_scan() == 1);
        put32(bank + 8, SMP_REG0_SIZE + SMP_REG1_SIZE - SMP_BANK_HDR + 4u);
        bank_attach();
        check("... and not when its data runs past the old second window's new end", smp_user_scan() == 0);
        bank_seal();
        bank[4] = 1;
        bank_attach();
        check("a version 1 bank is refused", smp_user_scan() == 0);
        bank_seal();
        bank[SMP_ENT0 + 36] = 0;
        bank[SMP_ENT0 + 37] = 0;
        bank_attach();
        check("a sample with no rate is refused", smp_user_scan() == 0);
        bank[SMP_ENT0 + 36] = 0x60;                 /* 60000 Hz */
        bank[SMP_ENT0 + 37] = 0xEA;
        bank_attach();
        check("a sample at 60 kHz is refused", smp_user_scan() == 0);
        bank[SMP_ENT0 + 36] = (uint8_t)16000;
        bank[SMP_ENT0 + 37] = (uint8_t)(16000 >> 8);
        bank[6] = SMP_HDR_CAP + 1;
        bank_attach();
        check("50 entries (past the header's 49) are refused", smp_user_scan() == 0);
        bank[6] = 1;
        bank_attach();
        check("and the same bank, put right, is read", smp_user_scan() == 1);
        gen_rate = SMP_RATE;
        bank_detach();
    }
}


/* ---------------------------------------------------------------- acid --- */
/* acid (X0X's 303): one voice a track, at most NACID; accent by velocity, slide by a held note or a glide, a tie on the
 * same pitch; its voice ends once its 303 has gone quiet */
static float acid_buf[44100];
static int acid_render(int n, int *finite)         /* n frames (a multiple of N) into acid_buf */
{
    int i;
    for (i = 0; i + N <= n; i += N) {
        block(N, finite);
        memcpy(acid_buf + i, L, sizeof L);
    }
    return i;
}
static void acid_track(int t, int k)               /* track t plays acid preset k (0: its first), as played (octave 0) */
{
    load_preset(t, preset_first(EG_ACID) + k);
    par[t][TP_OCT] = 2;
}
static void acid_quiet(void)
{
    int finite = 1, b;
    synth_all_off(S, -1);
    for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
}
/* acid's soft drive keeps the drive-off level (upstream 7af9a6d: Soft's make-up; drive.h's 1 / gain lost up to 18 dB
 * at LOOM-8's level, where tanh already caps the peaks): each factory acid preset with soft drive on, played as a
 * phrase (four notes, one accented, 0.45 s each), against itself with the drive at 0. Before the fix -2.0 to -5.0 dB
 * (each at most -1.99); after it -0.6 to +2.1 dB (upstream's "within 1.6 dB" was over its own sweep, not these
 * presets). The bound is one-sided as the spread is: -1 .. +2.5 dB fails every preset unfixed, passes every one fixed
 * (U2 fix 1: a two-sided 2.5 passed three of them unfixed) */
static double acid_phrase_rms(int k, int drive)
{
    static const int NOTE[4] = {36, 43, 48, 41};
    double e = 0.0;
    int finite = 1, n = 0;
    reset();
    acid_track(0, k);
    if (drive >= 0)
        par[0][TP_X1] = (uint8_t)drive;
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < 4; i++) {
            synth_note_on(S, 0, NOTE[i], i == 2 ? 120 : 100, 0, 1 + i);
            for (int b = 0; b < 60; b++) {
                block(N, &finite);
                for (int j = 0; j < N; j++)
                    e += (double)L[j] * (double)L[j];
                n += N;
            }
            synth_note_off(S, 0, 1 + i);
            for (int b = 0; b < 18; b++) {
                block(N, &finite);
                for (int j = 0; j < N; j++)
                    e += (double)L[j] * (double)L[j];
                n += N;
            }
        }
    acid_quiet();
    return finite ? sqrt(e / (double)n) : 0.0;
}
static void acid_drive_level_tests(void)
{
    int k0 = preset_first(EG_ACID), seen = 0, ok = 1;
    for (int k = k0; k < NPRESETS && PRESETS[k].par[TP_ENGINE] == EG_ACID; k++) {
        double on, off, d;
        if (PRESETS[k].par[TP_X2] != 1 || PRESETS[k].par[TP_X1] == 0)   /* (soft, driven) */
            continue;
        on = acid_phrase_rms(k - k0, -1);
        off = acid_phrase_rms(k - k0, 0);
        d = on > 0.0 && off > 0.0 ? 20.0 * log10(on / off) : 99.0;
        printf("    acid %-10s soft drive %3d: %+.2f dB against drive 0\n", PRESETS[k].name, PRESETS[k].par[TP_X1], d);
        ok &= d >= -1.0 && d <= 2.5;
        seen++;
    }
    check("acid: soft drive keeps the drive-off level (each soft-driven preset -1 .. +2.5 dB)", seen >= 5 && ok);
}
static void acid_tests(void)
{
    int finite = 1, t, n, ok, b, per_slide, per_jump, per_glide, used;
    float pk100, pk127, steady, dip_tie, dip_gap;
    char num[16], unit[8];
    printf("-- acid\n");
    check("acid is an engine with presets", preset_first(EG_ACID) >= 0 && !strcmp(EG_NAME[EG_ACID], "acid"));
    tp_text(TP_CUT, 0, EG_ACID, num, unit);
    check("acid's cutoff 0 shows 60 Hz (below the stock 303's 314)", !strcmp(num, "60") && !strcmp(unit, "Hz"));
    tp_text(TP_CUT, 64, EG_ACID, num, unit);
    check("acid's cutoff 64 shows the stock 303's 874 Hz", !strcmp(num, "874") && !strcmp(unit, "Hz"));
    check("acid's cutoff: the stock 303's from 64 up, continuous at 64",
          fabsf(bass303_cutoff_hz(127) - 2394.0f) < 1.0f && fabsf(bass303_cutoff_hz(100) - 314.0f * exp2f(100.0f / 127.0f * 2.930586688f)) < 0.5f &&
          fabsf(bass303_cutoff_hz(63) - 873.98f) < 0.05f * 873.98f && bass303_cutoff_hz(63) < bass303_cutoff_hz(64));
    tp_text(TP_D, 127, EG_ACID, num, unit);
    check("acid's decay 127 shows 2.0 s", !strcmp(tp_info(TP_D, EG_ACID)->name, "decay") && !strcmp(num, "2.0") &&
                                              !strcmp(unit, "s"));
    tp_text(TP_A, 32, EG_ACID, num, unit);
    check("acid's attack defaults to the stock 3 ms", tp_info(TP_A, EG_ACID)->def == 32 && !strcmp(num, "3") &&
                                                          !strcmp(unit, "ms"));
    tp_text(TP_R, 51, EG_ACID, num, unit);
    check("acid's length defaults to the stock 1.2 s", !strcmp(tp_info(TP_R, EG_ACID)->name, "length") &&
                                                           tp_info(TP_R, EG_ACID)->def == 51 && !strcmp(num, "1.2"));
    tp_text(TP_KTRK, 86, EG_ACID, num, unit);
    check("acid's low cut defaults to the stock 150 Hz", !strcmp(tp_info(TP_KTRK, EG_ACID)->name, "low cut") &&
                                                             !strcmp(num, "150") && !strcmp(unit, "Hz"));
    tp_text(TP_E4, 64, EG_ACID, num, unit);
    check("acid's tune 64 is 0 cents", !strcmp(num, "0") && !strcmp(unit, "ct"));
    tp_text(TP_E4, 127, EG_ACID, num, unit);
    check("acid's tune 127 is +148 cents", !strcmp(num, "+148"));
    tp_text(TP_E1, 1, EG_ACID, num, unit);
    check("acid's wave: saw, square", tp_info(TP_E1, EG_ACID)->hi == 1 && !strcmp(num, "square"));
    tp_text(TP_X2, 2, EG_ACID, num, unit);
    check("acid's drive types: off, soft, rat", tp_info(TP_X2, EG_ACID)->hi == 2 && !strcmp(num, "rat"));
    tp_text(TP_FTYPE, 0, EG_ACID, num, unit);
    check("acid has no filter envelope or glide, its own filter", !strcmp(tp_info(TP_FA, EG_ACID)->name, "-") &&
                                                                !strcmp(tp_info(TP_PORTA, EG_ACID)->name, "-") &&
                                                                !strcmp(num, "303") && tp_info(TP_FTYPE, EG_ACID)->hi == 0);
    {   /* any value a page indexes its names by has one */
        int v, ok = 1;
        for (v = 0; v < NFT; v++)
            ok &= tp_info(TP_FTYPE, EG_ACID)->names[v] != 0;
        for (v = 0; v < 3; v++)
            ok &= tp_info(TP_VMODE, EG_ACID)->names[v] != 0;
        check("acid's mode and filter type are named whatever their value", ok);
    }

    reset();
    acid_track(0, 0);
    acid_quiet();
    /* a note: sounds, stays in range, ends (its 303 quiet for BASS303_IDLE_HOLD) */
    synth_note_on(S, 0, 48, 100, 0, 1);
    acid_render(44100 / 4, &finite);
    pk100 = peak_of(acid_buf, 44100 / 4);
    synth_note_off(S, 0, 1);
    for (b = 0; b < 207 && synth_sounding(S, 0, NVOICE); b++)   /* 1.2 s: the 500 ms hold and the drive's DC blocker */
        block(N, &finite);
    printf("    acid line: a note peaks %.1f dBFS, its voice free after %d ms\n", (double)db(pk100), b * N * 1000 / 44100);
    check("acid: a note sounds, finite, in range", finite && pk100 > 0.0316f && pk100 <= 1.0f);
    check("acid: its voice ends within 1.2 s of the note's end", !synth_sounding(S, 0, NVOICE));
    /* accent */
    synth_note_on(S, 0, 48, 127, 0, 2);
    acid_render(44100 / 4, &finite);
    pk127 = peak_of(acid_buf, 44100 / 4);
    synth_note_off(S, 0, 2);
    acid_quiet();
    printf("    accent: %+.1f dB over a plain note\n", (double)(db(pk127) - db(pk100)));
    check("acid: a note of velocity 112+ is accented (louder)", pk127 > pk100 * 1.25f && pk127 <= 1.0f);
    /* mono: two notes at once, one voice */
    synth_note_on(S, 0, 48, 100, 0, 3);
    synth_note_on(S, 0, 55, 100, 0, 4);
    block(N, &finite);
    check("acid: one voice a track (mono whatever the mode)", synth_voices_used(S) == 1);
    acid_quiet();

    /* slide: 48 held, 60 starts: the pitch still between them 6..17 ms in; after a gap it is at 60 at once (period
     * 168.6 samples) */
    synth_note_on(S, 0, 48, 100, 0, 5);
    acid_render(44100 / 4, &finite);
    synth_note_on(S, 0, 60, 100, 0, 6);
    synth_note_off(S, 0, 5);
    n = acid_render(3 * N, &finite);
    per_slide = period_of(acid_buf + N, n - N, 150, 360);
    synth_note_off(S, 0, 6);
    acid_quiet();
    synth_note_on(S, 0, 48, 100, 0, 7);
    acid_render(44100 / 4, &finite);
    synth_note_off(S, 0, 7);
    acid_render(4 * N, &finite);
    synth_note_on(S, 0, 60, 100, 0, 8);
    n = acid_render(3 * N, &finite);
    per_jump = period_of(acid_buf + N, n - N, 150, 360);
    synth_note_off(S, 0, 8);
    acid_quiet();
    /* the glide trick after a short note: a slide all the same */
    synth_note_on(S, 0, 48, 100, 0, 9);
    acid_render(44100 / 4, &finite);
    synth_note_off(S, 0, 9);
    acid_render(4 * N, &finite);
    synth_note_on(S, 0, 60, 100, 40, 10);
    n = acid_render(3 * N, &finite);
    per_glide = period_of(acid_buf + N, n - N, 150, 360);
    synth_note_off(S, 0, 10);
    acid_quiet();
    printf("    the period 6..17 ms into C4 from C3: slid %d, after a gap %d, a glide %d samples\n", per_slide, per_jump,
           per_glide);
    check("acid: a note over a held one slides", per_slide > 185);
    check("acid: a note after a gap starts on its pitch", per_jump >= 160 && per_jump <= 178);
    check("acid: a glide (the step's trick) slides after a short note", per_glide > 185);

    /* tie: the same pitch over a held note goes on as it was; struck again (let go first) the envelope starts over,
     * the filter open again: louder than the note had become */
    synth_note_on(S, 0, 48, 100, 0, 11);
    acid_render(44100 / 4, &finite);
    steady = rms_d(acid_buf + 44100 / 4 - 1024 - 674, 674);
    synth_note_on(S, 0, 48, 100, 0, 12);
    synth_note_off(S, 0, 11);
    n = acid_render(8 * N, &finite);
    dip_tie = 0.0f;
    for (b = 0; b + 674 <= n; b += 128)                 /* (two periods of C3) */
        dip_tie = fm_fmaxf_t(dip_tie, rms_d(acid_buf + b, 674));
    synth_note_off(S, 0, 12);
    acid_quiet();
    synth_note_on(S, 0, 48, 100, 0, 13);
    acid_render(44100 / 4, &finite);
    synth_note_off(S, 0, 13);
    synth_note_on(S, 0, 48, 100, 0, 14);
    n = acid_render(8 * N, &finite);
    dip_gap = 0.0f;
    for (b = 0; b + 674 <= n; b += 128)
        dip_gap = fm_fmaxf_t(dip_gap, rms_d(acid_buf + b, 674));
    synth_note_off(S, 0, 14);
    acid_quiet();
    printf("    the loudest 45 ms after the second note: tied %.2f, struck again %.2f of the level before\n",
           (double)(dip_tie / steady), (double)(dip_gap / steady));
    check("acid: the same pitch over a held note is a tie (no new attack)", dip_tie < 1.1f * steady &&
                                                                               dip_gap > 1.15f * steady);

    {   /* the Devilfish controls each move the sound (attack, length, low cut, the square's shaper): the difference
         * between two renders, 10 and 120, over the note's first half second, against the first's level */
        static const int PP[4] = {TP_A, TP_R, TP_KTRK, TP_X3};
        static const char *const NM[4] = {"attack", "length", "low cut", "shaper"};
        static float first[44100 / 2];
        int j, k, i, all = 1;
        for (j = 0; j < 4; j++) {
            double dd = 0.0, aa = 0.0;
            for (k = 0; k < 2; k++) {
                acid_track(0, 0);
                par[0][TP_E1] = 1;                       /* (the square: the shaper's) */
                par[0][PP[j]] = (uint8_t)(k ? 120 : 10);
                synth_init(S, par);
                synth_note_on(S, 0, 48, 100, 0, 40);
                n = acid_render(44100 / 2, &finite);
                if (!k)
                    memcpy(first, acid_buf, sizeof first);
                synth_note_off(S, 0, 40);
                acid_quiet();
            }
            for (i = 0; i < n; i++) {
                dd += (double)(acid_buf[i] - first[i]) * (double)(acid_buf[i] - first[i]);
                aa += (double)first[i] * (double)first[i];
            }
            printf("    %-8s 10 -> 120: the difference %.2f of the level\n", NM[j], sqrt(dd / (aa > 0.0 ? aa : 1.0)));
            all &= dd > 0.01 * aa;
        }
        check("acid: attack, length, low cut and shaper each change the sound", all && finite);
        reset();
        acid_track(0, 0);
    }
    {   /* the guard's lite mode (engine.c ACID_LITE_ON): no oversampling, the same note near enough, back again */
        static float full[44100 / 4];
        double dd = 0.0, aa = 0.0;
        int i, ok = 1;
        acid_track(0, 0);
        synth_init(S, par);
        synth_note_on(S, 0, 48, 100, 0, 41);
        n = acid_render(44100 / 4, &finite);
        memcpy(full, acid_buf, sizeof full);
        synth_note_off(S, 0, 41);
        acid_quiet();
        synth_init(S, par);
        synth_acid_lite(S, 1);
        synth_note_on(S, 0, 48, 100, 0, 42);
        acid_render(44100 / 8, &finite);
        synth_acid_lite(S, 0);                   /* (and back mid-note: no jump) */
        acid_render(44100 / 8, &finite);
        synth_note_off(S, 0, 42);
        acid_quiet();
        acid_track(0, 0);
        synth_init(S, par);
        synth_acid_lite(S, 1);
        synth_note_on(S, 0, 48, 100, 0, 43);
        acid_render(44100 / 4, &finite);
        synth_acid_lite(S, 0);
        for (i = 0; i < n; i++) {
            dd += (double)(acid_buf[i] - full[i]) * (double)(acid_buf[i] - full[i]);
            aa += (double)full[i] * (double)full[i];
        }
        synth_note_off(S, 0, 43);
        acid_quiet();
        ok = finite && dd > 0.0 && dd < 0.1 * aa;
        printf("    lite against full: the difference %.3f of the level\n", sqrt(dd / (aa > 0.0 ? aa : 1.0)));
        check("acid: the guard's lite mode plays the same note, cheaper, and switches back", ok);
        reset();
        acid_track(0, 0);
    }
    /* the cap: three acid tracks at once, two 303s */
    reset();
    for (t = 0; t < 3; t++)
        acid_track(t, t);
    for (t = 0; t < 3; t++) {
        synth_note_on(S, t, 48 + t, 100, 0, 20 + (uint32_t)t);
        acid_render(8 * N, &finite);
    }
    used = synth_voices_used(S);
    ok = finite;
    printf("    three acid tracks: %d voices sounding, finite %d\n", used, finite);
    acid_render(44100 / 4, &finite);
    for (t = 0; t < 3; t++)
        synth_note_off(S, t, 20 + (uint32_t)t);
    for (b = 0; b < 800 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
    printf("    three acid tracks let go: quiet after %d blocks (%d sounding)\n", b, synth_voices_used(S));
    check("acid: three tracks at once play on two 303s, finite", used <= NACID && ok && finite &&
                                                                    !synth_sounding(S, 0, NVOICE));
    /* a voice that played acid plays knit after it as knit does */
    reset();
    acid_track(0, 0);
    synth_note_on(S, 0, 48, 100, 0, 30);
    acid_render(4 * N, &finite);
    synth_note_off(S, 0, 30);
    acid_quiet();
    sound_default(par[0], EG_KNIT);
    {
        float pk;
        check("a voice that played acid plays knit after it", note_test("knit after acid", 0, &pk, 1));
    }
}

static void bench(void)
{
    int e;
    double m, w, orbit_mean = 0.0;
    printf("\nbenchmark: 16 voices, lp24, instructions per sample per voice (mean / worst block)\n");
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e) || eg_gone(e))
            continue;
        int t, b, finite = 1;
        uint64_t total = 0, worst = 0;
        reset();
        for (t = 0; t < NTRK; t++) {
            sound_default(par[t], e);
            par[t][TP_FTYPE] = FT_LP24;
            par[t][TP_E4] = e == EG_BELLOWS ? 8 : 100;   /* stereo where the engine has it: the dear case */
            par[t][TP_E3] = e == EG_BELLOWS ? 8 : 60;
            par[t][TP_LTYPE] = LT_WAVE;
            par[t][TP_LDEST] = LD_FILTER;
            par[t][TP_LX] = 0;
        }
        for (t = 0; t < NVOICE; t++)
            synth_note_on(S, t % NTRK, 48 + t * 2, 100, 0, (uint32_t)t);
        for (b = 0; b < 400; b++) {
            uint64_t i0 = instr_now(), di;
            block(N, &finite);
            di = instr_now() - i0;
            if (b >= 20) {
                total += di;
                if (di > worst)
                    worst = di;
            }
        }
        if (e == EG_RAYON)
            orbit_mean = (double)total / (380.0 * N * NVOICE);
#ifdef __APPLE__
        printf("  %-10s %6.1f / %6.1f   (%d voices sounding)\n", EG_NAME[e], (double)total / (380.0 * N * NVOICE),
               (double)worst / (double)(N * NVOICE), synth_voices_used(S));
#else
        printf("  %-10s %6.3f us / sample / voice (clock)\n", EG_NAME[e],
               (double)total / (380.0 * N * NVOICE) / (double)CLOCKS_PER_SEC * 1e6);
#endif
    }
    m = bench_weft(1, &w);
    printf("  weft mono  %6.1f / %6.1f   (spread 0, saw .. pulse)\n", m, w);
    {
        double mr, wr, orbit;
        mr = bench_weft(2, &wr);
        printf("  weft reso  %6.1f / %6.1f   (spread 0, the resonant half)\n", mr, wr);
        orbit = orbit_mean;
#ifdef __APPLE__
        check("weft (mono, either half) costs about orbit's (within 1.35x)", m < orbit * 1.35 && mr < orbit * 1.35);
#else
        (void)orbit;
#endif
    }
}

/* ---- the character stage ---- */
static const char *const CT_N[NCT] = {"off", "drive", "fold", "crush", "off", "tilt", "tape", "sampler"};   /* (4: the ring,
                                                 * cut: Task 18d) */
/* a held note's RMS (left, blocks 30..90) on track 0 as par[0] stands; its samples into buf when given */
static float held_rms(int note, float *buf, int *finite)
{
    int b, i;
    double e = 0.0;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_note_on(S, 0, note, 100, 0, 1);
    for (b = 0; b < 90; b++) {
        block(N, finite);
        if (b < 30)
            continue;
        for (i = 0; i < N; i++)
            e += (double)L[i] * (double)L[i];
        if (buf)
            memcpy(buf + (b - 30) * N, L, sizeof L);
    }
    return (float)sqrt(e / (60.0 * N));
}
/* a plain held sound for the stage: an engine's default, the filter open, sustain full */
static void char_sound(int engine, int type, int amt, int tone, int mix)
{
    reset();
    sound_default(par[0], engine);
    par[0][TP_FTYPE] = FT_LP12;
    par[0][TP_CUT] = 127;
    par[0][TP_RES] = 0;
    par[0][TP_S] = 127;
    par[0][TP_VOLUME] = 100;
    par[0][TP_CTYPE] = (uint8_t)type;
    par[0][TP_CAMT] = (uint8_t)amt;
    par[0][TP_CTONE] = (uint8_t)tone;
    par[0][TP_CMIX] = (uint8_t)mix;
}
static void char_tests(void)
{
    static float buf[60 * N], ref[60 * N];
    char num[16], unit[8], what[96];
    int ty, finite = 1, i, ok;
    float pk, r0, r1;
    uint8_t p[NTP];
    /* texts and tables */
    sound_default(p, EG_KNIT);
    check("character: off by default, mix 100 %", p[TP_CTYPE] == CT_OFF && p[TP_CMIX] == 127);
    check("character knobs: type amount tone mix", !strcmp(tp_info(TP_CTYPE, 0)->name, "type") &&
                                                     !strcmp(tp_info(TP_CAMT, 0)->name, "amount") &&
                                                     !strcmp(tp_info(TP_CTONE, 0)->name, "tone") &&
                                                     !strcmp(tp_info(TP_CMIX, 0)->name, "mix"));
    {                                            /* the players: eleven values in picker order (4 is upstream's random; 7 Nebula, Nebula round
                                                  * Task 6), the range by engine kind (addendum 8.1) */
        uint8_t pp[NTP];
        int en;
        memset(pp, 0, sizeof pp);
#if MOD_FUGUE                                    /* (the fugue's voice, 13: with its module only; fugue Task 5a) */
        check("players: fourteen values (Life cut, Grids 9, the song machine's 10..12, the fugue's 13)", NPL == 14 &&
              PL_RAND == 4 && PL_EUCLID == 5 && PL_STARS == 6 && PL_NEBULA == 7 && PL_TURING == 8 && PL_GRIDS == 9 &&
              PL_BASS == 10 && PL_CHORDS == 11 && PL_GROOVE == 12 && PL_FUGUE == 13);
        check("player name fugue at 13", !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_FUGUE], "fugue"));
#else
        check("players: thirteen values (Life cut, Grids 9, the song machine's 10..12)", NPL == 13 && PL_RAND == 4 &&
              PL_EUCLID == 5 && PL_STARS == 6 && PL_NEBULA == 7 && PL_TURING == 8 && PL_GRIDS == 9 && PL_BASS == 10 &&
              PL_CHORDS == 11 && PL_GROOVE == 12);
#endif
        check("player name rand at 4", !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_RAND], "rand") &&
                                       !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_EUCLID], "euclid") &&
                                       !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_STARS], "stars"));
        {                                        /* the merge (R6): our enum; upstream's "rand" once, at PL_RAND */
            const char *const *nm = tp_info(TP_PLAYER, EG_KNIT)->names;
            int pl, nrand = 0, at = -1;
            for (pl = 0; pl < NPL; pl++)
                if (!strcmp(nm[pl], "rand")) {
                    nrand++;
                    at = pl;
                }
            check("PLAYER_N: NPL names (13, 14 with the fugue), \"rand\" exactly once, at PL_RAND",
                  NPL == 13 + MOD_FUGUE && nrand == 1 && at == PL_RAND);
        }
        check("player name nebula at 7", !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_NEBULA], "nebula"));
        check("player names bass chords groove", !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_BASS], "bass") &&
                                                  !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_CHORDS], "chords") &&
                                                  !strcmp(tp_info(TP_PLAYER, EG_DRUMLINE)->names[PL_GROOVE], "groove"));
        check("player range: up to nebula (a kit stars) while the song machine is held back (a synth's to the fugue's 13 while"
              " it is live)",
              tp_info(TP_PLAYER, EG_KNIT)->hi == (MOD_FUGUE && FUGUE_LIVE && SONG_LIVE ? 13 : SONG_LIVE ? PL_CHORDS : PL_NEBULA) &&
              tp_info(TP_PLAYER, EG_DRUMLINE)->hi == (SONG_LIVE ? PL_GROOVE : PL_STARS));
        check("player names turing grids", !strcmp(tp_info(TP_PLAYER, EG_KNIT)->names[PL_TURING], "turing") &&
                                            !strcmp(tp_info(TP_PLAYER, EG_DRUMLINE)->names[PL_GRIDS], "grids"));
        for (en = 0; en < NENGINE; en++) {
            const tp_info_t *pi = tp_info(TP_PLAYER, en);
            check("player range by engine: a synth 0..NEBULA, a kit 0..STARS (G6: Turing, Grids are not selectable)",
                  pi->lo == 0 && pi->hi == (en == EG_DRUMLINE ? PL_STARS : PL_NEBULA) && pi->def == PL_OFF);
            pp[TP_ENGINE] = (uint8_t)en;
            check("the same through tp_info_par", tp_info_par(TP_PLAYER, pp)->hi == pi->hi);
        }
        pp[TP_ENGINE] = EG_KNIT;
        pp[TP_PLAYER] = PL_GRIDS;
        check("a synth's GRIDS is out of range (settings_valid resets it)", pp[TP_PLAYER] > tp_info_par(TP_PLAYER, pp)->hi);
        pp[TP_ENGINE] = EG_DRUMLINE;
        check("a kit GRIDS is out of range (G6)", pp[TP_PLAYER] > tp_info_par(TP_PLAYER, pp)->hi);
    }
    for (ty = 0; ty < NCT; ty++) {
        tp_text(TP_CTYPE, ty, EG_KNIT, num, unit);
        if (strcmp(num, CT_N[ty]))
            check("character type names", 0);
    }
    p[TP_CTYPE] = CT_DRIVE;
    tp_text_par(TP_CTONE, 127, p, num, unit);
    check("drive: tone 127 is 20 kHz (open)", !strcmp(num, "20.0") && !strcmp(unit, "kHz"));
    tp_text_par(TP_CTONE, 0, p, num, unit);
    check("drive: tone 0 is a 400 Hz low-pass", !strcmp(num, "400") && !strcmp(unit, "Hz"));
    p[TP_CTYPE] = CT_TILT;
    tp_text_par(TP_CAMT, 127, p, num, unit);
    check("tilt: amount 127 is a 6 kHz pivot", !strcmp(num, "6.0") && !strcmp(unit, "kHz"));
    p[TP_LTYPE] = LT_WAVE;
    p[TP_LDEST] = LD_AMP;
    tp_text_par(TP_LX, 3, p, num, unit);
    check("the LFO's voice module, knob 4: the character's amount", !strcmp(num, "character"));

    /* every type, the knobs at their ends and the middle, a resonant filter and a stereo engine: finite,
     * bounded, silent after the release */
    ok = 1;
    for (ty = 1; ty < NCT; ty++) {
        int a, t, e;
        for (e = 0; e < 2; e++)
            for (a = 0; a <= 127; a += 127)
                for (t = 0; t <= 128; t += 64) {
                    reset();
                    sound_default(par[0], e ? EG_KNIT : EG_KNIT);
                    if (e)
                        par[0][TP_E4] = 100;   /* weft spread: stereo */
                    par[0][TP_RES] = 127;
                    par[0][TP_VOLUME] = 127;
                    par[0][TP_CTYPE] = (uint8_t)ty;
                    par[0][TP_CAMT] = (uint8_t)a;
                    par[0][TP_CTONE] = (uint8_t)(t > 127 ? 127 : t);
                    if (!note_test("character", 0, &pk, 0)) {
                        printf("    %s amount %d tone %d: peak %.1f dBFS\n", CT_N[ty], a, t, (double)db(pk));
                        ok = 0;
                    }
                }
    }
    check("character: every type stays finite, bounded, and dies", ok);

    /* drive and fold keep the level (+-3 dB) at mid amount; and they change the sound */
    for (ty = CT_DRIVE; ty <= CT_TILT; ty++) {
        int tone = ty == CT_DRIVE ? 127 : 64;
        if (ct_gone(ty))                         /* (4, the ring: cut, Task 18d; t_ring_gone plays it as off) */
            continue;
        char_sound(EG_KNIT, CT_OFF, 64, tone, 127);
        par[0][TP_E1] = 0;                       /* a saw */
        r0 = held_rms(57, ref, &finite);
        char_sound(EG_KNIT, ty, 64, tone, 127);
        par[0][TP_E1] = 0;
        if (ty == CT_TILT)
            par[0][TP_CTONE] = 100;
        r1 = held_rms(57, buf, &finite);
        printf("    %-8s at amount 64: %+.1f dB\n", CT_N[ty], (double)(db(r1) - db(r0)));
        if (ty == CT_DRIVE || ty == CT_FOLD) {
            sprintf(what, "%s at mid amount keeps the level (+-3 dB)", CT_N[ty]);
            check(what, fabs((double)(db(r1) - db(r0))) <= 3.0);
        }
        ok = 0;
        for (i = 0; i < 60 * N; i++)
            ok |= fabs_f(buf[i] - ref[i]) > 1e-3f;
        sprintf(what, "%s changes the sound", CT_N[ty]);
        check(what, ok);
    }
    for (ty = CT_DRIVE; ty <= CT_FOLD; ty++) {   /* and at full amount, a quiet and a loud input */
        float lo0, lo1;
        char_sound(EG_KNIT, CT_OFF, 127, 127, 127);
        par[0][TP_E1] = 0;
        r0 = held_rms(57, 0, &finite);
        par[0][TP_CTYPE] = (uint8_t)ty;
        r1 = held_rms(57, 0, &finite);
        char_sound(EG_KNIT, CT_OFF, 127, 127, 127);
        par[0][TP_E1] = 0;
        par[0][TP_CUT] = 40;                     /* (the filter low: a quieter input) */
        lo0 = held_rms(57, 0, &finite);
        par[0][TP_CTYPE] = (uint8_t)ty;
        lo1 = held_rms(57, 0, &finite);
        printf("    %-8s at amount 127: %+.1f dB (a quiet input %+.1f dB)\n", CT_N[ty], (double)(db(r1) - db(r0)),
               (double)(db(lo1) - db(lo0)));
        sprintf(what, "%s at full amount stays within 6 dB", CT_N[ty]);
        check(what, fabs((double)(db(r1) - db(r0))) <= 6.0);
    }

    /* crush: the bits (tone 127) leave few levels; the rate (tone 0) holds samples */
    {
        int nl = 0, held = 0;
        float lv[64];
        char_sound(EG_KNIT, CT_CRUSH, 127, 127, 127);
        par[0][TP_E4] = 0;
        held_rms(57, buf, &finite);
        r0 = 0.0f;
        for (i = 0; i < 60 * N; i++)
            if (fabs_f(buf[i]) > r0)
                r0 = fabs_f(buf[i]);
        for (i = 40 * N; i < 60 * N && nl < 64; i++) {   /* (the gain ramps have settled by here) */
            int j, seen = 0;
            for (j = 0; j < nl; j++)
                seen |= fabs_f(lv[j] - buf[i]) < r0 * 0.01f;
            if (!seen)
                lv[nl++] = buf[i];
        }
        printf("    crush bits at amount 127: %d levels\n", nl);
        check("crush (bits) quantises: at most 12 levels", nl <= 12);
        char_sound(EG_KNIT, CT_CRUSH, 127, 0, 127);
        par[0][TP_E4] = 0;
        held_rms(57, buf, &finite);
        for (i = 40 * N + 1; i < 60 * N; i++)
            held += fabs_f(buf[i] - buf[i - 1]) < r0 * 1e-3f;
        printf("    crush rate at amount 127: %.0f %% of samples held\n", 100.0 * held / (20.0 * N));
        check("crush (rate) holds samples: 90 % repeat", held > 18 * N);
    }

    /* t_ring_gone (Task 18d, owner 2026-11-15: the ring type cut): its number, 4, stays reserved in the format. No value
     * of the type's range is named ring; a raw 4 (a byte no loader mapped: a lock, a script) plays as off, on a voice
     * (bit for bit, the mix and amount up) and on a kit's bus, and its picture is off's */
    {
        static float off[60 * N];
        int v, named = 0, same = 1;
        uint8_t pp[NTP] = {0};
        const tp_info_t *ti = tp_info(TP_CTYPE, EG_KNIT);
        chbus_t cb0 = {0}, cb4 = {0};
        float l0[64], r0[64], l4[64], r4[64];
        for (v = ti->lo; v <= ti->hi; v++) {
            tp_text(TP_CTYPE, v, EG_KNIT, num, unit);
            named += !strcmp(num, "ring");
        }
        check("t_ring_gone: no character type is named ring", named == 0);
        char_sound(EG_RAYON, CT_OFF, 127, 48, 127);
        held_rms(57, off, &finite);
        char_sound(EG_RAYON, 4, 127, 48, 127);
        held_rms(57, buf, &finite);
        check("t_ring_gone: a raw 4 on a voice plays as off, bit for bit", !memcmp(off, buf, sizeof off));
        for (v = 0; v < 64; v++)
            l0[v] = l4[v] = 0.5f * sinf((float)v * 0.3f), r0[v] = r4[v] = 0.4f * cosf((float)v * 0.2f);
        pp[TP_CAMT] = 127;
        pp[TP_CTONE] = 48;
        pp[TP_CMIX] = 127;
        pp[TP_CTYPE] = CT_OFF;
        char_bus(&cb0, pp, l0, r0, 64);
        pp[TP_CTYPE] = 4;
        char_bus(&cb4, pp, l4, r4, 64);
        check("t_ring_gone: a raw 4 on a kit's bus passes it as off", !memcmp(l0, l4, sizeof l0) && !memcmp(r0, r4, sizeof r0));
        for (v = 0; v <= 20; v++)
            same &= char_picture(pp, (float)v / 20.0f) == (float)v / 20.0f;
        check("t_ring_gone: a raw 4's picture is off's", same);
    }

    /* a flat tilt (tone 64) passes the voice as it is: the stage's path (filter, stage, outputs) matches the plain
     * one, mono and stereo, every filter type */
    {
        int st, ft;
        float worst = 0.0f;
        for (st = 0; st < 2; st++)
            for (ft = 0; ft < NFT; ft++) {
                char_sound(EG_KNIT, CT_OFF, 64, 64, 127);
                par[0][TP_E4] = (uint8_t)(st ? 100 : 0);
                par[0][TP_FTYPE] = (uint8_t)ft;
                par[0][TP_CUT] = 90;
                held_rms(57, ref, &finite);
                par[0][TP_CTYPE] = CT_TILT;
                held_rms(57, buf, &finite);
                for (i = 0; i < 60 * N; i++)
                    if (fabs_f(buf[i] - ref[i]) > worst)
                        worst = fabs_f(buf[i] - ref[i]);
            }
        printf("    a flat tilt against off: %g at most\n", (double)worst);
        check("a flat tilt matches off (mono, stereo, every filter)", worst < 1e-4f);
    }
    /* mix 0: a bypass, sample for sample; mix 127 is not */
    char_sound(EG_KNIT, CT_OFF, 100, 64, 127);
    held_rms(60, ref, &finite);
    char_sound(EG_KNIT, CT_FOLD, 100, 64, 0);
    held_rms(60, buf, &finite);
    check("character mix 0 is bit-identical to off", !memcmp(buf, ref, sizeof buf));
    char_sound(EG_KNIT, CT_FOLD, 100, 64, 127);
    held_rms(60, buf, &finite);
    check("character mix 100 % differs", memcmp(buf, ref, sizeof buf) != 0);

    /* a lock on the amount and the LFO on it change the sound */
    char_sound(EG_KNIT, CT_DRIVE, 0, 127, 127);
    held_rms(60, ref, &finite);
    synth_init(S, par);
    synth_lock(S, 0, TP_CAMT, 127);
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (i = 0; i < 60; i++)
        block(N, &finite);
    ok = 0;
    for (i = 0; i < N; i++)
        ok |= fabs_f(L[i] - ref[29 * N + i]) > 1e-3f;
    check("a lock on the character's amount changes the sound", ok);
    char_sound(EG_KNIT, CT_DRIVE, 0, 127, 127);
    par[0][TP_LTYPE] = LT_WAVE;
    par[0][TP_LSPEED] = 100;
    par[0][TP_LAMT] = 127;
    par[0][TP_LDEST] = LD_AMP + LD_FREE;
    par[0][TP_LX] = 3;
    held_rms(60, buf, &finite);
    check("the LFO on the character's amount changes the sound", memcmp(buf, ref, sizeof buf) != 0);
    check("character renders stay finite", finite);
}

/* 16 voices of stack, stereo (spread up) and mono, lp24, through each character type: instructions per sample
 * per voice */
static void bench_char(void)
{
    int ty, st;
    double off = 0.0;
    for (st = 1; st >= 0; st--)
    for (ty = 0; ty < NCT; ty++) {
        if (ty == 0)
            printf("\nbenchmark: the character stage, 16 voices of stack (%s), lp24 (mean / worst block, + over off)\n",
                   st ? "stereo" : "mono");
        int t, b, finite = 1;
        uint64_t total = 0, worst = 0;
        double m;
        reset();
        for (t = 0; t < NTRK; t++) {
            sound_default(par[t], EG_KNIT);
            par[t][TP_FTYPE] = FT_LP24;
            par[t][TP_E4] = (uint8_t)(st ? 100 : 0);
            par[t][TP_CTYPE] = (uint8_t)ty;
            par[t][TP_CAMT] = 90;
            par[t][TP_CTONE] = 100;
        }
        for (t = 0; t < NVOICE; t++)
            synth_note_on(S, t % NTRK, 48 + t * 2, 100, 0, (uint32_t)t);
        for (b = 0; b < 400; b++) {
            uint64_t i0 = instr_now(), di;
            block(N, &finite);
            di = instr_now() - i0;
            if (b >= 20) {
                total += di;
                if (di > worst)
                    worst = di;
            }
        }
        m = (double)total / (380.0 * N * NVOICE);
        if (ty == 0)
            off = m;
#ifdef __APPLE__
        printf("  %-10s %6.1f / %6.1f   %+6.1f\n", CT_N[ty], m, (double)worst / (double)(N * NVOICE), m - off);
#else
        (void)off;                                   /* (the instruction counts are macOS's: here a clock) */
        printf("  %-10s %6.3f us / sample / voice (clock)\n", CT_N[ty], m / (double)CLOCKS_PER_SEC * 1e6);
#endif
    }
}

/* knit's voices spread evenly about the centre at every count and width: a centred sound's left and right within
 * 0.5 dB (upstream 39511e2, fm1-loom#15: an even count's last voice had no left partner, and leaned right) */
static void knit_balance_tests(void)
{
    static const int W[3] = {0, 64, 127};
    int worst_n = 0, worst_w = 0, finite = 1;
    float worst = 0.0f;
    for (int n = 1; n <= 7; n++)
        for (int j = 0; j < 3; j++) {
            double el = 0.0, er = 0.0;
            float d;
            char_sound(EG_KNIT, CT_OFF, 0, 64, 127);
            par[0][TP_E3] = (uint8_t)n;
            par[0][TP_E4] = (uint8_t)W[j];
            synth_init(S, par);
            synth_tempo(S, 120.0f);
            synth_note_on(S, 0, 57, 100, 0, 1);
            for (int b = 0; b < 1200; b++) {     /* (7 s: the detuned voices beat, and a second's window reads that) */
                block(N, &finite);
                if (b < 30)
                    continue;
                for (int i = 0; i < N; i++)
                    el += (double)L[i] * (double)L[i], er += (double)R[i] * (double)R[i];
            }
            d = (float)(10.0 * log10(er / el));
            if (fabs_f(d) > fabs_f(worst))
                worst = d, worst_n = n, worst_w = W[j];
        }
    printf("    knit's balance: worst %+.2f dB (right over left) at %d voices, width %d\n", (double)worst, worst_n, worst_w);
    check("knit: left and right within 0.5 dB at every voice count and width", finite && fabs_f(worst) <= 0.5f);
}
/* a kit's character (char_bus): on the kit's summed pair, off by default and at mix 0, every type finite */
static void kit_char_tests(void)
{
    static float l[4096], r[4096], l0[4096];
    uint8_t p[NTP];
    chbus_t c;
    int i, ty, finite = 1, same;
    sound_default(p, EG_DRUMLINE);
    check("kit character: off by default", p[TP_CTYPE] == CT_OFF);
    for (ty = 0; ty < NCT; ty++) {
        if (ct_gone(ty))                         /* (4, the ring: cut, Task 18d) */
            continue;
        memset(&c, 0, sizeof c);
        p[TP_CTYPE] = (uint8_t)ty;
        p[TP_CAMT] = 100;
        p[TP_CTONE] = 64;
        p[TP_CMIX] = 127;
        for (i = 0; i < 4096; i++) {
            l0[i] = 0.6f * sinf((float)i * (6.2831853f * 110.0f / 44100.0f)) * (float)(4096 - i) / 4096.0f;
            l[i] = l0[i];
            r[i] = -l0[i];
        }
        for (i = 0; i < 4096; i += 256)
            char_bus(&c, p, l + i, r + i, 256);
        same = 1;
        for (i = 0; i < 4096; i++) {
            if (!(l[i] == l[i]) || fabsf(l[i]) > 4.0f || fabsf(r[i]) > 4.0f)
                finite = 0;
            if (l[i] != l0[i] || r[i] != -l0[i])
                same = 0;
        }
        if (ty == CT_OFF)
            check("kit character off: the pair untouched", same);
        else if (same) {
            char w[64];
            snprintf(w, sizeof w, "kit character %d changes the pair", ty);
            check(w, 0);
        }
        if (ty == CT_DRIVE) {                    /* mix 0: untouched too */
            memset(&c, 0, sizeof c);
            p[TP_CMIX] = 0;
            for (i = 0; i < 4096; i++)
                l[i] = r[i] = l0[i];
            char_bus(&c, p, l, r, 4096);
            for (i = 0, same = 1; i < 4096; i++)
                same &= l[i] == l0[i];
            check("kit character at mix 0: untouched", same);
        }
    }
    check("kit character: every type finite and bounded", finite);
}

#if MOD_SONG
/* a voice held over a sound change (synth_hold_sound: a machine scene's sound landing at its line; Task 5 fix 2): it
 * plays out on its own sound, and the pool's admission counts its own unison; a new note, a steal, a mono note: the
 * track's sound again */
static int held_count(void)
{
    int n = 0;
    for (int i = 0; i < NVOICE; i++)
        n += synth_host_held(S, i);
    return n;
}
static void hold_tests(void)
{
    int finite = 1, b, saws_before;
    printf("-- held voices (a scene's sound at its line)\n");
    reset();
    par[0][TP_E3] = 7;                           /* knit, a 7-saw unison pad */
    par[0][TP_X2] = 0;
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (b = 0; b < 8; b++)
        block(32, &finite);
    saws_before = synth_host_saws(S);
    synth_hold_sound(S, 0);
    par[0][TP_E3] = 1;                           /* the new sound: one saw */
    synth_all_off(S, 0);
    for (b = 0; b < 4; b++)
        block(32, &finite);
    check("a held 7-unison voice counts 7 saws after its track went to 1", saws_before == 7 && synth_host_saws(S) == 7);
    check("one voice held", held_count() == 1);
    synth_note_on(S, 0, 64, 100, 0, 2);          /* a new note: the track's sound (1 saw), the held one still 7 */
    block(32, &finite);
    check("a new note beside it: not held, its own 1 saw", held_count() == 1 && synth_host_saws(S) == 8);
    synth_limit(S, 1);                           /* one voice in the pool: the next note steals the held one */
    synth_all_off(S, 0);
    reset();
    par[0][TP_E3] = 7;
    synth_note_on(S, 0, 60, 100, 0, 1);
    block(32, &finite);
    synth_hold_sound(S, 0);
    synth_limit(S, 1);
    synth_note_on(S, 0, 67, 100, 0, 3);
    for (b = 0; b < 40; b++)                     /* (past the steal fade, <= 6 ms) */
        block(32, &finite);
    check("a steal of the held voice: the new note reads its track", held_count() == 0);
    reset();
    par[0][TP_VMODE] = VM_LEGATO;                /* a mono voice held: the next note must not glide on it */
    synth_note_on(S, 0, 60, 100, 0, 1);
    block(32, &finite);
    synth_hold_sound(S, 0);
    synth_note_on(S, 0, 62, 100, 0, 4);
    block(32, &finite);
    check("a legato note after a hold: a voice of its own (the held one still held)", held_count() == 1 &&
          synth_track_held(S, 0) >= 1);
    check("held voices: finite", finite);
    reset();
}
#endif

/* (sm B2a, upstream 7c01e4c) the load check at a note's start (find_voice): a new note is admitted on a free voice only
 * up to LOAD_ADMIT (80 %) of the block's predicted load; past it the quietest release tail makes room (its fade),
 * a held note is never cut for the load (none fading: the free voice after all); under it, the free voice as ever.
 * The host has no load prediction of its own: on the FM-1 engine.c feeds synth_load_hint the last block's measured load
 * and each track's cost_m is its voices' measured time (synth_clock = plat_cycles). Here both are forced: the cost by
 * a fake synth_clock that advances LA_TICK at every read (a track's cost_m then a fixed, deterministic share a frame),
 * the load by synth_load_hint. Without a clock (dsp_hash, the scenarios under a fixed load: plat_cycles 0) every cost
 * is 0 and the check never fires */
#define LA_TICK 1000u
static uint32_t la_t;
static uint32_t la_clock(void) { return la_t += LA_TICK; }
static void la_block(int *finite)                /* a block as engine.c renders it: synth_vinfo's "started this block"
                                                  * cleared first (a voice's first block is its set-up, not measured) */
{
    memset((void *)synth_vinfo, 0, sizeof synth_vinfo);
    block(N, finite);
}
static void la_setup(int tail, int timed)   /* track 0: three held notes (tags 1..3), and with tail a fourth let go */
{
    int b, k, finite = 1;
    for (k = 0; k < NTRK; k++)
        sound_default(par[k], EG_RAYON);
    par[0][TP_VMODE] = VM_POLY;
    par[0][TP_S] = 127;
    par[0][TP_R] = 120;                          /* (a long release: the tail still sounds when the new note comes) */
    memcpy(par[1], par[0], NTP_SOUND);         /* (track 1 alike: the chord check's tails) */
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_clock = timed ? la_clock : 0;
    la_t = 0;
    for (k = 1; k <= 3; k++)
        synth_note_on(S, 0, 48 + 4 * k, 100, 0, (uint32_t)k);
    if (tail)
        synth_note_on(S, 0, 72, 100, 0, 9);
    for (b = 0; b < 8; b++)                      /* (the track's cost measured) */
        la_block(&finite);
    if (tail) {
        synth_note_off(S, 0, 9);
        la_block(&finite);
    }
}
static int la_note(uint32_t hint, int *voices, int *held)   /* a new note at a predicted load hint %: the steals */
{
    uint32_t s0 = synth_load_steals;
    int b, finite = 1;
    synth_load_hint(S, hint);
    synth_note_on(S, 0, 79, 100, 0, 20);
    for (b = 0; b < 6; b++)                      /* (past a steal's fade, <= 6 ms) */
        la_block(&finite);
    *voices = synth_voices_used(S);
    *held = synth_track_held(S, 0);
    return (int)(synth_load_steals - s0) + (finite ? 0 : 1000);
}
static void load_admit_tests(void)
{
    int st, v, h, edge = -1, hint;
    printf("-- the load check at a note's start (find_voice, LOAD_ADMIT 80 %%: sm B2a, 7c01e4c)\n");
    for (hint = 0; hint <= 100 && edge < 0; hint++) {   /* (where the check starts: 80 % less the track's share) */
        la_setup(1, 1);
        if (la_note((uint32_t)hint, &v, &h) == 1)
            edge = hint;
    }
    printf("    a note takes a release tail from a predicted %d %% on (LOAD_ADMIT less the track's share a note)\n", edge);
    check("load: the check starts under 80 % (a cost measured), not at 0", edge > 40 && edge < 80);
    la_setup(1, 1);
    st = la_note(85, &v, &h);
    check("load 85 % (over 80), a tail fading: the tail makes room (a steal; 4 voices, 4 held)", st == 1 && v == 4 && h == 4);
    la_setup(0, 1);
    st = la_note(95, &v, &h);
    check("load 95 %, no tail: no held note cut (no steal; a free voice: 4 voices, 4 held)", st == 0 && v == 4 && h == 4);
    la_setup(1, 1);
    st = la_note(30, &v, &h);
    check("load 30 % (under 80): a free voice as ever (no steal; 5 voices, the tail kept)", st == 0 && v == 5 && h == 4);
    la_setup(1, 0);
    st = la_note(95, &v, &h);
    check("no clock (the host's renders): no cost, no check (a free voice at 95 %)", st == 0 && v == 5 && h == 4);
    {   /* (B2 fix 1) a chord in one block: each admitted note adds its share to the block's predicted load
         * (load_pred += add), so at 75 % the first of three notes takes a free voice and the next two, now past 80,
         * take release tails (four let go on track 1; track 0 stays under its own cap) */
        int b, k, finite = 1;
        uint32_t s0;
        la_setup(0, 1);
        for (k = 0; k < 4; k++)
            synth_note_on(S, 1, 60 + 2 * k, 100, 0, (uint32_t)(30 + k));
        for (b = 0; b < 2; b++)
            la_block(&finite);
        for (k = 0; k < 4; k++)
            synth_note_off(S, 1, (uint32_t)(30 + k));
        la_block(&finite);
        s0 = synth_load_steals;
        synth_load_hint(S, 75);
        for (k = 0; k < 3; k++)                  /* (no block between: one chord) */
            synth_note_on(S, 0, 70 + k, 100, 0, (uint32_t)(40 + k));
        for (b = 0; b < 6; b++)
            la_block(&finite);
        st = (int)(synth_load_steals - s0);
        printf("    a chord of 3 at 75 %%: %d steals, %d voices sounding, track 0 holds %d\n", st, synth_voices_used(S),
               synth_track_held(S, 0));
        check("load 75 %, a chord of three in one block: the first a free voice, the next two release tails (the "
              "block's load adds up)", finite && st == 2 && synth_track_held(S, 0) == 6 && synth_voices_used(S) == 8);
    }
    synth_clock = 0;
    reset();
}

/* t_cane_restrike (up U7, upstream fdd1379): in poly, a cane note struck again at its pitch chokes the track's cane voices
 * already sounding that note (their release ~8 ms, the knob's again at the voice's next note) before its own voice is
 * taken, as a string re-plucked damps what it was doing. Seen by the voice counts: the new note takes a free voice (it
 * is held at once: not mid-steal, synth_track_held counts no voice in a steal), and ~30 ms later it is the only voice
 * left; under the overload guard (synth_limit 2) a run of re-strikes 120 ms apart never steals. Another pitch, a
 * non-cane engine and a mono cane sound are not choked */
static int preset_named(const char *name)
{
    int k;
    for (k = 0; k < NPRESETS; k++)
        if (!strcmp(PRESETS[k].name, name))
            return k;
    return -1;
}
static void cr_ms(int ms, int *finite)           /* render ms milliseconds in 32-frame blocks */
{
    int n = (int)((float)ms * SY_SR * 0.001f) / 32, b;
    for (b = 0; b < n; b++)
        block(32, finite);
}
static void cr_setup(const char *preset)
{
    int t;
    synth_limit(S, NVOICE);
    reset();
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], EG_KNIT);
    load_preset(0, preset_named(preset));
    synth_init(S, par);
    synth_tempo(S, 120.0f);
}
/* strike note a (gate 60 ms, or held with gate < 0), then note b 120 ms after the first: the track's voices held just
 * after b's note on, and the voices sounding 30 ms after it */
static void cr_pair(const char *preset, int a, int b, int gate, int *held_after, int *used_30, int *finite)
{
    cr_setup(preset);
    synth_note_on(S, 0, a, 100, 0, 1);
    if (gate >= 0) {
        cr_ms(gate, finite);
        synth_note_off(S, 0, 1);
        cr_ms(120 - gate, finite);
    } else
        cr_ms(120, finite);
    synth_note_on(S, 0, b, 100, 0, 2);
    *held_after = synth_track_held(S, 0);
    cr_ms(30, finite);
    *used_30 = synth_voices_used(S);
}
static void cane_restrike_tests(void)
{
    int h, u, finite = 1, k, steals, maxu, ok;
    char what[128];
    printf("-- cane: a string struck again at its pitch stops ringing first (up U7, fdd1379)\n");
    check("cane restrike: the presets are there (cane poly, bowed mono)", preset_named("cane") >= 0 &&
          PRESETS[preset_named("cane")].par[TP_ENGINE] == EG_CANE && PRESETS[preset_named("cane")].par[TP_VMODE] == VM_POLY &&
          preset_named("bowed") >= 0 && PRESETS[preset_named("bowed")].par[TP_VMODE] != VM_POLY);
    cr_pair("cane", 60, 60, 60, &h, &u, &finite);
    sprintf(what, "cane restrike, let go: the new note a free voice (held %d), alone 30 ms on (%d voices)", h, u);
    check(what, h == 1 && u == 1);
    cr_pair("cane", 60, 60, -1, &h, &u, &finite);
    sprintf(what, "cane restrike, still held: the old one choked (held %d), alone 30 ms on (%d voices)", h, u);
    check(what, h == 1 && u == 1);
    cr_pair("cane", 60, 64, -1, &h, &u, &finite);
    sprintf(what, "cane, another pitch: both ring (held %d, %d voices)", h, u);
    check(what, h == 2 && u == 2);
    cr_pair("cane", 60, 60, 60, &h, &u, &finite);   /* the choked voice's next note: the knob's release again */
    synth_note_off(S, 0, 2);
    cr_ms(1000, &finite);                        /* (both gone: the choked one long since, 2 by its knob's release) */
    u = synth_voices_used(S);
    synth_note_on(S, 0, 60, 100, 0, 3);          /* a strike on a quiet track (the first free voice: the choked one's) */
    cr_ms(20, &finite);
    synth_note_off(S, 0, 3);
    cr_ms(100, &finite);
    sprintf(what, "cane: after a choke, the next note's release is the knob's (quiet %d; %d voice at +100 ms)", u,
            synth_voices_used(S));
    check(what, u == 0 && synth_voices_used(S) == 1);
    {   /* the guard (synth_limit 2), eight strikes of one pitch 120 ms apart, gates 60 ms: no steal (each new note held at
         * once), never more than two voices */
        cr_setup("cane");
        synth_limit(S, 2);
        steals = 0;
        maxu = 0;
        for (k = 0; k < 8; k++) {
            synth_note_on(S, 0, 60, 100, 0, (uint32_t)(10 + k));
            steals += synth_track_held(S, 0) != 1;
            cr_ms(60, &finite);
            maxu = synth_voices_used(S) > maxu ? synth_voices_used(S) : maxu;
            synth_note_off(S, 0, (uint32_t)(10 + k));
            cr_ms(60, &finite);
        }
        synth_limit(S, NVOICE);
        sprintf(what, "cane restrikes under the guard (2 voices): %d steals, at most %d voices", steals, maxu);
        check(what, steals == 0 && maxu <= 2);
    }
    cr_pair("knit pluck", 60, 60, -1, &h, &u, &finite);
    ok = preset_named("knit pluck") >= 0 && PRESETS[preset_named("knit pluck")].par[TP_ENGINE] != EG_CANE;
    sprintf(what, "knit, the same pitch again, held: not choked (held %d, %d voices)", h, u);
    check(what, ok && h == 2 && u == 2);
    cr_setup("cane");                            /* the track turned to knit under a ringing cane note: knit's note there
                                                  * chokes nothing */
    synth_note_on(S, 0, 60, 100, 0, 1);
    cr_ms(120, &finite);
    load_preset(0, preset_named("knit pluck"));
    synth_note_on(S, 0, 60, 100, 0, 2);
    h = synth_track_held(S, 0);
    cr_ms(30, &finite);
    u = synth_voices_used(S);
    sprintf(what, "a knit note on the track over its old cane note: not choked (held %d, %d voices)", h, u);
    check(what, h == 2 && u == 2);
    cr_pair("bowed", 60, 60, -1, &h, &u, &finite);
    sprintf(what, "cane mono (bowed), the same pitch again: its one voice retriggers (held %d, %d voice)", h, u);
    check(what, h == 1 && u == 1);
    check("cane restrike: finite", finite);
    synth_limit(S, NVOICE);
    reset();
}

/* up U13c (upstream fec6ab7 + fdd5480): a mono track's second note arriving while its voice is mid-steal. The pool is
 * full (tracks 0..3 hold 4 notes each: 16 voices) or full of release tails; mono track 4 plays a two-note chord, the
 * second note 0..8 blocks (256 frames, ~5.8 ms each) after the first. Whatever the gap: track 4 holds one voice from
 * its first note on (synth_held_trk: a key down, or waiting for one once its steal ends), never two while the keys
 * are down, one sounding and held when they go up (synth_track_held), and once the tails have gone none at all.
 * Unfixed: a note arriving in the steal's fade-out (fec6ab7) or in its fade-in (steal phase 2, gone with fdd5480)
 * took a second voice, and the first held its note for good. 3 engines x pool held / tails x 9 gaps = 54 cases (the
 * 2026-12-05 sweep critic's ms3.c; on df8047f 27 stuck, 12 with fec6ab7 alone), each in mono and in legato (up U13c
 * fix, review M2: fec6ab7's hunk is the mono/legato branch's): 108. The result: bit 0 stuck at the end, bit 1 not one
 * held at the first note, bit 2 two held while down, bit 3 not one held and sounding at the key-up, bit 4 not finite,
 * bit 5 (up U13c fix, review I2) the held voice not playing the second note, the last one down (last-note priority:
 * a note arriving mid-fade is the one the steal starts, pend_note) */
static int ms_run(int eng, int mode, int fill_held, int d)
{
    int t, b, k, finite = 1, r = 0;
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], eng);
    par[4][TP_VMODE] = (uint8_t)mode;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    for (t = 0; t < 4; t++)
        for (k = 0; k < 4; k++)
            synth_note_on(S, t, 48 + 12 * t + 3 * k, 100, 0, 100 + (uint32_t)k);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    if (!fill_held) {
        for (t = 0; t < 4; t++)
            for (k = 0; k < 4; k++)
                synth_note_off(S, t, 100 + (uint32_t)k);
        block(N, &finite);
    }
    synth_note_on(S, 4, 60, 127, 0, 1);
    r |= synth_held_trk(S, 4) != 1 ? 2 : 0;
    for (b = 0; b < d; b++) {
        block(N, &finite);
        r |= synth_held_trk(S, 4) > 1 ? 4 : 0;
    }
    synth_note_on(S, 4, 64, 127, 0, 2);
    for (b = 0; b < 8; b++) {
        r |= synth_held_trk(S, 4) > 1 ? 4 : 0;
        block(N, &finite);
    }
    r |= synth_held_trk(S, 4) > 1 ? 4 : 0;
    r |= synth_held_trk(S, 4) != 1 || synth_track_held(S, 4) != 1 ? 8 : 0;
    r |= synth_held_note_trk(S, 4) != 64 ? 32 : 0;
    synth_note_off(S, 4, 1);
    synth_note_off(S, 4, 2);
    for (t = 0; t < 4; t++)
        for (k = 0; k < 4; k++)
            synth_note_off(S, t, 100 + (uint32_t)k);
    for (b = 0; b < 1500; b++)                   /* ~8 s */
        block(N, &finite);
    r |= synth_held_trk(S, 4) || synth_track_held(S, 4) ? 1 : 0;
    return r | (finite ? 0 : 16);
}

static void mono_steal_gap_tests(void)
{
    static const int engs[] = {EG_KNIT, EG_ACID, EG_RAYON};
    static const char *const nm[] = {"knit", "acid", "rayon"};
    char what[128];
    int m, e, h, d, stuck = 0, other = 0, wrong = 0;
    for (m = 0; m < 2; m++)
        for (e = 0; e < 3; e++)
            for (h = 0; h < 2; h++)
                for (d = 0; d <= 8; d++) {
                    int r = ms_run(engs[e], m ? VM_LEGATO : VM_MONO, h, d);
                    if (r)
                        printf("    mono steal gap: %s %s, pool %s, gap %d blocks:%s%s%s%s%s%s\n", m ? "legato" : "mono",
                               nm[e], h ? "held" : "tails", d, r & 1 ? " stuck" : "",
                               r & 2 ? " not held at its first note" : "", r & 4 ? " two held" : "",
                               r & 8 ? " not one held at the key-up" : "", r & 16 ? " not finite" : "",
                               r & 32 ? " not the last note" : "");
                    stuck += r & 1;
                    wrong += (r & 32) != 0;
                    other += (r & ~1 & ~32) != 0;
                }
    sprintf(what, "a mono/legato chord mid-steal, 108 cases: %d stuck, %d not the last note, %d otherwise wrong", stuck,
            wrong, other);
    check(what, stuck == 0 && wrong == 0 && other == 0);
}

/* up U13c fix (review I2): the first key let go while the steal still fades, the second still down. Tracks 0..3 hold
 * the pool (16 loud voices); mono (or legato) track 4 presses A (60: it steals), 32 frames on B (64: the pend note
 * now), 32 frames on lets A go, still mid-fade (checked: neither side counts the voice). The steal ends: one voice
 * held, playing B; B let go, nothing left. Unfixed pend_tag (A's still): A's note off matched the pending note
 * (synth_note_off's `pend_tag == tag`) and B started released, its key down.
 * up U13c tidy (review r2 M1, M2): order 1 lets A go first (32 frames on, mid-fade: nothing held), then presses B 16
 * frames later, still mid-fade: B's note on must mark the pending note held again (pend_held), or B starts released
 * with its key down (silence). Both orders: A at velocity 127 with no glide, B at 90 with a 200 ms glide; the voice
 * the steal starts plays B's velocity and B's glide (pend_vel, pend_glide), not A's */
static int ms_keyup_run(int eng, int mode, int order)
{
    int t, b, k, vel, finite = 1, r = 0;
    float gk = -1.0f, gk_b = 1.0f - expf(-(float)SY_CHUNK * 1000.0f / (200.0f * SY_SR));
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], eng);
    par[4][TP_VMODE] = (uint8_t)mode;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    for (t = 0; t < 4; t++)
        for (k = 0; k < 4; k++)
            synth_note_on(S, t, 48 + 12 * t + 3 * k, 100, 0, 100 + (uint32_t)k);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    synth_note_on(S, 4, 60, 127, 0, 1);
    block(32, &finite);
    if (order == 0) {
        synth_note_on(S, 4, 64, 90, 200, 2);
        block(32, &finite);
        synth_note_off(S, 4, 1);
    } else {
        synth_note_off(S, 4, 1);
        r |= synth_track_held(S, 4) != 0 || synth_held_trk(S, 4) != 0 ? 1 : 0;   /* (mid-fade, nothing held) */
        block(16, &finite);
        synth_note_on(S, 4, 64, 90, 200, 2);
    }
    r |= synth_track_held(S, 4) != 0 || synth_held_trk(S, 4) != 1 ? 1 : 0;   /* (still mid-fade, B pending held) */
    for (b = 0; b < 8; b++)
        block(N, &finite);
    r |= synth_held_trk(S, 4) != 1 || synth_track_held(S, 4) != 1 ? 2 : 0;
    r |= synth_held_note_trk(S, 4) != 64 ? 4 : 0;
    vel = synth_held_vel_trk(S, 4, &gk);
    r |= vel != 90 || fabsf(gk - gk_b) > 0.05f * gk_b ? 32 : 0;
    synth_note_off(S, 4, 2);
    for (t = 0; t < 4; t++)
        for (k = 0; k < 4; k++)
            synth_note_off(S, t, 100 + (uint32_t)k);
    for (b = 0; b < 1500; b++)
        block(N, &finite);
    r |= synth_held_trk(S, 4) || synth_track_held(S, 4) ? 8 : 0;
    return r | (finite ? 0 : 16);
}

static void mono_steal_keyup_tests(void)
{
    static const int engs[] = {EG_KNIT, EG_ACID, EG_RAYON};
    static const char *const nm[] = {"knit", "acid", "rayon"};
    char what[160];
    int o, m, e, bad_n = 0;
    for (o = 0; o < 2; o++)
        for (m = 0; m < 2; m++)
            for (e = 0; e < 3; e++) {
                int r = ms_keyup_run(engs[e], m ? VM_LEGATO : VM_MONO, o);
                if (r)
                    printf("    mono steal key-up (%s): %s %s:%s%s%s%s%s%s\n", o ? "A up, then B down" : "B down, then A up",
                           m ? "legato" : "mono", nm[e], r & 1 ? " not mid-fade as expected" : "",
                           r & 2 ? " not one held" : "", r & 4 ? " not the held note" : "", r & 8 ? " stuck" : "",
                           r & 16 ? " not finite" : "", r & 32 ? " not B's velocity/glide" : "");
                bad_n += r != 0;
            }
    sprintf(what, "a mono/legato steal, the first key up mid-fade (before or after the second down): one held, the "
                  "second's note, velocity and glide (%d of 12 wrong)", bad_n);
    check(what, bad_n == 0);
}

/* up U13c fix (review I1): another track's steal of a mono track's voice. Tracks 0..2 hold 15 voices; mono track 4
 * plays a note and lets it go; track 5's note steals that releasing voice (the pool's one free-ish voice); track 4's
 * next note comes mid-fade. The voice is track 5's now (fec6ab7's `v->trk == trk`): track 4's note takes a voice of its
 * own (find_voice), both are held, and once every key is up neither track holds one. Without the guard track 4's
 * note was written into track 5's pending note: track 4's note lost, track 5 held 2 for good (the reviewer's case,
 * rvadd.py) */
static void other_trk_steal_tests(void)
{
    int t, b, k, m, ok = 1;
    for (m = 0; m < 2; m++) {
        int finite = 1, mid, end5, end4, n4;
        for (t = 0; t < NTRK; t++)
            sound_default(par[t], EG_KNIT);
        par[4][TP_VMODE] = (uint8_t)(m ? VM_LEGATO : VM_MONO);
        synth_init(S, par);
        synth_tempo(S, 120.0f);
        for (t = 0; t < 3; t++)
            for (k = 0; k < 5; k++)
                synth_note_on(S, t, 48 + 12 * t + 2 * k, 100, 0, 100 + (uint32_t)k);
        synth_note_on(S, 4, 60, 100, 0, 1);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        synth_note_off(S, 4, 1);
        block(N, &finite);
        synth_note_on(S, 5, 72, 100, 0, 7);  /* steals track 4's releasing voice */
        synth_note_on(S, 4, 64, 100, 0, 2);  /* track 4, its mono voice now track 5's, mid-steal */
        for (b = 0; b < 10; b++)
            block(N, &finite);
        mid = synth_held_trk(S, 5) * 10 + synth_held_trk(S, 4);
        n4 = synth_held_note_trk(S, 4);
        synth_note_off(S, 4, 2);
        synth_note_off(S, 5, 7);
        for (t = 0; t < 3; t++)
            for (k = 0; k < 5; k++)
                synth_note_off(S, t, 100 + (uint32_t)k);
        for (b = 0; b < 1500; b++)
            block(N, &finite);
        end5 = synth_held_trk(S, 5) + synth_track_held(S, 5);
        end4 = synth_held_trk(S, 4) + synth_track_held(S, 4);
        if (mid != 11 || n4 != 64 || end5 || end4 || !finite) {
            printf("    other track's steal, %s: held5*10+held4 %d (11), track 4 plays %d (64), after every key up held5 %d "
                   "held4 %d\n", m ? "legato" : "mono", mid, n4, end5, end4);
            ok = 0;
        }
    }
    check("another track's steal of a mono/legato voice: both notes held, nothing stuck", ok);
}

/* up U13c (upstream fdd5480): a note that steals a sounding voice attacks at once. One voice in the pool (synth_limit
 * 1), a quiet note (velocity 12) let go into a long release (127), then a loud one (127) at another pitch takes its
 * voice: its first 32-frame block over half its own later peak comes within 10 ms (the fade-out, then its own attack
 * from 0), and that peak is the free voice's within 3 dB. Unfixed: the old note's 15 ms fade-out, then the new one's
 * 15 ms fade-in (~22 ms here). Control: the same note on a free voice, the same bound. With sustain 20 the tail is
 * quiet (its level ~0.16): the steal ends (the new note held: synth_track_held) within 3 ms, the fade's slope as from
 * full level (6 ms) */
static float sa_ref;
static int sa_ms(int steal, int eng, int sus, int *fade_ms)
{
    int t, b, finite = 1;
    float pk[64], ref = 0.0f;
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], eng);
    par[0][TP_A] = 0;
    par[0][TP_S] = (uint8_t)sus;
    par[0][TP_R] = 127;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_limit(S, 1);
    if (steal) {
        synth_note_on(S, 0, 48, 12, 0, 1);
        for (b = 0; b < 40; b++)
            block(32, &finite);
        synth_note_off(S, 0, 1);
        for (b = 0; b < 10; b++)
            block(32, &finite);
    }
    synth_note_on(S, 0, 67, 127, 0, 2);
    *fade_ms = 9999;
    for (b = 0; b < 64; b++) {
        pk[b] = block(32, &finite);
        if (*fade_ms == 9999 && synth_track_held(S, 0) == 1)
            *fade_ms = (b + 1) * 32 * 1000 / 44100;
    }
    for (b = 48; b < 64; b++)                    /* (its peak 32..46 ms on) */
        ref = fm_fmaxf_t(ref, pk[b]);
    for (b = 0; b < 64 && pk[b] < 0.5f * ref; b++)
        ;
    synth_limit(S, NVOICE);
    sa_ref = ref;
    return finite ? b * 32 * 1000 / 44100 : 9999;
}

/* up U13c fix (review M1): STEAL_MIN (0.25) floors the fade's divisor, so even a near-silent tail fades over at least
 * 1.5 ms (66 frames: the click guard). A quiet note (velocity 12, sustain 2: level ~0.016) let go into a long release,
 * then a loud note steals its voice; the frames, counted in 16-frame steps (the sub-block), until the new note holds
 * the voice. A fade done within one sub-block reads 64 here (STEAL_MIN 0.0001 or 0.05: the measured wait around the
 * fade); the floor's 66-frame fade reads 112. So 96..128: at least ~1.1 ms of fade beyond one sub-block (STEAL_MIN
 * 0.1, a 0.6 ms fade, reads under 96), at most 2.9 ms (the quiet-tail case bounds it at 3 ms). Without the floor the
 * fade's slope is STEAL_RATE / 0.016: one sub-block, a click */
static int sa_floor(int eng)
{
    int t, b, finite = 1;
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], eng);
    par[0][TP_A] = 0;
    par[0][TP_S] = 2;
    par[0][TP_R] = 127;
    synth_init(S, par);
    synth_tempo(S, 120.0f);
    synth_limit(S, 1);
    synth_note_on(S, 0, 48, 12, 0, 1);
    for (b = 0; b < 40; b++)
        block(32, &finite);
    synth_note_off(S, 0, 1);
    for (b = 0; b < 10; b++)
        block(32, &finite);
    synth_note_on(S, 0, 67, 127, 0, 2);
    for (b = 0; b < 64 && synth_track_held(S, 0) != 1; b++)
        block(16, &finite);
    synth_limit(S, NVOICE);
    return finite ? b * 16 : -1;
}

static void steal_attack_tests(void)
{
    static const int engs[] = {EG_KNIT, EG_RAYON};
    static const char *const nm[] = {"knit", "rayon"};
    char what[128];
    int e, fd;
    for (e = 0; e < 2; e++) {
        int f = sa_ms(0, engs[e], 127, &fd), s;
        float rf = sa_ref, rs;
        s = sa_ms(1, engs[e], 127, &fd);
        rs = sa_ref;
        sprintf(what, "%s: a note stealing a long tail at half level by %d ms (a free voice %d ms), peak %.1f dB", nm[e],
                s, f, (double)(db(rs) - db(rf)));
        check(what, s <= 10 && f <= 10 && rf > 0.0f && rs > 0.0f && db(rs) - db(rf) > -3.0f && db(rs) - db(rf) < 3.0f);
        sa_ms(1, engs[e], 20, &fd);
        sprintf(what, "%s: a steal of a quiet tail done by %d ms", nm[e], fd);
        check(what, fd <= 3);
        fd = sa_floor(engs[e]);
        sprintf(what, "%s: a near-silent tail's steal takes the 1.5 ms floor: done after %d frames (96..128)",
                nm[e], fd);
        check(what, fd >= 96 && fd <= 128);
    }
}

static int sound_default_p1(void)                /* (a new track's stored arp speed) */
{
    uint8_t q[NTP];
    sound_default(q, EG_KNIT);
    return q[TP_P1];
}
int main(void)
{
    breaks_attach();                             /* the breaks installed, as a player has them */
    int e, k, t, finite = 1, b;
    float pk;
    char num[16], unit[8];
    static float fp1[N], fp2[N];

    {
        int synth_sizeof(void);
        printf("synth_t: %d of %d bytes\n", synth_sizeof(), SYNTH_BYTES);
    }
    /* the parameter tables */
    check("every parameter has info and text", 1);
    for (k = 0; k < NTP; k++) {
        const tp_info_t *i = tp_info(k, EG_KNIT);
        int v;
        if (!i->name || i->lo > i->hi || i->def < i->lo || i->def > i->hi) {
            printf("    parameter %d\n", k);
            check("parameter info ranges", 0);
            break;
        }
        for (v = i->lo; v <= i->hi; v++)
            tp_text(k, v, EG_KNIT, num, unit);
    }
    for (e = 0; e < NENGINE; e++)
        for (k = 0; k < 4; k++) {
            const tp_info_t *i = tp_info(TP_E1 + k, e);
            int v;
            if (!i->name[0] && e != EG_DRUMLINE) {
                check("engine knob names", 0);
                break;
            }
            if (i->def < i->lo || i->def > i->hi)
                check("engine knob defaults in range", 0);
            for (v = i->lo; v <= i->hi; v++)
                tp_text(TP_E1 + k, v, e, num, unit);
        }
    {   /* t_player_writes_ranged (Turing/Grids round Task 1C, before the renumber): every live write of TP_PLAYER (the
         * knob, a MIDI CC, SysEx: ui.c set_tp_u clamps to tp_info) is capped at PL_NEBULA on a synth and PL_STARS on a
         * kit, so no write can reach 8..10 (Turing, Grids, and Life before its cut: never selectable) */
        int ok = 1;
        for (e = 0; e < NENGINE; e++) {
            const tp_info_t *i = tp_info(TP_PLAYER, e);
            ok &= i->lo == PL_OFF && i->hi == (e == EG_DRUMLINE ? PL_STARS : PL_NEBULA) && i->def == PL_OFF;
        }
        check("t_player_writes_ranged: TP_PLAYER capped at nebula (synth), stars (kit)", ok && PL_NEBULA < PL_TURING);
    }
    tp_text(TP_LSPEED, 3, 0, num, unit);
    check("LFO speed 3 shows 1/4", !strcmp(num, "1/4"));
    tp_text(TP_LSPEED, 0, 0, num, unit);
    check("LFO speed 0 shows 2/1", !strcmp(num, "2/1"));
    tp_text(TP_LSPEED, 8, 0, num, unit);
    check("LFO speed 8 shows 0.1 Hz", !strcmp(num, "0.1") && !strcmp(unit, "Hz"));
    tp_text(TP_LSPEED, 127, 0, num, unit);
    check("LFO speed 127 shows 30.0 Hz", !strcmp(num, "30.0") && !strcmp(unit, "Hz"));
    tp_text(TP_A, 0, 0, num, unit);
    check("attack 0 shows 1 ms", !strcmp(num, "1") && !strcmp(unit, "ms"));
    tp_text(TP_LDEST, LD_FILTER, 0, num, unit);
    check("LFO destination shows the module", !strcmp(num, "filter"));
    tp_text(TP_LDEST, LD_FILTER + LD_FREE, 0, num, unit);
    check("LFO destination's free version", !strcmp(num, "filter free"));
    tp_text(TP_DRUM(2, DP_MODEL), 2, EG_DRUMLINE, num, unit);
    check("drum model text", !strcmp(num, "hat"));
    {
        uint8_t p[NTP];
        sound_default(p, EG_DRUMLINE);
        check("a drum key's knobs take the model's names", !strcmp(tp_info_par(TP_DRUM(4, DP_K3), p)->name, "spread"));
        check("a drum key's default kit", p[TP_DRUM(0, DP_MODEL)] == DM_KICK && p[TP_DRUM(0, DP_VOLUME)] == 76);
        tp_text_par(TP_DRUM(0, DP_VOLUME), 76, p, num, unit);
        check("drum volume 76 is 0 dB", !strcmp(num, "0") && !strcmp(unit, "dB"));
        check("a drum track's filter is dynamic", p[TP_FTYPE] == FT_DYNAMIC && !strcmp(tp_info(TP_CUT, EG_DRUMLINE)->name, "lowcut"));
        check("a drum track's envelope is lag / attack / random / length", !strcmp(tp_info(TP_A, EG_DRUMLINE)->name, "lag"));
    }
    {   /* t_midi_cc_names (Task 18c, cut-candidates item 4): a MIDI knob is named by its CC, "cc N". The old MIDI_CC_N table
         * (120 strings) is a formatter now; its text must stay byte for byte the table's: tests/host/data/midi_cc_names.txt,
         * dumped from the table before the change (one name a line). Every value the CC parameter can hold (0..255, so the
         * % NMIDI_CC wrap of 120..255 as before), on each of the eight knobs (TP_E1..E4, TP_X1..X4). And the eight knobs'
         * names all stay right after 64 further tp_info_par calls (the same knobs again, and a kit key's knobs through
         * the tp_info ring): the formatter writes into the knob's own buffer (dk_ccn[knob], Task 18c fix 1), so a name
         * lives until that knob's name is asked for again. A screen keeps only the pointer (pages.c kv, list_add) and a
         * MIDI track's SEL list asks for more than the ring's 16 before it is drawn: a buffer per ring slot handed knob 1
         * knob 7's name there (tests/scenarios/midi_cc_names.xy) */
        static char want[NMIDI_CC][16];
        FILE *f = fopen("tests/host/data/midi_cc_names.txt", "r");
        int n = 0, ok = 1, firstbad = -1, v;
        uint8_t p[NTP];
        const char *got[8];
        uint8_t dkp[NTP];
        while (f && n < NMIDI_CC && fgets(want[n], (int)sizeof want[n], f)) {
            want[n][strcspn(want[n], "\n")] = 0;
            n++;
        }
        if (f)
            fclose(f);
        check("t_midi_cc_names: the old table's 120 names read (tests/host/data/midi_cc_names.txt)", n == NMIDI_CC);
        sound_default(p, EG_MIDI);
        p[TP_ENGINE] = EG_MIDI;
        for (k = 0; k < 8 && n == NMIDI_CC; k++)
            for (v = 0; v < 256; v++) {
                const tp_info_t *i;
                p[midi_cc_par(k)] = (uint8_t)v;
                i = tp_info_par(k < 4 ? TP_E1 + k : TP_X1 + k - 4, p);
                if (!i->name || strcmp(i->name, want[v % NMIDI_CC])) {
                    if (firstbad < 0) {
                        printf("    knob %d, value %d: \"%s\", the table's \"%s\"\n", k + 1, v, i->name ? i->name : "(none)",
                               want[v % NMIDI_CC]);
                        firstbad = v;
                    }
                    ok = 0;
                }
            }
        check("t_midi_cc_names: every knob's \"cc N\" byte for byte the old table's, values 0..255", ok && n == NMIDI_CC);
        for (v = 0; v < 8; v++) {                  /* (the eight knobs, CCs 104..111: three digits) */
            p[midi_cc_par(v)] = (uint8_t)(104 + v);
            got[v] = tp_info_par(v < 4 ? TP_E1 + v : TP_X1 + v - 4, p)->name;
        }
        sound_default(dkp, EG_DRUMLINE);
        dkp[TP_ENGINE] = EG_DRUMLINE;
        for (v = 0; v < 64; v++) {                 /* (64 more: the same knobs in another order, a key's knobs between) */
            int kk = (v * 3) & 7;
            if (v % 5 == 0)
                (void)tp_info_par(TP_DRUM(v & 3, DP_K1 + (v & 3)), dkp);
            else
                (void)tp_info_par(kk < 4 ? TP_E1 + kk : TP_X1 + kk - 4, p);
        }
        for (v = 0, ok = n == NMIDI_CC; v < 8 && n == NMIDI_CC; v++)
            if (!got[v] || strcmp(got[v], want[104 + v])) {
                printf("    knob %d after 64 more: \"%s\", want \"%s\"\n", v + 1, got[v] ? got[v] : "(none)", want[104 + v]);
                ok = 0;
            }
        check("t_midi_cc_names: the eight knobs' names all still right after 64 further tp_info_par calls", ok);
    }
    {
        uint8_t p[NTP];
        sound_default(p, EG_KNIT);
        p[TP_PLAYER] = PL_STRUM;
        check("player knob names follow the player", !strcmp(tp_info_par(TP_P1, p)->name, "roll"));
        p[TP_PLAYER] = PL_ARP;
        check("the arp's second page", !strcmp(tp_info_par(TP_AP2, p)->name, "style"));
        tp_text_par(TP_AP2, 1, p, num, unit);
        check("arp style 1 is pedal", !strcmp(num, "pedal"));
        tp_text_par(TP_AP2, 5, p, num, unit);
        check("arp style 5 is swap", !strcmp(num, "swap"));
        tp_text_par(TP_P2, 2, p, num, unit);
        check("arp pattern 2 is bounce", !strcmp(num, "bounce"));
        tp_text_par(TP_P2, 3, p, num, unit);
        check("arp pattern 3 is bounce+", !strcmp(num, "bounce+"));
        {   /* the arp's speeds (format 23): eleven, the dotted 1/8D and 1/16D among them, 1/16 the default */
            static const char *const SPD[11] = {"1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32",
                                                "1/32T", "1/64"};
            int ok = tp_info_par(TP_P1, p)->hi == 10 && tp_info_par(TP_P1, p)->def == 6 && sound_default_p1() == 6;
            for (int v = 0; v < 11; v++) {
                tp_text_par(TP_P1, v, p, num, unit);
                ok &= !strcmp(num, SPD[v]);
            }
            check("arp speeds: 1/4 1/8D 1/4T 1/8 1/16D 1/8T 1/16 1/16T 1/32 1/32T 1/64, 1/16 (6) the default", ok);
        }
        p[TP_PLAYER] = PL_RAND;
#if PLP_HAS_RAND                                 /* (tp_info_par reads the player in force, plp_eff: random's knobs once it plays) */
        check("the random knobs follow the player",
              !strcmp(tp_info_par(TP_P1, p)->name, "note %") && !strcmp(tp_info_par(TP_AP2, p)->name, "length") &&
                  !strcmp(tp_info_par(TP_P4, p)->name, "oct down") && !strcmp(tp_info_par(TP_RUP, p)->name, "oct up"));
        check("the random octaves: down and up 0..3, 0 by default",
              tp_info_par(TP_P4, p)->lo == 0 && tp_info_par(TP_P4, p)->hi == 3 && tp_info_par(TP_P4, p)->def == 0 &&
                  tp_info_par(TP_RUP, p)->lo == 0 && tp_info_par(TP_RUP, p)->hi == 3 && tp_info_par(TP_RUP, p)->def == 0 &&
                  rand_oct_lo(5) == 3 && rand_oct_hi(-1) == 0);
#else                                            /* the interim (merge Tasks 4..5): a stored 4 reads as OFF, its knobs none */
        check("a stored 4 reads OFF until random plays (PLP_HAS_RAND 0): no player knobs",
              !strcmp(tp_info_par(TP_P1, p)->name, "-") && !strcmp(tp_info_par(TP_AP2, p)->name, "-") &&
                  tp_info_par(TP_P4, p)->hi == 0 && tp_info_par(TP_RUP, p)->hi == 0 && rand_oct_lo(5) == 3 &&
                  rand_oct_hi(-1) == 0);
        p[TP_ENGINE] = EG_DRUMLINE;
        check("a kit's stored 4 reads OFF too", tp_info_par(TP_RUP, p)->hi == 0 && !strcmp(tp_info_par(TP_P1, p)->name, "-"));
        p[TP_ENGINE] = EG_KNIT;
#endif
        p[TP_PLAYER] = PL_ARP;
        check("oct up is the random player's alone", tp_info_par(TP_RUP, p)->hi == 0);
        p[TP_PLAYER] = PL_RAND;
#if PLP_HAS_RAND
        tp_text_par(TP_P2, 127, p, num, unit);
        check("random 127 is 100 %", !strcmp(num, "100") && !strcmp(unit, "%"));
#endif
        tp_text_par(TP_LTYPE, LT_WAVE, p, num, unit);
        check("LFO types: wave", !strcmp(num, "wave"));
        tp_text_par(TP_LTYPE, LT_WOBBLE, p, num, unit);
        check("LFO types: wobble", !strcmp(num, "wobble"));
        tp_text_par(TP_LTYPE, LT_DRIFT, p, num, unit);
        check("LFO types: drift", !strcmp(num, "drift"));
        tp_text_par(TP_LTYPE, LT_PUMP, p, num, unit);
        check("LFO types: pump", !strcmp(num, "pump"));
        p[TP_LTYPE] = LT_WAVE;
        p[TP_LDEST] = LD_FILTER;
        tp_text_par(TP_LX, 0, p, num, unit);
        check("wave LFO: the filter module's knob 0 is cutoff", !strcmp(num, "cutoff"));
        p[TP_LDEST] = LD_SYNTH + LD_FREE;
        tp_text_par(TP_LX, 1, p, num, unit);
        check("wave LFO: the synth module's knobs are the engine's", !strcmp(num, "detune"));
        p[TP_LDEST] = LD_AMP;
        tp_text_par(TP_LX, 1, p, num, unit);
        check("wave LFO: the voice module's knob 1 is pitch", !strcmp(num, "pitch"));
        tp_text_par(TP_LX2, 2, p, num, unit);
        check("wave LFO: shape 2 is ramp", !strcmp(num, "ramp") && !strcmp(tp_info_par(TP_LX2, p)->name, "shape"));
        p[TP_LTYPE] = LT_PUMP;
        check("pump: source / amount / hold / release", !strcmp(tp_info_par(TP_LSPEED, p)->name, "source")
                                                             && !strcmp(tp_info_par(TP_LDEST, p)->name, "hold")
                                                             && !strcmp(tp_info_par(TP_LX, p)->name, "release"));
        tp_text_par(TP_LSPEED, DUCK_METRO, p, num, unit);
        check("pump source 10 is the metronome (no tape before it)", DUCK_METRO == 10 && !strcmp(num, "metro"));
        tp_text_par(TP_LSPEED, DUCK_KICK, p, num, unit);
        check("pump source 11 is any kit's kick, the last (song machine Task 11)", DUCK_KICK == 11 && !strcmp(num, "kick") &&
                                                                               tp_info_par(TP_LSPEED, p)->hi == DUCK_KICK);
        tp_text_par(TP_LSPEED, 8, p, num, unit);
        check("pump source 8 is the conductor", !strcmp(num, "conductor"));
        p[TP_LTYPE] = LT_WOBBLE;
        check("wobble: vibrato / volume / envelope / shape", !strcmp(tp_info_par(TP_LAMT, p)->name, "vibrato")
                                                               && !strcmp(tp_info_par(TP_LDEST, p)->name, "volume")
                                                               && !strcmp(tp_info_par(TP_LX, p)->name, "envelope")
                                                               && !strcmp(tp_info_par(TP_LX2, p)->name, "shape"));
        tp_text_par(TP_LX2, 2, p, num, unit);
        check("wobble shape 2 is exponential", !strcmp(num, "expo"));
        tp_text_par(TP_LX, 32, p, num, unit);
        check("envelope 32 shows in 50 %", !strcmp(num, "in 50") && !strcmp(unit, "%"));
        tp_text_par(TP_LX, 64, p, num, unit);
        check("envelope 64 shows off", !strcmp(num, "off"));
        p[TP_LTYPE] = LT_DRIFT;
        check("drift: amount is unipolar, envelope on x2", tp_info_par(TP_LAMT, p)->kind == PK_PCT
                                                               && !strcmp(tp_info_par(TP_LX2, p)->name, "envelope"));
    }
    /* the engines' plain defaults (INIT), names and displays */
    {
        static const uint8_t DEF[EG_DRUMLINE][4] = {{0, 20, 1, 0},  {40, 25, 0, 0}, {0, 40, 0, 0},  {3, 4, 2, 5},
                                                    {0, 64, 64, 0}, {2, 0, 64, 0},  {0, 0, 0, 0},
                                                    {0, 0, 0, 0}};   /* (6, 7: gone) */
        static const char *const NAMES[EG_DRUMLINE] = {"knit", "rayon", "jacquard", "bellows", "cane", "voile", "-", "-"};
        static const char *const KNOBS[EG_DRUMLINE][4] = {
            {"wave", "detune", "voices", "width"}, {"bright", "ratio", "edge", "tine"},    {"table", "scan", "bend", "ripple"},
            {"stops", "pedal", "rotor", "rate"},   {"model", "timbre", "color", "damp"},  {"model", "timbre", "color", "breath"},
            {"-", "-", "-", "-"},                  {"-", "-", "-", "-"}};
        int ok = 1, names = 1;
        for (e = 0; e < EG_DRUMLINE; e++) {
            uint8_t p[NTP];
            sound_default(p, e);
            names &= !strcmp(EG_NAME[e], NAMES[e]);
            for (k = 0; k < 4; k++) {
                if (p[TP_E1 + k] != DEF[e][k]) {
                    printf("    %s knob %d defaults to %d, not %d\n", EG_NAME[e], k + 1, p[TP_E1 + k], DEF[e][k]);
                    ok = 0;
                }
                names &= !strcmp(EG_KNOB[e][k], KNOBS[e][k]);
            }
        }
        check("the engines' defaults are their plain sounds", ok);
        check("the engines and their knobs have their names", names && !strcmp(EG_NAME[EG_DRUMLINE], "kit"));
        tp_text(TP_E2, 40, EG_KNIT, num, unit);
        check("knit's detune 40 shows 31", !strcmp(num, "31"));
        tp_text(TP_E1, 51, EG_RAYON, num, unit);
        check("engine knobs show two digits 00..99", !strcmp(num, "40") && !unit[0]);
        tp_text(TP_E1, 0, EG_RAYON, num, unit);
        check("engine knob 0 shows 00", !strcmp(num, "00"));
        tp_text(TP_E2, 110, EG_RAYON, num, unit);
        check("rayon's ratio shows N:1", !strcmp(num, "3.5:1"));
        check("knit's voices are 1..7", tp_info(TP_E3, EG_KNIT)->lo == 1 && tp_info(TP_E3, EG_KNIT)->hi == 7);
        check("organ knobs are discrete 1..8", tp_info(TP_E1, EG_BELLOWS)->lo == 1 && tp_info(TP_E1, EG_BELLOWS)->hi == 8
                                                   && tp_info(TP_E4, EG_BELLOWS)->hi == 8);
        check("nine wavetables", tp_info(TP_E1, EG_JACQUARD)->hi == 8);
        tp_text(TP_E1, 8, EG_JACQUARD, num, unit);
        check("the last table is chirp", !strcmp(num, "chirp"));
        tp_text(TP_E1, 3, EG_JACQUARD, num, unit);
        check("table 3 is vocal", !strcmp(num, "vocal"));
    }
    /* the filter and play page texts */
    tp_text(TP_CUT, 0, 0, num, unit);
    check("cutoff 0 shows 50 Hz", !strcmp(num, "50") && !strcmp(unit, "Hz"));
    tp_text(TP_CUT, 127, 0, num, unit);
    check("cutoff 127 shows 20.0 kHz", !strcmp(num, "20.0") && !strcmp(unit, "kHz"));
    tp_text(TP_CUT, 59, 0, num, unit);
    check("cutoff 59 shows about 800Hz", !strcmp(unit, "Hz") && atoi(num) > 780 && atoi(num) < 840);
    {
        static const char *const FN[6] = {"lp24", "ladder", "lp12", "hp12", "bp12", "off"};
        int ok = NFT == 6;
        for (k = 0; k < NFT && k < 6; k++) {
            tp_text(TP_FTYPE, k, 0, num, unit);
            ok &= !strcmp(num, FN[k]);
        }
        check("filter types: lp24 ladder lp12 hp12 bp12 off", ok);
    }
    tp_text(TP_BEND, 0, 0, num, unit);
    check("bend 0 is off", !strcmp(num, "off"));
    tp_text(TP_BEND, 8, 0, num, unit);
    check("bend 8 is an octave", !strcmp(num, "octave") && tp_bend_semi(8) == 12 && tp_bend_semi(5) == 5);
    tp_text(TP_PORTA, 0, 0, num, unit);
    check("portamento 0 is off", !strcmp(num, "off"));
    tp_text(TP_PORTA, 50, 0, num, unit);
    check("portamento shows 0..127", !strcmp(num, "50") && !unit[0]);

    check("some presets, at most 255 (a byte picks one)", NPRESETS > 0 && NPRESETS <= 255);
    {   /* names: lower case words, at most 11 characters, each its own; stack's first is a bass */
        int ok = 1, j;
        for (k = 0; k < NPRESETS && ok; k++) {
            const char *n = PRESETS[k].name;
            int len = (int)strlen(n);
            if (len < 1 || len > 11 || n[0] == ' ' || n[len - 1] == ' ')
                ok = 0;
            for (j = 0; j < len; j++)
                if (!((n[j] >= 'a' && n[j] <= 'z') || n[j] == ' '))
                    ok = 0;
            for (j = 0; j < k; j++)
                if (!strcmp(PRESETS[j].name, n))
                    ok = 0;
            if (!ok)
                printf("    preset %d \"%s\"\n", k, n);
        }
        check("preset names: lower case, <= 11 characters, unique", ok);
        {
            int sub = 0;                         /* (project.c: a new project's track 2 is knit's sub) */
            for (k = 0; k < NPRESETS; k++)
                sub |= PRESETS[k].par[TP_ENGINE] == EG_KNIT && strstr(PRESETS[k].name, "sub") != 0;
            check("knit has a sub (a new project's track 2)", sub);
        }
    }
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e) || eg_gone(e))          /* (sample and slice: removed, cut 1) */
            continue;
        int n = 0;
        for (k = 0; k < NPRESETS; k++)
            n += PRESETS[k].par[TP_ENGINE] == e;
        if (n < 1) {                             /* (the bank by role and genre: as many as each engine earns) */
            printf("    engine %s has no presets\n", EG_NAME[e]);
            check("every engine has presets", 0);
        }
        if (preset_first(e) < 0 || PRESETS[preset_first(e)].par[TP_ENGINE] != e)
            check("preset_first", 0);
        for (k = preset_first(e); k >= 0 && k < preset_first(e) + n; k++)   /* together: PRESETS steps through them */
            if (k >= NPRESETS || PRESETS[k].par[TP_ENGINE] != e) {
                printf("    engine %s's presets are not together\n", EG_NAME[e]);
                check("an engine's presets together", 0);
                break;
            }
    }
    {
        int ok = 1;
        for (k = 0; k < NPRESETS; k++)
            if (PRESETS[k].role >= NRL) {
                printf("    preset %s: role %d\n", PRESETS[k].name, PRESETS[k].role);
                ok = 0;
            }
        check("every preset has a role", ok);
    }
    {
        int ok = 1;
        for (k = 0; k < NPRESETS; k++) {
            uint8_t p[NTP];
            int q;
            memcpy(p, PRESETS[k].par, NTP_SOUND);
            memset(p + NTP_SOUND, 0, NTP - NTP_SOUND);
            for (q = 0; q < NTP_SOUND; q++) {
                const tp_info_t *i = tp_info_par(q, p);
                if ((i->hi > i->lo || i->kind == PK_NAMES) && (p[q] < i->lo || p[q] > i->hi)) {
                    printf("    preset %s: parameter %d = %d outside %d..%d\n", PRESETS[k].name, q, p[q], i->lo, i->hi);
                    ok = 0;
                }
            }
        }
        check("every preset value is inside its knob's range", ok);
    }

    /* every engine, default sound */
    reset();
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e) || eg_gone(e))
            continue;
        char what[64];
        sound_default(par[0], e);
        sprintf(what, "engine %s renders a note (default sound)", EG_NAME[e]);
        check(what, note_test(what, 0, &pk, 1));
        printf("    %-10s peak %6.1f dBFS\n", EG_NAME[e], (double)db(pk));
    }
    for (e = 0; e < NENGINE; e++) {
        if (!eg_synth(e) || eg_gone(e))
            continue;          /* and with every filter type, resonance up, knobs at the ends */
        int ft, ok = 1;
        for (ft = 0; ft < NFT; ft++) {
            sound_default(par[0], e);
            par[0][TP_FTYPE] = (uint8_t)ft;
            par[0][TP_RES] = 127;
            par[0][TP_CUT] = (uint8_t)(ft == FT_HP12 ? 30 : 110);   /* a high-pass at 8 kHz would leave nothing */
            par[0][TP_E1] = par[0][TP_E2] = par[0][TP_E3] = par[0][TP_E4] = (uint8_t)(ft & 1 ? 127 : 0);
            ok &= note_test(EG_NAME[e], 0, &pk, 0);   /* some corners are quiet by design */
        }
        check(ok ? "engine with every filter type, knobs at the ends" : EG_NAME[e], ok);
    }
    {   /* the filter types behave as their names say, on a saw (stack's) at a low cutoff */
        float lv[NFT];
        int ft;
        for (ft = 0; ft < NFT; ft++) {
            reset();
            sound_default(par[0], EG_KNIT);
            par[0][TP_E4] = 0;
            par[0][TP_FTYPE] = (uint8_t)ft;
            par[0][TP_CUT] = 20;
            par[0][TP_RES] = 0;
            synth_note_on(S, 0, 60, 100, 0, 1);
            for (b = 0; b < 30; b++)
                block(N, &finite);
            lv[ft] = block(N, &finite);
        }
        printf("    saw at cutoff 20: lp24 %.1f ladder %.1f lp12 %.1f hp12 %.1f bp12 %.1f off %.1f dBFS\n",
               (double)db(lv[FT_LP24]), (double)db(lv[FT_LADDER]), (double)db(lv[FT_LP12]), (double)db(lv[FT_HP12]),
               (double)db(lv[FT_BP12]), (double)db(lv[FT_DYNAMIC]));
        check("lp24 is darker than lp12", lv[FT_LP24] < lv[FT_LP12] * 0.8f);
        check("ladder is darker than lp12", lv[FT_LADDER] < lv[FT_LP12] * 0.9f);
        check("off on a synth track is a bypass (louder than any low-pass)", lv[FT_DYNAMIC] > lv[FT_LP12] * 1.5f);
        check("hp12 at a low cutoff keeps most of the saw", lv[FT_HP12] > lv[FT_LP12] * 1.5f);
        check("bp12 passes less than the bypass", lv[FT_BP12] > 0.0f && lv[FT_BP12] < lv[FT_DYNAMIC] * 0.7f);
        check("every filter type stays finite", finite);
        {   /* bp12 is a band: at a high cutoff it drops the saw's low partials (much less than lp12 there) */
            float lp, bp;
            reset();
            sound_default(par[0], EG_KNIT);
            par[0][TP_E4] = 0;
            par[0][TP_CUT] = 90;
            par[0][TP_RES] = 0;
            par[0][TP_FTYPE] = FT_LP12;
            synth_note_on(S, 0, 48, 100, 0, 1);
            for (b = 0; b < 30; b++)
                block(N, &finite);
            block(N, &finite);
            lp = last_rms;
            par[0][TP_FTYPE] = FT_BP12;
            for (b = 0; b < 30; b++)
                block(N, &finite);
            block(N, &finite);
            bp = last_rms;
            printf("    saw at cutoff 90 (3.5 kHz): lp12 rms %.1f, bp12 rms %.1f dBFS\n", (double)db(lp), (double)db(bp));
            check("bp12 at a high cutoff passes much less than lp12", bp < lp * 0.5f && bp > 0.0f && finite);
        }
        reset();                                 /* the ladder with its feedback at full self-limits */
        sound_default(par[0], EG_KNIT);
        par[0][TP_FTYPE] = FT_LADDER;
        par[0][TP_RES] = 127;
        par[0][TP_CUT] = 80;
        synth_note_on(S, 0, 48, 127, 0, 1);
        pk = 0.0f;
        for (b = 0; b < 100; b++) {
            float p = block(N, &finite);
            if (p > pk)
                pk = p;
        }
        check("the ladder at full resonance stays finite and inside full scale", finite && pk <= 1.0f);
    }

    /* every preset */
    {
        int ok = 1, klo = 0, khi = 0;
        float lo = 1.0f, hi = 0.0f;
        for (k = 0; k < NPRESETS; k++) {
            reset();                             /* (each from a fresh synth: voile's noise and the LFOs' state otherwise
                                                  * carry over from the presets before it, so one more preset in the list
                                                  * moved vocal chop's peak 4 dB: song machine Task 11's pumped sub) */
            load_preset(0, k);
            if (!note_test(PRESETS[k].name, 0, &pk, 1))
                ok = 0;
            if (pk < lo)
                lo = pk, klo = k;
            if (pk > hi)
                hi = pk, khi = k;
        }
        check("every preset renders a 1 s note: finite, -30..0 dBFS, release ends", ok);
        check("the preset peaks sit within 18 dB of each other", db(hi) - db(lo) < 18.0f);
        printf("    preset peaks %.1f (%s) .. %.1f (%s) dBFS\n", (double)db(lo), PRESETS[klo].name, (double)db(hi),
               PRESETS[khi].name);
    }

    /* the organ's eight models and the nine tables each sound, and differently */
    {
        int ok = 1;
        reset();
        sound_default(par[0], EG_BELLOWS);
        for (k = 1; k <= 8; k++) {
            par[0][TP_E1] = (uint8_t)k;
            fingerprint(0, k & 1 ? fp1 : fp2);
            if (k > 1 && !differ(fp1, fp2))
                ok = 0;
        }
        check("organ: eight models, each its own sound", ok);
        ok = 1;
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_E3] = 8;
        par[0][TP_E4] = 8;
        synth_note_on(S, 0, 60, 100, 0, 1);
        check("organ: rotor 8 at rate 8 moves the level", swing(20, 60, &finite) > 1.3f);
        synth_all_off(S, -1);
        sound_default(par[0], EG_JACQUARD);
        for (k = 0; k < 9; k++) {
            par[0][TP_E1] = (uint8_t)k;
            fingerprint(0, k & 1 ? fp1 : fp2);
            if (k > 0 && !differ(fp1, fp2))
                ok = 0;
        }
        check("wavetable: nine tables, each its own sound", ok);
    }

    /* a six-note chord of the loudest kind stays inside full scale */
    reset();
    sound_default(par[0], EG_BELLOWS);
    par[0][TP_E1] = 8;
    par[0][TP_VOLUME] = 127;
    synth_all_off(S, -1);
    for (k = 0; k < 6; k++)
        synth_note_on(S, 0, 48 + k * 4, 127, 0, (uint32_t)k);
    pk = 0.0f;
    for (b = 0; b < 100; b++) {
        float p = block(N, &finite);
        if (p > pk)
            pk = p;
    }
    printf("    six church organ notes at full velocity and volume: %.1f dBFS\n", (double)db(pk));
    check("a six-note chord at full volume stays finite", finite);

    /* mono / legato */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_VMODE] = VM_MONO;
    par[0][TP_A] = 100;                          /* a slow attack: a retrigger shows as a dip */
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (b = 0; b < 40; b++)
        block(N, &finite);
    check("mono: one voice", synth_voices_used(S) == 1);
    synth_note_on(S, 0, 64, 100, 0, 2);
    check("mono: a second note takes no new voice", synth_voices_used(S) == 1);
    {
        float a = block(N, &finite), c;
        for (b = 0; b < 40; b++)
            c = block(N, &finite);
        check("mono: the new note retriggers (level climbs again)", c > a);
        synth_note_off(S, 0, 2);
        for (b = 0; b < 4; b++)
            block(N, &finite);
        check("mono: releasing the top note returns to the held one", synth_sounding(S, 0, NVOICE));
        synth_note_off(S, 0, 1);
        for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
            block(N, &finite);
        check("mono: releasing the last note ends the voice", !synth_sounding(S, 0, NVOICE));
    }
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_VMODE] = VM_LEGATO;
    par[0][TP_A] = 100;
    synth_note_on(S, 0, 60, 100, 0, 1);
    for (b = 0; b < 100; b++)
        block(N, &finite);
    {
        float before = block(N, &finite), after, mn = 1.0f;
        synth_note_on(S, 0, 67, 100, 0, 2);
        for (b = 0; b < 10; b++) {
            after = block(N, &finite);
            if (after < mn)
                mn = after;
        }
        check("legato: a note on a held note does not retrigger", mn > before * 0.7f && synth_voices_used(S) == 1);
    }

    /* the pool: 16 voices, stealing (jacquard: no cap of its own) */
    reset();
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], EG_JACQUARD);
    for (k = 0; k < 16; k++)
        synth_note_on(S, k % NTRK, 40 + k, 100, 0, (uint32_t)k);
    check("16 notes: 16 voices", synth_voices_used(S) == 16);
    synth_note_on(S, 0, 90, 100, 0, 100);
    check("a 17th note steals: still 16 voices", synth_voices_used(S) == 16);
    for (b = 0; b < 10; b++)
        block(N, &finite);
    {
        synth_note_off(S, 0, 100);                 /* the stolen voice plays the new note after its fade */
        for (b = 0; b < 2; b++)
            block(N, &finite);
        check("the stolen voice took the new note and stays finite", finite);
    }
    reset();
    for (k = 0; k < 8; k++)
        synth_note_on(S, 0, 40 + k, 100, 0, (uint32_t)k);
    check("one track takes at most NVOICE_TRK voices (the rest steal its own)", synth_voices_used(S) <= NVOICE_TRK + 1);
    synth_limit(S, 4);
    synth_all_off(S, -1);
    for (b = 0; b < 400 && synth_sounding(S, 0, NVOICE); b++)
        block(N, &finite);
    for (k = 0; k < 8; k++)
        synth_note_on(S, k, 40 + k, 100, 0, (uint32_t)k);
    check("synth_limit(4): four voices", synth_voices_used(S) == 4);
    synth_limit(S, NVOICE);

    /* t_cap_takes_release: at its cap a track takes its releasing voice before its oldest sounding one (rayon: no
     * finder of its own, as knit and cane have). Six held notes, tag 3 let go, a seventh: it must take 3's voice; tag 1
     * keeps sounding. Seen by its note off: let go of the others, the short releases die, and only a held tag 1 is left */
    reset();
    for (t = 0; t < NTRK; t++)
        sound_default(par[t], EG_RAYON);
    par[0][TP_VMODE] = VM_POLY;
    par[0][TP_S] = 127;
    par[0][TP_R] = 0;
    for (k = 1; k <= NVOICE_TRK; k++)
        synth_note_on(S, 0, 40 + k, 100, 0, (uint32_t)k);
    for (b = 0; b < 4; b++)
        block(N, &finite);
    synth_note_off(S, 0, 3);                     /* (no block between: tag 3's voice is in release when the 7th comes) */
    synth_note_on(S, 0, 60, 100, 0, 7);
    check("cap steal: still one track's six voices", synth_voices_used(S) == NVOICE_TRK);
    for (b = 0; b < 12; b++)
        block(N, &finite);
    for (k = 2; k <= 7; k++)
        if (k != 3)
            synth_note_off(S, 0, (uint32_t)k);
    for (b = 0; b < 400 && synth_voices_used(S) > 1; b++)
        block(N, &finite);
    check("cap steal: the releasing voice is taken, the oldest held note (tag 1) keeps sounding", synth_voices_used(S) == 1);
    synth_note_off(S, 0, 1);
    reset();

    /* t_pool_spares_drone (Nebula round, Task 10 fix round 1, I1): with the pool full of held notes, a new note steals the
     * oldest that is not Nebula's drone (tags SY_TAG_DRONE + 0..3, ranked newest). The drone, struck first (the oldest), keeps
     * sounding: let go of every other note and it alone is left (and held: synth_track_held) */
    reset();
    for (t = 0; t < NTRK; t++) {
        sound_default(par[t], EG_RAYON);
        par[t][TP_VMODE] = VM_POLY;
        par[t][TP_S] = 127;
        par[t][TP_R] = 0;
    }
    synth_note_on(S, 1, 48, 70, 0, SY_TAG_DRONE);            /* the oldest voice: the drone's voice 0 on track 2 */
    synth_note_on(S, 1, 52, 70, 0, SY_TAG_DRONE + 1u);       /* and its voice 1 */
    for (k = 2; k < NVOICE; k++)
        synth_note_on(S, 2 + k % 6, 50 + k, 100, 0, (uint32_t)k);
    for (b = 0; b < 4; b++)
        block(N, &finite);
    check("drone pool: 16 voices", synth_voices_used(S) == NVOICE);
    synth_note_on(S, 0, 70, 100, 0, 100);                     /* a 17th note: the pool's steal */
    for (b = 0; b < 12; b++)
        block(N, &finite);
    for (k = 2; k < NVOICE; k++)
        synth_note_off(S, 2 + k % 6, (uint32_t)k);
    synth_note_off(S, 0, 100);
    for (b = 0; b < 400 && synth_voices_used(S) > 2; b++)
        block(N, &finite);
    check("drone pool: the steal spared the drone's two voices", synth_voices_used(S) == 2 && synth_track_held(S, 1) == 2);
    synth_note_off(S, 1, SY_TAG_DRONE);
    synth_note_off(S, 1, SY_TAG_DRONE + 1u);
    reset();

    /* locks override the knob and release */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_CUT] = 127;
    par[0][TP_A] = 0;
    par[0][TP_FTYPE] = FT_LP24;
    {
        float open, locked, back;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        open = block(N, &finite);
        synth_lock(S, 0, TP_CUT, 10);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        locked = block(N, &finite);
        synth_lock(S, 0, TP_CUT, LOCK_NONE);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        back = block(N, &finite);
        check("a cutoff lock closes the filter (quieter)", locked < open * 0.5f);
        check("LOCK_NONE returns to the knob", back > locked * 1.5f);
    }

    /* the wave LFO moves a parameter */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_CUT] = 40;
    par[0][TP_LTYPE] = LT_WAVE;
    par[0][TP_LSPEED] = 60;                      /* a few Hz */
    par[0][TP_LAMT] = 127;
    par[0][TP_LDEST] = LD_FILTER;
    par[0][TP_LX] = 0;
    par[0][TP_LX2] = 1;
    synth_note_on(S, 0, 48, 100, 0, 1);
    check("a wave LFO on the filter's cutoff moves the level", swing(40, 172, &finite) > 1.3f);
    {   /* on an engine knob with a narrow range: the organ's type sweeps its 1..8 without leaving it */
        int ok = 1;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WAVE;
        par[0][TP_LSPEED] = 60;
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = LD_SYNTH;
        par[0][TP_LX] = 0;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 200; b++)
            block(N, &finite);
        ok = finite;
        check("a wave LFO on a discrete knob stays finite", ok);
    }
    {   /* on the pitch: the amp module's knob 1 */
        reset();
        sound_default(par[0], EG_KNIT);
        par[0][TP_LTYPE] = LT_WAVE;
        par[0][TP_LSPEED] = 40;
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = LD_AMP;
        par[0][TP_LX] = 1;
        par[0][TP_LX2] = 1;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 10; b++)
            block(N, &finite);
        fingerprint(0, fp1);
        par[0][TP_LAMT] = 64;
        fingerprint(0, fp2);
        check("a wave LFO on the pitch changes the sound", differ(fp1, fp2) && finite);
    }
    {   /* regular vs free: a square on the volume, +100 %, from a half-level knob */
        float reg = 0.0f, fre = 0.0f;
        int pass;
        for (pass = 0; pass < 2; pass++) {
            float a, c;
            reset();
            sound_default(par[0], EG_KNIT);
            par[0][TP_VOLUME] = 64;
            par[0][TP_A] = 0;
            par[0][TP_LTYPE] = LT_WAVE;
            par[0][TP_LSPEED] = 12;              /* slow: 0.13 Hz, a half cycle is about 4 s */
            par[0][TP_LAMT] = 127;
            par[0][TP_LDEST] = (uint8_t)(LD_AMP + (pass ? LD_FREE : 0));
            par[0][TP_LX] = 0;
            par[0][TP_LX2] = 0;                  /* square: +1 for the first half cycle */
            synth_note_on(S, 0, 48, 100, 0, 1);
            for (b = 0; b < 20; b++)
                block(N, &finite);
            a = block(N, &finite);
            synth_note_off(S, 0, 1);
            for (b = 0; b < 172 * 5; b++)        /* 5 s on: the LFO is in its low half now */
                block(N, &finite);
            synth_note_on(S, 0, 48, 100, 0, 2);
            for (b = 0; b < 20; b++)
                block(N, &finite);
            c = block(N, &finite);
            if (pass == 0)
                reg = c / a;
            else
                fre = c / a;
        }
        printf("    second note's level over the first's: regular %.2f, free %.2f\n", (double)reg, (double)fre);
        check("regular: the LFO restarts on a note (the same level)", reg > 0.9f && reg < 1.1f);
        check("free: the LFO runs on (a different level)", fre < 0.6f);
    }
    /* wobble: volume, vibrato, envelope, shapes */
    reset();
    sound_default(par[0], EG_BELLOWS);
    par[0][TP_LTYPE] = LT_WOBBLE;
    par[0][TP_LSPEED] = 70;
    par[0][TP_LAMT] = 64;
    par[0][TP_LDEST] = 127;
    par[0][TP_LX] = 64;
    synth_note_on(S, 0, 48, 100, 0, 1);
    check("a wobble's volume amount moves the level", swing(40, 172, &finite) > 1.5f);
    {
        int sh, ok = 1;
        for (sh = 0; sh < 5; sh++) {
            reset();
            sound_default(par[0], EG_BELLOWS);
            par[0][TP_LTYPE] = LT_WOBBLE;
            par[0][TP_LSPEED] = 70;
            par[0][TP_LAMT] = 64;
            par[0][TP_LDEST] = 127;
            par[0][TP_LX] = 64;
            par[0][TP_LX2] = (uint8_t)sh;
            synth_note_on(S, 0, 48, 100, 0, 1);
            if (swing(40, 172, &finite) < 1.3f || !finite)
                ok = 0;
        }
        check("every wobble shape moves the level", ok);
    }
    {
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WOBBLE;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 127;                   /* vibrato only */
        par[0][TP_LDEST] = 64;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 10; b++)
            block(N, &finite);
        fingerprint(0, fp1);
        par[0][TP_LAMT] = 64;
        fingerprint(0, fp2);
        check("a wobble's vibrato amount changes the sound", differ(fp1, fp2));
    }
    {
        float early, late;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WOBBLE;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 64;
        par[0][TP_LDEST] = 127;
        par[0][TP_LX] = 0;                       /* fade in over 3 s */
        synth_note_on(S, 0, 72, 100, 0, 1);
        early = swing(8, 20, &finite);           /* 0.05 .. 0.16 s */
        late = swing(172 * 3, 40, &finite);      /* after 3 s */
        printf("    wobble fade in: swing %.2f early, %.2f late\n", (double)early, (double)late);
        check("wobble envelope: fade in (little early, full late)", early < 1.15f && late > 1.5f);
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_WOBBLE;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 64;
        par[0][TP_LDEST] = 127;
        par[0][TP_LX] = 80;                      /* fade out over about 2.2 s */
        synth_note_on(S, 0, 72, 100, 0, 1);
        early = swing(8, 40, &finite);
        late = swing(172 * 3, 40, &finite);
        printf("    wobble fade out: swing %.2f early, %.2f late\n", (double)early, (double)late);
        check("wobble envelope: fade out (full early, none late)", early > 1.5f && late < 1.15f);
    }
    /* drift: unipolar */
    {
        float quiet, loud;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_VOLUME] = 0;
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 20; b++)
            block(N, &finite);
        quiet = block(N, &finite);
        par[0][TP_LTYPE] = LT_DRIFT;
        par[0][TP_LSPEED] = 90;
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = LD_AMP + LD_FREE;
        par[0][TP_LX] = 0;
        par[0][TP_LX2] = 64;
        loud = 0.0f;
        for (b = 0; b < 100; b++) {
            float p = block(N, &finite);
            if (p > loud)
                loud = p;
        }
        check("drift: a 100 % amount on a volume of 0 only adds (audible)", quiet < 1e-4f && loud > 0.01f && finite);
        par[0][TP_LAMT] = 0;
        for (b = 0; b < 40; b++)
            block(N, &finite);
        check("drift: amount 0 adds nothing", block(N, &finite) < 1e-4f);
    }
    /* pump: source, hold, release */
    {
        float a, c, held, rel;
        reset();
        sound_default(par[0], EG_BELLOWS);
        par[0][TP_LTYPE] = LT_PUMP;
        par[0][TP_LSPEED] = 3;                   /* source: track 4 */
        par[0][TP_LAMT] = 127;
        par[0][TP_LDEST] = 0;                    /* hold 1 ms */
        par[0][TP_LX] = 76;                      /* release about 250 ms */
        synth_note_on(S, 0, 48, 100, 0, 1);
        for (b = 0; b < 40; b++)
            block(N, &finite);
        a = block(N, &finite);
        synth_duck_trigger(S, 5);
        block(N, &finite);
        c = block(N, &finite);
        check("a pump trigger from another source does nothing", c > a * 0.9f);
        synth_duck_trigger(S, 3);
        block(N, &finite);                       /* the gain ramps down inside this block */
        c = block(N, &finite);
        check("a pump trigger from its source drops the level", c < a * 0.3f);
        for (b = 0; b < 172; b++)
            c = block(N, &finite);
        check("the pump recovers after its release", c > a * 0.8f);
        par[0][TP_LDEST] = 115;                  /* hold about 3 s */
        synth_duck_trigger(S, 3);
        for (b = 0; b < 172; b++)
            held = block(N, &finite);
        check("a long hold keeps the pump down a second later", held < a * 0.3f);
        par[0][TP_LDEST] = 0;
        par[0][TP_LX] = 0;                       /* release 1 ms */
        for (b = 0; b < 172 * 4; b++)
            block(N, &finite);
        synth_duck_trigger(S, 3);
        block(N, &finite);
        for (b = 0; b < 8; b++)
            rel = block(N, &finite);
        check("a short release lets go within 50 ms", rel > a * 0.8f);
        par[0][TP_LSPEED] = DUCK_METRO;
        par[0][TP_LX] = 76;
        synth_duck_trigger(S, DUCK_METRO);
        block(N, &finite);
        c = block(N, &finite);
        check("the metronome (source 10) pumps too", c < a * 0.3f);
    }

    /* perf: mute, pitch */
    reset();
    sound_default(par[0], EG_KNIT);
    synth_note_on(S, 0, 48, 100, 0, 1);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    synth_perf(S, 0)->mute = 1;
    for (b = 0; b < 20; b++)
        block(N, &finite);
    check("perf mute silences the track (voices keep running)", block(N, &finite) < 1e-4f && synth_sounding(S, 0, NVOICE));
    synth_perf(S, 0)->mute = 0;

    /* stereo engines differ between the sides, mono ones do not */
    reset();
    sound_default(par[0], EG_KNIT);
    par[0][TP_E3] = 3;                               /* (a unison: a voice is stereo when it has one and a width) */
    par[0][TP_E4] = 100;
    par[0][TP_PAN] = 64;
    synth_note_on(S, 0, 48, 100, 0, 1);
    for (b = 0; b < 20; b++)
        block(N, &finite);
    {
        int i, d = 0;
        block(N, &finite);
        for (i = 0; i < N; i++)
            d |= L[i] != R[i];
        check("knit with width up: the sides differ", d);
        par[0][TP_E4] = 0;
        for (b = 0; b < 20; b++)
            block(N, &finite);
        block(N, &finite);
        d = 0;
        for (i = 0; i < N; i++)
            d |= L[i] != R[i];
        check("knit with width at 0, centred: the sides are the same", !d);
    }

    /* a drumline track takes no synth voice */
    reset();
    sound_default(par[0], EG_DRUMLINE);
    synth_note_on(S, 0, 60, 100, 0, 1);
    check("a drumline track takes no synth voice", synth_voices_used(S) == 0);

    /* splitting by voices and by frames changes nothing */
    {
        static float L2[N], R2[N], S12[N], S22[N];
        static float Lr[N], Rr[N];
        static uint8_t mem2[SYNTH_BYTES];
        int same = 1, i;
        reset();
        for (t = 0; t < NTRK; t++) {
            /* (cane keeps its models' state in slots outside the synth's, which this copies: knit on its track) */
            load_preset(t, preset_first(t == EG_CANE ? EG_KNIT : t) + 3);
            par[t][TP_LTYPE] = (uint8_t)(t & 1 ? LT_WOBBLE : LT_WAVE);
            par[t][TP_LDEST] = (uint8_t)(t & 1 ? 100 : LD_FILTER);
            par[t][TP_LAMT] = 100;
            par[t][TP_LSPEED] = 50;
            par[t][TP_LX] = (uint8_t)(t & 1 ? 20 : 0);
            par[t][TP_FTYPE] = (uint8_t)(t % NFT);
        }
        for (k = 0; k < 16; k++)
            synth_note_on(S, k % NTRK, 40 + k * 2, 90 + k, 0, (uint32_t)k);
        for (b = 0; b < 10; b++)
            block(N, &finite);
        synth_note_on(S, 0, 100, 100, 0, 77);   /* a steal in flight */
        memcpy(mem2, mem, SYNTH_BYTES);          /* the same state twice (par is shared) */
        /* A: one range, one block */
        memset(L, 0, sizeof L);
        memset(R, 0, sizeof R);
        memset(S1, 0, sizeof S1);
        memset(S2, 0, sizeof S2);
            synth_prepare(S, N);
        synth_render(S, 0, NVOICE, L, R, S1, S2, N);
        memcpy(Lr, L, sizeof L);
        memcpy(Rr, R, sizeof R);
        /* B: two voice ranges */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(S12, 0, sizeof S12);
        memset(S22, 0, sizeof S22);
        synth_prepare(S, N);
        synth_render(S, 0, 8, L2, R2, S12, S22, N);
        synth_render(S, 8, NVOICE, L2, R2, S12, S22, N);
        for (i = 0; i < N; i++)
            if (L2[i] != Lr[i] || R2[i] != Rr[i])
                same = 0;
        check("voices 0..8 + 8..16 sum bit-identically to 0..16", same);
        /* the other core's half into its own buffers, added after: the same within float rounding */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(L, 0, sizeof L);
        memset(R, 0, sizeof R);
        synth_prepare(S, N);
        synth_render(S, 8, NVOICE, L2, R2, S12, S22, N);
        synth_render(S, 0, 8, L, R, S12, S22, N);
        same = 1;
        for (i = 0; i < N; i++)
            if (fabs_f(L2[i] + L[i] - Lr[i]) > 1e-6f || fabs_f(R2[i] + R[i] - Rr[i]) > 1e-6f)
                same = 0;
        check("the halves in separate buffers, summed, match within 1e-6", same);
        /* C: 100 + 156 frames */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(S12, 0, sizeof S12);
        memset(S22, 0, sizeof S22);
        synth_prepare(S, 100);
        synth_render(S, 0, NVOICE, L2, R2, S12, S22, 100);
        synth_prepare(S, 156);
        synth_render(S, 0, NVOICE, L2 + 100, R2 + 100, S12 + 100, S22 + 100, 156);
        same = 1;
        for (i = 0; i < N; i++)
            if (L2[i] != Lr[i] || R2[i] != Rr[i])
                same = 0;
        check("100 + 156 frames render bit-identically to 256", same);
        /* and the two together, with one prepare for both renders */
        memcpy(mem, mem2, SYNTH_BYTES);
        memset(L2, 0, sizeof L2);
        memset(R2, 0, sizeof R2);
        memset(S12, 0, sizeof S12);
        memset(S22, 0, sizeof S22);
        synth_prepare(S, N);
        synth_render(S, 0, 8, L2, R2, S12, S22, 100);
        synth_render(S, 8, NVOICE, L2, R2, S12, S22, 100);
        synth_render(S, 0, 8, L2 + 100, R2 + 100, S12 + 100, S22 + 100, 156);
        synth_render(S, 8, NVOICE, L2 + 100, R2 + 100, S12 + 100, S22 + 100, 156);
        same = 1;
        for (i = 0; i < N; i++)
            if (L2[i] != Lr[i] || R2[i] != Rr[i])
                same = 0;
        check("ranges and frame splits combined, one prepare", same);
    }

    {   /* the shared LFO (GLO's LFO page, the conductor's row): a 4 Hz square on T1's volume swings its level;
         * T2, not routed, stays as it is */
        float lo[2] = {1e9f, 1e9f}, hi[2] = {0.0f, 0.0f};
        char what[128];
        int finite = 1;
        for (int pass = 0; pass < 2; pass++) {
            reset();
            par[NTRK][TP_LTYPE] = 1 + GS_SQUARE;
            par[NTRK][TP_LSPEED] = 96;               /* (free: ~3.4 Hz) */
            par[NTRK][TP_LAMT] = 127;
            par[NTRK][TP_LDEST] = GD_VOL;
            par[NTRK][TP_LX] = 1;                    /* T1 only */
            par[pass][TP_A] = 0;                     /* (held flat: only the LFO moves it) */
            par[pass][TP_S] = 127;
            par[pass][TP_LTYPE] = LT_OFF;
            synth_note_on(S, pass, 60, 100, 0, 1);
            for (int b = 0, acc = 0; b < 600; b++) {
                static float e2;                         /* (eight blocks' energy: longer than C4's cycle) */
                block(32, &finite);
                e2 += last_rms * last_rms;
                if (++acc == 8) {
                    float r = sqrtf(e2 / 8.0f);
                    if (b > 100) {
                        lo[pass] = r < lo[pass] ? r : lo[pass];
                        hi[pass] = r > hi[pass] ? r : hi[pass];
                    }
                    e2 = 0.0f;
                    acc = 0;
                }
            }
            synth_note_off(S, pass, 1);
        }
        memset(par[NTRK], 0, NTP);
        sprintf(what, "the shared LFO: T1 routed swings %.3f .. %.3f, T2 not %.3f .. %.3f", (double)lo[0], (double)hi[0],
                (double)lo[1], (double)hi[1]);
        check(what, finite && lo[0] < hi[0] * 0.3f && lo[1] > hi[1] * 0.7f);   /* (T2: knit's own drift) */
    }
    char_tests();
    knit_balance_tests();
    kit_char_tests();
    cut_tests();
    bank_tests();
    acid_tests();
    acid_drive_level_tests();
    cane_restrike_tests();
    mono_steal_gap_tests();
    mono_steal_keyup_tests();
    other_trk_steal_tests();
    steal_attack_tests();
#if MOD_SONG
    hold_tests();
    load_admit_tests();
#endif
    bench();
    bench_char();
    printf("%s\n", bad ? "SYNTH TESTS FAILED" : "all synth tests passed");
    return bad != 0;
}
