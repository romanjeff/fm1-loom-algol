/* SPDX-License-Identifier: GPL-3.0-only */
/* The generator pages' knobs over a track's packed 19-byte record (persistence spec, section 7): what each knob
 * shows and how a turn edits it. It works on the packed bits and rewrites only the turned field, so the kit view's
 * reuse of the synth-only bits (octave, scale, root) survives every edit. A record of the other kind reads as
 * defaults; the first real change on a page of the other kind writes that kind's defaults (lazy overwrite).
 * Pure: no platform, no UI. The names it shows come from the caller (ge_env_t). */
#ifndef GEN_EDIT_H
#define GEN_EDIT_H
#include <stdint.h>

#define GE_REC 19u                                    /* bytes a track's record takes */
enum { GE_KIND_NONE, GE_KIND_EUCLID, GE_KIND_STARS, GE_KIND_NEBULA, GE_KIND_TURING, GE_KIND_GRIDS, GE_KIND_BASS, GE_KIND_CHORDS,
       GE_KIND_GROOVE, GE_KIND_FUGUE };               /* the record's kind: pattern.h's GK_* numbers (tag 3 + sub-kind from NEBULA on;
                                                       * FUGUE only where the module is built: fugue Task 1) */
enum { GE_CH_REC = 1, GE_CH_SEL = 2 };                /* what an edit changed: the record, the selected generator */

typedef struct {
    const char *(*catalog_name)(unsigned idx);        /* 0..CON_NUM_CATALOGS - 1 */
    void (*spin_text)(unsigned idx, char *out);       /* the spin index as text, at most 11 characters */
    int (*tilt_deg)(unsigned v);                      /* tilt z 0..127 as degrees */
    void (*note_text)(int note, char *out);           /* a MIDI note as text, at most 11 characters */
    const char *(*sound_name)(int s0);                /* a kit sound, 0-based */
    uint8_t spin_def;                                 /* the default spin index */
    uint8_t spin_max[2];                              /* the spin ceiling: [0] synth, [1] kit */
} ge_env_t;

typedef struct {                                      /* what knob_t wants: name 0 = no knob here */
    const char *name;
    char val[24];
    int32_t num, max;
} ge_view_t;

typedef struct { uint8_t on, steps, pulses, note, vel; int8_t rot; } ge_gen_t;
typedef struct { uint8_t logic, replace, quirk; ge_gen_t g[4]; } ge_euclid_t;   /* the clamped Euclid record, for the bake */

int ge_kind(const uint8_t rec[GE_REC]);                                         /* GE_KIND_*; tag 3 with a sub-kind above 3 reads none */
void ge_default(uint8_t rec[GE_REC], int kind, int kit, const ge_env_t *env);   /* the kind's defaults, every other bit zero */

/* Players page `slot` (0..2: P_PLAYERS..P_PLAYERS3; Chords' 3: P_WEAVE's), knob k (0..3) of the `kind` player; gsel = the generator
 * Euclid's knobs edit. Any state, any bytes: always a valid result. */
void ge_view(const uint8_t rec[GE_REC], int kind, int kit, int slot, int k, int gsel, const ge_env_t *env, ge_view_t *out);
/* A knob turned by d (any size, sign = direction). Returns GE_CH_REC if the record changed, GE_CH_SEL if *gsel did. */
int ge_edit(uint8_t rec[GE_REC], int kind, int kit, int slot, int k, uint8_t *gsel, int d, const ge_env_t *env);
/* PRESET on a generator page: Euclid steps *gsel (wraps), Stars steps the catalog (wraps), Turing steps the seed by one in
 * the direction of d (wrapping inside 1..65535, never reaching 0 = auto; the caller then raises seq_gen_restart), Grids: nothing yet,
 * Nebula: nothing (0) */
int ge_preset(uint8_t rec[GE_REC], int kind, int kit, uint8_t *gsel, int d, const ge_env_t *env);

void ge_euclid_get(const uint8_t rec[GE_REC], int kit, const ge_env_t *env, ge_euclid_t *e);
int ge_quirk_get(const uint8_t rec[GE_REC]);                                    /* the Calc III ownership flag (bit 146): inert since G7 (the bake keeps what is heard), kept in the record */
int ge_quirk_toggle(uint8_t rec[GE_REC], int kit, const ge_env_t *env);         /* the new state */
unsigned ge_kit_sounds(const uint8_t rec[GE_REC], const ge_env_t *env);         /* the kit's allowed set, 1..0x7FF */
int ge_kit_toggle(uint8_t rec[GE_REC], int s0, const ge_env_t *env);            /* a black key: 1 changed, 0 refused (the last sound) */
int ge_kit_map(const uint8_t rec[GE_REC], const ge_env_t *env);                 /* the star-to-sound map: KMAP_HEIGHT or KMAP_STAR (pattern.h) */
/* the kit's sound set and a black key by KIND: STARS (the overlay above), TURING (bits 137-147); a stored 0 reads as
 * the default eight; the last sound cannot be switched off; EUCLID, GRIDS and NONE have no set (0, unchanged) */
unsigned ge_kit_sounds_k(const uint8_t rec[GE_REC], int kind, const ge_env_t *env);
int ge_kit_toggle_k(uint8_t rec[GE_REC], int kind, int s0, const ge_env_t *env);
/* what the header says after PRESET (title <= 15 characters, value <= 22): GENERATOR 3, CATALOG c4, SEED 1234, NODE 13 of 25 */
void ge_preset_text(const uint8_t rec[GE_REC], int kind, int kit, int gsel, const ge_env_t *env, char title[16], char val[24]);
int ge_grids_node(const uint8_t rec[GE_REC]);                                   /* 0..24: the lattice node nearest the record's X and Y ((v + 32) / 64, row-major, X fastest); not a Grids record: 12 */
/* GROOVE (song machine Task 10): the record's field (pattern.h GFGV_*) on Players page `slot`, knob k; -1 none (page 1's knob
 * 1 is the PLAYER). Groove: style, family, fill; Groove 2: speed, entropy, crash, seed */
int ge_gv_field(int slot, int k);
/* BASS (song machine Task 11): the record's field (pattern.h GFBS_*) on Players page `slot`, knob k; -1 none. Bass: notes,
 * anchor, leap (the interval spread); Bass 2: octaves, length, octave, style; Bass 3: family, speed, entropy, seed */
int ge_bs_field(int slot, int k);
/* CHORDS (song machine Task 12): the record's field (pattern.h GFCH_*) on Players page `slot` (0..3: the fourth is P_WEAVE's
 * slot, plpages.h PLS_P4), knob k; -1 none. Chords: change, hold, complexity; Chords 2: playfulness, octave, velocity, style;
 * Variation: velocity, length and gate variation, entropy; Notes: each chord note's probability */
int ge_ch_field(int slot, int k);
/* FUGUE (fugue Task 11b; only while the fugue machine is live: gen_edit.c GE_FG): the record's field (pattern.h GFFG_*) on
 * Players page `slot`, knob k; -1 none. Fugue: theme, octave, strict; Fugue 2: busy, entropy (PRESET: the seed) */
int ge_fg_field(int slot, int k);
#endif
