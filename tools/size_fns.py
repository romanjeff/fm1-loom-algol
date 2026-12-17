#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Build the unity build's main-loop code for size (fm1-base's tools/build.py runs it: app/fm1.toml ir_pass): the
functions defined in SIZE_FILES (the UI, the pages, the drawing, the stores, the update, the backup, the screen
reader) get LLVM's `minsize` (about -Oz) while the rest of fm1-base's device/unity.c (the audio and timer
interrupts, the engine glue, USB, MIDI, libc) keeps the unity build's level: -Os, or -Oz under fm1.toml's
unity_opt = "z" (LOOM-8's since fm1-base 2e96d84: there the interrupt-reachable code builds at -Oz as well).
The idea is Melodee's (github.com/keremimo/melodee, tools/size_fns.py): the JieLi clang has no `#pragma clang attribute`, so the build compiles unity.c to LLVM IR
without the optimiser, this script adds `minsize` to those definitions, and the IR is then compiled at the unity
level, -Os or -Oz (without the edit the round trip is byte-identical to compiling unity.c directly).

Safety net: nothing an interrupt can reach is marked (under unity_opt "z" this only keeps `minsize` off it: it builds
at -Oz anyway, so the net no longer keeps interrupt code at -Os). The roots are the C bodies of the ISRs
(hal/fm1_isr.S: *_irq), the crash handlers and the second core's code; from them every function and
global they name is followed (a function pointer in a table counts as a call), and whatever is reached
keeps the unity level, whichever file it is in. Functions placed in a section (.ram_text, .c1_text) are left alone.
SIZE_FILES are relative to the repository (the app's, and fm1-base's in base/).

The DSP units (build.py O2_UNITS, built at -O2) name theirs in COLD: what runs once a note, a hit, a step
or a setting change (and the UI's text), never once a sample. The same IR round trip. A few run once a chunk or a
subblock, and their math calls go out of line too (cold_calls, since S2): synth.c's char_coefs (once a chunk a voice)
and synth_prepare (once a chunk a track: the pump), bass303_set and pack.c's glide_d (once a chunk at most); see their
entries. Host cost of S2's out-of-line exps there: +0.37..0.50 % of a 16-voice block (ladder, moving cutoff, pump).
voice_chunk and voice_subblock (once a chunk / SUB = 16 samples a voice) are the unit's -O2 again since up U15d
(upstream b06215d: 16 % and 7 % of a voice's time on the FM-1 built for size), and the engines' set-up they call when a
knob or the pitch moves (eng_prep, each engine's *_prep, eng_init, knit_init) is COLD instead (upstream d11c500).

A unit's static helpers that only its COLD functions call (to a fixed point) are built for size as well, without
noinline (cold_helpers, up U4 from upstream 4cb74bd): never one that HOT's once-a-chunk names reach, nor a SHARED one.

Code built for size computes the same samples: the FPU is single precision only and no fused multiply-add
or reassociation is allowed at any level (-ffp-contract=off); only its speed differs.

The effects' and the master's per-sample code (RAM_DSP, of dsp/fx.c) runs from RAM: in section .c1_text.dsp, which
fm1-base's app.ld keeps in .ram_text's RAM (RAMTEXT, 24 KB; .c1_text*: the second core's RAM code, copied at boot,
inside the PC guard's window, and left out of the check that RAM code calls nothing in the flash: it runs only from the
audio interrupt and the second core's job, never while the flash is off). Out of the XIP cache's way, it leaves the
cache to the synth, the drums and the sequencer (on the FM-1, 2026-10-18: the master as fast either way, the rest
~10 % faster). A direct call does not reach from the XIP window to that RAM (R_PI32V2_LONG_JUMP_23M2: 4 MB) or back,
so the set is closed (RAM_INLINE: what both sides call is inlined into each) and engine.c calls in through a pointer
(DSP_FAR); the linker refuses any call that was missed.

    size_fns.py IN.ll OUT.ll [UNIT]        (XY_SIZE=0: copy unchanged; UNIT: an o2 unit, relative to app/)"""
import os
import re
from collections import Counter
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
SIZE_FILES = ["app/ui.c", "app/pages.c", "app/machpages.c", "app/packpic.c", "app/seq/plpages.c", "app/seq/gen_edit.c", "app/seq/gen_drop.c", "app/project.c", "app/lz.c", "app/samples.c", "app/gfx_loom.c", "app/app.c",
              "app/plat_loom.c", "base/device/panel.c", "base/device/main_fm1.c", "base/device/gfx.c",
              "base/device/storage.c", "base/bsp/chip/ota.c", "base/device/announce.c", "base/device/backup.c"]
# (upstream fm1-loom 76f1601, a4dfb59, 60ef245, beda2f5, taken 2026-11-16 (sm U1a): the sequencer's per-step and per-note
# code, pattern.c's edits and the DSP units' setting-change code built for size; upstream timed them on the FM-1 the
# same within noise. Weave's names (pattern_woven, weave_step, notes_cross) left out: not in this tree; 48f22b6's
# delay_secs / fx_delay_halves in with sm B3)
COLD = {
    "dsp/drumline.c": ["start", "control", "knob", "drumline_hold_keys", "drumline_pk_view", "alloc", "fade_out", "sc_busy", "x_start", "x_layer", "x_glide", "xsvf_set", "sophie_start", "clang_start", "drumline_filter", "drumline_hit", "reso_set", "drumline_init",
                       "dm_step", "dm_from_cc", "drumline_knob", "dec_k", "lp_c", "key_secs",
                       "drumline_choke"],   # (a choke: once a hit; upstream d5149de)
    # (drumline.c: the drum hits' set-ups built for size, 2026-11, timed on the unit (private notes); control,
    # a voice's gains once a chunk, as eng_prep: upstream bd66029)
    "dsp/fx.c": ["fx_derive", "eq_coefs", "fx_filter", "master_set", "master_init", "comp_coefs",
                 "fx_set", "fx_init",
                 "delay_time", "delay_secs", "fx_delay_halves", "color_coefs", "biq_shelf", "fx_clear", "master_clear", "coef_ms", "master_pump_ms",
                 "fx_pick_name", "fx_knob_name"],   # (the FX names: the pages'; upstream 0fe7d3f)
    "dsp/sample.c": ["smp_user_scan", "fact_init", "by_name", "name_is", "smp_fact_known", "smp_bank_crc", "smp_name",
                     "smp_entry", "smp_user_bytes", "smp_user_attach"],   # (the SysEx samples' reads, the boot's; 0fe7d3f)
    "dsp/digisophie.c": ["ds_voice_init"],   # (clang's set-up: once a hit; 0fe7d3f)
    "dsp/d909.c": ["d909_start", "d9_biquad_set", "d9_shape_prep", "d9_env_exp", "d9_exp_small", "pot_exp", "d909_res_ok"],   # (the 909's resource check: the UI's; 0fe7d3f)
    "dsp/bass303.c": ["bass303_set", "bass303_init", "rat_coeffs", "bq_low_shelf", "bq_lowpass", "env_tables", "bass303_note_on", "square_set", "c_expf", "c_exp2f", "c_log2f", "c_sinf",   # (bass303_set: an Acid pot
                     # moved, or an LFO on one, once a chunk at most: Task 18c)
                      "bass303_cutoff_hz", "fixed_init"],   # (the cutoff's Hz: a pot, a text, upstream 0fe7d3f; the shared
                     # tables' set-up, once: d5149de)
    "dsp/bench.c": [],
    "dsp/selftest_dsp.c": [], "seq/selftest_seq.c": [],   # (the device self-test's cases, up U12d: empty unless XY_SELFTEST=1;
                                                            # their code is a test driver's, built at -O2 as it is)
    "dsp/pack_fiber.c": ["fiber_patch", "sew_patch", "snip_patch", "punch_patch", "knit_patch", "fiber_knob_text", "fiber_switch", "semi_of", "snip_hz", "clamp01", "raw"],   # (Fiber Art's models: a hit's patch, a knob's text; sew_band moved to pack_kit.c's pack_band, ps P1)
    "dsp/pack_kit.c": ["pack_band", "pack_rate_text"],   # (the packs' shared knob helpers, ps P1: a hit's band, a knob's text)
    "dsp/pack_photo.c": ["photo_patch", "photo_knob_text", "photo_switch", "shutter_patch", "flash_patch", "clamp01", "raw", "semi_of", "drive_fps", "recharge_s", "vel_oct", "num_text", "adv_patch", "rew_patch", "photo_adv_gap", "adv_clicks", "adv_rate", "rew_turns"],   # (PhotoSynthesis' models, ps P1: built in every build; P4: the shutter's and the flash's recipes, their texts; P5: the advance's and the rewind's, the advance's gaps)
    "dsp/pack.c": ["pk_start", "pk_params", "pk_update", "pk_onset", "pk_view", "pk_last", "pk_fades", "svf_g", "decay16", "rate16", "q16", "pk_release_last", "swing_q", "swing_code", "glide_d", "pk_transpose", "pk_place", "pk_swing_next"],   # (the packs' voice: a note's set-up and its helpers, a hit, the 2 ms fades after one, the picture's read; ps P2: the release's last onset, the swing's share, a hit's transposition; glide_d runs once a chunk while a
    # glide is on its way, never at the target: ~1 % of a voice's chunk then, P4's CPU budget counts it)
    "dsp/synth.c": ["char_coefs", "tp_text_i", "tp_text_par", "tp_info_par", "tp_text", "char_picture",
                    "synth_note_off", "synth_duck_trigger", "synth_all_off", "synth_hold_sound",
                    "sound_default", "synth_init", "eknob_init", "synth_prepare",
                    "hz_text", "ms_text", "organ_bars", "synth_cut",
                    # (up U15d, upstream d11c500: the engines' set-up, when a knob or the pitch moves, a chunk's at
                    # most; b06215d took voice_chunk and voice_subblock, their caller, back to -O2. wt_prep and vo_prep
                    # are Jacquard's and Voile's: MODULE_ONLY. char_coefs is listed above since Task 18c; upstream's
                    # tl/lc/vv/smp/slc preps, bus_prepare and ins_alloc are engines and buses we do not have)
                    "eng_prep", "wt_prep", "rayon_prep", "organ_prep", "knit_prep", "cn_prep", "vo_prep",
                    "eng_init", "knit_init",
                    "ch_lp_hz", "ch_pivot_hz", "ch_alpha", "ch_tape_hz", "ch_smp_hz", "ch_smp_rate", "lfo_hz", "env_seconds",
                    "tp_info", "preset_first"],   # (a knob's range: the pages', synth_prepare's once a chunk a track; the
                    # presets' first: a load; 0fe7d3f)
    # (synth.c's char_coefs, Task 18c: a character's coefficients, made again only when the type, amount or tone moved;
    # with an LFO on the amount that is once a chunk a voice (the ring, the other once-a-chunk case, cut: Task 18d):
    # measured on the host, to be timed on the unit with seq.c's level (private notes). voice_subblock runs once
    # SUB = 16 samples a voice and voice_chunk once a chunk a voice, synth_prepare once a chunk a track (LT_PUMP): since
    # S2 (cold_calls) their exps call fm_expf.cold out of line, +0.37..0.50 % of a 16-voice block on the host with a
    # ladder whose cutoff moves (and the pump); to be timed on the unit with char_coefs, in the next unit A/B)
    "seq/pattern.c": ["patterns_stream_kind", "patterns_migrate", "patterns_upgrade", "gen_defaults", "gen_pack", "gen_unpack", "gen_clamp",
                      "gen_fd", "gen_fd_count", "gen_fd_get", "gen_fd_put",   # (the EXTENDED codec: main loop and hot edits, never per tick; gen_rec_div is per tick)
                      "pattern_init", "patterns_init", "lane_alloc", "lane_clear", "lane_count", "lane_pool_set",
                      "lane_pool_free", "step_clear_locks", "pattern_clear_locks", "step_set_notes",
                      "step_toggle_note", "kit_set", "kit_toggle", "kit_add", "step_hit",   # (the UI's edits, a recording's lanes: upstream 60ef245, 76f1601)
                      "step_has_lock", "step_vel", "kit_first", "lane_pool_get", "lane_find"],   # (the pages', a pool's,
                      # fire_notes' lookups once a step: upstream 0fe7d3f)
    "seq/euclid.c": ["euclid_rhythm", "euclid_gen_pattern", "euclid_combine", "euclid_gen_tiled", "euclid_combine_tiled", "euclid_masks", "euclid_any_enabled",
                     "euclid_bake"],
    "seq/seq.c": ["fire_notes", "key_in", "seq_init", "bar_end", "do_start", "emit_drum", "rec_key_off",
                  "rec_key_on", "restart", "track_reset", "seq_rec_pos", "deg_to_note", "seq_cue_pattern",
                  "arp_stop", "keys_all_off",
                  "seq_bake_arm", "bake_step", "bake_note", "bake_end", "bake_hit", "bake_six", "bake_land",   # (the per-scene bake: once a note, a sixteenth, an arm)
                  "grv_bar", "grv_par", "grv_compile", "grv_init", "grv_family", "grv_post", "grv_ks_on",
                  "bas_par", "bas_compile", "bas_init", "bas_prog", "bas_bar", "bas_plen",   # (the Bass player, song machine live only: MODULE_ONLY; once a bar, a phrase, an edit; its hook's per-position test and its step's call are hot)   # (the Groove player, song machine live only: MODULE_ONLY; once a bar, a phrase, an edit, never a tick)
                  "chd_par", "chd_compile", "chd_init", "chd_bar", "chd_voice", "arp_bake", "chd_call", "chd_sound", "chd_next", "chd_end", "arp_lead_role", "arp_lead_notes", "arp_lead_reg", "arp_chd_top", "mel_build", "mel_fire",   # (the melodic lead, Task 16b: once a bar, a chord change, a step; the Chords player and the arp lead's bake, song machine live only: MODULE_ONLY; once a bar, a change, an edit, a baked note; its step's call too: a few compares a step, -Os keeps it to its size, Task 12 size pass)
                  "gen_snap_read", "seq_gen_snap", "seq_neb_snap", "gen_neb_load", "gen_neb_drone", "gen_neb_strike", "seq_neb_cfg_vcap",   # (the pictures' copies: main loop; Nebula's compile and its drone's: an edit)
                  "seq_bar_go", "scene_read", "jump_set", "arp_fire", "kit_group",
                  "apply_locks", "kit_emit", "step_note", "brain_note", "next_pos", "roll_fire", "step_roll_fire",
                  "kit_lanes", "chord_at", "groove_vel", "fill_hit", "rand_wrap", "midi_on", "fill_collect",
                  "brain_chord_of_root", "fire_off", "add_off", "sounding_off", "grid_index", "loop_release",
                  "brain_set_near_notes", "lane_masks_make", "kit_rec_fresh", "tracks_go", "brain_shift", "arp_off",
                  "bar_len_update",   # (the per-step and per-note code: upstream 76f1601; seq_bar_go, scene_read, jump_set: a4dfb59)
                  "punch_of_key", "seq_start_at", "seq_cue_left", "seq_rec"],   # (the LEDs', the pages', PLAY's, the
                  # recording's: upstream 0fe7d3f)
    "seq/con_tables.c": [],
    "seq/constellation.c": ["con_reset", "con_build_snap", "con_dens_thr", "con_gate_ticks", "con_view", "con_project",
                            "con_spin_rates", "con_params_default", "con_cfg_build", "con_catalog_name",
                            "con_spin_text", "con_tilt_deg"],
    "seq/nebula.c": ["neb_cfg_build", "neb_speed_text", "neb_rate_cap", "neb_base", "neb_reset", "neb_drone_notes",
                     "neb_view", "neb_proj", "neb_halo"],   # (set-up and text: an edit, a start; the picture: main loop)
    "seq/neb_tables.c": [],
    "seq/mach.c": ["mach_clamp", "mach_scene_new", "snd_ref_factory"],   # (the song machine's block: a load, a new scene, a sound's reference)
    "seq/song.c": ["style_family", "style_cell", "style_ratchet", "style_pool", "style_pool_n", "style_pool_pick",   # (the
                   # style tables' readers: once a bar, a change, a scene's sounds)
                   "sg_rng", "sg_progression", "sg_chord_root", "sg_chord_word", "sg_chord_word_at", "sg_transition", "sg_voicing",
                   "sg_bass_tpl", "sg_bass_bar",
                   "sg_groove_bar", "sg_bar_kind", "sg_swing_tick", "sg_phrase_seed", "sg_phrase_family",
                   "fn_chord", "fits", "triad_of", "rel_deg", "pick", "close_voicing", "moved", "sstep", "deg_note",
                   "chord_tone", "choose", "gb_add", "triad_on", "sg_phrase_len", "sg_section",
                   "sg_section_seed", "sg_lead_bar", "lnear", "lpick", "lclash"],   # (the song core: once a progression, a chord, a bar, a
                                                                   # phrase; its helpers too, or -O2 inlines them big)
}
# the two FX slots' and the master's per-sample code, closed under calls (~18 KB; the 24 KB RAMTEXT region holds
# .ram_text's ~3 KB and the second core's loop besides)
# the master's per-sample code (in RAM since 2026-10-18; the effects joined it then and left it 2026-10-23: they run on the
# second core at the block's start, beside the first core's sequencer, where its time hides; their 14 KB went to the
# kit's voices below, the first core's)
RAM_DSP = ["master_process", "color_block"]
RAM_INLINE = ["fx_states", "zero16"]
# and a synth note's start (a drum hit's, with every model's set-up inlined, came to ~15 KB: left out): the code a chord change runs once, cold in the XIP cache when
# it does (on the FM-1, 2026-10-19: the blocks where notes start took twice the others). RAMTEXT is 32 KB for them
# (and some of the kit's voices, until 2026-10-23)
RAM_SETS = {"dsp/fx.c": (RAM_DSP, RAM_INLINE), "dsp/synth.c": (["synth_note_on"], [])}
RAM_UNITS = list(RAM_SETS)
RAM_SECTION = ".c1_text.dsp"
# fastmath.h's out-of-line helpers (static inline: each unit that does not inline a call keeps a copy of its own, a
# cold function built for size never does): one copy for the whole image, linkonce_odr (the linker keeps one). The
# same header, the same flags (-ffp-contract=off at every level): any copy computes the same samples. Hot -O2 code
# still inlines them. A module whose RAM code (a section) names one keeps its own (the RAM code calls nothing in the
# flash: RAM_INLINE's rule)
# (up U2, 2026-11-28: fm_db2lin and fm_floorf, from upstream 3a9b88c's list, through this mechanism. fm_sin_turns left
# out: unity.c's -Oz copy would be the one kept, and synth.c's voice_chunk, the audio path, calls it; shared, voice_chunk
# was compiled again (its whole register allocation moved) and called the -Oz copy. Without it every function the audio
# path runs is instruction for instruction as before. Its 272 B want upstream's .cold/.o2 split, a CPU-affecting task)
SHARED = ["fm_exp2f", "fm_expf", "fm_sin_pi", "fm_log2f", "fm_sinf", "fm_db2lin", "fm_floorf"]
ROOTS = re.compile(r"^(?:\w+_irq|fm1_fault_c|fm1_fatal_common|core2_job)$")
DEF = re.compile(r"^(?:static\s+|inline\s+|const\s+|unsigned\s+|signed\s+|struct\s+\w+\s+|__attribute__\s*\(\(.*?\)\)\s*)*"
                 r"(?:void|int|char|float|uint\d+_t|int\d+_t|size_t|\w+_t)\s*\**\s*([A-Za-z_]\w*)\s*\(", re.M)
IR_DEF = re.compile(r"^define [^\n]*?@\"?([\w.]+)\"?\(", re.M)


ATTRS = re.compile(r"(?:__attribute__\s*\(\(.*?\)\)\s*)+")


def _past_parens(text, at):
    """the index just past the ')' matching the '(' at text[at]"""
    depth = 0
    for j in range(at, len(text)):
        if text[j] == "(":
            depth += 1
        elif text[j] == ")":
            depth -= 1
            if depth == 0:
                return j + 1
    return len(text)


def definitions(text):
    """the names of the functions a C file defines: a signature at column 0 (DEF) whose parameter list is followed,
    past any attributes, by a body ('{'), not by ';' (a declaration)"""
    code = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S)   # (comments out: a '(' in one would count)
    found = []
    for m in DEF.finditer(code):
        tail = code[_past_parens(code, m.end() - 1):][:200].lstrip()
        attrs = ATTRS.match(tail)
        if attrs:
            tail = tail[attrs.end():]
        if tail.startswith("{"):
            found.append(m.group(1))
    return found


def ir_bodies(ir):
    """name -> (header line, body text) of every function defined in the IR; name -> initialiser of every global"""
    funcs, glob = {}, {}
    for m in re.finditer(r"^(define [^\n]*\{)\n(.*?)^\}", ir, re.M | re.S):
        n = IR_DEF.match(m.group(1))
        funcs[n.group(1)] = (m.group(1), m.group(2))
    for m in re.finditer(r"^@\"?([\w.]+)\"? = ([^\n]*)$", ir, re.M):
        glob[m.group(1)] = m.group(2)
    return funcs, glob


def reachable(funcs, glob):
    """everything the interrupt roots name, transitively (functions and globals)"""
    refs = {n: set(re.findall(r"@\"?([\w.]+)", b)) for n, (_, b) in funcs.items()}
    refs.update({n: set(re.findall(r"@\"?([\w.]+)", v)) for n, v in glob.items()})
    todo = [n for n in funcs if ROOTS.match(n)]
    seen = set(todo)
    while todo:
        for r in refs.get(todo.pop(), ()):
            if r not in seen:
                seen.add(r)
                todo.append(r)
    return seen


# the COLD names that run once a chunk or a subblock (the module docstring's cold_calls note): built for size as
# listed, but never a seed of the helper closure, so what they call (synth.c's env_step, glide_to and the models'
# *_chunk; bass303_set's and glide_d's helpers) keeps the unit's -O2 (up U4: upstream 4cb74bd's closure has no such
# set; ours runs these per chunk, so their callees are the audio path). voice_chunk and voice_subblock are no longer
# COLD (up U15d, upstream b06215d: the unit's -O2) but stay here as roots: nothing they reach joins the closure, so the
# models' *_chunk and the helpers the now-COLD preps share with the voice path keep -O2
HOT = {"voice_chunk", "voice_subblock", "synth_prepare", "char_coefs", "bass303_set", "glide_d"}


def address_taken(funcs):
    """every name a function body uses other than as a direct call's callee: its address stored, passed, compared,
    or called through a cast (up U4 fix, U4 review M-2). Such a helper can be called from anywhere the pointer goes
    (a hot path too), so the closure never takes it. A body's @name count less its direct-callee count, per body"""
    out = set()
    for _, b in funcs.values():
        every = Counter(re.findall(r"@\"?([\w.]+)", b))
        direct = Counter(re.findall(r"\b(?:call|invoke)\b[^@\n]*@\"?([\w.]+)\"?\(", b))
        out |= {n for n, k in every.items() if k > direct[n]}
    return out


def cold_helpers(funcs, glob, cold):
    """the unit's static functions that only its COLD ones call (and those only they call, to a fixed point): built for
    size too (up U4, from upstream 4cb74bd). At -O2 such a helper was optimised (unrolled, its own callees inlined)
    before being inlined into its minsize caller, so it came to it expanded. Left out: one a table (a global) names,
    one anything outside the set calls, one placed in a section (RAM code), every SHARED name (linkonce_odr: the
    linker keeps one copy for all the units, so a minsize mark here could become every unit's copy), and HOT: those
    seed nothing, and nothing they reach (through any function, a COLD one too) joins, so it stays as it is"""
    refs = {n: set(re.findall(r"@\"?([\w.]+)", b)) for n, (_, b) in funcs.items()}
    named = {r for v in glob.values() for r in re.findall(r"@\"?([\w.]+)", v)}
    static = {n for n, (h, _) in funcs.items()
              if " internal " in h and " section " not in h and n not in named and n not in SHARED and n not in HOT}
    static -= address_taken(funcs)       # (up U4 fix, U4 review M-2: only a direct call's callee may join)
    below, todo = set(), [n for n in HOT if n in funcs]   # (everything HOT reaches, through any function: a COLD
    while todo:                                           # name's helpers too, when a HOT one calls that name)
        for r in refs[todo.pop()]:
            if r in funcs and r not in below:
                below.add(r)
                todo.append(r)
    static -= below
    cold = {n for n in cold if n in funcs and n not in HOT}
    more = set()
    while True:
        add = {n for n in static - cold - more
               if (by := {c for c, r in refs.items() if n in r and c != n}) and by <= cold | more}
        if not add:
            return more
        more |= add


def ram_place(ir, names, inl, groups, made):
    """the named definitions into section .ram_dsp; the inl ones, and whatever else this file defines that
    the placed ones call, always inlined (a group of their own), so the placed code calls only itself"""
    extra = {}
    funcs = ir_bodies(ir)[0]
    todo = [n for n in names if n in funcs]
    inl = set(inl)
    while todo:
        for c in re.findall(r"call [^@\n]*@\"?([\w.]+)\"?\(", funcs[todo.pop()][1]):
            if c in funcs and c not in names and c not in inl and not c.startswith("llvm."):
                inl.add(c)
                todo.append(c)

    def place(m):
        line = m.group(0)
        n = IR_DEF.match(line).group(1)
        if n in inl:
            g = re.search(r" #(\d+) ", line).group(1)
            if g not in extra:
                extra[g] = 1 + max([int(x) for x in groups] + list(made.values()) + list(extra.values()))
            line = line.replace(f" #{g} ", f" #{extra[g]} ", 1)
        if n in names and " section " not in line:
            line = line[:-1].rstrip() + ' section "' + RAM_SECTION + '" {'
        return line
    ir = re.sub(r"^define [^\n]* #\d+ [^\n]*\{$", place, ir, flags=re.M)
    back = {str(v): k for k, v in made.items()}  # (a cold helper's new group: its attributes come later; its old ones)
    for g, new in extra.items():
        src = groups[back.get(g, g)]
        src = " ".join(a for a in src.split() if a not in ("noinline", "minsize", "optnone", "inlinehint"))
        ir += f"\nattributes #{new} = {{ alwaysinline {src} }}\n"
    return ir


def share(ir):
    """SHARED's internal definitions made linkonce_odr (one copy kept at the link), unless a function in a section
    (RAM code) calls one"""
    funcs = ir_bodies(ir)[0]
    todo = [n for n, (head, _) in funcs.items() if " section " in head]
    ram = set(todo)                   # (what the RAM code names, transitively: ram_place inlines it all into it)
    while todo:
        for r in re.findall(r"@\"?([\w.]+)", funcs[todo.pop()][1]):
            if r in funcs and r not in ram:
                ram.add(r)
                todo.append(r)
    for n in SHARED:
        if n in funcs and n not in ram:
            ir = re.sub(r"^define internal (\w+ @" + re.escape(n) + r"\()", r"define linkonce_odr hidden \1", ir,
                        count=1, flags=re.M)
    return ir

# the math COLD code calls out of line (a call-site noinline): even minsize code inlines fastmath.h's exps at -O2's final
# step (fx_derive held 13 copies of fm_exp2f), so each cold call takes the one shared copy (SHARED: linkonce_odr) instead
# (no environment override: S2's XY_COLD_MATH knob let a stray setting change the image silently; S2 fix 1)
COLD_MATH = list(SHARED)


def cold_calls(ir, pick, groups):
    """the calls from the picked (cold) definitions to COLD_MATH made noinline call sites (a group of their own: the
    old call-site attributes plus noinline). A callee ram_place made alwaysinline (the RAM code's closure: fx.c's
    fm_exp2f, synth.c's fm_expf) would be inlined anyway: the cold calls go to a copy of it, NAME.cold, built as
    before ram_place (one copy a unit, the RAM code keeps its inlined ones)"""
    if not COLD_MATH:
        return ir, 0
    funcs = ir_bodies(ir)[0]
    agroups = dict(re.findall(r"^attributes #(\d+) = \{ (.*) \}$", ir, re.M))
    nxt = 1 + max([int(x) for x in agroups] or [0])
    made, count, clone = {}, 0, {}
    for n in COLD_MATH:
        if n in funcs:
            g = re.search(r" #(\d+) ", funcs[n][0]).group(1)
            if "alwaysinline" in agroups[g].split():
                clone[n] = None
    call = re.compile(r"^(\s*(?:%[\w.]+ = )?(?:tail )?call [^@\n]*@)(" + "|".join(map(re.escape, COLD_MATH)) +
                      r")(\([^\n]*?\))(?: #(\d+))?$", re.M)

    def one(c):
        nonlocal nxt, count
        g = c.group(4) or ""
        if g not in made:
            made[g] = nxt
            nxt += 1
        count += 1
        name = c.group(2)
        if name in clone:
            clone[name] = 1
            name += ".cold"
        return f"{c.group(1)}{name}{c.group(3)} #{made[g]}"

    def body(m):
        n = IR_DEF.match(m.group(1)).group(1)
        g = re.search(r" #(\d+) ", m.group(1))
        if n not in pick or " section " in m.group(1) or (g and "alwaysinline" in agroups[g.group(1)].split()):
            return m.group(0)             # (RAM code, and what ram_place inlines into it, calls nothing in the flash)
        return m.group(1) + "\n" + call.sub(one, m.group(2)) + "}"
    ir = re.sub(r"^(define [^\n]*\{)\n(.*?)^\}", body, ir, flags=re.M | re.S)
    for g, new in made.items():
        old = groups.get(g, "") if g else ""
        ir += f"\nattributes #{new} = {{ noinline {old} }}\n"
    for n, used in clone.items():
        if not used:
            continue
        head, b = funcs[n]
        g = re.search(r" #(\d+) ", head).group(1)
        a = " ".join(x for x in agroups[g].split() if x not in ("alwaysinline", "inlinehint"))
        head = head.replace(f"@{n}(", f"@{n}.cold(", 1).replace(f" #{g} ", f" #{nxt} ", 1)
        ir += f"\n{head}\n{b}}}\n\nattributes #{nxt} = {{ noinline {a} }}\n"
        nxt += 1
    return ir, count

# COLD names a build without their module does not define (#if MOD_SONG in seq.c: tools/mods.py): not refused when absent
MODULE_ONLY = {"wt_prep", "vo_prep",   # (up U15d: Jacquard's and Voile's set-up, synth.c / braids.h under MOD_JACQUARD / MOD_VOILE)
               "seq_bake_arm", "bake_step", "bake_note", "bake_end", "bake_hit", "bake_six", "bake_land",
               "synth_hold_sound", "drumline_hold_keys",   # (the song module's: absent from builds without it)
               "grv_bar", "grv_par", "grv_compile", "grv_init", "grv_family", "grv_post", "grv_ks_on",
               "bas_par", "bas_compile", "bas_init", "bas_prog", "bas_bar", "bas_plen",
               "chd_par", "chd_compile", "chd_init", "chd_bar", "chd_voice", "arp_bake", "chd_call", "chd_sound", "chd_next", "chd_end", "arp_lead_role",
               "arp_lead_notes", "arp_lead_reg", "arp_chd_top", "mel_build", "mel_fire"}   # (the song
                                                           # machine live's, LOOM_SONG_LIVE: the Groove player, Task 10)

def main(src, dst, unit=None):
    ir = Path(src).read_text()
    if os.environ.get("XY_SIZE") == "0":
        Path(dst).write_text(ir)
        return 0
    funcs, glob = ir_bodies(ir)
    if unit:
        names, hot = set(COLD[unit]), set()
        missing = names - set(funcs) - MODULE_ONLY
        if missing:                   # renamed or gone: the list is out of date
            raise SystemExit(f"size_fns: {unit} defines no {sorted(missing)}")
    else:
        hot = reachable(funcs, glob)
        names = {fn for rel in SIZE_FILES for fn in definitions((SRC / rel).read_text())}
    pick = {n for n in names & set(funcs) if n not in hot and " section " not in funcs[n][0]}
    helpers = cold_helpers(funcs, glob, pick) if unit else set()   # (the closure: minsize, not noinline)
    pick |= helpers

    # each picked definition gets its own attribute group: the old one plus minsize (a listed name's and a helper's
    # apart: only the listed get noinline)
    groups = dict(re.findall(r"^attributes #(\d+) = \{ (.*) \}$", ir, re.M))
    nxt = max(map(int, groups)) + 1 if groups else 0
    made, madeh = {}, {}

    def mark(m):
        nonlocal nxt
        n = IR_DEF.match(m.group(0)).group(1)
        if n not in pick:
            return m.group(0)
        g = m.group(1)
        to = madeh if n in helpers else made
        if g not in to:
            to[g] = nxt
            nxt += 1
        return m.group(0)[:m.start(1) - m.start(0)] + str(to[g]) + m.group(0)[m.end(1) - m.start(0):]
    ir = re.sub(r"^define [^\n]* #(\d+) [^\n]*\{$", mark, ir, flags=re.M)
    if unit in RAM_SETS:              # (a helper's new group given its old attributes, so ram_place finds them)
        ir = ram_place(ir, RAM_SETS[unit][0], RAM_SETS[unit][1],
                       {**groups, **{str(v): groups[g] for g, v in madeh.items()}}, made)
    for g, new in [(g, v) for g, v in made.items()] + [("h" + g, v) for g, v in madeh.items()]:
        old = groups[g.lstrip("h")]
        a = old if "optsize" in old.split() else "optsize " + old
        if unit and not g.startswith("h") and "noinline" not in a.split():
            a = "noinline " + a           # (inlined, a cold function would take its hot caller's code with it; a
                                          # helper's callers are all cold, so it may inline into them)
        ir += f"\nattributes #{new} = {{ minsize {a} }}\n"
    ncall = 0
    if unit:
        ir, ncall = cold_calls(ir, pick, groups)
    ir = share(ir)
    Path(dst).write_text(ir)
    if unit:
        print(f"size: {unit}: {len(pick)} functions built for size ({len(helpers)} helpers of COLD code); "
              f"{ncall} math calls out of line")
    else:
        print(f"size: {len(pick)} main-loop functions built for size; {len(names & set(funcs) & hot)} in those "
              f"files reachable from an interrupt keep the unity level (-Oz under unity_opt \"z\")")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:4]))
