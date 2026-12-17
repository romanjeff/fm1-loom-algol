/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 in fm1-base's host simulator (base/host/plat_host.c, which has the common commands): LOOM-8's platform
 * extras as the simulator has them, its checks and its commands. Included by app.c, inside plat_host.c (its statics:
 * now_ms, enc_acc, store, run_ms ...). Tracks, patterns, steps and scenes count from 1 in a script, as the screen
 * shows them; "expect step" reports the playhead 0-based (eng_step).
 *   param T P V                  parameter P (synth.h TP_*: a number or a knob's name, as the knob command's) of track
 *                                T set to V, as a knob would
 *   load N                       every block costs N % (the overload guard's input); -1 = measured
 *   meter MS                     run MS ms; print the modelled load's mean and peak (the model: load_model below)
 *   steps T PAT                  print track T's pattern PAT: each step's notes, component, condition
 *   step T PAT S NOTE VEL        write one note on step S (NOTE 0 clears the step)
 *   patclear T PAT               every step of the pattern empty (its header kept; no undo)
 *   patwait T P [MS]             run until track T's pattern playing is P (both from 1), a millisecond at a time
 *   chord T PAT S LEN N1 N2 [N3 [N4]]  notes together on step S, LEN quarter steps long
 *   scene N                      switch to scene N now
 *   punch KEY on|off             a punch-in key (0..26 = F3..G5, or w0../b0..) held or released, on the group
 *   brainkey N on|off            a key on the BRAIN track (MIDI note N)
 *   bpm N                        the project's tempo (a decimal allowed: 0.1 BPM steps)
 *   projnew                      a new project (Setup's NEW PROJECT)
 *   projput SLOT                 the project written into slot SLOT as the autosave does: not kept by hand, still new
 *   projsave SLOT [NAME]         the project saved into slot SLOT (1..3), named NAME ('_' for a space) if given
 *   storesave FILE, storeload FILE   the simulated flash's store to a file, and back (an old build's projects)
 *   midiq MSG...                 MIDI messages in from USB together, drained in one block (bytes joined by ':', F2:00:00)
 *   jclock N BPM JIT [SEED]      N MIDI clocks in from USB at BPM, each up to +-JIT ms off its grid (a jittery
 *                                clock: expect jctlo10 / jcthi10 / jcerr / jcband / jcsteps / jcunlocked / jcnotes)
 *   cores N                      the second core on (1) or off (0): its job then runs in place
 *   passkey N                    a Bluetooth pairing waits for code N (the header shows it; -1 none)
 *   btmidioff 0|1                the project's BT MIDI OFF bit (proj.rsv[2]) as a build with Bluetooth MIDI sets it
 *   samples FILE                 the sample bank from FILE (an image: tools/gen_samples.py --factory-bank, a backup,
 *                                tests/host/make_banks.py), as an upload would leave it (empty at boot)
 *   upload FILE                  an upload's SysEx frames (tests/host/make_banks.py factorysyx: loom_samples.py
 *                                syx_of), each through samples.c as from USB; a frame not answered, or answered with
 *                                an error, fails the run
 *   uploadbad FILE               the same, its END expected refused with rc 5 (a header listing a user entry: no user
 *                                samples since Fiber Art Task 3b); any other answer fails the run
 *   expect protwrites N          how many of V15's protected sectors (0x93000 in a 0x93000 build, 0xE9000..0xFBFFF) the simulator's flash
 *                                writes and erases have disturbed since boot (smp_flash_protected; 0 in every test)
 *   brainmark                    keep the conductor's chord now (expect brainmoved: 1 when it is another since); expect
 *                                brainfollowsT (1: the conductor's chord is the one track T's last note set): song machine
 *                                Task 11
 *   expect WHAT VALUE            besides fm1-base's: playing, scene, mute (the tracks' bits), songpos, used (the scenes' bits), voices, voices_trk T (track T's held voices), drumhits (the kit's hits),
 *                                guard, cores, dirty, btmidioff, ask, projslot (the project's slot 1..3, 0 none),
 *                                patssame / patlanesame (the store / its patterns and locks as at "patsmark"), mem (the last save's
 *                                share of a project slot, %), model_avg /
 *                                model_peak (the last meter's, %), tempo, trk, bank / userbytes / rateN (the sample bank's
 *                                factory entries, its data's bytes, entry N's rate), punch_drum / punch_mel (the masks in effect,
 *                                PX_* bits), parT.P (P a number or a name: par2.x1, par1.d3.decay), mst.NAME (a
 *                                master value, the mst command's names), pump (the
 *                                pump's duck now, tenths of a dB); and with more words: step T VALUE, page NAME, stamped / unstamped T P VALUE
 *                                (a pattern's steps with a note, with or without the bake's TONALITY 0), comp T S VALUE (prints
 *                                both components; checks the first), note T PAT S VALUE, recent T N (the count of
 *                                track T's list of sounded generator notes, seq_gen_recent), starsflash T N (the stars
 *                                the Stars picture of track T flashes now: pages.c stars_read and stars_pose)
 * The demos' stems and taps (tools/demos/render.sh --stems), from the environment:
 *   LOOM_SOLO=1,3,fx1,fx2        only these tracks (dry and their sends) and FX returns sound
 *   LOOM_MST=raw|eq|comp         the master's output taken after that stage (raw: the groups summed, the level;
 *                                comp: the compressor and the level, no limiter); unset: all of it
 *   LOOM_LOAD=N                  the overload guard sees N % (the host's own timing, which varies with what else
 *                                runs, out of the result: render.sh sets 0)
 *   LOOM_MSTSET=comp=0,pump=0    master knobs held at these values whatever the script sets (at each "mst" and at
 *                                "stats reset", which every song has before its "wav")
 * LOOM_THEME=N: the screenshots in theme N (ui.c). The layout audit (gfx_loom.c): its findings fail the run. */
#include <time.h>
#include "dsp/pack.h"                           /* pk_view_t: the pkview probe */

static float meter_avg, meter_peak, host_load;      /* the last "meter", the model's load now (below) */

/* ---- LOOM-8's platform extras (app.h), simulated */
static uint32_t cpu_peak;
uint32_t plat_cpu_peak_pct(void)
{
    uint32_t p = cpu_peak;
    cpu_peak = 0;
    return p;
}
/* the work of each block in executed instructions (LOOM_WORK=1: macOS's count, proc_pid_rusage, less the count's
 * own cost), in the FM-1's timer ticks at LOOM_WORK_K ticks an instruction (default 0.226: the house demos' mean
 * loads on the FM-1, 2026-10-22). The second core's job runs inline here and its queue hands it every
 * item, so the two cores are modelled as sharing the block evenly: the load is half the work. The profiler (eng_prof)
 * counts in the same ticks with LOOM_WORK=2 (each timer's read is a system call whose cost varies: the blocks' totals
 * then vary by ~10 %; with 1 the timers read nothing), and the overload guard and the note-start check see this load (LOOM_LOAD still wins). "work" prints and resets: the mean, the worst and how many blocks went over 92 and 100 %;
 * LOOM_WORK_LOG=FILE every block: s, load %, core 1's job %, voices, the sixteenth (step_tick), then the stages % (seq synth0 synth1 drum fx mst
 * mix prep note out step comp locks notes fire fxj), then each voice's % and synth_vinfo (VOICE%:INFO), then | and each kit key's rendering and
 * hits % (R/H) */
#if !defined(PLAT_WEB)
#include "../tests/host/instr_count.h"          /* instr_now: macOS's count of executed instructions */
static uint64_t host_instr_raw(void)              /* LOOM_WORK_HW=1: the CPU's counter (instr_hw: Linux's
                                                   * perf_event_open, where instr_now is the CPU clock), if any */
{
    static int hw = -1;
    if (hw < 0) {
        const char *e = getenv("LOOM_WORK_HW");
        hw = e && *e == '1' && instr_hw_ok();
    }
    return hw ? instr_hw() : instr_now();
}
#else
static uint64_t host_instr_raw(void) { return 0; }
static int instr_hw_ok(void) { return 0; }                /* (seqblocks: no counter in a browser) */
static uint64_t instr_hw(void) { return 0; }
#endif
static int work_on = -1, work_fine;
static double work_k = 0.226;
static uint64_t work_c2, work_ov, work_calls, work_t0, work_c20;
static uint32_t work_blocks, work_over, work_over92, work_prof0[ENG_PROF_N];
static double work_sum, work_worst, work_worst_s, work_s;
static FILE *work_log;
static uint64_t work_skip;                                /* the simulator's own work inside the render (its MIDI log) */
static uint64_t host_instr(void)                          /* instructions so far, the counting's own left out */
{
    return host_instr_raw() - work_ov * ++work_calls - work_skip;
}
static int work_enabled(void);
static void host_midi_out(uint32_t pkt)                   /* MIDI out from the render: the FM-1 queues it, the simulator
                                                           * also writes it to its log, which is not the FM-1's work */
{
    if (work_enabled()) {
        uint64_t a = host_instr_raw();
        plat_midi_out(pkt);
        work_skip += host_instr_raw() - a;
    } else {
        plat_midi_out(pkt);
    }
}
static int work_enabled(void)
{
    if (work_on < 0) {
        const char *e = getenv("LOOM_WORK"), *k = getenv("LOOM_WORK_K"), *lg = getenv("LOOM_WORK_LOG");
        work_on = e && *e && *e != '0';
        work_fine = work_on && atoi(e) >= 2;          /* 2: the stages and the voices timed too (noisier) */
        if (k && atof(k) > 0.0)
            work_k = atof(k);
        if (work_on) {
            uint64_t a = host_instr_raw(), m = ~0ull;
            for (int i = 0; i < 64; i++) {             /* the least a count costs */
                uint64_t b = host_instr_raw();
                if (b - a < m)
                    m = b - a;
                a = b;
            }
            work_ov = m;
            drumline_host_clock = work_fine ? plat_cycles : 0;
            if (lg && *lg)
                work_log = fopen(lg, "w");
        }
    }
    return work_on;
}
static void work_begin(void)
{
    if (!work_enabled())
        return;
    work_c20 = work_c2;
    work_t0 = host_instr();
}
static int work_end(uint32_t n)                   /* the block's modelled load, %, the guard's input (-1: not counting) */
{
    static const uint8_t ST[] = {PR_SEQ, PR_SYNTH0, PR_SYNTH1, PR_DRUM, PR_FX, PR_MST, PR_MIX, PR_PREP, PR_NOTE, PR_OUT,
                                 PR_STEP, PR_COMP, PR_LOCKS, PR_NOTES, PR_FIRE, PR_FXJ};
    double bud, w, c1;
    uint64_t tot;
    if (!work_enabled() || !n)
        return -1;
    tot = host_instr() - work_t0;
    bud = (double)n * 544.2 / work_k;                     /* the block's budget, instructions */
    w = 50.0 * (double)tot / bud;
    c1 = 100.0 * (double)(work_c2 - work_c20) / bud;
    work_blocks++;
    work_sum += w;
    work_over += w > 100.0;
    work_over92 += w > 92.0;
    if (w > work_worst) {
        work_worst = w;
        work_worst_s = work_s;
    }
    if (work_log) {
        fprintf(work_log, "%.4f %.1f %.1f %d %u", work_s, w, c1, synth_voices_used(SY), (unsigned)seq.step_tick);
        for (unsigned i = 0; i < sizeof ST; i++)
            fprintf(work_log, " %.1f", 100.0 * (double)(eng_prof[ST[i]] - work_prof0[ST[i]]) / ((double)n * 544.2));
        for (unsigned i = 0; i < NVOICE; i++)              /* each voice: its % and engine | flags (synth.c synth_vinfo) */
            fprintf(work_log, " %.1f:%u", 100.0 * (double)synth_vblk[i] / ((double)n * 544.2), synth_vinfo[i]);
        fputs(" |", work_log);                            /* each kit key (every kit): rendering %, its hits % */
        for (unsigned i = 0; i < DL_NSOUND; i++)
            fprintf(work_log, " %.1f/%.1f", 100.0 * (double)drumline_host_cost[i][0] / ((double)n * 544.2),
                    100.0 * (double)drumline_host_cost[i][1] / ((double)n * 544.2));
        fputc('\n', work_log);
    }
    for (unsigned i = 0; i < ENG_PROF_N; i++)
        work_prof0[i] = eng_prof[i];
    memset(drumline_host_cost, 0, sizeof drumline_host_cost);
    work_s += (double)n / 44100.0;
    return (int)(w + 0.5);
}
static uint32_t work_steals;                       /* synth_load_steals at the last "work" */
static void work_print(void)
{
    if (!work_enabled())
        return;
    printf("work: %u blocks, mean %.1f %%, worst %.1f %% at %.2f s, over 92 %%: %u, over 100 %%: %u (k %.3f ticks an "
           "instruction), load steals %u\n", work_blocks, work_blocks ? work_sum / work_blocks : 0.0, work_worst,
           work_worst_s, work_over92, work_over, work_k, synth_load_steals - work_steals);   /* (sm B2a: find_voice's
                                                      * note-start check, the FM-1's perf_read "steals") */
    work_steals = synth_load_steals;
    work_blocks = work_over = work_over92 = 0;
    work_sum = work_worst = work_s = 0.0;
}
/* seqbench: a copy of the sequencer as it plays now, run on through BARS bars with every note going nowhere (no
 * engine, no MIDI, no log), its instructions counted per call: each sixteenth's cost (the calls that fired it),
 * averaged over the bars, in the FM-1's ticks (LOOM_WORK_K) and as a share of a 256-sample block. FILE: each call
 * (its sixteenth, its instructions). The sequencer only reads the patterns while it plays (no recording here) */
static void sb_note_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; (void)tag; }
static void sb_note_off(void *x, int t, uint32_t tag) { (void)x; (void)t; (void)tag; }
static void sb_drum(void *x, int t, int s, int v, int p, int a, int b) { (void)x; (void)t; (void)s; (void)v; (void)p; (void)a; (void)b; }
static void sb_lock(void *x, int t, int p, int v) { (void)x; (void)t; (void)p; (void)v; }
static void sb_bend(void *x, int t, int c) { (void)x; (void)t; (void)c; }
static void sb_punch(void *x, uint32_t a, uint32_t b) { (void)x; (void)a; (void)b; }
static void sb_midi(void *x, uint8_t a, uint8_t b, uint8_t c) { (void)x; (void)a; (void)b; (void)c; }
static void sb_step(void *x, int t, int s) { (void)x; (void)t; (void)s; }
static void sb_scene(void *x, int s) { (void)x; (void)s; }
static void sb_metro(void *x, int a) { (void)x; (void)a; }
static void sb_pan(void *x, int t, int p) { (void)x; (void)t; (void)p; }
static void sb_drum_off(void *x, int t, int s) { (void)x; (void)t; (void)s; }
static void sb_ghost(void *x, int t, int s, int v) { (void)x; (void)t; (void)s; (void)v; }
static void seq_bench(int bars, const char *file)
{
    static const seq_sink_t NUL = {.note_on = sb_note_on, .note_off = sb_note_off, .drum = sb_drum, .lock = sb_lock,
                                   .bend = sb_bend, .punch = sb_punch, .midi = sb_midi, .step = sb_step,
                                   .scene = sb_scene, .metro = sb_metro, .pan = sb_pan, .drum_off = sb_drum_off,
                                   .ghost = sb_ghost, .ctx = 0};
    static seq_t c;
    double per[16] = {0}, tot = 0.0, worst = 0.0;
    uint32_t start, calls = 0, ws = 0, i;
    uint64_t ov;
    FILE *f = file ? fopen(file, "w") : 0;
    if (!work_enabled()) {
        printf("seqbench: LOOM_WORK=1 needed\n");
        return;
    }
    if (!seq.playing) {
        printf("seqbench: the sequencer is not playing\n");
        return;
    }
    {   /* the count's own cost */
        uint64_t a = host_instr_raw(), m = ~0ull;
        for (i = 0; i < 64; i++) {
            uint64_t b = host_instr_raw();
            if (b - a < m)
                m = b - a;
            a = b;
        }
        ov = m;
    }
    c = seq;
    start = c.step_tick;
    while (c.playing && c.step_tick - start < (uint32_t)bars * 16u) {
        uint32_t k = seq_until_event(&c, 256u), st;
        uint64_t a, b;
        double d;
        if (!k)
            k = 1;
        if (k > 256u)
            k = 256u;
        a = host_instr_raw();
        seq_advance(&c, k, &NUL);
        b = host_instr_raw();
        d = (double)(b - a > ov ? b - a - ov : 0);
        st = c.step_tick % 16u;
        per[st] += d;
        tot += d;
        calls++;
        if (d > worst) {
            worst = d;
            ws = st;
        }
        if (f)
            fprintf(f, "%u %.0f\n", c.step_tick, d);
    }
    if (f)
        fclose(f);
    printf("seqbench: %d bars, %u calls, %.0f instructions a bar (%.2f %% of a core); the dearest call %.0f "
           "(sixteenth %u: %.1f %% of a 256-sample block)\n", bars, calls, tot / bars,
           100.0 * tot / bars * work_k / (16.0 * seq_step_q8(&c, 0) / 256.0 * 544.2), worst, ws + 1,
           100.0 * worst * work_k / (256.0 * 544.2));
    printf("seqbench: each sixteenth, %% of a 256-sample block on the FM-1 (a bar's average):");
    for (i = 0; i < 16; i++)
        printf(" %u:%.1f", i + 1, 100.0 * per[i] / bars * work_k / (256.0 * 544.2));
    printf("\n");
}
/* seqfire: the call that fires sixteenth SIX (1..16) of the next bar, taken from a copy of the sequencer and replayed N
 * times from the state before it (for a profiler: nothing but that firing runs); its instructions printed */
static void seq_fire(int reps, int six)
{
    static const seq_sink_t NUL = {.note_on = sb_note_on, .note_off = sb_note_off, .drum = sb_drum, .lock = sb_lock,
                                   .bend = sb_bend, .punch = sb_punch, .midi = sb_midi, .step = sb_step,
                                   .scene = sb_scene, .metro = sb_metro, .pan = sb_pan, .drum_off = sb_drum_off,
                                   .ghost = sb_ghost, .ctx = 0};
    static seq_t c, c0;
    uint32_t k = 0, guard = 0;
    uint64_t a, b;
    int i;
    c = seq;
    while (guard++ < 200000u) {               /* to the call that crosses into the sixteenth */
        k = seq_until_event(&c, 256u);
        if (!k)
            k = 1;
        if (k > 256u)
            k = 256u;
        c0 = c;
        seq_advance(&c, k, &NUL);
        if (c.step_tick != c0.step_tick && (int)(c.step_tick % 16u) == six - 1)
            break;
    }
    a = host_instr_raw();
    for (i = 0; i < reps; i++) {
        c = c0;
        seq_advance(&c, k, &NUL);
    }
    b = host_instr_raw();
    printf("seqfire: sixteenth %d, %d replays, %.0f instructions a call (with the state copy, %u B)\n", six, reps,
           (double)(b - a) / reps, (unsigned)sizeof c);
}
/* seqblocks BARS [LABEL]: a copy of the sequencer as it plays now, run on through BARS bars block by block as the
 * engine's look-ahead runs it (engine.c: each 256-frame block a seq_advance(0), then its stretches to the next event, at
 * most STRETCH_MAX = 256), every note and hit going to a counter (no engine, no MIDI, no log). Each block's instructions
 * come from the CPU's counter (instr_hw: Linux perf_event_open, macOS's count; another job's load does not move them),
 * less the count's own; in the FM-1's ticks at LOOM_WORK_K as seqbench's, a share of a 256-sample block. k was set from
 * macOS ARM64 counts of DSP-heavy demos: for x86 and the sequencer's branches the % is an order of magnitude, the
 * ratios within one build are what holds. This is the sequencer alone: not PR_NOTE (the notes' and hits' starts) nor
 * the look-ahead queue's record and replay, which the FM-1's PR_SEQ holds (LOOM_WORK=2 LOOM_WORK_HW=1's work log has
 * them). A block is put at the sixteenth current when it starts (bar.sixteenth from the copy's start): the dearest
 * blocks' places show where the work falls (a phrase line, a player's bar). [HOST]: x86 instructions; the unit's figure
 * is perf_read.py's seq (song machine plan Task 20: tests/host/eng_bench.sh seq) */
static uint32_t sbc_notes, sbc_hits;
static void sbc_note_on(void *x, int t, int n, int v, int g, uint32_t tag)
{
    (void)x; (void)t; (void)n; (void)v; (void)g; (void)tag;
    sbc_notes++;
}
static void sbc_drum(void *x, int t, int s, int v, int p, int a, int b)
{
    (void)x; (void)t; (void)s; (void)v; (void)p; (void)a; (void)b;
    sbc_hits++;
}
/* sbev M:OP[:A[:B]] ...: events the next seqblocks copy meets at its sixteenth M from its start (fugue T6 fix 1:
 * eng_bench.sh fugue's cue-cancel, voice, compose and external-clock cases; after the run they are gone). OP: c cue
 * scene A to the next line; n scene A at once (SCENE_NOW); p the copy's scene's machine track A's player B (the
 * project's: a script sets it back); k scene A's stored key B (the project's); e an external clock (MIDI clock, 24 a
 * quarter) at A BPM from here, the copy SEQ_CLK_RECEIVE; S the song plays in the copy (song_on); b track A's stored fugue
 * record's BUSY to B (the project's, an edit: T6c fix 1's same-key cue with an edit in the cued bar; with the module);
 * z the count begins at sixteenth M: the blocks before it run but are not counted (T6c fix 1: an external clock switched
 * on and settled before a cue is measured); fugue T7d: j the copy's song position moved on A bars (step_tick + 16 A; the
 * scene's start, a fugue's bar 0, kept: its fugue bar A bars further on, as after hours of play; the copy's sixteenths
 * M count on from where they were); K the copy's key (the conductor's, brain_key) to A, as the KEY knob turned; fugue
 * Task 12: T NEW THEME on machine scene A as the main loop does it (its four seeds new, ENTRY exposition, the request:
 * seq_fug_restart; the project's: a script sets the seeds back). T12 fix: c and n make the scene's score ahead first, as
 * the main loop's engine_scene does (fug_cue_prep). fg T13 fix (M4): B BAKE FUGUE armed on the copy's scene as the main
 * loop arms it (its four voices into pattern A of the project: the land writes the project's baked bytes, so a script
 * bakes each scene once); Q the bake's state printed. fg T14 fix (m1): B not armed (1) prints FAIL; Q:S a state other
 * than S (3: BK_DONE) prints FAIL (eng_bench.sh fails the case on a FAIL line) */
enum { SBE_MAX = 64 };
static int sbe_n, sbe_m[SBE_MAX], sbe_a[SBE_MAX], sbe_b[SBE_MAX], sbe_ext;
static uint32_t sbe_jump;                         /* (sbev j: the sixteenths the copy moved on, for seq_blocks' count) */
static char sbe_op[SBE_MAX];
static double sbe_next, sbe_per, sbe_fr;          /* (the external clock: the next pulse's frame, the period, the frame) */
static void sbe_apply(seq_t *c, uint32_t at)
{
    for (int i = 0; i < sbe_n; i++) {
        if (sbe_m[i] != (int)at)
            continue;
        sbe_m[i] = -1;
        if (sbe_op[i] == 'c' || sbe_op[i] == 'n') {
#if SEQ_FUGUE
            if (sbe_a[i] >= 1 && sbe_a[i] <= NSCENE && sbe_a[i] - 1 != c->scene)
                fug_cue_prep(c, sbe_a[i] - 1);       /* (fugue T12 fix: as engine_scene, before the cue) */
#endif
            if (sbe_op[i] == 'c')
                seq_cue_scene(c, sbe_a[i] - 1, 0);
            else
                seq_set_scene(c, sbe_a[i] - 1);
        }
        else if (sbe_op[i] == 'p' && c->scene < MACH_NSC && sbe_a[i] >= 1 && sbe_a[i] <= MACH_NTRK)
            pats.mach.sc[c->scene].trk[sbe_a[i] - 1].pl = (uint8_t)sbe_b[i];
        else if (sbe_op[i] == 'k' && sbe_a[i] >= 1 && sbe_a[i] <= NSCENE)
            pats.scene[sbe_a[i] - 1].brain_key = (uint8_t)(sbe_b[i] % 12);
        else if (sbe_op[i] == 'e' && sbe_a[i] > 0) {
            c->clock = SEQ_CLK_RECEIVE;
            sbe_per = 44100.0 * 60.0 / (sbe_a[i] * 24.0);
            if (!sbe_ext)
                sbe_next = sbe_fr;
            sbe_ext = 1;
        } else if (sbe_op[i] == 'S')
            c->song_on = 1;
        else if (sbe_op[i] == 'j' && sbe_a[i] > 0)
            c->step_tick += 16u * (uint32_t)sbe_a[i], sbe_jump += 16u * (uint32_t)sbe_a[i];
        else if (sbe_op[i] == 'K')
            c->brain_key = (uint8_t)(sbe_a[i] % 12);
#if SEQ_FUGUE
        else if (sbe_op[i] == 'T' && sbe_a[i] >= 1 && sbe_a[i] <= MACH_NSC) {
            mach_sc_t *m = &pats.mach.sc[sbe_a[i] - 1];
            for (int t = 0; t < MACH_NTRK; t++)
                m->trk[t].seed = (uint16_t)(m->trk[t].seed + 1009u * (unsigned)(t + 1));
            m->rsv = mach_rsv_put(mach_strict(m), 0);
            seq_fug_restart(c, sbe_a[i] - 1);
        }
#endif
#if FUG_BAKE
        else if (sbe_op[i] == 'B' && sbe_a[i] >= 0 && sbe_a[i] < NPATT) {   /* (fg T13 fix M4: BAKE FUGUE armed as the
                                                     * main loop's act_bake_fugue arms it: fug_bake_at, the four voices
                                                     * into pattern A, cleared, 64 steps) */
            uint8_t pt[MACH_NTRK];
            uint32_t wb = fug_bake_at(c);
            for (int t = 0; t < MACH_NTRK; t++) {
                pt[t] = (uint8_t)sbe_a[i];
                pattern_init(&pats.pat[t][sbe_a[i]]);
                pats.pat[t][sbe_a[i]].len = NSTEP;
                pats.pat[t][sbe_a[i]].scale = TS_1;
            }
            int ar = wb > FUG_BAKE_DIRTY ? seq_bake_arm_mask(c, 15u, pt, NSTEP, wb * 16u) : -99;
            printf("%s: window bar %u (l0 %u, sixteenth %u) armed %d\n", ar == 1 ? "sbevB" : "FAIL sbevB", (unsigned)wb,
                   (unsigned)c->fug.l0, (unsigned)c->step_tick, ar);   /* (fg T14 fix m1: not armed fails the run) */
        } else if (sbe_op[i] == 'Q')                /* (the bake's state then, and the scene's baked bytes; Q:S a state
                                                     * other than S fails the run: fg T14 fix m1) */
            printf("%s: bake state %d at sixteenth %u, baked %d %d %d %d\n",
                   sbe_a[i] && seq_bake_state(c) != sbe_a[i] ? "FAIL sbevQ" : "sbevQ", seq_bake_state(c),
                   (unsigned)c->step_tick, pats.mach.sc[c->scene].trk[0].baked, pats.mach.sc[c->scene].trk[1].baked,
                   pats.mach.sc[c->scene].trk[2].baked, pats.mach.sc[c->scene].trk[3].baked);
#endif
#if MOD_FUGUE
        else if (sbe_op[i] == 'b' && sbe_a[i] >= 1 && sbe_a[i] <= NTRK) {
            gen_t g;
            gen_load(&pats, sbe_a[i] - 1, GK_FUGUE, 0, &g);
            g.fg.busy = (uint8_t)sbe_b[i];
            (void)gen_store(&pats, sbe_a[i] - 1, &g);
        }
#endif
    }
}
static void seq_blocks(int bars, const char *label, const char *how)
{
    static const seq_sink_t CNT = {.note_on = sbc_note_on, .note_off = sb_note_off, .drum = sbc_drum, .lock = sb_lock,
                                   .bend = sb_bend, .punch = sb_punch, .midi = sb_midi, .step = sb_step,
                                   .scene = sb_scene, .metro = sb_metro, .pan = sb_pan, .drum_off = sb_drum_off,
                                   .ghost = sb_ghost, .ctx = 0};
    enum { TOP = 6 };
    static seq_t c;
    double tot = 0.0, top[TOP] = {0};
    uint32_t start, blocks = 0, topat[TOP] = {0}, i, j;
    uint64_t ov = ~0ull;
    uint32_t from = 0, nb = 0;                    /* (sbev z: the count's first sixteenth; the blocks counted) */
    (void)work_enabled();                         /* (LOOM_WORK_K) */
    if (!instr_hw_ok()) {
        printf("seqblocks: no instruction counter on this host (perf_event_open refused)\n");
        return;
    }
    if (!seq.playing) {
        printf("seqblocks: the sequencer is not playing\n");
        return;
    }
    {   /* the count's own cost */
        uint64_t a = instr_hw();
        for (i = 0; i < 64; i++) {
            uint64_t b = instr_hw();
            if (b - a < ov)
                ov = b - a;
            a = b;
        }
    }
    c = seq;
    start = c.step_tick;
    if (how && !strcmp(how, "top"))                  /* (fugue Task 6: the copy started again from the top in its first
                                                      * block: the transport's start, its bar 0 built at the line) */
        seq_start(&c, 1), start = 0u;
    else if (how && !strncmp(how, "now", 3))        /* (nowN: the copy's scene N at once, SCENE_NOW: fugue T6b) */
        seq_set_scene(&c, atoi(how + 3) - 1);
    else if (how && !strncmp(how, "cue", 3))        /* (cueN: the copy's scene N cued to its next line) */
        seq_cue_scene(&c, atoi(how + 3) - 1, 0);
    sbc_notes = sbc_hits = 0;
    sbe_ext = 0, sbe_fr = 0.0;
    for (i = 0; i < (uint32_t)sbe_n; i++)
        if (sbe_op[i] == 'z')
            from = (uint32_t)sbe_m[i];
    while (c.playing && (!blocks || c.step_tick - start < (uint32_t)bars * 16u)) {
        uint32_t t = 0, at = blocks ? c.step_tick - start : 0u;
        uint64_t a, b;
        double d;
        sbe_apply(&c, at);                            /* (sbev's events, outside the count) */
        start += sbe_jump, sbe_jump = 0;              /* (sbev j: the copy's sixteenths count on) */
        a = instr_hw();
        seq_advance(&c, 0, &CNT);
        while (t < 256u) {
            uint32_t k = seq_until_event(&c, 256u - t);
            if (k > 256u - t)
                k = 256u - t;
            if (sbe_ext) {                            /* (the clock's pulses in their frames, in the block's count) */
                while (sbe_fr >= sbe_next) {
                    seq_ext_clock(&c);
                    sbe_next += sbe_per;
                }
                if ((double)k > sbe_next - sbe_fr)
                    k = (uint32_t)(sbe_next - sbe_fr) + 1u;
            }
            if (!k)
                k = 1;
            seq_advance(&c, k, &CNT);
            t += k;
            sbe_fr += k;
        }
        b = instr_hw();
        d = (double)(b - a > ov ? b - a - ov : 0);
        blocks++;
        if (at < from)
            continue;
        nb++;
        tot += d;
        for (i = 0; i < TOP && d <= top[i]; i++)
            ;
        if (i < TOP) {
            for (j = TOP - 1; j > i; j--) {
                top[j] = top[j - 1];
                topat[j] = topat[j - 1];
            }
            top[i] = d;
            topat[i] = at;
        }
    }
#define SB_PCT(x) (100.0 * (x) * work_k / (256.0 * 544.2))
    printf("seqblocks [HOST] %s: %d bars, %u blocks of 256 frames, %u notes and %u hits sent; a block's instructions: "
           "mean %.0f (%.2f %% of a block on the FM-1), worst %.0f (%.2f %%) at bar %u sixteenth %u\n", label, bars, nb,
           sbc_notes, sbc_hits, nb ? tot / nb : 0.0, SB_PCT(nb ? tot / nb : 0.0), top[0], SB_PCT(top[0]),
           topat[0] / 16u + 1u, topat[0] % 16u + 1u);
    sbe_n = 0, sbe_ext = 0;
    printf("seqblocks: the dearest blocks (bar.sixteenth: %% of a block):");
    for (i = 0; i < TOP && top[i] > 0.0; i++)
        printf(" %u.%u:%.2f", topat[i] / 16u + 1u, topat[i] % 16u + 1u, SB_PCT(top[i]));
    printf("\n");
#undef SB_PCT
}
static double host_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}
static uint32_t render_t0(void) { return (uint32_t)(uint64_t)(host_ns() / 10.0); }
static double host_busy_ns;                          /* (hostbusy MS: the next block takes that long on the wall clock) */
static uint32_t render_pct(uint32_t t0, uint32_t n)   /* the block's share of its time on this machine, % */
{
    if (host_busy_ns > 0.0) {                        /* (a slow block made sure: debug_peak.xy, the fixed load ignores it) */
        double end = host_ns() + host_busy_ns;
        host_busy_ns = 0.0;
        while (host_ns() < end)
            ;
    }
    uint32_t pct = load_force >= 0                   /* the load fixed (LOOM_LOAD, "load N"): every block costs that, so
                                                      * the Debug page's peak shows it, not the wall clock (the same
                                                      * screen every run, as plat_cycles below; sm D1a) */
                   ? (uint32_t)load_force
                   : (uint32_t)(100.0 * (double)(render_t0() - t0) * 10.0 / ((double)n * 1e9 / 44100.0));
    if (pct > cpu_peak)
        cpu_peak = pct;
    return pct;
}
uint32_t plat_cycles(void)   /* the profiler's clock: nanoseconds / 10 here (LOOM_WORK: the FM-1's ticks, modelled) */
{
    if (work_enabled())                              /* (LOOM_WORK=1: the blocks alone; their timers read nothing) */
        return work_fine ? (uint32_t)((double)host_instr() * work_k) : 0u;
    if (load_force >= 0)                             /* the load fixed (LOOM_LOAD, "load N"): no wall clock in the voices'
                                                      * costs either (synth_clock: find_voice's note-start check steals by
                                                      * them), so a render is the same every run, however busy the host
                                                      * (U1 fix 1). The FM-1's find_voice is untouched */
        return 0u;
    return render_t0();
}   /* the profiler's clock: nanoseconds / 10 here */

/* the store's copy before the current one (storage.c keeps two on the FM-1): kept here beside fm1-base's store */
static uint8_t store_prev[OBJ_NOBJ][PLAT_STORE_MAX];
static int store_prev_len[OBJ_NOBJ] = {[0 ... OBJ_NOBJ - 1] = -1};
int loom_store_save(uint32_t obj, const void *src, uint32_t len)
{
    int n = obj < OBJ_NOBJ ? plat_store_size(obj) : -1, rc;
#if XY_SELFTEST
    if (stx_boot) {                                  /* (the self-test boot saves nothing: selftest.c) */
        stx_refused++;
        return -1;
    }
#endif
    if (n > 0) {
        memcpy(store_prev[obj], store[obj], (size_t)n);
        store_prev_len[obj] = n;
    }
    rc = plat_store_save(obj, src, len);
    if (rc && n > 0)
        store_prev_len[obj] = -1;                   /* (a save refused: nothing moved) */
    return rc;
}
int plat_store_load_prev(uint32_t obj, void *dst, uint32_t max)
{
    int n;
    if (obj >= OBJ_NOBJ || (n = store_prev_len[obj]) < 0)
        return -1;
    if ((uint32_t)n > max)
        n = (int)max;
    memcpy(dst, store_prev[obj], (size_t)n);
    return n;
}

/* the second core, simulated: a job runs at once, in order (the split path, the same sums) */
static int cpu2_on = 1;
int plat_cpu2_set(int on) { cpu2_on = on; return 0; }
int plat_cpu2_on(void) { return cpu2_on; }
int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg)
{
    uint64_t a;
    if (!cpu2_on)
        return 0;
    a = work_enabled() ? host_instr() : 0;
    fn(arg);
    if (work_on > 0)
        work_c2 += host_instr() - a;
    return 1;
}
int plat_cpu2_wait(void) { return 0; }
void plat_cpu2_sync(void) {}
int plat_cpu2_busy(void) { return 0; }   /* (a job ran at once) */
int plat_cpu2_gave_up(void) { return 0; }
uint32_t plat_cpu2_bad(void) { return 0; }
int plat_cpu2_barred(void) { return 0; }
int plat_vdc14_mv(void) { return 1600; }
int plat_sysvdd_mv(void) { return 1380; }
int plat_last_crash(uint32_t v[5]) { (void)v; return 0; }

/* ---- the script */
static void run_ms(uint32_t ms);                        /* (plat_host.c's, after this) */
static int host_fails;
static int key_of(const char *s);

static int host_kit(int t) { return t >= 0 && t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE; }   /* 0-based */
static tpat_t *pat_of(int t, int p)             /* track T, pattern P (1-based; P 0 = the one playing) */
{
    if (t < 1 || t > NSEQT)
        return 0;
    if (p == 0)
        p = seq.ppat[t - 1] + 1;
    if (p < 1 || p > NPATT)
        return 0;
    return &pats.pat[t - 1][p - 1];
}

static void steps_print(int t, int p)
{
    tpat_t *tp = pat_of(t, p);
    int s, k;
    if (!tp) {
        printf("steps: no track %d pattern %d\n", t, p);
        return;
    }
    printf("  track %d pattern %d: %d steps, scale %d, nlen %d\n", t, p, tp->len, tp->scale, tp->nlen);
    for (s = 0; s < tp->len; s++) {
        const step_t *st = &tp->st[s];
        if (step_empty(st) && !st->comp && !st->comp2 && !st->cond)
            continue;
        printf("    %2d:", s + 1);
        for (k = 0; k < SN && !host_kit(t - 1); k++)
            if (st->note[k])
                printf(" %d", st->note[k]);
        for (k = 1; k <= NDRUM && host_kit(t - 1); k++)   /* a kit's step: its sounds */
            if (kit_has(st, k))
                printf(" %d", k);
        printf("  vel %d len %d nudge %d comp %d/%d comp2 %d/%d cond %d\n", st->vel, st->len, st->nudge, st->comp,
               st->cval, st->comp2, st->cval2, st->cond);
    }
    for (k = 0; k < NLANE; k++) {                   /* the pattern's lock lanes: each locked step and its value */
        const lane_t *l = &pats.lane[k];
        if (!l->used || l->trk != t - 1 || l->pat != p - 1)
            continue;
        printf("    lane %d param %d:", k, l->param);
        for (s = 0; s < NSTEP; s++)
            if (l->val[s] != LOCK_NONE)
                printf(" %d=%d", s + 1, l->val[s]);
        printf("\n");
    }
}

/* V15's protected ranges (dsp/sample.h smp_flash_protected: the factory settings sector, the Bluetooth data, the voices)
 * in the simulated flash. Armed once at boot with a pattern in every one of their 4 KB sectors; a write or an erase there
 * (plat_data_write / plat_data_erase) changes the sector, and "expect protwrites N" counts the sectors that are no longer
 * the pattern. (The simulator's flash starts erased: without the pattern an erase there would leave no trace.) */
#define PROT_PAT 0x5Au
static int host_prot_each(int arm)
{
    /* (up U11: 0x93000 only where the app area ends there; with app_end 0x94000 that sector is the app's code, not
     * plat_data, which the firmware never writes: base/device/fm1_flash_regions.h) */
    static const uint32_t rng[2][2] = {{0x93000u, FM1B_APP_END <= 0x93000u ? 0x94000u : 0x93000u},
                                       {0xE9000u, 0xFC000u}};
    uint8_t pat[0x1000];
    int n = 0;
    memset(pat, PROT_PAT, sizeof pat);
    for (int r = 0; r < 2; r++)
        for (uint32_t off = rng[r][0]; off < rng[r][1]; off += 0x1000u) {
            const uint8_t *p = plat_data(off);
            if (arm)
                plat_data_write(off, pat, sizeof pat);
            else
                for (uint32_t i = 0; i < 0x1000u; i++)
                    if (!p || p[i] != PROT_PAT) {
                        n++;
                        break;
                    }
        }
    return n;
}
static void host_prot_arm(void)
{
    static int armed;
    if (!armed) {
        armed = 1;
        host_prot_each(1);
    }
}
static int isnum(const char *s);
static int ieq(const char *a, const char *b);
static int param_of(const char *s);
static const char *const MN[NMS] = {"lo", "mid", "hi", "-", "color", "camount", "ctone", "cmix", "perc", "mel",
                                    "comp", "pump", "pumpby", "release", "accent", "level"};
static uint32_t host_log_saved_h, host_log_saved_n, host_log_saved_set;   /* (notelogsave's) */
static uint32_t host_brain_mark;                    /* (brainmark's: the conductor's chord then; expect brainmoved) */
#if MOD_SONG
static int host_style_followed;                   /* (stylefollow's) */
#endif
/* brainwatch's (fugue Task 9a): the conductor's chords seen (each one's pitch classes, a 12-bit mask: bit p for pitch class
 * p), and the da capos seen (the bar playing's section from the development cycle back to an exposition: fugue.h FG_SE_*) */
static uint8_t host_bw_seen[4096 / 8];
static uint32_t host_bw_dc;
/* fm1-base's expect, for LOOM-8's own state with one value */
static uint32_t pats_mark_h, pl_mark_h;              /* (patsmark: the pattern store's hash then; the patterns' and lanes'
                                                     * alone: expect patlanesame) */
static uint8_t *pats_mark_copy;                       /* (patsmark's copy: a failed patssame says where) */
static uint16_t seed_mark[MACH_NSC][MACH_NTRK];       /* (seedmark: the machine scenes' seeds then) */
#if FUG_MODE
/* fugue Task 11a's probes. The score of the scene in force, as the glue reads its parameters (fugue_glue.c fug_read) and
 * the pure core builds it (fg_score_init, fg_bar bar by bar from bar 0, as tools/fugue_form): fgmark keeps a hash of its
 * subject (fg_subject) and of each voice's notes and lengths over fugue bars 0..FG_PROBE_BARS - 1 (expect fgsameV: V 0 the
 * subject, 1-4 the voice; 1 the same now); expect fgregT: track T's voice (T & 3) in the voice set with every note of
 * those bars inside its register (fugue.h: S 60-81, A 53-74, T 45-67, B 36-60, each + 12 OCTAVE): 1, a note outside 0, not
 * a voice -1. fgtabmark keeps the live bar table's newest whole slot (seq.c's: its song bar and a hash of its notes and
 * lengths; expect fgtabsame: that bar's slot holds them still, 1) */
#define FG_PROBE_BARS 24
static fg_score_t host_fg_sc;
static fg_bar_t host_fg_b;
static uint32_t host_fg_mark[5], host_fg_tab_h, host_fg_tab_b;
static uint8_t host_fg_lo[4], host_fg_hi[4], host_fg_vm;
static void host_fg_score(uint32_t h[5])
{
    static const uint8_t LO[4] = {60, 53, 45, 36}, HI[4] = {81, 74, 67, 60};
    fg_par_t p;
    fg_ev_t ev[FG_NEV];
    unsigned coll;
    int n;
    fug_read(&seq, cur_scene(), &p, &coll);
    host_fg_vm = p.vmask;
    n = fg_subject(&p, ev);
    h[0] = 2166136261u;
    for (int i = 0; i < n * (int)sizeof ev[0]; i++)
        h[0] = (h[0] ^ ((const uint8_t *)ev)[i]) * 16777619u;
    for (int v = 0; v < 4; v++) {
        h[v + 1] = 2166136261u;
        host_fg_lo[v] = 127;
        host_fg_hi[v] = 0;
    }
    fg_score_init(&host_fg_sc, &p);
    for (int b = 0; b < FG_PROBE_BARS; b++) {
        fg_bar(&host_fg_sc, &p, b, &host_fg_b);
        for (int v = 0; v < 4; v++)
            for (int k = 0; k < 16; k++) {
                int nt = host_fg_b.note[v][k] & 0x7F;
                h[v + 1] = (h[v + 1] ^ host_fg_b.note[v][k]) * 16777619u;
                h[v + 1] = (h[v + 1] ^ host_fg_b.len[v][k]) * 16777619u;
                if (nt && nt < host_fg_lo[v])
                    host_fg_lo[v] = (uint8_t)nt;
                if (nt > host_fg_hi[v])
                    host_fg_hi[v] = (uint8_t)nt;
            }
    }
    for (int v = 0; v < 4; v++)                      /* (the register test's bounds: OCTAVE's shift folded in) */
        if (host_fg_hi[v] && (host_fg_lo[v] < LO[v] + 12 * p.oct[v] || host_fg_hi[v] > HI[v] + 12 * p.oct[v]))
            host_fg_lo[v] = 0;
}
static int host_fg_slot(uint32_t bar, uint32_t *h)  /* the live table's slot holding song bar bar - 1 (tb): its hash */
{
    for (int i = 0; i < FUG_NSLOT; i++)
        if (seq.fug.tb[i] == bar) {
            *h = 2166136261u;
            for (int k = 0; k < (int)sizeof seq.fug.tab[i].note; k++)
                *h = (*h ^ ((const uint8_t *)seq.fug.tab[i].note)[k]) * 16777619u;
            for (int k = 0; k < (int)sizeof seq.fug.tab[i].len; k++)
                *h = (*h ^ ((const uint8_t *)seq.fug.tab[i].len)[k]) * 16777619u;
            return 1;
        }
    return 0;
}
#endif
static uint16_t snd_mark[MACH_NSC][MACH_NTRK];        /* (sndmark: the machine scenes' sounds then, the engine in the high byte's
                                                     * place folded in: expect sndchgS) */
static uint16_t snd_mark_of(int sc, int t) { return (uint16_t)(pats.mach.sc[sc].trk[t].snd ^ pats.mach.sc[sc].trk[t].eng << 15); }
static uint32_t pats_hash(void)                      /* FNV-1a 32 over the whole pattern store, the machine block too */
{
    uint32_t h = 2166136261u;
    const uint8_t *q = (const uint8_t *)&pats;
    for (uint32_t i = 0; i < sizeof pats; i++)
        h = (h ^ q[i]) * 16777619u;
    return h;
}
static uint32_t patlane_hash(void)                   /* FNV-1a 32 over pats.pat and pats.lane alone (song machine Task 13: the
                                                     * first machine entry leaves the patterns and their locks byte-equal) */
{
    uint32_t h = 2166136261u;
    const uint8_t *q = (const uint8_t *)pats.pat;
    for (uint32_t i = 0; i < sizeof pats.pat; i++)
        h = (h ^ q[i]) * 16777619u;
    q = (const uint8_t *)pats.lane;
    for (uint32_t i = 0; i < sizeof pats.lane; i++)
        h = (h ^ q[i]) * 16777619u;
    return h;
}
static uint32_t pm_mark_h;                           /* (pmark: pm_hash then) */
static uint32_t pm_hash(void)                        /* FNV-1a 32 over pats.pat and the lanes in use (track, pattern, parameter,
                                                     * values; not a free lane's leftovers or its generation): sig SIG1 fix 2,
                                                     * a refused bake leaves the patterns and their locks as they were */
{
    uint32_t h = 2166136261u;
    const uint8_t *q = (const uint8_t *)pats.pat;
    for (uint32_t i = 0; i < sizeof pats.pat; i++)
        h = (h ^ q[i]) * 16777619u;
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used) {
            const lane_t *l = &pats.lane[k];
            h = (h ^ l->trk) * 16777619u;
            h = (h ^ l->pat) * 16777619u;
            h = (h ^ (l->param & 0xFFu)) * 16777619u;
            h = (h ^ (l->param >> 8)) * 16777619u;
            for (int i = 0; i < NSTEP; i++)
                h = (h ^ l->val[i]) * 16777619u;
        }
    return h;
}
static int jc_lo10, jc_hi10, jc_unl, jc_notes, jc_six, jc_err, jc_steps, jc_band;   /* the last jclock's (up U6; jc_err, jc_steps:
                                                     * up U6-U7 fix) */
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "playing"))
        *got = seq.playing;
#if XY_SELFTEST
    else if (!strcmp(what, "selftest_boot"))        /* (up U12d) 1: the self-test boot */
        *got = stx_boot;
    else if (!strcmp(what, "selftest_flag"))        /* its one-shot .noinit flag set (a restart into it pending) */
        *got = stx_ni.magic == STX_MAGIC;
    else if (!strcmp(what, "selftest_done"))        /* the cases run so far */
        *got = stx_next;
    else if (!strcmp(what, "selftest_cases"))
        *got = stx_n;
    else if (!strcmp(what, "selftest_refused"))     /* the writes it refused (the store's, the bank's) */
        *got = (int)stx_refused;
    else if (!strcmp(what, "selftest_slow_ms"))     /* its slowest case, ms of the host's clock */
        *got = (int)(stx_slow / 24000u);
#endif
    else if (!strcmp(what, "scene"))
        *got = seq.scene + 1;
    else if (!strcmp(what, "mute"))
        *got = seq.mute;
    else if (!strncmp(what, "epar", 4) && strchr(what, '.')) {   /* eparT.P: the engine's own value of a parameter
                                                     * (with the locks and the shared LFO on a kit) */
        int t = atoi(what + 4) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = epar[t][p];
    } else if (!strcmp(what, "sendnotes"))            /* Setup's NOTES: MIDI notes out */
        *got = seq.send_notes;
    else if (!strcmp(what, "clock"))                /* Setup's CLOCK: SEQ_CLK_* (0 internal, 1 send, 2 receive) */
        *got = seq.clock;
    else if (!strcmp(what, "bar"))                  /* the bar Steps shows, from 1 (upstream 7575d0a) */
        *got = ui.bar + 1;
    else if (!strncmp(what, "plen", 4) && isnum(what + 4)) {   /* plenT: track T's pattern's length in steps */
        int t = atoi(what + 4) - 1;
        if (t < 0 || t >= NSEQT)
            return 0;
        *got = tpat(t)->len;
    } else if (!strcmp(what, "slot_reads"))         /* project_exists's reads of the flash so far */
        *got = (int)slot_reads;
    else if (!strncmp(what, "ppat", 4) && what[4])   /* ppatT: track T's pattern playing (the sequencer's), from 1 */
        *got = seq.ppat[(atoi(what + 4) - 1) % NSEQT] + 1;
    else if (!strcmp(what, "pat2"))                 /* track 2's pattern in the scene playing, from 1 */
        *got = pats.scene[seq.scene % NSCENE].pat[1] + 1;
    else if (!strncmp(what, "spat", 4) && strchr(what, '.')) {   /* spatS.T: scene S's pattern for track T, both
                                                     * from 1 */
        int sc = atoi(what + 4) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= NSCENE || t < 0 || t >= NSEQT)
            return 0;
        *got = pats.scene[sc].pat[t] + 1;
    } else if (!strcmp(what, "songlen"))            /* the song's slots */
        *got = pats.song.len;
    else if (!strncmp(what, "slotsc", 6))          /* slotscN: song slot N's scene, both from 1 */
        *got = pats.song.slot[(atoi(what + 6) - 1) & (NSONG - 1)].scene + 1;
    else if (!strcmp(what, "theme"))              /* the theme (THEME_*) */
        *got = theme_ix();
    else if (!strcmp(what, "listopen"))             /* a SEL list up */
        *got = lst.open;
    else if (!strncmp(what, "kmask", 5)) {         /* kmaskT.PAT.S: the kit sounds on that step (bit k: sound k + 1; sig
                                                     * SIG1 fix 3) */
        int t, pt, st;
        if (sscanf(what + 5, "%d.%d.%d", &t, &pt, &st) != 3 || t < 1 || t > NSEQT || pt < 1 || pt > NPATT || st < 1 ||
            st > NSTEP)
            return 0;
        *got = (int)kit_mask(&pats.pat[t - 1][pt - 1].st[st - 1]);
    } else if (!strcmp(what, "countin"))          /* REC + KNOB 2's count-in setting (proj.rsv[0]; sig SIG1 fix 3) */
        *got = proj.rsv[0];
    else if (!strncmp(what, "kvel", 4)) {          /* kvelT.PAT.S.K: kit sound K's own velocity on that step (0 none) */
        int t, pt, st, k;
        if (sscanf(what + 4, "%d.%d.%d.%d", &t, &pt, &st, &k) != 4)
            return 0;
        *got = step_vel(pats.lane, t - 1, pt - 1, st - 1, k - 1);
    } else if (!strncmp(what, "kcond", 5) || !strncmp(what, "ktrick", 6)) {   /* kcondT.PAT.S.K / ktrickT.PAT.S.K: kit
                                                     * sound K's condition / first trick (its own, or the step's) */
        int t, pt, st, k, tr = what[1] == 't';
        hit_t h;
        if (sscanf(what + (tr ? 6 : 5), "%d.%d.%d.%d", &t, &pt, &st, &k) != 4 || t < 1 || t > NTRK || pt < 1 ||
            pt > NPATT || st < 1 || st > NSTEP || k < 1 || k > NDRUM)
            return 0;
        hit_get(t - 1, pt - 1, st - 1, k - 1, &h);
        *got = tr ? h.comp : h.cond;
    } else if (!strcmp(what, "lanes"))              /* the lanes in use */
        *got = lane_count(pats.lane);
    else if (!strncmp(what, "kmute", 5))           /* kmute (the first kit's) or kmuteK (kit K's, from 1): the scene's
                                                     * kit sounds muted (bit k: sound k + 1) */
        *got = seq.kmute[(what[5] ? atoi(what + 5) - 1 : 0) & (NKITM - 1)];
    else if (!strcmp(what, "songpos"))              /* the song slot playing, from 1 */
        *got = seq.song_pos + 1;
    else if (!strcmp(what, "used"))                 /* the scenes that exist: bit s-1 for scene s */
        for (int i = *got = 0; i < NSCENE; i++)
            *got |= pats.scene[i].used << i;
    else if (!strcmp(what, "voices"))
        *got = eng_voices;
    else if (!strncmp(what, "held", 4) && isnum(what + 4) && atoi(what + 4) >= 1 && atoi(what + 4) <= NTRK)
        *got = synth_held_trk(SY, atoi(what + 4) - 1);   /* heldT: track T's synth voices held (synth.c; up U13c) */
    else if (!strncmp(what, "drumhits", 8) && what[8])   /* drumhitsT: track T's kit hits so far (engine.c host_trk_hits) */
        *got = (int)host_trk_hits[(atoi(what + 8) - 1) & 7];
    else if (!strncmp(what, "drumkeys", 8) && what[8])   /* drumkeysT: the keys track T hit so far (bit key - 1) */
        *got = (int)host_trk_keys[(atoi(what + 8) - 1) & 7];
#if SIG_BUILT
    else if (!strcmp(what, "machsig"))              /* the project's SIGNATURE: 1 the flag, 2 track 5 the pack's kit (sig SIG1) */
        *got = !!(pats.mach.flags & MACH_F_SIG) | sig_kit() << 1;
    else if (!strncmp(what, "sigpre", 6) && what[6])   /* sigpreS: machine scene S's track-5 pattern before its signature
                                                     * bake + 1, 0 none (mach.h mach_sig_pre) */
        *got = mach_sig_pre(&pats.mach, atoi(what + 6) - 1);
#endif
    else if (!strcmp(what, "drumhits"))             /* the kit's hits so far (sequenced and played) */
        *got = (int)host_drum_hits;
    else if (!strcmp(what, "noteons"))              /* the synth notes started so far (sequenced, generated and played) */
        *got = (int)host_note_ons;
    else if (!strncmp(what, "live", 4) && strchr(what, '.')) {   /* liveT.P: the value a lock or a motion holds track T's
                                                     * parameter P at now (engine_live: the knob's dot), -1 none */
        int t = atoi(what + 4) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = engine_live(t, p);
    }
    else if (!strncmp(what, "synlock", 7) && strchr(what, '.')) {   /* synlockT.P: the lock in effect on synth track T's
                                                     * parameter P (-1 none: the knob's) */
        int t = atoi(what + 7) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NTRK || p < 0 || p >= NTP)
            return 0;
        *got = synth_lock_value(SY, t, p);
    }
    else if (!strcmp(what, "heardvoices")) {         /* fugue Task 16 (fugue_unit_twin.xy): how many of tracks 1-4 started a
                                                     * synth note since heardreset (one: a voice alone) */
        *got = 0;
        for (int t = 0; t < 4; t++) {
            int h = 0;
            for (int n = 0; n < 128; n++)
                h += host_heard[t][n];
            *got += h > 0;
        }
    } else if (!strncmp(what, "heardall", 8) && what[8]) {   /* heardallT: track T's synth notes started since heardreset */
        int t = (atoi(what + 8) - 1 + NTRK) % NTRK;
        *got = 0;
        for (int n = 0; n < 128; n++)
            *got += host_heard[t][n];
    }
    else if (!strncmp(what, "heard", 5) && strchr(what, '.'))   /* heardT.N: track T's synth note N started, since
                                                                 * "heardreset" (times) */
        *got = host_heard[(atoi(what + 5) - 1 + NTRK) % NTRK][atoi(strchr(what, '.') + 1) & 127];
    else if (!strncmp(what, "brainfollows", 12) && what[12]) {   /* brainfollowsT: 1 when the conductor's chord is the one
                                                     * track T's last note set (its lowest note that note's pitch class: a
                                                     * FOLLOW step's single note sets its triad, seq.c brain_chord_of_root) */
        int t = (atoi(what + 12) - 1 + NTRK) % NTRK;
        *got = seq.brain_chord && host_last_note[t] && (seq.brain_chord & 0xFFu) % 12u == host_last_note[t] % 12u;
    } else if (!strcmp(what, "brainmoved"))         /* 1: the conductor's chord is not the one "brainmark" kept */
        *got = seq.brain_chord != host_brain_mark;
    else if (!strcmp(what, "guard"))
        *got = eng_voices_max;
    else if (!strcmp(what, "model_avg"))            /* the last "meter": the model's mean and peak load, % */
        *got = (int)(meter_avg + 0.5f);
    else if (!strcmp(what, "model_peak"))
        *got = (int)(meter_peak + 0.5f);
    else if (!strcmp(what, "cores"))
        *got = engine_core2_state();
    else if (!strcmp(what, "dirty"))
        *got = ui_dirty();
    else if (!strcmp(what, "btmidioff"))            /* the project's BT MIDI OFF bit (bt.c, proj.rsv[2]) */
        *got = (proj.rsv[2] & BT_MIDI_OFF) != 0;
    else if (!strcmp(what, "ask"))
        *got = ui_asking();
    else if (!strcmp(what, "mem"))                  /* the last save's share of a project slot, % */
        *got = project_mem_pct();
    else if (!strcmp(what, "tempo"))
        *got = (int)(seq_tempo(&seq) + 0.5f);
    else if (!strcmp(what, "tempo10"))              /* the tempo in tenths of a BPM (up U6: the clock in's, to 0.1) */
        *got = (int)(seq_tempo(&seq) * 10.0f + 0.5f);
    else if (!strcmp(what, "ext"))                  /* 1: following a clock in now (seq.h ext) */
        *got = seq.ext;
    else if (!strcmp(what, "extlock"))              /* the clock in's lock (seq.h ext_lock: 0 none, 1 its first beat, 2 a
                                                     * beat measured; up U6, a024909: 0 again once the clock is gone) */
        *got = seq.ext_lock;
    else if (!strcmp(what, "jctlo10") || !strcmp(what, "jcthi10"))   /* the last jclock's lowest / highest tempo (tenths)
                                                     * over the ticks from its settle on (eight beats and 5 s in) */
        *got = what[3] == 'l' ? jc_lo10 : jc_hi10;
    else if (!strcmp(what, "jcerr"))                /* ... the held tempo's largest distance from the clock's own BPM, in
                                                     * hundredths of a percent, rounded up (the U6 ruling, second: within 50,
                                                     * 0.5 %; upstream's 0.3 % band is jcband's, against the estimate; up U6-U7
                                                     * fix) */
        *got = jc_err;
    else if (!strcmp(what, "jcband"))               /* ... upstream's own band: at each beat's end the held tempo within
                                                     * 0.3 % of the estimate it holds (seq.c ext_tempo); the largest excess
                                                     * over it, hundredths of a percent rounded up (0: always inside) */
        *got = jc_band;
    else if (!strcmp(what, "jcsteps"))              /* ... the times it moved (hysteresis steps: the ruling allows one) */
        *got = jc_steps;
    else if (!strcmp(what, "jcunlocked"))           /* ... those ticks not locked (seq.h ext_lock not 2) */
        *got = jc_unl;
    else if (!strcmp(what, "jcnotes"))              /* ... the synth notes started from that tick to its end, less the
                                                     * sixteenths its ticks counted then (6 ticks each): 0 when a 1/16
                                                     * arp kept the clock's time */
        *got = jc_notes - jc_six;
    else if (!strcmp(what, "trk"))
        *got = proj.trk_sel + 1;
    else if (!strncmp(what, "name", 4) && what[4])  /* nameT: track T's name, its first letter's code */
        *got = (uint8_t)proj.trk[(atoi(what + 4) - 1 + NALLTRK) % NALLTRK].name[0];
    else if (!strcmp(what, "bank"))                 /* the sample bank: its factory entries, its data's bytes, entry N's
                                                     * rate */
        *got = smp_user_count();
    else if (!strcmp(what, "userbytes"))
        *got = (int)smp_user_bytes();
    else if (!strcmp(what, "protwrites"))           /* V15's protected sectors disturbed (host_prot_each) */
        *got = host_prot_each(0);
    else if (!strncmp(what, "rate", 4) && isnum(what + 4)) {
        const smp_t *sm = smp_entry(atoi(what + 4) - 1);
        *got = sm ? sm->rate : 0;
    }
    else if (!strncmp(what, "scene", 5) && strchr(what, '.')) {   /* sceneS.key / sceneS.scale: scene S's conductor key, scale */
        int sc = atoi(what + 5) - 1;
        const char *f = strchr(what, '.') + 1;
        if (sc < 0 || sc >= NSCENE || (strcmp(f, "key") && strcmp(f, "scale")))
            return 0;
        *got = !strcmp(f, "key") ? pats.scene[sc].brain_key : pats.scene[sc].brain_scale;
    } else if (!strcmp(what, "patssame")) {         /* patssame 1: the pattern store (the machine block too) byte-equal to patsmark's */
        *got = pats_mark_h == pats_hash();
        if (!*got && pats_mark_copy) {           /* (where: the first byte that differs, by member) */
            const uint8_t *q = (const uint8_t *)&pats;
            uint32_t i = 0;
            while (i < sizeof pats && q[i] == pats_mark_copy[i])
                i++;
            printf("  patssame: first difference at byte %u (%s)\n", (unsigned)i,
                   i < offsetof(patterns_t, weave) ? "pat" : i < offsetof(patterns_t, lane) ? "weave"
                   : i < offsetof(patterns_t, scene) ? "lane" : i < offsetof(patterns_t, song) ? "scene"
                   : i < offsetof(patterns_t, hit) ? "song" : i < offsetof(patterns_t, gen) ? "hit"
                   : i < offsetof(patterns_t, mach) ? "gen" : "mach");
        }
    } else if (!strcmp(what, "patlanesame"))          /* patlanesame 1: pats.pat and pats.lane byte-equal to patsmark's */
        *got = pl_mark_h == patlane_hash();
    else if (!strcmp(what, "projslot"))             /* the project's slot, 1..3 (0: none yet) */
        *got = proj_slot < NPROJ ? proj_slot + 1 : 0;
    else if (!strncmp(what, "machstyle", 9) && what[9]) {   /* machstyleS: machine scene S's style (ST_*) */
        int sc = atoi(what + 9) - 1;
        if (sc < 0 || sc >= MACH_NSC)
            return 0;
        *got = pats.mach.sc[sc].style;
    } else if (!strncmp(what, "machrsv", 7) && what[7]) {   /* machrsvS: machine scene S's rsv byte, raw (the fugue's scene
                                                     * byte: fugue Task 1 fix 1) */
        int sc = atoi(what + 7) - 1;
        if (sc < 0 || sc >= MACH_NSC)
            return 0;
        *got = pats.mach.sc[sc].rsv;
#if FUG_MODE
    } else if (!strncmp(what, "machsndsame", 11) && what[11]) {   /* machsndsameS: machine scene S's tracks 1-4 whose sound
                                                     * (engine and reference) is track 1's (fugue Task 9a) */
        int sc = atoi(what + 11) - 1;
        if (sc < 0 || sc >= MACH_NSC)
            return 0;
        *got = 0;
        for (int t = 0; t < MACH_NTRK; t++)
            *got += pats.mach.sc[sc].trk[t].eng == pats.mach.sc[sc].trk[0].eng &&
                    pats.mach.sc[sc].trk[t].snd == pats.mach.sc[sc].trk[0].snd;
    } else if (!strncmp(what, "fgconsort", 9) && what[9]) {   /* fgconsortS: machine scene S's tracks 1-4 whose sound
                                                     * (engine and reference) is their voice's in the consort (ui.c fug_snd,
                                                     * seq/style.h FUGUE_SND: fugue Task 9b) */
        int sc = atoi(what + 9) - 1;
        if (sc < 0 || sc >= MACH_NSC)
            return 0;
        *got = 0;
        for (int t = 0; t < MACH_NTRK; t++) {
            uint8_t e;
            uint16_t r;
            fug_snd(t, &e, &r);
            *got += r && pats.mach.sc[sc].trk[t].eng == e && pats.mach.sc[sc].trk[t].snd == r;
        }
    } else if (!strcmp(what, "fgstrict") || !strcmp(what, "fgtheme") || !strcmp(what, "fgdev") ||
               !strcmp(what, "fgvmask")) {          /* the fugue's parameters in force (fugue Task 9a): lane 0's last build
                                                     * (seq.h fug_ln_t par: Strictness, THEME as stored, ENTRY, the voices) */
        const fg_par_t *p = &seq.fug.ln[0].par;
        *got = what[2] == 's' ? p->strict : what[2] == 't' ? p->L : what[2] == 'd' ? p->dev : p->vmask;
    } else if (!strcmp(what, "fgfb")) {             /* (Task 12) the fugue bar sounding in the machine scene playing: the
                                                     * song bar less fug_t.l0 (0: its bar 0, a restart's line just past) */
        *got = (int)(((seq.step_tick - 1u) >> 4) - seq.fug.l0);
    } else if (!strcmp(what, "fgreq")) {            /* (Task 12) NEW THEME's request waiting (seq_t.fug_restart_req) */
        *got = seq.fug_restart_req;
    } else if (!strcmp(what, "fgpreok")) {          /* (fg T13 fix M1) the main loop's score made ahead for a scene cued or
                                                     * set (seq_t.fug_pre_ok: engine_scene's fug_cue_prep) */
        *got = seq.fug_pre_ok;
    } else if (!strcmp(what, "fglate")) {           /* (Task 12) the bar lines that found their bar unfinished (fug_late) */
        *got = seq.fug.late;
    } else if (!strcmp(what, "fgdacapo")) {         /* the da capos brainwatch saw */
        *got = (int)host_bw_dc;
    } else if (!strncmp(what, "fgsame", 6) && what[6]) {   /* fgsameV: the subject (V 0) or voice V (1-4) as fgmark kept
                                                     * it (fugue Task 11a) */
        uint32_t h[5];
        int v = atoi(what + 6);
        if (v < 0 || v > 4)
            return 0;
        host_fg_score(h);
        *got = h[v] == host_fg_mark[v];
    } else if (!strncmp(what, "fgreg", 5) && what[5]) {   /* fgregT: track T's voice inside its register (Task 11a) */
        uint32_t h[5];
        int t = atoi(what + 5) - 1;
        if (t < 0 || t >= MACH_NTRK)
            return 0;
        host_fg_score(h);
        *got = !(host_fg_vm >> (t & 3) & 1u) ? -1 : host_fg_lo[t & 3] != 0;
    } else if (!strcmp(what, "fgtabsame")) {        /* the bar fgtabmark kept: its slot as it was (Task 11a) */
        uint32_t h;
        *got = host_fg_tab_b && host_fg_slot(host_fg_tab_b, &h) && h == host_fg_tab_h;
#endif
    } else if (!strcmp(what, "machmode"))           /* the song machine's block (seq/mach.h): the project's mode, its version, */
        *got = pats.mach.mode;
    else if (!strcmp(what, "machver"))
        *got = pats.mach.ver;
    else if (!strcmp(what, "machscenes"))           /* the machine scenes (bit s-1 for scene s) */
        for (int i = *got = 0; i < MACH_NSC; i++)
            *got |= mach_scene(&pats.mach, i) << i;
    else if (!strncmp(what, "machpl", 6) && strchr(what, '.')) {   /* machplS.T: machine scene S's player of track T (raw) */
        int sc = atoi(what + 6) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = pats.mach.sc[sc].trk[t].pl;
    } else if (!strncmp(what, "machbaked", 9) && strchr(what, '.')) {   /* machbakedS.T: machine scene S's track T baked: its pattern + 1, 0 live */
        int sc = atoi(what + 9) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = pats.mach.sc[sc].trk[t].baked;
    } else if (!strncmp(what, "machspeed", 9) && strchr(what, '.')) {   /* machspeedS.T, machentS.T, machseedS.T: machine
                                                     * scene S's track T speed index, entropy, seed */
        int sc = atoi(what + 9) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = pats.mach.sc[sc].trk[t].speed;
    } else if (!strncmp(what, "machent", 7) && strchr(what, '.')) {
        int sc = atoi(what + 7) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = pats.mach.sc[sc].trk[t].entropy;
    } else if (!strncmp(what, "machseedsame", 12) && strchr(what, '.')) {   /* machseedsameS.R: tracks whose seed scenes S
                                                     * and R share (0..4) */
        int sc = atoi(what + 12) - 1, r = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || r < 0 || r >= MACH_NSC)
            return 0;
        *got = 0;
        for (int t = 0; t < MACH_NTRK; t++)
            *got += pats.mach.sc[sc].trk[t].seed == pats.mach.sc[r].trk[t].seed;
    } else if (!strncmp(what, "machseed", 8) && strchr(what, '.')) {
        int sc = atoi(what + 8) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = pats.mach.sc[sc].trk[t].seed;
    } else if (!strncmp(what, "seedchg", 7) && what[7]) {   /* seedchgS: scene S's tracks whose seed changed since seedmark */
        int sc = atoi(what + 7) - 1;
        if (sc < 0 || sc >= MACH_NSC)
            return 0;
        *got = 0;
        for (int t = 0; t < MACH_NTRK; t++)
            *got += pats.mach.sc[sc].trk[t].seed != seed_mark[sc][t];
    } else if (!strncmp(what, "sndchg", 6) && what[6]) {   /* sndchgS: scene S's tracks whose sound (or engine) changed since sndmark */
        int sc = atoi(what + 6) - 1;
        if (sc < 0 || sc >= MACH_NSC)
            return 0;
        *got = 0;
        for (int t = 0; t < MACH_NTRK; t++)
            *got += snd_mark_of(sc, t) != snd_mark[sc][t];
    } else if (!strcmp(what, "cued")) {             /* the scene cued (1-32), 0 none */
        *got = seq.playing && seq.cue < NSCENE && seq.cue != seq.scene ? seq.cue + 1 : 0;
#if MOD_SONG
    } else if (!strncmp(what, "machfam", 7) && what[7]) {   /* machfamS: machine scene S's family by its triple (1-4: the
                                                     * style's, ui.c sty_fam_of), as the renders name it (tools/render_styles.sh) */
        int sc = atoi(what + 7) - 1;
        if (!mach_scene(&pats.mach, sc))
            return 0;
        *got = sty_fam_of(sc, &STYLE[pats.mach.sc[sc].style % NSTYLE]) + 1;
    } else if (!strncmp(what, "stylefam", 8) && what[8]) {   /* stylefamS: the family machine scene S's sounds last followed
                                                     * (ui.c sty_key: a Groove post's, an excursion's too; 1-4), 0 none since
                                                     * its style or a load */
        int sc = atoi(what + 8) - 1;
        if (!mach_scene(&pats.mach, sc))
            return 0;
        *got = sty_key[sc].on ? sty_key[sc].fam + 1 : 0;
    } else if (!strncmp(what, "stylepick", 9) && strchr(what, '.')) {   /* stylepickS.T: machine scene S's track T holds the sound
                                                     * its style gives it for track 1's seed (ui.c sty_sound: the pool's pick,
                                                     * Task 16p), in the family its sounds follow (stylefam; none yet: its
                                                     * triple's), 1, or not, 0 */
        int sc = atoi(what + 9) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        uint8_t e;
        uint16_t r;
        const style_t *st;
        if (!mach_scene(&pats.mach, sc) || t < 0 || t >= MACH_NTRK)
            return 0;
        st = &STYLE[pats.mach.sc[sc].style % NSTYLE];
        sty_sound(st, sty_key[sc].on ? sty_key[sc].fam : sty_fam_of(sc, st), t, pats.mach.sc[sc].trk[0].seed, &e, &r);
        *got = pats.mach.sc[sc].trk[t].eng == e && pats.mach.sc[sc].trk[t].snd == r;
    } else if (!strncmp(what, "stylemem", 8) && strchr(what, '.')) {   /* stylememS.T: the member (1-4) of the pool of the
                                                     * family machine scene S's sounds follow (as stylepick) that its track
                                                     * T (2-4) holds, 0 none (a page-2 pick); the pick's: stylepickS.T */
        int sc = atoi(what + 8) - 1, t = atoi(strchr(what, '.') + 1) - 1, i;
        const style_t *st;
        const sty_pool_t *p;
        const mach_trk_t *m;
        if (!mach_scene(&pats.mach, sc) || t < 1 || t >= MACH_NTRK)
            return 0;
        st = &STYLE[pats.mach.sc[sc].style % NSTYLE];
        p = style_pool(st, sty_key[sc].on ? sty_key[sc].fam : sty_fam_of(sc, st), t - 1);
        m = &pats.mach.sc[sc].trk[t];
        i = m->snd && m->snd < SND_USER ? ui_snd_find(m->eng, m->snd) : -1;
        *got = 0;
        for (int k = 0; k < style_pool_n(p); k++)
            if (i >= 0 && i < NPRESETS && p->snd[k] == i && m->eng == PRESETS[i].par[TP_ENGINE])
                *got = k + 1;
    } else if (!strcmp(what, "stylefollowed")) {     /* the last stylefollow looked again (1) or found its triple the same (0) */
        *got = host_style_followed;
    } else if (!strcmp(what, "sndloads")) {          /* a machine scene's sound (Task 5): the sounds loaded so far (ui.c) */
        *got = snd_loads;
    } else if (!strcmp(what, "sndlate")) {           /* ... the stages that landed after their scene's line, playing */
        *got = eng_sound_late();
    } else if (!strcmp(what, "sndrefused")) {        /* ... the stages refused: another kind of track (ui.c) */
        *got = snd_refused;
    } else if (!strcmp(what, "sndkitfail")) {        /* ... the user kits a scene named that would not read (ui.c) */
        *got = snd_kitfail;
    } else if (!strcmp(what, "sndresolved")) {       /* ... the scene in force's tracks 1-4 whose sound is one this build has
                                                     * and loaded (its reference found among its engine's presets or kits,
                                                     * the engine present, the reference the track's now: Task 18,
                                                     * t_lean_song_no_jacq); each other printed */
        int sc = cur_scene();
        *got = 0;
        for (int t = 0; t < MACH_NTRK; t++) {
            const mach_trk_t *m = &pats.mach.sc[sc % MACH_NSC].trk[t];
            uint16_t r = snd_ref(sc, t);
            int ok = mach_scene(&pats.mach, sc) && r && !eg_absent(m->eng) && ui_snd_find(m->eng, r) >= 0 &&
                     ui_snd_loaded[t] == r && !eg_absent(proj.trk[t].par[TP_ENGINE]);
            if (!ok)
                printf("  sndresolved: track %d: eng %d ref %u loaded %u (track's engine %d)\n", t + 1, m->eng, r,
                       ui_snd_loaded[t], proj.trk[t].par[TP_ENGINE]);
            *got += ok;
        }
    } else if (!strcmp(what, "kitheld")) {           /* track 1's kit hits held on their old keys (a bit each) */
        *got = engine_host_kit_held();
    } else if (!strncmp(what, "sndloaded", 9) && what[9]) {   /* sndloadedT: the reference loaded on track T (1-4), 0 none */
        int t = atoi(what + 9) - 1;
        if (t < 0 || t >= MACH_NTRK)
            return 0;
        *got = ui_snd_loaded[t];
    } else if (!strncmp(what, "sndis", 5) && strchr(what, '.')) {   /* sndisS.T: 1 the reference loaded on track T (1-4) is
                                                     * machine scene S's (snd_ref: as it is staged, the Task 8 kit/twin
                                                     * choice), 0 another or none. With firstsndT 1 (the first note played
                                                     * the parameters on the track now): the first note played scene S's
                                                     * sound (Task 18b fix 1) */
        int sc = atoi(what + 5) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        uint16_t r = snd_ref(sc, t);
        *got = r && ui_snd_loaded[t] == r;
    } else if (!strncmp(what, "sndstage", 8) && what[8]) {   /* sndstageT: track T's stage (engine.h STG_*) */
        *got = eng_stage_state(atoi(what + 8) - 1);
    } else if (!strcmp(what, "sndcollide")) {        /* two factory presets of one engine with one reference (mach.h) */
        *got = 0;
        for (int i = 0; i < NPRESETS; i++)
            for (int j = i + 1; j < NPRESETS; j++)
                *got += PRESETS[i].par[TP_ENGINE] == PRESETS[j].par[TP_ENGINE] &&
                        snd_ref_factory(PRESETS[i].name) == snd_ref_factory(PRESETS[j].name);
        for (int i = 0; i < NFKITS; i++)             /* (and two factory kits) */
            for (int j = i + 1; j < NFKITS; j++)
                *got += snd_ref_factory(kit_name(i)) == snd_ref_factory(kit_name(j));
    } else if (!strncmp(what, "machsnd", 7) && strchr(what, '.')) {   /* machsndS.T: machine scene S's track T sound reference */
        int sc = atoi(what + 7) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = pats.mach.sc[sc].trk[t].snd;
    } else if (!strncmp(what, "machhand", 8) && strchr(what, '.')) {   /* machhandS.T: 1 machine scene S's track T (2-4) picked
                                                     * by hand on page 2 (seq/mach.h mach_hand: no style overwrites it), 0 not */
        int sc = atoi(what + 8) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = mach_hand(&pats.mach, sc, t);
    } else if (!strncmp(what, "macheng", 7) && strchr(what, '.')) {   /* machengS.T: ... its engine */
        int sc = atoi(what + 7) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK)
            return 0;
        *got = pats.mach.sc[sc].trk[t].eng;
    } else if (!strcmp(what, "bakestate")) {         /* the per-scene bake (seq.h BK_*: 0 idle, 1 armed, 2 recording, 3 done, 4 lost) */
        *got = seq_bake_state(&seq);
#if FUG_BAKE
    } else if (!strcmp(what, "bakemask")) {          /* BAKE FUGUE (fugue Task 13): the voices the bake armed last records
                                                     * (bit t; seq.h bk_mask; 0 a one-track bake) */
        *got = seq.bk_fg ? seq.bk_mask : 0;
    } else if (!strcmp(what, "fbredo")) {            /* fg T14 fix (m2): 1 while the undo stage is an undone BAKE FUGUE whose
                                                     * redo can still come (ui.c U_FBAKE, its patterns kept) */
        *got = undo.valid && undo.redo && undo.kind == U_FBAKE;
    } else if (!strncmp(what, "fbdpat", 6) && what[6]) {   /* fbdpatT: track T's pattern (from 1) an undone BAKE FUGUE's
                                                     * dropped stage left waiting to be emptied at its line (ui.c fbd), 0 none */
        int t = atoi(what + 6) - 1;
        if (t < 0 || t >= MACH_NTRK)
            return 0;
        *got = fbd.mask >> t & 1u ? fbd.pat[t] + 1 : 0;
    } else if (!strcmp(what, "bakewin")) {           /* fg T14 fix: the window BAKE FUGUE would take now (fug_bake_at: the
                                                     * song bar; 1 NO CLEAN WINDOW, 0 none) */
        *got = (int)fug_bake_at(&seq);
    } else if (!strcmp(what, "bakebar")) {           /* ... the scene bar its window starts at, as the UI says it (BAKE AT
                                                     * BAR n), 0 none armed */
        *got = seq.bk_fg && seq_bake_state(&seq) == BK_ARMED ? (int)((seq.bk_s0 >> 4) - ((seq.step_tick - 1u) >> 4) +
                                                                     seq.sc_bar + 1u) : 0;
#endif
    } else if (!strcmp(what, "bakehalf")) {          /* the per-scene bakes half-written (song machine Task 18, the stress): on
                                                     * tracks 1-4, a pattern holding a step that no machine scene's baked byte
                                                     * names, and a baked byte whose scene does not play its pattern; the baked
                                                     * bytes printed (a bake landed: done; none: lost or never) */
        *got = 0;
        for (int t = 0; t < MACH_NTRK; t++)
            for (int p = 0; p < NPATT; p++) {
                int st = 0, named = 0;
                for (int i = 0; i < NSTEP; i++)
                    st += !step_empty(&pats.pat[t][p].st[i]);
                for (int sc = 0; sc < MACH_NSC; sc++)
                    named |= mach_scene(&pats.mach, sc) && pats.mach.sc[sc].trk[t].baked == p + 1;
                if (st && !named) {
                    printf("  bakehalf: track %d pattern %d holds %d steps, no scene baked it\n", t + 1, p + 1, st);
                    ++*got;
                }
            }
        for (int sc = 0; sc < MACH_NSC; sc++)
            for (int t = 0; t < MACH_NTRK; t++)
                if (mach_scene(&pats.mach, sc) && pats.mach.sc[sc].trk[t].baked) {
                    int p = pats.mach.sc[sc].trk[t].baked - 1, st = 0;
                    for (int i = 0; i < NSTEP; i++)
                        st += !step_empty(&pats.pat[t][p].st[i]);
                    printf("  bakehalf: scene %d track %d baked P%d (%d steps)\n", sc + 1, t + 1, p + 1, st);
                    if (pats.scene[sc].pat[t] != p) {
                        printf("  bakehalf: ... but the scene plays P%d\n", pats.scene[sc].pat[t] + 1);
                        ++*got;
                    }
                }
#endif
    } else if (!strcmp(what, "heals")) {             /* the NaNs or infinities caught in the mix so far (engine.c heal) */
        *got = eng_heals;
    } else if (!strcmp(what, "ksrefused")) {         /* the Groove's K and S hits a budget refused so far (seq.c gen_admit) */
        *got = (int)seq_host_ks_refused;
    } else if (!strncmp(what, "ksmiss", 6) && what[6]) {   /* ksmissB: the kit sounds track 1's Groove had more K or S strokes due
                                                     * for in song bar B (from 1, since ksreset) than track 1's hits of them
                                                     * that reached the drum sink (seq.c seq_host_ks_hit); each printed */
        int b = atoi(what + 6) - 1;
        *got = 0;
        for (int k = 0; b >= 0 && b < SEQ_HOST_KS_BARS && k < NDRUM; k++)
            if (seq_host_ks_plan[b][k] > seq_host_ks_heard[b][k]) {
                printf("  ksmiss: bar %d key %d: %u due, %u heard\n", b + 1, k + 1, (unsigned)seq_host_ks_plan[b][k],
                       (unsigned)seq_host_ks_heard[b][k]);
                ++*got;
            }
    } else if (!strncmp(what, "ksplan", 6) && what[6]) {   /* ksplanB: track 1's Groove K and S strokes due in song bar B */
        int b = atoi(what + 6) - 1;
        *got = 0;
        for (int k = 0; b >= 0 && b < SEQ_HOST_KS_BARS && k < NDRUM; k++)
            *got += seq_host_ks_plan[b][k];
    } else if (!strcmp(what, "gendropall")) {        /* every track's generator notes refused since the start, summed */
        *got = 0;
        for (int t = 0; t < NTRK; t++)
            *got += seq_gen_notes_dropped(&seq, t);
    } else if (!strncmp(what, "restrike", 8)) {      /* restrike[T]: the notes started on a tag the sequencer still held (its
                                                     * note off never sent; engine.c host_held), track T's or every track's,
                                                     * since the start; fugue Task 15 */
        int t = what[8] ? atoi(what + 8) - 1 : -1;
        if (t >= NTRK)
            return 0;
        *got = 0;
        for (int i = 0; i < NTRK; i++)
            *got += (t < 0 || i == t) ? (int)host_restrike[i] : 0;
    } else if (!strcmp(what, "seqheld")) {           /* the synth notes the sequencer started and never ended (engine.c
                                                     * host_held: by tag, whatever the engine released on its own); each printed */
        *got = host_held_all();
        for (int t = 0; t < NTRK; t++)
            for (int i = 0; i < host_held_n[t]; i++)
                printf("  seqheld: track %d tag %08x\n", t + 1, (unsigned)host_held_tag[t][i]);
    } else if (!strncmp(what, "patsteps", 8) && strchr(what, '.')) {   /* patstepsT.P: the steps of track T's pattern P holding notes */
        int t = atoi(what + 8) - 1, p = atoi(strchr(what, '.') + 1) - 1;
        if (t < 0 || t >= NSEQT || p < 0 || p >= NPATT)
            return 0;
        *got = 0;
        for (int i = 0; i < NSTEP; i++)
            *got += !step_empty(&pats.pat[t][p].st[i]);
    } else if (!strcmp(what, "pmsame")) {           /* pmsame 1: the patterns and the lanes in use as at "pmark" (pm_hash) */
        *got = pm_mark_h == pm_hash();
    } else if (!strncmp(what, "patgroove", 9) && strchr(what, '.')) {   /* patgrooveT.P: track T's pattern P's GROOVE amount
                                                     * (sig SIG1 fix 2) */
        int t = atoi(what + 9) - 1, p = atoi(strchr(what, '.') + 1) - 1;
        if (t < 0 || t >= NSEQT || p < 0 || p >= NPATT)
            return 0;
        *got = pats.pat[t][p].groove;
    } else if (!strncmp(what, "patquant", 8) && strchr(what, '.')) {   /* patquantT.P: its QUANT (sig SIG1 fix 2) */
        int t = atoi(what + 8) - 1, p = atoi(strchr(what, '.') + 1) - 1;
        if (t < 0 || t >= NSEQT || p < 0 || p >= NPATT)
            return 0;
        *got = pats.pat[t][p].quant;
    } else if (!strncmp(what, "patlen", 6) && strchr(what, '.')) {   /* patlenT.P: track T's pattern P's length (steps; fg
                                                     * T13 fix M3: a BAKE FUGUE lost puts the header back) */
        int t = atoi(what + 6) - 1, p = atoi(strchr(what, '.') + 1) - 1;
        if (t < 0 || t >= NSEQT || p < 0 || p >= NPATT)
            return 0;
        *got = pats.pat[t][p].len;
    } else if (!strncmp(what, "pltype", 6) && what[6])   /* pltypeT: track T's player in force as the pages read it (pl_type) */
        *got = pl_type((atoi(what + 6) - 1 + NTRK) % NTRK);
    else if (!strcmp(what, "genmask"))              /* the tracks generating (seq.h gen_mask: bit t, latched each sixteenth) */
        *got = seq.gen_mask;
    else if (!strncmp(what, "gendrops", 8) && what[8])   /* gendropsT: track T's generator notes refused since the start (the
                                                     * UI's count: seq_gen_notes_dropped) */
        *got = seq_gen_notes_dropped(&seq, (atoi(what + 8) - 1 + NTRK) % NTRK);
    else if (!strcmp(what, "scbar"))                /* the bars since the scene playing began (seq.h sc_bar) */
        *got = seq.sc_bar;
    else if (!strcmp(what, "songtop"))              /* 1: SEL's PLAY SONG restart pending (ui.c song_top: from slot 1 once stopped) */
        *got = song_top;
    else if (!strcmp(what, "cpupeak"))              /* the render's peak load since the last read (the Debug page's
                                                     * "peak"; read and reset, as the page does), % */
        *got = (int)plat_cpu_peak_pct();
    else if (!strcmp(what, "notelog"))              /* the notes and hits logged since "notelog N" (at most N) */
        *got = (int)host_log_n;
    else if (!strncmp(what, "firstsnd", 8) && what[8]) {   /* firstsndT: 1 track T's first note or hit since "notelog N"
                                                     * played the parameters on it now (engine.c host_first), 0 others, -1
                                                     * none yet */
        int t = atoi(what + 8) - 1;
        if (t < 0 || t >= NTRK)
            return 0;
        *got = !(host_first_m >> t & 1u) ? -1 : host_first_h[t] == host_par_h(t);
    } else if (!strcmp(what, "notelogh")) {          /* fugue Task 15 (t_fg_stress): the log since "notelog N", its hash
                                                     * (in order), its set (each note with its song tick: fg T15 fix, review
                                                     * m-6) and count printed ("notelogh: H set S n N", for a second run to
                                                     * equal); 0 */
        printf("  notelogh: %08x set %08x n %u\n", (unsigned)host_log_h, (unsigned)host_log_set, (unsigned)host_log_n);
        *got = 0;
    } else if (!strcmp(what, "notelogsame"))          /* 1: the log since "notelog N" is the one "notelogsave" kept (count and order) */
        *got = host_log_h == host_log_saved_h && host_log_n == host_log_saved_n;
    else if (!strcmp(what, "notelogsetsame"))       /* 1: the log since "notelog N" holds the notes "notelogsave" kept, each in
                                                     * the same sixteenth from its start (the order within one left out: a
                                                     * baked step plays its sounds in their order, the Groove its K and S first) */
        *got = host_log_set == host_log_saved_set && host_log_n == host_log_saved_n;
    else if (!strcmp(what, "notelogpair"))          /* the notes in notelogpair's first window */
        *got = (int)host_pair_n[0];
    else if (!strcmp(what, "ansshape")) {           /* fg T16 fix2 (the twin's check 3): 1 when anslog's second window is the
                                                     * first's line again a 4th or a 5th away: as many notes, each on the
                                                     * same sixteenth from its window's start, the same contour (each step
                                                     * up, down or the same as the first's), and each note a 4th or a 5th
                                                     * from the first's (its distance in semitones 5, 6 or 7, octaves left
                                                     * out: the scale's 4th or 5th, the diminished one of a diatonic answer
                                                     * included); the pairs printed */
        int n = host_ans_n[0], ok = n > 0 && n == host_ans_n[1];
        for (int i = 0; i < n && i < host_ans_n[1]; i++) {
            int a = host_ans_note[0][i], b = host_ans_note[1][i], d = ((b - a) % 12 + 12) % 12;
            int sa = i ? (a > host_ans_note[0][i - 1]) - (a < host_ans_note[0][i - 1]) : 0;
            int sb = i ? (b > host_ans_note[1][i - 1]) - (b < host_ans_note[1][i - 1]) : 0;
            int qa = (host_ans_tick[0][i] + GEN_TICKS / 2) / GEN_TICKS, qb = (host_ans_tick[1][i] + GEN_TICKS / 2) / GEN_TICKS;
            printf("  ans %d: %d @%d -> %d @%d (%d)\n", i, a, qa, b, qb, d);
            ok = ok && qa == qb && sa == sb && (d == 5 || d == 6 || d == 7);
        }
        printf("  ans: %d and %d notes\n", n, host_ans_n[1]);
        *got = ok;
    }
    else if (!strcmp(what, "notelogpairsame"))      /* 1: notelogpair's two windows hold the same notes, each at the same tick
                                                     * from its window's start (the order within a tick left out) */
        *got = host_pair_n[0] > 0 && host_pair_n[0] == host_pair_n[1] && host_pair_set[0] == host_pair_set[1];
    else if (!strcmp(what, "notelogpairpitch"))     /* 1: notelogpair's two windows hold the same pitches, each in the same
                                                     * sixteenth (the nearest) from its window's start: velocity and a tick
                                                     * or so left out (a live chord's note may wait a tick for the block's
                                                     * note budget, seq.h GEN_NOTE_MAX; its baked step plays on the line) */
        *got = host_pair_n[0] > 0 && host_pair_n[0] == host_pair_n[1] && host_pair_pit[0] == host_pair_pit[1];
    else if (!strcmp(what, "punch_drum"))           /* the punch masks in effect (seq.h PX_* bits) */
        *got = (int)eng_punch_drum;
    else if (!strcmp(what, "punch_mel"))
        *got = (int)eng_punch_mel;
    else if (!strcmp(what, "pump"))                 /* the pump's duck now, tenths of a dB */
        *got = (int)(eng_pump_db * 10.0f + 0.5f);
    else if (!strncmp(what, "mst.", 4)) {           /* mst.NAME: a master value */
        int k;
        for (k = 0; k < NMS && !ieq(what + 4, MN[k]); k++)
            ;
        if (k == NMS)
            return 0;
        *got = proj.master[k];
    }
    else if (!strcmp(what, "ccouts"))               /* CCs / Program Changes sent (midicc.c) since "ccreset" */
        *got = (int)cc_out_n;
    else if (!strcmp(what, "ccst"))                 /* the last one's status, first and second data byte */
        *got = (int)(cc_out_last >> 16);
    else if (!strcmp(what, "ccd1"))
        *got = (int)(cc_out_last >> 8 & 0xFFu);
    else if (!strcmp(what, "ccd2"))
        *got = (int)(cc_out_last & 0xFFu);
    else if (!strncmp(what, "notepar", 7) && strchr(what, '.')) {   /* noteparT.P: parameter P as the synth read it at
                                                                    * track T's last note on */
        int t = atoi(what + 7) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NTRK || p < 0 || p >= NTP)
            return 0;
        *got = host_note_par[t][p];
    } else if (!strncmp(what, "par", 3) && strchr(what, '.')) {   /* parT.P: parameter P of track T */
        int t = atoi(what + 3) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = proj.trk[t].par[p];
    } else
        return 0;
    return 1;
}

static int expect_val(const char *what, int got, const char *val)   /* (fm1-base's expect's way with a value) */
{
    if (val[0] == '<' || val[0] == '>') {
        int lim = (int)strtol(val + 1, 0, 0);
        if (val[0] == '<' ? got >= lim : got <= lim) {
            printf("FAIL expect %s %s, got %d\n", what, val, got);
            return 1;
        }
        printf("  ok %s == %d (%s)\n", what, got, val);
        return 0;
    }
    if (got != (int)strtol(val, 0, 0)) {
        printf("FAIL expect %s == %s, got %d\n", what, val, got);
        return 1;
    }
    printf("  ok %s == %d\n", what, got);
    return 0;
}

static struct { uint8_t par[NTP]; char name[NAME_LEN]; uint16_t preset_i, pick_preset; uint8_t ok, trk; } snd_snap;   /* soundsnap's */
static uint32_t fb_main_hash(void)                   /* FNV-1a 32 over the screen's pixels from the main band down (fbhash's) */
{
    uint32_t hsh = 2166136261u;
    for (int32_t y = MAIN_Y; y < 240; y++)
        for (int32_t x = 0; x < 240; x++)
            hsh = (hsh ^ fb[y * 240 + x]) * 16777619u;
    return hsh;
}
static uint32_t fb_mark;                             /* (fbmark: those pixels' hash then; expect fbdiff 1: they changed since) */
static uint32_t sig_mark;                            /* (sigmark: the main band's hash then) */
/* the expects with more words than fm1-base's: 1 = handled (a failure counted in host_fails) */
static int expect_more(const char *what, const char *a, const char *b, const char *c)
{
    if (!strcmp(what, "step")) {                    /* expect step T VALUE: the playhead of track T (0-based) */
        host_fails += expect_val(what, eng_step[(atoi(a) - 1) % NSEQT], b);
    } else if (!strcmp(what, "text")) {             /* expect text T PARAM VALUE: the value as the screen shows it
                                                     * (tp_text_par's number part; '_' for a space: 909_crash) */
        int t = atoi(a) - 1, p = param_of(b), bad = 0, i;
        char num[16] = "", unit[8] = "";
        if (t >= 0 && t < NTRK && p >= 0 && p < NTP)
            tp_text_par(p, proj.trk[t].par[p], proj.trk[t].par, num, unit);
        for (i = 0; !bad && (num[i] || c[i]); i++)
            bad = num[i] != (c[i] == '_' ? ' ' : c[i]);
        printf("%s text %s \"%s\"%s%s\n", bad ? "FAIL" : "  ok", b, num, bad ? ", expected " : "", bad ? c : "");
        host_fails += bad;
    } else if (!strcmp(what, "page")) {             /* expect page NAME ('_' for a space: Play_2) */
        const char *p = ui_page_name();
        int bad = 0, i;
        for (i = 0; !bad && (p[i] || a[i]); i++)    /* (stops at the first difference: neither read past its end) */
            bad = p[i] != (a[i] == '_' ? ' ' : a[i]);
        printf("%s page \"%s\"%s%s\n", bad ? "FAIL" : "  ok", p, bad ? ", expected " : "", bad ? a : "");
        host_fails += bad;
    } else if (!strcmp(what, "comp")) {             /* expect comp T S VALUE: step S's component on the playing pattern */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect comp: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        printf("  comp %s step %s: %d/%d and %d/%d\n", a, b, tp->st[s].comp, tp->st[s].cval, tp->st[s].comp2,
               tp->st[s].cval2);
        host_fails += expect_val(what, tp->st[s].comp, c);
    } else if (!strcmp(what, "stamped") || !strcmp(what, "unstamped")) {   /* expect stamped T P VALUE: the steps of track T's
                                                     * pattern P (1-based, 0 the one playing) holding a note and whose
                                                     * TONALITY is 0 (seq_step_pitch's reading: comp, else comp2), the stamp
                                                     * a bake gives a following track's notes (seq.c bake_note: they play as
                                                     * baked, not through the conductor again); unstamped: holding a note
                                                     * without it */
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        int k = 0, s, i;
        if (!tp) {
            printf("FAIL expect %s: no track %s pattern %s\n", what, a, b);
            host_fails++;
            return 1;
        }
        for (s = 0; s < NSTEP; s++) {
            const step_t *st = &tp->st[s];
            int tv = st->comp == SC_TONALITY ? st->cval : st->comp2 == SC_TONALITY ? st->cval2 : -1;
            for (i = 0; i < SN && !st->note[i]; i++)
                ;
            k += i < SN && (tv == 0) == !strcmp(what, "stamped");
        }
        host_fails += expect_val(what, k, c);
    } else if (!strcmp(what, "slen")) {             /* expect slen T S VALUE: step S's length code on the playing pattern (0 = the pattern's) */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect slen: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        host_fails += expect_val(what, tp->st[s].len, c);
    } else if (!strcmp(what, "loop")) {             /* expect loop T FROM TO: the loop of track T's playing pattern (1-based steps) */
        tpat_t *tp = pat_of(atoi(a), 0);
        int f, e;
        if (!tp) {
            printf("FAIL expect loop: no track %s\n", a);
            host_fails++;
            return 1;
        }
        pat_loop(tp, &f, &e);
        printf("  loop %s: steps %d to %d\n", a, f + 1, e);
        host_fails += expect_val("loop from", f + 1, b);
        host_fails += expect_val("loop to", e, c);
    } else if (!strcmp(what, "cval")) {             /* expect cval T S VALUE: step S's first component's value */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect cval: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        host_fails += expect_val(what, tp->st[s].cval, c);
    } else if (!strcmp(what, "note")) {             /* expect note T PAT S VALUE: five words */
        char t[16], pt[16], st[16], v[16];
        tpat_t *tp;
        int s, got;
        if (sscanf(plat_host_line, "%*s %*s %15s %15s %15s %15s", t, pt, st, v) != 4) {
            printf("FAIL expect note: T PAT S VALUE\n");
            host_fails++;
            return 1;
        }
        tp = pat_of(atoi(t), atoi(pt));
        s = atoi(st) - 1;
        got = !tp || s < 0 || s >= NSTEP ? -1 : host_kit(atoi(t) - 1) ? kit_first(&tp->st[s]) : tp->st[s].note[0];
        if (got != atoi(v)) {
            printf("FAIL expect note %s %s %s == %s, got %d\n", t, pt, st, v, got);
            host_fails++;
        } else
            printf("  ok note %s %s %s == %d\n", t, pt, st, got);
    } else if (!strcmp(what, "noteat") || !strcmp(what, "stepvel")) {   /* expect noteat T PAT S I VALUE: the step's
                                                     * I-th note (1-4); expect stepvel T PAT S VALUE: its velocity */
        char t[16], pt[16], st[16], i[16], v[16];
        tpat_t *tp;
        int s, k, got, at = !strcmp(what, "noteat");
        if (sscanf(plat_host_line, at ? "%*s %*s %15s %15s %15s %15s %15s" : "%*s %*s %15s %15s %15s %15s",
                   t, pt, st, at ? i : v, v) != 4 + at) {
            printf(at ? "FAIL expect noteat: T PAT S I VALUE\n" : "FAIL expect stepvel: T PAT S VALUE\n");
            host_fails++;
            return 1;
        }
        tp = pat_of(atoi(t), atoi(pt));
        s = atoi(st) - 1;
        k = at ? atoi(i) - 1 : 0;
        got = !tp || s < 0 || s >= NSTEP || k < 0 || k >= SN ? -1 : at ? tp->st[s].note[k] : tp->st[s].vel;
        if (got != atoi(v)) {
            printf("FAIL expect %s %s %s %s%s%s == %s, got %d\n", what, t, pt, st, at ? " " : "", at ? i : "", v, got);
            host_fails++;
        } else
            printf("  ok %s %s %s %s%s%s == %d\n", what, t, pt, st, at ? " " : "", at ? i : "", got);
    } else if (!strcmp(what, "notehas")) {          /* expect notehas T PAT S VALUE: step S holds the note in any of its slots */
        char t[16], pt[16], st[16], v[16];
        tpat_t *tp;
        int s, got = 0;
        if (sscanf(plat_host_line, "%*s %*s %15s %15s %15s %15s", t, pt, st, v) != 4) {
            printf("FAIL expect notehas: T PAT S VALUE\n");
            host_fails++;
            return 1;
        }
        tp = pat_of(atoi(t), atoi(pt));
        s = atoi(st) - 1;
        if (tp && s >= 0 && s < NSTEP)
            for (int i = 0; i < SN; i++)
                got |= tp->st[s].note[i] == atoi(v) && atoi(v) != 0;
        if (!got) {
            printf("FAIL expect notehas %s %s %s %s\n", t, pt, st, v);
            host_fails++;
        } else
            printf("  ok notehas %s %s %s %s\n", t, pt, st, v);
    } else if (!strcmp(what, "pool")) {            /* expect pool T PAT MASK: a random pattern's pitch-class pool */
        char t[16], pt[16], v[16];
        int got;
        if (sscanf(plat_host_line, "%*s %*s %15s %15s %15s", t, pt, v) != 3) {
            printf("FAIL expect pool: T PAT MASK\n");
            host_fails++;
            return 1;
        }
        got = lane_pool_get(pats.lane, atoi(t) - 1, atoi(pt) - 1);
        if (got != (int)strtol(v, 0, 0)) {
            printf("FAIL expect pool %s %s == %s, got 0x%03x\n", t, pt, v, got);
            host_fails++;
        } else
            printf("  ok pool %s %s == 0x%03x\n", t, pt, got);
    } else if (!strcmp(what, "lane")) {            /* expect lane T PAT PARAM N: the steps a lock / motion lane holds */
        char t[16] = {0}, pt[16] = {0}, pn[24] = {0}, nv[16] = {0};
        int ln, got = 0;
        sscanf(plat_host_line, "%*s %*s %15s %15s %23s %15s", t, pt, pn, nv);
        ln = lane_find(pats.lane, atoi(t) - 1, atoi(pt) - 1, param_of(pn));
        for (int i = 0; ln >= 0 && i < NSTEP; i++)
            got += pats.lane[ln].val[i] != LOCK_NONE;
        if ((atoi(nv) == 0) != (got == 0) || (atoi(nv) > 0 && got < atoi(nv))) {
            printf("FAIL expect lane %s %s %s >= %s, got %d\n", t, pt, pn, nv, got);
            host_fails++;
        } else
            printf("  ok lane %s %s %s: %d steps\n", t, pt, pn, got);
    } else if (!strcmp(what, "storedpar")) {       /* expect storedpar SLOT T PARAM V: the byte slot SLOT's saved settings
                                                     * hold for track T's PARAM, as stored (settings_unpack alone: none of
                                                     * settings_valid's load maps; proj as it was after; Task 18d) */
        static settings_t keep;
        char sl[16] = {0}, t[16] = {0}, pn[24] = {0}, nv[16] = {0};
        int s, tt, p, n, got = -1;
        sscanf(plat_host_line, "%*s %*s %15s %15s %23s %15s", sl, t, pn, nv);
        s = atoi(sl) - 1;
        tt = atoi(t) - 1;
        p = param_of(pn);
        keep = proj;
        n = s >= 0 && s < NPROJ ? plat_store_load(OBJ_PROJ(s, 0), io_buf, sizeof io_buf) : -1;
        if (n > 0 && settings_unpack(n) == 0 && tt >= 0 && tt < NALLTRK && p >= 0 && p < NTP)
            got = proj.trk[tt].par[p];
        proj = keep;
        if (got != atoi(nv)) {
            printf("FAIL expect storedpar %s %s %s == %s, got %d\n", sl, t, pn, nv, got);
            host_fails++;
        } else
            printf("  ok storedpar %s %s %s == %d\n", sl, t, pn, got);
    } else if (!strcmp(what, "lockv")) {           /* expect lockv T PAT S PARAM V: the lock on step S (V -1: none) */
        char t[16] = {0}, pt[16] = {0}, st[16] = {0}, pn[24] = {0}, nv[16] = {0};
        int ln, s, got = -1;
        sscanf(plat_host_line, "%*s %*s %15s %15s %15s %23s %15s", t, pt, st, pn, nv);
        ln = lane_find(pats.lane, atoi(t) - 1, atoi(pt) - 1, param_of(pn));
        s = atoi(st) - 1;
        if (ln >= 0 && s >= 0 && s < NSTEP && pats.lane[ln].val[s] != LOCK_NONE)
            got = pats.lane[ln].val[s];
        if (got != atoi(nv)) {
            printf("FAIL expect lockv %s %s %s %s == %s, got %d\n", t, pt, st, pn, nv, got);
            host_fails++;
        } else
            printf("  ok lockv %s %s %s %s == %d\n", t, pt, st, pn, got);
    } else if (!strcmp(what, "weavebytes")) {      /* expect weavebytes HEX: the weave's stored bytes (unused since
                                                     * 2026-11-04, kept by the format): FNV-1a 32 over pats.weave, every
                                                     * scene's weave byte and every track's rsv[0..3], in that order */
        uint32_t hsh = 2166136261u;
        const uint8_t *q = (const uint8_t *)pats.weave;
        for (uint32_t i = 0; i < sizeof pats.weave; i++)
            hsh = (hsh ^ q[i]) * 16777619u;
        for (int i = 0; i < NSCENE; i++)
            hsh = (hsh ^ pats.scene[i].weave) * 16777619u;
        for (int t = 0; t < NALLTRK; t++)
            for (int i = 0; i < 4; i++)
                hsh = (hsh ^ proj.trk[t].rsv[i]) * 16777619u;
        if (hsh != (uint32_t)strtoul(a, 0, 16)) {
            printf("FAIL expect weavebytes == %s, got %08x\n", a, (unsigned)hsh);
            host_fails++;
        } else
            printf("  ok weavebytes == %08x\n", (unsigned)hsh);
    } else if (!strcmp(what, "statehash")) {        /* fg D-FMT: expect statehash HEX: FNV-1a 32 over the whole pattern
                                                     * store (the machine and generator blocks in it: RAW_LEN, as a save
                                                     * packs it) and the settings (proj) but their format word and the
                                                     * save count (rsv[4..7]), so a project loaded by two builds compares */
        uint32_t hsh = 2166136261u;
        settings_t cs = proj;
        const uint8_t *q = (const uint8_t *)&pats;
        cs.format = 0;
        memset(cs.rsv + 4, 0, 4);
        for (uint32_t i = 0; i < PAT_RAW_LEN; i++)
            hsh = (hsh ^ q[i]) * 16777619u;
        q = (const uint8_t *)&cs;
        for (uint32_t i = 0; i < sizeof cs; i++)
            hsh = (hsh ^ q[i]) * 16777619u;
        if (hsh != (uint32_t)strtoul(a, 0, 16)) {
            printf("FAIL expect statehash == %s, got %08x\n", a, (unsigned)hsh);
            host_fails++;
        } else
            printf("  ok statehash == %08x\n", (unsigned)hsh);
    } else if (!strcmp(what, "noteloghx")) {        /* fg D-FMT: expect noteloghx H S N: the log since "notelog N" (notelogh's
                                                     * hash in order, its set and its count) equals H, S (hex) and N */
        if (host_log_h != (uint32_t)strtoul(a, 0, 16) || host_log_set != (uint32_t)strtoul(b, 0, 16) ||
            host_log_n != (uint32_t)strtoul(c, 0, 10)) {
            printf("FAIL expect noteloghx == %s %s %s, got %08x %08x %u\n", a, b, c, (unsigned)host_log_h,
                   (unsigned)host_log_set, (unsigned)host_log_n);
            host_fails++;
        } else
            printf("  ok noteloghx == %08x %08x %u\n", (unsigned)host_log_h, (unsigned)host_log_set, (unsigned)host_log_n);
    } else if (!strcmp(what, "patshash")) {         /* expect patshash HEX: FNV-1a 32 over the pattern store's bytes up to
                                                     * format 21's end (patterns, lanes, scenes, song, hits, generators:
                                                     * not the machine block), as a format 21 project saved them */
        uint32_t hsh = 2166136261u;
        const uint8_t *q = (const uint8_t *)&pats;
        for (uint32_t i = 0; i < PAT_RAW_LEN21; i++)
            hsh = (hsh ^ q[i]) * 16777619u;
        if (hsh != (uint32_t)strtoul(a, 0, 16)) {
            printf("FAIL expect patshash == %s, got %08x\n", a, (unsigned)hsh);
            host_fails++;
        } else
            printf("  ok patshash == %08x\n", (unsigned)hsh);
    } else if (!strcmp(what, "genraw")) {           /* expect genraw T HEX: track T's generator record as 38 hex digits */
        char hex[2 * GEN_B + 1];
        int t = atoi(a) - 1;
        if (t < 0 || t >= NTRK) {
            printf("FAIL expect genraw: no track %s\n", a);
            host_fails++;
            return 1;
        }
        for (int i = 0; i < GEN_B; i++)
            snprintf(hex + 2 * i, 3, "%02x", pats.gen.rec[t][i]);
        if (strcmp(hex, b)) {
            printf("FAIL expect genraw %s == %s, got %s\n", a, b, hex);
            host_fails++;
        } else
            printf("  ok genraw %s == %s\n", a, hex);
    } else if (!strcmp(what, "genkind")) {          /* expect genkind T VALUE: the record's content tag (0 none, 1 Euclid, 2 Stars) */
        int t = atoi(a) - 1;
        host_fails += expect_val(what, t < 0 || t >= NTRK ? -1 : pats.gen.rec[t][0] & 3, b);
    } else if (!strcmp(what, "genver")) {           /* expect genver VALUE: the generator block's version byte */
        host_fails += expect_val(what, pats.gen.ver, a);
    } else if (!strcmp(what, "streamhash")) {       /* fg D-FMT fix (review I-2): expect streamhash SLOT HEX: FNV-1a 32 over
                                                     * slot SLOT's stream objects as stored (1..PROJ_NOBJ-1: each one's
                                                     * length word, then its bytes), so a test sees whether an open
                                                     * rewrote the patterns on the flash */
        int slot = atoi(a) - 1;
        uint32_t hsh = 2166136261u;
        if (slot < 0 || slot >= NPROJ) {
            printf("FAIL expect streamhash: no slot %s\n", a);
            host_fails++;
            return 1;
        }
        store_ready();
        for (uint32_t k = 1; k < PROJ_NOBJ; k++) {
            uint32_t o = OBJ_PROJ(slot, k), n = store_len[o] > 0 ? (uint32_t)store_len[o] : 0u;
            for (uint32_t i = 0; i < 4u; i++)
                hsh = (hsh ^ (uint8_t)((uint32_t)store_len[o] >> (8u * i))) * 16777619u;
            for (uint32_t i = 0; i < n; i++)
                hsh = (hsh ^ store[o][i]) * 16777619u;
        }
        if (hsh != (uint32_t)strtoul(b, 0, 16)) {
            printf("FAIL expect streamhash %s == %s, got %08x\n", a, b, (unsigned)hsh);
            host_fails++;
        } else
            printf("  ok streamhash %s == %08x\n", a, (unsigned)hsh);
    } else if (!strcmp(what, "storefmt") || !strcmp(what, "streamlen")) {
        /* expect storefmt SLOT VALUE: the format word of slot SLOT's settings object as stored; expect streamlen SLOT
         * VALUE: the raw length in its stream header (its first stream object): what a save wrote. Both words sit at
         * byte 4 of their object (project.c: magic or stream word first). */
        uint32_t obj = OBJ_PROJ(atoi(a) - 1, !strcmp(what, "storefmt") ? 0 : 1);
        int n = plat_store_load(obj, io_buf, sizeof io_buf);
        host_fails += expect_val(what, n >= 8 ? (int)get32(io_buf + 4) : -1, b);
    } else if (!strcmp(what, "soundsame") || !strcmp(what, "sounddiff")) {   /* expect soundsame T | sounddiff T: the track's sound against soundsnap */
        int t = atoi(a) - 1, first = -1, same;
        if (!snd_snap.ok || t != snd_snap.trk) {
            printf("FAIL expect %s: no soundsnap of track %s\n", what, a);
            host_fails++;
            return 1;
        }
        for (int i = 0; i < NTP && first < 0; i++)   /* (everything but the player: it is the one byte a generator page may change) */
            if (i != TP_PLAYER && proj.trk[t].par[i] != snd_snap.par[i])
                first = i;
        same = first < 0 && !memcmp(proj.trk[t].name, snd_snap.name, NAME_LEN) && ui.preset_i == snd_snap.preset_i &&
               ui.pick_preset == snd_snap.pick_preset;
        if (!strcmp(what, "soundsame") ? !same : same) {
            printf("FAIL expect %s %s (first differing parameter %d, preset_i %u/%u, pick %u/%u)\n", what, a, first,
                   (unsigned)ui.preset_i, (unsigned)snd_snap.preset_i, (unsigned)ui.pick_preset, (unsigned)snd_snap.pick_preset);
            host_fails++;
        } else
            printf("  ok %s %s\n", what, a);
    } else if (!strcmp(what, "genbits")) {          /* expect genbits T OFF N VALUE: N bits of track T's generator record from bit OFF (LSB first) */
        char t[16] = {0}, off[16] = {0}, nb[16] = {0}, v[16] = {0};
        unsigned got = 0, o, n;
        int tr;
        sscanf(plat_host_line, "%*s %*s %15s %15s %15s %15s", t, off, nb, v);
        tr = atoi(t) - 1;
        o = (unsigned)atoi(off);
        n = (unsigned)atoi(nb);
        if (tr < 0 || tr >= NTRK || n < 1 || n > 24 || o + n > 8u * GE_REC) {
            printf("FAIL expect genbits: T OFF N VALUE out of range\n");
            host_fails++;
            return 1;
        }
        for (unsigned i = 0; i < n; i++)
            got |= (unsigned)(pats.gen.rec[tr][(o + i) >> 3] >> ((o + i) & 7u) & 1u) << i;
        host_fails += expect_val("genbits", (int)got, v);
    } else if (!strcmp(what, "recent")) {           /* expect recent T N: the count of track T's list of sounded generator notes (seq_gen_recent) */
        gen_recent_t rl[6];
        uint8_t stamp;
        host_fails += expect_val(what, seq_gen_recent(&seq, atoi(a) - 1, rl, &stamp), b);
    } else if (!strcmp(what, "voices_trk")) {       /* expect voices_trk T N: track T's synth voices sounding and not releasing
                                                     * (synth_track_held; "voices" is global and counts releasing ones too) */
        host_fails += expect_val(what, synth_track_held(SY, atoi(a) - 1), b);
    } else if (!strcmp(what, "starsflash")) {       /* expect starsflash T N: the stars the Stars picture flashes now (pages.c stars_read, stars_pose); -1 not STARS, -2 torn */
        int t = atoi(a) - 1, got = -1;
        if (t >= 0 && t < NTRK && pl_type(t) == PL_STARS) {
            stars_in_t in;
            con_px_t p[CON_MAX_STARS];
            got = -2;
            if (stars_read(t, &in)) {
                int n = stars_pose(&in, p);
                got = 0;
                for (int i = 0; i < n; i++)
                    got += p[i].flash != 0;
            }
        }
        host_fails += expect_val(what, got, b);
    } else if (!strcmp(what, "neb_glow_px") || !strcmp(what, "neb_work_px")) {
        /* expect neb_glow_px N PCT: the pixels the Nebula picture's glow blended in the last frame, N within PCT percent;
         * expect neb_work_px <N: the glow's and the plane ring's and orbits' pixels together (pages.c neb_glow, draw_neb) */
        if (!strcmp(what, "neb_work_px"))
            host_fails += expect_val(what, (int)(neb_px_glow + neb_px_orbit), a);
        else {
            int lim = atoi(a), pct = atoi(b), got = (int)neb_px_glow, d = got > lim ? got - lim : lim - got;
            if (d * 100 > lim * pct) {
                printf("FAIL expect %s %d +-%d%%, got %d\n", what, lim, pct, got);
                host_fails++;
            } else
                printf("  ok %s == %d (%d +-%d%%)\n", what, got, lim, pct);
        }
    } else if (!strcmp(what, "neb_segs")) {         /* expect neb_segs N: the orbit segments the Nebula picture's last frame drew */
        host_fails += expect_val(what, neb_segs, a);
    } else if (!strcmp(what, "neb_flash") || !strcmp(what, "neb_dark")) {
        /* expect neb_flash T N: the dots the Nebula picture of track T flashes now (pages.c neb_read, nebula.c neb_view);
         * expect neb_dark T N: its particles that crossed within the flash's 32 ticks but show no flash (the crossing made no
         * note: the voice cap, NEB_POLY). -1 not NEBULA, -2 torn */
        int t = atoi(a) - 1, got = -1;
        if (t >= 0 && t < NTRK && pl_type(t) == PL_NEBULA) {
            neb_in_t in;
            neb_px_t p[NEB_MAX];
            got = -2;
            if (neb_read(t, &in)) {
                int n = neb_view(&in.cfg, in.snap, ST_CX, ST_CY, ST_R, p), dark = what[4] == 'd';
                got = 0;
                for (int i = 0; i < n; i++)
                    got += dark ? p[i].flash == 0 && neb_age(in.snap + 4, (unsigned)i) < 8u : p[i].flash != 0;
            }
        }
        host_fails += expect_val(what, got, b);
    } else if (!strcmp(what, "gsel")) {             /* expect gsel N: the Euclid generator the knobs edit (0-based) */
        host_fails += expect_val(what, ui.gsel, a);
    } else if (!strcmp(what, "pkview")) {           /* expect pkview T.K FIELD V: kit track T's key K (both from 1), its
                                                     * pack voice as the picture sees it (engine_pk_view): FIELD phase,
                                                     * events (onsets so far), level, flags (PKV_*: 8 = no voice) */
        pk_view_t o;
        const char *k = strchr(a, '.');
        int got = -1;
        engine_pk_view(atoi(a) - 1, k ? atoi(k + 1) - 1 : -1, &o);
        if (!strcmp(b, "phase"))
            got = o.phase;
        else if (!strcmp(b, "events"))
            got = o.events;
        else if (!strcmp(b, "level"))
            got = o.level;
        else if (!strcmp(b, "flags"))
            got = o.flags;
        host_fails += expect_val(what, got, c);
#if MOD_SONG && SONG_LIVE
    } else if (!strcmp(what, "machwork") || !strcmp(what, "machworkmax") || !strcmp(what, "machstep") ||
               !strcmp(what, "machtag")) {   /* (machtag V: the voice the fugue's picture tagged THEME or ANSWER in its
                                              * last frame, 0-based; -1 none: fugue Task 14) */
        /* expect machwork <N: the pixels the song machine's picture (machpages.c pic_groove, pic_bass, pic_chords) or HOME
         * page 1 (machpages.c draw_mode, the song machine live) blended in its last frame (cv_blend's: the Nebula and Fiber probes' unit); machworkmax <N: the most in any frame since machmark;
         * machstep V: the step its last frame lit (0-based: the Groove's and the Bass's playhead, the Chords' keys; -1 none) */
        int got = what[4] == 's' ? (int)mp_dbg.step : what[4] == 't' ? (int)mp_dbg.tag - 1 : what[8] ? (int)mp_dbg.max
                                                                                                         : (int)mp_dbg.work;
        host_fails += expect_val(what, got, a);
#endif
#if (MOD_FIBER || MOD_PHOTO) && defined(PLAT_HOST) && !defined(PLAT_WEB)
    } else if (!strncmp(what, "pack", 4) && what[4] && strchr("wfpehac", what[4])) {
        /* expect packwork <N: the pixels the Fiber Art picture (packpic.c pic_pack) blended in its last frame (cv_blend's: the
         * Nebula probe's unit); packfill <N: the pixels its boxes filled; packpose V: its pose, 0..256 (sewing: the needle's
         * depth, 256 down; scissors: the blades' opening; punch: the mallet's lift, 256 up; knitting: the needles' closing;
         * PhotoSynthesis' (ps P8): the shutter's opening, the flash's charge, the lever's throw, the rewind's crank angle in
         * 1/1024 turns, unwrapped); packev V: the onsets it drew (unwrapped past the voice's 255); packflash V: its strike's
         * flash, 0..256; packhits V: the hits it counted (a new voice +1, reset on a (trk, key) change: the advance's frame
         * counter; PhotoSynthesis live only, else 0); package V: its clock, the ms since the onsets last rose (1023: long ago);
         * packclear V: 1 when the advance's lever and its knob are clear of its counter's digits (their ink box), else 0 */
        int got = !strcmp(what, "packwork") ? (int)pp_dbg.work : !strcmp(what, "packfill") ? (int)pp_dbg.fill
                : !strcmp(what, "packpose") ? pp_dbg.pose : !strcmp(what, "packev") ? pp_dbg.ev
                : !strcmp(what, "packhits") ? pp_dbg.hits : !strcmp(what, "package") ? pp_dbg.age
                : !strcmp(what, "packclear") ? pp_dbg.clear : pp_dbg.flash;
        host_fails += expect_val(what, got, a);
#endif
    } else if (!strcmp(what, "fbhash")) {           /* expect fbhash HEX: FNV-1a 32 over the screen's pixels from the main band down
                                                     * (the header's clock and load left out); printed either way */
        uint32_t hsh = 2166136261u;
        for (int32_t y = MAIN_Y; y < 240; y++)
            for (int32_t x = 0; x < 240; x++)
                hsh = (hsh ^ fb[y * 240 + x]) * 16777619u;
        if (hsh != (uint32_t)strtoul(a, 0, 16)) {
            printf("FAIL expect fbhash == %s, got %08x\n", a, (unsigned)hsh);
            host_fails++;
        } else
            printf("  ok fbhash == %08x\n", (unsigned)hsh);
    } else if (!strcmp(what, "fbdiff")) {           /* expect fbdiff 1: the screen's pixels from the main band down differ from
                                                     * fbmark's (a theme, large type: what sigdiff's content hash leaves out) */
        host_fails += expect_val(what, fb_main_hash() != fb_mark, a);
    } else if (!strcmp(what, "sigdiff")) {          /* expect sigdiff 1: the main band's frame hash differs from sigmark's */
        host_fails += expect_val(what, ui.sig[1] != sig_mark, a);
    } else if (!strcmp(what, "unit")) {             /* expect unit T V: whether kit track T owns a drumline unit */
        host_fails += expect_val(what, engine_drum_unit(atoi(a) - 1), b);
    } else if (!strcmp(what, "brainnote")) {        /* expect brainnote T IN OUT: track T's note IN through the conductor now */
        host_fails += expect_val(what, seq_brain_note(&seq, atoi(a) - 1, atoi(b)), c);
    } else if (!strcmp(what, "listval")) {          /* expect listval NAME VALUE: the SEL list's row NAME shows VALUE (_ for a space) */
        char want[32];
        int same = -1;
        snprintf(want, sizeof want, "%s", b);
        for (char *q = want; *q; q++)
            if (*q == '_')
                *q = ' ';
        list_build();
        for (int r = 0; r < lst.n && same < 0; r++)
            if (ieq(lst.row[r].name, a)) {
                same = !strcmp(lst.row[r].val, want);
                printf("%s listval %s: '%s'\n", same ? "  ok" : "FAIL expect", a, lst.row[r].val);
            }
        if (same < 0)
            printf("FAIL expect listval %s: no such row\n", a);
        host_fails += same != 1;
    } else if (!strcmp(what, "listhas")) {          /* expect listhas NAME 0|1: the SEL list holds a row of this name now (_ for a space) */
        int has = 0;
        list_build();
        for (int r = 0; r < lst.n; r++)
            has |= ieq(lst.row[r].name, a);
        host_fails += expect_val(what, has, b);
    } else if (!strcmp(what, "brainsaw")) {         /* expect brainsaw MASK 0|1: brainwatch saw a conductor's chord holding
                                                     * every pitch class of MASK (bit p: pitch class p; fugue Task 9a) */
        unsigned want = (unsigned)strtoul(a, 0, 0) & 0xFFFu;
        int saw = 0;
        for (unsigned c = 1; c < 4096u && !saw; c++)
            saw = (host_bw_seen[c >> 3] >> (c & 7u) & 1u) && (c & want) == want;
        host_fails += expect_val(what, saw, b);
    } else if (!strncmp(what, "par", 3) && !strchr(what, '.')) {
        printf("FAIL unknown expect %s\n", what);
        host_fails++;
    } else
        return 0;
    return 1;
}

/* ---- the song commands (tools/demos): what a player writes on the device, in fewer words. Names where the
 * screen has them, so a script reads as the pages do and survives a parameter's index moving:
 *   knob T PARAM VALUE           a knob turned to VALUE as the UI turns it (set_tp: an engine, LFO type or drum
 *                                model starts from its own defaults; FX tracks re-applied). PARAM: a TP_* name
 *                                (below) or its number; VALUE: a number, a name of the value's list (spaces as _),
 *                                a sample's name, or uN = user sample N; a kit's send1 / send2: every key's (the
 *                                kit has no track sends: each key its own, dK.send1)
 *   preset T NAME [ENGINE]       a factory preset by name (exact, else the first holding the word; else, with
 *                                ENGINE, that engine's first, with a warning)
 *   pat T PAT LEN [SCALE [NLEN [GROOVE [SHAPE]]]]   a pattern's length, scale (sixteenths a step: h 1 2 3 4 5 6
 *                                8 16), note length %, groove amount, lock shape
 *   hits T PAT SOUND STRING      a drum sound on the steps: one character a step from step 1 (| and spaces skip):
 *                                . or - none, x 100, X 127, o 80, g 45, 1..9 = 14..126; a step's other sounds stay
 *                                (a drum step has one velocity: the loudest written)
 *   notes T PAT S LEN VEL N1 [N2 [N3 [N4]]]   notes on step S, LEN steps long (decimals: 0.25 steps; 0 = the
 *                                pattern's note length); N a number or a name (C4 = 60, F#3, Bb2)
 *   trick T PAT S NAME VAL[:MODE] [SOUND]  a trick (pulse hold multiply velocity rampup rampdown random porta bend
 *                                tonality jump skiplock skiptrick skip flam) at its value 1..9 (10 random), the black
 *                                keys'; skips' MODE 0 last pass, 1 not the last, 2 only the first. A third replaces the
 *                                second. SOUND (a kit, 1..11): that sound's own, on the step (as a held step's ARP)
 *   chance T PAT S PCT|A:B [SOUND]   the step's condition; SOUND (a kit, 1..11): that sound's own
 *   nudge T PAT S TICKS          -12..12 (24 a step)
 *   lock T PAT S PARAM VALUE     a parameter lock on the step (PARAM / VALUE as knob)
 *   scenedef N P1 .. P10         scene N's pattern for tracks 1-8, COND, THROW (1-based; 0 = pattern 1); used
 *   scenemute N MASK             scene N's mutes: a character a track 1-8, COND, THROW: x muted, . not
 *   song S:R [S:R ...]           the song: scene S (1-based) for R bars (16 sixteenths each)
 *   songloop 0|1
 *   mst NAME VALUE               a master knob (lo mid hi color camount ctone cmix perc mel comp pump) or the
 *                                out page's list (pumpby kick|t1..t8|metro, release, accent on|off, level)
 *   groove NAME                  the project's groove type (swing lilt weave ...)
 *   play T NOTE on|off [VEL]     a key on track T (through its player and the conductor), at any octave
 *   throw NAME on|off perc|mel [T]   a throw (mute stutter repeat echo build floor jumble warble pan octave chop
 *                                ring) held or let go, on the percussive or melodic group, or on track T only
 *   bars N                       run N bars at the tempo (in sixteenths: 0.25 a beat), counted from the start on the
 *                                sequencer's own sixteenths while it plays (the waits never drift)
 *   stats [reset]                the peaks since the last reset: synth and drum voices, guard trips, and the load
 *                                the FM-1 would show (a model: below) */
static const char *const TPN[TP_DRUM0] = {
    "engine", "e1", "e2", "e3", "e4", "vmode", "porta", "bend", "volume", "a", "d", "s", "r", "fa", "fd", "fs", "fr",
    "cut", "res", "fenv", "ktrk", "ftype", "send1", "send2", "ltype", "lspeed", "lamt", "ldest", "lx", "lx2",
    "ctype", "camt", "ctone", "cmix", "x1", "x2", "x3", "x4", "oct", "player", "p1", "p2", "p3", "p4", "ap1", "ap2",
    "ap3", "ap4", "level", "pan", "brain", "chan"};
_Static_assert(TP_X1 == 34 && TP_OCT == 38 && TP_PLAYER == 39 && TP_CHAN == TP_DRUM0 - 1,
               "TPN: a name for every TP_* in its place");
static const char *const DPN[DP_N] = {"model", "k1", "k2", "k3", "k4", "random", "pan", "volume", "mode", "attack",
                                      "hold", "decay", "lag", "cut", "res", "fenv", "drive", "ftype", "send1",
                                      "send2"};
static int ieq(const char *a, const char *b)       /* names alike: case and '_' for ' ' */
{
    for (; *a && *b; a++, b++) {
        char x = *a == '_' ? ' ' : *a, y = *b == '_' ? ' ' : *b;
        if (x >= 'A' && x <= 'Z')
            x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z')
            y = (char)(y + 32);
        if (x != y)
            return 0;
    }
    return !*a && !*b;
}
static int isnum(const char *s) { return *s && strspn(s + (*s == '-'), "0123456789") == strlen(s + (*s == '-')); }
static void host_die(const char *what, const char *s)
{
    printf("demo: %s \"%s\" (line: %s)\n", what, s, plat_host_line);
    exit(2);
}
static int param_of(const char *s)                 /* a TP_* name, dK.NAME (drum key K 1..11), or a number */
{
    int k;
    if (isnum(s))
        return atoi(s);
    if (s[0] == 'd' && s[1] >= '1' && s[1] <= '9') {
        int key = atoi(s + 1);
        const char *dot = strchr(s, '.');
        if (dot && key >= 1 && key <= NDRUM)
            for (k = 0; k < DP_N + DPX_N; k++)       /* (k5..k8: the key's knobs 5..8, TP_DRUMX) */
                if (k < DP_N ? ieq(dot + 1, DPN[k]) : (dot[1] == 'k' && dot[2] == (char)('5' + k - DP_N) && !dot[3]))
                    return k < DP_N ? TP_DRUM(key - 1, k) : TP_DRUMX(key - 1, k - DP_N);
    }
    for (k = 0; k < TP_DRUM0; k++)
        if (ieq(s, TPN[k]))
            return k;
    if (ieq(s, "fine"))                             /* knit's osc 2 fine (TP_O2FINE, after the kit's) */
        return TP_O2FINE;
    if (ieq(s, "rup"))                              /* the random player's octaves up (TP_RUP; p4 its octaves down) */
        return TP_RUP;
    host_die("no parameter", s);
    return 0;
}
static int value_of(int t, int p, const char *s)   /* a number, a name of the value's list, uN */
{
    const tp_info_t *in = t < NTRK ? tp_info_par(p, proj.trk[t].par) : 0;
    if (in && in->kind == PK_NAMES && in->names)
        for (int k = in->lo; k <= in->hi; k++)
            if (in->names[k] && ieq(s, in->names[k]))
                return k;
    if (in && in->kind == PK_DMODEL)               /* a kit key's model by its name ('_' for a space: 909_crash) */
        for (int k = 0; k < 256; k++) {
            const char *nm = dm_row(k) >= 0 ? DM_NAME[dm_row(k)] : 0;
            int i = 0;
            while (nm && nm[i] && (s[i] == nm[i] || (s[i] == '_' && nm[i] == ' ')))
                i++;
            if (nm && !nm[i] && !s[i])
                return k;
        }
    if (s[0] == 'u' && isnum(s + 1))               /* uN: a former user slot's number (silent since Fiber Art Task 3b) */
        return smp_factory() + atoi(s + 1) - 1;
    if (in && in->kind == PK_SAMPLE)                /* a sample by its name: "ah", "break" */
        for (int k = 0; k < smp_slots(); k++)
            if (ieq(s, smp_name(k)))
                return k;
    if (t == AUX_FX1 || t == AUX_FX2)
        for (int k = 0; k < NFXPICK; k++)
            if (p == TP_ENGINE && ieq(s, fx_pick_name(k)))
                return k;
    if (!isnum(s))
        host_die("no value", s);
    return atoi(s);
}
static int note_of(const char *s)                  /* 60, C4, F#3, Bb2 */
{
    static const int8_t L[7] = {9, 11, 0, 2, 4, 5, 7};   /* a .. g */
    int n, i = 1;
    char c = s[0];
    if (isnum(s))
        return atoi(s);
    if (c >= 'a' && c <= 'g')
        c = (char)(c - 32);
    if (c < 'A' || c > 'G')
        host_die("no note", s);
    n = L[c - 'A'];
    if (s[1] == '#')
        n++, i++;
    else if (s[1] == 'b')
        n--, i++;
    return n + 12 * (atoi(s + i) + 1);
}
static int words(char *buf, char **w, int max)     /* the script's line in words (w[0] the command) */
{
    int n = 0;
    char *p;
    snprintf(buf, 512, "%s", plat_host_line);
    for (p = strtok(buf, " \t\r\n"); p && n < max; p = strtok(0, " \t\r\n")) {
        if (p[0] == '#')
            break;
        w[n++] = p;
    }
    return n;
}
static tpat_t *pat_or_die(const char *t, const char *p)
{
    tpat_t *tp = pat_of(atoi(t), atoi(p));
    if (!tp || atoi(p) < 1)
        host_die("no track / pattern", plat_host_line);
    return tp;
}
static step_t *step_or_die(tpat_t *tp, const char *s)
{
    int k = atoi(s) - 1;
    if (k < 0 || k >= NSTEP)
        host_die("no step", s);
    return &tp->st[k];
}

/* the peaks, every simulated millisecond: the voices, and the load the FM-1's Status page would show, by a model
 * of its stages (tools/perf_read.py: what each took on the FM-1, 2026-10-18; tests/scenarios/loadmodel.xy checks the
 * fit to tools/measure_load.sh, tools/demos/device_load.py the songs'). A block is a serial part on the first core
 * (the sequencer, a stretch's set-up, the mix, the master: idle LOAD_IDLE, a little more playing; the lofi,
 * which runs in time there) and a parallel part: the second core renders the effects a block behind
 * (the delay, the reverbs, the chorus: each its cost awake, a little asleep: fx_awake) and voices [0, k) (engine.c
 * split_at), the first the rest and the drum tracks, and waits for the second. The voices cost by split_at's units
 * (synth_voice_cost: an ordinary voice 4, LOAD_UNIT % of a block a unit; a drum voice 2, a drum track sounding 1).
 * A block where notes start or drums hit costs more on the first core (their set-up, in the sequencer's stage:
 * LOAD_HIT a hit, LOAD_NOTE a note). With one core both halves are on the first. */
static uint32_t st_ms, st_syn, st_drum, st_guard0, st_hi_ms;
static float st_load, st_load_sum;
#define LOAD_IDLE 9.5f
#define LOAD_PLAY 1.5f
#define LOAD_UNIT 1.5f                                      /* a cost unit, % of a block: an ordinary voice is 4 (the
                                                             * FM-1, tools/preset_prof.py 2026-10-19: 1.36 x the 1.1 of
                                                             * 2026-10-18's engines) */
#define LOAD_SYNCFX 3.0f                                   /* the lofi, in time on the first core (the phaser: cut) */
#define LOAD_DRUM_VOICE 2
#define LOAD_DRUM_TRACK 1
#define LOAD_HIT 4.5f
#define LOAD_NOTE 1.5f
#define LOAD_HIT_MS 6                                      /* a block, 5.8 ms */
static float fx_cost(int k)                                /* an effect a block behind, on the second core (%) */
{
    int pick = fx_type[k], type = fx_pick_type(pick);
    if (!fx_lags(FXS(k)))
        return 0.0f;
    if (!fx_awake(FXS(k)))
        return 0.7f;
    return type == FXT_DELAY ? 3.9f : type == FXT_CHORUS ? 3.0f : pick == FXT_REVERB ? 10.4f : 7.5f;
}
static float load_model(int *nsyn, int *ndrum)
{
    static uint32_t hits0, notes0;
    static float hit_ring[LOAD_HIT_MS], hit_pct;   /* each millisecond's hits and notes, the last LOAD_HIT_MS: a hit
                                                     * costs its share for LOAD_HIT_MS ms, then leaves the sum */
    static int hit_at;
    int k, v0 = 0, v1 = 0, n = 0, t;
    float serial = LOAD_IDLE + (seq.playing ? LOAD_PLAY : 0.0f), c0, c1, fx_left;
    *ndrum = 0;
    for (int i = 0; i < NVOICE; i++)
        n += synth_sounding(SY, i, i + 1);
    for (t = 0; t < NTRK; t++) {
        int nv = eng_drum[t] && dl_slot[t] != 0xFFu ? drumline_voices(DL(t)) : 0;
        if (nv) {
            v0 += LOAD_DRUM_TRACK + LOAD_DRUM_VOICE * nv;
            *ndrum += nv;
        }
    }
    {   /* hits and notes since the last millisecond */
        float now = LOAD_HIT * (float)(host_drum_hits - hits0) + LOAD_NOTE * (float)(host_note_ons - notes0);
        hit_pct += now - hit_ring[hit_at];
        hit_ring[hit_at] = now;
        hit_at = (hit_at + 1) % LOAD_HIT_MS;
        if (hit_pct < 0.0f)
            hit_pct = 0.0f;
        hits0 = host_drum_hits;
        notes0 = host_note_ons;
    }
    {   /* the effects' job runs on the second core from the block's start, beside the sequencer: what is left of it
         * when the voices start shares the second core with them (engine.c render_sub) */
        float seq_part = (seq.playing ? LOAD_PLAY : 0.0f) + hit_pct;
        fx_left = fx_cost(0) + fx_cost(1) - seq_part;
        if (fx_left < 0.0f)
            fx_left = 0.0f;
    }
    k = (int)split_at((int)(fx_left / LOAD_UNIT + 0.5f), NVOICE);
    for (int i = 0; i < NVOICE; i++)
        if (synth_sounding(SY, i, i + 1))
            *(i < k ? &v1 : &v0) += synth_voice_cost(SY, i);
    serial += hit_pct;
    *nsyn = n;
    for (t = 0; t < 2; t++)
        if (!fx_lags(FXS(t)) && fx_awake(FXS(t)))
            serial += LOAD_SYNCFX;
    c0 = LOAD_UNIT * (float)v0;
    c1 = LOAD_UNIT * (float)v1 + fx_left;
    return serial + (engine_core2_state() == 1 ? (c0 > c1 ? c0 : c1) : c0 + c1);
}
/* the model's load over MS milliseconds of the device, its mean and peak (the "meter" command; expect model_avg,
 * model_peak) */
static void meter_run(uint32_t ms)
{
    double sum = 0.0;
    meter_peak = 0.0f;
    for (uint32_t i = 0; i < ms; i++) {
        float l;
        run_ms(1);
        l = host_load;
        sum += l;
        if (l > meter_peak)
            meter_peak = l;
    }
    meter_avg = ms ? (float)(sum / ms) : 0.0f;
    printf("meter: %u ms, model load mean %.1f %%, peak %.1f %%, voices %d\n", ms, meter_avg, meter_peak, eng_voices);
}
void app_host_ms(void)
{
    int ns, nd;
    float l = host_load = load_model(&ns, &nd);      /* (every millisecond: the model keeps its hits' time) */
    if (!seq.playing)
        return;
    st_ms++;
    st_load_sum += l;
    if (l > st_load)
        st_load = l;
    if (l > 85.0f)
        st_hi_ms++;
    if ((uint32_t)ns > st_syn)
        st_syn = (uint32_t)ns;
    if ((uint32_t)nd > st_drum)
        st_drum = (uint32_t)nd;
}
static void stats_print(void)
{
    printf("stats: %.1f s playing, peak synth voices %u (of %d), peak drum voices %u, guard trips %u; "
           "model load peak %.0f %%, mean %.0f %%, over 85 %% for %u ms\n", st_ms / 1000.0, st_syn, NVOICE, st_drum,
           (unsigned)(eng_guard_count - st_guard0), st_load, st_ms ? st_load_sum / (float)st_ms : 0.0f, st_hi_ms);
    printf("look-ahead: at most %u calls a block, %u found the queue full\n", (unsigned)engine_lookahead_most(),
           (unsigned)engine_lookahead_lost());
}

/* a master value as a script writes it: a number, or for pumpby kick / t1..t8 / metro, for accent on / off */
static int mst_value(int k, const char *v)
{
    if (k == MS_PUMP_BY) {
        if (ieq(v, "kick"))
            return PB_KICK;
        if (ieq(v, "metro") || ieq(v, "metronome"))
            return PB_METRO;
        if ((v[0] == 't' || v[0] == 'T') && v[1] >= '1' && v[1] <= '8' && !v[2])
            return PB_T1 + v[1] - '1';
    }
    if (k == MS_PUMP_ACC && (ieq(v, "on") || ieq(v, "off")))
        return ieq(v, "on");
    if (!(v[0] >= '0' && v[0] <= '9'))
        host_die("not a master value", v);
    return clampi(atoi(v), 0, master_max(k));
}
static void host_env(void)                          /* LOOM_SOLO, LOOM_MST (once) */
{
    static int done;
    const char *e;
    if (done)
        return;
    done = 1;
    if ((e = getenv("LOOM_SOLO")) && *e) {
        char b[128], *p;
        uint16_t m = 0;
        snprintf(b, sizeof b, "%s", e);
        for (p = strtok(b, ", "); p; p = strtok(0, ", "))
            m |= (uint16_t)(!strcmp(p, "fx1") ? 1u << 8 : !strcmp(p, "fx2") ? 1u << 9
                            : atoi(p) >= 1 && atoi(p) <= 8 ? 1u << (atoi(p) - 1) : 0u);
        synth_host_solo = m;
    }
    if ((e = getenv("LOOM_LOOKAHEAD")) && *e)       /* the sequencer a block ahead (engine.c), or live as before */
        engine_lookahead(atoi(e) != 0);
    if ((e = getenv("LOOM_LOAD")) && *e)            /* the guard's input fixed (a script's "load N" still wins) */
        load_force = atoi(e);
#if SIG_BUILT
    if ((e = getenv("LOOM_SIG")) && *e)             /* 0: no SIGNATURE at a song's first entry (ui.c sig_host_off: the
                                                     * project as before SIG1; the song scenarios' runs, sig SIG1 I2) */
        sig_host_off = atoi(e) == 0;
#endif
#ifdef GFX_AUDIT
    if ((e = getenv("LOOM_MARGIN")) && *e)          /* the layout audit's margin check: labels N px apart (gfx_loom.c) */
        ga_margin = atoi(e);
#endif
    if ((e = getenv("LOOM_MST")) && *e)
        fx_host_stage = !strcmp(e, "raw") ? 0 : !strcmp(e, "eq") ? 1 : !strcmp(e, "comp") ? 3 : 9;
}
static void mst_override(void)                      /* LOOM_MSTSET: knobs held where it says */
{
    const char *e = getenv("LOOM_MSTSET");
    char b[256], *p;
    if (!e || !*e)
        return;
    snprintf(b, sizeof b, "%s", e);
    for (p = strtok(b, ","); p; p = strtok(0, ",")) {
        char *eq = strchr(p, '=');
        int k;
        if (!eq)
            continue;
        *eq = 0;
        for (k = 0; k < NMS && !ieq(p, MN[k]); k++)
            ;
        if (k < NMS) {
            proj.master[k] = (uint8_t)mst_value(k, eq + 1);
            engine_master(k, proj.master[k]);
        }
    }
}

static int song_cmd(const char *cmd)
{
    char buf[512], *w[80];
    int n = words(buf, w, 80), t, k;
    host_env();
    if (!strcmp(cmd, "knob")) {                     /* knob T PARAM VALUE */
        if (n < 4)
            host_die("knob T PARAM VALUE", "");
        t = atoi(w[1]) - 1;
        if (t < 0 || t >= NALLTRK)
            host_die("no track", w[1]);
        k = param_of(w[2]);
        if (t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE && (k == TP_SEND1 || k == TP_SEND2)) {
            int v = value_of(t, k, w[3]);         /* a kit's send1 / send2: every key's (it has no track sends) */
            for (int d = 0; d < DL_NSOUND; d++)
                set_tp(t, TP_DRUM(d, k == TP_SEND1 ? DP_SEND1 : DP_SEND2), v);
        } else
            set_tp(t, k, value_of(t, k, w[3]));
        run_ms(1);
    } else if (!strcmp(cmd, "listdump")) {          /* listdump: the page's SEL list, a row a line (the menu inventory) */
        static const char *const KIND[] = {"knob", "more", "action", "pick", "note", "head"};
        list_build();
        for (uint32_t i = 0; i < lst.n; i++) {
            int k = lst.row[i].kind, set = k == LK_PICK && pick_sets(lst.row[i].id);
            printf("LIST\t%s\t%s\t%s\t%s\n", page_name_of(ui.page, sel_trk()), KIND[k % 6],
                   k == LK_PICK ? (set ? "setting" : "choice") : "", lst.row[i].name);
        }
#ifdef GFX_AUDIT
    } else if (!strcmp(cmd, "drawnclear")) {        /* drawnclear: forget the labels shown so far (for "drawn") and draw
                                                     * every band again: "drawn" after a wait checks what is on the screen */
        ga_logn = 0, ga_log[0] = 0;
        ui_redraw();
        run_ms(40);
    } else if (!strcmp(cmd, "drawn") || !strcmp(cmd, "notdrawn")) {   /* drawn TEXT: a label holding TEXT ('_' for a
                                                     * space) was shown, inked inside the screen, since "drawnclear";
                                                     * else a failure. notdrawn TEXT: none was. drawn A|B: the label A
                                                     * (all of it), the next label drawn starting with B (a knob's name
                                                     * and its value; a page 2 row's player, then its speed or sound);
                                                     * A|B|: B all of that label (no "50%" for "5%") */
        static char lg[sizeof ga_log + 2];
        char want[66];
        const char *hay = ga_log, *nd = n > 1 ? w[1] : "";
        size_t i, k = 0;
        if (strchr(nd, '|')) {                       /* (a label's start: after a newline, the log's own start one) */
            lg[0] = '\n';
            memcpy(lg + 1, ga_log, ga_logn + 1u);
            hay = lg;
            want[k++] = '\n';
        }
        for (i = 0; k + 1 < sizeof want && nd[i]; i++)
            want[k++] = nd[i] == '_' ? ' ' : nd[i] == '|' ? '\n' : nd[i];
        want[k] = 0;
        if (n < 2 || !strstr(hay, want) == !strcmp(cmd, "drawn")) {   /* (notdrawn TEXT: the other way round) */
            printf("FAIL %s \"%s\": %s\n", cmd, hay == lg ? nd : want, !strcmp(cmd, "drawn") ? "not shown" : "shown");
            host_fails++;
        } else
            printf("  ok %s \"%s\"\n", cmd, hay == lg ? nd : want);
#endif
    } else if (!strcmp(cmd, "nebprobe")) {          /* nebprobe: print the pixels the Nebula picture's last frame blended (glow / plane+orbits / all) */
        printf("  nebprobe glow=%u orbits=%u segs=%d\n", (unsigned)neb_px_glow, (unsigned)neb_px_orbit, neb_segs);
#if (MOD_FIBER || MOD_PHOTO) && defined(PLAT_HOST) && !defined(PLAT_WEB)
    } else if (!strcmp(cmd, "pkwait")) {            /* pkwait EV PHMIN PHMAX LVLMIN [MS]: run until the Fiber Art picture (packpic.c pic_pack)
                                                     * has drawn a frame with at least EV onsets, a phase in PHMIN..PHMAX (0..255) and a
                                                     * level of at least LVLMIN (0..255), at most MS (default 4000) */
        uint32_t seen = pp_dbg.n, ms = n > 5 ? (uint32_t)atoi(w[5]) : 4000u, i;
        int ok = 0;
        if (n < 5)
            host_die("pkwait EV PHMIN PHMAX LVLMIN [MS]", "");
        for (i = 0; i < ms && !ok; i++) {
            run_ms(1);
            if (pp_dbg.n != seen) {
                seen = pp_dbg.n;
                ok = pp_dbg.ev >= atoi(w[1]) && pp_dbg.ph >= atoi(w[2]) && pp_dbg.ph <= atoi(w[3]) && pp_dbg.lvl >= atoi(w[4]);
            }
        }
        if (ok)
            printf("  ok pkwait: ev %d phase %d level %d flags %d after %u ms\n", pp_dbg.ev, pp_dbg.ph, pp_dbg.lvl, pp_dbg.fl,
                   (unsigned)i);
        else {
            printf("FAIL pkwait %s %s %s %s: not reached in %u ms (last ev %d phase %d level %d flags %d)\n", w[1], w[2], w[3], w[4],
                   (unsigned)ms, pp_dbg.ev, pp_dbg.ph, pp_dbg.lvl, pp_dbg.fl);
            host_fails++;
        }
#endif
    } else if (!strcmp(cmd, "machwait")) {          /* machwait EV S [MS]: run until the shown track's song machine player (a HOME
                                                     * page: track 1's) is at step S (0-based) of a bar after the first (EV bar;
                                                     * the Groove not on a fill bar) or of the Groove's fill bar (EV fill), at
                                                     * most MS (default 60000), then until the next frame of the picture
                                                     * (machpages.c pic_*, Task 17; at most 40 ms) */
#if MOD_SONG && SONG_LIVE
        uint32_t ms = n > 3 ? (uint32_t)atoi(w[3]) : 60000u, i = 0, f, e;
        int fill = n > 2 && !strcmp(w[1], "fill"), st = n > 2 ? atoi(w[2]) : -1, ok = 0;
        if (n < 3 || (!fill && strcmp(w[1], "bar")))
            host_die("machwait bar|fill S [MS]", "");
        for (; i < ms && !ok; i++) {
            sg_view_t v;
            int tt = pl_type(sel_trk()) == PL_GROOVE || pl_type(sel_trk()) == PL_BASS || pl_type(sel_trk()) == PL_CHORDS
#if MOD_FUGUE
                     || pl_type(sel_trk()) == PL_FUGUE   /* (fugue Task 14: the fugue's picture) */
#endif
                     ? sel_trk() : 0;
            if (seq_sg_view(&seq, tt, &v) && v.step == st)
                ok = fill ? v.pl == PL_GROOVE && v.bar_kind == SB_FILL
                          : seq.sc_bar >= 1 && !(v.pl == PL_GROOVE && v.bar_kind == SB_FILL);
            if (!ok)
                run_ms(1);
        }
        for (f = mp_dbg.n, e = i + 40u; ok && mp_dbg.n == f && i < e; i++)
            run_ms(1);
        if (ok)
            printf("  ok machwait %s %s after %u ms\n", w[1], w[2], (unsigned)i);
        else {
            printf("FAIL machwait %s %s: not reached in %u ms\n", w[1], w[2], (unsigned)ms);
            host_fails++;
        }
    } else if (!strcmp(cmd, "machmark")) {          /* machmark: machworkmax from now on (expect machworkmax <N) */
        mp_dbg.max = 0;
    } else if (!strcmp(cmd, "sgtorn")) {            /* sgtorn 1|0: every copy of the players' view torn (seq_sg_view: none,
                                                     * SGV_TORN; the pictures and page 1 keep their last frame), or not */
#ifdef SGV_HOST_TORN                                 /* (seq.h: seq_sg_torn's own guard) */
        seq_sg_torn = n > 1 && atoi(w[1]);
#else
        host_die("sgtorn: the host simulator's (not the web build's)", "");
#endif
#else
        host_die("machwait: the song machine live only (LOOM_SONG_LIVE=1)", "");
#endif
    } else if (!strcmp(cmd, "themestep")) {         /* themestep D: the theme D on (Setup's THEME: tape deck, blueprint, b/w) */
        theme_step(n > 1 ? atoi(w[1]) : 1);
        run_ms(40);
    } else if (!strcmp(cmd, "fbmark")) {            /* fbmark: remember the screen's pixels' hash (expect fbdiff 1) */
        fb_mark = fb_main_hash();
    } else if (!strcmp(cmd, "sigmark")) {           /* sigmark: remember the main band's frame hash (expect sigdiff 1: it has changed since) */
        sig_mark = ui.sig[1];
    } else if (!strcmp(cmd, "large")) {             /* large 0|1: large type (Setup > SEL > LARGE TYPE) off or on */
        large_type_set(n > 1 && atoi(w[1]) != 0);
        run_ms(40);
    } else if (!strcmp(cmd, "usersave")) {          /* usersave T SLOT: track T's sound as user preset SLOT (1..16) */
        t = atoi(w[1]) - 1;
        k = n > 2 ? atoi(w[2]) - 1 : -1;
        if (t < 0 || t >= NTRK || k < 0 || k >= NUSER_PRESETS)
            host_die("usersave T SLOT", "");
        proj.trk_sel = (uint8_t)t;
        save_user_preset(k);
        run_ms(1);
    } else if (!strcmp(cmd, "preset") && n > 2 && (w[2][0] == 'U' || w[2][0] == 'u') && isnum(w[2] + 1)) {
        t = atoi(w[1]) - 1;                         /* preset T Uk: user preset k (1..16) */
        k = atoi(w[2] + 1) - 1;
        if (t < 0 || t >= NTRK || k < 0 || k >= NUSER_PRESETS || !preset_apply(t, NPRESETS + k))
            host_die("no user preset", w[2]);
        run_ms(1);
    } else if (!strcmp(cmd, "preset")) {            /* preset T NAME [ENGINE] (NAME: _ for spaces) */
        int pick = -1;
        t = atoi(w[1]) - 1;
        if (n < 3 || t < 0 || t >= NTRK)
            host_die("preset T NAME", "");
        for (k = 0; k < NPRESETS && pick < 0; k++)
            if (ieq(w[2], PRESETS[k].name))
                pick = k;
        for (k = 0; k < NPRESETS && pick < 0; k++) {
            char nm[32];
            snprintf(nm, sizeof nm, "%s", w[2]);
            for (char *q = nm; *q; q++)
                if (*q == '_')
                    *q = ' ';
            if (strstr(PRESETS[k].name, nm))
                pick = k;
        }
        if (pick < 0 && n > 3) {
            for (k = 0; k < NENGINE; k++)
                if (ieq(w[3], EG_NAME[k]))
                    pick = preset_first(k);
            if (pick >= 0)
                printf("demo: no preset \"%s\": %s's first, \"%s\"\n", w[2], w[3], PRESETS[pick].name);
        }
        if (pick < 0)
            host_die("no preset", w[2]);
        load_preset(t, &PRESETS[pick]);
        run_ms(1);
    } else if (!strcmp(cmd, "pat")) {               /* pat T PAT LEN [SCALE [NLEN [GROOVE [SHAPE]]]] */
        static const char *const SC[NTS] = {"h", "1", "2", "3", "4", "5", "6", "8", "16"};
        tpat_t *tp = pat_or_die(w[1], w[2]);
        if (n < 4)
            host_die("pat T PAT LEN ...", "");
        tp->len = (uint8_t)(atoi(w[3]) < 1 ? 1 : atoi(w[3]) > NSTEP ? NSTEP : atoi(w[3]));
        if (n > 4) {
            for (k = 0; k < NTS && strcmp(w[4], SC[k]); k++)
                ;
            if (k == NTS)
                host_die("no scale", w[4]);
            tp->scale = (uint8_t)k;
        }
        if (n > 5)
            tp->nlen = (uint8_t)atoi(w[5]);
        if (n > 6)
            tp->groove = (int8_t)atoi(w[6]);
        if (n > 7)
            tp->shape = (uint8_t)atoi(w[7]);
    } else if (!strcmp(cmd, "hits")) {              /* hits T PAT SOUND STRING... */
        tpat_t *tp = pat_or_die(w[1], w[2]);
        int snd = atoi(w[3]), s = 0;
        if (n < 5 || snd < 1 || snd > NDRUM)
            host_die("hits T PAT SOUND STRING", "");
        for (int i = 4; i < n; i++)
            for (const char *q = w[i]; *q; q++) {
                int vel = *q == 'x' ? 100 : *q == 'X' ? 127 : *q == 'o' ? 80 : *q == 'g' ? 45
                        : (*q >= '1' && *q <= '9') ? (*q - '0') * 14 : 0;
                step_t *st;
                if (*q == '|')
                    continue;
                if (s >= NSTEP)
                    host_die("more than 64 steps", w[i]);
                st = &tp->st[s++];
                if (!vel)
                    continue;
                kit_add(st, snd);
                if (vel > st->vel)
                    st->vel = (uint8_t)vel;
            }
    } else if (!strcmp(cmd, "notes")) {             /* notes T PAT S LEN VEL N1 [N2 [N3 [N4]]] */
        tpat_t *tp = pat_or_die(w[1], w[2]);
        step_t *st = step_or_die(tp, w[3]);
        uint8_t nn[SN];
        int m = 0;
        if (n < 7)
            host_die("notes T PAT S LEN VEL N1 ..", "");
        for (int i = 6; i < n && m < SN; i++)
            nn[m++] = (uint8_t)note_of(w[i]);
        step_set_notes(st, nn, m, atoi(w[5]));
        k = (int)(atof(w[4]) * 4.0 + 0.5);
        st->len = (uint8_t)(k > 0 ? step_len_code(k) : 0);
    } else if (!strcmp(cmd, "trick")) {             /* trick T PAT S NAME VAL[:MODE] */
        static const char *const TN[NSC] = {"none", "pulse", "hold", "multiply", "velocity", "rampup", "rampdown",
                                            "random", "porta", "bend", "tonality", "jump", "skiplock", "skiptrick",
                                            "skip", "flam"};
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        int v;
        if (n < 6)
            host_die("trick T PAT S NAME VAL", "");
        for (k = 1; k < NSC && !ieq(w[4], TN[k]); k++)
            ;
        if (k == NSC)
            host_die("no trick", w[4]);
        v = atoi(w[5]) - 1;
        if (v < 0 || v > (k == SC_JUMP ? JUMP_LAST : SC_RANDOM_VAL))
            host_die("a trick's value is 1..10 (a jump's 1..22)", w[5]);
        if (sc_is_skip(k))
            v = SK_VAL(v, strchr(w[5], ':') ? atoi(strchr(w[5], ':') + 1) : 0);
        if (n > 6) {                                /* a kit sound's own */
            int t = atoi(w[1]) - 1, pt = atoi(w[2]) - 1, sn = atoi(w[3]) - 1, snd = atoi(w[6]) - 1;
            hit_t h;
            if (!host_kit(t) || snd < 0 || snd >= NDRUM || !kit_has(st, snd + 1))
                host_die("trick .. SOUND: a sound on a kit's step", w[6]);
            hit_get(t, pt, sn, snd, &h);
            if (!h.comp || h.comp == k)
                h.comp = (uint8_t)k, h.cval = (uint8_t)v;
            else
                h.comp2 = (uint8_t)k, h.cval2 = (uint8_t)v;
            if (hit_put(t, pt, sn, snd, &h) != HIT_OK)
                host_die("trick: no lane or room", w[6]);
        } else if (!st->comp || st->comp == k) {
            st->comp = (uint8_t)k;
            st->cval = (uint8_t)v;
        } else {
            st->comp2 = (uint8_t)k;
            st->cval2 = (uint8_t)v;
        }
    } else if (!strcmp(cmd, "chance")) {            /* chance T PAT S PCT|A:B */
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        if (n < 5)
            host_die("chance T PAT S PCT|A:B", "");
        if (strchr(w[4], ':')) {
            int A = atoi(w[4]), B = atoi(strchr(w[4], ':') + 1), a2, b2;
            for (k = 0; k < COND_NAB; k++) {
                cond_ab(k, &a2, &b2);
                if (a2 == A && b2 == B)
                    break;
            }
            if (k == COND_NAB)
                host_die("no cycle", w[4]);
            k += COND_AB;
        } else
            k = atoi(w[4]);
        if (n > 5) {                                /* a kit sound's own */
            int t = atoi(w[1]) - 1, pt = atoi(w[2]) - 1, sn = atoi(w[3]) - 1, snd = atoi(w[5]) - 1;
            hit_t h;
            if (!host_kit(t) || snd < 0 || snd >= NDRUM || !kit_has(st, snd + 1))
                host_die("chance .. SOUND: a sound on a kit's step", w[5]);
            hit_get(t, pt, sn, snd, &h);
            h.cond = (uint8_t)k;
            if (hit_put(t, pt, sn, snd, &h) != HIT_OK)
                host_die("chance: no lane or room", w[5]);
        } else
            st->cond = (uint8_t)k;
    } else if (!strcmp(cmd, "nudge")) {
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        st->nudge = (int8_t)atoi(w[4]);
    } else if (!strcmp(cmd, "lock")) {              /* lock T PAT S PARAM VALUE */
        int p, l, s = atoi(w[3]) - 1;
        if (n < 6 || s < 0 || s >= NSTEP)
            host_die("lock T PAT S PARAM VALUE", "");
        pat_or_die(w[1], w[2]);
        t = atoi(w[1]) - 1;
        p = param_of(w[4]);
        if (p < 0 || p >= NTP)
            host_die("no parameter", w[4]);
        l = lane_find(pats.lane, t, atoi(w[2]) - 1, p);
        if (l < 0)
            l = lane_alloc(pats.lane, t, atoi(w[2]) - 1, p);
        if (l < 0)
            host_die("the lanes are full", "");
        pats.lane[l].val[s] = (uint8_t)value_of(t, p, w[5]);
    } else if (!strcmp(cmd, "scenedef")) {          /* scenedef N P1 .. P10 */
        int sc = atoi(w[1]) - 1;
        if (sc < 0 || sc >= NSCENE)
            host_die("no scene", w[1]);
        for (t = 0; t < NSEQT; t++)
            pats.scene[sc].pat[t] = (uint8_t)(n > 2 + t && atoi(w[2 + t]) > 0 ? (atoi(w[2 + t]) - 1) % NPATT : 0);
        pats.scene[sc].used = 1;
        pats.scene[sc].brain_key = seq.brain_key;
        pats.scene[sc].brain_scale = seq.brain_scale;
    } else if (!strcmp(cmd, "scenemute")) {         /* scenemute N MASK */
        int sc = atoi(w[1]) - 1;
        uint16_t m = 0;
        if (sc < 0 || sc >= NSCENE || n < 3)
            host_die("scenemute N MASK", "");
        for (t = 0; t < NSEQT && w[2][t]; t++)
            if (w[2][t] == 'x')
                m |= (uint16_t)(1u << t);
        pats.scene[sc].mute = m;
    } else if (!strcmp(cmd, "song")) {              /* song S:R ... */
        pats.song.len = 0;
        for (int i = 1; i < n && pats.song.len < NSONG; i++) {
            int sc = atoi(w[i]) - 1, r = strchr(w[i], ':') ? atoi(strchr(w[i], ':') + 1) : 1;
            if (sc < 0 || sc >= NSCENE || r < 1 || r > SONG_BARS)
                host_die("a song slot is S:R (scene 1..32, 1..64 bars)", w[i]);
            pats.song.slot[pats.song.len].scene = (uint8_t)sc;
            pats.song.slot[pats.song.len++].rep = (uint8_t)r;
        }
    } else if (!strcmp(cmd, "songloop"))
        pats.song.loop = (uint8_t)(atoi(w[1]) != 0);
    else if (!strcmp(cmd, "mst")) {                 /* mst NAME VALUE (MN: the knobs, then pumpby, release, accent,
                                                     * level: the out page's list) */
        for (k = 0; k < NMS && !ieq(w[1], MN[k]); k++)
            ;
        if (k == NMS || n < 3)
            host_die("no master knob", w[1]);
        proj.master[k] = (uint8_t)mst_value(k, w[2]);
        engine_master(k, proj.master[k]);
        mst_override();
        run_ms(1);
    } else if (!strcmp(cmd, "groove")) {
        for (k = 0; k < NGROOVE && !ieq(w[1], GR_NAME[k]); k++)
            ;
        if (k == NGROOVE)
            host_die("no groove", w[1]);
        set_groove_type(k);
    } else if (!strcmp(cmd, "play")) {              /* play T NOTE on|off [VEL] */
        if (n < 4)
            host_die("play T NOTE on|off [VEL]", "");
        engine_key(atoi(w[1]) - 1, note_of(w[2]), !strcmp(w[3], "on"), n > 4 ? atoi(w[4]) : 100);
        run_ms(1);
    } else if (!strcmp(cmd, "throw")) {             /* throw NAME on|off perc|mel [T]: HOME + its key */
        int fx;
        for (k = 0; k < NPUNCH && !ieq(w[1], PUNCH_NAME[k]); k++)
            ;
        if (k == NPUNCH || n < 4)
            host_die("throw NAME on|off perc|mel [T]", w[1]);
        fx = k + (!strcmp(w[3], "mel") ? PX_MEL : 0);
        engine_punch(fx, !strcmp(w[2], "on"), n > 4 ? atoi(w[4]) - 1 : -1);
        run_ms(1);
    } else if (!strcmp(cmd, "bars")) {              /* on the sequencer's sixteenths while it plays: no drift */
        static uint32_t mark;
        uint32_t six = (uint32_t)(atof(w[1]) * 16.0 + 0.5), guard = 0;
        if (!seq.playing) {
            run_ms((uint32_t)(atof(w[1]) * 240000.0 / seq_tempo(&seq) + 0.5));
            mark = 0;
        } else {
            if (seq.step_tick + 1u < mark)          /* (started again) */
                mark = 0;
            mark += six;
            while (seq.playing && seq.step_tick < mark && guard++ < 600000u)
                run_ms(1);
        }
    }
#if FUG_MODE
    else if (!strcmp(cmd, "brainwatch")) {          /* brainwatch BARS: BARS bars played (playing: on its sixteenths), each
                                                     * millisecond the conductor's chord seen (expect brainsaw) and the bar
                                                     * playing's section (a cycle's bar, then an exposition's: a da capo,
                                                     * expect fgdacapo); fugue Task 9a */
        uint32_t end = seq.step_tick + (uint32_t)(atof(w[1]) * 16.0 + 0.5), guard = 0;
        int last = -1;
        memset(host_bw_seen, 0, sizeof host_bw_seen);
        host_bw_dc = 0;
        while (seq.playing && seq.step_tick < end && guard++ < 2000000u) {
            uint32_t c = seq.brain_chord, m = 0, b = seq.step_tick / 16u + 1u;
            run_ms(1);
            for (int k = 0; k < 4; k++, c >>= 8)
                if (c & 0xFFu)
                    m |= 1u << (c & 0xFFu) % 12u;
            host_bw_seen[m >> 3] |= (uint8_t)(1u << (m & 7u));
            for (int i = 0; i < FUG_NSLOT; i++)
                if (seq.fug.tb[i] == b) {
                    if (last == FG_SE_CYCLE && seq.fug.tab[i].sect == FG_SE_EXPO) {
                        host_bw_dc++;
                        printf("  brainwatch: a da capo at song bar %u (the fugue's bar %u)\n", (unsigned)b,
                               (unsigned)(b - 1u - seq.fug.l0));   /* (fugue Task 16: the bar the unit check quotes) */
                    }
                    last = seq.fug.tab[i].sect;
                }
        }
    }
#endif
    else if (!strcmp(cmd, "midiq")) {               /* midiq MSG...: MIDI messages in from USB with no time between, so
                                                     * one block drains them all (fm1-base's "midi" runs 2 ms after
                                                     * each): a host's Stop, Song Position and Continue at a loop's
                                                     * seek. A message's bytes in hex joined by ':' (F2:00:00) */
        for (k = 1; k < n; k++) {
            uint32_t by[3] = {0, 0, 0};
            const char *p = w[k];
            for (int j = 0; j < 3 && *p; j++) {
                char *e;
                by[j] = (uint32_t)strtoul(p, &e, 16) & 0xFFu;
                if (e == p)
                    host_die("midiq: hex bytes joined by ':'", w[k]);
                p = *e == ':' ? e + 1 : e;
            }
            min_q[mi_w % MQ] = (by[0] >= 0xF0u ? 0x0Fu : by[0] >> 4) | by[0] << 8 | by[1] << 16 | by[2] << 24;
            min_port[mi_w++ % MQ] = PORT_USB;
        }
        run_ms(1);
    }
    else if (!strcmp(cmd, "jclock")) {             /* jclock N BPM JIT [SEED]: N MIDI clocks in from USB (F8), at BPM on a grid
                                                     * from now, each moved up to +-JIT ms off it (uniform, a fixed sequence
                                                     * from SEED): a jittery USB clock (up U6, Review Focus 5). The app sees
                                                     * each at its block's start, as on the FM-1. Kept for the expects: the
                                                     * tempo's range over the ticks from the settle on (eight beats and 5 s
                                                     * in, upstream t_ext_tempo's locked window; up U6-U7 fix:
                                                     * settled), those not locked (seq.h ext_lock not 2), and the notes started
                                                     * against the sixteenths the ticks counted */
        uint32_t cnt = (uint32_t)atoi(w[1]), rng = n > 4 ? (uint32_t)strtoul(w[4], 0, 0) : 1u, k, notes0 = 0;
        double per = 60000.0 / (atof(w[2]) * 24.0), jit = atof(w[3]), grid = (double)now_ms;
        int locked = 0, ticks = 0;
        float last = 0.0f;
        double bpm = atof(w[2]), emax = 0.0, bmax = 0.0;
        jc_lo10 = 1 << 30;
        jc_hi10 = jc_unl = jc_notes = jc_six = jc_err = jc_steps = jc_band = 0;
        for (k = 0; k < cnt; k++) {
            double at;
            rng = rng * 1664525u + 1013904223u;
            at = grid + (double)k * per + ((double)(rng >> 8) / 16777216.0 * 2.0 - 1.0) * jit;
            while ((double)now_ms < at)
                run_ms(1);
            min_q[mi_w % MQ] = 0x0Fu | 0xF8u << 8;
            min_port[mi_w++ % MQ] = PORT_USB;
            run_ms(1);
            if (!locked && k >= 192u && (double)k * per >= 5000.0) {   /* (settled: eight beats and 5 s in) */
                locked = 1;
                notes0 = host_note_ons;
            }
            if (locked) {
                float tf = seq_tempo(&seq);
                int t10 = (int)(tf * 10.0f + 0.5f);
                double e = ((double)tf - bpm) / bpm;
                e = e < 0.0 ? -e : e;
                emax = e > emax ? e : emax;
                jc_steps += ticks > 0 && tf != last;
                if (seq.ext_lock == 2 && seq.ext_bn == 0 && seq.ext_t) {   /* (a beat's end: ext_tempo decided) */
                    double est = (double)SEQ_FS * 60.0 * (double)seq.ext_n / (24.0 * (double)seq.ext_t);
                    double x = (est > (double)tf ? est - (double)tf : (double)tf - est) / (double)tf - 0.003 - 1e-6;
                    bmax = x > bmax ? x : bmax;
                }
                last = tf;
                jc_lo10 = t10 < jc_lo10 ? t10 : jc_lo10;
                jc_hi10 = t10 > jc_hi10 ? t10 : jc_hi10;
                jc_unl += seq.ext_lock != 2;
                ticks++;
            }
        }
        jc_notes = (int)(host_note_ons - notes0);
        jc_six = ticks / 6;
        jc_err = (int)(emax * 10000.0);
        jc_err += (double)jc_err < emax * 10000.0;   /* (rounded up) */
        jc_band = (int)(bmax * 10000.0);
        jc_band += (double)jc_band < bmax * 10000.0;
        if (!locked)
            jc_lo10 = 0;
    }
    else if (!strcmp(cmd, "work"))                     /* work: the blocks' work since the last (LOOM_WORK=1) */
        work_print();
    else if (!strcmp(cmd, "seqbench"))                 /* seqbench BARS [FILE]: the sequencer alone (LOOM_WORK=1) */
        seq_bench(n > 1 ? atoi(w[1]) : 64, n > 2 ? w[2] : 0);
    else if (!strcmp(cmd, "seqfire"))                  /* seqfire N [SIXTEENTH]: one firing call, replayed N times */
        seq_fire(n > 1 ? atoi(w[1]) : 1000, n > 2 ? atoi(w[2]) : 1);
    else if (!strcmp(cmd, "sbev")) {                 /* sbev M:OP[:A[:B]] ...: the next seqblocks copy's events (seq_blocks) */
        sbe_n = 0;
        for (int i = 1; i < n && sbe_n < SBE_MAX; i++) {
            char op;
            int m, a1 = 0, b1 = 0;
            if (sscanf(w[i], "%d:%c:%d:%d", &m, &op, &a1, &b1) < 2)
                host_die("sbev M:OP[:A[:B]]", w[i]);
            sbe_m[sbe_n] = m, sbe_op[sbe_n] = op, sbe_a[sbe_n] = a1, sbe_b[sbe_n++] = b1;
        }
    } else if (!strcmp(cmd, "seqblocks"))                /* seqblocks BARS [LABEL [top|cueN|nowN]]: the sequencer alone, block
                                                      * by block (instr_hw); top: the copy started from the top first,
                                                      * cueN: the copy's scene N cued to its next line (fugue Task 6),
                                                      * nowN: the copy's scene N at once (SCENE_NOW, fugue T6b) */
        seq_blocks(n > 1 ? atoi(w[1]) : 64, n > 2 ? w[2] : "", n > 3 ? w[3] : 0);
    else if (!strcmp(cmd, "stats")) {
        if (n > 1 && !strcmp(w[1], "reset")) {     /* (quietly) */
            st_ms = st_syn = st_drum = st_hi_ms = 0;
            st_load = st_load_sum = 0.0f;
            st_guard0 = eng_guard_count;
            mst_override();
        } else
            stats_print();
    } else
        return 0;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    if (song_cmd(cmd))
        return 1;
    if (!strcmp(cmd, "expect"))
        return expect_more(a, b, c, d);
#if XY_SELFTEST
    if (!strcmp(cmd, "selftest_trysave")) {        /* (up U12d) the store's and the presets' saves tried now: in the
                                                     * self-test boot each refused (-1), plat_store_save never reached */
        int p = presets_save(), s = project_save(0);
        printf("  selftest_trysave: presets_save %d, project_save %d\n", p, s);
        return 1;
    }
    if (!strcmp(cmd, "torture_inject")) {          /* (up U12e) torture_inject WHAT AT: one fault in the next torture
                                                     * run's iteration AT (the kernels' C stand-ins): 1 the product, 2 a
                                                     * loaded value, 3 the filler count, 4 sp, 5 the loop counter's shadow,
                                                     * 6 the product's high word, 7 (up U12e fix) the kernel's own loop
                                                     * counter, + 0x00800000 after that iteration's check */
        stm_inj_what = a ? (uint32_t)atoi(a) : 0u;
        stm_inj_at = b ? (uint32_t)strtoul(b, 0, 10) : 0xFFFFFFFFu;
        printf("  torture_inject: %u at %u\n", (unsigned)stm_inj_what, (unsigned)stm_inj_at);
        return 1;
    }
    if (!strcmp(cmd, "torture_slice")) {           /* (up U12e fix, review M1) torture_slice TICKS BLKS: the host's slice
                                                     * bounds (plat_cycles ticks, blocks), so a test can make the time
                                                     * bound the one that ends a slice */
        stm_slice_ticks = a ? (uint32_t)strtoul(a, 0, 10) : 50000000u;
        stm_slice_blks = b ? (uint32_t)strtoul(b, 0, 10) : 1024u;
        printf("  torture_slice: %u ticks, %u blocks\n", (unsigned)stm_slice_ticks, (unsigned)stm_slice_blks);
        return 1;
    }
    if (!strcmp(cmd, "selftest_trybank")) {        /* (up U12d fix, review I1) the bank's header commit as sb_end makes
                                                     * it (sb_write at virtual 0), tried now: refused (-1) in the
                                                     * self-test boot by sb_write's own guard */
        static const uint8_t hdr[16] = {0x4C, 0x4D, 0x42, 0x31};
        printf("  selftest_trybank: sb_write %d\n", sb_write(0u, hdr, sizeof hdr));
        return 1;
    }
#endif
    if (!strcmp(cmd, "splash")) {                   /* splash: the boot card drawn now (the host's boot does not), for "shot" */
        app_splash();
        return 1;
    }
    if (!strcmp(cmd, "row") || !strcmp(cmd, "norow")) {   /* row NAME: the open list's row of that name picked (as
                                                     * SELECT would: remembered), whatever the order; none: a failure.
                                                     * norow NAME: the list has no such row (one: a failure) */
        int no = cmd[0] == 'n';
        const char *nm = plat_host_line + (no ? 5 : 3);
        size_t l;
        while (*nm == ' ')
            nm++;
        l = strcspn(nm, "\r\n");
        while (l && nm[l - 1] == ' ')
            l--;
        list_build();
        for (int r = 0; r < lst.n; r++)
            if (list_pickable(r) && strlen(lst.row[r].name) == l && !strncmp(lst.row[r].name, nm, l)) {
                if (no) {
                    printf("  FAIL norow %.*s: in the list\n", (int)l, nm);
                    host_fails++;
                    return 1;
                }
                list_move(r - lst.sel);
                sp_in_t = plat_ms();                 /* (as a turn of SELECT: the reader says the row) */
                run_ms(80);
                return 1;
            }
        if (no && lst.open) {
            printf("  ok norow %.*s\n", (int)l, nm);
            return 1;
        }
        printf("  FAIL %s %.*s: not in the list%s\n", cmd, (int)l, nm, lst.open ? "" : " (no list open)");
        host_fails++;
        return 1;
    }
    if (!strcmp(cmd, "passkey")) {                  /* passkey N: a pairing waits for code N to be typed (-1 none) */
        sim_passkey = atoi(a);
        run_ms(1);
    } else if (!strcmp(cmd, "btmidioff")) {         /* btmidioff 0|1: the project's BT MIDI OFF bit, as a build with
                                                     * Bluetooth MIDI leaves it (a build without keeps it: bt.c) */
        proj.rsv[2] = (uint8_t)(atoi(a) ? proj.rsv[2] | BT_MIDI_OFF : proj.rsv[2] & ~BT_MIDI_OFF);
        run_ms(1);
    } else if (!strcmp(cmd, "param")) {             /* param T P V */
        int t = atoi(a) - 1, p = param_of(b), v = atoi(c);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP) {
            printf("no param %s %s\n", a, b);
            exit(2);
        }
        proj.trk[t].par[p] = (uint8_t)v;
        engine_set(t, p, v);
        run_ms(1);
    } else if (!strcmp(cmd, "soundsnap")) {         /* soundsnap T: the track's sound as it is now (for expect soundsame / sounddiff) */
        int t = atoi(a) - 1;
        if (t < 0 || t >= NTRK) {
            printf("no track %s\n", a);
            exit(2);
        }
        memcpy(snd_snap.par, proj.trk[t].par, NTP);
        memcpy(snd_snap.name, proj.trk[t].name, NAME_LEN);
        snd_snap.preset_i = ui.preset_i;
        snd_snap.pick_preset = ui.pick_preset;
        snd_snap.trk = (uint8_t)t;
        snd_snap.ok = 1;
    } else if (!strcmp(cmd, "samples")) {           /* samples FILE: the sample bank as uploaded */
        static uint8_t img[SMP_BANK_SIZE + 1];
        FILE *bf = fopen(a, "rb");
        size_t nb;
        uint32_t v;
        if (!bf) {
            printf("no bank %s\n", a);
            exit(2);
        }
        memset(img, 0xFF, sizeof img);
        nb = fread(img, 1, sizeof img, bf);
        fclose(bf);
        if (nb > SMP_BANK_SIZE) {
            printf("bank %s: larger than the bank's windows (%u B)\n", a, (unsigned)SMP_BANK_SIZE);
            exit(2);
        }
        smp_user_drop();
        for (v = 0; v < SMP_BANK_SIZE; v += 0x1000u) {   /* as written: each sector erased, then the image's */
            uint32_t off;
            smp_reg_of(v, &off);
            plat_data_erase(off);
            plat_data_write(off, img + v, 0x1000u);
        }
        smp_user_scan();
        printf("samples: %s, %d B, %d factory entries\n", a, (int)nb, smp_user_count());
        run_ms(1);
    } else if (!strcmp(cmd, "readback")) {          /* readback IMG: the bank read back through SMP_READ (as the samples
                                                     * page reads it), the header's used part and the data, against IMG */
        static uint8_t img[SMP_BANK_SIZE], got[SMP_BANK_SIZE];
        FILE *rf = fopen(a, "rb");
        uint32_t nb, off, bad = 0, i;
        if (!rf) {
            printf("no image %s\n", a);
            exit(2);
        }
        nb = (uint32_t)fread(img, 1, sizeof img, rf);
        fclose(rf);
        for (off = 0; off < nb; off += SB_READ_MAX) {
            uint32_t want = nb - off < SB_READ_MAX ? nb - off : SB_READ_MAX;
            uint8_t fr[10] = {SB_HDR0, SB_HDR1, SB_HDR2, SB_READ, 0, (uint8_t)(off & 127u), (uint8_t)(off >> 7 & 127u),
                              (uint8_t)(off >> 14 & 127u), (uint8_t)(want & 127u), (uint8_t)(want >> 7)};
            if (!smp_frame(fr, sizeof fr) || rp.b[4] != SB_READ || rp.b[9]) {
                printf("readback: read at %u not answered or failed\n", (unsigned)off);
                exit(2);
            }
            if (rp_unpack(rp.b + 10, rp.n - 11u, got + off, want) != want) {
                printf("readback: read at %u short\n", (unsigned)off);
                exit(2);
            }
        }
        for (i = 0; i < nb; i++)                     /* (the header past its entries: zeros in the image, 0xFF or old
                                                      * bytes in flash, never read by the page) */
            if (got[i] != img[i] && !(i >= SMP_ENT0 + (uint32_t)img[6] * SMP_ENT && i < SMP_BANK_HDR))
                bad++;
        if (bad) {
            printf("FAIL readback %s: %u of %u bytes differ\n", a, (unsigned)bad, (unsigned)nb);
            host_fails++;
        } else
            printf("  ok readback %s: %u bytes\n", a, (unsigned)nb);
    } else if (!strcmp(cmd, "upload") || !strcmp(cmd, "uploadbad")) {   /* upload FILE: the SysEx frames of an upload
                                                     * (loom_samples.py syx_of), each through samples.c as from USB, its
                                                     * answer checked; uploadbad: its END refused */
        static uint8_t fr[2048];
        FILE *uf = fopen(a, "rb");
        int c, nf = 0, bad = cmd[6] == 'b';
        uint32_t n = 0;
        if (!uf) {
            printf("no frames %s\n", a);
            exit(2);
        }
        while ((c = fgetc(uf)) != EOF) {
            if (c == 0xF0) {
                n = 0;
                continue;
            }
            if (c != 0xF7) {
                if (n < sizeof fr)
                    fr[n++] = (uint8_t)c;
                continue;
            }
            if (!smp_frame(fr, n) || rp.n < 7u || rp.b[4] != fr[3]) {
                printf("upload: frame %d (command %d) not answered\n", nf, n > 3 ? fr[3] : -1);
                exit(2);
            }
            if (bad && fr[3] == SB_END) {          /* uploadbad: the commit refused, rc 5 (the header) */
                if (rp.b[rp.n - 2u] != 5u) {
                    printf("FAIL uploadbad: END answered rc %d, not 5\n", rp.b[rp.n - 2u]);
                    host_fails++;
                } else
                    printf("  ok uploadbad: END refused, rc 5\n");
                nf++;
                continue;
            }
            if (fr[3] >= SB_BEGIN && fr[3] <= SB_HDR && fr[3] != SB_SINFO && rp.b[rp.n - 2u]) {
                printf("upload: frame %d (command %d) failed, rc %d\n", nf, fr[3], rp.b[rp.n - 2u]);
                exit(2);
            }
            if (fr[3] == SB_SINFO) {                /* the info's answer: size, used, count, names, rates, lengths */
                uint32_t i = 13, k;
                printf("info: version %d, %d KB, %d KB used, %d samples from %d:", rp.b[5], rp.b[6] | rp.b[7] << 7,
                       rp.b[8] | rp.b[9] << 7, rp.b[10], rp.b[11]);
                for (k = 0; k < rp.b[12] && i < rp.n; k++) {
                    printf(" %s", (const char *)rp.b + i);
                    i += (uint32_t)strlen((const char *)rp.b + i) + 1u;
                    printf(" %u Hz %u", (unsigned)(rp.b[i] | rp.b[i + 1] << 7 | rp.b[i + 2] << 14),
                           (unsigned)(rp.b[i + 3] | rp.b[i + 4] << 7 | rp.b[i + 5] << 14));
                    i += 6;
                }
                printf("\n");
            }
            nf++;
        }
        fclose(uf);
        printf("upload: %s, %d frames, %d factory entries, %u B\n", a, nf, smp_user_count(), (unsigned)smp_user_bytes());
        run_ms(1);
    } else if (!strcmp(cmd, "meter"))               /* meter MS: the model's load over MS ms */
        meter_run((uint32_t)atoi(a));
    else if (!strcmp(cmd, "load"))
        load_force = atoi(a);
    else if (!strcmp(cmd, "hostbusy"))              /* hostbusy MS: the next block takes MS ms of this computer's time */
        host_busy_ns = atof(a) * 1e6;
    else if (!strcmp(cmd, "steps"))
        steps_print(atoi(a), atoi(b));
    else if (!strcmp(cmd, "patclear")) {            /* patclear T PAT: every step of track T's pattern PAT empty, its header
                                                     * kept, no undo (fg T16 fix2: a baked voice that played nothing) */
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        if (!tp)
            host_die("patclear: no pattern", a);
        memset(tp->st, 0, sizeof tp->st);
    } else if (!strcmp(cmd, "patwait")) {           /* patwait T P [MS]: run a millisecond at a time until track T's pattern
                                                     * playing (expect ppatT) is P, both from 1, at most MS (default 10000);
                                                     * it stops in the millisecond the cue landed, before any later frame
                                                     * (fg T16 fix3: a press there is read before that frame's polls) */
        int t = atoi(a) - 1, want = atoi(b) - 1;
        uint32_t ms = c[0] ? (uint32_t)atoi(c) : 10000u, i = 0;
        if (t < 0 || t >= NSEQT || want < 0 || want >= NPATT)
            host_die("patwait T P [MS]", a);
        while (seq.ppat[t] != want && i++ < ms)
            run_ms(1);
        if (seq.ppat[t] != want)
            host_die("patwait: the pattern never played", b);
    } else if (!strcmp(cmd, "step")) {                /* step T PAT S NOTE [VEL] */
        char e[16] = {0};
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        int s = atoi(c) - 1, note = atoi(d), vel;
        sscanf(plat_host_line, "%*s %*s %*s %*s %*s %15s", e);
        vel = e[0] ? atoi(e) : 100;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("no step %s %s %s\n", a, b, c);
            exit(2);
        }
        if (note <= 0) {
            memset(&tp->st[s], 0, sizeof tp->st[s]);
        } else {
            uint8_t n1 = (uint8_t)note;
            if (host_kit(atoi(a) - 1)) {             /* a kit track: the sound note on the step, alone */
                kit_set(&tp->st[s], 0);
                kit_add(&tp->st[s], note);
                tp->st[s].vel = (uint8_t)vel;
            } else
                step_set_notes(&tp->st[s], &n1, 1, vel);
        }
    } else if (!strcmp(cmd, "chord")) {             /* chord T PAT S LEN N1 N2 [N3 [N4]]: notes on one step */
        char w[4][16] = {{0}};
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        int s = atoi(c) - 1, n = 0;
        uint8_t notes[SN];
        sscanf(plat_host_line, "%*s %*s %*s %*s %*s %15s %15s %15s %15s", w[0], w[1], w[2], w[3]);
        for (int i = 0; i < SN; i++)
            if (w[i][0] && atoi(w[i]) > 0)
                notes[n++] = (uint8_t)atoi(w[i]);
        if (!tp || s < 0 || s >= NSTEP || !n) {
            printf("no step %s %s %s\n", a, b, c);
            exit(2);
        }
        step_set_notes(&tp->st[s], notes, n, 90);
        tp->st[s].len = (uint8_t)atoi(d);
    } else if (!strcmp(cmd, "scene"))
        engine_scene((atoi(a) - 1) & (NSCENE - 1), 0);
    else if (!strcmp(cmd, "punch")) {               /* punch KEY on|off: through the key's punch bit, on the group */
        int fx = punch_of_key(key_of(a));
        if (fx < 0) {
            printf("key %s has no punch-in fx\n", a);
            exit(2);
        }
        engine_punch(fx, !strcmp(b, "on"), -1);
        run_ms(1);
    } else if (!strcmp(cmd, "brainkey")) {          /* brainkey NOTE on|off */
        engine_brain_key(atoi(a), !strcmp(b, "on"));
        run_ms(1);
    } else if (!strcmp(cmd, "bpm"))
        set_tempo_x10((int)(atof(a) * 10.0 + 0.5));     /* the project's tempo (saved with it), as SELECT turns it */
    else if (!strcmp(cmd, "projnew"))              /* as Setup's NEW PROJECT */
        do_new_proj();
    else if (!strcmp(cmd, "bootload")) {           /* bootload SLOT (stopped): power-on's load of slot 1..3 as app.c app_init
                                                     * does it (project_load, presets_load, engine_init, project_apply; no
                                                     * transport stop: power-on has none), then app_ui_init; the UI's state
                                                     * as at boot: nothing loaded nor staged (ui.c's snd statics at their
                                                     * initial values, set here: not snd_after_load, whose clearing of the
                                                     * kit references this FM-1 has not power-on never does), no undo, no
                                                     * style key; unlike "reboot", which keeps them (Task 16p fix 2; 18e) */
        if (seq.playing) {
            printf("bootload: the sequencer is playing (power-on starts stopped: stop first)\n");
            exit(2);
        }
        project_load((atoi(a) - 1 + NPROJ) % NPROJ);
        presets_load();
        engine_init(&pats, proj_par);
        project_apply();
        undo.valid = 0;
        proj_new = 0;                               /* (up R1 fix: power-on's statics, as the FM-1 has them) */
        snd_clip = key_clip = scene_clip = 0;
#if FUG_MODE
        fug_fr.on = tempo_hand = 0;
#endif
#if FUG_BAKE
        fbd.mask = 0;                               /* (fg T15 fix p-1: power-on has no undone bake's patterns waiting) */
#endif
#if MOD_SONG
        memset(sty_key, 0, sizeof sty_key);
        for (int t = 0; t < MACH_NTRK; t++)
            eng_stage_take(t);                      /* (no stage in the engine: power-on has none) */
        memset(ui_snd_loaded, 0, sizeof ui_snd_loaded);
        memset(snd_sig, 0, sizeof snd_sig);
        memset(snd_stg, 0, sizeof snd_stg);
        memset(snd_stg_sc, 0, sizeof snd_stg_sc);
        memset(snd_stg_bar, 0, sizeof snd_stg_bar);
        memset(snd_owed, 0, sizeof snd_owed);
        memset(snd_bad, 0, sizeof snd_bad);
        memset(snd_bad_sc, 0, sizeof snd_bad_sc);
        memset(snd_seen_ref, 0, sizeof snd_seen_ref);
        snd_seen = snd_pre = 0xFF;
        snd_pre_t = 0;
#endif
        app_ui_init();
        run_ms(1);
    }
    else if (!strcmp(cmd, "projload")) {           /* projload SLOT: slot 1..3 loaded as LOAD's yes (ui.c do_load_proj), no
                                                     * time run (Task 18c: a load inside SEL's PLAY SONG restart window) */
        ui.ask_arg = (uint8_t)((atoi(a) - 1 + NPROJ) % NPROJ);
        do_load_proj();
    } else if (!strcmp(cmd, "playsong"))           /* playsong: SEL's PLAY SONG picked (ui.c action_run A_PLAY_SONG), no time
                                                     * run: while playing, the restart window open (expect songtop 1) */
        action_run(A_PLAY_SONG);
    else if (!strcmp(cmd, "playpress"))            /* playpress: PLAY pressed (ui.c play_press), no time run */
        play_press();
    else if (!strcmp(cmd, "heardreset"))           /* the notes heard (expect heardT.N) from 0 */
        memset(host_heard, 0, sizeof host_heard);
    else if (!strcmp(cmd, "drumreset")) {          /* each track's kit hits and keys (expect drumhitsT, drumkeysT) from 0 */
        memset(host_trk_hits, 0, sizeof host_trk_hits);
        memset(host_trk_keys, 0, sizeof host_trk_keys);
    }
    else if (!strcmp(cmd, "ksreset")) {             /* the K and S strokes due and the hits heard by bar (expect ksmiss) from 0 */
        memset(seq_host_ks_plan, 0, sizeof seq_host_ks_plan);
        memset(seq_host_ks_heard, 0, sizeof seq_host_ks_heard);
    }
    else if (!strcmp(cmd, "brainmark"))            /* brainmark: keep the conductor's chord now (expect brainmoved) */
        host_brain_mark = seq.brain_chord;
    else if (!strcmp(cmd, "ccreset"))              /* the CCs-out count from 0 (expect ccouts) */
        cc_out_n = 0;
    else if (!strcmp(cmd, "upgrade9")) {           /* upgrade9 SLOT: a format-9 project (before the kit's keys had their
                                                    * own sends) in slot 1..3 made format 10 and saved there: each key's
                                                    * values in their new places, the kit's track sends on every key,
                                                    * the lanes' drum parameters and tune renumbered (a one-off rescue,
                                                    * build/rescue: restore a backup, upgrade9, backup) */
        enum { O_TRK = offsetof(settings_t, trk), ODP = 18, ONTP = TP_DRUM0 + 11 * ODP, OTRK = ONTP + NAME_LEN + 4 };
        static uint8_t old[4096];
        int slot = a ? atoi(a) - 1 : -1, len, k, p, t, nl = 0;
        if (slot < 0 || slot >= NPROJ)
            host_die("upgrade9 SLOT", "");
        len = plat_store_load(OBJ_PROJ(slot, 0), old, sizeof old);
        if (len != O_TRK + NALLTRK * OTRK || get32(old) != PROJ_MAGIC || get32(old + 4) != 9u)
            host_die("upgrade9: no format-9 project in slot", a);
        proj_slot = (uint8_t)slot;
        slot_objects(slot);
        project_defaults();
        len = plat_store_load(stream_obj[0], io_buf, sizeof io_buf);
        if (len < 4 || get32(io_buf) != PROJ_STREAM || load_stream(len, 0))
            host_die("upgrade9: its patterns do not load", a);
        for (k = 0; k < NLANE; k++) {               /* (before the clamp: an old index's range is another's now) */
            lane_t *l = &pats.lane[k];
            if (!l->used)
                continue;
            if (l->param == 0xFEu)                  /* format 9's LANE_TUNE */
                l->param = LANE_TUNE;
            else if (l->param >= TP_DRUM0)
                l->param = (uint16_t)TP_DRUM((l->param - TP_DRUM0) / ODP, (l->param - TP_DRUM0) % ODP);
            nl++;
        }
        patterns_clamp();
        memcpy(&proj, old, O_TRK);
        proj.format = PROJ_FORMAT;
        for (t = 0; t < NALLTRK; t++) {
            const uint8_t *o = old + O_TRK + t * OTRK;
            trk_t *nt = &proj.trk[t];
            int drum = t < NTRK && o[TP_ENGINE] == EG_DRUMLINE;
            memcpy(nt->par, o, TP_DRUM0);
            for (k = 0; k < DL_NSOUND; k++) {
                for (p = 0; p < ODP; p++)
                    nt->par[TP_DRUM(k, p)] = o[TP_DRUM0 + k * ODP + p];
                nt->par[TP_DRUM(k, DP_SEND1)] = drum ? o[TP_SEND1] : DL_DEFAULT_KIT[k][DP_SEND1];
                nt->par[TP_DRUM(k, DP_SEND2)] = drum ? o[TP_SEND2] : DL_DEFAULT_KIT[k][DP_SEND2];
            }
            memcpy(nt->name, o + ONTP, NAME_LEN);
            memcpy(nt->rsv, o + ONTP + NAME_LEN, 4);
        }
        if (!settings_valid(&proj))
            host_die("upgrade9: the settings do not check out", a);
        project_apply();
        if (project_save(slot))
            host_die("upgrade9: not saved", a);
        printf("upgrade9: slot %d made format %u (%d lanes)\n", slot + 1, PROJ_FORMAT, nl);
    }
    else if (!strcmp(cmd, "storesave") || !strcmp(cmd, "storeload")) {   /* storesave FILE / storeload FILE: the
                                                     * simulated flash's store objects to a file and back (an old
                                                     * build's projects, for the migrations' tests) */
        int save = cmd[5] == 's';
        FILE *f = fopen(a, save ? "wb" : "rb");
        if (!f)
            host_die(save ? "storesave: cannot write" : "storeload: cannot read", a);
        store_ready();
        for (uint32_t o = 0; o < OBJ_NOBJ; o++) {
            int32_t n = store_len[o];
            if (save) {
                fwrite(&n, 4, 1, f);
                if (n > 0)
                    fwrite(store[o], 1, (size_t)n, f);
            } else {
                if (o == OBJ_BLE && fread(&n, 4, 1, f) != 1) {   /* a file from before OBJ_BLE (0.8): none */
                    store_len[o] = -1;
                    store_prev_len[o] = -1;
                    continue;
                }
                if ((o != OBJ_BLE && fread(&n, 4, 1, f) != 1) || n > (int32_t)PLAT_STORE_MAX ||
                    (n > 0 && fread(store[o], 1, (size_t)n, f) != (size_t)n))
                    host_die("storeload: a short or broken file", a);
                store_len[o] = n;
                store_prev_len[o] = -1;
            }
        }
        fclose(f);
        if (!save)
            slot_known = 0;                         /* (the store changed behind project_exists's answers) */
    }
    else if (!strcmp(cmd, "genset")) {              /* genset T HEX: track T's generator record, 19 bytes as 38 hex digits, raw */
        int t = atoi(a) - 1;
        if (t < 0 || t >= NTRK || strlen(b) != 2u * GEN_B)
            host_die("genset: T 1-8 and 38 hex digits", a);
        for (int i = 0; i < GEN_B; i++) {
            unsigned v;
            if (sscanf(b + 2 * i, "%2x", &v) != 1)
                host_die("genset: not hex", b);
            pats.gen.rec[t][i] = (uint8_t)v;
        }
        pats.gen.ver = GEN_VER;
    }
    else if (!strcmp(cmd, "machnew")) {            /* machnew SC [FROM]: scene SC (1-11) a machine scene: scene FROM's settings with
                                                     * fresh seeds, or the defaults (seq/mach.h mach_scene_new; the seeds from SC) */
        int sc = atoi(a) - 1, from = *b ? atoi(b) - 1 : -1;
        if (sc < 0 || sc >= MACH_NSC)
            host_die("machnew: SC 1-11", a);
        mach_scene_new(&pats.mach, sc, from, 0x5EED0000u + (uint32_t)sc);
        if (!pats.scene[sc].used)
            pats.scene[sc].used = 1;
    } else if (!strcmp(cmd, "machset")) {          /* machset SC T FIELD V: machine scene SC's track T (1-4), its FIELD (pl speed
                                                     * entropy baked pre seed snd eng hand; rsv: the scene's byte) written raw */
        int sc = atoi(a) - 1, t = atoi(b) - 1, v = atoi(d);
        mach_trk_t *m;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK || !*d)
            host_die("machset: SC 1-11 T 1-4 FIELD V", a);
        m = &pats.mach.sc[sc].trk[t];
        if (!strcmp(c, "pl"))
            m->pl = (uint8_t)v;
        else if (!strcmp(c, "speed"))
            m->speed = (uint8_t)v;
        else if (!strcmp(c, "entropy"))
            m->entropy = (uint8_t)v;
        else if (!strcmp(c, "baked"))
            m->baked = (uint8_t)v;
        else if (!strcmp(c, "pre"))
            m->pre = (uint8_t)v;
        else if (!strcmp(c, "seed"))
            m->seed = (uint16_t)v;
        else if (!strcmp(c, "snd"))
            m->snd = (uint16_t)v;
        else if (!strcmp(c, "eng"))
            m->eng = (uint8_t)v;
        else if (!strcmp(c, "hand"))                /* (the hand-pick bit, seq/mach.h mach_hand: tracks 2-4) */
            mach_hand_set(&pats.mach, sc, t, v);
        else if (!strcmp(c, "rsv"))                 /* (the scene's byte, not a track's: T any 1-4; seq/mach.h mach_strict,
                                                     * the fugue's Strictness and ENTRY: fugue Task 1 fix 1) */
            pats.mach.sc[sc].rsv = (uint8_t)v;
        else
            host_die("machset: no field", c);
        run_ms(1);
    } else if (!strcmp(cmd, "machsnd")) {          /* machsnd SC T ENG NAME: machine scene SC's track T sound: engine ENG (a number or
                                                     * a name), NAME a factory preset's name ('_' for a space: its reference by
                                                     * snd_ref_factory, found or not), Uk user slot k (1..16), 0 the track's own */
        char nm[NAME_LEN + 1] = {0};
        int sc = atoi(a) - 1, t = atoi(b) - 1, e = isnum(c) ? atoi(c) : -1;
        mach_trk_t *m;
        for (int k = 0; e < 0 && k < NENGINE; k++)
            if (ieq(c, EG_NAME[k]))
                e = k;
        if (sc < 0 || sc >= MACH_NSC || t < 0 || t >= MACH_NTRK || e < 0 || !*d)
            host_die("machsnd: SC 1-11 T 1-4 ENG NAME", a);
        m = &pats.mach.sc[sc].trk[t];
        m->eng = (uint8_t)e;
        if ((d[0] == 'U' || d[0] == 'u') && isnum(d + 1))
            m->snd = (uint16_t)(SND_USER + (uint32_t)atoi(d + 1) - 1u);
        else if (!strcmp(d, "0"))
            m->snd = 0;
        else {
            for (int k = 0; k < NAME_LEN && d[k]; k++)
                nm[k] = d[k] == '_' ? ' ' : d[k];
            m->snd = snd_ref_factory(nm);
        }
        run_ms(1);
#if MOD_SONG
    } else if (!strcmp(cmd, "stylefollow")) {      /* stylefollow SC [FAM]: machine scene SC's family sounds followed (ui.c
                                                     * style_sounds_follow; FAM 1-4 the family given, as high entropy's
                                                     * excursion: style_sounds_follow_fam; Task 10's call until then);
                                                     * expect stylefollowed */
        int sc = atoi(a) - 1;
        if (sc < 0 || sc >= MACH_NSC)
            host_die("stylefollow: SC 1-11", a);
        host_style_followed = *b ? style_sounds_follow_fam(sc, atoi(b) - 1) : style_sounds_follow(sc);
        run_ms(1);
#endif
    } else if (!strcmp(cmd, "kitsave")) {        /* kitsave T SLOT: kit track T's kit into user kit slot SLOT (1..), as SAVE KIT */
        int t = atoi(a) - 1, k = atoi(b) - 1;
        if (t < 0 || t >= NTRK || k < 0 || k >= NUSER_KITS || !is_drum(t))
            host_die("kitsave: a kit track and a slot", a);
        proj.trk_sel = (uint8_t)t;
        ui.ask_arg = (uint8_t)k;
        do_save_kit();
        run_ms(1);
    } else if (!strcmp(cmd, "kitstale")) {       /* kitstale SLOT: user kit slot SLOT (1..) named in the list but not in the
                                                     * store (its read fails: a store that lost it, written elsewhere) */
        int k = atoi(a) - 1;
        if (k < 0 || k >= NUSER_KITS)
            host_die("kitstale: a user kit slot", a);
        memcpy(user_kit_name[k], "stale", 6);
        run_ms(1);
    } else if (!strcmp(cmd, "kitload")) {        /* kitload T K: kit K (0 the default, then the factory kits, as the KIT row counts
                                                     * them) onto kit track T, as KIT does (tests/host/stage_click_test.sh);
                                                     * K Un: user kit n (1..), after them (Task 18d) */
        int t = atoi(a) - 1, k = b[0] == 'U' || b[0] == 'u' ? NFKITS + atoi(b + 1) - 1 : atoi(b);
        if (t < 0 || t >= NTRK || k < 0 || k >= NFKITS + NUSER_KITS || (k >= NFKITS && b[0] != 'U' && b[0] != 'u') ||
            !is_drum(t))
            host_die("kitload: a kit track and a factory kit", a);
        proj.trk_sel = (uint8_t)t;
        act_kit(k);
        run_ms(1);
    } else if (!strcmp(cmd, "seqbpm"))             /* seqbpm N: the sequencer's tempo set directly (40..300 BPM: past SELECT's 220,
                                                     * as an external clock may drive it) */
        engine_tempo((int)(atof(a) * 10.0 + 0.5));
    else if (!strcmp(cmd, "framepos"))             /* framepos: the frames rendered so far, the one the last scene change sounded at */
        printf("framepos %u scene_at %u\n", (unsigned)host_frames, (unsigned)host_scene_at);
#if MOD_SONG
    else if (!strcmp(cmd, "stagebench")) {         /* stagebench N: the staged swap's interrupt part (four tracks), against a block */
        uint32_t blk = 0, ns = engine_stage_bench(atoi(a) > 0 ? atoi(a) : 1000, &blk);
        printf("stagebench: land of 4 tracks %u ns, a 128-frame block %u ns (%.2f %% of it)\n", (unsigned)ns,
               (unsigned)blk, blk ? 100.0 * ns / blk : 0.0);
    } else if (!strcmp(cmd, "pollinput"))          /* pollinput 1: each millisecond without a UI frame runs the main loop's polls
                                                     * of a frame after its input too (ui.c ui_input_only: song_top_poll,
                                                     * snd_poll), so a press is always followed by a poll before the next
                                                     * block renders, whatever the frame/block phase (Task 18b fix 1: the hold
                                                     * snd_pre; the restart's wait for the stop, song_top); 0 off */
        host_poll_input = (uint8_t)(atoi(a) != 0);
#endif
    else if (!strcmp(cmd, "lanefill")) {        /* lanefill N: lock lanes on track 8's patterns until N are in use (a project's locks nearly full) */
        for (int i = 0; lane_count(pats.lane) < atoi(a) && i < NLANE; i++)
            lane_alloc(pats.lane, NTRK - 1, i % NPATT, i / NPATT);
    } else if (!strcmp(cmd, "machmode"))           /* machmode M: the project's mode (0 compose, 1 fugue, 2 song), raw */
        pats.mach.mode = (uint8_t)atoi(a);
    else if (!strcmp(cmd, "seedmark")) {           /* seedmark: remember the machine scenes' seeds (expect seedchgS) */
        for (int i = 0; i < MACH_NSC * MACH_NTRK; i++)
            seed_mark[i / MACH_NTRK][i % MACH_NTRK] = pats.mach.sc[i / MACH_NTRK].trk[i % MACH_NTRK].seed;
#if FUG_MODE
    } else if (!strcmp(cmd, "fgmark")) {            /* fgmark: the scene in force's score kept (expect fgsameV; Task 11a) */
        host_fg_score(host_fg_mark);
    } else if (!strcmp(cmd, "fgtabmark")) {         /* fgtabmark: the live table's newest whole slot kept (expect
                                                     * fgtabsame; Task 11a): the furthest bar not being built */
        host_fg_tab_b = 0;
        for (int i = 0; i < FUG_NSLOT; i++)
            if (seq.fug.tb[i] && seq.fug.tb[i] != seq.fug.ln[0].bb && seq.fug.tb[i] > host_fg_tab_b)
                host_fg_tab_b = seq.fug.tb[i];
        if (!host_fg_tab_b || !host_fg_slot(host_fg_tab_b, &host_fg_tab_h))
            host_die("fgtabmark: no slot built", "");
    } else if (!strcmp(cmd, "actrun")) {            /* actrun NAME: the action ACTION_NAME names (its first; '_' a space)
                                                     * run as a pick of its row would, whether the list offers the row or
                                                     * not: a handler's own refusal (T11a fix M5) */
        char nm[40];
        int i = 0, k = 0;
        for (const char *p = a ? a : ""; *p && i < (int)sizeof nm - 1; p++)
            nm[i++] = *p == '_' ? ' ' : *p;
        nm[i] = 0;
        while (k < NACTIONS && strcmp(ACTION_NAME[k], nm))
            k++;
        if (k == NACTIONS)
            host_die("actrun: no such action", nm);
        action_run(k);
    } else if (!strcmp(cmd, "lastsaid")) {          /* lastsaid TITLE|VALUE: the last SAY's two parts exactly (as say_as
                                                     * keeps them for the message, upper case; any case here), not a part
                                                     * of them: "STRICT|10 free" is not "10 free imitation" (T11a fix M1) */
        char want[80], got[80];
        const char *nm = plat_host_line + 8;
        size_t l, i;
        while (*nm == ' ')
            nm++;
        l = strcspn(nm, "\r\n");
        while (l && nm[l - 1] == ' ')
            l--;
        for (i = 0; i < l && i < sizeof want - 1; i++)
            want[i] = (char)(nm[i] >= 'a' && nm[i] <= 'z' ? nm[i] - 'a' + 'A' : nm[i]);
        want[i] = 0;
        snprintf(got, sizeof got, "%s|%s", ui.msg[0], ui.msg[1]);
        if (strcmp(want, got)) {
            printf("FAIL lastsaid \"%s\": the last said \"%s\"\n", want, got);
            host_fails++;
        } else
            printf("  ok lastsaid \"%s\"\n", want);
#endif
    } else if (!strcmp(cmd, "sndmark")) {           /* sndmark: remember the machine scenes' sounds (expect sndchgS) */
        for (int i = 0; i < MACH_NSC * MACH_NTRK; i++)
            snd_mark[i / MACH_NTRK][i % MACH_NTRK] = snd_mark_of(i / MACH_NTRK, i % MACH_NTRK);
    } else if (!strcmp(cmd, "pmark")) {              /* pmark: remember the patterns and the lanes in use (expect pmsame 1) */
        pm_mark_h = pm_hash();
    } else if (!strcmp(cmd, "patsmark")) {           /* patsmark: remember the pattern store (expect patssame 1,
                                                     * patlanesame 1) */
        pats_mark_h = pats_hash();
        pl_mark_h = patlane_hash();
        if (!pats_mark_copy)
            pats_mark_copy = malloc(sizeof pats);
        if (pats_mark_copy)
            memcpy(pats_mark_copy, &pats, sizeof pats);
    }
#if MOD_SONG
    else if (!strcmp(cmd, "modeset")) {            /* modeset M: page 1's mode write (ui.c mach_mode_go), past the encoder's
                                                     * offer (a mode the build holds back too) and the "new idea" question (Task 13) */
        mach_mode_go(atoi(a), 1, 0);
        run_ms(40);
    }
#endif
    else if (!strcmp(cmd, "cue"))                  /* cue N: scene N at the next bar line (as its key with SCENES AT BAR) */
        engine_scene((atoi(a) - 1) & (NSCENE - 1), SCENE_BAR);
    else if (!strcmp(cmd, "cueend"))               /* cueend N: scene N at track 1's pattern end (SCENES AT END) */
        engine_scene((atoi(a) - 1) & (NSCENE - 1), SCENE_END);
    else if (!strcmp(cmd, "uncue"))                /* uncue: the cue withdrawn (the scene playing again, as scene_hold) */
        engine_scene(cur_scene(), SCENE_BAR);
    else if (!strcmp(cmd, "notelog")) {            /* notelog N: log the next N notes and hits that sound (expect notelog, notelogsame) */
        host_log_h = 2166136261u;
        host_log_n = 0;
        host_log_set = 0;
        host_log_t0 = seq.step_tick;
        host_log_cap = (uint32_t)atoi(a);
        host_first_m = 0;
    } else if (!strcmp(cmd, "anslog")) {           /* anslog TA.A TB.B N: track TA's notes in the N bars from bar A and track
                                                    * TB's in the N bars from bar B (bar 1 the first from the top), each
                                                    * pitch with its tick (expect ansshape; fg T16 fix2) */
        if (!strchr(a, '.') || !strchr(b, '.') || atoi(c) <= 0)
            host_die("anslog: TA.A TB.B N", a);
        host_ans_trk[0] = (uint8_t)((atoi(a) - 1 + NTRK) % NTRK), host_ans_trk[1] = (uint8_t)((atoi(b) - 1 + NTRK) % NTRK);
        host_ans_at[0] = (uint32_t)(atoi(strchr(a, '.') + 1) - 1) * 16u * GEN_TICKS;
        host_ans_at[1] = (uint32_t)(atoi(strchr(b, '.') + 1) - 1) * 16u * GEN_TICKS;
        host_ans_len = (uint32_t)atoi(c) * 16u * GEN_TICKS;
        host_ans_n[0] = host_ans_n[1] = 0;
    } else if (!strcmp(cmd, "notelogpair")) {      /* notelogpair A B N [TRACKS]: the notes of bars A.. and B.. (N bars each,
                                                    * counted from the start from the top: bar 1 the first), as two sets
                                                    * (expect notelogpairsame): synced to the bar lines, whenever it is
                                                    * given; TRACKS (digits, e.g. 34): only those tracks' notes */
        int n = atoi(c);
        host_pair_trk = 0;
        for (const char *q = d; *q; q++)
            if (*q >= '1' && *q <= '0' + NTRK)
                host_pair_trk |= 1u << (*q - '1');
            else
                host_die("notelogpair: TRACKS are digits 1..8", d);
        host_pair_at[0] = (uint32_t)(atoi(a) - 1) * 16u * GEN_TICKS;
        host_pair_at[1] = (uint32_t)(atoi(b) - 1) * 16u * GEN_TICKS;
        host_pair_len = n > 0 ? (uint32_t)n * 16u * GEN_TICKS : 0u;
        host_pair_set[0] = host_pair_set[1] = host_pair_n[0] = host_pair_n[1] = host_pair_pit[0] = host_pair_pit[1] = 0;
    } else if (!strcmp(cmd, "notelogsave")) {      /* notelogsave: keep the log so far (expect notelogsame compares) */
        host_log_saved_h = host_log_h;
        host_log_saved_n = host_log_n;
        host_log_saved_set = host_log_set;
    }
    else if (!strcmp(cmd, "storeprev") || !strcmp(cmd, "storeflip")) {
        /* storeprev SLOT K: object K (0 the settings, 1.. the stream) of slot SLOT back to its previous copy, as if a
         * save had been cut before it; storeflip SLOT K OFFSET: one byte of that object's current copy inverted (a
         * negative OFFSET counts from the object's end: -1 is the last byte, the tail of the packed stream) */
        int slot = atoi(a) - 1, k = atoi(b);
        uint32_t obj;
        if (slot < 0 || slot >= NPROJ || k < 0 || k >= PROJ_NOBJ)
            host_die("storeprev/storeflip: SLOT 1-3 and K 0-6", a);
        obj = OBJ_PROJ(slot, k);
        store_ready();
        if (cmd[5] == 'p') {
            if (store_prev_len[obj] < 0)
                host_die("storeprev: no previous copy of that object", b);
            memcpy(store[obj], store_prev[obj], (size_t)store_prev_len[obj]);
            store_len[obj] = store_prev_len[obj];
        } else {
            int off = atoi(c);
            if (off < 0)
                off += (int)store_len[obj];
            if (off < 0 || off >= (int)store_len[obj])
                host_die("storeflip: outside the object", c);
            store[obj][off] ^= 0xFFu;
        }
        slot_known = 0;                             /* (the store changed behind project_exists's answers) */
    }
    else if (!strcmp(cmd, "projput")) {            /* projput SLOT: written into slot 1..3 as the autosave writes its own
                                                     * (project_save alone: a new project stays new; up R1 fix) */
        int slot = atoi(a) - 1;
        if (slot < 0 || slot >= NPROJ || project_save(slot) != 0) {
            printf("projput: slot %s not saved\n", a);
            exit(2);
        }
        proj_slot = (uint8_t)slot;
        ui.dirty = 0;
    }
    else if (!strcmp(cmd, "projsave")) {           /* projsave SLOT [NAME]: saved into slot 1..3 (as SAVE there) */
        int slot = atoi(a) - 1;
        if (slot < 0 || slot >= NPROJ) {
            printf("projsave: no slot %s\n", a);
            exit(2);
        }
        if (*b) {
            memset(proj.name, 0, sizeof proj.name);
            for (int i = 0; b[i] && i < NAME_LEN; i++)
                proj.name[i] = b[i] == '_' ? ' ' : b[i];
        }
        if (save_project(slot) != 0) {
            printf("projsave: slot %s not saved\n", a);
            exit(2);
        }
        printf("projsave: slot %d \"%.*s\", %d %% of the slot\n", slot + 1, NAME_LEN, proj.name, project_mem_pct());
    }
    else if (!strcmp(cmd, "cores"))
        plat_cpu2_set(atoi(a));
    else
        return 0;
    return 1;
}

void app_speak_dump(void) { speak_dump(); }
void app_host_reboot(void) { memset(&proj, 0, sizeof proj); slot_known = 0; }   /* what RAM forgets (the flash keeps the rest) */
int app_host_fails(void)
{
    if (msg_too_wide)                               /* a hint row or a message that did not fit at its size (pages.c) */
        printf("HINTS: %d too wide\n", msg_too_wide);
    host_fails += msg_too_wide != 0;
#ifdef GFX_AUDIT
    if (ga_findings)                                /* the layout audit (gfx_loom.c): labels must not clip, touch or overlap */
        printf("LAYOUT: %u findings\n", (unsigned)ga_findings);
    return host_fails + (ga_findings != 0);
#else
    return host_fails;
#endif
}
#ifdef GFX_AUDIT
static const char *gfx_audit_where(void)          /* the layout audit's "where": the page and the track */
{
    static char w[64];
    snprintf(w, sizeof w, "%s, track %d", ui_page_name(), (int)proj.trk_sel + 1);
    return w;
}
#endif
