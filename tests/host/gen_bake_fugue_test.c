/* SPDX-License-Identifier: GPL-3.0-only */
/* Fugue Task 13 (the plan's BAKE FUGUE; the design's Q8, risk 7): the per-scene bake's recorder with a mask of voices
 * (seq.c seq_bake_arm_mask, the one-track bake its one-bit case) and the window (fugue_glue.c fug_bake_start), on the
 * fugue live (the glue included, fugue.c and mach.c linked: gen_bake_fugue_test.sh).
 *   t_bake_fugue_equals_play  four voices at THEME 1 and 2: the window as it sounded live, then the four baked patterns'
 *                      next two passes (the players off): the same notes, each its pitch, velocity and onset exactly, its
 *                      length within a step's length unit (a quarter step: 6 ticks; the plan's 1 tick is under it) and the
 *                      same in both passes; every voice baked at the closing line, one land
 *   t_bake_window      THEME 2: the window is slots 5-6 (fg_pos_t slots 4-5), THEME 1 slots 5-8; it starts at the first
 *                      sixteenth of slot 5 (the bar table's tags at its bar: slot 4, its bar 0, a cycle) and is 64
 *                      sixteenths; recording starts at tick 13 of the sixteenth before (BK_REC from the sixteenth before
 *                      the window's)
 *   t_bake_start_pure  500 seeds (THEME auto), the press at a seeded bar: fug_bake_start from the main loop's copy of the
 *                      parameters equals the pure core's walk (fg_form from bar 0) and the interrupt's bar table at that
 *                      bar (its tags); the seeds whose window comes after a da capo counted (some)
 *   t_bake_after_dacapo a seed whose first toss is da capo, pressed past cycle 1's slot 5: the window is in the cycle after
 *                      the exposition (cycle 2's slot 5), and the bake records there
 *   t_bake_same_pitch  seeds at BUSY low whose windows hold bar lines with voices tied over them, two voices at least:
 *                      every voice keeps its tie entry in bk_ho at once, all with the tag TAG_GEN (its track index):
 *                      each length as it sounded
 *   t_bake_interrupted a scene cued mid-record, the transport stopped, or one voice's player (the alto's) turned off:
 *                      BK_LOST, no baked byte, the scene's patterns as they were (a lost check per voice)
 *   t_bake_seam_parallels 2,000 seeds: the window's seam (its last bar's end into its first bar's start, as the loop plays
 *                      it): the seeds with a parallel 5th or 8ve there, reported (the plan's 5 % line)
 *   t_bake_not_shifted the stamp (the queued regression): TP_BRAIN 1 on tracks 1-4 (each follows the conductor, FOLLOW
 *                      on track 5), bake: every baked step with a note carries SC_TONALITY 0, and the baked notes sound
 *                      at the live pitches under each chord; a control with the stamps cleared shifts
 *   t_bake_follow_moved_after bake, then FOLLOW 1 -> 5: the baked soprano's pitches unchanged
 *   t_follow_baked_soprano_span a baked soprano as FOLLOW (BUSY low and high): the conductor's chord moves on the
 *                      half-bars only (the bar table's chords, the hook; a span of 8)
 * fg T13 fix (the review's I-1, M6, Y5):
 *   t_bake_fugue_changed armed, then the fugue it was found in changes before the window lands (a song slot repeating
 *                      the scene, THEME, a restart posted, Strictness, ENTRY, the key while recording): lost, nothing
 *                      taken; an edit the window does not read (BUSY) keeps it
 *   t_bake_after_restart a restart waiting for its line when the bake is pressed: the new fugue's window, landed
 *   t_bake_arm_reasons the arm's refusals each their own code (a voice not playing, the window passed, stopped); a
 *                      window start passed unseen once armed: lost
 * fg T14 fix (the owner's seam rule: fugue_glue.c fug_bake_clean):
 *   t_bake_seam_parallels (reworked) 2,000 seeds: the window fug_bake_at chooses equals the oracle's (the designed
 *                      window, else the first later one to the end of its cycle, none into a da capo's exposition, whose
 *                      wrap has no parallel; the bars built from bar 0 by the test's own score): the chosen windows' seam
 *                      rate 0 %; the designed windows' rate, the seeds answered NO CLEAN WINDOW and the mean extra wait
 *                      (bars) reported, by THEME
 *   t_bake_clean_later at THEME 1 and 2 a seed whose designed window wraps on a parallel: the bake armed at the later,
 *                      clean window, landed, and the baked notes the played ones (bf_equals)
 *   t_bake_no_clean    a seed with no clean window to its cycle's end: fug_bake_at says FUG_BAKE_DIRTY, nothing armed
 *   t_seam_units       the glue's own pieces on made-up bars: a voice's pitch at a bar's end (fug_end_pitch), its onset at
 *                      a bar's first sixteenth (fug_onset0: a tie none), the wrap's parallels (fug_seam_par: similar
 *                      motion into a 5th or an 8ve 1; contrary, oblique, a rest, another interval 0)
 *   t_bake_bound       (information) the bound itself: 24,000 seeds at THEME 1 and 2; the NO CLEAN WINDOW answers split
 *                      by why (a da capo next: only the windows before the exposition; a cycle going on: every window to
 *                      the cycle's last bar dirty), and of the latter those whose next window (on the next cycle's first
 *                      bar) is clean: each FUG_BAKE_DIRTY all the same
 * fg T15 fix (review m-2):
 *   t_bake_bound_units the bound in bars, at THEME 1 and 2, a cycle going on and a da capo next: every window's wrap
 *                      forced dirty but one (FUG_SEAM_DIRTY): the designed window and the latest start allowed (the
 *                      cycle's last bar, ce - 1; with a da capo next ce - 4: no window into the exposition) are taken,
 *                      the start one bar later is not (FUG_BAKE_DIRTY), nor one before the designed window: the bound
 *                      moved by a bar either way fails */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "seq.h"
#define GEN_ENG_QUAL
#include "seq.c"
#include "gen_harness.h"
#ifndef FUG_BAKE
#error "no FUG_BAKE in seq.h (fugue Task 13: BAKE FUGUE)"
#endif
#if SEQ_FUGUE
#if FUG_BAKE
static int bf_force = -1;              /* (fg T15 fix m-2: t_bake_bound_units' window, every other's wrap dirty; -1 the rule) */
#define FUG_SEAM_DIRTY(w, d) (bf_force < 0 ? (d) : (w) != bf_force)
#endif
#include "fugue_glue.c"
#endif

#if !FUG_BAKE
int main(void)
{
    printf("gen_bake_fugue: skipped (no BAKE FUGUE in this build)\n");
    return 0;
}
#else
static int64_t six;                   /* a sixteenth, Q8 samples */
static int tick_of(uint32_t t) { return (int)(((int64_t)t * 256 * GEN_TICKS + six / 2) / six); }
/* a live note's onset: the generator tick being served, kept in the log's c field + 1; a step's: its sample time */
static void bf_on(void *x, int trk, int note, int vel, int glide, uint32_t tag)
{
    (void)x;
    (void)glide;
    tg_log(E_ON, trk, note, vel, trk < NTRK && (tg_S.gen_mask >> trk & 1u) ? (int)(tg_S.gt[trk].s * GEN_TICKS + tg_S.gt[trk].k) + 1 : 0,
           tag);
}
static seq_sink_t bf_sink;
static void bf_blocks(uint32_t n)
{
    if (!bf_sink.note_on) {
        bf_sink = tg_sink;
        bf_sink.note_on = bf_on;
    }
    while (n) {
        uint32_t b = n < 256u ? n : 256u, k;
        seq_advance(&tg_S, 0, &bf_sink);
        n -= b;
        while (b) {
            k = seq_until_event(&tg_S, b);
            tg_now += k;
            tg_adv++;
            seq_advance(&tg_S, k, &bf_sink);
            b -= k;
        }
    }
}
static void bf_to(uint32_t x)          /* the transport run on to the middle of song sixteenth x */
{
    uint32_t at = (uint32_t)((uint64_t)x * 11025u / 2u + TG_L16 / 2u);
    if (at > tg_now)
        bf_blocks(at - tg_now);
}
typedef struct { int on, note, vel, len; } nt_t;
static void nt_sort(nt_t *a, int n)
{
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && (a[j - 1].on > a[j].on || (a[j - 1].on == a[j].on && a[j - 1].note > a[j].note)); j--) {
            nt_t x = a[j];
            a[j] = a[j - 1];
            a[j - 1] = x;
        }
}
static int notes_of(int trk, int from, int to, nt_t *out, int cap)   /* onsets in [from, to) ticks, sorted */
{
    int n = 0;
    for (int i = 0; i < tg_nev; i++) {
        const tg_ev_t *e = &tg_ev[i];
        int on;
        if (e->kind != E_ON || e->trk != trk)
            continue;
        on = e->c ? e->c - 1 : tick_of(e->t);
        if (on < from || on >= to)
            continue;
        TG_CHECK(n < cap);
        out[n].on = on - from, out[n].note = e->a, out[n].vel = e->b, out[n].len = -1;
        for (int j = i + 1; j < tg_nev; j++)
            if ((tg_ev[j].kind == E_OFF || tg_ev[j].kind == E_ON) && tg_ev[j].trk == trk && tg_ev[j].tag == e->tag) {
                out[n].len = tick_of(tg_ev[j].t) - on;   /* (its off, or its tag struck again: ended there) */
                break;
            }
        n++;
    }
    nt_sort(out, n);
    return n;
}
static void notes_print(const char *what, const nt_t *a, int n)
{
    printf("  %s (%d):", what, n);
    for (int i = 0; i < n; i++)
        printf(" [%d %d v%d l%d]", a[i].on, a[i].note, a[i].vel, a[i].len);
    printf("\n");
}
/* the notes that differ: pitch, velocity, onset (exactly), length by more than tol ticks; *most: the largest length gap */
static int nt_diff(const nt_t *a, const nt_t *b, int n, int tol, int *most)
{
    int bad = 0;
    for (int i = 0; i < n; i++) {
        int d = a[i].len - b[i].len;
        d = d < 0 ? -d : d;
        *most = d > *most ? d : *most;
        bad += a[i].on != b[i].on || a[i].note != b[i].note || a[i].vel != b[i].vel || d > tol;
    }
    return bad;
}

/* a machine scene (scene 1, fugue mode) with the fugue on tracks 1-4, BUSY busy, entropy ent, the leader's seed sd (the
 * others 1000 + 37 t), THEME L (0 auto) */
static void bf_scene(int busy, int ent, int sd, int L)
{
    gen_t g;
    tg_reset();
    six = tg_six_q8(120);
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.mode = MODE_FUGUE;
    tg_P.mach.sc[0].used = 1;
    tg_P.scene[0].used = 1;
    for (int t = 0; t < MACH_NTRK; t++) {
        mach_trk_t *m = &tg_P.mach.sc[0].trk[t];
        m->pl = MACH_PL_FUGUE;
        m->speed = (uint8_t)busy, m->entropy = (uint8_t)ent, m->seed = (uint16_t)(t ? 1000 + 37 * t : sd);
    }
    gen_load(&tg_P, 0, GK_FUGUE, 0, &g);
    g.fg.theme = (uint8_t)L;
    TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
}
/* the patterns the UI's BAKE FUGUE takes (ui.c act_bake_fugue): cleared, 64 steps, scale 1 */
static void bf_target(int pat)
{
    for (int t = 0; t < MACH_NTRK; t++) {
        pattern_init(&tg_P.pat[t][pat]);
        tg_P.pat[t][pat].len = NSTEP;
        tg_P.pat[t][pat].scale = TS_1;
    }
}
/* the window's bar, as the UI asks it now (fug_bake_at), and the bake armed there into pattern pat of each voice */
static uint32_t bf_arm(int pat)
{
    uint8_t pt[MACH_NTRK] = {(uint8_t)pat, (uint8_t)pat, (uint8_t)pat, (uint8_t)pat};
    uint32_t at = fug_bake_at(&tg_S);
    TG_CHECK(at > (tg_S.step_tick >> 4));
    bf_target(pat);
    TG_CHECK(seq_bake_arm_mask(&tg_S, 15u, pt, NSTEP, at * 16u) == 1);
    TG_CHECK(seq_bake_state(&tg_S) == BK_ARMED && tg_S.bk_mask == 15u && tg_S.bk_fg == 1);
    return at;
}
/* the oracle's view of the bar table at song bar b: its slot holds b (its tags: the section's bar, its length) */
static int bf_tags(uint32_t b, int *pos, int *len)
{
    const fug_t *f = &tg_S.fug;
    unsigned sl = b % FUG_NSLOT;
    if (f->tb[sl] != b + 1u)
        return 0;
    *pos = f->tpos[sl][0], *len = f->tpos[sl][1];
    return 1;
}

static uint32_t bf_last_at;                          /* (fg T14 fix: bf_equals' window) */
/* ---- t_bake_fugue_equals_play (and t_bake_same_pitch: ties) ---- */
/* the bake of seed sd at THEME L: the window live against the two passes after; *ties: the window's bar lines with two
 * voices tied over them; the largest length gap */
static int bf_equals(int sd, int L, int busy, int *ties)
{
    enum { PAT = 1, W = NSTEP * GEN_TICKS };
    static nt_t rec[4][160], p1[4][160], p2[4][160];
    int n0, n1, n2, most = 0, bad = 0, w0, nn[4];
    uint32_t at;
    bf_scene(busy, 20, sd, L);
    tg_start();
    bf_to(16 + 5);
    at = bf_arm(PAT);
    bf_last_at = at;
    for (uint32_t x = 16 + 5; x < 16 * at + NSTEP + 2; x++) {
        bf_to(x);
        if (seq_bake_state(&tg_S) != BK_ARMED && seq_bake_state(&tg_S) != BK_REC)
            break;
    }
    bf_to(16 * at + NSTEP + 1);
    TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);
    for (int t = 0; t < MACH_NTRK; t++)               /* (every voice at the closing line) */
        TG_CHECK(tg_P.mach.sc[0].trk[t].baked == PAT + 1 && tg_P.scene[0].pat[t] == PAT && tg_S.ppat[t] == PAT);
    TG_CHECK(tg_S.gen_mask == 0);
    seq_bake_clear(&tg_S);
    bf_to(16 * at + 3 * NSTEP + 4);
    w0 = (int)(16 * at) * GEN_TICKS;
    for (int t = 0; t < MACH_NTRK; t++) {
        n0 = notes_of(t, w0, w0 + W, rec[t], 160);
        n1 = notes_of(t, w0 + W, w0 + 2 * W, p1[t], 160);
        n2 = notes_of(t, w0 + 2 * W, w0 + 3 * W, p2[t], 160);
        nn[t] = n0;
        if (n0 < 2 || n1 != n0 || n2 != n0 || nt_diff(p1[t], rec[t], n0, 3, &most) || nt_diff(p2[t], rec[t], n0, 3, &most)) {
            printf("  seed %d THEME %d track %d:\n", sd, L, t + 1);
            notes_print("live", rec[t], n0);
            notes_print("pass 1", p1[t], n1);
            notes_print("pass 2", p2[t], n2);
            bad++;
        }
    }
    *ties = 0;
    for (int k = 1; k < 4; k++) {                      /* (the window's inner bar lines two voices are tied over: a live
                                                       * note lasting past the line; one ended there is not) */
        int nt = 0, line = k * 16 * GEN_TICKS;
        for (int t = 0; t < MACH_NTRK; t++)
            for (int i = 0; i < nn[t]; i++)
                if (rec[t][i].on < line && rec[t][i].on + rec[t][i].len > line + 2) {
                    nt++, *ties |= 0x100 << t;   /* (bit 8 + t: voice t tied over a line) */
                    break;
                }
        *ties += nt >= 1;
    }
    tg_stop();
    TG_CHECK(!bad);
    return most;
}
static void t_bake_fugue_equals_play(void)
{
    tg_cur = "bake_fugue_equals_play";
    for (int L = 1; L <= 2; L++) {
        int ties, most = bf_equals(3037 + 11 * L, L, 2, &ties);
        printf("  THEME %d: the window and both passes the same; lengths within %d ticks (a quarter step is 6); %d lines "
               "with two voices tied over\n", L, most, ties);
    }
    printf("ok %s\n", tg_cur);
}
static void t_bake_same_pitch(void)
{
    unsigned vm = 0;
    int lines = 0, seeds = 0;
    tg_cur = "bake_same_pitch";
    for (int sd = 4000; sd < 4040 && (lines < 8 || (vm & (vm - 1u)) == 0); sd++) {   /* (BUSY low: long notes, ties) */
        int ties;
        (void)bf_equals(sd, 2, 1, &ties);
        lines += ties & 0xFF, vm |= (unsigned)ties >> 8, seeds++;
    }
    printf("  %d seeds: %d bar lines in their windows with a voice tied over (the voices %s%s%s%s), every voice's "
           "entry in bk_ho at once (all TAG_GEN): each length as heard\n", seeds, lines, vm & 1 ? "S" : "",
           vm & 2 ? "A" : "", vm & 4 ? "T" : "", vm & 8 ? "B" : "");
    TG_CHECK(lines >= 8 && (vm & (vm - 1u)) != 0);    /* (ties on two voices at least: the entries' tracks told apart) */
    printf("ok %s\n", tg_cur);
}

/* ---- t_bake_window ---- */
static void t_bake_window(void)
{
    tg_cur = "bake_window";
    for (int L = 1; L <= 2; L++) {
        uint32_t at;
        int pos, len, rec_at = -1;
        bf_scene(2, 20, 3037, L);
        tg_start();
        bf_to(16 + 3);
        at = bf_arm(1);
        TG_CHECK(tg_S.bk_s0 == 16u * at);
        for (uint32_t x = 16 + 3; x <= 16 * at; x++) {
            bf_to(x);
            if (rec_at < 0 && seq_bake_state(&tg_S) == BK_REC)
                rec_at = (int)x;
        }
        TG_CHECK(rec_at == (int)(16 * at - 1));       /* (recording from the sixteenth before: its tick 13 is step 1's) */
        TG_CHECK(bf_tags(at, &pos, &len) && pos == 4 * L && len == 8 * L);   /* (slot 5's first bar, a cycle) */
        bf_to(16 * (at + 3) + 2);
        TG_CHECK(bf_tags(at + 3, &pos, &len) && pos == (L == 2 ? 5 * 2 + 1 : 7) && len == 8 * L);   /* (the window's last
                                                       * bar: slot 6's second at THEME 2, slot 8 at THEME 1) */
        TG_CHECK(seq_bake_state(&tg_S) == BK_REC);
        bf_to(16 * (at + 4) + 1);
        TG_CHECK(seq_bake_state(&tg_S) == BK_DONE && tg_S.bk_steps == NSTEP);
        printf("  THEME %d: pressed in bar 2, the window song bars %u-%u (slot 5's first sixteenth on), recording from "
               "sixteenth %d\n", L, (unsigned)at + 1u, (unsigned)at + 4u, rec_at);
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}

/* ---- t_bake_start_pure, t_bake_after_dacapo ---- */
/* the pure core's window from bar 0 (fg_form uncapped, a fresh score): the first cycle slot 4, bar 0, after now; dc: a
 * da capo before it */
static uint32_t bf_oracle(const fg_par_t *p, uint32_t now, int *dc)
{
    static fg_score_t sc;
    fg_pos_t ps;
    memset(&sc, 0x5A, sizeof sc);
    fg_score_init(&sc, p);
    *dc = 0;
    for (uint32_t b = 0; b < now + 1u + FUG_BAKE_LOOK; b++) {
        fg_form(&sc, p, (int)b, &ps);
        *dc |= ps.sect == FG_SE_CYCLE && ps.slot == 7 && ps.dc && b <= now + FUG_BAKE_LOOK;
        if (b > now && ps.sect == FG_SE_CYCLE && ps.slot == 4 && !ps.sbar)
            return b;
    }
    return 0;
}
static void t_bake_start_pure(void)
{
    static fg_score_t scr;
    int ndc = 0, nglue = 0;
    tg_cur = "bake_start_pure";
    for (int i = 0; i < 500; i++) {
        fg_par_t p;
        unsigned cl;
        uint32_t now = (uint32_t)(sg_rng(0xBA4Eu, (uint32_t)i, 7) % 40u), a, o;
        int dc, pos, len;
        bf_scene(2, 20, 5000 + 7 * i, 0);
        TG_CHECK(fug_read(&tg_S, 0, &p, &cl) == 15u);
        memset(&scr, 0xA5, sizeof scr);
        a = fug_bake_start(&scr, &p, 0, now);         /* (the main loop's copy of the parameters, its own scratch) */
        o = bf_oracle(&p, now, &dc);
        if (a != o)
            printf("  seed %d, now %u: fug_bake_start %u, the core's walk %u\n", 5000 + 7 * i, (unsigned)now, (unsigned)a,
                   (unsigned)o);
        TG_CHECK(a == o && a > now);
        ndc += dc && o > now;
        if (i % 10 == 0) {                            /* (the interrupt's bar table at that bar: its tags) */
            tg_start();
            bf_to(16 * a + 2);
            TG_CHECK(bf_tags(a, &pos, &len) && len == 8 * fg_theme_bars(&p) && pos == 4 * fg_theme_bars(&p));
            tg_stop();
            nglue++;
        }
    }
    printf("  500 seeds: the window as the core walks it; %d of them after a da capo; %d checked on the interrupt's "
           "table\n", ndc, nglue);
    TG_CHECK(ndc > 0);
    printf("ok %s\n", tg_cur);
}
static void t_bake_after_dacapo(void)
{
    tg_cur = "bake_after_dacapo";
    for (int sd = 6000; sd < 6400; sd++) {
        fg_par_t p;
        unsigned cl;
        int L, pos, len;
        uint32_t at, c0, x;
        bf_scene(2, 20, sd, 1);
        TG_CHECK(fug_read(&tg_S, 0, &p, &cl) == 15u);
        if (!fg_toss(&p, 0) && !fg_toss(&p, 1))
            continue;
        if (!fg_toss(&p, 0))
            continue;                                 /* (cycle 1's toss: da capo) */
        L = fg_theme_bars(&p);
        c0 = 4u * (uint32_t)L;                        /* (the exposition: 4 voices, L bars each; cycle 1 from there) */
        x = c0 + 5u * (uint32_t)L;                    /* (pressed in cycle 1's slot 6: past its window) */
        tg_start();
        bf_to(16 * x + 4);
        at = bf_arm(2);
        TG_CHECK(at == c0 + 8u * L + 4u * L + 4u * L);   /* (cycle 1, the exposition again, cycle 2's slot 5) */
        bf_to(16 * at + 2);
        TG_CHECK(bf_tags(at, &pos, &len) && pos == 4 * L && len == 8 * L && seq_bake_state(&tg_S) == BK_REC);
        bf_to(16 * (at + 4) + 1);
        TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);
        printf("  seed %d (THEME %d, cycle 1's toss da capo): pressed at bar %u, the window bars %u-%u (cycle 2's slot "
               "5)\n", sd, L, (unsigned)x + 1u, (unsigned)at + 1u, (unsigned)at + 4u);
        tg_stop();
        printf("ok %s\n", tg_cur);
        return;
    }
    TG_CHECK(0);
}

/* ---- t_bake_interrupted ---- */
static void t_bake_interrupted(void)
{
    tg_cur = "bake_interrupted";
    for (int c = 0; c < 3; c++) {                     /* (a cue; a stop; one voice's player changed: the alto's) */
        static const char *const WHAT[3] = {"a scene cued", "the transport stopped", "the alto's player turned off"};
        uint32_t at;
        bf_scene(2, 20, 3037, 2);
        tg_P.mach.sc[1] = tg_P.mach.sc[0];
        tg_P.scene[1] = tg_P.scene[0];
        tg_start();
        bf_to(16 + 3);
        at = bf_arm(1);
        bf_to(16 * at + 20);
        TG_CHECK(seq_bake_state(&tg_S) == BK_REC);
        if (c == 0)
            seq_cue_scene(&tg_S, 1, 0);
        else if (c == 2)
            tg_P.mach.sc[0].trk[1].pl = MACH_PL_OFF;   /* (that voice's lost check: its own player) */
        if (c == 1) {
            tg_stop();
            bf_blocks(TG_L16);
        } else
            bf_to(16 * at + 40);
        TG_CHECK(seq_bake_state(&tg_S) == BK_LOST);
        for (int t = 0; t < MACH_NTRK; t++)
            TG_CHECK(!tg_P.mach.sc[0].trk[t].baked && tg_P.scene[0].pat[t] == 0);
        printf("  %s mid-record: lost, nothing taken\n", WHAT[c]);
        if (c != 1)
            tg_stop();
    }
    printf("ok %s\n", tg_cur);
}

/* ---- t_bake_seam_parallels ---- */
/* voice v's pitch sounding at the end of bar b (its last onset's, if it lasts to the end) and at sixteenth 0 of bar c */
static int bf_end_pitch(const fg_bar_t *b, int v)
{
    for (int k = 15; k >= 0; k--)
        if (b->note[v][k])
            return k + b->len[v][k] >= 16 ? b->note[v][k] & 127 : 0;
    return 0;
}
/* a parallel 5th or 8ve from bar x's end into bar y's first sixteenth (y's onsets there; a tie into it is no onset): 1 */
static int bf_par(const fg_bar_t *x, const fg_bar_t *y)
{
    int par = 0;
    for (int u = 0; u < 4; u++)
        for (int v = u + 1; v < 4; v++) {
            int a0 = bf_end_pitch(x, u), b0 = bf_end_pitch(x, v), i0, i1;
            int a1 = y->note[u][0] & FG_TIE ? 0 : y->note[u][0] & 127, b1 = y->note[v][0] & FG_TIE ? 0 : y->note[v][0] & 127;
            if (!a0 || !b0 || !a1 || !b1 || a0 == a1 || b0 == b1)
                continue;
            i0 = (a0 > b0 ? a0 - b0 : b0 - a0) % 12, i1 = (a1 > b1 ? a1 - b1 : b1 - a1) % 12;
            par |= i0 == i1 && (i0 == 7 || i0 == 0) && (a1 > a0) == (b1 > b0);   /* (both move, the same way, to the same
                                                      * 5th or 8ve) */
        }
    return par;
}
/* fg T14 fix: the oracle of the owner's seam rule, from the designed window d (bf_oracle's; the fugue's bar 0 at song bar
 * 0): d, else the first later window to the end of d's cycle (slots 5-8: the cycle's last bar d + 4 L - 1 the latest
 * start; when the cycle's toss is da capo, no window reaching into the exposition: d + 4 L - 4 the latest) whose wrap
 * (bf_par: its 4th bar's end into its 1st bar) is clean; FUG_BAKE_DIRTY none. The bars from bar 0 by the test's own score
 * (bf_ob); *dz: d's own wrap dirty */
static fg_bar_t bf_ob[FUG_BAKE_LOOK + 32];
static uint32_t bf_clean_oracle(const fg_par_t *p, uint32_t d, int *dz)
{
    static fg_score_t sc;
    fg_pos_t ps;
    uint32_t L = (uint32_t)fg_theme_bars(p), ce = d + 4u * L, last = ce - 1u;
    memset(&sc, 0x5A, sizeof sc);
    fg_score_init(&sc, p);
    fg_form(&sc, p, (int)ce, &ps);
    if (ps.sect != FG_SE_CYCLE)
        last = ce - 4u;
    TG_CHECK(last + 4u < sizeof bf_ob / sizeof bf_ob[0]);
    for (uint32_t b = 0; b <= last + 4u; b++)       /* (one bar more: t_bake_bound's window past the bound) */
        fg_bar(&sc, p, (int)b, &bf_ob[b]);
    *dz = bf_par(&bf_ob[d + 3], &bf_ob[d]);
    for (uint32_t w = d; w <= last; w++)
        if (!bf_par(&bf_ob[w + 3], &bf_ob[w]))
            return w;
    return FUG_BAKE_DIRTY;
}
static double bf_us, bf_usmax;                       /* (information: fug_bake_at's time on the host) */
static void t_bake_seam_parallels(void)
{
    int n[3] = {0}, nz[3] = {0}, nd[3] = {0}, nl[3] = {0}, wt[3] = {0}, wmax[3] = {0}, npc = 0, nin = 0;
    tg_cur = "bake_seam_parallels";
    for (int i = 0; i < 2000; i++) {
        fg_par_t p;
        unsigned cl;
        uint32_t d, o, c;
        int dc, dz, L;
        bf_scene(2, 20, 7000 + 13 * i, 0);
        TG_CHECK(fug_read(&tg_S, 0, &p, &cl) == 15u);
        L = fg_theme_bars(&p);
        d = bf_oracle(&p, 0, &dc);
        o = bf_clean_oracle(&p, d, &dz);
        {
            struct timespec t0, t1;
            double us;
            clock_gettime(CLOCK_MONOTONIC, &t0);
            c = fug_bake_at(&tg_S);
            clock_gettime(CLOCK_MONOTONIC, &t1);
            us = (double)(t1.tv_sec - t0.tv_sec) * 1e6 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e3;
            bf_us += us, bf_usmax = us > bf_usmax ? us : bf_usmax;
        }
        if (c != o)
            printf("  seed %d (THEME %d): fug_bake_at %u, the oracle %u (designed %u)\n", 7000 + 13 * i, L, (unsigned)c,
                   (unsigned)o, (unsigned)d);
        TG_CHECK(c == o);
        n[L]++, nz[L] += dz;
        nin += bf_par(&bf_ob[d], &bf_ob[d + 1]) | bf_par(&bf_ob[d + 1], &bf_ob[d + 2]) | bf_par(&bf_ob[d + 2], &bf_ob[d + 3]);
        if (c == FUG_BAKE_DIRTY) {
            nd[L]++;
            continue;
        }
        npc += bf_par(&bf_ob[c + 3], &bf_ob[c]);      /* (the chosen window's seam: the loop's last bar into its first) */
        nl[L] += c > d, wt[L] += (int)(c - d), wmax[L] = (int)(c - d) > wmax[L] ? (int)(c - d) : wmax[L];
    }
    for (int L = 1; L <= 2; L++) {
        int b = n[L] - nd[L];
        printf("  THEME %d, %d seeds: the designed window's wrap a parallel in %d (%d.%d %%); a later window chosen for %d; "
               "NO CLEAN WINDOW %d (%d.%d %%); the extra wait %d.%02d bars a seed baked (%d.%02d a seed moved; at most %d; "
               "the bound %d)\n", L, n[L], nz[L], nz[L] * 100 / n[L], nz[L] * 1000 / n[L] % 10, nl[L], nd[L],
               nd[L] * 100 / n[L], nd[L] * 1000 / n[L] % 10, (wt[L] * 100 + b / 2) / b / 100, (wt[L] * 100 + b / 2) / b % 100,
               nl[L] ? (wt[L] * 100 + nl[L] / 2) / nl[L] / 100 : 0, nl[L] ? (wt[L] * 100 + nl[L] / 2) / nl[L] % 100 : 0,
               wmax[L], 4 * L - 1);   /* (fg T15 fix m-7: rounded to the hundredth) */
        TG_CHECK(wmax[L] <= 4 * L - 1);
    }
    printf("  2000 seeds: the designed windows' wrap a parallel in %d (%d.%d %%; the plan's line 5 %%); the chosen windows' "
           "in %d (0 %% the rule); NO CLEAN WINDOW %d (%d.%d %%); the designed window's own three lines, %d seeds\n",
           nz[1] + nz[2], (nz[1] + nz[2]) / 20, (nz[1] + nz[2]) / 2 % 10, npc, nd[1] + nd[2], (nd[1] + nd[2]) / 20,
           (nd[1] + nd[2]) / 2 % 10, nin);
    printf("  (information) fug_bake_at on the host: %.0f us a press on average, %.0f the most (the main loop's; the bars built "
           "from the cycle's first bar, at most 8 L + 3)\n", bf_us / 2000.0, bf_usmax);
    TG_CHECK(n[1] + n[2] == 2000 && npc == 0);
    printf("ok %s\n", tg_cur);
}
/* fg T14 fix: a seed at THEME L whose designed window is dirty and a later one clean (dirty 0), or none clean (dirty 1),
 * from seed s0 on */
static int bf_seam_seed(int L, int s0, int dirty, uint32_t *d, uint32_t *o)
{
    for (int sd = s0; sd < s0 + 4000; sd++) {
        fg_par_t p;
        unsigned cl;
        int dc, dz;
        bf_scene(2, 20, sd, L);
        TG_CHECK(fug_read(&tg_S, 0, &p, &cl) == 15u);
        *d = bf_oracle(&p, 0, &dc);
        *o = bf_clean_oracle(&p, *d, &dz);
        if (dz && (dirty ? *o == FUG_BAKE_DIRTY : *o != FUG_BAKE_DIRTY))
            return sd;
    }
    TG_CHECK(0);
    return -1;
}
static void t_bake_clean_later(void)
{
    tg_cur = "bake_clean_later";
    for (int L = 1; L <= 2; L++) {
        uint32_t d, o;
        int ties, sd = bf_seam_seed(L, 7000, 0, &d, &o), most = bf_equals(sd, L, 2, &ties);
        TG_CHECK(bf_last_at == o && o > d);
        printf("  THEME %d seed %d: the designed window (bars %u-%u) wraps on a parallel; armed at bar %u (%u later), "
               "landed, the baked notes the played ones (lengths within %d ticks)\n", L, sd, (unsigned)d + 1u,
               (unsigned)d + 4u, (unsigned)o + 1u, (unsigned)(o - d), most);
    }
    printf("ok %s\n", tg_cur);
}
static void t_bake_no_clean(void)
{
    uint32_t d, o;
    int sd;
    tg_cur = "bake_no_clean";
    sd = bf_seam_seed(1, 7000, 1, &d, &o);
    tg_start();
    bf_to(16 + 5);
    TG_CHECK(fug_bake_at(&tg_S) == FUG_BAKE_DIRTY && seq_bake_state(&tg_S) == BK_IDLE);
    tg_stop();
    printf("  THEME 1 seed %d: no window from bar %u to the cycle's end wraps clean: FUG_BAKE_DIRTY, nothing armed\n", sd,
           (unsigned)d + 1u);
    printf("ok %s\n", tg_cur);
}

/* ---- the stamp, FOLLOW ---- */
static void bf_brain(int f)
{
    tg_par[AUX_BRAIN][TP_E1] = (uint8_t)f;
}
/* the pitches of track t's notes with onset in [from, from + n) ticks, in order (at most cap) */
static int bf_pitches(int t, int from, int n, int *out, int cap)
{
    static nt_t a[160];
    int k = notes_of(t, from, from + n, a, 160);
    for (int i = 0; i < k && i < cap; i++)
        out[i] = a[i].note;
    return k < cap ? k : cap;
}
static void t_bake_not_shifted(void)
{
    static int live[4][160], bak[4][160], ctl[4][160];
    int nl, nb, stamped = 0, unst = 0, shifted = 0;
    uint32_t at;
    tg_cur = "bake_not_shifted";
    for (int c = 0; c < 2; c++) {                     /* (c 1: the control, the stamps cleared after the land) */
        bf_scene(2, 20, 3037, 2);
        for (int t = 0; t < 4; t++)
            tg_par[t][TP_BRAIN] = BM_HARMONY;         /* (each follows the conductor) */
        bf_brain(5);                                  /* (FOLLOW: track 5, a step a half-bar moving the chord) */
        for (int k = 0; k < NSTEP; k += 8)
            tg_P.pat[4][0].st[k].note[0] = (uint8_t)(48 + (k / 8) % 5 * 2), tg_P.pat[4][0].st[k].vel = 100;
        tg_P.pat[4][0].len = NSTEP;
        tg_start();
        bf_to(16 + 4);
        at = bf_arm(1);
        bf_to(16 * at + NSTEP + 1);
        TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);
        seq_bake_clear(&tg_S);
        if (c == 0)
            for (int t = 0; t < 4; t++)
                for (int k = 0; k < NSTEP; k++) {
                    const step_t *st = &tg_P.pat[t][1].st[k];
                    if (st->note[0])
                        stamped += st->comp == SC_TONALITY && st->cval == 0, unst += st->comp != SC_TONALITY || st->cval;
                }
        else
            for (int t = 0; t < 4; t++)
                for (int k = 0; k < NSTEP; k++)
                    tg_P.pat[t][1].st[k].comp = SC_NONE, tg_P.pat[t][1].st[k].cval = 0;
        bf_to(16 * at + 2 * NSTEP + 2);
        for (int t = 0; t < 4; t++) {
            int w0 = (int)(16 * at) * GEN_TICKS;
            nl = bf_pitches(t, w0, NSTEP * GEN_TICKS, live[t], 160);
            nb = bf_pitches(t, w0 + NSTEP * GEN_TICKS, NSTEP * GEN_TICKS, c ? ctl[t] : bak[t], 160);
            TG_CHECK(nl == nb);
            if (!c)
                TG_CHECK(!memcmp(live[t], bak[t], (size_t)nl * sizeof live[t][0]));
            else
                shifted += memcmp(live[t], ctl[t], (size_t)nl * sizeof live[t][0]) != 0;
        }
        tg_stop();
    }
    printf("  TP_BRAIN 1 on tracks 1-4: %d baked steps stamped, %d not; the baked pitches the live ones; the control "
           "(stamps cleared): %d voices shifted\n", stamped, unst, shifted);
    TG_CHECK(stamped > 8 && !unst && shifted > 0);
    printf("ok %s\n", tg_cur);
}
static void t_bake_follow_moved_after(void)
{
    static int live[160], bak[160];
    int nl, nb;
    uint32_t at;
    tg_cur = "bake_follow_moved_after";
    bf_scene(2, 20, 3037, 2);
    bf_brain(1);
    for (int k = 0; k < NSTEP; k += 8)                /* (track 5's chords: FOLLOW 5's, after the move) */
        tg_P.pat[4][0].st[k].note[0] = (uint8_t)(50 + (k / 8) % 3 * 3), tg_P.pat[4][0].st[k].vel = 100;
    tg_P.pat[4][0].len = NSTEP;
    tg_start();
    bf_to(16 + 4);
    at = bf_arm(1);
    bf_to(16 * at + NSTEP + 1);
    TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);
    seq_bake_clear(&tg_S);
    bf_brain(5);                                      /* (FOLLOW 1 -> 5) */
    bf_to(16 * at + 2 * NSTEP + 2);
    nl = bf_pitches(0, (int)(16 * at) * GEN_TICKS, NSTEP * GEN_TICKS, live, 160);
    nb = bf_pitches(0, (int)(16 * at + NSTEP) * GEN_TICKS, NSTEP * GEN_TICKS, bak, 160);
    TG_CHECK(nl > 2 && nl == nb && !memcmp(live, bak, (size_t)nl * sizeof live[0]));
    printf("  FOLLOW 1 -> 5 after the bake: the baked soprano's %d pitches unchanged\n", nl);
    tg_stop();
    printf("ok %s\n", tg_cur);
}
static void t_follow_baked_soprano_span(void)
{
    tg_cur = "follow_baked_soprano_span";
    for (int busy = 1; busy <= 3; busy += 2) {
        uint32_t at, last = 0;
        int moves = 0, off = 0;
        bf_scene(busy, 20, 3037, 2);
        bf_brain(1);
        tg_start();
        bf_to(16 + 4);
        at = bf_arm(1);
        bf_to(16 * at + NSTEP + 1);
        TG_CHECK(seq_bake_state(&tg_S) == BK_DONE && tg_P.mach.sc[0].trk[0].baked);
        seq_bake_clear(&tg_S);
        for (uint32_t x = 16 * (at + 4); x < 16 * (at + 8); x++) {
            bf_to(x);
            if (tg_S.brain_chord != last) {
                moves++;
                off += (x & 7u) != 0;
                last = tg_S.brain_chord;
            }
        }
        printf("  BUSY %s: the baked soprano as FOLLOW: the chord moved %d times in 4 bars, %d off a half-bar\n",
               busy == 1 ? "low" : "high", moves, off);
        TG_CHECK(moves >= 2 && !off);
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}

/* ---- fg T13 fix ---- */
/* t_bake_fugue_changed (review I-1): the bake armed for its window, then before the window lands the fugue it was found in
 * changes: (0) song mode, scene 1 in two slots of 6 bars (Task 12: the slot repeat restarts the fugue, l0 6, before the
 * window; the reviewer's rv_song_repeat), (1) THEME turned 1 -> 2 while armed (the reviewer's rv_theme_edit), (2) a
 * restart posted while armed (NEW THEME's redo: seq_fug_restart; ui.c loses the bake first, this is the interrupt's own
 * check), (3) Strictness, (4) ENTRY turned to development, (5) the key turned while recording: each BK_LOST (why 1), no
 * baked byte, the scene's patterns as they were. (6) the control: an edit outside what the window reads (the alto's BUSY)
 * keeps it, DONE */
static void t_bake_fugue_changed(void)
{
    static const char *const WHAT[7] = {"a song slot repeating the scene (the fugue restarted)", "THEME turned 1 -> 2",
                                        "a restart posted (NEW THEME's redo)", "Strictness turned", "ENTRY turned",
                                        "the key turned while recording", "the alto's BUSY turned (the control)"};
    tg_cur = "bake_fugue_changed";
    for (int c = 0; c < 7; c++) {
        uint32_t at;
        int st;
        bf_scene(2, 20, 3037, c == 1 ? 1 : 2);
        if (c == 0) {
            tg_P.song.len = 2, tg_P.song.loop = 1;
            tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = 6;
            tg_P.song.slot[1].scene = 0, tg_P.song.slot[1].rep = 6;
            tg_S.song_on = 1;
        }
        tg_start();
        bf_to(16 + 5);
        at = bf_arm(1);
        TG_CHECK(tg_S.bk_fl0 == 0 && tg_S.bk_why == 0);
        if (c == 1) {
            gen_t g;
            gen_load(&tg_P, 0, GK_FUGUE, 0, &g);
            g.fg.theme = 2;
            TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
        } else if (c == 2)
            seq_fug_restart(&tg_S, 0);
        else if (c == 3)
            tg_P.mach.sc[0].rsv = mach_rsv_put(55, mach_entry_dev(&tg_P.mach.sc[0]));
        else if (c == 4)
            tg_P.mach.sc[0].rsv = mach_rsv_put(mach_strict(&tg_P.mach.sc[0]), 1);
        else if (c == 6)
            tg_P.mach.sc[0].trk[1].speed = 3;
        if (c == 5) {
            bf_to(16 * at + 20);
            TG_CHECK(seq_bake_state(&tg_S) == BK_REC);
            tg_S.brain_key = (uint8_t)((tg_S.brain_key + 2) % 12);
        }
        bf_to(16 * (at + 4) + 2);
        st = seq_bake_state(&tg_S);
        printf("  %s: state %d (3 done, 4 lost), why %d, l0 %u\n", WHAT[c], st, tg_S.bk_why, (unsigned)tg_S.fug.l0);
        if (c < 6) {
            TG_CHECK(st == BK_LOST && tg_S.bk_why == 1);
            for (int t = 0; t < MACH_NTRK; t++)
                TG_CHECK(!tg_P.mach.sc[0].trk[t].baked && tg_P.scene[0].pat[t] == 0);
        } else
            TG_CHECK(st == BK_DONE && tg_S.bk_why == 0);
        tg_stop();
        tg_S.song_on = 0, tg_P.song.len = 0;
    }
    printf("ok %s\n", tg_cur);
}
/* t_bake_after_restart (I-1): NEW THEME's restart posted (seq_fug_restart) and the bake pressed in the same bar, before
 * the line that restarts the fugue: the window is the new fugue's (its bar 0 the next line: fug_bake_at reads the
 * request), its first bar a cycle's slot 5, and it lands */
static void t_bake_after_restart(void)
{
    tg_cur = "bake_after_restart";
    for (int L = 1; L <= 2; L++) {
        uint32_t at;
        int pos, len;
        bf_scene(2, 20, 3037, L);
        tg_start();
        bf_to(16 * 3 + 5);
        seq_fug_restart(&tg_S, 0);
        at = bf_arm(1);
        TG_CHECK(tg_S.bk_fl0 == 4);
        bf_to(16 * at + 2);
        TG_CHECK(tg_S.fug.l0 == 4 && bf_tags(at, &pos, &len) && pos == 4 * L && len == 8 * L);
        bf_to(16 * (at + 4) + 2);
        TG_CHECK(seq_bake_state(&tg_S) == BK_DONE);
        printf("  THEME %d: the restart at bar 4's line, the window bars %u-%u (the new fugue's slot 5): done\n", L,
               (unsigned)at + 1u, (unsigned)at + 4u);
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
/* t_bake_arm_reasons (M6, and the review's Y5): the arm's refusals each their own: a voice whose player is not the fugue
 * (the alto's off: BK_R_VOICE - 1), the window's start passed (BK_R_LATE), stopped (0); and a window start passed unseen
 * once armed (the interrupt never saw its sixteenth: here bk_s0 moved behind the transport): lost */
static void t_bake_arm_reasons(void)
{
    uint8_t pt[MACH_NTRK] = {1, 1, 1, 1};
    uint32_t at;
    tg_cur = "bake_arm_reasons";
    bf_scene(2, 20, 3037, 2);
    tg_start();
    bf_to(16 + 5);
    at = fug_bake_at(&tg_S);
    bf_target(1);
    tg_P.mach.sc[0].trk[1].pl = MACH_PL_OFF;
    TG_CHECK(seq_bake_arm_mask(&tg_S, 15u, pt, NSTEP, at * 16u) == BK_R_VOICE - 1);
    tg_P.mach.sc[0].trk[1].pl = MACH_PL_FUGUE;
    TG_CHECK(seq_bake_arm_mask(&tg_S, 15u, pt, NSTEP, tg_S.step_tick) == BK_R_LATE);
    TG_CHECK(seq_bake_state(&tg_S) == BK_IDLE);
    TG_CHECK(seq_bake_arm_mask(&tg_S, 15u, pt, NSTEP, at * 16u) == 1);
    tg_S.bk_s0 = tg_S.step_tick - 1u;                 /* (its sixteenth gone by, unseen) */
    bf_to(16 + 8);
    TG_CHECK(seq_bake_state(&tg_S) == BK_LOST);
    tg_stop();
    seq_bake_clear(&tg_S);
    TG_CHECK(seq_bake_arm_mask(&tg_S, 15u, pt, NSTEP, at * 16u) == 0);
    printf("ok %s\n", tg_cur);
}
/* ---- fg T14 fix: the seam rule's pieces, and its bound ---- */
static void t_seam_units(void)
{
    static fg_bar_t b;
    uint8_t e[4], y[4];
    tg_cur = "seam_units";
    memset(&b, 0, sizeof b);
    b.note[0][12] = 67, b.len[0][12] = 4;            /* (to the bar's end) */
    b.note[1][8] = 60, b.len[1][8] = 2;              /* (ends before it) */
    b.note[2][0] = 55 | FG_TIE, b.len[2][0] = 16;    /* (tied over the line, lasting) */
    TG_CHECK(fug_end_pitch(&b, 0) == 67 && fug_end_pitch(&b, 1) == 0 && fug_end_pitch(&b, 2) == 55 && !fug_end_pitch(&b, 3));
    b.note[3][0] = 48, b.len[3][0] = 2;
    TG_CHECK(fug_onset0(&b, 2) == 0 && fug_onset0(&b, 3) == 48 && fug_onset0(&b, 0) == 0);
    e[0] = 67, e[1] = 60, e[2] = 0, e[3] = 0;        /* (a 5th: G over C) */
    y[0] = 69, y[1] = 62, y[2] = 0, y[3] = 0;        /* (both up a step: A over D, a 5th) */
    TG_CHECK(fug_seam_par(e, y) == 1);
    y[0] = 65, y[1] = 58;                            /* (both down: F over Bb, a 5th) */
    TG_CHECK(fug_seam_par(e, y) == 1);
    y[0] = 72, y[1] = 60;                            /* (oblique: C over C, the 8ve, the lower held) */
    TG_CHECK(fug_seam_par(e, y) == 0);
    y[0] = 74, y[1] = 55;                            /* (contrary into a 5th: D over G, the upper up, the lower down) */
    TG_CHECK(fug_seam_par(e, y) == 0);
    e[0] = 72, e[1] = 60, y[0] = 74, y[1] = 62;      /* (8ves, both up) */
    TG_CHECK(fug_seam_par(e, y) == 1);
    y[0] = 76, y[1] = 62;                            /* (an 8ve into a 9th: no parallel) */
    TG_CHECK(fug_seam_par(e, y) == 0);
    e[2] = 55, e[3] = 48, y[0] = 0, y[1] = 0, y[2] = 57, y[3] = 50;   /* (the lower pair only: a 5th up a step; the upper
                                                      * pair resting) */
    TG_CHECK(fug_seam_par(e, y) == 1);
    y[3] = 0;                                        /* (one of the pair resting) */
    TG_CHECK(fug_seam_par(e, y) == 0);
    printf("  fug_end_pitch, fug_onset0 (a tie no onset), fug_seam_par (similar into a 5th or 8ve; not contrary, oblique, "
           "another interval or a rest): as made\n");
    printf("ok %s\n", tg_cur);
}
static void t_bake_bound(void)
{
    int found = 0, n = 0, ndc = 0, ngo = 0;
    tg_cur = "bake_bound";
    for (int L = 1; L <= 2; L++)
        for (int sd = 20000; sd < 32000; sd++) {
            fg_par_t p;
            unsigned cl;
            fg_pos_t ps;
            static fg_score_t sc;
            uint32_t d, o, ce;
            int dc, dz;
            bf_scene(2, 20, sd, L);
            TG_CHECK(fug_read(&tg_S, 0, &p, &cl) == 15u);
            d = bf_oracle(&p, 0, &dc);
            o = bf_clean_oracle(&p, d, &dz);
            n++;
            if (o != FUG_BAKE_DIRTY)
                continue;
            ce = d + 4u * (uint32_t)L;
            memset(&sc, 0x5A, sizeof sc);
            fg_score_init(&sc, &p);
            fg_form(&sc, &p, (int)ce, &ps);
            TG_CHECK(fug_bake_at(&tg_S) == FUG_BAKE_DIRTY);
            if (ps.sect != FG_SE_CYCLE) {
                ndc++;                                /* (a da capo next) */
                continue;
            }
            ngo++;
            if (bf_par(&bf_ob[ce + 3], &bf_ob[ce]))
                continue;                             /* (the window past the bound dirty too) */
            printf("  THEME %d seed %d: every window from bar %u to the cycle's last bar wraps dirty, the next cycle's "
                   "first bar's clean: NO CLEAN WINDOW (the bound)\n", L, sd, (unsigned)d + 1u);
            found++;
        }
    printf("  (information) %d seeds: NO CLEAN WINDOW %d times, %d with a da capo next, %d with the cycle going on (of "
           "those, the next cycle's first window clean: %d)\n", n, ndc + ngo, ndc, ngo, found);
    printf("ok %s\n", tg_cur);
}
static void t_bake_bound_units(void)
{
    int seen = 0;
    tg_cur = "bake_bound_units";
    for (int L = 1; L <= 2; L++)
        for (int dcn = 0; dcn < 2; dcn++)            /* (dcn 1: a da capo next) */
            for (int sd = 20000; sd < 32000; sd++) {
                fg_par_t p;
                unsigned cl;
                fg_pos_t ps;
                static fg_score_t sc;
                uint32_t d, ce, last;
                int dc;
                bf_scene(2, 20, sd, L);
                TG_CHECK(fug_read(&tg_S, 0, &p, &cl) == 15u);
                if (fg_theme_bars(&p) != L)
                    continue;
                d = bf_oracle(&p, 0, &dc);
                ce = d + 4u * (uint32_t)L;
                memset(&sc, 0x5A, sizeof sc);
                fg_score_init(&sc, &p);
                fg_form(&sc, &p, (int)ce, &ps);
                if ((ps.sect != FG_SE_CYCLE) != dcn)
                    continue;
                last = dcn ? ce - 4u : ce - 1u;
                bf_force = (int)d;
                TG_CHECK(fug_bake_at(&tg_S) == d);
                bf_force = (int)last;
                TG_CHECK(fug_bake_at(&tg_S) == last);
                bf_force = (int)last + 1;
                TG_CHECK(fug_bake_at(&tg_S) == FUG_BAKE_DIRTY);
                bf_force = (int)d - 1;
                TG_CHECK(fug_bake_at(&tg_S) == FUG_BAKE_DIRTY);
                bf_force = -1;
                printf("  THEME %d seed %d (%s next): the designed window bar %u, the latest start bar %u (%u later) "
                       "taken; bar %u and bar %u not\n", L, sd, dcn ? "a da capo" : "the cycle going on",
                       (unsigned)d + 1u, (unsigned)last + 1u, (unsigned)(last - d), (unsigned)last + 2u, (unsigned)d);
                TG_CHECK(last - d == (dcn ? 4u * (uint32_t)L - 4u : 4u * (uint32_t)L - 1u));
                seen++;
                break;
            }
    TG_CHECK(seen == 4);
    printf("ok %s\n", tg_cur);
}
int main(int argc, char **argv)
{
    static const struct { const char *name; void (*fn)(void); } T[] = {
        {"t_bake_fugue_changed", t_bake_fugue_changed}, {"t_bake_after_restart", t_bake_after_restart},
        {"t_bake_arm_reasons", t_bake_arm_reasons},
        {"t_bake_fugue_equals_play", t_bake_fugue_equals_play}, {"t_bake_window", t_bake_window},
        {"t_bake_start_pure", t_bake_start_pure}, {"t_bake_after_dacapo", t_bake_after_dacapo},
        {"t_bake_same_pitch", t_bake_same_pitch}, {"t_bake_interrupted", t_bake_interrupted},
        {"t_bake_seam_parallels", t_bake_seam_parallels}, {"t_bake_not_shifted", t_bake_not_shifted},
        {"t_bake_follow_moved_after", t_bake_follow_moved_after},
        {"t_follow_baked_soprano_span", t_follow_baked_soprano_span}, {"t_bake_clean_later", t_bake_clean_later},
        {"t_bake_no_clean", t_bake_no_clean}, {"t_seam_units", t_seam_units}, {"t_bake_bound", t_bake_bound},
        {"t_bake_bound_units", t_bake_bound_units}};
    for (int i = 0; i < (int)(sizeof T / sizeof T[0]); i++)
        if (argc < 2 || !strcmp(argv[1], T[i].name))
            T[i].fn();
    printf("gen_bake_fugue: ok\n");
    return 0;
}
#endif
