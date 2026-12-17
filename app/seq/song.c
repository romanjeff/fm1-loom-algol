/* SPDX-License-Identifier: GPL-3.0-only */
/* The song machine's core (song machine plan; spec 2026-11-07-song-fugue-machine-design.md S6-S8): the style tables and
 * their readers (Task 8: seq/style.h), and the progression, the conductor's chord, the voicing, the bass line's bar and
 * the drum player's bar (Task 9: seq/song.h). Pure: no state, main loop or sequencer alike; every loop has a fixed
 * bound (a bar's 16 steps, 6 lanes, 4 chords, 10 progressions, 12 voicings). */
#include "pattern.h"                  /* NSTYLE (mach.h) */
#include "style.h"
#include "genrng.h"
#include "song.h"
#include "styles.h"                   /* the tables (tools/gen_styles.py): this build's, included here alone */

/* the distance from a tempo to a family's band (0 inside it) */
static int band_off(const sty_fam_t *f, int bpm)
{
    return bpm < f->bpm_lo ? f->bpm_lo - bpm : bpm > f->bpm_hi ? bpm - f->bpm_hi : 0;
}

int style_family(const style_t *st, int fam_pin, uint16_t seed, int bpm_x_speed)
{
    int n = st->nfam > STY_NFAM ? STY_NFAM : st->nfam, best = 1 << 30, cand = 0, k;
    uint32_t h;
    if (n <= 0)
        return 0;
    if (fam_pin >= 1 && fam_pin <= n)
        return fam_pin - 1;
    for (k = 0; k < n; k++) {                         /* the nearest band's distance (0: some band holds the tempo) */
        int d = band_off(&st->fam[k], bpm_x_speed);
        if (!(st->fam[k].flags & STF_PIN) && d < best)
            best = d;
    }
    for (k = 0; k < n; k++)
        if (!(st->fam[k].flags & STF_PIN) && band_off(&st->fam[k], bpm_x_speed) == best)
            cand |= 1 << k;
    if (!cand)                                        /* (every family pin-only: the first) */
        return 0;
    h = (uint32_t)seed * 2654435761u;                 /* (the seed's high bits: a well-spread pick among the candidates) */
    h ^= h >> 15;
    k = (int)(h % (uint32_t)__builtin_popcount((unsigned)cand));
    for (int f = 0; f < n; f++)
        if (cand >> f & 1 && k-- == 0)
            return f;
    return 0;
}

static const sty_bar_t *sty_bar(const style_t *st, int fam, int bar_kind)
{
    if (fam < 0 || fam >= st->nfam || fam >= STY_NFAM || bar_kind < 0 || bar_kind >= STY_NBAR)
        return 0;
    return &st->fam[fam].bar[bar_kind];
}

int style_cell(const style_t *st, int fam, int bar_kind, int lane, int step)
{
    const sty_bar_t *b = sty_bar(st, fam, bar_kind);
    if (!b || lane < 0 || lane >= NSL || step < 0 || step > 15)
        return SCL_REST;
    return b->cell[lane][step >> 2] >> (2 * (step & 3)) & 3;
}

int style_ratchet(const style_t *st, int fam, int bar_kind, int lane, int step)
{
    const sty_bar_t *b = sty_bar(st, fam, bar_kind);
    if (!b || lane < 0 || lane >= NSL || step < 0 || step > 15 || (b->rat_ln & 15) != lane)
        return 0;
    return b->rat[step >> 3] >> (step & 7) & 1 ? b->rat_ln >> 4 : 0;
}

/* ---- Task 16p (spec S18): the sound pools ---- */
#define SALT_POOL 131                 /* sg_rng's salt of a pool's pick (seed, part) */
const sty_pool_t *style_pool(const style_t *st, int fam, int part)
{
    int p = part;
    if (part < 0 || part >= NSP)
        return 0;
    if (fam >= 0 && fam < st->nfam && fam < STY_NFAM && st->fam[fam].pool[part] < STY_NPOOL)
        p = st->fam[fam].pool[part];
    return &st->pool[p];
}
int style_pool_n(const sty_pool_t *p)
{
    int n = 0;
    while (p && n < STY_NMEM && p->snd[n] != STY_NONE)
        n++;
    return n;
}
int style_pool_pick(const sty_pool_t *p, int part, uint16_t seed)
{
    int n = style_pool_n(p);
    return n > 1 ? (int)((sg_rng(seed, (uint32_t)part, SALT_POOL) >> 8) % (uint32_t)n) : 0;
}

/* ------------------------------------------------------------------------------------------- Task 9: the core --- */
/* seq.c's BRAIN_SCALE (seq.h BS_* order; song.c keeps its own copy, being pure: tests/host/song_test.sh checks the chords
 * against seq.c's), 12-bit masks over the pitch classes above the key */
#define SG_NBS 10
static const uint16_t SG_SCALE[SG_NBS] = {0x0AB5, 0x05AD, 0x06AD, 0x06B5, 0x0AD5, 0x05AB, 0x09AD, 0x0295, 0x04A9, 0x0FFF};
static const uint8_t MAJ_PC[7] = {0, 2, 4, 5, 7, 9, 11};
/* each quality's tones (semitones over the root, ascending), -1 past the last */
static const int8_t QT[NSQ][5] = {
    {0, 4, 7, -1, -1}, {0, 3, 7, -1, -1}, {0, 3, 7, 10, -1}, {0, 4, 7, 11, -1}, {0, 4, 7, 10, -1}, {0, 3, 7, 10, 14},
    {0, 2, 7, -1, -1}, {0, 5, 7, -1, -1}, {0, 7, -1, -1, -1}, {0, 4, 7, 14, -1}, {0, 4, 7, 10, 14}, {0, 3, 7, 10, 17},
    {0, 3, 6, -1, -1}};
/* the walk's functions, by their roots' semitones over the key: a major tonic's I, ii, IV, V, vi; a minor tonic's (a
 * minor third over the key: minor, dorian, phrygian, harmonic minor) i, iv, v, bVI, bVII, bIII. The weights (x 10) of
 * the next chord after each: major V->I 70, IV->V 50, ii->V 60, V->vi 30, V->IV 10; minor bVI->bVII 50, bVII->i 50,
 * iv->bVII 40, v->i 60 (the aeolian cadences of the styles' own lists) */
#define NFN 6
enum { FN_I, FN_IV = 2, FN_V = 3 };                   /* (the two sets share these places: tonic, subdominant, dominant) */
static const uint8_t FN_PC[2][NFN] = {{0, 2, 5, 7, 9, 0}, {0, 3, 5, 7, 8, 10}};
static const uint8_t FN_W[2][NFN][NFN] = {
    {                                 /* major: I ii IV V vi (the sixth place unused) */
        {0, 20, 40, 30, 30, 0},       /* from I */
        {10, 0, 10, 60, 10, 0},       /* from ii */
        {30, 10, 0, 50, 10, 0},       /* from IV */
        {70, 0, 10, 0, 30, 0},        /* from V */
        {10, 30, 40, 20, 0, 0},       /* from vi */
        {0, 0, 0, 0, 0, 0}},
    {                                 /* minor: i bIII iv v bVI bVII */
        {0, 10, 30, 15, 30, 30},      /* from i */
        {10, 0, 20, 5, 25, 30},       /* from bIII */
        {20, 5, 0, 20, 10, 40},       /* from iv */
        {60, 0, 10, 0, 20, 5},        /* from v */
        {15, 10, 10, 15, 0, 50},      /* from bVI */
        {50, 15, 10, 5, 20, 0}}};     /* from bVII */
static const uint8_t FN_W0[2][NFN] = {{60, 10, 20, 0, 30, 0}, {60, 5, 10, 0, 20, 5}};   /* the cycle's first chord */
/* a turnaround (anchored: the cycle's last chord) when the cycle starts on I: V or IV (minor: v, iv or bVII) */
static const uint8_t FN_TURN[2][NFN] = {{0, 0, 40, 60, 0, 0}, {0, 0, 30, 30, 0, 40}};
/* the draws' salts (sg_rng's trk) for the progression and a template's pick */
#define SALT_PROG 101
#define SALT_TPL 103

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int pc12(int v) { return (v % 12 + 12) % 12; }
static int abs_(int v) { return v < 0 ? -v : v; }
static int scale_of(int scale) { return scale >= 0 && scale < SG_NBS ? scale : 0; }
/* the scale whose triads harmonise scale: the pentatonics' parents, the chromatic's major */
static int harm_scale(int scale)
{
    scale = scale_of(scale);
    return scale == 7 || scale == 9 ? 0 : scale == 8 ? 1 : scale;
}
static int in_mask(uint16_t m, int rel) { return m >> pc12(rel) & 1u; }
static int fits(uint16_t m, int rel, int q)   /* every tone of quality q on the root rel (over the key) in mask m */
{
    for (int i = 0; i < 5 && QT[q][i] >= 0; i++)
        if (!in_mask(m, rel + QT[q][i]))
            return 0;
    return 1;
}
static int deg_rel(int root_deg) { return pc12(MAJ_PC[(root_deg & 7) % 7] - (root_deg >> 3 & 1)); }
static uint8_t rel_deg(int rel)       /* a pitch class over the key spelled against the major scale (else the flat of the next) */
{
    rel = pc12(rel);
    for (int i = 0; i < 7; i++)
        if (MAJ_PC[i] == rel)
            return (uint8_t)i;
    for (int i = 0; i < 7; i++)
        if (MAJ_PC[i] == rel + 1)
            return (uint8_t)(i | 8);
    return 0;
}
static int quality_of(const sg_chord_t *c) { return c->quality < NSQ ? c->quality : SQ_MAJ; }
/* a quality as a plain triad (complexity's lowest): the sus chords on the scale's own third */
static int triad_of(int q, uint16_t m, int rel)
{
    switch (q) {
    case SQ_M7: case SQ_M9: case SQ_M11: return SQ_MIN;
    case SQ_MAJ7: case SQ_7: case SQ_9: case SQ_ADD9: return SQ_MAJ;
    case SQ_SUS2: case SQ_SUS4: return in_mask(m, rel + 3) && !in_mask(m, rel + 4) ? SQ_MIN : SQ_MAJ;
    default: return q;
    }
}

uint32_t sg_rng(uint16_t seed, uint32_t n, int trk)
{
    uint32_t h = genrng_eff_seed(seed, trk) * 2654435761u ^ (n + 1u) * 2246822519u ^ (uint32_t)(trk + 1) * 3266489917u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return genrng_init(h);
}
static uint32_t nx(uint32_t *s) { return genrng_next(s); }
static int pick(const uint8_t *w, int n, uint32_t draw)   /* an index by weight (all zero: 0) */
{
    int tot = 0;
    for (int i = 0; i < n; i++)
        tot += w[i];
    if (tot <= 0)
        return 0;
    tot = (int)(draw % (uint32_t)tot);
    for (int i = 0; i < n; i++)
        if ((tot -= w[i]) < 0)
            return i;
    return 0;
}

/* the diatonic triad on rel in the seven-note scale m: SQ_MAJ / SQ_MIN, -1 for none (rel not in the scale, or the triad
 * diminished or augmented) */
static int triad_on(uint16_t m, int rel)
{
    int k = 0, d = -1, i3, i5;
    uint8_t L[7];
    for (int p = 0; p < 12 && k < 7; p++)
        if (m >> p & 1u) {
            if (p == pc12(rel))
                d = k;
            L[k++] = (uint8_t)p;
        }
    if (d < 0 || k < 7)
        return -1;
    i3 = pc12(L[(d + 2) % 7] - L[d]);
    i5 = pc12(L[(d + 4) % 7] - L[d]);
    return i5 != 7 ? -1 : i3 == 4 ? SQ_MAJ : i3 == 3 ? SQ_MIN : -1;
}
/* the walk's chord on the root rel in the harmony scale m: its diatonic triad, never diminished (a function with none
 * takes the subtonic, else bIII, IV, the second, the tonic: the first with a major or minor triad), coloured as the
 * style colours (its listed qualities: 7ths, 9ths) where every tone stays in the scale */
static sg_chord_t fn_chord(int rel, uint16_t m, int c7, int c9)
{
    static const uint8_t SUB[5] = {10, 3, 5, 2, 0};
    int q = triad_on(m, rel);
    sg_chord_t c;
    for (int i = 0; i < 5 && q < 0; i++)
        q = triad_on(m, rel = SUB[i]);
    if (q < 0)
        q = SQ_MAJ, rel = 0;                          /* (unreachable: the tonic's triad of a seven-note scale) */
    if (q == SQ_MIN && (c7 || c9))
        q = c9 && fits(m, rel, SQ_M9) ? SQ_M9 : fits(m, rel, SQ_M7) ? SQ_M7 : SQ_MIN;
    else if (q == SQ_MAJ && (c7 || c9))
        q = c9 && fits(m, rel, SQ_9) ? SQ_9 : fits(m, rel, SQ_MAJ7) ? SQ_MAJ7 : fits(m, rel, SQ_7) ? SQ_7 : SQ_MAJ;
    c.root_deg = rel_deg(rel);
    c.quality = (uint8_t)q;
    c.bars = 1;
    return c;
}

int sg_progression(const style_t *st, int fam, uint16_t seed, int key, int scale, int len_bars, int anchoring,
                   sg_chord_t out[4])
{
    uint8_t elig[STY_NPROG], on_i[STY_NPROG];
    int len = clampi(len_bars, 1, 16), anch = clampi(anchoring, 0, 100), np, ne = 0, ni = 0, n, k, c7 = 0, c9 = 0, fm = 0, lst,
        anc;
    uint16_t m = SG_SCALE[harm_scale(scale)];
    int mi = in_mask(m, 3) && !in_mask(m, 4);         /* (a minor tonic: the minor set) */
    uint32_t r;
    (void)key;                                        /* (the chords are degrees: the key places them, sg_chord_word) */
    if (!st || !out)
        return 0;
    r = sg_rng(seed, 0, SALT_PROG);
    np = st->nprog < STY_NPROG ? st->nprog : STY_NPROG;
    for (int p = 0; p < np && fam >= 0 && fam < STY_NFAM; p++)   /* (none of the style's lists suits fam: all of them) */
        fm |= SPH_FAMS(st->prog[p].hdr) >> fam & 1u;
    for (int p = 0; p < np; p++) {                    /* the style's colours, and its progressions that fit the scale */
        int cn = (int)SPH_N(st->prog[p].hdr), bad = 0;
        for (int i = 0; i < cn; i++) {
            int ch = st->prog[p].ch[i], q = SCH_Q(ch) < NSQ ? (int)SCH_Q(ch) : SQ_MAJ, rel = deg_rel(ch & 15);
            c7 |= q == SQ_M7 || q == SQ_MAJ7 || q == SQ_7 || q == SQ_M9 || q == SQ_9 || q == SQ_M11;
            c9 |= q == SQ_M9 || q == SQ_9 || q == SQ_M11 || q == SQ_ADD9;
            bad += !fits(m, rel, triad_of(q, m, rel));
        }
        if ((bad == 0 || (bad == 1 && cn >= 2)) &&    /* (one borrowed chord at most: bVII in major, V in minor) */
            (!fm || (SPH_FAMS(st->prog[p].hdr) >> fam & 1u))) {
            elig[ne++] = (uint8_t)p;
            if ((st->prog[p].ch[0] & 15u) == 0)
                on_i[ni++] = (uint8_t)p;
        }
    }
    /* a listed one 70 % of the time, less as anchoring rises (a third as often at 100); anchored, one that starts on I
     * (none does: the walk) */
    lst = ne && genrng_hit(nx(&r), (unsigned)(70 * (300 - 2 * anch) / 300));
    anc = genrng_hit(nx(&r), (unsigned)anch);
    if (lst && (ni || !anc)) {
        const sty_prog_t *p;
        if (anc)
            p = &st->prog[on_i[nx(&r) % (uint32_t)ni]];
        else
            p = &st->prog[elig[nx(&r) % (uint32_t)ne]];
        n = (int)SPH_N(p->hdr);
        n = n < len ? n : len;
        for (int i = 0; i < n; i++) {
            out[i].root_deg = (uint8_t)(p->ch[i] & 15u);
            out[i].quality = (uint8_t)(SCH_Q(p->ch[i]) < NSQ ? SCH_Q(p->ch[i]) : SQ_MAJ);
        }
    } else {
        int f, prev;
        n = ne ? (int)SPH_N(st->prog[elig[nx(&r) % (uint32_t)ne]].hdr) : nx(&r) % 10u < 3u ? 2 : 4;   /* (the count: a
                                                       * listed one's, the style's habit: techno's single chord) */
        n = n < len ? n : len;
        f = anc ? FN_I : pick(FN_W0[mi], NFN, nx(&r));
        out[0] = fn_chord(FN_PC[mi][f], m, c7, c9);
        for (int i = 1; i < n; i++) {
            prev = f;
            if (i == n - 1 && genrng_hit(nx(&r), (unsigned)anch))   /* the turnaround: back to I, or (from I) V / IV */
                f = out[0].root_deg == 0 ? pick(FN_TURN[mi], NFN, nx(&r)) : prev == FN_I ? FN_V : FN_I;
            else {
                uint8_t w[NFN];
                for (int j = 0; j < NFN; j++)
                    w[j] = FN_W[mi][prev][j];
                w[FN_I] = (uint8_t)(w[FN_I] + anch * 2);   /* (the pull back to I: 200 at 100) */
                f = pick(w, NFN, nx(&r));
            }
            out[i] = fn_chord(FN_PC[mi][f], m, c7, c9);
        }
    }
    for (int i = 0; i < n; i++)                       /* the bars: even shares, the rest on the last (anchored: on I) */
        out[i].bars = (uint8_t)(len / n + (i == (anc ? 0 : n - 1) ? len % n : 0));
    for (k = 1; k < n;)                               /* a chord that repeats: one, its bars summed */
        if (out[k].root_deg == out[k - 1].root_deg && out[k].quality == out[k - 1].quality) {
            out[k - 1].bars = (uint8_t)(out[k - 1].bars + out[k].bars);
            for (int j = k; j + 1 < n; j++)
                out[j] = out[j + 1];
            n--;
        } else
            k++;
    if (n == 1 && (out[0].root_deg & 15u) != 0u) {   /* a one-chord progression is the tonic (a pedal on bVI or iv: the
                                                       * tonic's chord, as the style colours it; Task 11 re-review) */
        int b = out[0].bars;
        out[0] = fn_chord(0, m, c7, c9);
        out[0].bars = (uint8_t)b;
    }
    return n;
}

int sg_chord_root(const sg_chord_t *c, int key) { return 48 + pc12(pc12(key) + (c ? deg_rel(c->root_deg & 15) : 0)); }

uint32_t sg_chord_word(const sg_chord_t *c, int key, int scale, int complexity)
{
    int cx = clampi(complexity, 0, 100), q, rel, root, n = 0;
    uint16_t m = SG_SCALE[harm_scale(scale)];
    uint32_t w = 0;
    int8_t t[5];
    if (!c)
        return 0;
    q = quality_of(c);
    rel = deg_rel(c->root_deg & 15);
    root = sg_chord_root(c, key);
    if (cx < 25)
        q = triad_of(q, m, rel);
    else if (cx < 60)
        q = q == SQ_M9 || q == SQ_M11 ? SQ_M7 : q == SQ_9 ? SQ_7 : q == SQ_ADD9 ? SQ_MAJ : q;
    else if (cx >= 85 && q == SQ_MIN && fits(m, rel, SQ_M7))
        q = SQ_M7;                                    /* (the plain triad's own 7th, where the scale has it) */
    else if (cx >= 85 && q == SQ_MAJ)
        q = fits(m, rel, SQ_MAJ7) ? SQ_MAJ7 : fits(m, rel, SQ_7) ? SQ_7 : SQ_MAJ;
    for (int i = 0; i < 5 && QT[q][i] >= 0; i++)
        t[n++] = QT[q][i];
    if (n == 5) {                                     /* (five tones: the fifth left out) */
        t[2] = t[3];
        t[3] = t[4];
        n = 4;
    }
    for (int i = 0; i < n; i++)
        w |= (uint32_t)(root + t[i]) << (8 * i);
    return w;
}

uint32_t sg_chord_word_at(int root, int quality, int key, int scale, int complexity)
{
    sg_chord_t c;
    c.root_deg = rel_deg(pc12(root) - pc12(key));
    c.quality = (uint8_t)(quality >= 0 && quality < NSQ ? quality : SQ_MAJ);
    c.bars = 1;
    return sg_chord_word(&c, key, scale, complexity);
}

uint32_t sg_transition(int next_root, int key, int scale, int complexity, uint32_t draw)
{
    uint16_t m = SG_SCALE[harm_scale(scale)], sm = SG_SCALE[scale_of(scale)];
    int rel = pc12(next_root - key), q = SQ_7, r = pc12(rel + 7);
    if (draw & 1u) {                                  /* a passing chord: the diatonic triad a scale step above or below */
        int d = (draw >> 1 & 1u) ? 1 : -1, x = rel;
        for (int i = 0; i < 11; i++)
            if (in_mask(sm, x = pc12(x + d)))
                break;
        if (triad_on(m, x) >= 0)
            r = x, q = triad_on(m, x);
    }
    return sg_chord_word_at(pc12(key + r), q, key, scale, complexity);
}

/* ------------------------------------------------------------------------------------------------ the voicing --- */
/* the close voicing of tones pc[] (count n) from inversion k with its lowest note low: ascending into v; 0 past 127 */
static int close_voicing(const uint8_t *pc, int n, int k, int low, uint8_t *v)
{
    int x = low;
    v[0] = (uint8_t)low;
    for (int j = 1; j < n; j++) {
        int want = pc[(k + j) % n];
        x++;
        x += pc12(want - x);
        if (x > 127)
            return 0;
        v[j] = (uint8_t)x;
    }
    return 1;
}
/* the movement from the voicing before (pv, count pn) to v (count n): voice by voice when the counts agree, else the
 * outer voices' */
static int moved(const uint8_t *pv, int pn, const uint8_t *v, int n)
{
    int d = 0;
    if (pn == n) {
        for (int i = 0; i < n; i++)
            d += abs_(v[i] - pv[i]);
        return d;
    }
    return abs_(v[0] - pv[0]) + abs_(v[n - 1] - pv[pn - 1]);
}
/* a voicing may move this much past the least, for the register's sake: the least-movement path of a progression that
 * climbs (G#m Db F# B, round and round) rises a few semitones a pass, and a fixed register then forces a leap back; the
 * pull to the middle halves those leaps (0.7 % of the changes over 2,000 progressions x 6 passes, against 1.6 %) */
#define VSLACK 2
int sg_voicing(uint32_t chord, int base_oct, int playfulness, uint32_t prev, uint32_t salt, uint8_t out[4])
{
    uint8_t pc[4], pv[4], cand[12][4], v[4], mv[12];
    int n = 0, pn = 0, nc = 0, base = 12 * (clampi(base_oct, 0, 8) + 1), best = -1, next = -1, bs = 1 << 20, ns = 1 << 20,
        mmin = 1 << 20;
    uint32_t h;
    if (!out)
        return 0;
    for (int i = 0; i < 4; i++) {
        if (chord >> (8 * i) & 255u)
            pc[n++] = (uint8_t)((chord >> (8 * i) & 255u) % 12u);
        if (prev >> (8 * i) & 255u)
            pv[pn++] = (uint8_t)(prev >> (8 * i) & 127u);
    }
    if (!n)
        return 0;
    for (int i = 1; i < pn; i++)                      /* (the voicing before, ascending: a caller's word may not be) */
        for (int j = i; j > 0 && pv[j - 1] > pv[j]; j--) {
            uint8_t t = pv[j];
            pv[j] = pv[j - 1], pv[j - 1] = t;
        }
    for (int k = 0; k < n; k++)                       /* every inversion with its lowest note in base - 6 .. base + 11 */
        for (int o = -1; o <= 1; o++) {
            int low = base + pc12(pc[k] - base) + 12 * o;
            if (low < base - 6 || low >= base + 12 || low < 1 || !close_voicing(pc, n, k, low, cand[nc]))
                continue;
            nc++;
        }
    if (!nc) {                                        /* (an octave too high for every inversion: the lowest) */
        for (int i = 0; i < n; i++)
            out[i] = (uint8_t)(12 + pc[i] + 12 * i);
        return n;
    }
    for (int i = 0; i < nc && pn; i++) {              /* the least movement */
        int d = moved(pv, pn, cand[i], n);
        mv[i] = (uint8_t)(d < 255 ? d : 255);
        mmin = d < mmin ? d : mmin;
    }
    for (int i = 0; i < nc; i++) {                    /* of the voicings that move little (at most VSLACK past the least,
                                                       * and 7 in all), the one nearest the octave's middle: the register
                                                       * holds (no drift to the window's edge and a leap back); none before:
                                                       * root position at base. The next best too (playfulness) */
        int s, mid = abs_(cand[i][0] - (base + 3));
        if (pn)
            s = mv[i] <= mmin + VSLACK && (mv[i] <= 7 || mv[i] == mmin) ? mid * 16 + mv[i] : 4096 + mv[i] * 16 + mid;
        else
            s = (cand[i][0] % 12 == pc[0] ? 0 : 64) + mid;
        if (s < bs) {
            next = best, ns = bs;
            best = i, bs = s;
        } else if (s < ns) {
            next = i, ns = s;
        }
    }
    for (int i = 0; i < n; i++)
        v[i] = cand[best][i];
    h = (chord * 2654435761u) ^ (prev * 40503u) ^ (salt * 2246822519u);   /* (playfulness: the same change and salt
                                                       * voice the same) */
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    if ((int)(h % 100u) < clampi(playfulness, 0, 100)) {
        if (n >= 3 && ((h >> 8 & 1u) || next < 0) && v[n - 2] >= 13) {   /* the open voicing: drop 2 */
            v[n - 2] = (uint8_t)(v[n - 2] - 12);
            for (int i = 1; i < n; i++)
                for (int j = i; j > 0 && v[j - 1] > v[j]; j--) {
                    uint8_t t = v[j];
                    v[j] = v[j - 1], v[j - 1] = t;
                }
        } else if (next >= 0)
            for (int i = 0; i < n; i++)
                v[i] = cand[next][i];
    }
    for (int i = 0; i < n; i++)
        out[i] = v[i];
    return n;
}

/* ------------------------------------------------------------------------------------------------ the bass bar --- */
int sg_bass_tpl(const style_t *st, int fam, uint16_t seed)
{
    int nb, c = 0, mask = 0, k;
    uint32_t r;
    if (!st)
        return -1;
    nb = st->nbass < STY_NBASS ? st->nbass : STY_NBASS;
    if (nb <= 0)
        return -1;
    for (int t = 0; t < nb; t++)
        if (fam >= 0 && fam < STY_NFAM && (st->bas[t].fams >> fam & 1u))
            mask |= 1 << t, c++;
    if (!c)
        mask = (1 << nb) - 1, c = nb;
    r = sg_rng(seed, (uint32_t)clampi(fam, 0, 15), SALT_TPL);
    k = (int)(nx(&r) % (uint32_t)c);
    for (int t = 0; t < nb; t++)
        if (mask >> t & 1 && k-- == 0)
            return t;
    return 0;
}
/* k scale steps (of mask m over key) from note, which is first snapped down onto the scale */
static int sstep(int note, int key, uint16_t m, int k)
{
    for (int i = 0; i < 12 && !in_mask(m, note - key); i++)
        note--;
    for (; k > 0; k--)
        for (int i = 0; i < 12; i++)
            if (in_mask(m, ++note - key))
                break;
    for (; k < 0; k++)
        for (int i = 0; i < 12; i++)
            if (in_mask(m, --note - key))
                break;
    return note;
}
/* a template degree (SBD_*) against chord quality q on the root note lo: the note (octave degree: lo + 12 when the
 * octaves allow) */
static int deg_note(int d, int q, int lo, int key, uint16_t m, int oct)
{
    int rin = in_mask(m, lo - key);
    switch (d) {
    case SBD_OCT: return oct ? lo + 12 : lo;
    case SBD_5:
        for (int i = 1; i < 5 && QT[q][i] >= 0; i++)
            if (QT[q][i] >= 6 && QT[q][i] <= 8)
                return lo + QT[q][i];
        return lo + 7;
    case SBD_B3:
        if (QT[q][1] >= 2 && QT[q][1] <= 5)
            return lo + QT[q][1];
        return rin ? sstep(lo, key, m, 2) : lo + 3;
    case SBD_B7:
        for (int i = 2; i < 5 && QT[q][i] >= 0; i++)
            if (QT[q][i] == 10 || QT[q][i] == 11)
                return lo + QT[q][i];
        return rin ? sstep(lo, key, m, 6) : lo + 10;
    case SBD_B6: return rin ? sstep(lo, key, m, 5) : lo + 8;
    case SBD_2: return rin ? sstep(lo, key, m, 1) : lo + 2;
    default: return lo;
    }
}
/* the scale steps of mask m (over key) between notes a and b, signed (b above a: positive) */
static int sdist(int a, int b, int key, uint16_t m)
{
    int d = 0;
    for (int x = (a < b ? a : b) + 1; x <= (a < b ? b : a); x++)
        d += in_mask(m, x - key);
    return b >= a ? d : -d;
}
/* a chord tone (root, third, fifth, seventh of quality q over root pitch class rpc) */
static int chord_tone(int note, int q, int rpc)
{
    for (int i = 0; i < 5 && QT[q][i] >= 0; i++)
        if (pc12(note - rpc - QT[q][i]) == 0)
            return 1;
    return 0;
}
/* the choices' set (LEAP, sg_bass_par_t.interval) from prev, inside lo .. hi: the root and its octaves; 2 + the fifth;
 * 3 + the 7th and third; 4..7 + the scale's tones within that many scale steps of prev. Weights: chord tones 8, others 4,
 * prev itself 1 (the least wanted), the root + anchoring / 5 either way; nothing fits: prev */
static int choose(int prev, int leap, int lo, int hi, int key, uint16_t m, int q, int rpc, int anch, uint32_t draw)
{
    int notes[24], nn = 0;
    uint8_t w[24];
    for (int x = lo; x <= hi && nn < 24; x++) {
        int r = pc12(x - rpc), cls;
        if (r == 0)
            cls = 1;
        else if (r == pc12(deg_note(SBD_5, q, rpc, key, m, 0) - rpc))
            cls = 2;
        else if (chord_tone(x, q, rpc))
            cls = 3;
        else if (in_mask(m, x - key) && abs_(sdist(prev, x, key, m)) <= leap)
            cls = 4;
        else
            continue;
        if (cls > leap && !(cls == 4 && leap >= 4))
            continue;
        notes[nn] = x;
        w[nn++] = (uint8_t)((x == prev ? 1 : 4 + (cls <= 3 ? 4 : 0)) + (cls == 1 ? anch / 5 : 0));   /* (the root pulled even
                                                       * as the note before) */
    }
    return nn ? notes[pick(w, nn, draw)] : prev;
}

int sg_bass_bar(const style_t *st, int tpl, const sg_chord_t *c, const sg_bass_par_t *p, uint32_t rng, sg_ev_t out[16])
{
    uint8_t note[16] = {0}, vel[16] = {0}, gate[16] = {0}, wdeg[16];
    int n = 0, q, key, lo, hi, octs, leap, anch, dens, ent, prev, rpc, held = 0, last = -1;
    uint16_t m;
    uint32_t s = rng ? rng : 1u, v;
    const sty_bass_t *b;
    if (!st || !c || !p || !out || tpl < 0 || tpl >= st->nbass || tpl >= STY_NBASS)
        return 0;
    b = &st->bas[tpl];
    q = quality_of(c);
    key = pc12(p->key);
    m = SG_SCALE[scale_of(p->scale)];
    octs = clampi(p->octave, 0, 2);
    leap = clampi(p->interval, 1, 7);
    anch = clampi(p->anchoring, 0, 100);
    dens = clampi(p->density, 0, 100);
    ent = clampi(p->entropy, 0, 100);
    v = p->vary ? p->vary : 1u;
    rpc = pc12(key + deg_rel(c->root_deg & 15));
    lo = clampi(p->low, 0, 100) + pc12(rpc - clampi(p->low, 0, 100));
    hi = lo + 12 * (octs + 1) - 1;
    hi = hi > 127 ? 127 : hi;
    prev = lo;
    /* the template, as written: its degrees (a "player's choice" with chance density; above 50 anchoring roots the beats) */
    for (int i = 0; i < 16; i++) {
        int g = (int)SB_GATE(b->step[i]), d = (int)SB_DEG(b->step[i]);
        wdeg[i] = (uint8_t)d;
        if (g == SBG_REST || (d == SBD_ANY && !genrng_hit(nx(&s), (unsigned)dens)))
            continue;
        if (!(i & 3) && anch > SG_ANCH_DEF && genrng_hit(nx(&s), (unsigned)(2 * (anch - SG_ANCH_DEF))))
            d = d == SBD_OCT ? SBD_OCT : SBD_ROOT;
        if (d == SBD_ANY) {
            uint32_t x = nx(&s);
            if (ent && genrng_hit(nx(&v), (unsigned)ent))
                x = nx(&v);                           /* (this loop's own choice) */
            note[i] = (uint8_t)choose(prev, leap, lo, hi, key, m, q, rpc, anch, x);
        } else
            note[i] = (uint8_t)clampi(deg_note(d, q, lo, key, m, 1), 1, 127);
        wdeg[i] = (uint8_t)d;
        vel[i] = (uint8_t)(SB_ACC(b->step[i]) ? 112 : 92);
        gate[i] = (uint8_t)g;
        prev = note[i];
    }
    /* NOTES: below 50 drop the weak notes, above fill the rests */
    if (dens < SG_NOTES_DEF) {
        int cand = 0, k;
        for (int i = 1; i < 16; i++)
            cand += note[i] && !SB_ACC(b->step[i]);
        k = (cand * (SG_NOTES_DEF - dens) + SG_NOTES_DEF / 2) / SG_NOTES_DEF;
        for (int rank = 1; rank <= 3 && k; rank++)    /* (sixteenths first, then eighths, then the beats after step 1;
                                                       * the later first) */
            for (int i = 15; i >= 1 && k; i--)
                if (note[i] && (rank == 1 ? (i & 1) : rank == 2 ? (i & 3) == 2 : !(i & 3)) && !SB_ACC(b->step[i]))
                    note[i] = 0, k--;
    } else if (dens > SG_NOTES_DEF) {
        int cand = 0, k, tie = 0, nok = 1;
        uint8_t ok[16] = {0};
        for (int i = 0; i < 16; i += 4)               /* (a template resting on every beat is never on a kick step: TEB2's
                                                       * rumble; its fills keep off the beats: Task 11 re-review) */
            nok &= SB_GATE(b->step[i]) == SBG_REST;
        for (int i = 0; i < 16; i++) {                /* (a rest inside a tie stays one: the slide keeps its note) */
            if (note[i])
                tie = gate[i] == SBG_TIE;
            else if (!tie && !(nok && !(i & 3)))
                ok[i] = 1, cand++;
        }
        k = (cand * (dens - SG_NOTES_DEF) + (100 - SG_NOTES_DEF) / 2) / (100 - SG_NOTES_DEF);
        for (int rank = 1; rank <= 3 && k; rank++)    /* (eighth off-beats first, then sixteenths, then the beats; the
                                                       * earlier first) */
            for (int i = 0; i < 16 && k; i++)
                if (ok[i] && (rank == 1 ? (i & 3) == 2 : rank == 2 ? (i & 1) : !(i & 3))) {
                    int pv = 0;
                    for (int j = i - 1; j >= 0 && !pv; j--)
                        pv = note[j];
                    pv = pv ? pv : lo;
                    note[i] = (uint8_t)(genrng_hit(nx(&s), 50) && pv + 12 <= 127 ? pv + 12 : pv);
                    vel[i] = 72;
                    gate[i] = SBG_SHORT;
                    wdeg[i] = SBD_ROOT;
                    ok[i] = 0;
                    k--;
                }
    }
    /* entropy's passing notes: an empty off-beat, never inside a held (long or tied) note, from the choices' set */
    prev = lo;
    for (int i = 0; i < 16; i++) {
        if (note[i]) {
            held = gate[i] == SBG_LONG || gate[i] == SBG_TIE;
            prev = note[i];
            continue;
        }
        if (held || !ent || !(i & 1) || !genrng_hit(nx(&v), (unsigned)(ent / 5)))
            continue;
        note[i] = (uint8_t)choose(prev, leap, lo, hi, key, m, q, rpc, anch, nx(&v));
        vel[i] = 72;
        gate[i] = SBG_SHORT;
        wdeg[i] = SBD_ANY;
        prev = note[i];
    }
    /* OCTAVES: a non-beat root jumps up 1..octave octaves (the template's own octave plays as written) */
    for (int i = 1; i < 16 && octs; i++)
        if (note[i] == lo && (i & 3) && wdeg[i] != SBD_OCT && genrng_hit(nx(&s), (unsigned)(25 * octs)))
            note[i] = (uint8_t)clampi(lo + 12 * (1 + (int)(nx(&s) % (uint32_t)octs)), 1, 127);
    /* LEAP 3 and up: the bar's last note may approach the next chord's root, a scale step from it */
    for (int i = 0; i < 16; i++)
        if (note[i])
            last = i;
    if (leap >= 3 && p->next && last > 0 && genrng_hit(nx(&s), 50)) {
        int nr = note[last] - pc12(note[last] - (p->next - 1));   /* (the next root at or under the last note) */
        int up = sstep(nr + 12 * (note[last] - nr > 6), key, m, 1), dn = sstep(nr + 12 * (note[last] - nr > 6), key, m, -1);
        int a = abs_(up - note[last]) < abs_(dn - note[last]) ? up : dn;
        if (a != note[last] && a >= 1 && a <= 127)
            note[last] = (uint8_t)a;
    }
    for (int i = 0; i < 16; i++)
        if (note[i]) {
            out[n].step = (uint8_t)i, out[n].tick = 0, out[n].note = note[i], out[n].vel = vel[i];
            out[n].len16 = gate[i];               /* (the gate, until the lengths below) */
            n++;
        }
    for (int i = 0; i < n; i++) {                     /* the lengths: short 1; long to the next note; a tie one past it */
        int gap = (i + 1 < n ? out[i + 1].step : 16) - out[i].step, g = out[i].len16;
        out[i].len16 = (uint8_t)(g == SBG_LONG ? gap : g == SBG_TIE ? (gap + 1 > 16 ? 16 : gap + 1) : 1);
    }
    return n;
}

/* ----------------------------------------------------------------------------------------------- the groove bar --- */
static const uint8_t VEL_OF[4] = {0, SG_VEL_GHOST, SG_VEL_HIT, SG_VEL_ACCENT};
typedef struct {
    sg_hit_t *o;
    int n, ent, res;                  /* res: the table's hits still to come, kept room for (an ornament never takes it) */
    uint32_t s;
    const sty_fam_t *f;
} gb_t;
static void gb_add(gb_t *g, int step, int lane, int cls, int rat, int orn)   /* orn: an ornament (entropy's) */
{
    sg_hit_t *h;
    int vel = VEL_OF[cls & 3], j = g->ent * 6 / 100;
    if (g->n + (orn ? g->res : 0) >= SG_NHIT)
        return;
    if (j)                                            /* (humanised, inside the class: sg_vel_class) */
        vel += (int)(nx(&g->s) % (uint32_t)(2 * j + 1)) - j;
    h = &g->o[g->n++];
    h->step = (uint8_t)step;
    h->lane = (uint8_t)lane;
    h->vel = (uint8_t)vel;
    h->rat = (uint8_t)rat;
    h->tick = (uint8_t)(g->f->swing_lanes >> lane & 1u ? sg_swing_tick(step, g->f->swing) - 24 * step : 0);
}
int sg_groove_bar(const style_t *st, int fam, int bar_kind, int entropy, uint32_t rng, sg_hit_t out[48])
{
    gb_t g;
    int e = clampi(entropy, 0, 100);
    if (!st || !out || fam < 0 || fam >= st->nfam || fam >= STY_NFAM || bar_kind < 0 || bar_kind >= STY_NBAR)
        return 0;
    g.o = out, g.n = 0, g.ent = e, g.s = rng ? rng : 1u, g.f = &st->fam[fam], g.res = 0;
    for (int ln = SL_K; ln < NSL; ln++)               /* the skeleton, as the table has it; the other lanes' table hits
                                                       * counted: the K and S ornaments leave them room */
        for (int i = 0; i < 16; i++) {
            int c = style_cell(st, fam, bar_kind, ln, i);
            if (c && ln <= SL_S)
                gb_add(&g, i, ln, c, style_ratchet(st, fam, bar_kind, ln, i), 0);
            else if (c)
                g.res++;
        }
    if (e) {                                          /* a K pickup on an empty one of steps 11, 15, 16; S ghosts */
        if (genrng_hit(nx(&g.s), (unsigned)(e * 2 / 5))) {
            static const uint8_t PK[3] = {10, 14, 15};
            uint8_t free_[3];
            int nf = 0;
            for (int k = 0; k < 3; k++)
                if (!style_cell(st, fam, bar_kind, SL_K, PK[k]))
                    free_[nf++] = PK[k];
            if (nf)
                gb_add(&g, free_[nx(&g.s) % (uint32_t)nf], SL_K, SCL_HIT, 0, 1);
        }
        for (int i = 0; i < 16; i++)
            if (!style_cell(st, fam, bar_kind, SL_S, i) && genrng_hit(nx(&g.s), (unsigned)(e * 3 / 25)))
                gb_add(&g, i, SL_S, SCL_GHOST, 0, 1);
    }
    for (int ln = SL_H; ln < NSL; ln++)               /* the other lanes; entropy moves a roll's count by one, rolls a hat */
        for (int i = 0; i < 16; i++) {
            int c = style_cell(st, fam, bar_kind, ln, i), rat;
            if (!c)
                continue;
            rat = style_ratchet(st, fam, bar_kind, ln, i);
            if (e && rat && genrng_hit(nx(&g.s), (unsigned)(e / 2)))
                rat = clampi(rat + (nx(&g.s) & 1u ? 1 : -1), 2, 4);
            else if (e && !rat && ln == SL_H && genrng_hit(nx(&g.s), (unsigned)(e * 3 / 50)))
                rat = 2;
            gb_add(&g, i, ln, c, rat, 0);
        }
    g.res = 0;
    if (e)                                            /* ghosts on the empty hat steps (no open hat there) */
        for (int i = 0; i < 16; i++)
            if (!style_cell(st, fam, bar_kind, SL_H, i) && !style_cell(st, fam, bar_kind, SL_O, i) &&
                genrng_hit(nx(&g.s), (unsigned)(e / 4)))
                gb_add(&g, i, SL_H, SCL_GHOST, 0, 1);
    return g.n;
}

int sg_bar_kind(int bar, int fill_every, int var_rule)
{
    int per = var_rule & 15, which = var_rule >> 4 & 15;
    if (bar < 0)
        return SB_A;
    if (fill_every > 0 && (bar + 1) % fill_every == 0)
        return SB_FILL;
    if (per && which && which <= per && bar % per == which - 1)
        return SB_B;
    return SB_A;
}

int sg_swing_tick(int step, int pct)
{
    step = clampi(step, 0, 15);
    pct = clampi(pct, 50, 75);
    return step & 1 ? (step - 1) * 24 + (48 * pct + 50) / 100 : step * 24;
}

/* --------------------------------------------------------------------------- S16: high entropy's structure --- */
#define SALT_PH 107
#define SG_LOOK 8                     /* the phrases a section's draw is looked for back over */
static const uint16_t SECT_K[SG_NSECT] = {0, 23131, 46261};   /* a section's seed: the scene's, xor this */
int sg_phrase_len(int len_bars, int fill_every)
{
    int a = clampi(len_bars, 1, 16), b = clampi(fill_every, 0, 64);
    return a > b ? a : b;
}
int sg_section(uint16_t seed, int entropy, uint32_t phrase)
{
    int e = clampi(entropy, 0, 100);
    unsigned pct;
    if (e <= SG_ENT_STRUCT)
        return 0;
    pct = (unsigned)((e - SG_ENT_STRUCT) * SG_STRUCT_MAX / (100 - SG_ENT_STRUCT));
    for (uint32_t k = 0; k < SG_LOOK && k < phrase; k++) {   /* the latest phrase (from this one back) whose draw fired:
                                                       * its section sticks; none within the lookback: home */
        uint32_t r = sg_rng(seed, phrase - k, SALT_PH);
        if (genrng_hit(nx(&r), pct))
            return (int)(nx(&r) % (uint32_t)SG_NSECT);
    }
    return 0;
}
uint16_t sg_section_seed(uint16_t seed, int section)
{
    return (uint16_t)(seed ^ SECT_K[section >= 0 && section < SG_NSECT ? section : 0]);
}
uint16_t sg_phrase_seed(uint16_t seed, uint16_t scene_seed, int entropy, uint32_t phrase)
{
    return sg_section_seed(seed, sg_section(scene_seed, entropy, phrase));
}
int sg_phrase_family(const style_t *st, int fam_pin, uint16_t scene_seed, int bpm_x_speed, int entropy, uint32_t phrase)
{
    if (!st)
        return 0;
    return style_family(st, fam_pin, sg_section_seed(scene_seed, sg_section(scene_seed, entropy, phrase)), bpm_x_speed);
}


/* ----------------------------------------------------------------------------------- S17: the melodic lead --- */
#define SALT_LEAD 109                 /* the motif's rhythm and contour (seed, 0) */
#define SALT_LANS 113                 /* the answer's last onset (seed, motif bar); + 2 the approach */
#define SALT_LSLOT 127                /* a slot's own draws (seed, motif bar x 16 + slot): pitch, length, accent, slide */
#define SALT_LEND 131                 /* the phrase end's last beat (seed) */
/* the nearest to x of the n tones L whose pitch class is in pcs (bit pc; 0: any), its index; -1 none */
static int lnear(const uint8_t *L, int n, int x, unsigned pcs)
{
    int best = -1, bd = 1 << 20;
    for (int i = 0; i < n; i++)
        if ((!pcs || pcs >> (L[i] % 12) & 1u) && abs_(L[i] - x) < bd)
            bd = abs_(L[i] - x), best = i;
    return best;
}
/* an onset among the free slots (stride apart) by the weights W (by slot), from draw; -1 none */
static int lpick(const uint8_t *on, int stride, uint32_t draw)
{
    static const uint8_t W[16] = {8, 1, 3, 1, 4, 1, 3, 1, 5, 1, 3, 1, 4, 1, 3, 2};
    uint8_t ww[16], ix[16];
    int n = 0;
    for (int s = 0; s < 16; s += stride)
        if (!on[s])
            ww[n] = W[s], ix[n++] = (uint8_t)s;
    return n ? ix[pick(ww, n, draw)] : -1;
}
/* x a semitone from a sounding tone (snd: bit pc) */
static int lclash(int x, unsigned snd) { return (snd >> pc12(x + 1) & 1u) || (snd >> pc12(x - 1) & 1u); }

int sg_lead_bar(uint16_t seed, const sg_lead_par_t *p, sg_ev_t out[16])
{
    uint8_t on[16] = {0}, L[24], ix[16] = {0}, vel[16] = {0}, kind[16] = {0};   /* kind: 1 a note, 2 a pickup */
    int role, key, lo, nL = 0, bars, plen, bar, mb, ent, stride, shape, span, n = 0, rest, last = -1, rix = 0, end;
    unsigned cin = 0, snd = 0;
    uint16_t m;
    uint32_t r, v, w;
    if (!p || !out || !(w = p->chord))
        return 0;
    role = p->role;
    if (role != SLR_MOTIF && role != SLR_RIFF && role != SLR_303)
        return 0;
    key = pc12(p->key);
    m = SG_SCALE[scale_of(p->scale)];
    for (int k = 0; k < 4; k++)
        if (w >> (8 * k) & 0xFFu) {
            int x = (int)(w >> (8 * k) & 0xFFu);
            snd |= 1u << pc12(x);
            cin |= in_mask(m, x - key) ? 1u << pc12(x) : 0u;
            if (!rix)
                rix = pc12(x) + 1;                    /* (the root: the word's first note) */
        }
    snd |= p->sound & 0xFFFu;
    /* the window: from the lowest scale tone at or above low (the 303 two octaves under it), 14 semitones up */
    lo = clampi(p->low, 36, 96) - (role == SLR_303 ? 24 : 0);
    for (int x = lo; x <= lo + 14; x++)
        if (in_mask(m, x - key))
            L[nL++] = (uint8_t)x;
    bars = role == SLR_MOTIF ? clampi(p->bars, 1, 4) : 1;
    plen = clampi(p->plen, 1, 64);
    bar = p->bar % plen;
    mb = bar % bars;
    ent = clampi(p->entropy, 0, 100);
    rest = clampi(p->rest, 0, 100);
    stride = role != SLR_303 && p->grid != SLG_16TH ? 2 : 1;
    v = p->vary ? p->vary : 1u;
    /* the rhythm, from the seed alone: the motif's (every bar of it), the answer's last onset its own */
    r = sg_rng(seed, 0, SALT_LEAD);
    shape = (int)(nx(&r) % 3u);                       /* arch, rise, fall */
    span = role == SLR_MOTIF ? 4 + (int)(nx(&r) % 4u) : 2 + (int)(nx(&r) % 3u);
    if (role == SLR_303) {
        for (int s = 0; s < 16; s++)
            on[s] = (uint8_t)(!s || !genrng_hit(nx(&r), (unsigned)rest / 2u));
    } else {
        int k = role == SLR_MOTIF ? clampi(p->density / 30 + 1 + (int)(nx(&r) & 1u), 2, 4)
                                  : clampi(16 / stride * (100 - rest) / 200 + 2, 3, 12);
        if (role == SLR_RIFF)
            on[0] = 1, k--;
        for (int i = 0; i < k; i++) {
            int s = lpick(on, stride, nx(&r));
            if (s >= 0)
                on[s] = 1;
        }
        for (int d = 1; d < 8 && !on[0] && !on[8]; d++)   /* (a motif lands on step 1 or 9: the one nearest 9 moves there) */
            if (on[8 - d] || on[8 + d])
                on[on[8 - d] ? 8 - d : 8 + d] = 0, on[8] = 1;
        if (role == SLR_MOTIF && bars > 1 && mb == bars - 1) {   /* the answer: its last onset elsewhere */
            uint32_t a = sg_rng(seed, (uint32_t)mb, SALT_LANS);
            int s, l = 15;
            while (l > 0 && !on[l])
                l--;
            on[l] = 2;                                /* (not drawn again) */
            s = lpick(on, stride, nx(&a));
            on[l] = 0;
            on[s >= 0 ? s : l] = 1;
        }
    }
    end = bar == plen - 1 && plen > 1 && role != SLR_MOTIF;
    if (end) {                                        /* the phrase's last bar: its last beat another */
        uint32_t e = sg_rng(seed, 0, SALT_LEND);
        for (int s = 12; s < 16; s += stride)
            on[s] = (uint8_t)genrng_hit(nx(&e), role == SLR_303 ? 80u : 50u);
        on[14] = 1;
    }
    for (int s = 1; s < 15 && ent; s++)               /* entropy: a weak onset a slot late */
        if (on[s] && s != 8 && s + stride < 16 && !on[s + stride] && s + stride != 8 &&
            genrng_hit(nx(&v), (unsigned)ent / 8u))
            on[s] = 0, on[s + stride] = 1, s += stride;
    /* the pitches: the contour's scale step, the chord's nearest tone on steps 1 and 9 */
    for (int s = 0; s < 16; s++) {
        uint32_t d, d1, d2;
        int pos = mb * 16 + s, tot = bars * 16, h, i = -1;
        if (!on[s])
            continue;
        d = sg_rng(seed, (uint32_t)pos, SALT_LSLOT);
        d1 = nx(&d), d2 = nx(&d);
        h = shape == 0 ? span - abs_(2 * pos - tot) * span / tot : shape == 1 ? pos * span / tot : span - pos * span / tot;
        h += (int)(d1 % 3u) - 1;
        kind[s] = (uint8_t)(1 | (role != SLR_MOTIF && genrng_hit(nx(&d), 25) ? 8 : 0));   /* (RIFF: two steps; 303: a slide) */
        vel[s] = (uint8_t)(role == SLR_RIFF ? (s & 3 ? (s & 1 ? 84 : 92) : 108) : (s & 7 ? 88 : 100));
        if (role == SLR_303) {                        /* (the root mostly, the chord's tones, a step; accents, octaves) */
            i = (int)(d1 % 8u) < 4 ? lnear(L, nL, lo, 1u << (rix - 1)) : (int)(d1 % 8u) < 6 ? lnear(L, nL, lo + 7, cin) : -1;
            h = (int)(d1 % 3u);
            vel[s] = (uint8_t)(genrng_hit(d2, 35) ? 120 : 84);
            kind[s] |= (uint8_t)(genrng_hit(nx(&d), 25) ? 4 : 0);
        }
        ix[s] = (uint8_t)clampi((i >= 0 ? i : h) + (end && s >= 12 ? 1 + (int)(d2 % 2u) : 0), 0, nL - 1);
        if (ent && s != 0 && s != 8 && genrng_hit(nx(&v), (unsigned)ent / 4u))   /* entropy: a weak note a step away */
            ix[s] = (uint8_t)clampi(ix[s] + (nx(&v) & 1u ? 1 : -1), 0, nL - 1);
        last = s;
    }
    if (last >= 12 && p->next && role != SLR_303 && genrng_hit(sg_rng(seed, (uint32_t)mb, SALT_LANS + 2), 50)) {
        int nr = lnear(L, nL, L[ix[last]], 1u << pc12(p->next - 1));   /* (the next chord's root, a scale step from it) */
        if (nr >= 0)
            ix[last] = (uint8_t)clampi(nr + (L[ix[last]] > L[nr] ? 1 : -1), 0, nL - 1);
    }
    for (int s = 15, q; s > 0 && ent; s--)            /* entropy: a pickup, the scale step over the note after */
        if ((q = s - stride) > 0 && q != 8 && kind[s] && !kind[q] && genrng_hit(nx(&v), (unsigned)ent / 6u)) {
            kind[q] = 2;
            ix[q] = (uint8_t)clampi(ix[s] + 1, 0, nL - 1);
            vel[q] = 70;
            s = q;
        }
    for (int s = 0; s < 16; s++) {
        int x;
        if (!kind[s])
            continue;
        x = L[ix[s]];
        if ((s == 0 || s == 8) && cin)
            x = L[lnear(L, nL, x, cin)];
        if (role == SLR_MOTIF && bars > 1 && mb == bars - 1 && s > 8 && (cin >> (rix - 1) & 1u) && (kind[s] & 3) == 1) {
            int k = s + 1;                            /* (the answer's last note: the root) */
            while (k < 16 && !kind[k])
                k++;
            if (k == 16)
                x = L[lnear(L, nL, x, 1u << (rix - 1))];
        }
        if (kind[s] & 4)
            x += 12;
        for (int d = 1; d <= 12 && lclash(x, snd); d++)  /* (never a semitone against a sounding tone: the nearest chord
                                                          * tone that is not; none within 6, a scale tone that is not) */
            for (int sg = -1, y; sg <= 1; sg += 2)
                if (!lclash(y = x + sg * (d > 6 ? d - 6 : d), snd) &&
                    (d > 6 ? in_mask(m, y - key) : snd >> pc12(y) & 1u)) {
                    x = y;
                    break;
                }
        out[n].step = (uint8_t)s;
        out[n].tick = 0;
        out[n].note = (uint8_t)x;
        out[n].vel = vel[s] ? vel[s] : 88;
        out[n].len16 = kind[s];                       /* (its kind, until the lengths below) */
        n++;
    }
    for (int i = 0; i < n; i++) {                     /* the lengths: MOTIF the gap less its rests; RIFF 1, 2; 303 1, a slide */
        int gap = (i + 1 < n ? out[i + 1].step : 16) - out[i].step, k = out[i].len16 & 8;
        if (role == SLR_MOTIF)
            k = clampi(gap * (100 - rest) / 100, 1, gap > 1 ? (gap - 1 < 6 ? gap - 1 : 6) : 1);
        else if (role == SLR_RIFF)
            k = k && gap >= 2 ? 2 : 1;
        else
            k = k && i + 1 < n && gap <= 2 ? gap + 1 : 1;
        out[i].len16 = (uint8_t)k;
    }
    for (int i = n - 2; i >= 0; i--)                  /* (a slide onto the same note: one note, held through) */
        if (out[i].step + out[i].len16 > out[i + 1].step && out[i + 1].note == out[i].note) {
            out[i].len16 = (uint8_t)(out[i + 1].step - out[i].step + out[i + 1].len16);
            for (int j = i + 1; j + 1 < n; j++)
                out[j] = out[j + 1];
            n--;
        }
    return n;
}
