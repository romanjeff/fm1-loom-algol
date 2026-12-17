/* SPDX-License-Identifier: GPL-3.0-only */
/* Fugue Task 5a: the fugue's player number (PL_FUGUE 13) and its plumbing, with a stub engine in the FUGUE row (GEN_ENG_QUAL
 * empty, as gen_follow_test: the tests plug their own call and release in). Built twice by gen_fugue_test.sh: the fugue
 * live (LOOM_MODS=song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1) and held back (the same, LOOM_FUGUE_LIVE=0: Loom-Roman's
 * and the DH fugue simulator's configuration). Without the fugue module it is skipped.
 *   t_fg_plp           the Players pages' rules for 13: a synth's while live (selectable, loads, in force, two pages, on its
 *                      grid, a generator: PRESET is the generator's), never a kit's; K1 on a synth walks Chords -> Fugue and
 *                      stops there, a kit's stops at Groove. Held back: none of that, 13 reads and loads OFF
 *   t_fg_kit_off       a kit track with 13 (stored, and a machine scene's) is OFF: no call reaches the row; a synth's plays
 *                      the row while live, never held back
 *   t_fg_due           the stub row is called on every sixteenth, at its tick 0, from the first: no sixteenth skipped or
 *                      called twice (not the record's division)
 *   t_fg_on_grid       the fugue chosen mid-bar, mid-sixteenth (the player knob), or a PRESET restart there: no call off its
 *                      grid; the first at the next sixteenth's tick 0 (the bar line itself is Task 5b's bar0)
 *   t_fg_release       the row's release runs when the fugue's notes go (a release request; the player turned off):
 *                      gen_held_clear's bound reaches FUGUE, not only GROOVE
 *   t_busy_clamp       a fugue voice's BUSY from its speed byte (mach_busy): 1..3 low, mid, high; a song scene's synth track
 *                      switched to the fugue with speed 0 or 4 reads mid; the fugue's speed range 1..3, its entropy, its
 *                      4-bar bake cycle (mach.h)
 *   t_speed_byte_guard (the fugue's ruling "Track 1's speed byte is BUSY") a machine scene with the fugue on track 1, BUSY low
 *                      and high: Bass, Chords and a Groove on tracks 2-4 keep their family's tempo at 1x (fq2 4) and their
 *                      signature (no recompile) whatever that BUSY; a Groove on track 1 still moves the Chords' (the guard is
 *                      the fugue's alone)
 *   t_fol_span_fugue   a baked fugue voice as the FOLLOW source: its chord span is half a bar at every BUSY (the ruling's
 *                      "fol_span_step gets a fugue span of 8"); a Bass's is its speed's
 * (The arp lead's guard, mel_build: gen_chords_test.c t_lead_fugue_busy, its fugue pass)
 * Fugue Task 5b, the real row and fugue_glue.c (the fugue live only; fugue.c linked, the glue included here so its slices
 * can be counted: FUG_TRACE). The oracle is the pure core's whole build (fg_score_init, then fg_bar bar by bar) on the
 * parameters the test sets, written out apart from the glue's fug_read (which is checked against them):
 *   t_fg_plays_table   4 voices of a machine scene, 8 bars: the onsets heard on tracks 1-4 are the table's, sixteenth by
 *                      sixteenth (a tie strikes nothing); each note ends after its length, ties over the line included; the
 *                      8 bars' golden pinned (FG_PLAY_GOLDEN: the same notes as fugue_test's pure build: I4's host side)
 *   t_fg_slices        bar B's build in bars B - 2 and B - 1 (T6b; T5b's: slice i at sixteenth i + 1 of bar B - 1); the
 *                      score's slices do the precompute only on a stale score stamp (a seed of track 1 turned in bar 3:
 *                      stale, not made before the first slice; T6b: bar 4 keeps the old score, bar 5's notes are the new
 *                      score's); a start from the top again: the table from its first line
 *   t_fg_slices_voice1_baked   voices 1-3 baked (their stored player still 13), only voice 4 live: the slices on time, every
 *                      table complete, voice 4's notes the 4-voice oracle's
 *   t_fg_slices_all_but_one_baked  the same on the external clock (F0)
 *   t_fg_late_slice    the glue driven by hand, every sixteenth of bar 0 skipped (T6b: three no longer leave a pipelined
 *                      build unfinished): bar 1's table complete at its line, fug_late once; then sixteenths 9-11 of bar
 *                      1 skipped: bars 2 and 3 built in the others, none late
 *   t_fg_stale_left    a build of a new score left half-way (a scene changed at the line): the next build makes the
 *                      score whole (T6b: its subject made, its countersubject made by the first bar that needs it)
 *   t_fg_hot_edit      a Strictness turn at sixteenths 2 and 10, a BUSY turn, the leader's seed at 0 and 3 of bar 3: bar 4
 *                      the old parameters', bar 5 the new's, no carry, the precompute only for a new score (T6b, R4a:
 *                      T5b's landed in bar 4 before sixteenths 1 and 6; t_fg_edit_latency has every sixteenth)
 *   t_fg_tie           a note to the bar's end and at the next line a tie (struck once, ended after the tie), nothing
 *                      (ended at the line), another pitch (tables written by hand: ties over a line are rare, 173 of
 *                      963,970 notes in 3,000 scores x 16 bars)
 *   t_fg_voice_set_stored  voice 3 baked: the voice set and every other voice's notes unchanged
 *   t_fg_collision     compose, tracks 1 and 5: track 5 plays nothing, refused once (gen_disp); 3 and 6 (voices 2 and 1):
 *                      both play, track 3 leads (its seed the theme's)
 *   t_fg_bar0_compose  compose, the fugue chosen on track 2 in bar 7 (before and after its sixteenth 1): bar0 8, the
 *                      exposition's bar 0 plays from bar 8 (T6b: built before its line either way)
 *   t_fg_notes_end     stop, a panic (gen release request), the player turned off, mid-note and on a tie: no note left on
 * T5b fix 1:
 *   t_fg_scene_line_compose  compose, tracks 1 and 2, scene 2 the same as scene 1, cued to bar 3's line: bar0 stays 0 and
 *                      every note is the uninterrupted fugue's (T6b: bar 3's slot kept for scene 2, the same fugue's;
 *                      T5b built it again at its line, its carry kept)
 *   t_fg_scene_off_line  a machine scene changed off a line (SCENE_NOW: seq_set_scene mid-bar 3; SCENE_END at track 1's
 *                      24-sixteenth span: mid-bar 1) and, the reference, cued to the bar: the new scene's fugue bar 0
 *                      plays from the next line (fug_t.l0), its part bar silent
 * Fugue Task 6 (the harmony hook, FOLLOW, the view):
 *   t_fg_harmony_drives  FOLLOW 1 (D major): at each half-bar the conductor holds the harmonisation's chord (its pitch
 *                      classes, root and quality: brain_q), and a step track 5 routed to the chords (TP_BRAIN harmony)
 *                      plays a tone of it
 *   t_fg_harmony_altered natural minor at Strictness 100: the subject's harmonised V (FG_CH_ALT) reaches the conductor as
 *                      G B D, its raised 7th in the word, quality major
 *   t_fg_harmony_scene   SCENE_NOW mid-bar to another fugue: the part bar takes no chord from the old scene's slot; from
 *                      the new scene's bar 0 its own chords
 *   t_fg_service_order   gen_rot forced to 0..7: the same notes (tracks 1-5) and chords
 *   t_fg_voice1_muted, t_fg_voice1_baked  the other voices' notes the same, the chords the same and moving (baked: the
 *                      hook from the table, its baked steps set no chord, not even for a follower's tick)
 *   t_fg_follow_moved    FOLLOW 5 (from the start, mid-run): the fugue's notes unchanged
 *   t_fg_leader_compose  compose on tracks 3 and 6: track 3's seed is seed[0]
 *   t_voice1_leaves      voice 1 set to Stars: seed[0] passes to track 2, a new score from the next bar, FOLLOW stays 1
 *                      (it follows Stars: no hook)
 *   t_fg_view            the view (seq_sg_view on a fugue track): the sounding slot's notes, lengths, roles, section,
 *                      bar of bars, the half-bar's chord; never torn (an "interrupt" between the reads writing the slot
 *                      being built: the same copy; the sounding one rewritten once: the second try's; on every read:
 *                      none, SGV_TORN; a line crossed between: the next bar's slot); sg_view_t still 156 B
 * Fugue T6b (the controller's CPU ruling: R1 + R2 + R4a):
 *   t_fg_r1_line         a start with a new score: at its line only the subject step and bar 0, which is the leader's
 *                      subject alone, exact (Strictness 30, 60, 100); started again with the score current: the same
 *   t_fg_cue_ahead       a scene cued to the next line by sixteenth 13: the cued scene's bar 0 built before the line (no
 *                      line build), its notes; cued in sixteenth 15: R1's two slices at the line
 *   t_fg_scene_now_build SCENE_NOW mid-bar: the new scene's bar 0 built from the change on (no line build), the part bar
 *                      silent
 *   t_fg_pipeline        bar B built in bars B - 2 and B - 1 (begun two bars ahead), one slice a sixteenth, three slots,
 *                      the oracle's notes
 *   t_fg_edit_latency    5 edits (a Strictness band, ALGO, BUSY, the leader's seed, another seed) in each of bar 3's 16
 *                      sixteenths: heard from bar 5, the second line, never later
 * Fugue Task 7 (the cycle, the da capo, the articulation, the form's walk):
 *   t_fg_cycle_plays     an exposition, a cycle and what follows it (a da capo's exposition, a continued cycle) heard as
 *                      the pure core's build
 *   t_fg_articulation    an entry's notes +8 velocity at Strictness 50 and over, none below; gates 95 % / 75 % after a leap
 *   t_fg_form_walk       a fugue bar 12,000 (a jump): the walk FG_WALK sections a slice, a late line holds the chord, the
 *                      first bar built the pure core's
 * Fugue T7 fix 1 (the review's findings 1 and 5):
 *   t_fg_late_walk       a new score far into a fugue (fugue bar 5,400 to 60,000): its walk's late lines hold after one
 *                      slice, never the bar built whole there (and fug_ensure's instructions at a line held to 1.25x the
 *                      steady sixteenth's, where the CPU's counter is); the holds end
 *   t_fg_song_edit       song mode, two compose scenes in two keys a bar each: an edit at the last sixteenth before a
 *                      line changes nothing until the line after (no line build, nothing late), then is heard
 * Fugue T7d (the T7 fix 1 re-review's Minors):
 *   t_fg_cue_late_walk   song mode, two compose scenes in two keys, the fugue's bar 0 thousands of bars back: the cue
 *                      lane's walk of the next scene's score is behind at the line it lands at; its wk goes with it, so
 *                      that line runs one slice and holds, never the bar built whole there; lane 1's wk cleared
 * Fugue Task 12 (NEW THEME, the keep-theme black key, a development scene's start):
 *   t_new_theme_restart  NEW THEME mid-bar (sixteenths 2, 9, 15; a development scene too): the next line is the new
 *                      score's fugue bar 0 (fug_t.l0, the interrupt's), the first entrant alone with the new subject,
 *                      then the new score's bars; sc_bar (tracks 5-8's count) not reset; built ahead by the cue lane
 *                      (not late) unless posted at sixteenth 15 (R1's two slices at the line); the undo (old seeds and
 *                      ENTRY, no request): the old score's bars from the second line, no restart
 *   t_new_theme_isr_race the seeds written in two halves with the interrupt's sixteenth (and bar 4's line) between, then
 *                      the request (posted twice once): the main loop's call writes nothing in fug_t; l0 changes once,
 *                      to the line after the request; the new score's notes from there
 *   t_black_keep_theme   a black key's scene in fugue mode (mach_scene_new): the subject kept (seed[0]), voices 2-4 fresh,
 *                      ENTRY development; cued, its cycle from its bar 0 with every voice in its first bar; in song mode
 *                      as ever (fresh seeds, ENTRY kept)
 *   t_dev_cue_early      that scene cued at sixteenths 0, 3, 6: its bar 0 built in the bar before by the cue lane, one
 *                      slice a sixteenth at most, none at the line, the score not made again (taken from lane 0's)
 *   t_dev_cue_late       cued at 8, 11, 13, 14, 15: two slices a sixteenth at most before the line, the rest at the line;
 *                      the bar complete there (the slices at the line printed; eng_bench fugue_dev the CPU gate)
 *   t_fg_song_slot_repeat  song mode, the slots scene 1 and scene 1 again (exposition; development): the second pass the
 *                      first's, bar for bar; read ahead (not late)
 *   t_song_slot_short    a looped 4-bar slot on an exposition scene: the first entrant alone with the subject at bars
 *                      0, 4 and 8 (documented)
 * Fugue T12 fix (the review's I-1, M2, M3):
 *   t_dev_cue_prep       a development scene with another theme cued after the bar's last sixteenth (the cue lane has
 *                      none): with the main loop's score made ahead (fug_cue_prep, engine_scene's) the line makes no
 *                      score step and writes nothing in fug_t from the main loop; without it, or with the cued scene's
 *                      theme edited after it (fg T13 fix M2: or its key, THEME or voice set), the line makes the score;
 *                      the notes the oracle's every time
 *   t_req_other_scene    a NEW THEME request for a scene not playing (cue S2, NEW THEME on S2, the cue cancelled) is
 *                      dropped at the line: the scene playing does not restart (l0 kept), its notes go on
 *   t_rs_line_only       song mode, the slot about to repeat the scene read ahead as a restart (the cue lane's bar 0),
 *                      then the song turned off before the line: no restart there (l0 kept), and the restart's bar is
 *                      not landed (nothing late, no slice of bar 3 at its line: lane 0's bar 3 plays, its fugue bar 3)
 *   t_take_in_place      the take (fug_take) leaves a lane's score as fg_score_step 0 and 1 run in place would, from a
 *                      score whose form walk is far on (its cache valid): every field those steps write, and the rest
 *                      as it was */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "instr_count.h"              /* (T7 fix 1, t_fg_late_walk: instr_hw) */
#include "seq.h"
#define GEN_ENG_QUAL                  /* the engine table is writable: the stub engine sits in the FUGUE row */
static void fs_snap_hook(void);       /* (Task 6 t_fg_view: an "interrupt" between the view's two reads) */
#define GEN_SNAP_HOOK() fs_snap_hook()
#include "seq.c"
#include "gen_harness.h"
#if MOD_FUGUE && FUGUE_LIVE && SONG_LIVE        /* (seq.h SEQ_FUGUE: written out, so the tests compile without it: RED) */
static int pr_n, pr_i[8192], pr_q[8192], pr_st[8192], pr_ss[8192];   /* the slices fug_slice ran: index, sixteenth,
                                              * stale, the score already the parameters' (its stamp) */
static uint32_t pr_bar[8192], pr_at[8192];   /* (and the bar it builds; the song sixteenth it ran in: T6b) */
static uint8_t pr_sc[8192];           /* (the scene it builds for: T6b) */
static uint8_t pr_ln[8192];           /* (its lane: 1 the cue lane's, fix 1) */
static void fg_probe(const seq_t *s, const fug_ln_t *L, int i, int q)
{
    if (pr_n < 8192)
        pr_i[pr_n] = i, pr_q[pr_n] = q, pr_st[pr_n] = L->stale, pr_bar[pr_n] = L->bb - 1u,
        pr_ss[pr_n] = L->sc.stamp == fg_stamp(&L->par, 0), pr_at[pr_n] = s->step_tick - 1u,
        pr_sc[pr_n] = L->bsc, pr_ln[pr_n] = L == &s->fug.ln[1];
    pr_n++;
}
#define FUG_TRACE(s, L, i, q) fg_probe(s, L, i, q)
#include "fugue_glue.c"
#endif

#if !MOD_FUGUE
int main(void)
{
    printf("gen_fugue: skipped (no fugue module in this build)\n");
    return 0;
}
#else
#define LIVE (FUGUE_LIVE && SONG_LIVE)
static int fc_n, fc_bad, fc_rel, fc_trk = -1;
static uint32_t fc_s[4096];
static void fc_call(seq_t *s, int t, const seq_sink_t *o)
{
    (void)o;
    fc_bad += s->gt[t].k != 0 || (fc_trk >= 0 && t != fc_trk);
    if (fc_n < 4096)
        fc_s[fc_n] = s->gt[t].s;
    fc_n++;
}
static void fc_release(seq_t *s, int t)
{
    (void)s;
    (void)t;
    fc_rel++;
}
static void fc_reset(int t)
{
    tg_reset();
    GEN_ENG[PL_FUGUE - PL_STARS] = (gen_eng_t){gen_stub_compile, gen_stub_init, fc_call, fc_release, 0};
    fc_n = fc_bad = fc_rel = 0;
    fc_trk = t;
}
/* the calls landed on consecutive sixteenths from the first, once each */
static int fc_consecutive(void)
{
    for (int i = 1; i < fc_n && i < 4096; i++)
        if (fc_s[i] != fc_s[0] + (uint32_t)i)
            return 0;
    return 1;
}

static void t_fg_plp(void)
{
    tg_cur = "fg_plp";
    TG_CHECK(PL_FUGUE == 13 && NPL == 14 && GEN_ENG_N == 8 && PL_FUGUE - PL_STARS == 7);
    TG_CHECK(plp_is_gen(PL_FUGUE) && plp_runs(PL_FUGUE) && plp_direct(PL_FUGUE));
    TG_CHECK(plp_eff(PLK_KIT, PL_FUGUE) == PL_OFF && plp_eff(PLK_AUX, PL_FUGUE) == PL_OFF);
    TG_CHECK(!plp_selectable(PLK_KIT, PL_FUGUE) && !plp_selectable(PLK_AUX, PL_FUGUE));
    TG_CHECK(plp_load(PLK_KIT, PL_FUGUE) == PL_OFF);
    TG_CHECK(plp_kit_step(PL_GROOVE, 1) == PL_GROOVE);             /* (a kit's K1 stops at the Groove) */
    TG_CHECK(plp_eff(PLK_SYNTH, PL_FUGUE + NPL) == plp_eff(PLK_SYNTH, PL_FUGUE));   /* (any byte modulo NPL) */
#if LIVE
    TG_CHECK(plp_eff(PLK_SYNTH, PL_FUGUE) == PL_FUGUE);
    TG_CHECK(plp_selectable(PLK_SYNTH, PL_FUGUE) && plp_load(PLK_SYNTH, PL_FUGUE) == PL_FUGUE);
    TG_CHECK(plp_n(PLK_SYNTH, PL_FUGUE) == 2 && plp_slot(PLK_SYNTH, PL_FUGUE, 2) == PLS_P1);
    TG_CHECK(plp_on_grid(PL_FUGUE));
    TG_CHECK(plp_preset(PLK_SYNTH, PL_FUGUE, PLS_P1) == PLP_GEN && plp_tp_rule(PLK_SYNTH, PL_FUGUE, PLS_P2, 1) == PLR_NONE);
    TG_CHECK(plp_synth_step(PL_CHORDS, 1) == PL_FUGUE && plp_synth_step(PL_FUGUE, 1) == PL_FUGUE);
    TG_CHECK(plp_synth_step(PL_FUGUE, -1) == PL_CHORDS);
#else
    TG_CHECK(plp_eff(PLK_SYNTH, PL_FUGUE) == PL_OFF && plp_eff(PLK_SYNTH, PL_CHORDS) == PL_CHORDS);
    TG_CHECK(!plp_selectable(PLK_SYNTH, PL_FUGUE) && plp_load(PLK_SYNTH, PL_FUGUE) == PL_OFF);
    TG_CHECK(plp_n(PLK_SYNTH, PL_FUGUE) == 1 && !plp_on_grid(PL_FUGUE));
    TG_CHECK(plp_synth_step(PL_CHORDS, 1) == PL_CHORDS);
#endif
    printf("ok %s\n", tg_cur);
}

static void t_fg_kit_off(void)
{
    tg_cur = "fg_kit_off";
    fc_reset(-1);
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;              /* track 1 a kit, track 2 a synth: both 13 */
    tg_par[0][TP_PLAYER] = PL_FUGUE;
    tg_par[1][TP_PLAYER] = PL_FUGUE;
    TG_CHECK(gen_eff(&tg_S, 0) == PL_OFF);
    TG_CHECK(gen_eff(&tg_S, 1) == (LIVE ? PL_FUGUE : PL_OFF));
    fc_trk = 1;
    tg_start();
    tg_run_blocks(16u * TG_L16);
    TG_CHECK(fc_bad == 0 && (LIVE ? fc_n >= 15 : fc_n == 0));
    tg_stop();
    fc_reset(-1);                                    /* a machine scene's 13 on the kit (track 1) and on the synth (track 2) */
    tg_par[0][TP_ENGINE] = EG_DRUMLINE;
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.sc[0].used = 1;
    tg_P.scene[0].used = 1;
    tg_P.mach.sc[0].trk[0].pl = MACH_PL_FUGUE;
    tg_P.mach.sc[0].trk[1].pl = MACH_PL_FUGUE;
    for (int t = 0; t < MACH_NTRK; t++)
        tg_P.mach.sc[0].trk[t].speed = MACH_SPEED_DEF;
    TG_CHECK(gen_eff(&tg_S, 0) == PL_OFF);
    TG_CHECK(gen_eff(&tg_S, 1) == (LIVE ? PL_FUGUE : PL_OFF));
    fc_trk = 1;
    tg_start();
    tg_run_blocks(16u * TG_L16);
    TG_CHECK(fc_bad == 0 && (LIVE ? fc_n >= 15 : fc_n == 0));
    printf("ok %s (%d calls)\n", tg_cur, fc_n);
}

#if LIVE
static void t_fg_due(void)
{
    tg_cur = "fg_due";
    fc_reset(1);
    tg_par[1][TP_PLAYER] = PL_FUGUE;
    tg_start();
    tg_run_blocks(64u * TG_L16 + TG_L16 / 2);        /* (64 sixteenths and half of the next: its tick 0 served) */
    TG_CHECK(fc_bad == 0 && fc_consecutive());
    TG_CHECK(fc_n == 65 && fc_s[0] == 0);
    printf("ok %s (%d calls, sixteenths %u..%u)\n", tg_cur, fc_n, (unsigned)fc_s[0], (unsigned)fc_s[fc_n - 1]);
}

static void t_fg_on_grid(void)
{
    tg_cur = "fg_on_grid";
    fc_reset(1);
    tg_start();
    tg_run_blocks(4u * TG_L16 + TG_L16 / 3);         /* (mid-bar, a third into sixteenth 4) */
    tg_par[1][TP_PLAYER] = PL_FUGUE;
    tg_run_blocks(TG_L16 / 3);
    TG_CHECK(fc_n == 0 && tg_S.gen[1].fire_now == 0);   /* (no call off its grid) */
    tg_run_blocks(TG_L16 / 2);                       /* (past sixteenth 5's tick 0) */
    TG_CHECK(fc_n == 1 && fc_bad == 0 && fc_s[0] == 5);
    seq_gen_restart(&tg_S, 1, 1);                    /* a PRESET (an immediate call asked) mid-sixteenth */
    tg_run_blocks(TG_L16 / 4);
    TG_CHECK(fc_n == 1 && tg_S.gen[1].fire_now == 0);
    tg_run_blocks(TG_L16);
    TG_CHECK(fc_n == 2 && fc_bad == 0 && fc_s[1] == 6);
    printf("ok %s\n", tg_cur);
}

static void t_fg_release(void)
{
    tg_cur = "fg_release";
    fc_reset(1);
    tg_par[1][TP_PLAYER] = PL_FUGUE;
    tg_start();
    tg_run_blocks(4u * TG_L16);
    TG_CHECK(tg_S.gen[1].pl == PL_FUGUE && fc_n > 0);
    int r = fc_rel;
    seq_gen_release(&tg_S, 1);                       /* (a mute's, a panic's: the track's generator notes go) */
    tg_run_blocks(TG_L16);
    TG_CHECK(fc_rel > r);
    r = fc_rel;
    tg_par[1][TP_PLAYER] = PL_OFF;                   /* (the player turned off: its notes go) */
    tg_run_blocks(TG_L16);
    TG_CHECK(fc_rel > r);
    printf("ok %s\n", tg_cur);
}
#endif

static void t_busy_clamp(void)
{
    static const int WANT[6] = {2, 1, 2, 3, 2, 2};
    mach_trk_t m;
    int lo, hi;
    tg_cur = "busy_clamp";
    memset(&m, 0, sizeof m);
    m.pl = MACH_PL_FUGUE;
    for (int sp = 0; sp < 6; sp++) {
        m.speed = (uint8_t)sp;
        TG_CHECK(mach_busy(&m) == WANT[sp]);
    }
    fc_reset(-1);                                    /* a song scene (Groove, Bass, Chords, the arp) whose track 2 becomes the
                                                      * fugue at 1/4x and at 4x: mid */
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.sc[0].used = 1;
    tg_P.mach.sc[0].trk[0].pl = MACH_PL_GROOVE;
    tg_P.mach.sc[0].trk[1].pl = MACH_PL_BASS;
    tg_P.mach.sc[0].trk[2].pl = MACH_PL_CHORDS;
    tg_P.mach.sc[0].trk[3].pl = MACH_PL_ARP;
    for (int sp = 0; sp <= 4; sp += 4) {
        tg_P.mach.sc[0].trk[1].speed = (uint8_t)sp;
        tg_P.mach.sc[0].trk[1].pl = MACH_PL_FUGUE;
        TG_CHECK(mach_busy(gen_mtrk(&tg_S, 1)) == 2);
    }
    mach_speed_range(MACH_PL_FUGUE, &lo, &hi);
    TG_CHECK(lo == 1 && hi == 3 && mach_has_entropy(MACH_PL_FUGUE) && mach_cycle_steps(MACH_PL_FUGUE, 1, 2, 16) == 64);
    printf("ok %s\n", tg_cur);
}

#if MOD_SONG && SONG_LIVE
static void t_speed_byte_guard(void)
{
    gen_grv_t gv;
    gen_bas_t bv;
    gen_chd_t cv;
    uint32_t sg[2][4];
    int fq[2][3];
    tg_cur = "speed_byte_guard";
    fc_reset(-1);
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.sc[0].used = 1;
    tg_P.scene[0].used = 1;
    tg_P.mach.sc[0].style = ST_HIPHOP;
    tg_P.mach.sc[0].trk[0].pl = MACH_PL_FUGUE;       /* the soprano; Bass, Chords and a Groove on voices 2-4 */
    tg_P.mach.sc[0].trk[1].pl = MACH_PL_BASS;
    tg_P.mach.sc[0].trk[2].pl = MACH_PL_CHORDS;
    tg_P.mach.sc[0].trk[3].pl = MACH_PL_GROOVE;
    for (int t = 0; t < MACH_NTRK; t++)
        tg_P.mach.sc[0].trk[t].speed = MACH_SPEED_DEF;
    for (int i = 0; i < 2; i++) {
        tg_P.mach.sc[0].trk[0].speed = (uint8_t)(i ? 3 : 1);   /* BUSY low, high */
        bas_par(&tg_S, 1, &bv);
        chd_par(&tg_S, 2, &cv);
        grv_par(&tg_S, 3, &gv);
        fq[i][0] = bv.fq2, fq[i][1] = cv.fq2, fq[i][2] = gv.fq2;
        for (int t = 0; t < 4; t++)
            sg[i][t] = gen_sig(&tg_S, t, t == 3);
    }
    for (int k = 0; k < 3; k++)
        TG_CHECK(fq[0][k] == mach_speed_q2(MACH_SPEED_DEF) && fq[1][k] == fq[0][k]);
    for (int t = 1; t < 4; t++)
        TG_CHECK(sg[0][t] == sg[1][t]);
    tg_P.mach.sc[0].trk[0].pl = MACH_PL_GROOVE;      /* (a Groove on track 1: its speed is the family's tempo, as before) */
    tg_P.mach.sc[0].trk[0].speed = 3;
    chd_par(&tg_S, 2, &cv);
    TG_CHECK(cv.fq2 == mach_speed_q2(3));
    printf("ok %s\n", tg_cur);
}
/* a baked fugue voice as the FOLLOW source (fol_span_step: a machine scene's FOLLOW steps set the chords a span at a time):
 * its speed byte is BUSY, so its span is half a bar (8 sixteenths) at every BUSY; a Bass's is its speed's (32 at 1/2x) */
static void t_fol_span_fugue(void)
{
    tg_cur = "fol_span_fugue";
    fc_reset(-1);
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.sc[0].used = 1;
    tg_P.scene[0].used = 1;
    for (int i = 0; i < 4; i++) {
        tg_P.mach.sc[0].trk[0].pl = (uint8_t)(i < 3 ? MACH_PL_FUGUE : MACH_PL_BASS);
        tg_P.mach.sc[0].trk[0].speed = (uint8_t)(i < 3 ? i + 1 : 1);   /* BUSY low, mid, high; the Bass at 1/2x */
        tg_S.sc_bar = 0;
        tg_S.step_tick = 9;                          /* (sixteenth 8 of the scene's first bar) */
        tg_S.fol_span = 0;
        fol_span_step(&tg_S, 0, tpat(&tg_S, 0), 0);
        TG_CHECK(tg_S.fol_span == (i < 3 ? 2 : 1));  /* (8 / 8 + 1; 8 / 32 + 1) */
    }
    printf("ok %s\n", tg_cur);
}
#endif

#if LIVE
/* ---- fugue Task 5b: the real row, the glue ---- */
#define FS_NB 16                      /* bars a test plays at most (Task 7: 12 -> 16, an exposition and a cycle at L 1) */
static gen_eng_t fs_row;              /* the FUGUE row as seq.c has it (the Task 5a tests plug a stub in) */
static fg_score_t fs_sc;
static fg_bar_t fs_ob[FS_NB];         /* the oracle's bars */
static uint8_t fs_h[NTRK][FS_NB * 16];   /* the onsets heard: track, song sixteenth (0 none, 0xFF two) */
static void fs_reset(void)
{
    tg_reset();
    GEN_ENG[PL_FUGUE - PL_STARS] = fs_row;
    pr_n = 0;
}
/* a machine scene (scene 1, fugue mode) with the fugue on tracks (bit t, 1-4), BUSY busy, entropy ent, seeds 1000 + 37 t */
static void fs_scene(unsigned tracks, int busy, int ent)
{
    fs_reset();
    tg_P.mach.ver = MACH_VER;
    tg_P.mach.mode = MODE_FUGUE;
    tg_P.mach.sc[0].used = 1;
    tg_P.scene[0].used = 1;
    for (int t = 0; t < MACH_NTRK; t++) {
        mach_trk_t *m = &tg_P.mach.sc[0].trk[t];
        m->pl = (uint8_t)(tracks >> t & 1u ? MACH_PL_FUGUE : MACH_PL_OFF);
        m->speed = (uint8_t)busy, m->entropy = (uint8_t)ent, m->seed = (uint16_t)(1000 + 37 * t);
    }
}
/* the oracle's parameters: machine scene scn's (written out from the glue's rules), or compose's from the records */
static void fs_par_of(fg_par_t *p, unsigned tracks, int scn)
{
    const mach_sc_t *c = mach_scene(&tg_P.mach, scn) ? &tg_P.mach.sc[scn] : 0;
    int lead = -1;
    memset(p, 0, sizeof *p);
    for (int t = 0; t < NTRK; t++) {
        gen_t g;
        int v = t & 3;
        if (!(tracks >> t & 1u))
            continue;
        gen_load(&tg_P, t, GK_FUGUE, 0, &g);
        lead = lead < 0 ? t : lead;
        p->vmask |= (uint8_t)(1u << v), p->nvoice++;
        const mach_sc_t *m = t < MACH_NTRK ? c : 0;   /* (T11b fix M1: a machine scene's tracks 5-8 their records') */
        p->seed[v] = m ? m->trk[t].seed : g.fg.seed;
        p->busy[v] = (uint8_t)(m ? mach_busy(&m->trk[t]) : g.fg.busy ? g.fg.busy : 2);
        p->ent[v] = m ? m->trk[t].entropy : g.fg.ent;
        p->oct[v] = (int8_t)gen_fg_oct(&g.fg);
        if (t == lead) {
            p->L = g.fg.theme;
            p->strict = (uint8_t)(m ? mach_strict(m) : gen_fg_strict(&g.fg));
            p->dev = (uint8_t)(m ? mach_entry_dev(m) : 0);
        }
    }
    p->seed[0] = p->seed[lead & 3], p->lead = (uint8_t)(lead & 3);   /* (T8 fix 1: the S16 trigger's voice) */
    p->key = (uint8_t)(tg_S.brain_key % 12), p->scale = tg_S.brain_scale;
}
static void fs_par(fg_par_t *p, unsigned tracks) { fs_par_of(p, tracks, 0); }
/* the oracle: the whole build, bars 0 .. nb - 1 in a row */
static void fs_oracle(const fg_par_t *p, int nb)
{
    memset(&fs_sc, 0x6B, sizeof fs_sc);
    fg_score_init(&fs_sc, p);
    for (int b = 0; b < nb; b++)
        fg_bar(&fs_sc, p, b, &fs_ob[b]);
}
/* the oracle after an edit: bars 0 .. fb - 1 with p0, then from bar fb on with p and no carry into fb (score: a new score
 * from p, else the same) */
static void fs_oracle_edit(const fg_par_t *p0, const fg_par_t *p, int fb, int score)
{
    fs_oracle(p0, fb);
    if (score)
        fg_score_init(&fs_sc, p);
    for (int v = 0; v < 4; v++)
        fs_sc.last[v] = 0, fs_sc.ob[v] = 0;
    for (int b = fb; b < FS_NB; b++)
        fg_bar(&fs_sc, p, b, &fs_ob[b]);
}
/* a build with a new score left half-way (a scene changed at the line) is no score: the next build makes it whole */
static void t_fg_stale_left(void)
{
    fg_par_t p;
    tg_cur = "fg_stale_left";
    fs_scene(15, 2, 20);
    tg_P.mach.sc[1] = tg_P.mach.sc[0];               /* scene 2: the same fugue */
    tg_P.scene[1] = tg_P.scene[0];
    tg_start();
    tg_stop();
    fug_reset(&tg_S);
    tg_S.sc_bar = 0;
    fug_ensure(&tg_S, 0, 0);
    for (int sc = 0; sc < 2; sc++)
        tg_P.mach.sc[sc].trk[0].seed = 999;           /* a new score ... */
    fug_ensure(&tg_S, 0, 1);                          /* ... begun: its subject (T6b: no countersubject yet, the first
                                                       * bar that needs it makes it) */
    TG_CHECK(tg_S.fug.ln[0].stale && tg_S.fug.ln[0].sk == FG_SC_SUBJ && tg_S.fug.ln[0].bb == 2);
    tg_S.scene = 1;                                   /* song bar 3's line in scene 2 (its first whole bar 0, fug_t.l0: its
                                                       * bar 3, a countersubject's): built there */
    fug_ensure(&tg_S, 3, 0);
    TG_CHECK(tg_S.fug.tb[0] == 4 && tg_S.fug.tsc[0] == 1 && tg_S.fug.ln[0].fb == 3 && tg_S.fug.ln[0].sk == FG_SC_STEPS);
    fs_par(&p, 15);
    fs_oracle_edit(&p, &p, 3, 1);                     /* (the new score's bar 3, no carry) */
    TG_CHECK(fs_ob[3].role[0] == FG_RO_CS || fs_ob[3].role[1] == FG_RO_CS || fs_ob[3].role[2] == FG_RO_CS ||
             fs_ob[3].role[3] == FG_RO_CS);
    TG_CHECK(!memcmp(&tg_S.fug.tab[0], &fs_ob[3], sizeof fs_ob[3]));   /* (T6b: bar 3 in slot 3 % 3) */
    printf("ok %s\n", tg_cur);
}
/* the transport run on to the middle of song sixteenth six */
static void fs_to(uint32_t six)
{
    uint32_t at = (uint32_t)((uint64_t)six * 11025u / 2u + TG_L16 / 2u);
    if (at > tg_now)
        tg_run_blocks(at - tg_now);
}
static uint32_t fs_six(uint32_t t) { return (uint32_t)((2ull * t + TG_L16) / 11025u); }   /* a sample's sixteenth (nearest) */
static void fs_heard(void)
{
    memset(fs_h, 0, sizeof fs_h);
    for (int i = 0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_ON && tg_ev[i].trk >= 0 && tg_ev[i].trk < NTRK) {
            uint32_t x = fs_six(tg_ev[i].t);
            if (x < FS_NB * 16u)
                fs_h[tg_ev[i].trk][x] = fs_h[tg_ev[i].trk][x] ? 0xFF : (uint8_t)tg_ev[i].a;
        }
}
/* the onset the oracle's bar b (fugue bar fb) has for voice v at sixteenth k: 0 none or a tie */
static int fs_on(const fg_bar_t *b, int v, int k) { int x = b->note[v][k]; return x & FG_TIE ? 0 : x; }
/* track t heard exactly the oracle's voice t & 3 over song bars b0 .. b1 - 1, fugue bar = song bar - d; its count */
static int fs_match(int t, int b0, int b1, int d, const char *what)
{
    int n = 0, bad = 0;
    for (int b = b0; b < b1; b++)
        for (int k = 0; k < 16; k++) {
            int want = fs_on(&fs_ob[b - d], t & 3, k), got = fs_h[t][16 * b + k];
            n += want != 0;
            if (want != got && bad++ < 4)
                printf("  %s: track %d bar %d sixteenth %d: heard %d, the table %d\n", what, t + 1, b, k, got, want);
        }
    TG_CHECK(!bad);
    return n;
}
/* every note of track t ended (an off for each on, the tag's) */
static int fs_balanced(int t) { return tg_count(E_ON, t) == tg_count(E_OFF, t); }

static void t_fg_plays_table(void)
{
    fg_par_t p, q;
    unsigned cl;
    uint32_t h = 2166136261u;
    int n = 0, ties = 0, durs = 0;
    tg_cur = "fg_plays_table";
    fs_scene(15, 2, 20);
    tg_start();
    fs_to(8 * 16);
    TG_CHECK(fug_read(&tg_S, tg_S.scene, &q, &cl) == 15 && !cl);
    fs_par(&p, 15);
    TG_CHECK(!memcmp(&p, &q, sizeof p));               /* (the glue's reading of the scene is the oracle's) */
    fs_oracle(&p, 9);
    fs_heard();
    for (int t = 0; t < 4; t++)
        n += fs_match(t, 0, 8, 0, tg_cur);
    for (int t = 0; t < 4; t++)                       /* the golden: every onset, track, sixteenth, pitch */
        for (int x = 0; x < 8 * 16; x++)
            if (fs_h[t][x])
                h = (h ^ ((uint32_t)t << 16 | (uint32_t)x << 8 | fs_h[t][x])) * 16777619u;
    for (int i = 0; i < tg_nev; i++) {                /* each note's length: its own, and a tie's over the line */
        tg_ev_t *e = &tg_ev[i];
        uint32_t x = fs_six(e->t);
        int b = (int)(x >> 4), k = (int)(x & 15u), len, j;
        if (e->kind != E_ON || e->trk >= 4 || b >= 7)
            continue;
        int bb = b, l, kk = k, gt;                    /* (Task 7, re-pinned: the articulation, fugue_glue.c fug_gate:
                                                       * the last segment's gate 95 % of its length, 75 % after a leap;
                                                       * to the bar's end its whole length, the line ending it) */
        len = l = fs_ob[b].len[e->trk][k];
        for (; kk + l == 16 && bb + 1 < 9 && fs_ob[bb + 1].note[e->trk][0] == (FG_TIE | e->a);)
            bb++, kk = 0, l = fs_ob[bb].len[e->trk][0], len += l, ties++;
        gt = kk + l >= 16 ? l * GEN_TICKS : fug_gate(&fs_ob[bb], e->trk, kk, l);
        for (j = i + 1; j < tg_nev && !(tg_ev[j].kind == E_OFF && tg_ev[j].trk == e->trk); j++)
            ;
        TG_CHECK(j < tg_nev && tg_ev[j].tag == TAG_GEN);
        int64_t d = (int64_t)tg_ev[j].t - (int64_t)e->t - ((int64_t)(len - l) * GEN_TICKS + gt) * 11025 / 2 / GEN_TICKS;
        if (tg_abs64(d) > 2 * TG_L16 / GEN_TICKS && durs++ < 4)
            printf("  note on track %d bar %d sixteenth %d: %lld samples off its length %d\n", e->trk + 1, b, k,
                   (long long)d, len);
    }
    TG_CHECK(!durs);
    tg_stop();
    for (int t = 0; t < 4; t++)
        TG_CHECK(fs_balanced(t));
    printf("ok %s (%d onsets, %d ties, golden %08x)\n", tg_cur, n, ties, (unsigned)h);
#ifdef FG_PLAY_GOLDEN
    TG_CHECK(h == FG_PLAY_GOLDEN);
#endif
}

/* the slices of the builds of song bar B (fugue T6b, R4a: all in bars B - 2 and B - 1, none at B's own line; T5b's was
 * each slice i at sixteenth i + 1 of bar B - 1); stale: one of them made a new score (the first such slice the score's
 * subject step, the score not yet the parameters' then) */
static int fs_slices_of(uint32_t B, int *stale)
{
    int n = 0, ok = 1;
    *stale = 0;
    for (int j = 0; j < pr_n && j < 8192; j++)
        if (pr_bar[j] == B) {
            uint32_t at = pr_at[j] >> 4;
            ok &= at + 2u >= B && at < B;
            if (pr_st[j] && !*stale)                  /* (a new score: not made before its first slice) */
                ok &= pr_i[j] == 0 && !pr_ss[j];
            *stale |= pr_st[j];
            n++;
        }
    return ok && n > 0;
}
static void t_fg_slices(void)
{
    fg_par_t p0, p;
    int st;
    tg_cur = "fg_slices";
    fs_scene(15, 2, 20);
    tg_start();
    fs_to(3 * 16);                                    /* (bars 0-2) */
    TG_CHECK(tg_S.fug.late == 1);                     /* (bar 0 built at the start's line) */
    for (uint32_t B = 1; B <= 3; B++) {
        TG_CHECK(fs_slices_of(B, &st));
        TG_CHECK(st == 0);                            /* (the score as it was: no precompute) */
    }
    fs_par(&p0, 15);
    tg_P.mach.sc[0].trk[0].seed = 4321;               /* the leader's seed, in bar 3 before its sixteenth 1: a new score */
    fs_to(7 * 16 + 1);
    TG_CHECK(fs_slices_of(4, &st) && st == 0);        /* (T6b, R4a: bar 4, the next line's, keeps the score it had) */
    TG_CHECK(fs_slices_of(5, &st) && st == 1);        /* (bar 5, the second line's: built again, from the new score) */
    TG_CHECK(fs_slices_of(6, &st) && st == 0);
    TG_CHECK(tg_S.fug.late == 1);
    fs_par(&p, 15);
    fs_oracle_edit(&p0, &p, 5, 1);                   /* (bars 0-4 the old score's, then the new from bar 5, no carry) */
    fs_heard();
    for (int t = 0; t < 4; t++)
        fs_match(t, 0, 7, 0, "the new score from bar 5");
    tg_stop();                                        /* a start from the top again: the table from its first line */
    tg_nev = 0;
    tg_start();
    fs_to(2 * 16);
    TG_CHECK(tg_S.fug.late == 1);
    fs_oracle(&p, 2);
    fs_heard();
    for (int t = 0; t < 4; t++)
        fs_match(t, 0, 2, 0, "started again");
    printf("ok %s\n", tg_cur);
}

/* voices 1-3 baked, voice 4 live, on the internal or the external clock */
static void fs_baked(int ext)
{
    fg_par_t p;
    int st, n;
    fs_scene(15, 3, 20);
    for (int t = 0; t < 3; t++)
        tg_P.mach.sc[0].trk[t].baked = 1;             /* (the scene's pattern 1: empty; the stored player stays 13) */
    TG_CHECK(gen_eff(&tg_S, 0) == PL_OFF && gen_eff(&tg_S, 3) == PL_FUGUE && seq_fg_stored(&tg_S, 0));
    if (ext) {
        tg_S.clock = SEQ_CLK_RECEIVE;
        seq_ext_clock(&tg_S);
    }
    tg_start();
    if (ext) {
        TG_CHECK(tg_S.ext == 1);
        for (int i = 1; i <= 6 * 16 * 6 + 3; i++) {   /* 120 BPM: six pulses a sixteenth, 918.75 samples apart */
            tg_run_blocks((i & 3) ? 919u : 918u);
            seq_ext_clock(&tg_S);
            tg_step_once(0);
        }
    } else
        fs_to(6 * 16 + 1);
    for (uint32_t B = 1; B <= 6; B++)
        TG_CHECK(fs_slices_of(B, &st) && !st);
    TG_CHECK(tg_S.fug.tb[0] == 7 && tg_S.fug.tb[1] == 8);   /* (T6b: bar 6 sounding, bar 7 built ahead: slots 0, 1) */
    TG_CHECK(tg_S.fug.late == 1 && tg_S.fug.ln[0].vm == 15);
    TG_CHECK(tg_S.fug.tab[0].placed == 15 && tg_S.fug.tab[1].placed == 15);
    fs_par(&p, 15);
    fs_oracle(&p, 6);
    fs_heard();
    n = fs_match(3, 0, 6, 0, ext ? "voice 4, external clock" : "voice 4");
    TG_CHECK(n > 0 && !tg_count(E_ON, 0) && !tg_count(E_ON, 1) && !tg_count(E_ON, 2));
}
static void t_fg_slices_voice1_baked(void)
{
    tg_cur = "fg_slices_voice1_baked";
    fs_baked(0);
    printf("ok %s\n", tg_cur);
}
static void t_fg_slices_all_but_one_baked(void)
{
    tg_cur = "fg_slices_all_but_one_baked";
    fs_baked(1);
    printf("ok %s (external clock)\n", tg_cur);
}

static void t_fg_late_slice(void)
{
    fg_par_t p;
    tg_cur = "fg_late_slice";
    fs_scene(15, 2, 20);
    tg_start();
    tg_stop();
    fug_reset(&tg_S);
    tg_S.sc_bar = 0;
    fug_ensure(&tg_S, 0, 0);                          /* bar 0 at its line: built there */
    TG_CHECK(tg_S.fug.late == 1 && tg_S.fug.tb[0] == 1);
    tg_S.sc_bar = 1;                                  /* (T6b: every sixteenth of bar 0 skipped; a pipelined build is
                                                       * short, three skipped no longer leave it unfinished) */
    fug_ensure(&tg_S, 1, 0);
    TG_CHECK(tg_S.fug.late == 2 && tg_S.fug.tb[1] == 2 && !tg_S.fug.ln[0].bb);
    for (int q = 1; q < 16; q++)
        if (q < 9 || q > 11)                          /* (sixteenths 9-11 skipped: bars 2 and 3 built in the others) */
            fug_ensure(&tg_S, 1, q);
    fs_par(&p, 15);
    fs_oracle(&p, 4);
    TG_CHECK(!memcmp(&tg_S.fug.tab[1], &fs_ob[1], sizeof fs_ob[1]));   /* (before bar 2's line: bar 4 takes the slot) */
    tg_S.sc_bar = 2;
    fug_ensure(&tg_S, 2, 0);
    TG_CHECK(tg_S.fug.late == 2 && tg_S.fug.tb[2] == 3 && tg_S.fug.tb[0] == 4);
    TG_CHECK(!memcmp(&tg_S.fug.tab[2], &fs_ob[2], sizeof fs_ob[2]));
    TG_CHECK(!memcmp(&tg_S.fug.tab[0], &fs_ob[3], sizeof fs_ob[3]));
    printf("ok %s\n", tg_cur);
}

static void t_fg_hot_edit(void)
{
    fg_par_t p0, p;
    int st;
    tg_cur = "fg_hot_edit";
    for (int c = 0; c < 5; c++) {
        static const uint32_t AT[5] = {3 * 16 + 2, 3 * 16 + 10, 3 * 16 + 2, 3 * 16 + 0, 3 * 16 + 3};
        fs_scene(15, 2, 20);
        tg_P.mach.sc[0].rsv = 1 + 90;                 /* Strictness 90 */
        tg_start();
        fs_to(AT[c]);
        fs_par(&p0, 15);
        if (c < 2)
            tg_P.mach.sc[0].rsv = 1 + 30;             /* a Strictness turn (a band below 50) */
        else if (c == 2)
            tg_P.mach.sc[0].trk[1].speed = 3;         /* the alto's BUSY high */
        else
            tg_P.mach.sc[0].trk[0].seed = 777;        /* the leader's seed (before sixteenth 1; after it) */
        fs_to(7 * 16);
        fs_par(&p, 15);
        fs_heard();
        int fb = 5;                                   /* the first bar of the new (T6b, R4a: the second line's, wherever
                                                       * in bar 3 the edit: T5b's was bar 4 before sixteenths 1 and 6) */
        fs_oracle_edit(&p0, &p, fb, c >= 3);
        for (int t = 0; t < 4; t++)
            fs_match(t, 0, 7, 0, c == 0 ? "Strictness at 2" : c == 1 ? "Strictness at 10" : c == 2 ? "BUSY" :
                     c == 3 ? "seed at 0" : "seed at 3");
        for (uint32_t B = 4; B <= 6; B++)             /* (the precompute only for a new score's bar) */
            TG_CHECK(fs_slices_of(B, &st) && st == (c >= 3 && (int)B == fb));
    }
    printf("ok %s\n", tg_cur);
}

/* a note to the bar's end, then at the next line (the tables written by hand after the glue built them): c 0 a tie (one
 * strike, its end the tie's), c 1 nothing (it ends at the line), c 2 another pitch (it ends there, the next strikes),
 * c 3 the tie and a stop during it (nothing left on) */
static void t_fg_tie(void)
{
    tg_cur = "fg_tie";
    for (int c = 0; c < 4; c++) {
        fs_scene(1, 2, 20);
        tg_start();
        fs_to(16 + 5);                                /* bar 1 (its table built), before its sixteenth 12 */
        fg_bar_t *b1 = &tg_S.fug.tab[1], *b2 = &tg_S.fug.tab[2];   /* (T6b: bar b in slot b % 3) */
        TG_CHECK(tg_S.fug.tb[1] == 2);
        memset(b1->note[0], 0, 16), memset(b1->len[0], 0, 16);
        b1->note[0][12] = 70, b1->len[0][12] = 4;
        int e0 = tg_nev;
        fs_to(16 + 15);                             /* (bar 2's table built: T6b, already in bar 0) */
        TG_CHECK(tg_S.fug.tb[2] == 3);
        memset(b2->note[0], 0, 16), memset(b2->len[0], 0, 16);
        if (c == 0 || c == 3)
            b2->note[0][0] = FG_TIE | 70, b2->len[0][0] = 4;
        else if (c == 2)
            b2->note[0][0] = 72, b2->len[0][0] = 4;
        if (c == 3) {                                 /* the transport stopped on the tie */
            fs_to(2 * 16 + 2);
            TG_CHECK(tg_S.gen[0].fug.on == 70 && !fs_balanced(0));
            tg_stop();
            TG_CHECK(fs_balanced(0) && !tg_S.gen[0].fug.on);
            continue;
        }
        fs_to(2 * 16 + 10);
        int on = 0, off = 0;
        uint32_t t_on = 0, t_off = 0;
        for (int i = e0; i < tg_nev; i++)
            if (tg_ev[i].trk == 0 && tg_ev[i].kind == E_ON) {
                TG_CHECK(on || tg_ev[i].a == 70);
                t_on = on++ ? t_on : tg_ev[i].t;
            } else if (tg_ev[i].trk == 0 && tg_ev[i].kind == E_OFF && on && !off++)   /* (an off before: bar 1's note
                                                      * struck before the table was written) */
                t_off = tg_ev[i].t;
        if (on != (c == 2 ? 2 : 1) || off != on)
            printf("  case %d: %d ons, %d offs\n", c, on, off);
        TG_CHECK(on == (c == 2 ? 2 : 1) && off == on);
        TG_CHECK(fs_six(t_on) == 16 + 12 && fs_six(t_off) == (c == 0 ? 2 * 16 + 4 : 2 * 16));
    }
    printf("ok %s\n", tg_cur);
}

static void t_fg_voice_set_stored(void)
{
    fg_par_t p;
    tg_cur = "fg_voice_set_stored";
    fs_scene(15, 2, 20);
    tg_P.mach.sc[0].trk[2].baked = 1;                 /* voice 3 baked: its stored player stays 13 */
    tg_start();
    fs_to(6 * 16);
    TG_CHECK(tg_S.fug.ln[0].vm == 15 && tg_S.fug.tvm[0] == 15 && tg_S.fug.tvm[1] == 15);
    fs_par(&p, 15);
    fs_oracle(&p, 6);
    fs_heard();
    for (int t = 0; t < 4; t++)
        if (t != 2)
            fs_match(t, 0, 6, 0, tg_cur);
    TG_CHECK(!tg_count(E_ON, 2));
    printf("ok %s\n", tg_cur);
}

/* compose: the fugue's record on track t with seed sd, the player 13 */
static void fs_compose(int t, int sd)
{
    gen_t g;
    gen_defaults(&g, GK_FUGUE, 0);
    g.fg.seed = (uint16_t)sd;
    TG_CHECK(gen_store(&tg_P, t, &g) == 0);
    tg_par[t][TP_PLAYER] = PL_FUGUE;
}
static void t_fg_collision(void)
{
    fg_par_t p, q;
    unsigned cl;
    tg_cur = "fg_collision";
    fs_reset();
    fs_compose(0, 500);
    fs_compose(4, 900);                               /* track 5: voice 1 again */
    tg_start();
    fs_to(4 * 16);
    TG_CHECK(fug_read(&tg_S, tg_S.scene, &q, &cl) == 1 && cl == 16 && tg_S.fug.coll == 16);
    TG_CHECK(tg_S.gen_disp[4] == 1 && !tg_count(E_ON, 4) && tg_count(E_ON, 0) > 0);
    fs_par(&p, 1);
    TG_CHECK(!memcmp(&p, &q, sizeof p) && p.seed[0] == 500);
    fs_oracle(&p, 4);
    fs_heard();
    fs_match(0, 0, 4, 0, "tracks 1 and 5");
    fs_reset();
    fs_compose(2, 300);                               /* tracks 3 and 6: voices 3 and 2; track 3 leads */
    fs_compose(5, 600);
    tg_start();
    fs_to(4 * 16);
    TG_CHECK(fug_read(&tg_S, tg_S.scene, &q, &cl) == (1u << 2 | 1u << 5) && !cl);
    fs_par(&p, 1u << 2 | 1u << 5);
    TG_CHECK(!memcmp(&p, &q, sizeof p) && p.seed[0] == 300 && p.seed[2] == 300 && p.seed[1] == 600 && p.vmask == 6);
    fs_oracle(&p, 4);
    fs_heard();
    TG_CHECK(fs_match(2, 0, 4, 0, "track 3") > 0 && fs_match(5, 0, 4, 0, "track 6") > 0);
    printf("ok %s\n", tg_cur);
}

static void t_fg_bar0_compose(void)
{
    fg_par_t p;
    tg_cur = "fg_bar0_compose";
    for (int c = 0; c < 2; c++) {
        fs_reset();
        tg_start();
        fs_to(7 * 16 + (c ? 5 : 0));                  /* bar 7: before its sixteenth 1, and after */
        fs_compose(1, 4242);
        fs_to(11 * 16);
        TG_CHECK(tg_S.fug.bar0 == 8);
        fs_par(&p, 2);
        fs_oracle(&p, 4);
        fs_heard();
        for (int b = 0; b < 8 * 16; b++)
            TG_CHECK(!fs_h[1][b]);
        TG_CHECK(fs_match(1, 8, 11, 8, c ? "chosen after sixteenth 1" : "chosen before sixteenth 1") > 0);
        TG_CHECK(tg_S.fug.late == 0);                 /* (T6b, R2: chosen after sixteenth 1 too, bar 8 is built from the
                                                       * choice on, before its line: R1 bar 0 needs two slices) */
    }
    printf("ok %s\n", tg_cur);
}

/* compose, the same fugue in two scenes (the records are the tracks'), the scene changed at a line: the fugue goes on */
static void t_fg_scene_line_compose(void)
{
    fg_par_t p;
    int n = 0, carried = 0;
    tg_cur = "fg_scene_line_compose";
    for (int c = 0; c < 12; c++) {                    /* (seeds and lines: some with a note carried into the line) */
        uint32_t B = 2u + (uint32_t)c % 5u;
        int at[2];
        fs_reset();
        fs_compose(0, 500 + 37 * c);
        fs_compose(1, 600 + 41 * c);
        tg_P.scene[0].used = 1;
        tg_P.scene[1] = tg_P.scene[0];                /* scene 2: scene 1's patterns */
        tg_start();
        fs_to(16 * (B - 1) + 5);
        seq_cue_scene(&tg_S, 1, 0);                   /* to the next line: bar B's */
        fs_to(16 * (B - 1) + 15);
        at[0] = tg_S.scene;
        fs_to(16 * B);
        at[1] = tg_S.scene;
        fs_to(10 * 16);
        TG_CHECK(at[0] == 0 && at[1] == 1);
        TG_CHECK(tg_S.fug.bar0 == 0 && tg_S.fug.late == 1);   /* (the start's line only; T6b: bar B's slot is the same
                                                       * fugue's, its stamps, voice set and bar, kept for scene 2: T5b
                                                       * built it again there) */
        fs_par(&p, 3);
        fs_oracle(&p, 10);
        carried += fs_ob[B].last[0] || fs_ob[B].last[1];
        fs_heard();
        for (int t = 0; t < 2; t++)
            n += fs_match(t, 0, 10, 0, "the scene changed at a line");
        tg_stop();
    }
    TG_CHECK(carried >= 3);                           /* (the carry into the changed bar kept: seen, not vacuous) */
    printf("ok %s (%d onsets, %d of 12 lines with a carry)\n", tg_cur, n, carried);
}
/* a machine scene changed off a line: its fugue from its first whole bar */
static void t_fg_scene_off_line(void)
{
    tg_cur = "fg_scene_off_line";
    for (int c = 0; c < 3; c++) {
        static const char *const WHAT[3] = {"SCENE_NOW mid-bar 3", "SCENE_END mid-bar 1", "cued to bar 4's line"};
        static const uint32_t L0[3] = {4, 2, 4};       /* (the song bar of the new scene's first whole bar) */
        fg_par_t p;
        int n = 0, part = 0;
        fs_scene(15, 2, 20);
        tg_P.mach.sc[1] = tg_P.mach.sc[0];            /* scene 2: another score */
        tg_P.scene[1] = tg_P.scene[0];
        for (int t = 0; t < 4; t++)
            tg_P.mach.sc[1].trk[t].seed = (uint16_t)(7000 + 3 * c + t);
        if (c == 1)
            tg_P.pat[0][0].len = 24;                  /* (track 1's span 24: its end mid song bar 1) */
        tg_start();
        if (c == 1) {
            fs_to(16 + 2);
            seq_cue_scene(&tg_S, 1, 1);               /* to track 1's span's end: song sixteenth 24 */
            fs_to(16 + 7);
            TG_CHECK(tg_S.scene == 0);
            fs_to(16 + 8);
        } else {
            fs_to(3 * 16 + 6);
            if (c == 0)
                seq_set_scene(&tg_S, 1);              /* at once (SCENE_NOW) */
            else
                seq_cue_scene(&tg_S, 1, 0);
            fs_to(3 * 16 + 7);
        }
        TG_CHECK(tg_S.scene == (c == 2 ? 0 : 1) && (c == 2 || tg_S.sc_bar == 0));   /* (off a line: sc_bar 0 a part bar) */
        fs_to(10 * 16);
        TG_CHECK(tg_S.scene == 1 && tg_S.fug.l0 == L0[c]);
        fs_heard();
        for (int t = 0; t < 4; t++)                   /* (the part bar after the change: silent, the next line starts) */
            for (uint32_t x = c == 1 ? 16 + 8 : 3 * 16 + 7; x < 16 * L0[c] && c != 2; x++)
                part += fs_h[t][x] != 0;
        TG_CHECK(!part);
        fs_par_of(&p, 15, 1);
        fs_oracle(&p, 9);
        for (int t = 0; t < 4; t++)
            n += fs_match(t, (int)L0[c], 10, (int)L0[c], WHAT[c]);   /* (song bar L0 + i: scene 2's fugue bar i) */
        TG_CHECK(n > 0 && fs_ob[0].role[0] + fs_ob[0].role[1] + fs_ob[0].role[2] + fs_ob[0].role[3] > 0);
        tg_stop();
        if (c == 0) {                                 /* a start from the top again, in scene 2: its bar 0 at the first line */
            tg_nev = 0;
            tg_start();
            fs_to(4 * 16);
            TG_CHECK(tg_S.scene == 1 && tg_S.fug.l0 == 0);
            fs_heard();
            for (int t = 0; t < 4; t++)
                fs_match(t, 0, 4, 0, "scene 2 from the top");
            tg_stop();
        }
        printf("  %s: scene 2's bar 0 at song bar %u (%d onsets)\n", WHAT[c], (unsigned)L0[c], n);
    }
    printf("ok %s\n", tg_cur);
}

static void t_fg_notes_end(void)
{
    int tied = 0, sounding = 0;
    tg_cur = "fg_notes_end";
    for (int c = 0; c < 3; c++)
        for (uint32_t at = 37; at < 37 + 16 * 5; at += 13) {
            fs_scene(15, 2, 20);
            tg_start();
            fs_to(at);
            tg_run_blocks(TG_L16 / 3);
            for (int t = 0; t < 4; t++) {
                tied += (at & 15u) < 2 && tg_S.gen[t].fug.on &&
                        (tg_S.fug.tab[(at >> 4) % FUG_NSLOT].note[t][0] & FG_TIE);
                sounding += !fs_balanced(t);
            }
            if (c == 0)
                tg_stop();
            else if (c == 1) {
                tg_S.gen_rel_req = 15;                /* a panic */
                tg_run_blocks(256);
            } else {
                for (int t = 0; t < 4; t++)
                    tg_P.mach.sc[0].trk[t].pl = MACH_PL_OFF;   /* the player turned off */
                tg_run_blocks(TG_L16);
            }
            for (int t = 0; t < 4; t++) {
                TG_CHECK(fs_balanced(t));
                TG_CHECK(!tg_S.gen[t].fug.on || c == 2);
            }
        }
    TG_CHECK(sounding >= 3 * 12);                     /* (notes were sounding when they were ended: not a silent pass) */
    printf("ok %s (%d voices sounding at the end, %d on a tie)\n", tg_cur, sounding, tied);
}

/* ---- fugue Task 6: the harmony hook, FOLLOW, the view ---- */
/* the pitch classes of a conductor's word (bit pc) */
static unsigned fs_wpcs(uint32_t w)
{
    unsigned m = 0;
    for (int i = 0; i < 4; i++)
        if (w >> (8 * i) & 0xFFu)
            m |= 1u << ((w >> (8 * i) & 0xFFu) % 12u);
    return m;
}
/* the oracle's chord of half-bar h of bar b: its pitch classes (the key's), and its root's (-1: none) and quality */
static unsigned fs_chord(const fg_par_t *p, int b, int h, int *root, int *q)
{
    unsigned m = fg_chord_pcs(p, fs_ob[b].ch[h], 0) & 0xFFFu;
    *root = -1, *q = -1;
    for (int r = 0; r < 12; r++)
        if ((m >> r & 1u) && (m >> ((r + 7) % 12) & 1u) && (m >> ((r + 4) % 12) & 1u || m >> ((r + 3) % 12) & 1u))
            *root = r, *q = m >> ((r + 4) % 12) & 1u ? SQ_MAJ : SQ_MIN;
    return m;
}
/* FOLLOW f (0 off), the key and scale, in the BRAIN track and scene 1 */
static void fs_brain(int f, int key, int scale)
{
    tg_par[AUX_BRAIN][TP_E1] = (uint8_t)f;
    tg_par[AUX_BRAIN][TP_E2] = (uint8_t)key;
    tg_par[AUX_BRAIN][TP_E3] = (uint8_t)scale;
    for (int sc = 0; sc < 2; sc++)
        tg_P.scene[sc].brain_key = (uint8_t)key, tg_P.scene[sc].brain_scale = (uint8_t)scale;
}
/* track 5: a step on each half-bar (note 60), routed to the conductor's chords (TP_BRAIN harmony) */
static void fs_follower(void)
{
    tg_par[4][TP_BRAIN] = BM_HARMONY;
    for (int k = 0; k < 16; k += 8)
        tg_P.pat[4][0].st[k].note[0] = 60, tg_P.pat[4][0].st[k].vel = 100;
}
#define FS_HB 16                      /* half-bars a run samples (8 bars) */
static uint32_t fs_cw[FS_HB];         /* the conductor's word in each half-bar (at its first sixteenth's middle) */
static uint8_t fs_cq[FS_HB];          /* ... and brain_q */
/* the transport run over 8 bars, the conductor sampled each half-bar; the onsets heard after (fs_h) */
static void fs_run_chords(int rot)
{
    for (uint32_t x = 0; x < 8u * 16u; x++) {
        if (rot >= 0)
            tg_S.gen_rot = (uint16_t)rot;             /* (forced: the service order's rotation) */
        fs_to(x);
        if (!(x & 7u))
            fs_cw[x >> 3] = tg_S.brain_chord, fs_cq[x >> 3] = tg_S.brain_q;
    }
    fs_to(8u * 16u);
    fs_heard();
}

/* FOLLOW 1 (the soprano's track): each half-bar the conductor holds the harmonisation's chord, by its quality, and a step
 * track routed to the chords plays a tone of it */
static void t_fg_harmony_drives(void)
{
    fg_par_t p;
    int moves = 0, n5 = 0, root, q;
    unsigned prev = 0;
    tg_cur = "fg_harmony_drives";
    fs_scene(15, 2, 20);
    fs_brain(1, 2, BS_MAJOR);                         /* (D major) */
    fs_follower();
    tg_start();
    fs_par(&p, 15);
    TG_CHECK(p.key == 2 && p.scale == BS_MAJOR);
    fs_oracle(&p, 9);
    fs_run_chords(-1);
    for (int hb = 0; hb < FS_HB; hb++) {
        unsigned want = fs_chord(&p, hb >> 1, hb & 1, &root, &q);
        TG_CHECK(root >= 0);
        if (fs_wpcs(fs_cw[hb]) != want || fs_cq[hb] != q + 1 || (int)((fs_cw[hb] & 0xFFu) % 12u) != root)
            printf("  half-bar %d: the conductor %08x (q %d), the harmonisation's %03x root %d q %d\n", hb,
                   (unsigned)fs_cw[hb], fs_cq[hb], want, root, q);
        TG_CHECK(fs_wpcs(fs_cw[hb]) == want && fs_cq[hb] == q + 1 && (int)((fs_cw[hb] & 0xFFu) % 12u) == root);
        moves += hb && want != prev;
        prev = want;
    }
    for (uint32_t x = 0; x < 8u * 16u; x++)           /* track 5's notes: the half-bar's chord tones */
        if (fs_h[4][x]) {
            int r2, q2;
            TG_CHECK(!(x & 7u) && fs_h[4][x] != 0xFF);
            TG_CHECK(fs_chord(&p, (int)(x >> 4), (int)(x >> 3 & 1u), &r2, &q2) >> (fs_h[4][x] % 12u) & 1u);
            n5++;
        }
    TG_CHECK(n5 == FS_HB && moves >= 4);
    tg_stop();
    printf("ok %s (%d chord changes in 16 half-bars)\n", tg_cur, moves);
}
/* natural minor at Strictness 100: the subject's harmonised V (FG_CH_ALT) reaches the conductor with its raised 7th */
static void t_fg_harmony_altered(void)
{
    fg_par_t p;
    int alt = 0, root, q;
    tg_cur = "fg_harmony_altered";
    fs_scene(15, 2, 20);
    tg_P.mach.sc[0].rsv = 1 + 100;                    /* Strictness 100 */
    fs_brain(1, 0, BS_MINOR);                         /* (C natural minor) */
    tg_start();
    fs_par(&p, 15);
    TG_CHECK(p.strict == 100 && p.scale == BS_MINOR);
    fs_oracle(&p, 9);
    fs_run_chords(-1);
    for (int hb = 0; hb < FS_HB; hb++)
        if (fs_ob[hb >> 1].ch[hb & 1] & FG_CH_ALT) {
            unsigned m = fs_wpcs(fs_cw[hb]);
            fs_chord(&p, hb >> 1, hb & 1, &root, &q);
            TG_CHECK(root == 7 && q == SQ_MAJ);       /* (G B D) */
            TG_CHECK((m >> 11 & 1u) && !(m >> 10 & 1u) && fs_cq[hb] == SQ_MAJ + 1);
            alt++;
        }
    TG_CHECK(alt >= 1);
    tg_stop();
    printf("ok %s (%d raised Vs)\n", tg_cur, alt);
}
/* a machine scene changed mid-bar 3 (SCENE_NOW) to another fugue: in the part bar the old table sets no chord (its slot is
 * the old scene's), and from the new scene's bar 0 (song bar 4) the conductor holds its harmonisation's chords */
static void t_fg_harmony_scene(void)
{
    fg_par_t p;
    uint32_t w0;
    int root, q;
    tg_cur = "fg_harmony_scene";
    fs_scene(15, 2, 20);
    tg_P.mach.sc[1] = tg_P.mach.sc[0];
    tg_P.scene[1] = tg_P.scene[0];
    for (int t = 0; t < 4; t++)
        tg_P.mach.sc[1].trk[t].seed = (uint16_t)(7100 + 3 * t);
    fs_brain(1, 0, BS_MAJOR);
    tg_start();
    fs_to(3 * 16 + 6);
    seq_set_scene(&tg_S, 1);
    fs_to(3 * 16 + 7);
    TG_CHECK(tg_S.scene == 1 && tg_S.fug.tsc[0] == 0);   /* (bar 3 in slot 0: T6b) */
    w0 = tg_S.brain_chord;
    fs_to(3 * 16 + 9);                                /* (the part bar's second half: the old table's chord not set) */
    TG_CHECK(tg_S.brain_chord == w0);
    fs_par_of(&p, 15, 1);
    fs_oracle(&p, 4);
    for (uint32_t hb = 8; hb < 16; hb++) {            /* song bars 4-7: scene 2's fugue bars 0-3 */
        fs_to(8 * hb);
        unsigned want = fs_chord(&p, (int)(hb >> 1) - 4, hb & 1u, &root, &q);
        TG_CHECK(fs_wpcs(tg_S.brain_chord) == want && tg_S.brain_q == q + 1);
    }
    tg_stop();
    printf("ok %s\n", tg_cur);
}
/* the run's notes (fs_h) and chords kept, to compare another run against */
static uint8_t fs_h0[NTRK][FS_NB * 16];
static uint32_t fs_cw0[FS_HB];
static void fs_keep(void)
{
    memcpy(fs_h0, fs_h, sizeof fs_h);
    memcpy(fs_cw0, fs_cw, sizeof fs_cw);
}
/* tracks (bit t) heard the kept run's notes over 8 bars */
static int fs_same(unsigned tracks)
{
    int bad = 0;
    for (int t = 0; t < NTRK; t++)
        if (tracks >> t & 1u)
            for (int x = 0; x < 8 * 16; x++)
                if (fs_h[t][x] != fs_h0[t][x] && bad++ < 4)
                    printf("  track %d sixteenth %d: %d, before %d\n", t + 1, x, fs_h[t][x], fs_h0[t][x]);
    return !bad;
}
static int fs_same_chords(void) { return !memcmp(fs_cw, fs_cw0, sizeof fs_cw); }
/* the fugue's notes and chords whatever the service order (gen_rot forced to 0..7) */
static void t_fg_service_order(void)
{
    tg_cur = "fg_service_order";
    for (int r = 0; r < 8; r++) {
        fs_scene(15, 3, 60);
        fs_brain(1, 0, BS_MAJOR);
        fs_follower();
        tg_start();
        fs_run_chords(r);
        if (!r)
            fs_keep();
        TG_CHECK(fs_same(0x1Fu) && fs_same_chords());
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
/* FOLLOW 1, voice 1 muted, then baked: the other voices' notes the same, and the chords still the harmonisation's */
static void t_fg_voice1_muted(void)
{
    tg_cur = "fg_voice1_muted";
    for (int c = 0; c < 2; c++) {
        fs_scene(15, 2, 20);
        fs_brain(1, 0, BS_MAJOR);
        if (c)
            tg_P.scene[0].mute = 1u, tg_S.mute = 1u;   /* (track 1 muted in the scene: the start reads it) */
        tg_start();
        fs_run_chords(-1);
        if (!c)
            fs_keep();
        TG_CHECK(fs_same(0xEu) && fs_same_chords());
        TG_CHECK(!c || (tg_count(E_ON, 0) == 0 && tg_count(E_GHOST, 0) > 0));
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
static void t_fg_voice1_baked(void)
{
    int moves = 0;
    tg_cur = "fg_voice1_baked";
    for (int c = 0; c < 3; c++) {
        fs_scene(15, 2, 20);
        fs_brain(1, 0, BS_MAJOR);
        if (c)
            tg_P.mach.sc[0].trk[0].baked = 1;         /* (c 1: its pattern empty, the chords can come from the table only) */
        if (c == 2)                                   /* (c 2: baked steps of a C# on each half-bar: they set no chord, not
                                                       * even for the tick a follower hears) */
            for (int k = 0; k < 16; k += 8)
                tg_P.pat[0][0].st[k].note[0] = 61, tg_P.pat[0][0].st[k].vel = 100;
        fs_follower();
        tg_start();
        fs_run_chords(-1);
        if (!c)
            fs_keep();
        TG_CHECK(fs_same(0x1Eu) && fs_same_chords());
        TG_CHECK(c != 1 || !tg_count(E_ON, 0));
        if (c == 2)
            printf("  baked steps heard on track 1: %d\n", tg_count(E_ON, 0));
        TG_CHECK(c != 2 || tg_count(E_ON, 0) >= 8);   /* (the baked steps play) */
        tg_stop();
    }
    for (int hb = 1; hb < FS_HB; hb++)
        moves += fs_cw[hb] != fs_cw[hb - 1];
    TG_CHECK(moves >= 4);                             /* (the chord moves) */
    printf("ok %s (%d changes)\n", tg_cur, moves);
}
/* FOLLOW moved to track 5 (from the start; mid-run): the fugue's notes unchanged */
static void t_fg_follow_moved(void)
{
    tg_cur = "fg_follow_moved";
    for (int c = 0; c < 3; c++) {
        fs_scene(15, 2, 20);
        fs_brain(c == 1 ? 5 : 1, 0, BS_MAJOR);
        fs_follower();
        tg_start();
        if (c == 2) {
            fs_to(2 * 16 + 5);
            tg_par[AUX_BRAIN][TP_E1] = 5;             /* (mid-bar 2) */
        }
        fs_run_chords(-1);
        if (!c)
            fs_keep();
        TG_CHECK(fs_same(0xFu));
        TG_CHECK(c != 1 || tg_S.harm_src == 0);       /* (track 5's steps set the chord: no hook) */
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
/* compose, the fugue on tracks 3 and 6: track 3 leads (its seed seed[0], the theme's), both voices play */
static void t_fg_leader_compose(void)
{
    fg_par_t p;
    tg_cur = "fg_leader_compose";
    fs_reset();
    fs_compose(2, 300);
    fs_compose(5, 600);
    tg_start();
    fs_to(4 * 16);
    TG_CHECK(tg_S.fug.ln[0].par.seed[0] == 300 && tg_S.fug.ln[0].par.vmask == 6);
    fs_par(&p, 1u << 2 | 1u << 5);
    fs_oracle(&p, 4);
    fs_heard();
    TG_CHECK(fs_match(2, 0, 4, 0, "track 3") > 0 && fs_match(5, 0, 4, 0, "track 6") > 0);
    printf("ok %s\n", tg_cur);
}
/* voice 1 becomes Stars at bar 2 (before its sixteenth 1): seed[0] passes to track 2 (the lowest fugue track left), a new
 * score from bar 3, and FOLLOW stays 1 (it follows Stars now: no hook) */
static void t_voice1_leaves(void)
{
    fg_par_t p0, p;
    int st;
    tg_cur = "voice1_leaves";
    fs_scene(15, 2, 20);
    fs_brain(1, 0, BS_MAJOR);
    tg_start();
    fs_par(&p0, 15);
    fs_to(2 * 16);
    TG_CHECK(tg_S.harm_src == 1);                     /* (the fugue's hook) */
    tg_P.mach.sc[0].trk[0].pl = MACH_PL_STARS;
    fs_to(7 * 16);
    fs_par(&p, 14);
    TG_CHECK(p.seed[0] == 1037 && tg_S.fug.ln[0].par.seed[0] == 1037 && tg_S.fug.ln[0].vm == 14);
    TG_CHECK(fs_slices_of(4, &st) && st == 1);       /* (the score rebuilt for bar 4: fix 1, a voice-set change is an
                                                       * edit, heard from the second line; bar 3 the old set's, track 1
                                                       * silent in it, as it plays Stars) */
    fs_oracle_edit(&p0, &p, 4, 1);
    fs_heard();
    for (int t = 1; t < 4; t++)
        fs_match(t, 0, 7, 0, "voice 1 gone from bar 4");
    TG_CHECK(tg_S.brain_src == 1 && tg_S.harm_src == 0 && gen_eff(&tg_S, 0) == PL_STARS);
    tg_stop();
    printf("ok %s\n", tg_cur);
}
/* the view: the sounding slot's notes, never torn */
static int fs_snap_mode, fs_snap_n, fs_snap_sl, fs_snap_t;
static uint32_t fs_snap_x;
static void fs_snap_hook_live(void)
{
    fg_bar_t *b = &tg_S.fug.tab[fs_snap_sl], *o = &tg_S.fug.tab[(fs_snap_sl + 2) % FUG_NSLOT];
    fs_snap_n++;
    if (fs_snap_mode == 1)                            /* the interrupt writes the other slot (a slice) between reads */
        o->note[1][fs_snap_n & 15] ^= 0x21u, o->len[2][3] ^= 1u;
    else if (fs_snap_mode == 2 && fs_snap_n == 1)     /* the sounding slot rewritten once (a late build at its line) */
        b->len[0][15] ^= 1u;
    else if (fs_snap_mode == 3)                       /* ... on every read */
        b->note[3][7] ^= 0x10u;
    else if (fs_snap_mode == 4 && fs_snap_n == 1)     /* the track's sixteenth crosses the line between the reads */
        fs_snap_x = tg_S.gt[fs_snap_t].s, tg_S.gt[fs_snap_t].s = (fs_snap_x | 15u) + 1u;
}
/* the view o holds slot b's notes and lengths, packed as seq.h says */
static int fs_view_is(const sg_view_t *o, const fg_bar_t *b)
{
    for (int v = 0; v < 4; v++)
        for (int k = 0; k < 16; k++) {
            int ln = v < 2 ? o->cell[4 + v][k] : v == 2 ? o->note[k] : o->meta[k];
            if (o->cell[v][k] != b->note[v][k] || ln != b->len[v][k])
                return 0;
        }
    return !memcmp(o->notes, b->role, 4);
}
static void t_fg_view(void)
{
    fg_par_t p;
    fg_pos_t pos;
    sg_view_t o;
    int root, q;
    tg_cur = "fg_view";
    TG_CHECK(sizeof(sg_view_t) == 156);
    fs_scene(15, 2, 20);
    fs_brain(1, 0, BS_MAJOR);
    tg_start();
    fs_par(&p, 15);
    fs_oracle(&p, 6);
    for (int c = 0; c < 2; c++) {                     /* sixteenth 5 of bar 3 and 15 (T6b: bar 4 built in bar 2, bar 5 being
                                                       * built or built): bar 3's slot (0) either way */
        fs_to(3 * 16 + (c ? 15 : 5));
        TG_CHECK(tg_S.fug.tb[0] == 4 && tg_S.fug.tb[1] == 5 && (!c || tg_S.fug.tb[2] == 6));
        fs_snap_sl = 0;
        for (int m = 0; m < 2; m++) {
            fg_bar_t keep = tg_S.fug.tab[2];
            fs_snap_mode = m, fs_snap_n = 0;
            TG_CHECK(seq_sg_view(&tg_S, 1, &o) == 1);
            TG_CHECK(fs_view_is(&o, &fs_ob[3]) && fs_view_is(&o, &tg_S.fug.tab[0]));
            tg_S.fug.tab[2] = keep;                   /* (the "slice" undone) */
        }
        fs_snap_mode = 0;
        fs_chord(&p, 3, c ? 1 : 0, &root, &q);
        fg_form(&fs_sc, &p, 3, &pos);
        TG_CHECK(o.pl == PL_FUGUE && o.step == (c ? 15 : 5) && o.shift == 0);
        TG_CHECK(o.chord_root == root && o.chord_q == q);
        TG_CHECK(o.bar_kind == fs_ob[3].sect && o.bar == pos.slot * fs_sc.L + pos.sbar);
        TG_CHECK(o.bars == (pos.sect == FG_SE_EXPO ? fs_sc.nv * fs_sc.L : 8 * fs_sc.L));
    }
    fs_snap_mode = 2, fs_snap_n = 0;                  /* torn once: the second try's copy, the slot as it is now */
    TG_CHECK(seq_sg_view(&tg_S, 2, &o) == 1 && fs_snap_n >= 2 && fs_view_is(&o, &tg_S.fug.tab[0]));
    TG_CHECK(!fs_view_is(&o, &fs_ob[3]));
    fs_snap_mode = 3, fs_snap_n = 0;                  /* torn every time: none, SGV_TORN */
    TG_CHECK(seq_sg_view(&tg_S, 0, &o) == 0 && (o.flags & SGV_TORN) && fs_snap_n == 4);
    fs_snap_mode = 4, fs_snap_n = 0, fs_snap_t = 3;   /* a line crossed between: the next bar's slot (built), copied again */
    int got = seq_sg_view(&tg_S, 3, &o);
    if (!got || o.step || !fs_view_is(&o, &fs_ob[4]))
        printf("  a line between: %d, step %d, reads %d, the next bar's %d, the slot's %d\n", got, o.step, fs_snap_n,
               fs_view_is(&o, &fs_ob[4]), fs_view_is(&o, &tg_S.fug.tab[1]));
    TG_CHECK(got == 1 && o.step == 0 && fs_view_is(&o, &tg_S.fug.tab[1]) && fs_view_is(&o, &fs_ob[4]));
    tg_S.gt[3].s = fs_snap_x;
    fs_snap_mode = 0;
    seq_sg_torn = 1;
    TG_CHECK(seq_sg_view(&tg_S, 0, &o) == 0 && (o.flags & SGV_TORN));
    seq_sg_torn = 0;
    TG_CHECK(seq_sg_view(&tg_S, 4, &o) == 0);         /* (track 5: no player) */
    tg_stop();
    printf("ok %s\n", tg_cur);
}

/* ---- fugue T6b: the CPU ruling (R1 bar 0 from the subject, R2 cue-ahead, R4a the two-bar pipeline) ---- */
/* the slices that ran at song sixteenth x for scene sc's build of bar B (B ~0u: any bar) */
static int fs_slices_at(uint32_t x, uint32_t B)
{
    int n = 0;
    for (int j = 0; j < pr_n && j < 8192; j++)
        n += pr_at[j] == x && (B == ~0u || pr_bar[j] == B);
    return n;
}
/* track t heard in song bar b exactly subject events e (n) of the oracle's score, off octaves, and nothing else: 1 */
static int fs_heard_subject(int t, int b)
{
    int sh = 999, ok = 1;
    for (int k = 0; k < 16; k++) {
        int want = 0, got = fs_h[t][16 * b + k];
        for (int i = 0; i < fs_sc.ns; i++)
            if (fs_sc.subj[i].step == k) {
                const fg_ev_t *e = &fs_sc.subj[i];
                fg_par_t q;
                fs_par(&q, 15);
                want = 60 + q.key + fg_deg_semi(q.scale, fg_deg(e)) + (e->alt & 1);
            }
        if (!want != !got)
            ok = 0;
        else if (want) {
            if (sh == 999)
                sh = got - want;
            ok &= got - want == sh && !(sh % 12);
        }
    }
    return ok && sh != 999;
}
/* R1: a transport start with a new score: at the start's line only the score's subject step (0 and 1) and bar 0's fixed
 * step run, the countersubject's steps in bar 0's sixteenths; bar 0 is the leader's subject alone, exact, at Strictness
 * 30, 60 and 100 (below 80 the scorer no longer bends it); the start again with the score current: the same bar 0 */
static void t_fg_r1_line(void)
{
    fg_par_t p;
    tg_cur = "fg_r1_line";
    for (int c = 0; c < 3; c++) {
        static const int S[3] = {30, 60, 100};
        fs_scene(15, 3, 60);
        tg_P.mach.sc[0].rsv = (uint8_t)(1 + S[c]);
        for (int t = 0; t < 4; t++)
            tg_P.mach.sc[0].trk[t].seed = (uint16_t)(2000 + 11 * c + t);   /* (a score the glue has not made) */
        for (int run = 0; run < 2; run++) {           /* (run 1: the same scene from the top again, the score current) */
            int n0, nb = 0, lead;
            tg_nev = 0, pr_n = 0;
            tg_start();
            fs_to(2 * 16);
            n0 = fs_slices_at(0, 0);
            for (int j = 0; j < pr_n && j < 8192; j++)
                nb += pr_bar[j] == 1 && pr_at[j] < 16;
            if (n0 != 2 - run || nb < 1 || pr_st[0] != !run)
                printf("  Strictness %d run %d: %d slices at the start's line (the first stale %d), %d of bar 1's build"
                       " in bar 0\n", S[c], run, n0, pr_st[0], nb);
            TG_CHECK(n0 == 2 - run && nb >= 1 && pr_st[0] == !run);   /* (the subject step, then bar 0's; the rest in
                                                       * bar 0's sixteenths) */
            fs_par(&p, 15);
            fs_oracle(&p, 3);
            fs_heard();
            lead = fs_sc.ord[0];
            TG_CHECK(fs_heard_subject(lead, 0));
            for (int t = 0; t < 4; t++)
                for (int k = 0; k < 16; k++)
                    TG_CHECK(t == lead || !fs_h[t][k]);
            for (int t = 0; t < 4; t++)
                fs_match(t, 0, 2, 0, run ? "R1: started again" : "R1: bar 0 from the subject");
            tg_stop();
        }
    }
    printf("ok %s\n", tg_cur);
}
/* scene 2: scene 1's fugue, another score (seeds 7000 + 5 c + t) */
static void fs_scene2(int c)
{
    tg_P.mach.sc[1] = tg_P.mach.sc[0];
    tg_P.scene[1] = tg_P.scene[0];
    for (int t = 0; t < 4; t++)
        tg_P.mach.sc[1].trk[t].seed = (uint16_t)(7000 + 5 * c + t);
}
/* R2: scene 2 cued to the next line in bar 3 (at sixteenths 0, 1, 9 and 13): bar 4's build is the cued scene's, made in
 * bar 3 (no line build: fug_t.late stays the start's 1), and from bar 4 the notes are scene 2's fugue from its bar 0;
 * cued in sixteenth 15 (late): bar 4 is built at its line, R1's two slices there. Nothing sounds after the stop */
static void t_fg_cue_ahead(void)
{
    tg_cur = "fg_cue_ahead";
    for (int c = 0; c < 5; c++) {
        static const uint32_t AT[5] = {0, 1, 9, 13, 15};
        fg_par_t p0, p;
        fs_scene(15, 3, 60);
        fs_scene2(c);
        tg_start();
        fs_to(3 * 16 + AT[c]);
        seq_cue_scene(&tg_S, 1, 0);
        fs_to(9 * 16);
        TG_CHECK(tg_S.scene == 1 && tg_S.fug.l0 == 4);
        if (tg_S.fug.late != (c < 4 ? 1 : 2))
            printf("  cued at sixteenth %u: late %u\n", (unsigned)AT[c], tg_S.fug.late);
        TG_CHECK(tg_S.fug.late == (c < 4 ? 1 : 2));
        TG_CHECK(fs_slices_at(4 * 16, 4) <= (c < 4 ? 0 : 2));
        fs_par_of(&p0, 15, 0);
        fs_par_of(&p, 15, 1);
        fs_heard();
        fs_oracle(&p0, 4);
        for (int t = 0; t < 4; t++)
            fs_match(t, 0, 4, 0, "R2: scene 1 before the cue");
        fs_oracle(&p, 5);
        for (int t = 0; t < 4; t++)
            fs_match(t, 4, 9, 4, "R2: scene 2 from its bar 0");
        tg_stop();
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* R2: SCENE_NOW mid-bar 3 (sixteenths 2, 6, 12): the new scene's bar 0 (song bar 4) is built from the change on, not at the
 * line (fug_t.late the start's), its first slice at the change's next sixteenth; the part bar silent; scene 2's notes */
static void t_fg_scene_now_build(void)
{
    tg_cur = "fg_scene_now_build";
    for (int c = 0; c < 3; c++) {
        static const uint32_t AT[3] = {2, 6, 12};
        fg_par_t p;
        int first = -1, part = 0;
        fs_scene(15, 3, 60);
        fs_scene2(10 + c);
        tg_start();
        fs_to(3 * 16 + AT[c]);
        seq_set_scene(&tg_S, 1);
        fs_to(9 * 16);
        TG_CHECK(tg_S.scene == 1 && tg_S.fug.l0 == 4);
        for (int j = 0; j < pr_n && j < 8192; j++)
            if (pr_bar[j] == 4 && pr_sc[j] == 1 && first < 0)
                first = (int)pr_at[j];
        if (tg_S.fug.late != 1 || first < 0 || first > (int)(3 * 16 + AT[c] + 2))
            printf("  SCENE_NOW at sixteenth %u: late %u, bar 4's first slice at %d\n", (unsigned)AT[c], tg_S.fug.late,
                   first);
        TG_CHECK(tg_S.fug.late == 1 && first >= 0 && first <= (int)(3 * 16 + AT[c] + 2));
        fs_heard();
        for (int t = 0; t < 4; t++)
            for (uint32_t x = 3 * 16 + AT[c] + 1; x < 4 * 16; x++)
                part += fs_h[t][x] != 0;
        TG_CHECK(!part);
        fs_par_of(&p, 15, 1);
        fs_oracle(&p, 5);
        for (int t = 0; t < 4; t++)
            fs_match(t, 4, 9, 4, "R2: SCENE_NOW, scene 2 from its bar 0");
        tg_stop();
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* R4a: the two-bar pipeline. Bar B's build (B >= 2) runs in bars B - 2 and B - 1 only, beginning in bar B - 2, never at its
 * own line; at most one slice a sixteenth past the start's line; three slots (bar b in tab[b % 3]); no line build after the
 * start's; every note the un-pipelined oracle's (the golden run, t_fg_plays_table, holds too) */
static void t_fg_pipeline(void)
{
    fg_par_t p;
    int early = 0;
    tg_cur = "fg_pipeline";
    TG_CHECK(FUG_NSLOT == 3 && sizeof tg_S.fug.tab / sizeof tg_S.fug.tab[0] == FUG_NSLOT + 1);   /* (fix 1: + the cue
                                                       * lane's) */
    fs_scene(15, 3, 60);
    tg_P.mach.sc[0].rsv = 1 + 100;
    tg_start();
    fs_to(10 * 16);
    for (uint32_t B = 2; B < 10; B++) {
        int in = 0, out = 0, b2 = 0;
        for (int j = 0; j < pr_n && j < 8192; j++)
            if (pr_bar[j] == B) {
                uint32_t at = pr_at[j] >> 4;
                in += at == B - 2 || at == B - 1, out += !(at == B - 2 || at == B - 1), b2 += at == B - 2;
            }
        if (!in || out)
            printf("  bar %u's build: %d slices in bars %u-%u, %d outside\n", (unsigned)B, in, (unsigned)B - 2,
                   (unsigned)B - 1, out);
        TG_CHECK(in > 0 && !out);
        early += b2 > 0;
    }
    TG_CHECK(early >= 6);
    for (uint32_t x = 1; x < 10 * 16; x++)
        TG_CHECK(fs_slices_at(x, ~0u) <= 1);
    TG_CHECK(tg_S.fug.late == 1);
    for (uint32_t b = 10; b < 12; b++)                /* (bar 10 sounding, bar 11 built ahead, bar 12 being built) */
        TG_CHECK(tg_S.fug.tb[b % 3] == b + 1);
    TG_CHECK(tg_S.fug.ln[0].bb == 13 && !tg_S.fug.tb[12 % 3]);
    fs_par(&p, 15);
    fs_oracle(&p, 10);
    fs_heard();
    for (int t = 0; t < 4; t++)
        fs_match(t, 0, 10, 0, "R4a: the pipelined notes");
    tg_stop();
    printf("ok %s (%d of 8 builds begun two bars ahead)\n", tg_cur, early);
}
/* R4a: an edit is heard within 2 bar lines. Each kind (a Strictness turn across a band: 90 to 60, the theme no longer
 * exact; the ALGO turn: 90 to 30; the alto's BUSY; the leader's seed: a new score; the alto's seed) made in every
 * sixteenth of bar 3: bars 0-4 the old parameters', from bar 5 (the second line after the edit) the new's, no carry into
 * bar 5 (a new score: from its precompute) */
static void t_fg_edit_latency(void)
{
    int late = 0;
    tg_cur = "fg_edit_latency";
    for (int kind = 0; kind < 5; kind++)
        for (uint32_t k = 0; k < 16; k++) {
            static const char *const WHAT[5] = {"Strictness 90 -> 60", "ALGO 90 -> 30", "BUSY", "the leader's seed",
                                                "the alto's seed"};
            fg_par_t p0, p;
            char what[64];
            fs_scene(15, 2, 20);
            tg_P.mach.sc[0].rsv = 1 + 90;
            tg_start();
            fs_to(3 * 16 + k);
            fs_par(&p0, 15);
            if (kind == 0)
                tg_P.mach.sc[0].rsv = 1 + 60;
            else if (kind == 1)
                tg_P.mach.sc[0].rsv = 1 + 30;
            else if (kind == 2)
                tg_P.mach.sc[0].trk[1].speed = 3;
            else if (kind == 3)
                tg_P.mach.sc[0].trk[0].seed = (uint16_t)(800 + k);
            else
                tg_P.mach.sc[0].trk[1].seed = (uint16_t)(900 + k);
            fs_to(9 * 16);
            fs_par(&p, 15);
            fs_heard();
            fs_oracle_edit(&p0, &p, 5, kind == 3);
            snprintf(what, sizeof what, "%s at sixteenth %u", WHAT[kind], (unsigned)k);
            for (int t = 0; t < 4; t++)
                fs_match(t, 0, 9, 0, what);
            late += tg_S.fug.late - 1;
            tg_stop();
        }
    printf("ok %s (80 edits; %d bar lines finished a build late)\n", tg_cur, late);
}
/* ---- fugue T6 fix 1: the cue lane, a voice-set change as an edit, the slot's key, the song read ahead ---- */
/* (findings 1, 5) scene 2 cued in bar 3 (sixteenth 1 or 4), then the cue cancelled (the scene playing pressed:
 * seq_cue_scene 0) or changed to scene 3, at sixteenths 6-15: a cancel leaves the fugue as if it was never cued (every
 * note the uninterrupted oracle's: bar 3's carry kept into bar 4), a change lands scene 3's bar 0 at bar 4; no line
 * build either way (fug_t.late the start's; a change at 14 or 15 is a new cue too late, R1's two slices at the line),
 * one slice a sixteenth; nothing sounds after the stop */
static void t_fg_cue_cancel(void)
{
    tg_cur = "fg_cue_cancel";
    for (int c = 0; c < 32; c++) {
        static const uint32_t K2[8] = {6, 8, 10, 11, 12, 13, 14, 15};
        uint32_t k1 = c & 8 ? 4 : 1, k2 = K2[c & 7];
        int recue = c >= 16, bad = 0;
        fg_par_t p0, p;
        char what[80];
        fs_scene(15, 3, 100);
        tg_P.mach.sc[0].rsv = (uint8_t)(1 + (c & 1 ? 100 : 70));
        for (int t = 0; t < 4; t++)
            tg_P.mach.sc[0].trk[t].seed = (uint16_t)(3037 + 37 * t + 101 * c);
        fs_scene2(c + 50);
        tg_P.mach.sc[2] = tg_P.mach.sc[1];
        tg_P.scene[2] = tg_P.scene[0];
        for (int t = 0; t < 4; t++)
            tg_P.mach.sc[2].trk[t].seed = (uint16_t)(9100 + 7 * c + t);
        tg_start();
        fs_to(3 * 16 + k1);
        seq_cue_scene(&tg_S, 1, 0);
        fs_to(3 * 16 + k2);
        seq_cue_scene(&tg_S, recue ? 2 : 0, 0);
        fs_to(10 * 16);
        for (uint32_t x = 1; x < 10 * 16; x++)    /* (a cue changed at 14 or 15 is a cue too late: R1's two slices at
                                                   * the line, as t_fg_cue_ahead's at 15) */
            bad += fs_slices_at(x, ~0u) > (x == 4 * 16 && recue && k2 >= 14 ? 2 : 1);
        if (tg_S.fug.late != 1 + (recue && k2 >= 14) || bad || tg_S.scene != (recue ? 2 : 0))
            printf("  cued at %u, %s at %u: late %u, %d sixteenths with too many slices, scene %d\n", (unsigned)k1,
                   recue ? "scene 3 cued" : "cancelled", (unsigned)k2, tg_S.fug.late, bad, tg_S.scene + 1);
        TG_CHECK(tg_S.fug.late == 1 + (recue && k2 >= 14) && !bad && tg_S.scene == (recue ? 2 : 0));
        fs_heard();
        snprintf(what, sizeof what, "cued at %u, %s at %u", (unsigned)k1, recue ? "scene 3 cued" : "cancelled",
                 (unsigned)k2);
        fs_par_of(&p0, 15, 0);
        fs_oracle(&p0, 10);
        for (int t = 0; t < 4; t++)
            fs_match(t, 0, recue ? 4 : 10, 0, what);
        if (recue) {
            fs_par_of(&p, 15, 2);
            fs_oracle(&p, 6);
            for (int t = 0; t < 4; t++)
                fs_match(t, 4, 10, 4, what);
        }
        tg_stop();
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* (finding 6) a compose fugue (tracks 1-2) playing; a machine scene (with the fugue or without) cued in bar 3, then the
 * cue cancelled or changed to another compose scene (the same patterns): the compose fugue goes on uninterrupted (its
 * bar 0 still song bar 0, every note the oracle's): reading the cued scene moved nothing */
static void t_fg_cue_cancel_compose(void)
{
    tg_cur = "fg_cue_cancel_compose";
    for (int c = 0; c < 8; c++) {
        fg_par_t p;
        uint32_t k1 = 3 + (uint32_t)c % 4, k2 = 9 + (uint32_t)c % 6;
        char what[80];
        fs_reset();
        fs_compose(0, 500 + 37 * c);
        fs_compose(1, 600 + 41 * c);
        tg_P.scene[0].used = 1;
        tg_P.scene[2] = tg_P.scene[0];                /* scene 3: compose, the same patterns */
        tg_P.mach.ver = MACH_VER;
        tg_P.mach.mode = MODE_FUGUE;
        tg_P.mach.sc[1].used = 1;                     /* scene 2: a machine scene */
        tg_P.scene[1].used = 1;
        for (int t = 0; t < MACH_NTRK; t++)
            tg_P.mach.sc[1].trk[t].pl = (uint8_t)(c % 2 ? MACH_PL_FUGUE : MACH_PL_OFF), tg_P.mach.sc[1].trk[t].seed = 77;
        tg_start();
        fs_to(3 * 16 + k1);
        seq_cue_scene(&tg_S, 1, 0);
        fs_to(3 * 16 + k2);
        seq_cue_scene(&tg_S, c < 4 ? 0 : 2, 0);
        fs_to(10 * 16);
        if (tg_S.scene != (c < 4 ? 0 : 2) || tg_S.fug.bar0 != 0 || tg_S.fug.late > 1)
            printf("  machine scene (%s) cued at %u, then %s at %u: scene %d, bar0 %u, late %u\n",
                   c % 2 ? "fugue" : "no fugue", (unsigned)k1, c < 4 ? "cancelled" : "compose cued", (unsigned)k2,
                   tg_S.scene + 1, (unsigned)tg_S.fug.bar0, tg_S.fug.late);
        TG_CHECK(tg_S.scene == (c < 4 ? 0 : 2) && tg_S.fug.bar0 == 0 && tg_S.fug.late <= 1);
        snprintf(what, sizeof what, "compose, machine scene cued at %u then %s at %u", (unsigned)k1,
                 c < 4 ? "cancelled" : "compose cued", (unsigned)k2);
        fs_par(&p, 3);
        fs_oracle(&p, 10);
        fs_heard();
        for (int t = 0; t < 2; t++)
            fs_match(t, 0, 10, 0, what);
        tg_stop();
        for (int t = 0; t < 2; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* (finding 2) a voice added (track 4's player turned to the fugue, 3 voices to 4) or dropped (track 3's turned off) in
 * bar 3, at sixteenths 0, 6, 12 and 15, is an edit: bars 0-4 the old voice set's (the added track silent in them), from
 * bar 5 the new set's fugue (its new score, no carry); no line build (fug_t.late the start's) */
static void t_fg_voice_late(void)
{
    tg_cur = "fg_voice_late";
    for (int c = 0; c < 8; c++) {
        static const uint32_t AT[4] = {0, 6, 12, 15};
        int add = c < 4, heard = 0;
        unsigned m0 = add ? 7u : 15u, m1 = add ? 15u : 11u;
        fg_par_t p0, p;
        char what[64];
        fs_scene(m0, 3, 100);
        tg_P.mach.sc[0].rsv = (uint8_t)(1 + (c & 1 ? 100 : 60));
        tg_start();
        fs_to(3 * 16 + AT[c & 3]);
        fs_par(&p0, m0);
        tg_P.mach.sc[0].trk[add ? 3 : 2].pl = (uint8_t)(add ? MACH_PL_FUGUE : MACH_PL_OFF);
        fs_to(9 * 16);
        fs_par(&p, m1);
        if (tg_S.fug.late != 1)
            printf("  voice %s at bar 3 sixteenth %u: late %u\n", add ? "added" : "dropped", (unsigned)AT[c & 3],
                   tg_S.fug.late);
        TG_CHECK(tg_S.fug.late == 1);
        fs_oracle_edit(&p0, &p, 5, 1);
        fs_heard();
        snprintf(what, sizeof what, "a voice %s at bar 3 sixteenth %u", add ? "added" : "dropped", (unsigned)AT[c & 3]);
        for (int t = 0; t < 4; t++)
            if ((m0 & m1) >> t & 1u)
                fs_match(t, 0, 9, 0, what);
        if (add) {
            for (uint32_t x = 0; x < 5 * 16; x++)
                TG_CHECK(!fs_h[3][x]);
            heard = fs_match(3, 5, 9, 0, what);
            TG_CHECK(heard > 0);
        } else
            for (uint32_t x = 4 * 16; x < 9 * 16; x++)
                TG_CHECK(!fs_h[2][x]);
        tg_stop();
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* (finding 7) FOLLOW 1, the key knob turned (+5) or the scale changed in bar 3, at sixteenths 0, 5, 10 and 15: the
 * notes are the old key's to bar 4 and the new's from bar 5 (R4a), and in every half-bar from the turn on the
 * conductor's chord (and the view's chord root) is the sounding bar's harmonisation in the key and scale that bar was
 * built in, never the new key's over the old bar */
static uint32_t fs_kcw[FS_HB];
static uint8_t fs_kcq[FS_HB];
static sg_view_t fs_kv[8 * 16];
static int fs_kvr[8 * 16];
static void t_fg_key_follow(void)
{
    int clash = 0, hbs = 0, vbad = 0, vn = 0;
    tg_cur = "fg_key_follow";
    for (int c = 0; c < 8; c++) {
        static const uint32_t AT[4] = {0, 5, 10, 15};
        fg_par_t p0, p1;
        uint32_t k = AT[c & 3];
        char what[64];
        fs_scene(15, 2, 20 + 10 * c);
        fs_brain(1, c & 4 ? 9 : 2, c & 4 ? BS_MINOR : BS_MAJOR);
        tg_start();
        fs_to(3 * 16 + k);
        fs_par(&p0, 15);
        if (c & 4)
            tg_par[AUX_BRAIN][TP_E3] = BS_DORIAN;
        else
            tg_par[AUX_BRAIN][TP_E2] = (uint8_t)((p0.key + 5) % 12);
        for (uint32_t x = 3 * 16 + k + 1; x < 8 * 16; x++) {
            fs_to(x);
            if (!(x & 7u))
                fs_kcw[x >> 3] = tg_S.brain_chord, fs_kcq[x >> 3] = tg_S.brain_q;
            fs_kvr[x] = seq_sg_view(&tg_S, 0, &fs_kv[x]);
        }
        fs_par(&p1, 15);
        TG_CHECK(p1.key != p0.key || p1.scale != p0.scale);
        fs_oracle_edit(&p0, &p1, 5, 1);
        fs_heard();
        snprintf(what, sizeof what, "the %s turned at bar 3 sixteenth %u", c & 4 ? "scale" : "key", (unsigned)k);
        for (int t = 0; t < 4; t++)
            fs_match(t, 0, 8, 0, what);
        for (uint32_t hb = (3 * 16 + k) / 8 + 1; hb < FS_HB; hb++) {
            int root, q;
            unsigned want = fs_chord(hb / 2 < 5 ? &p0 : &p1, (int)hb >> 1, hb & 1, &root, &q);
            if (root < 0)
                continue;
            hbs++;
            if (fs_wpcs(fs_kcw[hb]) != want || fs_kcq[hb] != q + 1)
                if (clash++ < 4)
                    printf("  %s: half-bar %u (bar %u): the conductor's %03x, the sounding bar's %03x\n", what,
                           (unsigned)hb, (unsigned)hb / 2, fs_wpcs(fs_kcw[hb]), want);
        }
        for (uint32_t x = 3 * 16 + k + 1; x < 8 * 16; x++) {
            int root, q;
            fs_chord(x >> 4 < 5 ? &p0 : &p1, (int)(x >> 4), (int)(x >> 3 & 1u), &root, &q);
            if (fs_kvr[x] && root >= 0) {
                vn++;
                if (fs_kv[x].chord_root != root && vbad++ < 4)
                    printf("  %s: sixteenth %u: the view's chord root %d, the sounding bar's %d\n", what, (unsigned)x,
                           fs_kv[x].chord_root, root);
            }
        }
        tg_stop();
    }
    if (clash || vbad)
        printf("  %d of %d half-bars and %d of %d views not the sounding bar's chord\n", clash, hbs, vbad, vn);
    TG_CHECK(!clash && !vbad && hbs > 40 && vn > 200);
    printf("ok %s (%d half-bars, %d views)\n", tg_cur, hbs, vn);
}
/* (finding 3, its song half) song mode, scene 1 and scene 2 (machine scenes, another score) 3 bars each, looped: the
 * song's next slot is read ahead as a cue, so each slot's bar 0 is built in the bar before it (no song line is a line
 * build: fug_t.late the start's) and each slot plays its scene's fugue from bar 0 */
static void t_fg_song_ahead(void)
{
    fg_par_t p0, p1;
    tg_cur = "fg_song_ahead";
    for (int c = 0; c < 2; c++) {
        fs_scene(15, 3, 60);
        tg_P.mach.sc[0].rsv = (uint8_t)(1 + (c ? 100 : 60));
        fs_scene2(30 + c);
        tg_P.song.len = 2, tg_P.song.loop = 1;
        tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = 3;
        tg_P.song.slot[1].scene = 1, tg_P.song.slot[1].rep = 3;
        tg_S.song_on = 1;
        tg_start();
        fs_to(12 * 16);
        if (tg_S.fug.late != 1)
            printf("  song (Strictness %d): late %u\n", c ? 100 : 60, tg_S.fug.late);
        TG_CHECK(tg_S.fug.late == 1);
        fs_par_of(&p0, 15, 0);
        fs_par_of(&p1, 15, 1);
        fs_heard();
        for (int b = 0; b < 12; b += 3) {
            fs_oracle(b % 6 ? &p1 : &p0, 3);
            for (int t = 0; t < 4; t++)
                fs_match(t, b, b + 3, b, b % 6 ? "song: scene 2's slot" : "song: scene 1's slot");
        }
        tg_stop();
        tg_S.song_on = 0, tg_P.song.len = 0;
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* ---- fugue Task 7: the cycle and the da capo played, the articulation, the form's walk ---- */
/* the theme's length (the leader's record, track 1: THEME) */
static void fs_theme(int L)
{
    gen_t g;
    gen_load(&tg_P, 0, GK_FUGUE, 0, &g);
    g.fg.theme = (uint8_t)L;
    TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
}
/* t_fg_cycle_plays: a machine scene, 4 voices, THEME 1 (an exposition of 4 bars, the cycle 8), Strictness 100 and 60,
 * the leader's seed one whose first toss is da capo and one whose is not: 16 bars heard exactly as the pure core's
 * whole build (the cycle's episodes, middle entries with their countersubject, the cadence, slot 8, then the exposition
 * again after a da capo or cycle 2); and a development scene (ENTRY development: the cycle from bar 0, so its first
 * middle entry's countersubject is made for it: fug_slice makes it for a cycle's entry too), every note ended after the
 * stop */
static void t_fg_cycle_plays(void)
{
    tg_cur = "fg_cycle_plays";
    int seen[2] = {0, 0}, cs = 0, dcs = 0;
    for (int c = 0; c < 6; c++) {
        fg_par_t p;
        uint16_t sd = 1000;
        fs_scene(15, 2, 20);
        fs_theme(1);
        tg_P.mach.sc[0].rsv = (uint8_t)((1 + (c & 1 ? 60 : 100)) | (c >= 4 ? 0x80 : 0));   /* (bit 7: ENTRY development) */
        for (;; sd++) {                               /* (a seed whose first toss is c / 2's) */
            tg_P.mach.sc[0].trk[0].seed = sd;
            fs_par(&p, 15);
            if (fg_toss(&p, 0) == (c / 2 & 1))
                break;
        }
        tg_start();
        fs_to(16 * 16);
        fs_par(&p, 15);
        fs_oracle(&p, FS_NB);
        fs_heard();
        for (int t = 0; t < 4; t++)
            fs_match(t, 0, FS_NB, 0, c >= 4 ? "a development scene" : c / 2 ? "a da capo cycle" : "a continued cycle");
        if (c < 4) {
            TG_CHECK(fs_ob[4].sect == FG_SE_CYCLE && fs_ob[12].sect == (c / 2 ? FG_SE_EXPO : FG_SE_CYCLE));
            for (int b = 4; b < 12; b++)
                for (int v = 0; v < 4; v++)
                    cs += fs_ob[b].role[v] == FG_RO_CS;
            seen[c / 2]++;
        } else {
            TG_CHECK(p.dev && fs_ob[0].sect == FG_SE_CYCLE && fs_ob[1].slot == 1);
            for (int v = 0; v < 4; v++)
                dcs += fs_ob[1].role[v] == FG_RO_CS;
        }
        tg_stop();
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    TG_CHECK(seen[0] == 2 && seen[1] == 2 && cs > 0 && dcs > 0);
    printf("ok %s (%d countersubject bars in the cycles, %d in a development scene's first entry)\n", tg_cur, cs, dcs);
}
/* t_fg_articulation: the run of t_fg_cycle_plays (Strictness 100, then 40): an entry's notes (fg_bar_t.acc, the
 * exposition's and the cycle's) sound at the record's velocity + 8 at Strictness 50 and over, the others at it, all at
 * it below 50; each note's gate is 95 % of its length, 75 % after a leap (more than a whole step from the note before),
 * a note to the bar's end its whole length */
static void t_fg_articulation(void)
{
    tg_cur = "fg_articulation";
    long acc = 0, plain = 0, leaps = 0, steps = 0, bad = 0;
    int vel[2] = {-1, -1};
    for (int c = 0; c < 2; c++) {
        fg_par_t p;
        int vp[2] = {-1, -1};
        fs_scene(15, 2, 20);
        fs_theme(1);
        tg_P.mach.sc[0].rsv = (uint8_t)(1 + (c ? 40 : 100));
        tg_start();
        fs_to(12 * 16);
        fs_par(&p, 15);
        fs_oracle(&p, FS_NB);
        for (int i = 0; i < tg_nev; i++) {
            tg_ev_t *e = &tg_ev[i];
            uint32_t x = fs_six(e->t);
            int b = (int)(x >> 4), k = (int)(x & 15u), j, len, pp = 0;
            if (e->kind != E_ON || e->trk >= 4 || b >= 11)
                continue;
            const fg_bar_t *ob = &fs_ob[b];
            int a = ob->acc >> e->trk & 1;
            TG_CHECK(!a || p.strict >= 50);
            acc += a, plain += !a;
            if (vp[a] < 0)
                vp[a] = e->b;
            bad += e->b != vp[a];                     /* (each kind at one velocity: the record's, through the groove) */
            len = ob->len[e->trk][k];
            if (k + len >= 16)
                continue;
            for (j = k - 1; j >= 0 && !ob->note[e->trk][j]; j--)   /* (my own: the pitch sounding before it) */
                ;
            pp = j >= 0 ? j + ob->len[e->trk][j] >= k ? ob->note[e->trk][j] & 127 : 0 : k ? 0 : ob->last[e->trk];
            int lp = pp && (e->a - pp > 2 || pp - e->a > 2);
            leaps += lp, steps += !lp;
            for (j = i + 1; j < tg_nev && !(tg_ev[j].kind == E_OFF && tg_ev[j].trk == e->trk); j++)
                ;
            int64_t d = (int64_t)tg_ev[j].t - (int64_t)e->t - (int64_t)len * (lp ? 75 : 95) * 11025 / 200;
            if (tg_abs64(d) > 2 * TG_L16 / GEN_TICKS && bad++ < 4)
                printf("  track %d bar %d sixteenth %d: %lld samples off a %d %% gate\n", e->trk + 1, b, k, (long long)d,
                       lp ? 75 : 95);
        }
        tg_stop();
        if (!c) {                                     /* (T7 fix 1, the review's finding 2: the accent is +8, not only
                                                       * another velocity) */
            TG_CHECK(vp[0] > 0 && vp[0] + 8 <= 127 && vp[1] == vp[0] + 8);
            vel[0] = vp[0], vel[1] = vp[1];
        } else                                        /* (Strictness 40: no note louder than the plain velocity) */
            TG_CHECK(vp[1] < 0 && vp[0] == vel[0]);
    }
    if (bad)
        printf("  %ld velocities or gates wrong\n", bad);
    TG_CHECK(!bad && acc > 20 && plain > 100 && leaps > 10 && steps > 50);
    printf("ok %s (%ld accented at %d, %ld not at %d; %ld gates after a leap, %ld after a step)\n", tg_cur, acc, vel[1],
           plain, vel[0], leaps, steps);
}
/* t_fg_form_walk: the glue driven by hand at song bar 12,000 of a machine scene (its fugue bar 12,000: the form's walk from
 * bar 0, about 1,800 sections at THEME 1): each slice walks at most FG_WALK (256; T7 fix 1: was 32) sections (the walk's
 * slices, fug_slice's 0x40 trace, are as many as the sections over FG_WALK say), a line whose bar is not ready is late and
 * holds the chord
 * (fug_t.hold) instead of building the bar whole, and the first bar built after the walk is the pure core's (no carry) */
static void t_fg_form_walk(void)
{
    static fg_score_t sc;
    tg_cur = "fg_form_walk";
    fg_par_t p;
    fs_scene(15, 2, 20);
    fs_theme(1);
    tg_start();
    tg_stop();
    fug_reset(&tg_S);
    tg_S.sc_bar = 0;
    fs_par(&p, 15);
    const uint32_t P = 12000;
    int n = 0, walks = 0, lines = 0, held = 0;
    memset(&sc, 0x2D, sizeof sc), fg_score_init(&sc, &p);
    while (!fg_seek(&sc, &p, (int)P + 1, 1))         /* (the sections before the bar's: one a call) */
        n++;
    pr_n = 0;
    uint32_t B = P, built = 0;
    for (; B < P + 8 && !built; B++)
        for (int q = 0; q < 16 && !built; q++) {
            int w0 = 0;
            for (int j = 0; j < pr_n && j < 8192; j++)
                w0 += pr_i[j] == 0x40;
            fug_ensure(&tg_S, B, q);
            if (!q) {
                lines++, held += tg_S.fug.hold;
                TG_CHECK(tg_S.fug.hold || tg_S.fug.tb[B % FUG_NSLOT] == B + 1u);
            }
            for (int k = 0; k <= 2 && !built; k++)       /* (the first bar built: the line's own, or one ahead) */
                if (tg_S.fug.tb[(B + k) % FUG_NSLOT] == B + k + 1u)
                    built = B + k;
            (void)w0;
        }
    for (int j = 0; j < pr_n && j < 8192; j++)
        walks += pr_i[j] == 0x40;
    printf("  bar %u: %d sections walked in %d slices (%d lines, %d of them held); first bar built %u\n", (unsigned)P, n,
           walks, lines, held, (unsigned)built);
    TG_CHECK(built && held >= 1 && walks >= n / FG_WALK && walks <= n / FG_WALK + 2);
    if (built) {
        fg_bar_t b;
        memset(&sc, 0x2D, sizeof sc), fg_score_init(&sc, &p);
        fg_bar(&sc, &p, (int)built, &b);              /* (fugue bar = song bar: l0 0; the score's carry none) */
        TG_CHECK(!memcmp(&b, &tg_S.fug.tab[built % FUG_NSLOT], sizeof b));
    }
    printf("ok %s\n", tg_cur);
}
/* T7 fix 1 (the review's finding 1): a new score far into a machine scene's fugue, 4 voices, Strictness 100: the key turned,
 * or the leader's seed, at sixteenth 5 of fugue bar N (N 5,400 to 60,000, THEME 1 and 2). The new score walks the form
 * from bar 0, and the walk's slices take the window of its first bars, so they are late. The plan's rule: a bar not ready
 * at its line counts fug_late and holds the chord. Before the fix a line whose walk had ended finished its bar whole (up
 * to 11 slices, 3.2x of the reference in fug_ensure alone). The glue driven by hand from bar N - 160 (the start's own
 * walk done by N - 128): every line from N on runs at most one slice (fug_slice's trace); where the CPU's counter is,
 * fug_ensure costs at most 1.25x the steady worst sixteenth (bars N - 128 .. N - 1) at every sixteenth from the edit on,
 * the line's and
 * the walk's (FG_WALK sections a slice) included; at most 2 lines held a run (FG_WALK 256: the walk of 60,000 bars in
 * about 30 slices); the holds end (the last 4 lines' bars built, none held, the lane caught up: wk 0); some runs late and
 * held (the case met). Then R1 while the lane is behind: a held line's next line made a machine scene's first (the same
 * fugue in scene 2, in another key: its fugue bar 0 there, fug_t.l0, a new score) builds its bar 0 at the line (the
 * subject's step and the bar's) and does not hold.
 * fg V2 (the owner's B1, 2026-12-05: a free voice's line drawn for its cycle) re-pin of the steady reference only, the
 * bound 1.25x kept: the steady worst was the worst of bars N - 16 .. N - 1, one cycle at THEME 2. Before B1 later cycles
 * were the first's bar for bar but for the ornaments, the da capo toss and S16, so one cycle sampled the steady worst
 * nearly; with B1 each cycle's free voices are new, so one cycle is one sample of many: at 10,800 (THEME 2, the seed
 * turned) its worst fell 55,802 -> 53,168 host instructions (-Os) while the edit's own worst sixteenth stayed 68,227 to
 * the instruction (the new score's first bars are its cycle 1, which B1 leaves as it was): 1.28x on a lighter sample, no
 * dearer edit. The reference is now 128 bars (8 cycles at THEME 2, 16 at THEME 1): its worst 68,448 there; every case
 * at most 1.03x (private notes; the CPU gate's late_walk case bounds the edit's absolute cost) */
#define FG_LW_STEADY 112u                    /* (bars before N - 16 in the steady reference: 128 bars in all) */
static void t_fg_late_walk(void)
{
    static const uint32_t CF[][2] = {{5400, 1}, {8100, 1}, {60000, 1}, {9000, 2}, {10800, 2}, {11400, 2}};
    tg_cur = "fg_late_walk";
    int hw = instr_hw_ok(), runs = 0, lates = 0, helds = 0, msl = 0, bad = 0;
    double wr = 0;
    for (unsigned c = 0; c < 2 * sizeof CF / sizeof CF[0]; c++) {
        uint32_t N = CF[c / 2][0], E;
        int L = (int)CF[c / 2][1], kind = c & 1, held = 0, ms = 0, tail = 0;
        uint64_t st = 0, wl = 0;
        uint16_t l0 = 0;
        fs_scene(15, 3, 100);
        fs_theme(L);
        tg_P.mach.sc[0].rsv = 101;
        tg_start();
        tg_stop();
        fug_reset(&tg_S);
        tg_S.sc_bar = 0;
        E = N + 12u + N / (128u * (uint32_t)L * FG_WALK);   /* (the walk's sixteenths: about N / (8 L) sections) */
        for (uint32_t B = N - 48u - FG_LW_STEADY; B < E; B++)
            for (int q = 0; q < 16; q++) {
                if (B == N && q == 5) {
                    l0 = tg_S.fug.late;
                    if (kind)
                        tg_P.mach.sc[0].trk[0].seed ^= 0x155;
                    else
                        tg_S.brain_key = (uint8_t)((tg_S.brain_key + 2) % 12);
                }
                int n0 = pr_n;
                uint64_t a = hw ? instr_hw() : 0, d;
                fug_ensure(&tg_S, B, q);
                d = hw ? instr_hw() - a : 0;
                if (B < N)
                    st = B >= N - 16u - FG_LW_STEADY && d > st ? d : st;
                else
                    wl = d > wl ? d : wl;                 /* (every sixteenth from N: the walk's slices too) */
                if (B >= N && !q) {
                    ms = pr_n - n0 > ms ? pr_n - n0 : ms, held += tg_S.fug.hold;
                    tail += B + 4u >= E && (tg_S.fug.hold || tg_S.fug.tb[B % FUG_NSLOT] != B + 1u);
                }
                if (pr_n > 8000)
                    pr_n = 0;
            }
        runs++, lates += tg_S.fug.late != l0, helds += held, msl = ms > msl ? ms : msl;
        if (hw && st && (double)wl / (double)st > wr)
            wr = (double)wl / (double)st;
        if (ms > 1 || tail || held > 2 || tg_S.fug.ln[0].wk || (hw && wl * 4u > st * 5u)) {
            printf("  %s turned at fugue bar %u, THEME %d: at most %d slices a line, worst sixteenth %llu against the steady %llu,"
                   " %d lines held, late +%u, %d of the last 4 lines not built\n", kind ? "the seed" : "the key",
                   (unsigned)N, L, ms, (unsigned long long)wl, (unsigned long long)st, held,
                   (unsigned)(tg_S.fug.late - l0), tail);
            bad++;
        }
    }
    TG_CHECK(!bad && lates > 0 && helds > 0);
    {                                                 /* (R1 while behind: the key turned at 60,000, THEME 1) */
        uint32_t B, Bh = 0;
        int n0, r1 = 0;
        fs_scene(15, 3, 100);
        fs_theme(1);
        tg_P.mach.sc[0].rsv = 101;
        tg_start();
        tg_stop();
        fug_reset(&tg_S);
        tg_S.sc_bar = 0;
        for (B = 60000u - 48u; B < 60000u + 32u && !Bh; B++)
            for (int q = 0; q < 16; q++) {
                if (B == 60000u && q == 5)
                    tg_S.brain_key = (uint8_t)((tg_S.brain_key + 2) % 12);
                fug_ensure(&tg_S, B, q);
                Bh = B > 60000u && !q && tg_S.fug.hold ? B : Bh;
                if (pr_n > 8000)
                    pr_n = 0;
            }
        TG_CHECK(Bh && tg_S.fug.ln[0].wk);            /* (a line held, the lane behind) */
        tg_P.mach.sc[1] = tg_P.mach.sc[0], tg_P.scene[1] = tg_P.scene[0];
        tg_S.scene = 1, tg_S.fug.l0 = Bh + 1u;        /* (scene 2's first whole bar: the next line, in another key: a
                                                       * new score, R1's two slices) */
        tg_S.brain_key = (uint8_t)((tg_S.brain_key + 5) % 12);
        n0 = pr_n;
        fug_ensure(&tg_S, Bh + 1u, 0);
        r1 = pr_n - n0;
        if (tg_S.fug.hold || tg_S.fug.tb[(Bh + 1u) % FUG_NSLOT] != Bh + 2u || tg_S.fug.ln[0].fb)
            printf("  R1 while behind (held at %u): the next line %s, its bar %sbuilt, %d slices\n", (unsigned)Bh,
                   tg_S.fug.hold ? "held" : "not held", tg_S.fug.tb[(Bh + 1u) % FUG_NSLOT] == Bh + 2u ? "" : "not ", r1);
        TG_CHECK(!tg_S.fug.hold && tg_S.fug.tb[(Bh + 1u) % FUG_NSLOT] == Bh + 2u);
        tg_S.scene = 0;
        printf("ok %s (%d runs, %d late, %d lines held, at most %d slice a line; the worst sixteenth from the edit %.2fx the"
               " steady one%s; R1 while behind: bar 0 built at the line, %d slices)\n", tg_cur, runs, lates, helds, msl, wr,
               hw ? "" : ": no CPU counter here", r1);
    }
}
/* T7 fix 1 (the review's finding 5): song mode, two compose scenes a bar each, looped (the same records; scene 2 in D, so
 * another score): each bar is the next slot's, read ahead in the cue lane. A BUSY edit (the alto's) before the slice of
 * bar E - 1's last sixteenth, after the lane built bar E. The lane's bar is kept, as lane 0's bar E is (R4a: an edit made
 * in bar E - 1 is heard from E + 1): against the same play without the edit, every event to bar E's end is the same, so
 * is fug_late and the slices at E's line, and the edit is heard after. Before the fix the lane built bar E again for the
 * edit, and the line finished it whole (late + 1, 1.28x at 300 BPM in eng_bench's song_edit case) */
static void t_fg_song_edit(void)
{
    static tg_ev_t ev0[sizeof tg_ev / sizeof tg_ev[0]];
    tg_cur = "fg_song_edit";
    int n0 = 0, same = 0, heard = 0;
    for (int c = 0; c < 6; c++) {
        uint32_t E = (uint32_t)(9 + 4 * (c >> 1)), at = (uint32_t)((uint64_t)(16 * (E + 1)) * 11025u / 2u);
        int ed = c & 1, nl, sl;
        uint16_t lt;
        fs_reset();
        for (int t = 0; t < 4; t++)
            fs_compose(t, 3156 + 53 * t);
        tg_P.scene[0].used = 1;
        tg_P.scene[1] = tg_P.scene[0];
        tg_P.scene[1].brain_key = 2;
        tg_P.song.len = 2, tg_P.song.loop = 1;
        tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = 1;
        tg_P.song.slot[1].scene = 1, tg_P.song.slot[1].rep = 1;
        tg_S.song_on = 1;
        tg_start();
        fs_to(16 * E - 2u);
        if (ed) {
            gen_t g;
            gen_load(&tg_P, 1, GK_FUGUE, 0, &g);
            g.fg.busy = (uint8_t)(g.fg.busy == 3 ? 1 : 3);
            TG_CHECK(gen_store(&tg_P, 1, &g) == 0);
        }
        fs_to(16 * E + 1u);
        lt = tg_S.fug.late, sl = fs_slices_at(16 * E, ~0u);
        fs_to(16 * (E + 8));
        tg_stop();
        for (nl = 0; nl < tg_nev && tg_ev[nl].t < at; nl++)
            ;
        if (!ed) {
            memcpy(ev0, tg_ev, sizeof ev0), n0 = nl, same = lt | sl << 16;
        } else {
            int eq = nl == n0 && !memcmp(ev0, tg_ev, (size_t)nl * sizeof tg_ev[0]), lq = same == (lt | sl << 16), dif = 0;
            for (int i = nl; i < tg_nev && !dif; i++)
                dif = i >= (int)(sizeof ev0 / sizeof ev0[0]) || memcmp(&ev0[i], &tg_ev[i], sizeof tg_ev[0]);
            if (!eq || !lq || !dif)
                printf("  the edit at bar %u's last sixteenth: %s to bar %u's end; late %u, %d slices at its line (without "
                       "the edit: %u, %d); %s after\n", (unsigned)E - 1u, eq ? "the same" : "not the same", (unsigned)E,
                       lt, sl, (unsigned)(same & 0xFFFF), same >> 16, dif ? "heard" : "not heard");
            TG_CHECK(eq && lq && dif);
            heard += dif;
        }
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
        tg_S.song_on = 0, tg_P.song.len = 0;
    }
    printf("ok %s (%d edits, each heard from the line after next)\n", tg_cur, heard);
}
/* T7d (the T7 fix 1 re-review's Minors: fug_land clears lane 1's wk after the copy, fug_begin when a lane-1 build begins;
 * the cue lane's half of fix 1 tested). Song mode, two compose scenes, the same records (4 voices), scene 2 in D (another
 * score), R bars a slot, looped; the fugue's bar 0 set back N bars (N 14,000 to 26,000 at THEME 1, 30,000 to 52,000 at
 * THEME 2), so the cue lane, reading the next slot ahead in a slot's last bar, walks the next scene's form from bar 0 in
 * about 8 to 16 of its sixteenths (FG_WALK sections a slice). The glue is driven by hand as seq.c plays the song (bar_end:
 * at each line the slot's scene, song_rep counting down; the playing scene's key the conductor's). At each slot change
 * the cue lane's bar lands in lane 0 unfinished, its walk done or not, and lane 0 is behind with it (its wk): from the
 * first change past the warm-up, every line runs at most one slice (fug_slice's trace), so a landed bar is never built
 * whole at its line; at most 2 lines held a change; the 3rd line after a change neither late nor held; lane 1's wk is 0
 * after each line (fug_land) and at each build it begins (fug_begin); some landings held (the case met). With lane 1
 * never setting wk (the re-review's mutant) a landing whose walk ended before its line finishes the bar there */
static void t_fg_cue_late_walk(void)
{
    static const uint32_t CF[][2] = {{14000, 1}, {18000, 1}, {22000, 1}, {26000, 1}, {30000, 2}, {38000, 2},
                                     {46000, 2}, {52000, 2}};
    enum { R = 5 };
    tg_cur = "fg_cue_late_walk";
    int bad = 0, chg = 0, held = 0, msl = 0, w1 = 0, lanes = 0;
    for (unsigned c = 0; c < sizeof CF / sizeof CF[0]; c++) {
        uint32_t N = CF[c][0], B0 = N - 3u * R;
        int L = (int)CF[c][1], ms = 0, hc = 0, chgs = 0;
        fs_reset();
        for (int t = 0; t < 4; t++)
            fs_compose(t, 3156 + 53 * t);
        fs_theme(L);
        tg_P.scene[0].used = 1;
        tg_P.scene[1] = tg_P.scene[0];
        tg_P.scene[1].brain_key = 2;
        tg_P.song.len = 2, tg_P.song.loop = 1;
        tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = R;
        tg_P.song.slot[1].scene = 1, tg_P.song.slot[1].rep = R;
        tg_start();
        tg_stop();
        fug_reset(&tg_S);
        tg_S.song_on = 1, tg_S.scene = 0, tg_S.brain_key = 0;
        tg_S.fug.nofg = 0, tg_S.fug.bar0 = 0;           /* (compose's bar 0 N bars back: the fugue bar is the song bar) */
        int since = 99;                                   /* (the lines since the last slot change) */
        for (uint32_t B = B0; B < N + 8u * R; B++) {
            uint32_t j = (B - B0) % (2u * R);
            int sl = (int)(j / R);
            tg_S.song_pos = (uint8_t)sl, tg_S.song_rep = (uint8_t)(R - j % R);
            if (tg_S.scene != sl)
                tg_S.scene = (uint8_t)sl, tg_S.brain_key = tg_P.scene[sl].brain_key, since = 0;
            else
                since++;
            for (int q = 0; q < 16; q++) {
                int n0 = pr_n, b1 = tg_S.fug.ln[1].bb != 0, inj = q && !b1 && !tg_S.fug.ln[1].wk, wl = 0;
                if (inj)                                  /* (a stale wk in the idle cue lane: a build it begins clears it) */
                    tg_S.fug.ln[1].wk = 1;
                fug_ensure(&tg_S, B, q);
                for (int i = n0; i < pr_n && i < 8192; i++)
                    wl |= pr_ln[i] && pr_i[i] == 0x40;
                if (!b1 && tg_S.fug.ln[1].bb) {           /* (a lane-1 build began here: fug_begin) */
                    lanes++;
                    w1 += tg_S.fug.ln[1].wk && !wl;
                } else if (inj)
                    tg_S.fug.ln[1].wk = 0;
                if (!q && B >= N) {
                    ms = pr_n - n0 > ms ? pr_n - n0 : ms;
                    w1 += tg_S.fug.ln[1].wk != 0 && tg_S.fug.ln[1].bb == 0;
                    if (since == 0)
                        chgs++, hc = 0;
                    if (since <= 2)
                        hc += tg_S.fug.hold, held += tg_S.fug.hold;
                    bad += since == 2 && hc > 2;
                    if (since == 3 && (tg_S.fug.hold || tg_S.fug.tb[B % FUG_NSLOT] != B + 1u)) {
                        printf("  N %u, THEME %d: the 3rd line after a change (bar %u) %s\n", (unsigned)N, L, (unsigned)B,
                               tg_S.fug.hold ? "held" : "not built");
                        bad++;
                    }
                }
                if (pr_n > 8000)
                    pr_n = 0;
            }
        }
        {                                                 /* (fug_begin by hand: a stale wk in lane 1 cleared, lane 0's kept) */
            fug_want_t w;
            uint32_t P = N + 8u * R;
            fug_want(&tg_S, tg_S.scene ^ 1, P + 1u, &w, 0);
            tg_S.fug.ln[1].wk = 1, tg_S.fug.ln[0].wk = 1;
            fug_begin(&tg_S, &tg_S.fug.ln[1], FUG_NSLOT, P + 1u, &w);
            fug_begin(&tg_S, &tg_S.fug.ln[0], (P + 1u) % FUG_NSLOT, P + 1u, &w);
            w1 += tg_S.fug.ln[1].wk != 0, bad += tg_S.fug.ln[0].wk != 1;
        }
        chg += chgs, msl = ms > msl ? ms : msl;
        if (ms > 1) {
            printf("  N %u, THEME %d: a line ran %d slices (a landed bar built whole at its line)\n", (unsigned)N, L, ms);
            bad++;
        }
        tg_S.song_on = 0, tg_P.song.len = 0;
    }
    if (w1)
        printf("  lane 1's wk left set %d times (after a line, or at a build it began)\n", w1);
    TG_CHECK(!bad && !w1 && chg >= 4 * (int)(sizeof CF / sizeof CF[0]) && held > 0 && lanes > 0);
    printf("ok %s (%d slot changes, %d lines held at a landing or the line after, at most %d slice a line; %d lane-1 "
           "builds)\n", tg_cur, chg, held, msl, lanes);
}
/* T6c (the controller's ruling (e), finding 3): compose, the same records in two scenes, scene 2 in another key (D), so
 * its fugue is a new score; scene 2 cued in bar B - 1 to bar B's line, mid-fugue. "At sixteenth q" is as eng_bench's
 * sbev M:c: before sixteenth q's slice (the cue lane has sixteenths q .. 15; q 0: after the line's slice, as q 1); M0 is
 * a cue at bar B's line itself (no sixteenth of the lane: to the glue, one made after sixteenth 15's slice). Two
 * configurations whose cued bar is 8 slices (4 voices, B 5; 3 voices, B 4; 9 from Task 8: its ornaments' step, the
 * records' entropy 20). A cue the lane builds by the line (0-8; 0-7 from Task 8) goes
 * on mid-fugue, as at ae2b384: bar B is the new score's fugue bar B with no carry (fs_oracle_edit), bar0 0, no line
 * build. A cue it cannot (9-15, M0) restarts scene 2's bar 0 at the line by R1: bar B is the leader's subject alone,
 * exact, in D, the other voices resting, at most 2 slices at the line, and from bar B the new score's exposition from its
 * bar 0 (bar0 B); a resting voice holds no note past that line. Bars 0 .. B - 1 are scene 1's; every note ends after
 * the stop */
static void t_fg_late_compose(void)
{
    int nlate = 0, nearly = 0;
    tg_cur = "fg_late_compose";
    for (int c = 0; c < 34; c++) {
        static const int NV[2] = {4, 3}, BB[2] = {5, 4}, SD[2] = {3156, 3128};
        fg_par_t p0, p;
        int g = c / 17, q = c % 17, m0 = q == 16, nv = NV[g], late, lead, want, n1 = 0;
        uint32_t B = (uint32_t)BB[g];
        unsigned tm = (1u << nv) - 1u;
        char what[96];
        fs_reset();
        for (int t = 0; t < nv; t++)
            fs_compose(t, SD[g] + 53 * t);
        tg_P.scene[0].used = 1;
        tg_P.scene[1] = tg_P.scene[0];                /* scene 2: scene 1's patterns, in D */
        tg_P.scene[1].brain_key = 2;
        tg_start();
        fs_to(16 * (B - 1) + (uint32_t)(m0 ? 15 : q ? q - 1 : 0));
        fs_par(&p0, tm);
        seq_cue_scene(&tg_S, 1, 0);
        fs_to(16 * (B + 5));
        for (int j = 0; j < pr_n && j < 8192; j++)
            n1 += pr_ln[j] == 1;
        late = tg_S.fug.late > 1, want = m0 || q >= 8;   /* (Task 8 re-pin: 9 before, the cued bar 8 slices) */
        nlate += late, nearly += !late;
        if (m0)
            snprintf(what, sizeof what, "%d voices, cued at the line (M0): %s", nv, late ? "restarted" : "built in time");
        else
            snprintf(what, sizeof what, "%d voices, cued at sixteenth %d: %s", nv, q, late ? "restarted" : "built in time");
        if (tg_S.scene != 1 || late != want || tg_S.fug.bar0 != (late ? B : 0u) || fs_slices_at(16 * B, B) > (late ? 2 : 0))
            printf("  %s: scene %d, late %u, bar0 %u, %d slices at the line, %d in the cue lane\n", what, tg_S.scene + 1,
                   tg_S.fug.late, (unsigned)tg_S.fug.bar0, fs_slices_at(16 * B, B), n1);
        TG_CHECK(tg_S.scene == 1 && late == want);
        TG_CHECK(tg_S.fug.bar0 == (late ? B : 0u) && fs_slices_at(16 * B, B) <= (late ? 2 : 0));
        fs_par(&p, tm);
        TG_CHECK(p.key == 2 && p0.key == 0);
        fs_heard();
        fs_oracle(&p0, (int)B);
        for (int t = 0; t < nv; t++)
            fs_match(t, 0, (int)B, 0, "scene 1 before the cue");
        if (late) {
            fs_oracle(&p, 5);
            lead = fs_sc.ord[0];
            TG_CHECK(fs_heard_subject(lead, (int)B));
            for (int t = 0; t < nv; t++)
                for (int k = 0; k < 16; k++)
                    TG_CHECK(t == lead || !fs_h[t][16 * B + k]);
            for (int t = 0; t < nv; t++) {            /* (I4: the resting voices hold nothing past the restart's line) */
                uint32_t at = (uint32_t)((uint64_t)(16 * B) * 11025u / 2u + TG_L16 / 2u);
                int on = 0, off = 0;
                for (int i = 0; i < tg_nev; i++)
                    if (tg_ev[i].trk == t && tg_ev[i].t < at)
                        on += tg_ev[i].kind == E_ON, off += tg_ev[i].kind == E_OFF;
                TG_CHECK(t == lead || on == off);
            }
            for (int t = 0; t < nv; t++)
                fs_match(t, (int)B, (int)B + 5, (int)B, what);
        } else {
            fs_oracle_edit(&p0, &p, (int)B, 1);
            for (int t = 0; t < nv; t++)
                fs_match(t, (int)B, (int)B + 5, 0, what);
        }
        tg_stop();
        for (int t = 0; t < nv; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s (%d built in time, %d restarted)\n", tg_cur, nearly, nlate);
}
/* T6c: what ruling (e) leaves as it was (the brief: no change to edits, song mode), and T6d's re-pins (the controller's
 * T6c review rulings F1 and F2). The 4-voice compose of t_fg_late_compose, bar 5 late each time:
 *  (0) SCENE_NOW to scene 2 (in D) at bar 4's sixteenth 13 (it lands at 14, mid-bar): T6d, F1 (re-pinned: at T6c the
 *      line finished bar 5 whole, bar0 0): lane 0 cannot finish the new score's bar 5 from 14, so the line restarts the
 *      fugue's bar 0 there by R1 (bar0 5, late 2, at most 2 slices at the line): bar 5 is the leader's subject alone, in
 *      D, and bars 5-8 the new score's bars 0-3;
 *  (1) scene 2 the same fugue (the same key) cued at sixteenth 3, and an edit (the alto's BUSY) at 14: no new score, so
 *      no restart; T6d, F2 (re-pinned: at T6c the cue lane's unfinished bar overwrote lane 0's finished slot and the
 *      line built bar 5 whole, late 2): lane 0's slot is kept (late 1, no slice at the line), bar 5 is the uninterrupted
 *      fugue's, and the edit is heard from bar 6, the second line, with no carry (R4a);
 *  (2) song mode turned on at sixteenth 14, its next slot scene 2 (in D): a song's change, not a cue: bar0 0, late 2;
 *  (3) SCENE_NOW after sixteenth 15's slice: it lands at the line, which to the glue is a cue at the line itself (M0), so
 *      it restarts (bar0 5);
 *  (4) T6d: SCENE_NOW at sixteenth 2: lane 0 builds the new score's bar 5 in time, so the fugue goes on (bar0 0, late 1:
 *      the start's) and bar 5 is the new score's fugue bar 5 with no carry.
 * Every note ends after the stop */
static void t_fg_late_compose_kept(void)
{
    tg_cur = "fg_late_compose_kept";
    for (int c = 0; c < 5; c++) {
        static const char *const WHAT[5] = {"SCENE_NOW at 13", "same-key cue at 3, an edit at 14", "song mode on at 14",
                                            "SCENE_NOW at 15", "SCENE_NOW at 2"};
        static const uint32_t BAR0[5] = {5, 0, 0, 5, 0};
        static const uint16_t LATE[5] = {2, 1, 2, 2, 1};
        fg_par_t p0, p1;
        fs_reset();
        for (int t = 0; t < 4; t++)
            fs_compose(t, 3156 + 53 * t);
        tg_P.scene[0].used = 1;
        tg_P.scene[1] = tg_P.scene[0];
        tg_P.scene[1].brain_key = (uint8_t)(c == 1 ? 0 : 2);
        if (c == 2) {
            tg_P.song.len = 2, tg_P.song.loop = 1;
            tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = 1;
            tg_P.song.slot[1].scene = 1, tg_P.song.slot[1].rep = 8;
        }
        tg_start();
        fs_par(&p0, 15);
        if (c == 0 || c == 3 || c == 4) {
            fs_to(4 * 16 + (c == 4 ? 2 : c ? 15 : 13));
            seq_set_scene(&tg_S, 1);
        } else if (c == 1) {
            gen_t g;
            fs_to(4 * 16 + 3);
            seq_cue_scene(&tg_S, 1, 0);
            fs_to(4 * 16 + 14);
            gen_load(&tg_P, 1, GK_FUGUE, 0, &g);
            g.fg.busy = (uint8_t)(g.fg.busy == 3 ? 1 : 3);
            TG_CHECK(gen_store(&tg_P, 1, &g) == 0);
        } else {
            fs_to(4 * 16 + 14);
            tg_S.song_on = 1;
        }
        fs_to(9 * 16);
        if (tg_S.scene != 1 || tg_S.fug.bar0 != BAR0[c] || tg_S.fug.late != LATE[c] ||
            fs_slices_at(16 * 5, 5) > (BAR0[c] ? 2 : 0))
            printf("  %s: scene %d, bar0 %u, late %u, %d slices at the line\n", WHAT[c], tg_S.scene + 1,
                   (unsigned)tg_S.fug.bar0, tg_S.fug.late, fs_slices_at(16 * 5, 5));
        TG_CHECK(tg_S.scene == 1 && tg_S.fug.bar0 == BAR0[c] && tg_S.fug.late == LATE[c]);
        TG_CHECK(fs_slices_at(16 * 5, 5) <= (BAR0[c] ? 2 : c == 1 ? 0 : 16));
        fs_par(&p1, 15);
        fs_heard();
        if (c == 0) {                                 /* (F1: the restart; scene 1's bars before the change) */
            fs_oracle(&p0, 4);
            for (int t = 0; t < 4; t++)
                fs_match(t, 0, 4, 0, "SCENE_NOW at 13: scene 1 before it");
            fs_oracle(&p1, 4);
            TG_CHECK(p1.key == 2 && fs_heard_subject(fs_sc.ord[0], 5));
            for (int t = 0; t < 4; t++)
                fs_match(t, 5, 9, 5, "SCENE_NOW at 13: the restart");
        } else if (c == 1) {                          /* (F2: bar 5 the old slot's, the edit from bar 6) */
            fs_oracle_edit(&p0, &p1, 6, 0);
            for (int t = 0; t < 4; t++)
                fs_match(t, 0, 9, 0, "a same-key cue and an edit");
        } else if (c == 4) {
            fs_oracle_edit(&p0, &p1, 5, 1);
            for (int t = 0; t < 4; t++)
                fs_match(t, 5, 9, 0, "SCENE_NOW at 2: the new score from bar 5");
        }
        tg_stop();
        tg_S.song_on = 0, tg_P.song.len = 0;
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* t_fg_s16_leader (T8 fix 1, the review's Minor: the trigger read voice 1's entropy, 0 without track 1, while seed[0] is
 * the leader's): the S16 redraw reads the leader's entropy (the lowest fugue track's: its seed is seed[0]), so a fugue
 * without track 1 reaches it. A machine scene on tracks 2-4, THEME 1, Strictness 100, entropy 100 on each (the leader
 * track 2), the leader's seed one whose cycle 0 is redrawn away from the plan's keys, direction or voices: 16 bars (the
 * exposition and cycle 0) heard exactly as the core's build with the leader's entropy as the trigger's (the oracle's
 * parameters with ent[0] the leader's: voice 1 is absent, so ent[0] is read for nothing else) */
static void t_fg_s16_leader(void)
{
    fg_par_t p, q;
    fg_rd_t d;
    gen_t g;
    uint16_t sd = 1000;
    int n = 0;
    tg_cur = "fg_s16_leader";
    for (;; sd++) {
        fs_scene(14, 2, 100);
        tg_P.mach.sc[0].rsv = 101;                    /* (Strictness 100) */
        gen_load(&tg_P, 1, GK_FUGUE, 0, &g);
        g.fg.theme = 1;
        TG_CHECK(gen_store(&tg_P, 1, &g) == 0);
        tg_P.mach.sc[0].trk[1].seed = sd;
        fs_par(&p, 14);
        q = p, q.ent[0] = q.ent[1];
        if (fg_s16(&q, 0, &d) && (d.k0 != 0 || d.k1 != 1 || d.up || d.rot % 3 || d.inv))
            break;
        TG_CHECK(sd < 1400);
    }
    tg_start();
    fs_to(16 * 16);
    fs_oracle(&q, FS_NB);
    TG_CHECK(fs_ob[3].sect == FG_SE_CYCLE && fs_ob[3].slot == 0 && fs_ob[10].slot == 7);
    fs_heard();
    for (int t = 1; t < 4; t++)
        n += fs_match(t, 0, FS_NB, 0, "the leader's entropy, no track 1");
    tg_stop();
    for (int t = 1; t < 4; t++)
        TG_CHECK(fs_balanced(t));
    printf("ok %s (the leader's seed %u: cycle 0 redrawn, keys %d %d, up %d, voices moved %d, inverted %d; %d onsets)\n",
           tg_cur, (unsigned)sd, d.k0, d.k1, d.up, d.rot, d.inv, n);
}
#endif
#if LIVE
/* ---- fugue Task 12: NEW THEME, the keep-theme black key, a development scene's start (the cue-ahead slicing) ---- */
/* NEW THEME as the main loop does it (ui.c A_NEW_THEME): scene sc's four seeds new, ENTRY exposition, then the request
 * (seq_fug_restart); 1 when the call wrote nothing in fug_t (the main loop never writes it) */
static int fs_new_theme(int sc, int d)
{
    static fug_t before;
    mach_sc_t *c = &tg_P.mach.sc[sc];
    for (int t = 0; t < MACH_NTRK; t++)
        c->trk[t].seed = (uint16_t)(c->trk[t].seed + d + 17 * t);
    c->rsv = mach_rsv_put(mach_strict(c), 0);
    before = tg_S.fug;
    seq_fug_restart(&tg_S, sc);
    return !memcmp(&before, &tg_S.fug, sizeof before) && tg_S.fug_restart_req == sc + 1;
}
/* song bar b heard on tracks 1-4 holds only voice v (the others silent): 1 */
static int fs_alone(int v, int b)
{
    for (int t = 0; t < 4; t++)
        for (int k = 0; k < 16; k++)
            if (t != v && fs_h[t][16 * b + k])
                return 0;
    return 1;
}
/* t_new_theme_restart: NEW THEME at sixteenths 2, 9 and 15 of bar 3 (Strictness 80, then a development scene): the line
 * of bar 4 is the new score's fugue bar 0 (fug_t.l0 4, written by the interrupt), bar 4 the first entrant alone with the
 * new subject and bars 4-8 the new score's from its bar 0 (no carry); bars 0-3 the old score's; the scene's bar count
 * (sc_bar, tracks 5-8's) not reset; the cue lane built bar 4 in bar 3 (no line build: fug_t.late the start's) from the
 * sixteenth after the request at 2 and 9. Then the undo (the old seeds and ENTRY back, no request) in bar 6: the old
 * score's bars from bar 8 (the second line: R4a), at its fugue bars 4 on, no restart */
static void t_new_theme_restart(void)
{
    tg_cur = "new_theme_restart";
    for (int c = 0; c < 4; c++) {
        static const uint32_t AT[4] = {2, 9, 15, 6};
        fg_par_t p0, p1;
        mach_sc_t was;
        uint32_t scb;
        int lead;
        fs_scene(15, 2, 20);
        tg_P.mach.sc[0].rsv = (uint8_t)(c == 3 ? 128 + 81 : 81);   /* (c 3: a development scene: ENTRY exposition after) */
        tg_start();
        fs_par_of(&p0, 15, 0);
        fs_to(3 * 16 + AT[c]);
        was = tg_P.mach.sc[0];
        scb = tg_S.sc_bar;
        TG_CHECK(fs_new_theme(0, 300 + 10 * c));
        fs_par_of(&p1, 15, 0);
        TG_CHECK(p1.seed[0] != p0.seed[0] && !p1.dev);
        fs_to(6 * 16 + 5);
        TG_CHECK(tg_S.fug.l0 == 4 && !tg_S.fug_restart_req);
        TG_CHECK(tg_S.sc_bar == scb + 3);             /* (bars 3 -> 6: counted on) */
        if (tg_S.fug.late != (AT[c] < 15 ? 1 : 2))
            printf("  NEW THEME at sixteenth %u: late %u\n", (unsigned)AT[c], tg_S.fug.late);
        TG_CHECK(tg_S.fug.late == (AT[c] < 15 ? 1 : 2));   /* (at 15: R1's two slices at the line, as a late cue's) */
        TG_CHECK(fs_slices_at(4 * 16, 4) <= (AT[c] < 15 ? 0 : 2));
        tg_P.mach.sc[0] = was;                        /* the undo: the old seeds and ENTRY (no request, no restart) */
        fs_to(12 * 16);
        TG_CHECK(tg_S.fug.l0 == 4);
        fs_heard();
        fs_oracle(&p0, 4);
        for (int t = 0; t < 4; t++)
            fs_match(t, 0, 4, 0, "NEW THEME: the old score before");
        fs_oracle(&p1, 5);
        lead = fs_sc.ord[0];
        TG_CHECK(fs_alone(lead, 4));
        TG_CHECK(fs_heard_subject(lead, 4));
        for (int t = 0; t < 4; t++)
            fs_match(t, 4, 8, 4, "NEW THEME: the new score from its bar 0");
        fs_oracle_edit(&p1, &p0, 4, 1);               /* (the old parameters again from fugue bar 4, song bar 8: no carry) */
        for (int t = 0; t < 4; t++)
            fs_match(t, 8, 12, 4, "NEW THEME undone: the old score's bars from the second line");
        tg_stop();
        for (int t = 0; t < 4; t++)
            TG_CHECK(fs_balanced(t));
    }
    printf("ok %s\n", tg_cur);
}
/* t_new_theme_isr_race: the request interleaved with the bar build: the seeds written in two halves with the interrupt's
 * sixteenth between them (across bar 4's line, too), then the request; and the request posted again before its line.
 * fug_t is never written by the main loop's call (fs_new_theme), and the restart lands at exactly one line, the one after
 * the request: l0 changes once, to it; from there the new score's notes */
static void t_new_theme_isr_race(void)
{
    tg_cur = "new_theme_isr_race";
    for (int c = 0; c < 4; c++) {
        static const uint32_t AT[4] = {0, 7, 14, 15};
        fg_par_t p1;
        uint32_t l0s[3], R, n = 0;
        fs_scene(15, 2, 20);
        tg_start();
        fs_to(3 * 16 + AT[c]);
        tg_P.mach.sc[0].trk[0].seed += 700, tg_P.mach.sc[0].trk[1].seed += 701;   /* (the first half ...) */
        fs_to(3 * 16 + AT[c] + 1);                    /* (... the interrupt's sixteenth: at 15, bar 4's line) */
        tg_P.mach.sc[0].trk[2].seed += 702, tg_P.mach.sc[0].trk[3].seed += 703;
        TG_CHECK(fs_new_theme(0, 0));                 /* (the rest; then the request: fug_t untouched by the call) */
        if (c == 1) {                                 /* (the request posted again in the same bar, the seeds as they are:
                                                       * still one restart; fug_t untouched by the call) */
            static fug_t b4;
            fs_to(3 * 16 + AT[c] + 3);
            b4 = tg_S.fug;
            seq_fug_restart(&tg_S, 0);
            TG_CHECK(!memcmp(&b4, &tg_S.fug, sizeof b4));
        }
        R = AT[c] + 1 < 16 ? 4 : 5;                   /* (the line after the request) */
        l0s[0] = tg_S.fug.l0;
        for (uint32_t x = 3 * 16 + AT[c] + 4; x < 12 * 16; x++) {
            fs_to(x);
            if (tg_S.fug.l0 != l0s[n ? 1 : 0] && n < 2)
                l0s[++n] = tg_S.fug.l0;
        }
        if (n != 1 || l0s[1] != R)
            printf("  the request at sixteenth %u: l0 %u, %u changes (the last %u), wanted %u\n", (unsigned)AT[c],
                   (unsigned)l0s[0], (unsigned)n, (unsigned)l0s[n], (unsigned)R);
        TG_CHECK(n == 1 && l0s[1] == R && tg_S.fug.l0 == R);
        fs_par_of(&p1, 15, 0);
        fs_oracle(&p1, 6);
        fs_heard();
        for (int t = 0; t < 4; t++)
            fs_match(t, (int)R, (int)R + 6, (int)R, "the race: the new score from the restart's line");
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
/* scene 2: a black key's in fugue mode from scene 1 (mach_scene_new: the leader's seed kept, the others fresh, ENTRY
 * development) */
static void fs_black(void)
{
    tg_P.mach.mode = MODE_FUGUE;
    mach_scene_new(&tg_P.mach, 1, 0, 0xB1ACu);
    tg_P.scene[1] = tg_P.scene[0];
}
/* t_black_keep_theme: the black key's scene keeps the subject (seed[0]: fg_subject the same), voices 2-4 differ, it is a
 * development scene (ENTRY 1, the Strictness kept); cued in bar 3, from bar 4 it plays its cycle from its bar 0 (the
 * oracle's), every voice with notes from its first bar (no staggered entries); not in fugue mode (song): fresh seeds,
 * ENTRY kept */
static void t_black_keep_theme(void)
{
    fg_par_t p0, p1;
    fg_ev_t e0[FG_NEV], e1[FG_NEV];
    int n0, n1, nv = 0, nr = 0;
    tg_cur = "black_keep_theme";
    fs_scene(15, 2, 20);
    tg_P.mach.sc[0].rsv = 86;
    fs_black();
    TG_CHECK(mach_scene(&tg_P.mach, 1) && tg_P.mach.sc[1].rsv == 128 + 86);
    TG_CHECK(tg_P.mach.sc[1].trk[0].seed == tg_P.mach.sc[0].trk[0].seed);
    for (int t = 1; t < 4; t++)
        TG_CHECK(tg_P.mach.sc[1].trk[t].seed != tg_P.mach.sc[0].trk[t].seed);
    fs_par_of(&p0, 15, 0);
    fs_par_of(&p1, 15, 1);
    n0 = fg_subject(&p0, e0), n1 = fg_subject(&p1, e1);
    TG_CHECK(n0 == n1 && !memcmp(e0, e1, (size_t)n0 * sizeof e0[0]) && fg_stamp(&p0, 0) == fg_stamp(&p1, 0));
    TG_CHECK(p1.dev && fg_stamp(&p0, 1) != fg_stamp(&p1, 1));
    tg_start();
    fs_to(3 * 16 + 5);
    seq_cue_scene(&tg_S, 1, 0);
    fs_to(8 * 16);
    TG_CHECK(tg_S.scene == 1 && tg_S.fug.l0 == 4 && tg_S.fug.late == 1);
    fs_heard();
    fs_oracle(&p1, 4);
    for (int t = 0; t < 4; t++) {                    /* (no staggered entries: the cycle's episode from its first bar,
                                                      * its 4th voice free or resting through it, as Task 7 writes it) */
        int on = 0;
        fs_match(t, 4, 8, 4, "the keep-theme scene from its bar 0");
        for (int k = 0; k < 16; k++)
            on += fs_h[t][4 * 16 + k] != 0;
        nv += on > 0, nr += fs_ob[0].role[t] == FG_RO_REST;
    }
    printf("  the development scene's bar 0: %d voices sound, %d rest (an episode: its 4th free or resting)\n", nv, nr);
    TG_CHECK(nv >= 3 && nr <= 1 && fs_ob[0].sect == FG_SE_CYCLE);
    tg_stop();
    fs_scene(15, 2, 20);                              /* (song mode: a black key's scene as ever: fresh seeds, ENTRY kept) */
    tg_P.mach.sc[0].rsv = 86;
    tg_P.mach.mode = MODE_SONG;
    mach_scene_new(&tg_P.mach, 1, 0, 0xB1ACu);
    TG_CHECK(tg_P.mach.sc[1].rsv == 86 && tg_P.mach.sc[1].trk[0].seed != tg_P.mach.sc[0].trk[0].seed);
    printf("ok %s\n", tg_cur);
}
/* the cue lane's slices for bar B: the most in one sixteenth of bar B - 1, and at its line (sixteenth 16 B) */
static int fs_dev_slices(uint32_t B, int *line, int *score)
{
    int most = 0;
    *score = 0;
    for (uint32_t x = 16 * (B - 1); x < 16 * B; x++) {
        int n = 0;
        for (int j = 0; j < pr_n && j < 8192; j++)
            n += pr_at[j] == x && pr_bar[j] == B && pr_ln[j];
        most = n > most ? n : most;
    }
    for (int j = 0; j < pr_n && j < 8192; j++)
        *score += pr_bar[j] == B && pr_ln[j] && pr_i[j] < 0x10;
    *line = fs_slices_at(16 * B, B);
    return most;
}
/* t_dev_cue_early: the keep-theme development scene cued at sixteenth 3 of bar 3: bar 4 (its bar 0, every voice) built in
 * bar 3 by the cue lane, no sixteenth with more than one slice of it, none at the line (not late), the score's precompute
 * not run (the scene's score is the one playing's: taken); its notes the oracle's. Cued at 0 and 6 too */
static void t_dev_cue_early(void)
{
    tg_cur = "dev_cue_early";
    for (int c = 0; c < 3; c++) {
        static const uint32_t AT[3] = {0, 3, 6};
        fg_par_t p1;
        int line, score, most;
        fs_scene(15, 3, 60);
        fs_black();
        tg_start();
        fs_to(3 * 16 + AT[c]);
        pr_n = 0;
        seq_cue_scene(&tg_S, 1, 0);
        fs_to(8 * 16);
        most = fs_dev_slices(4, &line, &score);
        if (most != 1 || line || score || tg_S.fug.late != 1)
            printf("  cued at sixteenth %u: at most %d slices a sixteenth, %d at the line, %d score steps, late %u\n",
                   (unsigned)AT[c], most, line, score, tg_S.fug.late);
        TG_CHECK(most == 1 && !line && !score && tg_S.fug.late == 1);
        fs_par_of(&p1, 15, 1);
        fs_oracle(&p1, 4);
        fs_heard();
        for (int t = 0; t < 4; t++)
            fs_match(t, 4, 8, 4, "the development scene cued early");
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
/* t_dev_cue_late: cued at sixteenths 8, 11, 13, 14 and 15: two slices a sixteenth once one each would not finish by the
 * line, the rest at the line (late); bar 4 complete at its line either way (the oracle's notes); the slices at the line
 * printed (eng_bench.sh fugue_dev counts the blocks against the CPU gate) */
static void t_dev_cue_late(void)
{
    tg_cur = "dev_cue_late";
    for (int c = 0; c < 5; c++) {
        static const uint32_t AT[5] = {8, 11, 13, 14, 15};
        fg_par_t p1;
        int line, score, most;
        fs_scene(15, 3, 60);
        fs_black();
        tg_start();
        fs_to(3 * 16 + AT[c]);
        pr_n = 0;
        seq_cue_scene(&tg_S, 1, 0);
        fs_to(8 * 16);
        most = fs_dev_slices(4, &line, &score);
        printf("  cued at sixteenth %u: at most %d slices a sixteenth before the line, %d at it, late %u\n",
               (unsigned)AT[c], most, line, tg_S.fug.late);
        TG_CHECK(most <= 2 && !score && tg_S.scene == 1 && tg_S.fug.l0 == 4);
        TG_CHECK(line <= (AT[c] <= 13 ? 0 : AT[c] == 14 ? 2 : FG_BAR_STEPS));   /* (the fallback: done ahead from 13;
                                                      * at 14 two slices left for the line; at 15 the cue lane had none) */
        TG_CHECK(tg_S.fug.late == (AT[c] <= 13 ? 1 : 2));
        fs_par_of(&p1, 15, 1);
        fs_oracle(&p1, 4);
        fs_heard();
        for (int t = 0; t < 4; t++)
            fs_match(t, 4, 8, 4, "the development scene cued late");
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
/* t_fg_song_slot_repeat: song mode, the song's slots scene 1, scene 1 (3 bars each, looped; Strictness 80 and a
 * development scene): the second pass equals the first (each slot the scene's fugue from its bar 0), bar for bar on every
 * voice; the restart read ahead (the cue lane: not late); the song's bar count (sc_bar) counts on over the slots */
static void t_fg_song_slot_repeat(void)
{
    fg_par_t p;
    tg_cur = "fg_song_slot_repeat";
    for (int c = 0; c < 2; c++) {
        fs_scene(15, 3, 60);
        tg_P.mach.sc[0].rsv = (uint8_t)(c ? 128 + 81 : 81);
        tg_P.song.len = 2, tg_P.song.loop = 1;
        tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = 3;
        tg_P.song.slot[1].scene = 0, tg_P.song.slot[1].rep = 3;
        tg_S.song_on = 1;
        tg_start();
        fs_to(12 * 16);
        if (tg_S.fug.late != 1 || tg_S.fug.l0 != 12 || tg_S.sc_bar < 9)
            printf("  the slot again (%s): late %u, l0 %u, sc_bar %u\n", c ? "development" : "exposition",
                   tg_S.fug.late, (unsigned)tg_S.fug.l0, (unsigned)tg_S.sc_bar);
        TG_CHECK(tg_S.fug.late == 1 && tg_S.fug.l0 == 12 && tg_S.sc_bar >= 9);   /* (at song bar 12's first sixteenth:
                                                      * the fifth slot's line; the scene's count on from 0) */
        fs_par_of(&p, 15, 0);
        fs_oracle(&p, 3);
        fs_heard();
        for (int b = 0; b < 12; b += 3)
            for (int t = 0; t < 4; t++)
                fs_match(t, b, b + 3, b, "the song's slot again: the scene's fugue from its bar 0");
        tg_stop();
        tg_S.song_on = 0, tg_P.song.len = 0;
    }
    printf("ok %s\n", tg_cur);
}
/* t_song_slot_short: a song slot of 4 bars (rep 4), looped, on an exposition scene: the fugue's first entrant alone again
 * at bars 0, 4 and 8, each time with the subject (documented: a slot shorter than the exposition never gets past it) */
static void t_song_slot_short(void)
{
    fg_par_t p;
    int lead;
    tg_cur = "song_slot_short";
    fs_scene(15, 2, 20);
    tg_P.song.len = 1, tg_P.song.loop = 1;
    tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = 4;
    tg_S.song_on = 1;
    tg_start();
    fs_to(12 * 16);
    fs_par_of(&p, 15, 0);
    fs_oracle(&p, 4);
    lead = fs_sc.ord[0];
    fs_heard();
    for (int b = 0; b < 12; b += 4) {
        TG_CHECK(fs_alone(lead, b) && fs_heard_subject(lead, b));
        for (int t = 0; t < 4; t++)
            fs_match(t, b, b + 4, b, "a 4-bar slot: the exposition again each time");
    }
    tg_stop();
    tg_S.song_on = 0, tg_P.song.len = 0;
    printf("ok %s\n", tg_cur);
}
/* ---- fugue T12 fix ---- */
/* the score steps (fug_slice's trace below 0x10) run at song sixteenth x for bar B, any lane */
static int fs_score_at(uint32_t x, uint32_t B)
{
    int n = 0;
    for (int j = 0; j < pr_n && j < 8192; j++)
        n += pr_at[j] == x && pr_bar[j] == B && pr_i[j] < 0x10;
    return n;
}
/* t_dev_cue_prep (I-1): scene 2 a development scene with another theme (a black key's, its leader's seed then changed),
 * cued after bar 3's last sixteenth ran (the cue lane has none: the review's sbev 32). c 0: the main loop's score made
 * first (fug_cue_prep, as engine_scene; fug_t not written by it): the line of bar 4 runs no score step; c 1: no score
 * made ahead: the line makes it (the fallback); c 2: made ahead, then the cued scene's leader seed edited before the line
 * (its theme another again): not taken, the line makes it. fg T13 fix (M2): each other parameter fug_take compares, edited
 * the same way after the score was made: c 3 the cued scene's key, c 4 THEME (the leader's record: 2 -> 1), c 5 the
 * voice set (the bass's player off: three voices): not taken, the line makes it. Bar 4 on: the scene's fugue from its
 * bar 0, the oracle's notes (the edited parameters'), every time */
static void t_dev_cue_prep(void)
{
    static const char *const WHAT[6] = {"made ahead", "not made ahead", "made ahead, then the theme edited",
                                        "made ahead, then the key turned", "made ahead, then THEME 2 -> 1",
                                        "made ahead, then the bass taken out"};
    tg_cur = "dev_cue_prep";
    for (int c = 0; c < 6; c++) {
        static fug_t b4;
        fg_par_t p1;
        int sl, line;
        fs_scene(15, 3, 60);
        fs_black();
        tg_P.mach.sc[1].trk[0].seed = (uint16_t)(tg_P.mach.sc[1].trk[0].seed + 4321u);   /* (another theme) */
        tg_start();
        fs_to(3 * 16 + 15);                           /* (sixteenth 15's slice ran: none left before the line) */
        pr_n = 0;
        if (c != 1) {
            b4 = tg_S.fug;
            fug_cue_prep(&tg_S, 1);
            TG_CHECK(!memcmp(&b4, &tg_S.fug, sizeof b4) && tg_S.fug_pre_ok == 1 && !tg_S.fug_pre_busy);
        }
        seq_cue_scene(&tg_S, 1, 0);
        if (c == 2)
            tg_P.mach.sc[1].trk[0].seed = (uint16_t)(tg_P.mach.sc[1].trk[0].seed + 77u);
        else if (c == 3)
            tg_P.scene[1].brain_key = (uint8_t)((tg_P.scene[1].brain_key + 3) % 12);
        else if (c == 4) {
            gen_t g;
            gen_load(&tg_P, 0, GK_FUGUE, 0, &g);
            g.fg.theme = (uint8_t)(g.fg.theme == 1 ? 2 : 1);
            TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
        } else if (c == 5)
            tg_P.mach.sc[1].trk[3].pl = MACH_PL_OFF;
        fs_to(8 * 16);
        sl = fs_score_at(4 * 16, 4), line = fs_slices_at(4 * 16, 4);
        printf("  %s: %d score steps at the line, %d slices there, late %u\n", WHAT[c], sl, line, tg_S.fug.late);
        TG_CHECK(tg_S.scene == 1 && tg_S.fug.l0 == 4 && tg_S.fug.late == 2 && line >= 1);
        TG_CHECK(c == 0 ? sl == 0 : sl >= 1);
        TG_CHECK(!tg_S.fug_pre_busy);
        fs_par_of(&p1, c == 5 ? 7u : 15u, 1);
        fs_oracle(&p1, 4);
        fs_heard();
        for (int t = 0; t < (c == 5 ? 3 : 4); t++)
            fs_match(t, 4, 8, 4, "a development scene with another theme, cued after the bar's last sixteenth");
        tg_stop();
    }
    printf("ok %s\n", tg_cur);
}
/* t_req_other_scene (M2, the review's R4): scene 2 cued in bar 3, NEW THEME on scene 2 then (its request: scene 2's),
 * the cue cancelled (scene 1 cued again: the scene playing, no cue) before the line: at bar 4's line the request is
 * consumed and dropped; scene 1 plays on, its fugue not restarted (l0 0), its notes the oracle's from bar 0 */
static void t_req_other_scene(void)
{
    fg_par_t p0;
    tg_cur = "req_other_scene";
    fs_scene(15, 2, 20);
    fs_black();
    tg_start();
    fs_par_of(&p0, 15, 0);
    fs_to(3 * 16 + 4);
    seq_cue_scene(&tg_S, 1, 0);
    TG_CHECK(fs_new_theme(1, 500));
    fs_to(3 * 16 + 8);
    seq_cue_scene(&tg_S, 0, 0);                       /* (the cue off) */
    TG_CHECK(tg_S.cue >= NSCENE && tg_S.fug_restart_req == 2);
    fs_to(8 * 16);
    if (tg_S.fug.l0 != 0 || tg_S.scene != 0 || tg_S.fug_restart_req)
        printf("  scene %d, l0 %u, the request %u\n", tg_S.scene, (unsigned)tg_S.fug.l0, tg_S.fug_restart_req);
    TG_CHECK(tg_S.scene == 0 && tg_S.fug.l0 == 0 && !tg_S.fug_restart_req);
    fs_oracle(&p0, 8);
    fs_heard();
    for (int t = 0; t < 4; t++)
        fs_match(t, 0, 8, 0, "another scene's request dropped: the scene playing goes on");
    tg_stop();
    printf("ok %s\n", tg_cur);
}
/* t_take_in_place: a lane's score 30 bars into a development scene (its walk's cache valid, past bar 0); scene 2 another
 * theme. In place: fg_score_step 0 and 1 for scene 2's parameters; taken: the main loop's (fug_cue_prep) through
 * fug_take. The two the same in every field those steps write (the subject and answer to their counts), and in the rest */
static void t_take_in_place(void)
{
    static fg_score_t stale, a, b;
    fg_par_t p;
    unsigned cl;
    tg_cur = "take_in_place";
    fs_scene(15, 3, 60);
    tg_P.mach.sc[0].rsv = 128 + 81;
    fs_black();
    tg_P.mach.sc[1].trk[0].seed = (uint16_t)(tg_P.mach.sc[1].trk[0].seed + 4321u);
    tg_start();
    fs_to(30 * 16 + 3);
    stale = tg_S.fug.ln[0].sc;
    TG_CHECK(stale.fok == FG_FOK && stale.fb0 > 0);
    TG_CHECK(fug_read(&tg_S, 1, &p, &cl) == 15u);
    a = stale;
    fg_score_step(&a, &p, 0);
    fg_score_step(&a, &p, 1);
    b = stale;
    fug_cue_prep(&tg_S, 1);
    TG_CHECK(fug_take(&tg_S, &b, &p) && !tg_S.fug_pre_busy);
    TG_CHECK(a.nc == b.nc && a.L == b.L && a.order == b.order && a.ns == b.ns && a.nv == b.nv && a.na == b.na);
    TG_CHECK(!memcmp(a.last, b.last, sizeof a.last) && !memcmp(a.ob, b.ob, sizeof a.ob) &&
             !memcmp(a.harm, b.harm, sizeof a.harm) && a.stamp == b.stamp && a.fok == b.fok && !a.fok);
    TG_CHECK(!memcmp(a.ord, b.ord, a.nv) && !memcmp(a.subj, b.subj, a.ns * sizeof a.subj[0]) &&
             !memcmp(a.ans, b.ans, a.na * sizeof a.ans[0]));
    TG_CHECK(a.pv == b.pv && a.pnt == b.pnt && a.ptw == b.ptw && a.fb0 == b.fb0 && a.fk == b.fk && a.fkd == b.fkd &&
             a.fdv == b.fdv && !memcmp(&a.rl, &b.rl, sizeof a.rl) && a.rk == b.rk && !memcmp(a.am, b.am, sizeof a.am));
    TG_CHECK(!memcmp(a.cs, b.cs, sizeof a.cs) && !memcmp(&a.w, &b.w, sizeof a.w) && !memcmp(a.tg, b.tg, sizeof a.tg) &&
             !memcmp(a.o, b.o, sizeof a.o));
    tg_stop();
    printf("ok %s\n", tg_cur);
}
/* t_rs_line_only (M3, the review's R10: fug_land's f->l0 == P): song mode, slots scene 1 then scene 1 again, 3 bars each;
 * the second slot's restart read ahead in bar 2 (the cue lane's bar 0 of the scene, rs); the song turned off at bar 2's
 * sixteenth 9, before the line: no restart (l0 0), the restart's bar not landed; bars 0-6 the scene's fugue from bar 0
 * (bar 3 its fugue bar 3, not 0). Development and exposition scenes */
static void t_rs_line_only(void)
{
    fg_par_t p;
    tg_cur = "rs_line_only";
    for (int c = 0; c < 2; c++) {
        int rs = 0;
        fs_scene(15, 3, 60);
        tg_P.mach.sc[0].rsv = (uint8_t)(c ? 128 + 81 : 81);
        tg_P.song.len = 2, tg_P.song.loop = 1;
        tg_P.song.slot[0].scene = 0, tg_P.song.slot[0].rep = 3;
        tg_P.song.slot[1].scene = 0, tg_P.song.slot[1].rep = 3;
        tg_S.song_on = 1;
        tg_start();
        fs_to(2 * 16 + 9);
        rs = tg_S.fug.ln[1].rs && (tg_S.fug.ln[1].bb == 4u || tg_S.fug.tb[FUG_NSLOT] == 4u);
        TG_CHECK(rs);                                 /* (the restart's bar 0 built or being built for bar 3) */
        tg_S.song_on = 0;
        fs_to(7 * 16);
        if (tg_S.fug.l0 != 0)
            printf("  the song off before the slot's line (%s): l0 %u\n", c ? "development" : "exposition",
                   (unsigned)tg_S.fug.l0);
        TG_CHECK(tg_S.fug.l0 == 0 && tg_S.scene == 0);
        if (tg_S.fug.late != 1 || fs_slices_at(3 * 16, 3))
            printf("  late %u, %d slices of bar 3 at its line\n", tg_S.fug.late, fs_slices_at(3 * 16, 3));
        TG_CHECK(tg_S.fug.late == 1 && !fs_slices_at(3 * 16, 3));   /* (the review's R10: a restart's bar landed at
                                                      * another line is built again there, late) */
        fs_par_of(&p, 15, 0);
        fs_oracle(&p, 7);
        fs_heard();
        for (int t = 0; t < 4; t++)
            fs_match(t, 0, 7, 0, "the song off before a restart's line: the fugue goes on");
        tg_stop();
        tg_P.song.len = 0;
    }
    printf("ok %s\n", tg_cur);
}
#endif

static void fs_snap_hook(void)
{
#if LIVE
    fs_snap_hook_live();
#endif
}

int main(int argc, char **argv)
{
#if LIVE
    static const struct { const char *name; void (*fn)(void); } T5B[] = {   /* (and Task 6's) */
        {"t_fg_plays_table", t_fg_plays_table}, {"t_fg_slices", t_fg_slices},
        {"t_fg_slices_voice1_baked", t_fg_slices_voice1_baked},
        {"t_fg_slices_all_but_one_baked", t_fg_slices_all_but_one_baked}, {"t_fg_late_slice", t_fg_late_slice},
        {"t_fg_stale_left", t_fg_stale_left},
        {"t_fg_hot_edit", t_fg_hot_edit}, {"t_fg_tie", t_fg_tie}, {"t_fg_voice_set_stored", t_fg_voice_set_stored},
        {"t_fg_collision", t_fg_collision}, {"t_fg_bar0_compose", t_fg_bar0_compose}, {"t_fg_notes_end", t_fg_notes_end},
        {"t_fg_scene_line_compose", t_fg_scene_line_compose}, {"t_fg_scene_off_line", t_fg_scene_off_line},
        {"t_fg_harmony_drives", t_fg_harmony_drives}, {"t_fg_harmony_altered", t_fg_harmony_altered},
        {"t_fg_harmony_scene", t_fg_harmony_scene},
        {"t_fg_service_order", t_fg_service_order}, {"t_fg_voice1_muted", t_fg_voice1_muted},
        {"t_fg_voice1_baked", t_fg_voice1_baked}, {"t_fg_follow_moved", t_fg_follow_moved},
        {"t_fg_leader_compose", t_fg_leader_compose}, {"t_voice1_leaves", t_voice1_leaves}, {"t_fg_view", t_fg_view},
        {"t_fg_r1_line", t_fg_r1_line}, {"t_fg_cue_ahead", t_fg_cue_ahead}, {"t_fg_scene_now_build", t_fg_scene_now_build},
        {"t_fg_pipeline", t_fg_pipeline}, {"t_fg_edit_latency", t_fg_edit_latency},
        {"t_fg_cue_cancel", t_fg_cue_cancel}, {"t_fg_cue_cancel_compose", t_fg_cue_cancel_compose},
        {"t_fg_voice_late", t_fg_voice_late}, {"t_fg_key_follow", t_fg_key_follow}, {"t_fg_song_ahead", t_fg_song_ahead},
        {"t_fg_late_compose", t_fg_late_compose},
        {"t_fg_late_compose_kept", t_fg_late_compose_kept}, {"t_fg_cycle_plays", t_fg_cycle_plays},
        {"t_fg_articulation", t_fg_articulation}, {"t_fg_form_walk", t_fg_form_walk},
        {"t_fg_late_walk", t_fg_late_walk}, {"t_fg_song_edit", t_fg_song_edit},
        {"t_fg_cue_late_walk", t_fg_cue_late_walk}, {"t_fg_s16_leader", t_fg_s16_leader},
        {"t_new_theme_restart", t_new_theme_restart}, {"t_new_theme_isr_race", t_new_theme_isr_race},
        {"t_black_keep_theme", t_black_keep_theme}, {"t_dev_cue_early", t_dev_cue_early},
        {"t_dev_cue_late", t_dev_cue_late}, {"t_fg_song_slot_repeat", t_fg_song_slot_repeat},
        {"t_song_slot_short", t_song_slot_short}, {"t_dev_cue_prep", t_dev_cue_prep},
        {"t_req_other_scene", t_req_other_scene}, {"t_rs_line_only", t_rs_line_only},
        {"t_take_in_place", t_take_in_place}};
    fs_row = GEN_ENG[PL_FUGUE - PL_STARS];
    if (argc > 1) {                                  /* (gen_fugue_test_live t_NAME: that Task 5b test alone) */
        for (int i = 0; i < (int)(sizeof T5B / sizeof T5B[0]); i++)
            if (!strcmp(argv[1], T5B[i].name)) {
                T5B[i].fn();
                return 0;
            }
        printf("gen_fugue: no test %s\n", argv[1]);
        return 2;
    }
#else
    (void)argv;
    if (argc > 1)
        return 2;
#endif
    t_fg_plp();
    t_fg_kit_off();
#if LIVE
    t_fg_due();
    t_fg_on_grid();
    t_fg_release();
#endif
    t_busy_clamp();
#if MOD_SONG && SONG_LIVE
    t_speed_byte_guard();
    t_fol_span_fugue();
#endif
#if LIVE
    for (int i = 0; i < (int)(sizeof T5B / sizeof T5B[0]); i++)
        T5B[i].fn();
#endif
    printf("gen_fugue (%s): ok\n", LIVE ? "live" : "held back");
    return 0;
}
#endif
