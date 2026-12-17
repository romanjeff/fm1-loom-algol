/* SPDX-License-Identifier: GPL-3.0-only */
/* The cost model's inputs, shared by con_spin_model.c (which derives CON_SPIN_MAX_*) and con_spin_test.c (which pins them
 * against tests/fixtures/con_spin_inputs.txt, so an input cannot change without the fixture changing). Host only.
 * Every one is the LOOM-8 author's figure or an estimate: [MEASURED-LATER: v0.8 plan-time model]. */
#ifndef CON_SPIN_INPUTS_H
#define CON_SPIN_INPUTS_H
#define SAMPLE_RATE 44100.0
#define BLOCK_FRAMES 256.0
#define BPM_WORST 300.0
#define CORE_MHZ 320.0                 /* unknown: 320 or 360 */
#define NOTE_CYCLES 27000.0            /* a synth note-on: the author's figure */
#define HIT_FACTOR 3.0                 /* a drum trigger against a note-on (host.c LOAD_HIT 4.5 / LOAD_NOTE 1.5) */
#define TICK_CYCLES 842.0              /* one track-tick, nominal busy (seq-port/constellation/cost_model.txt) */
#define TICK_COLD 2.0                  /* instruction cache: between warm (1) and cold (4) */
#define BUDGET_PCT 8.0                 /* 100 minus pop's busiest v0.8 block with look-ahead (92 %): owner decision N18 */
#define CON_SPIN_INPUTS_LINE "budget_pct=%.1f hit_factor=%.1f block_frames=%.0f bpm=%.0f core_mhz=%.0f note_cycles=%.0f tick_cycles=%.0f tick_cold=%.1f"
#define CON_SPIN_INPUTS_ARGS BUDGET_PCT, HIT_FACTOR, BLOCK_FRAMES, BPM_WORST, CORE_MHZ, NOTE_CYCLES, TICK_CYCLES, TICK_COLD
#endif
