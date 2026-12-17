/* SPDX-License-Identifier: GPL-3.0-only */
/* The frozen prototype engine (tests/host/ref/) behind a flat interface. The test program also links the firmware's
 * constellation.c; the prototype is compiled apart with every exported symbol renamed ref_* (gen_ref_build.sh), and
 * no struct type is shared between the two sides. */
#pragma once
#include <stdint.h>

typedef struct {
    int32_t rate[3];
    uint32_t tilt[3];
    uint16_t dens_thr, entropy_q15, cat;         /* cat: the catalog number, 0..20 (the prototype's own star table) */
    uint8_t n_stars, spread, base_vel, poly, gate_ticks;
    int8_t base_oct;
    int8_t snap[12];
} ref_cfg_t;

typedef struct {
    uint32_t tick;
    uint8_t star, pitch, vel;
} ref_ev_t;

/* con_reset(seed), then con_tick for ticks first .. first + n - 1 (the density hash is fed the tick number);
 * returns the number of events written (at most cap), or -1 when the prototype has no such catalog or its star
 * count differs from n_stars. */
int ref_run(const ref_cfg_t *c, uint32_t seed, uint32_t first, uint32_t n, ref_ev_t *out, int cap);
int32_t ref_rate_to_delta(int32_t q24);
void ref_build_snap(uint16_t scale_mask, int root, int8_t snap[12]);
uint16_t ref_dens_thr(int pct);
uint8_t ref_gate_ticks(int pct);
