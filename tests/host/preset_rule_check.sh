#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The PRESET rule, structurally (the byte-identical run is tests/scenarios/gen_preset_rule.xy, which needs the whole-app
# build): in ui.c, presets() must send a generator page's PRESET to gen_preset() BEFORE any preset_step() call, and
# nothing else may call preset_step() or load_preset() on a path a generator page's PRESET can reach.
#   sh tests/host/preset_rule_check.sh
set -eu
cd "$(dirname "$0")/../.."
F=app/ui.c
body=$(awk '/^static void presets\(int32_t e\)/{p=1} p{print} p&&/^}/{exit}' "$F")
[ -n "$body" ] || { echo "FAIL presets() not found"; exit 1; }
gen=$(printf '%s\n' "$body" | grep -n 'plp_preset(' | head -1 | cut -d: -f1 || true)
first=$(printf '%s\n' "$body" | grep -n 'preset_step(' | head -1 | cut -d: -f1 || true)
[ -n "$gen" ] || { echo "FAIL presets() has no plp_preset() test"; exit 1; }
[ -n "$first" ] || { echo "FAIL presets() has no preset_step() call (check the script, not the code)"; exit 1; }
[ "$gen" -lt "$first" ] || { echo "FAIL plp_preset() test (line $gen) is after the first preset_step() (line $first)"; exit 1; }
printf '%s\n' "$body" | grep -q 'gen_preset(' || { echo "FAIL presets() never calls gen_preset()"; exit 1; }
# callers of preset_step outside presets(): none allowed
others=$(grep -n 'preset_step(' "$F" | grep -v 'static void preset_step' | wc -l)
inbody=$(printf '%s\n' "$body" | grep -c 'preset_step(' || true)
[ "$others" -eq "$inbody" ] || { echo "FAIL preset_step() is called outside presets() ($others calls, $inbody in presets())"; exit 1; }
for fn in gen_wrote gen_knob gen_preset; do        # the generator's own helpers never touch the sound
    b=$(awk -v f="$fn" '$0 ~ "^static void " f "\\(" {p=1} p{print} p&&/^}/{exit}' "$F")
    [ -n "$b" ] || { echo "FAIL $fn() not found"; exit 1; }
    if printf '%s\n' "$b" | grep -Eq 'preset_step\(|load_preset\(|preset_apply\(|sound_default\(|sound_reset\(|set_tp\(|engine_set'; then
        echo "FAIL $fn() touches the sound"; exit 1
    fi
done
# BAKE TO NEW PATTERN: the destination must not be written before the undo snapshot (bake_run takes it)
b=$(awk '/^static void act_bake_new\(/{p=1} p{print} p&&/^}/{exit}' "$F")
[ -n "$b" ] || { echo "FAIL act_bake_new() not found"; exit 1; }
if printf '%s\n' "$b" | grep -q 'dst->'; then echo "FAIL act_bake_new() writes the destination before bake_run() snapshots it"; exit 1; fi
# bake_run: NOTHING TO BAKE is decided by a dry run before the undo snapshot (a refused bake keeps the user's undo and leaves
# Euclid on); the snapshot comes before the first write of the destination (the copy of the pattern playing, BAKE TO NEW
# PATTERN); a bake turns Euclid off through bake_player_off (no undo stage of its own; at the bar for a cued new pattern)
br=$(awk '/^static int bake_run\(/{p=1} p{print} p&&/^}/{exit}' "$F")
[ -n "$br" ] || { echo "FAIL bake_run() not found"; exit 1; }
u=$(printf '%s\n' "$br" | grep -n 'undo_pat_gen(' | head -1 | cut -d: -f1 || true)
m=$(printf '%s\n' "$br" | grep -n 'pat_copy(' | head -1 | cut -d: -f1 || true)
dr=$(printf '%s\n' "$br" | grep -n 'op.dry = 1' | head -1 | cut -d: -f1 || true)
nb=$(printf '%s\n' "$br" | grep -n 'NOTHING TO BAKE' | head -1 | cut -d: -f1 || true)
[ -n "$u" ] && [ -n "$m" ] && [ -n "$dr" ] && [ -n "$nb" ] || { echo "FAIL bake_run() lacks the dry run, NOTHING TO BAKE, undo_pat_gen() or the pattern copy"; exit 1; }
[ "$u" -lt "$m" ] || { echo "FAIL bake_run() copies the pattern (line $m) before undo_pat_gen() (line $u)"; exit 1; }
[ "$dr" -lt "$nb" ] && [ "$nb" -lt "$u" ] || { echo "FAIL bake_run() decides NOTHING TO BAKE after undo_pat_gen() (dry $dr, refusal $nb, snapshot $u)"; exit 1; }
nbb=$(printf '%s\n' "$br" | awk '/!stt.pulses && !stt.removed/{p=1} p{print} p&&/return 0;/{exit}')
[ -n "$nbb" ] || { echo "FAIL bake_run() has no nothing-baked branch"; exit 1; }
if printf '%s\n' "$nbb" | grep -q 'set_tp\|bake_player_off'; then echo "FAIL bake_run() turns the player off when nothing is baked"; exit 1; fi
printf '%s\n' "$br" | grep -q 'bake_player_off(trk, pt)' || { echo "FAIL bake_run() does not turn Euclid off through bake_player_off"; exit 1; }
bp=$(awk '/^static void bake_player_off\(/{p=1} p{print} p&&/^}/{exit}' "$F")
printf '%s\n' "$bp" | grep -q 'set_tp_u(trk, TP_PLAYER, PL_OFF, 0)' || { echo "FAIL bake_player_off() does not turn Euclid off without an undo stage"; exit 1; }
echo "ok preset rule: plp_preset (line $gen) before preset_step (line $first); preset_step only in presets(); the generator helpers touch no sound; the bake's refusal comes before its undo stage, and it turns Euclid off"
