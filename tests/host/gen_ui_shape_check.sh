#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The UI touch points of the generators, structurally (the whole-app build and the scenarios are the other proofs): nothing in
# pages.c or ui.c may still decide "Euclid or Stars" by name where the five generator players need a case of their own.
#   sh tests/host/gen_ui_shape_check.sh
set -eu
cd "$(dirname "$0")/../.."
P=app/pages.c
U=app/ui.c
body() {   # body FILE PREFIX: the function whose definition line starts with PREFIX (plain text), up to its closing brace in column 0
    awk -v pre="$2" 'index($0, pre) == 1 {p=1} p{print} p&&/^}/{exit}' "$1"
}
need() {   # need NAME TEXT PATTERN: TEXT must match the extended regular expression PATTERN
    printf '%s\n' "$2" | grep -Eq "$3" || { echo "FAIL $1: missing /$3/"; exit 1; }
}
none() {   # none NAME TEXT PATTERN
    if printf '%s\n' "$2" | grep -Eq "$3"; then echo "FAIL $1: still has /$3/"; exit 1; fi
}
b=$(body $P 'static const char *page_name_of(')
need page_name_of "$b" 'Turing 3'; none page_name_of "$b" 'Life 3'; need page_name_of "$b" 'Grids 3'; need page_name_of "$b" 'plp_is_gen'
b=$(grep -n '^static int gen_kind_of' $P | head -1)
need gen_kind_of "$b" 'plp_is_gen'; none gen_kind_of "$b" 'PL_EUCLID \? GE_KIND_EUCLID : GE_KIND_STARS'
b=$(body $P 'static void gen_tag(')
need gen_tag "$b" '>TURING'; none gen_tag "$b" '>LIFE'; need gen_tag "$b" '>GRIDS'; need gen_tag "$b" '>DROP'; need gen_tag "$b" 'gdu_tag\('
none gen_tag "$b" 'PL_EUCLID \? ">EUCLID" : ">STARS"'
b=$(grep -n 'PRESET seed|SEL reset|KEYS play' $P || true)
need footers "$b" 'PRESET seed'; b=$(grep -n 'PRESET node|SEL reset|KEYS play' $P || true); need footers "$b" 'PRESET node'; none footers "$(grep -n 'node|SEL bake' $P || true)" 'SEL bake'   # (G7: Grids does not bake)
b=$(grep -n 'BLACK sounds' $P || true); need footers "$b" 'plp_kit_sounds|PRESET seed'
none footer_hint "$(grep -n '"generator" : "catalog"' $P || true)" 'generator'
b=$(grep -n 'Arp, strum, hold' $P || true)
need help_card "$b" 'or a generator'
b=$(body $P 'static void draw_gen(')
need draw_gen "$b" 'TITLE\['; need draw_gen "$b" 'gen_kind_of\(trk\)'; none draw_gen "$b" 'ge_view\(rec, GE_KIND_STARS'
b=$(grep -n 'SOUNDS: a black key' $U)
need black_keys "$b" 'plp_kit_sounds'; none black_keys "$b" 'PL_STARS'
b=$(body $U 'static void gen_preset(')
need gen_preset "$b" 'ge_preset_text\('; need gen_preset "$b" 'seq_gen_restart\('; none gen_preset "$b" '"CATALOG"'
b=$(body $U 'static void act_gen_reset(')
need act_gen_reset "$b" 'seq_gen_restart\('
need act_gen_reset "$b" '!plp_is_euclid\(pl_type\(trk\)\)'   # (Euclid: a record change recompiles; a restart mid-cell can double a pitch)
b=$(body $U 'void ui_frame(')
need ui_frame "$b" 'drop_poll\('
b=$(body $U 'static void drop_poll(')
need drop_poll "$b" 'gdu_poll\('; need drop_poll "$b" 'NOTES DROPPED'; need drop_poll "$b" 'seq_gen_notes_dropped\('
echo "ok gen ui shape"
