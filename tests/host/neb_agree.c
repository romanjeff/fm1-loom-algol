/* SPDX-License-Identifier: GPL-3.0-only */
/* The Calc III oracle for Nebula (the Nebula round, Task 9): drives app/seq/nebula.c's neb_tick over each configuration of
 * the golden file (tools/nebula/golden.py: Calc III's NebulaEngine.tick, 16,384 ticks each) and holds it to floors.
 * Host only (doubles, stdio, malloc are fine here).
 *
 *   neb_agree [-v] [-plant fire|gate|pitch|len|vel|snap|shift] GOLDEN.txt
 *
 * Per configuration: track 0 (catalog rows 0..n-1, as Calc III's particles 0..n-1), shown octave 4, no drone, a 6-voice
 * track (poly = NEB_POLY), song ticks 0..ticks-1 (Calc III's clock_tick). Two runs of ours, as golden.py's two of Calc III:
 * the configuration (fires: crossed[], every fire, NEB_POLY or not) and the same at density 100 % (crossings: the plane
 * crossings before the density gate).
 *
 * Matching is one to one, by particle: the same tick first, then (second pass) the tick before or after. Why a tick of
 * slack: the engine's rate is fixed point (the catalog's deviate g in Q13 and k in Q16: about 3e-5 absolute in k; the phase
 * from A's integer part), so a crossing that falls near a tick boundary late in a 16,384-tick run lands a tick off, the
 * slowest particles (k near 0.1) up to two (measured: 87..92 % same tick at sigma > 0, 99.97 % at sigma 0). A crossing that
 * moves a tick also re-rolls Calc III's density hash (it hashes the tick), so at density < 100 % a moved crossing can
 * appear or vanish as a fire: the crossings carry the timing floors, and the gate is checked where the ticks agree.
 * Stars' oracle (con_agree) floors "within one tick" for the same fixed-point reason.
 *   cross   crossings matched within one tick, as a share of Calc III's: >= 99.0 % at idx <= 79, >= 97.0 % at 127; our
 *           unmatched crossings held to the same share (so an engine crossing everywhere cannot pass). And on the same
 *           tick: >= 80 % per configuration (measured 87..100 %), so a constant one-tick shift (-plant shift) fails.
 *   gate    (the density gate) on crossings matched on the same tick, ours fired iff Calc III's did: 100 %.
 *   fires   on the same tick >= 80 % per configuration (as the crossings); within one tick printed and pinned by the
 *           script (neb_agree_test.sh), not floored here.
 *   pitch   on fires matched within one tick that made an event here (NEB_POLY caps ours a tick; Calc III ran polyphony
 *           64). Calc III's pitch is y at the crossing tick, ours the catalog's height at the exact crossing
 *           (NEB_PITCH_EXACT 0): the tick's overshoot (up to a step: idx's rate in rad) moves Calc III's, and the wider
 *           spans turn it into a semitone. Exact for >= 99 % at idx <= 35 (the default speeds); |delta| <= 1 for >= 99 %
 *           at idx 36..126; |delta| <= 2 for >= 99 % at 127. A configuration with a scale (dminor at idx 35, dminor79 at
 *           79): exact for >= 99 % at any idx below 127 (the snap takes the jitter back to the degree: measured 100 %), so
 *           the snap table and the key root are held exactly; -plant snap moves our root a semitone.
 *   rate    each CFG line carries Calc III's base advance dA (golden.py: neb_tables.json's rate_m): it must be
 *           neb_rate_q16(idx), so a rate table edited on one side only fails here first.
 *   len     the note length: neb_gate(idx_eff, k_i) against Calc III's gate position t remapped onto the owner's 4 ticks
 *           .. 4 beats (clamp(round(384 - 380 t), 4, 384)): Calc III's own (16 beats .. 4 ticks; golden.py checks it
 *           per event) is not the firmware's by owner decision 3, so the curve is compared, not the tick count. +-1 tick
 *           for >= 99 %.
 *   vel     xorshift32 here, Mersenne Twister in Calc III: the twinkle can never match value by value. What can:
 *           (a) every velocity of ours lies inside Calc III's twinkle envelope for that particle,
 *               [round(127 w 0.9) - 1, round(127 w 1.1) + 1] (clamped 1..127; the 1 is the catalog's v0 = round(254 w),
 *               which moves the centre by up to 1/4 and the edges' rounding with it): 100 %;
 *           (b) per particle, pooled over every configuration (velocity does not depend on it), the mean of our velocities
 *               on matched fires within +-2 of Calc III's mean on its fires, for each particle with >= 30 samples on both
 *               sides (>= 48 such particles); every mean in 1..84 (127 * 0.6 * 1.1 = 83.8).
 * The run prints each configuration's figures and a closing "floors ok: ..." line (the script pins it), or FAIL lines and
 * "floors FAILED" (exit 1).
 *
 * -plant X plants a known mismatch on our side, to show the oracle catches it (neb_agree_test.sh expects each to FAIL):
 *   fire   the speed index one step fast (idx + 1: 5.5 % faster);
 *   gate   the density hash on the next tick (tick + 1);
 *   pitch  the pitch span one semitone wide (12 octs instead of 12 octs - 1);
 *   len    the note length from the base rate only (k = 1.0 for every particle: the spread ignored);
 *   vel    every velocity 10 % loud;
 *   snap   the key root one semitone up (the snap table and the base move: dminor / dminor79 fail their pitch floors);
 *   shift  every fire and crossing of ours reported one tick late (within one tick still matches: the same-tick floor
 *          catches it).
 * -v lists the first unmatched crossings of each configuration. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nebula.h"

#define TICKS_MAX 16384
#define FMAX 200000

/* a fire or crossing: tick, particle, pitch and velocity (ours: -1 when NEB_POLY left it without an event; crossings: -1),
 * the partner + 1 */
typedef struct { int tick, i, pitch, vel; long m; } fire_t;

static fire_t *gf, *gx, *of, *ox;   /* the configuration's golden fires and crossings, ours: tick order */
static int *omap;                   /* ours by (tick, particle): index + 1 */
static double gw[NEB_MAX], gt[NEB_MAX];
static int plant;                   /* 0 none, 1 fire, 2 gate, 3 pitch, 4 len, 5 vel, 6 snap, 7 shift */
static int failed, verbose;

/* the velocity means, pooled over every configuration, by particle */
static double vs_us[NEB_MAX], vs_c3[NEB_MAX];
static long vn_us[NEB_MAX], vn_c3[NEB_MAX];
static long venv_n, venv_bad;
static long tot_g, tot_ge, tot_gm, tot_x, tot_xe, tot_xm, tot_xx, tot_hn, tot_hok;
static long tot_pn, tot_p0, tot_p1, tot_p2, tot_ln, tot_l1;

static int iround(double x) { return (int)floor(x + 0.5); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static double pct(long a, long b) { return b ? 100.0 * (double)a / (double)b : 100.0; }

static void floor_check(const char *cfg, const char *what, long num, long den, double floor_pct)
{
    if (pct(num, den) < floor_pct) {
        printf("FAIL %s: %s %.2f %% (%ld / %ld) below the floor %.1f %%\n", cfg, what, pct(num, den), num, den, floor_pct);
        failed = 1;
    }
}

/* run ours: the configuration's fires (with their events) into o; returns the count */
static long run_ours(neb_cfg_t *c, int n, int ticks, fire_t *o)
{
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t crossed[2], rng = 0x9E3779B9u;
    long no = 0;
    int tick, i;
    neb_reset(&s);
    for (tick = 0; tick < ticks; tick++) {
        /* the gate plant hashes the next tick: neb_tick is told tick + 1 (only the hash and the ages read it) */
        int nev = neb_tick(&s, c, (uint32_t)tick + (plant == 2), &rng, ev, crossed), e;
        if (plant == 7 && tick + 1 >= ticks)
            break;                              /* (the shift plant: the last tick's would land past the run) */
        for (i = 0; i < n; i++)
            if (crossed[i >> 5] & (1u << (i & 31))) {
                fire_t *f = &o[no];
                if (no >= FMAX) { printf("FAIL: over %d fires\n", FMAX); exit(1); }
                f->tick = tick + (plant == 7);
                f->i = i;
                f->pitch = f->vel = -1;
                f->m = 0;
                for (e = 0; e < nev; e++)
                    if (ev[e].i == i) {
                        f->pitch = ev[e].pitch;
                        f->vel = plant == 5 ? clampi(iround(ev[e].vel * 1.1), 1, 127) : ev[e].vel;
                    }
                no++;
            }
    }
    return no;
}

/* one-to-one matching of Calc III's g[0..ng) with ours o[0..no) (both tick order): the same tick, then a tick either side.
 * Sets the m fields; returns the matches, *exact the same-tick ones. */
static long match(fire_t *g, long ng, fire_t *o, long no, int ticks, long *exact)
{
    long a, m = 0;
    *exact = 0;
    memset(omap, 0, (size_t)ticks * NEB_MAX * sizeof *omap);
    for (a = 0; a < no; a++) {
        o[a].m = 0;
        omap[o[a].tick * NEB_MAX + o[a].i] = (int)(a + 1);
    }
    for (a = 0; a < ng; a++) {
        int k = omap[g[a].tick * NEB_MAX + g[a].i];
        g[a].m = 0;
        if (k) {
            g[a].m = k;
            o[k - 1].m = a + 1;
            ++*exact;
        }
    }
    for (a = 0; a < ng; a++) {
        int d;
        for (d = -1; d <= 1 && !g[a].m; d += 2) {
            int t = g[a].tick + d, k;
            if (t < 0 || t >= ticks) continue;
            k = omap[t * NEB_MAX + g[a].i];
            if (k && !o[k - 1].m) {
                g[a].m = k;
                o[k - 1].m = a + 1;
            }
        }
        if (g[a].m) m++;
    }
    return m;
}

static void run_cfg(const char *name, int n, int idx, int sig, int dens, int octs, int mask, int root, int ticks,
                    uint32_t dA, long ng, long nx)
{
    neb_params_t p;
    neb_cfg_t c, cx;
    long nof, nox, a, ge, gm, xe, xm, hn = 0, hok = 0, pn = 0, p0 = 0, p1 = 0, p2 = 0, ln = 0, l1 = 0, shown = 0;
    int hi = idx >= 127;

    memset(&p, 0, sizeof p);
    p.n = (uint8_t)n;
    p.rate = (uint8_t)(idx + (plant == 1));
    p.sigma_pct = (uint8_t)sig;
    p.dens = (uint8_t)dens;
    p.octs = (uint8_t)octs;
    p.oct = 4;
    p.root = (uint8_t)((root + (plant == 6)) % 12);
    p.trk = 0;
    p.scale_mask = (uint16_t)mask;      /* 0: no snap, as Calc III's 0 */
    p.drone_n = 0;
    p.vcap = 6;
    neb_cfg_build(&c, &p);
    if (dA != neb_rate_q16((unsigned)idx)) {   /* Calc III ran at the firmware's base rate */
        printf("FAIL %s: the golden's base advance %lu is not neb_rate_q16(%d) = %lu\n", name, (unsigned long)dA, idx,
               (unsigned long)neb_rate_q16((unsigned)idx));
        failed = 1;
        return;
    }
    if (c.idx_eff != p.rate || c.poly != NEB_POLY || c.ofs != 0) {   /* no speed cap in these configurations */
        printf("FAIL %s: setup idx_eff %d (want %d), poly %d, ofs %d\n", name, c.idx_eff, p.rate, c.poly, c.ofs);
        failed = 1;
        return;
    }
    if (plant == 3)
        c.span++;
    cx = c;
    cx.dens_thr = 65535u;               /* density 100 %: every crossing */

    nox = run_ours(&cx, n, ticks, ox);
    nof = run_ours(&c, n, ticks, of);

    /* the crossings */
    xm = match(gx, nx, ox, nox, ticks, &xe);
    if (verbose)
        for (a = 0; a < nx && shown < 12; a++)
            if (!gx[a].m) {
                printf("  %s: Calc III's crossing of particle %d at tick %d unmatched\n", name, gx[a].i, gx[a].tick);
                shown++;
            }
    /* the density gate where the crossing ticks agree: did both fire? (the fires' list by (tick, particle) via omap) */
    memset(omap, 0, (size_t)ticks * NEB_MAX * sizeof *omap);
    for (a = 0; a < nof; a++)
        omap[of[a].tick * NEB_MAX + of[a].i] = 1;
    {
        static char gfire[TICKS_MAX * NEB_MAX];
        memset(gfire, 0, (size_t)ticks * NEB_MAX);
        for (a = 0; a < ng; a++)
            gfire[gf[a].tick * NEB_MAX + gf[a].i] = 1;
        for (a = 0; a < nx; a++) {
            int at = gx[a].tick * NEB_MAX + gx[a].i;
            if (!gx[a].m || ox[gx[a].m - 1].tick != gx[a].tick)
                continue;
            hn++;
            if ((omap[at] != 0) == (gfire[at] != 0)) hok++;
        }
    }

    /* the fires: timing (pinned), then pitch, length and velocity on the matched ones */
    gm = match(gf, ng, of, nof, ticks, &ge);
    for (a = 0; a < ng; a++) {         /* Calc III's velocity means: every fire it made */
        vs_c3[gf[a].i] += gf[a].vel;
        vn_c3[gf[a].i]++;
    }
    for (a = 0; a < nof; a++) {
        const fire_t *f = &of[a], *g;
        int j = f->i, d, lq, lc;
        uint32_t k;
        if (f->vel < 0)
            continue;
        /* (a) the envelope: every event of ours, matched or not */
        venv_n++;
        if (f->vel < clampi(iround(127.0 * gw[j] * 0.9) - 1, 1, 127) || f->vel > clampi(iround(127.0 * gw[j] * 1.1) + 1, 1, 127)) {
            if (venv_bad < 5)
                printf("  %s tick %d particle %d: velocity %d outside Calc III's envelope (w %.4f)\n", name, f->tick, j, f->vel, gw[j]);
            venv_bad++;
        }
        if (!f->m)
            continue;
        g = &gf[f->m - 1];
        vs_us[j] += f->vel;
        vn_us[j]++;
        pn++;
        d = f->pitch - g->pitch;
        if (d == 0) p0++;
        if (d >= -1 && d <= 1) p1++;
        if (d >= -2 && d <= 2) p2++;
        /* the note length: ours against Calc III's t on the owner's curve */
        k = plant == 4 ? NEB_K : neb_k(&c, c.ofs + j);
        lq = neb_gate(c.idx_eff, k);
        lc = clampi(iround(384.0 - 380.0 * gt[j]), NEB_GATE_MIN, NEB_GATE_MAX);
        ln++;
        if (lq - lc >= -1 && lq - lc <= 1) l1++;
    }

    printf("%-10s n %2d idx %3d sigma %2d%% dens %3d%% octs %d mask %03x:\n"
           "    crossings %5ld: same tick %5ld (%.2f %%), within one %5ld (%.2f %%), ours unmatched %ld; gate agrees on %ld of %ld\n"
           "    fires     %5ld: same tick %5ld (%.2f %%), within one %5ld (%.2f %%), ours unmatched %ld\n"
           "    %ld matched events: pitch exact %.2f %%, |d|<=1 %.2f %%, |d|<=2 %.2f %%; length +-1 %.2f %%\n",
           name, n, idx, sig, dens, octs, mask, nx, xe, pct(xe, nx), xm, pct(xm, nx), nox - xm, hok, hn,
           ng, ge, pct(ge, ng), gm, pct(gm, ng), nof - gm, pn, pct(p0, pn), pct(p1, pn), pct(p2, pn), pct(l1, ln));
    floor_check(name, "crossings matched", xm, nx, hi ? 97.0 : 99.0);
    floor_check(name, "crossings on the same tick", xe, nx, 80.0);
    floor_check(name, "fires on the same tick", ge, ng, 80.0);
    floor_check(name, "crossings not extra", nx - (nox - xm) < 0 ? 0 : nx - (nox - xm), nx, hi ? 97.0 : 99.0);
    floor_check(name, "density gate", hok, hn, 100.0);
    if (hi)
        floor_check(name, "pitch |d|<=2", p2, pn, 99.0);
    else if (idx <= NEB_RATE_DEF || mask)
        floor_check(name, "pitch exact", p0, pn, 99.0);   /* (a scale: the snap takes the tick's jitter back to the degree) */
    else
        floor_check(name, "pitch |d|<=1", p1, pn, 99.0);
    floor_check(name, "length +-1", l1, ln, 99.0);
    tot_g += ng; tot_ge += ge; tot_gm += gm; tot_x += nx; tot_xe += xe; tot_xm += xm; tot_xx += nox - xm;
    tot_hn += hn; tot_hok += hok; tot_pn += pn; tot_p0 += p0; tot_p1 += p1; tot_p2 += p2; tot_ln += ln; tot_l1 += l1;
}

int main(int argc, char **argv)
{
    static char line[256];
    FILE *f;
    char name[32] = "";
    int n = 0, idx = 0, sig = 0, dens = 0, octs = 0, mask = 0, root = 0, ticks = 0, ncfg = 0, vp = 0, i;
    unsigned long dA = 0;
    long nf = 0, nx = 0;
    double dmax = 0.0, mlo = 1e9, mhi = 0.0;

    if (argc >= 2 && !strcmp(argv[1], "-v")) {
        verbose = 1;
        argv++;
        argc--;
    }
    if (argc == 4 && !strcmp(argv[1], "-plant")) {
        static const char *const P[] = {"fire", "gate", "pitch", "len", "vel", "snap", "shift"};
        for (i = 0; i < 7; i++)
            if (!strcmp(argv[2], P[i])) plant = i + 1;
        if (!plant) { fprintf(stderr, "unknown plant %s\n", argv[2]); return 2; }
        argv += 2;
        argc -= 2;
    }
    if (argc != 2) { fprintf(stderr, "usage: neb_agree [-v] [-plant fire|gate|pitch|len|vel|snap|shift] GOLDEN.txt\n"); return 2; }
    f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 2; }
    gf = malloc(FMAX * sizeof *gf);
    gx = malloc(FMAX * sizeof *gx);
    of = malloc(FMAX * sizeof *of);
    ox = malloc(FMAX * sizeof *ox);
    omap = malloc((size_t)TICKS_MAX * NEB_MAX * sizeof *omap);
    if (!gf || !gx || !of || !ox || !omap) return 3;
    if (plant) printf("PLANTED: %s\n", argv[0]);     /* (argv moved past "-plant": argv[0] is its name) */

    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'C') {
            if (sscanf(line, "CFG %31s %d %d %d %d %d %d %d %d %lu", name, &n, &idx, &sig, &dens, &octs, &mask, &root, &ticks,
                       &dA) != 10
                || n < 1 || n > NEB_MAX || ticks < 1 || ticks > TICKS_MAX || idx < 0 || idx >= NEB_RATE_N) {
                fprintf(stderr, "bad CFG line: %s", line);
                return 2;
            }
            nf = nx = 0;
        } else if (line[0] == 'P') {
            double w, r, t;
            if (sscanf(line, "P %d %lf %lf %lf", &i, &w, &r, &t) != 4 || i < 0 || i >= n) { fprintf(stderr, "bad P: %s", line); return 2; }
            gw[i] = w;
            gt[i] = t;
        } else if (line[0] == 'F' || line[0] == 'X') {
            int isf = line[0] == 'F';
            fire_t *l = isf ? gf : gx;
            long *cnt = isf ? &nf : &nx;
            fire_t *e = &l[*cnt];
            if (*cnt >= FMAX) { fprintf(stderr, "too many records\n"); return 2; }
            e->pitch = e->vel = -1;
            if ((isf ? sscanf(line, "F %d %d %d %d", &e->tick, &e->i, &e->pitch, &e->vel) != 4
                     : sscanf(line, "X %d %d", &e->tick, &e->i) != 2)
                || e->i < 0 || e->i >= n || e->tick < 0 || e->tick >= ticks || (*cnt && e->tick < l[*cnt - 1].tick)) {
                fprintf(stderr, "bad record: %s", line);
                return 2;
            }
            ++*cnt;
        } else if (line[0] == 'E') {
            long cf, cx;
            if (sscanf(line, "END %ld %ld", &cf, &cx) != 2 || cf != nf || cx != nx) {
                fprintf(stderr, "END counts %s (have %ld %ld)\n", line, nf, nx);
                return 2;
            }
            run_cfg(name, n, idx, sig, dens, octs, mask, root, ticks, (uint32_t)dA, nf, nx);
            ncfg++;
        }
    }
    fclose(f);
    if (ncfg != 8) {
        printf("FAIL: %d configurations in the golden file (want 8)\n", ncfg);
        failed = 1;
    }

    /* velocity (a): the envelope */
    printf("velocity envelope: %ld events, %ld outside Calc III's twinkle range\n", venv_n, venv_bad);
    if (venv_bad) {
        printf("FAIL velocity: %ld of %ld events outside the envelope\n", venv_bad, venv_n);
        failed = 1;
    }
    /* velocity (b): per-particle means, pooled */
    for (i = 0; i < NEB_MAX; i++) {
        double mu, mc;
        if (vn_us[i] < 30 || vn_c3[i] < 30)
            continue;
        mu = vs_us[i] / (double)vn_us[i];
        mc = vs_c3[i] / (double)vn_c3[i];
        vp++;
        if (fabs(mu - mc) > dmax) dmax = fabs(mu - mc);
        if (mu < mlo) mlo = mu;
        if (mu > mhi) mhi = mu;
        if (fabs(mu - mc) > 2.0 || mu < 1.0 || mu > 84.0 || mc < 1.0 || mc > 84.0) {
            printf("FAIL velocity: particle %d mean %.2f (%ld) against Calc III's %.2f (%ld)\n", i, mu, vn_us[i], mc, vn_c3[i]);
            failed = 1;
        }
    }
    printf("velocity means: %d particles with >= 30 samples, largest |difference| %.2f, ours %.1f .. %.1f\n", vp, dmax, mlo, mhi);
    if (vp < 48) {
        printf("FAIL velocity: only %d particles with >= 30 samples (want >= 48)\n", vp);
        failed = 1;
    }

    printf("total: crossings %ld, same tick %ld (%.2f %%), within one %ld (%.3f %%), ours unmatched %ld; gate %ld / %ld\n"
           "       fires %ld, same tick %ld (%.2f %%), within one %ld (%.3f %%)\n"
           "       %ld matched events: pitch exact %ld (%.2f %%), |d|<=1 %ld, |d|<=2 %ld; length +-1 %ld\n",
           tot_x, tot_xe, pct(tot_xe, tot_x), tot_xm, pct(tot_xm, tot_x), tot_xx, tot_hok, tot_hn,
           tot_g, tot_ge, pct(tot_ge, tot_g), tot_gm, pct(tot_gm, tot_g),
           tot_pn, tot_p0, pct(tot_p0, tot_pn), tot_p1, tot_p2, tot_l1);
    if (failed) {
        printf("floors FAILED\n");
        return 1;
    }
    printf("floors ok: crossings %ld, same tick %ld, within one %ld, extra %ld, gate %ld/%ld; fires %ld, same tick %ld, "
           "within one %ld; events %ld, pitch exact %ld, within one %ld, length %ld; velocity envelope %ld, means %d\n",
           tot_x, tot_xe, tot_xm, tot_xx, tot_hok, tot_hn, tot_g, tot_ge, tot_gm, tot_pn, tot_p0, tot_p1, tot_l1, venv_n, vp);
    return 0;
}
