/* SPDX-License-Identifier: GPL-3.0-only */
/* Host tests of the Nebula engine (app/seq/nebula.c, neb_tables.c). The engine has no float or 64-bit math; this test
 * uses both (and libm) for its references. neb_ref.h is written by neb_test.sh from tools/nebula/neb_tables.json
 * (Calc III's own values: the float zn of each row, the chord shapes). Built with -DCON_COUNT (the op counters). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "constellation.h"
#include "nebula.h"
#include "neb_ref.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void params(neb_params_t *p, int n, int rate, int sig, int dens)
{
    memset(p, 0, sizeof *p);
    p->n = (uint8_t)n;
    p->rate = (uint8_t)rate;
    p->sigma_pct = (uint8_t)sig;
    p->dens = (uint8_t)dens;
    p->octs = 1;
    p->oct = 4;
    p->vcap = 6;
}

static int popc(uint32_t x) { int c = 0; while (x) { c += (int)(x & 1u); x >>= 1; } return c; }

static double rate_ref(int idx) { return 205069.6 * pow(2.0, idx / 13.0); }

static void t_rate_table(void)
{
    int idx, chk[3] = {0, 35, 127}, j;
    for (j = 0; j < 3; j++) {
        double e = rate_ref(chk[j]), v = neb_rate_q16((unsigned)chk[j]);
        CHECK(fabs(v - e) <= e * 1e-4, "idx %d: %.0f vs %.1f", chk[j], v, e);
    }
    for (j = 0; j < 13; j++)
        CHECK(neb_rate_m[j] == (uint32_t)llround(rate_ref(j)) && neb_rate_m[j] == REF_RATE_M[j], "rate_m[%d] %u", j, neb_rate_m[j]);
    for (idx = 1; idx < NEB_RATE_N; idx++)
        CHECK(neb_rate_q16((unsigned)idx) > neb_rate_q16((unsigned)idx - 1u), "not monotonic at %d", idx);
    /* the u32 phase assumption: k * step < 2^31 at idx 127, sigma 0.5 (the largest k) */
    {
        uint64_t kmax = 0;
        neb_cfg_t c;
        neb_params_t p;
        params(&p, 64, 127, 50, 100);
        neb_cfg_build(&c, &p);
        for (j = 0; j < NEB_MAX; j++)
            if (neb_k(&c, j) > kmax) kmax = neb_k(&c, j);
        CHECK(kmax * ((neb_rate_q16(127) >> 16) + 1u) < (1ull << 31), "k * step overflows: k %llu", (unsigned long long)kmax);
    }
}

/* the engine's phase of particle 0 is (phi << 16) + k * A; with k = K that is (phi + A) << 16: track it in 64-bit */
static void t_cross_once_per_turn(void)
{
    int dens;
    for (dens = 100; dens >= 75; dens -= 25) {
        neb_params_t p;
        neb_cfg_t c;
        neb_state_t s;
        neb_event_t ev[NEB_POLY];
        uint32_t cr[2], rng = 1, tick;
        uint64_t acc = 0;            /* A:af, Q16 */
        int turns = 0, fires = 0, bad = 0;
        params(&p, 1, 60, 0, dens);
        neb_cfg_build(&c, &p);
        CHECK(c.idx_eff == 60 && neb_k(&c, 0) == NEB_K, "cfg: idx_eff %u k %u", c.idx_eff, neb_k(&c, 0));
        neb_reset(&s);
        for (tick = 0; turns < 20; tick++) {
            uint32_t before = (uint32_t)(neb_cat[0].phi << 16) + ((uint32_t)(acc >> 16) << 16) - 0xC0000000u, after;
            int n, cross;
            acc += c.dA;
            after = (uint32_t)(neb_cat[0].phi << 16) + ((uint32_t)(acc >> 16) << 16) - 0xC0000000u;
            cross = after < before;    /* passed 0xC0000000 (wrapped through 0 relative to it) */
            n = neb_tick(&s, &c, tick, &rng, ev, cr);
            turns += cross;
            if (dens == 100) {
                if (n != cross || (cr[0] & 1u) != (uint32_t)cross) bad++;
            } else {
                int pass = cross && ((0u * 2654435761u ^ tick * 2246822519u) & 0xFFFFu) / 65535.0 <= 0.75;
                if (n != pass || (cr[0] & 1u) != (uint32_t)pass) bad++;
            }
            fires += n;
        }
        CHECK(bad == 0, "dens %d: %d ticks disagree with the crossing", dens, bad);
        if (dens == 100)
            CHECK(fires == 20, "dens 100: %d fires in 20 turns", fires);
        printf("cross: dens %d, %u ticks, 20 turns, %d fires\n", dens, tick, fires);
    }
}

static void t_density_hash(void)
{
    uint16_t thr = con_dens_thr(75);
    int j, bad = 0, pass = 0;
    uint32_t x = 12345;
    for (j = 0; j < 10000; j++) {
        unsigned i;
        uint32_t tick;
        int calc3;
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        i = x % 64u;
        tick = x * 2654435761u;
        calc3 = ((((uint64_t)i * 2654435761ull ^ (uint64_t)tick * 2246822519ull) & 0xFFFFull) / 65535.0 > 0.75) ? 0 : 1;
        if (neb_hash_pass(i, tick, thr) != calc3) bad++;
        pass += calc3;
    }
    CHECK(bad == 0, "%d of 10000 gates disagree", bad);
    printf("density: 10000 pairs, %d pass at 75 %%\n", pass);
}

static void t_gate_curve(void)
{
    unsigned idx;
    int worst = 0;
    uint32_t x;
    CHECK(neb_gate(0, NEB_K) == 384, "idx 0: %u", neb_gate(0, NEB_K));
    CHECK(neb_gate(127, NEB_K) == 4, "idx 127: %u", neb_gate(127, NEB_K));
    CHECK(abs((int)neb_gate(35, NEB_K) - 279) <= 1, "idx 35: %u", neb_gate(35, NEB_K));
    for (idx = 0; idx < 128; idx++) {
        uint32_t ks[5] = {NEB_K / 2, NEB_K * 3 / 4, NEB_K, NEB_K * 3 / 2, NEB_K * 3};
        int j;
        for (j = 0; j < 5; j++) {
            double t = (idx * 256.0 / 13.0 + 256.0 * log2(ks[j] / 65536.0)) / 2499.0;
            int e, d;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            e = (int)lround(384 - 380 * t);
            d = abs((int)neb_gate(idx, ks[j]) - e);
            if (d > worst) worst = d;
        }
    }
    CHECK(worst <= 1, "gate off the log curve by %d", worst);
    for (x = 1; x < 400000u; x += 1 + x / 64) {
        int e = (int)floor(256.0 * log2((double)x)), v = neb_log2_q8(x);
        CHECK(v == e || v == e - 1, "log2_q8(%u) = %d, want %d", x, v, e);
        if (v != e && v != e - 1) break;
    }
    CHECK(neb_log2_q8(1) == 0 && neb_log2_q8(65536) == 4096 && neb_log2_q8(0xFFFFFFFFu) <= 8192, "log2 ends");
}

/* run until every particle < n has fired, record its pitches */
static int run_pitches(neb_cfg_t *c, int got[NEB_MAX], int *mixed)
{
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 7, tick;
    int left = c->n, j;
    for (j = 0; j < NEB_MAX; j++) got[j] = -1;
    *mixed = 0;
    neb_reset(&s);
    for (tick = 0; left && tick < 2000000u; tick++) {
        int n = neb_tick(&s, c, tick, &rng, ev, cr);
        for (j = 0; j < n; j++) {
            int i = ev[j].i;
            if (got[i] < 0) { got[i] = ev[j].pitch; left--; }
            else if (got[i] != ev[j].pitch) (*mixed)++;
        }
    }
    return left;
}

static void t_pitch_fixed(void)
{
    static const int octs[2] = {1, 3};
    int o, i, bo;
    for (bo = 0; bo < 2; bo++)   /* the shown octave 4, and -1: base -12, the notes pile at 0 as in Stars (base_oct -1) */
    for (o = 0; o < 2; o++) {
        int sc, oct = bo ? -1 : 4, zeros = 0;
        for (sc = 0; sc < 2; sc++) {
            neb_params_t p;
            neb_cfg_t c;
            int got[NEB_MAX], mixed, left;
            int8_t snap[12];
            params(&p, 16, 100, 0, 100);
            p.octs = (uint8_t)octs[o];
            p.oct = (int8_t)oct;
            if (sc) { p.scale_mask = 0x5AD; p.root = 0; }   /* natural minor: 0 2 3 5 7 8 10 */
            neb_cfg_build(&c, &p);
            con_build_snap(p.scale_mask, 0, snap);
            left = run_pitches(&c, got, &mixed);
            CHECK(left == 0 && mixed == 0, "oct %d octs %d scale %d: %d never fired, %d mixed", oct, octs[o], sc, left, mixed);
            {
                con_params_t cp;
                con_cfg_t cc;
                con_params_default(&cp);
                cp.oct = (int8_t)oct;
                con_cfg_build(&cc, &cp);
                CHECK(c.base == cc.base_oct * 12, "oct %d: base %d, Stars %d", oct, c.base, cc.base_oct * 12);
            }
            for (i = 0; i < 16; i++) {
                int span = 12 * octs[o] - 1;
                int raw = 12 * oct + (int)nearbyint((REF_ZN[i] + 1.0) / 2.0 * span);   /* Calc III: round half to even */
                raw = raw < 0 ? 0 : raw > 127 ? 127 : raw;
                raw += snap[raw % 12];
                raw = raw < 0 ? 0 : raw > 127 ? 127 : raw;
                zeros += got[i] == 0;
                CHECK(got[i] == raw, "oct %d octs %d scale %d row %d: pitch %d, Calc III %d (zn %.6f)", oct, octs[o], sc, i, got[i], raw, REF_ZN[i]);
                if (sc) CHECK((0x5AD >> (got[i] % 12)) & 1, "row %d: %d not in the scale", i, got[i]);
            }
        }
        if (oct == -1 && octs[o] == 1)
            CHECK(zeros == 32, "oct -1, 1 octave: %d of 32 notes at 0 (Stars: all)", zeros);
    }
    {   /* minor: the half-way pitch classes snap down */
        int8_t snap[12];
        con_build_snap(0x5AD, 0, snap);
        CHECK(snap[1] == -1 && snap[4] == -1 && snap[6] == -1 && snap[9] == -1 && snap[11] == -1, "minor ties not down");
    }
    CHECK(neb_base(4) == 48 && neb_base(-1) == -12 && neb_base(9) == 108 && neb_base(12) == 108 && neb_base(-5) == -12, "neb_base");
    {
        neb_params_t p;
        neb_cfg_t c;
        params(&p, 16, 35, 50, 75);
        p.oct = -1;
        neb_cfg_build(&c, &p);
        CHECK(c.base == -12, "oct -1: base %d", c.base);
        p.oct = 9; p.octs = 8;
        neb_cfg_build(&c, &p);
        CHECK(c.base == 108 && c.span == 95, "oct 9: base %d span %u", c.base, c.span);
    }
}

static void t_velocity_bounds(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 99, tick;
    int fires = 0, lo = 999, hi = 0, bad = 0, j;
    params(&p, 64, 127, 50, 100);
    neb_cfg_build(&c, &p);
    neb_reset(&s);
    for (tick = 0; fires < 10000; tick++) {
        int n = neb_tick(&s, &c, tick, &rng, ev, cr);
        for (j = 0; j < n; j++) {
            int v = ev[j].vel, v0 = neb_cat[ev[j].i].v0;
            double mn = v0 / 2.0 * 0.9, mx = v0 / 2.0 * 1.1;
            if (v < 1 || v > 84) bad++;
            if (v > 1 && (v > (int)ceil(mx) || v < (int)floor(mn))) bad++;   /* (v0 0 or 1 clamps to 1) */
            if (v < lo) lo = v;
            if (v > hi) hi = v;
            fires++;
        }
    }
    CHECK(bad == 0, "%d velocities out of bounds", bad);
    CHECK(rng != 99, "twinkle never drew");
    printf("velocity: %d fires, %d..%d\n", fires, lo, hi);
}

static void t_clipped_silent(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 1, tick;
    int row = -1, j, fired = 0;
    params(&p, 64, 120, 50, 100);
    neb_cfg_build(&c, &p);
    for (j = 0; j < NEB_MAX; j++)
        if (neb_k(&c, j) == 0) row = j;
    CHECK(row >= 0, "no row with k = 0 at sigma 0.5");
    if (row < 0) return;
    neb_reset(&s);
    for (tick = 0; tick < 100000u; tick++) {
        int n = neb_tick(&s, &c, tick, &rng, ev, cr);
        if ((cr[row >> 5] >> (row & 31)) & 1u) fired++;
        for (j = 0; j < n; j++) if (ev[j].i == row) fired++;
    }
    CHECK(fired == 0, "row %d (k = 0) fired %d times", row, fired);
    printf("clipped: row %d silent over 100000 ticks\n", row);
}

static void t_spread_live(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 1, tick;
    int cnt[NEB_MAX] = {0}, j, mn = 1 << 30, mx = 0, after = 0;
    double expect = 0;
    params(&p, 64, 80, 0, 100);
    neb_cfg_build(&c, &p);
    neb_reset(&s);
    for (tick = 0; tick < 200000u; tick++) {
        neb_tick(&s, &c, tick, &rng, ev, cr);
        for (j = 0; j < NEB_MAX; j++) cnt[j] += (int)((cr[j >> 5] >> (j & 31)) & 1u);
    }
    for (j = 0; j < NEB_MAX; j++) { if (cnt[j] < mn) mn = cnt[j]; if (cnt[j] > mx) mx = cnt[j]; }
    CHECK(mx - mn <= 1 && mn > 0, "sigma 0: fires per particle %d..%d", mn, mx);
    /* sigma 0 -> 0.5 mid-run: the phases jump by dk * A, no particle sweeps the plane: no burst */
    p.sigma_pct = 50;
    neb_cfg_build(&c, &p);
    for (j = 0; j < NEB_MAX; j++) expect += (double)neb_k(&c, j) * (c.dA / 65536.0) * 96.0 / 4294967296.0;
    for (; tick < 200000u + 96u; tick++) {
        neb_tick(&s, &c, tick, &rng, ev, cr);
        after += popc(cr[0]) + popc(cr[1]);
    }
    CHECK(after <= 2.0 * expect, "sigma edit: %d fires in 96 ticks, %.1f expected", after, expect);
    printf("spread: sigma 0 fires %d..%d a particle; after the edit %d in 96 ticks (%.1f expected)\n", mn, mx, after, expect);
}

static void t_cap(void)
{
    static const int cases[5][2] = {{64, 100}, {64, 75}, {16, 75}, {1, 1}, {64, 0}};
    int j;
    for (j = 0; j < 5; j++) {
        int n = cases[j][0], d = cases[j][1];
        unsigned e = neb_rate_cap(127, n, d);
        uint64_t cur = (uint64_t)(neb_rate_q16(e) >> 8) * (uint64_t)n * (uint64_t)d;
        CHECK(e <= 127, "(%d,%d): %u", n, d, e);
        CHECK(cur <= NEB_CAP_Q8 || d == 0, "(%d,%d): idx %u over the cap", n, d, e);
        if (e < 127) {
            uint64_t nxt = (uint64_t)(neb_rate_q16(e + 1u) >> 8) * (uint64_t)n * (uint64_t)d;
            CHECK(nxt > NEB_CAP_Q8, "(%d,%d): idx %u is not the largest", n, d, e);
        }
        printf("cap: (%d,%d) at 127 -> %u\n", n, d, e);
    }
    CHECK(neb_rate_cap(127, 64, 100) >= 109 && neb_rate_cap(127, 64, 100) <= 110, "(64,100): %u", neb_rate_cap(127, 64, 100));
    CHECK(neb_rate_cap(127, 16, 75) == 127, "(16,75): %u", neb_rate_cap(127, 16, 75));
    CHECK(neb_rate_cap(127, 64, 0) == 127 && neb_rate_cap(127, 1, 1) == 127, "no cap");
    CHECK(neb_rate_cap(35, 64, 100) == 35 && neb_rate_cap(200, 1, 1) == 127, "below the cap / clamp");
    {
        neb_params_t p;
        neb_cfg_t c;
        params(&p, 64, 127, 50, 100);
        neb_cfg_build(&c, &p);
        CHECK(c.idx_eff == neb_rate_cap(127, 64, 100) && c.dA == neb_rate_q16(c.idx_eff), "cfg: idx_eff %u", c.idx_eff);
    }
}

static void t_poly_index_order(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 1, tick;
    int six = 0, bad = 0;
    params(&p, 64, 127, 50, 100);
    neb_cfg_build(&c, &p);
    CHECK(c.poly == 4, "no drone: poly %u", c.poly);
    c.dA = neb_rate_q16(127);              /* past the cap: many crossings a tick */
    neb_reset(&s);
    for (tick = 0; tick < 20000u; tick++) {
        int n = neb_tick(&s, &c, tick, &rng, ev, cr), nc = popc(cr[0]) + popc(cr[1]), j, want = nc < 4 ? nc : 4, k = 0;
        if (n != want) bad++;
        for (j = 0; j < NEB_MAX && k < n; j++)          /* the events are the lowest crossed indices, in order */
            if ((cr[j >> 5] >> (j & 31)) & 1u) { if (ev[k].i != j) bad++; k++; }
        if (nc >= 6) six++;
    }
    CHECK(bad == 0, "%d ticks break the index order", bad);
    CHECK(six > 0, "no tick with 6 crossings");
    printf("poly: %d ticks with >= 6 crossings, events = the 4 lowest\n", six);
    p.drone_n = 4; neb_cfg_build(&c, &p); CHECK(c.poly == 2, "4-voice drone: poly %u", c.poly);
    p.drone_n = 0; neb_cfg_build(&c, &p); CHECK(c.poly == 4, "no drone: poly %u", c.poly);
    p.drone_n = 1; p.vcap = 2; neb_cfg_build(&c, &p); CHECK(c.poly == 1, "vcap 2 + drone: poly %u", c.poly);
    p.drone_n = 0; p.vcap = 3; neb_cfg_build(&c, &p); CHECK(c.poly == 3, "vcap 3: poly %u", c.poly);
    p.drone_n = 0; p.vcap = 16; neb_cfg_build(&c, &p); CHECK(c.poly == 4, "vcap 16: poly %u", c.poly);
}

static void t_chords(void)
{
    int j, v;
    for (j = 0; j < NEB_NCHORD; j++) {
        CHECK(strcmp(neb_chord_name[j], REF_CHORD_NAME[j]) == 0, "chord %d name %s", j, neb_chord_name[j]);
        CHECK(neb_chord_n[j] == REF_CHORD_N[j], "chord %d voices %u", j, neb_chord_n[j]);
        for (v = 0; v < 4; v++)
            CHECK(neb_chords[j][v] == (v < REF_CHORD_N[j] ? REF_CHORD[j][v] : 0), "chord %d voice %d", j, v);
    }
    CHECK(strcmp(neb_chord_name[0], "Degree") == 0 && strcmp(neb_chord_name[14], "I-III-V-VIII") == 0, "chord ends");
}

/* the drone chord (Task 10, F8): the shape, element 0 up an octave per inversion step and re-sorted, root = neb_base(oct)
 * + key root + degree (the owner's rule: from the key root, not from C as Calc III), each voice clamped then snapped */
static int drone_ref(int oct, int chord, int degree, int inv, int key, const int8_t snap[12], int out[4])
{
    int el[4], n = REF_CHORD_N[chord], i, j, s;
    for (i = 0; i < n; i++)
        el[i] = REF_CHORD[chord][i];
    for (s = 0; s < inv && s < n - 1; s++) {     /* (inversions past the voices - 1 are ignored, as gen_edit shows them) */
        el[0] += 12;
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && el[j] < el[j - 1]; j--) { int t = el[j]; el[j] = el[j - 1]; el[j - 1] = t; }
    }
    for (i = 0; i < n; i++) {
        int v = 12 * (oct < -1 ? -1 : oct > 9 ? 9 : oct) + key + degree + el[i];
        v = v < 0 ? 0 : v > 127 ? 127 : v;
        v += snap[v % 12];
        out[i] = v < 0 ? 0 : v > 127 ? 127 : v;
    }
    return n;
}
static void t_drone_notes(void)
{
    static const int8_t none[12] = {0};
    int8_t major_d[12], major_c[12];
    uint8_t out[4];
    int ref[4], n, i, oct, ch, deg, inv, key, bad = 0, cases = 0;
    con_build_snap(0x0AB5, 2, major_d);
    con_build_snap(0x0AB5, 0, major_c);
    /* I-III-V, inversion 1, key D, octave 3: D3 F#3 A3 -> F#3 A3 D4 */
    n = neb_drone_notes(3, 5, 0, 1, 2, none, out);
    CHECK(n == 3 && out[0] == 42 && out[1] == 45 && out[2] == 50, "I-III-V inv 1 in D3: %d: %u %u %u", n, out[0], out[1], out[2]);
    /* four voices, inversion 3 in C4: 0 4 7 11 -> 4 7 11 12 -> 7 11 12 16 -> 11 12 16 19 */
    n = neb_drone_notes(4, 8, 0, 3, 0, none, out);
    CHECK(n == 4 && out[0] == 59 && out[1] == 60 && out[2] == 64 && out[3] == 67, "I-III-V-VII inv 3: %u %u %u %u", out[0], out[1], out[2], out[3]);
    /* Degree (one voice): inversion ignored; the degree counts from the key root (key A, degree P5: E) */
    n = neb_drone_notes(4, 0, 7, 3, 9, none, out);
    CHECK(n == 1 && out[0] == 64, "degree P5 over A4: %d %u", n, out[0]);
    /* the snap: C# over C major goes where the particles' table sends it */
    n = neb_drone_notes(4, 0, 1, 0, 0, major_c, out);
    CHECK(n == 1 && out[0] == 49 + major_c[1] && out[0] != 49, "C# in C major: %u", out[0]);
    /* the clamps: octave 9 + B + M7 + an octave on top, octave -1 at C */
    n = neb_drone_notes(9, 14, 11, 0, 11, none, out);
    CHECK(n == 4 && out[3] == 127 && out[0] == 127, "top clamp: %u %u", out[0], out[3]);
    n = neb_drone_notes(-1, 5, 0, 0, 0, none, out);
    CHECK(n == 3 && out[0] == 0 && out[1] == 0 && out[2] == 0, "bottom clamp: %u %u %u", out[0], out[1], out[2]);
    /* every chord, inversion, degree, key and octave (D major snap) against the reference */
    for (oct = -1; oct <= 9; oct++)
        for (ch = 0; ch < NEB_NCHORD; ch++)
            for (deg = 0; deg < 12; deg++)
                for (inv = 0; inv < 4; inv++)
                    for (key = 0; key < 12; key += 5) {
                        n = neb_drone_notes(oct, ch, deg, inv, key, major_d, out);
                        if (n != drone_ref(oct, ch, deg, inv, key, major_d, ref))
                            bad++;
                        for (i = 0; i < n; i++)
                            bad += out[i] != ref[i];
                        cases++;
                    }
    CHECK(bad == 0, "%d of %d drone cases differ from the reference", bad, cases);
    /* an inversion past the voices - 1 is ignored (the codec stores 0..3 for any chord); chord, degree and key are the
     * codec's ranges (preconditions, fix round 1: not clamped here) */
    n = neb_drone_notes(4, 5, 0, 3, 0, none, out);
    CHECK(n == 3 && out[0] == 48 + 7 && out[1] == 60 && out[2] == 64, "I-III-V inversion 3 reads as 2: %u %u %u", out[0], out[1], out[2]);
    printf("drone: %d cases\n", cases);
}

static void t_count_ops(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 1, before[5], tick;
    int j, moved = 0, n = 0;
    params(&p, 64, 127, 50, 100);
    neb_cfg_build(&c, &p);
    neb_reset(&s);
    memcpy(before, con_cnt, sizeof before);
    neb_tick(&s, &c, 0, &rng, ev, cr);
    for (j = 0; j < 5; j++) moved += con_cnt[j] != before[j];
    CHECK(con_cnt[1] > before[1] && con_cnt[2] > before[2] && con_cnt[4] > before[4], "alu/load/branch did not move");
    for (tick = 1; n == 0 && tick < 10000u; tick++) n = neb_tick(&s, &c, tick, &rng, ev, cr);
    CHECK(con_cnt[0] > before[0], "mul did not move over a fire");
    printf("count: %d of 5 counters moved on a tick (mul %u alu %u load %u store %u branch %u)\n", moved,
           con_cnt[0] - before[0], con_cnt[1] - before[1], con_cnt[2] - before[2], con_cnt[3] - before[3], con_cnt[4] - before[4]);
}

static int first_fire(int trk, uint32_t *at, neb_event_t *e)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 1, tick;
    params(&p, 16, 35, 50, 75);
    p.trk = (uint8_t)trk;
    neb_cfg_build(&c, &p);
    CHECK(c.ofs == (8 * trk) % 64, "trk %d: ofs %u", trk, c.ofs);
    neb_reset(&s);
    for (tick = 0; tick < 1000000u; tick++)
        if (neb_tick(&s, &c, tick, &rng, ev, cr)) { *at = tick; *e = ev[0]; return 1; }
    return 0;
}

static void t_track_offset(void)
{
    uint32_t t0 = 0, t1 = 0;
    neb_event_t e0, e1;
    neb_params_t p;
    neb_cfg_t c;
    CHECK(first_fire(0, &t0, &e0) && first_fire(1, &t1, &e1), "no fire");
    CHECK(t0 != t1 || e0.i != e1.i || e0.pitch != e1.pitch, "trk 1 plays as trk 0");
    params(&p, 16, 35, 50, 75);
    p.trk = 1;
    neb_cfg_build(&c, &p);
    CHECK(neb_k(&c, 8) == (uint32_t)((int32_t)NEB_K + ((int32_t)c.sig * neb_cat[8].g >> 13)), "k of row 8");
    p.trk = 9; neb_cfg_build(&c, &p); CHECK(c.ofs == 8, "trk 9: ofs %u", c.ofs);
    printf("track: trk 0 first fire tick %u particle %u pitch %u; trk 1 tick %u particle %u pitch %u\n",
           t0, e0.i, e0.pitch, t1, e1.i, e1.pitch);
}

static void t_age_flash(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 1, tick, fire = 0;
    int i = -1, j, k;
    params(&p, 16, 60, 0, 100);
    neb_cfg_build(&c, &p);
    neb_reset(&s);
    for (j = 0; j < NEB_MAX; j++) CHECK(neb_age(s.age, (unsigned)j) == 15, "reset age %d", j);
    CHECK(s.A == 0 && s.af == 0 && s.nofl[0] == 0 && s.nofl[1] == 0, "reset A/nofl");
    for (tick = 0; tick < 100000u && i < 0; tick++)
        if (neb_tick(&s, &c, tick, &rng, ev, cr)) { i = ev[0].i; fire = tick; }
    CHECK(i >= 0, "no fire");
    if (i < 0) return;
    CHECK(neb_age(s.age, (unsigned)i) == 0, "age on the fire tick %u", neb_age(s.age, (unsigned)i));
    for (k = 1; k <= 8; k++, tick++) {
        neb_tick(&s, &c, tick, &rng, ev, cr);
        if ((cr[i >> 5] >> (i & 31)) & 1u) break;      /* (refired: no age check) */
    }
    CHECK(k > 8 && neb_age(s.age, (unsigned)i) == 2, "age after 8 ticks %u (fire at %u)", neb_age(s.age, (unsigned)i), fire);
    for (k = 0; k < 400; k++, tick++) {
        neb_tick(&s, &c, tick, &rng, ev, cr);
        if ((cr[i >> 5] >> (i & 31)) & 1u) break;
    }
    if (k == 400)
        CHECK(neb_age(s.age, (unsigned)i) == 15, "age saturates: %u", neb_age(s.age, (unsigned)i));
    else
        CHECK(0, "particle %d refired before saturating (adjust the rate)", i);
}

static void t_speed_text(void)
{
    static const unsigned idx[5] = {0, 35, 60, 100, 127};
    int j;
    char t[12];
    neb_speed_text(0, t); CHECK(strcmp(t, "0.0288 r/b") == 0, "idx 0: %s", t);
    neb_speed_text(127, t); CHECK(strcmp(t, "25.13 r/b") == 0, "idx 127: %s", t);
    for (j = 0; j < 5; j++) {
        double e = 0.0003 * 96 * pow(2.0, idx[j] / 13.0), v;
        neb_speed_text(idx[j], t);
        v = strtod(t, NULL);
        CHECK(fabs(v - e) <= e * 0.003 && strlen(t) < 12, "idx %u: %s vs %.4f", idx[j], t, e);
        printf("speed %u: %s\n", idx[j], t);
    }
    neb_speed_text(300, t); CHECK(strcmp(t, "25.13 r/b") == 0, "clamp: %s", t);
}

static void t_sizes(void)
{
    CHECK(sizeof(neb_row_t) == 10, "neb_row_t %zu", sizeof(neb_row_t));
    CHECK(sizeof(neb_state_t) + sizeof(neb_cfg_t) + 4 + 5 + 1 + 2 <= 88, "88 B rule: state %zu cfg %zu", sizeof(neb_state_t), sizeof(neb_cfg_t));
    CHECK(sizeof(neb_cfg_t) == 28, "neb_cfg_t %zu (26 B of fields, 4-byte aligned)", sizeof(neb_cfg_t));
    printf("sizes: state %zu cfg %zu (+12 drone: notes, on, pend, vel, n, pulse, pad, sig = %zu of 88)\n", sizeof(neb_state_t), sizeof(neb_cfg_t),
           sizeof(neb_state_t) + sizeof(neb_cfg_t) + 12);
}

/* A across its u32 wrap, with dA changed mid-run: every particle's phase (phi << 16) + k * A tracked unwrapped in
 * 64-bit (A:af as a 64-bit Q16 sum), the crossed bits of every tick equal "the phase passed 3/4 turn" exactly */
static void t_wrap_crossing(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_state_t s;
    neb_event_t ev[NEB_POLY];
    uint32_t cr[2], rng = 1, tick, k[NEB_MAX];
    uint64_t acc = (uint64_t)0xFFFF0000u << 16, A0 = 0;
    int i, bad = 0, crossings = 0, wrapped = 0;
    params(&p, 64, 100, 50, 100);
    neb_cfg_build(&c, &p);
    for (i = 0; i < NEB_MAX; i++) k[i] = neb_k(&c, i);
    neb_reset(&s);
    s.A = 0xFFFF0000u;
    for (tick = 0; tick < 3000u; tick++) {
        uint32_t want[2] = {0, 0};
        uint64_t A1;
        if (tick == 60) c.dA = neb_rate_q16(115);      /* (past the cap: the engine takes any dA) */
        if (tick == 1500) c.dA = neb_rate_q16(20);
        A0 = acc >> 16;
        acc += c.dA;
        A1 = acc >> 16;
        if ((uint32_t)A1 < (uint32_t)A0) wrapped++;
        for (i = 0; i < NEB_MAX; i++) {
            uint64_t ph0 = ((uint64_t)neb_cat[i].phi << 16) + (uint64_t)k[i] * A0 + (1ull << 32) - 0xC0000000ull;
            uint64_t ph1 = ((uint64_t)neb_cat[i].phi << 16) + (uint64_t)k[i] * A1 + (1ull << 32) - 0xC0000000ull;
            if ((ph1 >> 32) != (ph0 >> 32)) want[i >> 5] |= 1u << (i & 31);
        }
        neb_tick(&s, &c, tick, &rng, ev, cr);
        if (cr[0] != want[0] || cr[1] != want[1]) bad++;
        if (s.A != (uint32_t)A1) bad++;
        crossings += popc(want[0]) + popc(want[1]);
    }
    CHECK(wrapped == 1, "A wrapped %d times", wrapped);
    CHECK(bad == 0, "%d ticks differ from the 64-bit phases", bad);
    CHECK(crossings > 100, "only %d crossings", crossings);
    printf("wrap: A wrapped once, dA changed twice, %d crossings, all ticks exact\n", crossings);
}

/* the ROM catalog against the bake's json (Calc III's values), field by field */
static void t_catalog_json(void)
{
    int i, bad = 0;
    for (i = 0; i < NEB_MAX; i++) {
        const neb_row_t *r = &neb_cat[i];
        if (r->phi != REF_PHI[i] || r->g != REF_G[i] || r->zn != REF_ZNQ[i] || r->theta != REF_THETA[i] ||
            r->v0 != REF_V0[i] || r->r != REF_R[i]) {
            printf("row %d: phi %u/%d g %d/%d zn %d/%d theta %u/%d v0 %u/%d r %u/%d\n", i, r->phi, REF_PHI[i], r->g, REF_G[i],
                   r->zn, REF_ZNQ[i], r->theta, REF_THETA[i], r->v0, REF_V0[i], r->r, REF_R[i]);
            bad++;
        }
        if (fabs(r->zn / 16384.0 - REF_ZN[i]) > 0.5 / 16384.0 + 1e-12) bad++;
    }
    CHECK(bad == 0, "%d catalog rows differ from neb_tables.json", bad);
}

/* ---- the picture (Task 12, the owner's B1): neb_view, neb_halo ------------------------------------------------- */
/* a snapshot (seq.h seq_neb_snap's layout): A, every age old, no nofl, drone level vel, dr_on on */
static void snap_mk(uint8_t b[NEB_SNAP_B], uint32_t A, int vel, int on)
{
    memset(b, 0, NEB_SNAP_B);
    b[0] = (uint8_t)A; b[1] = (uint8_t)(A >> 8); b[2] = (uint8_t)(A >> 16); b[3] = (uint8_t)(A >> 24);
    memset(b + 4, 255, NEB_MAX / 2);
    b[NEB_SNAP_B - 2] = (uint8_t)vel;
    b[NEB_SNAP_B - 1] = (uint8_t)on;
}
static void snap_age(uint8_t b[NEB_SNAP_B], int i, unsigned age)
{
    uint8_t *a = b + 4 + (i >> 1);
    *a = (uint8_t)((i & 1) ? (*a & 0x0Fu) | age << 4 : (*a & 0xF0u) | age);
}
static void snap_nofl(uint8_t b[NEB_SNAP_B], int i) { b[4 + NEB_MAX / 2 + (i >> 3)] |= (uint8_t)(1u << (i & 7)); }
/* the float reference of particle i's screen point (the mock-up's projection: x 1.25 r, y -0.95 r z + 0.42 r y) */
static void view_ref(const neb_cfg_t *c, int i, uint32_t A, int cx, int cy, int r, double *x, double *y, double *z)
{
    int row = (c->ofs + i) & (NEB_MAX - 1);
    const neb_row_t *w = &neb_cat[row];
    uint32_t rot = neb_k(c, row) * A;
    double tp = 2.0 * 3.14159265358979323846 / 4294967296.0, rn = w->r / 255.0;
    double ph = (double)(uint32_t)(((uint32_t)w->phi << 16) + rot) * tp, az = (double)(uint32_t)(((uint32_t)w->theta << 24) + rot) * tp;
    double X = rn * sin(ph) * cos(az), Y = rn * sin(ph) * sin(az);
    *z = rn * cos(ph);
    *x = cx + 1.25 * r * X;
    *y = cy - 0.95 * r * *z + 0.42 * r * Y;
}
/* each dot where the float projection puts it (+-1 px), above the plane iff z > 0; scale 0 puts every one on the centre */
static void t_view_centre(void)
{
    static const uint32_t As[4] = {0u, 12345678u, 0xDEADBEEFu, 0x80000000u};
    neb_params_t p;
    neb_cfg_t c;
    neb_px_t o[NEB_MAX];
    uint8_t b[NEB_SNAP_B];
    int a, i, bad = 0, n;
    params(&p, 64, 35, 50, 100);
    p.trk = 3;
    neb_cfg_build(&c, &p);
    for (a = 0; a < 4; a++) {
        snap_mk(b, As[a], 0, 0);
        n = neb_view(&c, b, 90, 60, 52, o);
        CHECK(n == 64, "count %d", n);
        for (i = 0; i < 64; i++) {
            double x, y, z;
            view_ref(&c, i, As[a], 90, 60, 52, &x, &y, &z);
            if (fabs(o[i].x - x) > 1.0 || fabs(o[i].y - y) > 1.0 || (fabs(z) > 0.01 && o[i].up != (z > 0))) {
                if (bad++ < 4) printf("A %u particle %d: (%d, %d) up %u vs (%.2f, %.2f) z %.3f\n", As[a], i, o[i].x, o[i].y, o[i].up, x, y, z);
            }
        }
        n = neb_view(&c, b, 120, 30, 0, o);
        for (i = 0; i < 64; i++)
            if (o[i].x != 120 || o[i].y != 30)
                bad++;
    }
    CHECK(bad == 0, "%d dots off the reference", bad);
}
/* a flash (255 at the fire, down 32 an age step, gone from age 8) only where the crossing made a note (nofl clear); the
 * particles past the count (stale bits after a COUNT decrease) are not drawn */
static void t_view_flash_only_played(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_px_t o[NEB_MAX];
    uint8_t b[NEB_SNAP_B];
    int n, i;
    params(&p, 8, 35, 0, 100);
    neb_cfg_build(&c, &p);
    snap_mk(b, 777777u, 70, 1);
    snap_age(b, 0, 0);
    snap_age(b, 1, 0);
    snap_nofl(b, 1);
    snap_age(b, 2, 7);
    snap_age(b, 3, 8);
    snap_age(b, 5, 1);
    snap_age(b, 9, 0);                                /* stale: past the count */
    snap_age(b, 40, 0);
    memset(o, 0xAA, sizeof o);
    n = neb_view(&c, b, 90, 60, 52, o);
    CHECK(n == 8, "count %d", n);
    CHECK(o[0].flash == 255 && o[1].flash == 0 && o[2].flash == 255 - 7 * 32 && o[3].flash == 0 && o[4].flash == 0 &&
          o[5].flash == 255 - 32, "flashes %u %u %u %u %u %u", o[0].flash, o[1].flash, o[2].flash, o[3].flash, o[4].flash, o[5].flash);
    for (i = 8; i < NEB_MAX; i++)
        CHECK(o[i].flash == 0xAA && o[i].x == (int16_t)0xAAAA, "particle %d past the count written", i);
    p.n = 4;                                          /* COUNT down: the first four only */
    neb_cfg_build(&c, &p);
    CHECK(neb_view(&c, b, 90, 60, 52, o) == 4, "count after the decrease");
}
/* stopped (the UI's rest pose: A = 0, every age old): no flash, the dots at their A = 0 places, bright above the plane (the
 * velocity's shade 0.7 w + 0.15) and half that below */
static void t_view_rest_pose(void)
{
    neb_params_t p;
    neb_cfg_t c;
    neb_px_t o[NEB_MAX];
    uint8_t b[NEB_SNAP_B];
    int i, up = 0;
    params(&p, 64, 35, 25, 100);
    neb_cfg_build(&c, &p);
    snap_mk(b, 0, 0, 0);
    CHECK(neb_view(&c, b, 90, 60, 52, o) == 64, "count");
    for (i = 0; i < 64; i++) {
        unsigned sh = neb_cat[(c.ofs + i) & 63].v0 * 179u / 254u + 38u;
        double x, y, z;
        view_ref(&c, i, 0, 90, 60, 52, &x, &y, &z);
        CHECK(o[i].flash == 0, "particle %d flashes at rest", i);
        CHECK(fabs(o[i].x - x) <= 1.0 && fabs(o[i].y - y) <= 1.0, "particle %d at rest (%d, %d) vs (%.1f, %.1f)", i, o[i].x, o[i].y, x, y);
        CHECK(o[i].shade == (o[i].up ? sh : sh / 2u), "particle %d shade %u (up %u, v0 shade %u)", i, o[i].shade, o[i].up, sh);
        up += o[i].up;
    }
    CHECK(up > 8 && up < 56, "above the plane: %d of 64", up);
}
/* the drone halo: level / 100 of the maximum; with the pulse on it swells at each re-attack tick (n % period == 0, period
 * 24 << (5 - pulse)) and shrinks over the period; constant with the pulse off; none with the drone off or silent */
static void t_halo_breath(void)
{
    uint8_t b[NEB_SNAP_B];
    uint32_t n;
    unsigned pu;
    snap_mk(b, 0, 70, 1);
    for (n = 0; n < 2000u; n += 7u)
        CHECK(neb_halo(57, b, 0, n) == 57 * 70 / 100, "pulse off, tick %u: %d", n, neb_halo(57, b, 0, n));
    for (pu = 1; pu <= 5; pu++) {
        uint32_t per = 24u << (5u - pu), at = per * 7u;
        int r0 = neb_halo(57, b, pu, at), rh = neb_halo(57, b, pu, at + per / 2u), rl = neb_halo(57, b, pu, at + per - 1u);
        CHECK(r0 == 57 * 70 / 100 && rh < r0 && rh > 0 && rl <= rh && rl > 0, "pulse %u: %d %d %d", pu, r0, rh, rl);
        CHECK(neb_halo(57, b, pu, at + per) == r0, "pulse %u: swells again at the next re-attack", pu);
    }
    snap_mk(b, 0, 100, 1);
    CHECK(neb_halo(57, b, 0, 5) == 57, "level 100: the maximum");
    snap_mk(b, 0, 0, 0);
    CHECK(neb_halo(57, b, 3, 0) == 0, "drone off: no halo");
    snap_mk(b, 0, 70, 0);
    CHECK(neb_halo(57, b, 3, 0) == 0, "drone silent (muted, hushed): no halo");
    snap_mk(b, 0, 70, 1);
    printf("halo: level 70 of 57: %d; pulse 3 at the re-attack %d, half a period on %d\n", neb_halo(57, b, 0, 0),
           neb_halo(57, b, 3, 0), neb_halo(57, b, 3, 48));
}

#if NEB_PITCH_EXACT
/* the exact path at sigma 0 and the slowest speed: the crossing lands within 0.0003 rad of the plane, so the recomputed
 * height equals the catalog's cos(theta - phi) up to theta's u8 rounding: the same notes */
static void t_pitch_exact(void)
{
    static const int octs[2] = {1, 3};
    int o, i;
    for (o = 0; o < 2; o++) {
        neb_params_t p;
        neb_cfg_t c;
        int got[NEB_MAX], mixed, left;
        params(&p, 16, 0, 0, 100);
        p.octs = (uint8_t)octs[o];
        neb_cfg_build(&c, &p);
        left = run_pitches(&c, got, &mixed);
        CHECK(left == 0 && mixed == 0, "octs %d: %d never fired, %d mixed", octs[o], left, mixed);
        for (i = 0; i < 16; i++) {
            int fixed = c.base + (((neb_cat[i].zn + 16384) * c.span + 16384) >> 15);
            CHECK(got[i] == fixed, "octs %d row %d: exact %d, fixed %d", octs[o], i, got[i], fixed);
        }
    }
    printf("exact: rows 0..15 at 1 and 3 octaves equal the fixed pitches\n");
}

int main(void)
{
    t_pitch_exact();
    if (fails) {
        printf("neb_test (NEB_PITCH_EXACT): %d FAILED\n", fails);
        return 1;
    }
    printf("neb_test (NEB_PITCH_EXACT): all ok\n");
    return 0;
}
#else
int main(void)
{
    t_wrap_crossing();
    t_catalog_json();
    t_rate_table();
    t_cross_once_per_turn();
    t_density_hash();
    t_gate_curve();
    t_pitch_fixed();
    t_velocity_bounds();
    t_clipped_silent();
    t_spread_live();
    t_cap();
    t_poly_index_order();
    t_chords();
    t_drone_notes();
    t_count_ops();
    t_track_offset();
    t_age_flash();
    t_speed_text();
    t_sizes();
    t_view_centre();
    t_view_flash_only_played();
    t_view_rest_pose();
    t_halo_breath();
    if (fails) {
        printf("neb_test: %d FAILED\n", fails);
        return 1;
    }
    printf("neb_test: all ok\n");
    return 0;
}
#endif
