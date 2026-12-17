/* SPDX-License-Identifier: GPL-3.0-only */
/* The song machine's style tables (song machine plan Task 8; spec 2026-11-07-song-fugue-machine-design.md S6, S6a, section
 * 3 "Styles"; the content: the style reference 2026-11-07-song-machine-styles.md, its section 8.2 shape). One table a
 * style (mach.h ST_*, the names: machpages.c STYLE_NAME): up to four drum families, each three bars (the main bar A, its
 * variation B, the fill) of six lanes; up to five bass templates; the progressions; the lead's role; the sounds a scene
 * gets with the style (ui.c style_apply): the kit, and a pool of presets a part (spec S18) the scene's seed picks from
 * (style_pool_pick). The data is generated (tools/styles.py, the source; tools/gen_styles.py ->
 * {gen}/styles.h, included once, by song.c): its kit and preset references resolved to this build's indices, the families
 * that need the acid engine left out where it is not built. Plain data, stdint only.
 *
 * The players read it (Tasks 9-12): the seed picks a family whose tempo band holds the scene's tempo (style_family), the
 * bar kind picks A, B or the fill, a cell is rest / ghost / hit / accent (style_cell), a lane rolls on the steps of its
 * bar's ratchet mask (style_ratchet). The bars' K and S lanes are the genre's skeleton: entropy never changes them. */
#pragma once
#include <stdint.h>

#define STY_NFAM 4                    /* drum families a style */
#define STY_NBAR 3                    /* a family's bars: A, B, the fill */
#define STY_NBASS 5                   /* bass templates a style */
#define STY_NPROG 10                  /* progressions a style */
#define STY_NPOOL 8                   /* sound pools a style: 0-2 the style's bass, chords and lead (SP_*), then its families' */
#define STY_NMEM 4                    /* presets a pool */
enum { SL_K, SL_S, SL_H, SL_O, SL_P1, SL_P2, NSL };          /* the lanes: kick, backbeat, closed hat, open hat, perc 1, 2 */
enum { SB_A, SB_B, SB_FILL };                                 /* a family's bars */
enum { SCL_REST, SCL_GHOST, SCL_HIT, SCL_ACCENT };            /* a cell (the reference's - g x o; r: a hit that rolls) */
/* a family's flags */
#define STF_CRASH 1u                  /* a crash (kit key 10) on step 1 after a fill and at a section's start */
#define STF_DROP 2u                   /* the bar before a section change may drop its kick (the reference's [conv]) */
#define STF_PIN 4u                    /* only when pinned: the seed never picks it (trance's breakdown and build) */
#define STF_ACID 8u                   /* the 303 is its defining line (only in a build with the acid engine) */
/* a bass step: gate (2 bits), degree (3 bits), accent (1 bit) */
enum { SBG_REST, SBG_SHORT, SBG_LONG, SBG_TIE };              /* the gate; a tie slides into the next note */
enum { SBD_ROOT, SBD_OCT, SBD_5, SBD_B7, SBD_B3, SBD_B6, SBD_2, SBD_ANY };   /* the degree against the chord's root;
                                                              * SBD_ANY: the player's choice (S7's knobs bias it) */
#define SB_GATE(b) ((b) & 3u)
#define SB_DEG(b) ((b) >> 2 & 7u)
#define SB_ACC(b) ((b) >> 5 & 1u)
#define STB_LEADREST 0x40u            /* a template's fams byte: the bass is the melody (the lead thins out: goth GB3) */
#define STB_ACID 0x80u                /* ... an acid line (only where acid is built; its families' low 4 bits) */
/* a chord: degree 0..6 (I..VII against the major scale; the roman numerals of the reference), flat (bit 3), quality */
enum { SQ_MAJ, SQ_MIN, SQ_M7, SQ_MAJ7, SQ_7, SQ_M9, SQ_SUS2, SQ_SUS4, SQ_5, SQ_ADD9, SQ_9, SQ_M11, SQ_DIM, NSQ };
#define SCH_DEG(c) ((c) & 7u)
#define SCH_FLAT(c) ((c) >> 3 & 1u)
#define SCH_Q(c) ((c) >> 4)
/* a progression's header: chords - 1 (2 bits), bars a chord (2 bits: 1, 2, 4, 8), the families it suits (4 bits) */
#define SPH_N(h) (((h) & 3u) + 1u)
#define SPH_BARS(h) (1u << ((h) >> 2 & 3u))
#define SPH_FAMS(h) ((h) >> 4)
enum { SV_CLOSE, SV_ROOTLESS, SV_PARALLEL, SV_FIFTH };       /* the voicing style */
enum { SLR_NONE, SLR_MOTIF, SLR_ARP, SLR_RIFF, SLR_303 };      /* the lead's role */
enum { SLG_8TH, SLG_16TH, SLG_TRIPLET };                      /* the lead's grid */
enum { SP_BASS, SP_CHORDS, SP_LEAD, NSP };                    /* a sound pool's part (tracks 2-4) */
#define STY_NONE 0xFFu                /* a family's pool or lead: the style's; a pool's member: none (the pool ends) */

typedef struct {
    uint8_t cell[NSL][4];             /* each lane's 16 steps, 2 bits a step: step s at cell[l][s >> 2] bits 2 (s & 3) */
    uint8_t rat[2];                   /* the steps that roll (bit s: rat[s >> 3] bit s & 7), on lane rat_ln & 15 */
    uint8_t rat_ln;                   /* the rolling lane (low nibble), the roll's count 2..4 (high nibble; 0: none) */
} sty_bar_t;                          /* 27 bytes */
typedef struct {
    uint8_t bpm_lo, bpm_hi;           /* the tempo band (BPM) the seed picks it in */
    uint8_t swing;                    /* MPC %, 50 (straight) .. 75 (style_swing_amount: GR_SWING's amount) */
    uint8_t swing_lanes;              /* the lanes that swing (bit SL_*) */
    uint8_t flags;                    /* STF_* */
    uint8_t var;                      /* the variation bar B: the period in bars (low nibble), which bar of it (high, from 1);
                                       * 0 none */
    uint8_t key[NSL];                 /* each lane's kit key 1..11 (low nibble), a key layered with it (high nibble, 0 none) */
    uint8_t fill_key[2];              /* the fill bar's P1, P2 keys (0: key[]'s): the toms of a tom run */
    uint8_t pool[NSP];                /* its bass, chords and lead pool (style_t pool[]; STY_NONE: the style's, pool SP_*) */
    uint8_t lead;                     /* the lead's role (SLR_*; STY_NONE: the style's) */
    sty_bar_t bar[STY_NBAR];
} sty_fam_t;                          /* 99 bytes */
typedef struct {
    uint8_t step[16];                 /* SB_GATE | SB_DEG << 2 | SB_ACC << 5 */
    uint8_t fams;                     /* the families it suits (bit f), STB_LEADREST, STB_ACID */
} sty_bass_t;                         /* 17 bytes */
typedef struct {
    uint8_t hdr;                      /* SPH_N, SPH_BARS, SPH_FAMS */
    uint8_t ch[4];                    /* SCH_DEG | SCH_FLAT << 3 | SCH_Q << 4 */
} sty_prog_t;                         /* 5 bytes */
typedef struct {
    uint8_t snd[STY_NMEM];            /* its presets (this build's PRESETS index), STY_NONE past the last (1..4 of them) */
    uint8_t vol[STY_NMEM];            /* ... their VOLUME in the style's mix (0: the preset's own; tools/styles.py Sounds.mix) */
} sty_pool_t;                         /* 8 bytes */
typedef struct {
    uint8_t role, scale;              /* SLR_*; the scale it prefers (seq.h BS_*) */
    uint8_t density, grid;            /* 0..100 %; SLG_* */
    uint8_t bars, rest;               /* a motif's bars (1..4); rests 0..100 % */
    int8_t oct;                       /* its register: octaves from the chords' */
    uint8_t cell;                     /* an arp's per-beat cell: 0 none, 1 1-5-8-5, 2 1-3-5-8, 3 8-5-3-5 */
} sty_lead_t;                         /* 8 bytes */
typedef struct {
    uint8_t bpm_def;                  /* the style's tempo (BPM) */
    uint8_t nfam, nbass, nprog;       /* the families, templates and progressions this build has (the rest zero) */
    uint8_t modes[2];                 /* the scales it suits (bit BS_*, little-endian 16 bits) */
    uint8_t mode_def;                 /* its usual one (BS_*) */
    uint8_t voicing;                  /* SV_* */
    uint8_t stab[2][2];               /* the chords' stab rhythms (bit s: step s + 1), little-endian; 0 held */
    uint8_t kit, kit_nores;           /* the kit (pages.c kit_name: 0 Loom, 1.. kits.h's), and the one without the
                                       * resource region's 909 cymbals (d909_res_ok 0) */
    uint8_t pump;                     /* the master PUMP the style wants, % (the reference's mix: recorded, not applied) */
    sty_lead_t ld;
    sty_fam_t fam[STY_NFAM];
    sty_bass_t bas[STY_NBASS];
    sty_prog_t prog[STY_NPROG];
    sty_pool_t pool[STY_NPOOL];       /* the sound pools: SP_* the style's, then the families' own (sty_fam_t pool) */
} style_t;                            /* 618 bytes */
typedef char style_size[(sizeof(sty_bar_t) == 27 && sizeof(sty_fam_t) == 99 && sizeof(style_t) == 618) ? 1 : -1];

extern const style_t STYLE[];         /* NSTYLE of them (mach.h), in ST_* order (song.c, from {gen}/styles.h) */
/* the signature track (mach.h SIG_BUILT; sig SIG1): each built family's P1, P2 lane as the pack kit's key 1..8 on track 5,
 * 0 where the lane stays on track 1 (tools/gen_styles.py, from tools/styles.py SIG_ROLES; song.c, the builds with it) */
extern const uint8_t STYLE_SIG[][STY_NFAM][2];
/* (fugue Task 9b, Q7) the fugue's consort: voice v's (soprano, alto, tenor, bass: track v + 1) PRESETS index, resolved per
 * build by tools/gen_styles.py (tools/styles.py FUGUE_CONSORT, a preset and its fallbacks a voice; none found: the build
 * stops), four different presets; defined where the fugue is live alone (MOD_FUGUE && FUGUE_LIVE) */
extern const uint8_t FUGUE_SND[4];

/* the family a scene plays: fam_pin 1..nfam that one; else the seed picks among the families (not STF_PIN) whose band
 * holds the tempo, bpm_x_speed (the project's BPM times the scene's speed: 140 at 1/2x is 70); none does: the family
 * whose band is nearest. 0-based */
int style_family(const style_t *st, int fam_pin, uint16_t seed, int bpm_x_speed);
/* a cell: family fam, bar SB_*, lane SL_*, step 0..15 -> SCL_* (anything out of range: rest) */
int style_cell(const style_t *st, int fam, int bar_kind, int lane, int step);
/* the roll on that cell: its count 2..4, 0 none */
int style_ratchet(const style_t *st, int fam, int bar_kind, int lane, int step);
/* the pool family fam gives part SP_* (its own, else the style's); 0 out of range. Its members: style_pool_n */
const sty_pool_t *style_pool(const style_t *st, int fam, int part);
int style_pool_n(const sty_pool_t *p);
/* the member the seed picks (track 1's: the triple's, as the family's, so drums and sounds stay together; spec S18): its index
 * in pool p of part SP_*, 0..style_pool_n - 1 (a draw of its own, sg_rng's salt: not the family pick's), 0 an empty pool */
int style_pool_pick(const sty_pool_t *p, int part, uint16_t seed);
/* MPC % (50 straight, 66 the triplet feel) as the groove type swing's amount (seq.c GROOVE_T: the even sixteenth 12 ticks x
 * amount / 99 late, 24 ticks a sixteenth: measured, tests/host/swing_measure.sh): (pct - 50) x 99 / 25, 0..99 (MPC 75 %
 * at most) */
static inline int style_swing_amount(int pct)
{
    int a = pct <= 50 ? 0 : ((pct - 50) * 99 * 2 + 25) / 50;
    return a > 99 ? 99 : a;
}
