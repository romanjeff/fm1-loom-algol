/* SPDX-License-Identifier: GPL-3.0-only */
/* The fugue machine's core (fugue.h): Task 2, the subject, its harmonisation and the tonal answer; Task 3, the scorer
 * and the countersubject; Task 4, the score's precompute in steps, the exposition and the bar table in slices (the
 * caller's fg_score_t holds every array and the scratch). Pure: no state, no allocation, no float; every loop bounded
 * (a theme's 32 events, 9 intervals, 7 triads, FG_BUDGET notes placed over FG_TRIES draws; a bar's 16 onsets x 10
 * candidates x 4 voices x a note's sixteenths, the countersubject's 2 bars x 4 forms; an onset re-picks the note before
 * at most once, a split adds one of the 16 onsets, a carry is dropped once). No frame above 128 B (the plan's Task 3 t_stack_cs;
 * fugue_test.sh reads them from the pi32v2 -Oz assembly, T2 fix 1): the subject is drawn in its own output array, a
 * draw's walk (fg_walk_t) sits in fg_subject's frame and is passed by pointer, and the draw, its candidates' rules
 * (fg_weights) and the fallback are out of line so their frames are not summed into one; the scorer's state is the
 * caller's (fg_ctx_t, fg_scr_t) and its cost (fg_cost) and its line (fg_run) are out of line. The answer's intervals
 * are checked without a copy of it. In the unity build at -Oz (app.c, under MOD_FUGUE). */
#include "mods.h"
#include "genrng.h"
#include "song.h"                     /* sg_rng */
#include "fugue.h"
#ifndef MOD_FUGUE_LEAN
#define MOD_FUGUE_LEAN 1              /* (tools/gen_mods.py: LOOM_FUGUE_LEAN; 0: no dominant pedal, Task 8 no S16 inversion) */
#endif

/* seq.c's BRAIN_SCALE, major .. minor pentatonic (seq.h BS_* order; the chromatic and any other index read as major).
 * A copy, as song.c keeps its own: re-exporting song.c's would change song.c in every song build (fugue plan I1) to
 * save these 18 B */
#define FG_NSC 9
static const uint16_t FG_SCALE[FG_NSC] = {0x0AB5, 0x05AD, 0x06AD, 0x06B5, 0x0AD5, 0x05AB, 0x09AD, 0x0295, 0x04A9};
enum { FG_MAJ, FG_MIN, FG_PHR = 5, FG_HARM, FG_PENT, FG_PENTM };

#ifdef FG_TEST
int fg_test_fail, fg_test_fallbacks;
#endif

/* a scale's tones (fg_line_t, fugue.h: its pitch classes over the tonic, ascending), read once a call: a degree's
 * semitones without a walk over the mask */
static void fg_line(fg_line_t *l, int sc)
{
    unsigned m = FG_SCALE[sc];
    l->n = 0;
    for (int pc = 0; pc < 12; pc++)
        if (m >> pc & 1u)
            l->pc[l->n++] = (uint8_t)pc;
}
static int fg_semi(const fg_line_t *l, int d)
{
    int n = l->n, o = d >= 0 ? d / n : -((n - 1 - d) / n);
    return o * 12 + l->pc[d - o * n];
}
static int fg_sc(int scale) { return scale >= 0 && scale < FG_NSC ? scale : FG_MAJ; }
/* the harmony's scale: a pentatonic's parent */
static int fg_psc(int sc) { return sc == FG_PENT ? FG_MAJ : sc == FG_PENTM ? FG_MIN : sc; }
static int fg_pc(int v) { v %= 12; return v < 0 ? v + 12 : v; }
static int fg_m7(int d) { d %= 7; return d < 0 ? d + 7 : d; }
int fg_deg_semi(int scale, int d)
{
    fg_line_t l;
    fg_line(&l, fg_sc(scale));
    return fg_semi(&l, d);
}
/* the pitch classes of the major or minor triad on degree r of scale psc (0: diminished or augmented) */
static unsigned fg_triad(const fg_line_t *h, int r)
{
    int a = fg_semi(h, r), b = fg_semi(h, r + 2) - a, c = fg_semi(h, r + 4) - a;
    return (b == 3 || b == 4) && c == 7 ? (1u << fg_pc(a)) | (1u << fg_pc(a + b)) | (1u << fg_pc(a + c)) : 0u;
}
/* the cadence's V raises a tone (FG_CH_ALT): natural minor's third, 10 -> 11 (a major V; the minor pentatonic keeps its
 * minor v: it has no leading tone), phrygian's diminished fifth, 1 -> 2 (a minor v). That pitch class, -1 for none */
static int fg_vclash(int sc) { return sc == FG_MIN ? 10 : sc == FG_PHR ? 1 : -1; }
/* V's pitch classes as the cadence plays it (sc: the line's scale) */
static unsigned fg_vtri(int sc)
{
    fg_line_t h;
    int c = fg_vclash(sc);
    fg_line(&h, fg_psc(sc));
    if (c < 0)
        return fg_triad(&h, 4);
    return ((1u << 7 | 1u << fg_pc(fg_semi(&h, 6)) | 1u << fg_pc(fg_semi(&h, 8))) & ~(1u << c)) | 1u << (c + 1);
}

/* ------------------------------------------------------------------------------------------------ the rules --- */
/* an interval of line l from degree a to b the rules forbid: a tritone, a 7th, past the octave, an augmented 2nd (a
 * scale step of 3 semitones, seven-note scales). A move is 4 degrees at most: at most 8 semitones in a seven-note scale,
 * 10 in a pentatonic (the answer's raised notes, natural minor's, are checked as the subject's intervals: fg_walk_t's
 * shift), so for the subject the major 7th (11) and past the octave (> 12) cannot occur (t_subject_rules checks them
 * on every subject and answer; T2 fix 1 finding 8). They are tested here all the same, because the scorer's own move
 * (fg_cost) shares this test, where they can occur (fugue FS: one test, not two) */
static int fg_ivx(int n7, int s, int d)        /* (s semitones over d degrees; n7: a seven-note scale) */
{
    s = s < 0 ? -s : s;
    return s == 6 || s == 10 || s == 11 || s > 12 || (n7 && (d == 1 || d == -1) && s == 3);
}
static int fg_iv_bad(const fg_line_t *l, int a, int b) { return fg_ivx(l->n == 7, fg_semi(l, b) - fg_semi(l, a), b - a); }
/* the step back after a leap: a move of d degrees after a move of piv semitones (a 4th or more: a step the other way) */
static int fg_leap_ok(int piv, int d) { return !((piv >= 5 && d != -1) || (piv <= -5 && d != 1)); }
/* a move from a to b after a move of piv semitones: the interval rules and the step back after a leap; shift: the
 * answer's (real) transposition, whose interval keeps the same rules */
static int fg_move_ok(const fg_line_t *l, int piv, int a, int b, int shift)
{
    return !fg_iv_bad(l, a, b) && !fg_iv_bad(l, a + shift, b + shift) && fg_leap_ok(piv, b - a);
}
/* the answer's transposition: +4 degrees, a pentatonic scale +3 steps */
static int fg_shift(const fg_line_t *l) { return l->n == 7 ? 4 : 3; }
/* the tonal mutation's head: the subject's first notes on 0 or 4 (octaves too), if they hold a 4: their count, else 0
 * (and 0 in the scales without the mutation: the modes, the pentatonics) */
static int fg_head(int sc, const fg_ev_t *e, int n)
{
    int k = 0, four = 0;
    if (sc != FG_MAJ && sc != FG_MIN && sc != FG_HARM)
        return 0;
    for (; k < n && (fg_m7(fg_deg(&e[k])) == 0 || fg_m7(fg_deg(&e[k])) == 4); k++)
        four |= fg_m7(fg_deg(&e[k])) == 4;
    return four ? k : 0;
}
/* the answer's degree of subject note i (head: its mutated notes' count) */
static int fg_ans(const fg_ev_t *e, int i, int head, int shift)
{
    int d = fg_deg(&e[i]);
    return d + (i < head && fg_m7(d) == 4 ? 3 : shift);
}

/* --------------------------------------------------------------------------------------------- the subject --- */
int fg_theme_bars(const fg_par_t *p)
{
    if (p->L == 1 || p->L == 2)
        return p->L;
    uint32_t r = sg_rng(p->seed[0], 0, FG_SALT_THEME);
    return genrng_hit(genrng_next(&r), FG_THEME2_PCT) ? 2 : 1;
}
/* the rhythm cells, a beat each (bit 3: its first sixteenth) << 4 | their weight: the first beat's (a quarter, 8ths,
 * an 8th after an 8th rest), the second's at L 2 (the first two), the body's (8ths, a quarter, 16ths, an 8th and two
 * 16ths, two 16ths and an 8th, a dotted 8th and a 16th, the note before held on) */
static const uint8_t FG_RC[10] = {0x83, 0xA4, 0x22, 0xA4, 0x83, 0xF1, 0xB1, 0xE1, 0x92, 0x01};
/* the intervals' weights, -4 .. +4 degrees (a step down most) */
static const uint8_t FG_DW[9] = {1, 1, 3, 8, 1, 7, 3, 1, 1};
/* the head shapes' first intervals: a leap up filled back by step, a turn then a climb, a triad outline then a descent
 * (the leap is a 5th from the tonic, a 4th from the dominant: one less) */
static const int8_t FG_SHAPE[3][4] = {{4, -1, -1, -1}, {1, -1, -1, 2}, {2, 2, -1, -1}};

static int fg_pickw(const uint8_t *w, int n, uint32_t draw, int nib)   /* an index by weight (nib: the low nibble's) */
{
    int t = 0;
    for (int i = 0; i < n; i++)
        t += nib ? w[i] & 15 : w[i];
    if (t <= 0)
        return -1;
    t = (int)(draw % (uint32_t)t);
    for (int i = 0; i < n; i++)
        if ((t -= nib ? w[i] & 15 : w[i]) < 0)
            return i;
    return -1;
}
#define FG_RANGE 16                   /* a subject's range at most (semitones: a 10th) */
/* one draw's walk (its pitches so far): what a candidate's rules read. Kept in fg_subject's frame and passed by
 * pointer, so no frame holds the walk's values twice (the frames: fugue_test.sh, 128 B at most; T2 fix 1 finding 1) */
typedef struct {
    int8_t tg[4];                     /* the finals, in the order the line takes them */
    int8_t budget;                    /* the notes still to place over the subject's draws (FG_BUDGET) */
    int8_t d, piv;                    /* the last note's degree; the move into it (semitones) */
    uint8_t hi;                       /* the highest note so far (semitones; the start is at or over the tonic) */
    int8_t lo;                        /* the lowest note so far (semitones) */
    int8_t f;                         /* the final */
    uint8_t dom, shape;               /* the dominant; the head shape */
    int8_t vclash;                    /* the tone V raises (its pitch class: 10 or 1), -1 none */
    uint8_t n, P;                     /* the note count; the note on V's half-bar's first sixteenth */
    fg_line_t ln;                     /* the line's scale */
    uint8_t shift;                    /* the answer's shift for its interval check (natural minor 0: its answer is the
                                       * exact transposition, its intervals the subject's) */
    uint8_t span;                     /* 16 L */
    uint16_t vt;                      /* V's pitch classes as the cadence plays it */
    uint8_t wt[9];                    /* the next note's candidates' weights (fg_weights) */
} fg_walk_t;
/* the note before the final, c (after w->d), reaching final f by step: the move into it allowed, f under the climax
 * and inside the range */
static int fg_fin_ok(const fg_walk_t *w, int c, int f)
{
    if (c - f != 1 && f - c != 1)
        return 0;
    int s = fg_semi(&w->ln, c), sf = fg_semi(&w->ln, f), hi = w->hi, lo = w->lo;
    hi = s > hi ? s : hi, lo = s < lo ? s : lo, lo = sf < lo ? sf : lo;
    return sf < hi && hi - lo <= FG_RANGE && fg_move_ok(&w->ln, s - fg_semi(&w->ln, w->d), c, f, w->shift);
}
/* the first of the four finals (tg) c reaches, -1 none */
static int fg_fin(const fg_walk_t *w, int c)
{
    for (int j = 0; j < 4; j++)
        if (fg_fin_ok(w, c, w->tg[j]))
            return j;
    return -1;
}
/* the third's degree: 2 in a seven-note scale, a pentatonic's that is 3 or 4 semitones over the tonic */
static int fg_third(const fg_line_t *l) { return l->n == 7 || l->pc[1] != 3 ? 2 : 1; }
/* note i's candidate k (a move of k - 4 degrees from w->d): its weight, 0 when a rule forbids it */
static int fg_cand(const fg_walk_t *w, const fg_ev_t *o, int i, int k)
{
    const fg_line_t *l = &w->ln;
    int d = w->d, c = d + k - 4, s = fg_semi(l, c), sd = fg_semi(l, d), hi = w->hi, lo = w->lo, span = w->span;
    int st = o[i].step, ok;
    ok = s != hi && !(3 * st >= 2 * span && s > hi) && (s > hi ? s : hi) - (s < lo ? s : lo) <= FG_RANGE &&
         !(i == w->P && !(w->vt >> fg_pc(s) & 1u)) &&
         !(st < span - 8 && st + o[i].len > span - 16 && fg_pc(s) == w->vclash);   /* (V's half-bar: nothing against
                                                                                     * its raised tone) */
    if (i == w->n - 1)
        ok = ok && c == w->f;
    else if (i == w->n - 2)                      /* a final reached by step from here */
        ok = ok && fg_fin(w, c) >= 0;
    else if (ok) {                               /* a final still in reach (after a leap: from the step back after it) */
        int lp = s - sd >= 5 ? -1 : s - sd <= -5 ? 1 : 0, x = c + lp, rm = 2 * (w->n - 2 - i) + 1 - (lp ? 2 : 0), in = 0;
        for (int j = 0; j < 4; j++) {
            int dt = x > w->tg[j] ? x - w->tg[j] : w->tg[j] - x;
            in |= dt <= rm && (rm > 1 || dt == 1);
        }
        ok = in;
    }
    ok = ok && !fg_ivx(l->n == 7, s - sd, k - 4) &&
         !fg_ivx(l->n == 7, fg_semi(l, c + w->shift) - fg_semi(l, d + w->shift), k - 4) && fg_leap_ok(w->piv, k - 4);
    int pref = i <= 4 ? FG_SHAPE[w->shape][i - 1] - (i == 1 && w->shape == 0 && d == w->dom) : 9;
    return ok ? FG_DW[k] + (pref == k - 4 ? 24 : 0) : 0;
}
/* every candidate's weight for note i, into w->wt (out of line: fg_draw's frame keeps none of the rules' values) */
static __attribute__((noinline)) void fg_weights(fg_walk_t *w, const fg_ev_t *o, int i)
{
    for (int k = 0; k < 9; k++)
        w->wt[k] = (uint8_t)fg_cand(w, o, i, k);
}
/* a subject's notes placed, at most, over all its draws: past it the fallback. The bound on fg_subject's work (the
 * score's precompute runs in the sequencer's interrupt; fugue_test's cost line reports the worst) */
#define FG_BUDGET 40
/* one draw of the subject into o, by r (its draw's numbers), w its walk (the caller's: fg_draw's frame holds none of
 * it): its count, 0 when it ran into a dead end (or out of budget: w->budget < 0) */
static __attribute__((noinline)) int fg_draw(fg_walk_t *w, int sc, int L, uint32_t r, fg_ev_t *o)
{
    fg_line(&w->ln, sc);
    int span = 16 * L, n = 0, P = 0;
    for (int a = 0; a < 4 && (n == 0 || (L == 2 ? n < 6 || n > 14 : n < 4 || n > 8)); a++) {
        n = 0;                                   /* the rhythm: a cell a beat, the last bar's beats 3-4 the final; */
        for (int b = 0; b < 4 * L - 2; b++) {    /* its note count out of bounds: drawn again (4 times at most) */
            int k = b == 0 ? 3 : b == 1 && L == 2 ? 2 : 7, off = k == 7 ? 3 : 0;
            int cell = FG_RC[off + fg_pickw(FG_RC + off, k, genrng_next(&r), 1)] >> 4;
            for (int s = 0; s < 4; s++)
                if (cell >> (3 - s) & 1)
                    o[n++].step = (uint8_t)(4 * b + s);
        }
        o[n++].step = (uint8_t)(span - 8);
    }
    if (L == 2 ? n < 6 || n > 14 : n < 4 || n > 8)
        return 0;
    for (int i = 0; i < n; i++) {
        o[i].len = (uint8_t)((i + 1 < n ? o[i + 1].step : span) - o[i].step), o[i].alt = 0;
        if (o[i].step <= span - 16)
            P = i;                               /* the note sounding on V's half-bar's first sixteenth */
    }
    /* the pitches: the final the tonic (65 %) or the third, else the other, else either an octave down (tg: the
     * targets in that order, as the line reaches them); the start the tonic (70 %, L 2) or the dominant */
    int f2 = fg_third(&w->ln), fa = genrng_hit(genrng_next(&r), 65) ? 0 : f2;
    w->tg[0] = (int8_t)fa, w->tg[1] = (int8_t)(f2 - fa), w->tg[2] = (int8_t)(fa - w->ln.n);
    w->tg[3] = (int8_t)(f2 - fa - w->ln.n);
    w->f = (int8_t)fa, w->n = (uint8_t)n, w->P = (uint8_t)P, w->span = (uint8_t)span, w->piv = 0;
    w->dom = (uint8_t)(w->ln.n == 7 ? 4 : 3), w->vclash = (int8_t)fg_vclash(sc), w->vt = (uint16_t)fg_vtri(sc);
    w->d = (int8_t)(L == 2 && genrng_hit(genrng_next(&r), 70) ? 0 : w->dom), w->shape = (uint8_t)(genrng_next(&r) % 3u);
    w->hi = w->lo = (int8_t)fg_semi(&w->ln, w->d), w->shift = (uint8_t)(sc == FG_MIN ? 0 : fg_shift(&w->ln));
    o[0].deg_off = (uint8_t)(FG_DEG0 + w->d);
    for (int i = 1; i < n; i++) {
        if (--w->budget < 0)
            return 0;
        fg_weights(w, o, i);
        int k = fg_pickw(w->wt, 9, genrng_next(&r), 0);
        if (k < 0)                               /* a dead end: the draw fails */
            return 0;
        int c = w->d + k - 4, s = fg_semi(&w->ln, c);
        if (i == n - 2)
            w->f = w->tg[fg_fin(w, c)];
        w->piv = (int8_t)(s - fg_semi(&w->ln, w->d)), w->d = (int8_t)c;
        w->hi = (uint8_t)(s > w->hi ? s : w->hi), w->lo = (int8_t)(s < w->lo ? s : w->lo);
        o[i].deg_off = (uint8_t)(FG_DEG0 + c);
    }
    /* (the tonal answer's head needs no check of its own: its intervals are the tonic's and the dominant's, all perfect.
     * Where it ends on the subject's dominant (answered +3, by the tonic) the next answer note lies 2 degrees below to
     * 5 above it: at most 9 semitones, never a tritone, a 7th or an augmented 2nd in the major, the minors or the
     * chromatic scale; where it ends on the tonic (answered +4) the walk's own answer check covers the move.
     * t_subject_rules checks every answer; T2 fix 1 finding 8) */
    return n;
}
/* the fallback: the tonic held to the last bar's beat 3, then the tonic again as the final (fugue FS2: the floor, about
 * 0.1 % of subjects; it keeps the rhythm's final rule only: t_subject_fallback) */
static __attribute__((noinline)) int fg_fallback(int L, fg_ev_t *o)
{
    o[0].step = 0, o[0].len = (uint8_t)(16 * L - 8), o[0].deg_off = FG_DEG0, o[0].alt = 0;
    o[1].step = (uint8_t)(16 * L - 8), o[1].len = 8, o[1].deg_off = FG_DEG0, o[1].alt = 0;
    return 2;
}
int fg_subject(const fg_par_t *p, fg_ev_t out[FG_NEV])
{
    int sc = fg_sc(p->scale), L = fg_theme_bars(p);
    fg_walk_t w;
    w.budget = FG_BUDGET;
    for (int t = 0; t < FG_TRIES && w.budget >= 0; t++) {
#ifdef FG_TEST
        if (t < fg_test_fail)                    /* (a draw failed: each draw's numbers are its own, sg_rng of t) */
            continue;
#endif
        int n = fg_draw(&w, sc, L, sg_rng(p->seed[0], (uint32_t)t, FG_SALT_SUBJ), out);
        if (n)
            return n;
    }
#ifdef FG_TEST
    fg_test_fallbacks++;
#endif
    return fg_fallback(L, out);
}

/* ----------------------------------------------------------------------------------------- the harmonisation --- */
/* the root motion's weight from a chord to the next, by (next - this) mod 7: the same, up a step (IV-V), up a 3rd,
 * a 5th down (ii-V, V-I: the strongest), a 5th up, a 3rd down (I-vi), a step down */
static const uint8_t FG_RM[7] = {1, 3, 1, 6, 2, 3, 1};
void fg_harmonise(const fg_par_t *p, const fg_ev_t *subj, int n, uint8_t chords[4])
{
    fg_line_t ln, hm;
    int sc = fg_sc(p->scale), psc = fg_psc(sc), h = 2 * fg_theme_bars(p);
    fg_line(&ln, sc);
    fg_line(&hm, psc);
    uint32_t r = sg_rng(p->seed[0], 0, FG_SALT_HARM);
    n = n < 0 ? 0 : n > FG_NEV ? FG_NEV : n;
    for (int i = 0; i < 4; i++)
        chords[i] = 0;
    chords[h - 2] = (uint8_t)(4 | (fg_vclash(sc) >= 0 ? FG_CH_ALT : 0));
    for (int i = h - 3; i > 0; i--) {            /* (L 2: chords[0] stays I, the theme opens on the tonic; T2 fix 1) */
        int s = -1;                              /* the structural note's pitch class: the first note in the half-bar */
        for (int k = n - 1; k >= 0; k--)         /* (sounding on its first sixteenth, else starting in it) */
            if (subj[k].step < 8 * i + 8 && subj[k].step + subj[k].len > 8 * i)
                s = fg_pc(fg_semi(&ln, fg_deg(&subj[k])));
        uint8_t w[7];
        for (int c = 0; c < 7; c++) {
            unsigned t = fg_triad(&hm, c);
            w[c] = (uint8_t)(t && (s < 0 || (t >> s & 1u)) ? FG_RM[((chords[i + 1] & FG_CH_DEG) - c + 7) % 7] : 0);
        }
        int c = fg_pickw(w, 7, genrng_next(&r), 0);
        chords[i] = (uint8_t)(c < 0 ? 0 : c);
    }
}

/* -------------------------------------------------------------------------------------------------- the answer --- */
int fg_answer(const fg_par_t *p, const fg_ev_t *subj, int n, fg_ev_t out[FG_NEV])
{
    fg_line_t ln;
    int sc = fg_sc(p->scale);
    fg_line(&ln, sc);
    int shift = fg_shift(&ln), head;
    n = n < 0 ? 0 : n > FG_NEV ? FG_NEV : n;
    head = fg_head(sc, subj, n);
    for (int i = 0; i < n; i++) {
        int a = fg_ans(subj, i, head, shift);
        out[i] = subj[i];
        out[i].deg_off = (uint8_t)(FG_DEG0 + a);
        out[i].alt = sc == FG_MIN && fg_m7(a) == 5; /* (natural minor: the dominant's own 2nd, A over C; T2 fix 1) */
    }
    return n;
}

/* --------------------------------------------------------------------- Task 3: the scorer, the countersubject --- */
#ifdef FG_TEST
int fg_test_cs_forms = 3;
#define FG_CS_FORMS fg_test_cs_forms
#else
#define FG_CS_FORMS 3
#endif
#ifdef FG_STATS
fg_stats_t fg_stats;
#define FG_ST(f) (fg_stats.f++)
#else
#define FG_ST(f) ((void)0)
#endif
/* the registers, MIDI (fugue.h: S A T B) */
static const uint8_t FG_REG[4][2] = {{60, 81}, {53, 74}, {45, 67}, {36, 60}};
/* the rhythm cells, a half-bar each (bit k: an onset on its k-th sixteenth; each opens the half-bar): a half note,
 * quarters, 8th 8th quarter, quarter 8th 8th, 8ths, 8th 16th 16th 8th 8th, 8th 8th 16ths, 16ths */
static const uint8_t FG_CELL[8] = {0x01, 0x11, 0x15, 0x51, 0x55, 0x5D, 0xF5, 0xFF};
/* a free voice's activity (onsets a half-bar) at BUSY mid and entropy 0, by voice */
static const uint8_t FG_ACT[4] = {4, 3, 3, 2};

int fg_theme_w(int s) { return s >= 80 ? FG_TW_EXACT : s * 64 / 5; }   /* (4 s / 80 units, q8) */
unsigned fg_chord_pcs(const fg_par_t *p, int chord, int sh)
{
    fg_line_t h;
    int sc = fg_sc(p->scale), k = p->key % 12, a = chord & FG_CH_ALT && !sh, i = !(chord & (int)FG_CH_DEG);
    int cl = i ? 3 : fg_vclash(sc);                 /* (Task 7: FG_CH_ALT on I is the Picardy third, 3 -> 4) */
    fg_line(&h, fg_psc(sc));
    unsigned t = a ? i ? 0x91u : fg_vtri(sc) : fg_triad(&h, ((chord & (int)FG_CH_DEG) + sh % 7 + 7) % 7);
    t = ((t << k) | (t >> (12 - k))) & 0xFFFu;
    return a && cl >= 0 ? t | (unsigned)(fg_pc(cl + k) + 1) << 12 : t;
}
/* the degree at or under rel semitones over the tonic. T8 fix 3 (the re-review's I-3), x: rel is a sounding pitch (the
 * carry, the note before), read as its own degree where it is altered: off the scale, the degree below raised, or 2
 * semitones over it (a seven-note scale's 3-semitone step: harmonic minor's b7, pitch class 10) the degree above lowered.
 * (x 0: the register's reading, a line's start without a carry) */
static int fg_pdeg(const fg_line_t *l, int rel, int x)
{
    int o = rel >= 0 ? rel / 12 : -((11 - rel) / 12), pc = rel - 12 * o, k = 0;
    while (k + 1 < l->n && l->pc[k + 1] <= pc)
        k++;
    return o * l->n + k + (x && l->n == 7 && pc - l->pc[k] == 2);
}
static int fg_iv(int a, int b) { return (a > b ? a - b : b - a) % 12; }
/* T8 fix 3 (the re-review's I-1): pitch q in voice w->v over the onset's sixteenths (w->t, w->len) makes a cross
 * relation: its other melodic-minor form (pitch classes 8 <-> 9, 10 <-> 11 over the tonic) sounds there in a placed
 * voice. x: q is an accidental (fg_bend), so any such note counts, and the chord's tones (c->ch) too; else only another
 * voice's accidentals (c->am: the free voices and the lines placed after one are costed off the other form, at every
 * sixteenth). Out of line: the frames */
static __attribute__((noinline)) int fg_xr(const fg_scr_t *w, const fg_ctx_t *c, int q, int x)
{
    int r = fg_pc(q - w->base), o = fg_pc(w->base + (r ^ 1)), t = w->t, e = t + w->len - 1;
    if (r < 8 || (x && (c->ch[t >> 3] | c->ch[e >> 3]) >> o & 1u))
        return r >= 8;
    for (int u = 0; u < 4; u++) {
        unsigned m = x ? 0xFFFFu : c->am[u];
        for (int k = t; k <= e && u != w->v && c->placed >> u & 1; k++)
            if (m >> k & 1u && c->pitch[u][k] && fg_pc(c->pitch[u][k]) == o)
                return 1;
    }
    return 0;
}
#define FG_DIS 0xC46u                 /* the dissonances mod 12 (bit): 2nds, the tritone, 7ths (the 4th: fg_low) */
/* whether a or b (sounding at sixteenth k) is the lowest note of the voices in mask there */
static int fg_low(const fg_ctx_t *c, int mask, int k, int a, int b)
{
    int m = a < b ? a : b;
    for (int u = 0; u < 4; u++)
        if (mask >> u & 1 && c->pitch[u][k] && c->pitch[u][k] < m)
            return 0;
    return 1;
}
/* The rules' cost (fugue.h) of pitch p, degree d, in voice v over sixteenths w->t .. + w->len, its pitch a sixteenth
 * before pp (0 none), against the voices in mask of c. w->tie: p is the note before held on (no attack: no move, no
 * attack's checks); w->xt: p is the target's own note (no chord rules: the theme is the harmony's); w->cq: the
 * countersubject's pitch before, per form. A non-chord tone on a beat costs 16 units here; a half-bar downbeat's is hard by fg_costs */
static __attribute__((noinline)) int fg_cost(const fg_scr_t *w, const fg_ctx_t *c, int mask, int v, int p, int pp,
                                             int d)
{
    int s = w->s, hw = s >= 50 ? FG_HARD : 128 * s / 100, hard = 0, p8 = 0, soft = 0, t = w->t, at = !w->tie;
    int mv = p - pp, dd = d - w->d, a = mv < 0 ? -mv : mv, st = dd == 1 || dd == -1, pc = fg_pc(p);
    int lt = fg_pc(p - w->base) == 11, e = t + w->len - 1;
    unsigned ch = w->xt ? 0u : c->ch[t >> 3], c2 = w->xt ? 0u : c->ch[e >> 3], nct = ch && !(ch >> pc & 1u);
    hard = (int)(ch >> 12) == pc + 1 || (int)(c2 >> 12) == pc + 1;    /* the raised V's clashing tone, held or not */
    if (w->xa || (c->am[0] | c->am[1] | c->am[2] | c->am[3]))         /* (T8 fix 3: a cross relation; w->xa: p is an
                                                                       * accidental) */
        hard += fg_xr(w, c, p, w->xa);
    if (at) {
        if (pp) {                                   /* the line's own move; the obligation */
            hard += fg_ivx(w->ln.n == 7, mv, dd);
            hard += w->ob == 2 ? !st : w->ob && dd != w->ob;
            soft = (a == 0) + (a > 4 ? (a - 3) >> 1 : 0) + (st && dd * w->run >= 4 ? 2 : 0);
        }
        hard += t & 3 && nct && !(pp && st);        /* a weak non-chord tone, by step */
    }
    for (int u = 0; u < 4; u++) {                  /* (at s >= 50 the first broken rule ends the count: FG_HARD) */
        if (hard && hw == FG_HARD)
            return FG_HARD;
        if (!(mask >> u & 1) || u == v)
            continue;
        const uint8_t *q = c->pitch[u];
        int q0 = t ? q[t - 1] : c->last[u], q1 = q[t], qm = q1 - q0, both = pp && q0 && at;
        if (q1 && at) {
            int i = fg_iv(p, q1);
            if (both && qm && mv && fg_iv(pp, q0) == i && (i == 0 || i == 7)) {
                if (hw == FG_HARD)
                    return FG_HARD;
                i ? hard++ : p8++;                  /* parallel 5ths, 8ves */
            } else if (both && u * v == 0 && u + v == 3 && mv * qm > 0 && (i == 0 || i == 7))
                soft += 2;                          /* direct, soprano and bass */
            soft += (u == v + 1 || v == u + 1) && u < 3 && v < 3 && (p > q1 + 12 || q1 > p + 12);   /* spacing */
            soft += q0 && (u == v - 1 ? p > q0 : u == v + 1 && p < q0);       /* overlap */
            soft -= both && (u == 3 || c->theme >> u & 1) && mv * qm < 0;     /* contrary motion */
        }
        for (int k = t; k <= e; k++) {              /* crossing; doubled leading tones; strong dissonances */
            int x = q[k], i, ak;
            if (!x)
                continue;
            if ((hard += u < v ? x < p : x > p) && hw == FG_HARD)
                return FG_HARD;
            if (!(lt || !(k & 3)))
                continue;
            ak = (k == t && at) || c->on[u] >> k & 1u;
            hard += lt && ak && fg_pc(x - w->base) == 11;
            if (!(k & 3) && ak) {
                i = fg_iv(p, x);
                hard += FG_DIS >> i & 1u || (i == 5 && fg_low(c, mask, k, p, x));
            }
        }
    }
    if (hard && hw == FG_HARD)
        return FG_HARD;
    if (soft < 0 && hard + p8)                      /* (a bonus never takes a broken rule under FG_HARD) */
        soft = 0;
    return hard * hw + p8 * (hw > 16 ? hw : 16) + (!(t & 3) && nct ? (hw == FG_HARD ? 256 : hw) : 0) +
           soft * s * 4 / 25;
}
/* the pitch of degree d (alt: raised) in the line, and in the countersubject's form f (the answer's: natural minor's
 * degree 5 raised, as fg_answer's real part) */
static int fg_dp(const fg_scr_t *w, int d, int alt) { return w->base + fg_semi(&w->ln, d) + alt; }
static int fg_cp(const fg_scr_t *w, int d, int f) { return fg_dp(w, d, f && w->ra && fg_m7(d) == 5); }
/* candidate degree d's cost (alt: raised; a target's). The countersubject's: the worst of the subject's form and the
 * answer's (+w->sh degrees), each as written (above the theme in slot 2: voice 1) and an octave down (below it: voice
 * 3); a form at FG_HARD or more ends the count */
static int fg_ccost(const fg_scr_t *w, const fg_ctx_t *c, int d, int alt)
{
    if (!w->cs) {
        int p = fg_dp(w, d, alt);
        return fg_cost(w, c, c->placed, w->v, p, w->tie ? p : w->pp, d);
    }
    int m = -0x7FFF;
    for (int f = 0; f < 2; f++)
        if (FG_CS_FORMS >> f & 1)
            for (int b = 0; b < 2; b++) {
                int sh = f ? w->sh : 0, p = fg_cp(w, d + sh, f) - 12 * b;
                int pp = w->tie ? p : w->cq[f] ? w->cq[f] - 12 * b : 0;
                int x = fg_cost(w, &w->cx[f], 4, 1 + 2 * b, p, pp, d);
                if ((m = x > m ? x : m) >= FG_HARD)
                    return m;
            }
    return m;
}
/* whether pitch q is a non-chord tone of chord ch (fg_ctx_t.ch; 0: any note is a chord tone) */
static int fg_nct(unsigned ch, int q) { return ch && !(ch >> fg_pc(q) & 1u); }
/* every candidate's cost (fg_ccost, the target's weight) and two penalties: a note that binds the next one (a leap of a
 * 4th or more, a weak non-chord tone: as fg_run sets w->ob) when w->nob asks (a re-pick; the bar's last onset), 2
 * FG_HARD at s >= 50, else a hard rule's cost; a half-bar downbeat's non-chord tone (in either form, the
 * countersubject's; not the target's own note), 2 FG_HARD at s >= 50, those candidates in w->pd (relax drops it) */
static __attribute__((noinline)) void fg_costs(fg_scr_t *w, const fg_ctx_t *c, int nc)
{
    int t = w->t, hw = w->s >= 50 ? 2 * FG_HARD : 128 * w->s / 100;   /* (twice: a bonus never takes it under) */
    unsigned ch = c->ch[t >> 3];
    for (int f = 0; f < 2; f++)
        w->cq[f] = (uint8_t)(w->cs && w->pp ? fg_cp(w, w->d + (f ? w->sh : 0), f) : 0);
    w->pd = 0, w->xm = 0;
    for (int j = 0; j < nc; j++) {
        int tg = w->tgt && j == nc - 1, d = w->cd[j], a, x, bd = 0, db = 0;
        w->xa = (uint8_t)(w->ac && d == w->d && w->pp);   /* (T8 fix 3: the last note's degree in its accidental,
                                                     * w->ac, the voice's accidental state: as in notation it holds for
                                                     * the later onsets of that degree while the voice sounds, a weighted
                                                     * target's too; another degree or a rest ends it) */
        if (tg && w->xa)
            w->ta = w->ac;
        w->xm |= (uint16_t)(w->xa << j), a = tg ? w->ta : w->xa ? w->ac : w->ca >> j & 1;
        if (w->nob || !(t & 7)) {                   /* (the penalties' onsets only) */
            int q = fg_dp(w, d, a), mv = w->pp ? q - w->pp : 0;
            bd = (!w->nl && (mv >= 5 || mv <= -5)) || (t & 3 && fg_nct(ch, q));
            db = !(t & 7) && !tg && w->s >= 50 && ((FG_CS_FORMS & 1 && fg_nct(ch, q)) ||
                 (w->cs && FG_CS_FORMS >> 1 && fg_nct(w->cx[1].ch[t >> 3], fg_cp(w, d + w->sh, 1))));
        }
        w->xt = (uint8_t)tg;
        x = fg_ccost(w, c, d, a) + (w->tgt && !tg && w->tw > 0 ? w->tw >> 4 : 0) + (bd && w->nob ? hw : 0) +
            (db ? 2 * FG_HARD : 0);                 /* (T8 fix 1: FG_TW_EXACT's -1 weighs nothing: FG_EV_MOVED) */
        w->pd |= (uint16_t)(db << j);
        w->cost[j] = (int16_t)(x > 0x7FFF ? 0x7FFF : x);
    }
    w->xt = 0, w->xa = 0;
}
/* the pick: the least cost, then uniform within it + e / 10 units; -1 at a dead end. (At s >= 50 a candidate under
 * FG_HARD costs at most about 33 units and the window is 10: one at FG_HARD or more is never in it) */
static int fg_pick(const fg_scr_t *w, int nc, int e, uint32_t *r)
{
    int m = 0x7FFF, n = 0, j;
    for (j = 0; j < nc; j++)
        m = w->cost[j] < m ? w->cost[j] : m;
    if (m >= FG_HARD)
        return -1;
    m += e * 8 / 5;
    for (j = 0; j < nc; j++)
        n += w->cost[j] <= m;
    n = (int)(genrng_next(r) % (uint32_t)n);
    for (j = 0; j < nc; j++)
        if (w->cost[j] <= m && n-- == 0)
            break;
    return j;
}
/* a half-bar's cell: its 8 onsets nearest activity a with the least overlap with the onsets fx (ties by r) */
static unsigned fg_cell(unsigned fx, int a, uint32_t *r)
{
    int best = 0x7FFF, n = 0, pick = 0;
    for (int j = 0; j < 8; j++) {
        unsigned c = FG_CELL[j], o = c & fx;
        int act = 0, ov = 0, x;
        for (; c; c &= c - 1)
            act++;
        for (; o; o &= o - 1)
            ov++;
        x = 2 * (act > a ? act - a : a - act) + 3 * ov;
        if (x < best)
            best = x, n = 0;
        if (x == best && genrng_next(r) % (uint32_t)++n == 0)
            pick = j;
    }
    return FG_CELL[pick];
}
/* fg_ev_t.alt bit 3, in a target only (T8 fix 1, the review's Important: a middle entry's moved or inverted theme,
 * and its countersubject, made augmented 2nds in harmonic minor, tritones in every scale, which the exposition's
 * subject and answer never have): a moved line's note after its first, exact (FG_TW_EXACT, FG_EV_HEAD) only where its
 * move from the pitch sounding before it keeps the interval rules (fg_ivx, the subject's own); where it does not it
 * bends, as fg_cseq's episode model does: it is costed, so the hard rule that move breaks keeps the target out, and the
 * least-cost legal candidate stands (FG_TW_EXACT's weight puts nothing on the others: fg_costs; -1 >> 4 would take a
 * hard one under FG_HARD). The line's first note's (FG_EV_FIRST) move is never checked (T8 fix 3: a cross relation is,
 * fg_bend), and where it is exact the carry into
 * it is cut (no move, obligation or run from the line before: as after a rest): that carry is another line's, which
 * BUSY changes, and an entry is the same at every BUSY (t_busy_density), its bent notes' costs included */
#define FG_EV_MOVED 8u
#define FG_EV_FIRST 16u
/* T8 fix 2 (the re-review's Important, the controller's ruling: the bend kept the rule, not the subject), T8 fix 3 (the
 * second re-review, the controller's ruling: the alteration is per-voice accidental state, judged in its context). A
 * moved line's note (FG_EV_MOVED, e: its target), or its first (FG_EV_FIRST: the carry cut, checked for a cross relation
 * only). The pitch sounding before it is w->pp, or at the bar line the real carry (c->last: fg_vbegin drops a carry the
 * register cannot reach, a countersubject's set above its voice's register), read as its own degree (fg_pdeg: a lowered
 * note too). In natural and harmonic minor a 6th or a 7th has two melodic-minor forms (pitch classes 8 <-> 9, 10 <-> 11
 * over the tonic), a semitone apart. In order:
 *  - the note before is this degree in its other form: that accidental holds (as in notation; a held note ties through
 *    the bar line in it), where it makes no cross relation (fg_xr: the chord's tones and every voice sounding over the
 *    note's span);
 *  - else the target stands where its move keeps the interval rules (fg_ivx) and it makes no cross relation against
 *    another voice's accidental;
 *  - else the other form (b7 for a #7, natural 6 for a b6, and back: the move keeps its direction, every move fg_ivx
 *    forbids being 3 semitones or more, and the note its degree) where its move keeps the interval rules and it makes no
 *    cross relation (as the first).
 * Each is exact (1; w->ta the note's alteration, -1 lowered: harmonic minor's b7; an accidental where it is not the
 * target's own: fg_run's out marks it FG_EV_ACC, and the voice keeps it, w->ac). Else 0: the note bends, costed by the
 * scorer from that pitch (w->pp, w->d), with the distance from the target's pitch and a move against its direction
 * costed too (w->bq, fg_bcost), so the nearest legal pitch the subject's way stands. fg_run's out marks a lowered note
 * FG_EV_LOW (fg_ea reads an event's semitone) */
#define FG_EV_LOW 2u                  /* (fg_run's out only; FG_EV_HEAD's bit, which only a target holds: fugue.h fg_ev_t) */
#define FG_EV_ACC 8u                  /* (fg_run's out only, T8 fix 3: an accidental; FG_EV_MOVED's bit, a target's) */
static int fg_ea(unsigned alt) { return (int)(alt & 1u) - (int)(alt >> 1 & 1u); }
#ifdef FG_TEST
long fg_test_acc[4];
#define FG_TA(i) (fg_test_acc[i]++)
#else
#define FG_TA(i) ((void)0)
#endif
static __attribute__((noinline)) int fg_bend(fg_scr_t *w, const fg_ctx_t *c, const fg_ev_t *e, int t)
{
    int d = fg_deg(e), a = e->alt & 1, pp = w->pp, dp = w->d, q = fg_dp(w, d, a), m = fg_m7(d), r;
    int mi = w->ln.n == 7 && w->ln.pc[1] == 2 && w->ln.pc[5] == 8 && m >= 5 && w->ln.pc[m] + a < 12;   /* (the minors'
                                                     * 6th or 7th; pc[m] is in the array whatever the scale) */
    if (e->alt & FG_EV_FIRST)
        pp = 0, dp = d;
    else if (!pp && !t && c->last[w->v])            /* (the bar line: the real carry) */
        pp = c->last[w->v], dp = fg_pdeg(&w->ln, pp - w->base, 1);
    r = pp && d == dp ? pp - q : 0;
    if (!mi || (r != 1 && r != -1)) {               /* (no accidental before on this degree: the target, else its other
                                                     * form, not where the note before is the degree: a chromatic move) */
        if (!(pp && fg_ivx(w->ln.n == 7, q - pp, d - dp)) && !fg_xr(w, c, q, 0))
            return 1;
        r = (w->ln.pc[m] + a) & 1 ? -1 : 1;
        if (!mi || (pp && (d == dp || fg_ivx(1, q + r - pp, d - dp))))
            goto bend;
    }
    if (!fg_xr(w, c, q + r, 1))                     /* (the accidental held, q + r == pp, or the other form) */
        return FG_TA(q + r != pp), w->ta = (int8_t)(a + r), 1;
    if (q + r == pp)                                /* (the bend: the degree's other form stays out, w->ac) */
        w->ac = (int8_t)(a + r);
bend:
    FG_TA(2);
#ifdef FG_TEST
    fg_test_acc[3] += !(pp && fg_ivx(w->ln.n == 7, q - pp, d - dp));   /* (a bend for a cross relation alone) */
#endif
    w->pp = (uint8_t)pp, w->d = (int8_t)dp, w->bq = (uint8_t)q;
    return 0;
}
/* a bend's candidates (fg_bend): each one costs 16 units a semitone off the target's pitch w->bq and 128 more for a move
 * against the target's (or a repeat), a legal one under FG_HARD (T8 fix 3: a hard one too, so relax, which takes a
 * downbeat's chord tone back under it, keeps the terms); the target, the last, out (it breaks a rule, or crosses) */
static __attribute__((noinline)) void fg_bcost(fg_scr_t *w, int nc)
{
    int up = w->bq > w->pp;
    for (int j = 0; j < nc - 1; j++) {
        int q = fg_dp(w, w->cd[j], w->xm >> j & 1 ? w->ac : w->ca >> j & 1), x = w->cost[j], dq = q - w->bq;
        x += 16 * (dq < 0 ? -dq : dq) + ((q > w->pp) != up || q == w->pp ? 128 : 0);
        w->cost[j] = (int16_t)(w->cost[j] < FG_HARD && x >= FG_HARD ? FG_HARD - 1 : x > 0x7FFF ? 0x7FFF : x);
    }
    w->cost[nc - 1] = 0x7FFF;
}
/* The line over the bar's onsets `on` (a target's notes tg at their steps), from w's state (d, pp, ob, run): its events
 * (steps + t0) into out, their count. A dead end (fugue.h): re-pick the note before when it bound this onset
 * (once an onset), split a note of a beat or more in two, relax a half-bar downbeat's chord
 * tone, tie, rest. The state before the last note: w->bs (x: none known). c: the bar's context (the countersubject's:
 * w->cx[0], the subject's form, whose chords its own rules read; its clash nibble is not read there). A candidate's
 * pitch is fg_dp(w, d, a) in both cases: the countersubject has no raised candidate and no target (a is 0).
 * Resumable (fugue Task 5b, the interrupt's slices): the walk's state is w->rs (fg_rbegin starts it), and a call walks
 * onsets while the walk's work (rs.wk) is under lim (fugue.h FG_WK_*: FG_WK_ALL to the line's end), the next call on
 * from there. Any number of calls give exactly one call's line. The count so far (rs.tok: FG_RS_TOK while the line goes
 * on); -1 when no line was begun */
static void fg_rbegin(fg_scr_t *w, unsigned on, int t0, int base)
{
    fg_rs_t *rs = &w->rs;
    rs->on = (uint16_t)on, rs->t0 = (uint8_t)t0, rs->base = (uint8_t)base, rs->t = 0, rs->n = 0, rs->end = 0;
    rs->bk = -1, rs->rp = 0, rs->wk = 0, rs->tok = FG_RS_TOK, w->bs.x = 1;
}
static __attribute__((noinline)) int fg_run(fg_scr_t *w, const fg_ctx_t *c, const fg_ev_t *tg, int nt, int tw,
                                            fg_ev_t *out, int lim)
{
    fg_rs_t *rs = &w->rs;
    if (rs->tok != FG_RS_TOK)
        return -1;
    unsigned on = rs->on;
    uint32_t *r = &rs->r;
    int t0 = rs->t0, t = rs->t > 16 ? 16 : rs->t, n = rs->n > t ? t : rs->n, end = rs->end > 16 ? 16 : rs->end;
    int bk = rs->bk, rp = rs->rp;                   /* bk: the last onset a re-pick left; rp: this onset is one */
    for (; t < 16; t++) {
        if (!(on >> t & 1u))
            continue;
        if (rs->wk >= lim)                          /* (this call's share done: the next goes on from this onset) */
            break;
        int len = 1, ti = -1, nc = 0, k, ex, cl = w->cs ? 0 : c->ch[t >> 3] >> 12;
        while (t + len < 16 && !(on >> (t + len) & 1u))
            len++;
        for (int i = nt - 1; i >= 0; i--)
            if (tg[i].step == t)
                ti = i;
        if (ti >= 0 && tg[ti].len && tg[ti].len < len)
            len = tg[ti].len;
        if (end < t)                                /* (after a gap: nothing sounding, nothing due; w->ac is read with
                                                     * w->pp only) */
            w->pp = 0, w->ob = 0;
        w->t = (uint8_t)t, w->len = (uint8_t)len, w->tgt = ti >= 0, w->ca = 0;
        for (int j = -4; j <= 4; j++) {             /* the candidates (the raised V's tone for its clashing one) */
            int d = w->d + j, q = fg_dp(w, d, 0), ra = cl && fg_pc(q) == cl - 1;
            q += ra;
            if ((!w->pp || (q <= w->pp + 7 && q + 7 >= w->pp)) && q >= w->lo && q <= w->hi)
                w->ca |= (uint16_t)(ra << nc), w->cd[nc++] = (int8_t)d;
        }
        if (ti >= 0)
            w->cd[nc++] = (int8_t)fg_deg(&tg[ti]), w->ta = tg[ti].alt & 1u;
        w->nob = (uint8_t)(rp || !(on >> t >> 1));  /* a re-pick, the bar's last onset: a note that binds nothing */
        ex = ti >= 0 && (tw < 0 || (tg[ti].alt & FG_EV_HEAD && w->s >= 50));
        w->bq = 0;
        if (ex && tg[ti].alt & (FG_EV_MOVED | FG_EV_FIRST))   /* (T8 fix 1: a moved line's note bends where its move
                                                     * breaks an interval rule; fix 2: its melodic-minor form first;
                                                     * fix 3: an accidental held, no cross relation: fg_bend) */
            ex = fg_bend(w, c, &tg[ti], t);
        if (ex && tg[ti].alt & FG_EV_FIRST)
            w->pp = 0, w->ob = 0, w->run = 0, w->d = (int8_t)fg_deg(&tg[ti]);
        if (!ex)                                    /* (fugue T6b: an exact note is not costed, its costs unread) */
            fg_costs(w, c, nc);
        else                                        /* (T8 fix 3: an accidental, fg_bend's) */
            w->xm = (uint16_t)((w->ta != (tg[ti].alt & 1)) << (nc - 1));
        if (w->bq)
            fg_bcost(w, nc);
        k = rs->wk + (w->s >= 50 ? 1 : 2 + (len >> 2));   /* (an onset tried: costed once; under 50 every rule's loop
                                                           * runs) */
        rs->wk = (uint8_t)(k < FG_WK_ALL ? k : FG_WK_ALL - 1);
        if (ex)
            k = nc - 1;                             /* exact: placed whatever it costs */
        else {
            FG_ST(onsets);
            if ((k = fg_pick(w, nc, ti >= 0 ? 0 : w->e, r)) < 0)
                FG_ST(dead);
        }
        w->nob = 0;
        rp = 0;
        if (k < 0 && w->ob && n && end == t && t > bk && !w->bs.x) {   /* re-pick the note that bound this one */
            FG_ST(back);
            bk = t, t = out[--n].step - t0 - 1, rp = 1, end = w->bs.end;
            w->d = w->bs.d, w->ob = w->bs.ob, w->run = w->bs.run, w->pp = w->bs.pp, w->bs.x = 1;
            continue;
        }
        if (k < 0 && len >= 4 && ti < 0) {          /* split: a note that fits nowhere whole, as two halves */
            FG_ST(split);
            on |= 1u << (t + (len >> 1)), t--;
            continue;
        }
        if (k < 0 && w->pd && !ex) {               /* relax: the downbeat's chord tone a cost */
            for (int j = 0; j < nc; j++)
                w->cost[j] = (int16_t)(w->cost[j] - (w->pd >> j & 1u ? 2 * FG_HARD : 0));
            if ((k = fg_pick(w, nc, 0, r)) >= 0)
                FG_ST(relax);
        }
        if (k < 0) {
            if (n && end == t) {                    /* tie: the note before held on */
                w->tie = 1, w->xa = (uint8_t)(out[n - 1].alt >> 3 & 1u);   /* (T8 fix 3: an accidental held on) */
                int x = fg_ccost(w, c, w->d, fg_ea(out[n - 1].alt));
                w->tie = 0, w->xa = 0;
                if (x < FG_HARD) {
                    FG_ST(tie);
                    out[n - 1].len = (uint8_t)(out[n - 1].len + len), end = t + len;
                    continue;
                }
            }
            FG_ST(rest);                            /* rest */
            continue;
        }
        int d = w->cd[k], ac = w->xm >> k & 1, a = w->tgt && k == nc - 1 ? w->ta : ac ? w->ac : w->ca >> k & 1;
                                                    /* (T8 fix 3, ac: an accidental, fg_bend's or repeated) */
        int q = w->cs ? fg_cp(w, d, 0) : fg_dp(w, d, a);
        int mv = w->pp ? q - w->pp : 0, dd = d - w->d;
        unsigned ch = c->ch[t >> 3];
        w->bs.d = w->d, w->bs.ob = w->ob, w->bs.run = w->run, w->bs.pp = w->pp, w->bs.end = (uint8_t)end;
        w->ac = (int8_t)(ac ? a : 0);               /* (a re-pick does not restore it: the removed note's is the one
                                                     * before it where that note repeated an accidental. It is lost
                                                     * only where a costed note of another degree followed an exact
                                                     * accidental and is re-picked: none in the probes) */
        w->bs.x = (uint8_t)ex;
        w->ob = (int8_t)(w->nl ? 0 : mv >= 5 ? -1 : mv <= -5 ? 1 : t & 3 && ch && !(ch >> fg_pc(q) & 1u) ? 2 : 0);
        w->run = (int8_t)(dd == 1 || dd == -1 ? (dd * w->run > 0 ? w->run + dd : dd) : 0);
        w->d = (int8_t)d, w->pp = (uint8_t)q, end = t + len;
        out[n].step = (uint8_t)(t0 + t), out[n].len = (uint8_t)len, out[n].deg_off = (uint8_t)(FG_DEG0 + d);
        out[n++].alt = (uint8_t)((a < 0 ? FG_EV_LOW : (unsigned)a) | (unsigned)ac << 3);   /* (FG_EV_ACC) */
    }
    if (t < 16) {                                   /* (the share done: the walk goes on at the next call) */
        rs->on = (uint16_t)on, rs->t = (int8_t)t, rs->n = (uint8_t)n, rs->end = (uint8_t)end, rs->bk = (int8_t)bk;
        rs->rp = (uint8_t)rp;
        return n;
    }
    rs->tok = 0;
    if (end < 16)
        w->pp = 0, w->ob = 0;
    w->last = w->pp, w->obo = w->ob;
    return n;
}
/* w's line and rules for p (Strictness s) */
static void fg_wset(fg_scr_t *w, const fg_par_t *p, int s)
{
    fg_line(&w->ln, fg_sc(p->scale));
    w->base = (uint8_t)(60 + p->key % 12), w->s = (uint8_t)(s > 100 ? 100 : s), w->nob = w->tie = w->xt = 0, w->run = 0;
    w->nl = 0, w->ac = 0, w->xa = 0;
    w->sh = (uint8_t)fg_shift(&w->ln);
}
/* fg_voice_line's start: w set for voice v's line (its draws in w->rs.r, keyed on key: the bar, Task 7 its place in
 * its section), the rhythm, the walk begun. fm (Task 7): half-bar h gets a free cell (bit h) or a single onset on its
 * first sixteenth, held (bit 2 + h); a theme's 0, a free voice's 3 */
static __attribute__((noinline)) void fg_vbegin(const fg_par_t *p, int v, int key, const fg_ctx_t *c, fg_scr_t *w,
                                                const fg_ev_t *tg, int nt, int tw, int fm)
{
    int o = p->oct[v & 3], b = p->busy[v & 3];
    uint32_t *r = &w->rs.r;
    unsigned on = 0, fx = 0;
    *r = sg_rng(p->seed[v & 3], (uint32_t)key, FG_SALT_LINE);
    v &= 3, o = o < -1 ? -1 : o > 1 ? 1 : o, b = b < 1 || b > 3 ? 2 : b;   /* (nt: the caller's, 0..16) */
    fg_wset(w, p, p->strict);
    w->v = (uint8_t)v, w->cs = 0, w->e = (uint8_t)(p->ent[v] > 100 ? 100 : p->ent[v]);
    w->lo = (uint8_t)(FG_REG[v][0] + 12 * o), w->hi = (uint8_t)(FG_REG[v][1] + 12 * o);
    w->tw = (int16_t)(tw > 0x7FF0 ? 0x7FF0 : tw < 0 ? -1 : tw);
    w->pp = c->last[v], w->ob = c->oblig[v];
    if (w->pp + 7 < w->lo || w->pp > w->hi + 7)  /* (a carry no pitch of the register can reach: none; FS2) */
        w->pp = 0, w->ob = 0;
    w->d = (int8_t)fg_pdeg(&w->ln, (w->pp ? w->pp : (w->lo + w->hi) / 2) - w->base, w->pp);
    for (int i = 0; i < nt; i++)
        on |= tg[i].step < 16 ? 1u << tg[i].step : 0u;
    for (int u = 0; u < 4; u++)
        fx |= c->placed >> u & 1 ? c->on[u] : 0u;
    for (int h = 0; h < 2; h++)                     /* a free voice's cells (Task 7: a half-bar's, by fm) */
        if (fm >> h & 1)
            on |= fg_cell(fx >> 8 * h & 255u, FG_ACT[v] + 2 * (b - 2) + w->e / 50, r) << 8 * h;
        else if (fm >> (2 + h) & 1)
            on |= 1u << 8 * h;
    fg_rbegin(w, on, 0, 0);
}
int fg_voice_line(const fg_par_t *p, int v, int bar, const fg_ctx_t *c, fg_scr_t *w, const fg_ev_t *tg, int nt,
                  int tw, fg_ev_t out[16])
{
    nt = tg ? nt < 0 ? 0 : nt > 16 ? 16 : nt : 0;
    fg_vbegin(p, v, bar, c, w, tg, nt, tw, nt ? 0 : 3);
    return fg_run(w, c, tg, nt, tw, out, FG_WK_ALL);
}
#ifdef FG_TEST
int fg_test_cost(const fg_par_t *p, int v, const fg_ctx_t *c, fg_scr_t *w, int t, int len, int pp, int dp, int run,
                 int d)
{
    fg_wset(w, p, p->strict);
    w->v = (uint8_t)(v & 3), w->cs = 0, w->t = (uint8_t)t, w->len = (uint8_t)len, w->pp = (uint8_t)pp;
    w->d = (int8_t)dp, w->run = (int8_t)run, w->ob = 0;
    return fg_cost(w, c, c->placed, v & 3, fg_dp(w, d, 0), pp, d);
}
#endif
/* form f's theme (e, n) in bar b into the countersubject's context, slot 2: its sounding pitches, onsets, the pitch
 * before the bar, the chords (ch: the subject's, at the answer +4 degrees) */
static __attribute__((noinline)) void fg_csbar(fg_scr_t *w, const fg_par_t *p, int f, const fg_ev_t *e, int n, int b,
                                               const uint8_t *ch)
{
    fg_ctx_t *c = &w->cx[f];
    for (int k = 0; k < 16; k++)                     /* (T8 fix 3: no accidental in it) */
        c->pitch[2][k] = 0, c->am[k & 3] = 0;
    c->on[2] = 0, c->last[2] = 0, c->placed = c->theme = 4;
    for (int i = 0; i < n; i++) {
        int st = e[i].step - 16 * b, q = fg_dp(w, fg_deg(&e[i]), e[i].alt & 1);
        q = q < 1 ? 1 : q > 127 ? 127 : q;
        for (int k = st < -1 ? -1 : st; k < st + e[i].len && k < 16; k++)
            if (k < 0)
                c->last[2] = (uint8_t)q;
            else
                c->pitch[2][k] = (uint8_t)q;
        c->on[2] |= st >= 0 && st < 16 ? 1u << st : 0u;
    }
    for (int h = 0; h < 2; h++)
        c->ch[h] = (uint16_t)fg_chord_pcs(p, ch[2 * b + h], 4 * f);
}
/* the countersubject's start: w set for it (Strictness 100, entropy 0, no register, natural minor's raised answer) */
static void fg_csset(fg_scr_t *w, const fg_par_t *p, const fg_ev_t *subj, int ns)
{
    fg_wset(w, p, 100);
    w->cs = 1, w->e = 0, w->lo = 0, w->hi = 255, w->tgt = 0, w->pp = 0, w->ob = 0, w->ra = fg_sc(p->scale) == FG_MIN;
    w->d = (int8_t)((ns ? fg_deg(&subj[0]) : 0) + 2);   /* (around a third over the subject's first note) */
}
/* the countersubject's bar b begun, on from w's state (ch: the subject's harmonisation; its draws w->rs.r; base: its
 * first event's index in the caller's array): its context, its rhythm; fg_run then walks it */
static __attribute__((noinline)) void fg_csbegin(fg_scr_t *w, const fg_par_t *p, const fg_ev_t *subj, int ns,
                                                 const fg_ev_t *ans, int na, const uint8_t *ch, int b, int base)
{
    unsigned on = 0;
    fg_csbar(w, p, 0, subj, ns, b, ch);
    fg_csbar(w, p, 1, ans, na, b, ch);
    for (int h = 0; h < 2; h++)
        on |= fg_cell(w->cx[0].on[2] >> 8 * h & 255u, 4, &w->rs.r) << 8 * h;
    fg_rbegin(w, on, 16 * b, base);
}
int fg_countersubject(const fg_par_t *p, const fg_ev_t *subj, int ns, const fg_ev_t *ans, int na, fg_scr_t *w,
                      fg_ev_t out[FG_NEV])
{
    uint8_t ch[4];
    int L = fg_theme_bars(p), n = 0;
    ns = ns < 0 ? 0 : ns > FG_NEV ? FG_NEV : ns, na = na < 0 ? 0 : na > FG_NEV ? FG_NEV : na;
    fg_harmonise(p, subj, ns, ch);
    fg_csset(w, p, subj, ns);
    w->rs.r = sg_rng(p->seed[0], 0, FG_SALT_CS);
    for (int b = 0; b < L; b++) {
        fg_csbegin(w, p, subj, ns, ans, na, ch, b, n);
        n += fg_run(w, &w->cx[0], 0, 0, 0, out + n, FG_WK_ALL);
    }
    return n;
}

/* ---------------------------------------------------- Task 4: the bar table, the exposition, the slice API --- */
#define FG_EV_HELD 4u                 /* fg_ev_t.alt bit 2, in a target only: the note sounding over the bar line */
static uint32_t fg_fnv(uint32_t h, unsigned x) { return (h ^ x) * 16777619u; }
uint16_t fg_stamp(const fg_par_t *p, int bar)
{
    uint32_t h = 2166136261u;
    if (!bar)
        h = fg_fnv(fg_fnv(fg_fnv(h, p->L), p->key | (unsigned)p->scale << 8), p->vmask | (unsigned)p->seed[0] << 8);
    else
        for (int v = 0; v < 4; v++)
            h = fg_fnv(fg_fnv(h, (v ? p->seed[v] : p->strict | (unsigned)p->dev << 8) | (unsigned)p->busy[v] << 16 |
                                     (unsigned)p->ent[v] << 24), (uint8_t)p->oct[v]);
    return (uint16_t)(h ^ h >> 16);
}
int fg_score_step(fg_score_t *sc, const fg_par_t *p, int k)
{
    if (k == 0) {
        sc->L = (uint8_t)fg_theme_bars(p), sc->ns = (uint8_t)fg_subject(p, sc->subj), sc->na = sc->nc = 0;
        fg_harmonise(p, sc->subj, sc->ns, sc->harm);
        sc->order = (uint8_t)(sg_rng(p->seed[0], 0, FG_SALT_ORDER) >> 30), sc->nv = 0, sc->stamp = fg_stamp(p, 0);
        sc->fok = 0;                                /* (Task 7: the form's walk again from bar 0) */
        for (int i = 0; i < 4; i++) {
            int v = i ^ sc->order;
            if (p->vmask >> v & 1)
                sc->ord[sc->nv++] = (uint8_t)v;
            sc->last[i] = 0, sc->ob[i] = 0;
        }
    } else if (k == 1)
        sc->na = (uint8_t)fg_answer(p, sc->subj, sc->ns, sc->ans);
    else if (k >= 2 && k < FG_SC_STEPS && (k - 2 < FG_CS_NPART || sc->L == 2)) {   /* the countersubject's bar
                                                      * (k - 2) / FG_CS_NPART, part (k - 2) % FG_CS_NPART */
        fg_scr_t *w = &sc->w;
        int n, base, h = (k - 2) % FG_CS_NPART;
        if (k == 2)
            fg_csset(w, p, sc->subj, sc->ns), w->rs.r = sg_rng(p->seed[0], 0, FG_SALT_CS), sc->nc = 0;
        if (!h)                                     /* (bar 1's base at most 16: a step run again stays in the array) */
            fg_csbegin(w, p, sc->subj, sc->ns, sc->ans, sc->na, sc->harm, (k - 2) / FG_CS_NPART,
                       sc->nc > 16 ? 16 : sc->nc);
        base = w->rs.base > 16 ? 16 : w->rs.base;
        n = fg_run(w, &w->cx[0], 0, 0, 0, sc->cs + base, h == FG_CS_NPART - 1 ? FG_WK_ALL : FG_WK_CS * (h + 1));
        if (n >= 0 && w->rs.tok != FG_RS_TOK)       /* (the bar's line ended: in an early part when it was light) */
            sc->nc = (uint8_t)(base + n);
    }
    if (k < 0 || k >= FG_SC_STEPS)
        return FG_SC_STEPS;
    for (k++; k < FG_SC_STEPS; k++)                 /* (the next step with work: fugue T6b) */
        if (k < 2 || (((k - 2) % FG_CS_NPART == 0 || sc->w.rs.tok == FG_RS_TOK) && (k - 2 < FG_CS_NPART || sc->L == 2)))
            break;
    return k;
}
void fg_score_init(fg_score_t *sc, const fg_par_t *p)
{
    for (int k = 0; k < FG_SC_STEPS; k++)
        fg_score_step(sc, p, k);
}
/* ------------------------------------------------------------- Task 7: the form, its walk and the toss --- */
int fg_toss(const fg_par_t *p, int k) { return (int)(sg_rng(p->seed[0], (uint32_t)k, FG_SALT_DACAPO) >> 31); }
static int fg_slen(const fg_score_t *sc)     /* the cache's section's bars */
{
    return (sc->fkd == FG_SE_EXPO ? sc->nv ? sc->nv : 1 : 8) * (sc->L == 2 ? 2 : 1);
}
int fg_seek(fg_score_t *sc, const fg_par_t *p, int bar, int cap)
{
    int dv = p->dev != 0;
    bar = bar < 0 ? 0 : bar;
    if (sc->fok != FG_FOK || sc->fdv != dv || bar < sc->fb0)   /* (from bar 0: a new score, ENTRY turned, a jump back) */
        sc->fb0 = 0, sc->fk = 0, sc->fkd = (uint8_t)dv, sc->fdv = (uint8_t)dv, sc->fok = FG_FOK, sc->rk = 0;
    while (bar >= sc->fb0 + fg_slen(sc)) {
        if (cap-- <= 0)
            return 0;
        sc->fb0 = (uint16_t)(sc->fb0 + fg_slen(sc));
        if (sc->fkd == FG_SE_EXPO)                  /* (an exposition: then cycle fk) */
            sc->fkd = FG_SE_CYCLE;
        else                                        /* (cycle fk's toss: da capo, an exposition; else the next cycle) */
            sc->fkd = (uint8_t)(fg_toss(p, sc->fk) ? FG_SE_EXPO : FG_SE_CYCLE), sc->fk++;
    }
    return 1;
}
int fg_form(fg_score_t *sc, const fg_par_t *p, int bar, fg_pos_t *pos)
{
    int L = sc->L == 2 ? 2 : 1, rb;
    bar = bar < 0 ? 0 : bar > 0xFFFF ? 0xFFFF : bar;
    fg_seek(sc, p, bar, 0x7FFF);
    rb = bar - sc->fb0;
    pos->sect = sc->fkd, pos->rb = (uint16_t)rb, pos->sbar = (uint8_t)(rb % L), pos->slot = (uint8_t)(rb / L % 8);
    pos->k = sc->fk, pos->dc = (uint8_t)(sc->fkd == FG_SE_CYCLE && fg_toss(p, sc->fk));
    if (!rb || sc->rk != (uint16_t)(sc->fk + 1u))   /* (Task 8: a cycle's redraw; an exposition never reads it.
                                                     * T8 fix 1: drawn at its first bar, latched for the others) */
        fg_s16(p, sc->fk, &sc->rl), sc->rk = (uint16_t)(sc->fk + 1u);
    pos->rd = sc->rl;
    return !rb;
}
/* the bar's context (the scorer's: sc->w.cx[0]) from the voices out holds */
static __attribute__((noinline)) void fg_ctx(fg_score_t *sc, const fg_par_t *p, const fg_bar_t *b)
{
    fg_ctx_t *c = &sc->w.cx[0];
    c->theme = 0;
    for (int u = 0; u < 4; u++) {
        int q = 0, end = 0;
        c->on[u] = 0, c->last[u] = b->last[u], c->oblig[u] = b->ob[u], c->am[u] = sc->am[u];
        for (int k = 0; k < 16; k++) {
            int x = b->note[u][k];
            if (x)
                q = x & 127, end = k + b->len[u][k], c->on[u] |= (uint16_t)(x & FG_TIE ? 0u : 1u << k);
            c->pitch[u][k] = (uint8_t)(k < end ? q : 0);
        }
        c->theme |= (uint8_t)((b->role[u] == FG_RO_THEME || b->role[u] == FG_RO_ANSWER) << u);
    }
    c->placed = b->placed, c->theme &= b->placed;
    for (int h = 0; h < 2; h++)
        c->ch[h] = (uint16_t)fg_chord_pcs(p, b->ch[h], 0);
}
/* voice v placed in out: its line (targets sc->tg, nt of them, weight tw; none: free) against the bar so far; the
 * carry out of it. h: -1 the whole bar; 0 its first slice only (the context, the line begun, its onsets while the walk's
 * work is under FG_WK_V; a line that ends there is written there), 1 .. FG_NPART - 1 the next parts (on from the walk of
 * the same voice: sc->pv; nothing else; part h while the work is under FG_WK_V + h FG_WK_VN, the last the rest; the
 * notes written where the line ends) */
static int fg_ctg(fg_score_t *sc, const fg_par_t *p, const fg_pos_t *ps, int v, const fg_bar_t *out, int *tw, int *fm);
static __attribute__((noinline)) void fg_place(fg_score_t *sc, const fg_par_t *p, int bar, int v, fg_bar_t *out,
                                               int nt, int tw, int h)
{
    fg_scr_t *w = &sc->w;
    int n;
    if (h <= 0) {                                   /* (Task 7: a cycle role's targets, rhythm and weight its own:
                                                     * fg_ctg; the line's draws keyed on its place in its section) */
        fg_pos_t ps;
        int fm = nt ? 0 : 3;
        fg_form(sc, p, bar, &ps);
        if (out->role[v] >= FG_RO_SEQ)
            nt = fg_ctg(sc, p, &ps, v, out, &tw, &fm);
        fg_ctx(sc, p, out);
        fg_vbegin(p, v, (ps.sect ? 0x100 + ps.rb : ps.rb) + (out->role[v] >= FG_RO_FREE ? ps.k << 10 : 0), &w->cx[0], w,
                  sc->tg, nt, tw, fm);                  /* (fg V2, the owner's B1: a free voice's line new each cycle,
                                                         * its key the cycle's too; a theme voice's (the subject, the
                                                         * answer, the countersubject) the same every cycle) */
        sc->pnt = (uint8_t)nt, sc->ptw = (int16_t)tw;   /* (Task 7: a da capo's final chord binds nothing: the next bar
                                                         * holds it, then an exposition from its bar 0, the carry cut) */
        w->nl = (uint8_t)(ps.sect && ps.slot == 7 && ps.dc);
    } else if (sc->pv != v)
        return;
    n = fg_run(w, &w->cx[0], sc->tg, sc->pnt, sc->ptw, sc->o,
               h < 0 || h >= FG_NPART - 1 ? FG_WK_ALL : FG_WK_V + h * FG_WK_VN);
    sc->pv = (uint8_t)(w->rs.tok == FG_RS_TOK ? v : 0xFF);
    if (sc->pv == v)                                /* (the line goes on in the next part; a light one ended here:
                                                     * written now) */
        return;
    nt = sc->pnt;
    for (int i = 0; i < n; i++) {
        const fg_ev_t *e = &sc->o[i];
        int q = fg_dp(w, fg_deg(e), fg_ea(e->alt));
        q = q < 1 ? 1 : q > 127 ? 127 : q;
        out->note[v][e->step] = (uint8_t)(q | (!e->step && q == out->last[v] && nt && sc->tg[0].alt & FG_EV_HELD ?
                                               FG_TIE : 0u));
        out->len[v][e->step] = e->len;
        if (e->alt & FG_EV_ACC)                     /* (T8 fix 3: its accidentals, which the voices after it read) */
            sc->am[v] |= (uint16_t)(((1u << e->len) - 1u) << e->step);
    }
    out->placed |= (uint8_t)(1u << v), sc->last[v] = w->last, sc->ob[v] = w->obo;
}
static int fg_ov(const fg_par_t *p, int v) { int o = p->oct[v]; return o < -1 ? -1 : o > 1 ? 1 : o; }
/* the octaves (a count) that set line e (n events, sh degrees up; Task 8, iv: its degrees negated about its first's)
 * nearest the centre of voice v's register, OCTAVE included */
static int fg_oct(const fg_par_t *p, const fg_line_t *l, const fg_ev_t *e, int n, int sh, int v, int iv)
{
    int lo = 99, hi = -99, o;
    for (int i = 0; i < n; i++) {
        int s = fg_semi(l, (iv ? 2 * fg_deg(e) - fg_deg(&e[i]) : fg_deg(&e[i])) + sh) + (e[i].alt & 1);
        lo = s < lo ? s : lo, hi = s > hi ? s : hi;
    }
    o = FG_REG[v][0] + FG_REG[v][1] + 24 * fg_ov(p, v) - 2 * (60 + p->key % 12) - lo - hi;   /* (twice the distance) */
    return n ? (o + 12 + 240) / 24 - 10 : 0;
}
/* voice v's targets in theme bar tb (into sc->tg; their count): role r's line, the theme of form f or the
 * countersubject against it (Task 7: both dg degrees up, a middle entry's), off octaves (fg_oct: the theme in its own voice vt; the countersubject nearest its own
 * register, but above the theme as written when v is above vt, at least an octave down when below: its intervals with
 * the theme keep their sense, so the rules it was costed by hold); a theme's first half-bar flagged FG_EV_HEAD; a note
 * sounding over the bar line from the bar before at step 0, flagged FG_EV_HELD. Task 8, iv: the subject inverted (its
 * degrees negated about its first note; a theme's role only). T8 fix 1: a moved line's notes after its first (dg
 * degrees up, or inverted: a middle entry's theme and countersubject) flagged FG_EV_MOVED (fg_run: exact only where its
 * move keeps the interval rules), its first FG_EV_FIRST */
static __attribute__((noinline)) int fg_targets(fg_score_t *sc, const fg_par_t *p, int r, int f, int v, int vt, int tb,
                                               int dg, int iv)
{
    fg_line_t l;
    fg_line(&l, fg_sc(p->scale));
    int cs = r == FG_RO_CS, sh = (cs && f ? fg_shift(&l) : 0) + dg, n = cs ? sc->nc : f ? sc->na : sc->ns, nt = 0;
    int ko = fg_oct(p, &l, f ? sc->ans : sc->subj, f ? sc->na : sc->ns, dg, vt, iv &= !cs && !f);
    const fg_ev_t *e = cs ? sc->cs : f ? sc->ans : sc->subj;
    if (cs) {
        int kc = fg_oct(p, &l, e, n, sh, v, 0);
        ko = v < vt ? (kc > ko ? kc : ko) : (kc < ko - 1 ? kc : ko - 1);
    }
    ko *= l.n;
    for (int i = 0; i < n && nt < 16; i++) {       /* (Task 7: at most sc->tg's 16; a line's bar has 16 sixteenths, so
                                                     * only a malformed one, t_bounds_c's, reaches it) */
        int st = e[i].step - 16 * tb, en = st + e[i].len, d = (iv ? 2 * fg_deg(e) - fg_deg(&e[i]) : fg_deg(&e[i])) +
                                                             (cs ? sh : dg);
        if (st >= 16 || en <= 0)
            continue;
        fg_ev_t *t = &sc->tg[nt++];
        t->step = (uint8_t)(st < 0 ? 0 : st), t->len = (uint8_t)((en > 16 ? 16 : en) - t->step);
        t->deg_off = (uint8_t)(FG_DEG0 + d + ko);
        t->alt = (uint8_t)((cs ? f && fg_sc(p->scale) == FG_MIN && fg_m7(d) == 5 : e[i].alt & 1) |
                           (!cs && e[i].step < 8 ? FG_EV_HEAD : 0u) | (st < 0 ? FG_EV_HELD : 0u) |
                           (dg || iv ? i ? FG_EV_MOVED : FG_EV_FIRST : 0u));
    }
    return nt;
}
/* R1 (fugue T6b): voice v's targets sc->tg (nt of them) written exactly as fg_place's walk places exact targets (each
 * note at its onset, its length to the next onset or its own, the degree's pitch; the carry out the pitch sounding at
 * the bar's end and the obligation its last move leaves, as fg_run sets them), without costing a candidate: the
 * exposition's bar 0, which has no carry in (so no tie either) */
static __attribute__((noinline)) void fg_exact(fg_score_t *sc, const fg_par_t *p, int v, fg_bar_t *out, int nt)
{
    fg_line_t l;
    unsigned on = 0;
    int pp = 0, ob = 0, end = 0, base = 60 + p->key % 12;
    fg_line(&l, fg_sc(p->scale));
    for (int i = 0; i < nt; i++)
        on |= sc->tg[i].step < 16 ? 1u << sc->tg[i].step : 0u;
    for (int t = 0; t < 16; t++) {
        int len = 1, ti = 0, q, mv;
        unsigned ch;
        if (!(on >> t & 1u))
            continue;
        while (t + len < 16 && !(on >> (t + len) & 1u))
            len++;
        for (int i = nt - 1; i >= 0; i--)
            if (sc->tg[i].step == t)
                ti = i;
        const fg_ev_t *e = &sc->tg[ti];
        if (e->len && e->len < len)
            len = e->len;
        if (end < t)                                /* (after a gap: nothing sounding) */
            pp = 0;
        q = base + fg_semi(&l, fg_deg(e)) + (e->alt & 1);
        ch = fg_chord_pcs(p, out->ch[t >> 3], 0);
        mv = pp ? q - pp : 0;
        ob = mv >= 5 ? -1 : mv <= -5 ? 1 : t & 3 && ch && !(ch >> fg_pc(q) & 1u) ? 2 : 0;
        pp = (uint8_t)q, end = t + len;
        out->note[v][t] = (uint8_t)(q < 1 ? 1 : q > 127 ? 127 : q), out->len[v][t] = (uint8_t)len;
    }
    if (end < 16)
        pp = 0, ob = 0;
    out->placed |= (uint8_t)(1u << v), sc->last[v] = (uint8_t)pp, sc->ob[v] = (int8_t)ob;
}
/* ------------------------------------------------------------------ Task 7: the development cycle's bars --- */
/* The cycle (fugue.h fg_form; the design's table), slot by slot (L bars each):
 *  0 episode, to V of middle entry 1's degree; 1 middle entry 1 (vi, or III in minor); 2 episode; 3 middle entry 2 (IV,
 *  or iv); 4 episode to V, with the dominant pedal at Strictness >= 70 (MOD_FUGUE_LEAN); 5 the final entry, in the tonic,
 *  in the bass unless the bass was the exposition's last entrant, else the soprano; 6 the cadence, V-I, the top voice
 *  2-1 or 7-8 into slot 7's downbeat; 7 the final chord (a Picardy third at Strictness >= 70 when I is minor), held a
 *  half-bar then a lead-in back to slot 0, or (the toss came up da capo) held the whole slot, an exposition next.
 * The voices (fg_cy): the episodes' leaders are the exposition's last entrant, then middle entry 1's and 2's (the voice
 * that last ended an entry; the same in every cycle, so cycle k is cycle 1; the bass never leads while another voice is
 * there: it keeps the roots); middle entry 1 the exposition's first entrant, middle entry 2 its second. An entry's
 * countersubject is in the voice that led the episode before it. Modal and pentatonic scales have no key plan: their
 * entries are at degree 0.
 * An episode (one chord a half-bar, the circle of 5ths down, its last V of the next entry's degree): the leader states
 * the subject's head (its first half-bar) over the first chord of each bar, one step lower each bar (two 5ths down; a
 * head opening on the tonic is set on the chord's third, one on the dominant on its fifth);
 * the follower the same model half a bar later, a 5th lower (or a 4th higher), over the next chord; the bass the roots;
 * a fourth voice free, or resting (a draw). The leader rests while the follower answers (antiphonal). The roles survive
 * by the same draws as the exposition's (sg_rng(seed[0], 8 + slot, FG_SALT_ROLE)): an entry under 1.5 s, the
 * countersubject and the episode's sequence under s. The model and the pedal are fixed material, placed with the themes:
 * the pedal exact, the model exact as a theme's head (Strictness >= 50) wherever its move keeps the interval rules (a
 * transposed head can make an augmented 2nd or a tritone: that note bends). The imitation, the roots and the cadence's
 * top voice are lines pulled to their targets (FG_TW_LINE) in the free voices' slices (bass, soprano, alto, tenor), every
 * rule kept against what is placed: they bend where a rule forbids the target (t_episode_sequence counts it). The roots
 * are quarter notes, so a root's leap binds nothing (the rest after it clears the obligation); a tritone between two
 * roots (IV-vii) bends. The carry is cut at the cycle's first bar */
#define FG_TW_LINE 3072               /* a cycle line's pull to its targets: 12 cost units a candidate off them (q8) */
/* the key plan: middle entry j's degree (Task 8: the choice fg_s16 drew, fg_rd_t.k0 / k1, from the related keys: the
 * major's vi IV ii iii, the minors' III iv VI v; the default the design's vi then IV, III then iv; the modes and the
 * pentatonics none); the degree of the entry slot s is, or of the entry after episode slot s. No table (I2) */
static int fg_kp(const fg_par_t *p, const fg_pos_t *ps, int j)
{
    int sc = fg_sc(p->scale);
    unsigned i = (unsigned)(j ? ps->rd.k1 : ps->rd.k0) & 3u;
    return sc != FG_MAJ && sc != FG_MIN && sc != FG_HARM ? 0 : (int)((sc == FG_MAJ ? 0x2135u : 0x4532u) >> 4 * i & 15u);
}
static int fg_dn(const fg_par_t *p, const fg_pos_t *ps) { return ps->slot < 4 ? fg_kp(p, ps, ps->slot >> 1) : 0; }
int fg_s16(const fg_par_t *p, int k, fg_rd_t *d)
{
    uint32_t r = sg_rng(p->seed[0], (uint32_t)k, FG_SALT_S16), x;
    int e = p->ent[p->lead & 3] > 100 ? 100 : p->ent[p->lead & 3];   /* (T8 fix 1: the leader's entropy) */
    int hit = e > 60 && genrng_hit(r, (unsigned)((e - 60) * 38 / 40));
    for (unsigned i = 0; i < sizeof *d; i++)        /* (every bit set, the unused ones 0: fg_pos_t is compared whole) */
        ((uint8_t *)d)[i] = 0;
    d->k1 = 1;
    if (hit) {                                      /* (each choice from the redraw's own numbers: (seed[0], k) alone) */
        x = genrng_next(&r);
        d->k0 = x & 3u, d->k1 = (d->k0 + 1u + (x >> 2) % 3u) & 3u;
        d->mat = x >> 4 & 3u, d->up = x >> 6 & 1u, d->rot = x >> 7 & 3u;
        d->inv = MOD_FUGUE_LEAN ? 1u + (x >> 9 & 1u) : 0u;
    }
    return hit;
}
/* the cycle's voices: the episodes' leaders, the entries' voices (middle 1, middle 2, final), the top and the bottom */
typedef struct {
    int8_t ld[3], ent[3], top, bot;
} fg_cy_t;
static void fg_cy(const fg_score_t *sc, int rot, fg_cy_t *y)   /* (rot: Task 8, the middle entries' voices moved on) */
{
    int nv = sc->nv >= 1 && sc->nv <= 4 ? sc->nv : 1, e0 = sc->ord[nv - 1] & 3;
    y->top = 3, y->bot = 0;
    for (int i = 0; i < nv; i++) {
        int u = sc->ord[i] & 3;
        y->top = (int8_t)(u < y->top ? u : y->top), y->bot = (int8_t)(u > y->bot ? u : y->bot);
    }
    y->ent[0] = (int8_t)(sc->ord[rot % nv] & 3), y->ent[1] = (int8_t)(sc->ord[(1 + rot) % nv] & 3);
    y->ent[2] = y->bot != e0 ? y->bot : y->top;
    y->ld[0] = (int8_t)e0, y->ld[1] = y->ent[0], y->ld[2] = y->ent[1];
    for (int j = 0; j < 3; j++)
        if (y->ld[j] == y->bot)
            y->ld[j] = y->top;
}
/* the cycle's voice: episode j's leader (e 0) or entry j's voice (e 1); out of line, so no caller's frame holds fg_cy_t */
static __attribute__((noinline)) int fg_cvoice(const fg_score_t *sc, const fg_pos_t *ps, int e, int j)
{
    fg_cy_t y;
    fg_cy(sc, ps->rd.rot, &y);
    return e ? y.ent[j % 3] : y.ld[j % 3];
}
/* Task 8: the cycle's entry slot s is a middle entry the redraw inverted (MOD_FUGUE_LEAN) */
static int fg_inv(const fg_pos_t *ps)
{
    return MOD_FUGUE_LEAN && ps->sect == FG_SE_CYCLE && ps->slot < 4 && ps->slot & 1 && ps->rd.inv == (ps->slot >> 1) + 1;
}
/* Task 8: an inverted entry's chord in half-bar i: the first of its moved chord c0, I, IV, V, vi, ii whose triad holds
 * the structural note (fg_harmonise's: sounding on the half-bar's first sixteenth, else the first in it) of the subject
 * negated about its first note, dg degrees up; c0 when none does */
static __attribute__((noinline)) int fg_ich(const fg_score_t *sc, const fg_par_t *p, int i, int dg, int c0)
{
    fg_line_t l, hm;
    int k = fg_sc(p->scale), s = -99, d0 = sc->ns ? fg_deg(&sc->subj[0]) : 0, pc;
    unsigned m = (unsigned)(c0 & (int)FG_CH_DEG) | 0x154300u;
    fg_line(&l, k), fg_line(&hm, fg_psc(k));
    for (int n = sc->ns - 1; n >= 0; n--)
        if (sc->subj[n].step < 8 * i + 8 && sc->subj[n].step + sc->subj[n].len > 8 * i)
            s = fg_deg(&sc->subj[n]);
    if (s == -99)
        return c0;
    pc = fg_pc(fg_semi(&l, 2 * d0 - s + dg));
    for (int t = 0; t < 6; t++, m >>= 4)
        if (fg_triad(&hm, (int)(m & 15u)) >> pc & 1u)
            return (int)(m & 15u);
    return c0;
}
/* the cycle bar's chord in half-bar h (a fg_harmonise byte) */
static int fg_cch(const fg_score_t *sc, const fg_par_t *p, const fg_pos_t *ps, int h)
{
    fg_line_t hm;
    int sl = ps->slot, L = sc->L == 2 ? 2 : 1, i = 2 * ps->sbar + h, k = fg_sc(p->scale), dg = fg_dn(p, ps), c;
    if (sl < 6 && !(sl & 1))                        /* (an episode: one chord a half-bar, 5ths down, to V of the next;
                                                     * Task 8, the redraw's up: 5ths up) */
        return (dg + 4 + (4 - ps->rd.up) * (2 * L - 1 - i)) % 7;
    if (sl < 6) {                                   /* (an entry: the subject's, dg degrees up; Task 8: an inverted one's
                                                     * its own) */
        c = sc->harm[i & 3];
        c = dg ? ((c & (int)FG_CH_DEG) + dg) % 7 : c;
        return fg_inv(ps) ? fg_ich(sc, p, i, dg, c) : c;
    }
    fg_line(&hm, fg_psc(k));
    if (sl == 7 && (!i || ps->dc))                  /* (the final chord: the Picardy third at s >= 70 when I is minor) */
        return p->strict >= 70 && fg_semi(&hm, 2) == 3 ? (int)FG_CH_ALT : 0;
    c = L == 1 ? 3 + (i & 1) : (int)(0x4350u >> 4 * (i & 3) & 15u);   /* (the cadence's, and the lead-in's after I:
                                                                    * IV V; I vi IV V. No table: a held build keeps
                                                                    * no fugue byte, I2) */
    return c == 4 && fg_vclash(k) >= 0 ? c | (int)FG_CH_ALT : c;
}
/* the cycle bar's roles (pass 0; the absent voices rest) */
static __attribute__((noinline)) void fg_croles(const fg_score_t *sc, const fg_par_t *p, const fg_pos_t *ps, fg_bar_t *out,
                                                int s)
{
    fg_cy_t yy, *y = &yy;
    fg_cy(sc, ps->rd.rot, y);
    uint32_t r = sg_rng(p->seed[0], (uint32_t)(8 + ps->slot), FG_SALT_ROLE);
    int sl = ps->slot, j = sl >> 1, ep = sl < 6 && !(sl & 1), en = sl < 6 && sl & 1 ? y->ent[j] : -1;
    int ld = ep ? y->ld[j] : -1, cs = en >= 0 && y->ld[j] != en && !fg_inv(ps) ? y->ld[j] : -1, fo = -1, pm = 0;
                                                    /* (Task 8: an inverted entry has no countersubject: it was costed
                                                     * against the subject, not its inversion) */
    int oe = genrng_hit(r, (unsigned)(3 * s / 2)), o2 = genrng_hit(genrng_next(&r), (unsigned)s);
    int rs = genrng_hit(genrng_next(&r), 50), rt = y->bot != (ep ? ld : y->top) ? y->bot : -1;
    for (int i = 0; i < sc->nv && i < 4; i++)
        pm |= 1 << (sc->ord[i] & 3);
    for (int d = 1; ep && fo < 0 && d < 4; d++)     /* (the follower: the voice nearest the leader, below first) */
        for (int u = ld + d; u >= ld - d; u -= 2 * d)
            if (fo < 0 && u >= 0 && u < 4 && pm >> u & 1 && u != rt)
                fo = u;
    for (int u = 0; u < 4; u++)
        if (pm >> u & 1)
            out->role[u] = (uint8_t)(ep ? u == ld || u == fo ? o2 ? FG_RO_SEQ : FG_RO_FREE :
                                          u == rt ? FG_RO_ROOT : rs ? FG_RO_REST : FG_RO_FREE :
                                     en >= 0 ? u == en ? oe ? FG_RO_THEME : FG_RO_FREE : u == cs && o2 ? FG_RO_CS :
                                                                                         FG_RO_FREE :
                                     u == y->top ? FG_RO_CAD : u == rt ? FG_RO_ROOT :
                                     sl == 7 ? FG_RO_HOLD : FG_RO_FREE);
}
/* degree d moved by octaves to the pitch nearest c (base: the tonic's) */
static int fg_near(const fg_line_t *l, int d, int base, int c)
{
    return d + l->n * ((c - base - fg_semi(l, d) + 6 + 240) / 12 - 20);
}
/* a cycle role's targets for voice v (into sc->tg; their count), their weight (tw) and its rhythm's fill (fg_vbegin's fm):
 * SEQ the model (the leader: exact as a head where legal, resting in its second half-bar) or its imitation (the
 * follower: resting before its first, its other half-bars free); ROOT the chords' roots, a quarter note
 * each half-bar (held on, a root would meet the model's beat-2 note, a strong-beat dissonance as often as not; the pedal:
 * V held the slot, exact;
 * a da capo's final chord: the root held); CAD 2 or 7 in the cadence's last half-bar, then the tonic on the final chord;
 * HOLD no target, one onset held (the final chord's half-bar, or the slot on a da capo) */
/* ROOT's targets (fg_ctg's, out of line: the frames) */
static __attribute__((noinline)) int fg_croot(fg_score_t *sc, const fg_par_t *p, const fg_pos_t *ps, int mid, int *tw)
{
    fg_line_t l, hm;
    int k = fg_sc(p->scale), n = 0, ped = ps->slot == 4 && MOD_FUGUE_LEAN && p->strict >= 70;
    fg_line(&l, k), fg_line(&hm, fg_psc(k));
    for (int h = 0; h < 2; h++) {
        int c = ped ? 4 : fg_cch(sc, p, ps, h) & (int)FG_CH_DEG, d = fg_pdeg(&l, fg_semi(&hm, c), 0);
        fg_ev_t *t = &sc->tg[n++];
        t->deg_off = (uint8_t)(FG_DEG0 + fg_near(&l, d, 60 + p->key % 12, mid)), t->step = (uint8_t)(8 * h), t->len = 4;
        t->alt = 0;
        if (ped || (ps->slot == 7 && ps->dc)) {     /* (one note the bar: the pedal, exact; a da capo's root) */
            t->len = 16, t->alt = (uint8_t)(ps->sbar ? FG_EV_HELD : 0), *tw = ped ? FG_TW_EXACT : FG_TW_LINE;
            break;
        }
    }
    return n;
}
/* SEQ's targets (fg_ctg's, out of line: the frames). Task 8, the redraw's: mat bit 0 the model inverted about its
 * first note, bit 1 at THEME 2 the subject's second half-bar; up: a step higher each bar, over 5ths up, the follower a
 * 5th higher or a 4th lower */
static __attribute__((noinline)) int fg_cseq(fg_score_t *sc, const fg_par_t *p, const fg_pos_t *ps, int v,
                                             const fg_bar_t *out, int *fm)
{
    fg_line_t *lp = &sc->w.ln;                      /* (the scorer's line as scratch: fg_place's fg_vbegin sets it after) */
    int sl = ps->slot, j = ps->sbar, L = sc->L == 2 ? 2 : 1, n = 0, base = 60 + p->key % 12;
    fg_line(lp, fg_sc(p->scale));
    int up = ps->rd.up, hb = ps->rd.mat >> 1 & (L == 2), iv = ps->rd.mat & 1, i0 = 0, f0, a;
    int ld = fg_cvoice(sc, ps, 0, sl >> 1), fol = v != ld, nh = 0, c0 = (fg_dn(p, ps) + 4 + (4 - up) * (2 * L - 1)) % 7;
    int m0, sh, o;
    while (i0 < sc->ns && sc->subj[i0].step < 8 * hb)
        i0++;
    while (i0 + nh < sc->ns && i0 + nh < FG_NEV && sc->subj[i0 + nh].step < 8 * hb + 8)
        nh++;
    if (!nh)                                    /* (a half-bar with no onset: the head) */
        for (hb = i0 = 0; nh < sc->ns && nh < FG_NEV && sc->subj[nh].step < 8; nh++)
            ;
    f0 = sc->ns ? fg_m7(fg_deg(&sc->subj[i0])) : 0;
    if (lp->n == 7)                             /* (the model's first note on the first chord's third, or its fifth or
                                                 * third as it is: a head opening on the tonic does not double the
                                                 * root the bass plays) */
        c0 = (c0 + (f0 == 2 || f0 == 4 ? f0 : 2) - f0 + 7) % 7;
    m0 = lp->n == 7 ? c0 > 3 ? c0 - 7 : c0 : 0; /* (the first model over the first chord; a pentatonic's at 0) */
    a = up ? lp->n - fg_shift(lp) : fg_shift(lp);
    sh = !fol ? 0 : v > ld ? -a : lp->n - a;
    int pd = 99, pq = out->last[v & 3] ? out->last[v & 3] - base : 99;   /* (the move into each: the carry's first) */
    o = fg_oct(p, lp, sc->subj + i0, nh, m0 + sh, v & 3, iv) * lp->n;
    if (pq != 99)
        pd = fg_pdeg(lp, pq, 1);
    for (int i = 0; i < nh && n < 16; i++) {
        const fg_ev_t *e = &sc->subj[i0 + i];
        fg_ev_t *t = &sc->tg[n++];
        int st = e->step - 8 * hb, d = (iv ? 2 * fg_deg(&sc->subj[i0]) - fg_deg(e) : fg_deg(e)) + m0 + (up ? j : -j) +
                                       sh + o, q = fg_semi(lp, d);
        t->step = (uint8_t)(st + 8 * fol), t->len = (uint8_t)(e->len < 8 - st ? e->len : 8 - st);
        t->deg_off = (uint8_t)(FG_DEG0 + d);     /* (the leader's: exact as a head where its move keeps the interval
                                                 * rules, which a transposition can break: an augmented 2nd, a
                                                 * tritone; there it bends) */
        t->alt = (uint8_t)(!fol && (pd == 99 || !fg_ivx(lp->n == 7, q - pq, d - pd)) ? FG_EV_HEAD : 0);
        pd = d, pq = q;
    }
    *fm = !fol ? 0 : j ? 1 : 0;                 /* (the leader rests while the follower answers: antiphonal) */
    return n;
}
static __attribute__((noinline)) int fg_ctg(fg_score_t *sc, const fg_par_t *p, const fg_pos_t *ps, int v,
                                            const fg_bar_t *out, int *tw, int *fm)
{
    fg_line_t l;
    int r = out->role[v], sl = ps->slot, j = ps->sbar, L = sc->L == 2 ? 2 : 1, n = 0, k = fg_sc(p->scale);
    int base = 60 + p->key % 12, mid = FG_REG[v & 3][0] + FG_REG[v & 3][1] + 24 * fg_ov(p, v & 3), dc = sl == 7 && ps->dc;
    fg_line(&l, k);
    mid /= 2, *tw = FG_TW_LINE, *fm = 3;
    if (r == FG_RO_ROOT) {
        *fm = 0;
        return fg_croot(sc, p, ps, mid, tw);
    }
    if (r == FG_RO_SEQ)
        return fg_cseq(sc, p, ps, v, out, fm);
    if (r == FG_RO_CAD) {
        int o = fg_near(&l, 0, base, mid), lt = fg_semi(&l, -1) == -1, sev;
        sev = (lt || fg_vclash(k) == 10) && sg_rng(p->seed[0], 30, FG_SALT_ROLE) >> 31;   /* (7-8: a leading tone) */
        if ((sl == 6 && j == L - 1) || (sl == 7 && !j)) {
            fg_ev_t *t = &sc->tg[n++];
            t->step = (uint8_t)(sl == 6 ? 8 : 0), t->len = (uint8_t)(dc ? 16 : 8);
            t->deg_off = (uint8_t)(FG_DEG0 + o + (sl == 7 ? 0 : sev ? -1 : 1)), t->alt = (uint8_t)(sl == 6 && sev && !lt);
            *fm = sl == 6 ? 1 : dc ? 0 : 2;
        }
        return n;
    }
    if (sl == 7 && !j)                              /* (HOLD: the final chord's tone, one onset) */
        *fm = dc ? 4 : 6;
    return 0;
}
/* bar's fixed material, pass 0 (out cleared; the form, the chords, the carry, the roles, the resting voices; the theme
 * placed, Task 7 the episode's model and the pedal too) or pass 1 (the countersubject placed against it); pass 2 + h:
 * the countersubject's part h of FG_NPART (fugue T6b: fg_place's parts) */
static __attribute__((noinline)) void fg_fixed(fg_score_t *sc, const fg_par_t *p, int bar, fg_bar_t *out, int pass)
{
    fg_pos_t ps;
    int s = p->strict > 100 ? 100 : p->strict, e = -1, f = 0, ok = 0, cut = fg_form(sc, p, bar, &ps), x0 = 0;
    int vt = 0, dg = 0, ped = 0, ld = -1;
    uint8_t *o = (uint8_t *)out;
    if (ps.sect == FG_SE_EXPO) {                    /* the entry sounding (its form f), and its roles' draws */
        uint32_t r = sg_rng(p->seed[0], (uint32_t)(e = ps.slot), FG_SALT_ROLE);
        ok = genrng_hit(r, (unsigned)(3 * s / 2)) | genrng_hit(genrng_next(&r), (unsigned)s) << 1, f = e & 1;
        ok |= x0 = cut;                             /* (R1: bar 0 states the subject whatever its draw, exactly) */
        vt = sc->ord[e & 3];
    } else {                                        /* (Task 7: an entry's voice and degree; an episode's leader; the
                                                     * pedal) */
        if (ps.slot < 6 && ps.slot & 1)
            vt = fg_cvoice(sc, &ps, 1, ps.slot >> 1), dg = fg_dn(p, &ps);
        else if (ps.slot < 6)
            ld = fg_cvoice(sc, &ps, 0, ps.slot >> 1);
        ped = ps.slot == 4 && MOD_FUGUE_LEAN && s >= 70;
    }
    if (pass)
        goto place;
    for (unsigned i = 0; i < sizeof *out; i++)
        o[i] = 0;
    out->sect = ps.sect, out->slot = ps.slot, sc->pv = 0xFF;
    for (int h = 0; h < 2; h++) {
        int c = sc->harm[2 * ps.sbar + h];
        out->ch[h] = (uint8_t)(ps.sect ? fg_cch(sc, p, &ps, h) : f ? ((c & (int)FG_CH_DEG) + 4) % 7 : c);
    }
    for (int v = 0; v < 4; v++) {
        if (cut)
            sc->last[v] = 0, sc->ob[v] = 0;
        out->last[v] = sc->last[v], out->ob[v] = sc->ob[v], sc->am[v] = 0;
    }
    if (ps.sect)
        fg_croles(sc, p, &ps, out, s);
    else
        for (int j = 0; j < sc->nv; j++)            /* the roles (the absent voices rest) */
            out->role[sc->ord[j]] = (uint8_t)(j < e - 1 ? FG_RO_FREE : j > e ? FG_RO_REST :
                                              j == e ? (ok & 1 ? FG_RO_THEME + f : FG_RO_FREE) :
                                              ok & 2 ? FG_RO_CS : FG_RO_FREE);
    for (int v = 0; v < 4; v++) {
        int r = out->role[v];
        if (r == FG_RO_REST)
            out->placed |= (uint8_t)(1u << v), sc->last[v] = 0, sc->ob[v] = 0;
        out->acc |= (uint8_t)((s >= 50 && (r == FG_RO_THEME || r == FG_RO_ANSWER)) << v);   /* (Task 7: entries +8) */
        if (ps.sect && ps.slot == 7 && ps.dc && ps.sbar && r != FG_RO_REST) {   /* (a da capo's chord held on) */
            out->role[v] = FG_RO_HOLD, out->placed |= (uint8_t)(1u << v), sc->ob[v] = 0;
            if (sc->last[v])
                out->note[v][0] = (uint8_t)(sc->last[v] | FG_TIE), out->len[v][0] = 16;
        }
    }
place:                                              /* the theme (pass 0), the countersubject against it (pass 1, 2 + h) */
    for (int v = 0; v < 4; v++) {
        int r = out->role[v], h = pass < 2 ? -1 : pass - 2, fx = (r == FG_RO_ROOT && ped) || (r == FG_RO_SEQ && v == ld);
        if (!(pass ? r == FG_RO_CS : r == FG_RO_THEME || r == FG_RO_ANSWER || fx))
            continue;
        if (h > 0)                                  /* (a later part: on from the walk, its targets kept) */
            fg_place(sc, p, bar, v, out, 0, 0, h);
        else if (fx) {                              /* (Task 7: the episode's model, the pedal: fg_ctg's targets) */
            if (!(out->placed >> v & 1))
                fg_place(sc, p, bar, v, out, 0, 0, h);
        } else {
            int nt = fg_targets(sc, p, r, f, v, vt, ps.sbar, dg, fg_inv(&ps));
            if (x0)
                fg_exact(sc, p, v, out, nt);
            else if (!(out->placed >> v & 1))
                fg_place(sc, p, bar, v, out, nt, fg_theme_w(s), h);
        }
    }
}
void fg_bar_fixed(fg_score_t *sc, const fg_par_t *p, int bar, fg_bar_t *out)
{
    fg_fixed(sc, p, bar, out, 0);
    fg_fixed(sc, p, bar, out, 1);
}
void fg_bar_voice(fg_score_t *sc, const fg_par_t *p, int bar, int v, fg_bar_t *out)
{
    if (v >= 0 && v < 4 && !(out->placed >> v & 1))
        fg_place(sc, p, bar, v, out, 0, 0, -1);
}
/* ------------------------------------------------------------------------- Task 8: the ornaments --- */
/* The ornaments (fugue.h fg_bar_orn): each voice's notes in turn, the voices in order, after every line is placed, so a
 * line is the same whatever its ornaments (cycle k's lines are cycle 1's); its draws sg_rng(seed[v], its place: the cycle
 * or the exposition's next cycle k, the section, the bar in it, and the voice, FG_SALT_ORN), one a pair of notes that
 * could take one. A note a third from the next one in the bar (both on the line's scale) gives its end to the passing
 * tone between with e % (e the voice's entropy); one followed by its own pitch again, to its upper or lower neighbour
 * with e / 2 %. The ornament is a sixteenth or two (two from a note of a beat or more) on weak sixteenths only (none when the
 * next note is a sixteenth after a beat), and stands only if it keeps every hard rule against the voices as they are,
 * their ornaments included: no tritone, 7th or augmented 2nd into or out of it, not the raised V's clashing tone, no
 * crossing, no doubled leading tone, no parallel 5th or 8ve into it or out of it, and against another voice's ornament in
 * the same sixteenth a 3rd or a 6th. Not on a theme, answer or countersubject note at Strictness >= 50, nor in an
 * exposition's bar 0 (R1: the subject alone, exact, built at its line) */
#ifdef FG_TEST
int fg_test_no_orn;
#define FG_NO_ORN fg_test_no_orn
#else
#define FG_NO_ORN 0
#endif
/* bar's ornament key (its place: the cycle, or the exposition's next cycle, k; the section; the bar in it), -1 when the
 * bar takes none (no voice with entropy; an exposition's bar 0). Out of line: fg_bar_orn's frame holds no fg_pos_t */
static __attribute__((noinline)) int fg_orn_key(fg_score_t *sc, const fg_par_t *p, int bar)
{
    fg_pos_t ps;
    int e = 0;
    fg_form(sc, p, bar, &ps);
    for (int v = 0; v < 4; v++)
        e |= p->vmask >> v & 1 ? p->ent[v] : 0;
    return e && (ps.sect || ps.rb) && !FG_NO_ORN ? (int)((unsigned)ps.k << 6 | (unsigned)ps.sect << 5 | (ps.rb & 31u)) : -1;
}
/* the ornament q in voice v over sixteenths t .. n1 - 1 (tn: t | n1 << 8), between a and b (aqb: a | q << 8 | b << 16):
 * the hard rules against the other voices as they sound (w->cx[0]; their ornaments so far, w->cost's bits), the raised
 * V's tone too (fg_bar_orn). Out of line: the frames */
static __attribute__((noinline)) int fg_orn_ok(const fg_scr_t *w, int v, int tn, int aqb)
{
    const fg_ctx_t *c = &w->cx[0];
    const uint16_t *om = (const uint16_t *)w->cost;
    int t = tn & 255, n1 = tn >> 8, a = aqb & 255, q = aqb >> 8 & 255, b = aqb >> 16, base = w->base;
    int ok = (int)(c->ch[t >> 3] >> 12) != fg_pc(q) + 1;
    for (int u = 0; ok && u < 4; u++) {
        const uint8_t *z = c->pitch[u];
        if (u == v)
            continue;
        for (int j = t; j < n1; j++) {              /* (crossing, the leading tone, two ornaments a 3rd or a 6th) */
            int y = z[j];
            if (y)
                ok &= !(u < v ? y < q : y > q) && !(fg_pc(q - base) == 11 && fg_pc(y - base) == 11) &&
                      !(om[u] >> j & 1 && !(0x318u >> fg_iv(q, y) & 1u)) && !(c->am[u] >> j & 1);   /* (T8 fix 3: none
                                                    * against another voice's accidental: no cross relation with it) */
        }
        for (int g = 0; g < 2; g++) {               /* (parallels into it, and out of it) */
            int j = g ? n1 : t, y0 = z[j - 1], y1 = z[j], i = fg_iv(g ? b : q, y1);
            ok &= !(y0 && y1 && y0 != y1 && fg_iv(g ? q : a, y0) == i && (i == 0 || i == 7));
        }
    }
    return ok;
}
void fg_bar_orn(fg_score_t *sc, const fg_par_t *p, int bar, fg_bar_t *out)
{
    fg_scr_t *w = &sc->w;                           /* (the scorer's scratch, idle here: the bar's context, the line, and
                                                     * in its costs the ornaments' sixteenths so far, each voice's) */
    fg_ctx_t *c = &w->cx[0];
    const fg_line_t *l = &w->ln;
    uint16_t *om = (uint16_t *)w->cost;
    int key = fg_orn_key(sc, p, bar), base = 60 + p->key % 12, s = p->strict;
    if (key < 0)
        return;
    fg_ctx(sc, p, out);
    fg_line(&w->ln, fg_sc(p->scale));
    w->base = (uint8_t)base;
    for (int v = 0; v < 4; v++)
        om[v] = 0;
    for (int v = 0; v < 4; v++) {
        int e = p->ent[v] > 100 ? 100 : p->ent[v], r = out->role[v];
        uint32_t rr = sg_rng(p->seed[v], (uint32_t)key << 2 | (uint32_t)v, FG_SALT_ORN);
        if (!e || !(p->vmask >> v & 1) || (s >= 50 && (r == FG_RO_THEME || r == FG_RO_ANSWER || r == FG_RO_CS)))
            continue;
        for (int k = 0; k < 16; k++) {
            int a = out->note[v][k] & 127, len = out->len[v][k], n1 = k + len, h, x, b, da, db, m, q, t, ok;
            if (!a || n1 >= 16 || !out->note[v][n1])
                continue;
            x = (int)(genrng_next(&rr) % 200u);
            h = (n1 & 3) == 1 ? 0 : (n1 & 3) == 2 || len < 4 ? 1 : 2, t = n1 - h;
            b = out->note[v][n1] & 127, da = fg_pdeg(l, a - base, 0), db = fg_pdeg(l, b - base, 0);
            if (!h || len <= h || base + fg_semi(l, da) != a || base + fg_semi(l, db) != b)
                continue;                           /* (a raised tone takes none) */
            if (db - da == 2 || da - db == 2) {     /* (the passing tone) */
                if (x >= 2 * e)
                    continue;
                m = (da + db) / 2;
            } else if (da == db && x < e)           /* (the neighbour) */
                m = da + (x & 1 ? 1 : -1);
            else
                continue;
            q = base + fg_semi(l, m);
            ok = !fg_ivx(l->n == 7, q - a, m - da) && !fg_ivx(l->n == 7, b - q, db - m) &&
                 fg_orn_ok(w, v, t | n1 << 8, a | q << 8 | b << 16);
            if (!ok)
                continue;
            out->len[v][k] = (uint8_t)(len - h), out->note[v][t] = (uint8_t)q, out->len[v][t] = (uint8_t)h;
            for (int j = t; j < n1; j++)
                c->pitch[v][j] = (uint8_t)q, om[v] |= (uint16_t)(1u << j);
            k = n1 - 1;                             /* (on from the next note) */
        }
    }
}
void fg_bar(fg_score_t *sc, const fg_par_t *p, int bar, fg_bar_t *out)
{
    fg_bar_fixed(sc, p, bar, out);
    for (int i = 0; i < 4; i++)
        fg_bar_voice(sc, p, bar, FG_SLICE(i), out);
    fg_bar_orn(sc, p, bar, out);
}
#define FG_BAR_V0 (1 + FG_NPART)      /* the first free voice's step */
#define FG_BAR_ORN (FG_BAR_STEPS - 1) /* Task 8: the ornaments' step */
int fg_bar_step(fg_score_t *sc, const fg_par_t *p, int bar, int k, fg_bar_t *out)
{
    if (k >= 0 && k < FG_BAR_V0)                    /* the theme; the countersubject's part k - 1 */
        fg_fixed(sc, p, bar, out, k ? k + 1 : 0);
    else if (k == FG_BAR_ORN)                       /* (Task 8: the ornaments) */
        fg_bar_orn(sc, p, bar, out);
    else if (k >= FG_BAR_V0 && k < FG_BAR_STEPS) {  /* free voice FG_SLICE((k - V0) / FG_NPART)'s part (k - V0) % FG_NPART */
        int v = FG_SLICE((k - FG_BAR_V0) / FG_NPART), h = (k - FG_BAR_V0) % FG_NPART;
        if (h || !(out->placed >> v & 1))
            fg_place(sc, p, bar, v, out, 0, 0, h);
    }
    if (k < 0 || k >= FG_BAR_STEPS)
        return FG_BAR_STEPS;
    for (k++; k < FG_BAR_STEPS; k++) {              /* (the next step with work: fugue T6b) */
        int v = 4, h = (k - 1) % FG_NPART;
        if (k < FG_BAR_V0) {                        /* (the countersubject's voice, if any) */
            for (int u = 0; u < 4; u++)
                v = out->role[u] == FG_RO_CS ? u : v;
            if (v < 4 && (h ? sc->pv == v : !(out->placed >> v & 1)))
                break;
            continue;
        }
        if (k == FG_BAR_ORN) {                      /* (Task 8: the ornaments, when a voice has entropy) */
            if (fg_orn_key(sc, p, bar) >= 0)
                break;
            continue;
        }
        v = FG_SLICE((k - FG_BAR_V0) / FG_NPART), h = (k - FG_BAR_V0) % FG_NPART;
        if (h ? sc->pv == v : !(out->placed >> v & 1))
            break;
    }
    return k;
}
