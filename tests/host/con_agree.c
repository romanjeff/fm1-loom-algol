/* SPDX-License-Identifier: GPL-3.0-only */
/* Comparison harness: drives the fixed-point engine over each golden file and compares with
 * the Python reference event stream.  Host only (doubles, stdio, malloc are fine here).
 *
 * cc -std=c99 -Wall -Wextra -O2 -DCON_DEBUG -DCON_TEST_HOOKS -Iapp/seq tests/host/con_agree.c app/seq/constellation.c app/seq/con_tables.c -lm
 * /tmp/compare [-q24] [-v] golden/NAME.txt ...
 *   -q24  convert rates through Q24 turns/beat (what a firmware UI value would give)
 *         instead of rounding the double straight to a phase delta
 *   -v    list unexplained examples
 */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "constellation.h"
#include "con_tables.h"

typedef struct {
    long tick;
    int star, pitch, vel, gate;
    double ypv, ynow, xu, zu, pitch_f, vel_f, phase;
    /* C side extras */
    double yc, xc, zc, ypc;
    int matched;   /* index of partner + 1 */
} ev_t;

typedef struct { ev_t *a; long n, cap; } evl_t;

static void push(evl_t *l, const ev_t *e)
{
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 1024;
        l->a = realloc(l->a, (size_t)l->cap * sizeof(ev_t));
        if (!l->a) exit(3);
    }
    l->a[l->n++] = *e;
}

typedef struct {
    long nref, nc, tick_exact, full_exact, within1, tolerant, missing, extra;
    long gate_bad, refract_blocked, refract_hits_ref;
    long dt_p1, dt_m1;
    long ph[9];      /* pitch err hist at dt=0: <=-4,-3..+3,>=4 */
    long vh[9];      /* velocity err hist at dt=0 */
    long pbad, pexpl, vbad, vexpl, vphase;           /* pitch/vel mismatches at dt=0, explained by rounding boundary */
    long dt_expl, dt_unexpl;                 /* +-1 tick events explained by near-zero y */
    long miss_nearzero, miss_other, extra_nearzero, extra_other, miss_poly, extra_poly;
    double max_ey, max_ex, max_ez, sum_ey, sum_ez, sum_ex;
    long n_e;
    double vsum_ref, vsum_c, vsq_ref, vsq_c;
    long nvel;
} cstat_t;

static int hidx(int d) { return d <= -4 ? 0 : d >= 4 ? 8 : d + 4; }
static const double EPS_Y = 1.5e-4;      /* y error scale treated as "near zero crossing" (about 5 Q15 LSB) */
static const double TOL_P = 0.01;        /* pitch_f distance from a rounding boundary (semitone units) */
static const double TOL_V = 0.06;        /* velocity_f distance from a rounding boundary (velocity units) */

static void add(cstat_t *t, const cstat_t *s)
{
    long *a = (long *)t; const long *b = (const long *)s; size_t i, n = offsetof(cstat_t, max_ey) / sizeof(long);
    for (i = 0; i < n; i++) a[i] += b[i];
    if (s->max_ey > t->max_ey) t->max_ey = s->max_ey;
    if (s->max_ex > t->max_ex) t->max_ex = s->max_ex;
    if (s->max_ez > t->max_ez) t->max_ez = s->max_ez;
    t->sum_ey += s->sum_ey; t->sum_ez += s->sum_ez; t->sum_ex += s->sum_ex; t->n_e += s->n_e;
    t->vsum_ref += s->vsum_ref; t->vsum_c += s->vsum_c; t->vsq_ref += s->vsq_ref; t->vsq_c += s->vsq_c; t->nvel += s->nvel;
}

static int q24_mode, verbose;

static int cmp_ev(const void *a, const void *b)
{
    const ev_t *x = a, *y = b;
    if (x->star != y->star) return x->star - y->star;
    return x->tick < y->tick ? -1 : x->tick > y->tick;
}

static uint32_t phase_from_rad(double rad)
{
    double t = rad / (2.0 * M_PI);
    t -= floor(t);
    return (uint32_t)(long long)llround(t * 4294967296.0);   /* wraps 2^32 -> 0 via the cast of a value <= 2^32 */
}

static int32_t delta_from_rate(double rate_rad_per_beat)
{
    if (q24_mode) {
        double q = rate_rad_per_beat / (2.0 * M_PI) * 16777216.0;
        return con_rate_to_delta((int32_t)llround(q));
    } else {
        double d = rate_rad_per_beat / (2.0 * M_PI) / 96.0 * 4294967296.0;
        return (int32_t)llround(d);
    }
}

static int run_file(const char *path, cstat_t *st, int *is_entropy, char *name_out, size_t name_n)
{
    FILE *f = fopen(path, "r");
    char *line = malloc(1 << 16);
    evl_t ref = {0}, cev = {0};
    con_cfg_t cfg;
    con_state_t S;
    double prev_dbg[CON_MAX_STARS];
    con_star_t custom[CON_MAX_STARS];
    int ncustom = 0, catalog = -1, nstars = 0, dens = 100, gate = 50, mask = 0, root = 0, poly = 4, spread = 1, vel = 100, octv = 4;
    long ticks = 0, t0 = 0;
    double rate[3] = {0}, tilt[3] = {0}, entropy = 0;
    char name[128] = "";
    long k, i;
    memset(st, 0, sizeof *st);
    if (!f) { perror(path); return -1; }
    while (fgets(line, 1 << 16, f)) {
        if (!strncmp(line, "CFG ", 4)) {
            char *p = line + 4, *tok;
            for (tok = strtok(p, " \n"); tok; tok = strtok(NULL, " \n")) {
                char *eq = strchr(tok, '=');
                if (!eq) continue;
                *eq = 0;
                const char *key = tok, *val = eq + 1;
                if (!strcmp(key, "name")) snprintf(name, sizeof name, "%s", val);
                else if (!strcmp(key, "catalog")) catalog = atoi(val);
                else if (!strcmp(key, "nstars")) nstars = atoi(val);
                else if (!strcmp(key, "rx")) rate[0] = atof(val);
                else if (!strcmp(key, "ry")) rate[1] = atof(val);
                else if (!strcmp(key, "rz")) rate[2] = atof(val);
                else if (!strcmp(key, "tx")) tilt[0] = atof(val);
                else if (!strcmp(key, "ty")) tilt[1] = atof(val);
                else if (!strcmp(key, "tz")) tilt[2] = atof(val);
                else if (!strcmp(key, "dens")) dens = atoi(val);
                else if (!strcmp(key, "spread")) spread = atoi(val);
                else if (!strcmp(key, "vel")) vel = atoi(val);
                else if (!strcmp(key, "gate")) gate = atoi(val);
                else if (!strcmp(key, "mask")) mask = atoi(val);
                else if (!strcmp(key, "root")) root = atoi(val);
                else if (!strcmp(key, "oct")) octv = atoi(val);
                else if (!strcmp(key, "poly")) poly = atoi(val);
                else if (!strcmp(key, "ticks")) ticks = atol(val);
                else if (!strcmp(key, "entropy")) entropy = atof(val);
                else if (!strcmp(key, "t0")) t0 = atol(val);
            }
        } else if (!strncmp(line, "STAR ", 5)) {
            double x, y, z, w;
            sscanf(line + 5, "%lf %lf %lf %lf", &x, &y, &z, &w);
            custom[ncustom].x = (int16_t)fmax(-32768, fmin(32767, llround(x * 32768.0)));
            custom[ncustom].y = (int16_t)fmax(-32768, fmin(32767, llround(y * 32768.0)));
            custom[ncustom].z = (int16_t)fmax(-32768, fmin(32767, llround(z * 32768.0)));
            custom[ncustom].w = (uint16_t)fmax(0, fmin(32768, llround(w * 32768.0)));
            ncustom++;
        } else if (!strncmp(line, "EV ", 3)) {
            ev_t e;
            memset(&e, 0, sizeof e);
            sscanf(line + 3, "%ld %d %d %d %d %lf %lf %lf %lf %lf %lf %lf", &e.tick, &e.star, &e.pitch, &e.vel, &e.gate,
                   &e.ypv, &e.ynow, &e.xu, &e.zu, &e.pitch_f, &e.vel_f, &e.phase);
            push(&ref, &e);
        }
    }
    fclose(f);
    free(line);
    snprintf(name_out, name_n, "%s", name);
    *is_entropy = entropy > 0.0;

    memset(&cfg, 0, sizeof cfg);
    if (catalog >= 0) { cfg.stars = &con_stars[con_cat_start[catalog]]; cfg.n_stars = (uint8_t)(con_cat_start[catalog + 1] - con_cat_start[catalog]); }
    else { cfg.stars = custom; cfg.n_stars = (uint8_t)ncustom; }
    if (cfg.n_stars != nstars) { fprintf(stderr, "%s: star count mismatch %d vs %d\n", name, cfg.n_stars, nstars); return -1; }
    for (i = 0; i < 3; i++) {
        cfg.rate[i] = delta_from_rate(rate[i]);
#if CON_PHASE_FRAC
        {   /* 48-bit increment: rate48 = rate/(2pi)/96 * 2^48 (two's complement), split 32.16 */
            long long r48 = llround(rate[i] / (2.0 * M_PI) / 96.0 * 281474976710656.0);
            cfg.rate[i] = (int32_t)(r48 >> 16);
            cfg.rate_fr[i] = (uint16_t)(r48 & 0xFFFF);
        }
#endif
        cfg.tilt[i] = phase_from_rad(tilt[i]);
    }
    cfg.dens_thr = con_dens_thr(dens);
    cfg.entropy_q15 = (uint16_t)llround(entropy * 32768.0);
    cfg.spread = (uint8_t)spread; cfg.base_vel = (uint8_t)vel; cfg.poly = (uint8_t)poly;
    cfg.gate_ticks = con_gate_ticks(gate); cfg.base_oct = (int8_t)octv;
    con_build_snap((uint16_t)mask, root, cfg.snap);

    con_reset(&S, &cfg, 0);
    { int q; for (q = 0; q < CON_MAX_STARS; q++) prev_dbg[q] = 0.0; }
    con_dbg_refract_blocked = 0;
    for (k = 0; k < ticks; k++) {
        con_event_t out[CON_MAX_STARS];
        int n = con_tick(&S, &cfg, (uint32_t)(t0 + k), out), j;
        for (j = 0; j < n; j++) {
            ev_t e;
            memset(&e, 0, sizeof e);
            e.tick = t0 + k; e.star = out[j].star; e.pitch = out[j].pitch; e.vel = out[j].vel; e.gate = cfg.gate_ticks;
            e.yc = con_dbg_y[e.star] / 1073741824.0;
            e.ypc = prev_dbg[e.star];
            e.xc = con_dbg_x[e.star] / 1073741824.0;
            e.zc = con_dbg_z[e.star] / 1073741824.0;
            push(&cev, &e);
        }
        for (j = 0; j < cfg.n_stars; j++) prev_dbg[j] = con_dbg_y[j] / 1073741824.0;
    }
    st->refract_blocked = con_dbg_refract_blocked;
    st->nref = ref.n; st->nc = cev.n;

    /* sort by (star, tick) for per-star merge */
    if (ref.n) qsort(ref.a, (size_t)ref.n, sizeof(ev_t), cmp_ev);
    if (cev.n) qsort(cev.a, (size_t)cev.n, sizeof(ev_t), cmp_ev);

    /* pass 1: exact tick+star */
    {
        long a = 0, b = 0;
        while (a < ref.n && b < cev.n) {
            int c = cmp_ev(&ref.a[a], &cev.a[b]);
            if (c == 0) { ref.a[a].matched = (int)(b + 1); cev.a[b].matched = (int)(a + 1); a++; b++; }
            else if (c < 0) a++; else b++;
        }
    }
    /* pass 2: +-1 tick, same star, still unmatched */
    {
        long a, b;
        for (a = 0; a < ref.n; a++) {
            if (ref.a[a].matched) continue;
            for (b = 0; b < cev.n; b++) {
                if (cev.a[b].matched || cev.a[b].star != ref.a[a].star) continue;
                if (labs(cev.a[b].tick - ref.a[a].tick) <= 1) { ref.a[a].matched = (int)(b + 1) | 0x40000000; cev.a[b].matched = (int)(a + 1) | 0x40000000; break; }
            }
        }
    }
    for (i = 0; i < ref.n; i++) {
        ev_t *r = &ref.a[i];
        if (r->matched) {
            ev_t *c = &cev.a[(r->matched & 0x3FFFFFFF) - 1];
            int dt = (int)(c->tick - r->tick);
            st->within1++;
            if (dt == 0) {
                int dp = c->pitch - r->pitch, dv = c->vel - r->vel;
                st->tick_exact++;
                if (c->gate != r->gate) st->gate_bad++;
                st->ph[hidx(dp)]++;
                st->vh[hidx(dv)]++;
                if (dp) {
                    double fr = r->pitch_f - floor(r->pitch_f);
                    st->pbad++;
                    if (fabs(fr - 0.5) < TOL_P) st->pexpl++;
                    else if (verbose) printf("  UNEXPL pitch %s star %d tick %ld ref %d C %d pitch_f %.4f\n", name, r->star, r->tick, r->pitch, c->pitch, r->pitch_f);
                }
                if (dv && !isnan(r->vel_f)) {
                    double fr = r->vel_f - floor(r->vel_f);
                    st->vbad++;
                    double pw = fmin(r->phase, 1.0 - r->phase);
                    if (fabs(fr - 0.5) < TOL_V) st->vexpl++;
                    else if (pw < 1e-4) st->vphase++;
                    else if (verbose) printf("  UNEXPL vel %s star %d tick %ld ref %d C %d vel_f %.4f\n", name, r->star, r->tick, r->vel, c->vel, r->vel_f);
                }
                if (dp == 0 && (dv == 0 || entropy > 0.0) && c->gate == r->gate) st->full_exact++;
                {
                    double ey = fabs(c->yc - r->ynow), ex = fabs(c->xc - r->xu), ez = fabs(c->zc - r->zu);
                    if (ey > st->max_ey) st->max_ey = ey;
                    if (ex > st->max_ex) st->max_ex = ex;
                    if (ez > st->max_ez) st->max_ez = ez;
                    st->sum_ey += ey; st->sum_ex += ex; st->sum_ez += ez; st->n_e++;
                }
                /* tolerant: tick +-1, pitch +-1, vel +-1 (velocity ignored with entropy) */
                if (abs(dp) <= 1 && (abs(dv) <= 1 || entropy > 0.0)) st->tolerant++;
            } else {
                /* different tick: sample pose differs by one tick, so pitch/vel are not comparable */
                int expl;
                if (verbose > 1) printf("  DT%+d %s star %d tick %ld ypv %.3e ynow %.3e\n", dt, name, r->star, r->tick, r->ypv, r->ynow);
                if (dt > 0) { st->dt_p1++; expl = r->ynow < EPS_Y; }
                else { st->dt_m1++; expl = -r->ypv < EPS_Y; }
                if (expl) st->dt_expl++; else { st->dt_unexpl++; if (verbose) printf("  UNEXPL dt=%d %s star %d tick %ld ypv %.3e ynow %.3e\n", dt, name, r->star, r->tick, r->ypv, r->ynow); }
                st->tolerant++;
            }
        } else {
            if (verbose > 1) printf("  MISSING %s star %d tick %ld ypv %.3e ynow %.3e\n", name, r->star, r->tick, r->ypv, r->ynow);
            st->missing++;
            if (r->ynow < EPS_Y || -r->ypv < EPS_Y) st->miss_nearzero++;
            else {
                int same = 0; long j;   /* another event for this tick+poly cap? */
                for (j = 0; j < cev.n; j++) if (cev.a[j].tick == r->tick) { same++; }
                if (same >= poly) st->miss_poly++;
                else { st->miss_other++; if (verbose) printf("  UNEXPL missing %s star %d tick %ld ypv %.3e ynow %.3e\n", name, r->star, r->tick, r->ypv, r->ynow); }
            }
        }
    }
    for (i = 0; i < cev.n; i++) {
        ev_t *c = &cev.a[i];
        if (c->matched) continue;
        st->extra++;
        if (verbose > 1) printf("  EXTRA %s star %d tick %ld yc %.3e\n", name, c->star, c->tick, c->yc);
        if (fabs(c->yc) < EPS_Y || -c->ypc < EPS_Y) st->extra_nearzero++;
        else {
            int same = 0; long j;
            for (j = 0; j < ref.n; j++) if (ref.a[j].tick == c->tick) same++;
            if (same >= poly) st->extra_poly++;
            else { st->extra_other++; if (verbose) printf("  UNEXPL extra %s star %d tick %ld yc %.3e\n", name, c->star, c->tick, c->yc); }
        }
    }
    /* velocity statistics (entropy configs) */
    for (i = 0; i < ref.n; i++) {
        ev_t *r = &ref.a[i];
        if (r->matched) {
            ev_t *c = &cev.a[(r->matched & 0x3FFFFFFF) - 1];
            st->nvel++; st->vsum_ref += r->vel; st->vsum_c += c->vel; st->vsq_ref += (double)r->vel * r->vel; st->vsq_c += (double)c->vel * c->vel;
        }
    }
    /* refractory blocked events that were real reference events (defect check): a blocked fire at
     * tick t star s is a ref event if ref has (s,t): count via ref events with no C partner */
    free(ref.a); free(cev.a);
    return 0;
}

int main(int argc, char **argv)
{
    cstat_t tot, totE, s;
    int a, ent;
    char name[128];
    memset(&tot, 0, sizeof tot);
    memset(&totE, 0, sizeof totE);
    printf("%-28s %7s %7s %6s %6s %6s %5s %5s %5s | pitch err(-4..+4) | vel err(-4..+4) | y_max_err\n", "config", "ref", "C", "tick%", "full%", "+-1%", "miss", "extra", "gate!");
    for (a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "-q24")) { q24_mode = 1; continue; }
        if (!strcmp(argv[a], "-v")) { verbose = 1; continue; }
        if (!strcmp(argv[a], "-vv")) { verbose = 2; continue; }
        if (run_file(argv[a], &s, &ent, name, sizeof name)) continue;
        printf("%-28s %7ld %7ld %6.2f %6.2f %6.2f %5ld %5ld %5ld |", name, s.nref, s.nc,
               s.nref ? 100.0 * s.tick_exact / s.nref : 100.0, s.nref ? 100.0 * s.full_exact / s.nref : 100.0,
               s.nref ? 100.0 * s.within1 / s.nref : 100.0, s.missing, s.extra, s.gate_bad);
        { int h; for (h = 0; h < 9; h++) printf(" %ld", s.ph[h]); printf(" |"); for (h = 0; h < 9; h++) printf(" %ld", s.vh[h]); }
        printf(" | %.2e%s\n", s.max_ey, ent ? "  [entropy]" : "");
        if (s.refract_blocked) printf("   refractory blocked %ld fires\n", s.refract_blocked);
        add(ent ? &totE : &tot, &s);
    }
    {
        cstat_t *t = &tot;
        printf("\nTOTAL entropy=0: ref events %ld, C events %ld\n", t->nref, t->nc);
        printf("  tick-exact (same star+tick): %ld = %.4f%%\n", t->tick_exact, 100.0 * t->tick_exact / t->nref);
        printf("  full-exact (tick, star, pitch, velocity, gate): %ld = %.4f%%\n", t->full_exact, 100.0 * t->full_exact / t->nref);
        printf("  within +-1 tick: %ld = %.4f%%   (dt=+1: %ld, dt=-1: %ld)\n", t->within1, 100.0 * t->within1 / t->nref, t->dt_p1, t->dt_m1);
        printf("  tolerant (tick+-1, and pitch+-1, vel+-1 when tick exact): %ld = %.4f%%\n", t->tolerant, 100.0 * t->tolerant / t->nref);
        printf("  missing (ref only) %ld: near-zero %ld, poly-cap interplay %ld, other %ld\n", t->missing, t->miss_nearzero, t->miss_poly, t->miss_other);
        printf("  extra (C only) %ld: near-zero %ld, poly-cap interplay %ld, other %ld\n", t->extra, t->extra_nearzero, t->extra_poly, t->extra_other);
        printf("  +-1 tick events: %ld explained by |y| < %.1e, %ld not\n", t->dt_expl, EPS_Y, t->dt_unexpl);
        printf("  pitch mismatches at same tick: %ld, explained by rounding boundary (|frac-.5|<%.3f): %ld\n", t->pbad, TOL_P, t->pexpl);
        printf("  vel mismatches at same tick: %ld, explained by rounding boundary (|frac-.5|<%.2f): %ld\n", t->vbad, TOL_V, t->vexpl);
        printf("  vel mismatches explained instead by rot_x phase at a turn boundary (|phase to 0/1| < 1e-4): %ld\n", t->vphase);
        printf("  gate mismatches: %ld   refractory-blocked fires (C side): %ld\n", t->gate_bad, t->refract_blocked);
        printf("  rotated-vector error at events (C vs ref, unit units): y max %.2e mean %.2e | x max %.2e mean %.2e | z max %.2e mean %.2e\n",
               t->max_ey, t->sum_ey / t->n_e, t->max_ex, t->sum_ex / t->n_e, t->max_ez, t->sum_ez / t->n_e);
        printf("  pitch err hist (C-ref) [<=-4,-3,-2,-1,0,+1,+2,+3,>=4]:"); for (a = 0; a < 9; a++) printf(" %ld", t->ph[a]); printf("\n");
        printf("  vel   err hist (C-ref) [<=-4,-3,-2,-1,0,+1,+2,+3,>=4]:"); for (a = 0; a < 9; a++) printf(" %ld", t->vh[a]); printf("\n");
        t = &totE;
        if (t->nref) {
            double mr = t->vsum_ref / t->nvel, mc = t->vsum_c / t->nvel;
            double sr = sqrt(t->vsq_ref / t->nvel - mr * mr), sc = sqrt(t->vsq_c / t->nvel - mc * mc);
            printf("\nENTROPY configs (velocity not comparable: xorshift32 vs Mersenne Twister): ref events %ld, C events %ld\n", t->nref, t->nc);
            printf("  tick-exact %ld (%.2f%%), within +-1 %ld (%.2f%%), missing %ld, extra %ld\n", t->tick_exact, 100.0 * t->tick_exact / t->nref, t->within1, 100.0 * t->within1 / t->nref, t->missing, t->extra);
            printf("  pitch err hist:"); for (a = 0; a < 9; a++) printf(" %ld", t->ph[a]); printf("\n");
            printf("  velocity mean/sd  ref %.2f / %.2f   C %.2f / %.2f\n", mr, sr, mc, sc);
        }
    }
    {
        /* the prototype's recorded results (seq-port/constellation/results_ideal_delta.txt): counts, not percentages */
        int bad = 0;
        if (tot.nref != 110006) { printf("FLOOR reference events %ld != 110006\n", tot.nref); bad++; }
        if (tot.full_exact < 107240) { printf("FLOOR full-exact %ld < 107240\n", tot.full_exact); bad++; }
        if (tot.within1 < 110001) { printf("FLOOR within one tick %ld < 110001\n", tot.within1); bad++; }
        if (tot.gate_bad != 0) { printf("FLOOR gate mismatches %ld != 0\n", tot.gate_bad); bad++; }
        if (tot.missing > 5) { printf("FLOOR missing %ld > 5\n", tot.missing); bad++; }
        if (tot.extra > 8) { printf("FLOOR extra %ld > 8\n", tot.extra); bad++; }
        if (totE.nref != 1311 || totE.tick_exact < 1309 || totE.within1 < 1311 || totE.missing != 0 || totE.extra != 0) {
            printf("FLOOR entropy configs: events %ld tick-exact %ld within1 %ld missing %ld extra %ld\n", totE.nref,
                   totE.tick_exact, totE.within1, totE.missing, totE.extra);
            bad++;
        }
        if (bad) {
            printf("FLOORS FAILED\n");
            return 1;
        }
        printf("floors ok: %ld events, full-exact %ld, within one tick %ld, gate 0, missing %ld, extra %ld\n", tot.nref,
               tot.full_exact, tot.within1, tot.missing, tot.extra);
    }
    return 0;
}
