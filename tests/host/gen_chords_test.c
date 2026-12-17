/* SPDX-License-Identifier: GPL-3.0-only */
/* Song machine Task 12 (spec S8, S5, section 3 "Harmony"): the Chords player (seq.c chd_*), a synth's, plays chords that
 * follow the conductor (brain_chord; brain_q, the quality the Bass's progression gave it) and never draws a progression of
 * its own; and the arp lead (seq.c arp_lead) of a machine scene arps the conductor's chord while no key is held. The
 * expected chords come from the conductor as logged at each note (and the song core: sg_chord_word_at, the style's stab
 * rhythm), so the checks are against the spec's rule, not the player's own state.
 *   t_chords_follow     a stub harmony source (track 5's steps, FOLLOW 5: a note a bar, a triad, no quality): every chord the
 *                       Chords strike is the conductor's chord's tones, its root among them; with the Bass as the source (its
 *                       quality byte): the chord the Bass's quality at the Chords' complexity (sg_chord_word_at), on its root
 *   t_change_sparse     Change Density 0: the voicing changes only where the conductor's chord changed; as many voicing
 *                       changes as conductor changes
 *   t_change_busy       Change Density 100, a Bass changing chord every bar: before each change exactly one transition chord,
 *                       struck on the last beat (the bar's 13th sixteenth), not the chord in force; nothing else in that beat
 *   t_hold_density      Hold 0: the onsets are the style's stab rhythm (hip hop: steps 3, 7, 11, 15), each short; Hold 100:
 *                       one strike a chord span (on its first bar line), held through it (no note off until the change)
 *   t_note_prob         NOTE 2 at 0: the voicing's second voice never sounds; at 50: 50 +- 10 % of 400 hits
 *   t_variation_bounds  VEL/LEN/GATE VAR 50: every velocity within 50 % of the velocity, every length within the bounds of a
 *                       50 % longer or shorter step; they vary; at 0 they do not
 *   t_chord_empty       the conductor's chord 0: no note, no crash; the notes held end
 *   t_arp_from_chord    a machine scene: track 4's arp, no key: its notes are the conductor's chord's (the chord moves, they
 *                       follow); a key held: the key's notes; let go: the chord's again; the scene's speed 2x halves its
 *                       period; a scene bake of it records its notes (arp_bake)
 *   t_chords_cpu        (measured, printed) a step's call, a bar's plan, a change's voicing: host ns
 * The melodic lead (Task 16b, spec S17): the arp lead of a MOTIF, RIFF or 303 role plays sg_lead_bar (seq.c mel_*)
 *   t_lead_live         7 styles/families x entropy 0, 70, 16 bars: in the scale, steps 1 and 9 the conductor's chord's tones,
 *                       the role's notes a bar, on the step grid, over the Chords; 303 glides and accents; replayed the same
 *   t_lead_phrase       entropy 0: the 8-bar phrase repeats exactly, a MOTIF's onsets every 2 bars, a RIFF's every bar; 70 varies
 *   t_lead_section      track 1's entropy 100 (S16): a phrase in another section a new motif, at home the same
 *   t_lead_bake         a scene bake records the notes as played live (pitch, velocity), entropy 0 and 70
 *   t_lead_bar1         (Task 16c) bar 1's lead in the register of the bars after it: the Chords' OCTAVE as recorded
 *   t_lead_reg_keys     (Task 16c fix 1) the arp over the Chords in every key, COMPLEX, entropy, from bar 1; the Chords on
 *                       another track
 *   t_lead_reg_top      (Task 16c fix 1) the line's top (OCTAVE 6): the arp folded inside 0..127, not clamped */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "seq.h"
#ifdef CH_RED
#define GEN_ENG_QUAL                  /* (the RED run: the CHORDS row as Task 3 left it, the stubs) */
#endif
#include "seq.c"
#include "fugue_glue.c"                 /* (the fugue live: its bar-rate glue, fugue Task 5b; nothing else) */
#include "gen_harness.h"

#if !(MOD_SONG && SONG_LIVE)
int main(void)
{
    printf("gen_chords: skipped (the song machine is not live in this build)\n");
    return 0;
}
#else
#define BARQ (16 * GEN_TICKS)         /* a sixteenth-bar of song ticks: 384 */
#define KEY 9                         /* A minor */
#define SCALE BS_MINOR

/* the note log: track, note, velocity, voice (the tag's low bits), the song tick, the conductor's chord and quality at it, the
 * sample, the Chords' transition word, the glide */
typedef struct { int trk, note, vel, v, tk; uint32_t chord, q, t, tw; int g, sq; } cn_t;   /* (sq: the log's order) */
static cn_t cn[40000];
static int cn_n;
typedef struct { int trk; uint32_t tag, t; int sq; } cf_t;   /* the note offs */
static int c_sq;
static cf_t cf[40000];
static int cf_n;
static void ct_on(void *x, int trk, int note, int vel, int glide, uint32_t tag)
{
    uint32_t tk = tg_S.host_gen_n ? tg_S.host_gen_n - 1u : (tg_S.step_tick - 1u) * GEN_TICKS;
    tg_on(x, trk, note, vel, glide, tag);
    if (cn_n < 40000)
        cn[cn_n++] = (cn_t){trk, note, vel, (int)(tag & 3u), (int)tk, tg_S.brain_chord, tg_S.brain_q, tg_now,
                             tg_S.gen[2].pl == PL_CHORDS && tg_S.gen[2].chd.tr ? tg_S.gen[2].chd.tw : 0u, glide, c_sq++};
}
static void ct_off(void *x, int trk, uint32_t tag)
{
    tg_off(x, trk, tag);
    if (cf_n < 40000)
        cf[cf_n++] = (cf_t){trk, tag, tg_now, c_sq++};
}
static seq_sink_t ct_sink;
static void (*ct_hook)(void);   /* (after every advance: a test's own) */
static void ct_blocks(uint32_t n)
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u, k;
        seq_advance(&tg_S, 0, &ct_sink);
        n -= b;
        while (b) {
            k = seq_until_event(&tg_S, b);
            tg_now += k;
            tg_adv++;
            seq_advance(&tg_S, k, &ct_sink);
            if (ct_hook)
                ct_hook();
            b -= k;
        }
    }
}
static uint32_t ct_six(int bpm) { return (uint32_t)(tg_six_q8(bpm) / 256); }
static void ct_bars(int bpm, int bars) { ct_blocks(ct_six(bpm) * 16u * (uint32_t)bars); }
static uint32_t ct_pos(int t) { return tg_S.gt[t].s * GEN_TICKS + tg_S.gt[t].k; }
static void ct_until(int t, uint32_t pos) { while (ct_pos(t) < pos) ct_blocks(32); }
static void ct_start(void)
{
    ct_sink = tg_sink;
    ct_sink.note_on = ct_on;
    ct_sink.note_off = ct_off;
    cn_n = cf_n = 0;
    seq_start(&tg_S, 1);
    seq_advance(&tg_S, 0, &ct_sink);
}

/* the Chords record */
typedef struct { int chg, hold, cplx, play, vvar, lvar, gvar, p[4], spd, ent, seed; } cp_t;
static const cp_t CP0 = {0, 30, 0, 0, 0, 0, 0, {100, 100, 100, 100}, 2, 0, 77};
/* track 2 (index 1) the Bass (hip hop, boom bap pinned, len index blen, seed bseed) when bass, the FOLLOW source f; track 3
 * (index 2) the Chords (record c); A minor */
static void ct_setup(int bpm, const cp_t *c, int bass, int blen, int bseed, int f)
{
    gen_t g;
    tg_reset();
    ct_hook = 0;
    tg_S.bpm = (float)bpm;
    if (bass) {
        tg_par[1][TP_PLAYER] = PL_BASS;
        gen_defaults(&g, GK_BASS, 0);
        g.bs.style = ST_HIPHOP;
        g.bs.fam = 1;
        g.bs.len = (uint8_t)blen;
        g.bs.ent = 0;
        g.bs.seed = (uint16_t)bseed;
        TG_CHECK(gen_store(&tg_P, 1, &g) == 0);
    }
    tg_par[2][TP_PLAYER] = PL_CHORDS;
    tg_par[2][TP_OCT] = 2;
    gen_defaults(&g, GK_CHORDS, 0);
    g.ch.style = ST_HIPHOP;
    g.ch.chg = (uint8_t)c->chg;
    g.ch.hold = (uint8_t)c->hold;
    g.ch.cplx = (uint8_t)c->cplx;
    g.ch.play = (uint8_t)c->play;
    g.ch.vvar = (uint8_t)c->vvar;
    g.ch.lvar = (uint8_t)c->lvar;
    g.ch.gvar = (uint8_t)c->gvar;
    for (int i = 0; i < 4; i++)
        g.ch.prob[i] = (uint8_t)c->p[i];
    g.ch.speed = (uint8_t)c->spd;
    g.ch.ent = (uint8_t)c->ent;
    g.ch.seed = (uint16_t)c->seed;
    TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
    tg_par[AUX_BRAIN][TP_E1] = (uint8_t)f;
    tg_par[AUX_BRAIN][TP_E2] = KEY;
    tg_par[AUX_BRAIN][TP_E3] = SCALE;
}
static unsigned pcs_of_word(uint32_t w)       /* a chord word's pitch classes (bit pc) */
{
    unsigned m = 0;
    for (int i = 0; i < 4; i++)
        if (w >> (8 * i) & 0xFFu)
            m |= 1u << ((w >> (8 * i) & 0xFFu) % 12u);
    return m;
}
/* the Chords' onsets: groups of track 3's notes at one tick; their pitch classes, the conductor's chord and quality */
typedef struct { int tk, n, vmask; unsigned pcs; uint32_t chord, q; } grp_t;
static grp_t gr[4000];
static int gr_n;
static void groups(int trk)
{
    gr_n = 0;
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == trk) {
            if (!gr_n || gr[gr_n - 1].tk != cn[i].tk) {
                if (gr_n == 4000)
                    break;
                gr[gr_n++] = (grp_t){cn[i].tk, 0, 0, 0, cn[i].chord, cn[i].q};
            }
            gr[gr_n - 1].n++;
            gr[gr_n - 1].vmask |= 1 << cn[i].v;
            gr[gr_n - 1].pcs |= 1u << (cn[i].note % 12);
        }
}
static int seed_moving(int blen, int s0)    /* a Bass seed whose progression (boom bap, 4 bars) changes chord every bar */
{
    for (int sd = s0; sd < s0 + 5000; sd++) {
        sg_chord_t c[4];
        int n = sg_progression(&STYLE[ST_HIPHOP], sg_phrase_family(&STYLE[ST_HIPHOP], 1, (uint16_t)sd, 90, 0, 0),
                               sg_phrase_seed((uint16_t)sd, (uint16_t)sd, 0, 0), KEY, SCALE, gen_bs_len((unsigned)blen), 50, c);
        int ok = n == gen_bs_len((unsigned)blen);
        for (int i = 0; i < n; i++)
            ok &= c[i].bars == 1;
        for (int i = 1; i < n && ok; i++)
            ok &= c[i].root_deg != c[i - 1].root_deg;
        ok &= n < 2 || c[n - 1].root_deg != c[0].root_deg;
        if (ok)
            return sd;
    }
    return -1;
}

static void t_chords_follow(void)
{
    cp_t c = CP0;
    int bad = 0, seen = 0, roots = 0;
    tg_cur = "chords_follow stub";
    ct_setup(100, &c, 0, 0, 0, 5);                   /* FOLLOW 5: track 5's steps (a note a bar) set the chord */
    for (int b = 0; b < 4; b++) {
        static const uint8_t R[4] = {45, 41, 43, 40};   /* A, F, G, E: the stub's roots */
        tg_P.pat[4][0].st[b * 16].note[0] = R[b];
        tg_P.pat[4][0].st[b * 16].vel = 100;
    }
    tg_P.pat[4][0].len = 64;
    ct_start();
    ct_bars(100, 8);
    groups(2);
    for (int i = 0; i < gr_n; i++) {
        if (gr[i].tk < BARQ / 4)
            continue;                                /* (the very first stab: the stub's first step sets its chord too) */
        seen++;
        bad += gr[i].q != 0 || gr[i].pcs != pcs_of_word(gr[i].chord);   /* (no quality: the conductor's chord as it is) */
        roots += (gr[i].pcs >> ((gr[i].chord & 0xFFu) % 12u) & 1u) != 0;
    }
    TG_CHECK(seen >= 20 && bad == 0 && roots == seen);

    tg_cur = "chords_follow bass";
    c.cplx = 10;                                     /* (its own colour: the plain triads of the Bass's 7th chords) */
    ct_setup(90, &c, 1, 2, seed_moving(2, 10), 2);
    ct_start();
    ct_bars(90, 8);
    groups(2);
    seen = bad = roots = 0;
    for (int i = 0; i < gr_n; i++) {
        uint32_t w;
        seen++;
        TG_CHECK(gr[i].q != 0);                      /* (the Bass's chord: a quality) */
        w = sg_chord_word_at((int)(gr[i].chord & 0xFFu), (int)gr[i].q - 1, KEY, SCALE, 10);
        bad += gr[i].pcs != pcs_of_word(w) || !(gr[i].pcs >> ((gr[i].chord & 0xFFu) % 12u) & 1u);
        roots += pcs_of_word(gr[i].chord) != pcs_of_word(w);   /* (the conductor's 7th chords: the Chords' own triads) */
    }
    TG_CHECK(seen >= 20 && bad == 0 && roots > 0);
    printf("ok chords_follow (%d chords: the conductor's, the root in each; %d coloured otherwise)\n", seen, roots);
}

static void t_change_sparse(void)
{
    cp_t c = CP0;
    int vch = 0, cch = 0, bad = 0;
    tg_cur = "change_sparse";
    c.play = 100;                                    /* (every change voiced another way: still only at a change) */
    ct_setup(90, &c, 1, 2, seed_moving(2, 200), 2);
    ct_start();
    ct_bars(90, 12);
    groups(2);
    for (int i = 1; i < gr_n; i++) {
        int conductor = gr[i].chord != gr[i - 1].chord;
        unsigned a = 0, b = 0;
        for (int j = 0; j < cn_n; j++)               /* (the voicings: the notes themselves, a set's hash) */
            if (cn[j].trk == 2) {
                if (cn[j].tk == gr[i].tk)
                    a ^= (unsigned)cn[j].note * 2654435761u;
                if (cn[j].tk == gr[i - 1].tk)
                    b ^= (unsigned)cn[j].note * 2654435761u;
            }
        vch += a != b;
        cch += conductor;
        bad += a != b && !conductor;
    }
    TG_CHECK(cch >= 6 && bad == 0 && vch == cch);
    printf("ok %s (%d conductor changes, %d voicing changes)\n", tg_cur, cch, vch);
}

static void t_change_busy(void)
{
    cp_t c = CP0;
    int changes = 0, bad = 0;
    tg_cur = "change_busy";
    c.chg = 100;
    c.hold = 0;
    ct_setup(90, &c, 1, 2, seed_moving(2, 400), 2);
    ct_start();
    ct_bars(90, 9);
    groups(2);
    for (int bar = 1; bar < 8; bar++) {              /* (a change at every bar line: the bar before's last beat) */
        int n = 0, at = -1;
        for (int i = 0; i < gr_n; i++)
            if (gr[i].tk >= bar * BARQ - 4 * GEN_TICKS && gr[i].tk < bar * BARQ) {
                n++;
                at = gr[i].tk;
            }
        changes++;
        bad += n != 1 || at != bar * BARQ - 4 * GEN_TICKS;
    }
    TG_CHECK(changes == 7 && bad == 0);
    printf("ok %s (%d changes, one transition chord on each one's last beat)\n", tg_cur, changes);
}

static void t_hold_density(void)
{
    cp_t c = CP0;
    int bad = 0, n = 0;
    unsigned mask = (unsigned)STYLE[ST_HIPHOP].stab[0][0] | (unsigned)STYLE[ST_HIPHOP].stab[0][1] << 8;
    tg_cur = "hold_density 0";
    TG_CHECK(mask == (1u << 2 | 1u << 6 | 1u << 10 | 1u << 14));
    c.hold = 0;
    ct_setup(90, &c, 1, 2, seed_moving(2, 600), 2);
    ct_start();
    ct_bars(90, 6);
    groups(2);
    for (int i = 0; i < gr_n; i++) {
        int st = gr[i].tk % BARQ / GEN_TICKS;
        n++;
        bad += gr[i].tk % GEN_TICKS != 0 || !(mask >> st & 1u);
    }
    TG_CHECK(n >= 20 && bad == 0);
    for (int i = 0; i < cn_n; i++)                   /* (short: each note ends within its step) */
        if (cn[i].trk == 2)
            for (int j = 0; j < cf_n; j++)
                if (cf[j].trk == 2 && (cf[j].tag & 3u) == (uint32_t)cn[i].v && cf[j].t >= cn[i].t) {
                    bad += cf[j].t - cn[i].t > ct_six(90);
                    break;
                }
    TG_CHECK(bad == 0);

    tg_cur = "hold_density 100";
    c.hold = 100;
    {
        int sd = -1;                                 /* (a progression of 2-bar chords: a span crosses a bar line) */
        for (int s = 1; s < 5000 && sd < 0; s++) {
            sg_chord_t pc[4];
            int k = sg_progression(&STYLE[ST_HIPHOP], sg_phrase_family(&STYLE[ST_HIPHOP], 1, (uint16_t)s, 90, 0, 0),
                                   sg_phrase_seed((uint16_t)s, (uint16_t)s, 0, 0), KEY, SCALE, 4, 50, pc);
            if (k == 2 && pc[0].bars == 2 && pc[1].bars == 2)
                sd = s;
        }
        TG_CHECK(sd > 0);
        ct_setup(90, &c, 1, 2, sd, 2);
    }
    ct_start();
    ct_bars(90, 9);
    groups(2);
    n = bad = 0;
    for (int i = 0; i < gr_n && gr[i].tk < 8 * BARQ; i++) {
        n++;
        bad += gr[i].tk % (2 * BARQ) != 0;           /* (one strike a span: on its first bar line) */
    }
    for (int j = 0; j < cf_n; j++)                   /* (held: its voices end at the next span's start, never inside) */
        if (cf[j].trk == 2) {
            uint32_t r = cf[j].t % (32u * ct_six(90));
            bad += r > ct_six(90) && r < 31u * ct_six(90);
        }
    TG_CHECK(n == 4 && bad == 0);
    printf("ok hold_density (0: the stab rhythm, short; 100: one tie a 2-bar chord)\n");
}

static void t_note_prob(void)
{
    cp_t c = CP0;
    int hits = 0, v2 = 0;
    tg_cur = "note_prob 0";
    c.hold = 0;
    c.p[1] = 0;
    ct_setup(120, &c, 1, 2, seed_moving(2, 800), 2);
    ct_start();
    ct_bars(120, 8);
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 2)
            hits++, v2 += cn[i].v == 1;
    TG_CHECK(hits > 40 && v2 == 0);
    tg_cur = "note_prob 50";
    c.p[1] = 50;
    ct_setup(120, &c, 1, 2, seed_moving(2, 800), 2);
    ct_start();
    ct_bars(120, 104);
    groups(2);
    hits = v2 = 0;
    for (int i = 0; i < gr_n && hits < 400; i++, hits++)
        v2 += gr[i].vmask >> 1 & 1;
    TG_CHECK(hits == 400 && v2 >= 160 && v2 <= 240);
    printf("ok note_prob (NOTE 2 at 0: never; at 50: %d of 400)\n", v2);
}

static void t_variation_bounds(void)
{
    cp_t c = CP0;
    int vlo = 999, vhi = 0, n = 0, bad = 0, lmin = 1 << 30, lmax = 0;
    uint32_t six = ct_six(90);
    tg_cur = "variation_bounds 50";
    c.vvar = c.lvar = c.gvar = 50;
    c.hold = 25;                                     /* (hip hop: stabs of 1 + 3 x 25 / 50 = 2 steps) */
    ct_setup(90, &c, 1, 2, seed_moving(2, 1000), 2);
    ct_start();
    ct_bars(90, 8);
    for (int i = 0; i < cn_n; i++) {
        uint32_t len = 0;
        if (cn[i].trk != 2)
            continue;
        n++;
        vlo = cn[i].vel < vlo ? cn[i].vel : vlo;
        vhi = cn[i].vel > vhi ? cn[i].vel : vhi;
        bad += cn[i].vel < 96 / 2 || cn[i].vel > 96 * 3 / 2;
        for (int j = 0; j < cf_n; j++)
            if (cf[j].trk == 2 && (cf[j].tag & 3u) == (uint32_t)cn[i].v && cf[j].t > cn[i].t) {
                len = cf[j].t - cn[i].t;
                break;
            }
        if (len) {                                   /* (2 steps x 1.5 at most, gate 100 %; at least 1 step x 5 %) */
            lmin = (int)len < lmin ? (int)len : lmin;
            lmax = (int)len > lmax ? (int)len : lmax;
            bad += len > 3u * six + 64u || len < six / 20u;
        }
    }
    TG_CHECK(n > 40 && bad == 0 && vhi > vlo + 10 && lmax > lmin + (int)six / 2);
    tg_cur = "variation_bounds 0";
    c.vvar = c.lvar = c.gvar = 0;
    ct_setup(90, &c, 1, 2, seed_moving(2, 1000), 2);
    ct_start();
    ct_bars(90, 8);
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 2)
            bad += cn[i].vel != 96;
    TG_CHECK(bad == 0);
    printf("ok variation_bounds (velocity %d..%d of 96; lengths %d..%d samples, a step %u)\n", vlo, vhi, lmin, lmax, six);
}

/* (the conductor keeps a chord whenever it can: brain_follow_par makes its own when it has none, every pass; so the empty
 * chord is put to the player's steps directly) */
static void t_chord_empty(void)
{
    cp_t c = CP0;
    int n = 0, offs = 0;
    tg_cur = "chord_empty";
    c.hold = 100;
    ct_setup(90, &c, 0, 0, 0, 0);
    ct_start();
    ct_bars(90, 2);
    for (int i = 0; i < cn_n; i++)
        n += cn[i].trk == 2;
    TG_CHECK(n > 0 && tg_S.gen[2].chd.held);         /* (the conductor's own chord: held) */
    cn_n = cf_n = 0;
    tg_nev = 0;
    for (int i = 0; i < 64; i++) {                   /* four bars of steps, no chord */
        tg_S.brain_chord = 0;
        tg_S.gt[2].s = ((tg_S.step_tick - 1u) & ~15u) + (uint32_t)i;
        tg_S.gt[2].k = 0;
        chd_call(&tg_S, 2, &ct_sink);
    }
    n = 0;
    for (int i = 0; i < cn_n; i++)
        n += cn[i].trk == 2;
    for (int i = 0; i < tg_nev; i++)
        offs += tg_ev[i].kind == E_OFF && tg_ev[i].trk == 2;
    TG_CHECK(n == 0 && offs > 0 && !tg_S.gen[2].chd.held);   /* (no note; the held ones ended) */
    printf("ok %s\n", tg_cur);
}

/* a machine scene of style sty (family pin fam): track 2 the Bass, track 3 the Chords (chords: record c3) or off, track 4 the
 * arp at speed spd; FOLLOW 2 */
static void ct_mach(int sty, int fam, int spd, int chords)
{
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.sc[0].used = 1;
    tg_P.mach.sc[0].style = (uint8_t)sty;
    tg_P.mach.sc[0].fam = (uint8_t)fam;
    tg_P.scene[0].used = 1;
    tg_P.scene[0].brain_key = KEY;
    tg_P.scene[0].brain_scale = SCALE;
    for (int t = 0; t < MACH_NTRK; t++) {
        tg_P.mach.sc[0].trk[t].pl = (uint8_t)(t == 1 ? PL_BASS : t == 3 ? PL_ARP : t == 2 && chords ? PL_CHORDS : PL_OFF);
        tg_P.mach.sc[0].trk[t].speed = MACH_SPEED_DEF;
        tg_P.mach.sc[0].trk[t].seed = (uint16_t)(seed_moving(2, 1200) + (t == 1 ? 0 : 1000));
    }
    tg_P.mach.sc[0].trk[0].seed = tg_P.mach.sc[0].trk[1].seed;
    tg_P.mach.sc[0].trk[3].speed = (uint8_t)spd;
    tg_par[3][TP_P1] = 0;                            /* (the arp's own rate: a quarter; the lead's grid is the style's) */
    tg_par[3][TP_P2] = 0;
    tg_par[3][TP_P3] = 1;
    tg_par[3][TP_AP1] = 1;
    tg_par[3][TP_OCT] = 2;
}
/* the arp's notes logged so far: count, the shortest gap between two (samples), the lowest and highest note */
static int arp_scan(int *gap, int *lo, int *hi)
{
    int n = 0;
    uint32_t last = 0;
    *gap = 1 << 30, *lo = 127, *hi = 0;
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 3) {
            if (n && (int)(cn[i].t - last) < *gap)
                *gap = (int)(cn[i].t - last);
            last = cn[i].t;
            *lo = cn[i].note < *lo ? cn[i].note : *lo;
            *hi = cn[i].note > *hi ? cn[i].note : *hi;
            n++;
        }
    return n;
}
/* review I4: the arp lead plays the conductor's chord in the style's lead cell (new wave: 1-3-5-8 on sixteenths, 20 % rests),
 * an octave above the Chords' register (track 3's Chords record's OCTAVE, played or not: Task 16c; its default 4, C4, here:
 * the lead from C5), the Chords' OCTAVE moving it; 2x halves its grid; Berlin's family (lead role none) leaves it silent; a key held plays the key */
static void t_arp_from_chord(void)
{
    cp_t c = CP0;
    int n, bad = 0, gap[2], lo, hi, slots = 0, cellbad = 0, key = 0, g16;
    tg_cur = "arp_from_chord";
    for (int run = 0; run < 2; run++) {
        ct_setup(120, &c, 0, 0, 0, 2);
        ct_mach(ST_NEWWAVE, 1, run ? 3 : 2, 0);
        ct_start();
        ct_bars(120, 4);
        n = arp_scan(&gap[run], &lo, &hi);
        for (int i = 0; i < cn_n; i++)
            if (cn[i].trk == 3) {
                int j = cn[i].tk / GEN_TICKS % 4, r = (int)(cn[i].chord & 0xFFu) % 12, pc = cn[i].note % 12;
                bad += !(pcs_of_word(cn[i].chord) >> pc & 1u);
                if (!run)                            /* (1-3-5-8: root, third, fifth, root) */
                    cellbad += j == 0 || j == 3 ? pc != r : j == 1 ? pc != (int)((cn[i].chord >> 8 & 0xFFu) % 12u)
                                                                    : pc != (r + 7) % 12;
            }
        if (!run) {
            slots = 64;
            TG_CHECK(n > slots / 2 && n < slots && cellbad == 0);   /* (rests: the style's 20 %) */
            TG_CHECK(lo >= 72 && hi <= 95);         /* (the chord's lowest in C5 .. B5, the octave above it) */
        }
        TG_CHECK(n > 20 && bad == 0);
    }
    TG_CHECK(abs(gap[0] - 2 * gap[1]) < gap[0] / 20 && abs(gap[0] - (int)ct_six(120)) < 64);   /* (a sixteenth; 2x half) */
    g16 = gap[0];

    tg_cur = "arp_from_chord chords_oct";            /* the Chords at OCTAVE 5: the lead an octave above, C6 */
    ct_setup(120, &c, 0, 0, 0, 2);
    {
        gen_t g;
        gen_defaults(&g, GK_CHORDS, 0);
        g.ch.oct = 5;
        TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
    }
    ct_mach(ST_NEWWAVE, 1, 2, 1);
    ct_start();
    ct_bars(120, 4);
    {
        int ctop = 0, gt = -1, under = 0, an = 0;    /* (and above the Chords' highest voice as it sounds: fix round 2) */
        for (int i = 0; i < cn_n; i++)
            if (cn[i].trk == 2) {
                if (cn[i].tk != gt)
                    ctop = 0, gt = cn[i].tk;
                ctop = cn[i].note > ctop ? cn[i].note : ctop;
            } else if (cn[i].trk == 3 && ctop)
                an++, under += cn[i].note <= ctop;
        TG_CHECK(arp_scan(&gap[0], &lo, &hi) > 20 && lo >= 78 && an > 20 && under == 0);   /* (C6 - 6 .. C6 + 5, or an
                                                       * octave up over the Chords) */
    }

    tg_cur = "arp_from_chord berlin";                /* techno, the family pinned to Berlin: lead role none, silent */
    ct_setup(128, &c, 0, 0, 0, 2);
    ct_mach(ST_TECHNO, 3, 2, 0);
    TG_CHECK(STYLE[ST_TECHNO].fam[2].lead == SLR_NONE);
    ct_start();
    ct_bars(128, 4);
    TG_CHECK(arp_scan(&gap[0], &lo, &hi) == 0);

    tg_cur = "arp_from_chord key";
    ct_setup(120, &c, 0, 0, 0, 2);
    ct_mach(ST_NEWWAVE, 1, 2, 0);
    ct_start();
    ct_bars(120, 2);
    seq_key(&tg_S, 3, 76, 1, 100);                   /* a key held: the key's notes */
    cn_n = 0;
    ct_bars(120, 1);
    for (int i = 0, j = 0; i < cn_n; i++)
        if (cn[i].trk == 3 && j++ >= 2)
            key++, bad += cn[i].note % 12 != 76 % 12;
    TG_CHECK(key > 4 && bad == 0);
    seq_key(&tg_S, 3, 76, 0, 0);                     /* let go: the chord's again */
    cn_n = 0;
    ct_bars(120, 2);
    n = 0;
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 3 && i > 2)
            n++, bad += !(pcs_of_word(cn[i].chord) >> (cn[i].note % 12) & 1u);
    TG_CHECK(n > 8 && bad == 0);
    printf("ok arp_from_chord (cell, rests, register, Chords' octave, 2x, Berlin silent, key over it; a sixteenth %d samples)\n",
           g16);
}

/* review minor 4: while the Chords sound a transition chord, the arp lead plays it */
static void t_arp_transition(void)
{
    cp_t c = CP0;
    int n = 0, bad = 0;
    tg_cur = "arp_transition";
    c.chg = 100;
    ct_setup(120, &c, 0, 0, 0, 2);
    {
        gen_t g;
        gen_defaults(&g, GK_CHORDS, 0);
        g.ch.chg = 100;
        TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
    }
    ct_mach(ST_NEWWAVE, 1, 2, 1);
    ct_start();
    ct_bars(120, 8);
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 3 && cn[i].tw)
            n++, bad += !(pcs_of_word(cn[i].tw) >> (cn[i].note % 12) & 1u);
    TG_CHECK(n >= 4 && bad == 0);
    printf("ok %s (%d lead notes on transition chords)\n", tg_cur, n);
}

static void t_arp_bake(void)
{
    cp_t c = CP0;
    int notes = 0, pat = 5, heard = 0;
    tg_cur = "arp_bake";
    ct_setup(120, &c, 0, 0, 0, 2);
    ct_mach(ST_NEWWAVE, 1, 2, 0);
    ct_start();
    ct_bars(120, 1);
    TG_CHECK(seq_bake_arm(&tg_S, 3, pat, 32));
    cn_n = 0;
    ct_bars(120, 4);
    TG_CHECK(tg_S.bk_st == BK_DONE && tg_P.mach.sc[0].trk[3].baked == pat + 1);
    for (int i = 0; i < 32; i++)
        notes += tg_P.pat[3][pat].st[i].note[0] != 0;
    TG_CHECK(notes >= 16 && notes < 32);             /* (a sixteenth cell with the style's rests) */
    (void)heard;
    printf("ok %s (%d of 32 steps)\n", tg_cur, notes);
}

/* review I1: Hold 100, track 3 muted inside a chord's span and heard again: the chord sounds again at the next step, not at the
 * next change; a muted strike is not held */
static void t_mute_hold(void)
{
    cp_t c = CP0;
    int back = -1, sd = -1;
    tg_cur = "mute_hold";
    c.hold = 100;
    for (int s = 1; s < 5000 && sd < 0; s++) {       /* (2-bar chords) */
        sg_chord_t pc[4];
        int k = sg_progression(&STYLE[ST_HIPHOP], sg_phrase_family(&STYLE[ST_HIPHOP], 1, (uint16_t)s, 90, 0, 0),
                               sg_phrase_seed((uint16_t)s, (uint16_t)s, 0, 0), KEY, SCALE, 4, 50, pc);
        if (k == 2 && pc[0].bars == 2)
            sd = s;
    }
    ct_setup(90, &c, 1, 2, sd, 2);
    ct_start();
    ct_until(2, 2 * GEN_TICKS);
    TG_CHECK(tg_S.gen[2].chd.held != 0);
    tg_S.mute = 1u << 2;                             /* muted from step 3 of bar 1 */
    ct_until(2, 4 * GEN_TICKS + 1);
    TG_CHECK(tg_S.gen[2].chd.held == 0 && tg_S.gen[2].chd.want != 0);   /* (released; meant to ring) */
    ct_until(2, BARQ + BARQ / 2);                    /* (through bar 2's line: its strike muted, not held) */
    cn_n = 0;
    tg_S.mute = 0;                                   /* heard again mid-bar 2 (the chord's span: bars 1-2) */
    ct_until(2, BARQ + BARQ / 2 + 2 * GEN_TICKS);
    for (int i = 0; i < cn_n && back < 0; i++)
        if (cn[i].trk == 2)
            back = cn[i].tk;
    TG_CHECK(back >= BARQ + BARQ / 2 && back <= BARQ + BARQ / 2 + GEN_TICKS && tg_S.gen[2].chd.held != 0);
    tg_cur = "mute_hold fill";                       /* a strike in a fill (no release there): not held; after it, back */
    {
        int n = 0;
        uint32_t s0 = ((tg_S.step_tick - 1u) & ~15u) + 16u;   /* (the next bar's line: a strike, the chord the same or not) */
        gen_chd_t *v = &tg_S.gen[2].chd;
        v->held = 0;
        tg_S.t[2].fill_on = 1;
        tg_S.gt[2].s = s0;
        tg_S.gt[2].k = 0;
        v->cc = 0;                                   /* (a change: the strike) */
        chd_call(&tg_S, 2, &ct_sink);
        TG_CHECK(v->held == 0 && v->want != 0);
        tg_S.t[2].fill_on = 0;
        cn_n = 0;
        tg_S.gt[2].s = s0 + 1u;
        chd_call(&tg_S, 2, &ct_sink);
        for (int i = 0; i < cn_n; i++)
            n += cn[i].trk == 2;
        TG_CHECK(n >= 3 && v->held == v->want);
    }
    printf("ok mute_hold (back at tick %d, the mute lifted at %d; after a fill at the next step)\n", back, BARQ + BARQ / 2);
}

/* review I2: a voice the block's note budget would refuse waits a tick, uncounted; it sounds then */
static void t_budget_retry(void)
{
    cp_t c = CP0;
    int n0 = 0, n1 = 0;
    uint16_t d0;
    gen_chd_t *v;
    tg_cur = "budget_retry";
    c.hold = 0;
    ct_setup(90, &c, 1, 2, seed_moving(2, 1600), 2);
    ct_start();
    ct_until(2, 2 * GEN_TICKS - 1);                  /* (just before bar 1's stab on step 3) */
    v = &tg_S.gen[2].chd;
    d0 = tg_S.gen_disp[2];
    cn_n = 0;
    tg_S.gen_n = GEN_NOTE_MAX;                       /* (the block's budget spent) */
    tg_S.gt[2].s = 2;
    tg_S.gt[2].k = 0;
    chd_call(&tg_S, 2, &ct_sink);
    for (int i = 0; i < cn_n; i++)
        n0 += cn[i].trk == 2;
    TG_CHECK(n0 == 0 && v->rp != 0 && tg_S.gen_disp[2] == d0);   /* (waiting, not counted) */
    tg_S.gen_n = 0;                                  /* the next tick, the next block */
    tg_S.gt[2].k = 1;
    TG_CHECK(chd_due(&tg_S, 2, 2u * GEN_TICKS + 1u));
    chd_call(&tg_S, 2, &ct_sink);
    for (int i = 0; i < cn_n; i++)
        n1 += cn[i].trk == 2;
    TG_CHECK(n1 >= 3 && v->rp == 0 && tg_S.gen_disp[2] == d0);
    printf("ok %s (%d voices a tick late)\n", tg_cur, n1);
}

/* review I3: the style's voicing: goth's fifths (root, fifth, octave), house's rootless 7ths, new wave's and Detroit's
 * parallel shapes (the voicing before moved by the root's step while the quality stays; another quality: its own tones,
 * fix round 2); every voiced tone, in every style and seed, a tone of the chord's word (none out of key) */
static int vs_out;                                   /* (tones outside their chord's word, every style and seed) */
static void t_voicing_styles(void)
{
    static const int STY[6] = {ST_GOTH, ST_HOUSE, ST_NEWWAVE, ST_TECHNO, ST_HIPHOP, ST_TRANCE};
    int moves = 0, same = 0, four_all = 0;
    for (int k = 0; k < 18; k++) {
        cp_t c = CP0;
        int seen = 0, bad = 0, four = 0, sty = STY[k % 6];
        uint8_t ps[4] = {0};
        int pm = 0;
        uint16_t psig = 0;
        tg_cur = "voicing_styles";
        c.cplx = 70;
        c.play = 100;
        ct_setup(110, &c, 1, 2, seed_moving(2, 1800 + 100 * k), 2);
        {
            gen_t g;
            gen_load(&tg_P, 2, GK_CHORDS, 0, &g);
            g.ch.style = (uint8_t)sty;
            TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
        }
        ct_start();
        ct_bars(110, 8);
        for (int i = 0; i < cn_n && seen < 2000; i++)
            if (cn[i].trk == 2 && (i == 0 || cn[i - 1].trk != 2 || cn[i - 1].tk != cn[i].tk)) {   /* (a group's first note) */
                uint8_t nt[4];
                int m = 0, r = (int)(cn[i].chord & 0xFFu) % 12;
                for (int j = i; j < cn_n && cn[j].tk == cn[i].tk && m < 4; j++)
                    if (cn[j].trk == 2)
                        nt[m++] = (uint8_t)cn[j].note;
                for (int a = 1; a < m; a++)          /* (ascending) */
                    for (int b = a; b > 0 && nt[b - 1] > nt[b]; b--) {
                        uint8_t x = nt[b];
                        nt[b] = nt[b - 1], nt[b - 1] = x;
                    }
                seen++;
                {
                    uint32_t cw = sg_chord_word_at((int)(cn[i].chord & 0xFFu), (int)cn[i].q - 1, KEY, SCALE, 70);
                    for (int b = 0; b < m; b++)
                        vs_out += !(pcs_of_word(cw) >> (nt[b] % 12) & 1u);
                }
                if (sty == ST_GOTH)
                    bad += m != 3 || nt[0] % 12 != r || nt[2] != nt[0] + 12 || (nt[1] - nt[0] != 7 && nt[1] - nt[0] != 6);
                else if (sty == ST_HOUSE) {
                    uint32_t w = sg_chord_word_at((int)(cn[i].chord & 0xFFu), (int)cn[i].q - 1, KEY, SCALE, 70);
                    int tones = 0, has = 0;
                    for (int b = 0; b < 4; b++)
                        tones += (w >> (8 * b) & 0xFFu) != 0;
                    for (int b = 0; b < m; b++)
                        has |= nt[b] % 12 == r;
                    four += tones >= 4;
                    bad += tones >= 4 ? has || m != tones - 1 : !has;
                } else if (sty == ST_NEWWAVE || sty == ST_TECHNO) {   /* (parallel: the quality kept, the shape kept) */
                    uint32_t cw = sg_chord_word_at((int)(cn[i].chord & 0xFFu), (int)cn[i].q - 1, KEY, SCALE, 70);
                    uint16_t sg = 0;
                    for (int b = 0; b < 4; b++)
                        if (cw >> (8 * b) & 0xFFu)
                            sg = (uint16_t)(sg | 1u << (((int)(cw >> (8 * b) & 0xFFu) - (int)(cw & 0xFFu) + 120) % 12));
                    if (pm && sg == psig && ps[0] != nt[0]) {
                        same++;
                        bad += m != pm;
                        for (int b = 1; b < m && b < pm; b++)
                            bad += nt[b] - nt[0] != ps[b] - ps[0];
                    }
                    moves += pm && ps[0] != nt[0];
                    psig = sg, pm = m;
                    for (int b = 0; b < m; b++)
                        ps[b] = nt[b];
                }
            }
        if (bad || seen < 8)
            printf("  style %d seed set %d: %d bad of %d\n", sty, k, bad, seen);
        TG_CHECK(seen >= 8 && bad == 0);
        four_all += four;
    }
    TG_CHECK(vs_out == 0 && same > 0 && four_all > 0);   /* (house's rootless: on the seeds with 7th chords) */
    printf("ok voicing_styles (6 styles x 3 seeds: %d tones outside their chord; goth fifths, house rootless, parallel "
           "shapes kept over %d same-quality moves of %d)\n", vs_out, same, moves);
}

/* review I5: a knob turned while a chord rings keeps it ringing (the velocity: no note off until the next change) */
static void t_hot_edit(void)
{
    cp_t c = CP0;
    int offs = 0, sd = -1;
    gen_t g;
    tg_cur = "hot_edit";
    c.hold = 100;
    for (int s = 1; s < 5000 && sd < 0; s++) {
        sg_chord_t pc[4];
        int k = sg_progression(&STYLE[ST_HIPHOP], sg_phrase_family(&STYLE[ST_HIPHOP], 1, (uint16_t)s, 90, 0, 0),
                               sg_phrase_seed((uint16_t)s, (uint16_t)s, 0, 0), KEY, SCALE, 4, 50, pc);
        if (k == 2 && pc[0].bars == 2)
            sd = s;
    }
    ct_setup(90, &c, 1, 2, sd, 2);
    ct_start();
    ct_until(2, 3 * GEN_TICKS);
    TG_CHECK(tg_S.gen[2].chd.held != 0);
    gen_load(&tg_P, 2, GK_CHORDS, 0, &g);
    g.ch.vel = 50;                                   /* a hot edit (a turn of VEL) mid-span */
    g.ch.oct = 5;                                    /* and of OCTAVE: voiced again at the next onset (the next bar line) */
    TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
    cf_n = 0;
    ct_until(2, BARQ - GEN_TICKS);
    for (int i = 0; i < cf_n; i++)
        offs += cf[i].trk == 2;
    TG_CHECK(offs == 0 && tg_S.gen[2].chd.held != 0 && tg_S.gen[2].chd.rv);
    printf("ok %s\n", tg_cur);
}

static double now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
static void t_chords_cpu(void)
{
    enum { N = 20000 };
    cp_t c = CP0;
    double t0, call = 0, bar, voice;
    gen_chd_t *v;
    tg_cur = "chords_cpu";
    c.chg = 100;
    c.play = 100;
    c.vvar = c.lvar = c.gvar = 50;
    c.ent = 100;
    ct_setup(90, &c, 1, 2, seed_moving(2, 1400), 2);
    ct_start();
    ct_bars(90, 1);
    tg_S.mute = 1u << 2;
    v = &tg_S.gen[2].chd;
    for (int i = 0; i < N; i++) {
        tg_S.gt[2].s = ((tg_S.step_tick - 1u) & ~15u) + (uint32_t)(i & 15);
        tg_S.gt[2].k = 0;
        t0 = now_ns();
        chd_call(&tg_S, 2, &ct_sink);
        call += now_ns() - t0;
        tg_nev = 0;
        cn_n = cf_n = 0;
    }
    t0 = now_ns();
    for (int i = 0; i < N; i++)
        chd_bar(&tg_S, 2, (uint32_t)(i & 7));
    bar = now_ns() - t0;
    t0 = now_ns();
    for (int i = 0; i < N; i++)
        chd_voice(v, 0x40393430u + (uint32_t)(i & 3), (uint32_t)i, 2, 2);   /* (hip hop: close) */
    voice = now_ns() - t0;
    printf("ok %s (host -O2: a step's call %.0f ns; a bar's plan %.0f ns; a change's voicing %.0f ns)\n", tg_cur, call / N,
           bar / N, voice / N);
}
/* ---- the melodic lead (Task 16b; spec S17): a machine scene's arp lead plays sg_lead_bar for MOTIF, RIFF and 303 ---- */
typedef struct { int sty, fam, bpm, role; const char *name; } lc_t;
static const lc_t LC[] = {
    {ST_HIPHOP, 1, 90, SLR_MOTIF, "hip hop boom bap"},
    {ST_HOUSE, 1, 124, SLR_MOTIF, "house chicago"},
    {ST_NEWWAVE, 2, 122, SLR_RIFF, "new wave rock"},
    {ST_GOTH, 2, 118, SLR_RIFF, "goth goth rock"},
    {ST_TECHNO, 1, 130, SLR_RIFF, "techno detroit"},
    {ST_TECHNO, 4, 125, SLR_303, "techno minimal"},
    {ST_TRANCE, 2, 138, SLR_303, "trance classic"},
};
#define NLC ((int)(sizeof LC / sizeof LC[0]))
/* a logged note's player step from the scene's line (sample 0: the start) */
static int ld_step(int bpm, uint32_t t) { return (int)(((int64_t)t * 256 + tg_six_q8(bpm) / 2) / tg_six_q8(bpm)); }
/* case c's scene (the Bass the FOLLOW source, the Chords on, the arp lead on track 4), its tracks' entropy ent (track 1's: sent),
 * played bars bars from its start */
static void ld_run(const lc_t *c, int ent, int sent, int bars)
{
    cp_t cc = CP0;
    ct_setup(c->bpm, &cc, 0, 0, 0, 2);
    ct_mach(c->sty, c->fam, 2, 1);
    tg_par[3][TP_ENGINE] = c->role == SLR_303 ? EG_ACID : EG_KNIT;   /* (the 303 slides on the Acid engine only) */
    for (int t = 0; t < MACH_NTRK; t++)
        tg_P.mach.sc[0].trk[t].entropy = (uint8_t)ent;
    tg_P.mach.sc[0].trk[0].entropy = (uint8_t)sent;
    ct_start();
    ct_bars(c->bpm, bars);
}
/* the lead's notes by step (note + 1, 0 none; vel; glide) over n steps */
static void ld_grid(const lc_t *c, int n, uint8_t *nt, uint8_t *vl, uint8_t *gl)
{
    memset(nt, 0, (size_t)n);
    if (vl)
        memset(vl, 0, (size_t)n);
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 3) {
            int st = ld_step(c->bpm, cn[i].t);
            if (st >= 0 && st < n) {
                nt[st] = (uint8_t)(cn[i].note + 1);
                if (vl)
                    vl[st] = (uint8_t)cn[i].vel;
                if (gl)
                    gl[st] = (uint8_t)(cn[i].g > 0);
            }
        }
}
/* every melodic role's lead, 16 bars at entropy 0 and 70: in the conductor's scale, steps 1 and 9 a tone of the bar's chord
 * in the Bass's progression (a bar's first note hears the bar's chord, not the one before), the role's density (MOTIF 2..4
 * a bar, RIFF 3..12, 303 9 and more), on the player's grid (a sixteenth), in the register (from the lowest tonic at or over
 * the line an octave over the Chords' OCTAVE), over the Chords' top voice as it sounds; the role is the family's; 303
 * slides (a glide) and accents; a played scene replays the same from its start */
static void t_lead_live(void)
{
    static uint8_t a[256], b[256], va[256], ga[256];
    static uint32_t heard[16];
    tg_cur = "lead_live";
    for (int k = 0; k < NLC; k++)
        for (int ent = 0; ent <= 70; ent += 70) {
            const lc_t *c = &LC[k];
            uint16_t m = scale_mask(SCALE);
            int notes = 0, out = 0, strong = 0, sbad = 0, under = 0, bars_bad = 0, glides = 0, acc = 0, ctop = 0, gt = -1, off = 0;
            int B = 12 * (4 + 2 + STYLE[c->sty].ld.oct) - (c->role == SLR_303 ? 24 : 0), reg = 0, clash = 0, lo = 127, hi = 0;
            unsigned gp = 0;                         /* (the register line: the Chords' OCTAVE 4, + 1, + the style's lead
                                                      * octave; the 303's two octaves under it. gp: the Chords' last strike) */
            int per[16] = {0};
            ld_run(c, ent, 0, 16);
            TG_CHECK(arp_lead_role(&tg_S) == c->role);
            for (int bar = 0, f; bar < 16; bar++) {  /* (the Bass's chord of each bar: its progression, every phrase's at
                                                      * entropy 0 on track 1) */
                const gen_bas_t *bv = &tg_S.gen[1].bas;
                int ci = bas_chord(bv, (uint32_t)bar, &f);
                heard[bar] = ci >= 0 ? bv->cw[ci] : 0;
            }
            for (int i = 0; i < cn_n; i++)
                if (cn[i].trk == 2) {
                    if (cn[i].tk != gt)
                        ctop = 0, gp = 0, gt = cn[i].tk;
                    ctop = cn[i].note > ctop ? cn[i].note : ctop;
                    gp |= 1u << cn[i].note % 12;
                } else if (cn[i].trk == 3) {
                    int st = ld_step(c->bpm, cn[i].t), pc = cn[i].note % 12;
                    long dt = (long)cn[i].t - (long)((int64_t)st * tg_six_q8(c->bpm) / 256);
                    unsigned snd = pcs_of_word(cn[i].chord) | (gt / BARQ == st / 16 ? gp : 0u);   /* (what sounds: the chord
                                                      * and the Chords' strike in this bar) */
                    notes++;
                    out += !in_scale(cn[i].note, KEY, m) && !(snd >> pc & 1u);
                    clash += (snd >> (pc + 1) % 12 & 1u) || (snd >> (pc + 11) % 12 & 1u);
                    off += dt < -16 || dt > 16;
                    under += ctop && cn[i].note <= ctop;
                    reg += cn[i].note < B - 4 || cn[i].note > B + 14 + 4 + (c->role == SLR_303) * 12;
                    lo = cn[i].note < lo ? cn[i].note : lo;
                    hi = cn[i].note > hi ? cn[i].note : hi;
                    if (st % 8 == 0) {
                        uint32_t w = st < 256 && heard[st / 16] ? heard[st / 16] : cn[i].chord;
                        strong++;
                        sbad += !(pcs_of_word(w) >> (cn[i].note % 12) & 1u);
                    }
                    if (st / 16 < 16)
                        per[st / 16]++;
                    glides += cn[i].g > 0;
                    acc += cn[i].vel >= 110;
                }
            for (int bar = 0; bar < 16; bar++)
                bars_bad += c->role == SLR_MOTIF ? per[bar] < 2 || per[bar] > 4 + (ent > 0) * 3
                          : c->role == SLR_RIFF ? per[bar] < 3 || per[bar] > 12 + (ent > 0) * 4 : per[bar] < 9;
            TG_CHECK(notes > 16 && out == 0 && sbad == 0 && reg == 0 && clash == 0 && off == 0);
            TG_CHECK(bars_bad == 0);
            if (c->role == SLR_303)
                TG_CHECK(glides > 8 && acc > 16);
            else
                TG_CHECK(glides == 0);
            ld_grid(c, 256, a, va, ga);
            ld_run(c, ent, 0, 16);                   /* (again from the start: the same) */
            ld_grid(c, 256, b, 0, 0);
            TG_CHECK(!memcmp(a, b, 256));
            printf("ok %s %s entropy %d (%d notes, %d.%d a bar, MIDI %d..%d; %d on steps 1 and 9, all chord tones; no semitone "
                   "against the chord; %d glides, %d accents; %d at or under the Chords' top voice)\n", tg_cur, c->name, ent, notes,
                   notes / 16, notes * 10 / 16 % 10, lo, hi, strong, glides, acc, under);
        }
}
/* entropy 0: the phrase (the Groove record's fill: 8 bars) repeats exactly, the motif repeats within it (a RIFF bar to bar but
 * the phrase's last, a MOTIF's 2 bars over the same chord); entropy 70 varies it phrase to phrase */
static void t_lead_phrase(void)
{
    static uint8_t a[512];
    tg_cur = "lead_phrase";
    for (int k = 0; k < NLC; k++) {
        const lc_t *c = &LC[k];
        int diff70 = 0, rep = 0, riffbad = 0;
        ld_run(c, 0, 0, 32);
        ld_grid(c, 512, a, 0, 0);
        TG_CHECK(!memcmp(a, a + 128, 128) && !memcmp(a, a + 256, 256));   /* (phrase to phrase: the same) */
        if (c->role == SLR_RIFF)                     /* (the riff: its rhythm bar to bar) */
            for (int bar = 1; bar < 7; bar++)
                for (int st = 0; st < 16; st++)
                    riffbad += !a[st] != !a[16 * bar + st];
        TG_CHECK(riffbad == 0);
        for (int bar = 0; bar + 2 < 8 && c->role == SLR_MOTIF; bar++)   /* (a motif's onsets every motif cycle) */
            for (int st = 0; st < 16; st++)
                rep += !a[16 * bar + st] != !a[16 * (bar + 2) + st];
        TG_CHECK(rep == 0);
        ld_run(c, 70, 0, 32);
        ld_grid(c, 512, a, 0, 0);
        diff70 = memcmp(a, a + 128, 128) != 0 || memcmp(a + 128, a + 256, 128) != 0;
        TG_CHECK(diff70);
        printf("ok %s %s (entropy 0: the phrase repeats; 70: it varies)\n", tg_cur, c->name);
    }
}
/* S16 sections (track 1's entropy 100): a phrase in another section plays a new motif (its rhythm another than home's), one in
 * the same section the same */
static void t_lead_section(void)
{
    static uint8_t a[64 * 16];
    tg_cur = "lead_section";
    for (int k = 0; k < NLC; k++) {
        const lc_t *c = &LC[k];
        int home = -1, other = 0, same_ok = 0, new_ok = 0, nh = 0;
        uint16_t ss;
        ld_run(c, 0, 100, 64);
        ld_grid(c, 64 * 16, a, 0, 0);
        ss = tg_P.mach.sc[0].trk[0].seed;
        for (int ph = 0; ph < 8; ph++) {
            int sc = sg_section(ss, 100, (uint32_t)ph), d = 0;
            if (ph == 0) {
                home = 0;
                continue;
            }
            for (int st = 0; st < 128; st++)
                d += !a[ph * 128 + st] != !a[home * 128 + st];
            if (sc == 0)
                nh++, same_ok += d == 0;
            else
                other++, new_ok += d > 0;
        }
        TG_CHECK(other > 0 && new_ok == other && same_ok == nh);
        printf("ok %s %s (%d phrases in another section, each a new motif; %d at home, the same)\n", tg_cur, c->name, other, nh);
    }
}
/* a key held over the lead (the arp plays the key), let go mid-bar: the melody goes on in its place from the scene's line, as
 * if it had never stopped */
static void t_lead_resume(void)
{
    static uint8_t a[128], b[128];
    tg_cur = "lead_resume";
    for (int k = 0; k < NLC; k++) {
        const lc_t *c = &LC[k];
        int bad = 0, n = 0;
        ld_run(c, 0, 0, 8);
        ld_grid(c, 128, a, 0, 0);
        ld_run(c, 0, 0, 2);
        ct_blocks(ct_six(c->bpm) * 5u + 77u);        /* (bar 3, a little into step 6) */
        seq_key(&tg_S, 3, 76, 1, 100);
        ct_blocks(ct_six(c->bpm) * 13u);
        seq_key(&tg_S, 3, 76, 0, 0);
        ct_blocks(ct_six(c->bpm) * 78u);
        ld_grid(c, 128, b, 0, 0);
        for (int st = 64; st < 128; st++)
            bad += a[st] != b[st], n += a[st] != 0;
        TG_CHECK(n > 0 && bad == 0);
        printf("ok %s %s (%d notes after the key, in place)\n", tg_cur, c->name, n);
    }
}
/* the conductor's chord changing inside a bar (a stub source: track 5's steps, FOLLOW 5, a chord every half bar): the bar is
 * built again on the change, so its step 9 is a tone of the new chord */
static void t_lead_midbar(void)
{
    static const uint8_t R[8] = {45, 41, 43, 40, 45, 38, 41, 43};
    static const int K[4] = {2, 3, 5, 6};            /* (new wave rock, goth rock, techno minimal, trance classic) */
    cp_t cc = CP0;
    int all8 = 0;
    tg_cur = "lead_midbar";
    for (int k = 0; k < 4; k++) {
        const lc_t *c = &LC[K[k]];
        int n8 = 0, bad = 0;
        ct_setup(c->bpm, &cc, 0, 0, 0, 5);
        ct_mach(c->sty, c->fam, 2, 1);
        for (int b = 0; b < 8; b++) {
            tg_P.pat[4][0].st[b * 8].note[0] = R[b];
            tg_P.pat[4][0].st[b * 8].vel = 100;
        }
        tg_P.pat[4][0].len = 64;
        ct_start();
        ct_bars(c->bpm, 8);
        for (int i = 0; i < cn_n; i++)
            if (cn[i].trk == 3 && ld_step(c->bpm, cn[i].t) % 16 == 8)
                n8++, bad += !(pcs_of_word(cn[i].chord) >> (cn[i].note % 12) & 1u);
        TG_CHECK(bad == 0);
        all8 += n8;
        printf("ok %s %s (%d notes on step 9, each a tone of the half bar's chord)\n", tg_cur, c->name, n8);
    }
    TG_CHECK(all8 >= 8);
}
/* S16's family excursions switch the lead between a melody and the arp (goth: coldwave's 8th arp, the other families' 8th
 * riff): track 1 the Groove at entropy 100, the family not pinned. At each switch the new lead phases to its grid (the arp to
 * a beat line, the melody to a step line): every note stays on an eighth */
static uint8_t ls_role[64 * 16];
static void ls_hook(void)
{
    uint32_t st = tg_S.step_tick ? tg_S.step_tick - 1u : 0u;
    if (st < 64u * 16u)
        ls_role[st] = (uint8_t)arp_lead_role(&tg_S);
}
static void t_lead_switch(void)
{
    const lc_t c = {ST_GOTH, 0, 118, SLR_RIFF, "goth (auto)"};
    int odd = 0, arp = 0, mel = 0, sw = 0, best = -1;
    tg_cur = "lead_switch";
    for (int s = 0; s < NSTYLE; s++)                 /* (the arp's lines are the melody's step lines: no triplet lead grid) */
        TG_CHECK(STYLE[s].ld.grid != SLG_TRIPLET);
    for (int sd = 0; sd < 40 && best < 0; sd++) {   /* (a seed whose sections reach coldwave and leave it) */
        cp_t cc = CP0;
        int n = 0;
        ct_setup(c.bpm, &cc, 0, 0, 0, 2);
        ct_mach(c.sty, 0, 2, 1);
        tg_P.mach.sc[0].trk[0].pl = PL_GROOVE;
        tg_par[0][TP_ENGINE] = EG_DRUMLINE;          /* (the Groove: a kit track) */
        tg_P.mach.sc[0].trk[0].seed = (uint16_t)(4000 + sd * 37);
        tg_P.mach.sc[0].trk[0].entropy = 100;
        for (int ph = 0; ph < 8; ph++)
            n += sg_phrase_family(&STYLE[ST_GOTH], 0, tg_P.mach.sc[0].trk[0].seed, c.bpm, 100, (uint32_t)ph) == 0;
        if (n > 0 && n < 8)
            best = sd;
    }
    TG_CHECK(best >= 0);
    memset(ls_role, 0, sizeof ls_role);
    ct_hook = ls_hook;
    ct_start();
    ct_bars(c.bpm, 64);
    ct_hook = 0;
    for (int i = 1; i < 64 * 16; i++)
        sw += ls_role[i] && ls_role[i - 1] && (ls_role[i] == SLR_ARP) != (ls_role[i - 1] == SLR_ARP);
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 3) {
            int st = ld_step(c.bpm, cn[i].t);
            odd += st & 1;
            if (st < 64 * 16)
                arp += ls_role[st] == SLR_ARP, mel += ls_role[st] == SLR_RIFF;
        }
    TG_CHECK(sw >= 2 && arp > 8 && mel > 8 && odd == 0);
    printf("ok %s (%d switches between the riff and the arp; %d arp notes, %d riff notes, all on eighths)\n", tg_cur, sw, arp, mel);
}
/* Task 16c carry-along (b), the Task 16b re-review: the style-driven lead's register is track 3's Chords record's OCTAVE, not
 * the Chords' runtime (not compiled in the scene's first bar; a voicing not struck yet at a bar line whose stab comes later):
 * the first bar sounds in the register of the bars after it. Every melodic role (LC) and the arp families (trance uplifting,
 * new wave synth-pop, goth coldwave), entropy 0, the Chords at OCTAVE 4 and 5, 10 bars: bar 1's lowest and highest lead note
 * inside bars 2-8's; a melodic bar 1 note for note the next phrase's bar 1 (bar 9: the same chord, the same draws); an arp's
 * every note, bar 1's too, from the line B (an octave over the Chords' OCTAVE) to an octave over its window (B .. B + 23: the
 * chord's lowest tone in B .. B + 11, the cell's octave over it), none at or under the Chords' highest voice as it sounds */
static void t_lead_bar1(void)
{
    static const lc_t AR[] = {{ST_TRANCE, 1, 138, SLR_ARP, "trance uplifting"},
                              {ST_NEWWAVE, 1, 122, SLR_ARP, "new wave synth-pop"}, {ST_GOTH, 1, 118, SLR_ARP, "goth coldwave"}};
    static uint8_t a[256];
    tg_cur = "lead_bar1";
    for (int k = 0; k < NLC + 3; k++)
        for (int oct = 4; oct <= 5; oct++) {
            const lc_t *c = k < NLC ? &LC[k] : &AR[k - NLC];
            int B = 12 * (oct + 2 + STYLE[c->sty].ld.oct), lo1 = 127, hi1 = 0, lo = 127, hi = 0, n1 = 0, same = 1;
            int out = 0, under = 0, ctop = 0, gt = -1;
            cp_t cc = CP0;
            gen_t g;
            ct_setup(c->bpm, &cc, 0, 0, 0, 2);
            gen_load(&tg_P, 2, GK_CHORDS, 0, &g);
            g.ch.oct = (uint8_t)oct;
            TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
            ct_mach(c->sty, c->fam, 2, 1);
            tg_par[3][TP_ENGINE] = c->role == SLR_303 ? EG_ACID : EG_KNIT;
            for (int t = 0; t < MACH_NTRK; t++)
                tg_P.mach.sc[0].trk[t].entropy = 0;
            ct_start();
            ct_bars(c->bpm, 10);
            TG_CHECK(arp_lead_role(&tg_S) == c->role);
            for (int i = 0; i < cn_n; i++)
                if (cn[i].trk == 2) {                /* (the Chords' highest voice as it sounds: their last strike) */
                    if (cn[i].tk != gt)
                        ctop = 0, gt = cn[i].tk;
                    ctop = cn[i].note > ctop ? cn[i].note : ctop;
                } else if (cn[i].trk == 3) {
                    int st = ld_step(c->bpm, cn[i].t);
                    if (st < 16)
                        n1++, lo1 = cn[i].note < lo1 ? cn[i].note : lo1, hi1 = cn[i].note > hi1 ? cn[i].note : hi1;
                    else if (st < 128)
                        lo = cn[i].note < lo ? cn[i].note : lo, hi = cn[i].note > hi ? cn[i].note : hi;
                    out += c->role == SLR_ARP && (cn[i].note < B || cn[i].note > B + 23);
                    under += c->role == SLR_ARP && ctop && cn[i].note <= ctop;
                }
            ld_grid(c, 256, a, 0, 0);
            for (int st = 0; st < 16 && c->role != SLR_ARP; st++)   /* (an arp's rests and cell run on its own count) */
                same &= a[st] == a[128 + st];
            if (!(n1 > 0 && lo1 >= lo && hi1 <= hi && same && out == 0 && under == 0))
                printf("  %s OCTAVE %d: bar 1 MIDI %d..%d (%d notes), bars 2-8 %d..%d; bar 1 %s bar 9; %d out of %d..%d, %d at "
                       "or under the Chords' top\n", c->name, oct, lo1, hi1, n1, lo, hi, same ? "=" : "!=", out, B, B + 23, under);
            TG_CHECK(n1 > 0 && lo1 >= lo && hi1 <= hi && same && out == 0 && under == 0);
        }
    printf("ok %s (6 melodic cases and 3 arp families, the Chords at OCTAVE 4 and 5: bar 1 in the register of bars 2-8; a "
           "melody's bar 1 = bar 9; the arp from the line up, over the Chords)\n", tg_cur);
}
/* Task 16c fix 1 (review F1, M4, M5): the arp lead over the Chords, from its first bar. The arp families (trance uplifting,
 * new wave synth-pop, goth coldwave) in all 12 keys, two seeds, the Chords' COMPLEX 1 and 100, the scene's entropy 0 and
 * 100 (Chords and lead), 4 bars:
 *   (i)  no arp note at or under the Chords' highest note while both sound (at each arp onset, the Chords' notes on then;
 *        at each Chords onset, the arp note on then);
 *   (ii) bars 1 and 2 by one rule: the arp's root (the lowest note of the chord's pitch class) is the lowest of that class
 *        at or over the register line B, an octave over it while at or under the bar's Chords top (bar 1 the same as bar
 *        2: not an octave low before the first strike);
 *   (iii) the Chords on track 2 (the Bass on track 1): the line from that track's record (OCTAVE 5), not track 3's.
 * t_lead_reg_top (M5): the Chords at OCTAVE 6 and the lead's own OCTAVE knob at 0 (the line's top, C9): every arp note in
 * 0..127, and each bar's notes more than one pitch (folded an octave down inside the range, not clamped to one note).
 * Task 16c fix 2: reg_case's mode REG_REENTRY plays the scene 2 bars, another machine scene 2 bars (a song chain), the
 * scene again (its Chords' caches reset, chd_scene): (i) over all of it, (ii) on the re-entered scene's first 2 bars, and
 * those bars' arp notes equal to its fresh start's on the steps both play (t_lead_reentry); REG_OCT_TURN holds the chords (HOLD 100) and turns the
 * Chords' OCTAVE down mid-chord (the old voicing rings to the next onset: review m1): (i) (t_lead_oct_turn) */
typedef struct { int on, off, note, trk; } ev_t;
enum { REG_PLAIN, REG_REENTRY, REG_OCT_TURN };
static int reg_aoct = 2;              /* (the lead track's own OCTAVE knob: 2 neutral) */
static uint32_t reg_t0;               /* (REG_REENTRY: the sample the scene came back at; its first bars' arp, as at its start) */
static int reg_was1;
static int reg_s2off = 333, reg_s2bars = 2;   /* (REG_REENTRY: scene 2's seeds over scene 1's, the bars it plays) */
static void reg_hook(void)
{
    if (tg_S.scene == 1)
        reg_was1 = 1;
    else if (reg_was1 && !reg_t0)
        reg_t0 = tg_now;
}
static int reg_case(const lc_t *c, int key, int seed, int cplx, int ent, int chords_trk, int oct, int *n_i, int *n_ii,
                    int mode)
{
    static uint8_t ref[64], got[64];
    cp_t cc = CP0;
    gen_t g;
    int bad = 0, B, ctop[16] = {0}, root[16], rpc[16], ch = chords_trk, bass = chords_trk == 2 ? 1 : 0;
    uint32_t t0 = 0;
    if (mode == REG_OCT_TURN)
        cc.hold = 100;
    ct_setup(c->bpm, &cc, 0, 0, 0, bass + 1);
    tg_par[2][TP_PLAYER] = PL_OFF;
    for (int t = 0; t < 3; t++)
        tg_par[t][TP_OCT] = 2;
    gen_defaults(&g, GK_CHORDS, 0);
    g.ch.style = (uint8_t)c->sty;
    g.ch.cplx = (uint8_t)cplx;
    g.ch.oct = (uint8_t)oct;
    TG_CHECK(gen_store(&tg_P, ch, &g) == 0);
    if (ch != 2) {                                   /* (track 3's record another OCTAVE: the line must not read it) */
        gen_defaults(&g, GK_CHORDS, 0);
        g.ch.oct = 3;
        TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
    }
    gen_defaults(&g, GK_BASS, 0);
    g.bs.style = (uint8_t)c->sty;
    TG_CHECK(gen_store(&tg_P, bass, &g) == 0);
    tg_par[AUX_BRAIN][TP_E2] = (uint8_t)key;
    ct_mach(c->sty, c->fam, 2, 1);
    tg_P.scene[0].brain_key = (uint8_t)key;
    for (int t = 0; t < 3; t++)
        tg_P.mach.sc[0].trk[t].pl = (uint8_t)(t == bass ? PL_BASS : t == ch ? PL_CHORDS : PL_OFF);
    tg_P.mach.sc[0].trk[bass].seed = (uint16_t)seed;
    tg_P.mach.sc[0].trk[0].seed = (uint16_t)seed;
    for (int t = 1; t < MACH_NTRK; t++)
        tg_P.mach.sc[0].trk[t].entropy = (uint8_t)ent;
    tg_P.mach.sc[0].trk[0].entropy = 0;              /* (no sections: the family's arp all along) */
    tg_par[3][TP_ENGINE] = EG_KNIT;
    tg_par[3][TP_OCT] = (uint8_t)reg_aoct;
    if (mode == REG_REENTRY) {                       /* (scene 2: scene 1's settings, other seeds) */
        tg_P.mach.sc[1] = tg_P.mach.sc[0];
        for (int t = 0; t < MACH_NTRK; t++)
            tg_P.mach.sc[1].trk[t].seed = (uint16_t)(tg_P.mach.sc[0].trk[t].seed + reg_s2off);
        tg_P.scene[1] = tg_P.scene[0];
    }
    ct_start();
    if (mode == REG_REENTRY) {
        reg_t0 = 0;
        reg_was1 = 0;
        ct_hook = reg_hook;
        ct_bars(c->bpm, 2);
        seq_cue_scene(&tg_S, 1, 0);
        ct_bars(c->bpm, reg_s2bars);
        seq_cue_scene(&tg_S, 0, 0);
        ct_bars(c->bpm, 4);
        ct_hook = 0;
        t0 = reg_t0;
        TG_CHECK(t0 > 0 && tg_S.scene == 0);
    } else if (mode == REG_OCT_TURN) {
        ct_bars(c->bpm, 1);
        ct_blocks(ct_six(c->bpm) * 6u);              /* (into bar 2, its chord ringing) */
        gen_load(&tg_P, ch, GK_CHORDS, 0, &g);
        g.ch.oct = (uint8_t)(oct - 1);               /* (voiced again at the next onset: the old voicing rings till then) */
        TG_CHECK(gen_store(&tg_P, ch, &g) == 0);
        ct_bars(c->bpm, 3);
    } else
        ct_bars(c->bpm, 4);
    TG_CHECK(arp_lead_role(&tg_S) == SLR_ARP);
    B = 12 * (oct + 2 + STYLE[c->sty].ld.oct) + 12 * (2 - reg_aoct);
    for (int b = 0; b < 16; b++)
        root[b] = 999, rpc[b] = -1;
    {                                                /* (i): every note's on and off sample (its off: the first logged off of
                                                      * its track and voice tag after its on; an arp note's next note too) */
        static ev_t ev[8000];
        int ne = 0;
        for (int i = 0; i < cn_n && ne < 8000; i++) {
            if (cn[i].trk != ch && cn[i].trk != 3)
                continue;
            ev[ne] = (ev_t){(int)cn[i].t, 1 << 30, cn[i].note, cn[i].trk};
            for (int j = 0; j < cf_n; j++)
                if (cf[j].trk == cn[i].trk && (int)(cf[j].tag & 3u) == cn[i].v && (int)cf[j].t >= (int)cn[i].t &&
                    cf[j].sq > cn[i].sq) {
                    ev[ne].off = (int)cf[j].t;
                    break;
                }
            if (cn[i].trk == 3 && ev[ne].off > (int)cn[i].t + 1)   /* (the arp's own next note ends it too) */
                for (int k = i + 1; k < cn_n; k++)
                    if (cn[k].trk == 3) {
                        ev[ne].off = ev[ne].off < (int)cn[k].t ? ev[ne].off : (int)cn[k].t;
                        break;
                    }
            ne++;
        }
        for (int a = 0; a < ne; a++)
            for (int b = 0; b < ne; b++)
                if (ev[a].trk == 3 && ev[b].trk == ch && ev[a].note <= ev[b].note &&
                    ((ev[b].on <= ev[a].on && ev[a].on < ev[b].off) || (ev[a].on <= ev[b].on && ev[b].on < ev[a].off))) {
                    if (*n_i < 4)
                        printf("  (i) %s key %d seed %d cplx %d ent %d: arp %d at %d, the Chords' %d (%d..%d)\n", c->name, key,
                               seed, cplx, ent, ev[a].note, ev[a].on, ev[b].note, ev[b].on, ev[b].off);
                    ++*n_i;
                    bad++;
                    b = ne;
                }
    }
    if (mode == REG_OCT_TURN)
        return bad;                                  /* (its line moved with the turn: (i) alone) */
    memset(ref, 0, sizeof ref);
    memset(got, 0, sizeof got);
    for (int i = 0; i < cn_n; i++) {                 /* (ii): bars 1 and 2 (of the re-entered scene: from t0) */
        int b, st = (int)((((int64_t)cn[i].t - (int64_t)t0) * 256 + tg_six_q8(c->bpm) / 2) / tg_six_q8(c->bpm)), st0 = ld_step(c->bpm, cn[i].t);
        if (mode == REG_REENTRY && cn[i].trk == 3) {   /* (its first 2 bars by step, as the fresh start's) */
            if (st0 >= 0 && st0 < 32)
                ref[st0] = (uint8_t)(cn[i].note + 1);
            if (cn[i].t >= t0 && st >= 0 && st < 32)
                got[st] = (uint8_t)(cn[i].note + 1);
        }
        if (cn[i].t < t0)
            continue;
        b = st / 16;
        if (b < 0 || b > 1)
            continue;
        if (cn[i].trk == ch)
            ctop[b] = cn[i].note > ctop[b] ? cn[i].note : ctop[b];
        else if (cn[i].trk == 3 && (int)(cn[i].chord & 0xFFu) % 12 == cn[i].note % 12) {
            rpc[b] = (int)(cn[i].chord & 0xFFu) % 12;
            root[b] = cn[i].note < root[b] ? cn[i].note : root[b];
        }
    }
    for (int b = 0; b < 2; b++) {
        int want, k = 0;
        if (rpc[b] < 0 || !ctop[b])
            continue;
        want = B + ((rpc[b] - B) % 12 + 12) % 12;
        while (want <= ctop[b] && k++ < 2)
            want += 12;
        if (root[b] != want) {
            if (*n_ii < 4)
                printf("  (ii) %s key %d seed %d cplx %d ent %d bar %d%s: the arp's root %d, the rule's %d (line %d, the "
                       "Chords' top %d)\n", c->name, key, seed, cplx, ent, b + 1, mode == REG_REENTRY ? " (re-entered)" : "",
                       root[b], want, B, ctop[b]);
            ++*n_ii;
            bad++;
        }
    }
    if (mode == REG_REENTRY) {                       /* (where both play: the arp's rests and cell run on its own count, not
                                                      * the scene's line: t_lead_bar1) */
        int st = 0, both = 0;
        while (st < 32 && (!ref[st] || !got[st] || ref[st] == got[st]))
            both += ref[st] && got[st], st++;
        if (st == 32 && both > 4)
            return bad;
        if (*n_ii < 4)
            printf("  (re-entry) %s key %d seed %d cplx %d: step %d plays %d, the fresh start %d (%d steps both play)\n",
                   c->name, key, seed, cplx, st + 1, st < 32 ? got[st] - 1 : -1, st < 32 ? ref[st] - 1 : -1, both);
        ++*n_ii;
        bad++;
    }
    return bad;
}
static void t_lead_reg_keys(void)
{
    static const lc_t AR[] = {{ST_TRANCE, 1, 138, SLR_ARP, "trance uplifting"},
                              {ST_NEWWAVE, 1, 122, SLR_ARP, "new wave synth-pop"}, {ST_GOTH, 1, 118, SLR_ARP, "goth coldwave"}};
    int n_i = 0, n_ii = 0, runs = 0, tk = 0;
    tg_cur = "lead_reg_keys";
    for (int a = 0; a < 3; a++)
        for (int key = 0; key < 12; key++)
            for (int sd = 0; sd < 2; sd++)
                for (int cx = 0; cx < 2; cx++)
                    for (int e = 0; e < 2; e++, runs++)
                        reg_case(&AR[a], key, seed_moving(2, 1200 + 300 * sd), cx ? 100 : 1, e ? 100 : 0, 2, 4, &n_i, &n_ii, REG_PLAIN);
    tg_cur = "lead_reg_keys chords_track";           /* (iii) */
    for (int key = 0; key < 12; key += 5)
        tk += reg_case(&AR[0], key, seed_moving(2, 1200), 50, 0, 1, 5, &n_i, &n_ii, REG_PLAIN);
    printf("  %d runs: %d arp notes at or under the Chords' top, %d bars off the register rule\n", runs + 3, n_i, n_ii);
    TG_CHECK(n_i == 0 && n_ii == 0 && tk == 0);
    printf("ok lead_reg_keys (3 arp families x 12 keys x 2 seeds x COMPLEX 1, 100 x entropy 0, 100: never at or under the "
           "Chords; bars 1 and 2 by the register rule; the Chords on track 2: its record's line)\n");
}
static void t_lead_reentry(void)
{
    static const lc_t AR[] = {{ST_TRANCE, 1, 138, SLR_ARP, "trance uplifting"},
                              {ST_NEWWAVE, 1, 122, SLR_ARP, "new wave synth-pop"}, {ST_GOTH, 1, 118, SLR_ARP, "goth coldwave"}};
    static const int CX[3] = {1, 50, 100};
    int n_i = 0, n_ii = 0, runs = 0;
    tg_cur = "lead_reentry";
    for (int a = 0; a < 3; a++)
        for (int key = 0; key < 12; key++)
            for (int cx = 0; cx < 3; cx++)
                for (int sd = 0; sd < 3; sd++)
                    for (int v = 0; v < 2; v++, runs++) {   /* (v 1: scene 2 the same seeds, 5 bars: it ends on the chord
                                                      * scene 1 starts with, voiced its own way: not the fresh one) */
                        reg_s2off = v ? 0 : 333;
                        reg_s2bars = v ? 5 : 2;
                        reg_case(&AR[a], key, seed_moving(2, 1200 + 300 * sd), CX[cx], 0, 2, 4, &n_i, &n_ii, REG_REENTRY);
                    }
    reg_s2off = 333;
    reg_s2bars = 2;
    printf("  %d runs: %d arp notes at or under the Chords' top, %d re-entered bars off the rule or the fresh start\n", runs,
           n_i, n_ii);
    TG_CHECK(n_i == 0 && n_ii == 0);
    printf("ok lead_reentry (3 arp families x 12 keys x COMPLEX 1, 50, 100 x 3 seeds x 2 chains: another scene 2 bars, the "
           "same seeds 5 bars ending on the chord it re-enters on: its first bars over the Chords, by the register rule, as at "
           "its start)\n");
}
static void t_lead_oct_turn(void)
{
    static const lc_t AR[] = {{ST_TRANCE, 1, 138, SLR_ARP, "trance uplifting"},
                              {ST_NEWWAVE, 1, 122, SLR_ARP, "new wave synth-pop"}, {ST_GOTH, 1, 118, SLR_ARP, "goth coldwave"}};
    int n_i = 0, n_ii = 0, runs = 0;
    tg_cur = "lead_oct_turn";
    for (int a = 0; a < 3; a++)
        for (int key = 0; key < 12; key += 2)
            for (int cx = 0; cx < 2; cx++, runs++)
                reg_case(&AR[a], key, seed_moving(2, 1200), cx ? 100 : 1, 0, 2, 5, &n_i, &n_ii, REG_OCT_TURN);
    printf("  %d runs: %d arp notes at or under the Chords' top\n", runs, n_i);
    TG_CHECK(n_i == 0);
    printf("ok lead_oct_turn (the Chords' OCTAVE turned down while held chords ring: the arp stays over what sounds)\n");
}
static void t_lead_reg_top(void)
{
    static const lc_t AR[] = {{ST_TRANCE, 1, 138, SLR_ARP, "trance uplifting"},
                              {ST_NEWWAVE, 1, 122, SLR_ARP, "new wave synth-pop"}};
    int one = 0, out = 0, n_i = 4, n_ii = 4;        /* (4: the register rule's lines not printed: the range folds it) */
    tg_cur = "lead_reg_top";
    reg_aoct = 0;
    for (int a = 0; a < 2; a++)
        for (int key = 0; key < 12; key += 4) {
            int lo[16], hi[16];
            reg_case(&AR[a], key, seed_moving(2, 1200), 100, 0, 2, 6, &n_i, &n_ii, REG_PLAIN);
            for (int b = 0; b < 16; b++)
                lo[b] = 999, hi[b] = -1;
            for (int i = 0; i < cn_n; i++)
                if (cn[i].trk == 3) {
                    int b = ld_step(AR[a].bpm, cn[i].t) / 16;
                    out += cn[i].note < 0 || cn[i].note > 127;
                    if (b >= 0 && b < 4)
                        lo[b] = cn[i].note < lo[b] ? cn[i].note : lo[b], hi[b] = cn[i].note > hi[b] ? cn[i].note : hi[b];
                }
            for (int b = 0; b < 4; b++)
                if (hi[b] >= 0 && hi[b] == lo[b]) {
                    if (one < 4)
                        printf("  %s key %d bar %d: one pitch, %d\n", AR[a].name, key, b + 1, lo[b]);
                    one++;
                }
        }
    reg_aoct = 2;
    TG_CHECK(one == 0 && out == 0);
    printf("ok lead_reg_top (the Chords at OCTAVE 6, the lead's knob at 0: the arp's bars keep their shape inside 0..127)\n");
}
/* a 303 line's slides glide on the Acid engine only: on another (knit) every note is struck as any note */
static void t_lead_glide(void)
{
    const lc_t *c = &LC[5];
    int notes = 0, glides = 0;
    tg_cur = "lead_glide";
    ld_run(c, 0, 0, 8);
    tg_par[3][TP_ENGINE] = EG_KNIT;
    ct_start();
    ct_bars(c->bpm, 8);
    for (int i = 0; i < cn_n; i++)
        if (cn[i].trk == 3)
            notes++, glides += cn[i].g > 0;
    TG_CHECK(notes > 60 && glides == 0);
    printf("ok %s (knit: %d notes, no glide)\n", tg_cur, notes);
}
/* a scene bake of the melodic lead records the notes it plays live (pitch and velocity, step by step) */
static void t_lead_bake(void)
{
    static uint8_t a[128], va[128];
    tg_cur = "lead_bake";
    for (int k = 0; k < NLC; k++)
        for (int ent = 0; ent <= 70; ent += 70) {
            const lc_t *c = &LC[k];
            int pat = 5, bad = 0, n = 0;
            ld_run(c, ent, 0, 4);
            ld_grid(c, 128, a, va, 0);
            ld_run(c, ent, 0, 1);
            TG_CHECK(seq_bake_arm(&tg_S, 3, pat, 32));
            ct_bars(c->bpm, 4);
            TG_CHECK(tg_S.bk_st == BK_DONE && tg_P.mach.sc[0].trk[3].baked == pat + 1);
            for (int i = 0; i < 32; i++) {
                const step_t *sp = &tg_P.pat[3][pat].st[i];
                n += sp->note[0] != 0;
                bad += sp->note[0] != (a[32 + i] ? a[32 + i] - 1 : 0) || (sp->note[0] && sp->vel != va[32 + i]);
            }
            TG_CHECK(n > 0 && bad == 0);
            printf("ok %s %s entropy %d (%d of 32 steps, as live)\n", tg_cur, c->name, ent, n);
        }
}

/* (measured, printed) the melodic lead's work, host -O2: a bar's build (mel_build: sg_lead_bar and the words), the bar line's
 * whole step (mel_fire, building the bar), a step's look-up (mel_fire, the bar built) */
static void t_lead_cpu(void)
{
    enum { N = 20000 };
    double t0, build = 0, line = 0, step = 0;
    gen_mel_t *v = &tg_S.gen[3].mel;
    tg_cur = "lead_cpu";
    for (int k = 0; k < NLC; k += 5) {
        const lc_t *c = &LC[k];
        ld_run(c, 30, 0, 2);
        t0 = now_ns();
        for (int i = 0; i < N; i++)
            mel_build(&tg_S, 3, (uint32_t)(i & 7), 0, 24, tg_S.brain_chord, c->role);
        build += (now_ns() - t0) / N;
        for (int i = 0; i < N; i++) {
            v->bar = 0;                              /* (the bar line: built again) */
            t0 = now_ns();
            mel_fire(&tg_S, 3, c->role, 0, &ct_sink);
            line += now_ns() - t0;
            t0 = now_ns();
            mel_fire(&tg_S, 3, c->role, 0, &ct_sink);
            step += now_ns() - t0;
            tg_nev = 0;
            cn_n = cf_n = 0;
        }
    }
    printf("ok %s (host -O2, hip hop and minimal: a bar's build %.0f ns; the bar line's step %.0f ns; a step %.0f ns)\n", tg_cur,
           build / 2, line / N / 2, step / N / 2);
}
/* Task 16c fix 2 (review m2), measured and printed: an arp note's register (arp_lead_notes) on the three paths of
 * arp_chd_top: the voicing struck (the usual step), planned from the Chords' state (a chord not struck yet: a copy and
 * chd_voice), planned from their record (not compiled: chd_par, gen_load's gen_t, chd_voice), host -O2 ns a call; and what
 * the planned paths put on the stack */
static void t_lead_reg_cpu(void)
{
    enum { N = 20000 };
    static const lc_t AR = {ST_TRANCE, 1, 138, SLR_ARP, "trance uplifting"};
    uint8_t out[8];
    double t0, ns[3];
    int n_i = 0, n_ii = 0;
    gen_rt_t *g = &tg_S.gen[2];
    tg_cur = "lead_reg_cpu";
    reg_case(&AR, 0, seed_moving(2, 1200), 100, 0, 2, 4, &n_i, &n_ii, REG_PLAIN);
    for (int path = 0; path < 3; path++) {
        uint32_t cc = g->chd.cc;
        uint8_t ready = g->ready;
        if (path == 1)
            g->chd.cc = 0;                           /* (the chord not struck yet) */
        if (path == 2)
            g->ready = 0;                            /* (not compiled: from the record) */
        t0 = now_ns();
        for (int i = 0; i < N; i++)
            TG_CHECK(arp_lead_notes(&tg_S, 3, out) > 0);
        ns[path] = (now_ns() - t0) / N;
        g->chd.cc = cc;
        g->ready = ready;
    }
    printf("ok %s (host -O2, an arp note's register: struck %.0f ns; planned from the state %.0f ns; from the record %.0f ns; "
           "the planned paths' stack: gen_chd_t %u B, chd_par's gen_t %u B)\n", tg_cur, ns[0], ns[1], ns[2],
           (unsigned)sizeof(gen_chd_t), (unsigned)sizeof(gen_t));
}
#if MOD_FUGUE
/* fugue Task 5a (F0's drift list, binding; the fugue's ruling "Track 1's speed byte is BUSY"): a fugue scene whose voice 4 is
 * the arp lead (the Bass on voice 2 the FOLLOW source, the Chords on 3) plays the same lead, note for note over 16 bars,
 * whatever the soprano's BUSY in track 1's speed byte (mel_build and the Chords' fspd read a fugue track 1's as 1x: mach.h
 * mach_t1_speed); a Groove on track 1 at 2x moves it (the guard is the fugue's alone) */
static void t_lead_fugue_busy(void)
{
    static uint8_t a[3][256];
    const lc_t *c = &LC[0];
    int n = 0;
    tg_cur = "lead_fugue_busy";
    for (int i = 0; i < 3; i++) {
        cp_t cc = CP0;
        ct_setup(c->bpm, &cc, 0, 0, 0, 2);
        ct_mach(c->sty, c->fam, 2, 1);
        tg_P.mach.sc[0].trk[0].pl = (uint8_t)(i < 2 ? PL_FUGUE : PL_GROOVE);
        tg_P.mach.sc[0].trk[0].speed = (uint8_t)(i == 0 ? 1 : 3);   /* BUSY low, high; the Groove's 2x */
        for (int t = 0; t < MACH_NTRK; t++)          /* (track 1's entropy 100: the phrases vary, so their clock shows) */
            tg_P.mach.sc[0].trk[t].entropy = (uint8_t)(t ? 70 : 100);
        ct_start();
        ct_bars(c->bpm, 16);
        ld_grid(c, 256, a[i], 0, 0);
    }
    for (int k = 0; k < 256; k++)
        n += a[0][k] != 0;
    TG_CHECK(n > 16 && !memcmp(a[0], a[1], 256));
    TG_CHECK(memcmp(a[1], a[2], 256) != 0);
    printf("ok %s (%d notes)\n", tg_cur, n);
}
#endif
int main(void)
{
#ifdef CT_FUGUE                       /* (the fugue's pass, gen_chords_test.sh: the fugue module, song and fugue live) */
    t_lead_fugue_busy();
    printf("gen_chords: the fugue's tests ok\n");
    return 0;
#endif
#ifdef CH_RED
    GEN_ENG[PL_CHORDS - PL_STARS] = (gen_eng_t){gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0};
#endif
#ifdef LEAD_REG_ONLY                  /* (the register tests alone: a mutation's red, Task 16c fix 1 M4) */
    t_lead_bar1();
    t_lead_reg_keys();
    t_lead_reentry();
    t_lead_oct_turn();
    t_lead_reg_top();
    printf("gen_chords: the register tests ok\n");
    return 0;
#endif
    t_chords_follow();
    t_change_sparse();
    t_change_busy();
    t_hold_density();
    t_note_prob();
    t_variation_bounds();
    t_chord_empty();
    t_arp_from_chord();
    t_arp_transition();
    t_arp_bake();
    t_mute_hold();
    t_budget_retry();
    t_voicing_styles();
    t_hot_edit();
    t_lead_live();
    t_lead_phrase();
    t_lead_section();
    t_lead_bake();
    t_lead_resume();
    t_lead_midbar();
    t_lead_switch();
    t_lead_bar1();
    t_lead_reg_keys();
    t_lead_reentry();
    t_lead_oct_turn();
    t_lead_reg_top();
    t_lead_glide();
    t_lead_cpu();
    t_lead_reg_cpu();
    t_chords_cpu();
    printf("gen_chords: all ok\n");
    return 0;
}
#endif
