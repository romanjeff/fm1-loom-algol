/* SPDX-License-Identifier: GPL-3.0-only */
/* The device self-test (up U12d; a dev build only: XY_SELFTEST=1, its own build number, tools/gen_build.py; tools/build.py
 * refuses a release with it). The host's fingerprint cases run on the FM-1, so its compiler's code is compared with the
 * host's case by case (tools/selftest_read.py reads them, tools/selftest_cmp.py compares):
 *   the DSP's       tests/host/dsp_cases.c (dsp_hash's list), its own unit: app/dsp/selftest_dsp.c
 *   the sequencer's tests/host/seq_cases.c (seq_advance into a sink, the song machine, the photo gate), app/seq/selftest_seq.c
 *   lz.c's          tests/host/lz_cases.c, here (lz.c's statics are this unity's: project.c's)
 *   the engine's    here: engine_render over seq basic's project and a song scene, its 24-bit output (the output
 *                   conversion), the engine's own glue and look-ahead
 * Each case's result: a 32-bit FNV-1a of its output (the float bits, or the event words), the energy and the peak (float
 * bits), the values hashed, the 24 MHz ticks it took.
 *
 * SysEx (app/samples.c SELFTEST 29, F0 7D 46 4C 1D sub ... F7):
 *   1D 0                  -> 1D 0 rc        a self-test boot next: a one-shot flag in .noinit, then plat_restart (rc 1:
 *                                           refused, a release)
 *   1D 1 k_lo k_hi        -> 1D 1 state, k (2), N (2), done (2), flags, h32, energy, peak, count, ticks (5 x 7 bits
 *                                           each), the slowest case's ticks (5), the name (0-terminated). state 0 a normal
 *                                           boot, 1 waiting to start, 2 running, 3 done; flags bit 0 run, 1 over 2 s, 2 not
 *                                           run (a note: no such preset), 3 words (not floats)
 *   1D 2 k_lo k_hi o0 o1 o2 -> 1D 2 k (2), off (3), rc, n (2), the case's bytes (5), then n bytes packed 7 to 8 (as
 *                                           SMP_READ): case k's output bytes (the floats or words as hashed, little-endian)
 *                                           from frame off (240 bytes a frame; 21 bits), the case run again (done only).
 *                                           rc 0 ok, 1 no such case, 2 not a finished self-test boot, 3 past its end, 4 the
 *                                           run again hashed otherwise (the bytes sent are that run's)
 *   1D 3                  -> 1D 3 0         a normal boot next (plat_restart; a power cycle too: .noinit is lost)
 * and the fault-class torture (up U12e: app/selftest_mul.c, TORTURE 30, F0 7D 46 4C 1E ... F7, this boot only; its
 * runs take the main-loop passes while they last, the cases waiting; tools/torture_read.py)
 *
 * The self-test boot (owner safety; the plan's U12d): the flag is cleared at once (a crash or a reset comes back as a
 * normal boot, never a self-test loop), the project and presets are not loaded (nor app.c's cpu2-bar save), the UI never
 * runs (no ui_frame, no input, no autosave), the engines are not started (the render is silence), Bluetooth stays off,
 * the debug stats off; the store's and the presets' saves and the sample bank's writes refuse (-1) while it lasts. The
 * cases run one a main-loop pass (each well under 2 s; the platform feeds the watchdog between passes), the screen
 * saying SELF-TEST n / N. Their buffers are the engine's own in the pool; the results and the stream's window lie in the
 * screen canvas past the band this draws (nothing else draws in this boot). */
#include "../tests/host/dsp_cases.h"
#include "../tests/host/seq_cases.h"
#include "../tests/host/lz_cases.c"

#define STX_MAGIC 0x53544C46u                  /* "FLTS" */
#define STX_START_MS 2000u                     /* the first case after this much of the boot (USB up, the screen drawn) */
#define STX_SLOW 48000000u                     /* 2 s in plat_cycles' 24 MHz */
#define STX_MAX 1300                           /* cases (DH + song: 1,200) */
#define STX_FRAME 240u                         /* bytes a stream frame */
#define STX_NENG (1 + (MOD_SONG && SONG_LIVE))
#ifdef PLAT_HOST
#define STX_NOINIT
#else
#define STX_NOINIT __attribute__((section(".noinit")))
#endif
/* (volatile: .noinit is not zeroed at power-on; without it the optimiser shrinks a flag that is only 0 or the one
 * value stored to a bool, and a power-on's garbage would read as set: a self-test boot at power-on) */
static volatile struct { uint32_t magic, inv; } stx_ni STX_NOINIT;   /* (a warm reset keeps it, a power-off loses it) */
typedef struct { uint32_t h32, eb, pb, n, cyc; uint8_t flags; } stx_res_t;
#define STX_RES_BYTES ((uint32_t)STX_MAX * sizeof(stx_res_t))
#define STX_LR_BYTES 2048u                     /* the engine cases' output block (256 frames, two channels), after the
                                               * stream's window: never the backup's lent buffer (tests/host/backup_buf_test.py) */
#define STX_BAND_W 240
#define STX_BAND_H 24
#ifdef PLAT_HOST
static stx_res_t stx_res_mem[STX_MAX];
static uint8_t stx_cap_mem[16 * 1024] __attribute__((aligned(4)));
#define stx_res stx_res_mem
#define stx_cap stx_cap_mem
#define STX_CAP_BYTES ((uint32_t)sizeof stx_cap_mem - STX_LR_BYTES)
#else
/* the canvas past the band (gfx.c cv_px; lz_head's 4 KB lie inside the band): the results, then the stream's window */
#define STX_CV_AT ((((uintptr_t)(cv_px + STX_BAND_W * STX_BAND_H)) + 3u) & ~(uintptr_t)3u)
#define stx_res ((stx_res_t *)STX_CV_AT)
#define stx_cap ((uint8_t *)(STX_CV_AT + STX_RES_BYTES))
#define STX_CAP_BYTES (10u * 1024u)
_Static_assert(STX_BAND_W * STX_BAND_H * 2 + 4 + STX_RES_BYTES + STX_CAP_BYTES + STX_LR_BYTES <= CV_MAX * sizeof cv_px[0],
               "the self-test's results and window fit the canvas past its band");
_Static_assert(2u * (1u << LZ_HBITS) <= STX_BAND_W * STX_BAND_H * 2, "lz_head stays inside the band");
#endif
static STX_BSS int stx_nd, stx_ns, stx_n, stx_next, stx_k;
static STX_BSS uint32_t stx_t0, stx_drawn, stx_slow, stx_restart_at;   /* (stx_boot, stx_refused: samples.c, before this) */
static STX_BSS uint8_t stx_restart_to;                 /* 1: a self-test boot, 2: a normal one */
#define STX_SMALL_ROOM 16384u                 /* the DSP cases' state (dc_small_bytes) at the patterns' start, then 10 float blocks */
static STX_BSS dc_mem_t stx_dm;
static STX_BSS sc_mem_t stx_sm;
static STX_BSS lzc_mem_t stx_lm;
/* the case being run */
static STX_BSS uint32_t stx_h, stx_cnt, stx_bytes;
static STX_BSS float stx_e, stx_p;
static STX_BSS uint8_t stx_fl;
static STX_BSS int stx_cap_on;
static STX_BSS uint32_t stx_cap_from, stx_cap_n;
#include "selftest_mul.c"                      /* the torture kernels (up U12e) */

int loom_stx_boot(void) { return stx_boot; }
static uint32_t stx_div(uint32_t a, uint32_t b)   /* (no 64-bit multiply by the reciprocal: dsp_cases.c dc_div) */
{
    volatile uint32_t v = b;
    return a / v;
}
static int stx_boot_check(void)                /* app_init: the flag taken (and cleared): 1 = this is the self-test boot */
{
    int on = stx_ni.magic == STX_MAGIC && stx_ni.inv == ~STX_MAGIC;
    stm_boot();                                /* (every boot of this build: the boot count, for tools/torture_read.py) */
    stx_ni.magic = stx_ni.inv = 0;
#ifdef PLAT_HOST
    if (getenv("LOOM_SELFTEST_BOOT") && getenv("LOOM_SELFTEST_BOOT")[0] == '1')
        on = 1;                               /* (the host test's: the self-test from the first boot, a fresh RAM as the
                                               * device's after its restart) */
#endif
    stx_boot = (uint8_t)(on && DEBUG_BUILD);
    return stx_boot;
}

static void stx_bytes_in(const uint8_t *b, uint32_t n)   /* the stream's window (1D 2): the bytes in it */
{
    for (uint32_t i = 0; i < n; i++, stx_bytes++)
        if (stx_cap_on && stx_bytes >= stx_cap_from && stx_bytes - stx_cap_from < STX_CAP_BYTES)
            stx_cap[stx_bytes - stx_cap_from] = b[i], stx_cap_n = stx_bytes - stx_cap_from + 1u;
}
void case_out(const char *name, const float *x, int n)
{
    (void)name;
    for (int i = 0; i < n; i++) {
        uint32_t u;
        uint8_t b[4];
        memcpy(&u, &x[i], 4);
        stx_e += x[i] * x[i];
        if (x[i] > stx_p)
            stx_p = x[i];
        else if (-x[i] > stx_p)
            stx_p = -x[i];
        for (int k = 0; k < 4; k++) {
            b[k] = (uint8_t)(u >> (8 * k));
            stx_h ^= b[k];
            stx_h *= 16777619u;
        }
        stx_bytes_in(b, 4);
    }
    stx_cnt += (uint32_t)n;
}
void case_words(const char *name, const uint32_t *w, int n)
{
    (void)name;
    stx_fl |= 8u;
    for (int i = 0; i < n; i++) {
        uint8_t b[4];
        for (int k = 0; k < 4; k++) {
            b[k] = (uint8_t)(w[i] >> (8 * k));
            stx_h ^= b[k];
            stx_h *= 16777619u;
        }
        stx_bytes_in(b, 4);
    }
    stx_cnt += (uint32_t)n;
}
static STX_BSS stx_res_t stx_last;
void case_end(const char *name)
{
    (void)name;
    memcpy(&stx_last.eb, &stx_e, 4);
    memcpy(&stx_last.pb, &stx_p, 4);
    stx_last.h32 = stx_h;
    stx_last.n = stx_cnt;
    stx_last.flags = (uint8_t)(stx_fl | 1u);
}
void case_note(const char *name, const char *what)
{
    (void)name, (void)what;
    stx_last.flags = 4u;
}

/* ---- the engine's cases: engine_render over a project, its output words (the 24-bit frames) ---- */
/* the sounds: project_defaults' (proj, in RAM only: the kit, the synths, their levels and sends, the FX tracks, the master),
 * each track's player and its knobs, and the kit's first model, the setup's */
static void stx_eng_sounds(void)
{
    static const uint8_t KEEP[] = {TP_PLAYER, TP_P1, TP_P2, TP_P3, TP_P4, TP_OCT, TP_AP1};
    for (int t = 0, m = 1; t < NALLTRK; t++) {
        uint8_t was[NTP];
        int kit = t < NTRK && proj_par[t][TP_ENGINE] == EG_DRUMLINE, from = t >= NTRK ? t : kit ? 0 : m;
        memcpy(was, proj_par[t], NTP);
        memcpy(proj_par[t], proj.trk[from].par, NTP);
        if (t < NTRK) {
            for (unsigned i = 0; i < sizeof KEEP; i++)
                proj_par[t][KEEP[i]] = was[KEEP[i]];
            if (kit && was[TP_DRUM(0, DP_MODEL)])
                proj_par[t][TP_DRUM(0, DP_MODEL)] = was[TP_DRUM(0, DP_MODEL)];
            if (!kit)
                m = (int)((uint32_t)m - (NTRK - 1u) * stx_div((uint32_t)m, NTRK - 1u)) + 1;
        }
    }
}
/* the engine's render state that engine_init leaves as it was (up U12d fix, review I2): the look-ahead's queue (a
 * stopped engine keeps its last block's, and the next render plays it back: la_ok, la_frames, la_n) and MASTER's glide
 * (vol_s). Each engine case starts from them as the boot leaves them (zeroed .bss), so it renders the same first time
 * or again (1D 2's re-run; the other case run before it or not). Found on the host by restoring memory, symbol by
 * symbol, before a second run (ddmin): eng mix needs la_frames, la_n and vol_s, eng song la_n and la_q (la_q is read
 * only below la_n). (Stores of the zero the boot gives: the release's engine_render is the same code, samecode.py) */
static void stx_eng_reset(void)
{
    la_ok = 0;
    la_n = la_at = la_frames = 0;
    vol_s = 0.0f;
}
static void stx_eng_case(int k)
{
    int32_t *lr = (int32_t *)(void *)(stx_cap + STX_CAP_BYTES);   /* (STX_LR_BYTES: the canvas's, 4-aligned) */
    const char *name = k ? "eng song" : "eng mix";
    stx_eng_reset();
    project_defaults();                       /* (first: it empties the patterns too) */
    if (k == 0)
        sc_setup_basic(&stx_sm);
#if MOD_SONG && SONG_LIVE
    else
        sc_setup_song(&stx_sm, ST_HIPHOP, 25, SIG_BUILT);
#endif
    stx_eng_sounds();
    engine_init(&pats, proj_par);
    for (int f = 0; f < 2; f++) {
        const uint8_t *p = proj_par[AUX_FX1 + f];
        engine_fx(f, p[TP_ENGINE], p + TP_E1, p[TP_FENV], p[TP_CUT], p[TP_FX_WIDTH]);
    }
    for (int i = 0; i < NMS; i++)
        engine_master(i, proj.master[i]);
    engine_tempo(1200);
    seq.bpm = 120.0f;
    seq.clock = SEQ_CLK_INTERNAL;                 /* (seq_init's default follows a clock in) */
    engine_transport(3);
    for (int b = 0; b < 344; b++) {           /* 2 s at 44.1 kHz */
        engine_render(lr, 256u, 4096u);
        case_words(name, (const uint32_t *)(const void *)lr, 512);
    }
    engine_transport(0);
    case_end(name);
}
static const char *stx_name(int k)
{
    if (k < stx_nd)
        return dc_name(k);
    if (k < stx_nd + stx_ns)
        return sc_name(k - stx_nd);
    if (k < stx_nd + stx_ns + LZC_N)
        return lzc_name(k - stx_nd - stx_ns);
    return k < stx_n ? (k - stx_nd - stx_ns - LZC_N ? "eng song" : "eng mix") : "";
}
static void stx_run(int k)                     /* case k now; its result in stx_last */
{
    uint32_t t0 = plat_cycles();
    stx_h = 2166136261u;
    stx_cnt = stx_bytes = 0;
    stx_e = stx_p = 0.0f;
    stx_fl = 0;
    memset(&stx_last, 0, sizeof stx_last);
    if (k < stx_nd)
        dc_run(&stx_dm, k);
    else if (k < stx_nd + stx_ns)
        sc_run(&stx_sm, k - stx_nd);
    else if (k < stx_nd + stx_ns + LZC_N)
        lzc_run(&stx_lm, k - stx_nd - stx_ns);
    else
        stx_eng_case(k - stx_nd - stx_ns - LZC_N);
    stx_last.cyc = plat_cycles() - t0;
    if (stx_last.cyc > STX_SLOW)
        stx_last.flags |= 2u;
}

static void stx_boot_init(void)                /* app_init, the self-test boot: nothing of the project's, nothing saved */
{
    plat_stats_enable(0);
    /* the engine's units and lines (their addresses go to the DSP's units in the release too); the float blocks and the
     * cases' other state in the patterns (project.c's pats: not loaded in this boot), never engine.c's own stretch
     * buffers: an address of those taken here would let the optimiser assume less about them in engine_render (the
     * release's code must stay the release's: tools/u12d/samecode.py) */
    {
        float *fl = (float *)(void *)((uint8_t *)(void *)&pats + STX_SMALL_ROOM);
        stx_dm = (dc_mem_t){synth_mem, dl_mem[0], fx_mem[0], mst_mem, dly1_l, dly1_r, rv2_line,
                            {fl, fl + DC_N, fl + 2 * DC_N, fl + 3 * DC_N, fl + 4 * DC_N, fl + 5 * DC_N, fl + 6 * DC_N,
                             fl + 7 * DC_N, fl + 8 * DC_N}, fl + 9 * DC_N, &pats, res_samples};
    }
    stx_sm = (sc_mem_t){&pats, proj_par, &seq};
    stx_lm = (lzc_mem_t){(uint8_t *)(void *)&pats, (uint32_t)sizeof pats, (uint8_t *)(void *)dly1_l,
                        (uint32_t)sizeof dly1_l, (uint8_t *)(void *)rv2_line};
    stx_nd = dc_count();
    stx_ns = sc_count();
    stx_n = stx_nd + stx_ns + LZC_N + STX_NENG;
    if (stx_n > STX_MAX || dc_small_bytes() > STX_SMALL_ROOM || STX_SMALL_ROOM + 10u * DC_N * sizeof(float) > sizeof pats ||
        sizeof rv2_line < LZC_MAX)
        stx_n = 0;                             /* (never: the sizes are this build's) */
    stx_next = 0;
    stx_slow = 0;
    stx_t0 = plat_ms();
}

static void stx_draw(void)
{
    char t[40], *e = t;
    const char *a = stm.on ? "TORTURE K" : stx_next < stx_n ? "SELF-TEST " : "SELF-TEST DONE ";
    int v[2] = {stm.on ? stm.k : stx_next, stm.on ? (int)((plat_ms() - stm.t0) / 1000u) : stx_n};
    while (*a)
        *e++ = *a++;
    for (int i = 0; i < 2; i++) {
        char d[8];
        int k = 0, x = v[i];
        do {
            int q = (int)stx_div((uint32_t)x, 10u);
            d[k++] = (char)('0' + (x - 10 * q));
            x = q;
        } while (x && k < 7);
        while (k--)
            *e++ = d[k];
        if (!i && stm.on) {                    /* TORTURE Kk Dd  s S */
            *e++ = ' ';
            *e++ = 'D';
            *e++ = (char)('0' + stm.d);
            *e++ = ' ';
            *e++ = ' ';
        } else if (!i) {
            *e++ = ' ';
            *e++ = '/';
            *e++ = ' ';
        }
    }
    *e = 0;
    cv_begin(STX_BAND_W, STX_BAND_H, 0);
    cv_text(8, 4, &FONT_S, t, 0xFFFF);
    cv_blit(0, 108);
}
static void stx_frame(void)                    /* app_frame, the self-test boot: one case a pass */
{
    if (plat_ms() - stx_drawn >= 250u || stx_next == stx_n) {
        stx_drawn = plat_ms();
        if (stx_next <= stx_n)
            stx_draw();
    }
    if (stm.on) {                              /* (up U12e) a torture run: its slice this pass, the cases waiting */
        stm_slice();
        return;
    }
    if (stx_next < stx_n && plat_ms() - stx_t0 >= STX_START_MS) {
        stx_k = stx_next;
        stx_run(stx_next);
        stx_res[stx_next] = stx_last;
        if (stx_last.cyc > stx_slow)
            stx_slow = stx_last.cyc;
        stx_next++;
#ifdef PLAT_HOST
        if (stx_next == stx_n) {                /* (the host test reads them here) */
            for (int k = 0; k < stx_n; k++) {
                const stx_res_t *r = &stx_res[k];
                if (r->flags & 4u)
                    printf("h32\t%s\tno cane preset\n", stx_name(k));
                else
                    printf("h32\t%s\t%08x\t%08x\t%08x\t%u\n", stx_name(k), (unsigned)r->h32, (unsigned)r->eb,
                           (unsigned)r->pb, (unsigned)r->n);
            }
            printf("selftest: %d cases done (%d dsp, %d seq, %d lz, %d engine), %u refused writes\n", stx_n, stx_nd, stx_ns,
                   LZC_N, STX_NENG, (unsigned)stx_refused);
        }
#endif
    }
}
static void stx_restart_due(void)              /* app_frame, every boot: a 1D 0 or 1D 3 answered, now the restart */
{
    if (stx_restart_to && plat_ms() - stx_restart_at >= 100u) {
        if (stx_restart_to == 1) {
            stx_ni.magic = STX_MAGIC;
            stx_ni.inv = ~STX_MAGIC;
        } else
            stx_ni.magic = stx_ni.inv = 0;
        stx_restart_to = 0;
        plat_restart();
    }
}

/* SysEx 1D (samples.c smp_frame, its reply begun: rp_*) */
static void stx_pack(const uint8_t *p, uint32_t n)   /* 7 to 8, as SMP_READ: a byte of high bits, then up to seven */
{
    for (uint32_t i = 0; i < n; i += 7u) {
        uint8_t m = 0;
        uint32_t j;
        for (j = 0; j < 7u && i + j < n; j++)
            m |= (uint8_t)((p[i + j] >> 7) << j);
        rp_byte(m);
        for (uint32_t k = 0; k < j; k++)
            rp_byte(p[i + k]);
    }
}
static int stx_sysex(const uint8_t *a, uint32_t na)  /* 1: answered (the reply to end) */
{
    uint32_t sub = na ? a[0] : 127u, k = na > 2u ? (uint32_t)a[1] | (uint32_t)a[2] << 7 : 0u;
    rp_byte(sub);
    switch (sub) {
    case 0:
    case 3:
        rp_byte(sub == 0 && !DEBUG_BUILD);
        if (sub == 3 || DEBUG_BUILD) {
            stx_restart_to = sub == 0 ? 1u : 2u;
            stx_restart_at = plat_ms();
        }
        return 1;
    case 1: {
        const stx_res_t *r = stx_boot && (int)k < stx_next ? &stx_res[k] : 0;
        rp_byte(!stx_boot ? 0u : stx_next >= stx_n ? 3u : plat_ms() - stx_t0 < STX_START_MS ? 1u : 2u);
        rp_num(k, 2);
        rp_num((uint32_t)stx_n, 2);
        rp_num((uint32_t)(stx_next < stx_n ? stx_next : stx_n), 2);
        rp_byte(r ? r->flags : 0u);
        rp_num(r ? r->h32 : 0u, 5);
        rp_num(r ? r->eb : 0u, 5);
        rp_num(r ? r->pb : 0u, 5);
        rp_num(r ? r->n : 0u, 5);
        rp_num(r ? r->cyc : 0u, 5);
        rp_num(stx_slow, 5);
        rp_text(stx_boot && (int)k < stx_n ? stx_name((int)k) : "", 48);
        return 1;
    }
    case 2: {
        uint32_t off = na > 5u ? (uint32_t)a[3] | (uint32_t)a[4] << 7 | (uint32_t)a[5] << 14 : 0u, rc = 0, n = 0, total;
        uint32_t from = off * STX_FRAME;
        rp_num(k, 2);
        rp_num(off, 3);
        if (!stx_boot || stx_next < stx_n)
            rc = 2;
        else if ((int)k >= stx_n)
            rc = 1;
        total = rc ? 0u : stx_res[k].n * 4u;
        if (!rc && from >= total)
            rc = 3;
        if (!rc && (!stx_cap_on || stx_k != (int)k || from < stx_cap_from || from + STX_FRAME > stx_cap_from + stx_cap_n)) {
            stx_cap_on = 1;                    /* the window from this frame on: the case run again */
            stx_cap_from = from;
            stx_cap_n = 0;
            stx_k = (int)k;
            stx_run((int)k);
            stx_res[k].flags = (uint8_t)((stx_res[k].flags & ~16u) | (stx_last.h32 != stx_res[k].h32 ? 16u : 0u));
        }
        if (!rc) {
            n = stx_cap_from + stx_cap_n - from;
            n = n > STX_FRAME ? STX_FRAME : n;
            if (stx_res[k].flags & 16u)
                rc = 4;
        }
        rp_byte(rc);
        rp_num(n, 2);
        rp_num(total, 5);
        if (n)
            stx_pack(stx_cap + (from - stx_cap_from), n);
        return 1;
    }
    default:
        return 1;
    }
}
