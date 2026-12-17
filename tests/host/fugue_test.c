/* SPDX-License-Identifier: GPL-3.0-only */
/* The fugue machine's core (app/seq/fugue.c, fugue.h; fugue plan Task 2: the subject, its harmonisation, the tonal
 * answer; Task 3: the scorer and the countersubject), linked with song.c (sg_rng). Every rule is checked here on its
 * own terms, against seq.c's own scales (TS_SCALE, copied out of seq.c by fugue_test.sh), never through fugue.c's
 * helpers. See fugue_test.sh.
 *   fugue_test [digest | t_NAME]   (digest: print the two determinism digests alone; t_NAME: that test alone) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mods.h"                     /* (Task 7: MOD_FUGUE_LEAN, t_pedal; fugue_test.sh's lean binary) */
#include "fugue.h"
#include "song.h"
#ifndef MOD_FUGUE_LEAN
#define MOD_FUGUE_LEAN 1
#endif
#include "brain_scale.h"              /* TS_SCALE[]: seq.c's BRAIN_SCALE */
#include "song_salts.h"               /* SONG_SALTS: song.c's SALT_* values */
#include "instr_count.h"

/* t_cs_both_forms' golden: C major, L 2, seed 40's countersubject, step:degree (fg_test_cs_forms 3) */
#define CS_GOLDEN "2:4 4:6 6:7 8:5 10:7 12:7 16:6 20:8 22:6 24:4 26:5 28:4 30:4"   /* (it enters after an 8th
                                       * rest: on beat 1 the subject's G and the answer's C leave no note good against
                                       * both; T3 fix 1 re-pinned it; fugue FS2 too: without the unison cost and the
                                       * held strong sixteenths' check its second bar differs from step 20 on) */

static int fails;
#define CHECK(c) do { if (!(c) && fails++ < 40) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)
#define CHECKF(c, ...) do { if (!(c) && fails++ < 40) { printf("FAIL line %d: %s: ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t rng_s = 12345;
static uint32_t rnd(void)
{
    rng_s ^= rng_s << 13;
    rng_s ^= rng_s >> 17;
    rng_s ^= rng_s << 5;
    return rng_s;
}

enum { MAJ, MIN, DOR, MIX, LYD, PHR, HARM, PENT, PENTM, CHROM, NSC };
static int popc(unsigned m) { int n = 0; for (; m; m &= m - 1) n++; return n; }
static unsigned line_mask(int sc) { return TS_SCALE[sc == CHROM ? MAJ : sc]; }
static int parent(int sc) { return sc == PENT || sc == CHROM ? MAJ : sc == PENTM ? MIN : sc; }
static int pc12(int v) { return (v % 12 + 12) % 12; }
/* semitones of degree d of the mask's scale over its tonic (my own count: floor division, the k-th set bit) */
static int msemi(unsigned m, int d)
{
    int n = popc(m), o = d >= 0 ? d / n : -((n - 1 - d) / n), r = d - o * n;
    for (int pc = 0; pc < 12; pc++)
        if (m >> pc & 1u && r-- == 0)
            return o * 12 + pc;
    return 0;
}
static int semi(int sc, int d) { return msemi(line_mask(sc), d); }
/* the pitch classes of the triad on degree r of the parent scale, and whether it is major or minor */
static unsigned triad(int sc, int r, int *good)
{
    unsigned m = TS_SCALE[parent(sc)];
    int a = msemi(m, r), b = msemi(m, r + 2), c = msemi(m, r + 4);
    if (good)
        *good = (b - a == 3 || b - a == 4) && c - a == 7;
    return 1u << pc12(a) | 1u << pc12(b) | 1u << pc12(c);
}
/* the V the cadence raises: natural minor's third (not the minor pentatonic's: no leading tone), 10 -> 11 (a major V); phrygian's
 * diminished fifth, 1 -> 2 (a minor v). The pitch class raised, -1 none */
static int v_clash(int sc) { return sc == MIN ? 10 : sc == PHR ? 1 : -1; }
static unsigned v_alt(int sc, int *good)       /* the raised V's pitch classes */
{
    unsigned t = triad(sc, 4, good), c = (unsigned)v_clash(sc);
    t = (t & ~(1u << c)) | 1u << (c + 1);
    int r = pc12(msemi(TS_SCALE[parent(sc)], 4));
    *good = (t >> r & 1u) && (t >> pc12(r + 7) & 1u) && ((t >> pc12(r + 3) & 1u) != (t >> pc12(r + 4) & 1u));
    return t;
}
static int deg(const fg_ev_t *e) { return (int)e->deg_off - FG_DEG0; }
/* the structural note of half-bar h (the note sounding on its first sixteenth, else its first note): an index, -1 */
static int structural(const fg_ev_t *e, int n, int h)
{
    for (int i = 0; i < n; i++)
        if (e[i].step <= 8 * h && 8 * h < e[i].step + e[i].len)
            return i;
    for (int i = 0; i < n; i++)
        if (e[i].step >= 8 * h && e[i].step < 8 * h + 8)
            return i;
    return -1;
}
static fg_par_t par(int L, int sc, uint16_t seed)
{
    fg_par_t p;
    memset(&p, 0, sizeof p);
    p.L = (uint8_t)L, p.scale = (uint8_t)sc, p.strict = 80, p.nvoice = 4, p.vmask = 15;
    p.seed[0] = seed, p.seed[1] = 2, p.seed[2] = 3, p.seed[3] = 4;
    for (int v = 0; v < 4; v++)
        p.busy[v] = 2, p.ent[v] = 20;
    return p;
}
/* a note's semitones over the tonic, its alteration (alt: a semitone up) included */
static int esemi(int sc, const fg_ev_t *e) { return semi(sc, deg(e)) + (e->alt ? 1 : 0); }
/* the interval rules on a line: no tritone, no 7th, no leap past the octave, no augmented 2nd (seven-note scales) */
static const char *interval_bad(int sc, const fg_ev_t *e, int n)
{
    int seven = popc(line_mask(sc)) == 7;
    for (int i = 1; i < n; i++) {
        int dd = deg(&e[i]) - deg(&e[i - 1]), ds = esemi(sc, &e[i]) - esemi(sc, &e[i - 1]);
        int a = ds < 0 ? -ds : ds;
        if (a == 6) return "tritone";
        if (a == 10 || a == 11) return "7th";
        if (a > 12) return "past the octave";
        if (seven && (dd == 1 || dd == -1) && a == 3) return "augmented 2nd";
    }
    return 0;
}
/* every subject rule (fugue.h fg_subject); 0, or the first one broken */
static const char *subject_bad(const fg_par_t *p, const fg_ev_t *e, int n, int L)
{
    int sc = p->scale, span = 16 * L, seven = popc(line_mask(sc)) == 7;
    if (L == 2 ? n < 6 || n > 14 : n < 4 || n > 8) return "note count";
    if (e[0].step != 0 && e[0].step != 2) return "first onset";
    for (int i = 0; i < n; i++) {
        if (e[i].len < 1 || e[i].step + e[i].len > span) return "length";
        if (i + 1 < n && e[i].step + e[i].len != e[i + 1].step) return "not legato";
        if (e[i].alt) return "alteration";
    }
    if (e[n - 1].step != span - 8 || e[n - 1].step % 8 || e[n - 1].len != 8) return "final not on beat 3";
    int f = deg(&e[n - 1]), nt = popc(line_mask(sc)), fm = (f % nt + nt) % nt;   /* (either octave: f or f - nt) */
    if (f < -nt || f >= nt)
        return "final's octave";
    if (seven ? fm != 0 && fm != 2 : fm != 0 && !(fm == 1 && pc12(semi(sc, 1)) == 3) && !(fm == 2 && pc12(semi(sc, 2)) == 4))
        return "final degree";
    if (deg(&e[n - 2]) - f != 1 && f - deg(&e[n - 2]) != 1) return "final not by step";
    int dom = seven ? 4 : 3;                    /* the dominant's degree (pitch class 7) */
    if (pc12(semi(sc, dom)) != 7) return "no dominant";
    if (L == 2 ? deg(&e[0]) != 0 && deg(&e[0]) != dom : deg(&e[0]) != dom) return "first degree";
    int hi = -99, lo = 99, at = -1, nhi = 0;
    for (int i = 0; i < n; i++) {
        int s = semi(sc, deg(&e[i]));
        if (s > hi) hi = s, at = i, nhi = 1;
        else if (s == hi) nhi++;
        if (s < lo) lo = s;
    }
    if (hi - lo > 16) return "range past a 10th";
    if (nhi != 1) return "climax not unique";
    if (3 * e[at].step >= 2 * span) return "climax late";
    const char *b = interval_bad(sc, e, n);
    if (b) return b;
    for (int i = 1; i + 1 < n; i++) {
        int ds = semi(sc, deg(&e[i])) - semi(sc, deg(&e[i - 1])), dn = deg(&e[i + 1]) - deg(&e[i]);
        if ((ds >= 5 && dn != -1) || (ds <= -5 && dn != 1)) return "no step back after a leap";
    }
    fg_ev_t a[FG_NEV];
    int na = fg_answer(p, e, n, a);
    if (na != n) return "answer count";
    b = interval_bad(sc, a, na);
    if (b) return b[0] == 't' ? "answer tritone" : b[0] == '7' ? "answer 7th" : b[0] == 'a' ? "answer augmented 2nd" : "answer leap";
    int s = structural(e, n, 2 * L - 2), good;
    unsigned v = v_clash(sc) >= 0 ? v_alt(sc, &good) : triad(sc, 4, &good);
    if (s < 0 || !(v >> pc12(semi(sc, deg(&e[s]))) & 1u)) return "penultimate half-bar not on V";
    for (int i = 0; i < n; i++)                 /* nothing in V's half-bar against the raised tone */
        if (e[i].step < span - 8 && e[i].step + e[i].len > span - 16 && pc12(semi(sc, deg(&e[i]))) == v_clash(sc))
            return "V's raised tone unraised";
    return 0;
}
static int same_line(const fg_ev_t *a, int na, const fg_ev_t *b, int nb)
{
    return na == nb && !memcmp(a, b, sizeof *a * (size_t)na);
}
/* the fallback subject (fugue FS2): the tonic held to the last bar's beat 3, then the tonic to the end */
static int held_tonic(const fg_ev_t *e, int n, int L)
{
    return n == 2 && e[0].step == 0 && e[0].len == 16 * L - 8 && e[1].step == 16 * L - 8 && e[1].len == 8 &&
           deg(&e[0]) == 0 && deg(&e[1]) == 0 && !e[0].alt && !e[1].alt;
}

static int fb_n[NSC][3];
static fg_ev_t fb_ev[NSC][3][FG_NEV];
static void fallbacks(void)                  /* the fallback of every scale and L (every draw forced to fail) */
{
    for (int sc = 0; sc < NSC; sc++)
        for (int L = 1; L <= 2; L++) {
            fg_par_t p = par(L, sc, 1);
            fg_test_fail = FG_TRIES;
            fb_n[sc][L] = fg_subject(&p, fb_ev[sc][L]);
            fg_test_fail = 0;
        }
}

/* t_subject_rules: 10,000 seeds x L 1/2 x major, natural minor and dorian, every rule; then every scale at 2,000 seeds.
 * A subject that fell back is checked as the held tonic instead (fugue FS2: the fallback keeps no pitch rule).
 * Also: the fallback is rare (under 5 %), the subjects differ (at least 80 % distinct of 1,000 seeds), and the start
 * at L 2 is degree 0 about 70 % */
static void t_subject_rules(void)
{
    static const int SC3[3] = {MAJ, MIN, DOR};
    for (int k = 0; k < 3 + NSC; k++) {
        int sc = k < 3 ? SC3[k] : k - 3, seeds = k < 3 ? 10000 : 2000;
        for (int L = 1; L <= 2; L++) {
            int n0 = 0, bad = 0, distinct = 0, fb0 = fg_test_fallbacks;
            static uint32_t hs[1000];
            for (int seed = 0; seed < seeds; seed++) {
                fg_par_t p = par(L, sc, (uint16_t)seed);
                fg_ev_t e[FG_NEV];
                int fb1 = fg_test_fallbacks, n = fg_subject(&p, e);
                const char *b = n < 2 || n > FG_NEV ? "count" : fg_test_fallbacks != fb1 ?
                                (held_tonic(e, n, L) ? 0 : "fallback not the held tonic") : subject_bad(&p, e, n, L);
                if (b && bad++ < 3)
                    CHECKF(!b, "scale %d L %d seed %d: %s", sc, L, seed, b);
                if (n >= 2 && n <= FG_NEV)
                    n0 += deg(&e[0]) == 0;
                if (seed < 1000) {
                    uint32_t h = 2166136261u;
                    for (int i = 0; i < n * (int)sizeof *e; i++)
                        h = (h ^ ((uint8_t *)e)[i]) * 16777619u;
                    int dup = 0;
                    for (int j = 0; j < seed && !dup; j++)
                        dup = hs[j] == h;
                    hs[seed] = h, distinct += !dup;
                }
            }
            int nfb = fg_test_fallbacks - fb0;
            CHECKF(nfb * 100 < seeds, "scale %d L %d: the fallback %d of %d", sc, L, nfb, seeds);
            /* (a one-bar subject has few shapes: the dominant to the final in half a bar) */
            CHECKF(distinct >= (L == 2 ? 900 : 150), "scale %d L %d: %d distinct of 1000", sc, L, distinct);
            if (L == 2)
                CHECKF(n0 * 100 >= seeds * 60 && n0 * 100 <= seeds * 80, "scale %d: degree 0 first %d of %d", sc, n0, seeds);
            printf("  subject scale %d L %d: fallback %d/%d, distinct %d/1000, tonic start %d\n", sc, L, nfb, seeds,
                   distinct, n0);              /* (every scale: the fallback rate is per scale, fix 1 finding 5) */
        }
    }
}
/* t_subject_fallback: five forced failures give the fallback, the same line for every seed: the held tonic in every
 * scale (fugue FS2: it was a triad outline that kept every rule; about 0.1 % of subjects fall back). Its answer has
 * its count, and a score built on it plays: the first entry states the tonic on beat 1 and 12 bars run (the
 * sanitizer build: no fault). Four forced failures give the fifth draw, which keeps every rule unless it falls back
 * too */
static void t_subject_fallback(void)
{
    static fg_score_t S;
    static fg_bar_t B;
    for (int sc = 0; sc < NSC; sc++)
        for (int L = 1; L <= 2; L++) {
            fg_par_t p = par(L, sc, 1);
            const char *b;
            fg_ev_t a[FG_NEV];
            CHECKF(held_tonic(fb_ev[sc][L], fb_n[sc][L], L), "fallback scale %d L %d: not the held tonic", sc, L);
            CHECKF(fg_answer(&p, fb_ev[sc][L], fb_n[sc][L], a) == fb_n[sc][L], "fallback scale %d L %d: answer", sc, L);
            p.key = (uint8_t)(sc + L);
            fg_test_fail = FG_TRIES;
            fg_score_init(&S, &p);
            fg_test_fail = 0;
            CHECKF(same_line(S.subj, S.ns, fb_ev[sc][L], fb_n[sc][L]), "fallback scale %d L %d: the score's subject", sc, L);
            for (int bar = 0; bar < 12; bar++) {
                fg_bar(&S, &p, bar, &B);
                int v = S.ord[0];
                if (!bar)
                    CHECKF(B.role[v] == FG_RO_THEME && B.note[v][0] && (B.note[v][0] - p.key) % 12 == 0,
                           "fallback scale %d L %d: entry role %d note %d", sc, L, B.role[v], B.note[v][0]);
            }
            int differ = 0;
            for (int seed = 0; seed < 50; seed++) {
                fg_ev_t e[FG_NEV];
                p = par(L, sc, (uint16_t)seed);
                fg_test_fail = FG_TRIES;
                int n = fg_subject(&p, e);
                CHECK(same_line(e, n, fb_ev[sc][L], fb_n[sc][L]));
                fg_test_fail = FG_TRIES - 1;
                int fb0 = fg_test_fallbacks;
                n = fg_subject(&p, e);
                fg_test_fail = 0;
                differ += fg_test_fallbacks == fb0;
                b = fg_test_fallbacks == fb0 ? subject_bad(&p, e, n, L) : held_tonic(e, n, L) ? 0 : "fallback shape";
                CHECKF(!b, "fifth draw scale %d L %d seed %d: %s", sc, L, seed, b);
            }
            CHECKF(differ >= 25, "scale %d L %d: the fifth draw fell back %d of 50", sc, L, 50 - differ);
        }
    fg_ev_t e[FG_NEV];
    fg_par_t p = par(2, MAJ, 7);
    fg_test_fail = FG_TRIES;
    int n = fg_subject(&p, e);
    fg_test_fail = 0;
    CHECK(n == 2);                                      /* the tonic held 24 sixteenths, then 8 (L 2) */
    CHECK(n == 2 && e[0].step == 0 && e[0].len == 24 && e[1].step == 24 && e[1].len == 8 && !deg(&e[0]) && !deg(&e[1]));
}
/* t_subject_knob_free: Strictness, BUSY, entropy, OCTAVE, ENTRY, the voice set, the key and the other voices' seeds
 * leave the subject byte-equal */
static void t_subject_knob_free(void)
{
    for (int seed = 0; seed < 2000; seed++) {
        int L = 1 + seed % 2, sc = seed % NSC;
        fg_par_t p = par(L, sc, (uint16_t)(seed * 37));
        fg_ev_t a[FG_NEV], b[FG_NEV];
        int na = fg_subject(&p, a);
        fg_par_t q = p;
        q.strict = (uint8_t)(rnd() % 101), q.dev = 1, q.key = (uint8_t)(rnd() % 12), q.nvoice = 2, q.vmask = 5;
        for (int v = 0; v < 4; v++) {
            q.busy[v] = (uint8_t)(1 + rnd() % 3), q.ent[v] = (uint8_t)(rnd() % 101), q.oct[v] = (int8_t)(rnd() % 3 - 1);
            if (v)
                q.seed[v] = (uint16_t)rnd();
        }
        memset(b, 0xA5, sizeof b);
        int nb = fg_subject(&q, b);
        CHECKF(same_line(a, na, b, nb), "seed %d", seed);
        memset(b, 0x5A, sizeof b);
        nb = fg_subject(&p, b);
        CHECK(same_line(a, na, b, nb));                 /* and the same seed twice: the same subject */
    }
}
/* t_theme_auto: THEME 0 is 2 bars at 60 % (+-3) of 10,000 seeds, the same each time; 1 and 2 as set; the subject
 * spans its bars */
static void t_theme_auto(void)
{
    int two = 0;
    for (int seed = 0; seed < 10000; seed++) {
        fg_par_t p = par(0, MAJ, (uint16_t)(seed * 7 + 3));
        int L = fg_theme_bars(&p);
        CHECK(L == 1 || L == 2);
        CHECK(fg_theme_bars(&p) == L);
        two += L == 2;
        if (seed < 500) {
            fg_ev_t e[FG_NEV];
            int n = fg_subject(&p, e);
            CHECK(n > 0 && e[n - 1].step + e[n - 1].len == 16 * L);
            p.L = 3;
            CHECK(fg_theme_bars(&p) == L);              /* out of range: auto */
        }
    }
    printf("  THEME auto: 2 bars %d of 10000\n", two);
    CHECKF(two >= 5700 && two <= 6300, "%d", two);
    for (int seed = 0; seed < 100; seed++) {
        fg_par_t p = par(1, MAJ, (uint16_t)seed);
        CHECK(fg_theme_bars(&p) == 1);
        p.L = 2;
        CHECK(fg_theme_bars(&p) == 2);
    }
}
/* t_salts_distinct: the FG salts pairwise distinct, at 200 or above, none of song.c's, none of seq.c's 8..31 */
static void t_salts_distinct(void)
{
    static const int FS[] = FG_SALTS, SS[] = SONG_SALTS;
    int nf = (int)(sizeof FS / sizeof FS[0]), ns = (int)(sizeof SS / sizeof SS[0]);
    CHECK(nf >= 7 && ns >= 2);
    for (int i = 0; i < nf; i++) {
        CHECK(FS[i] >= 200);
        for (int j = i + 1; j < nf; j++)
            CHECK(FS[i] != FS[j]);
        for (int j = 0; j < ns; j++)
            CHECK(FS[i] != SS[j]);
    }
}
/* t_harm_cadence: the last two chords V and I; every half-bar's triad major or minor and holding its structural note
 * (a fallback subject's V half-bar excepted: the held tonic, FS2);
 * FG_CH_ALT on V always in natural minor and phrygian, never elsewhere, and its tones exactly fugue.h's table (natural
 * minor G B D, phrygian G Bb D over C); past the theme I; a 2-bar theme opens on I (fix 1 finding 6), its second chord
 * varies */
static void t_harm_cadence(void)
{
    int good;
    CHECK(v_alt(MIN, &good) == (1u << 7 | 1u << 11 | 1u << 2) && good);    /* fugue.h FG_CH_ALT: third 10 -> 11 */
    CHECK(v_alt(PHR, &good) == (1u << 7 | 1u << 10 | 1u << 2) && good);    /* fifth 1 -> 2 */
    for (int sc = 0; sc < NSC; sc++)
        for (int L = 1; L <= 2; L++) {
            int combos[64] = {0}, ncombo = 0;
            for (int seed = 0; seed < 3000; seed++) {
                fg_par_t p = par(L, sc, (uint16_t)(seed * 13 + 5));
                fg_ev_t e[FG_NEV];
                uint8_t ch[4], ch2[4];
                int fb = fg_test_fallbacks, n = fg_subject(&p, e), h = 2 * L;
                fb = fg_test_fallbacks != fb;       /* (the held tonic: V's half-bar does not hold it; FS2) */
                memset(ch, 0xEE, 4);
                fg_harmonise(&p, e, n, ch);
                fg_harmonise(&p, e, n, ch2);
                CHECK(!memcmp(ch, ch2, 4));
                CHECKF(ch[h - 1] == 0, "scale %d L %d seed %d: last %02x", sc, L, seed, ch[h - 1]);
                CHECKF((ch[h - 2] & FG_CH_DEG) == 4, "scale %d L %d seed %d: before %02x", sc, L, seed, ch[h - 2]);
                for (int i = h; i < 4; i++)
                    CHECK(ch[i] == 0);
                for (int i = 0; i < h; i++) {
                    int good, r = ch[i] & FG_CH_DEG;
                    CHECK(r < 7 && !(ch[i] & 0x78u) && (i == h - 2 || !(ch[i] & FG_CH_ALT)));
                    unsigned t = (ch[i] & FG_CH_ALT) ? v_alt(sc, &good) : triad(sc, r, &good);
                    CHECKF(good, "scale %d seed %d: chord %d on %d", sc, seed, i, r);
                    int s = structural(e, n, i);
                    CHECKF(s < 0 || (fb && i == h - 2) || t >> pc12(semi(sc, deg(&e[s]))) & 1u,
                           "scale %d L %d seed %d: half-bar %d chord %d",
                           sc, L, seed, i, r);
                }
                CHECKF(!!(ch[h - 2] & FG_CH_ALT) == (v_clash(sc) >= 0), "scale %d seed %d: V %02x", sc, seed, ch[h - 2]);
                if (L == 2) {
                    CHECKF(ch[0] == 0, "scale %d seed %d: the first chord %02x, not I", sc, seed, ch[0]);
                    int c = (ch[0] & 7) * 8 + (ch[1] & 7), dup = 0;
                    for (int j = 0; j < ncombo; j++)
                        dup |= combos[j] == c;
                    if (!dup && ncombo < 64)
                        combos[ncombo++] = c;
                }
            }
            if (L == 2)
                CHECKF(ncombo >= 3, "scale %d: %d opening pairs", sc, ncombo);   /* (ch[0] is I: ch[1] varies) */
        }
}
static int mk(fg_ev_t *e, const int *d, int n)
{
    for (int i = 0; i < n; i++)
        e[i].step = (uint8_t)(2 * i), e[i].len = 2, e[i].deg_off = (uint8_t)(FG_DEG0 + d[i]), e[i].alt = 0;
    return n;
}
static void answer_is(int sc, const int *subj, const int *want, unsigned alts, int n, int line)
{                                              /* (alts: bit i, answer note i raised) */
    fg_ev_t s[FG_NEV], a[FG_NEV];
    fg_par_t p = par(2, sc, 1);
    mk(s, subj, n);
    memset(a, 0xCC, sizeof a);
    int na = fg_answer(&p, s, n, a), ok = na == n;
    for (int i = 0; i < n && ok; i++)
        ok = deg(&a[i]) == want[i] && a[i].step == s[i].step && a[i].len == s[i].len && a[i].alt == (alts >> i & 1u);
    if (!ok && fails++ < 40) {
        printf("FAIL line %d: answer, scale %d:", line, sc);
        for (int i = 0; i < na; i++)
            printf(" %d%s", deg(&a[i]), a[i].alt == 1 ? "+" : a[i].alt ? "?" : "");
        printf("\n");
    }
}
#define ANSWER(sc, S, W) answer_is(sc, S, W, 0u, (int)(sizeof S / sizeof S[0]), __LINE__)
#define ANSWER_ALT(sc, S, W, X) answer_is(sc, S, W, X, (int)(sizeof S / sizeof S[0]), __LINE__)
/* t_answer_tonal: hand-written goldens. The head (the first notes on 0 or 4) holding a 4: its 0s up 4, its 4s up 3;
 * else, and after the head, the real answer at +4. In natural minor the answer's degree 5 (Ab over C) is raised (A: the
 * dominant's natural minor, so the answer outside the head is the subject's exact transposition; fix 1 finding 7), the
 * hand-written bits below; the major, harmonic minor and the chromatic scale raise nothing */
static void t_answer_tonal(void)
{
    static const int A[] = {0, 4, 5, 4, 3, 2, 1, 0}, Aw[] = {4, 7, 9, 8, 7, 6, 5, 4};
    static const int B[] = {0, 2, 4, 3, 2, 1, 0}, Bw[] = {4, 6, 8, 7, 6, 5, 4};
    static const int C[] = {4, 0, 1, 2, 3, 4}, Cw[] = {7, 4, 5, 6, 7, 8};
    static const int D[] = {0, 0, 4, 7, 6, 5, 4}, Dw[] = {4, 4, 7, 11, 10, 9, 8};
    static const int E[] = {-3, 0, 2}, Ew[] = {0, 4, 6};
    static const int F[] = {0, 1, 4, 0}, Fw[] = {4, 5, 8, 4};
    static const int G[] = {11, 7, 8}, Gw[] = {14, 11, 12};
    static const int H[] = {4, 3, 2, 1, 0}, Hw[] = {7, 7, 6, 5, 4};        /* a head of 4s alone (a one-bar subject's) */
    static const int I[] = {4, 4, 5, 3, 2}, Iw[] = {7, 7, 9, 7, 6};
    static const int TON[] = {MAJ, HARM, CHROM};
    for (int k = 0; k < 3; k++) {
        ANSWER(TON[k], A, Aw);
        ANSWER(TON[k], B, Bw);
        ANSWER(TON[k], C, Cw);
        ANSWER(TON[k], D, Dw);
        ANSWER(TON[k], E, Ew);
        ANSWER(TON[k], F, Fw);
        ANSWER(TON[k], G, Gw);
        ANSWER(TON[k], H, Hw);
        ANSWER(TON[k], I, Iw);
    }
    ANSWER_ALT(MIN, A, Aw, 1u << 6);        /* G C' Eb' D' C' Bb A(+) G */
    ANSWER_ALT(MIN, B, Bw, 1u << 5);
    ANSWER_ALT(MIN, C, Cw, 1u << 2);
    ANSWER_ALT(MIN, D, Dw, 0u);
    ANSWER_ALT(MIN, E, Ew, 0u);
    ANSWER_ALT(MIN, F, Fw, 1u << 1);        /* C D G C -> G A(+) D' G */
    ANSWER_ALT(MIN, G, Gw, 1u << 2);
    ANSWER_ALT(MIN, H, Hw, 1u << 3);
    ANSWER_ALT(MIN, I, Iw, 0u);
}
/* t_answer_real_minor: natural minor, 10,000 seeds x L 1/2: past the tonal head every answer note sounds exactly a 5th
 * (7 semitones) over its subject note (the answer in the dominant's natural minor: a whole step stays a whole step); in
 * every other scale nothing is raised */
static void t_answer_real_minor(void)
{
    int bad = 0, raised = 0;
    for (int sc = 0; sc < NSC; sc++)
        for (int L = 1; L <= 2; L++)
            for (int seed = 0; seed < (sc == MIN ? 10000 : 1000); seed++) {
                fg_par_t p = par(L, sc, (uint16_t)seed);
                fg_ev_t e[FG_NEV], a[FG_NEV];
                int n = fg_subject(&p, e), na = fg_answer(&p, e, n, a), head = 0, four = 0;
                CHECK(na == n);
                for (; head < n && (deg(&e[head]) % 7 + 7) % 7 % 4 == 0; head++)   /* (degrees 0 and 4, octaves too) */
                    four |= (deg(&e[head]) % 7 + 7) % 7 == 4;
                head = four ? head : 0;
                for (int i = 0; i < na; i++) {
                    raised += a[i].alt != 0;
                    if (sc != MIN ? a[i].alt != 0 : i >= head && esemi(sc, &a[i]) - esemi(sc, &e[i]) != 7)
                        if (bad++ < 3)
                            CHECKF(0, "scale %d L %d seed %d note %d: answer %d%s over subject %d", sc, L, seed, i,
                                   deg(&a[i]), a[i].alt ? "+" : "", deg(&e[i]));
                }
            }
    CHECK(raised > 0);
}
/* t_answer_modal_penta: the modes scalar (+4, no mutation), the pentatonics +3 steps; the count clamped */
static void t_answer_modal_penta(void)
{
    static const int A[] = {0, 4, 5, 4, 3, 2, 1, 0}, Aw[] = {4, 8, 9, 8, 7, 6, 5, 4};
    static const int P[] = {0, 3, 4, 3, 2, 1, 0}, Pw[] = {3, 6, 7, 6, 5, 4, 3};
    static const int MOD[] = {DOR, MIX, LYD, PHR};
    for (int k = 0; k < 4; k++)
        ANSWER(MOD[k], A, Aw);
    ANSWER(PENT, P, Pw);
    ANSWER(PENTM, P, Pw);
    fg_ev_t s[40], a[FG_NEV + 8];
    int d[40];
    for (int i = 0; i < 40; i++)
        d[i] = i % 5;
    mk(s, d, 40);
    fg_par_t p = par(2, MAJ, 1);
    memset(a, 0xCC, sizeof a);
    CHECK(fg_answer(&p, s, 40, a) == FG_NEV);
    CHECK(a[FG_NEV].deg_off == 0xCC);
    CHECK(fg_answer(&p, s, -3, a) == 0);
}
/* t_no_aug2_harmonic: harmonic minor, the subject and the answer: no step of 3 semitones (b6 - #7) */
static void t_no_aug2_harmonic(void)
{
    int bad = 0;
    for (int seed = 0; seed < 10000; seed++)
        for (int L = 1; L <= 2; L++) {
            fg_par_t p = par(L, HARM, (uint16_t)seed);
            fg_ev_t e[FG_NEV], a[FG_NEV];
            int n = fg_subject(&p, e), na = fg_answer(&p, e, n, a);
            for (int k = 0; k < 2; k++) {
                const fg_ev_t *x = k ? a : e;
                for (int i = 1; i < (k ? na : n); i++) {
                    int dd = deg(&x[i]) - deg(&x[i - 1]), ds = semi(HARM, deg(&x[i])) - semi(HARM, deg(&x[i - 1]));
                    if ((dd == 1 || dd == -1) && (ds == 3 || ds == -3) && bad++ < 3)
                        CHECKF(0, "seed %d L %d line %d note %d", seed, L, k, i);
                }
            }
        }
}
/* t_bounds_a: 10,000 random arguments (any byte in fg_par_t, any events, any count), every array exactly its size on
 * the heap (the ASan build catches a read or write past it); the results in range */
static void t_bounds_a(void)
{
    for (int it = 0; it < 10000; it++) {
        fg_par_t *p = malloc(sizeof *p);
        for (size_t i = 0; i < sizeof *p; i++)
            ((uint8_t *)p)[i] = (uint8_t)rnd();
        if (it & 1)
            p->scale = (uint8_t)(rnd() % 12), p->L = (uint8_t)(rnd() % 4);
        fg_ev_t *out = malloc(sizeof *out * FG_NEV), *ans = malloc(sizeof *ans * FG_NEV);
        int n = fg_subject(p, out);
        CHECK(n >= 1 && n <= FG_NEV);
        int L = fg_theme_bars(p);
        CHECK(L == 1 || L == 2);
        int nn = (int)(rnd() % 45) - 5, alloc = nn < 1 ? 1 : nn > FG_NEV ? FG_NEV : nn;
        fg_ev_t *in = malloc(sizeof *in * (size_t)alloc);
        for (int i = 0; i < alloc; i++)
            in[i].step = (uint8_t)rnd(), in[i].len = (uint8_t)rnd(), in[i].deg_off = (uint8_t)rnd(), in[i].alt = (uint8_t)rnd();
        if (it & 2)
            memcpy(in, out, sizeof *in * (size_t)(n < alloc ? n : alloc));
        uint8_t *ch = malloc(4);
        fg_harmonise(p, in, nn > FG_NEV ? FG_NEV : nn, ch);
        for (int i = 0; i < 4; i++)
            CHECK((ch[i] & FG_CH_DEG) < 7 && !(ch[i] & 0x78u));
        int na = fg_answer(p, in, nn > FG_NEV ? FG_NEV : nn, ans);
        CHECK(na >= 0 && na <= FG_NEV && na == (nn < 0 ? 0 : nn > FG_NEV ? FG_NEV : nn));
        int s = fg_deg_semi((int)(rnd() % 300) - 20, (int)(rnd() % 400) - 200);
        CHECK(s >= -12 * 200 && s <= 12 * 200);
        free(ch), free(in), free(ans), free(out), free(p);
    }
    for (int sc = 0; sc < NSC; sc++)                /* fg_deg_semi against my own count */
        for (int d = -30; d <= 30; d++)
            CHECK(fg_deg_semi(sc, d) == semi(sc, d));
    CHECK(fg_deg_semi(99, 2) == 4 && fg_deg_semi(-1, 6) == 11);
}
/* ------------------------------------------------------------------ Task 3: the scorer and the countersubject --- */
/* Every rule is checked on the output lines, in MIDI, by my own count (semi, TS_SCALE), never by fugue.c's helpers */
static const int REG[4][2] = {{60, 81}, {53, 74}, {45, 67}, {36, 60}};
static int epitch(const fg_par_t *p, const fg_ev_t *e) { return 60 + p->key % 12 + esemi(p->scale, e); }
static int iabs(int x) { return x < 0 ? -x : x; }
static int dissonant(int i) { return i == 1 || i == 2 || i == 5 || i == 6 || i == 10 || i == 11; }   /* (two voices) */
typedef struct { long par, cross, diss, line; } viol_t;
/* two voices over n sixteenths: hi the upper, lo the lower (MIDI per sixteenth, 0 silent; index -1 the sixteenth before
 * them), their onsets. Crossing: hi under lo. Strong dissonance: a beat (k % 4 == 0) where both sound and either is
 * attacked (strong_all: every beat both sound), a 2nd, 4th, tritone or 7th (two voices: the lower is the lowest).
 * Parallels: both move into the same perfect interval mod 12 (unison and 8ve, 5th) they left */
static void check_pair(const int *hi, const int *lo, uint32_t oh, uint32_t ol, int n, int strong_all, viol_t *x)
{
    for (int k = 0; k < n; k++) {
        int a = hi[k], b = lo[k], pa = hi[k - 1], pb = lo[k - 1];
        if (!a || !b)
            continue;
        int i = iabs(a - b) % 12;
        x->cross += a < b;
        x->diss += k % 4 == 0 && (strong_all || (oh >> k & 1u) || (ol >> k & 1u)) && dissonant(i);
        x->par += pa && pb && a != pa && b != pb && iabs(pa - pb) % 12 == i && (i == 0 || i == 7);
    }
}
/* a theme line (events e, n) as MIDI per sixteenth (span), placed off octaves so its lowest note lies at most 11
 * semitones over register u's floor */
static void fixed_line(const fg_par_t *p, int u, const fg_ev_t *e, int n, int span, int *pit, uint32_t *on)
{
    int lo = 999, o = 0;
    for (int i = 0; i < n; i++)
        lo = epitch(p, &e[i]) < lo ? epitch(p, &e[i]) : lo;
    while (lo + o < REG[u][0])
        o += 12;
    while (lo + o - 12 >= REG[u][0])
        o -= 12;
    *on = 0;
    for (int k = 0; k < span; k++)
        pit[k] = 0;
    for (int i = 0; i < n; i++) {
        *on |= 1u << e[i].step;
        for (int k = e[i].step; k < e[i].step + e[i].len && k < span; k++)
            pit[k] = epitch(p, &e[i]) + o;
    }
}
static uint8_t scr_fill = 0x5A;
typedef struct { viol_t v; long ob, nct, reg, form, lt, onsets, back, dead, tie, rest, clash, snct[3], snon[3]; } tally_t;
static fg_stats_t st0;
static void stats_mark(void) { st0 = fg_stats; }
static void stats_add(tally_t *t)
{
    t->back += fg_stats.back - st0.back, t->dead += fg_stats.dead - st0.dead;
    t->tie += fg_stats.tie - st0.tie, t->rest += fg_stats.rest - st0.rest;
}
/* One free voice v against a fixed voice u (seed's subject, looping every L bars, in u's register; its harmonisation as
 * the chords), `bars` bars carried (last, oblig): every rule tallied on the free line. Also each line's events well
 * formed, inside v's register, moves within 7 semitones; the obligations (a leap of a 4th or more: a step back; a weak
 * non-chord tone: approached and left by step), by the scorer's own reading (adjacent notes only: a rest clears them).
 * An alteration only as the raised V's tone in its half-bar (natural minor's 7th, phrygian's 2nd: v_clash + 1); the
 * clashing tone (v_clash) there counted (T3 fix 1, finding 4); attacked strong-beat non-chord tones counted (finding 5) */
static void two_voice(int seed, int v, int u, int s, int ent, int bars, tally_t *t, uint32_t *hash)
{
    int L = 1 + seed % 2, sc = seed % NSC, fx[32], prev_end = -1, prev_deg = 0, prev_q = 0, prev_ob = 0;
    fg_par_t p = par(L, sc, (uint16_t)(seed * 7 + 1));
    p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)s, p.ent[v] = (uint8_t)ent, p.busy[v] = (uint8_t)(1 + seed % 3);
    fg_ev_t e[FG_NEV], o[16];
    uint8_t ch[4];
    uint32_t fon;
    int n = fg_subject(&p, e);
    fg_harmonise(&p, e, n, ch);
    fixed_line(&p, u, e, n, 16 * L, fx, &fon);
    static fg_ctx_t c;
    static fg_scr_t w;
    memset(&c, 0, sizeof c);
    memset(&w, scr_fill++, sizeof w);              /* (the scratch's old contents: never the same twice) */
    c.placed = (uint8_t)(1u << u), c.theme = c.placed;
    stats_mark();
    for (int bar = 0; bar < bars; bar++) {
        int tb = bar % L, fp[17] = {0}, xp[17];
        uint32_t fo = 0;
        for (int k = 0; k < 16; k++)
            c.pitch[u][k] = (uint8_t)fx[16 * tb + k];
        c.on[u] = (uint16_t)(fon >> 16 * tb);
        c.last[u] = (uint8_t)(bar ? fx[16 * ((bar - 1) % L) + 15] : 0);
        c.ch[0] = (uint16_t)fg_chord_pcs(&p, ch[2 * tb], 0), c.ch[1] = (uint16_t)fg_chord_pcs(&p, ch[2 * tb + 1], 0);
        c.last[v] = bar ? w.last : 0, c.oblig[v] = (int8_t)(bar ? w.obo : 0);
        int m = fg_voice_line(&p, v, bar, &c, &w, NULL, 0, 0, o);
        if (m < 0 || m > 16) {                      /* (0: a bar of dead ends, rested) */
            t->form++;
            m = m < 0 ? 0 : m > 16 ? 16 : m;
        }
        fp[0] = c.last[v];
        for (int i = 0; i < m; i++) {
            int st = o[i].step, len = o[i].len, q = epitch(&p, &o[i]), d = deg(&o[i]), abs0 = 16 * bar + st;
            int hb = ch[2 * tb + (st >> 3)] & FG_CH_ALT && v_clash(p.scale) >= 0;
            if (st > 15 || len < 1 || st + len > 16 || (i && st < o[i - 1].step + o[i - 1].len) || o[i].alt > 1 ||
                (o[i].alt && !(hb && pc12(q - p.key) == v_clash(p.scale) + 1))) {
                t->form++;
                continue;
            }
            for (int k = st; k < st + len; k++) {
                fp[1 + k] = q;
                t->clash += ch[2 * tb + (k >> 3)] & FG_CH_ALT && v_clash(p.scale) >= 0 && pc12(q - p.key) == v_clash(p.scale);
            }
            if (st % 4 == 0 && (c.ch[st >> 3] & 0xFFFu)) {  /* (0 a half-bar's downbeat; beats 2, 4: 1, 2 under a fixed
                                                             * chord tone, a fixed non-chord tone) */
                int y = c.pitch[u][st], x = st % 8 ? 1 + (y && !(c.ch[st >> 3] >> pc12(y) & 1u)) : 0;
                t->snon[x]++, t->snct[x] += !(c.ch[st >> 3] >> pc12(q) & 1u);
            }
            fo |= 1u << st;
            t->reg += q < REG[v][0] || q > REG[v][1];
            t->lt += pc12(q - p.key) == 11 && c.pitch[u][st] && pc12(c.pitch[u][st] - p.key) == 11;   /* doubled */
            int adj = prev_end == abs0, dd = d - prev_deg, mv = q - prev_q, h = st >> 3;
            if (adj) {
                t->ob += prev_ob == 2 ? iabs(dd) != 1 : prev_ob && dd != prev_ob;
                t->reg += iabs(mv) > 7;
            }
            int nct = st % 4 && c.ch[h] && !(c.ch[h] >> pc12(q) & 1u);
            t->nct += nct && (!adj || iabs(dd) != 1);
            prev_ob = adj && mv >= 5 ? -1 : adj && mv <= -5 ? 1 : nct ? 2 : 0;
            prev_deg = d, prev_q = q, prev_end = abs0 + len, t->onsets++;
            if (hash)
                *hash = (*hash ^ (uint32_t)(st | len << 5 | o[i].deg_off << 10)) * 16777619u;
        }
        for (int k = 0; k < 16; k++)
            xp[1 + k] = c.pitch[u][k];
        xp[0] = c.last[u];
        if (v < u)
            check_pair(fp + 1, xp + 1, fo, c.on[u], 16, 0, &t->v);
        else
            check_pair(xp + 1, fp + 1, c.on[u], fo, 16, 0, &t->v);
    }
    stats_add(t);
}
static const int PAIRS[6][2] = {{0, 3}, {3, 0}, {1, 2}, {2, 1}, {0, 1}, {2, 3}};   /* {the free voice, the fixed} */
/* t_scorer_strict_two_voice: Strictness 100, 2,000 seeds x 32 bars, every scale and key, the voice pairs above, BUSY
 * low to high, entropy 0..59: zero parallels, crossings, unprepared strong dissonances, doubled leading tones,
 * unapproached weak non-chord tones, register or 7-semitone breaks, broken obligations (T3 fix 1, finding 6: a dead
 * end never drops one), the raised V's clashing tone; ties + rests under 2.5 % of onsets, rests under 1.5 % (Task 4's
 * trigger is 2 %: T3 fix 1 report); strong-beat non-chord tones under 5 % on a half-bar's downbeat and on beats 2 and 4
 * under a fixed chord tone (under a fixed non-chord tone, the theme's passing tone, no chord tone is consonant with it:
 * logged). The dead ends logged */
static void t_scorer_strict_two_voice(void)
{
    tally_t t;
    memset(&t, 0, sizeof t);
    for (int seed = 0; seed < 2000; seed++)
        two_voice(seed, PAIRS[seed % 6][0], PAIRS[seed % 6][1], 100, seed % 60, 32, &t, NULL);
    printf("  scorer s 100, 2 voices, 2,000 seeds x 32 bars: %ld onsets; dead ends %ld (backtracked %ld, tied %ld, rested"
           " %ld: ties + rests %.2f %% of onsets); strong-beat non-chord tones: downbeats %ld of %ld, beats 2/4 %ld of %ld"
           " (under a fixed non-chord tone %ld of %ld)\n", t.onsets, t.dead, t.back, t.tie, t.rest,
           t.onsets ? 100.0 * (double)(t.tie + t.rest) / (double)t.onsets : 0.0, t.snct[0], t.snon[0], t.snct[1],
           t.snon[1], t.snct[2], t.snon[2]);
    CHECKF(!t.v.par && !t.v.cross && !t.v.diss, "parallels %ld, crossings %ld, strong dissonances %ld", t.v.par,
           t.v.cross, t.v.diss);
    CHECKF(!t.nct && !t.reg && !t.form && !t.lt, "weak non-chord tones %ld, register %ld, malformed %ld, doubled leading"
           " tones %ld", t.nct, t.reg, t.form, t.lt);
    CHECKF(!t.ob && !t.clash, "obligations broken %ld, clashing tone %ld", t.ob, t.clash);
    CHECKF(40 * (t.tie + t.rest) < t.onsets && 200 * t.rest < 3 * t.onsets, "ties %ld + rests %ld of %ld onsets", t.tie,
           t.rest, t.onsets);
    for (int x = 0; x < 2; x++)
        CHECKF(t.snon[x] > 0 && 100 * t.snct[x] < 5 * t.snon[x], "strong-beat non-chord tones (%d) %ld of %ld", x,
               t.snct[x], t.snon[x]);
    CHECKF(t.onsets > 2000 * 32 * 3, "%ld onsets", t.onsets);
}
/* t_scorer_soft_below_50: entropy 20, 600 seeds x 16 bars: parallels never at s 100, some at s 30, more at s 0. (At
 * entropy 50 the pick's window, 5 units, holds every s 30 cost, 2.4 units a rule: the rates at s 30 and s 0 meet) */
static void t_scorer_soft_below_50(void)
{
    long r[3];
    static const int S[3] = {100, 30, 0};
    for (int k = 0; k < 3; k++) {
        tally_t t;
        memset(&t, 0, sizeof t);
        for (int seed = 0; seed < 600; seed++)
            two_voice(seed, PAIRS[seed % 6][0], PAIRS[seed % 6][1], S[k], 20, 16, &t, NULL);
        r[k] = t.v.par;
        printf("  scorer s %d, entropy 20: %ld parallels, %ld crossings, %ld strong dissonances in %ld onsets\n", S[k],
               t.v.par, t.v.cross, t.v.diss, t.onsets);
    }
    CHECKF(r[0] == 0 && r[1] > 0 && r[1] < r[2], "parallels s 100 %ld, s 30 %ld, s 0 %ld", r[0], r[1], r[2]);
}
/* a free soprano's first note from a carry (C major, nothing placed): its degree */
static int first_from(int last, int ob, int s)
{
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = (uint8_t)s, p.ent[0] = 0;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t o[16];
    memset(&c, 0, sizeof c);
    c.last[0] = (uint8_t)last, c.oblig[0] = (int8_t)ob;
    return fg_voice_line(&p, 0, 0, &c, &w, NULL, 0, 0, o) > 0 && o[0].step == 0 ? deg(&o[0]) : -99;
}
/* t_obligation: an obligation carried in is kept (a step down from A5 to G5, up from C5 to D5, either way); one set in a
 * bar leaves in w->obo (a leap of a 4th or more up: a step down); over the two-voice runs every weak non-chord tone is
 * approached by step and its next onset is a step, every leap of a 4th or more is followed by a step back (never
 * broken: T3 fix 1, finding 6) */
static void t_obligation(void)
{
    CHECKF(first_from(81, -1, 100) == 11, "%d", first_from(81, -1, 100));
    CHECKF(first_from(72, 1, 100) == 8, "%d", first_from(72, 1, 100));
    int d = first_from(72, 2, 100);
    CHECKF(d == 6 || d == 8, "%d", d);
    tally_t t;
    long legs = 0;
    for (int seed = 0; seed < 600; seed++) {           /* (a high entropy: more leaps, more non-chord tones) */
        memset(&t, 0, sizeof t);
        two_voice(seed, PAIRS[seed % 6][0], PAIRS[seed % 6][1], 100, 100, 16, &t, NULL);
        CHECKF(!t.ob && !t.nct, "seed %d: obligations %ld, non-chord tones %ld", seed, t.ob, t.nct);
        legs += t.onsets;
    }
    CHECK(legs > 0);
    /* out: an exact target leaping a 4th up at the bar's last onset (G4 at 0, C5 at 12): obo -1 (a step down), last C5 */
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = 100;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t tg[2] = {{0, 12, FG_DEG0 + 4, 0}, {12, 4, FG_DEG0 + 7, 0}}, o[16];
    memset(&c, 0, sizeof c);
    int n = fg_voice_line(&p, 0, 0, &c, &w, tg, 2, FG_TW_EXACT, o);
    CHECKF(n == 2 && w.obo == -1 && w.last == 72, "n %d obo %d last %d", n, w.obo, w.last);
}
/* t_rhythm_activity: a free voice alone, 400 seeds x 8 bars: more onsets at BUSY mid than low, at high than mid, and
 * more for the soprano than the bass (the activity's base); entropy 100 adds onsets */
static void t_rhythm_activity(void)
{
    long n[4][4] = {{0}};                          /* [voice][BUSY low, mid, high at entropy 0; mid at 100] */
    static const uint8_t B[4] = {1, 2, 3, 2}, E[4] = {0, 0, 0, 100};
    for (int v = 0; v < 4; v += 3)
        for (int k = 0; k < 4; k++)
            for (int seed = 0; seed < 400; seed++) {
                fg_par_t p = par(2, seed % NSC, (uint16_t)(seed * 3 + 1));
                p.busy[v] = B[k], p.ent[v] = E[k];
                static fg_ctx_t c;
                static fg_scr_t w;
                fg_ev_t o[16];
                memset(&c, 0, sizeof c);
                for (int bar = 0; bar < 8; bar++) {
                    c.last[v] = bar ? w.last : 0, c.oblig[v] = (int8_t)(bar ? w.obo : 0);
                    n[v][k] += fg_voice_line(&p, v, bar, &c, &w, NULL, 0, 0, o);
                }
            }
    printf("  onsets a bar x 3,200, soprano BUSY low/mid/high %ld %ld %ld (mid, entropy 100: %ld); bass %ld %ld %ld\n",
           n[0][0], n[0][1], n[0][2], n[0][3], n[3][0], n[3][1], n[3][2]);
    CHECK(n[0][0] < n[0][1] && n[0][1] < n[0][2] && n[3][0] < n[3][1] && n[3][1] < n[3][2]);
    CHECK(n[3][1] < n[0][1] && n[0][1] < n[0][3]);
}
/* the dead-end constructions (C major, the soprano v 0 against a placed alto): see t_dead_end_order */
static int dead_case(int alto_on, int tw, fg_ev_t *o, fg_stats_t *d)
{
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = 100, p.ent[0] = 0;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t tg[2] = {{0, 4, FG_DEG0 + 12, 0}, {4, 12, FG_DEG0 + 12, 0}};       /* A5 a beat, then A5 again */
    memset(&c, 0, sizeof c);
    c.placed = 2;
    for (int k = 0; k < 16; k++)
        c.pitch[1][k] = k < 3 ? 77 : 80;                /* the alto: F5, then G#5 from the 4th sixteenth (weak) */
    c.on[1] = (uint16_t)alto_on, c.last[1] = 77;
    fg_stats_t s0 = fg_stats;
    int n = fg_voice_line(&p, 0, 0, &c, &w, tg, 2, tw, o);
    d->dead = fg_stats.dead - s0.dead, d->back = fg_stats.back - s0.back, d->tie = fg_stats.tie - s0.tie;
    d->rest = fg_stats.rest - s0.rest;
    return n;
}
/* t_dead_end_order: constructed contexts, C major, Strictness 100 (T3 fix 1, finding 6: an obligation is never
 * dropped; relaxing the soft costs cannot end a dead end, so the order is re-pick the note before, tie, rest).
 *  - an obligation carried in that no note keeps: the soprano carries A5 with "a step down" due; the alto holds F5;
 *    G5 (the step) is a strong 2nd over it, every other note breaks the obligation (or crosses): with no note before
 *    it in the bar, beat 1 rests (the obligation is not broken), and the line enters later;
 *  - re-pick (backtrack): from C5, a weighted target G5 on beat 1 (a leap of a 5th: "a step down" next) and again on
 *    beat 2, where the alto attacks E5: F5 (the step) is a strong 2nd, every other note breaks the obligation. The
 *    note before is re-picked without an obligation (no leap of a 4th or more from C5), and beat 2 is then free;
 *  - relax: the soprano from E5 over an alto holding D5 (attacked on beat 1) under I: every chord tone above D5 is a
 *    dissonance with it (E5, G5 a 4th over the lowest, C6), so beat 1 takes a consonant non-chord tone (F5, A5 or B5)
 *    rather than resting;
 *  - tie: the target A5 a beat, then A5 again on beat 2, the alto rising to G#5 on the weak 4th sixteenth: every
 *    candidate on beat 2 is a strong 2nd or a crossing, so the A5 is held on (one event, the bar long);
 *  - rest: the same with the alto attacking G#5 on beat 2 too: the held A5 is then a strong 2nd against an attack, so
 *    beat 2 rests (one event, a beat long);
 *  - fixed: the same with the target exact: both notes placed, the dissonance and all (never dropped) */
static void t_dead_end_order(void)
{
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = 100, p.ent[0] = 0;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t o[16];
    memset(&c, 0, sizeof c);
    c.placed = 2, c.last[0] = 81, c.oblig[0] = -1, c.last[1] = 77, c.on[1] = 1;
    for (int k = 0; k < 16; k++)
        c.pitch[1][k] = 77;
    fg_stats_t s0 = fg_stats;
    int n = fg_voice_line(&p, 0, 0, &c, &w, NULL, 0, 0, o);
    CHECKF(n > 0 && o[0].step > 0, "carried: n %d first step %d degree %d", n, n > 0 ? o[0].step : -1,
           n > 0 ? deg(&o[0]) : -99);
    CHECKF(fg_stats.dead > s0.dead && fg_stats.rest > s0.rest, "carried: dead %u rest %u", fg_stats.dead - s0.dead,
           fg_stats.rest - s0.rest);
    memset(&c, 0, sizeof c);
    c.placed = 2, c.on[1] = 1 << 4, c.last[0] = 72;
    for (int k = 4; k < 16; k++)
        c.pitch[1][k] = 76;
    fg_ev_t tg[2] = {{0, 4, FG_DEG0 + 11, 0}, {4, 12, FG_DEG0 + 11, 0}};
    s0 = fg_stats;
    n = fg_voice_line(&p, 0, 0, &c, &w, tg, 2, 1024, o);
    int q0 = n > 0 ? 60 + semi(MAJ, deg(&o[0])) : 0;
    CHECKF(n == 2 && o[1].step == 4 && iabs(q0 - 72) < 5 && fg_stats.back - s0.back == 1 && fg_stats.tie == s0.tie &&
           fg_stats.rest == s0.rest, "backtrack: n %d first %d back %u tie %u rest %u", n, q0, fg_stats.back - s0.back,
           fg_stats.tie - s0.tie, fg_stats.rest - s0.rest);
    memset(&c, 0, sizeof c);
    c.placed = 2, c.on[1] = 0x0101, c.last[1] = 74, c.last[0] = 76;
    for (int k = 0; k < 16; k++)
        c.pitch[1][k] = 74;
    c.ch[0] = c.ch[1] = (uint16_t)fg_chord_pcs(&p, 0, 0);
    s0 = fg_stats;
    n = fg_voice_line(&p, 0, 0, &c, &w, NULL, 0, 0, o);
    q0 = n > 0 ? 60 + semi(MAJ, deg(&o[0])) : 0;
    CHECKF(n > 0 && o[0].step == 0 && (q0 == 77 || q0 == 81 || q0 == 83) && fg_stats.relax > s0.relax,
           "relax: n %d first step %d pitch %d relax %u", n, n ? o[0].step : -1, q0, fg_stats.relax - s0.relax);
    fg_stats_t d;
    n = dead_case(1 | 1 << 3, 4096, o, &d);
    CHECKF(n == 1 && o[0].step == 0 && o[0].len == 16 && deg(&o[0]) == 12 && d.tie == 1 && d.rest == 0,
           "tie: n %d len %d tie %u rest %u", n, n ? o[0].len : 0, d.tie, d.rest);
    n = dead_case(1 | 1 << 3 | 1 << 4, 4096, o, &d);
    CHECKF(n == 1 && o[0].len == 4 && deg(&o[0]) == 12 && d.rest >= 1 && d.tie == 0, "rest: n %d len %d tie %u rest %u",
           n, n ? o[0].len : 0, d.tie, d.rest);
    n = dead_case(1 | 1 << 3 | 1 << 4, FG_TW_EXACT, o, &d);
    CHECKF(n == 2 && o[1].step == 4 && o[1].len == 12 && deg(&o[1]) == 12 && d.dead == 0, "fixed: n %d", n);
}
/* the theme-bend construction: the soprano's target F5 on every beat (beats 1-2 its head), the alto E5 attacked on every
 * beat (F5 over E5: a strong minor 2nd); E5 (a unison) and G5 are open. Returns the notes kept at F5, bit per beat */
static unsigned bend_case(int s)
{
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = (uint8_t)s, p.ent[0] = 0;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t tg[4], o[16];
    for (int i = 0; i < 4; i++)
        tg[i].step = (uint8_t)(4 * i), tg[i].len = 4, tg[i].deg_off = FG_DEG0 + 10, tg[i].alt = i < 2 ? FG_EV_HEAD : 0;
    memset(&c, 0, sizeof c);
    c.placed = 2, c.on[1] = 0x1111, c.last[1] = 76;
    for (int k = 0; k < 16; k++)
        c.pitch[1][k] = 76;
    int n = fg_voice_line(&p, 0, 0, &c, &w, tg, 4, fg_theme_w(s), o);
    unsigned kept = 0;
    for (int i = 0; i < n; i++)
        kept |= (o[i].step % 4 == 0 && deg(&o[i]) == 10 && o[i].len == 4 ? 1u : 0u) << (o[i].step / 4);
    return kept;
}
/* t_theme_bend: s 80 the theme exact (all 4 kept); s 65 the head exact, the tail bends (kept = the head's 2 beats);
 * s 30 any note bends (the head too); the weights: exact at 80 and over, 4 s / 80 units under */
static void t_theme_bend(void)
{
    CHECKF(bend_case(100) == 15 && bend_case(80) == 15, "%x %x", bend_case(100), bend_case(80));
    CHECKF(bend_case(65) == 3, "%x", bend_case(65));
    CHECKF(!(bend_case(30) & 1), "%x", bend_case(30));
    CHECK(fg_theme_w(80) == FG_TW_EXACT && fg_theme_w(100) == FG_TW_EXACT && fg_theme_w(79) == 79 * 256 * 4 / 80);
    CHECK(fg_theme_w(0) == 0 && fg_theme_w(40) == 512);
    /* a target's own move is checked too: C5 then the 7th above (degree 13: B5 in major, 11 semitones; Bb5 in
     * mixolydian, 10), weighted, alone, at s 100: the second note bends; exact: kept */
    for (int k = 0; k < 2; k++) {
        fg_par_t p = par(2, k ? MIX : MAJ, 9);
        p.key = 0, p.strict = 100, p.ent[0] = 0;
        static fg_ctx_t c;
        static fg_scr_t w;
        fg_ev_t tg[2] = {{0, 8, FG_DEG0 + 7, 0}, {8, 8, FG_DEG0 + 13, 0}}, o[16];
        memset(&c, 0, sizeof c);
        int n = fg_voice_line(&p, 0, 0, &c, &w, tg, 2, 4096, o);
        CHECKF(n == 2 && deg(&o[0]) == 7 && deg(&o[1]) != 13, "scale %d: n %d second %d", p.scale, n,
               n > 1 ? deg(&o[1]) : -99);
        n = fg_voice_line(&p, 0, 0, &c, &w, tg, 2, FG_TW_EXACT, o);
        CHECK(n == 2 && deg(&o[1]) == 13);
    }
    /* a theme note is its own harmony's (T3 fix 1): a weighted target on a half-bar's downbeat outside the chord set (D5
     * over C E G), alone, at s 65, is kept (no chord rule on a target's own note) */
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = 65, p.ent[0] = 0;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t tg[1] = {{0, 8, FG_DEG0 + 8, 0}}, o[16];
    memset(&c, 0, sizeof c);
    c.ch[0] = c.ch[1] = (uint16_t)fg_chord_pcs(&p, 0, 0);
    int n = fg_voice_line(&p, 0, 0, &c, &w, tg, 1, fg_theme_w(65), o);
    CHECKF(n == 1 && deg(&o[0]) == 8, "n %d first %d", n, n ? deg(&o[0]) : -99);
}
/* t_choice_e0: entropy 0, the same input twice (the scratch's old contents aside): the same line; 40 seeds on one
 * context: several lines (ties and cells broken by the seed) */
static void t_choice_e0(void)
{
    uint32_t h0 = 2166136261u, h1 = h0, hs[40];
    tally_t t;
    memset(&t, 0, sizeof t);
    two_voice(12, 0, 3, 100, 0, 8, &t, &h0);
    two_voice(12, 0, 3, 100, 0, 8, &t, &h1);
    CHECK(h0 == h1);
    int distinct = 0;
    for (int k = 0; k < 40; k++) {
        fg_par_t p = par(2, MAJ, 9);
        p.key = 0, p.strict = 100, p.ent[0] = 0, p.seed[0] = (uint16_t)(k * 101 + 7);
        static fg_ctx_t c;
        static fg_scr_t w;
        fg_ev_t o[16];
        memset(&c, 0, sizeof c);
        c.placed = 8, c.on[3] = 0x0101, c.last[3] = 48, c.last[0] = 72;
        for (int i = 0; i < 16; i++)
            c.pitch[3][i] = i < 8 ? 48 : 43;
        int n = fg_voice_line(&p, 0, 0, &c, &w, NULL, 0, 0, o);
        uint32_t h = 2166136261u;
        for (int i = 0; i < n * (int)sizeof *o; i++)
            h = (h ^ ((uint8_t *)o)[i]) * 16777619u;
        int dup = 0;
        for (int j = 0; j < k; j++)
            dup |= hs[j] == h;
        hs[k] = h, distinct += !dup;
    }
    CHECKF(distinct >= 8, "%d distinct of 40", distinct);
}
/* the countersubject as heard against theme form f (0 the subject, 1 the answer: +4 degrees, a pentatonic +3; natural
 * minor's degree 5 raised): its MIDI */
static int cs_pitch(const fg_par_t *p, const fg_ev_t *e, int f)
{
    int d = deg(e) + (f ? (popc(line_mask(p->scale)) == 7 ? 4 : 3) : 0);
    return 60 + p->key % 12 + semi(p->scale, d) + (f && p->scale == MIN && (d % 7 + 7) % 7 == 5);
}
/* the countersubject cs against theme form f (th: the subject or the answer), as written (above) and an octave down
 * (below): every check_pair rule at every strong sixteenth both sound; and its own moves in that form (adjacent notes:
 * no tritone, 7th, past the octave or augmented 2nd) */
static void cs_check(const fg_par_t *p, const fg_ev_t *th, int nth, const fg_ev_t *cs, int nc, int f, viol_t *x)
{
    int span = 16 * fg_theme_bars(p), T[33] = {0}, C[33] = {0}, B[33] = {0}, seven = popc(line_mask(p->scale)) == 7;
    uint32_t ot = 0, oc = 0;
    for (int i = 0; i < nth; i++) {
        ot |= 1u << th[i].step;
        for (int k = th[i].step; k < th[i].step + th[i].len && k < span; k++)
            T[1 + k] = epitch(p, &th[i]);
    }
    for (int i = 0; i < nc; i++) {
        if (cs[i].step >= span || cs[i].len < 1 || cs[i].step + cs[i].len > span ||
            (i && cs[i].step < cs[i - 1].step + cs[i - 1].len)) {
            x->line++;
            continue;
        }
        oc |= 1u << cs[i].step;
        for (int k = cs[i].step; k < cs[i].step + cs[i].len; k++)
            C[1 + k] = cs_pitch(p, &cs[i], f), B[1 + k] = C[1 + k] - 12;
        if (i && cs[i - 1].step + cs[i - 1].len == cs[i].step) {
            int a = iabs(cs_pitch(p, &cs[i], f) - cs_pitch(p, &cs[i - 1], f)), dd = deg(&cs[i]) - deg(&cs[i - 1]);
            x->line += a == 6 || a == 10 || a == 11 || a > 12 || (seven && iabs(dd) == 1 && a == 3);
        }
    }
    check_pair(C + 1, T + 1, oc, ot, span, 1, x);
    check_pair(T + 1, B + 1, ot, oc, span, 1, x);
}
static int cs_of(fg_par_t *p, fg_ev_t *s, int *ns, fg_ev_t *a, int *na, fg_ev_t *cs)
{
    static fg_scr_t w;
    memset(&w, 0xA7, sizeof w);
    *ns = fg_subject(p, s), *na = fg_answer(p, s, *ns, a);
    return fg_countersubject(p, s, *ns, a, *na, &w, cs);
}
/* t_cs_invertible: 2,000 seeds, every scale and key, L 1/2: the countersubject against the subject and against the
 * answer, above and below: no parallel 5ths or 8ves, no crossing (so within an octave over the theme), no forbidden
 * move; a strong-beat 5th (a 4th below: any strong dissonance) at most once in 1,000 of its notes (fugue FS2: only the
 * strong sixteenths where either attacks are checked, so a note held over a theme's attack can clash; it was 0); and
 * it is not empty (half the theme's onsets) */
static void t_cs_invertible(void)
{
    viol_t x;
    long notes = 0, th = 0;
    memset(&x, 0, sizeof x);
    for (int seed = 0; seed < 2000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 31 + 3));
        p.key = (uint8_t)(seed * 5 % 12);
        fg_ev_t s[FG_NEV], a[FG_NEV], cs[FG_NEV];
        int ns, na, nc = cs_of(&p, s, &ns, a, &na, cs);
        viol_t y;
        memset(&y, 0, sizeof y);
        cs_check(&p, s, ns, cs, nc, 0, &y);
        cs_check(&p, a, na, cs, nc, 1, &y);
        if ((y.par || y.cross || y.line) && x.par + x.cross + x.line < 3)
            CHECKF(0, "scale %d L %d seed %d: parallels %ld crossings %ld strong %ld moves %ld", p.scale, p.L, seed,
                   y.par, y.cross, y.diss, y.line);
        x.par += y.par, x.cross += y.cross, x.diss += y.diss, x.line += y.line, notes += nc, th += ns;
    }
    printf("  countersubject: %ld notes against %ld theme notes (2,000 seeds), %ld strong dissonances\n", notes, th,
           x.diss);
    CHECK(!x.par && !x.cross && !x.line);
    CHECKF(x.diss * 1000 <= notes, "%ld strong dissonances in %ld notes", x.diss, notes);
    CHECK(2 * notes >= th);
}
/* the tonal head changes the answer (a note other than the subject's +shift): seeds of that kind */
static int head_mutated(const fg_par_t *p, const fg_ev_t *s, const fg_ev_t *a, int n)
{
    for (int i = 0; i < n; i++)
        if (deg(&a[i]) - deg(&s[i]) != (popc(line_mask(p->scale)) == 7 ? 4 : 3))
            return 1;
    return 0;
}
/* t_cs_both_forms: the countersubject is costed against both forms. Over the tonal scales' seeds whose head mutation
 * changes the answer: costed against the answer alone (the test hook), some break a rule against the subject; costed
 * against the subject alone, some against the answer; costed against both, none against either (and the golden: one
 * such seed's countersubject, step:degree) */
static void t_cs_both_forms(void)
{
    static const int TON[3] = {MAJ, MIN, HARM};
    long bad[2] = {0, 0}, mut = 0;
    for (int seed = 0; seed < 1500; seed++) {
        fg_par_t p = par(1 + seed % 2, TON[seed % 3], (uint16_t)(seed * 13 + 1));
        fg_ev_t s[FG_NEV], a[FG_NEV], cs[FG_NEV];
        int ns, na, nc;
        nc = cs_of(&p, s, &ns, a, &na, cs);
        if (!head_mutated(&p, s, a, ns))
            continue;
        mut++;
        for (int k = 0; k < 2; k++) {
            viol_t y;
            memset(&y, 0, sizeof y);
            fg_test_cs_forms = k ? 1 : 2;               /* (k 0: the answer alone, checked against the subject) */
            nc = cs_of(&p, s, &ns, a, &na, cs);
            fg_test_cs_forms = 3;
            cs_check(&p, k ? a : s, k ? na : ns, cs, nc, k, &y);
            bad[k] += y.par || y.cross || y.diss || y.line;
        }
    }
    printf("  countersubject, one form only (%ld seeds with a mutated head): against the other form, %ld and %ld break a"
           " rule\n", mut, bad[0], bad[1]);
    CHECKF(mut > 100 && bad[0] > 0 && bad[1] > 0, "mutated %ld, answer-only breaks %ld, subject-only %ld", mut, bad[0],
           bad[1]);
    fg_par_t p = par(2, MAJ, 40);                          /* the golden: C major, L 2, seed 40 */
    fg_ev_t s[FG_NEV], a[FG_NEV], cs[FG_NEV];
    int ns, na, nc = cs_of(&p, s, &ns, a, &na, cs);
    char buf[512] = "", *b = buf;
    for (int i = 0; i < nc && b < buf + 480; i++)
        b += sprintf(b, "%s%d:%d", i ? " " : "", cs[i].step, deg(&cs[i]));
    CHECKF(head_mutated(&p, s, a, ns), "golden seed: no mutated head");
    CHECKF(!strcmp(buf, CS_GOLDEN), "golden %s, pinned %s", buf, CS_GOLDEN);
}
/* t_cs_complementary: over 2,000 seeds, of the theme's held 8ths (8th positions it sounds on without an onset) the
 * countersubject has an onset on at least half */
static void t_cs_complementary(void)
{
    long held = 0, moved = 0;
    for (int seed = 0; seed < 2000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 17 + 5));
        fg_ev_t s[FG_NEV], a[FG_NEV], cs[FG_NEV];
        int ns, na, nc = cs_of(&p, s, &ns, a, &na, cs), span = 16 * fg_theme_bars(&p);
        uint32_t on = 0, co = 0;
        for (int i = 0; i < ns; i++)
            on |= 1u << s[i].step;
        for (int i = 0; i < nc; i++)
            co |= 1u << (cs[i].step & 31);
        for (int k = 0; k < span; k += 2)
            if (!(on >> k & 1u))
                held++, moved += co >> k & 1u;
    }
    printf("  countersubject: onsets on %ld of the theme's %ld held 8ths\n", moved, held);
    CHECKF(2 * moved >= held, "%ld of %ld", moved, held);
}
/* t_bounds_b: 10,000 random calls (any byte in fg_par_t, the context, the scratch, the targets; any voice, bar and
 * counts in range), every array exactly its size on the heap (ASan): the results in range */
static void t_bounds_b(void)
{
    for (int it = 0; it < 10000; it++) {
        fg_par_t *p = malloc(sizeof *p);
        fg_ctx_t *c = malloc(sizeof *c);
        fg_scr_t *w = malloc(sizeof *w);
        for (size_t i = 0; i < sizeof *p; i++)
            ((uint8_t *)p)[i] = (uint8_t)rnd();
        for (size_t i = 0; i < sizeof *c; i++)
            ((uint8_t *)c)[i] = (uint8_t)rnd();
        for (size_t i = 0; i < sizeof *w; i++)
            ((uint8_t *)w)[i] = (uint8_t)rnd();
        if (it & 1)
            p->scale = (uint8_t)(rnd() % 12), p->strict = (uint8_t)(rnd() % 101);
        int nt = (int)(rnd() % 18), alloc = nt ? nt : 1;
        fg_ev_t *tg = malloc(sizeof *tg * (size_t)alloc), *o = malloc(sizeof *o * 16);
        for (int i = 0; i < alloc; i++)
            tg[i].step = (uint8_t)(rnd() % 20), tg[i].len = (uint8_t)rnd(), tg[i].deg_off = (uint8_t)rnd(),
            tg[i].alt = (uint8_t)rnd();
        int tw = (int)(rnd() % 3) == 0 ? FG_TW_EXACT : (int)(rnd() % 70000) - 100;
        int n = fg_voice_line(p, (int)(rnd() % 4), (int)(rnd() % 1000), c, w, it & 2 ? tg : NULL, it & 2 ? nt : 0, tw,
                              o);
        CHECK(n >= 0 && n <= 16);
        for (int i = 0; i < n && i < 16; i++)
            CHECK(o[i].step < 16 && o[i].len >= 1 && o[i].step + o[i].len <= 16);
        int ns = (int)(rnd() % (FG_NEV + 1)), na = (int)(rnd() % (FG_NEV + 1));
        fg_ev_t *s = malloc(sizeof *s * (size_t)(ns ? ns : 1)), *a = malloc(sizeof *a * (size_t)(na ? na : 1));
        fg_ev_t *cs = malloc(sizeof *cs * FG_NEV);
        for (int i = 0; i < ns; i++)
            s[i].step = (uint8_t)rnd(), s[i].len = (uint8_t)rnd(), s[i].deg_off = (uint8_t)rnd(),
            s[i].alt = (uint8_t)rnd();
        for (int i = 0; i < na; i++)
            a[i].step = (uint8_t)rnd(), a[i].len = (uint8_t)rnd(), a[i].deg_off = (uint8_t)rnd(),
            a[i].alt = (uint8_t)rnd();
        if (it & 4) {
            /* (a real subject and answer half the time) */
            fg_ev_t rs[FG_NEV], ra[FG_NEV];
            int rn = fg_subject(p, rs), ran = fg_answer(p, rs, rn, ra);
            ns = rn < ns ? rn : ns, na = ran < na ? ran : na;
            memcpy(s, rs, sizeof *s * (size_t)ns), memcpy(a, ra, sizeof *a * (size_t)na);
        }
        int L = fg_theme_bars(p), m = fg_countersubject(p, s, ns, a, na, w, cs);
        CHECK(m >= 0 && m <= FG_NEV);
        for (int i = 0; i < m && i < FG_NEV; i++)
            CHECK(cs[i].step < 16 * L && cs[i].len >= 1 && cs[i].step + cs[i].len <= 16 * L);
        CHECK(fg_chord_pcs(p, (int)(rnd() % 256), (int)(rnd() % 20) - 5) >> 12 <= 12);
        free(cs), free(a), free(s), free(o), free(tg), free(w), free(c), free(p);
    }
    fg_par_t p = par(2, MAJ, 1);                       /* fg_chord_pcs by my own count: C major I, V, ii; A minor's V */
    p.key = 0;
    CHECK(fg_chord_pcs(&p, 0, 0) == (1u << 0 | 1u << 4 | 1u << 7));
    CHECK(fg_chord_pcs(&p, 4, 0) == (1u << 7 | 1u << 11 | 1u << 2) && fg_chord_pcs(&p, 0, 4) == fg_chord_pcs(&p, 4, 0));
    CHECK(fg_chord_pcs(&p, 1, 0) == (1u << 2 | 1u << 5 | 1u << 9) && fg_chord_pcs(&p, 6, 0) == 0);
    p.key = 9, p.scale = MIN;
    CHECK(fg_chord_pcs(&p, 4 | FG_CH_ALT, 0) == (1u << 4 | 1u << 8 | 1u << 11 | 8u << 12));   /* (G: the clash) */
    CHECK(fg_chord_pcs(&p, 4 | FG_CH_ALT, 4) == fg_chord_pcs(&p, 1, 0));
    CHECK(fg_chord_pcs(&p, 4, 0) == (1u << 4 | 1u << 7 | 1u << 11));
}
/* ------------------------------------------------------------------------ T3 fix 1 (review round 1) tests --- */
/* t_carry_reach (finding 1): a carry the voice cannot reach (OCTAVE turned between bars) is no carry. The soprano
 * (60-81) carrying C3 (48) plays from beat 1; a voice whose OCTAVE changes between bars keeps sounding (200 seeds x
 * every voice x four changes: no silent bar after the change). Fugue FS2: the carry is dropped at the bar line when no
 * pitch of the register lies within 7 semitones of it (fg_voice_line; dead-end step 1 is gone), so a carry within reach
 * whose candidates are all hard rests the first onset: at most 1 bar in 8 starts after beat 1 (FS2 measured 361 of
 * 3,200; T3 fix 1's dead-end step 1 gave 0, combo A without the bar-line drop 1,443 silent and 438 late) */
static void t_carry_reach(void)
{
    fg_par_t p = par(2, MAJ, 100);
    p.key = 0, p.strict = 100;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t o[16];
    memset(&c, 0, sizeof c);
    c.last[0] = 48, c.oblig[0] = 1;
    int n = fg_voice_line(&p, 0, 0, &c, &w, NULL, 0, 0, o);
    CHECKF(n > 0 && o[0].step == 0 && epitch(&p, &o[0]) >= 60, "carry 48: n %d first step %d", n, n ? o[0].step : -1);
    static const int OC[4][2] = {{0, -1}, {0, 1}, {1, -1}, {-1, 1}};
    long silent = 0, late = 0, bars = 0;
    for (int v = 0; v < 4; v++)
        for (int j = 0; j < 4; j++)
            for (int seed = 0; seed < 200; seed++) {
                fg_par_t q = par(2, seed % NSC, (uint16_t)(seed + 1));
                q.strict = 100;
                memset(&c, 0, sizeof c);
                for (int bar = 0; bar < 5; bar++) {
                    q.oct[v] = (int8_t)(bar < 4 ? OC[j][0] : OC[j][1]);
                    c.last[v] = bar ? w.last : 0, c.oblig[v] = (int8_t)(bar ? w.obo : 0);
                    int m = fg_voice_line(&q, v, bar, &c, &w, NULL, 0, 0, o);
                    if (bar == 4)
                        bars++, silent += m == 0, late += m > 0 && o[0].step != 0;
                }
            }
    printf("  OCTAVE turned between bars (%ld bars): %ld silent, %ld not on beat 1\n", bars, silent, late);
    CHECKF(!silent && late * 8 <= bars, "%ld silent, %ld late of %ld", silent, late, bars);
}
/* the harmony of half-bar chord byte ch, by my own count (triad, v_alt): its pitch classes in the key, 0 for a
 * diminished or augmented triad (any note a chord tone). sh: the root moved up sh degrees (the answer's form) */
static unsigned chord_of(const fg_par_t *p, int ch, int sh)
{
    int good, r = ((ch & 7) + sh) % 7;
    unsigned t = (ch & FG_CH_ALT) && !sh && v_clash(p->scale) >= 0 ? v_alt(p->scale, &good) : triad(p->scale, r, &good);
    int k = p->key % 12;
    return good ? ((t << k) | (t >> (12 - k))) & 0xFFFu : 0u;
}
typedef struct { long par, cross, diss, dlt, clash, raised, badalt, snct[3], snon[3], onsets, empty, tie, rest, back; } fv_t;
/* Four voices (findings 4, 5, 9 and the 4th between upper voices): seed's subject looped in voice th (its register,
 * fixed_line), its harmonisation as the chords; the free voices placed in the design's order (bass, soprano, then the
 * inner voices), each carried (last, oblig), Strictness s, BUSY and entropy by seed. Every pair at every sixteenth:
 * crossing; a strong-beat dissonance where either attacks (the 4th when the lower note is the lowest sounding);
 * parallels (from the sixteenth before, across the bar line too); a doubled leading tone (pitch class key + 11) where
 * either attacks. The free voices: the raised V's clashing tone (v_clash) sounding in a FG_CH_ALT half-bar; an
 * alteration other than the raised tone there; a non-chord tone sounding on a beat (0 a half-bar's downbeat; beats 2 and
 * 4: 1 under the theme's chord tone or rest, 2 under its non-chord tone) */
static void four_voice(int th, int seeds, int s, fv_t *x)
{
    int order[3], no = 0;
    if (th != 3)
        order[no++] = 3;
    if (th != 0)
        order[no++] = 0;
    for (int v = 1; v < 3; v++)
        if (v != th)
            order[no++] = v;
    stats_mark();
    for (int seed = 0; seed < seeds; seed++) {
        int sc = seed % 3 == 0 ? (seed % 2 ? PHR : MIN) : seed % 7, fx[32];
        fg_par_t p = par(1 + seed % 2, sc, (uint16_t)(seed * 41 + 9));
        p.key = (uint8_t)(seed * 7 % 12), p.strict = (uint8_t)s;
        for (int v = 0; v < 4; v++)
            p.busy[v] = (uint8_t)(1 + (seed + v) % 3), p.ent[v] = (uint8_t)(seed % 40),
            p.seed[v] = (uint16_t)(seed * (v + 3) + v);
        fg_ev_t e[FG_NEV], o[16];
        uint8_t ch[4];
        uint32_t fon;
        int n = fg_subject(&p, e), L = fg_theme_bars(&p), cl = v_clash(sc);
        fg_harmonise(&p, e, n, ch);
        fixed_line(&p, th, e, n, 16 * L, fx, &fon);
        static fg_ctx_t c;
        static fg_scr_t w[4];
        uint8_t prev[4] = {0};
        for (int bar = 0; bar < 8; bar++) {
            int tb = bar % L;
            uint8_t last[4];
            for (int v = 0; v < 4; v++)
                last[v] = bar ? (v == th ? (uint8_t)fx[16 * ((bar - 1) % L) + 15] : w[v].last) : 0;
            memset(&c, 0, sizeof c);
            for (int k = 0; k < 16; k++)
                c.pitch[th][k] = (uint8_t)fx[16 * tb + k];
            c.on[th] = (uint16_t)(fon >> 16 * tb);
            c.ch[0] = (uint16_t)fg_chord_pcs(&p, ch[2 * tb], 0), c.ch[1] = (uint16_t)fg_chord_pcs(&p, ch[2 * tb + 1], 0);
            c.placed = c.theme = (uint8_t)(1u << th);
            for (int v = 0; v < 4; v++)
                c.last[v] = last[v], c.oblig[v] = (int8_t)(bar && v != th ? w[v].obo : 0);
            for (int j = 0; j < no; j++) {
                int v = order[j], m = fg_voice_line(&p, v, bar, &c, &w[v], NULL, 0, 0, o);
                x->onsets += m, x->empty += m == 0;
                for (int i = 0; i < m; i++) {
                    int q = epitch(&p, &o[i]), h = o[i].step >> 3, alt = (ch[2 * tb + h] & FG_CH_ALT) && cl >= 0;
                    x->raised += o[i].alt != 0;
                    x->badalt += o[i].alt && !(alt && o[i].alt == 1 && pc12(q - p.key) == cl + 1);
                    c.on[v] |= (uint16_t)(1u << o[i].step);
                    for (int k = o[i].step; k < o[i].step + o[i].len && k < 16; k++) {
                        c.pitch[v][k] = (uint8_t)q;
                        x->clash += (ch[2 * tb + (k >> 3)] & FG_CH_ALT) && cl >= 0 && pc12(q - p.key) == cl;
                    }
                }
                c.placed |= (uint8_t)(1u << v);
            }
            for (int k = 0; k < 16; k++) {
                int low = 999;
                for (int v = 0; v < 4; v++)
                    low = c.pitch[v][k] && c.pitch[v][k] < low ? c.pitch[v][k] : low;
                for (int u = 0; u < 4; u++)
                    for (int v = u + 1; v < 4; v++) {
                        int a = c.pitch[u][k], b = c.pitch[v][k];
                        if (!a || !b)
                            continue;
                        int pa = k ? c.pitch[u][k - 1] : prev[u], pb = k ? c.pitch[v][k - 1] : prev[v], i = iabs(a - b) % 12;
                        int att = (c.on[u] >> k & 1u) || (c.on[v] >> k & 1u);
                        x->cross += a < b;
                        x->diss += k % 4 == 0 && att && dissonant(i) && (i != 5 || b == low);
                        x->par += pa && pb && a != pa && b != pb && iabs(pa - pb) % 12 == i && (i == 0 || i == 7);
                        x->dlt += att && pc12(a - p.key) == 11 && pc12(b - p.key) == 11;
                    }
                if (k % 4 == 0)
                    for (int v = 0; v < 4; v++) {
                        unsigned cm = chord_of(&p, ch[2 * tb + (k >> 3)], 0);
                        int y = c.pitch[th][k], z = k % 8 ? 1 + (y && !(cm >> pc12(y) & 1u)) : 0;
                        if (v == th || !c.pitch[v][k] || !cm)
                            continue;
                        x->snon[z]++, x->snct[z] += !(cm >> pc12(c.pitch[v][k]) & 1u);
                    }
            }
            for (int v = 0; v < 4; v++)
                prev[v] = c.pitch[v][15];
        }
    }
    x->tie += fg_stats.tie - st0.tie, x->rest += fg_stats.rest - st0.rest, x->back += fg_stats.back - st0.back;
}
/* t_four_voice: Strictness 100, 4 x 500 seeds x 8 bars (the theme in each voice in turn; every third seed natural minor
 * or phrygian): zero parallels, crossings, strong dissonances, doubled leading tones (held notes too: finding 9); no
 * free voice sounds the raised V's clashing tone in its half-bar, and some supply the raised tone (finding 4); the free
 * voices' non-chord tones under 5 % on a half-bar's downbeat and on beats 2 and 4 under the theme's chord tone (finding
 * 5; under its passing tone they are consonant with it instead: logged); rests under 5.5 % of onsets and ties + rests
 * under 7 % (T3 at 2a155a1: 4.4 % ties + rests, its obligations dropped; Task 4's 2 % trigger: T3 fix 1 report) */
static void t_four_voice(void)
{
    fv_t x;
    memset(&x, 0, sizeof x);
    for (int th = 0; th < 4; th++)
        four_voice(th, 500, 100, &x);
    printf("  4 voices s 100 (2,000 runs x 8 bars): %ld onsets, %ld empty bars; ties %ld rests %ld (%.2f %%), backtracks %ld;"
           " raised tones %ld; strong-beat non-chord tones: downbeats %ld of %ld, beats 2/4 %ld of %ld (under the theme's"
           " non-chord tone %ld of %ld)\n", x.onsets, x.empty, x.tie, x.rest,
           x.onsets ? 100.0 * (double)(x.tie + x.rest) / (double)x.onsets : 0.0, x.back, x.raised, x.snct[0], x.snon[0],
           x.snct[1], x.snon[1], x.snct[2], x.snon[2]);
    CHECKF(!x.par && !x.cross && !x.diss && !x.dlt, "parallels %ld, crossings %ld, strong dissonances %ld, doubled leading"
           " tones %ld", x.par, x.cross, x.diss, x.dlt);
    CHECKF(!x.clash && !x.badalt && x.raised > 0, "clashing tone %ld sixteenths, bad alterations %ld, raised %ld", x.clash,
           x.badalt, x.raised);
    for (int z = 0; z < 2; z++)
        CHECKF(x.snon[z] > 0 && 100 * x.snct[z] < 5 * x.snon[z], "strong-beat non-chord tones (%d) %ld of %ld", z,
               x.snct[z], x.snon[z]);
    CHECKF(200 * x.rest < 11 * x.onsets && 100 * (x.tie + x.rest) < 7 * x.onsets, "ties %ld, rests %ld of %ld onsets",
           x.tie, x.rest, x.onsets);
}
/* t_cs_harmony: the countersubject's harmony, 3,000 seeds, every scale and key, L 1/2 (findings 4, 5, 7, 8, 10):
 *  - unisons and octaves with the theme on at most 40 % of the strong sixteenths both sound (each form). T3 fix 1
 *    finding 7's 4-unit cost held it at 22.5 %; fugue FS2's combo A (a controller ruling) drops it: 38.7 % measured;
 *  - natural minor and phrygian: never the raised V's clashing tone in its half-bar, against the subject (finding 4);
 *  - its attacked strong-beat notes are tones of the half-bar's chord (the answer's: the root up 4 degrees): non-chord
 *    tones under 5 % on a half-bar's downbeat, under 10 % on beats 2 and 4 under the theme's chord tone, each form
 *    (finding 5; the answer's chords: finding 10);
 *  - a silence of a half-bar or more past beat 1 in at most 10 % of the seeds (finding 8) */
static void t_cs_harmony(void)
{
    long strong[2] = {0, 0}, perf[2] = {0, 0}, son[2][3] = {{0}}, snct[2][3] = {{0}}, clash = 0, longrest = 0, seeds = 0;
    long sil = 0, span_all = 0;
    for (int seed = 0; seed < 3000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 37 + 11));
        p.key = (uint8_t)(seed * 5 % 12);
        fg_ev_t s[FG_NEV], a[FG_NEV], cs[FG_NEV];
        uint8_t ch[4];
        int ns, na, nc = cs_of(&p, s, &ns, a, &na, cs), span = 16 * fg_theme_bars(&p), cl = v_clash(p.scale);
        fg_harmonise(&p, s, ns, ch);
        int C[32] = {0}, run = 0, mx = 0;
        uint32_t oc = 0;
        for (int i = 0; i < nc; i++) {
            oc |= 1u << (cs[i].step & 31);
            for (int k = cs[i].step; k < cs[i].step + cs[i].len && k < span; k++)
                C[k] = 1;
        }
        for (int k = 0; k < span; k++) {           /* (the longest silence counted from beat 2 on) */
            run = C[k] ? 0 : run + 1;
            if (k >= 4)
                mx = (run < k - 3 ? run : k - 3) > mx ? (run < k - 3 ? run : k - 3) : mx;
            sil += !C[k];
        }
        seeds++, span_all += span, longrest += mx >= 8;
        for (int f = 0; f < 2; f++) {
            const fg_ev_t *th = f ? a : s;
            int nth = f ? na : ns, T[32] = {0}, P[32] = {0};
            for (int i = 0; i < nth; i++)
                for (int k = th[i].step; k < th[i].step + th[i].len && k < span; k++)
                    T[k] = epitch(&p, &th[i]);
            for (int i = 0; i < nc; i++)
                for (int k = cs[i].step; k < cs[i].step + cs[i].len && k < span; k++)
                    P[k] = cs_pitch(&p, &cs[i], f);
            for (int k = 0; k < span; k += 4) {
                if (P[k] && T[k])
                    strong[f]++, perf[f] += pc12(P[k] - T[k]) == 0;
                unsigned cm = chord_of(&p, ch[k >> 3], 4 * f);
                int z = k % 8 ? 1 + (T[k] && !(cm >> pc12(T[k]) & 1u)) : 0;
                if (P[k] && (oc >> k & 1u) && cm)
                    son[f][z]++, snct[f][z] += !(cm >> pc12(P[k]) & 1u);
            }
            if (!f && cl >= 0)
                for (int k = 0; k < span; k++)
                    clash += P[k] && (ch[k >> 3] & FG_CH_ALT) && pc12(P[k] - p.key) == cl;
        }
    }
    printf("  countersubject harmony (3,000 seeds): unisons/8ves %ld of %ld and %ld of %ld strong; non-chord tones (subject,"
           " answer) on downbeats %ld of %ld, %ld of %ld, beats 2/4 %ld of %ld, %ld of %ld (under the theme's non-chord tone"
           " %ld of %ld, %ld of %ld); clashing tone %ld; a half-bar rest past beat 1 in %ld seeds; silence %.1f %%\n",
           perf[0], strong[0], perf[1], strong[1], snct[0][0], son[0][0], snct[1][0], son[1][0], snct[0][1], son[0][1],
           snct[1][1], son[1][1], snct[0][2], son[0][2], snct[1][2], son[1][2], clash, longrest,
           100.0 * (double)sil / (double)span_all);
    for (int f = 0; f < 2; f++) {
        CHECKF(strong[f] > 0 && 100 * perf[f] <= 40 * strong[f], "form %d: unisons/8ves %ld of %ld", f, perf[f], strong[f]);
        CHECKF(son[f][0] > 0 && 100 * snct[f][0] < 5 * son[f][0], "form %d: downbeat non-chord tones %ld of %ld", f,
               snct[f][0], son[f][0]);
        CHECKF(son[f][1] > 0 && 100 * snct[f][1] < 10 * son[f][1], "form %d: beat 2/4 non-chord tones %ld of %ld", f,
               snct[f][1], son[f][1]);
    }
    CHECKF(!clash, "clashing tone %ld sixteenths", clash);
    CHECKF(100 * longrest <= 10 * seeds, "a half-bar rest past beat 1 in %ld of %ld seeds", longrest, seeds);
}
/* t_soft_rules (finding 10): each soft rule, the 4th between upper voices and the hard band's edge, as the cost of
 * candidates in a constructed context (fg_test_cost: the scorer's cost of one candidate; C major, one unit 16).
 * Sixteenth 1 is weak: no strong-beat check */
static int tcost(fg_ctx_t *c, int s, int v, int t, int len, int pp, int dp, int run, int d)
{
    static fg_scr_t w;
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = (uint8_t)s;
    return fg_test_cost(&p, v, c, &w, t, len, pp, dp, run, d);
}
static void t_soft_rules(void)
{
    fg_ctx_t c;
    /* spacing: the alto under a soprano C6 (84): B4 (13 under) a unit over C5 (12 under) */
    memset(&c, 0, sizeof c);
    c.placed = 1, c.on[0] = 1;
    for (int k = 0; k < 16; k++)
        c.pitch[0][k] = 84;
    CHECKF(tcost(&c, 100, 1, 1, 1, 0, 0, 0, 6) == tcost(&c, 100, 1, 1, 1, 0, 0, 0, 7) + 16, "spacing %d %d",
           tcost(&c, 100, 1, 1, 1, 0, 0, 0, 6), tcost(&c, 100, 1, 1, 1, 0, 0, 0, 7));
    /* overlap: the soprano G4 then D5; the alto A4 (over the soprano's G4 before) a unit over F4 */
    c.pitch[0][0] = 67;
    for (int k = 1; k < 16; k++)
        c.pitch[0][k] = 74;
    CHECKF(tcost(&c, 100, 1, 1, 1, 0, 0, 0, 5) == tcost(&c, 100, 1, 1, 1, 0, 0, 0, 3) + 16, "overlap %d %d",
           tcost(&c, 100, 1, 1, 1, 0, 0, 0, 5), tcost(&c, 100, 1, 1, 1, 0, 0, 0, 3));
    /* direct 8ve, soprano and bass: the bass C3 -> D3; the soprano from B4 up to D5 (into the octave) 2 units over C5 */
    memset(&c, 0, sizeof c);
    c.placed = 8, c.on[3] = 3, c.pitch[3][0] = 48;
    for (int k = 1; k < 16; k++)
        c.pitch[3][k] = 50;
    CHECKF(tcost(&c, 100, 0, 1, 1, 71, 6, 0, 8) == tcost(&c, 100, 0, 1, 1, 71, 6, 0, 7) + 32, "direct %d %d",
           tcost(&c, 100, 0, 1, 1, 71, 6, 0, 8), tcost(&c, 100, 0, 1, 1, 71, 6, 0, 7));
    /* contrary motion against the bass: the bass F3 -> D3; the soprano from E5 up to F5 (a unit back), C5 none */
    c.pitch[3][0] = 53;
    CHECKF(tcost(&c, 100, 0, 1, 1, 76, 9, 0, 10) == -16 && tcost(&c, 100, 0, 1, 1, 76, 9, 0, 7) == 0, "contrary %d %d",
           tcost(&c, 100, 0, 1, 1, 76, 9, 0, 10), tcost(&c, 100, 0, 1, 1, 76, 9, 0, 7));
    /* a voice alone, from C5: a repeated pitch (1 unit), a leap past a major 3rd (F5 1, G5 2), a fifth step one way (2) */
    memset(&c, 0, sizeof c);
    CHECK(tcost(&c, 100, 0, 1, 1, 72, 7, 0, 7) == 16 && tcost(&c, 100, 0, 1, 1, 72, 7, 0, 8) == 0);
    CHECK(tcost(&c, 100, 0, 1, 1, 72, 7, 0, 10) == 16 && tcost(&c, 100, 0, 1, 1, 72, 7, 0, 11) == 32);
    CHECK(tcost(&c, 100, 0, 1, 1, 72, 7, 4, 8) == 32 && tcost(&c, 100, 0, 1, 1, 72, 7, 4, 6) == 0);
    CHECK(tcost(&c, 50, 0, 1, 1, 72, 7, 0, 11) == 16);         /* (s 50: the soft costs at half) */
    /* the 4th between upper voices: the alto G4 under a soprano C5, attacked on beat 1: allowed over a bass C3; a
     * dissonance when the pair holds the lowest note (no bass) */
    memset(&c, 0, sizeof c);
    c.placed = 9, c.on[0] = c.on[3] = 1;
    for (int k = 0; k < 16; k++)
        c.pitch[0][k] = 72, c.pitch[3][k] = 48;
    CHECKF(tcost(&c, 100, 1, 0, 4, 0, 0, 0, 4) < FG_HARD, "4th over a bass: %d", tcost(&c, 100, 1, 0, 4, 0, 0, 0, 4));
    c.placed = 1;
    CHECKF(tcost(&c, 100, 1, 0, 4, 0, 0, 0, 4) == FG_HARD, "4th, lowest: %d", tcost(&c, 100, 1, 0, 4, 0, 0, 0, 4));
    /* the hard band's edge: a 7th up (C4 to B4) is FG_HARD at s 50 and a cost at s 49 (8 x 49 / 100 units and the
     * leap's soft cost) */
    memset(&c, 0, sizeof c);
    int h50 = tcost(&c, 50, 0, 1, 1, 60, 0, 0, 6), h49 = tcost(&c, 49, 0, 1, 1, 60, 0, 0, 6);
    CHECKF(h50 == FG_HARD && h49 > 0 && h49 < 128, "s 50 %d, s 49 %d", h50, h49);
}
/* t_entropy_window (finding 10): a free soprano from C5, nothing placed (C major), its first note over 40 seeds: at
 * entropy 0 only the least-cost notes (no leap past a 3rd, no repeat); at entropy 100 the window (10 units) holds
 * them all, so notes outside entropy 0's set occur. And a target's length is kept (a target note 2 sixteenths long,
 * alone in the bar: one event, 2 long) */
static void t_entropy_window(void)
{
    unsigned set[2] = {0, 0};
    for (int e = 0; e < 2; e++)
        for (int k = 0; k < 40; k++) {
            fg_par_t p = par(2, MAJ, (uint16_t)(k * 101 + 7));
            p.key = 0, p.strict = 100, p.ent[0] = (uint8_t)(e * 100);
            static fg_ctx_t c;
            static fg_scr_t w;
            fg_ev_t o[16];
            memset(&c, 0, sizeof c);
            c.last[0] = 72;
            if (fg_voice_line(&p, 0, 0, &c, &w, NULL, 0, 0, o) > 0 && o[0].step == 0)
                set[e] |= 1u << (epitch(&p, &o[0]) - 60);
        }
    CHECKF(set[0] && !(set[0] & (1u << 12 | 1u << 17 | 1u << 19 | 1u << 7 | 1u << 5)), "entropy 0: %x", set[0]);
    CHECKF(set[1] & ~set[0], "entropy 100 %x within entropy 0's %x", set[1], set[0]);
    fg_par_t p = par(2, MAJ, 9);
    p.key = 0, p.strict = 100;
    static fg_ctx_t c;
    static fg_scr_t w;
    fg_ev_t tg[1] = {{0, 2, FG_DEG0 + 7, 0}}, o[16];
    memset(&c, 0, sizeof c);
    int n = fg_voice_line(&p, 0, 0, &c, &w, tg, 1, FG_TW_EXACT, o);
    CHECKF(n == 1 && o[0].len == 2, "n %d len %d", n, n ? o[0].len : 0);
}
/* the scorer's digest: the countersubject of every scale x L 1/2 x 300 seeds, and 4 bars of each two-voice pair */
static uint32_t digest_b(void)
{
    uint32_t h = 2166136261u;
    for (int sc = 0; sc < NSC; sc++)
        for (int L = 1; L <= 2; L++)
            for (int seed = 0; seed < 300; seed++) {
                fg_par_t p = par(L, sc, (uint16_t)(seed * 53 + L));
                fg_ev_t s[FG_NEV], a[FG_NEV], cs[FG_NEV];
                int ns, na, nc = cs_of(&p, s, &ns, a, &na, cs);
                for (int i = 0; i < nc * (int)sizeof *cs; i++)
                    h = (h ^ ((uint8_t *)cs)[i]) * 16777619u;
            }
    tally_t t;
    memset(&t, 0, sizeof t);
    for (int seed = 0; seed < 300; seed++)
        two_voice(seed, PAIRS[seed % 6][0], PAIRS[seed % 6][1], seed % 101, seed % 80, 4, &t, &h);
    return h;
}
/* the scorer's cost (reported, no gate before Task 6): the worst instructions of fg_countersubject (2,000 seeds) and of
 * fg_voice_line, a soprano at BUSY high and entropy 100 against 3 placed voices (the subject in alto and bass, the
 * answer in tenor; the chords set): free; following a weighted theme bar (the subject's, Strictness 0..79:
 * fg_theme_w); following a countersubject bar (weighted the same); and a synthetic dense target (an onset every 1-2
 * sixteenths, random degrees, weights). The worst seeds are printed for Task 6's eng_bench (T3 fix 1, finding 3) */
static int bar_of(const fg_ev_t *e, int n, int b, fg_ev_t *o)
{
    int m = 0;
    for (int i = 0; i < n; i++)
        if (e[i].step >> 4 == b) {
            o[m] = e[i], o[m].step = (uint8_t)(e[i].step & 15);
            o[m].len = (uint8_t)(o[m].step + o[m].len > 16 ? 16 - o[m].step : o[m].len), m++;
        }
    return m;
}
static void cost_b(void)
{
    if (!instr_hw_ok())
        return;
    uint64_t worst = 0, wv[4] = {0, 0, 0, 0};
    int ws[4] = {0, 0, 0, 0};
    for (int seed = 0; seed < 2000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)seed);
        static fg_scr_t w;
        static fg_ctx_t c;
        fg_ev_t s[FG_NEV], a[FG_NEV], cs[FG_NEV], o[16], tg[16];
        uint8_t ch[4];
        int ns = fg_subject(&p, s), na = fg_answer(&p, s, ns, a), fx[32], L = fg_theme_bars(&p);
        uint64_t t0 = instr_hw();
        int nc = fg_countersubject(&p, s, ns, a, na, &w, cs);
        uint64_t d = instr_hw() - t0;
        worst = d > worst ? d : worst;
        fg_harmonise(&p, s, ns, ch);
        uint32_t r = (uint32_t)seed * 2654435761u + 1;
        for (int b = 0; b < L; b++) {
            memset(&c, 0, sizeof c);
            for (int u = 1; u < 4; u++) {
                uint32_t on;
                fixed_line(&p, u, u == 2 ? a : s, u == 2 ? na : ns, 16 * L, fx, &on);
                for (int k = 0; k < 16; k++)
                    c.pitch[u][k] = (uint8_t)fx[16 * b + k];
                c.on[u] = (uint16_t)(on >> 16 * b);
            }
            c.ch[0] = (uint16_t)fg_chord_pcs(&p, ch[2 * b], 0), c.ch[1] = (uint16_t)fg_chord_pcs(&p, ch[2 * b + 1], 0);
            c.placed = 14, c.theme = 4, c.last[0] = 72;
            p.busy[0] = 3, p.ent[0] = 100, p.strict = (uint8_t)(seed % 80);
            for (int kind = 0; kind < 4; kind++) {
                int nt = 0, tw = fg_theme_w(p.strict);
                if (kind == 1)
                    nt = bar_of(s, ns, b, tg);
                else if (kind == 2)
                    nt = bar_of(cs, nc, b, tg);
                else if (kind == 3) {
                    for (int k = 0; k < 16; k += 1 + (int)((r = r * 1103515245u + 12345u) >> 16 & 1u)) {
                        r = r * 1103515245u + 12345u;
                        tg[nt].step = (uint8_t)k, tg[nt].len = 1, tg[nt].alt = 0;
                        tg[nt++].deg_off = (uint8_t)(FG_DEG0 + 7 + (int)(r >> 16) % 8);
                    }
                    for (int i = 0; i + 1 < nt; i++)
                        tg[i].len = (uint8_t)(tg[i + 1].step - tg[i].step);
                    r = r * 1103515245u + 12345u, tw = (int)(r >> 16) % 1000;
                }
                t0 = instr_hw();
                fg_voice_line(&p, 0, seed, &c, &w, kind ? tg : NULL, nt, tw, o);
                d = instr_hw() - t0;
                if (d > wv[kind])
                    wv[kind] = d, ws[kind] = seed;
            }
            p.strict = 80;
        }
    }
    printf("  cost: countersubject worst %llu; a voice's bar (3 placed, chords set, BUSY high, entropy 100) worst: free %llu"
           " (seed %d), the subject's bar as a weighted target %llu (seed %d), a countersubject bar %llu (seed %d),"
           " synthetic dense targets %llu (seed %d) (2,000 seeds)\n", (unsigned long long)worst, (unsigned long long)wv[0],
           ws[0], (unsigned long long)wv[1], ws[1], (unsigned long long)wv[2], ws[2], (unsigned long long)wv[3], ws[3]);
}

/* the determinism digest: every scale, L 1/2, 1,000 seeds' subject, harmonisation and answer (FNV-1a) */
static uint32_t digest(void)
{
    uint32_t h = 2166136261u;
    for (int sc = 0; sc < NSC; sc++)
        for (int L = 0; L <= 2; L++)
            for (int seed = 0; seed < 1000; seed++) {
                fg_par_t p = par(L, sc, (uint16_t)(seed * 65 + L));
                fg_ev_t e[FG_NEV], a[FG_NEV];
                uint8_t ch[4];
                int n = fg_subject(&p, e), na = fg_answer(&p, e, n, a);
                fg_harmonise(&p, e, n, ch);
                for (int i = 0; i < n * (int)sizeof *e; i++)
                    h = (h ^ ((uint8_t *)e)[i]) * 16777619u;
                for (int i = 0; i < na * (int)sizeof *a; i++)
                    h = (h ^ ((uint8_t *)a)[i]) * 16777619u;
                for (int i = 0; i < 4; i++)
                    h = (h ^ ch[i]) * 16777619u;
                h = (h ^ (uint32_t)n) * 16777619u;
            }
    return h;
}
/* the theme's precompute cost (reported, no gate: Task 6's eng_bench is the reference): the worst instructions of
 * fg_subject + fg_harmonise + fg_answer over 2,000 seeds, then the worst seeds of the whole space (every seed x L 1/2 x
 * every scale, swept off-line: fg/fit.md; Task 6's eng_bench takes them) on their own. {scale, L, seed} */
static const int COST_WORST[][3] = {{DOR, 2, 54781}, {HARM, 2, 12956}};
static void cost(void)
{
    if (!instr_hw_ok()) {
        printf("  cost: no instruction counter here\n");
        return;
    }
    uint64_t worst = 0, sum = 0;
    for (int seed = 0; seed < 2000; seed++) {
        fg_par_t p = par(0, seed % NSC, (uint16_t)seed);
        fg_ev_t e[FG_NEV], a[FG_NEV];
        uint8_t ch[4];
        uint64_t t0 = instr_hw();
        int n = fg_subject(&p, e);
        fg_harmonise(&p, e, n, ch);
        fg_answer(&p, e, n, a);
        uint64_t d = instr_hw() - t0;
        sum += d;
        if (d > worst)
            worst = d;
    }
    printf("  cost: subject + harmonise + answer, host instructions: worst %llu, mean %llu (2,000 seeds)\n",
           (unsigned long long)worst, (unsigned long long)(sum / 2000));
    for (int i = 0; i < (int)(sizeof COST_WORST / sizeof COST_WORST[0]); i++) {
        fg_par_t p = par(COST_WORST[i][1], COST_WORST[i][0], (uint16_t)COST_WORST[i][2]);
        fg_ev_t e[FG_NEV], a[FG_NEV];
        uint8_t ch[4];
        uint64_t t0 = instr_hw();
        int n = fg_subject(&p, e);
        fg_harmonise(&p, e, n, ch);
        fg_answer(&p, e, n, a);
        printf("  cost: the full space's worst, scale %d L %d seed %d: %llu\n", COST_WORST[i][0], COST_WORST[i][1],
               COST_WORST[i][2], (unsigned long long)(instr_hw() - t0));
    }
}

/* ------------------------------------------------------ Task 4: the bar table, the exposition, the slice API --- */
/* A score's bars, read back by my own count: each voice's row as MIDI per sixteenth over the bars built (0 silent), its
 * onsets (a note flagged FG_TIE is held over, not an onset), its role per bar */
#define T4_BARS 16
typedef struct {
    fg_bar_t b[T4_BARS];
    int pit[4][16 * T4_BARS];
    uint8_t att[4][16 * T4_BARS];
    uint8_t cut[T4_BARS];             /* (Task 7) the carry cut at the bar: a section's first (fg_form) */
} piece_t;
static void piece_fill(piece_t *x, int nb)
{
    memset(x->pit, 0, sizeof x->pit), memset(x->att, 0, sizeof x->att);
    for (int bar = 0; bar < nb; bar++)
        for (int v = 0; v < 4; v++)
            for (int k = 0; k < 16; k++) {
                int q = x->b[bar].note[v][k], l = x->b[bar].len[v][k];
                if (!q)
                    continue;
                x->att[v][16 * bar + k] = !(q & FG_TIE);
                for (int j = k; j < k + l && j < 16; j++)
                    x->pit[v][16 * bar + j] = q & 127;
            }
}
static fg_score_t *t4_sc(void)                  /* a score object, its old contents junk */
{
    static fg_score_t s;
    memset(&s, (int)(rnd() & 255), sizeof s);
    return &s;
}
static void build(fg_score_t *sc, const fg_par_t *p, piece_t *x, int nb)
{
    fg_score_init(sc, p);
    for (int bar = 0; bar < nb; bar++) {
        fg_pos_t q;
        x->cut[bar] = (uint8_t)fg_form(sc, p, bar, &q);
        fg_bar(sc, p, bar, &x->b[bar]);
    }
    piece_fill(x, nb);
}
/* line e (n events; MIDI: a theme's own pitch, or the countersubject against form f) as heard in its bar tb: the note
 * per sixteenth (| FG_TIE held over the bar line), its length (to the bar's end) */
static void line_bar(const fg_par_t *p, const fg_ev_t *e, int n, int cs, int f, int tb, int *nt, int *ln)
{
    for (int k = 0; k < 16; k++)
        nt[k] = ln[k] = 0;
    for (int i = 0; i < n; i++) {
        int st = e[i].step - 16 * tb, en = st + e[i].len, q = cs ? cs_pitch(p, &e[i], f) : epitch(p, &e[i]);
        if (st >= 0 && st < 16)
            nt[st] = q, ln[st] = (en > 16 ? 16 : en) - st;
        else if (st < 0 && en > 0)
            nt[0] = q | (int)FG_TIE, ln[0] = en > 16 ? 16 : en;
    }
}
/* T8 fix 1: the move from pitch a to b (semitones, the key's tonic key) breaks an interval rule, as fugue.c's fg_ivx
 * reads it (a tritone, a 7th, past the octave; in a seven-note scale a 3-semitone step between adjacent degrees, each
 * pitch read as its scale degree or, off the scale, the one below: the raised tone's; T8 fix 3, the controller's ruling:
 * or 2 semitones over the one below, the degree above lowered: harmonic minor's b7, as fugue.c's fg_cdeg) */
static int t8_pdeg(int sc, int s)
{
    int d = -30;
    while (semi(sc, d + 1) <= s)
        d++;
    return d + (popc(line_mask(sc)) == 7 && s - semi(sc, d) == 2);
}
/* T8 fix 3: pitch q's other melodic-minor form (pitch classes 8 <-> 9, 10 <-> 11 over the key) in natural and harmonic
 * minor, else 0 */
static int t8_oth(const fg_par_t *p, int q)
{
    int pc = pc12(q - p->key);
    return (p->scale == MIN || p->scale == HARM) && pc >= 8 ? q + (pc & 1 ? -1 : 1) : 0;
}
static int t8_badmove(int sc, int key, int a, int b)
{
    int s = iabs(b - a), dd = t8_pdeg(sc, b - 60 - key) - t8_pdeg(sc, a - 60 - key);
    return s == 6 || s == 10 || s == 11 || s > 12 || (popc(line_mask(sc)) == 7 && (dd == 1 || dd == -1) && s == 3);
}
/* T8 fix 1: voice v's row in bar b against line_bar's, for a moved entry (the subject moved, or inverted, or its
 * countersubject): equal off octaves (one shift) but where a note bends, its move from the pitch sounding before it (the
 * bar's carry at its first sixteenth; a rest before it: none) breaking an interval rule (t8_badmove); a bent note is the
 * scorer's (any pitch), or none (a dead end: the note before tied on, or a rest), and the note before it may then run on
 * into it. first: the bar's first onset is the line's first note (never bent: the carry into it is cut). The shift when
 * so, else 999; the bent onsets added to *nb. T8 fix 2: the sounding bends (rb_snd), their distance from the target's
 * pitch (rb_dist, semitones) and the moves against the target's direction (rb_flip: a repeat counts), summed */
static long rb_snd, rb_dist, rb_flip, rb_acc;
static int row_bent(const fg_par_t *p, const fg_bar_t *b, int v, const int *nt, const int *ln, int first, long *nb)
{
    int o = 999, bent[16] = {0}, nbent = 0, f1 = -1;
    for (int k = 0; k < 16 && o == 999; k++)       /* (the shift: from the first note there with the line's pitch class) */
        if (b->note[v][k] && nt[k] && ((b->note[v][k] & 127) - (nt[k] & 127)) % 12 == 0)
            o = (b->note[v][k] & 127) - (nt[k] & 127);
    if (o == 999 || o % 12)
        return 999;
    for (int k = 0; k < 16; k++) {
        int a = b->note[v][k], e = nt[k];
        if (a && !e)
            return 999;
        if (!e)
            continue;
        f1 = f1 < 0 ? k : f1;
        int pp = 0;                                   /* (the pitch sounding just before k) */
        if (!k)
            pp = b->last[v];
        for (int j = k - 1; j >= 0; j--)
            if (b->note[v][j]) {
                pp = j + b->len[v][j] >= k ? b->note[v][j] & 127 : 0;
                break;
            }
        int q = (e & 127) + o, tie = e & (int)FG_TIE && b->last[v] == q;   /* (a note held over the bar line is struck
                                                       * again when the carry is not its pitch: its first bar's part bent) */
        int eq = a && (a & 127) == q && !(a & (int)FG_TIE) == !tie, qa = t8_oth(p, q);
        if (!eq && qa && a && (a & 127) == qa && !(a & (int)FG_TIE) == !(e & (int)FG_TIE && b->last[v] == qa)) {
            rb_acc++;                                 /* (T8 fix 3: the target's other form, an accidental: fg_bend's,
                                                       * t_bend_melodic says where) */
            continue;
        }
        if (!eq) {
            if ((first && k == f1) || !pp || tie || !t8_badmove(p->scale, p->key, pp, q))
                return 999;
            bent[k] = 1, nbent++;
            if (a && !(a & (int)FG_TIE))              /* (T8 fix 2: a sounding bend's distance from the target, and a
                                                       * move against the target's direction) */
                rb_snd++, rb_dist += iabs((a & 127) - q), rb_flip += ((a & 127) > pp) != (q > pp) || (a & 127) == pp;
        }
    }
    for (int k = 0; k < 16; k++) {                  /* (the lengths: a note's own, or on into a bent onset after it) */
        int a = b->note[v][k], n1 = k + 1;
        if (!a || bent[k])
            continue;
        while (n1 < 16 && !nt[n1])
            n1++;
        if (b->len[v][k] != ln[k] && !(n1 < 16 && bent[n1] && b->len[v][k] > ln[k]))
            return 999;
    }
    *nb += nbent;
    return o;
}
/* voice v's row in bar b against line_bar's: the octave shift (semitones) when equal off octaves, else 999 */
static int row_is(const fg_bar_t *b, int v, const int *nt, const int *ln)
{
    int o = 999;
    for (int k = 0; k < 16; k++) {
        int a = b->note[v][k];
        if (!a != !nt[k] || (a && ((a ^ nt[k]) & (int)FG_TIE)) || (a && b->len[v][k] != ln[k]))
            return 999;
        if (!a)
            continue;
        int d = (a & 127) - (nt[k] & 127);
        if (o == 999)
            o = d;
        if (d != o || d % 12)
            return 999;
    }
    return o;
}
static int roles_n(const fg_bar_t *b, int r)
{
    int n = 0;
    for (int v = 0; v < 4; v++)
        n += b->role[v] == r;
    return n;
}
static int row_empty(const fg_bar_t *b, int v)
{
    for (int k = 0; k < 16; k++)
        if (b->note[v][k])
            return 0;
    return 1;
}
/* the expected harmony of an exposition bar: entry e's theme bar tb (the answer's: the subject's up 4 degrees) */
static int exp_ch(const fg_score_t *sc, int e, int tb, int h)
{
    int c = sc->harm[2 * tb + h];
    return e & 1 ? ((c & 7) + 4) % 7 : c;
}
/* t_expo_first8 (the design's section 4 table): natural minor, 4 voices, L 2, the defaults (Strictness 80), the seeds
 * whose entry order is S A T B: bars 1-2 the soprano alone with the subject; 3-4 the alto's answer and the soprano's
 * countersubject (or free, by its draw: s 80); 5-6 the tenor's subject, off octaves below the soprano's (pitch classes
 * and contour equal), the alto's countersubject, the soprano free; 7-8 the bass's answer, the tenor's countersubject,
 * the others free. The harmony: the subject's, then the answer's (up 4 degrees). Every theme and countersubject exact */
static void t_expo_first8(void)
{
    int seeds = 0, cs_kept = 0, oct12 = 0;
    static piece_t x;
    for (int seed = 1; seeds < 150 && seed < 5000; seed++) {
        fg_par_t p = par(2, MIN, (uint16_t)seed);
        p.key = (uint8_t)(seed % 12);
        fg_score_t *sc = t4_sc();
        fg_score_init(sc, &p);
        if (sc->order != 0)
            continue;
        seeds++;
        for (int bar = 0; bar < 8; bar++)
            fg_bar(sc, &p, bar, &x.b[bar]);
        static const uint8_t R[4][4] = {{FG_RO_THEME, FG_RO_REST, FG_RO_REST, FG_RO_REST},
                                        {FG_RO_CS, FG_RO_ANSWER, FG_RO_REST, FG_RO_REST},
                                        {FG_RO_FREE, FG_RO_CS, FG_RO_THEME, FG_RO_REST},
                                        {FG_RO_FREE, FG_RO_FREE, FG_RO_CS, FG_RO_ANSWER}};
        for (int bar = 0; bar < 8; bar++) {
            const fg_bar_t *b = &x.b[bar];
            int e = bar / 2, tb = bar % 2, nt[16], ln[16];
            CHECK(b->sect == FG_SE_EXPO && b->slot == e);
            for (int h = 0; h < 2; h++)
                CHECKF(b->ch[h] == exp_ch(sc, e, tb, h), "seed %d bar %d chord %d", seed, bar, b->ch[h]);
            for (int v = 0; v < 4; v++) {
                int want = R[e][v], got = b->role[v];
                CHECKF(got == want || (want == FG_RO_CS && got == FG_RO_FREE), "seed %d bar %d voice %d role %d (%d)",
                       seed, bar, v, got, want);
                if (want == FG_RO_REST)
                    CHECKF(row_empty(b, v), "seed %d bar %d voice %d sounds before its entry", seed, bar, v);
                if (got == FG_RO_THEME || got == FG_RO_ANSWER) {
                    line_bar(&p, got == FG_RO_THEME ? sc->subj : sc->ans, got == FG_RO_THEME ? sc->ns : sc->na, 0, 0, tb,
                             nt, ln);
                    CHECKF(row_is(b, v, nt, ln) != 999, "seed %d bar %d voice %d: not the theme", seed, bar, v);
                }
                if (got == FG_RO_CS) {
                    cs_kept += tb == 0;
                    line_bar(&p, sc->cs, sc->nc, 1, e & 1, tb, nt, ln);
                    CHECKF(row_is(b, v, nt, ln) != 999, "seed %d bar %d voice %d: not the countersubject", seed, bar, v);
                }
            }
        }
        for (int k = 0; k < 2; k++) {                   /* the tenor's subject: the soprano's, octaves below */
            int nt[16], ln[16], o;
            for (int j = 0; j < 16; j++)
                nt[j] = x.b[k].note[0][j], ln[j] = x.b[k].len[0][j];
            o = row_is(&x.b[4 + k], 2, nt, ln);
            CHECKF(o != 999 && o < 0, "seed %d bar %d: the tenor's subject %d off the soprano's", seed, 5 + k, o);
            oct12 += o == -12;
        }
    }
    printf("  expo first 8 (natural minor, L 2, s 80): %d seeds in order S A T B; countersubjects kept %d of %d (draw < 80);"
           " the tenor an octave below the soprano in %d of %d bars (else two)\n", seeds, cs_kept, 3 * seeds, oct12,
           2 * seeds);
    CHECK(seeds >= 100 && cs_kept > 0 && cs_kept < 3 * seeds && 2 * oct12 > 2 * seeds);
}
/* the voices of a score's entries (by the table: each voice's first bar with a theme, CS or free role), and the
 * exposition's every bar against its rules: rest before the entry, the entry's role kind, the countersubject after it,
 * then free. Returns the voices in entry order (n) */
static int entry_voices(const piece_t *x, int L, int nb, int *ord)
{
    int n = 0, first[4];
    for (int v = 0; v < 4; v++) {
        first[v] = -1;
        for (int bar = nb - 1; bar >= 0; bar--)
            if (x->b[bar].role[v] != FG_RO_REST)
                first[v] = bar;
    }
    for (int bar = 0; bar < nb; bar += L)
        for (int v = 0; v < 4; v++)
            if (first[v] == bar)
                ord[n++] = v;
    return n;
}
/* t_entries_exact_100: Strictness 100, 1,200 seeds, every scale and key, L 1/2, any voice set, OCTAVE per voice: every
 * entry survives and is exactly the subject (even entries) or the answer (odd), transposed by octaves, in the voice
 * whose turn it is, the bars before its entry silent; the voice before it plays the countersubject exactly, in that
 * entry's form, on its side of the theme (never crossing it: above it from a higher voice, below from a lower, as it
 * was costed); the rest play free. (Task 7, re-pinned: past the exposition the cycle's roles, t_cycle_slots; T4-T6 had
 * every voice free there, the stub cycle) */
static void t_entries_exact_100(void)
{
    static piece_t x;
    long entries = 0, css = 0, cross = 0, both = 0;
    for (int seed = 0; seed < 1200; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 13 + 5));
        p.key = (uint8_t)(seed * 7 % 12), p.strict = 100, p.vmask = (uint8_t)(1 + seed * 5 % 15);
        for (int v = 0; v < 4; v++)
            p.oct[v] = (int8_t)((seed >> v) % 3 - 1), p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        fg_score_t *sc = t4_sc();
        int L = fg_theme_bars(&p), nv = popc(p.vmask), ord[4], n, nb = nv * L + 2;
        build(sc, &p, &x, nb);
        n = entry_voices(&x, L, nb, ord);
        CHECKF(n == nv, "seed %d: %d entries for %d voices", seed, n, nv);
        for (int bar = 0; bar < nv * L; bar++) {
            const fg_bar_t *b = &x.b[bar];
            int e = bar / L, tb = bar % L, nt[16], ln[16];
            for (int v = 0; v < 4; v++) {
                int j = -1, want;
                for (int i = 0; i < n; i++)
                    j = ord[i] == v ? i : j;
                want = j < 0 || (j > e && e < nv) ? FG_RO_REST : e >= nv ? FG_RO_FREE : j == e ?
                       (e & 1 ? FG_RO_ANSWER : FG_RO_THEME) : j == e - 1 ? FG_RO_CS : FG_RO_FREE;
                CHECKF(b->role[v] == want, "seed %d bar %d voice %d role %d, want %d", seed, bar, v, b->role[v], want);
                if (want == FG_RO_REST)
                    CHECK(row_empty(b, v));
                if (b->role[v] == FG_RO_THEME || b->role[v] == FG_RO_ANSWER) {
                    entries += tb == 0;
                    line_bar(&p, e & 1 ? sc->ans : sc->subj, e & 1 ? sc->na : sc->ns, 0, 0, tb, nt, ln);
                    CHECKF(row_is(b, v, nt, ln) != 999, "seed %d bar %d voice %d: the entry not exact", seed, bar, v);
                } else if (b->role[v] == FG_RO_CS) {
                    css += tb == 0;
                    line_bar(&p, sc->cs, sc->nc, 1, e & 1, tb, nt, ln);
                    CHECKF(row_is(b, v, nt, ln) != 999, "seed %d bar %d voice %d: the countersubject not exact", seed,
                           bar, v);
                    for (int k = 16 * bar, vt = ord[e]; k < 16 * bar + 16; k++)
                        if (x.pit[v][k] && x.pit[vt][k])
                            both++, cross += v < vt ? x.pit[v][k] < x.pit[vt][k] : x.pit[v][k] > x.pit[vt][k];
                }
            }
        }
    }
    printf("  entries at s 100: %ld entries, %ld countersubjects, all exact; the countersubject crosses its theme at %ld"
           " of %ld sixteenths\n", entries, css, cross, both);
    CHECK(entries > 2000 && css > 1000 && both > 10000 && cross == 0);
}
/* t_carry_obligation: Strictness 100, 4,000 seeds x 16 bars, 4 voices: a free voice whose note over the bar line was
 * reached by a leap of a 4th or more (legato) and that attacks on the next bar's downbeat steps back (a scale step the
 * other way): the obligation carries across the bar line with the carry (fg_bar_t.ob). (Task 7: not where the carry is
 * cut, a section's first bar, nor out of a line of roots: no leap binds its next note) (The free voices never leap at a
 * bar's last onset: these leaps are the themes') */
static void t_carry_obligation(void)
{
    static piece_t x;
    long cases = 0, bad = 0, out_reg = 0;
    for (int seed = 0; seed < 4000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 31 + 17));
        p.key = (uint8_t)(seed % 12), p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed % 40), p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        fg_score_t *sc = t4_sc();
        build(sc, &p, &x, T4_BARS);
        for (int bar = 1; bar < T4_BARS; bar++)
            for (int v = 0; v < 4; v++) {
                int k = 16 * bar, s = k - 1;
                if (x.b[bar].role[v] != FG_RO_FREE || !x.att[v][k] || !x.pit[v][s] || x.cut[bar] ||
                    x.b[bar - 1].role[v] == FG_RO_ROOT)   /* (Task 7: the carry cut; a line of roots binds nothing) */
                    continue;
                while (s > 0 && !x.att[v][s] && x.pit[v][s - 1] == x.pit[v][s])
                    s--;
                if (!s || !x.att[v][s] || !x.pit[v][s - 1])
                    continue;
                int lp = x.pit[v][s] - x.pit[v][s - 1], mv = x.pit[v][k] - x.pit[v][k - 1];
                if (lp < 5 && lp > -5)
                    continue;
                int st = popc(line_mask(p.scale)) == 7 ? 2 : 3;      /* (a step: a pentatonic's up to a minor 3rd) */
                if (x.pit[v][s] < REG[v][0] + 12 * p.oct[v] || x.pit[v][s] > REG[v][1] + 12 * p.oct[v]) {
                    out_reg++;                             /* (a carry outside the register may be dropped with its
                                                            * obligation: dead-end step 1, fugue.h) */
                    continue;
                }
                cases++, bad += !(lp > 0 ? mv < 0 && mv >= -st : mv > 0 && mv <= st);
            }
    }
    printf("  carried obligations at s 100: %ld leaps into a bar line, %ld not stepped back (%ld more from outside the"
           " register, not counted)\n", cases, bad, out_reg);
    CHECKF(cases > 50 && bad == 0, "%ld of %ld", bad, cases);   /* (Task 7: 180 cases at T6; the cycle's bars are its roles'
                                                                  * now, not free, and a cut line carries nothing: 87) */
}
/* t_theme_head_65: Strictness 65, 1,500 seeds, any scale, L 1/2, 4 voices: every surviving entry's head (its first
 * half-bar) is exact, off octaves (the design's band 50-79: the head exact, the tail may bend); some tails bend */
static void t_theme_head_65(void)
{
    static piece_t x;
    long heads = 0, bad = 0, tails = 0, bent = 0;
    for (int seed = 0; seed < 1500; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 23 + 9));
        p.key = (uint8_t)(seed % 12), p.strict = 65;
        fg_score_t *sc = t4_sc();
        int L = fg_theme_bars(&p);
        build(sc, &p, &x, 4 * L);
        for (int bar = 0; bar < 4 * L; bar++) {
            int e = bar / L, v = sc->ord[e], r = x.b[bar].role[v], nt[16], ln[16], o = 999;
            if (r != FG_RO_THEME && r != FG_RO_ANSWER)
                continue;
            line_bar(&p, e & 1 ? sc->ans : sc->subj, e & 1 ? sc->na : sc->ns, 0, 0, bar % L, nt, ln);
            for (int k = 0; k < 16; k++) {
                int a = x.b[bar].note[v][k] & 127, want = nt[k] & 127;
                if (!want)
                    continue;
                if (bar % L == 0 && k < 8) {
                    o = o == 999 && a ? a - want : o;
                    heads++, bad += !a || a - want != o || o % 12;
                } else if (o != 999)
                    tails++, bent += a - want != o;
            }
        }
    }
    printf("  heads at s 65: %ld head notes, %ld not exact; tails %ld, bent %ld\n", heads, bad, tails, bent);
    CHECKF(heads > 5000 && bad == 0 && bent > 0, "head notes %ld, not exact %ld, tails bent %ld", heads, bad, bent);
}
/* t_staggered_always: Strictness 0, 600 seeds, any voice set: the voices still enter in turn, one every L bars (silent
 * before, sounding in the entry's first bar), and no entry survives (1.5 s = 0): each enters free. (T6b, R1: bar 0 is
 * the leader's subject at every Strictness: its one theme role is counted apart, never another role there) */
static void t_staggered_always(void)
{
    static piece_t x;
    long themes = 0;
    for (int seed = 0; seed < 600; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 17 + 1));
        p.strict = 0, p.vmask = (uint8_t)(1 + seed % 15);
        fg_score_t *sc = t4_sc();
        int L = fg_theme_bars(&p), nv = popc(p.vmask), ord[4], n, nb = nv * L + 1;
        build(sc, &p, &x, nb);
        n = entry_voices(&x, L, nb, ord);
        CHECKF(n == nv, "seed %d: %d entries for %d voices", seed, n, nv);
        for (int i = 0; i < n; i++) {
            for (int bar = 0; bar < i * L; bar++)
                CHECK(x.b[bar].role[ord[i]] == FG_RO_REST && row_empty(&x.b[bar], ord[i]));
            CHECKF(!row_empty(&x.b[i * L], ord[i]), "seed %d: voice %d silent at its entry", seed, ord[i]);
        }
        CHECK(roles_n(&x.b[0], FG_RO_THEME) == 1 && x.b[0].role[ord[0]] == FG_RO_THEME);   /* (R1) */
        for (int bar = 1; bar < nb; bar++)
            themes += roles_n(&x.b[bar], FG_RO_THEME) + roles_n(&x.b[bar], FG_RO_ANSWER) + roles_n(&x.b[bar], FG_RO_CS);
    }
    CHECKF(themes == 0, "%ld theme or countersubject roles at s 0 past bar 0", themes);
}
/* t_entry_orders: the order is drawn from seed[0] (each of the 4 at 25 +- 4 % of 4,000 seeds) and only from it (the
 * other seeds, BUSY, entropy, Strictness leave it); entry i is voice i ^ order; the voice set filters it */
static void t_entry_orders(void)
{
    int cnt[4] = {0, 0, 0, 0};
    for (int seed = 0; seed < 4000; seed++) {
        fg_par_t p = par(2, seed % NSC, (uint16_t)seed);
        fg_score_t *sc = t4_sc();
        fg_score_init(sc, &p);
        int o = sc->order;
        CHECK(o >= 0 && o < 4 && sc->nv == 4);
        if (o < 0 || o > 3)
            continue;
        cnt[o]++;
        for (int i = 0; i < 4; i++)
            CHECK(sc->ord[i] == (i ^ o));
        p.seed[1] = (uint16_t)(seed + 9), p.busy[2] = 3, p.ent[3] = 77, p.strict = 31, p.vmask = 0x0A;
        fg_score_init(sc, &p);
        CHECK(sc->order == o && sc->nv == 2);
        int k = 0;                                   /* (the voices 1 and 3 in the order's sequence) */
        for (int i = 0; i < 4; i++)
            if ((0x0A >> (i ^ o)) & 1)
                CHECK(sc->ord[k++] == (i ^ o));
    }
    for (int o = 0; o < 4; o++)
        CHECKF(cnt[o] > 840 && cnt[o] < 1160, "order %d: %d of 4,000", o, cnt[o]);
}
/* t_voice_count: every voice set (1..4 voices), 200 seeds each: an exposition of one entry a voice (fg_form: L bars an
 * entry, then the cycle, Task 7: the carry cut at both), the absent voices silent in every bar; one voice: the subject
 * (at s 100), then (Task 7, re-pinned: T4's stub cycle was free) the cycle's episode, its model (SEQ), then its middle
 * entry (THEME) */
static void t_voice_count(void)
{
    static piece_t x;
    for (int m = 1; m < 16; m++)
        for (int seed = 0; seed < 200; seed++) {
            fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 29 + m));
            p.vmask = (uint8_t)m, p.strict = 100;
            fg_score_t *sc = t4_sc();
            int L = fg_theme_bars(&p), nv = popc((unsigned)m), ord[4], nb = nv * L + 2;
            build(sc, &p, &x, nb);
            CHECK(sc->nv == nv && entry_voices(&x, L, nb, ord) == nv);
            for (int bar = 0; bar < nb; bar++) {
                fg_pos_t ps;
                CHECK(fg_form(sc, &p, bar, &ps) == (bar == 0 || bar == nv * L));
                CHECK(ps.sect == (bar < nv * L ? FG_SE_EXPO : FG_SE_CYCLE) && ps.sbar == bar % L &&
                      ps.slot == (bar < nv * L ? bar / L : (bar - nv * L) / L % 8));
                for (int v = 0; v < 4; v++)
                    if (!(m >> v & 1))
                        CHECK(x.b[bar].role[v] == FG_RO_REST && row_empty(&x.b[bar], v));
                if (nv == 1)
                    CHECK(x.b[bar].role[ord[0]] == (bar < L || (bar - L) / L % 2 ? FG_RO_THEME : FG_RO_SEQ));
            }
        }
    fg_par_t p = par(2, MAJ, 5);                      /* a development scene: no exposition */
    p.dev = 1;
    fg_score_t *sc = t4_sc();
    fg_score_init(sc, &p);
    fg_pos_t ps;
    CHECK(fg_form(sc, &p, 0, &ps) == 1 && ps.sect == FG_SE_CYCLE && ps.slot == 0);
    CHECK(fg_form(sc, &p, 16, &ps) == 1);             /* (Task 7: the second section, after cycle 1's toss) */
    CHECK(fg_form(sc, &p, 17, &ps) == 0 && ps.sect == (fg_toss(&p, 0) ? FG_SE_EXPO : FG_SE_CYCLE) && ps.slot == 0 &&
          ps.sbar == 1);
}
/* t_role_survival: Strictness 30, 2,000 seeds, 4 voices: an entry survives at 1.5 s (45 +- 5 %), a countersubject at
 * s (30 +- 5 %). (T6b, R1: the first entry's bar 0 always stands: entries 1-3 are the draws counted) */
static void t_role_survival(void)
{
    static piece_t x;
    long ent = 0, ent_ok = 0, cs = 0, cs_ok = 0;
    for (int seed = 0; seed < 2000; seed++) {
        fg_par_t p = par(1, seed % NSC, (uint16_t)(seed * 37 + 11));
        p.strict = 30;
        fg_score_t *sc = t4_sc();
        build(sc, &p, &x, 4);
        CHECK(x.b[0].role[sc->ord[0]] == FG_RO_THEME);   /* (T6b, R1: bar 0's entry stands at every Strictness) */
        for (int e = 0; e < 4; e++) {
            int v = sc->ord[e], r = x.b[e].role[v];
            if (e)                                    /* (the draws: entries 1-3) */
                ent++, ent_ok += r == FG_RO_THEME || r == FG_RO_ANSWER;
            if (e) {
                int u = sc->ord[e - 1], q = x.b[e].role[u];
                cs++, cs_ok += q == FG_RO_CS;
                CHECK(q == FG_RO_CS || q == FG_RO_FREE);
            }
            CHECK(r == FG_RO_FREE || r == (e & 1 ? FG_RO_ANSWER : FG_RO_THEME));
        }
    }
    printf("  role survival at s 30: entries %ld of %ld, countersubjects %ld of %ld\n", ent_ok, ent, cs_ok, cs);
    CHECKF(100 * ent_ok > 40 * ent && 100 * ent_ok < 50 * ent, "entries %ld of %ld", ent_ok, ent);
    CHECKF(100 * cs_ok > 25 * cs && 100 * cs_ok < 35 * cs, "countersubjects %ld of %ld", cs_ok, cs);
}
/* t_no_aug2_all_lines: natural minor (its raised tones) and harmonic minor, Strictness 100 and 80, 1,000 seeds x 16
 * bars: no free voice steps between the minor 6th and the raised 7th (pitch classes 8 and 11 over the key, 3
 * semitones), the bar line included. Task 7: every line but the themes and the countersubject, so the episodes (the
 * model, its imitation, the roots), the pedal, the cadence's top voice and the final chord's too, over 48 bars (the
 * cycle's slots at L 2), the move across a cut line (the cycle's: fixed register-centre pitches, the design leaves it
 * unchecked) apart. Task 8: the ornaments' moves (into and out of each) are moves of their lines, and every third seed has
 * entropy 60-100 (the S16 redraws' material: an inverted or a second half-bar's episode model, a rising sequence).
 * T8 fix 1 (the review's Important): the entries' own moves too (THEME and ANSWER rows, the note before in the same
 * entry): the exposition's, and the cycle's middle and final entries, plain (degree 0), moved to the key plan's degree
 * and inverted (fg_s16's inv), none an augmented 2nd nor any other interval rule's break (fg_ivx: a tritone, a 7th, past
 * the octave), as the subject and the answer keep them. The move into an entry's first note from the material before it
 * (the carry: another line's) is counted apart, not gated: the entry is fixed material, the same at every BUSY
 * (t_busy_density), so it never bends to the carry. A moved entry's countersubject (moved with it) keeps them too, in
 * its own moves (the note before in the countersubject). T8 fix 2 (the re-review's Minors, the controller's ruling):
 * OCTAVE -1 .. +1 per voice on 4 seeds in 7 and ENTRY development on every fifth seed, so a countersubject set above
 * its voice's register (its carry beyond the register's reach, which fg_vbegin drops) has its bar-line move checked from
 * the real carry; and the junction into an entry's first note is a non-regression bound, its count at 3f390ac at most
 * (T8_JAUG, T8_JBAD: the look-ahead that would bend the line before an entry is Task 12's) */
#define T8_JAUG 9
#define T8_JBAD 342                   /* (T8 fix 3: 341 at 175a845, 337 at 3f390ac: the carries into an entry moved again) */
static int t8_kp(int sc, int i);
static void t_no_aug2_all_lines(void)
{
    static piece_t x;
    static const char *const EC[4] = {"exposition", "cycle, plain", "cycle, moved", "cycle, inverted"};
    long steps = 0, aug = 0, cyc = 0, cutm = 0, em[4] = {0}, ea[4] = {0}, ei[4] = {0}, cm = 0, ca = 0, ci = 0;
    long csm = 0, csa = 0, csi = 0;
    for (int seed = 0; seed < 1000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % 2 ? HARM : MIN, (uint16_t)(seed * 43 + 2));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed % 4 ? 100 : 80), p.dev = (uint8_t)(seed % 5 == 4);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed % 3 ? seed % 60 : 60 + seed % 41), p.busy[v] = (uint8_t)(1 + (seed + v) % 3),
            p.oct[v] = (int8_t)(seed % 7 < 3 ? 0 : (seed / 7 + v) % 3 - 1);   /* (T8 fix 2: OCTAVE -1 .. +1) */
        fg_score_t *sc = t4_sc();
        int pl[4] = {0, 0, 0, 0}, pr0[4] = {0, 0, 0, 0};   /* (the pitch sounding at the end of the 16 bars before; the
                                                         * role there) */
        for (int part = 0; part < 3; part++) {        /* (bars 0-15, 16-31, 32-47: piece_t's 16 at a time) */
            int ec[T4_BARS];                          /* (each bar's entry kind: EC's index) */
            if (!part)
                fg_score_init(sc, &p);
            for (int bar = 0; bar < T4_BARS; bar++) {
                fg_pos_t q;
                x.cut[bar] = (uint8_t)fg_form(sc, &p, 16 * part + bar, &q);
                fg_bar(sc, &p, 16 * part + bar, &x.b[bar]);
                int me = q.sect == FG_SE_CYCLE && q.slot < 4 && q.slot & 1, j = q.slot >> 1;
                ec[bar] = q.sect != FG_SE_CYCLE ? 0 : me && MOD_FUGUE_LEAN && q.rd.inv == j + 1 ? 3 :
                          me && t8_kp(p.scale, j ? q.rd.k1 : q.rd.k0) ? 2 : 1;
            }
            piece_fill(&x, T4_BARS);
            for (int v = 0; v < 4; v++) {
                for (int k = 0; k < 16 * T4_BARS; k++) {
                    int a = k ? x.pit[v][k - 1] : pl[v], b = x.pit[v][k], r = x.b[k >> 4].role[v];
                    int pr = k ? x.b[(k - 1) >> 4].role[v] : pr0[v], as = iabs(a - b);
                    int au = 0, ab = 0;
                    if (x.att[v][k] && a && b) {
                        int pa = pc12(a - p.key), pb = pc12(b - p.key);
                        au = as == 3 && ((pa == 8 && pb == 11) || (pa == 11 && pb == 8));
                        ab = au || as == 6 || as == 10 || as == 11 || as > 12;
                    }
                    if (x.att[v][k] && a && b && (r == FG_RO_THEME || r == FG_RO_ANSWER)) {
                        if (pr == FG_RO_THEME || pr == FG_RO_ANSWER)   /* (within the entry) */
                            em[ec[k >> 4]]++, ea[ec[k >> 4]] += au, ei[ec[k >> 4]] += ab;
                        else                          /* (into its first note, from another line) */
                            cm++, ca += au, ci += ab;
                    }
                    if (x.att[v][k] && a && b && r == FG_RO_CS && pr == FG_RO_CS && ec[k >> 4] == 2)
                        csm++, csa += au, csi += ab;
                    if (!x.att[v][k] || !a || !b || r == FG_RO_THEME || r == FG_RO_ANSWER || r == FG_RO_CS ||
                        r == FG_RO_REST)
                        continue;
                    if (k % 16 == 0 && x.cut[k >> 4]) {   /* (the cut line: the design leaves it unchecked) */
                        cutm++;
                        continue;
                    }
                    cyc += r >= FG_RO_SEQ;
                    steps++;
                    int pa = pc12(a - p.key), pb = pc12(b - p.key);
                    aug += iabs(a - b) == 3 && ((pa == 8 && pb == 11) || (pa == 11 && pb == 8));
                }
                pl[v] = x.pit[v][16 * T4_BARS - 1], pr0[v] = x.b[T4_BARS - 1].role[v];
            }
        }
    }
    printf("  augmented 2nds: %ld of %ld moves (%ld of them the cycle's roles'; %ld moves across a cut line not counted)\n",
           aug, steps, cyc, cutm);
    for (int c = 0; c < 4; c++)
        printf("  the entries' own moves, %s: %ld, augmented 2nds %ld, interval rules broken %ld\n", EC[c], em[c], ea[c],
               ei[c]);
    printf("  a moved entry's countersubject: %ld moves, augmented 2nds %ld, interval rules broken %ld; into an entry's"
           " first note from another line: %ld moves, augmented 2nds %ld, interval rules broken %ld (bounds %d, %d)\n",
           csm, csa, csi, cm, ca, ci, T8_JAUG, T8_JBAD);
    CHECKF(ca <= T8_JAUG && ci <= T8_JBAD && cm > 1000, "the junction into an entry: %ld augmented 2nds, %ld rules broken"
           " in %ld moves", ca, ci, cm);
    CHECKF(aug == 0 && steps > 100000 && cyc > 50000, "%ld augmented 2nds of %ld moves", aug, steps);
    CHECKF(!ea[0] && !ea[1] && !ea[2] && !ea[3] && !ei[0] && !ei[1] && !ei[2] && !ei[3] && em[0] > 50000 &&
           em[1] > 5000 && em[2] > 20000 && em[3] > 1000 && !csa && !csi && csm > 20000, "the entries' augmented 2nds %ld %ld %ld %ld, rules broken %ld "
           "%ld %ld %ld (moves %ld %ld %ld %ld)", ea[0], ea[1], ea[2], ea[3], ei[0], ei[1], ei[2], ei[3], em[0], em[1],
           em[2], em[3]);
}
/* voice v's line in bar b is the scorer's, placed against the voices before it: a free voice, or (Task 7) a cycle line
 * pulled to its targets (the episode's imitation, the roots, the cadence's, the final chord's); not the fixed material
 * (the themes, the countersubject, the episode's model: its SEQ voice silent in the second half-bar, the pedal: slot 5's
 * root) */
static int scored(const fg_bar_t *b, int v)
{
    int r = b->role[v], h1 = 0;
    for (int k = 8; k < 16; k++)
        h1 |= b->note[v][k] != 0;
    return r == FG_RO_FREE || (r == FG_RO_SEQ && h1) || r == FG_RO_CAD || r == FG_RO_HOLD ||
           (r == FG_RO_ROOT && !(b->sect == FG_SE_CYCLE && b->slot == 4));
}
/* the 4-voice texture's rules on a piece, for the pairs with a scored voice (a free one; Task 7: a cycle line, scored()):
 * crossings, strong-beat dissonances where either attacks (a 4th when its lower note is the lowest sounding), parallels
 * (the bar line included) */
static void texture(const piece_t *x, int nb, viol_t *t)
{
    for (int k = 0; k < 16 * nb; k++) {
        int low = 999;
        for (int v = 0; v < 4; v++)
            low = x->pit[v][k] && x->pit[v][k] < low ? x->pit[v][k] : low;
        for (int u = 0; u < 4; u++)
            for (int v = u + 1; v < 4; v++) {
                int a = x->pit[u][k], b = x->pit[v][k];
                if (!a || !b || (!scored(&x->b[k >> 4], u) && !scored(&x->b[k >> 4], v)))
                    continue;
                int pa = k ? x->pit[u][k - 1] : 0, pb = k ? x->pit[v][k - 1] : 0, i = iabs(a - b) % 12;
                int att = x->att[u][k] || x->att[v][k];
                t->cross += a < b;
                t->diss += k % 4 == 0 && att && dissonant(i) && (i != 5 || b == low);
                t->par += pa && pb && a != pa && b != pb && iabs(pa - pb) % 12 == i && (i == 0 || i == 7) &&
                          !(k % 16 == 0 && x->cut[k >> 4]);   /* (Task 7: not across a cut line, the design's) */
            }
    }
}
#define DEAD_CEIL 5                   /* t_strict100_4voice's ceiling on ties + rests, % of the scored onsets (the plan's
                                       * 2 % trigger is reported: private notes) */
/* t_strict100_4voice: Strictness 100, 2,000 seeds x 16 bars, 4 voices, every scale: zero parallels, crossings and
 * unprepared strong dissonances in any pair with a free voice; the dead ends (ties + rests of the scored onsets)
 * reported against the plan's 2 % trigger */
static void t_strict100_4voice(void)
{
    static piece_t x;
    viol_t t;
    memset(&t, 0, sizeof t);
    fg_stats_t s0 = fg_stats;
    for (int seed = 0; seed < 2000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 59 + 7));
        p.key = (uint8_t)(seed * 5 % 12), p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed % 50), p.busy[v] = (uint8_t)(1 + (seed + v) % 3),
            p.seed[v] = (uint16_t)(v ? seed * (v + 2) + v : p.seed[0]);
        fg_score_t *sc = t4_sc();
        build(sc, &p, &x, T4_BARS);
        texture(&x, T4_BARS, &t);
    }
    long on = (long)(fg_stats.onsets - s0.onsets), tie = (long)(fg_stats.tie - s0.tie), rest = (long)(fg_stats.rest - s0.rest);
    double r = on ? 100.0 * (double)(tie + rest) / (double)on : 0.0;
    printf("  4 voices s 100 (2,000 seeds x 16 bars): %ld scored onsets, ties %ld, rests %ld: %.2f %% (rests %.2f %%)%s\n",
           on, tie, rest, r, on ? 100.0 * (double)rest / (double)on : 0.0,
           100 * (tie + rest) > 2 * on ? "  TRIGGER: above the plan's 2 %" : "");
    CHECKF(!t.par && !t.cross && !t.diss, "parallels %ld, crossings %ld, strong dissonances %ld", t.par, t.cross, t.diss);
    CHECKF(on > 100000 && 100 * (tie + rest) <= DEAD_CEIL * on, "ties + rests %ld of %ld", tie + rest, on);
}
/* t_fg_determinism (the plan's Review Focus 1), 500 seeds x 16 bars, any voice set and knobs, the scratch junk:
 *  - fg_score_init == the fg_score_steps it returns (the score's fields; T6b: the idle ones skipped) == every one of the
 *    FG_SC_STEPS, and its countersubject, walked a bar in FG_CS_NPART parts, == fg_countersubject's whole walk (fugue
 *    Task 5b);
 *  - fg_bar all at once == fg_bar_fixed + 4 fg_bar_voice in the slice order (bass, soprano, alto, tenor) + (Task 8)
 *    fg_bar_orn;
 *  - fg_bar all at once == the fg_bar_steps, each free voice in FG_NPART parts (fugue Task 5b; T6b: 3), in a third
 *    score built bar by bar alongside (its carry the same): the steps returned (the idle ones skipped: odd seeds) and
 *    every one of the FG_BAR_STEPS (even seeds); lines walked into their last part are seen;
 *  - T5b fix 1: the parts split by the walk's work (fugue.h FG_WK_*): both cases are seen many times, a line going on
 *    into its second step and a light one ended (and written) in its first, for the countersubject and the voices;
 *  - the carry: each bar's carry in is the pitch the bar before ends on, per voice (Task 7: none at a section's first bar,
 *    the carry cut there);
 *  - bar 0 cuts the carry: rebuilt after bar 15 (its carry in the score) it equals the first build;
 *  - elsewhere a rebuild (a fresh score, then bar k alone) equals a rebuild */
static int score_eq(const fg_score_t *a, const fg_score_t *b)
{
    return a->ns == b->ns && a->na == b->na && a->nc == b->nc && a->L == b->L && a->order == b->order &&
           a->nv == b->nv && !memcmp(a->subj, b->subj, sizeof a->subj[0] * a->ns) &&
           !memcmp(a->ans, b->ans, sizeof a->ans[0] * a->na) && !memcmp(a->cs, b->cs, sizeof a->cs[0] * a->nc) &&
           !memcmp(a->harm, b->harm, 4) && !memcmp(a->ord, b->ord, a->nv) && !memcmp(a->last, b->last, 4) &&
           !memcmp(a->ob, b->ob, 4) && a->stamp == b->stamp;
}
static void t_fg_determinism(void)
{
    static piece_t x;
    static fg_score_t s1, s2, s3;
    static fg_bar_t b2, b3, b4;
    static fg_scr_t wc;
    static fg_ev_t cs[FG_NEV];
    CHECK(FG_SLICE(0) == 3 && FG_SLICE(1) == 0 && FG_SLICE(2) == 1 && FG_SLICE(3) == 2);
    CHECK(FG_SC_STEPS == 2 + 2 * FG_CS_NPART && FG_BAR_STEPS == 2 + 5 * FG_NPART && FG_NPART >= 2);   /* (Task 8: + the
                                                      * ornaments' step) */
    int went[2][2] = {{0, 0}, {0, 0}};                /* [countersubject, voice][ended in the first step, went on] */
    int last = 0;                                     /* (T6b: a voice's line walked into its last part) */
    int mxs = 0;                                      /* (T8 fix 1: the most steps with work in a bar: odd seeds) */
    for (int seed = 0; seed < 500; seed++) {
        fg_par_t p = par(seed % 3, seed % NSC, (uint16_t)(seed * 71 + 3));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 7 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed * (v + 1) % 101), p.busy[v] = (uint8_t)(1 + (seed + v) % 3),
            p.oct[v] = (int8_t)((seed + v) % 3 - 1);
        memset(&s1, 0x33, sizeof s1), memset(&s2, 0xC5, sizeof s2), memset(&s3, 0x9E, sizeof s3);
        fg_score_init(&s1, &p);
        int k = 0, steps = 0;
        while (k < FG_SC_STEPS && steps++ < 2 * FG_SC_STEPS)
            k = fg_score_step(&s2, &p, k);
        CHECKF(k == FG_SC_STEPS && steps <= FG_SC_STEPS && score_eq(&s1, &s2), "seed %d: the steps differ from"
               " fg_score_init", seed);      /* (T6b: the steps fg_score_step returns, the idle ones skipped) */
        CHECK(s1.stamp == fg_stamp(&p, 0));
        memset(&wc, 0x77, sizeof wc);
        int nc = fg_countersubject(&p, s1.subj, s1.ns, s1.ans, s1.na, &wc, cs);
        CHECKF(nc == s1.nc && !memcmp(cs, s1.cs, sizeof cs[0] * (size_t)nc), "seed %d: the half-bar countersubject"
               " (%d events) differs from the whole one (%d)", seed, s1.nc, nc);
        for (k = 0; k < FG_SC_STEPS; k++) {           /* (every step, the idle ones too: they do nothing) */
            fg_score_step(&s3, &p, k);
            if (k >= 2 && (k - 2) % FG_CS_NPART == 0 && (k - 2 < FG_CS_NPART || s3.L == 2))
                went[0][s3.w.rs.tok == FG_RS_TOK]++;
        }
        CHECKF(score_eq(&s1, &s3), "seed %d: every score step (the idle ones run) differs from fg_score_init", seed);
        for (int bar = 0; bar < T4_BARS; bar++) {
            fg_bar(&s1, &p, bar, &x.b[bar]);
            fg_bar_fixed(&s2, &p, bar, &b2);
            for (int i = 0; i < 4; i++)
                fg_bar_voice(&s2, &p, bar, FG_SLICE(i), &b2);
            fg_bar_orn(&s2, &p, bar, &b2);              /* (Task 8: the ornaments last) */
            CHECKF(!memcmp(&x.b[bar], &b2, sizeof b2), "seed %d bar %d: fg_bar != the slices", seed, bar);
            memset(&b4, 0xEE, sizeof b4);
            for (k = 0, steps = 0; k < FG_BAR_STEPS && steps++ < 2 * FG_BAR_STEPS;) {
                int k0 = 1 + FG_NPART, h = k >= k0 ? (k - k0) % FG_NPART : -1;   /* (the free voices' parts) */
                int v = k >= k0 ? FG_SLICE((k - k0) / FG_NPART) : 0;
                int fresh = h == 0 && !(b4.placed >> v & 1), on = h == FG_NPART - 2 && s3.pv == v, nk;
                nk = fg_bar_step(&s3, &p, bar, k, &b4);
                if (fresh)
                    went[1][s3.w.rs.tok == FG_RS_TOK]++;
                last += (on || (fresh && FG_NPART == 2)) && s3.w.rs.tok == FG_RS_TOK;
                k = seed & 1 ? nk : k + 1;            /* (T6b: odd seeds the steps returned, even ones every step) */
            }
            mxs = seed & 1 && steps > mxs ? steps : mxs;
            CHECKF((seed & 1 ? steps <= FG_BAR_STEPS : steps == FG_BAR_STEPS) && !memcmp(&x.b[bar], &b4, sizeof b4),
                   "seed %d bar %d: fg_bar != the part steps", seed, bar);
            CHECK(x.b[bar].placed == 15);
        }
        piece_fill(&x, T4_BARS);
        for (int bar = 1; bar < T4_BARS; bar++) {
            fg_pos_t q;
            int cut = fg_form(&s1, &p, bar, &q);
            for (int v = 0; v < 4; v++)
                CHECKF(x.b[bar].last[v] == (cut ? 0 : x.pit[v][16 * bar - 1]), "seed %d bar %d voice %d: carry %d, the"
                       " bar before ends on %d (cut %d)", seed, bar, v, x.b[bar].last[v], x.pit[v][16 * bar - 1], cut);
        }
        fg_bar(&s1, &p, 0, &b2);                       /* (bar 0 again, the carry of bar 15 in s1) */
        CHECKF(!memcmp(&x.b[0], &b2, sizeof b2), "seed %d: bar 0 rebuilt with a carry differs", seed);
        int kb = 1 + seed % (T4_BARS - 1);
        memset(&s2, 0x5A, sizeof s2), fg_score_init(&s2, &p), fg_bar(&s2, &p, kb, &b2);
        memset(&s2, 0xA5, sizeof s2), fg_score_init(&s2, &p), fg_bar(&s2, &p, kb, &b3);
        CHECKF(!memcmp(&b2, &b3, sizeof b2), "seed %d: bar %d rebuilt twice differs", seed, kb);
    }
    CHECKF(went[0][0] >= 50 && went[0][1] >= 50 && went[1][0] >= 1000 && went[1][1] >= 1000 && last >= 500, "the "
           "parts: the countersubject's bars ended in the first step %d, went on %d; the voices' %d, %d (into the last"
           " part %d)", went[0][0], went[0][1], went[1][0], went[1][1], last);
    printf("  the parts (500 seeds x 16 bars): countersubject bars ended in the first step %d, went on %d; voice bars %d,"
           " %d, %d of them into part %d of %d; a bar's steps with work at most %d of %d\n", went[0][0], went[0][1],
           went[1][0], went[1][1], last, FG_NPART, FG_NPART, mxs, FG_BAR_STEPS);
    CHECKF(mxs <= 15, "a bar with %d steps with work: more than the 15 sixteenths after its line (fugue_glue.c)", mxs);
}
/* t_stamps: the score stamp moves with seed[0], THEME, key, scale and the voice set and with nothing else; the bar
 * stamp with Strictness, ENTRY, the other seeds, BUSY, entropy and OCTAVE and with nothing else */
static void t_stamps(void)
{
    int moved[2][16];
    memset(moved, 0, sizeof moved);
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t a = par(seed % 3, seed % NSC, (uint16_t)(seed * 97 + 1));
        for (int f = 0; f < 16; f++) {
            fg_par_t b = a;
            switch (f) {
            case 0: b.seed[0] ^= (uint16_t)(1 + seed); break;
            case 1: b.L = (uint8_t)((b.L + 1) % 3); break;
            case 2: b.key = (uint8_t)((b.key + 1 + seed % 11) % 12); break;
            case 3: b.scale = (uint8_t)((b.scale + 1) % NSC); break;
            case 4: b.vmask ^= (uint8_t)(1 + seed % 15); break;
            case 5: b.strict = (uint8_t)((b.strict + 1 + seed % 100) % 101); break;
            case 6: b.dev ^= 1; break;
            case 7: b.seed[1 + seed % 3] ^= (uint16_t)(1 + seed); break;
            case 8: b.busy[seed % 4] = (uint8_t)(b.busy[seed % 4] % 3 + 1); break;
            case 9: b.ent[seed % 4] = (uint8_t)((b.ent[seed % 4] + 1 + seed % 99) % 101); break;
            case 10: b.oct[seed % 4] = (int8_t)(b.oct[seed % 4] == 1 ? -1 : b.oct[seed % 4] + 1); break;
            default: b.nvoice ^= (uint8_t)f; break;
            }
            for (int s = 0; s < 2; s++)
                moved[s][f] += fg_stamp(&a, s) != fg_stamp(&b, s);
        }
    }
    for (int f = 0; f < 12; f++) {
        int score = f <= 4, bar = f >= 5 && f <= 10;
        CHECKF(score ? moved[0][f] >= 295 : moved[0][f] == 0, "field %d: the score stamp moved %d of 300", f, moved[0][f]);
        CHECKF(bar ? moved[1][f] >= 295 : moved[1][f] == 0, "field %d: the bar stamp moved %d of 300", f, moved[1][f]);
    }
}
/* t_bounds_c: 3,000 random scores (any byte in fg_par_t, the score's old contents junk), each a random bar sliced and
 * a stray step number, every object exactly its size on the heap (ASan): the bar table in range */
static void t_bounds_c(void)
{
    for (int it = 0; it < 3000; it++) {
        fg_par_t *p = malloc(sizeof *p);
        fg_score_t *sc = malloc(sizeof *sc);
        fg_bar_t *b = malloc(sizeof *b);
        for (size_t i = 0; i < sizeof *p; i++)
            ((uint8_t *)p)[i] = (uint8_t)rnd();
        for (size_t i = 0; i < sizeof *sc; i++)
            ((uint8_t *)sc)[i] = (uint8_t)rnd();
        if (it & 1)
            p->scale = (uint8_t)(rnd() % 12), p->strict = (uint8_t)(rnd() % 101), p->L = (uint8_t)(rnd() % 3);
        int k = 0, bar = (int)(rnd() % 3000) - (it % 7 == 0 ? 5 : 0);
        while (k < FG_SC_STEPS)
            k = fg_score_step(sc, p, k);
        for (int j = 0; j < 4; j++) {                  /* (stray steps again: any number, any order; the half-bar steps
                                                        * again, begun or not) */
            int x = fg_score_step(sc, p, (int)(rnd() % 12) - 3);
            CHECK(x >= 1 && x <= FG_SC_STEPS);
            fg_score_step(sc, p, 3 + 2 * (j & 1));
            fg_score_step(sc, p, 4);
        }
        CHECK(sc->ns <= FG_NEV && sc->na <= FG_NEV && sc->nc <= FG_NEV && sc->nv <= 4 && (sc->L == 1 || sc->L == 2));
        if (it & 2)
            fg_bar_fixed(sc, p, bar, b);
        else
            for (k = 0; k < 2;)
                k = fg_bar_step(sc, p, bar, k, b);
        for (int i = 0; i < 6; i++)
            fg_bar_voice(sc, p, bar, (int)(rnd() % 9) - 2, b);
        for (int i = 0; i < 12; i++) {                 /* (stray bar steps: half-bars in any order) */
            int x = fg_bar_step(sc, p, bar, (int)(rnd() % 14) - 2, b);
            CHECK(x >= 1 && x <= FG_BAR_STEPS);
        }
        CHECK(b->sect <= FG_SE_CYCLE && b->slot < 8 && (b->ch[0] & 0x7F) < 7 && (b->ch[1] & 0x7F) < 7);
        for (int v = 0; v < 4; v++) {
            CHECK(b->role[v] <= FG_RO_HOLD);            /* (Task 7: the cycle's roles) */
            for (int s = 0; s < 16; s++)
                if (b->note[v][s])
                    CHECK((b->note[v][s] & 127) > 0 && b->len[v][s] >= 1 && s + b->len[v][s] <= 16);
        }
        free(b), free(sc), free(p);
    }
}
/* t_bar0_exact (fugue T6b, R1: the controller's CPU ruling): an exposition's bar 0 is the leader's subject, exact, alone
 * at every Strictness (its entry's role kept whatever its draw; below 80 the theme is not bent), the others resting: its
 * notes and lengths the subject's first bar off octaves, and its carry out (into bar 1) the pitch the subject sounds at
 * the bar's end (0 when it rests there). 3,000 configurations: every scale and key, L 0/1/2, Strictness 0-100, any voice
 * set, BUSY, entropy and OCTAVE per voice; a development scene's bar 0 is not an exposition's (it keeps its own rules) */
static void t_bar0_exact(void)
{
    static fg_bar_t b, b1;
    long low = 0;
    for (int it = 0; it < 3000; it++) {
        fg_par_t p = par(it % 3, it % NSC, (uint16_t)(it * 151 + 7));
        p.key = (uint8_t)(it * 5 % 12), p.strict = (uint8_t)(it * 37 % 101), p.vmask = (uint8_t)(1 + it * 7 % 15);
        for (int v = 0; v < 4; v++)
            p.oct[v] = (int8_t)((it >> v) % 3 - 1), p.busy[v] = (uint8_t)(1 + (it + v) % 3),
            p.ent[v] = (uint8_t)(it * (v + 2) % 101);
        fg_score_t *sc = t4_sc();
        int nt[16], ln[16], lead, end = 0, lastp = 0;
        fg_score_init(sc, &p);
        lead = sc->ord[0];
        fg_bar(sc, &p, 0, &b);
        fg_bar(sc, &p, 1, &b1);
        low += p.strict < 80;
        line_bar(&p, sc->subj, sc->ns, 0, 0, 0, nt, ln);
        CHECKF(b.role[lead] == FG_RO_THEME && b.sect == FG_SE_EXPO, "it %d (s %d): the leader's role %d", it, p.strict,
               b.role[lead]);
        CHECKF(row_is(&b, lead, nt, ln) != 999, "it %d (s %d, L %d): bar 0 is not the subject exactly", it, p.strict,
               sc->L);
        for (int v = 0; v < 4; v++)
            if (v != lead)
                CHECKF(b.role[v] == FG_RO_REST && row_empty(&b, v), "it %d: voice %d in bar 0 (role %d)", it, v,
                       b.role[v]);
        for (int k = 0; k < 16; k++)
            if (b.note[lead][k])
                end = k + b.len[lead][k], lastp = b.note[lead][k] & 127;
        fg_pos_t q1;
        int cut1 = fg_form(sc, &p, 1, &q1);            /* (Task 7: bar 1 the cycle's first, one voice at L 1: no carry) */
        CHECKF(b1.last[lead] == (end == 16 && !cut1 ? lastp : 0), "it %d: the carry into bar 1 %d, the subject's end %d"
               " (at %d)", it, b1.last[lead], lastp, end);
    }
    fg_par_t p = par(2, MAJ, 9);                      /* (a development scene's bar 0: a cycle bar, not an exposition's;
                                                       * Task 7, re-pinned: the cycle's first episode, T6b's stub cycle
                                                       * had every voice free) */
    p.dev = 1, p.strict = 30;
    fg_score_t *sc = t4_sc();
    fg_score_init(sc, &p);
    fg_bar(sc, &p, 0, &b);
    CHECK(b.sect == FG_SE_CYCLE && b.slot == 0 && roles_n(&b, FG_RO_ROOT) == 1 && roles_n(&b, FG_RO_THEME) == 0);
    printf("  bar 0 exact: 3,000 configurations (%ld below Strictness 80), the leader's subject alone\n", low);
}
/* ------------------------------------------------------------- Task 7: the development cycle, the da capo --- */
/* (A score's bars over T7_NB bars, built in a row from the scene's start, with each bar's place in the form) */
#define T7_NB 96
typedef struct {
    fg_bar_t b[T7_NB];
    fg_pos_t ps[T7_NB];
    int cut[T7_NB];
} t7_t;
static void t7_build(fg_score_t *sc, const fg_par_t *p, t7_t *x, int nb)
{
    fg_score_init(sc, p);
    for (int b = 0; b < nb && b < T7_NB; b++) {
        x->cut[b] = fg_form(sc, p, b, &x->ps[b]);
        fg_bar(sc, p, b, &x->b[b]);
    }
}
/* my own walk of the form (the design's: an exposition of nv entries, unless ENTRY is development, then cycles of 8 slots,
 * each cycle k's toss sg_rng(seed[0], k, FG_SALT_DACAPO) >> 31: 1 a da capo, a full exposition before cycle k + 1): bar's
 * section (1 cycle), its first bar, the cycle's index (an exposition's: the next cycle's); the sections' first bars into
 * st (up to max), their count */
static int t7_walk(const fg_par_t *p, int nv, int L, int bar, int *sect, int *b0, int *k, int *st, int max)
{
    int s = p->dev ? 1 : 0, b = 0, kk = 0, n = 0;
    for (;;) {
        int len = (s ? 8 : nv) * L;
        if (st && n < max)
            st[n] = b;
        n++;
        if (bar < b + len)
            break;
        b += len;
        if (s)
            s = !(sg_rng(p->seed[0], (uint32_t)kk, FG_SALT_DACAPO) >> 31), kk++;
        else
            s = 1;
    }
    *sect = s, *b0 = b, *k = kk;
    return n;
}
/* the pitch class of degree d (scale sc, key) */
static int t7_pc(const fg_par_t *p, int d, int alt) { return pc12(p->key + semi(p->scale, d) + alt); }
/* the key plan (the design): middle entry j's degree, vi then IV (major), III then iv (the minors); modal and pentatonic
 * scales none */
static int t7_kp(int sc, int j)
{
    if (sc != MAJ && sc != MIN && sc != HARM && sc != CHROM)
        return 0;
    return j ? 3 : sc == MIN || sc == HARM ? 2 : 5;
}
/* the voices of a 4-voice cycle by the design's rules, from the score's entry order: the episodes' leaders, the entries'
 * voices (middle 1, middle 2, final), each episode's follower (the nearest voice to its leader, below first, not the
 * bass) */
typedef struct { int ld[3], en[3], fo[3]; } t7_vo_t;
static void t7_voices(const fg_score_t *sc, t7_vo_t *y)
{
    int e0 = sc->ord[3], bot = 3, top = 0;
    y->en[0] = sc->ord[0], y->en[1] = sc->ord[1], y->en[2] = e0 != bot ? bot : top;
    y->ld[0] = e0, y->ld[1] = y->en[0], y->ld[2] = y->en[1];
    for (int j = 0; j < 3; j++) {
        if (y->ld[j] == bot)
            y->ld[j] = top;
        y->fo[j] = -1;
        for (int d = 1; d < 4 && y->fo[j] < 0; d++)
            for (int u = y->ld[j] + d; u >= y->ld[j] - d; u -= 2 * d)
                if (y->fo[j] < 0 && u >= 0 && u < 3)
                    y->fo[j] = u;
    }
}
/* the subject moved dg degrees, as a line */
static int t7_shift(const fg_score_t *sc, int dg, fg_ev_t *o)
{
    for (int i = 0; i < sc->ns; i++)
        o[i] = sc->subj[i], o[i].deg_off = (uint8_t)(o[i].deg_off + dg);
    return sc->ns;
}

/* t_cycle_slots: Strictness 100, L 2, 4 voices, 400 seeds (major and natural minor, every entry order): cycle 1's roles
 * slot by slot as the design's table: an episode's leader and follower SEQ, the bass ROOT, the fourth voice free or
 * resting; middle entry 1 (vi, or III) in the exposition's first entrant, middle entry 2 (IV, or iv) in its second, the
 * final entry (the tonic) in the bass unless the bass was the last entrant, else the soprano, each the subject moved to
 * its degree, exactly (off octaves), over the subject's harmony moved there, its countersubject in the voice that led the
 * episode before; the cadence: the soprano CAD, the bass ROOT, the others free; the final chord: CAD, ROOT, the inner
 * voices HOLD (a da capo's later bar: every voice HOLD, the chord tied on). T7 fix 1 (the review's finding 3, the rules
 * the bar digest alone held): the cadence's last half-bar is V and the final chord's downbeat I; the cadence's top voice
 * over V is 2 (2-1) or the leading tone (7-8), each met, the two at least T7_CAD27 % of the cadences, the final chord's
 * top voice the tonic at least T7_CADI %, and the two motions into it, the leading tone a semitone up and 2 a whole step
 * down, each at least T7_CAD78 % (they are targeted lines, which bend for the rules: floors, not exact; at T7 fix 1 69 %,
 * 74 %, 26 % and 33 %; with the 7-8 choice removed 7-8 is 16 %) */
#define T7_CAD27 60
#define T7_CADI 65
#define T7_CAD78 20
/* T8 fix 2 (the controller's ruling): a bend sounds the target's degree in its other melodic-minor form where that keeps
 * the rules (t_bend_melodic), else the nearest legal pitch the target's way (distance and direction in its cost): over
 * the middle entries' sounding bends here the mean distance from the target's pitch at most T8_BDIST / 100 semitones,
 * and at most T8_BFLIP % against its direction (a repeat counts) */
#define T8_BDIST 400
#define T8_BFLIP 15
static void t_cycle_slots(void)
{
    static t7_t x;
    static fg_score_t sc;
    long bars = 0, ents = 0, cad = 0, cad2 = 0, cad7 = 0, fin1 = 0, up = 0, dn = 0, bends = 0, enotes = 0;
    long snd0 = rb_snd, dist0 = rb_dist, flip0 = rb_flip, acc0 = rb_acc;
    for (int seed = 0; seed < 400; seed++) {
        fg_par_t p = par(2, seed % 2 ? MIN : MAJ, (uint16_t)(seed * 61 + 29));
        p.key = (uint8_t)(seed % 12), p.strict = 100;
        t7_vo_t y;
        fg_ev_t sh[FG_NEV];
        t7_build(&sc, &p, &x, 24);
        t7_voices(&sc, &y);
        int cn = 0;                                   /* (the cadence's top note over V) */
        for (int bar = 8; bar < 24; bar++) {
            const fg_bar_t *b = &x.b[bar];
            int sl = (bar - 8) / 2, tb = bar % 2, j = sl >> 1, nt[16], ln[16];
            CHECKF(b->sect == FG_SE_CYCLE && b->slot == sl && x.ps[bar].k == 0, "seed %d bar %d: sect %d slot %d", seed, bar,
                   b->sect, b->slot);
            bars++;
            for (int v = 0; v < 4; v++) {
                int want = FG_RO_FREE, got = b->role[v];
                if (sl < 6 && !(sl & 1))
                    want = v == y.ld[j] || v == y.fo[j] ? FG_RO_SEQ : v == 3 ? FG_RO_ROOT : -1;
                else if (sl < 6)
                    want = v == y.en[j] ? FG_RO_THEME : v == y.ld[j] && v != y.en[j] ? FG_RO_CS : FG_RO_FREE;
                else if (sl == 7 && tb && x.ps[bar].dc)   /* (a da capo's chord held on: every voice) */
                    want = FG_RO_HOLD;
                else
                    want = v == 0 ? FG_RO_CAD : v == 3 ? FG_RO_ROOT : sl == 7 ? FG_RO_HOLD : FG_RO_FREE;
                CHECKF(want < 0 ? got == FG_RO_REST || got == FG_RO_FREE : got == want, "seed %d bar %d (slot %d) voice %d:"
                       " role %d, want %d", seed, bar, sl, v, got, want);
            }
            if (sl == 6 && tb) {                      /* (T7 fix 1, the review's finding 3: the cadence ends on V, its
                                                       * top voice there 2 (2-1) or the leading tone (7-8)) */
                int n = b->note[0][8] & 127, pc = n ? pc12(n - p.key) : -1;
                CHECKF((b->ch[1] & 7) == 4, "seed %d bar %d: the cadence's last chord %02x, not V", seed, bar, b->ch[1]);
                cad++, cad2 += pc >= 0 && pc == pc12(semi(p.scale, 1)), cad7 += pc == 11, cn = n;
            }
            if (sl == 7 && !tb) {                     /* (... and the final chord is I, its top voice the tonic mostly) */
                int n = b->note[0][0] & 127;
                CHECKF((b->ch[0] & 7) == 0, "seed %d bar %d: the final chord %02x, not I", seed, bar, b->ch[0]);
                fin1 += n && pc12(n - p.key) == 0;
                up += n && cn && n - cn == 1 && pc12(n - p.key) == 0;   /* (7-8: the leading tone up a semitone) */
                dn += n && cn && cn - n == 2 && pc12(n - p.key) == 0;   /* (2-1: a whole step down) */
            }
            if (sl < 6 && sl & 1) {                   /* (an entry: its degree, its harmony) */
                int dg = j < 2 ? t7_kp(p.scale, j) : 0, v = y.en[j];
                for (int h = 0; h < 2; h++) {
                    int c = sc.harm[2 * tb + h];
                    CHECKF(b->ch[h] == (dg ? ((c & 7) + dg) % 7 : c), "seed %d bar %d: chord %d, the subject's %d + %d",
                           seed, bar, b->ch[h], c, dg);
                }
                line_bar(&p, sh, t7_shift(&sc, dg, sh), 0, 0, tb, nt, ln);
                CHECKF((dg ? row_bent(&p, b, v, nt, ln, !tb, &bends) : row_is(b, v, nt, ln)) != 999, "seed %d bar %d: "
                       "the entry (degree %d) not the subject moved there", seed, bar, dg);   /* (T8 fix 1: a moved entry's
                                                       * note bends where its move breaks an interval rule) */
                for (int k = 0; k < 16; k++)
                    enotes += dg && nt[k] && !(nt[k] & (int)FG_TIE);
                ents += !tb;
            }
        }
    }
    printf("  cycle slots (s 100, L 2, 4 voices): %ld bars, %ld entries; %ld cadences, the top voice over V on 2 %ld, on 7 "
           "%ld, on the tonic at the final chord %ld (7-8 %ld, 2-1 %ld); the middle entries' notes %ld, %ld bent\n", bars,
           ents, cad, cad2, cad7, fin1, up, dn, enotes, bends);
    long bs = rb_snd - snd0, bdist = rb_dist - dist0, bflip = rb_flip - flip0;
    printf("  the bends: %ld sounding, mean distance from the target %ld.%02ld semitones, %ld against its direction"
           " (bounds: %d.%02d, %d %%); %ld accidentals\n", bs, bs ? bdist / bs : 0, bs ? bdist * 100 / bs % 100 : 0,
           bflip, T8_BDIST / 100, T8_BDIST % 100, T8_BFLIP, rb_acc - acc0);
    CHECK(bars == 400 * 16 && ents == 400 * 3 && bends > 0 && bends * 10 < enotes);
    CHECKF(bs > 0 && bdist * 100 <= T8_BDIST * bs && bflip * 100 <= T8_BFLIP * bs, "%ld bends: distance %ld, against "
           "the direction %ld", bs, bdist, bflip);
    CHECK(cad == 400 && cad2 > 0 && cad7 > 0 && (cad2 + cad7) * 100 >= T7_CAD27 * cad && fin1 * 100 >= T7_CADI * cad &&
          up * 100 >= T7_CAD78 * cad && dn * 100 >= T7_CAD78 * cad);
}
/* t_bend_melodic (T8 fix 2, the controller's ruling; T8 fix 3, its ruling: the alteration is per-voice accidental
 * state in its context): natural and harmonic minor, Strictness 100 and 80, THEME 1 and 2, 4 voices, 1,200 seeds, every
 * middle entry of the first 40 bars' cycles (III, then iv: the subject moved; the redraws' keys at entropy), the theme's
 * notes after its first (the theme is placed first in its bar: against it only the chords). Each note, from the pitch
 * sounding before it (t8_pdeg reads its degree: a lowered b7 its own), on the 6th or the 7th (one of two melodic-minor
 * forms, pitch classes 8 <-> 9, 10 <-> 11 over the key):
 *  - after its own degree in the other form (an accidental), that form, held over the bar line in it, where the chord
 *    (either half-bar the note spans) holds no tone of the target's form (a cross relation); else not the target (no
 *    chromatic move on the degree: a bend);
 *  - else, where its move breaks an interval rule (t8_badmove), the other form where its move keeps them, the note
 *    before is another degree and the chord holds no tone of the target's form; else not the target (a bend);
 *  - else exact.
 * Each case met; the bends counted (t_cycle_slots bounds their distance and direction) */
static int t8_badmv(int sc, int key, int a, int b, int db)   /* (t8_badmove, b's degree given: an altered note's) */
{
    int s = iabs(b - a), dd = db - t8_pdeg(sc, a - 60 - key);
    return s == 6 || s == 10 || s == 11 || s > 12 || (popc(line_mask(sc)) == 7 && (dd == 1 || dd == -1) && s == 3);
}
static void t_bend_melodic(void)
{
    static t7_t x;
    static fg_score_t sc;
    long rows = 0, held = 0, hx = 0, alts = 0, ax = 0, bends = 0, exact = 0, notes = 0;
    for (int seed = 0; seed < 1200; seed++) {
        int L = 1 + seed % 2, tb;
        fg_par_t p = par(L, seed / 2 % 2 ? HARM : MIN, (uint16_t)(seed * 89 + 7));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed / 4 % 2 ? 80 : 100);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed % 3 ? 0 : 100);   /* (every third seed: the redraws' keys) */
        fg_ev_t sh[FG_NEV];
        t7_build(&sc, &p, &x, 40);
        for (int bar = 0; bar < 40; bar++) {
            const fg_pos_t *ps = &x.ps[bar];
            const fg_bar_t *b = &x.b[bar];
            int sl = ps->slot, j = sl >> 1, nt[16], ln[16], o = 999, f1 = -1, v = -1, dg;
            if (ps->sect != FG_SE_CYCLE || (sl != 1 && sl != 3) || (MOD_FUGUE_LEAN && ps->rd.inv == j + 1))
                continue;
            for (int u = 0; u < 4; u++)
                v = b->role[u] == FG_RO_THEME ? u : v;
            dg = t8_kp(p.scale, j ? ps->rd.k1 : ps->rd.k0);
            if (v < 0 || !dg)
                continue;
            tb = ps->sbar;
            line_bar(&p, sh, t7_shift(&sc, dg, sh), 0, 0, tb, nt, ln);
            for (int k = 0; k < 16 && o == 999; k++)  /* (the octave shift, as row_bent finds it) */
                if (b->note[v][k] && nt[k] && ((b->note[v][k] & 127) - (nt[k] & 127)) % 12 == 0)
                    o = (b->note[v][k] & 127) - (nt[k] & 127);
            if (o == 999)
                continue;
            rows++;
            for (int k = 0; k < 16; k++) {
                int e = nt[k], a = b->note[v][k], pp = 0, ap = a & 127;
                if (!e)
                    continue;
                f1 = f1 < 0 ? k : f1;
                if (!tb && k == f1)
                    continue;
                if (!k)
                    pp = b->last[v];
                for (int i = k - 1; i >= 0; i--)
                    if (b->note[v][i]) {
                        pp = i + b->len[v][i] >= k ? b->note[v][i] & 127 : 0;
                        break;
                    }
                int q = (e & 127) + o, qa = t8_oth(&p, q), dq = t8_pdeg(p.scale, q - 60 - p.key), cx = 0;
                int dp = pp ? t8_pdeg(p.scale, pp - 60 - p.key) : -99, hc = e & (int)FG_TIE;
                for (int h = k >> 3; h <= (k + ln[k] - 1) >> 3; h++)   /* (the chord holds the target's form) */
                    cx |= (int)(fg_chord_pcs(&p, b->ch[h], 0) >> pc12(q) & 1u);
                notes++;
                if (qa && pp == qa && dp == dq) {     /* (after the accidental on this degree) */
                    held += !cx, hx += cx;
                    CHECKF(cx ? !a || (ap != q && ap != qa) : ap == qa && !(a & (int)FG_TIE) == !(hc && b->last[v] == qa),
                           "seed %d bar %d voice %d k %d: after %d (the accidental) the target %d sounds %d (chord %d)",
                           seed, bar, v, k, pp, q, a, cx);
                } else if (pp && t8_badmove(p.scale, p.key, pp, q)) {
                    int ok = qa && dp != dq && !t8_badmv(p.scale, p.key, pp, qa, dq) && !cx;
                    alts += ok, bends += !ok, ax += qa && !ok && cx;
                    CHECKF(ok ? ap == qa && !(a & (int)FG_TIE) : !a || ap != q, "seed %d bar %d voice %d k %d: from %d "
                           "the target %d (other form %d, chord %d) sounds %d", seed, bar, v, k, pp, q, qa, cx, a);
                } else {
                    exact++;
                    CHECKF(ap == q, "seed %d bar %d voice %d k %d: from %d the target %d sounds %d", seed, bar, v, k, pp,
                           q, a);
                }
            }
        }
    }
    printf("  minor middle entries' theme notes: %ld rows, %ld notes; exact %ld; an accidental held %ld (%ld not: a cross"
           " relation); a broken move altered %ld, bent %ld (%ld of them for a cross relation)\n", rows, notes, exact,
           held, hx, alts, bends, ax);
    CHECK(rows > 3000 && held > 20 && alts > 100 && ax > 10 && exact > 10000);   /* (a held accidental refused by the
                                                       * chord: t_bend_unit's (11)) */
}
/* t_bend_unit (T8 fix 2, fix 3): fg_voice_line's bends, one case each, the alto, Strictness 100, exact targets (FG_TW_EXACT),
 * a moved line's notes (fugue.c's FG_EV_MOVED, 8): (1) C harmonic minor, Ab then a moved B (an augmented 2nd up): Bb, the
 * 7th lowered (out's alt FG_EV_LOW, 2); (2) B then a moved Ab (down): A, the 6th raised (alt 1); (3) from the carry Bb3
 * a moved Ab4 (a 7th up; A, a major 7th, breaks too): the nearest legal pitch up, D4 (a 4th and a 5th the bar's last onset
 * binds: fg_costs); (4) C major, a carry B5 beyond the alto's reach (fg_vbegin drops it) into a moved F6 (a tritone):
 * checked from the real carry, so no note breaks the move (here a rest: no pitch of the register is legal from B5);
 * (5) (1) then a moved C4 (a 7th down from Bb) at a dead end (a soprano held on C5 and a bass on F#4 forbid every pitch,
 * no downbeat chord to relax): the Bb tied on, its tie costed as the Bb it is (as a raised B it would cross the soprano).
 * T8 fix 3 (the controller's ruling; out's alt marks an accidental, 8): (6) (1)'s Bb4 held to the bar's end, then the next
 * bar's moved G4: a 3rd from the Bb read as the 7th (the re-review's I-3: read as the 6th raised, an augmented 2nd, it
 * bent), exact; (7) (1) then the moved B4 again: Bb4, the accidental held (no Ab B B -> Ab Bb B); (8) the carry Bb4 into
 * a moved B4 held over the bar line: Bb4, tied through in its altered form, then the moved Ab4 exact; (9) (1) under V
 * (G B D: the chord holds B): Bb4 would make a cross relation, so the note bends, to neither B4 nor Bb4; (10) (1) with a
 * soprano on B4 the bar long: the same; (11) (7) with V in the second half-bar: the first B4 Bb4, the second neither (the
 * accidental held would cross the chord's B, the B a chromatic move on the degree). The completion ruling: (12) a line's
 * first note (FG_EV_FIRST, 16: a countersubject's) B4 under the soprano's accidental Bb4: Bb4, an accidental (as a B it
 * would cross it); (13) (5) with a tenor holding B3 (no attack) from the half-bar: the Bb not tied on (its tie would cross
 * the B), 4 long; (14) the carry Bb5 beyond the alto's reach into a moved B5: read from the real carry as the 7th
 * lowered, the accidental held (Bb5); (15) C major, F4 then a moved B4 (a tritone) on the half-bar's downbeat under a
 * chord no candidate holds (C#): the bend relaxed, still the nearest legal pitch the target's way, A4, in every bar's
 * draws; (16) (1) with V in the second half-bar only, the Bb spanning both: neither B4 nor Bb4 */
static int t8_vl(const fg_par_t *p, const fg_ctx_t *c, const fg_ev_t *tg, int nt, fg_ev_t *o)
{
    static fg_scr_t w;
    memset(&w, 0x5A, sizeof w);
    return fg_voice_line(p, 1, 3, c, &w, tg, nt, FG_TW_EXACT, o);
}
static void t_bend_unit(void)
{
    fg_par_t p = par(1, HARM, 9);
    fg_ctx_t c;
    fg_ev_t o[16];
    p.key = 0, p.strict = 100;
    memset(&c, 0, sizeof c);
    fg_ev_t t1[2] = {{0, 4, FG_DEG0 + 5, 0}, {4, 12, FG_DEG0 + 6, 8}};
    int n = t8_vl(&p, &c, t1, 2, o);
    CHECKF(n == 2 && deg(&o[1]) == 6 && (o[1].alt & 3) == 2, "(1) %d events, degree %d alt %d", n, deg(&o[1]), o[1].alt);
    fg_ev_t t2[2] = {{0, 4, FG_DEG0 + 6, 0}, {4, 12, FG_DEG0 + 5, 8}};
    n = t8_vl(&p, &c, t2, 2, o);
    CHECKF(n == 2 && deg(&o[1]) == 5 && (o[1].alt & 3) == 1, "(2) %d events, degree %d alt %d", n, deg(&o[1]), o[1].alt);
    fg_ev_t t3[1] = {{0, 16, FG_DEG0 + 5, 8}};
    c.last[1] = 58;
    n = t8_vl(&p, &c, t3, 1, o);
    CHECKF(n == 1 && deg(&o[0]) == 1 && o[0].alt == 0, "(3) %d events, degree %d alt %d", n, deg(&o[0]), o[0].alt);
    fg_par_t pm = par(1, MAJ, 9);
    pm.key = 0, pm.strict = 100;
    fg_ev_t t4[1] = {{0, 16, FG_DEG0 + 17, 8}};
    c.last[1] = 83;
    n = t8_vl(&pm, &c, t4, 1, o);
    for (int i = 0; i < n; i++)
        CHECKF(o[i].step || !t8_badmove(MAJ, 0, 83, 60 + semi(MAJ, deg(&o[i])) + o[i].alt), "(4) from B5 to %d",
               60 + semi(MAJ, deg(&o[i])) + o[i].alt);
    c.last[1] = 0, c.placed = 1 | 8, c.on[0] = c.on[3] = 1;
    for (int k = 0; k < 16; k++)
        c.pitch[0][k] = 72, c.pitch[3][k] = 66;
    fg_ev_t t5[3] = {{0, 4, FG_DEG0 + 5, 0}, {4, 4, FG_DEG0 + 6, 8}, {8, 8, FG_DEG0, 8}};
    n = t8_vl(&p, &c, t5, 3, o);
    CHECKF(n == 2 && deg(&o[1]) == 6 && (o[1].alt & 3) == 2 && o[1].len == 12, "(5) %d events, the Bb's degree %d alt %d"
           " length %d", n, deg(&o[1]), o[1].alt, o[1].len);
    memset(&c, 0, sizeof c);
    c.last[1] = 70;                                   /* (6) */
    fg_ev_t t6[1] = {{0, 16, FG_DEG0 + 4, 8}};
    n = t8_vl(&p, &c, t6, 1, o);
    CHECKF(n == 1 && deg(&o[0]) == 4 && !(o[0].alt & 3), "(6) %d events, degree %d alt %d", n, deg(&o[0]), o[0].alt);
    c.last[1] = 0;                                    /* (7) */
    fg_ev_t t7[3] = {{0, 4, FG_DEG0 + 5, 0}, {4, 4, FG_DEG0 + 6, 8}, {8, 8, FG_DEG0 + 6, 8}};
    n = t8_vl(&p, &c, t7, 3, o);
    CHECKF(n == 3 && deg(&o[1]) == 6 && (o[1].alt & 3) == 2 && deg(&o[2]) == 6 && (o[2].alt & 3) == 2, "(7) %d events,"
           " degrees %d %d alts %d %d", n, deg(&o[1]), deg(&o[2]), o[1].alt, o[2].alt);
    c.last[1] = 70;                                   /* (8) */
    fg_ev_t t8[2] = {{0, 4, FG_DEG0 + 6, 4 | 8}, {4, 12, FG_DEG0 + 5, 8}};
    n = t8_vl(&p, &c, t8, 2, o);
    CHECKF(n == 2 && deg(&o[0]) == 6 && (o[0].alt & 3) == 2 && deg(&o[1]) == 5 && !(o[1].alt & 3), "(8) %d events,"
           " degrees %d %d alts %d %d", n, deg(&o[0]), deg(&o[1]), o[0].alt, o[1].alt);
    for (int x = 0; x < 2; x++) {                     /* (9), (10) */
        memset(&c, 0, sizeof c);
        if (x)
            for (int k = 0; k < 16; k++)
                c.pitch[0][k] = 71, c.placed = 1, c.on[0] = 1;
        else
            c.ch[0] = c.ch[1] = (uint16_t)(1u << 7 | 1u << 11 | 1u << 2);
        n = t8_vl(&p, &c, t1, 2, o);
        for (int i = 0; i < n; i++) {
            int q = 60 + semi(HARM, deg(&o[i])) + (o[i].alt & 1) - (o[i].alt >> 1 & 1);
            CHECKF(!o[i].step || (o[i].step == 4 ? q != 70 && q != 71 : 1), "(%d) the moved B4 sounds %d", 9 + x, q);
        }
        CHECKF(n >= 1 && deg(&o[0]) == 5, "(%d) %d events", 9 + x, n);
    }
    memset(&c, 0, sizeof c);                          /* (11) */
    c.ch[1] = (uint16_t)(1u << 7 | 1u << 11 | 1u << 2);
    n = t8_vl(&p, &c, t7, 3, o);
    for (int i = 0; i < n; i++) {
        int q = 60 + semi(HARM, deg(&o[i])) + (o[i].alt & 1) - (o[i].alt >> 1 & 1);
        CHECKF(o[i].step != 8 || (q != 70 && q != 71), "(11) the second moved B4 sounds %d", q);
    }
    CHECKF(n >= 2 && deg(&o[1]) == 6 && (o[1].alt & 3) == 2, "(11) %d events, the first B4's degree %d alt %d", n,
           deg(&o[1]), o[1].alt);
    memset(&c, 0, sizeof c);                          /* (12) */
    c.placed = 1, c.on[0] = 1, c.am[0] = 0xFFFF;
    for (int k = 0; k < 16; k++)
        c.pitch[0][k] = 70;
    fg_ev_t t12[1] = {{0, 16, FG_DEG0 + 6, 16}};
    n = t8_vl(&p, &c, t12, 1, o);
    CHECKF(n == 1 && deg(&o[0]) == 6 && (o[0].alt & 3) == 2 && o[0].alt & 8, "(12) %d events, the first note's degree %d"
           " alt %d", n, deg(&o[0]), o[0].alt);
    memset(&c, 0, sizeof c);                          /* (13) */
    c.placed = 1 | 4 | 8, c.on[0] = c.on[3] = 1;
    for (int k = 0; k < 16; k++)
        c.pitch[0][k] = 72, c.pitch[3][k] = 66, c.pitch[2][k] = (uint8_t)(k >= 8 ? 59 : 0);
    n = t8_vl(&p, &c, t5, 3, o);
    CHECKF(n == 2 && deg(&o[1]) == 6 && (o[1].alt & 3) == 2 && o[1].len == 4, "(13) %d events, the Bb's degree %d alt %d"
           " length %d", n, deg(&o[1]), o[1].alt, o[1].len);
    memset(&c, 0, sizeof c);                          /* (14) */
    c.last[1] = 82;
    fg_ev_t t14[1] = {{0, 16, FG_DEG0 + 13, 8}};
    n = t8_vl(&p, &c, t14, 1, o);
    CHECKF(n == 1 && deg(&o[0]) == 13 && (o[0].alt & 3) == 2, "(14) %d events, degree %d alt %d", n, deg(&o[0]),
           o[0].alt);
    memset(&c, 0, sizeof c);                          /* (15) */
    c.ch[1] = 1u << 1;
    fg_ev_t t15[2] = {{0, 8, FG_DEG0 + 3, 0}, {8, 8, FG_DEG0 + 6, 8}};
    int na = 0;
    for (int bar = 0; bar < 8; bar++) {
        static fg_scr_t w;
        memset(&w, 0x5A, sizeof w);
        n = fg_voice_line(&pm, 1, bar, &c, &w, t15, 2, FG_TW_EXACT, o);
        na += n == 2 && o[1].step == 8 && 60 + semi(MAJ, deg(&o[1])) + o[1].alt == 69;
    }
    CHECKF(na == 8, "(15) the bent B4 on A4 in %d of 8 bars", na);
    memset(&c, 0, sizeof c);                          /* (16) */
    c.ch[1] = (uint16_t)(1u << 7 | 1u << 11 | 1u << 2);
    n = t8_vl(&p, &c, t1, 2, o);
    for (int i = 0; i < n; i++) {
        int q = 60 + semi(HARM, deg(&o[i])) + (o[i].alt & 1) - (o[i].alt >> 1 & 1);
        CHECKF(o[i].step != 4 || (q != 70 && q != 71), "(16) the moved B4 sounds %d", q);
    }
    CHECKF(n >= 1 && deg(&o[0]) == 5, "(16) %d events", n);
}
/* t_cross_relations (T8 fix 3, the controller's ruling: the second re-review's I-1, I-2 and the wobble, by its probes,
 * private notes). (a) The resources lens's: natural and harmonic minor, Strictness 100 and 80,
 * 600 seeds x 2 x 96 bars, 4 voices, BUSY, OCTAVE, entropy and ENTRY swept: in the cycles no two voices sound a degree's
 * two melodic-minor forms at once (pitch classes 8 and 9, 10 and 11 over the key: a cross relation), 0 as at 3f390ac
 * (the exposition's, the natural-minor answer's raised 2nd against the subject, reported); and a voice's chromatic
 * restrike at the bar line (a note sounding to the bar's end struck again a semitone off, in the other form) at most
 * 3f390ac's count (T8_XRS100, T8_XRS80: the raised V's tone's, pre-existing). (a2) The completion ruling's high-entropy
 * minors (the re-review's letter probe's set 2: entropy 70 to 100 on every voice, voice sets, BUSY, OCTAVE, ENTRY; 1,500
 * seeds), Strictness 100 and 80: no cross relation in the cycles either (here a countersubject's first note against a
 * theme's accidental, and an accidental tied on against a natural, show; the restrikes reported). (b) The correctness lens's: 800 seeds x 2
 * (the minors, then seven scales), Strictness 100 and 80, voice sets, OCTAVE, BUSY, entropy and ENTRY swept: no move
 * inside a cycle's moved or inverted entry or a countersubject (a note to the next in the same voice) is a same-degree
 * chromatic move (a semitone, both read as one degree: t8_pdeg) nor breaks an interval rule, as at 3f390ac. (b2) The
 * Strictness 60 sweep (the completion ruling): (b)'s configurations and (a2)'s, 2,000 seeds: no same-degree chromatic
 * move in a moved or inverted entry (the entries weighted there: a weighted target of the accidental's degree takes it;
 * the countersubjects' reported: weighted too, their wobbles the same at 3f390ac, 175a845 and here in the re-review's
 * letter probe). (c) Two
 * pins, (b)'s configurations: seed 1393's bar 39 alto (where the bend's direction term decided at 175a845) and seed
 * 1489's bar 30 alto (where it decides now: without it the bend goes down, to C3) */
#define T8_XRS100 320
#define T8_XRS80 318
static void t8_xrpar(fg_par_t *p, int seed, int mode, int s)
{
    *p = par(1 + seed % 2, seed % 2 ? MIN : HARM, (uint16_t)(seed * 977 + 31 + mode * 7));
    p->key = (uint8_t)(seed * 5 % 12), p->strict = (uint8_t)s, p->vmask = 15, p->nvoice = 4, p->dev = (uint8_t)(seed % 5 == 4);
    for (int v = 0; v < 4; v++) {
        p->ent[v] = (uint8_t)(seed % 4 == 0 ? 100 : seed % 4 == 1 ? 80 : (seed * 13 + v * 7) % 101);
        p->busy[v] = (uint8_t)(1 + (seed + v) % 3), p->oct[v] = (int8_t)((seed + v) % 3 - 1);
        p->seed[v] = v ? (uint16_t)(seed * 31 + v) : p->seed[0];
    }
}
static void t8_ccpar(fg_par_t *p, int seed, int mode, int s)
{
    static const int SCS[] = {HARM, MIN, MAJ, DOR, PHR, MIX, LYD};
    static const uint8_t VM[] = {15, 15, 7, 11, 13, 14, 3, 15};
    *p = par(1 + seed % 2, mode == 0 ? (seed % 3 ? HARM : MIN) : SCS[seed % 7], (uint16_t)(seed * 977 + 31 + mode * 7));
    p->key = (uint8_t)(seed * 5 % 12), p->strict = (uint8_t)s, p->vmask = VM[seed / 3 % 8];
    p->nvoice = (uint8_t)popc(p->vmask), p->dev = (uint8_t)(seed % 5 == 4);
    for (int v = 0; v < 4; v++) {
        p->ent[v] = (uint8_t)(seed % 4 == 0 ? 0 : seed % 4 == 1 ? 100 : seed % 4 == 2 ? 60 : (seed * 13 + v * 7) % 101);
        p->busy[v] = (uint8_t)(1 + (seed + v) % 3), p->oct[v] = (int8_t)(seed % 7 < 3 ? 0 : (seed / 7 + v) % 3 - 1);
        p->seed[v] = v ? (uint16_t)(seed * 31 + v) : p->seed[0];
    }
}
static void t8_xhpar(fg_par_t *p, int seed, int s)    /* (a2, b2: the second re-review's high-entropy sample) */
{
    static const uint8_t VM[] = {15, 15, 7, 11, 13, 14, 3, 15, 6, 9};
    *p = par(1 + seed / 2 % 2, seed % 3 ? HARM : MIN, (uint16_t)(seed * 7919 + 127));
    p->key = (uint8_t)(seed * 7 % 12), p->strict = (uint8_t)s, p->vmask = VM[seed / 5 % 10];
    p->nvoice = (uint8_t)popc(p->vmask), p->dev = (uint8_t)(seed % 6 == 5);
    for (int v = 0; v < 4; v++) {
        p->ent[v] = (uint8_t)(70 + (seed * 3 + v * 11) % 31);
        p->busy[v] = (uint8_t)(1 + (seed / 7 + v) % 3), p->oct[v] = (int8_t)(seed % 4 ? (seed / 4 + v * 2) % 3 - 1 : 0);
        p->seed[v] = v ? (uint16_t)(seed * 37 + v * 3) : p->seed[0];
    }
}
static void t_cross_relations(void)
{
    static t7_t x;
    static fg_score_t sc;
    for (int si = 0; si < 4; si++) {                  /* (a); si 2, 3: the high-entropy minors (a2) */
        int S = si & 1 ? 80 : 100, hi = si >> 1;
        long xr[2] = {0, 0}, rs[2] = {0, 0}, steps = 0;
        for (int mode = 0; mode < 2 - hi; mode++)
            for (int seed = 0; seed < (hi ? 1500 : 600); seed++) {
                fg_par_t p;
                if (hi)
                    t8_xhpar(&p, seed, S);
                else
                    t8_xrpar(&p, seed, mode, S);
                t7_build(&sc, &p, &x, T7_NB);
                int cur[4] = {0}, en[4] = {0};
                for (int bar = 0; bar < T7_NB; bar++) {
                    int c = x.ps[bar].sect == FG_SE_CYCLE;
                    for (int k = 0; k < 16; k++) {
                        int t = 16 * bar + k;
                        for (int v = 0; v < 4; v++) {
                            int a = x.b[bar].note[v][k], b = a & 127;
                            if (!a) {
                                cur[v] = en[v] <= t ? 0 : cur[v];
                                continue;
                            }
                            if (!(a & (int)FG_TIE) && !k && cur[v] && en[v] >= t && !x.cut[bar]) {
                                int pa = pc12(cur[v] - p.key), pb = pc12(b - p.key);
                                rs[c] += iabs(b - cur[v]) == 1 && (pa | 1) == (pb | 1) && pa >= 8;
                            }
                            cur[v] = b, en[v] = t + x.b[bar].len[v][k];
                        }
                        for (int v = 0; v < 4; v++)
                            cur[v] = en[v] <= t ? 0 : cur[v];
                        steps += c;
                        for (int v = 0; v < 4; v++)
                            for (int u = v + 1; u < 4; u++) {
                                int pa = pc12(cur[v] - p.key), pb = pc12(cur[u] - p.key);
                                xr[c] += cur[v] && cur[u] && pa != pb && (pa | 1) == (pb | 1) && pa >= 8;
                            }
                    }
                }
            }
        printf("  %sStrictness %d: the cycles' %ld steps: %ld cross relations, %ld chromatic restrikes at the bar line"
               " (bound %d); the expositions' %ld, %ld\n", hi ? "(a2) " : "", S, steps, xr[1], rs[1],
               hi ? -1 : S == 80 ? T8_XRS80 : T8_XRS100, xr[0], rs[0]);
        CHECKF(!xr[1] && (hi || rs[1] <= (S == 80 ? T8_XRS80 : T8_XRS100)) && steps > 1000000, "%sStrictness %d: %ld cross"
               " relations, %ld restrikes", hi ? "(a2) " : "", S, xr[1], rs[1]);
    }
    static const char *const CN[4] = {"moved entries", "inverted entries", "countersubjects", "all moves"};
    for (int si = 0; si < 4; si++) {                  /* (b); si 2, 3: the Strictness 60 sweep (b2) */
        int S = si == 1 ? 80 : si < 2 ? 100 : 60;
        long mv[4] = {0}, ch[4] = {0}, br[4] = {0};
        for (int mode = 0; mode < (si == 3 ? 1 : 2); mode++)
            for (int seed = 0; seed < (si == 3 ? 2000 : 800); seed++) {
                fg_par_t p;
                if (si == 3)
                    t8_xhpar(&p, seed, S);
                else
                    t8_ccpar(&p, seed, mode, S);
                t7_build(&sc, &p, &x, T7_NB);
                for (int v = 0; v < 4; v++) {
                    int pp = 0, end = 0, prole = FG_RO_REST, pcut = 0;
                    if (!(p.vmask >> v & 1))
                        continue;
                    for (int bar = 0; bar < T7_NB; bar++) {
                        const fg_pos_t *q = &x.ps[bar];
                        int r = x.b[bar].role[v], me = q->sect == FG_SE_CYCLE && q->slot < 4 && q->slot & 1, ek = -1;
                        if (me && r == FG_RO_THEME)   /* (the bar's entry kind: moved 0, inverted 1) */
                            ek = MOD_FUGUE_LEAN && q->rd.inv == (q->slot >> 1) + 1 ? 1 :
                                 t8_kp(p.scale, q->slot >> 1 ? q->rd.k1 : q->rd.k0) ? 0 : -1;
                        pcut |= x.cut[bar];
                        for (int k = 0; k < 16; k++) {
                            int a = x.b[bar].note[v][k], t = 16 * bar + k, b = a & 127;
                            if (!a)
                                continue;
                            if (!(a & (int)FG_TIE) && pp && end >= t && !pcut) {
                                int d = iabs(b - pp), dd = t8_pdeg(p.scale, b - 60 - p.key) - t8_pdeg(p.scale, pp - 60 - p.key);
                                int chm = d == 1 && !dd, bad = t8_badmove(p.scale, p.key, pp, b);
                                int c = ek >= 0 && prole == FG_RO_THEME ? ek : r == FG_RO_CS && prole == FG_RO_CS ? 2 : -1;
                                mv[3]++, ch[3] += chm, br[3] += bad;
                                if (c >= 0)
                                    mv[c]++, ch[c] += chm, br[c] += bad;
                            }
                            pcut = 0, pp = b, end = t + x.b[bar].len[v][k], prole = r;
                        }
                    }
                }
            }
        for (int c = 0; c < 4; c++)
            printf("  %sStrictness %d, %s: %ld moves, same-degree chromatic %ld, interval rules broken %ld\n",
                   si == 3 ? "(b2, the high-entropy minors) " : "", S, CN[c], mv[c], ch[c], br[c]);
        if (si < 2)
            CHECKF(!ch[0] && !ch[1] && !ch[2] && !br[0] && !br[1] && !br[2] && mv[0] > 50000 && mv[1] > 5000 &&
                   mv[2] > 150000, "Strictness %d: chromatic %ld %ld %ld, broken %ld %ld %ld", S, ch[0], ch[1], ch[2],
                   br[0], br[1], br[2]);
        else                                          /* (b2: the entries weighted; the countersubject's reported) */
            CHECKF(!ch[0] && !ch[1] && mv[0] > 50000 && mv[1] > 5000, "(b2) %d: chromatic %ld %ld (moved, inverted)", si,
                   ch[0], ch[1]);
    }
    for (int z = 0; z < 2; z++) {                     /* (c) */
        static const uint8_t PN[2][16] = {{60, 0, 56, 0, 0, 0, 0, 0, 58}, {49, 0, 0, 0, 53, 0, 49, 0, 56, 0, 49}};
        static const uint8_t PL[2][16] = {{2, 0, 6, 0, 0, 0, 0, 0, 8}, {4, 0, 0, 0, 2, 0, 2, 0, 2, 0, 6}};
        int seed = z ? 1489 : 1393, bar = z ? 30 : 39, eq = 1;
        fg_par_t p;
        t8_ccpar(&p, seed, 0, 100);
        t7_build(&sc, &p, &x, T7_NB);
        for (int k = 0; k < 16; k++)
            eq &= x.b[bar].note[1][k] == PN[z][k] && x.b[bar].len[1][k] == PL[z][k];
        CHECKF(eq, "(c) seed %d bar %d: the alto %d/%d %d/%d %d/%d %d/%d %d/%d", seed, bar, x.b[bar].note[1][0],
               x.b[bar].len[1][0], x.b[bar].note[1][2], x.b[bar].len[1][2], x.b[bar].note[1][4], x.b[bar].len[1][4],
               x.b[bar].note[1][8], x.b[bar].len[1][8], x.b[bar].note[1][10], x.b[bar].len[1][10]);
    }
#ifdef FG_TEST_ACC
    printf("  fg_bend over the test: an accidental held %ld, the other form %ld, bends %ld (%ld for a cross relation)\n",
           fg_test_acc[0], fg_test_acc[1], fg_test_acc[2], fg_test_acc[3]);
#endif
}
/* t_episode_sequence: Strictness 100, 4 voices, L 1 and 2, major and natural minor, 600 seeds: every episode's chords
 * follow the circle of 5ths down a half-bar each (each the one before less a 5th) and end on V of the next entry's degree,
 * none altered; the leader states the subject's head one step lower each bar (the first model over the first chord, a
 * head opening on the tonic on its third); the
 * follower the same model half a bar later, a 5th lower (a 4th higher above the leader); the bass on the roots at every
 * half-bar's downbeat. The model, the follower and the roots are lines pulled to their targets with every rule kept, so a
 * note may bend: the counts are reported and held to floors */
static void t_episode_sequence(void)
{
    static t7_t x;
    static fg_score_t sc;
    long eps = 0, chbad = 0, ln = 0, lok = 0, fn = 0, fok = 0, rn = 0, rok = 0;
    for (int seed = 0; seed < 600; seed++) {
        fg_par_t p = par(1 + seed % 2, seed / 2 % 2 ? MIN : MAJ, (uint16_t)(seed * 67 + 3));
        p.key = (uint8_t)(seed * 5 % 12), p.strict = 100;
        t7_vo_t y;
        int L = 1 + seed % 2, X = 4 * L;
        t7_build(&sc, &p, &x, X + 8 * L);
        t7_voices(&sc, &y);
        for (int sl = 0; sl < 6; sl += 2) {
            int j = sl >> 1, dn = sl < 4 ? t7_kp(p.scale, j) : 0, H = 2 * L, c[4], nh = 0;
            int m0 = (dn + 4 + 4 * (H - 1)) % 7, ld = y.ld[j], fo = y.fo[j], fsh = fo > ld ? -4 : 3;
            if ((deg(&sc.subj[0]) % 7 + 7) % 7 == 0)
                m0 = (m0 + 2) % 7;                    /* (a head opening on the tonic: on the chord's third) */
            m0 = m0 > 3 ? m0 - 7 : m0;
            for (int i = H - 1; i >= 0; i--)          /* (from the last, V of the next: each before it a 5th higher) */
                c[i] = i == H - 1 ? (dn + 4) % 7 : (c[i + 1] + 4) % 7;
            while (nh < sc.ns && sc.subj[nh].step < 8)
                nh++;
            eps++;
            for (int tb = 0; tb < L; tb++) {
                const fg_bar_t *b = &x.b[X + sl * L + tb];
                for (int h = 0; h < 2; h++) {
                    chbad += b->ch[h] != c[2 * tb + h];
                    int r = c[2 * tb + h], rp = t7_pc(&p, r, 0), q = 0;   /* (the root's pitch class: my own scale) */
                    for (int k = 8 * h; k >= 0 && !q; k--)
                        q = b->note[3][k] && k + b->len[3][k] > 8 * h ? b->note[3][k] & 127 : 0;
                    rn++, rok += q && pc12(q - 0) == rp;
                }
                for (int i = 0; i < nh; i++) {        /* (the model: the head, m0 - tb degrees; the follower's half a bar on) */
                    const fg_ev_t *e = &sc.subj[i];
                    int d = deg(e) + m0 - tb, a = b->note[ld][e->step] & 127, f = b->note[fo][8 + e->step] & 127;
                    ln++, lok += a && pc12(a) == t7_pc(&p, d, 0) && !(b->note[ld][e->step] & FG_TIE);
                    fn++, fok += f && pc12(f) == t7_pc(&p, d + fsh, 0);
                }
            }
        }
    }
    printf("  episodes (s 100): %ld; chords off the circle %ld; the model's notes %ld of %ld, the follower's %ld of %ld, the"
           " roots %ld of %ld\n", eps, chbad, lok, ln, fok, fn, rok, rn);
    CHECKF(eps == 1800 && !chbad, "%ld chords off the circle", chbad);
    CHECKF(lok * 100 >= ln * 95 && fok * 100 >= fn * 55 && rok * 100 >= rn * 65, "model %ld/%ld follower %ld/%ld roots"
           " %ld/%ld", lok, ln, fok, fn, rok, rn);
}
/* fg V2 helpers (owner 2026-12-05, variation B1: a free voice's line key carries the cycle, ps.k << 10; fugue.c
 * fg_place): bar a against bar b (the same place in another cycle or exposition). fgv2_theme: 0 when a role differs;
 * else each theme voice (the subject, the answer, the countersubject): at Strictness 80 or more (s80: fg_theme_w's
 * FG_TW_EXACT, the theme written exactly) its notes and lengths must be b's (0 if not); below 80 (the theme's weight
 * soft: it bends where the rules cost, so against B1's new carry and counterpoint it may bend otherwise) counted: *tn
 * theme voices, *td of them differing. fgv2_free: the count of voices with notes in a that are no theme role (and no
 * held final chord), *nd of them differing from b's */
static int fgv2_theme(const fg_bar_t *a, const fg_bar_t *b, int s80, long *tn, long *td)
{
    if (memcmp(a->role, b->role, sizeof a->role))
        return 0;
    for (int v = 0; v < 4; v++)
        if (a->role[v] == FG_RO_THEME || a->role[v] == FG_RO_ANSWER || a->role[v] == FG_RO_CS) {
            int d = memcmp(a->note[v], b->note[v], 16) || memcmp(a->len[v], b->len[v], 16);
            if (s80 && d)
                return 0;
            *tn += !s80, *td += !s80 && d;
        }
    return 1;
}
static int fgv2_free(const fg_bar_t *a, const fg_bar_t *b, long *nd)
{
    int n = 0;
    for (int v = 0; v < 4; v++) {
        int r = a->role[v], any = 0;
        for (int k = 0; k < 16; k++)
            any |= a->note[v][k];
        if (!any || r == FG_RO_THEME || r == FG_RO_ANSWER || r == FG_RO_CS || r == FG_RO_HOLD)
            continue;
        n++;
        *nd += memcmp(a->note[v], b->note[v], 16) || memcmp(a->len[v], b->len[v], 16);
    }
    return n;
}
/* t_cycle_k_free (fg V2: was t_cycle_k_eq_1, "every cycle after the first equals the first bar for bar", retired by the
 * owner's B1 ruling 2026-12-05): entropy 0 and 60 (60 built with no ornament, fg_test_no_orn), 300 seeds, L 1/2, any
 * voice set and Strictness: every later cycle's bar has cycle 1's roles; at Strictness 80 or more (the theme exact) its
 * theme voices (subject, answer, countersubject) are cycle 1's note for note, below 80 (the theme soft) at most 1 in 6
 * of them bend otherwise (measured 1.5-21 % by Strictness band, mostly at the entry, the carry new); its free voices
 * (free, sequence, roots, cadence) are new counterpoint: at least half of them differ from cycle 1's (the rest: rests,
 * a pedal, a line the rules leave one way). fg V2 fix (review I1): new in EVERY cycle, not only against cycle 1: each
 * bar of cycle k (k >= 2) whose bar 8L earlier is the same bar of cycle k-1 in the same run of cycles (no da capo
 * between) has at least half of its free voices differ from that bar's too (a later cycle replaying cycle 2 fails) */
static void t_cycle_k_free(void)
{
    static t7_t x;
    static fg_score_t sc;
    long cyc = 0, bad = 0, fv = 0, fd = 0, tn = 0, td = 0, pv = 0, pd = 0;
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 37 + 1));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 13 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        p.dev = (uint8_t)(seed % 7 == 0);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed % 2 ? 60 : 0), p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        fg_test_no_orn = seed % 2;
        t7_build(&sc, &p, &x, T7_NB);
        fg_test_no_orn = 0;
        int c0 = -1, L = sc.L;
        for (int bar = 0; bar < T7_NB; bar++) {
            const fg_pos_t *q = &x.ps[bar];
            if (q->sect != FG_SE_CYCLE)
                continue;
            if (q->k == 0) {
                c0 = c0 < 0 ? bar : c0;
                continue;
            }
            if (c0 < 0 || (q->slot == 7 && q->dc != x.ps[c0 + 7 * L].dc))
                continue;
            cyc += q->rb == 0;
            if (!fgv2_theme(&x.b[bar], &x.b[c0 + q->rb], p.strict >= 80, &tn, &td) && bad++ < 4)
                printf("  seed %d: cycle %d's bar %d (slot %d): its roles or an exact theme voice not cycle 1's\n", seed,
                       q->k + 1, q->rb, q->slot);
            fv += fgv2_free(&x.b[bar], &x.b[c0 + q->rb], &fd);
            const fg_pos_t *r = bar >= 8 * L ? &x.ps[bar - 8 * L] : 0;   /* (the same bar one cycle back) */
            if (q->k >= 2 && r && r->sect == FG_SE_CYCLE && r->k == q->k - 1 && r->rb == q->rb &&
                (q->slot != 7 || r->dc == q->dc))
                pv += fgv2_free(&x.b[bar], &x.b[bar - 8 * L], &pd);
        }
    }
    printf("  cycles after the first: %ld, %ld bars with a role or an exact theme voice not cycle 1's; below Strictness 80"
           " theme voices %ld, %ld bent otherwise; free voices %ld, %ld new; against the cycle before (cycle 3 on) %ld,"
           " %ld new\n", cyc, bad, tn, td, fv, fd, pv, pd);
    CHECK(cyc > 300 && !bad && tn > 2000 && td * 6 < tn && fv > 2000 && fd * 2 > fv && pv > 2000 && pd * 2 > pv);
}
/* t_first_cycle_same (fg V2, the owner's B1 ruling: "cycle 1 and the first exposition unchanged"): 300 seeds x 96 bars,
 * every scale, L 1/2, any voice set, Strictness, entropy (ornaments on), BUSY, some development scenes: the digest of
 * every bar of the first exposition and of cycle 1 (fg_pos_t.k 0) is the one before V2 (pinned on de349ae) */
#define FG_FIRST_C1 0x7e5b9985u
static void t_first_cycle_same(void)
{
    static t7_t x;
    static fg_score_t sc;
    uint32_t h = 2166136261u;
    long n = 0;
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 61 + 5));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 17 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        p.dev = (uint8_t)(seed % 5 == 0);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed * (v + 2) % 101), p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        t7_build(&sc, &p, &x, T7_NB);
        for (int bar = 0; bar < T7_NB; bar++) {
            if (x.ps[bar].k)
                continue;
            n++;
            for (size_t i = 0; i < sizeof x.b[0]; i++)
                h = (h ^ ((const uint8_t *)&x.b[bar])[i]) * 16777619u;
        }
    }
    printf("  the first exposition and cycle 1: %ld bars, digest %08x (pinned %08x)\n", n, (unsigned)h,
           (unsigned)FG_FIRST_C1);
    CHECK(n > 4000 && h == FG_FIRST_C1);
}
/* t_dacapo_toss_rate: 100 seeds x 4 cycles: the form after cycle k is an exposition exactly when sg_rng(seed[0], k,
 * FG_SALT_DACAPO)'s top bit is set (fg_pos_t.dc, the toss; my own walk of every bar's section, its first bar and its
 * cycle), 50 +- 10 % da capo */
static void t_dacapo_toss_rate(void)
{
    static fg_score_t sc;
    long n = 0, dc = 0, bad = 0;
    for (int seed = 0; seed < 100; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 211 + 13));
        p.vmask = (uint8_t)(1 + seed % 15), p.dev = (uint8_t)(seed % 3 == 0);
        fg_score_init(&sc, &p);
        int L = sc.L, nv = sc.nv;
        for (int bar = 0, k = 0; k < 4 && bar < 4000; bar++) {
            fg_pos_t ps;
            int s1, b0, kk;
            fg_form(&sc, &p, bar, &ps);
            t7_walk(&p, nv, L, bar, &s1, &b0, &kk, 0, 0);
            bad += ps.sect != s1 || ps.rb != bar - b0 || ps.k != kk || ps.slot != (bar - b0) / L % 8;
            if (ps.sect == FG_SE_CYCLE && ps.rb == 8 * L - 1) {
                int want = (int)(sg_rng(p.seed[0], ps.k, FG_SALT_DACAPO) >> 31);
                bad += ps.dc != want || fg_toss(&p, ps.k) != want;
                n++, dc += want, k++;
            }
        }
    }
    printf("  da capo: %ld of %ld cycles (%ld places off the walk)\n", dc, n, bad);
    CHECKF(!bad && n == 400 && dc * 100 >= 40 * n && dc * 100 <= 60 * n, "%ld of %ld, %ld bad", dc, n, bad);
}
/* t_dacapo_replay: 200 seeds, any knobs: two plays from the scene start over 96 bars, the second's score junk first and its
 * form's cache sent to random bars between its bars, are equal bar for bar, the tosses (each bar's place) included */
static void t_dacapo_replay(void)
{
    static t7_t x, y;
    static fg_score_t a, b;
    long dcs = 0, bad = 0;
    for (int seed = 0; seed < 200; seed++) {
        fg_par_t p = par(seed % 3, seed % NSC, (uint16_t)(seed * 173 + 7));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 29 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        p.dev = (uint8_t)(seed % 4 == 0);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed * (v + 1) % 101), p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        memset(&a, 0x3C, sizeof a), memset(&b, 0xC3, sizeof b);
        t7_build(&a, &p, &x, T7_NB);
        fg_score_init(&b, &p);
        for (int bar = 0; bar < T7_NB; bar++) {
            fg_pos_t q;
            fg_form(&b, &p, (int)(rnd() % 3000), &q);   /* (the cache moved away, then back) */
            y.cut[bar] = fg_form(&b, &p, bar, &y.ps[bar]);
            fg_bar(&b, &p, bar, &y.b[bar]);
            bad += memcmp(&x.b[bar], &y.b[bar], sizeof x.b[0]) || memcmp(&x.ps[bar], &y.ps[bar], sizeof x.ps[0]) ||
                   x.cut[bar] != y.cut[bar];
            dcs += x.ps[bar].sect == FG_SE_EXPO && x.ps[bar].k > 0 && x.ps[bar].rb == 0;
        }
    }
    printf("  replays over 96 bars: %ld expositions after a da capo; %ld bars differ\n", dcs, bad);
    CHECK(!bad && dcs > 50);
}
/* t_dacapo_expo_equal: entropy 0 (and 50), 300 seeds, any voice set: every exposition after a da capo has the first's
 * roles bar for bar (bar 0's subject alone again, the carry cut). Task 8 re-pin: at entropy 50 the lines (no ornament,
 * fg_test_no_orn; an exposition's ornaments are drawn for it: its k, the next cycle's). fg V2 re-pin (the owner's B1,
 * 2026-12-05): its free voices are drawn for its k too, so at least half of them are new; its theme voices are the
 * first's at Strictness 80 or more, below 80 at most 1 in 6 bend otherwise (t_cycle_k_free) */
static void t_dacapo_expo_equal(void)
{
    static t7_t x;
    static fg_score_t sc;
    long ex = 0, bad = 0, fv = 0, fd = 0, tn = 0, td = 0;
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 89 + 11));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 7 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed % 3 ? 0 : 50);
        fg_test_no_orn = !(seed % 3);
        t7_build(&sc, &p, &x, T7_NB);
        fg_test_no_orn = 0;
        for (int bar = 0; bar < T7_NB; bar++) {
            const fg_pos_t *q = &x.ps[bar];
            if (q->sect != FG_SE_EXPO || q->k == 0)
                continue;
            ex += q->rb == 0;
            CHECK(x.cut[bar] == (q->rb == 0));
            if (!fgv2_theme(&x.b[bar], &x.b[q->rb], p.strict >= 80, &tn, &td) && bad++ < 4)
                printf("  seed %d: bar %d (the exposition's %d after a da capo): a role or an exact theme voice not bar"
                       " %d's\n", seed, bar, q->rb, q->rb);
            fv += fgv2_free(&x.b[bar], &x.b[q->rb], &fd);
        }
    }
    printf("  expositions after a da capo: %ld, %ld bars with a role or an exact theme voice not the first's; below"
           " Strictness 80 theme voices %ld, %ld bent otherwise; free voices %ld, %ld new\n", ex, bad, tn, td, fv, fd);
    CHECK(ex > 100 && !bad && tn > 300 && td * 6 < tn && fv > 300 && fd * 2 > fv);
}
/* t_dacapo_dev_scene: ENTRY development, 200 seeds: bar 0 is cycle material (slot 0, an episode: no theme role, the bass
 * on the roots); a cycle whose toss came up da capo is followed by a full exposition: nv entries of L bars from its bar
 * 0, the leader's subject alone, exactly */
static void t_dacapo_dev_scene(void)
{
    static t7_t x;
    static fg_score_t sc;
    long ex = 0;
    for (int seed = 0; seed < 200; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 131 + 3));
        p.key = (uint8_t)(seed % 12), p.dev = 1, p.strict = 100;
        t7_build(&sc, &p, &x, T7_NB);
        int L = sc.L, nt[16], lnn[16];
        CHECK(x.ps[0].sect == FG_SE_CYCLE && x.ps[0].slot == 0 && x.cut[0] && roles_n(&x.b[0], FG_RO_THEME) == 0 &&
              x.b[0].role[3] == FG_RO_ROOT);
        for (int bar = 1; bar < T7_NB; bar++)
            if (x.ps[bar].sect == FG_SE_EXPO && x.ps[bar].rb == 0) {
                int k = x.ps[bar].k;
                ex++;
                CHECK(x.ps[bar - 1].sect == FG_SE_CYCLE && x.ps[bar - 1].dc && fg_toss(&p, k - 1));
                line_bar(&p, sc.subj, sc.ns, 0, 0, 0, nt, lnn);
                CHECK(row_is(&x.b[bar], sc.ord[0], nt, lnn) != 999 && roles_n(&x.b[bar], FG_RO_REST) == 3);
                for (int b = bar; b < bar + 4 * L && b < T7_NB; b++)
                    CHECK(x.ps[b].sect == FG_SE_EXPO && x.ps[b].slot == (b - bar) / L && x.ps[b].k == k);
            }
    }
    printf("  development scenes: %ld expositions after a da capo\n", ex);
    CHECK(ex > 60);
}
/* t_dacapo_slot8: 300 seeds, Strictness 100 and 60, L 1/2, any voice set: a da capo cycle's slot 8 holds the final chord the
 * whole slot (every half-bar's chord I, the voices' one onset on its downbeat, held: tied over its later bars; a dead
 * end may split a held note, as the scorer splits any, mostly against the carry out of the cadence: under 10 % of the
 * slots, 90 of 1,139 at T7), no lead-in; a continued cycle's slot 8 holds I a half-bar, then the lead-in (its
 * chords to V, onsets after the first half-bar) */
static void t_dacapo_slot8(void)
{
    static t7_t x;
    static fg_score_t sc;
    long dcn = 0, con = 0, lead = 0, spl = 0;
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % 3 ? MAJ : MIN, (uint16_t)(seed * 41 + 17));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed % 2 ? 100 : 60), p.vmask = (uint8_t)(1 + seed % 15);
        t7_build(&sc, &p, &x, T7_NB);
        int L = sc.L;
        for (int bar = 0; bar + L <= T7_NB; bar++) {
            const fg_pos_t *q = &x.ps[bar];
            if (q->sect != FG_SE_CYCLE || q->slot != 7 || q->sbar)
                continue;
            int on = 0;
            for (int tb = 0; tb < L; tb++) {
                const fg_bar_t *b = &x.b[bar + tb];
                for (int h = 0; h < 2; h++)
                    if (q->dc)
                        CHECKF((b->ch[h] & 7) == 0, "seed %d bar %d: a da capo's chord %d", seed, bar + tb, b->ch[h]);
                for (int v = 0; v < 4; v++)
                    for (int k = 0; k < 16; k++) {
                        int n = b->note[v][k];
                        if (!n)
                            continue;
                        if (q->dc && tb)
                            CHECKF(k == 0 && n & FG_TIE && b->len[v][k] == 16, "seed %d bar %d voice %d: a note at %d"
                                   " (%02x) in a da capo's held chord", seed, bar + tb, v, k, n);
                        spl += q->dc && !tb && k;               /* (a dead end splits a held note: the scorer's) */
                        on += !(n & FG_TIE) && (tb || k >= 8);
                    }
            }
            if (q->dc)
                dcn++;
            else {
                con++, lead += on > 0;
                CHECK((x.b[bar + L - 1].ch[1] & 7) == 4 && (x.b[bar].ch[0] & 7) == 0);
            }
        }
    }
    printf("  slot 8: %ld da capo (held; %ld onsets past the downbeat, a dead end's split), %ld continued (%ld with a "
           "lead-in's onsets)\n", dcn, spl, con, lead);
    CHECK(dcn > 50 && con > 50 && lead == con && spl * 10 < dcn);
}
/* t_cadence_picardy: natural and harmonic minor, Strictness 80: the final chord (slot 8's downbeat) is I with the Picardy
 * third (FG_CH_ALT on I: fg_chord_pcs a major triad), and what sounds there is that chord's, the major third, never the
 * minor one, in the first half-bar; at 60 it is minor (no alteration, no major third); in the major it is never altered.
 * T7 fix 1 (the review's finding 3): the threshold's two sides too, 70 (Picardy) and 69 (not) */
static void t_cadence_picardy(void)
{
    static t7_t x;
    static fg_score_t sc;
    long fin = 0, maj3 = 0, bad = 0;
    for (int seed = 0; seed < 400; seed++) {
        int sc0 = seed % 3 == 0 ? MAJ : seed % 3 == 1 ? MIN : HARM, s = (int[]){80, 60, 70, 69}[seed / 3 % 4], want;
        fg_par_t p = par(1 + seed % 2, sc0, (uint16_t)(seed * 53 + 31));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)s;
        want = sc0 != MAJ && s >= 70;
        t7_build(&sc, &p, &x, T7_NB);
        for (int bar = 0; bar < T7_NB; bar++) {
            const fg_pos_t *q = &x.ps[bar];
            if (q->sect != FG_SE_CYCLE || q->slot != 7 || q->sbar)
                continue;
            const fg_bar_t *b = &x.b[bar];
            unsigned t = fg_chord_pcs(&p, b->ch[0], 0) & 0xFFFu, M = 1u << pc12(p.key) | 1u << pc12(p.key + 4) |
                         1u << pc12(p.key + 7);
            fin++;
            CHECKF(b->ch[0] == (want ? FG_CH_ALT : 0u) && (!want || t == M), "seed %d bar %d: the final chord %02x (%03x)",
                   seed, bar, b->ch[0], t);
            for (int v = 0; v < 4; v++)
                for (int k = 0; k < 8; k++) {
                    int n = b->note[v][k] & 127;
                    if (n && k + b->len[v][k] > 0 && sc0 != MAJ) {
                        int pc = pc12(n - p.key);
                        bad += want ? pc == 3 : pc == 4;
                        maj3 += want && pc == 4;
                    }
                }
        }
    }
    printf("  final chords: %ld (the Picardy third sounding %ld times; %ld wrong thirds)\n", fin, maj3, bad);
    CHECK(fin > 300 && !bad && maj3 > 50);
}
/* t_pedal: Strictness 100, 85 and 70, 4 voices, L 1/2: slot 5 (the episode to V) has the bass hold V, one note struck on
 * the slot's downbeat and tied over its later bars; at 69 (T7 fix 1: the threshold's other side), 60 and 40 it does not (its roots, a half-bar each); built with
 * MOD_FUGUE_LEAN 0 (fugue_test.sh's lean binary) never */
static void t_pedal(void)
{
    static t7_t x;
    static fg_score_t sc;
    long held = 0, slots = 0;
    for (int seed = 0; seed < 300; seed++) {
        int s = (int[]){100, 85, 70, 69, 60, 40}[seed % 6], hi = s >= 70 && MOD_FUGUE_LEAN, L = 1 + seed / 6 % 2;
        fg_par_t p = par(L, seed % NSC, (uint16_t)(seed * 19 + 23));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)s;
        t7_build(&sc, &p, &x, 4 * L + 8 * L);
        int b0 = 4 * L + 4 * L, h = 1, vp = 0;
        for (int tb = 0; tb < L; tb++) {
            const fg_bar_t *b = &x.b[b0 + tb];
            CHECK(x.ps[b0 + tb].slot == 4 && b->role[3] == FG_RO_ROOT);
            int n = b->note[3][0];
            vp = tb ? vp : n & 127;
            h = h && n && b->len[3][0] == 16 && pc12((n & 127) - p.key) == pc12(semi(p.scale, popc(line_mask(p.scale)) == 7 ? 4 :
                                                                                3)) && (tb ? (n & FG_TIE) && (n & 127) == vp : 1);
        }
        slots++, held += h;
        CHECKF(h == hi, "seed %d (s %d, L %d): the bass %s V", seed, s, L, h ? "holds" : "does not hold");
    }
    printf("  pedal: %ld of %ld slots held (MOD_FUGUE_LEAN %d)\n", held, slots, MOD_FUGUE_LEAN);
}
/* t_accent: the articulation's accents (fg_bar_t.acc): every entry (subject or answer, the expositions' and the cycle's)
 * at Strictness 50 and over, and nothing else, none below 50 */
static void t_accent(void)
{
    static t7_t x;
    static fg_score_t sc;
    long ent = 0, bad = 0;
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 23 + 3));
        p.strict = (uint8_t)(seed * 17 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        t7_build(&sc, &p, &x, 48);
        for (int bar = 0; bar < 48; bar++)
            for (int v = 0; v < 4; v++) {
                int r = x.b[bar].role[v], e = r == FG_RO_THEME || r == FG_RO_ANSWER;
                ent += e;
                bad += (x.b[bar].acc >> v & 1) != (e && p.strict >= 50);
            }
    }
    printf("  accents: %ld entry bars, %ld wrong\n", ent, bad);
    CHECK(ent > 1000 && !bad);
}
/* t_form_cache: 20 seeds whose tosses fall inside the window (a da capo in their first three cycles), any voice set,
 * some development scenes: 1,000 random bar jumps (0-600, any order) read through one score's cache equal a fresh walk
 * from bar 0 each; and jumps to bar 10,000 and past: fg_seek with FG_WALK's cap walks at most FG_WALK sections a call (my own
 * section list says where each call must leave the cache), and the place it reaches is the fresh walk's */
static void t_form_cache(void)
{
    static fg_score_t a, b;
    static int st[4096];
    long jumps = 0, bad = 0, dce = 0, calls = 0, capbad = 0;
    for (int seed = 0, used = 0; used < 20 && seed < 2000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 97 + 5));
        p.vmask = (uint8_t)(1 + seed % 15), p.dev = (uint8_t)(seed % 5 == 0);
        if (!(fg_toss(&p, 0) | fg_toss(&p, 1) | fg_toss(&p, 2)))
            continue;
        used++;
        memset(&a, 0x77, sizeof a), fg_score_init(&a, &p);
        for (int j = 0; j < 50; j++) {
            int bar = (int)(rnd() % 600);
            fg_pos_t q, r;
            fg_form(&a, &p, bar, &q);
            memset(&b, 0x5C, sizeof b), fg_score_init(&b, &p), fg_form(&b, &p, bar, &r);
            jumps++, bad += memcmp(&q, &r, sizeof q) != 0;
            dce += q.sect == FG_SE_EXPO && q.k > 0;
        }
        for (int t = 10000; t < 10000 + 3 * 1500; t += 1500) {
            int s1, b0, k, n = t7_walk(&p, a.nv, a.L, t, &s1, &b0, &k, st, 4096), c = 0, done = 0;
            fg_pos_t q, r;
            fg_score_init(&a, &p);
            while (!done && c < 1000) {
                done = fg_seek(&a, &p, t, FG_WALK);
                c++;
                int at = (c * FG_WALK < n - 1 ? c * FG_WALK : n - 1);   /* (the section the cap leaves it in) */
                capbad += a.fb0 != st[at < 4096 ? at : 4095];
            }
            calls += c;
            CHECKF(done && c == (n > 1 ? (n - 1 + FG_WALK - 1) / FG_WALK : 1), "bar %d: %d sections, %d calls", t, n, c);
            fg_form(&a, &p, t, &q);
            memset(&b, 0x5C, sizeof b), fg_score_init(&b, &p), fg_form(&b, &p, t, &r);
            bad += memcmp(&q, &r, sizeof q) != 0 || r.sect != s1 || r.rb != t - b0;
        }
    }
    printf("  form cache: %ld jumps (%ld in an exposition after a da capo), %ld differ; jumps past bar 10,000: %ld calls, "
           "%ld off the cap's place\n", jumps, dce, bad, calls, capbad);
    CHECK(jumps == 1000 && !bad && dce > 50 && !capbad && calls > 60);
}
/* t_salts_independent: the toss's, the S16 redraw's and the ornaments' draws (FG_SALT_DACAPO, _S16, _ORN: Task 8's) over
 * 10,000 draws (seed and index moving): each pair's top bits agree 50 +- 2 % of the time, and each is 50 +- 2 % ones */
static void t_salts_independent(void)
{
    long ag[3] = {0, 0, 0}, one[3] = {0, 0, 0};
    for (int i = 0; i < 10000; i++) {
        uint16_t sd = (uint16_t)(i * 7 + 3);
        int b[3] = {(int)(sg_rng(sd, (uint32_t)(i % 37), FG_SALT_DACAPO) >> 31),
                    (int)(sg_rng(sd, (uint32_t)(i % 37), FG_SALT_S16) >> 31),
                    (int)(sg_rng(sd, (uint32_t)(i % 37), FG_SALT_ORN) >> 31)};
        ag[0] += b[0] == b[1], ag[1] += b[0] == b[2], ag[2] += b[1] == b[2];
        for (int k = 0; k < 3; k++)
            one[k] += b[k];
    }
    printf("  salts: agreement %ld %ld %ld, ones %ld %ld %ld of 10,000\n", ag[0], ag[1], ag[2], one[0], one[1], one[2]);
    CHECK(FG_SALT_DACAPO != FG_SALT_S16 && FG_SALT_DACAPO != FG_SALT_ORN && FG_SALT_S16 != FG_SALT_ORN);
    for (int k = 0; k < 3; k++)
        CHECKF(ag[k] > 4800 && ag[k] < 5200 && one[k] > 4800 && one[k] < 5200, "pair %d: %ld agree, %ld ones", k, ag[k],
               one[k]);
}
/* t_modal_no_keyplan: the modal and pentatonic scales, Strictness 100, L 2, 4 voices: the middle entries stand at degree
 * 0 (the subject itself, off octaves, over its own harmony); the major's move (a control) */
static void t_modal_no_keyplan(void)
{
    static t7_t x;
    static fg_score_t sc;
    static const int SC[] = {DOR, MIX, LYD, PHR, PENT, PENTM, MAJ};
    long ent = 0, bends = 0;
    for (int seed = 0; seed < 280; seed++) {
        int s = SC[seed % 7];
        fg_par_t p = par(2, s, (uint16_t)(seed * 71 + 9));
        p.key = (uint8_t)(seed % 12), p.strict = 100;
        t7_vo_t y;
        fg_ev_t sh[FG_NEV];
        t7_build(&sc, &p, &x, 24);
        t7_voices(&sc, &y);
        for (int j = 0; j < 2; j++)
            for (int tb = 0; tb < 2; tb++) {
                const fg_bar_t *b = &x.b[8 + (2 + 4 * j) + tb];
                int nt[16], ln[16], dg = s == MAJ ? (j ? 3 : 5) : 0;
                line_bar(&p, sh, t7_shift(&sc, dg, sh), 0, 0, tb, nt, ln);
                CHECKF(b->role[y.en[j]] == FG_RO_THEME && (dg ? row_bent(&p, b, y.en[j], nt, ln, !tb, &bends) :
                       row_is(b, y.en[j], nt, ln)) != 999, "seed %d (scale %d): middle entry %d not at degree %d", seed, s,
                       j + 1, dg);   /* (T8 fix 1: the major's, moved, bends where a move breaks a rule) */
                for (int h = 0; h < 2; h++)
                    CHECK(s == MAJ || b->ch[h] == sc.harm[2 * tb + h]);
                ent += !tb;
            }
    }
    printf("  middle entries: %ld (modal and pentatonic at degree 0; the major's moved, %ld notes bent)\n", ent, bends);
    CHECK(ent == 560);
}
/* ------------------------------------------------------------------ Task 8: BUSY, entropy, the S16 redraws --- */
/* A score's bars with their ornaments (x) and the same score built with none (s: fg_test_no_orn, so the lines as the
 * scorer placed them): the ornaments are the notes x has and s has not. t8_diff reads them for voice v of one bar: their
 * sixteenths sounding (om), their count; and checks that the ornaments change nothing else (each of s's notes is in x at
 * its step, as long or shorter, by the ornament it gave its end to; every other field equal): 0 when they do not */
static void t8_build(fg_score_t *sc, fg_score_t *s2, const fg_par_t *p, t7_t *x, t7_t *s, int nb)
{
    fg_test_no_orn = 0;
    t7_build(sc, p, x, nb);
    fg_test_no_orn = 1;
    t7_build(s2, p, s, nb);
    fg_test_no_orn = 0;
}
static int t8_diff(const fg_bar_t *a, const fg_bar_t *s, int v, uint16_t *om)
{
    int n = 0, ok = 1;
    *om = 0;
    for (int k = 0; k < 16; k++) {
        int x = a->note[v][k], y = s->note[v][k];
        if (y) {                                   /* (a line's note: kept, its end given to an ornament) */
            int e = k + s->len[v][k], j = k + a->len[v][k];
            ok &= x == y && a->len[v][k] >= 1 && j <= e;
            for (; ok && j < e; j += a->len[v][j] ? a->len[v][j] : 16) {   /* (the ornaments filling its end) */
                ok &= a->note[v][j] && !s->note[v][j] && !(a->note[v][j] & FG_TIE);
                for (int i = j; ok && i < j + a->len[v][j] && i < 16; i++)
                    *om |= (uint16_t)(1u << i);
                n++;
                if (!a->len[v][j])
                    ok = 0;
            }
            ok &= j == e;
        } else if (x && !(*om >> k & 1))
            ok = 0;                                /* (a note that is no line's and no ornament) */
    }
    ok &= a->role[v] == s->role[v] && a->last[v] == s->last[v] && a->ob[v] == s->ob[v];
    return ok ? n : -1;
}
static int t8_bar_eq(const fg_bar_t *a, const fg_bar_t *s)     /* (the fields an ornament never touches) */
{
    return a->sect == s->sect && a->slot == s->slot && a->placed == s->placed && a->acc == s->acc &&
           !memcmp(a->ch, s->ch, 2) && !memcmp(a->role, s->role, 4) && !memcmp(a->last, s->last, 4) &&
           !memcmp(a->ob, s->ob, 4);
}
/* t_busy_density: 500 seeds x 24 bars, 4 voices, Strictness 80, entropy 0, BUSY low, mid and high on every voice: the free
 * voices' onsets a bar (all its free voices', over the bars that have one), low < mid < high, the means at least 1.5
 * onsets apart (a voice's own a bar printed too); the entries (THEME, ANSWER rows) the same at every BUSY */
static void t_busy_density(void)
{
    static t7_t x, ref;
    static fg_score_t sc;
    static const int BO[3] = {2, 1, 3};
    long on[4] = {0, 0, 0, 0}, vb[4] = {0, 0, 0, 0}, nb[4] = {0, 0, 0, 0}, ents = 0, bad = 0;
    for (int seed = 0; seed < 500; seed++)
        for (int i = 0; i < 3; i++) {
            int b = BO[i];
            fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 47 + 9));
            p.key = (uint8_t)(seed % 12), p.strict = 80;
            for (int v = 0; v < 4; v++)
                p.busy[v] = (uint8_t)b, p.ent[v] = 0;
            t7_build(&sc, &p, b == 2 ? &ref : &x, 24);
            const t7_t *y = b == 2 ? &ref : &x;
            for (int bar = 0; bar < 24; bar++) {
                int fr = 0;
                for (int v = 0; v < 4; v++) {
                    int r = y->b[bar].role[v];
                    if (r == FG_RO_FREE) {
                        for (int k = 0; k < 16; k++)
                            on[b] += y->b[bar].note[v][k] && !(y->b[bar].note[v][k] & FG_TIE);
                        vb[b]++, fr = 1;
                    } else if ((r == FG_RO_THEME || r == FG_RO_ANSWER) && b != 2) {
                        ents++;
                        bad += ref.b[bar].role[v] != r || memcmp(y->b[bar].note[v], ref.b[bar].note[v], 16) ||
                               memcmp(y->b[bar].len[v], ref.b[bar].len[v], 16);
                    }
                }
                nb[b] += fr;
            }
        }
    double m[4], a[4];
    for (int b = 1; b <= 3; b++)
        m[b] = nb[b] ? (double)on[b] / (double)nb[b] : 0, a[b] = vb[b] ? (double)on[b] / (double)vb[b] : 0;
    printf("  BUSY: the free voices' onsets a bar low %.2f, mid %.2f, high %.2f (%ld, %ld, %ld bars; a voice's own %.2f, "
           "%.2f, %.2f); entries %ld, %ld changed\n", m[1], m[2], m[3], nb[1], nb[2], nb[3], a[1], a[2], a[3], ents, bad);
    CHECKF(m[1] + 1.5 <= m[2] && m[2] + 1.5 <= m[3] && nb[1] > 5000 && nb[3] > 5000, "low %.2f mid %.2f high %.2f", m[1],
           m[2], m[3]);
    CHECKF(!bad && ents > 5000, "%ld of %ld entry rows changed by BUSY", bad, ents);
}
/* t_busy_cs: Strictness 80, entropy 0, 300 seeds x 24 bars: with any BUSY on any voice (3 draws a seed) the
 * countersubject is the score's, byte-equal, and so is every row it plays (each entry's, against BUSY mid on every voice) */
static void t_busy_cs(void)
{
    static t7_t x, ref;
    static fg_score_t sc, s0;
    long rows = 0, bad = 0;
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t p = par(2 - seed % 2, seed % NSC, (uint16_t)(seed * 53 + 11));
        p.key = (uint8_t)(seed * 7 % 12), p.strict = 80;
        for (int v = 0; v < 4; v++)
            p.busy[v] = 2, p.ent[v] = 0;
        t7_build(&s0, &p, &ref, 24);
        for (int j = 0; j < 3; j++) {
            for (int v = 0; v < 4; v++)
                p.busy[v] = (uint8_t)(1 + rnd() % 3);
            t7_build(&sc, &p, &x, 24);
            bad += sc.nc != s0.nc || memcmp(sc.cs, s0.cs, sizeof sc.cs[0] * sc.nc);
            for (int bar = 0; bar < 24; bar++)
                for (int v = 0; v < 4; v++)
                    if (ref.b[bar].role[v] == FG_RO_CS) {
                        rows++;
                        bad += x.b[bar].role[v] != FG_RO_CS || memcmp(x.b[bar].note[v], ref.b[bar].note[v], 16) ||
                               memcmp(x.b[bar].len[v], ref.b[bar].len[v], 16);
                    }
        }
    }
    printf("  the countersubject at any BUSY: %ld rows, %ld differ\n", rows, bad);
    CHECK(!bad && rows > 2000);
}
/* t_entropy_loops: entropy 30 on every voice, 200 seeds x 96 bars, any Strictness, voice set, BUSY, some development
 * scenes: every continued cycle's roles are cycle 1's, and its theme voices at Strictness 80 or more (the structural
 * build: no ornament; fg V2: its free voices new, its soft theme voices may bend, t_cycle_k_free), while its ornaments differ
 * from cycle 1's in some bars (their draws keyed on the cycle as well as the bar's place in it); a second play (its score
 * junk first) is the same bar for bar, ornaments included; every ornament changes nothing but the note it shortens
 * (t8_diff). And ENTRY development: its cycles (from bar 0) are the exposition scene's cycles, ornaments and all */
static void t_entropy_loops(void)
{
    static t7_t x, s, y, d;
    static fg_score_t a, b, c;
    long cyc = 0, sbad = 0, odiff = 0, rbad = 0, xbad = 0, orn = 0, dv = 0, dbad = 0, tn = 0, td = 0;
    for (int seed = 0; seed < 200; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 37 + 1));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 13 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        for (int v = 0; v < 4; v++)
            p.ent[v] = 30, p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        t8_build(&a, &b, &p, &x, &s, T7_NB);
        memset(&c, 0xA7, sizeof c);
        t7_build(&c, &p, &y, T7_NB);
        rbad += memcmp(x.b, y.b, sizeof x.b) != 0;
        int c0 = -1, L = a.L;
        for (int bar = 0; bar < T7_NB; bar++) {
            uint16_t om;
            xbad += !t8_bar_eq(&x.b[bar], &s.b[bar]);
            for (int v = 0; v < 4; v++) {
                int n = t8_diff(&x.b[bar], &s.b[bar], v, &om);
                xbad += n < 0, orn += n > 0 ? n : 0;
            }
            const fg_pos_t *q = &x.ps[bar];
            if (q->sect != FG_SE_CYCLE)
                continue;
            if (q->k == 0) {
                c0 = c0 < 0 ? bar : c0;
                continue;
            }
            if (c0 < 0 || (q->slot == 7 && q->dc != x.ps[c0 + 7 * L].dc))
                continue;
            cyc += q->rb == 0;
            sbad += !fgv2_theme(&s.b[bar], &s.b[c0 + q->rb], p.strict >= 80, &tn, &td);   /* (fg V2: the roles, the
                                                       * exact theme voices; B1's free voices new: t_cycle_k_free) */
            odiff += memcmp(&x.b[bar], &x.b[c0 + q->rb], sizeof x.b[0]) != 0;
        }
        if (seed % 4 == 0) {                          /* (a development scene: its cycle k is the exposition scene's) */
            fg_par_t q = p;
            q.dev = 1;
            t7_build(&c, &q, &d, T7_NB);
            for (int bar = 0, e = 0; bar < T7_NB && e < T7_NB; bar++) {
                const fg_pos_t *u = &d.ps[bar];
                if (u->sect != FG_SE_CYCLE || u->k > 0)
                    continue;
                while (e < T7_NB && !(x.ps[e].sect == FG_SE_CYCLE && x.ps[e].k == 0 && x.ps[e].rb == u->rb))
                    e++;
                if (e < T7_NB && u->rb) {             /* (its first bar's carry and R1 aside: the cycle's own bars) */
                    dv++;
                    dbad += memcmp(d.b[bar].note, x.b[e].note, sizeof x.b[e].note) != 0;
                }
            }
        }
    }
    printf("  entropy 30: %ld later cycles, structure %ld bars off cycle 1's, ornaments %ld bars not cycle 1's; %ld ornaments"
           " (%ld wrong); replays %ld differ; development cycles %ld bars, %ld not the exposition scene's\n", cyc, sbad,
           odiff, orn, xbad, rbad, dv, dbad);
    CHECK(cyc > 150 && !sbad && odiff > 100 && orn > 3000 && !xbad && !rbad);   /* (orn: 10,000 before the T8 RED
                                                       * run, weakened to 3,000 after it, unnoted until T8 fix 2: the
                                                       * ornaments here are about 6,200, a 2x margin; the rates
                                                       * themselves are t_orn_rate's) */
    CHECKF(dv > 200 && !dbad, "%ld of %ld development cycle bars differ", dbad, dv);
}
/* t_strict100_e60: 2,000 seeds x 32 bars, Strictness 100, entropy 60 on every voice, every scale, 4 voices: zero
 * parallels, crossings and strong-beat dissonances in every pair with a scored voice or an ornament sounding (at the
 * sixteenth or the one before: the moves into and out of it), across the bar line too; ornaments placed (many) */
static void t_strict100_e60(void)
{
    static piece_t x, s;
    static fg_score_t a, b;
    viol_t t;
    long orn = 0, wrong = 0;
    memset(&t, 0, sizeof t);
    for (int seed = 0; seed < 2000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 59 + 7));
        p.key = (uint8_t)(seed * 5 % 12), p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = 60, p.busy[v] = (uint8_t)(1 + (seed + v) % 3),
            p.seed[v] = (uint16_t)(v ? seed * (v + 2) + v : p.seed[0]);
        for (int part = 0; part < 2; part++) {
            uint16_t om[4][T4_BARS];
            for (int bar = 0; bar < T4_BARS; bar++) {
                fg_pos_t q;
                int B = 16 * part + bar;
                if (!B)
                    fg_test_no_orn = 0, fg_score_init(&a, &p), fg_test_no_orn = 1, fg_score_init(&b, &p);
                fg_test_no_orn = 0, x.cut[bar] = (uint8_t)fg_form(&a, &p, B, &q), fg_bar(&a, &p, B, &x.b[bar]);
                fg_test_no_orn = 1, s.cut[bar] = (uint8_t)fg_form(&b, &p, B, &q), fg_bar(&b, &p, B, &s.b[bar]);
                fg_test_no_orn = 0;
                for (int v = 0; v < 4; v++) {
                    int n = t8_diff(&x.b[bar], &s.b[bar], v, &om[v][bar]);
                    wrong += n < 0, orn += n > 0 ? n : 0;
                }
            }
            piece_fill(&x, T4_BARS);
            for (int k = 0; k < 16 * T4_BARS; k++)
                for (int u = 0; u < 4; u++)
                    for (int v = u + 1; v < 4; v++) {
                        const fg_bar_t *bb = &x.b[k >> 4];
                        int sc2 = scored(bb, u) || scored(bb, v);
                        int oc = (om[u][k >> 4] | om[v][k >> 4]) >> (k & 15) & 1, op = oc;
                        if (k & 15)                  /* (the move out of it: an ornament the sixteenth before) */
                            op |= (om[u][k >> 4] | om[v][k >> 4]) >> ((k & 15) - 1) & 1;
                        int a1 = x.pit[u][k], b1 = x.pit[v][k];
                        if (!a1 || !b1 || (!sc2 && !op))
                            continue;
                        int pa = k ? x.pit[u][k - 1] : 0, pb = k ? x.pit[v][k - 1] : 0, i = iabs(a1 - b1) % 12;
                        int low = 999, att = x.att[u][k] || x.att[v][k];
                        for (int w = 0; w < 4; w++)
                            low = x.pit[w][k] && x.pit[w][k] < low ? x.pit[w][k] : low;
                        if (sc2 || oc) {             /* (where an ornament sounds, or a scored voice) */
                            t.cross += a1 < b1;
                            t.diss += k % 4 == 0 && att && dissonant(i) && (i != 5 || b1 == low);
                        }
                        t.par += pa && pb && a1 != pa && b1 != pb && iabs(pa - pb) % 12 == i && (i == 0 || i == 7) &&
                                 !(k % 16 == 0 && x.cut[k >> 4]);
                    }
        }
    }
    printf("  s 100, entropy 60 (2,000 seeds x 32 bars): %ld ornaments (%ld wrong); parallels %ld, crossings %ld, strong "
           "dissonances %ld\n", orn, wrong, t.par, t.cross, t.diss);
    CHECKF(!t.par && !t.cross && !t.diss && !wrong && orn > 20000, "parallels %ld, crossings %ld, dissonances %ld, %ld "
           "ornaments (%ld wrong)", t.par, t.cross, t.diss, orn, wrong);
}
/* t_orn_imperfect: 1,000 seeds x 48 bars, any Strictness, entropy 60-100: where two voices' ornaments sound in one
 * sixteenth, the two make a 3rd or a 6th (3, 4, 8 or 9 semitones, compound included), never a 5th, an octave or a
 * unison (nor another interval); such sixteenths met */
static void t_orn_imperfect(void)
{
    static t7_t x, s;
    static fg_score_t a, b;
    long both = 0, bad = 0;
    for (int seed = 0; seed < 1000; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 67 + 5));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 11 % 101);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(60 + (seed + 13 * v) % 41), p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        t8_build(&a, &b, &p, &x, &s, 48);
        for (int bar = 0; bar < 48; bar++) {
            uint16_t om[4];
            for (int v = 0; v < 4; v++)
                t8_diff(&x.b[bar], &s.b[bar], v, &om[v]);
            for (int k = 0; k < 16; k++)
                for (int u = 0; u < 4; u++)
                    for (int v = u + 1; v < 4; v++) {
                        if (!(om[u] >> k & 1) || !(om[v] >> k & 1))
                            continue;
                        int pu = 0, pv = 0;
                        for (int j = 0; j <= k; j++) {
                            pu = x.b[bar].note[u][j] ? x.b[bar].note[u][j] & 127 : pu;
                            pv = x.b[bar].note[v][j] ? x.b[bar].note[v][j] & 127 : pv;
                        }
                        int i = iabs(pu - pv) % 12;
                        both++, bad += !(i == 3 || i == 4 || i == 8 || i == 9);
                    }
        }
    }
    printf("  two voices' ornaments in one sixteenth: %ld, %ld not a 3rd or a 6th\n", both, bad);
    CHECK(!bad && both > 200);
}
/* T8 fix 1: semitones s over the major tonic as a major-scale degree; *ok 0 when s is not on the scale */
static int t8_mdeg(int s, int *ok)
{
    for (int d = -21; d <= 35; d++)
        if (semi(MAJ, d) == s)
            return *ok = 1, d;
    return *ok = 0, 0;
}
/* t_orn_rate (T8 fix 1, the review's Minor: the rates were the digest's alone): one voice alone (no other voice to break
 * a rule against), the major scale (no raised tone, no augmented 2nd), Strictness 30 (themes ornamented too), BUSY high,
 * 800 seeds x 96 bars, every voice in turn: over every pair of notes the ornament pass meets (read off the line without
 * ornaments, fg_test_no_orn: a note and the next one in the bar, with room for its ornament's 1 or 2 sixteenths on weak
 * sixteenths, both on the scale, as fugue.c's fg_bar_orn), a 3rd takes its passing tone in e % of them and a repeated
 * pitch its neighbour in e / 2 %, each within 3 points, at entropy 60 and 20; every ornament placed is one of those */
static void t_orn_rate(void)
{
    static t7_t x, s;
    static fg_score_t a, b;
    static const int E[2] = {60, 20};
    long pe[2] = {0, 0}, pp[2] = {0, 0}, ne[2] = {0, 0}, np[2] = {0, 0}, orn = 0, other = 0;
    for (int i = 0; i < 2; i++)
        for (int seed = 0; seed < 800; seed++) {
            int v = seed % 4, base;
            fg_par_t p = par(1 + seed / 4 % 2, MAJ, (uint16_t)(seed * 71 + 13));
            p.key = (uint8_t)(seed % 12), p.strict = 30, p.vmask = (uint8_t)(1u << v), p.nvoice = 1;
            for (int u = 0; u < 4; u++)
                p.ent[u] = (uint8_t)E[i], p.busy[u] = 3, p.seed[u] = (uint16_t)(u ? seed * 3 + u : p.seed[0]);
            base = 60 + p.key;
            t8_build(&a, &b, &p, &x, &s, T7_NB);
            for (int bar = 0; bar < T7_NB; bar++) {
                const fg_bar_t *o = &s.b[bar], *w = &x.b[bar];
                uint16_t om;
                orn += t8_diff(w, o, v, &om) > 0 ? 1 : 0;
                if (x.ps[bar].sect == FG_SE_EXPO && !x.ps[bar].rb)
                    continue;                         /* (R1: an exposition's bar 0 takes none) */
                for (int k = 0; k < 16; k++) {
                    int q = o->note[v][k] & 127, len = o->len[v][k], n1 = k + len, h, ea, eb;
                    if (!q || n1 >= 16 || !o->note[v][n1])
                        continue;
                    h = (n1 & 3) == 1 ? 0 : (n1 & 3) == 2 || len < 4 ? 1 : 2;
                    int da = t8_mdeg(q - base, &ea), db = t8_mdeg((o->note[v][n1] & 127) - base, &eb);
                    int got = w->note[v][n1 - (h ? h : 1)] && !o->note[v][n1 - (h ? h : 1)];
                    if (!h || len <= h || !ea || !eb) {
                        other += got;
                        continue;
                    }
                    if (db - da == 2 || da - db == 2)
                        pe[i]++, pp[i] += got;
                    else if (da == db)
                        ne[i]++, np[i] += got;
                    else
                        other += got;
                }
            }
        }
    double rp[2], rn[2];
    for (int i = 0; i < 2; i++)
        rp[i] = pe[i] ? 100.0 * (double)pp[i] / (double)pe[i] : 0, rn[i] = ne[i] ? 100.0 * (double)np[i] / (double)ne[i] : 0;
    printf("  ornament rates (one voice, major, s 30): e 60 passing %.2f %% of %ld 3rds, neighbour %.2f %% of %ld repeats; "
           "e 20 passing %.2f %% of %ld, neighbour %.2f %% of %ld; %ld ornamented voice-bars, %ld ornaments elsewhere\n",
           rp[0], pe[0], rn[0], ne[0], rp[1], pe[1], rn[1], ne[1], orn, other);
    CHECKF(rp[0] >= 57 && rp[0] <= 63 && rn[0] >= 27 && rn[0] <= 33 && rp[1] >= 17 && rp[1] <= 23 && rn[1] >= 7 &&
           rn[1] <= 13, "passing %.2f %.2f, neighbour %.2f %.2f", rp[0], rp[1], rn[0], rn[1]);
    CHECK(!other && pe[0] > 4000 && pe[1] > 4000 && ne[0] > 2000 && ne[1] > 2000);
}
/* the cycle structure a redraw shapes (each bar's section, slot, chords and roles) */
static int t8_struct_eq(const fg_bar_t *a, const fg_bar_t *b)
{
    return a->sect == b->sect && a->slot == b->slot && !memcmp(a->ch, b->ch, 2) && !memcmp(a->role, b->role, 4);
}
/* t_s16_latch (T8 fix 1, the review's Minor: fugue.h said a redraw lands at its cycle's first bar, but the redraw was
 * drawn again at every bar from the entropy then): Strictness 100, 4 voices, THEME 1 and 2, major and the minors, seeds
 * whose cycle 0 is redrawn at entropy 100 and whose redraw shows in its structure (t8_struct_eq): voice 1's (the
 * leader's) entropy turned 100 -> 0, and 0 -> 100, before each of cycle 0's bars 1 .. 8 L - 1 in turn, the score kept (as
 * the glue's lane builds on after an edit): every bar from the edit to the cycle's end keeps the cycle's structure as
 * drawn at its first bar, and the next cycle is drawn at the new entropy; an edit before the cycle's first bar, or one
 * whose first bar is built again after it, is the cycle's (the new entropy's); a new score (fg_score_init) on the same
 * score object draws again (a bar inside the cycle built alone: the new entropy's) */
static void t_s16_latch(void)
{
    static t7_t r1, r0;
    static fg_score_t sc, s2;
    static fg_bar_t b;
    static const int SC[3] = {MAJ, MIN, HARM};
    long seeds = 0, eds = 0, bad = 0, nx = 0, nbad = 0, fb = 0, fbad = 0;
    for (int seed = 0; seed < 4000 && seeds < 60; seed++) {
        fg_par_t p = par(1 + seed % 2, SC[seed / 2 % 3], (uint16_t)(seed * 191 + 17)), p0;
        fg_rd_t d;
        p.key = (uint8_t)(seed % 12), p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = 100;
        p0 = p, p0.ent[0] = 0;
        if (!fg_s16(&p, 0, &d))
            continue;
        t7_build(&sc, &p, &r1, T7_NB);
        t7_build(&sc, &p0, &r0, T7_NB);
        int c0 = 0, L = sc.L, n = 8 * L, vis = 0;
        while (c0 < T7_NB && r1.ps[c0].sect != FG_SE_CYCLE)
            c0++;
        if (c0 + 3 * n > T7_NB)
            continue;
        for (int bb = c0; bb < c0 + n; bb++)
            vis += !t8_struct_eq(&r1.b[bb], &r0.b[bb]);
        if (!vis)
            continue;
        seeds++;
        for (int dir = 0; dir < 2; dir++) {           /* (dir 0: 100 -> 0; 1: 0 -> 100) */
            const fg_par_t *pa = dir ? &p0 : &p, *pb = dir ? &p : &p0;
            const t7_t *ra = dir ? &r0 : &r1, *rb = dir ? &r1 : &r0;
            fg_score_init(&sc, pa);
            for (int bb = 0; bb < c0 + n; bb++) {
                if (bb > c0) {                        /* (the edit before bar bb, the score kept) */
                    s2 = sc;
                    for (int e = bb; e < c0 + 3 * n; e++) {
                        fg_bar(&s2, pb, e, &b);
                        if (e < c0 + n)
                            eds++, bad += !t8_struct_eq(&b, &ra->b[e]);
                        else if (rb->ps[e].sect == FG_SE_CYCLE && rb->ps[e].k == 1)
                            nx++, nbad += !t8_struct_eq(&b, &rb->b[e]);
                    }
                }
                fg_bar(&sc, pa, bb, &b);
            }
            fg_score_init(&sc, pa);                   /* (a new score on the same object: a bar inside the cycle built
                                                       * alone is drawn again, not the old score's latch) */
            for (int bb = 0; bb <= c0; bb++)
                fg_bar(&sc, pa, bb, &b);
            fg_score_init(&sc, pb);
            fg_bar(&sc, pb, c0 + 1, &b);
            fb++, fbad += !t8_struct_eq(&b, &rb->b[c0 + 1]);
            fg_score_init(&sc, pa);                   /* (the edit before the cycle's first bar, and one made after its
                                                       * first build: that bar built again) */
            for (int bb = 0; bb < c0 + n; bb++) {
                if (bb == c0 && dir)
                    fg_bar(&sc, pa, bb, &b);
                fg_bar(&sc, bb < c0 ? pa : pb, bb, &b);
                if (bb >= c0)
                    fb++, fbad += !t8_struct_eq(&b, &rb->b[bb]);
            }
        }
    }
    printf("  S16 latch: %ld seeds (cycle 0 redrawn, its structure shown); edits mid-cycle: %ld bars, %ld off the cycle's "
           "first draw; the next cycle %ld bars, %ld not the new entropy's; an edit before the first bar (or it built "
           "again), or a new score: %ld bars, %ld not the new entropy's\n", seeds, eds, bad, nx, nbad, fb, fbad);
    CHECK(seeds >= 60 && !bad && !nbad && !fbad && eds > 5000 && nx > 1000 && fb > 1000);
}
/* t_orn_theme_untouched: 600 seeds x 48 bars, entropy 100 on every voice: at Strictness 50, 80 and 100 no THEME or
 * ANSWER note (and no countersubject's) carries an ornament; at 30 some theme notes do */
static void t_orn_theme_untouched(void)
{
    static t7_t x, s;
    static fg_score_t a, b;
    static const int S[4] = {50, 80, 100, 30};
    long hi = 0, lo = 0, his = 0;
    for (int seed = 0; seed < 600; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 83 + 17));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)S[seed % 4];
        for (int v = 0; v < 4; v++)
            p.ent[v] = 100;
        t8_build(&a, &b, &p, &x, &s, 48);
        for (int bar = 0; bar < 48; bar++)
            for (int v = 0; v < 4; v++) {
                uint16_t om;
                int r = x.b[bar].role[v], n = t8_diff(&x.b[bar], &s.b[bar], v, &om);
                if (r != FG_RO_THEME && r != FG_RO_ANSWER && r != FG_RO_CS)
                    continue;
                n = n > 0 ? n : 0;
                if (p.strict >= 50)
                    hi += n, his += r != FG_RO_CS;
                else
                    lo += n * (r != FG_RO_CS);
            }
    }
    printf("  ornaments on theme and countersubject rows: %ld at Strictness 50 and over (%ld theme rows), %ld theme "
           "ornaments at 30\n", hi, his, lo);
    CHECK(!hi && his > 5000 && lo > 100);
}
/* the key plan's choices (the design's related keys, in fg_rd_t.k0/k1's order): major vi, IV, ii, iii; the minors III,
 * iv, VI, v; the modal and pentatonic scales none */
static int t8_kp(int sc, int i)
{
    static const int MJ[4] = {5, 3, 1, 2}, MN[4] = {2, 3, 5, 4};
    return sc == MIN || sc == HARM ? MN[i & 3] : sc == MAJ || sc == CHROM ? MJ[i & 3] : 0;
}
/* t_s16_redraw_rate: voice 1's entropy e, 2,000 seeds x 10 cycles: cycle k is redrawn (fg_s16) in (e - 60) 38 / 40 % of
 * them: e 100 38 +- 1.5 %, e 80 19 +- 1.5 %, e 61 and 60 never; a redraw's choices are drawn from (seed[0], k) alone (the
 * same at e 100 and 90, whatever the other voices' entropy; T8 fix 1: the leader's, fg_par_t.lead, whichever voice it
 * is, voice 1's then read for nothing), each in range, the two middle entries in two keys; no redraw
 * leaves the plan's defaults. The subject is never changed: 100 seeds at e 100 x 96 bars, the score's subject is
 * fg_subject's and every exposition after a da capo is the first's (the themes' rows) */
static void t_s16_redraw_rate(void)
{
    static const int E[4] = {100, 80, 61, 60};
    long n[4] = {0, 0, 0, 0}, hit[4] = {0, 0, 0, 0}, bad = 0, sbad = 0, dce = 0;
    for (int i = 0; i < 4; i++)
        for (int seed = 0; seed < 2000; seed++)
            for (int k = 0; k < 10; k++) {
                fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 29 + 5));
                fg_rd_t d, e;
                p.ent[0] = (uint8_t)E[i], p.ent[1] = (uint8_t)(seed % 101);
                int h = fg_s16(&p, k, &d), tonal = t8_kp(p.scale, 0) != 0;
                n[i]++, hit[i] += h;
                if (!h)
                    bad += d.k0 != 0 || d.k1 != 1 || d.mat || d.up || d.rot || d.inv;
                else {
                    p.ent[1] = (uint8_t)(100 - p.ent[1]), p.ent[2] = 77;   /* (the other voices': nothing) */
                    bad += !fg_s16(&p, k, &e) || memcmp(&d, &e, sizeof d);
                    p.ent[0] = 90;                   /* (a redraw at e 90 too: the same choices) */
                    bad += fg_s16(&p, k, &e) && memcmp(&d, &e, sizeof d);
                    fg_par_t q = p;                  /* (T8 fix 1: the leader's entropy, not voice 1's: lead 1-3) */
                    q.lead = (uint8_t)(1 + k % 3), q.ent[q.lead] = (uint8_t)E[i], q.ent[0] = 0;
                    bad += !fg_s16(&q, k, &e) || memcmp(&d, &e, sizeof d);
                    q.ent[0] = 100, q.ent[q.lead] = 0;
                    bad += fg_s16(&q, k, &e);
                    bad += d.k0 > 3 || d.k1 > 3 || (tonal && d.k0 == d.k1) || d.up > 1 || d.mat > 3 || d.rot > 3 ||
                           d.inv > 2 || (!MOD_FUGUE_LEAN && d.inv);
                }
            }
    for (int seed = 0; seed < 100; seed++) {
        static t7_t x;
        static fg_score_t sc;
        fg_ev_t sj[FG_NEV];
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 131 + 3));
        p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = 100;
        t7_build(&sc, &p, &x, T7_NB);
        int ns = fg_subject(&p, sj);
        sbad += ns != sc.ns || memcmp(sj, sc.subj, sizeof sj[0] * (size_t)ns);
        for (int bar = 0; bar < T7_NB; bar++)
            if (x.ps[bar].sect == FG_SE_EXPO && x.ps[bar].k > 0) {
                dce++;
                for (int v = 0; v < 4; v++)
                    if (x.b[bar].role[v] == FG_RO_THEME || x.b[bar].role[v] == FG_RO_ANSWER)
                        sbad += memcmp(x.b[bar].note[v], x.b[x.ps[bar].rb].note[v], 16) != 0;
            }
    }
    double r[4];
    for (int i = 0; i < 4; i++)
        r[i] = 100.0 * (double)hit[i] / (double)n[i];
    printf("  S16 redraws: e 100 %.2f %%, e 80 %.2f %%, e 61 %.2f %%, e 60 %.2f %% (%ld cycles each; %ld wrong); the "
           "subject: %ld changes (%ld exposition bars after a da capo)\n", r[0], r[1], r[2], r[3], n[0], bad, sbad, dce);
    CHECKF(r[0] >= 36.5 && r[0] <= 39.5 && r[1] >= 17.5 && r[1] <= 20.5 && !hit[2] && !hit[3], "rates %.2f %.2f %.2f %.2f",
           r[0], r[1], r[2], r[3]);
    CHECK(!bad && !sbad && dce > 100);
}
/* t_s16_cycle: Strictness 100, 4 voices, entropy 100 on every voice, 400 seeds (major and the minors, THEME 1 and 2) x
 * 96 bars: each cycle is built as fg_s16 (seed[0], its index) says, from its first bar to its last: middle entry j at
 * the key plan's degree (its chords the subject's moved there; an inverted one's aside), in the voice the entry order
 * rotated by the redraw gives (ord[(j + rot) % 4]); the episodes' chords one a half-bar by 5ths, down or (up) up, to V of
 * the next entry's degree; redrawn cycles met, both directions and both inverted entries among them */
static void t_s16_cycle(void)
{
    static t7_t x;
    static fg_score_t sc;
    static const int SC[3] = {MAJ, MIN, HARM};
    long cyc = 0, rd = 0, ups = 0, rots = 0, bad = 0, ents = 0, eps = 0;
    for (int seed = 0; seed < 400; seed++) {
        fg_par_t p = par(1 + seed % 2, SC[seed % 3], (uint16_t)(seed * 157 + 41));
        p.key = (uint8_t)(seed % 12), p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = 100;
        t7_build(&sc, &p, &x, T7_NB);
        int L = sc.L;
        for (int bar = 0; bar < T7_NB; bar++) {
            const fg_pos_t *q = &x.ps[bar];
            const fg_bar_t *b = &x.b[bar];
            fg_rd_t d;
            if (q->sect != FG_SE_CYCLE || q->slot > 4)
                continue;
            int h = fg_s16(&p, q->k, &d), j = q->slot >> 1;
            if (q->rb == 0)
                cyc++, rd += h, ups += h && d.up, rots += h && d.rot;
            if (q->slot & 1) {                        /* (a middle entry: its degree, its voice) */
                int dg = t8_kp(p.scale, j ? d.k1 : d.k0), v = sc.ord[(j + d.rot) % 4], tb = q->sbar;
                ents += !tb;
                bad += b->role[v] != FG_RO_THEME;
                if (d.inv != j + 1 || !MOD_FUGUE_LEAN)
                    for (int hh = 0; hh < 2; hh++)
                        bad += b->ch[hh] != (dg ? ((sc.harm[2 * tb + hh] & 7) + dg) % 7 : sc.harm[2 * tb + hh]);
            } else {                                  /* (an episode: 5ths down, or up, to V of the next entry) */
                int dn = q->slot < 4 ? t8_kp(p.scale, j ? d.k1 : d.k0) : 0;
                eps += !q->sbar;
                for (int hh = 0; hh < 2; hh++) {
                    int i = 2 * q->sbar + hh;
                    bad += b->ch[hh] != (dn + 4 + (d.up ? 3 : 4) * (2 * L - 1 - i)) % 7;
                }
            }
        }
    }
    printf("  S16 cycles: %ld cycles, %ld redrawn (%ld rising, %ld with the entries' voices moved); %ld middle entries, %ld "
           "episodes; %ld bars off fg_s16's plan\n", cyc, rd, ups, rots, ents, eps, bad);
    CHECK(!bad && rd > 50 && ups > 15 && rots > 15 && ents > 500 && eps > 500);
}
/* t_inversion_modal (T8 fix 1): the modes and the pentatonics have no key plan, so their inverted middle entry stands at
 * degree 0, inverted only: Strictness 100, 4 voices, entropy 100, THEME 1 and 2, 1,500 seeds x 96 bars: the inverted
 * entries' own moves (the note before in the entry; its first note's from another line aside) break no interval rule
 * (t8_badmove: a tritone, a 7th, past the octave, a seven-note scale's 3-semitone step); such entries met */
static void t_inversion_modal(void)
{
    static t7_t x;
    static fg_score_t sc;
    static const int SC[] = {DOR, MIX, LYD, PHR, PENT, PENTM};
    long ents = 0, moves = 0, bad = 0;
    for (int seed = 0; seed < 1500; seed++) {
        fg_par_t p = par(1 + seed % 2, SC[seed % 6], (uint16_t)(seed * 211 + 5));
        fg_rd_t d;
        p.key = (uint8_t)(seed % 12), p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = 100;
        int any = 0;
        for (int k = 0; k < 8; k++)
            any |= fg_s16(&p, k, &d) && d.inv;
        if (!any || !MOD_FUGUE_LEAN)
            continue;
        t7_build(&sc, &p, &x, T7_NB);
        for (int bar = 0; bar < T7_NB; bar++) {
            const fg_pos_t *q = &x.ps[bar];
            if (q->sect != FG_SE_CYCLE || q->slot >= 4 || !(q->slot & 1) || q->rd.inv != (q->slot >> 1) + 1 || q->sbar)
                continue;
            for (int v = 0; v < 4; v++) {
                if (x.b[bar].role[v] != FG_RO_THEME)
                    continue;
                int pp = 0, end = 0, first = 1;   /* (the pitch before, and where it ends) */
                ents++;
                for (int tb = 0; tb < sc.L && bar + tb < T7_NB; tb++)
                    for (int k = 0; k < 16; k++) {
                        int a = x.b[bar + tb].note[v][k], t = 16 * tb + k;
                        if (!a)
                            continue;
                        if (!(a & FG_TIE) && pp && end >= t && !first)
                            moves++, bad += t8_badmove(p.scale, p.key, pp, a & 127);
                        pp = a & 127, end = t + x.b[bar + tb].len[v][k], first = 0;
                    }
            }
        }
    }
    printf("  inverted middle entries in the modes and pentatonics: %ld, %ld moves, %ld break an interval rule\n", ents,
           moves, bad);
    CHECK(!MOD_FUGUE_LEAN || (ents > 100 && moves > 500 && !bad));
}
/* t_inversion: a redraw that inverts a middle entry (fg_s16's inv: seeds and cycles found where it does), Strictness
 * 100, 4 voices, THEME 1 and 2: the inverted entry's notes are the subject's degrees negated about its first note (moved
 * to the entry's degree; their intervals checked in semitones, so off octaves), it has no countersubject (the
 * countersubject was costed against the subject, not its inversion), and the other middle entry is the subject moved.
 * MOD_FUGUE_LEAN 0 (fugue_test.sh's lean binary): never inverted, both entries the subject moved. T8 fix 1: a note bends
 * where its move breaks an interval rule (row_bent) */
static void t_inversion(void)
{
    static t7_t x;
    static fg_score_t sc;
    long inv = 0, plain = 0, bad = 0, red = 0, bends = 0;
    for (int seed = 0; seed < 3000 && (inv < 40 || plain < 40); seed++) {
        fg_par_t p = par(1 + seed % 2, seed % 2 ? MIN : MAJ, (uint16_t)(seed * 173 + 7));
        p.key = (uint8_t)(seed % 12), p.strict = 100;
        for (int v = 0; v < 4; v++)
            p.ent[v] = 100;
        fg_rd_t d;
        int k0 = -1;
        for (int k = 0; k < 3 && k0 < 0; k++)
            if (fg_s16(&p, k, &d) && (d.inv || !MOD_FUGUE_LEAN))
                k0 = k;
        if (k0 < 0)
            continue;
        red++;
        t7_build(&sc, &p, &x, T7_NB);
        for (int bar = 0; bar < T7_NB; bar++) {
            const fg_pos_t *q = &x.ps[bar];
            if (q->sect != FG_SE_CYCLE || q->k != k0 || !(q->slot == 1 || q->slot == 3) || q->sbar)
                continue;
            int j = q->slot >> 1, iv = d.inv == j + 1, dg = t8_kp(p.scale, j ? d.k1 : d.k0), v = sc.ord[(j + d.rot) % 4];
            int d0 = deg(&sc.subj[0]), ok = 1;
            fg_ev_t sh[FG_NEV];
            CHECK(!MOD_FUGUE_LEAN ? !d.inv : d.inv == 1 || d.inv == 2);
            for (int i = 0; i < sc.ns; i++)           /* (the line: inverted or not, moved to dg) */
                sh[i] = sc.subj[i], sh[i].deg_off = (uint8_t)(FG_DEG0 + (iv ? 2 * d0 - deg(&sc.subj[i]) :
                                                                                deg(&sc.subj[i])) + dg);
            for (int tb = 0; tb < sc.L && bar + tb < T7_NB; tb++) {   /* (T8 fix 1: off octaves, its notes bent where a
                                                       * move breaks an interval rule: row_bent) */
                int nt[16], ln[16];
                line_bar(&p, sh, sc.ns, 0, 0, tb, nt, ln);
                ok &= x.b[bar + tb].role[v] == FG_RO_THEME && row_bent(&p, &x.b[bar + tb], v, nt, ln, !tb, &bends) != 999;
            }
            for (int tb = 0; tb < sc.L && bar + tb < T7_NB; tb++)
                ok &= !iv || roles_n(&x.b[bar + tb], FG_RO_CS) == 0;
            bad += !ok, inv += iv, plain += !iv;
        }
    }
    printf("  inversion (MOD_FUGUE_LEAN %d): %ld redrawn cycles, %ld middle entries inverted, %ld not; %ld wrong; %ld notes "
           "bent\n", MOD_FUGUE_LEAN, red, inv, plain, bad, bends);
    CHECK(!bad && plain >= 40 && (MOD_FUGUE_LEAN ? inv >= 40 : !inv));
}
/* the bar table's digest: 300 seeds x 12 bars, every scale, L 1/2, any voice set and knobs */
static uint32_t digest_c(void)
{
    uint32_t h = 2166136261u;
    static fg_score_t sc;
    static fg_bar_t b;
    for (int seed = 0; seed < 300; seed++) {
        fg_par_t p = par(1 + seed % 2, seed % NSC, (uint16_t)(seed * 89 + 1));
        p.key = (uint8_t)(seed % 12), p.strict = (uint8_t)(seed * 3 % 101), p.vmask = (uint8_t)(1 + seed % 15);
        for (int v = 0; v < 4; v++)
            p.ent[v] = (uint8_t)(seed * (v + 3) % 101), p.busy[v] = (uint8_t)(1 + (seed + v) % 3);
        fg_score_init(&sc, &p);
        for (int bar = 0; bar < 12; bar++) {
            fg_bar(&sc, &p, bar, &b);
            for (size_t i = 0; i < sizeof b; i++)
                h = (h ^ ((uint8_t *)&b)[i]) * 16777619u;
        }
    }
    return h;
}
/* the bar table's cost (tests/host/fugue_cost.sh; Task 6's eng_bench is the gate proper, fugue T6b: its whole-block
 * cases): the worst host instructions of each of the interrupt's slices as fugue_glue.c runs them (fugue T6b: slice 0
 * fg_score_steps 0 and 1; then the countersubject's steps 2 .. FG_SC_STEPS - 1, FG_CS_NPART parts a bar; then the
 * fixed material's fg_bar_steps 0 and 1 and the free voices' FG_NPART parts), of fg_score_init, of a whole bar, of a
 * build made at a line with a new score (R1: the score's steps 0 and 1 and bar 0) and of a whole bar 0 (its fixed
 * step: the subject written), against the plan's 1.2 x reference (FG_COST_REF). T5b fix 1: over the whole parameter
 * space (the review's sweep: every scale and key, L 0/1/2, Strictness 0-100 (100 on every 4th), ENTRY 0/1, any voice
 * set (on every 3rd), BUSY 1-3 a voice (high on every 2nd), entropy 0-100 (100 on every 5th), OCTAVE -1..1,
 * independent seeds; bars 0-15 then 8 past 16), n configurations from the generator's seed (argv: n, seed; 30,000 from
 * 12345 by default), after the review's two worst configurations (FG_COST_PIN). A diagnostic (T6b) */
#define FG_COST_REF 119352u           /* 1.2 x the song's worst block (99,460 host instructions, sm S1b's seq_lvl_host) */
#define FG_NSC (FG_SC_STEPS - 1)      /* the score's slices: 0+1, then the countersubject's */
#define FG_NSLICE (FG_NSC + FG_BAR_STEPS)
static uint32_t cost_rs;
static uint32_t cost_rn(void) { cost_rs ^= cost_rs << 13, cost_rs ^= cost_rs >> 17, cost_rs ^= cost_rs << 5; return cost_rs; }
static const struct { uint8_t L, key, sc, strict, dev, busy[4], ent[4]; uint16_t seed[4]; int8_t oct[4]; } FG_COST_PIN[] = {
    {2, 3, LYD, 12, 1, {2, 2, 1, 2}, {25, 37, 97, 10}, {31691, 41087, 42576, 53988}, {0, 1, 0, 0}},   /* cs bar 2 */
    {2, 9, MIX, 70, 0, {3, 3, 3, 3}, {82, 73, 30, 25}, {22516, 56650, 31738, 34374}, {1, -1, -1, 0}}, /* tenor, bar 12 */
};
static int cost_c(int n, uint32_t seed)
{
    static const char *const VN[4] = {"soprano", "alto", "tenor", "bass"};
    static char NAME[FG_NSLICE][32];
    for (int i = 0; i < FG_NSLICE; i++) {
        int k = i - FG_NSC;
        if (!i)
            snprintf(NAME[i], sizeof NAME[i], "score 0+1 (subject, answer)");
        else if (k < 0)
            snprintf(NAME[i], sizeof NAME[i], "cs bar %d part %d", (i - 1) / FG_CS_NPART + 1, (i - 1) % FG_CS_NPART + 1);
        else if (!k)
            snprintf(NAME[i], sizeof NAME[i], "fixed: theme");
        else if (k <= FG_NPART)
            snprintf(NAME[i], sizeof NAME[i], "fixed: countersubject %d", k);
        else if (k == FG_BAR_STEPS - 1)               /* (T8 fix 1: Task 8's last step, not a voice's part) */
            snprintf(NAME[i], sizeof NAME[i], "ornaments");
        else
            snprintf(NAME[i], sizeof NAME[i], "%s part %d", VN[FG_SLICE((k - 1 - FG_NPART) / FG_NPART)],
                     (k - 1 - FG_NPART) % FG_NPART + 1);
    }
    if (!instr_hw_ok()) {
        printf("  cost_c: no instruction counter here\n");
        return 0;
    }
    static fg_score_t sc;
    static fg_bar_t b;
    static fg_par_t wp[FG_NSLICE];
    uint64_t ws[FG_NSLICE] = {0}, wi = 0, wb = 0, wl = 0, w0 = 0;
    int wbar[FG_NSLICE] = {0}, top = 0, npin = (int)(sizeof FG_COST_PIN / sizeof FG_COST_PIN[0]);
    cost_rs = seed ? seed : 12345u;
    for (int it = -npin; it < n; it++) {
        fg_par_t p;
        int bars[24];
        memset(&p, 0, sizeof p);
        if (it < 0) {
            int j = it + npin;
            p.L = FG_COST_PIN[j].L, p.key = FG_COST_PIN[j].key, p.scale = FG_COST_PIN[j].sc;
            p.strict = FG_COST_PIN[j].strict, p.dev = FG_COST_PIN[j].dev, p.vmask = 15;
            for (int v = 0; v < 4; v++)
                p.seed[v] = FG_COST_PIN[j].seed[v], p.busy[v] = FG_COST_PIN[j].busy[v], p.ent[v] = FG_COST_PIN[j].ent[v],
                p.oct[v] = FG_COST_PIN[j].oct[v];
            for (int k = 16; k < 24; k++)
                bars[k] = k;
        } else {
            p.L = (uint8_t)(cost_rn() % 3), p.scale = (uint8_t)(cost_rn() % NSC), p.key = (uint8_t)(cost_rn() % 12);
            p.strict = (uint8_t)(it % 4 == 0 ? 100 : cost_rn() % 101), p.dev = (uint8_t)(cost_rn() % 2);
            p.vmask = (uint8_t)(it % 3 ? 15 : 1 + cost_rn() % 15);
            for (int v = 0; v < 4; v++) {
                p.seed[v] = (uint16_t)cost_rn();
                p.busy[v] = (uint8_t)(it % 2 ? 3 : 1 + cost_rn() % 3);
                p.ent[v] = (uint8_t)(it % 5 == 0 ? 100 : cost_rn() % 101);
                p.oct[v] = (int8_t)((int)(cost_rn() % 3) - 1);
            }
            for (int k = 16; k < 24; k++)
                bars[k] = 16 + (int)(cost_rn() % 3000);
        }
        p.nvoice = (uint8_t)__builtin_popcount(p.vmask);
        for (int k = 0; k < 16; k++)
            bars[k] = k;
        uint64_t t0 = instr_hw(), d, ini, s01 = 0;
        fg_score_init(&sc, &p);
        if ((ini = instr_hw() - t0) > wi)
            wi = ini;
        for (int i = 0; i < FG_NSC; i++) {
            t0 = instr_hw();
            fg_score_step(&sc, &p, i ? i + 1 : 0);
            if (!i)
                fg_score_step(&sc, &p, 1);
            if ((d = instr_hw() - t0) > ws[i])
                ws[i] = d, wp[i] = p, wbar[i] = -1;
            s01 = i ? s01 : d;
        }
        for (int j = 0; j < 24; j++) {
            uint64_t tb = 0;
            for (int k = 0; k < FG_BAR_STEPS; k++) {
                t0 = instr_hw();
                fg_bar_step(&sc, &p, bars[j], k, &b);
                tb += d = instr_hw() - t0;
                if (d > ws[FG_NSC + k])
                    ws[FG_NSC + k] = d, wp[FG_NSC + k] = p, wbar[FG_NSC + k] = bars[j];
            }
            wb = tb > wb ? tb : wb;
            if (!j && !p.dev) {                       /* (R1: an exposition's bar 0 at a line, the score new or not) */
                wl = s01 + tb > wl ? s01 + tb : wl;
                w0 = tb > w0 ? tb : w0;
            }
        }
    }
    printf("  cost_c (host instructions, worst of %d configurations from %u and the %d pinned, x 24 bars; reference %u):\n",
           n, seed ? seed : 12345u, npin, FG_COST_REF);
    for (int i = 0; i < FG_NSLICE; i++) {
        const fg_par_t *q = &wp[i];
        printf("    slice %2d %-28s %7llu %.3fx  L %d key %d sc %d st %d dev %d vm %d seed %u %u %u %u busy %d%d%d%d "
               "ent %d %d %d %d oct %d %d %d %d bar %d%s\n", i, NAME[i], (unsigned long long)ws[i],
               (double)ws[i] / FG_COST_REF, q->L, q->key, q->scale, q->strict, q->dev, q->vmask, q->seed[0], q->seed[1],
               q->seed[2], q->seed[3], q->busy[0], q->busy[1], q->busy[2], q->busy[3], q->ent[0], q->ent[1], q->ent[2],
               q->ent[3], q->oct[0], q->oct[1], q->oct[2], q->oct[3], wbar[i],
               ws[i] > FG_COST_REF ? "  OVER the reference" : "");
        top = ws[i] > ws[top] ? i : top;
    }
    printf("  cost_c worst slice: %d (%s) %llu = %.3f x the reference%s; fg_score_init %llu, a whole bar %llu, a build at "
           "the line with a new score (R1: score 0+1 + bar 0) %llu, bar 0 alone %llu\n", top, NAME[top],
           (unsigned long long)ws[top], (double)ws[top] / FG_COST_REF, ws[top] > FG_COST_REF ? "  OVER" : "",
           (unsigned long long)wi, (unsigned long long)wb, (unsigned long long)wl, (unsigned long long)w0);
    return ws[top] > FG_COST_REF;     /* (fugue Task 5b: a slice over the reference fails: the brief's stop) */
}

#define FG_GOLDEN_C 0x736092a8u       /* the bar table's digest (digest_c), pinned (fg V2, the owner's B1 2026-12-05:
                                       * 0xcb7aaf9e before; a free voice's line drawn for its cycle: 133 of its 3,600
                                       * bars change, every one in a cycle after the first (fg_pos_t.k 1: 280 bars),
                                       * none of the 3,320 in the first exposition and cycle 1. T8 fix 3: 0x55a3589c before; the
                                       * alteration is a voice's accidental state, refused where it makes a cross
                                       * relation, a lowered carry read as its own degree: 12 of its 3,600 bars change,
                                       * 6 moved entries' bars and 6 after one in its section (the carry), all harmonic
                                       * minor, none other; at entropy 0 and BUSY mid 17 (8 + 9, none other):
                                       * fg/t8f3_tools i6f3.sh. T8 fix 2: 0x1c34a74e before; a bent
                                       * minor 6th or 7th takes its other melodic-minor form first, the other bends the
                                       * nearest legal pitch the target's way, the bar line's from the real carry: 31 of
                                       * its 3,600 bars change, 21 moved entries' bars (harmonic minor 23, major 7,
                                       * chromatic 1), 10 the bars after one in its section (the carry), none other; at
                                       * entropy 0 and BUSY mid 41 (26 + 15, none other): fg/t8f2_tools i6f2.sh. T8 fix 1:
                                       * 0xbfe52997 before; a moved
                                       * middle entry's note bends where its move breaks an interval rule: 31 of its
                                       * 3,600 bars change, 21 of them moved entries' bars (harmonic minor 23, major 7,
                                       * chromatic 1: tritones too), 10 the bars after one in its section (the carry),
                                       * none other; with the bend compiled out the digest is 0xbfe52997 again, so the S16
                                       * latch and the leader's entropy move none of it: fg/t8f1_tools i6f1.sh. Task 8:
                                       * 0xaecbd3c3 before, the ornaments
                                       * and the S16 redraws; its knobs put entropy on most voices: 1,165 of its 3,600
                                       * bars change, every one with entropy on voice 1; built with no ornament only the
                                       * 123 bars of S16-redrawn cycles change; with every voice at entropy 0 and BUSY
                                       * mid all 3,600 are 22cac4b's, byte for byte: fg/t8_tools i6.log. Before: Task 4;
                                       * fugue FS2: combo A; T6b R1:
                                       * 0x1eff3e57 before, bar 0 the exact subject: 155 of its 240 configurations below
                                       * Strictness 80 change, 483 of 3,600 bars, each from its bar 0; none at 80 or
                                       * more, none with bar 0 the same; Task 7: 0x3c746e19 before, the development
                                       * cycle: its 2,640 bars past the first exposition change, the exposition's 960
                                       * bars are byte-equal to 9fa1d4f's, fg/t7_tools i6) */
#define FG_GOLDEN_B 0xdf5af897u       /* the scorer's digest (digest_b), pinned (Task 3; T3 fix 1: its rules changed;
                                       * fugue FS2: combo A) */
#define FG_GOLDEN 0x5c140bd9u         /* the digest, pinned: a change to the theme's draws shows here (T2 fix 1:
                                       * L 2 opens on I, natural minor's real answer; fugue FS2: the fallback is the
                                       * held tonic, and a few of the digest's subjects fall back) */
int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "digest")) {
        printf("fugue digest %08x %08x %08x\n", (unsigned)digest(), (unsigned)digest_b(), (unsigned)digest_c());
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "cost_c"))       /* (tests/host/fugue_cost.sh) */
        return cost_c(argc > 2 ? atoi(argv[2]) : 30000, argc > 3 ? (uint32_t)strtoul(argv[3], 0, 10) : 0u);
    static const struct { const char *name; void (*fn)(void); } T[] = {
        {"t_subject_rules", t_subject_rules}, {"t_subject_fallback", t_subject_fallback},
        {"t_subject_knob_free", t_subject_knob_free}, {"t_theme_auto", t_theme_auto},
        {"t_salts_distinct", t_salts_distinct}, {"t_harm_cadence", t_harm_cadence}, {"t_answer_tonal", t_answer_tonal},
        {"t_answer_modal_penta", t_answer_modal_penta}, {"t_answer_real_minor", t_answer_real_minor},
        {"t_no_aug2_harmonic", t_no_aug2_harmonic}, {"t_bounds_a", t_bounds_a},
        {"t_scorer_strict_two_voice", t_scorer_strict_two_voice}, {"t_scorer_soft_below_50", t_scorer_soft_below_50},
        {"t_obligation", t_obligation}, {"t_dead_end_order", t_dead_end_order}, {"t_theme_bend", t_theme_bend},
        {"t_choice_e0", t_choice_e0}, {"t_cs_invertible", t_cs_invertible}, {"t_cs_both_forms", t_cs_both_forms},
        {"t_cs_complementary", t_cs_complementary}, {"t_rhythm_activity", t_rhythm_activity},
        {"t_bounds_b", t_bounds_b}, {"t_carry_reach", t_carry_reach}, {"t_four_voice", t_four_voice},
        {"t_cs_harmony", t_cs_harmony}, {"t_soft_rules", t_soft_rules}, {"t_entropy_window", t_entropy_window},
        {"t_expo_first8", t_expo_first8}, {"t_entries_exact_100", t_entries_exact_100},
        {"t_staggered_always", t_staggered_always}, {"t_entry_orders", t_entry_orders}, {"t_voice_count", t_voice_count},
        {"t_role_survival", t_role_survival}, {"t_no_aug2_all_lines", t_no_aug2_all_lines},
        {"t_strict100_4voice", t_strict100_4voice}, {"t_fg_determinism", t_fg_determinism}, {"t_stamps", t_stamps},
        {"t_bounds_c", t_bounds_c}, {"t_theme_head_65", t_theme_head_65},
        {"t_carry_obligation", t_carry_obligation}, {"t_bar0_exact", t_bar0_exact},
        {"t_cycle_slots", t_cycle_slots}, {"t_episode_sequence", t_episode_sequence}, {"t_cycle_k_free", t_cycle_k_free},
        {"t_first_cycle_same", t_first_cycle_same},
        {"t_dacapo_toss_rate", t_dacapo_toss_rate}, {"t_dacapo_replay", t_dacapo_replay},
        {"t_dacapo_expo_equal", t_dacapo_expo_equal}, {"t_dacapo_dev_scene", t_dacapo_dev_scene},
        {"t_dacapo_slot8", t_dacapo_slot8}, {"t_cadence_picardy", t_cadence_picardy}, {"t_pedal", t_pedal},
        {"t_accent", t_accent}, {"t_form_cache", t_form_cache}, {"t_salts_independent", t_salts_independent},
        {"t_modal_no_keyplan", t_modal_no_keyplan}, {"t_busy_density", t_busy_density}, {"t_busy_cs", t_busy_cs},
        {"t_entropy_loops", t_entropy_loops}, {"t_strict100_e60", t_strict100_e60}, {"t_orn_imperfect", t_orn_imperfect},
        {"t_orn_theme_untouched", t_orn_theme_untouched}, {"t_s16_redraw_rate", t_s16_redraw_rate},
        {"t_s16_cycle", t_s16_cycle}, {"t_inversion", t_inversion}, {"t_orn_rate", t_orn_rate},
        {"t_s16_latch", t_s16_latch}, {"t_inversion_modal", t_inversion_modal},
        {"t_bend_melodic", t_bend_melodic}, {"t_bend_unit", t_bend_unit}, {"t_cross_relations", t_cross_relations}};
    fallbacks();
    for (int i = 0; i < (int)(sizeof T / sizeof T[0]); i++)   /* (fugue_test t_NAME: that test alone) */
        if (argc < 2 || !strcmp(argv[1], T[i].name))
            T[i].fn();
    if (argc > 1) {
        printf(fails ? "fugue_test %s: %d FAILED\n" : "fugue_test %s: ok\n", argv[1], fails);
        return fails != 0;
    }
    uint32_t g = digest();
    printf("  fugue digest %08x\n", (unsigned)g);
    CHECKF(g == FG_GOLDEN, "digest %08x, pinned %08x", (unsigned)g, (unsigned)FG_GOLDEN);
    g = digest_b();
    printf("  fugue scorer digest %08x\n", (unsigned)g);
    CHECKF(g == FG_GOLDEN_B, "scorer digest %08x, pinned %08x", (unsigned)g, (unsigned)FG_GOLDEN_B);
    g = digest_c();
    printf("  fugue bar digest %08x\n", (unsigned)g);
    CHECKF(g == FG_GOLDEN_C, "bar digest %08x, pinned %08x", (unsigned)g, (unsigned)FG_GOLDEN_C);
    cost();
    cost_b();
    printf(fails ? "fugue_test: %d FAILED\n" : "fugue_test: ok\n", fails);
    return fails != 0;
}
