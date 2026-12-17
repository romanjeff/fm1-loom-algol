/* SPDX-License-Identifier: GPL-3.0-only */
/* Song machine Task 11 (spec S7, section 3 "Harmony"): the Bass player (seq.c bas_*), a synth's, plays the scene's bass live
 * from the song core (song.h sg_progression, sg_bass_bar) and, as the FOLLOW source, sets the conductor's chords itself (its
 * harmony hook: brain_set_prog at the first tick of each chord's span). The expected chords are drawn here from the song core
 * with the player's inputs (the phrase's family and seed, the record's length and anchoring), so the checks are against the
 * spec's rule, not the player's own state. A note is logged with the generator tick being served (song position).
 *   t_bass_prog_drives    Bass on track 2 as the FOLLOW source; track 3 steps with TP_BRAIN harmony: at each bar's first step
 *                         the conductor holds that bar's chord (the progression's), track 3's note is a tone of it, and the
 *                         chords move (two or more over 8 bars)
 *   t_bass_follow_states  muted: the chords still move; FOLLOW moved to track 5 mid-bar: from the next tick the hook no
 *                         longer runs and the chord stays defined (the one set last) though the bass's next chord differs;
 *                         Bass on track 6 in a compose scene with FOLLOW 6: the same as on track 2; no FOLLOW: the pre-pass
 *                         never runs (harm_src, harm_next 0) and the conductor keeps its own chord
 *   t_bass_scene_restart  two machine scenes: a scene change lands on the scene's first chord at its first bar, scene 1
 *                         played again starts its progression again (not where it left off), its bars the same notes
 *   t_bass_entropy_loops  a 2-bar progression: entropy 0, loop 1 = loop 2 (every note, tick, velocity); entropy 60
 *                         (anchoring 100): the loops differ (choices, passing notes), the downbeats are the same roots
 *   t_bass_speed          1/2x, 1x, 2x (new wave: straight): every note on the player's step (48, 24, 12 ticks), the chords
 *                         change on the player's bar lines (a bar 2, 1, 1/2 sixteenth-bars)
 *   t_bass_swing          boom bap pinned (MPC 60 %): odd steps' notes 5 ticks late (sg_swing_tick), even ones on the step;
 *                         and sound at their ticks' times: the track's GROOVE amount (99) changes nothing
 *   t_bass_key_change     a 1-bar progression (one chord): the key moved mid-bar, the conductor holds the bass's chord in
 *                         the new key a sixteenth later (the hook sets it again whenever the one in force is not its own);
 *                         FOLLOW moved to track 5 (a step's chord) and back mid-bar: the Bass's chord within a sixteenth
 *   t_bass_prog_once      the progression is drawn once a change (sg_progression counted: once a phrase, plus the start's),
 *                         though the hook is called on every song position
 *   t_bass_register       (review C1) every key, TP_OCT 0 and 2: the written roots sound E1..D#2 at OCTAVE 0, an octave up
 *                         at 1; nothing sounds under E1
 *   t_bass_sections_entropy (review I2) Groove 100 / Bass 0 and the reverse: the same family and section every phrase
 *                         (track 1's entropy)
 *   t_bass_phrase_clock   (review I3) a Bass at 1/2x and 2x changes phrase at track 1's 8th bar line
 *   t_bass_baked_chords   (Task 14, ruling Task 11 I5) every style, family, speed 1/2x..2x, three seeds: the Bass baked (its
 *                         notes written a step each, as the recorder does) and played as the FOLLOW source of its machine
 *                         scene gives the conductor's chord roots the live Bass gave, at every sixteenth of 8 bars (GB3, HB1)
 *   t_gen_sig_scope       (Task 14, ruling Task 11 M3) track 1's seed, speed and entropy recompile only a Bass, Groove or
 *                         Chords on tracks 2-4, never a Stars or Nebula
 *   t_mach_steps_silent   (Task 14, Task 3 concern 2) an unbaked machine scene's tracks 1-4 play no steps (player live, off,
 *                         the arp lead); track 5 and a baked track play theirs; a compose scene as always
 *   t_bass_cpu            (measured, printed) the hook's call inside a bar, a bar's build, a progression's draw: host ns */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "seq.h"
#ifdef BS_RED
#define GEN_ENG_QUAL                  /* (the RED run: the BASS row as Task 3 left it, the stubs) */
#endif
#define sg_progression bt_progression /* (counted: t_bass_prog_once) */
#include "seq.c"
#undef sg_progression
#include "gen_harness.h"

#if !(MOD_SONG && SONG_LIVE)
int main(void)
{
    printf("gen_bass: skipped (the song machine is not live in this build)\n");
    return 0;
}
#else
int sg_progression(const style_t *st, int fam, uint16_t seed, int key, int scale, int len_bars, int anchoring,
                   sg_chord_t out[4]);
static int bt_nprog;
int bt_progression(const style_t *st, int fam, uint16_t seed, int key, int scale, int len_bars, int anchoring,
                   sg_chord_t out[4])
{
    bt_nprog++;
    return sg_progression(st, fam, seed, key, scale, len_bars, anchoring, out);
}

#define BARQ (16 * GEN_TICKS)         /* a sixteenth-bar of song ticks: 384 */
#define KEY 9                         /* A minor: the tests' key */
static int bt_key = KEY;               /* (want_word's: t_bass_key_change moves it) */
#define SCALE BS_MINOR

/* the note log: track, note, velocity, the song tick (a generator's: the tick being served; a step's: its sixteenth's tick 0),
 * and the conductor's chord at the note */
typedef struct { int trk, note, vel, tk; uint32_t chord, t; } bn_t;
static bn_t bn[20000];
static int bn_n;
static void bt_on(void *x, int trk, int note, int vel, int glide, uint32_t tag)
{
    uint32_t tk = tg_S.host_gen_n ? tg_S.host_gen_n - 1u : (tg_S.step_tick - 1u) * GEN_TICKS;
    tg_on(x, trk, note, vel, glide, tag);
    if (bn_n < 20000)
        bn[bn_n++] = (bn_t){trk, note, vel, (int)tk, tg_S.brain_chord, tg_now};
}
static seq_sink_t bt_sink;
static uint32_t bt_blk = 256u;
static void bt_blocks(uint32_t n)
{
    while (n) {
        uint32_t b = n < bt_blk ? n : bt_blk, k;
        seq_advance(&tg_S, 0, &bt_sink);
        n -= b;
        while (b) {
            k = seq_until_event(&tg_S, b);
            tg_now += k;
            tg_adv++;
            seq_advance(&tg_S, k, &bt_sink);
            b -= k;
        }
    }
}
static uint32_t bt_six(int bpm) { return (uint32_t)(tg_six_q8(bpm) / 256); }
static void bt_bars(int bpm, int bars) { bt_blocks(bt_six(bpm) * 16u * (uint32_t)bars); }
static uint32_t bt_pos(int t) { return tg_S.gt[t].s * GEN_TICKS + tg_S.gt[t].k; }
static void bt_until(int t, uint32_t pos) { while (bt_pos(t) < pos) bt_blocks(32); }
static void bt_start(void)
{
    bt_sink = tg_sink;
    bt_sink.note_on = bt_on;
    bn_n = 0;
    seq_start(&tg_S, 1);
    seq_advance(&tg_S, 0, &bt_sink);
}

typedef struct { int sty, pin, len, spd, ent, seed, dens, anch; } bp_t;
static const bp_t BP0 = {ST_HIPHOP, 1, 2, 2, 0, 1234, 50, 50};   /* boom bap pinned, 4 bars, 1x */
/* track t a synth with the Bass (record p); the key A minor; FOLLOW f (0 none); track 3 (index 2) steps with harmony, a note
 * (60) on every bar's first step */
static void bt_setup(int bpm, int t, const bp_t *p, int f)
{
    gen_t g;
    tg_reset();
    tg_S.bpm = (float)bpm;
    tg_par[t][TP_PLAYER] = PL_BASS;
    gen_defaults(&g, GK_BASS, 0);
    g.bs.style = (uint8_t)p->sty;
    g.bs.fam = (uint8_t)p->pin;
    g.bs.len = (uint8_t)p->len;
    g.bs.speed = (uint8_t)p->spd;
    g.bs.ent = (uint8_t)p->ent;
    g.bs.seed = (uint16_t)p->seed;
    g.bs.dens = (uint8_t)p->dens;
    g.bs.anch = (uint8_t)p->anch;
    TG_CHECK(gen_store(&tg_P, t, &g) == 0);
    tg_par[AUX_BRAIN][TP_E1] = (uint8_t)f;
    tg_par[AUX_BRAIN][TP_E2] = KEY;
    tg_par[AUX_BRAIN][TP_E3] = SCALE;
    tg_par[2][TP_BRAIN] = BM_HARMONY;
    tg_P.pat[2][0].st[0].note[0] = 60;
    tg_P.pat[2][0].st[0].vel = 100;
}
/* the spec's chord of the player's bar `bar` (compose scene: the record's seed is the scene's too; fq2 its speed), its word */
static uint32_t want_word(const bp_t *p, int bpm, int fill, uint32_t bar, uint16_t seed, uint16_t sseed, int fq2)
{
    const style_t *st = &STYLE[p->sty];
    int len = gen_bs_len((unsigned)p->len), plen = sg_phrase_len(len, fill), n, b, at = 0;
    uint32_t ph = bar / (uint32_t)plen;
    sg_chord_t c[4];
    int fam = sg_phrase_family(st, p->pin, sseed, bpm * fq2 / 4, p->ent, ph);
    n = sg_progression(st, fam, sg_phrase_seed(seed, sseed, p->ent, ph), bt_key, SCALE, len, p->anch, c);
    b = (int)(bar % (uint32_t)len);
    for (int i = 0; i < n; i++) {
        if (b < at + c[i].bars)
            return sg_chord_word(&c[i], bt_key, SCALE, BAS_CPLX);
        at += c[i].bars;
    }
    return 0;
}
static int in_word(int note, uint32_t w)
{
    for (int i = 0; i < 4; i++)
        if ((w >> (8 * i) & 0xFFu) && (int)((w >> (8 * i) & 0xFFu) % 12u) == note % 12)
            return 1;
    return 0;
}
/* the first seed (from s0) whose progression (the record p, its first phrase) has a change at every bar: 4 chords */
static int seed_moving(bp_t *p, int s0)
{
    for (int sd = s0; sd < s0 + 5000; sd++) {
        uint32_t w[4];
        int ok = 1;
        for (int b = 0; b < 4; b++)
            w[b] = want_word(p, 90, 8, (uint32_t)b, (uint16_t)sd, (uint16_t)sd, 4);
        for (int b = 1; b < 4; b++)
            ok &= w[b] != w[b - 1] && w[b] != 0;
        if (ok) {
            p->seed = sd;
            return sd;
        }
    }
    return -1;
}

/* the checks of prog_drives on the log so far: track 3's notes (one each bar) in their bar's chord, the chord the spec's */
static int check_drives(const bp_t *p, int bpm, int bars, int *moves)
{
    int seen = 0, bad = 0;
    uint32_t last = 0;
    *moves = 0;
    for (int i = 0; i < bn_n; i++)
        if (bn[i].trk == 2 && bn[i].tk < bars * BARQ) {
            uint32_t bar = (uint32_t)(bn[i].tk / BARQ), w = want_word(p, bpm, 8, bar, (uint16_t)p->seed, (uint16_t)p->seed, 4);
            bad += bn[i].chord != w || !in_word(bn[i].note, w) || bn[i].tk % BARQ != 0;
            *moves += seen && w != last;
            last = w;
            seen++;
        }
    return seen == bars && !bad;
}

static void t_bass_prog_drives(void)
{
    bp_t p = BP0;
    int mv;
    tg_cur = "bass_prog_drives";
    TG_CHECK(seed_moving(&p, 100) > 0);
    bt_setup(90, 1, &p, 2);
    bt_start();
    bt_bars(90, 9);
    TG_CHECK(check_drives(&p, 90, 8, &mv));
    TG_CHECK(mv >= 2);
    TG_CHECK(tg_count(E_ON, 1) > 8);                  /* (the bass plays) */
    for (int i = 0; i < bn_n; i++)                    /* the bass's own notes: never through the conductor (the source) */
        TG_CHECK(bn[i].trk != 1 || seq_brain_note(&tg_S, 1, bn[i].note) == bn[i].note);
    printf("ok %s (seed %d: %d changes in 8 bars)\n", tg_cur, p.seed, mv);
}

static void t_bass_follow_states(void)
{
    bp_t p = BP0;
    int mv;
    uint32_t w, c0;
    tg_cur = "bass_follow_states muted";
    TG_CHECK(seed_moving(&p, 300) > 0);
    bt_setup(90, 1, &p, 2);
    tg_P.scene[0].used = 1;
    tg_P.scene[0].mute = 1u << 1;                     /* (track 2 muted in the scene: the start reads it) */
    tg_S.mute = 1u << 1;
    bt_start();
    bt_bars(90, 5);
    TG_CHECK(tg_count(E_ON, 1) == 0 && tg_count(E_GHOST, 1) > 4);   /* (muted: ghosts) */
    TG_CHECK(check_drives(&p, 90, 4, &mv) && mv >= 2);

    tg_cur = "bass_follow_states moved";
    p = BP0;
    TG_CHECK(seed_moving(&p, 300) > 0);
    bt_setup(90, 1, &p, 2);
    bt_start();
    bt_until(1, BARQ + 7 * GEN_TICKS + 5);            /* (bar 2, mid-bar) */
    w = tg_S.brain_chord;
    TG_CHECK(w == want_word(&p, 90, 8, 1, (uint16_t)p.seed, (uint16_t)p.seed, 4));
    tg_par[AUX_BRAIN][TP_E1] = 5;                      /* FOLLOW: track 5 (nothing plays there) */
    bt_blocks(64);
    c0 = tg_S.harm_next;
    bt_bars(90, 3);
    TG_CHECK(tg_S.harm_next == c0);                   /* the pre-pass stopped (no position run since) */
    TG_CHECK(tg_S.brain_chord == w && w != 0);        /* the chord stays the one set last */
    TG_CHECK(want_word(&p, 90, 8, 2, (uint16_t)p.seed, (uint16_t)p.seed, 4) != w);   /* (the bass's next chord was another) */

    tg_cur = "bass_follow_states track6";
    p = BP0;
    TG_CHECK(seed_moving(&p, 300) > 0);
    bt_setup(90, 5, &p, 6);
    bt_start();
    bt_bars(90, 9);
    TG_CHECK(check_drives(&p, 90, 8, &mv) && mv >= 2);
    TG_CHECK(tg_count(E_ON, 5) > 8);

    tg_cur = "bass_follow_states none";
    bt_setup(90, 1, &p, 0);
    bt_start();
    c0 = tg_S.brain_chord;
    bt_bars(90, 6);
    TG_CHECK(tg_S.harm_src == 0 && tg_S.harm_next == 0 && tg_S.brain_chord == c0 && c0 != 0);
    TG_CHECK(tg_count(E_ON, 1) > 8);
    printf("ok bass_follow_states\n");
}

/* machine scene sc: track 1 off, track 2 the Bass (style, pin 1), the seeds seed + t; tracks 3, 4 off */
static void bt_mach(int sc, int sty, int ent, int seed)
{
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.sc[sc].used = 1;
    tg_P.mach.sc[sc].style = (uint8_t)sty;
    tg_P.mach.sc[sc].fam = 1;
    tg_P.scene[sc].used = 1;
    tg_P.scene[sc].brain_key = KEY;                   /* (a scene's key and scale: page 1 writes all 11) */
    tg_P.scene[sc].brain_scale = SCALE;
    for (int t = 0; t < MACH_NTRK; t++) {
        tg_P.mach.sc[sc].trk[t].pl = (uint8_t)(t == 1 ? PL_BASS : PL_OFF);
        tg_P.mach.sc[sc].trk[t].entropy = (uint8_t)ent;
        tg_P.mach.sc[sc].trk[t].speed = MACH_SPEED_DEF;
        tg_P.mach.sc[sc].trk[t].seed = (uint16_t)(seed + t);
    }
}
static void t_bass_scene_restart(void)
{
    static bn_t a[400];
    bp_t p = BP0;
    int na = 0, nb = 0, from = -1;
    uint32_t w0[2], w2;
    tg_cur = "bass_scene_restart";
    bt_setup(90, 1, &p, 2);
    tg_par[2][TP_BRAIN] = 0;
    for (int sc = 0; sc < 2; sc++) {                   /* (seeds whose first two chords differ, scene by scene) */
        bp_t q = BP0;
        int sd = seed_moving(&q, 700 + 977 * sc);
        TG_CHECK(sd > 0);
        bt_mach(sc, ST_HIPHOP, 0, sd - 1);            /* (track 2's seed = sd; track 1's sd - 1 the scene's) */
        q.seed = sd;
        w0[sc] = want_word(&q, 90, 8, 0, (uint16_t)sd, (uint16_t)(sd - 1), 4);
    }
    {
        bp_t q = BP0;
        w2 = want_word(&q, 90, 8, 2, tg_P.mach.sc[0].trk[1].seed, tg_P.mach.sc[0].trk[0].seed, 4);
    }
    TG_CHECK(w0[0] != w2);
    bt_start();
    bt_bars(90, 2);
    for (int i = 0; i < bn_n && na < 400; i++)
        if (bn[i].trk == 1 && bn[i].tk < 2 * BARQ)
            a[na++] = bn[i];
    bt_until(1, 2 * BARQ + 100);                      /* (bar 3: scene 1 at its third chord) */
    TG_CHECK(tg_S.brain_chord == w2);
    seq_cue_scene(&tg_S, 1, 0);
    bt_until(1, 3 * BARQ + 1);
    TG_CHECK(tg_S.scene == 1 && tg_S.brain_chord == w0[1]);   /* scene 2's first chord at its first bar */
    bt_bars(90, 1);
    seq_cue_scene(&tg_S, 0, 0);
    bt_until(1, 5 * BARQ + 1);
    TG_CHECK(tg_S.scene == 0 && tg_S.sc_bar == 0 && tg_S.brain_chord == w0[0]);   /* scene 1 again: from its first chord */
    from = 5 * BARQ;
    bt_bars(90, 2);
    for (int i = 0, j = 0; i < bn_n; i++)
        if (bn[i].trk == 1 && bn[i].tk >= from && bn[i].tk < from + 2 * BARQ) {
            TG_CHECK(j < na && bn[i].tk - from == a[j].tk && bn[i].note == a[j].note && bn[i].vel == a[j].vel);
            j++;
            nb = j;
        }
    TG_CHECK(na > 4 && nb == na);
    printf("ok %s\n", tg_cur);
}

static int bar_notes(int t, int from, int to, bn_t *out)   /* track t's notes with tick in [from, to), ticks from `from` */
{
    int n = 0;
    for (int i = 0; i < bn_n; i++)
        if (bn[i].trk == t && bn[i].tk >= from && bn[i].tk < to) {
            out[n] = bn[i];
            out[n++].tk -= from;
        }
    return n;
}
static void t_bass_entropy_loops(void)
{
    static bn_t a[200], b[200];
    bp_t p = BP0;
    int na, nb, differ = 0;
    tg_cur = "bass_entropy_loops 0";
    p.len = 1;                                        /* a 2-bar progression: a loop is 2 bars */
    p.dens = 70;
    p.pin = 3;                                        /* trap: HB2 has a player's choice (step 11), drawn from the structure */
    p.seed = -1;
    for (int sd = 1; sd < 2000 && p.seed < 0; sd++)
        if (sg_bass_tpl(&STYLE[ST_HIPHOP], 2, (uint16_t)sd) == 1)
            p.seed = sd;
    TG_CHECK(p.seed > 0 && SB_DEG(STYLE[ST_HIPHOP].bas[1].step[10]) == SBD_ANY);
    bt_setup(90, 1, &p, 2);
    bt_start();
    bt_bars(90, 9);
    na = bar_notes(1, 0, 2 * BARQ, a);
    for (int l = 1; l < 4; l++) {
        nb = bar_notes(1, l * 2 * BARQ, (l + 1) * 2 * BARQ, b);
        TG_CHECK(na > 4 && na == nb);
        for (int i = 0; i < na && i < nb; i++)
            TG_CHECK(a[i].tk == b[i].tk && a[i].note == b[i].note && a[i].vel == b[i].vel);
    }
    tg_cur = "bass_entropy_loops 60";
    p.ent = 60;
    p.anch = 100;
    bt_setup(90, 1, &p, 2);
    bt_start();
    bt_bars(90, 9);
    na = bar_notes(1, 0, 2 * BARQ, a);
    for (int l = 1; l < 4; l++) {
        nb = bar_notes(1, l * 2 * BARQ, (l + 1) * 2 * BARQ, b);
        differ += na != nb || memcmp(a, b, sizeof a[0] * (size_t)na) != 0;
        for (int bar = 0; bar < 2; bar++) {           /* the downbeats: the same roots */
            int da = -1, db = -1;
            for (int i = 0; i < na; i++)
                if (a[i].tk == bar * BARQ)
                    da = a[i].note;
            for (int i = 0; i < nb; i++)
                if (b[i].tk == bar * BARQ)
                    db = b[i].note;
            TG_CHECK(da > 0 && da == db);
        }
    }
    TG_CHECK(differ >= 2);
    printf("ok bass_entropy_loops (entropy 60: %d of 3 loops differ from the first)\n", differ);
}

static void t_bass_speed(void)
{
    static const int STEP[3] = {48, 24, 12};
    tg_cur = "bass_speed";
    for (int i = 0; i < 3; i++) {
        bp_t p = BP0;
        uint32_t last = 0;
        int ch = 0, bad = 0, n = 0, bl = 16 * STEP[i];
        p.sty = ST_NEWWAVE;
        p.spd = i + 1;
        p.len = 2;
        TG_CHECK(STYLE[ST_NEWWAVE].fam[0].swing == 50);
        bt_setup(122, 1, &p, 2);
        tg_par[2][TP_BRAIN] = 0;
        bt_start();
        while (bt_pos(1) < 8u * BARQ) {
            bt_blocks(16);
            if (tg_S.brain_chord != last) {           /* a chord change: on a player's bar line */
                bad += (int)(bt_pos(1) % (uint32_t)bl) > 2;
                ch++;
                last = tg_S.brain_chord;
            }
        }
        for (int j = 0; j < bn_n; j++)
            if (bn[j].trk == 1) {
                bad += bn[j].tk % STEP[i] != 0;
                n++;
            }
        TG_CHECK(n > 4 && bad == 0 && ch >= 2);
    }
    printf("ok %s\n", tg_cur);
}

static void t_bass_swing(void)
{
    tg_cur = "bass_swing";
    TG_CHECK(STYLE[ST_HIPHOP].fam[0].swing == 60);
    bt_blk = 16u;                                     /* (sample times: a note sounds within 16 samples of its tick) */
    for (int amt = 0; amt < 2; amt++) {
        bp_t p = BP0;
        int odd = 0, bad = 0, late = 0;
        int64_t six = tg_six_q8(90), tq = six / GEN_TICKS;
        p.dens = 100;
        p.ent = 60;                                   /* (passing notes on the odd sixteenths) */
        bt_setup(90, 1, &p, 2);
        for (int k = 0; k < NPATT; k++)
            tg_P.pat[1][k].groove = (int8_t)(amt ? 99 : 0);
        bt_start();
        bt_bars(90, 8);
        for (int j = 0; j < bn_n; j++)
            if (bn[j].trk == 1) {
                int st = bn[j].tk / GEN_TICKS, off = bn[j].tk % GEN_TICKS;
                int64_t at = (int64_t)bn[j].t * 256, want = (int64_t)st * six + off * tq;
                if (st & 1)
                    odd++, bad += off != 5;
                else
                    bad += off != 0;
                late += at - want < -8 * 256 || at - want > tq + 16 * 256;   /* (no GROOVE timing on top) */
            }
        TG_CHECK(odd > 0 && bad == 0 && late == 0);
    }
    bt_blk = 256u;
    printf("ok %s\n", tg_cur);
}

static void t_bass_key_change(void)
{
    bp_t p = BP0;
    tg_cur = "bass_key_change";
    p.len = 0;                                        /* (one bar, one chord: its index never changes) */
    bt_setup(90, 1, &p, 2);
    bt_start();
    bt_until(1, BARQ + 9 * GEN_TICKS);
    TG_CHECK(tg_S.brain_chord == want_word(&p, 90, 8, 1, (uint16_t)p.seed, (uint16_t)p.seed, 4));
    tg_par[AUX_BRAIN][TP_E2] = 2;                      /* D minor, mid-bar */
    bt_blocks(bt_six(90));
    bt_key = 2;
    TG_CHECK(tg_S.brain_key == 2 && tg_S.brain_chord == want_word(&p, 90, 8, 1, (uint16_t)p.seed, (uint16_t)p.seed, 4));
    bt_key = KEY;
    /* FOLLOW to track 5 (its step sets another chord), then back to the Bass mid-bar: the Bass's chord again (the same chord
     * index as before: set because the one in force is not its own) */
    bt_setup(90, 1, &p, 2);
    tg_P.pat[4][0].st[0].note[0] = 40;
    tg_P.pat[4][0].st[0].vel = 100;
    bt_start();
    bt_until(1, BARQ + 9 * GEN_TICKS);
    TG_CHECK(tg_S.brain_chord == want_word(&p, 90, 8, 1, (uint16_t)p.seed, (uint16_t)p.seed, 4));
    tg_par[AUX_BRAIN][TP_E1] = 5;
    bt_until(1, 2 * BARQ + 9 * GEN_TICKS);
    TG_CHECK(tg_S.brain_chord != want_word(&p, 90, 8, 2, (uint16_t)p.seed, (uint16_t)p.seed, 4));   /* (track 5's E) */
    tg_par[AUX_BRAIN][TP_E1] = 2;
    bt_blocks(2 * bt_six(90));
    TG_CHECK(tg_S.brain_chord == want_word(&p, 90, 8, 2, (uint16_t)p.seed, (uint16_t)p.seed, 4));
    printf("ok %s\n", tg_cur);
}

static void t_bass_prog_once(void)
{
    bp_t p = BP0;
    int calls;
    tg_cur = "bass_prog_once";
    bt_setup(90, 1, &p, 2);
    bt_start();
    bt_nprog = 0;
    bt_bars(90, 16);                                  /* (two 8-bar phrases, the hook on every position) */
    calls = bt_nprog;
    TG_CHECK(tg_S.harm_next >= 16u * BARQ);
    TG_CHECK(calls >= 2 && calls <= 4);               /* (each phrase once; the start's compile and its first tick) */
    printf("ok %s (%d draws in 16 bars, %u positions)\n", tg_cur, calls, tg_S.harm_next);
}

static double now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
/* review C1: the register. Every key, the track's sound two octaves down (a bass preset: TP_OCT 0) and as it is (TP_OCT
 * 2): the written roots (the template's R on step 1, a 1-bar progression's one chord) sound E1..D#2 (MIDI 28..39) at OCTAVE
 * 0, an octave up at OCTAVE 1; no note sounds under E1 */
static int bt_lo, bt_hi;
static void t_bass_register(void)
{
    tg_cur = "bass_register";
    bt_lo = 127, bt_hi = 0;
    for (int oc = 0; oc < 2; oc++)
        for (int to = 0; to <= 2; to += 2)
            for (int key = 0; key < 12; key++) {
                bp_t p = BP0;
                gen_t g;
                p.len = 0;
                bt_setup(90, 1, &p, 2);
                tg_par[1][TP_OCT] = (uint8_t)to;
                tg_par[AUX_BRAIN][TP_E2] = (uint8_t)key;
                gen_load(&tg_P, 1, GK_BASS, 0, &g);
                g.bs.oct = (uint8_t)oc;
                TG_CHECK(gen_store(&tg_P, 1, &g) == 0);
                bt_start();
                bt_bars(90, 3);
                for (int i = 0; i < bn_n; i++)
                    if (bn[i].trk == 1) {
                        int snd = bn[i].note + 12 * (to - 2) - 12 * oc;   /* (sounding, OCTAVE taken back off) */
                        TG_CHECK(snd >= 28);
                        if (bn[i].tk % BARQ == 0) {   /* (HB1's R on step 1: the chord's root) */
                            TG_CHECK(snd >= 28 && snd <= 39);
                            if (!oc && !to) {
                                bt_lo = snd < bt_lo ? snd : bt_lo;
                                bt_hi = snd > bt_hi ? snd : bt_hi;
                            }
                        }
                    }
            }
    printf("ok %s (the roots sound MIDI %d..%d, every key)\n", tg_cur, bt_lo, bt_hi);
}

/* review I2: in a machine scene the sections and the family come from track 1's entropy, the Bass's own only for its
 * ornaments: the Groove at 100 and the Bass at 0, and the reverse, agree on the family and the section every phrase */
static void t_bass_sections_entropy(void)
{
    const style_t *st = &STYLE[ST_HOUSE];
    int seed = -1, changes = 0;
    tg_cur = "bass_sections_entropy";
    for (int sd = 1; sd < 4000 && seed < 0; sd++) {   /* track 1's seed: a section change within six phrases */
        int c = 0;
        for (uint32_t ph = 1; ph < 6; ph++)
            c += sg_section((uint16_t)sd, 100, ph) != sg_section((uint16_t)sd, 100, ph - 1u);
        if (c >= 2)
            seed = sd;
    }
    TG_CHECK(seed > 0);
    for (int run = 0; run < 2; run++) {
        int e0 = run ? 0 : 100, e1 = run ? 100 : 0;
        bp_t p = BP0;
        bt_setup(124, 1, &p, 2);
        tg_par[0][TP_ENGINE] = EG_DRUMLINE;
        tg_P.mach.ver = MACH_VER;
        tg_P.mach.sc[0].used = 1;
        tg_P.mach.sc[0].style = ST_HOUSE;
        tg_P.scene[0].used = 1;
        tg_P.scene[0].brain_key = KEY;
        tg_P.scene[0].brain_scale = SCALE;
        for (int t = 0; t < MACH_NTRK; t++) {
            tg_P.mach.sc[0].trk[t].pl = (uint8_t)(t == 0 ? PL_GROOVE : t == 1 ? PL_BASS : PL_OFF);
            tg_P.mach.sc[0].trk[t].speed = MACH_SPEED_DEF;
            tg_P.mach.sc[0].trk[t].seed = (uint16_t)(seed + t);
        }
        tg_P.mach.sc[0].trk[0].seed = (uint16_t)seed;
        tg_P.mach.sc[0].trk[0].entropy = (uint8_t)e0;
        tg_P.mach.sc[0].trk[1].entropy = (uint8_t)e1;
        bt_start();
        for (uint32_t ph = 0; ph < 6; ph++) {
            const gen_grv_t *g;
            const gen_bas_t *v;
            bt_until(1, (ph * 8u + 1u) * BARQ + GEN_TICKS);   /* (into the phrase's second bar) */
            g = &tg_S.gen[0].grv;
            v = &tg_S.gen[1].bas;
            TG_CHECK(g->ph == ph && v->ph == ph && g->fam == v->fam);
            TG_CHECK(v->fam == sg_phrase_family(st, 0, (uint16_t)seed, 124, e0, ph));
            TG_CHECK(v->pseed == sg_phrase_seed((uint16_t)(seed + 1), (uint16_t)seed, e0, ph));
            changes += sg_section((uint16_t)seed, e0, ph) != 0;
        }
    }
    TG_CHECK(changes > 0);
    printf("ok %s (seed %d: %d phrases off home with track 1 at 100; none at 0)\n", tg_cur, seed, changes);
}

/* review I3: the phrase clock is track 1's bars: a Bass at 1/2x or 2x (track 1 at 1x) changes phrase at the 8th sixteenth-bar
 * line, as the drums do */
static void t_bass_phrase_clock(void)
{
    tg_cur = "bass_phrase_clock";
    for (int spd = 1; spd <= 3; spd += 2) {
        bp_t p = BP0;
        bt_setup(124, 1, &p, 2);
        bt_mach(0, ST_HIPHOP, 0, 400);
        tg_P.mach.sc[0].trk[1].speed = (uint8_t)spd;
        bt_start();
        bt_until(1, 8u * BARQ - 2u * GEN_TICKS);
        TG_CHECK(tg_S.gen[1].bas.ph == 0);
        bt_until(1, 8u * BARQ + GEN_TICKS);
        TG_CHECK(tg_S.gen[1].bas.ph == 1);
    }
    printf("ok %s\n", tg_cur);
}

/* ---- Task 14: the rulings carried to the compose views of machine scenes ---- */
/* the conductor's chord root (pitch class + 1; 0 none) at each sixteenth of the next `bars` bars, after its steps */
static uint16_t roots_pcs[128];                     /* (and each sample's chord as pitch classes: review M4's measure) */
static int roots_of(int bars, uint8_t *out)
{
    int n = 0;
    uint32_t last = tg_S.step_tick;
    while (n < bars * 16) {
        bt_blocks(64);
        if (tg_S.step_tick != last) {         /* (a sixteenth begun: its steps fired) */
            last = tg_S.step_tick;
            if (n < 128) {
                uint16_t m = 0;
                for (int i = 0; i < 4; i++)
                    if (tg_S.brain_chord >> (8 * i) & 0xFFu)
                        m |= (uint16_t)(1u << ((tg_S.brain_chord >> (8 * i) & 0xFFu) % 12u));
                roots_pcs[n] = m;
            }
            out[n++] = (uint8_t)(tg_S.brain_chord ? (tg_S.brain_chord & 0xFFu) % 12u + 1u : 0u);
        }
    }
    return n;
}
/* the scene bake as the recorder writes it (one note a step, at its onset's sixteenth): track t's logged notes of song ticks
 * [0, steps x 24) into pattern p, machine scene sc's track t baked to it (its player off there: its pattern plays) */
static int bt_bake(int t, int sc, int p, int steps)
{
    tpat_t *tp = &tg_P.pat[t][p];
    int n = 0;
    memset(tp->st, 0, sizeof tp->st);
    tp->len = (uint8_t)steps;
    for (int i = 0; i < bn_n; i++)
        if (bn[i].trk == t && bn[i].tk >= 0 && bn[i].tk < steps * GEN_TICKS) {
            step_t *st = &tp->st[bn[i].tk / GEN_TICKS];
            if (st->note[0])
                continue;
            st->note[0] = (uint8_t)bn[i].note;
            st->vel = (uint8_t)bn[i].vel;
            n++;
        }
    tg_P.mach.sc[sc].trk[t].baked = (uint8_t)(p + 1);
    tg_P.scene[sc].pat[t] = (uint8_t)p;
    tg_S.ppat[t] = (uint8_t)p;                        /* (the recorder switches it on its bar line) */
    return n;
}
/* (ruling Task 11 I5) a baked Bass as the FOLLOW source of a machine scene gives the conductor the chords the live Bass gave:
 * every style, family, speed (1/2x, 1x, 2x) and a few seeds at entropy 0 (a 2-bar progression: the bake's cycle holds it),
 * the roots at every sixteenth of 8 bars equal; goth's GB3 (b6 and 2 passing over the chord) and hip hop's HB1 (the fifth
 * pickup) among them */
static void t_bass_baked_chords(void)
{
    static uint8_t a[128], b[128];
    static uint16_t pa[128];
    int cases = 0, moving = 0, gb3 = 0, hb1 = 0, bad = 0, qcase = 0, qsamp = 0;
    tg_cur = "bass_baked_chords";
    for (int sty = 0; sty < NSTYLE; sty++)
        for (int pin = 1; pin <= STYLE[sty].nfam; pin++)
            for (int spd = 1; spd <= 3; spd++)
                for (int k = 0; k < 3; k++) {
                    bp_t p = BP0;
                    int seed = 41 + 97 * k + 13 * pin + 1000 * sty + 7 * spd, tpl, cyc, ch = 0;
                    p.len = 1;                        /* (2 bars) */
                    TG_CHECK(gen_bs_len(1) == 2);
                    bt_setup(90, 1, &p, 2);
                    tg_par[2][TP_BRAIN] = 0;
                    bt_mach(0, sty, 0, seed);
                    tg_P.mach.sc[0].fam = (uint8_t)pin;
                    tg_P.mach.sc[0].trk[1].speed = (uint8_t)spd;
                    cyc = mach_cycle_steps(PL_BASS, 2, spd, 16);
                    bt_start();
                    roots_of(8, a);
                    memcpy(pa, roots_pcs, sizeof pa);
                    tpl = tg_S.gen[1].bas.tpl;
                    TG_CHECK(bt_bake(1, 0, 1, cyc) > 0);
                    seq_start(&tg_S, 1);
                    bn_n = 0;
                    seq_advance(&tg_S, 0, &bt_sink);
                    roots_of(8, b);
                    {                                 /* (review M4: the whole chord, its quality: measured, printed) */
                        int q = 0;
                        for (int i = 0; i < 128; i++)
                            q += pa[i] != roots_pcs[i];
                        qcase += q > 0;
                        qsamp += q;
                    }
                    {
                        int nb = 0;
                        for (int i = 0; i < bn_n; i++)
                            nb += bn[i].trk == 1;
                        TG_CHECK(nb > 0);             /* (the baked pattern plays) */
                    }
                    for (int i = 0; i < 128; i++) {
                        TG_CHECK(a[i] != 0);
                        ch += i && a[i] != a[i - 1];
                    }
                    if (memcmp(a, b, sizeof a)) {
                        bad++;
                        printf("  differ: style %d pin %d speed %d seed %d template %d\n   live ", sty, pin, spd, seed, tpl);
                        for (int i = 0; i < 128; i++)
                            printf("%d%s", a[i] - 1, i % 16 == 15 ? " | " : ",");
                        printf("\n   baked ");
                        for (int i = 0; i < 128; i++)
                            printf("%d%s", b[i] - 1, i % 16 == 15 ? " | " : ",");
                        printf("\n");
                    }
                    cases++;
                    moving += ch > 0;
                    gb3 += sty == ST_GOTH && tpl == 2;
                    hb1 += sty == ST_HIPHOP && tpl == 0;
                }
    TG_CHECK(bad == 0);
    TG_CHECK(gb3 > 0 && hb1 > 0 && moving > cases / 2);
    printf("ok %s (%d cases, %d with chord changes, GB3 %d, HB1 %d; %d differ; the whole chord (pitch classes) differs in %d "
           "cases, %d of %d sixteenths)\n", tg_cur, cases, moving, gb3, hb1, bad, qcase, qsamp, cases * 128);
}
/* (ruling Task 11 M3) the signature of a machine scene's track: track 1's seed, speed and entropy only for the players that
 * read them (Bass, Groove, Chords): a track-1 reroll recompiles no Stars or Nebula on tracks 2-4 */
static void t_gen_sig_scope(void)
{
    bp_t p = BP0;
    uint32_t sb, ss, sn, sc;
    mach_trk_t *k0;
    tg_cur = "gen_sig_scope";
    bt_setup(90, 1, &p, 0);
    bt_mach(0, ST_HIPHOP, 30, 900);
    k0 = &tg_P.mach.sc[0].trk[0];
    tg_P.mach.sc[0].trk[2].pl = PL_STARS;
    tg_P.mach.sc[0].trk[3].pl = PL_NEBULA;
    sb = gen_sig(&tg_S, 1, 0);
    ss = gen_sig(&tg_S, 2, 0);
    sn = gen_sig(&tg_S, 3, 0);
    k0->seed ^= 0x5A5Au;
    TG_CHECK(gen_sig(&tg_S, 2, 0) == ss && gen_sig(&tg_S, 3, 0) == sn);
    TG_CHECK(gen_sig(&tg_S, 1, 0) != sb);
    sb = gen_sig(&tg_S, 1, 0);
    k0->speed = 3;
    k0->entropy = 77;
    TG_CHECK(gen_sig(&tg_S, 2, 0) == ss && gen_sig(&tg_S, 3, 0) == sn);
    TG_CHECK(gen_sig(&tg_S, 1, 0) != sb);
    tg_P.mach.sc[0].trk[2].pl = PL_CHORDS;            /* (the Chords read track 1's too) */
    sc = gen_sig(&tg_S, 2, 0);
    k0->seed ^= 1u;
    TG_CHECK(gen_sig(&tg_S, 2, 0) != sc);
    tg_P.mach.sc[0].trk[2].seed ^= 1u;                /* (a track's own seed: every player's) */
    tg_P.mach.sc[0].trk[3].seed ^= 1u;
    TG_CHECK(gen_sig(&tg_S, 3, 0) != sn);
    printf("ok %s\n", tg_cur);
}
/* (Task 3 concern 2, ruled for Task 14) an unbaked machine scene holds no pattern: tracks 1-4's steps make no notes there,
 * whatever the player (live, off, the arp lead); track 5's play; a baked track plays its pattern; a compose scene as always */
static int notes_of(int t, int note)
{
    int n = 0;
    for (int i = 0; i < tg_nev; i++)
        n += tg_ev[i].kind == E_ON && tg_ev[i].trk == t && tg_ev[i].a == note;
    return n;
}
static void t_mach_steps_silent(void)
{
    bp_t p = BP0;
    tg_cur = "mach_steps_silent";
    for (int pass = 0; pass < 3; pass++) {
        bt_setup(90, 1, &p, 0);
        tg_par[2][TP_BRAIN] = 0;
        bt_mach(0, ST_HIPHOP, 0, 300);               /* (track 2 the Bass; 1, 3 off) */
        tg_P.mach.sc[0].trk[3].pl = PL_ARP;          /* (track 4 the arp lead) */
        tg_par[0][TP_ENGINE] = EG_KNIT;
        for (int t = 0; t < 5; t++)
            for (int i = 0; i < 16; i += 4) {
                tg_P.pat[t][0].st[i].note[0] = 127;          /* (a pitch no player here plays: the melodic lead reaches 100) */
                tg_P.pat[t][0].st[i].vel = 100;
            }
        if (pass == 1)
            tg_P.mach.sc[0].used = 0;                /* a compose scene: its steps play */
        if (pass == 2)
            tg_P.mach.sc[0].trk[2].baked = 1;        /* track 3 baked to pattern 1 */
        tg_nev = 0;
        bt_start();
        bt_bars(90, 2);
        TG_CHECK(notes_of(4, 127) >= 8);             /* track 5: compose-only, its steps */
        if (pass == 1)                                /* (track 2's record's Bass plays there: its steps off, as always) */
            TG_CHECK(notes_of(0, 127) >= 8 && notes_of(1, 127) == 0 && notes_of(2, 127) >= 8 && notes_of(3, 127) >= 8);
        else {
            TG_CHECK(notes_of(0, 127) == 0 && notes_of(1, 127) == 0 && notes_of(3, 127) == 0);
            TG_CHECK(pass == 2 ? notes_of(2, 127) >= 8 : notes_of(2, 127) == 0);
            TG_CHECK(tg_count(E_ON, 1) > 4);         /* (the Bass plays) */
        }
    }
    printf("ok %s\n", tg_cur);
}

/* (Task 14 fix 2: S13 "sounds the same after the switch") the listeners under a baked Bass: tracks 3 (the Chords) and 4 (the arp
 * lead) play the very notes they played under the live Bass (track, tick, note, velocity), every style, three seeds, Change
 * Density 0 and 100 (the transition chords: chd_next reads the baked Bass's progression); an edited baked note (another root)
 * gives that bar its plain triad */
typedef struct { int trk, tk, note, vel; } ln_t;
static int ln_cmp(const void *a, const void *b)
{
    const ln_t *x = a, *y = b;
    return x->tk != y->tk ? x->tk - y->tk : x->trk != y->trk ? x->trk - y->trk : x->note != y->note ? x->note - y->note
                                                                                : x->vel - y->vel;
}
static int listen_log(ln_t *out, int cap)
{
    int n = 0;
    for (int i = 0; i < bn_n && n < cap; i++)
        if ((bn[i].trk == 2 || bn[i].trk == 3) && bn[i].tk < 8 * BARQ)
            out[n++] = (ln_t){bn[i].trk, bn[i].tk, bn[i].note, bn[i].vel};
    qsort(out, (size_t)n, sizeof out[0], ln_cmp);
    return n;
}
static void bt_listeners(int sty, int seed, int chg)
{
    bp_t p = BP0;
    gen_t g;
    p.len = 1;
    bt_setup(90, 1, &p, 2);
    tg_par[2][TP_BRAIN] = 0;
    tg_P.pat[2][0].st[0].note[0] = 0;
    bt_mach(0, sty, 0, seed);
    tg_P.mach.sc[0].trk[2].pl = PL_CHORDS;
    tg_P.mach.sc[0].trk[3].pl = PL_ARP;
    tg_par[3][TP_P1] = 0;
    tg_par[3][TP_P2] = 0;
    tg_par[3][TP_P3] = 1;
    tg_par[3][TP_AP1] = 1;
    tg_par[3][TP_OCT] = 2;
    gen_defaults(&g, GK_CHORDS, 0);
    g.ch.chg = (uint8_t)chg;
    TG_CHECK(gen_store(&tg_P, 2, &g) == 0);
}
static void t_bass_baked_listeners(void)
{
    static ln_t a[4000], b[4000];
    int cases = 0, diff = 0, notes = 0;
    tg_cur = "bass_baked_listeners";
    for (int sty = 0; sty < NSTYLE; sty++)
        for (int k = 0; k < 3; k++)
            for (int chg = 0; chg <= 100; chg += 100) {
                int na, nb, d = 0, i = 0, j = 0;
                bt_listeners(sty, 77 + 131 * k + 1000 * sty, chg);
                bt_start();
                bt_bars(90, 8);
                na = listen_log(a, 4000);
                {                                     /* (the baked run from a fresh start, as a reload would: the live run's
                                                       * notes baked into a project set up again) */
                    static bn_t keep[20000];
                    int nk = bn_n;
                    memcpy(keep, bn, sizeof bn[0] * (size_t)nk);
                    bt_listeners(sty, 77 + 131 * k + 1000 * sty, chg);
                    memcpy(bn, keep, sizeof bn[0] * (size_t)nk);
                    bn_n = nk;
                }
                TG_CHECK(bt_bake(1, 0, 1, mach_cycle_steps(PL_BASS, 2, MACH_SPEED_DEF, 16)) > 0);
                bt_start();
                bt_bars(90, 8);
                nb = listen_log(b, 4000);
                while (i < na || j < nb) {            /* (the two sorted logs merged: a note in one only is a difference) */
                    int c = i >= na ? 1 : j >= nb ? -1 : ln_cmp(&a[i], &b[j]);
                    if (!c)
                        i++, j++;
                    else {
                        d++;
                        if (c < 0)
                            i++;
                        else
                            j++;
                    }
                }
                if (d)
                    printf("  differ: style %d seed %d change %d: %d of %d / %d notes\n", sty, 77 + 131 * k + 1000 * sty, chg,
                           d, na, nb);
                TG_CHECK(na > 8);
                diff += d;
                notes += na;
                cases++;
            }
    printf("  %s: %d cases, %d notes of tracks 3-4 live, %d differ baked\n", tg_cur, cases, notes, diff);
    TG_CHECK(diff == 0);
    tg_cur = "bass_baked_listeners edited";
    {
        int ed = 0, nk;
        static bn_t keep[20000];
        bt_listeners(ST_HIPHOP, 77, 0);
        bt_start();
        bt_bars(90, 2);
        nk = bn_n;
        memcpy(keep, bn, sizeof bn[0] * (size_t)nk);
        bt_listeners(ST_HIPHOP, 77, 0);
        memcpy(bn, keep, sizeof bn[0] * (size_t)nk);
        bn_n = nk;
        TG_CHECK(bt_bake(1, 0, 1, mach_cycle_steps(PL_BASS, 2, MACH_SPEED_DEF, 16)) > 0);
        for (int s = 16; s < 32 && !ed; s++)         /* (bar 2's first note moved two semitones up: another root) */
            if (tg_P.pat[1][1].st[s].note[0])
                tg_P.pat[1][1].st[s].note[0] = (uint8_t)(tg_P.pat[1][1].st[s].note[0] + 2), ed = tg_P.pat[1][1].st[s].note[0];
        TG_CHECK(ed > 0);
        bt_start();
        bt_bars(90, 1);
        bt_blocks(bt_six(90) * 8u);                   /* (bar 2, mid-bar) */
        TG_CHECK(tg_S.brain_chord && (tg_S.brain_chord & 0xFFu) % 12u == (uint32_t)ed % 12u && tg_S.brain_q == 0);
        bt_blocks(bt_six(90) * 16u);                  /* (bar 3: the progression's chord again, with its quality) */
        TG_CHECK(tg_S.brain_q != 0);
    }
    printf("ok bass_baked_listeners (tracks 3-4 under a baked Bass: %d notes, 0 differ; an edited note: its triad)\n", notes);
}

/* (review I3) FOLLOW from a compose track (5) in a machine scene: every note sets the chord, as in compose (the once-a-bar
 * rule is the machine tracks' 1-4) */
static void t_fol_track5(void)
{
    bp_t p = BP0;
    uint8_t r[16];
    tg_cur = "fol_track5";
    bt_setup(90, 1, &p, 5);
    tg_par[2][TP_BRAIN] = 0;
    bt_mach(0, ST_HIPHOP, 0, 300);
    tg_P.mach.sc[0].trk[1].pl = PL_OFF;               /* (no Bass: its hook would set the chords) */
    tg_P.pat[4][0].st[0].note[0] = 45;                /* A, then E inside the bar */
    tg_P.pat[4][0].st[0].vel = 100;
    tg_P.pat[4][0].st[8].note[0] = 52;
    tg_P.pat[4][0].st[8].vel = 100;
    bt_start();
    roots_of(1, r);
    TG_CHECK(r[4] == 9 + 1 && r[12] == 4 + 1);       /* (the E moved it mid-bar) */
    printf("ok %s\n", tg_cur);
}

static void t_bass_cpu(void)
{
    enum { N = 20000 };
    bp_t p = BP0;
    double t0, hook = 0, bar = 0, prog = 0, call = 0;
    uint32_t base;
    gen_bas_t *v;
    tg_cur = "bass_cpu";
    p.ent = 100;
    p.dens = 100;
    bt_setup(90, 1, &p, 2);
    bt_start();
    bt_bars(90, 1);
    tg_S.mute = 1u << 1;
    v = &tg_S.gen[1].bas;
    base = ((tg_S.step_tick - 1u) & ~15u) * GEN_TICKS;   /* (the bar playing: positions inside it) */
    t0 = now_ns();
    for (int i = 0; i < N; i++)
        bas_harmony(&tg_S, 1, base + 1u + (uint32_t)(i % 300));
    hook = now_ns() - t0;
    t0 = now_ns();
    for (int i = 0; i < N; i++)
        bas_bar(&tg_S, 1, (uint32_t)(i & 7));         /* (within the phrase: the progression cached) */
    bar = now_ns() - t0;
    t0 = now_ns();
    for (int i = 0; i < N; i++) {
        v->ph = BAS_NONE;
        bas_prog(&tg_S, 1, (uint32_t)(i % 64));
    }
    prog = now_ns() - t0;
    for (int i = 0; i < N; i++) {
        tg_S.gt[1].s = ((tg_S.step_tick - 1u) & ~15u) + (uint32_t)(i & 15);
        tg_S.gt[1].k = 0;
        t0 = now_ns();
        bas_call(&tg_S, 1, &bt_sink);
        call += now_ns() - t0;
        tg_nev = 0;
        bn_n = 0;
    }
    printf("ok %s (host -O2: the hook inside a bar %.1f ns; a bar's build %.0f ns; a progression's draw %.0f ns; a step's call "
           "%.0f ns)\n", tg_cur, hook / N, bar / N, prog / N, call / N);
}

int main(void)
{
#ifdef BS_RED
    GEN_ENG[PL_BASS - PL_STARS] = (gen_eng_t){gen_stub_compile, gen_stub_init, gen_stub_call, 0, 0};
#endif
    t_bass_prog_drives();
    t_bass_follow_states();
    t_bass_scene_restart();
    t_bass_entropy_loops();
    t_bass_speed();
    t_bass_swing();
    t_bass_key_change();
    t_bass_prog_once();
    t_bass_register();
    t_bass_sections_entropy();
    t_bass_phrase_clock();
    t_bass_baked_chords();
    t_gen_sig_scope();
    t_mach_steps_silent();
    t_fol_track5();
    t_bass_baked_listeners();
    t_bass_cpu();
    printf("gen_bass: all ok\n");
    return 0;
}
#endif
