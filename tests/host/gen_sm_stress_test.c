/* SPDX-License-Identifier: GPL-3.0-only */
/* Song machine Task 18 (the plan's Task 20 Step 1, t_sm_stress, pulled forward for the Deep Hauser demo): the song machine's
 * stress, as the simulator plays it on the Deep Hauser song configuration (LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber:
 * no Jacquard, no Voile (before up R1), the Fiber pack). This program writes the scenario (stdout); tests/host/gen_sm_stress_test.sh runs it
 * on that simulator and checks it. Every choice below is fixed (the run is the same every time):
 *   the song        all 11 machine scenes, 1-bar slots, each scene a style (the six in turn), its own speeds, entropies and
 *                   seeds, the style's sounds and four of its own (one a kit on a synth track, one a synth on the kit
 *                   track: both refused); scenes 1, 3 and 7 two slots in a row (14 slots), so a bake can record in
 *                   them; tracks 5-8 compose patterns (track 6 a Stars track); 300 BPM, looped, 64 bars, then stop
 *   three bakes     A scene 7 track 3 (Stars, a 16-step loop) armed in bar 9, its loop bar 10, ending on bar 11's scene
 *                   change; B scene 3 track 2 (Stars on a 24-step pattern: its loop from the scene's line + 1 1/2 bars)
 *                   armed in bar 18, recording from the middle of bar 19, cut by bar 20's scene change a third of the way
 *                   (lost: nothing may stay of what it wrote); C scene 1 track 4 (Stars at 2x) armed in bar 29, a panic
 *                   (ALL NOTES OFF) in bar 30 while it records
 *   the checks      every bar: no late sound (sndlate 0), track 1 still a kit and tracks 2-4 still synths (a refused
 *                   sound never makes a kit hit on a synth or a note on the kit: heardall1 0), no K or S hit of a Groove
 *                   refused by the generators' budgets (ksrefused 0: their refusals fall on the other hits, counted:
 *                   gendropall, printed); every K and S stroke track 1's Groove has due in a bar reaches the drum
 *                   sink (ksmissB 0, checked the bar after: no kit sound due more often than heard; ksplanB > 0: every
 *                   bar has some; fix 1, review m4); each bake done or lost, never half-written (bakehalf 0) and the
 *                   bake idle again; the refused sounds counted (sndrefused 2); the mix finite (heals 0); V15's
 *                   sectors untouched (protwrites 0); after the stop every note the sequencer started has had its
 *                   note off (seqheld 0: whatever the engine releases on its own) and no voice is left (voices 0)
 *   gen_sm_stress_test > build/gen/sm_stress.xy */
#include <stdio.h>

#define BARS 64
#define NSLOT 14
static const int SLOT[NSLOT] = {1, 1, 2, 3, 3, 4, 5, 6, 7, 7, 8, 9, 10, 11};   /* the song: scene a slot, 1 bar each */
static const int STYLE[12] = {0, 0, 1, 2, 3, 4, 5, 0, 1, 2, 3, 4};          /* scene 1..11's style (ST_*), [0] unused */
static const char *const STYLE_NAME[6] = {"hip hop", "new wave", "goth", "house", "trance", "techno"};
static int trk_now = 1;                                                     /* (the Machine page's ALGO track) */

static void algo_to(int t)                                                   /* ALGO walks tracks 1-4, round */
{
    int d = (t - trk_now + 4) % 4;
    if (d)
        printf("turn ALGO %d\n", d);
    printf("expect trk %d\n", t);
    trk_now = t;
}
static void sel_row(const char *row)                                         /* a SEL list's row, taken */
{
    printf("tap SEL\nwait 20\nrow %s\nwait 20\ntap SEL\nwait 20\n", row);
}
static void bar_checks(void)                                                 /* every bar */
{
    printf("expect sndlate 0\nexpect par1.engine 8\nexpect unit 1 1\nexpect unit 2 0\nexpect unit 3 0\nexpect unit 4 0\n"
           "expect heardall1 0\nexpect heals 0\nexpect ksrefused 0\n");
}
static int slot_of_bar(int b) { return (b - 1) % NSLOT; }                   /* bar b (1-based): its slot (0-based) */

int main(void)
{
    double at = 0;                                                           /* the song position, in bars, from the start */
    printf("# needs: songlive\n# (written by tests/host/gen_sm_stress_test.c: the song machine's stress, Task 18)\n");
    printf("wait 300\nbpm 120\nlisten\n");
    /* the song machine (an empty project: no "new idea" question, S13): scene 1, then each black key makes the next from
     * the one before (stopped: at once), its style */
    printf("tap HOME\nexpect page Mode\nturn K1 1\nexpect machmode 2\nexpect machstyle1 0\ntap HOME\nexpect page Machine\n");
    for (int sc = 2; sc <= 11; sc++) {
        printf("tapkey b%d\nwait 60\nexpect scene %d\ntap HOME\nexpect page Mode\n", sc - 1, sc);
        if (STYLE[sc] != STYLE[sc - 1])                                      /* (made from the scene before: its style) */
            printf("turn ALGO %d\n", STYLE[sc] - STYLE[sc - 1]);
        printf("expect machstyle%d %d\nwait 60\ntap HOME\nexpect page Machine\n", sc, STYLE[sc]);
    }
    printf("expect machscenes 2047\n");
    /* tracks 5-8: compose patterns (the LOOM-8 scenes' pattern 1 in every scene), track 6 a Stars track */
    printf("pat 5 1 16\nnotes 5 1 1 2 100 C3\nnotes 5 1 5 1 90 Eb3\nnotes 5 1 9 2 100 G3\nnotes 5 1 13 1 80 Bb3\n");
    printf("knob 6 player stars\nexpect par6.player 6\n");
    printf("pat 7 1 16\nnotes 7 1 1 4 90 C4 Eb4 G4\nnotes 7 1 9 4 90 Ab3 C4 Eb4\n");
    printf("pat 8 1 8\nnotes 8 1 1 1 110 C5\nnotes 8 1 3 0.5 100 G4\nnotes 8 1 6 1 100 Bb4\n");
    printf("tap HOME\nexpect page Mode\ntap HOME\nexpect page Machine\n");
    /* each scene's speeds and entropies (the players' ranges: 1/2x..2x; Stars 1/4x..4x), the bakes' players */
    for (int sc = 1; sc <= 11; sc++)
        for (int t = 1; t <= 4; t++) {
            printf("machset %d %d speed %d\n", sc, t, 1 + (sc + t) % 3);
            printf("machset %d %d entropy %d\n", sc, t, (sc * 9 + t * 13) % 101);
        }
    printf("machset 7 3 pl 6\nmachset 7 3 speed 2\nmachset 3 2 pl 6\nmachset 3 2 speed 2\npat 2 1 24\nmachset 1 4 pl 6\nmachset 1 4 speed 3\n");
    /* sounds of their own: two refused (a kit on track 2; a synth preset on the kit track), two more presets */
    printf("machsnd 5 2 kit Corduroy\nmachsnd 9 1 knit reese\nmachsnd 6 3 knit dusty_pad\nmachsnd 8 4 knit soft_lead\n");
    printf("song");
    for (int i = 0; i < NSLOT; i++)
        printf(" %d:1", SLOT[i]);
    printf("\nsongloop 1\nscene 1\nwait 100\nexpect bakehalf 0\nexpect sndrefused 0\n");
    /* 300 BPM; PLAY SONG from the Machine page's list (from slot 1) */
    printf("seqbpm 300\nksreset\n");                                  /* (ksmiss: from the song's bar 1) */
    sel_row("PLAY SONG");
    printf("wait 20\nexpect playing 1\ntap HOME\nexpect page Machine\nexpect trk 1\n");   /* (PLAY SONG: the Song page) */
    /* bar by bar: the checks a quarter into each bar, the bakes and the panic at their bars */
    for (int b = 1; b <= BARS; b++) {
        double q = b - 1 + 0.25;
        printf("bars %.4f\n", q - at);
        at = q;
        printf("# bar %d: slot %d, scene %d (%s)\n", b, slot_of_bar(b) + 1, SLOT[slot_of_bar(b)],
               STYLE_NAME[STYLE[SLOT[slot_of_bar(b)]]]);
        printf("expect songpos %d\nexpect scene %d\n", slot_of_bar(b) + 1, SLOT[slot_of_bar(b)]);
        bar_checks();
        if (b > 1)                                                           /* the bar before: its K and S all heard */
            printf("expect ksmiss%d 0\nexpect ksplan%d >0\n", b - 1, b - 1);
        if (b == 9 || b == 18 || b == 29) {                                  /* the bakes: A, B, C */
            algo_to(b == 9 ? 3 : b == 18 ? 2 : 4);
            sel_row("BAKE SCENE TRACK");
            printf("said BAKING\nexpect bakestate 1\n");
        }
        if (b == 10 || b == 30)                                              /* A and C record the bar after */
            printf("expect bakestate 2\n");
        if (b == 19) {                                                       /* B waits for its loop, mid-bar */
            printf("expect bakestate 1\nbars 0.5\nexpect bakestate 2\n");
            at += 0.5;
        }
        if (b == 30) {                                                       /* the panic, halfway through C's loop */
            printf("bars 0.25\n");
            at += 0.25;
            sel_row("ALL NOTES OFF");
            printf("said ALL NOTES OFF\n");
        }
        if (b == 11 || b == 20 || b == 31 || b == 64)                        /* each bake ended: done or lost, never half */
            printf("expect bakestate 0\nexpect bakehalf 0\n");
        if (b == 15 || b == 64)
            printf("expect sndrefused 2\n");
    }
    printf("bars %.4f\n", BARS - at);                                       /* the song's 64 bars, then stop */
    printf("tap PLAY\nwait 20\nexpect playing 0\nexpect seqheld 0\nexpect sndlate 0\nexpect bakestate 0\nexpect bakehalf 0\n");
    printf("expect ksmiss%d 0\nexpect ksplan%d >0\n", BARS, BARS);      /* (the last bar, played out before the stop) */
    printf("wait 4000\nexpect voices 0\n");
    for (int t = 1; t <= 8; t++)
        printf("expect voices_trk %d 0\n", t);
    printf("expect heals 0\nexpect protwrites 0\nexpect sndrefused 2\nexpect ksrefused 0\nexpect gendropall >0\n");
    for (int t = 1; t <= 8; t++)                                             /* (each track's refusals, printed) */
        printf("expect gendrops%d >-1\n", t);
    return 0;
}
