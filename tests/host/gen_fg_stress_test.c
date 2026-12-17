/* SPDX-License-Identifier: GPL-3.0-only */
/* Fugue Task 15 (the plan's Step 1, t_fg_stress): the fugue machine's stress, as the simulator plays it on the Deep Hauser
 * fugue configuration (LOOM_MODS=jacquard,voile,song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=fiber:
 * its package's, Jacquard and Voile since up R1). This program
 * writes the scenario (stdout); tests/host/gen_fg_stress_test.sh runs it there twice and checks it. Every choice below is
 * fixed (the run is the same every time):
 *   the scenes      fugue mode from a blank project (KNOB 1 one detent at a time: compose -> song -> fugue), scene 1 the
 *                   fugue's; black keys 1-6 make scenes 2-7 (each a development scene keeping the theme); then each its
 *                   ENTRY and Strictness (1 exposition 100, 2 development 0, 3 exposition 0, 4 development 100, 5
 *                   exposition 100, 6 development 0, 7 development 100), BUSY high on all four voices, entropy 100 on
 *                   voice 1 (the leader: the S16 redraws), the other voices' entropy 20; THEME 2 (the default)
 *   tracks 5-8      compose patterns (the LOOM-8 scenes' pattern 1), track 6 a Stars track
 *   the song        the Song page's chain: scene 7 for 22 bars (the bake's), then scenes 1-6 2 bars each (34 bars), looped;
 *                   300 BPM, 96 bars, then stop
 *   the events      bar 1 BAKE FUGUE in scene 7 (a development scene: its window the cycle's slot 5, bars 9-12, clean:
 *                   "BAKE AT BAR 9"); it lands at bar 13's line (every voice baked); bar 20 its undo, then NEW THEME, both
 *                   mid-bar (fg T15 fix, review p-1's corner: NEW THEME's stage replaces the undone bake's while its
 *                   patterns still play; they are emptied at bar 21's line, where the voices are live again and scene 7's
 *                   fugue restarts, an exposition); bar 25 BAKE
 *                   FUGUE in scene 2's 2-bar slot (armed for a window past the slot: lost at bar 27's scene change,
 *                   nothing kept); bar 40 a panic (ALL NOTES OFF) mid-bar; bar 60 FOLLOW 1 -> 5
 *   the checks      every bar: the song's slot and scene, no late sound (sndlate 0), the mix finite (heals 0); no bake
 *                   half-written (bakehalf 0) on every bar but those a bake legitimately holds unnamed steps in (bars 9-12,
 *                   recording); the bakes' states at their bars
 *                   (armed, done or lost, idle again); the fugue's late bar lines (fglate) at bar 1 and at the end; at the end:
 *                   every note the sequencer started has had its note off (seqheld 0: a stuck note; restrike 0: no note
 *                   started on a tag still held, the stuck note a later note on that tag would hide), no voice left
 *                   (voices 0), the fugue's late bar lines (fglate) at most FG_LATE_MAX (set from the measurement: the
 *                   report), the refusals counted and printed (gendrops per track, gendropall), V15's sectors untouched
 *                   (protwrites 0), and the note log's hash (notelogh: in order, and as a set with each note's song tick)
 *                   printed for the script's second run to equal; the refusals pinned at their measured 0 (gendrops,
 *                   gendropall: fg T15 fix, review m-6)
 *   gen_fg_stress_test > build/gen/fg_stress.xy */
#include <stdio.h>

#define BARS 96
#define NSLOT 7
#define FG_LATE_MAX 1                 /* (the fugue's bar lines that found their bar unfinished: measured 1, the transport's
                                       * start into scene 7, a development scene, whose full four-voice bar 0 is built at
                                       * its own line; none in the 96 bars after: Task 15) */
static const int SLOT[NSLOT] = {7, 1, 2, 3, 4, 5, 6};                     /* the song: a slot's scene */
static const int REP[NSLOT] = {22, 2, 2, 2, 2, 2, 2};                     /* ... and its bars */
static const int RSV[8] = {0, 101, 129, 1, 229, 101, 129, 229};           /* scene 1..7's byte: ENTRY (bit 7) and strict + 1 */

static void sel_row(const char *row)                                         /* a SEL list's row, taken */
{
    printf("tap SEL\nwait 20\nrow %s\nwait 20\ntap SEL\nwait 20\n", row);
}
static int slot_of_bar(int b, int *in)                                       /* bar b (1-based): its slot (0-based) */
{
    int len = 0, x;
    for (int i = 0; i < NSLOT; i++)
        len += REP[i];
    x = (b - 1) % len;
    for (int i = 0; i < NSLOT; i++) {
        if (x < REP[i]) {
            *in = x;
            return i;
        }
        x -= REP[i];
    }
    return 0;
}

int main(void)
{
    double at = 0;                                                           /* the song position, in bars, from the start */
    printf("# needs: dhfuguelive\n# (written by tests/host/gen_fg_stress_test.c: the fugue machine's stress, fugue Task 15)\n");
    printf("wait 300\nbpm 120\nlisten\n");
    printf("tap HOME\nexpect page Mode\nturn K1 1\nexpect listopen 0\nexpect machmode 2\nturn K1 1\nexpect listopen 0\n"
           "expect machmode 1\nexpect machscenes 1\ntap HOME\nexpect page Machine\n");
    for (int sc = 2; sc <= 7; sc++)                                          /* (stopped: at once; each from the one before) */
        printf("tapkey b%d\nwait 100\nexpect scene %d\n", sc - 1, sc);
    printf("expect machscenes 127\n");
    for (int sc = 1; sc <= 7; sc++) {
        printf("machset %d 1 rsv %d\n", sc, RSV[sc]);
        for (int t = 1; t <= 4; t++)
            printf("machset %d %d speed 3\nmachset %d %d entropy %d\n", sc, t, sc, t, t == 1 ? 100 : 20);
        printf("expect machpl%d.1 13\nexpect machpl%d.4 13\n", sc, sc);
    }
    /* tracks 5-8: compose patterns, track 6 a Stars track */
    printf("pat 5 1 16\nnotes 5 1 1 2 100 C3\nnotes 5 1 5 1 90 Eb3\nnotes 5 1 9 2 100 G3\nnotes 5 1 13 1 80 Bb3\n");
    printf("knob 6 player stars\nexpect par6.player 6\n");
    printf("pat 7 1 16\nnotes 7 1 1 4 90 C4 Eb4 G4\nnotes 7 1 9 4 90 Ab3 C4 Eb4\n");
    printf("pat 8 1 8\nnotes 8 1 1 1 110 C5\nnotes 8 1 3 0.5 100 G4\nnotes 8 1 6 1 100 Bb4\n");
    printf("song");
    for (int i = 0; i < NSLOT; i++)
        printf(" %d:%d", SLOT[i], REP[i]);
    printf("\nsongloop 1\nscene 7\nwait 100\nexpect bakehalf 0\n");
    printf("seqbpm 300\nnotelog 1000000000\n");
    sel_row("PLAY SONG");
    printf("wait 20\nexpect playing 1\ntap HOME\nexpect page Machine\n");
    for (int b = 1; b <= BARS; b++) {
        int in, sl = slot_of_bar(b, &in);
        double q = b - 1 + 0.25;
        printf("bars %.4f\n", q - at);
        at = q;
        printf("# bar %d: slot %d (its bar %d), scene %d\n", b, sl + 1, in + 1, SLOT[sl]);
        printf("expect songpos %d\nexpect scene %d\nexpect sndlate 0\nexpect heals 0\n", sl + 1, SLOT[sl]);
        if (!(b >= 9 && b <= 12))                                            /* (a bake recording) */
            printf("expect bakehalf 0\n");
        if (b == 1)
            printf("expect fglate <%d\n", FG_LATE_MAX + 1);
        if (b == 1 || b == 25) {                                            /* the bakes: B (lands), A (lost) */
            sel_row("BAKE FUGUE");
            printf("said BAKE AT BAR%s\nexpect bakestate 1\nexpect bakemask 15\n", b == 1 ? " 9" : "");
        }
        if (b == 9)
            printf("expect bakestate 2\n");
        if (b == 13)                                                         /* B landed at the line */
            printf("expect bakestate 0\nexpect machbaked7.1 >0\nexpect machbaked7.4 >0\n");
        if (b == 20) {                                                       /* its undo, then NEW THEME, mid-bar */
            printf("bars 0.25\n");
            at += 0.25;
            printf("press HOME\ntap REC\nrelease HOME\nwait 20\nlastsaid UNDO|S7 fugue bake\nexpect fbredo 1\n");
            printf("actrun NEW_THEME\nwait 20\nlastsaid NEW THEME|exposition\nexpect fbredo 0\n");
        }
        if (b == 21)                                                         /* (the undo landed at bar 21's line, its
                                                                              * patterns emptied there: bakehalf 0) */
            printf("expect machbaked7.1 0\nexpect machbaked7.4 0\n");
        if (b == 26)
            printf("expect bakestate 1\n");
        if (b == 27)                                                         /* A lost at the scene change */
            printf("expect bakestate 0\nexpect machbaked2.1 0\nexpect machbaked2.4 0\n");
        if (b == 40) {                                                       /* the panic, mid-bar */
#ifdef FG_STRESS_RED
            printf("dropoff %d\n", FG_STRESS_RED);                           /* (RED only: the hook drops note offs) */
#endif
            printf("bars 0.25\n");
            at += 0.25;
            sel_row("ALL NOTES OFF");
            printf("said ALL NOTES OFF\nexpect playing 1\n");
        }
        if (b == 60)                                                         /* FOLLOW moved */
            printf("param 9 e1 5\nexpect par9.e1 5\n");
    }
    printf("bars %.4f\n", BARS - at);                                       /* the 96 bars, then stop */
    printf("tap PLAY\nwait 20\nexpect playing 0\nexpect seqheld 0\nexpect restrike 0\nexpect sndlate 0\nexpect bakestate 0\nexpect bakehalf 0\n");
    printf("expect fglate <%d\n", FG_LATE_MAX + 1);
    printf("expect notelogh 0\n");
    printf("wait 4000\nexpect voices 0\n");
    for (int t = 1; t <= 8; t++)
        printf("expect voices_trk %d 0\n", t);
    printf("expect heals 0\nexpect protwrites 0\nexpect gendropall 0\n");
    for (int t = 1; t <= 8; t++)                                             /* (each track's refusals: measured 0) */
        printf("expect gendrops%d 0\n", t);
    return 0;
}
