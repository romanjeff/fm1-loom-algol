/* SPDX-License-Identifier: GPL-3.0-only */
/* Writes tests/fixtures/con_lock.txt from the VERIFIED PROTOTYPE (its constellation.c and con_tables.c, not the
 * firmware copy): for each golden configuration its integer configuration, an FNV-1a digest of every event and the first
 * 40 events. con_lock_test.c then holds app/seq bit-exact to the prototype.
 *   P=../seq-port/constellation
 *   cc -std=c99 -O2 -Wall -Wextra -I$P -Itests/host -o /tmp/con_lock_gen tests/host/con_lock_gen.c $P/constellation.c $P/con_tables.c -lm
 *   /tmp/con_lock_gen $P/golden/<every .txt file there> > tests/fixtures/con_lock.txt */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "con_lock.h"

typedef struct {
    double rate[3], tilt[3], entropy;
    int dens, gate, mask, root, nstar_lines;
} gold_t;

static uint32_t phase_from_rad(double rad)
{
    double t = rad / (2.0 * M_PI);
    t -= floor(t);
    return (uint32_t)(long long)llround(t * 4294967296.0);
}

static int32_t delta_from_rate(double rad_per_beat)
{
    return (int32_t)llround(rad_per_beat / (2.0 * M_PI) / 96.0 * 4294967296.0);
}

static int read_golden(const char *path, lock_cfg_t *L, gold_t *G)
{
    static char line[1 << 16];
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    memset(L, 0, sizeof *L);
    memset(G, 0, sizeof *G);
    L->catalog = -1;
    G->dens = 100;
    G->gate = 50;
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "CFG ", 4)) {
            char *tok;
            for (tok = strtok(line + 4, " \n"); tok; tok = strtok(NULL, " \n")) {
                char *eq = strchr(tok, '=');
                const char *v;
                if (!eq)
                    continue;
                *eq = 0;
                v = eq + 1;
                if (!strcmp(tok, "name")) snprintf(L->name, sizeof L->name, "%s", v);
                else if (!strcmp(tok, "catalog")) L->catalog = atoi(v);
                else if (!strcmp(tok, "nstars")) L->nstars = atoi(v);
                else if (!strcmp(tok, "rx")) G->rate[0] = atof(v);
                else if (!strcmp(tok, "ry")) G->rate[1] = atof(v);
                else if (!strcmp(tok, "rz")) G->rate[2] = atof(v);
                else if (!strcmp(tok, "tx")) G->tilt[0] = atof(v);
                else if (!strcmp(tok, "ty")) G->tilt[1] = atof(v);
                else if (!strcmp(tok, "tz")) G->tilt[2] = atof(v);
                else if (!strcmp(tok, "dens")) G->dens = atoi(v);
                else if (!strcmp(tok, "spread")) L->spread = (unsigned)atoi(v);
                else if (!strcmp(tok, "vel")) L->vel = (unsigned)atoi(v);
                else if (!strcmp(tok, "gate")) G->gate = atoi(v);
                else if (!strcmp(tok, "mask")) G->mask = atoi(v);
                else if (!strcmp(tok, "root")) G->root = atoi(v);
                else if (!strcmp(tok, "oct")) L->oct = atoi(v);
                else if (!strcmp(tok, "poly")) L->poly = (unsigned)atoi(v);
                else if (!strcmp(tok, "ticks")) L->ticks = atol(v);
                else if (!strcmp(tok, "entropy")) G->entropy = atof(v);
                else if (!strcmp(tok, "t0")) L->t0 = atol(v);
            }
        } else if (!strncmp(line, "STAR ", 5) && G->nstar_lines < CON_MAX_STARS) {
            double x, y, z, w;
            con_star_t *c = &L->custom[G->nstar_lines++];
            sscanf(line + 5, "%lf %lf %lf %lf", &x, &y, &z, &w);
            c->x = (int16_t)fmax(-32768, fmin(32767, llround(x * 32768.0)));
            c->y = (int16_t)fmax(-32768, fmin(32767, llround(y * 32768.0)));
            c->z = (int16_t)fmax(-32768, fmin(32767, llround(z * 32768.0)));
            c->w = (uint16_t)fmax(0, fmin(32768, llround(w * 32768.0)));
        }
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    static lock_cfg_t L;
    static lock_res_t R;
    gold_t G;
    int a, i;

    printf("# con_lock v1 configs=%d\n", argc - 1);
    for (a = 1; a < argc; a++) {
        int8_t s8[12];
        if (read_golden(argv[a], &L, &G)) {
            fprintf(stderr, "cannot read %s\n", argv[a]);
            return 1;
        }
        if (L.catalog >= 0) {
            int n = con_cat_start[L.catalog + 1] - con_cat_start[L.catalog];
            if (n != L.nstars) {
                fprintf(stderr, "%s: star count %d vs %d\n", L.name, n, L.nstars);
                return 1;
            }
        } else if (G.nstar_lines != L.nstars) {
            fprintf(stderr, "%s: %d STAR lines for nstars=%d\n", L.name, G.nstar_lines, L.nstars);
            return 1;
        }
        for (i = 0; i < 3; i++) {
            L.rate[i] = delta_from_rate(G.rate[i]);
            L.tilt[i] = phase_from_rad(G.tilt[i]);
        }
        L.dens_thr = con_dens_thr(G.dens);
        L.entropy_q15 = (unsigned)llround(G.entropy * 32768.0);
        L.gate_ticks = con_gate_ticks(G.gate);
        con_build_snap((uint16_t)G.mask, G.root, s8);
        for (i = 0; i < 12; i++)
            L.snap[i] = s8[i];
        lock_run(&L, &R);
        printf("C %s %d %d %d %d %d %u %u %u %u %u %u %u %u %u %d %ld %ld", L.name, L.catalog, L.nstars, (int)L.rate[0],
               (int)L.rate[1], (int)L.rate[2], (unsigned)L.tilt[0], (unsigned)L.tilt[1], (unsigned)L.tilt[2], L.dens_thr,
               L.entropy_q15, L.spread, L.vel, L.poly, L.gate_ticks, L.oct, L.t0, L.ticks);
        for (i = 0; i < 12; i++)
            printf(" %d", L.snap[i]);
        printf("\n");
        if (L.catalog < 0)
            for (i = 0; i < L.nstars; i++)
                printf("K %d %d %d %u\n", L.custom[i].x, L.custom[i].y, L.custom[i].z, (unsigned)L.custom[i].w);
        printf("R %ld %08x %d\n", R.nev, (unsigned)R.digest, R.nfirst);
        for (i = 0; i < R.nfirst; i++)
            printf("E %ld %u %u %u\n", R.first[i].tick, R.first[i].star, R.first[i].pitch, R.first[i].vel);
    }
    return 0;
}
