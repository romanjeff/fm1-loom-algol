/* SPDX-License-Identifier: MPL-2.0 */
/* The DSP's fingerprint cases (tests/host/dsp_cases.c), apart from any driver: the host's tests/host/dsp_hash.c (its text
 * output, and --h32) and the device's self-test (app/selftest.c, a build with XY_SELFTEST=1) run the same list. No stdio:
 * a case renders into the buffers the driver lends it and hands each block to the driver (case_out), then says it is
 * done (case_end); the driver hashes. The cases run in order, 0 first: a case may leave state (the drumline's tempo, the
 * 909's sample reader) that a later one starts from, as one pass of dsp_hash always had it. */
#pragma once
#include <stdint.h>

#define DC_N 256                                /* a block of the synth, the effects, the master */
#define DC_NF 9                                 /* the float blocks lent (L, R, S1, S2, in, P1, P2, M1, M2) */

/* the driver's side: each block a case renders (n floats), then the case's end */
void case_out(const char *name, const float *x, int n);
void case_end(const char *name);
void case_note(const char *name, const char *what);   /* a case that could not run (its reason; no case_end) */

/* what the driver lends the cases (the host: its statics; the FM-1: the engine's own buffers in the pool, the engine
 * not started): each at least the size named, 8-aligned (smem 16) */
typedef struct {
    uint8_t *smem;                              /* SYNTH_BYTES */
    uint8_t *dbuf;                              /* DRUMLINE_BYTES */
    uint8_t *fxb;                               /* FXSLOT_BYTES */
    uint8_t *msb;                               /* MASTER_BYTES */
    int16_t *dly_l, *dly_r;                     /* FX_DLY_LEN each */
    int16_t *rv;                                /* FX_RV_LEN */
    float *f[DC_NF];                            /* DC_N each */
    float *abuf;                                /* BASS303_MAX_BLOCK */
    void *small;                                /* dc_small_bytes(): the cases' other state */
    const uint8_t *(*res909)(uint32_t *len);    /* the 909 cymbals' samples as the FM-1 holds them */
} dc_mem_t;

uint32_t dc_small_bytes(void);
int dc_count(void);                             /* the cases in this build */
/* case k (0-based) alone: -1 = no such case. The cases before it must have run already, in order (the state they
 * leave); dc_name(k) gives its name without running it */
int dc_run(const dc_mem_t *m, int k);
const char *dc_name(int k);
void dc_run_all(const dc_mem_t *m);             /* every case, in order (dsp_hash's pass) */
void dc_state(const char *name, void **p, uint32_t *n);   /* (dsp_hash --ulp) the state case name keeps across blocks */
