/* SPDX-License-Identifier: GPL-3.0-only */
/* The song machine's core (app/seq/song.c, song.h; song machine plan Task 9): the progression, the conductor's word, the
 * voicing, the bass bar, the groove bar, the bar kind and the swing, against the style tables of a song build
 * ({gen}/styles.h). The scales are seq.c's own BRAIN_SCALE (song_test.sh copies them out: song.c keeps a copy). See
 * song_test.sh. */
#include <stdio.h>
#include <string.h>
#include "pattern.h"
#include "style.h"
#include "song.h"
#include "brain_scale.h"              /* TS_SCALE[]: seq.c's BRAIN_SCALE, copied by song_test.sh */

static int fails;
#define CHECK(c) do { if (!(c) && fails++ < 40) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

static uint32_t rng_s = 1;
static uint32_t rnd(void)
{
    rng_s ^= rng_s << 13;
    rng_s ^= rng_s >> 17;
    rng_s ^= rng_s << 5;
    return rng_s;
}

enum { BS_MAJOR_, BS_MINOR_, BS_DORIAN_, BS_MIXO_, BS_LYDIAN_, BS_PHRYG_, BS_HARM_, BS_PENTA_, BS_PENTA_MIN_, BS_CHROM_ };
/* the scale whose triads harmonise scale (song.h: pentatonic -> its parent, chromatic -> major) */
static int harm_scale(int scale) { return scale == BS_PENTA_ || scale == BS_CHROM_ ? BS_MAJOR_ : scale == BS_PENTA_MIN_ ? BS_MINOR_ : scale; }
static int in_scale(int note, int key, int scale) { return TS_SCALE[scale] >> (((note - key) % 12 + 12) % 12) & 1; }
static int word_n(uint32_t w, uint8_t *nt)
{
    int n = 0;
    for (int i = 0; i < 4; i++)
        if (w >> (8 * i) & 255u)
            nt[n++] = (uint8_t)(w >> (8 * i));
    return n;
}
/* the progression is one of the style's listed ones (its first n chords): -1 none, else its index (M6: the whole
 * progression, not a chord of it) */
static int listed_prog(const style_t *st, const sg_chord_t *a, int n)
{
    for (int p = 0; p < st->nprog; p++) {
        int ok = n <= (int)SPH_N(st->prog[p].hdr);
        for (int i = 0; i < n && ok; i++)
            ok = (st->prog[p].ch[i] & 15u) == a[i].root_deg && SCH_Q(st->prog[p].ch[i]) == a[i].quality;
        if (ok)
            return p;
    }
    return -1;
}
static int same_prog(const sg_chord_t *a, int na, const sg_chord_t *b, int nb)
{
    if (na != nb)
        return 0;
    for (int i = 0; i < na; i++)
        if (a[i].root_deg != b[i].root_deg || a[i].quality != b[i].quality || a[i].bars != b[i].bars)
            return 0;
    return 1;
}

/* a seed's progression is the same each time (determinism), and adjacent seeds give different ones (diversity: of 200 seeds,
 * at least 170 differ from seed + 1's; 120 for a style with a single-chord habit). The diversity bound is what the 170 measures
 * (Task 9 review: it was named "seed determinism") */
static void t_prog_seed_diversity(void)
{
    for (int s = 0; s < NSTYLE; s++) {
        int differ = 0, mode = STYLE[s].mode_def, one = 0;
        for (int p = 0; p < STYLE[s].nprog; p++)
            one |= SPH_N(STYLE[s].prog[p].hdr) == 1;  /* (a single-chord habit: techno's i7, new wave's i, goth's i) */
        for (int k = 0; k < 200; k++) {
            sg_chord_t a[4], b[4], c[4];
            int na = sg_progression(&STYLE[s], -1, (uint16_t)(k * 7919u), 3, mode, 4, 30, a);
            int nb = sg_progression(&STYLE[s], -1, (uint16_t)(k * 7919u), 3, mode, 4, 30, b);
            int nc = sg_progression(&STYLE[s], -1, (uint16_t)(k * 7919u + 1u), 3, mode, 4, 30, c);
            int bars = 0;
            CHECK(na >= 1 && na <= 4 && same_prog(a, na, b, nb));
            for (int i = 0; i < na; i++)
                bars += a[i].bars;
            CHECK(bars == 4);
            differ += !same_prog(a, na, c, nc);
        }
        printf("  style %d: adjacent-seed diversity %d of 200 (single-chord habit %d)\n", s, differ, one);
        CHECK(differ >= (one ? 120 : 170));
    }
    /* the length: 1, 2, 4 bars (and up to 16) add up */
    for (int len = 1; len <= 16; len++) {
        sg_chord_t a[4];
        int n = sg_progression(&STYLE[0], -1, 99, 0, BS_MINOR_, len, 50, a), bars = 0;
        for (int i = 0; i < n; i++)
            bars += a[i].bars;
        CHECK(n >= 1 && n <= 4 && n <= len && bars == len);
    }
    printf("ok prog_seed_diversity (deterministic; adjacent seeds differ)\n");
}

/* every chord tone in the scale at every complexity (the harmony scale: song.h), or the chord a listed borrowed one */
static void t_prog_in_key(void)
{
    for (int s = 0; s < NSTYLE; s++)
        for (int sc = 0; sc < 10; sc++)
            for (int k = 0; k < 120; k++) {
                sg_chord_t a[4];
                int key = k % 12, n = sg_progression(&STYLE[s], -1, (uint16_t)(k * 31u + 5u), key, sc, 4, (k * 13) % 101, a);
                if (listed_prog(&STYLE[s], a, n) >= 0)
                    continue;
                for (int i = 0; i < n; i++) {
                    for (int cx = 0; cx <= 100; cx += 5) {
                        uint8_t nt[4];
                        int m = word_n(sg_chord_word(&a[i], key, sc, cx), nt);
                        CHECK(m >= 2);
                        CHECK(nt[0] == sg_chord_root(&a[i], key));
                        for (int j = 0; j < m; j++) {
                            if (!in_scale(nt[j], key, harm_scale(sc)))
                                printf("  style %d scale %d key %d chord %d/%d q %d cx %d: %d out\n", s, sc, key,
                                       a[i].root_deg, i, a[i].quality, cx, nt[j]);
                            CHECK(in_scale(nt[j], key, harm_scale(sc)));
                        }
                        for (int j = 1; j < m; j++)
                            CHECK(nt[j] > nt[j - 1]);
                    }
                }
            }
    printf("ok prog_in_key\n");
}

static void t_anchoring(void)
{
    for (int s = 0; s < NSTYLE; s++) {
        int on_i[2] = {0, 0}, all[2] = {0, 0}, starts = 0;
        for (int k = 0; k < 400; k++)
            for (int h = 0; h < 2; h++) {
                sg_chord_t a[4];
                int n = sg_progression(&STYLE[s], -1, (uint16_t)(k * 101u + 3u), 0, STYLE[s].mode_def, 4, h ? 100 : 0, a);
                for (int i = 0; i < n; i++) {
                    on_i[h] += a[i].root_deg == 0 ? a[i].bars : 0;
                    all[h] += a[i].bars;
                }
                if (h)
                    starts += a[0].root_deg == 0;
            }
        CHECK(starts == 400);                               /* anchoring 100: the cycle starts on I */
        CHECK(on_i[1] * 2 >= all[1]);                      /* ... and half its bars (at least) on I */
        CHECK(on_i[0] < on_i[1]);                          /* 0: fewer */
        printf("  style %d: bars on I %d %% (anchoring 0), %d %% (100)\n", s, on_i[0] * 100 / all[0], on_i[1] * 100 / all[1]);
    }
    printf("ok anchoring\n");
}

/* the functional weights: over 1000 seeds V->I and IV->V outnumber V->IV (C major: the functions by their roots) */
static void t_prog_functional(void)
{
    for (int s = 0; s < NSTYLE; s++) {
        int v_i = 0, iv_v = 0, v_iv = 0;
        for (int k = 0; k < 1000; k++) {
            sg_chord_t a[4];
            int n = sg_progression(&STYLE[s], -1, (uint16_t)k, 0, BS_MAJOR_, 4, 20, a);
            if (n < 2 || listed_prog(&STYLE[s], a, n) >= 0)
                continue;                             /* (the walk's) */
            for (int i = 0; i + 1 < n; i++) {
                int f = a[i].root_deg, t = a[i + 1].root_deg;
                v_i += f == 4 && t == 0;
                iv_v += f == 3 && t == 4;
                v_iv += f == 4 && t == 3;
            }
        }
        if (v_i + iv_v + v_iv >= 50)                 /* (a style whose walks in major are two chords long: few) */
            CHECK(v_i > 3 * v_iv && iv_v > 2 * v_iv);
        printf("  style %d: V-I %d, IV-V %d, V-IV %d\n", s, v_i, iv_v, v_iv);
    }
    printf("ok prog_functional\n");
}

/* the style's habits: its listed progressions show up in its own mode; its colours (hip hop's 7ths; trance's plain
 * triads) on the chords the walk makes */
static void t_style_habit(void)
{
    for (int s = 0; s < NSTYLE; s++) {
        int lst = 0, sev = 0, gen = 0, has7 = 0;
        for (int p = 0; p < STYLE[s].nprog; p++)
            for (int i = 0; i < (int)SPH_N(STYLE[s].prog[p].hdr); i++) {
                int q = SCH_Q(STYLE[s].prog[p].ch[i]);
                has7 |= q == SQ_M7 || q == SQ_MAJ7 || q == SQ_7 || q == SQ_M9 || q == SQ_9 || q == SQ_M11;
            }
        for (int k = 0; k < 300; k++) {
            sg_chord_t a[4];
            int n = sg_progression(&STYLE[s], -1, (uint16_t)(k * 17u), 0, STYLE[s].mode_def, 4, 0, a);
            int all = listed_prog(&STYLE[s], a, n) >= 0;
            lst += all;
            for (int i = 0; i < n && !all; i++) {
                uint8_t nt[4];
                gen++;
                sev += word_n(sg_chord_word(&a[i], 0, STYLE[s].mode_def, 70), nt) == 4;
            }
        }
        CHECK(lst >= 170);                                 /* the listed ones: ~70 % (anchoring 0) */
        CHECK(has7 ? sev * 3 >= gen : sev == 0);           /* the walk's chords coloured as the style's */
        printf("  style %d: %d of 300 listed; walk chords with 4 notes at complexity 70: %d of %d (style 7ths %d)\n", s, lst,
               sev, gen, has7);
    }
    /* complexity: 0 a triad (a 5 chord two notes), 100 at least as many tones as 50 */
    for (int q = 0; q < NSQ; q++)
        for (int d = 0; d < 7; d++) {
            sg_chord_t c = {(uint8_t)d, (uint8_t)q, 1};
            uint8_t nt[4];
            int n0 = word_n(sg_chord_word(&c, 2, BS_MINOR_, 0), nt), n5 = word_n(sg_chord_word(&c, 2, BS_MINOR_, 50), nt),
                n9 = word_n(sg_chord_word(&c, 2, BS_MINOR_, 100), nt);
            CHECK(n0 == (q == SQ_5 ? 2 : 3) && n5 >= n0 && n9 >= n5 && n9 <= 4);
        }
    printf("ok style_habit\n");
}

static int vdist(const uint8_t *a, const uint8_t *b, int n)
{
    int d = 0;
    for (int i = 0; i < n; i++)
        d += a[i] > b[i] ? a[i] - b[i] : b[i] - a[i];
    return d;
}
static uint32_t pack(const uint8_t *v, int n)
{
    uint32_t w = 0;
    for (int i = 0; i < n; i++)
        w |= (uint32_t)v[i] << (8 * i);
    return w;
}
/* the least movement from prev (3 notes) to any close voicing of word w's 3 tones with its lowest note in lo .. hi - 1
 * (typed again: every lowest note, the chord's tones upward from it) */
static int least_move(const uint8_t *prev, uint32_t w, int lo, int hi)
{
    uint8_t nt[4], v[3];
    int n = word_n(w, nt), best = 1 << 20;
    for (int low = lo; low < hi; low++) {
        int k = 0, used = 0;
        for (int x = low; x < low + 24 && k < n; x++)
            for (int j = 0; j < n; j++)
                if (!(used >> j & 1) && x % 12 == nt[j] % 12 && (k > 0 || x == low)) {
                    v[k++] = (uint8_t)x;
                    used |= 1 << j;
                    break;
                }
        if (k == 3 && n == 3) {
            int d = vdist(prev, v, 3);
            best = d < best ? d : best;
        }
    }
    return best;
}
/* triads at playfulness 0: a change moves at most 7 semitones in all whenever a voicing in the register (the lowest note
 * in base - 6 .. base + 11) allows it; a progression whose smoothest path climbs pass after pass (G#m Db F# B) reaches
 * the register's edge and leaps back: those leaps stay rare */
static void t_voicing_leading(void)
{
    int worst = 0, moves = 0, leaps = 0;
    for (int k = 0; k < 2000; k++) {
        sg_chord_t a[4];
        uint8_t prev[4], v[4];
        int s = k % NSTYLE, sc = k % 7, key = k % 12, n = sg_progression(&STYLE[s], -1, (uint16_t)k, key, sc, 4, 30, a), m;
        uint32_t pw = 0;
        int pn = 0;
        for (int loop = 0; loop < 3; loop++)
            for (int i = 0; i < n; i++) {
                uint32_t w = sg_chord_word(&a[i], key, sc, 0);
                m = sg_voicing(w, 4, 0, pw, 0, v);
                CHECK(m >= 2 && m <= 4);
                for (int j = 1; j < m; j++)
                    CHECK(v[j] > v[j - 1]);
                CHECK(v[0] >= 60 - 6 && v[0] < 72);
                if (m == 3 && pn == 3) {
                    int d = vdist(prev, v, 3), least = least_move(prev, w, 54, 72);
                    worst = d > worst ? d : worst;
                    CHECK(d <= (least > 7 ? least : 7));
                    leaps += d > 7;
                    moves++;
                }
                memcpy(prev, v, sizeof v);
                pn = m;
                pw = pack(v, m);
            }
    }
    /* the same change voices the same; no previous: root position */
    {
        uint8_t v[4], u[4];
        uint32_t w = 60u | 64u << 8 | 67u << 16;
        CHECK(sg_voicing(w, 4, 0, 0, 0, v) == 3 && v[0] == 60 && v[1] == 64 && v[2] == 67);
        CHECK(sg_voicing(w, 3, 0, 0, 0, v) == 3 && v[0] == 48);
        for (int p = 0; p <= 100; p += 10) {
            uint32_t pw = 62u | 65u << 8 | 69u << 16;
            CHECK(sg_voicing(w, 4, p, pw, 9, v) == 3 && sg_voicing(w, 4, p, pw, 9, u) == 3 && !memcmp(u, v, 3));
        }
        CHECK(sg_voicing(0, 4, 50, w, 0, v) == 0);
    }
    /* playfulness: more voicings that are not the nearest */
    {
        int other[2] = {0, 0};
        for (int k = 0; k < 400; k++) {
            sg_chord_t c = {(uint8_t)(k % 7), (uint8_t)(k % 2), 1};
            uint32_t w = sg_chord_word(&c, k % 12, BS_MAJOR_, 0);
            uint8_t v0[4], v1[4];
            uint32_t top = (uint32_t)(55 + k % 20) | (uint32_t)(59 + k % 20) << 8 | (uint32_t)(62 + k % 20) << 16;
            sg_voicing(w, 4, 0, top, 0, v0);
            sg_voicing(w, 4, 100, top, 0, v1);
            other[1] += memcmp(v0, v1, 3) != 0;
            sg_voicing(w, 4, 30, top, 0, v1);
            other[0] += memcmp(v0, v1, 3) != 0;
        }
        CHECK(other[1] > 300 && other[0] > 40 && other[0] < other[1]);
        {                                         /* M4: the salt (the loop) varies the playful choice */
            int differ = 0;
            for (int k = 0; k < 400; k++) {
                sg_chord_t c = {(uint8_t)(k % 7), (uint8_t)(k % 2), 1};
                uint32_t w = sg_chord_word(&c, k % 12, BS_MAJOR_, 0), pw = 60u | 64u << 8 | 67u << 16;
                uint8_t v0[4], v1[4];
                sg_voicing(w, 4, 50, pw, 1, v0);
                sg_voicing(w, 4, 50, pw, 2, v1);
                differ += memcmp(v0, v1, 3) != 0;
            }
            CHECK(differ > 60);
        }
        printf("  playfulness 30: %d, 100: %d of 400 not the nearest\n", other[0], other[1]);
    }
    CHECK(leaps * 100 < moves);
    printf("ok voicing_leading (worst %d semitones over %d moves; %d register leaps past 7)\n", worst, moves, leaps);
}

static sg_bass_par_t bpar(int dens, int anch, int intv, int oct, int key, int scale, int ent, uint32_t vary)
{
    sg_bass_par_t p = {(uint8_t)dens, (uint8_t)anch, (uint8_t)intv, (uint8_t)oct, 36, (uint8_t)key, (uint8_t)scale,
                       (uint8_t)ent, vary, 0};   /* (the register: the root from C2, 36: lo = 36 + its pitch class) */
    return p;
}
static void t_bass_roots(void)
{
    int beats = 0;
    for (int s = 0; s < NSTYLE; s++)
        for (int t = 0; t < STYLE[s].nbass; t++)
            for (int k = 0; k < 60; k++) {
                sg_chord_t a[4];
                sg_ev_t e[16];
                int key = k % 12, sc = k % 10, n = sg_progression(&STYLE[s], -1, (uint16_t)k, key, sc, 4, 50, a);
                for (int i = 0; i < n; i++) {
                    sg_bass_par_t p = bpar(k % 101, 100, 1 + k % 7, k % 3, key, sc, (k * 7) % 101, sg_rng((uint16_t)k, 9, 1));
                    int m = sg_bass_bar(&STYLE[s], t, &a[i], &p, sg_rng((uint16_t)k, (uint32_t)i, 1), e);
                    int r = (sg_chord_root(&a[i], key)) % 12;
                    for (int j = 0; j < m; j++)
                        if ((e[j].step & 3) == 0) {
                            CHECK(e[j].note % 12 == r);
                            beats++;
                        }
                }
            }
    CHECK(beats > 1000);
    /* entropy 0: the same bar whatever vary; entropy 60: the beats' notes stay */
    {
        int differ = 0;
        for (int k = 0; k < 200; k++) {
            sg_chord_t c = {(uint8_t)(k % 7), SQ_MIN, 1};
            sg_ev_t e1[16], e2[16];
            sg_bass_par_t p1 = bpar(70, 50, 4, 1, 0, BS_MINOR_, 0, 11), p2 = p1;
            int t = k % STYLE[0].nbass, n1, n2;
            p2.vary = 977;
            n1 = sg_bass_bar(&STYLE[0], t, &c, &p1, sg_rng(5, (uint32_t)k, 1), e1);
            n2 = sg_bass_bar(&STYLE[0], t, &c, &p2, sg_rng(5, (uint32_t)k, 1), e2);
            CHECK(n1 == n2 && !memcmp(e1, e2, sizeof(sg_ev_t) * (size_t)n1));
            p1.entropy = p2.entropy = 60;
            n1 = sg_bass_bar(&STYLE[1], k % STYLE[1].nbass, &c, &p1, sg_rng(5, (uint32_t)k, 1), e1);
            n2 = sg_bass_bar(&STYLE[1], k % STYLE[1].nbass, &c, &p2, sg_rng(5, (uint32_t)k, 1), e2);
            differ += n1 != n2 || memcmp(e1, e2, sizeof(sg_ev_t) * (size_t)n1);
            for (int i = 0; i < n1; i++)
                for (int j = 0; j < n2; j++)
                    if (e1[i].step == e2[j].step && (e1[i].step & 3) == 0)
                        CHECK(e1[i].note == e2[j].note);
        }
        CHECK(differ > 40);
        printf("  entropy 60: %d of 200 bars vary loop to loop\n", differ);
    }
    printf("ok bass_roots (%d beats)\n", beats);
}

/* the choices' set of LEAP (song.c choose): the root and octaves; 2 + the fifth; 3 + the chord tones; 4..7 + the scale */
static int in_leap(int x, int leap, int rpc, int q, int key, int scale)
{
    static const int8_t QT_[NSQ][5] = {
        {0, 4, 7, -1, -1}, {0, 3, 7, -1, -1}, {0, 3, 7, 10, -1}, {0, 4, 7, 11, -1}, {0, 4, 7, 10, -1}, {0, 3, 7, 10, 14},
        {0, 2, 7, -1, -1}, {0, 5, 7, -1, -1}, {0, 7, -1, -1, -1}, {0, 4, 7, 14, -1}, {0, 4, 7, 10, 14}, {0, 3, 7, 10, 17},
        {0, 3, 6, -1, -1}};
    int r = ((x - rpc) % 12 + 12) % 12, ct = 0;
    for (int i = 0; i < 5 && QT_[q][i] >= 0; i++)
        ct |= r == QT_[q][i] % 12;
    if (r == 0)
        return 1;
    if (leap >= 2 && (r == 7 || r == 6 || r == 8))
        return 1;
    if (leap >= 3 && ct)
        return 1;
    return leap >= 4 && in_scale(x, key, scale);
}
static void t_bass_spread(void)
{
    int choices = 0, fills = 0;
    for (int s = 0; s < NSTYLE; s++)
        for (int t = 0; t < STYLE[s].nbass; t++)
            for (int k = 0; k < 300; k++) {
                sg_chord_t c = {(uint8_t)(k % 7 | (k % 5 == 0) << 3), (uint8_t)(k % NSQ), 1};
                sg_ev_t e[16];
                int key = (k * 5) % 12, sc = k % 10, intv = 1 + k % 7, oct = k % 3, dens = k % 2 ? 50 : 100;
                sg_bass_par_t p = bpar(dens, 0, intv, oct, key, sc, dens == 50 ? 80 : 0, sg_rng((uint16_t)k, 3, 2));
                int m = sg_bass_bar(&STYLE[s], t, &c, &p, sg_rng((uint16_t)k, 1, 2), e);
                int rpc = sg_chord_root(&c, key) % 12, lo = 36 + rpc, prev = lo, last = -1;
                for (int j = 0; j < m; j++) {
                    int b = STYLE[s].bas[t].step[e[j].step];
                    CHECK(e[j].step > last && e[j].len16 >= 1 && e[j].len16 <= 16 && e[j].vel >= 1 && e[j].vel <= 127);
                    last = e[j].step;
                    if (SB_GATE(b) != SBG_REST && SB_DEG(b) == SBD_OCT)   /* (M3: the template's octave always plays) */
                        CHECK(e[j].note == lo + 12);
                    if (SB_GATE(b) == SBG_REST && dens == 100) {          /* NOTES above 50: the note before or its octave */
                        CHECK(e[j].vel == 72 && ((e[j].note - prev) % 12 == 0 || e[j].note % 12 == rpc));   /* (its octave, or one OCTAVES moved) */
                        fills++;
                    } else if (SB_GATE(b) == SBG_REST || SB_DEG(b) == SBD_ANY) {   /* a choice, a passing note: LEAP's set */
                        CHECK(e[j].note >= lo && e[j].note < lo + 12 * (oct + 1));
                        CHECK(in_leap(e[j].note, intv, rpc, c.quality, key, sc));
                        choices++;
                    }
                    prev = e[j].note;
                }
            }
    CHECK(choices > 500 && fills > 1000);
    printf("ok bass_spread (%d choices in LEAP's sets; %d fills)\n", choices, fills);
    /* density thins the choices: 0 none of them, 100 all */
    {
        int on[2] = {0, 0}, any = 0;
        for (int t = 0; t < STYLE[0].nbass; t++)
            for (int i = 0; i < 16; i++)
                any += SB_GATE(STYLE[0].bas[t].step[i]) != SBG_REST && SB_DEG(STYLE[0].bas[t].step[i]) == SBD_ANY;
        for (int k = 0; k < 100; k++)
            for (int h = 0; h < 2; h++) {
                sg_chord_t c = {0, SQ_MIN, 1};
                sg_ev_t e[16];
                sg_bass_par_t p = bpar(h ? 100 : 0, h ? 0 : 100, 3, 0, 0, BS_MINOR_, 0, 1);
                for (int t = 0; t < STYLE[0].nbass; t++) {
                    int m = sg_bass_bar(&STYLE[0], t, &c, &p, sg_rng((uint16_t)k, 0, 1), e);
                    for (int j = 0; j < m; j++)
                        on[h] += SB_GATE(STYLE[0].bas[t].step[e[j].step]) != SBG_REST &&
                                 SB_DEG(STYLE[0].bas[t].step[e[j].step]) == SBD_ANY;
                }
            }
        CHECK(any > 0 && on[0] == 0 && on[1] == 100 * any);
    }
    printf("ok bass_density\n");
    /* I2: entropy's passing notes never inside a held (long, tied) note; NOTES' fills never inside a tie */
    {
        int held = 0, ties = 0;
        for (int s = 0; s < NSTYLE; s++)
            for (int t = 0; t < STYLE[s].nbass; t++)
                for (int k = 0; k < 200; k++)
                    for (int f = 0; f < 2; f++) {
                        sg_chord_t c = {(uint8_t)(k % 7), SQ_MIN, 1};
                        sg_ev_t e[16];
                        sg_bass_par_t p = bpar(f ? 100 : 50, 0, 3, 1, 0, BS_MINOR_, f ? 0 : 100, sg_rng((uint16_t)k, 5, 1));
                        int m = sg_bass_bar(&STYLE[s], t, &c, &p, sg_rng((uint16_t)k, 2, 1), e);
                        for (int j = 0; j + 1 < m; j++) {
                            int g = SB_GATE(STYLE[s].bas[t].step[e[j].step]);
                            if (SB_GATE(STYLE[s].bas[t].step[e[j].step]) == SBG_REST)
                                continue;                     /* (a passing note or a fill itself) */
                            if (!f && (g == SBG_LONG || g == SBG_TIE)) {
                                held++;
                                CHECK(SB_GATE(STYLE[s].bas[t].step[e[j + 1].step]) != SBG_REST);
                            }
                            if (f && g == SBG_TIE) {
                                ties++;
                                CHECK(SB_GATE(STYLE[s].bas[t].step[e[j + 1].step]) != SBG_REST);
                            }
                        }
                    }
        CHECK(held > 500 && ties > 100);
        printf("ok bass_held (%d held notes, %d ties)\n", held, ties);
    }
}

/* review I1: S7's knobs act on every template, and at their defaults the template plays as written. At the defaults
 * (entropy 0) every written step that is not a choice sounds its degree; NOTES 0 / 100, ANCHOR 100, LEAP 7 (with a next
 * chord) and OCTAVES 2 each change the bar on every template, for some of 64 seeds (where the written notes give a knob
 * nothing alone: LEAP and OCTAVES with NOTES 100, the added notes theirs; ANCHOR with entropy 100, its passing notes) */
static void t_bass_knobs(void)
{
    int tpls = 0, exempt = 0;
    for (int s = 0; s < NSTYLE; s++)
        for (int t = 0; t < STYLE[s].nbass; t++) {
            const sty_bass_t *b = &STYLE[s].bas[t];
            int changed[5] = {0, 0, 0, 0, 0};
            tpls++;
            for (int k = 0; k < 64; k++) {
                sg_chord_t c = {(uint8_t)(k % 7), (uint8_t)(k % 2 ? SQ_MIN : SQ_MAJ), 1};
                sg_ev_t d[16], e[16];
                sg_bass_par_t p0 = bpar(SG_NOTES_DEF, SG_ANCH_DEF, SG_LEAP_DEF, SG_OCTS_DEF, 0, BS_MINOR_, 0, 1), p;
                int nd, ne, rpc = sg_chord_root(&c, 0) % 12, lo = 36 + rpc, w = 0;
                uint32_t r = sg_rng((uint16_t)k, 4, 1);
                p0.next = (uint8_t)(1 + (rpc + 5) % 12);
                nd = sg_bass_bar(&STYLE[s], t, &c, &p0, r, d);
                for (int i = 0; i < 16; i++)       /* the defaults: as written */
                    if (SB_GATE(b->step[i]) != SBG_REST && SB_DEG(b->step[i]) != SBD_ANY) {
                        int f = 0;
                        for (int j = 0; j < nd; j++)
                            if (d[j].step == i) {
                                f = 1;
                                if (SB_DEG(b->step[i]) == SBD_ROOT)
                                    CHECK(d[j].note == lo);
                                if (SB_DEG(b->step[i]) == SBD_OCT)
                                    CHECK(d[j].note == lo + 12);
                            }
                        CHECK(f);
                        w++;
                    }
                for (int j = 0; j < nd; j++)
                    CHECK(SB_GATE(b->step[d[j].step]) != SBG_REST);   /* (nothing added) */
                {                                   /* ANCHOR below 50 leaves the written beats (it only pulls the choices);
                                                     * NOTES 25 drops the weakest first: no beat before every weaker one */
                    sg_bass_par_t q = p0;
                    int has[16] = {0}, beat_gone = 0, weak_left = 0;
                    q.anchoring = 0;
                    ne = sg_bass_bar(&STYLE[s], t, &c, &q, r, e);
                    for (int i = 0; i < 16; i++)
                        if (SB_GATE(b->step[i]) != SBG_REST && SB_DEG(b->step[i]) != SBD_ANY)
                            for (int j = 0; j < ne; j++)
                                if (e[j].step == i)
                                    for (int h = 0; h < nd; h++)
                                        if (d[h].step == i)
                                            CHECK(e[j].note == d[h].note);
                    q = p0;
                    q.density = 25;
                    ne = sg_bass_bar(&STYLE[s], t, &c, &q, r, e);
                    for (int j = 0; j < ne; j++)
                        has[e[j].step] = 1;
                    for (int i = 1; i < 16; i++)
                        if (SB_GATE(b->step[i]) != SBG_REST && SB_DEG(b->step[i]) != SBD_ANY && !SB_ACC(b->step[i])) {
                            beat_gone |= !(i & 3) && !has[i];
                            weak_left |= (i & 3) && has[i];
                        }
                    CHECK(!(beat_gone && weak_left));
                }
                for (int knob = 0; knob < 5; knob++) {
                    p = p0;
                    if (knob == 0)
                        p.density = 0;
                    if (knob == 1)
                        p.density = 100;
                    if (knob == 2)
                        p.anchoring = 100;
                    if (knob == 3)
                        p.interval = 7;
                    if (knob == 4)
                        p.octave = 2;
                    ne = sg_bass_bar(&STYLE[s], t, &c, &p, r, e);
                    if (ne == nd && !memcmp(d, e, sizeof d[0] * (size_t)nd) && knob >= 2) {   /* (nothing to act on alone) */
                        sg_ev_t f0[16];
                        int nf;
                        sg_bass_par_t q = p0;
                        if (knob == 2)
                            q.entropy = 100, q.vary = sg_rng((uint16_t)k, 8, 3);   /* (ANCHOR pulls the passing notes
                                                                                    * to the root) */
                        else
                            q.density = 100;
                        nf = sg_bass_bar(&STYLE[s], t, &c, &q, r, f0);
                        q.anchoring = p.anchoring, q.interval = p.interval, q.octave = p.octave;
                        ne = sg_bass_bar(&STYLE[s], t, &c, &q, r, e);
                        changed[knob] += ne != nf || memcmp(f0, e, sizeof e[0] * (size_t)nf) != 0;
                    } else
                        changed[knob] += ne != nd || memcmp(d, e, sizeof d[0] * (size_t)nd) != 0;
                }
                (void)w;
            }
            for (int knob = 0; knob < 5; knob++) {
                int notes = 0, rests = 0;             /* (NOTES: a one-note template has nothing to drop, step 1 being
                                                       * kept; a template of 16 notes nothing to fill) */
                for (int i = 0; i < 16; i++)
                    notes += i && SB_GATE(b->step[i]) != SBG_REST && !SB_ACC(b->step[i]), rests += SB_GATE(b->step[i]) == SBG_REST;
                int ar = 1;                           /* (ANCHOR: beats all roots, no choice step and no passing note that
                                                       * its pull could move: the bar has nothing for it; it acts on such a
                                                       * template through the progression, sg_progression's anchoring:
                                                       * t_anchoring) */
                for (int i = 0; i < 16; i++)
                    ar &= SB_GATE(b->step[i]) == SBG_REST || (SB_DEG(b->step[i]) != SBD_ANY &&
                                                               ((i & 3) || SB_DEG(b->step[i]) <= SBD_OCT));   /* (an octave stays one) */
                int nok = 1;                          /* (NOTES 100: a template resting on every beat and nowhere else is
                                                       * never on a kick step, TRB1, TEB2: nothing to fill; t_bass_nokick) */
                for (int i = 0; i < 16; i++)
                    nok &= (SB_GATE(b->step[i]) == SBG_REST) == !(i & 3);
                if ((knob == 0 && !notes) || (knob == 1 && (!rests || nok)) || (knob == 2 && ar && !changed[knob])) {
                    exempt++;
                    continue;
                }
                if (!changed[knob])
                    printf("  style %d template %d: knob %d changes nothing\n", s, t, knob);
                CHECK(changed[knob] > 0);
            }
        }
    printf("ok bass_knobs (%d templates: the defaults as written; each knob acts on each but %d cases with nothing to act "
           "on: a one-note or full rhythm for NOTES, all-root beats for ANCHOR)\n", tpls, exempt);
}

static void groove_check(int s, int f, int b, int ent, uint32_t r)
{
    sg_hit_t h[48];
    int n = sg_groove_bar(&STYLE[s], f, b, ent, r, h);
    CHECK(n >= 0 && n <= 48);
    int cells = 0;
    for (int ln = 0; ln < NSL; ln++)
        for (int st = 0; st < 16; st++)
            cells += style_cell(&STYLE[s], f, b, ln, st) != 0;
    for (int ln = SL_K; ln < NSL; ln++)           /* K and S always; the other lanes' table hits too unless the table
                                                   * alone passes the cap (M1: an ornament never takes a table hit's room) */
        for (int st = 0; st < 16; st++) {
            int c = style_cell(&STYLE[s], f, b, ln, st), found = 0;
            if (!c || (ln > SL_S && cells > 48))
                continue;
            for (int i = 0; i < n; i++)
                if (h[i].lane == ln && h[i].step == st && sg_vel_class(h[i].vel) == c)
                    found++;
            CHECK(found == 1);
        }
    for (int i = 0; i < n; i++) {
        CHECK(h[i].step < 16 && h[i].lane < NSL && h[i].vel >= 1 && h[i].vel <= 127 && h[i].tick <= 12);
        CHECK(h[i].rat == 0 || (h[i].rat >= 2 && h[i].rat <= 4));
        for (int j = 0; j < i; j++)
            CHECK(h[j].lane != h[i].lane || h[j].step != h[i].step);   /* one hit a lane a step */
    }
}
static void t_groove_skeleton(void)
{
    for (int s = 0; s < NSTYLE; s++)
        for (int f = 0; f < STYLE[s].nfam; f++)
            for (int b = 0; b < STY_NBAR; b++)
                for (int e = 0; e <= 100; e += 5)
                    for (int k = 0; k < 8; k++)
                        groove_check(s, f, b, e, sg_rng((uint16_t)(k * 13u), (uint32_t)e, 0));
    printf("ok groove_skeleton\n");
}
static void t_groove_entropy0(void)
{
    for (int s = 0; s < NSTYLE; s++)
        for (int f = 0; f < STYLE[s].nfam; f++)
            for (int b = 0; b < STY_NBAR; b++) {
                const sty_fam_t *fm = &STYLE[s].fam[f];
                sg_hit_t h[48];
                int n = sg_groove_bar(&STYLE[s], f, b, 0, sg_rng(77, 3, 0), h), cells = 0;
                for (int ln = 0; ln < NSL; ln++)
                    for (int st = 0; st < 16; st++) {
                        int c = style_cell(&STYLE[s], f, b, ln, st), found = 0;
                        cells += c != 0;
                        for (int i = 0; i < n; i++)
                            if (h[i].lane == ln && h[i].step == st) {
                                static const uint8_t V[4] = {0, SG_VEL_GHOST, SG_VEL_HIT, SG_VEL_ACCENT};
                                int sw = fm->swing_lanes >> ln & 1 ? sg_swing_tick(st, fm->swing) - 24 * st : 0;
                                found++;
                                CHECK(h[i].vel == V[c] && h[i].rat == style_ratchet(&STYLE[s], f, b, ln, st));
                                CHECK(h[i].tick == sw);
                            }
                        CHECK(found == (c != 0));
                    }
                CHECK(n == (cells < 48 ? cells : 48));
            }
    /* entropy adds: more hits on average at 100 than at 0, K pickups only on steps 11, 15, 16 */
    {
        int more = 0;
        for (int k = 0; k < 200; k++) {
            sg_hit_t h[48];
            int f = k % STYLE[0].nfam, n0 = sg_groove_bar(&STYLE[0], f, SB_A, 0, sg_rng((uint16_t)k, 0, 0), h);
            int n1 = sg_groove_bar(&STYLE[0], f, SB_A, 100, sg_rng((uint16_t)k, 0, 0), h);
            more += n1 > n0;
            for (int i = 0; i < n1; i++)
                if (h[i].lane == SL_K && !style_cell(&STYLE[0], f, SB_A, SL_K, h[i].step))
                    CHECK(h[i].step == 10 || h[i].step == 14 || h[i].step == 15);
        }
        CHECK(more > 150);
    }
    printf("ok groove_entropy0\n");
}
static void t_groove_order(void)
{
    for (int k = 0; k < 3000; k++) {
        sg_hit_t h[48];
        int s = k % NSTYLE, f = (k / NSTYLE) % STYLE[s].nfam, n = sg_groove_bar(&STYLE[s], f, k % 3, k % 101, rnd(), h), others = 0;
        for (int i = 0; i < n; i++) {
            if (h[i].lane > SL_S)
                others = 1;
            else
                CHECK(!others);
        }
    }
    printf("ok groove_order\n");
}

static void t_swing_tick(void)
{
    CHECK(sg_swing_tick(1, 50) == 24 && sg_swing_tick(1, 66) == 32 && sg_swing_tick(1, 58) == 28);
    CHECK(sg_swing_tick(0, 66) == 0 && sg_swing_tick(2, 66) == 48 && sg_swing_tick(3, 66) == 80 && sg_swing_tick(15, 50) == 360);
    CHECK(sg_swing_tick(1, 75) == 36 && sg_swing_tick(1, 99) == 36 && sg_swing_tick(1, 0) == 24);   /* (50..75 %) */
    CHECK(sg_swing_tick(-1, 60) == 0 && sg_swing_tick(16, 60) == sg_swing_tick(15, 60));
    printf("ok swing_tick\n");
}

static void t_bar_kind(void)
{
    CHECK(sg_bar_kind(7, 8, 0x44) == SB_FILL && sg_bar_kind(3, 8, 0x44) == SB_B && sg_bar_kind(0, 8, 0x44) == SB_A);
    CHECK(sg_bar_kind(15, 16, 0) == SB_FILL && sg_bar_kind(7, 16, 0) == SB_A && sg_bar_kind(3, 4, 0x44) == SB_FILL);
    CHECK(sg_bar_kind(1, 0, 0x22) == SB_B && sg_bar_kind(2, 0, 0x22) == SB_A && sg_bar_kind(-3, 8, 0x44) == SB_A);
    CHECK(sg_bar_kind(5, 0, 0x02) == SB_A);                  /* (no bar named: no variation) */
    printf("ok bar_kind\n");
}

/* no out index past its array, whatever the arguments: canaries after each array */
static void t_bounds(void)
{
    static const style_t *const none = 0;
    for (int k = 0; k < 10000; k++) {
        struct { sg_chord_t a[4]; uint8_t pad[16]; } P;
        struct { uint8_t v[4]; uint8_t pad[16]; } V;
        struct { sg_ev_t e[16]; uint8_t pad[16]; } E;
        struct { sg_hit_t h[48]; uint8_t pad[16]; } H;
        const style_t *st = k % 97 == 0 ? none : &STYLE[rnd() % NSTYLE];
        int n, key = (int)(rnd() % 40) - 10, sc = (int)(rnd() % 14) - 2;
        sg_chord_t c = {(uint8_t)rnd(), (uint8_t)rnd(), (uint8_t)rnd()};
        sg_bass_par_t p = {(uint8_t)rnd(), (uint8_t)rnd(), (uint8_t)rnd(), (uint8_t)rnd(), (uint8_t)rnd(), (uint8_t)rnd(),
                           (uint8_t)rnd(), (uint8_t)rnd(), rnd(), (uint8_t)rnd()};
        memset(&P, 0xA5, sizeof P);
        memset(&V, 0xA5, sizeof V);
        memset(&E, 0xA5, sizeof E);
        memset(&H, 0xA5, sizeof H);
        n = sg_progression(st, (int)(rnd() % 8) - 2, (uint16_t)rnd(), key, sc, (int)(rnd() % 40) - 10, (int)(rnd() % 300) - 100, P.a);
        CHECK(n >= 0 && n <= 4 && (st || n == 0));
        for (int i = 0; i < n; i++) {
            uint32_t w = sg_chord_word(&P.a[i], key, sc, (int)(rnd() % 300) - 100);
            uint8_t nt[4];
            int m = word_n(w, nt);
            CHECK(m >= 2 && m <= 4);
        }
        {
            uint32_t w = sg_chord_word(&c, key, sc, (int)(rnd() % 300) - 100);
            uint8_t nt[4];
            CHECK(word_n(w, nt) >= 2 && sg_chord_root(&c, key) >= 48 && sg_chord_root(&c, key) <= 59);
            n = sg_voicing(k & 1 ? w : rnd(), (int)(rnd() % 20) - 5, (int)(rnd() % 300) - 100, rnd(), rnd(), V.v);
            CHECK(n >= 0 && n <= 4);
            for (int i = 0; i < n; i++)
                CHECK(V.v[i] >= 1 && V.v[i] <= 127);
        }
        n = sg_bass_bar(st, (int)(rnd() % 9) - 2, k % 89 ? &c : 0, k % 83 ? &p : 0, rnd(), E.e);
        CHECK(n >= 0 && n <= 16);
        for (int i = 0; i < n; i++)
            CHECK(E.e[i].note >= 1 && E.e[i].note <= 127 && E.e[i].step < 16);
        n = sg_groove_bar(st, (int)(rnd() % 8) - 2, (int)(rnd() % 6) - 1, (int)(rnd() % 300) - 100, rnd(), H.h);
        CHECK(n >= 0 && n <= 48);
        n = sg_bass_tpl(st, (int)(rnd() % 8) - 2, (uint16_t)rnd());
        CHECK(st ? n >= 0 && n < st->nbass : n == -1);
        n = sg_bar_kind((int)rnd(), (int)(rnd() % 40) - 5, (int)(rnd() % 256));
        CHECK(n >= SB_A && n <= SB_FILL);
        for (int i = 0; i < 16; i++)
            CHECK(P.pad[i] == 0xA5 && V.pad[i] == 0xA5 && E.pad[i] == 0xA5 && H.pad[i] == 0xA5);
    }
    printf("ok bounds\n");
}

static void t_bass_tpl(void)
{
    for (int s = 0; s < NSTYLE; s++)
        for (int f = 0; f < STYLE[s].nfam; f++) {
            int any = 0, seen = 0;
            for (int t = 0; t < STYLE[s].nbass; t++)
                any |= STYLE[s].bas[t].fams >> f & 1;
            for (int k = 0; k < 64; k++) {
                int t = sg_bass_tpl(&STYLE[s], f, (uint16_t)k);
                CHECK(t >= 0 && t < STYLE[s].nbass);
                CHECK(!any || (STYLE[s].bas[t].fams >> f & 1));
                seen |= 1 << t;
                CHECK(t == sg_bass_tpl(&STYLE[s], f, (uint16_t)k));
            }
            CHECK(__builtin_popcount((unsigned)seen) >= 1);
        }
    printf("ok bass_tpl\n");
}

/* the rng: a different state for a different seed, bar or track, never 0 */
static void t_rng(void)
{
    int same = 0;
    for (uint32_t k = 0; k < 2000; k++) {
        uint32_t a = sg_rng((uint16_t)k, k / 7, (int)(k % 4));
        CHECK(a != 0);
        same += a == sg_rng((uint16_t)k, k / 7 + 1, (int)(k % 4)) || a == sg_rng((uint16_t)(k + 1), k / 7, (int)(k % 4)) ||
                a == sg_rng((uint16_t)k, k / 7, (int)(k % 4) + 1);
    }
    CHECK(same == 0);
    printf("ok rng\n");
}

/* I1: the walk in a minor tonic's scales: never a diminished chord, bVII common, the aeolian resolutions (bVII->i,
 * bVI->bVII) over their reverses; no scale's walk plays a diminished chord */
static int t_bvii_pct;
static void t_minor_walk(void)
{
    static const int MINOR[5] = {BS_MINOR_, BS_DORIAN_, BS_PHRYG_, BS_HARM_, BS_PENTA_MIN_};
    int walk = 0, dim = 0, bvii = 0, has_bvii = 0, bvii_i = 0, bvii_bvi = 0, bvi_bvii = 0, bvi_v = 0;
    for (int sc = 0; sc < 10; sc++)
        for (int s = 0; s < NSTYLE; s++)
            for (int k = 0; k < 300; k++) {
                sg_chord_t a[4];
                int n = sg_progression(&STYLE[s], -1, (uint16_t)(k * 37u + 1u), 0, sc, 4, 0, a);
                if (listed_prog(&STYLE[s], a, n) >= 0)
                    continue;
                for (int i = 0; i < n; i++)
                    CHECK(a[i].quality != SQ_DIM);
            }
    for (int mi = 0; mi < 5; mi++)
        for (int s = 0; s < NSTYLE; s++)
            for (int k = 0; k < 400; k++) {
                sg_chord_t a[4];
                int sc = MINOR[mi], n = sg_progression(&STYLE[s], -1, (uint16_t)(k * 53u + 9u), 0, sc, 4, 0, a);
                if (listed_prog(&STYLE[s], a, n) >= 0)
                    continue;
                for (int i = 0; i < n; i++) {
                    int f = a[i].root_deg, t = a[(i + 1) % n].root_deg;
                    walk++;
                    dim += a[i].quality == SQ_DIM;
                    if (sc != BS_HARM_) {             /* (harmonic minor has no subtonic: its bVII is B) */
                        has_bvii++;
                        bvii += f == (6 | 8);
                    }
                    if (sc == BS_MINOR_ && n > 1) {
                        bvii_i += f == (6 | 8) && t == 0;
                        bvii_bvi += f == (6 | 8) && t == (5 | 8);
                        bvi_bvii += f == (5 | 8) && t == (6 | 8);
                        bvi_v += f == (5 | 8) && t == 4;
                    }
                }
            }
    t_bvii_pct = bvii * 100 / (has_bvii ? has_bvii : 1);
    CHECK(dim == 0 && walk > 1000);
    CHECK(bvii * 10 >= has_bvii);
    CHECK(bvii_i > bvii_bvi && bvi_bvii > bvi_v && bvii_i > 50);
    printf("ok minor_walk (%d walk chords: %d diminished; bVII %d %%; bVII-i %d, bVII-bVI %d, bVI-bVII %d, bVI-v %d)\n",
           walk, dim, t_bvii_pct, bvii_i, bvii_bvi, bvi_bvii, bvi_v);
}

/* I3: the family filters the listed progressions (boom bap never a trap list); Berlin (techno's family 3) mostly one
 * chord; M5: no chord next to itself, an anchored cycle from I turns round (its last chord not I) */
static int t_berlin_pct;
static void t_prog_fam(void)
{
    int one = 0, bad = 0;
    for (int k = 0; k < 1000; k++) {
        sg_chord_t a[4];
        int n = sg_progression(&STYLE[0], 0, (uint16_t)(k * 11u), 0, BS_MINOR_, 4, k % 101, a), p = listed_prog(&STYLE[0], a, n);
        if (p >= 0 && !(SPH_FAMS(STYLE[0].prog[p].hdr) & 1u)) {
            int alt = 0;                              /* (a prefix shared with a boom bap list is that list) */
            for (int q = 0; q < STYLE[0].nprog; q++)
                if (SPH_FAMS(STYLE[0].prog[q].hdr) & 1u) {
                    int ok = n <= (int)SPH_N(STYLE[0].prog[q].hdr);
                    for (int i = 0; i < n && ok; i++)
                        ok = (STYLE[0].prog[q].ch[i] & 15u) == a[i].root_deg && SCH_Q(STYLE[0].prog[q].ch[i]) == a[i].quality;
                    alt |= ok;
                }
            bad += !alt;
        }
        n = sg_progression(&STYLE[5], 2, (uint16_t)(k * 11u), 0, BS_MINOR_, 4, k % 101, a);
        one += n == 1;
    }
    t_berlin_pct = one / 10;
    CHECK(bad == 0);
    CHECK(one >= 800);
    for (int s = 0; s < NSTYLE; s++)
        for (int k = 0; k < 600; k++) {
            sg_chord_t a[4];
            int sc = k % 7, n = sg_progression(&STYLE[s], k % 5 - 1, (uint16_t)(k * 29u), 0, sc, 4, k % 2 ? 100 : k % 101, a);
            for (int i = 1; i < n; i++)
                CHECK(a[i].root_deg != a[i - 1].root_deg || a[i].quality != a[i - 1].quality);
            if (k % 2 && n >= 2 && listed_prog(&STYLE[s], a, n) < 0 && a[0].root_deg == 0)
                CHECK(a[n - 1].root_deg != 0);
        }
    printf("ok prog_fam (Berlin: %d %% one chord)\n", t_berlin_pct);
}

/* Task 11 re-review, carried to Task 12: a progression of one chord is the tonic's (a pedal on bVI, techno minimal's iv: the
 * tonic), whatever the style, the scale, the seed, the length (a 1-bar progression of a longer list: its first chord, the
 * tonic too); and a template that rests on every beat (TRB1, TEB2: "never on a kick step") keeps NOTES' fills off the beats */
static void t_one_chord_tonic(void)
{
    int ones = 0, bad = 0, moved = 0;
    for (int s = 0; s < NSTYLE; s++)
        for (int k = 0; k < 2000; k++) {
            sg_chord_t a[4];
            int sc = k % 7, len = k % 3 ? 4 : 1, n = sg_progression(&STYLE[s], k % 5 - 1, (uint16_t)(k * 37u + 1118u), 0, sc, len,
                                                                   k % 101, a);
            if (n != 1)
                continue;
            ones++;
            bad += a[0].root_deg != 0 || a[0].bars != len;
            moved += len == 1 && listed_prog(&STYLE[s], a, 1) < 0;
        }
    CHECK(ones > 1000 && bad == 0);
    for (int s = 0; s < NSTYLE; s++)
        for (int t = 0; t < STYLE[s].nbass; t++) {
            const sty_bass_t *b = &STYLE[s].bas[t];
            int nok = 1;
            for (int i = 0; i < 16; i += 4)
                nok &= SB_GATE(b->step[i]) == SBG_REST;
            if (!nok)
                continue;
            for (int k = 0; k < 50; k++) {
                sg_chord_t c = {0, SQ_MIN, 1};
                sg_bass_par_t p = {100, SG_ANCH_DEF, SG_LEAP_DEF, SG_OCTS_DEF, 28, 9, 1, 0, 1, 0};
                sg_ev_t e[16];
                int n = sg_bass_bar(&STYLE[s], t, &c, &p, sg_rng((uint16_t)k, 0, 1), e);
                for (int i = 0; i < n; i++)
                    bad += !(e[i].step & 3);
            }
        }
    CHECK(bad == 0);
    printf("ok one_chord_tonic (%d one-chord progressions, all on I; %d of them not a listed one; no fill on a kick step)\n", ones,
           moved);
}

/* S16 (reshaped): three sections, a change sticks, the chance capped, recurring sections, only on a phrase's first bar,
 * replay identical */
static void t_struct_low(void)
{
    for (int s = 0; s < NSTYLE; s++)
        for (int e = 0; e <= 60; e += 5)
            for (uint32_t ph = 0; ph < 64; ph++) {
                uint16_t seed = (uint16_t)(ph * 977u + (uint32_t)e);
                int bpm = 60 + (int)(ph * 7u % 200u);
                CHECK(sg_section(seed, e, ph) == 0);
                CHECK(sg_phrase_seed(1234, seed, e, ph) == 1234);
                CHECK(sg_phrase_family(&STYLE[s], 0, seed, bpm, e, ph) == style_family(&STYLE[s], 0, seed, bpm));
            }
    printf("ok struct_low\n");
}
static int t_sect_pct[3], t_sect_chg, t_sect_run10;
static void t_struct_high(void)
{
    int cnt[3] = {0, 0, 0}, chg = 0, all = 0, back = 0, runs = 0, runlen = 0, fchg = 0, inband_bad = 0;
    for (uint32_t k = 0; k < 500; k++) {
        uint16_t seed = (uint16_t)(k * 131u + 7u);
        int prev = 0, run = 0, left = 0;
        CHECK(sg_section(seed, 100, 0) == 0);
        for (uint32_t ph = 1; ph < 64; ph++) {
            int sc = sg_section(seed, 100, ph);
            CHECK(sc >= 0 && sc < SG_NSECT);
            cnt[sc]++;
            all++;
            if (sc != prev) {
                chg++;
                runs++;
                runlen += run;
                run = 0;
                left |= sc != 0;
                back += left && sc == 0;
            }
            run++;
            prev = sc;
        }
        for (int s = 0; s < NSTYLE; s++)             /* the family: in the tempo's band only; a pin holds */
            for (uint32_t ph = 0; ph < 16; ph++) {
                int bpm = STYLE[s].bpm_def, f = sg_phrase_family(&STYLE[s], 0, seed, bpm, 100, ph);
                const sty_fam_t *fm = &STYLE[s].fam[f];
                int base = style_family(&STYLE[s], 0, seed, bpm);
                fchg += f != base;
                inband_bad += f != base && (bpm < fm->bpm_lo || bpm > fm->bpm_hi || (fm->flags & STF_PIN));
                CHECK(sg_phrase_family(&STYLE[s], 1, seed, bpm, 100, ph) == 0);
            }
    }
    for (int i = 0; i < 3; i++)
        t_sect_pct[i] = cnt[i] * 100 / all;
    t_sect_chg = chg * 100 / all;
    t_sect_run10 = runs ? runlen * 10 / runs : 0;
    CHECK(cnt[1] > all / 10 && cnt[2] > all / 10 && cnt[0] > all / 5);   /* B and C recur; home stays the likeliest */
    CHECK(chg * 100 < all * 40);                     /* at most ~38 % of phrases change (never every phrase) */
    CHECK(back > 200);                               /* home comes back */
    CHECK(runlen > runs * 2);                        /* a section sticks: runs of more than two phrases on average */
    CHECK(inband_bad == 0 && fchg > 0);
    printf("ok struct_high (entropy 100: home %d %%, B %d %%, C %d %%; %d %% of phrases change; mean run %d.%d phrases)\n",
           t_sect_pct[0], t_sect_pct[1], t_sect_pct[2], t_sect_chg, t_sect_run10 / 10, t_sect_run10 % 10);
    /* the chance rises with entropy */
    {
        int c75 = 0, c100 = 0;
        for (uint32_t k = 0; k < 300; k++)
            for (uint32_t ph = 1; ph < 32; ph++) {
                c75 += sg_section((uint16_t)k, 75, ph) != sg_section((uint16_t)k, 75, ph - 1);
                c100 += sg_section((uint16_t)k, 100, ph) != sg_section((uint16_t)k, 100, ph - 1);
            }
        CHECK(c75 > 0 && c75 < c100);
    }
}
/* a scene from its start, bar by bar, twice: the same; the structure moves only on a structural phrase's first bar
 * (sg_phrase_len: max(progression length, fill every)) */
static void t_struct_replay(void)
{
    CHECK(sg_phrase_len(4, 8) == 8 && sg_phrase_len(4, 0) == 4 && sg_phrase_len(2, 16) == 16 && sg_phrase_len(0, 0) == 1);
    for (int s = 0; s < NSTYLE; s++)
        for (int len = 1; len <= 4; len *= 2)
            for (int fe = 0; fe <= 8; fe += 4) {
                uint16_t ps[2][96];
                int fs[2][96], pl = sg_phrase_len(len, fe);
                for (int run = 0; run < 2; run++)
                    for (int bar = 0; bar < 96; bar++) {
                        uint32_t ph = (uint32_t)(bar / pl);
                        ps[run][bar] = sg_phrase_seed(777, 4242, 90, ph);
                        fs[run][bar] = sg_phrase_family(&STYLE[s], 0, 4242, STYLE[s].bpm_def, 90, ph);
                    }
                CHECK(!memcmp(ps[0], ps[1], sizeof ps[0]) && !memcmp(fs[0], fs[1], sizeof fs[0]));
                for (int bar = 1; bar < 96; bar++)
                    if (bar % pl)
                        CHECK(ps[0][bar] == ps[0][bar - 1] && fs[0][bar] == fs[0][bar - 1]);
            }
    printf("ok struct_replay\n");
}


/* ------------------------------------------------------------------------------- S17: the melodic lead (Task 16b) --- */
/* the lead's parameters as the player gives them: style sty's lead (its role, or role when > 0), chord word w, key, scale */
static sg_lead_par_t lp_of(int sty, int role, uint32_t w, int key, int scale, int ent, int bar, int plen)
{
    const sty_lead_t *ld = &STYLE[sty].ld;
    sg_lead_par_t p;
    memset(&p, 0, sizeof p);
    p.role = (uint8_t)(role ? role : ld->role);
    p.grid = ld->grid;
    p.density = ld->density;
    p.rest = ld->rest;
    p.bars = ld->bars;
    p.key = (uint8_t)key;
    p.scale = (uint8_t)scale;
    p.low = 72;
    p.entropy = (uint8_t)ent;
    p.bar = (uint8_t)bar;
    p.plen = (uint8_t)plen;
    p.chord = w;
    p.vary = 12345u + (uint32_t)bar * 7919u;
    return p;
}
static uint32_t lw_tonic(int key, int scale)          /* the tonic's chord word (the conductor's, complexity 40) */
{
    sg_chord_t c = {0, (uint8_t)(TS_SCALE[harm_scale(scale)] >> 3 & 1 ? SQ_MIN : SQ_MAJ), 1};
    return sg_chord_word(&c, key, scale, 40);
}
static int ev_same(const sg_ev_t *a, int na, const sg_ev_t *b, int nb)
{
    if (na != nb)
        return 0;
    for (int i = 0; i < na; i++)
        if (a[i].step != b[i].step || a[i].note != b[i].note || a[i].vel != b[i].vel || a[i].len16 != b[i].len16)
            return 0;
    return 1;
}
static int ev_rhythm_same(const sg_ev_t *a, int na, const sg_ev_t *b, int nb)
{
    if (na != nb)
        return 0;
    for (int i = 0; i < na; i++)
        if (a[i].step != b[i].step || a[i].len16 != b[i].len16)
            return 0;
    return 1;
}
static int ev_ok(const sg_ev_t *e, int n)              /* the events well formed: in step order, lengths 1..16, notes 1..127 */
{
    for (int i = 0; i < n; i++) {
        if (e[i].step > 15 || e[i].len16 < 1 || e[i].len16 > 16 || e[i].note < 1 || e[i].note > 127 || e[i].vel < 1 ||
            e[i].vel > 127 || (i && e[i].step <= e[i - 1].step))
            return 0;
    }
    return n >= 0 && n <= 16;
}
static int ev_tied(const sg_ev_t *e, int n, int i)     /* event i slides into the next (its length past the next's start) */
{
    return i + 1 < n && e[i].step + e[i].len16 > e[i + 1].step;
}
/* the role shapes (entropy 0, the tonic's chord): MOTIF density / 30 + 1 notes a bar (+ 1 by the seed: 2..4) with rests
 * (hip hop's 8th grid: even steps; house's sparse 16ths); RIFF (techno) the same bar every bar but the phrase's last, which
 * differs; 303 a 16th line (most steps), accented, sliding, jumping octaves */
static void t_lead_shape(void)
{
    int mot_n = 0, mot_bars = 0, mot_bad = 0, odd = 0, held_all = 0, house_bad = 0, call_ans = 0;
    int riff_bad = 0, riff_end = 0, riff_n = 0, r303_n = 0, r303_bars = 0, acc = 0, acc_bars = 0, slid = 0, jump = 0, bad = 0;
    uint32_t w = lw_tonic(9, BS_MINOR_);
    sg_ev_t e[16], f[16];
    CHECK(STYLE[ST_HIPHOP].ld.role == SLR_MOTIF && STYLE[ST_HIPHOP].ld.grid == SLG_8TH && STYLE[ST_TECHNO].ld.role == SLR_RIFF);
    for (int sd = 0; sd < 200; sd++) {
        for (int b = 0; b < 8; b++) {
            sg_lead_par_t p = lp_of(ST_HIPHOP, 0, w, 9, BS_MINOR_, 0, b, 8);
            int n = sg_lead_bar((uint16_t)(sd * 37 + 1), &p, e), held = 0;
            bad += !ev_ok(e, n);
            mot_bad += n < 2 || n > 3;                 /* (density 40: 40 / 30 + 1, + 1 by the seed) */
            mot_n += n;
            mot_bars++;
            for (int i = 0; i < n; i++)
                odd += e[i].step & 1, held += e[i].len16;
            held_all += held >= 16;                  /* (rests: never a bar without one) */
            p = lp_of(ST_HOUSE, 0, w, 9, BS_DORIAN_, 0, b, 8);
            n = sg_lead_bar((uint16_t)(sd * 37 + 1), &p, f);
            house_bad += n != 2 || !ev_ok(f, n);         /* (density 25: 2) */
        }
        {                                            /* (the answer is not the call) */
            sg_lead_par_t p0 = lp_of(ST_HIPHOP, 0, w, 9, BS_MINOR_, 0, 0, 8), p1 = lp_of(ST_HIPHOP, 0, w, 9, BS_MINOR_, 0, 1, 8);
            int n0 = sg_lead_bar((uint16_t)(sd * 37 + 1), &p0, e), n1 = sg_lead_bar((uint16_t)(sd * 37 + 1), &p1, f);
            call_ans += !ev_same(e, n0, f, n1);
        }
        {                                            /* RIFF: every bar the first's, the phrase's last another */
            sg_lead_par_t p = lp_of(ST_TECHNO, 0, w, 9, BS_MINOR_, 0, 0, 8);
            int n0 = sg_lead_bar((uint16_t)(sd * 53 + 3), &p, e), n;
            riff_n += n0;
            riff_bad += n0 < 4 || n0 > 12 || !ev_ok(e, n0);
            for (int b = 1; b < 8; b++) {
                p = lp_of(ST_TECHNO, 0, w, 9, BS_MINOR_, 0, b, 8);
                n = sg_lead_bar((uint16_t)(sd * 53 + 3), &p, f);
                if (b < 7)
                    riff_bad += !ev_same(e, n0, f, n);
                else
                    riff_end += !ev_same(e, n0, f, n);
            }
        }
        for (int b = 0; b < 4; b++) {                /* 303 (techno's minimal): 16ths, accents, slides, octave jumps */
            sg_lead_par_t p = lp_of(ST_TECHNO, SLR_303, w, 9, BS_MINOR_, 0, b, 4);
            int n = sg_lead_bar((uint16_t)(sd * 71 + 5), &p, e), a = 0, lo = 127, hi = 0, sl = 0;
            bad += !ev_ok(e, n);
            r303_n += n;
            r303_bars++;
            for (int i = 0; i < n; i++) {
                a += e[i].vel >= 110;
                sl += ev_tied(e, n, i);
                lo = e[i].note < lo ? e[i].note : lo;
                hi = e[i].note > hi ? e[i].note : hi;
            }
            acc += a;
            acc_bars += a >= 1 && a <= 8;
            slid += sl > 0;
            jump += hi - lo >= 12;
        }
    }
    CHECK(bad == 0);
    CHECK(mot_bad == 0 && odd == 0 && held_all == 0 && house_bad == 0);
    CHECK(mot_n > 2 * mot_bars && mot_n < 3 * mot_bars);   /* (both counts drawn) */
    CHECK(call_ans >= 160);                          /* (of 200) */
    CHECK(riff_bad == 0 && riff_end >= 180);
    CHECK(r303_n >= 11 * r303_bars && acc_bars >= r303_bars * 9 / 10 && slid >= r303_bars / 2 && jump >= r303_bars / 4);
    printf("ok lead_shape (MOTIF %d.%d notes a bar; RIFF %d.%d, its phrase end another in %d of 200; 303 %d.%d, accents %d.%d, "
           "slides in %d %%, octave jumps in %d %% of bars)\n", mot_n / mot_bars, mot_n * 10 / mot_bars % 10, riff_n / 200,
           riff_n / 20 % 10, riff_end, r303_n / r303_bars, r303_n * 10 / r303_bars % 10, acc / r303_bars, acc * 10 / r303_bars % 10,
           slid * 100 / r303_bars, jump * 100 / r303_bars);
}
/* in the scale 100 % (or a borrowed chord's own tone), never a semitone against a chord tone, steps 1 and 9 a chord tone
 * (where the chord has one in the scale), in the register (MOTIF, RIFF from the line, 72; the 303 from 48): every style's
 * lead and every melodic role, all ten scales, every key, the progressions' chords, entropy 0 and 100 */
static void t_lead_scale(void)
{
    long notes = 0, out = 0, strong = 0, sbad = 0, reg = 0, fwd = 0, clash = 0, borrowed = 0;
    for (int sty = 0; sty < NSTYLE; sty++)
        for (int role = SLR_MOTIF; role <= SLR_303; role++) {
            if (role == SLR_ARP)
                continue;
            for (int scale = 0; scale < 10; scale++)
                for (int key = 0; key < 12; key++)
                    for (int sd = 0; sd < 6; sd++) {
                        sg_chord_t c[4];
                        uint16_t seed = (uint16_t)(sd * 1009 + key * 31 + scale * 7 + sty);
                        int np = sg_progression(&STYLE[sty], 0, seed, key, scale, 4, 50, c);
                        for (int ent = 0; ent <= 100; ent += 100)
                            for (int b = 0, ci = 0, at = 0; b < 8 && np; b++) {
                                sg_ev_t e[16];
                                int bi = b % 4, n, nci;
                                uint32_t w;
                                unsigned pcs = 0, inpc = 0;
                                sg_lead_par_t p;
                                for (ci = 0, at = 0; ci < np - 1 && bi >= at + c[ci].bars; ci++)
                                    at += c[ci].bars;
                                nci = ci;
                                if (bi + 1 >= at + c[ci].bars)
                                    nci = (ci + 1) % np;
                                w = sg_chord_word(&c[ci], key, scale, 40);
                                p = lp_of(sty, role, w, key, scale, ent, b, 8);
                                p.next = nci != ci ? (uint8_t)(sg_chord_root(&c[nci], key) % 12 + 1) : 0;
                                n = sg_lead_bar(seed, &p, e);
                                for (int k = 0; k < 4; k++)
                                    if (w >> (8 * k) & 255u) {
                                        pcs |= 1u << (w >> (8 * k) & 255u) % 12u;
                                        inpc |= in_scale((int)(w >> (8 * k) & 255u), key, scale) ? 1u : 0u;
                                    }
                                fwd += !ev_ok(e, n);
                                for (int i = 0; i < n; i++) {
                                    int lo = role == SLR_303 ? 72 - 24 : 72, pc = e[i].note % 12;
                                    notes++;
                                    out += !in_scale(e[i].note, key, scale) && !(pcs >> pc & 1u);
                                    borrowed += !in_scale(e[i].note, key, scale) && (pcs >> pc & 1u);
                                    clash += (pcs >> (pc + 1) % 12 & 1u) || (pcs >> (pc + 11) % 12 & 1u);
                                    reg += e[i].note < lo - 4 || e[i].note > lo + 14 + 4 + (role == SLR_303) * 12;
                                    if (e[i].step == 0 || e[i].step == 8) {
                                        strong++;
                                        sbad += inpc && !(pcs >> (e[i].note % 12) & 1u);
                                    }
                                }
                            }
                    }
        }
    CHECK(notes > 100000 && out == 0 && sbad == 0 && reg == 0 && fwd == 0 && strong > notes / 8 && clash == 0);
    printf("ok lead_scale (%ld notes: %ld outside the scale but a borrowed chord's tones (%ld), %ld a semitone against the "
           "chord, %ld of %ld on steps 1 and 9 not a chord tone, %ld out of the register)\n", notes, out, borrowed, clash, sbad,
           strong, reg);
}
/* entropy 0: the motif repeats exactly every motif cycle (hip hop's 2 bars) over a chord; the same inputs, the same bar; a new
 * section's seed (sg_section_seed) a new motif; entropy varies the bars from vary, more at 100 than at 30, none at 0 */
static void t_lead_repeat(void)
{
    int rep_bad = 0, det_bad = 0, sect_new = 0, v0 = 0, v30 = 0, v100 = 0, tot = 0, sect_rhythm = 0;
    uint32_t w = lw_tonic(2, BS_DORIAN_);
    for (int sd = 0; sd < 200; sd++) {
        uint16_t seed = (uint16_t)(sd * 211 + 9);
        sg_ev_t a[8][16], b[16];
        int na[8], nb;
        for (int bar = 0; bar < 8; bar++) {
            sg_lead_par_t p = lp_of(ST_HIPHOP, 0, w, 2, BS_DORIAN_, 0, bar, 8);
            na[bar] = sg_lead_bar(seed, &p, a[bar]);
            nb = sg_lead_bar(seed, &p, b);
            det_bad += !ev_same(a[bar], na[bar], b, nb);
            if (bar >= 2)
                rep_bad += !ev_same(a[bar], na[bar], a[bar % 2], na[bar % 2]);
        }
        {
            int diff = 0, rdiff = 0;
            for (int bar = 0; bar < 2; bar++) {
                sg_lead_par_t p = lp_of(ST_HIPHOP, 0, w, 2, BS_DORIAN_, 0, bar, 8);
                nb = sg_lead_bar(sg_section_seed(seed, 1 + (sd & 1)), &p, b);
                diff |= !ev_same(a[bar], na[bar], b, nb);
                rdiff |= !ev_rhythm_same(a[bar], na[bar], b, nb);
            }
            sect_new += diff;
            sect_rhythm += rdiff;
        }
        for (int bar = 0; bar < 8; bar++) {
            for (int ent = 0; ent <= 100; ent += ent ? 70 : 30) {
                sg_lead_par_t p = lp_of(ST_HIPHOP, 0, w, 2, BS_DORIAN_, ent, bar, 8), q = p;
                sg_ev_t x[16], y[16];
                int nx_, ny;
                q.vary = p.vary * 2654435761u + 77u;
                nx_ = sg_lead_bar(seed, &p, x);
                ny = sg_lead_bar(seed, &q, y);
                if (ent == 0)
                    v0 += !ev_same(x, nx_, y, ny) || !ev_same(x, nx_, a[bar], na[bar]);
                else if (ent == 30)
                    v30 += !ev_same(x, nx_, y, ny);
                else
                    v100 += !ev_same(x, nx_, y, ny);
            }
            tot++;
        }
    }
    CHECK(det_bad == 0 && rep_bad == 0 && v0 == 0);
    CHECK(sect_new >= 190 && sect_rhythm >= 120);
    CHECK(v30 > 0 && v100 > v30 && v100 >= tot / 2);
    printf("ok lead_repeat (the motif repeats; a section's seed a new motif in %d of 200, a new rhythm in %d; entropy varies "
           "%d %% of bars at 30, %d %% at 100)\n", sect_new, sect_rhythm, v30 * 100 / tot, v100 * 100 / tot);
}
/* a borrowed chord (V in A minor: E G# B D): never a semitone against its tones, so the scale's G becomes its G#; the
 * contour (arch, rise, fall: all three drawn); a motif lands on step 1 or 9 every cycle; the answer ends on the root */
static void t_lead_contour(void)
{
    uint32_t e7 = 52u | 56u << 8 | 59u << 16 | 62u << 24, am = lw_tonic(9, BS_MINOR_);
    int clash = 0, gs = 0, g = 0, rise = 0, fall = 0, arch = 0, nostrong = 0, ans = 0, ansroot = 0;
    for (int sd = 0; sd < 300; sd++)
        for (int role = SLR_MOTIF; role <= SLR_303; role++) {
            sg_ev_t e[16], f[16];
            sg_lead_par_t p;
            int n, nf;
            if (role == SLR_ARP)
                continue;
            for (int ent = 0; ent <= 100; ent += 50) {
                p = lp_of(ST_TECHNO, role, e7, 9, BS_MINOR_, ent, sd % 8, 8);
                n = sg_lead_bar((uint16_t)(sd * 13 + 1), &p, e);
                for (int i = 0; i < n; i++) {
                    int pc = e[i].note % 12;
                    clash += pc == 0 || pc == 1 || pc == 3 || pc == 5 || pc == 7 || pc == 9 || pc == 10;   /* (by E G# B D) */
                    gs += pc == 8;
                    g += pc == 7;
                }
            }
            if (role != SLR_MOTIF)
                continue;
            p = lp_of(ST_HIPHOP, 0, am, 9, BS_MINOR_, 0, 0, 8);   /* (the call and the answer over the tonic) */
            n = sg_lead_bar((uint16_t)(sd * 13 + 1), &p, e);
            p.bar = 1;
            nf = sg_lead_bar((uint16_t)(sd * 13 + 1), &p, f);
            {
                int st = 0;
                for (int i = 0; i < n; i++)
                    st |= e[i].step == 0 || e[i].step == 8;
                nostrong += !st;
            }
            if (n >= 1 && nf >= 1) {                 /* (the contour over the two bars: first note, the highest, the last) */
                int a = e[0].note, z = f[nf - 1].note, top = 0, mid;
                for (int i = 0; i < n; i++)
                    top = e[i].note > top ? e[i].note : top;
                for (int i = 0; i < nf; i++)
                    top = f[i].note > top ? f[i].note : top;
                mid = top > a && top > z;
                rise += z > a && !mid;
                fall += z < a && !mid;
                arch += mid;
            }
            if (nf && f[nf - 1].step > 8)
                ans++, ansroot += f[nf - 1].note % 12 == 9;
        }
    CHECK(clash == 0 && gs > 100 && g == 0);
    CHECK(nostrong == 0);
    CHECK(rise > 30 && fall > 30 && arch > 30);
    CHECK(ans > 50 && ansroot == ans);
    printf("ok lead_contour (over V in minor: %d G#, 0 G, 0 semitones; motifs rise %d, fall %d, arch %d of 300; every call on step "
           "1 or 9; %d answers ending on the root)\n", gs, rise, fall, arch, ans);
}
/* nothing for another role or no chord; any parameters: well formed */
static void t_lead_bounds(void)
{
    sg_ev_t e[16];
    uint32_t w = lw_tonic(0, BS_MAJOR_);
    sg_lead_par_t p = lp_of(ST_HIPHOP, 0, w, 0, BS_MAJOR_, 0, 0, 8);
    CHECK(sg_lead_bar(1, &p, e) > 0);
    p.role = SLR_ARP;
    CHECK(sg_lead_bar(1, &p, e) == 0);
    p.role = SLR_NONE;
    CHECK(sg_lead_bar(1, &p, e) == 0);
    p.role = 9;
    CHECK(sg_lead_bar(1, &p, e) == 0);
    p = lp_of(ST_HIPHOP, 0, 0, 0, BS_MAJOR_, 0, 0, 8);
    CHECK(sg_lead_bar(1, &p, e) == 0);
    CHECK(sg_lead_bar(1, 0, e) == 0);
    for (uint32_t k = 0; k < 3000; k++) {
        sg_lead_par_t q;
        uint32_t r = rnd();
        int n;
        memset(&q, 0, sizeof q);
        q.role = (uint8_t)(SLR_MOTIF + r % 4u);
        q.grid = (uint8_t)(rnd() % 5u);
        q.density = (uint8_t)rnd();
        q.rest = (uint8_t)rnd();
        q.bars = (uint8_t)rnd();
        q.key = (uint8_t)rnd();
        q.scale = (uint8_t)rnd();
        q.low = (uint8_t)rnd();
        q.entropy = (uint8_t)rnd();
        q.bar = (uint8_t)rnd();
        q.plen = (uint8_t)rnd();
        q.next = (uint8_t)rnd();
        q.chord = rnd() & 0x7F7F7F7Fu;
        q.vary = rnd();
        n = sg_lead_bar((uint16_t)rnd(), &q, e);
        CHECK(ev_ok(e, n));
    }
    printf("ok lead_bounds\n");
}

int main(void)
{
    t_rng();
    t_prog_seed_diversity();
    t_prog_in_key();
    t_anchoring();
    t_prog_functional();
    t_minor_walk();
    t_prog_fam();
    t_style_habit();
    t_voicing_leading();
    t_bass_roots();
    t_bass_spread();
    t_bass_knobs();
    t_one_chord_tonic();
    t_bass_tpl();
    t_groove_skeleton();
    t_groove_entropy0();
    t_groove_order();
    t_swing_tick();
    t_bar_kind();
    t_bounds();
    t_struct_low();
    t_struct_high();
    t_struct_replay();
    t_lead_shape();
    t_lead_scale();
    t_lead_repeat();
    t_lead_contour();
    t_lead_bounds();
    if (fails) {
        printf("song_test: %d FAILED\n", fails);
        return 1;
    }
    printf("song_test: all passed\n");
    return 0;
}
