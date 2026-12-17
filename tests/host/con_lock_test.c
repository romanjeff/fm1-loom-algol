/* SPDX-License-Identifier: GPL-3.0-only */
/* Holds app/seq/constellation.c bit-exact to the verified prototype: reads tests/fixtures/con_lock.txt (made by
 * con_lock_gen.c from the prototype), reruns every configuration and compares the event count, the digest and the
 * first events. Host only. */
#include <stdio.h>
#include <string.h>
#include "con_lock.h"

int main(int argc, char **argv)
{
    static lock_cfg_t L;
    static lock_res_t got;
    char line[512];
    FILE *f;
    int want = -1, ncfg = 0, bad = 0, ne = 0, nk = 0;

    if (argc < 2 || !(f = fopen(argv[1], "r"))) {
        printf("con_lock: cannot read the fixture %s\n", argc > 1 ? argv[1] : "(none)");
        return 2;
    }
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') {
            sscanf(line, "# con_lock v1 configs=%d", &want);
        } else if (line[0] == 'C') {
            unsigned t[3], dens, ent, spread, vel, poly, gate;
            int r[3], i;
            memset(&L, 0, sizeof L);
            nk = 0;
            if (sscanf(line, "C %63s %d %d %d %d %d %u %u %u %u %u %u %u %u %u %d %ld %ld %d %d %d %d %d %d %d %d %d %d %d %d",
                       L.name, &L.catalog, &L.nstars, &r[0], &r[1], &r[2], &t[0], &t[1], &t[2], &dens, &ent, &spread, &vel,
                       &poly, &gate, &L.oct, &L.t0, &L.ticks, &L.snap[0], &L.snap[1], &L.snap[2], &L.snap[3], &L.snap[4],
                       &L.snap[5], &L.snap[6], &L.snap[7], &L.snap[8], &L.snap[9], &L.snap[10], &L.snap[11]) != 30) {
                printf("con_lock: bad C line: %s", line);
                return 2;
            }
            for (i = 0; i < 3; i++) {
                L.rate[i] = r[i];
                L.tilt[i] = t[i];
            }
            L.dens_thr = dens;
            L.entropy_q15 = ent;
            L.spread = spread;
            L.vel = vel;
            L.poly = poly;
            L.gate_ticks = gate;
        } else if (line[0] == 'K' && nk < CON_MAX_STARS) {
            int x, y, z;
            unsigned w;
            if (sscanf(line, "K %d %d %d %u", &x, &y, &z, &w) != 4)
                return 2;
            L.custom[nk].x = (int16_t)x;
            L.custom[nk].y = (int16_t)y;
            L.custom[nk].z = (int16_t)z;
            L.custom[nk].w = (uint16_t)w;
            nk++;
        } else if (line[0] == 'R') {
            long nev;
            unsigned dig;
            int nf;
            if (sscanf(line, "R %ld %x %d", &nev, &dig, &nf) != 3)
                return 2;
            lock_run(&L, &got);
            ncfg++;
            ne = 0;
            if (got.nev != nev || got.digest != dig || got.nfirst != nf) {
                printf("MISMATCH %s: events %ld/%ld digest %08x/%08x first %d/%d\n", L.name, got.nev, nev,
                       (unsigned)got.digest, dig, got.nfirst, nf);
                bad++;
            }
        } else if (line[0] == 'E') {
            long tick;
            unsigned star, pitch, vel;
            if (sscanf(line, "E %ld %u %u %u", &tick, &star, &pitch, &vel) != 4)
                return 2;
            if (ne >= got.nfirst || got.first[ne].tick != tick || got.first[ne].star != star ||
                got.first[ne].pitch != pitch || got.first[ne].vel != vel) {
                printf("MISMATCH %s: event %d is not (%ld %u %u %u)\n", L.name, ne, tick, star, pitch, vel);
                bad++;
            }
            ne++;
        }
    }
    fclose(f);
    printf("con_lock: %d configs, %d mismatches\n", ncfg, bad);
    return bad != 0 || ncfg != want || ncfg < 130;
}
