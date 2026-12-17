/* SPDX-License-Identifier: GPL-3.0-only */
/* euclid_bake (melodic, OVERLAY) against the G7 bake over Calc III's rhythms and logic, transcribed in gen_bake_oracle.py
 * (a cases file). Checked exactly: the notes of every step (the step's own notes first, unchanged and in order, then the
 * pulses of other pitches in generator order, at most 4), the velocity (a step with notes: the louder of its own and the
 * pulses of its pitches; a pure Euclid step: the loudest pulse) and the cell rules (pure Euclid step, untouched step, a
 * step with notes keeps its fields; a pure step is fresh with the TONALITY trick "ignore progression"). Two documented deviations are tallied and not failed: one velocity per step (a pulse
 * of another pitch, or two pitches of different velocities: vel), more than four notes on a step (dropped). The pulses
 * merged into a step's note of their pitch are counted, for coverage.
 * Usage: euclid_bake_oracle CASES.txt NCASES */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "euclid.h"

int main(int argc, char **argv)
{
    static char line[8192];
    static char exp_line[NSTEP][512];
    static step_t st[NSTEP];
    static int bn[NSTEP][SN];
    FILE *f;
    long cases = 0, steps = 0, bad_steps = 0, fields_bad = 0, want_cases;
    long t_merged = 0, t_vel = 0, t_drop = 0;

    if (argc < 3 || !(f = fopen(argv[1], "r"))) {
        fprintf(stderr, "usage: %s cases.txt ncases\n", argv[0]);
        return 2;
    }
    want_cases = atol(argv[2]);
    while (fgets(line, sizeof line, f)) {
        gen_eu_t c;
        int logic, i, s, off, v[6], nb[NSTEP];
        char *q = line + 2;

        if (line[0] != 'K')
            return 3;
        memset(&c, 0, sizeof c);
        if (sscanf(q, "%d%n", &logic, &off) != 1)
            return 3;
        q += off;
        c.logic = (uint8_t)logic;
        for (i = 0; i < GEN_NEU; i++) {
            if (sscanf(q, "%d %d %d %d %d %d%n", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &off) != 6)
                return 3;
            q += off;
            c.g[i].en = (uint8_t)v[0];
            c.g[i].pulses = (uint8_t)v[1];
            c.g[i].steps = (uint8_t)v[2];
            c.g[i].rot = (int8_t)v[3];
            c.g[i].note = (uint8_t)v[4];
            c.g[i].vel = (uint8_t)v[5];
        }
        for (s = 0; s < NSTEP; s++) {                   /* the step as it was, and what the G7 bake made of it */
            int n, k;
            char *p;
            if (!fgets(line, sizeof line, f))
                return 3;
            p = line + 2;
            if (sscanf(p, "%d%n", &n, &off) != 1 || n > SN)
                return 3;
            p += off;
            nb[s] = n;
            memset(&st[s], 0, sizeof st[s]);
            st[s].vel = 100;
            for (k = 0; k < n; k++) {
                int note;
                if (sscanf(p, "%d%n", &note, &off) != 1)
                    return 3;
                p += off;
                st[s].note[k] = (uint8_t)note;
                bn[s][k] = note;
            }
            if (n) {
                st[s].vel = 77;
                st[s].len = 7;
                st[s].nudge = 2;
                st[s].comp = 3;
                st[s].cval = 1;
                st[s].cond = 5;
            }
            if (!fgets(exp_line[s], sizeof exp_line[s], f))
                return 3;
        }
        euclid_bake(st, 0, NSTEP, &c, 0, 0, 0);
        cases++;
        for (s = 0; s < NSTEP; s++) {
            int k, npy, py_p[8], py_v[8], want[8], nw = 0, got[SN], ng = 0, drop = 0, off2, bad = 0, vwant = 0, vdiff = 0;
            char *p = exp_line[s] + 2;
            if (sscanf(p, "%d%n", &npy, &off2) != 1 || npy > 8 || npy < nb[s])
                return 3;
            p += off2;
            for (k = 0; k < npy; k++) {
                if (sscanf(p, "%d:%d%n", &py_p[k], &py_v[k], &off2) != 2)
                    return 3;
                p += off2;
            }
            steps++;
            for (k = 0; k < nb[s]; k++) {                /* the step's own slots come first, their pitches unchanged */
                if (py_p[k] != bn[s][k])
                    return 4;                            /* (the oracle broke its own rule) */
                want[nw++] = py_p[k];
                if (py_v[k] > 77)
                    t_merged++;
                if (py_v[k] > vwant)
                    vwant = py_v[k];
            }
            for (k = 0; k < nb[s]; k++)
                vdiff |= py_v[k] != vwant;
            for (k = nb[s]; k < npy; k++) {              /* then the pulses of other pitches, in generator order */
                if (nw < SN)
                    want[nw++] = py_p[k];
                else
                    drop = 1;
                if (!nb[s] && py_v[k] > vwant)
                    vwant = py_v[k];
            }
            for (k = nb[s]; k < npy; k++)
                vdiff |= py_v[k] != vwant;
            for (k = 0; k < SN; k++)
                if (st[s].note[k])
                    got[ng++] = st[s].note[k];
            if (vdiff)
                t_vel++;
            if (drop)
                t_drop++;
            if (ng != nw)
                bad = 1;
            for (k = 0; k < ng && k < nw && !bad; k++)
                if (got[k] != want[k])
                    bad = 1;
            if (nb[s] == 0) {
                if (npy == 0) {                          /* untouched */
                    if (ng || st[s].vel != 100 || st[s].len || st[s].comp || st[s].cond || st[s].nudge)
                        bad = 1;
                } else {                                 /* a pure Euclid step: fresh, the loudest pulse */
                    if (st[s].vel != vwant || st[s].len != 0)
                        bad = 1;
                    if (st[s].comp != SC_TONALITY || st[s].cval != 0 || st[s].comp2 || st[s].cond || st[s].nudge) {   /* (TONALITY "ignore progression": pulses sit out the brain) */
                        bad = 1;
                        fields_bad++;
                    }
                }
            } else {                                     /* the step's notes: its fields, the louder of its pitches */
                if (st[s].vel != vwant)
                    bad = 1;
                if (st[s].len != 7 || st[s].comp != 3 || st[s].cond != 5 || st[s].nudge != 2 || st[s].cval != 1) {
                    bad = 1;
                    fields_bad++;
                }
            }
            if (bad) {
                if (++bad_steps <= 5)
                    printf("BAD case %ld step %d got %d %d %d %d vel %d (oracle: %s)\n", cases, s, st[s].note[0], st[s].note[1],
                           st[s].note[2], st[s].note[3], st[s].vel, exp_line[s]);
            }
        }
    }
    fclose(f);
    printf("cases %ld steps %ld ok %ld bad %ld | deviations (tallied, not failures): vel-collapse %ld, dropped>4 %ld | "
           "louder pulses merged into a step note %ld | cell-field mismatches %ld\n",
           cases, steps, steps - bad_steps, bad_steps, t_vel, t_drop, t_merged, fields_bad);
    return (bad_steps || cases != want_cases) ? 1 : 0;
}
