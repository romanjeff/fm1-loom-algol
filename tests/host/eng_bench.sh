#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# An engine's cost on the host, a preset at a time (tests/host/eng_bench.c): the full voice path and the engine alone.
#   tests/host/eng_bench.sh [engine ...]      (default: knit rayon jacquard)
#   tests/host/eng_bench.sh photo             (PhotoSynthesis' shutter and flash: instructions a sample a sounding voice,
#                                              drumline_test's t_photo_cost in the photo-live build, against sample
#                                              voices; Fiber Art's t_fiber_cost with it; ps P10: the whole 256-block,
#                                              as the song's worst block is measured: the kit PhotoSynth at
#                                              t_photo_stress's density, against the default kit and the song's
#                                              99,460 as a diagnostic, and t_photo_stress's lines; ps P10b: the
#                                              photo CPU gate, a BeatNick song scene per style on the song-live
#                                              simulator, tests/host/photo_song_bench.py: the kit PhotoSynth on track 1
#                                              against the default kit, the worst total load; ps P10c: a
#                                              STOP (over 92 % or a guard steal) exits 1)
#   tests/host/eng_bench.sh fiber             (the kit engine's Fiber Art pack: a block's cost with 8 held sewing voices
#                                              against sample voices and a busy kit, two kits at 300 BPM: drumline_test's
#                                              t_fiber_cost and t_fiber_stress, the live build; the unit's: perf_read.py)
#   tests/host/eng_bench.sh seq               (the sequencer's cost a 256-frame block, song machine plan Task 20: the four
#                                              machine players at 2x, tests/host/seqbench_machine.xy, against four Stars
#                                              tracks at 2x, seqbench_stars.xy, on the Deep Hauser song simulator with
#                                              the seq/* final_os units as the firmware's IR route builds them (every o2
#                                              unit through ir_pass, as build.py does), at -O2 (the every-build config:
#                                              all o2 units through ir_pass at -O2) and at level-only -Os (Deep Hauser's
#                                              final_os units, tests/host/seq_lvl_host.py; builds/deephauser.toml).
#                                              Since sm S1b these figures are not comparable with earlier ones, which
#                                              put seq.c alone through the IR route (82,397 then; 99,460 now). [HOST]: x86
#                                              instructions from the CPU's counter (app/host.c seqblocks: Linux, macOS),
#                                              the FM-1's ticks at LOOM_WORK_K; the unit's figure: perf_read.py's seq.
#                                              seqblocks is the sequencer alone (its notes to counters); then the -O2
#                                              simulator plays seqbench_machine.xy with the engine (LOOM_WORK=2
#                                              LOOM_WORK_HW=1: each block's stages from the CPU's counter): PR_SEQ with
#                                              PR_NOTE and the look-ahead queue, as the FM-1's seq stage. k is a macOS
#                                              ARM64 / DSP calibration: the % are an order of magnitude, the ratios hold.
#                                              Leaves app/build/host/loom_host as the -O2 one; logs in build/host/seqbench_*)
#   tests/host/eng_bench.sh fugue             (fugue Task 6: the same blocks on the Deep Hauser FUGUE simulator, F0's
#                                              config, and Jacquard and Voile since up R1 (its package's list):
#                                              LOOM_MODS=jacquard,voile,song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1
#                                              LOOM_PACKS=fiber, the seq/* final_os units through seq_lvl_host.py at -Os
#                                              and -O2: seqbench_machine.xy (the song's, in this build), then the cases
#                                              fugue (seqbench_fugue.xy), fugue_edit (seqbench_fugue_edit.xy) and the line
#                                              (seqbench_fugue_line.xy: a transport start and a scene changed at a line,
#                                              T5b's bar built whole there; T6b: SCENE_NOW mid-bar too, and the file's
#                                              runs reported as the CPU gate's cases: start_new, start_cur, scene_line,
#                                              scene_now; with machine, steady, edits. T6 fix 1, gate cases too: cancel
#                                              and switch, seqbench_fugue_cue.xy, a cue cancelled or switched after the
#                                              cue lane began; voice, seqbench_fugue_voice.xy, a voice added or dropped
#                                              mid-bar; ext, seqbench_fugue_ext.xy, an external clock steady and with
#                                              tempo jumps up to 300 BPM, and its like-for-like ratio to m_ext, the song
#                                              machine's players under the same pulses, seqbench_machine_ext.xy; T6c,
#                                              gated too: compose, seqbench_fugue_compose.xy, a compose cue into another
#                                              key at sixteenth M (ruling (e): a late one restarts bar 0, R1); T6c fix
#                                              1, gated: ext_ccue, seqbench_fugue_late.xy, that cue under an external
#                                              clock already running (late, at sixteenths 16 and 28-32); the
#                                              diagnostics, not gated: extfast, jumps to 500 BPM, against m_extfast;
#                                              csong, a song of the two compose scenes, the song read ahead; T6c fix 1,
#                                              seqbench_fugue_late.xy's cases: cnow, a compose SCENE_NOW into another
#                                              key late in the bar (8, 12-15, and after a cue), and cedit, a same-key
#                                              compose cue at 3 with an edit (a voice's BUSY) at 12 or 14, against the
#                                              edit alone and a new-key cue: both gated from T6d (the controller's F1
#                                              and F2); extcue, the external clock switched on with a new-key cue at
#                                              the line, a diagnostic (a known limit: Task 16 notes it)); Task 7,
#                                              gated: seqbench_fugue_cycle.xy, the development cycle: cyc_start (its
#                                              first bar built and played), episode (the episodes and middle entries
#                                              to the pedal), cadence (the final entry, the cadence, slot 8), dacapo
#                                              (the toss: slot 8's end and the exposition after a da capo, or cycle
#                                              2), THEME 1 and 2, Strictness 100 and 70. T7 fix 1, gated:
#                                              song_edit, seqbench_fugue_song.xy, song mode with the two compose
#                                              scenes a bar each in two keys and a BUSY edit at the last sixteenths
#                                              before a line (the review's finding 5). T7d, gated:
#                                              late_walk, seqbench_fugue_walk.xy, a fugue 20,000 to 60,000 bars on
#                                              (sbev j) with the KEY turned late in a bar (sbev K): the new score's
#                                              walk from bar 0 meets a line (the re-review's Minor).
#                                              Task 8, gated: seqbench_fugue_t8.xy, orn_e60
#                                              (entropy 60 on every voice at Strictness 100: the ornaments' checks),
#                                              busy_hi (BUSY high on all four voices), s16_cyc (an S16-redrawn cycle
#                                              at entropy 100: its start and its bars). T8 fix 1, gated: orn_s30
#                                              (Strictness 30, entropy 100 and BUSY high on every voice: the
#                                              ornaments' worst, the themes ornamented too). T8 fix 3,
#                                              gated: cyc_m1, cyc_m6, t8_m1, t8_m6, seqbench_fugue_cycle_m1.xy and
#                                              the others: the cycle's and Task 8's files in natural (1) and harmonic
#                                              minor (6), each file's runs one case (the accidentals' checks).
#                                              Task 12, gated: fugue_dev (seqbench_fugue_dev.xy: the keep-theme
#                                              development scene a black key makes, cued at sixteenths 3, 8, 14), devnew
#                                              (a development scene with another theme, cued so) and newtheme (NEW THEME
#                                              at those sixteenths); a tree without the file, without them. T12 fix
#                                              (I-1): each case also after the bar's last sixteenth's tick (c16, sbev
#                                              32: the cue lane has no sixteenth; the main loop's score made ahead,
#                                              fugue_glue.c fug_take, keeps the subject out of that line).
#                                              fg T13 fix (M4), gated: bake (seqbench_fugue_bake.xy: cycle_m1's eight
#                                              scenes at 300 BPM, BAKE FUGUE armed at sixteenth 4, its window recorded
#                                              and landed inside the count); a tree without the file, without it.
#                                              fg T14 fix (m1): sbev B and Q:3 fail the case when the bake does not
#                                              arm or land. Fugue Task 15, the final numbers [HOST] (the T14 fix gate,
#                                              9a071b3; Task 15 changes no seq/ or fugue code): 32 gated cases, the
#                                              worst bake 117,231 (1.179x the reference 99,460), cyc_m1 116,862
#                                              (1.175x), fugue_dev 112,951 (1.136x), devnew 109,987 (1.106x),
#                                              newtheme 105,869 (1.064x); the song's worst block 99,469 at -Os,
#                                              99,134 at -O2. On the unit: MEASURED-LATER (perf_read, Task 16).
#                                              Each case's worst block against FG_REF (the
#                                              plan's reference: the song's worst block, eng_bench.sh seq at the fugue's
#                                              Task 1 base; unset: this build's seqbench_machine) and the 1.2x trigger
#                                              (a line "TRIGGER": the plan's CPU stop; the script still exits 0, as a
#                                              measurement). fugue.c and fugue_glue.c are app.c's here (host -O2), -Oz in
#                                              the firmware. Logs in build/host/fgbench_*)
set -eu
cd "$(dirname "$0")/../.."
if [ "${1:-}" = fugue ]; then
    mkdir -p build/host
    for lvl in Os O2; do
        LOOM_MODS=jacquard,voile,song,fugue LOOM_SONG_LIVE=1 LOOM_FUGUE_LIVE=1 LOOM_PACKS=fiber "${PYTHON:-python3}" tests/host/seq_lvl_host.py $lvl \
            > build/host/fgbench_build_$lvl.log 2>&1 || { tail -20 build/host/fgbench_build_$lvl.log; exit 1; }
        cp app/build/host/loom_host build/host/fgbench_$lvl
        for k in machine fugue fugue_edit fugue_line fugue_cue fugue_voice fugue_ext machine_ext fugue_compose fugue_late                  fugue_cycle fugue_song fugue_walk fugue_t8 fugue_cycle_m1 fugue_cycle_m6 fugue_t8_m1 fugue_t8_m6 \
                 $([ -f tests/host/seqbench_fugue_dev.xy ] && echo fugue_dev) $([ -f tests/host/seqbench_fugue_bake.xy ] && echo fugue_bake); do
            rm -rf build/host/fgbench_out && mkdir -p build/host/fgbench_out
            x=tests/host/seqbench_$k.xy
            case $k in machine*)                     # (fugue Task 9a: this build's page 1 offers fugue between compose and
                # song, so the song machine's scripts enter song by its write, past the encoder, with the seeds KNOB 1
                # gives scene 1 there: the same pattern store, pinned; the song simulator's runs, below, keep KNOB 1)
                x=build/host/fgbench_$k.xy
                sed '/^turn K1 1$/c\
modeset 2\
machset 1 1 seed 3634\
machset 1 2 seed 58726\
machset 1 3 seed 57813\
machset 1 4 seed 51519\
wait 1\
expect patshash f5f8e11f' tests/host/seqbench_$k.xy > $x ;;
            esac
            build/host/fgbench_$lvl $x build/host/fgbench_out > build/host/fgbench_${k}_$lvl.log 2>&1 ||
                { grep -m5 "FAIL\|seqblocks:" build/host/fgbench_${k}_$lvl.log; echo "FAIL seqbench_$k ($lvl)"; exit 1; }
            ! grep -q '^[[:space:]]*FAIL' build/host/fgbench_${k}_$lvl.log || { grep -m5 FAIL build/host/fgbench_${k}_$lvl.log; exit 1; }
            grep -q '^seqblocks \[HOST\]' build/host/fgbench_${k}_$lvl.log || { echo "FAIL seqbench_$k ($lvl): no seqblocks"; exit 1; }
        done
        eval "given=\${FG_REF_$lvl:-}"               # (FG_REF_Os, FG_REF_O2: the reference at each level)
        ref=${given:-$(awk '/^seqblocks \[HOST\]/ { for (i = 1; i < NF; i++) if ($i == "worst" && $(i + 1) + 0 > w) w = $(i + 1) + 0 }
                             END { printf "%.0f", w }' build/host/fgbench_machine_$lvl.log)}
        echo "== [HOST] fugue simulator, seq/* final_os units $lvl ($(grep -m1 'seq_lvl_host:' build/host/fgbench_build_$lvl.log | sed 's/.*then //')); reference $ref (${given:+FG_REF_$lvl }${given:-seqbench_machine in this build})"
        # (fugue T6b: the CPU gate's cases, the line file's split by label: a start with a new score, a start with the
        # score current, a scene changed at the line, SCENE_NOW mid-bar; "TRIGGER" a gate case over 1.2x. T6 fix 1:
        # cancel, switch, voice and ext gate cases too; m_ext, m_extfast the like-for-like references; "diagnostic"
        # the cases not gated: g gate, d diagnostic, - neither)
        for c in machine:machine:.:- steady:fugue:.:g edits:fugue_edit:.:g \
                 start_new:fugue_line:'^fg[.]start[0-9]*[.]newscore':g start_cur:fugue_line:'^fg[.]start[0-9]*[.]score':g \
                 scene_line:fugue_line:'^fg[.]scene':g scene_now:fugue_line:'^fg[.]now':g \
                 cancel:fugue_cue:'^fg[.]cancel':g switch:fugue_cue:'^fg[.]switch':g voice:fugue_voice:.:g \
                 ext:fugue_ext:'^fg[.]ext[.]':g m_ext:machine_ext:'^m[.]ext[.]':- \
                 extfast:fugue_ext:'^fg[.]extfast[.]':d m_extfast:machine_ext:'^m[.]extfast[.]':- \
                 compose:fugue_compose:'^fg[.]ccue':g csong:fugue_compose:'^fg[.]csong':d \
                 ext_ccue:fugue_late:'^fg[.]extrun[.]':g cnow:fugue_late:'^fg[.]cnow[.]':g \
                 cedit:fugue_late:'^fg[.]cedit[.]':g extcue:fugue_late:'^fg[.]extcue[.]':d                  cyc_start:fugue_cycle:'^fg[.]cyc[.]start[.]':g episode:fugue_cycle:'^fg[.]cyc[.]episode[.]':g                  cadence:fugue_cycle:'^fg[.]cyc[.]cadence[.]':g dacapo:fugue_cycle:'^fg[.]cyc[.]dacapo[.]':g                  song_edit:fugue_song:'^fg[.]sedit[.]':g late_walk:fugue_walk:'^fg[.]walk[.]':g \
                 orn_e60:fugue_t8:'^fg[.]t8[.]e60[.]':g busy_hi:fugue_t8:'^fg[.]t8[.]busy[.]':g \
                 s16_cyc:fugue_t8:'^fg[.]t8[.]s16[.]':g orn_s30:fugue_t8:'^fg[.]t8[.]s30[.]':g \
                 cyc_m1:fugue_cycle_m1:.:g cyc_m6:fugue_cycle_m6:.:g t8_m1:fugue_t8_m1:.:g t8_m6:fugue_t8_m6:.:g \
                 $([ -f tests/host/seqbench_fugue_dev.xy ] && echo "fugue_dev:fugue_dev:^fg[.]dev[.]:g devnew:fugue_dev:^fg[.]devnew[.]:g newtheme:fugue_dev:^fg[.]newtheme[.]:g") \
                 $([ -f tests/host/seqbench_fugue_bake.xy ] && echo "bake:fugue_bake:.:g"); do
            n=${c%%:*}; r=${c#*:}; k=${r%%:*}; r=${r#*:}; pat=${r%:*}; g=${r##*:}
            awk -v k=$n -v pat="$pat" -v ref=$ref -v g=$g '/^seqblocks \[HOST\]/ && $3 ~ pat { for (i = 1; i < NF; i++) { if ($i == "mean") { m += $(i + 1); n++ }
                     if ($i == "worst" && $(i + 1) + 0 > w) { w = $(i + 1) + 0; wp = $3 " " $(i + 5) " " $(i + 6) " " $(i + 7) " " $(i + 8) } } }
                 END { printf "  %-10s %2d runs: mean %.0f, worst %.0f (%.3fx the reference) in %s%s%s\n", k, n, n ? m / n : 0, w,
                       w / ref, wp, (g == "d" ? "  (diagnostic)" : ""), (g == "g" && w > 1.2 * ref ? "  TRIGGER: over 1.2x" : "") }' \
                build/host/fgbench_${k}_$lvl.log
        done
        for p in ext:'^fg[.]ext[.]':'^m[.]ext[.]' extfast:'^fg[.]extfast[.]':'^m[.]extfast[.]'; do   # (like for like)
            n=${p%%:*}; r=${p#*:}; fp=${r%%:*}; mp=${r#*:}
            awk -v n=$n -v fp="$fp" -v mp="$mp" 'FNR == 1 { f++ }
                 /^seqblocks \[HOST\]/ { for (i = 1; i < NF; i++) if ($i == "worst") {
                     if (f == 1 && $3 ~ fp && $(i + 1) + 0 > a) a = $(i + 1) + 0
                     if (f == 2 && $3 ~ mp && $(i + 1) + 0 > b) b = $(i + 1) + 0 } }
                 END { printf "  %-10s like for like: the fugue %.0f against the song machine %.0f under the same clock: %.3fx\n",
                       n, a, b, b ? a / b : 0 }' build/host/fgbench_fugue_ext_$lvl.log build/host/fgbench_machine_ext_$lvl.log
        done
        for k in fugue fugue_edit fugue_line fugue_cue fugue_voice fugue_ext fugue_compose fugue_late fugue_cycle fugue_song fugue_walk fugue_t8 \
                 fugue_cycle_m1 fugue_cycle_m6 fugue_t8_m1 fugue_t8_m6 $([ -f tests/host/seqbench_fugue_dev.xy ] && echo fugue_dev) \
                 $([ -f tests/host/seqbench_fugue_bake.xy ] && echo fugue_bake); do   # (each run's worst, the dearest first)
            awk '/^seqblocks \[HOST\]/ { for (i = 1; i < NF; i++) if ($i == "worst") print $(i + 1), $3, $(i + 5), $(i + 6), $(i + 7), $(i + 8) }' \
                build/host/fgbench_${k}_$lvl.log | sort -n -r | head -4 | sed "s/^/    $k: /"
        done
    done
    exit 0
fi
mkdir -p build/gen && "${PYTHON:-python3}" tools/gen_mods.py build/gen/mods.h   # (the build's modules, synth.h: tools/mods.py, from the environment)
if [ "${1:-}" = seq ]; then
    mkdir -p build/host
    for lvl in Os O2; do                         # (O2 last: the simulator left in app/build/host is the seq/* units at -O2)
        LOOM_MODS=song LOOM_SONG_LIVE=1 LOOM_PACKS=fiber "${PYTHON:-python3}" tests/host/seq_lvl_host.py $lvl \
            > build/host/seqbench_build_$lvl.log 2>&1 || { tail -20 build/host/seqbench_build_$lvl.log; exit 1; }
        cp app/build/host/loom_host build/host/seqbench_$lvl
        for k in machine stars $([ -f tests/host/seqbench_machine_ext.xy ] && echo machine_ext); do   # (T6 fix 1: the
            # song machine under an external clock too, the fugue's finding 4's reference; a tree without it, without)
            rm -rf build/host/seqbench_out && mkdir -p build/host/seqbench_out
            build/host/seqbench_$lvl tests/host/seqbench_$k.xy build/host/seqbench_out > build/host/seqbench_${k}_$lvl.log 2>&1 ||
                { grep -m5 "FAIL\|seqblocks:" build/host/seqbench_${k}_$lvl.log; echo "FAIL seqbench_$k ($lvl)"; exit 1; }
            ! grep -q '^[[:space:]]*FAIL' build/host/seqbench_${k}_$lvl.log || { grep -m5 FAIL build/host/seqbench_${k}_$lvl.log; exit 1; }
            echo "== [HOST] $k, seq/* final_os units $lvl ($(grep -m1 'seq_lvl_host:' build/host/seqbench_build_$lvl.log | sed 's/.*then //'))"
            grep '^seqblocks' build/host/seqbench_${k}_$lvl.log | sed 's/^/  /'
            awk '/^seqblocks \[HOST\]/ { for (i = 1; i < NF; i++) { if ($i == "mean") { m += $(i + 1); n++ }
                     if ($i == "worst" && $(i + 1) + 0 > w) { w = $(i + 1) + 0; wp = $(i + 2) " " $(i + 3) " in " $3 " " $(i + 4) " " $(i + 5) " " $(i + 6) " " $(i + 7) " " $(i + 8) } } }
                 END { printf "  all %d runs: the mean block %.0f instructions, the worst %.0f %s\n", n, m / n, w, wp }' \
                build/host/seqbench_${k}_$lvl.log
        done
    done
    # the sink path: PR_SEQ as the engine counts it (engine.c engine_render: seq_keys_live, the look-ahead record into
    # the queue and its replay to the engine, PR_NOTE inside; the window also holds drain() and the tempo calls), each
    # block (host.c's work log: s load c1 voices step_tick, then seq synth0 synth1 drum fx mst mix prep note out step
    # comp locks notes fire fxj). The effects' job is started in that window: the host runs core 2's jobs inline, the
    # FM-1 on core 2 beside it, so the host's seq less fxj is the FM-1's like
    rm -rf build/host/seqbench_out && mkdir -p build/host/seqbench_out
    LOOM_WORK=2 LOOM_WORK_HW=1 LOOM_WORK_LOG=build/host/seqbench_work.log build/host/seqbench_O2 \
        tests/host/seqbench_machine.xy build/host/seqbench_out > build/host/seqbench_machine_work.log 2>&1 ||
        { echo "FAIL seqbench_machine (work log)"; exit 1; }
    ! grep -q '^[[:space:]]*FAIL' build/host/seqbench_machine_work.log ||
        { grep -m5 FAIL build/host/seqbench_machine_work.log; exit 1; }
    echo "== [HOST] machine, seq.c O2, the engine's PR_SEQ less the inline FX job (PR_NOTE and the look-ahead queue in)"
    awk '$6 > 0 { d = $6 - $21; n++; m += d; if (d > w) { w = d; wn = $14; wt = $5 } }
         $2 > s { s = $2; ss = $6 - $21; st = $5 }
         END { f = "  %d blocks: mean %.2f %% of a block, max %.1f %% (PR_NOTE %.1f of it) at step_tick %d;"
               printf f " the slowest block (load %.1f %%) has %.1f %% at step_tick %d\n", n, m / n, w, wn, wt, s, ss, st }' \
        build/host/seqbench_work.log
    awk '$6 > 0 { print $6 - $21, $5 }' build/host/seqbench_work.log | sort -n -r | head -8 |
        awk '{ printf "%s%.1f@%d", (NR > 1 ? " " : "  the dearest (%, step_tick): "), $1, $2 } END { print "" }'
    exit 0
fi
if [ "${1:-}" = fiber ]; then
    sh tests/host/drumline_test.sh | grep -E "cost|t_fiber_stress|FAIL"
    exit 0
fi
if [ "${1:-}" = photo ]; then                    # (ps P4: the shutter's and the flash's cost a sample a voice, the photo-live
                                                 # build's t_photo_cost; Fiber Art's t_fiber_cost beside it, its 2.1x gate)
    sh tests/host/drumline_test.sh | grep -E "cost|t_photo_stress|FAIL"
    # ps P10b: the photo CPU gate, a BeatNick song scene in each style on the engine bench (tests/host/photo_song_bench.py:
    # the kit PhotoSynth on track 1, the worst total load; ps P10c: STOP over 92 % or on a guard steal; the rise over the
    # default kit and the style's kit printed), on
    # the simulator built as BeatNick with the song machine and the photo pack live. Leaves app/build/host/loom_host as
    # that one; its runs in build/host/photo_song/
    mkdir -p build/host
    LOOM_MODS=jacquard,voile,song LOOM_SONG_LIVE=1 LOOM_PACKS=photo LOOM_PHOTO_LIVE=1 sh build.sh --host > build/host/photo_song_build.log 2>&1 ||
        { tail -20 build/host/photo_song_build.log; echo "FAIL photo song simulator build"; exit 1; }
    cp app/build/host/loom_host build/host/photo_song_host
    rm -rf build/host/photo_song
    "${PYTHON:-python3}" tests/host/photo_song_bench.py build/host/photo_song_host build/host/photo_song
    exit $?
fi
PY="${PYTHON:-python3}"
mkdir -p build/gen build/host
[ -f build/gen/wavetables.h ] || "$PY" tools/gen_wavetables.py build/gen/wavetables.h
[ -f build/gen/samples.h ] || "$PY" tools/gen_samples.py build/gen/samples.h >/dev/null
"$PY" tools/gen_packs.py build/gen/packs.h   # (the sound packs, drumline.h: tools/packs.py, from the environment)
"$PY" tools/gen_presets.py build/gen/presets.h
${CC:-cc} -O2 -ffp-contract=off -std=gnu99 -Wall -Wextra -Wdouble-promotion -Werror -Wno-unused-function \
    -DPLAT_HOST -Iapp/dsp -Ibase/include -Ibuild/gen \
    ${BENCH_FLAGS:-} -o build/host/eng_bench tests/host/eng_bench.c app/dsp/drumline.c app/dsp/d909.c app/dsp/digisophie.c app/dsp/sample.c \
    app/dsp/pack.c app/dsp/pack_fiber.c app/dsp/pack_kit.c app/dsp/pack_photo.c app/dsp/bass303.c
build/host/eng_bench "$@"
