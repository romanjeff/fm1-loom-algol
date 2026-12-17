/* SPDX-License-Identifier: GPL-3.0-only */
/* The song machine's block (song machine plan Task 3; spec 2026-11-07-song-fugue-machine-design.md section 3, "What a
 * scene stores", and S13): the project's mode and, for each of the 11 machine scenes (LOOM-8 scenes 1-11, the black
 * keys), tracks 1-4's player, speed, entropy, seed, baked pattern and sound. Stored as patterns_t's last member (format
 * 22): format 21's stream is a prefix, its tail zero (ver 0: no machine scene, compose mode).
 *
 * An unbaked machine scene holds no pattern: its players play from its seeds, live. The scene's settings are in force
 * whatever the project's mode (S13: a song converted to compose sounds the same), so the mode is the UI's alone.
 *
 * Plain data and inline readers, stdint only (pattern.h includes this): the players' numbers it needs are its own
 * MACH_PL_* copies, asserted equal to synth.h's PL_* in plpages.h (the numbers never change: product line M4). The
 * sequencer reads the bytes in the interrupt at use (seq.c gen_eff): each a single byte, written whole by the main loop. */
#pragma once
#include <stdint.h>
#if defined(__has_include)
#if __has_include("mods.h")
#include "mods.h"                     /* MOD_SONG, SONG_LIVE, SIG_PACK (tools/gen_mods.py): SIG_BUILT, below; MOD_FUGUE,
                                       * FUGUE_LIVE: the fugue's voice (its speed byte is BUSY; fugue Task 5a) (a host test
                                       * built without the generated headers: none, SIG_BUILT 0, MOD_FUGUE 0) */
#endif
#endif

#define MACH_NSC 11                   /* machine scenes: LOOM-8 scenes 1-11 (scenes 12-32 are compose-only) */
#define MACH_NTRK 4                   /* tracks 1 drums (a kit), 2 bass, 3 chords, 4 lead */
#define MACH_VER 1                    /* the block's own layout version (PROJ_FORMAT is separate); 0: never written */
enum { MODE_COMPOSE, MODE_FUGUE, MODE_SONG, NMODE };   /* the project's mode (stored: append only; fugue hidden, round 2) */
enum { ST_HIPHOP, ST_NEWWAVE, ST_GOTH, ST_HOUSE, ST_TRANCE, ST_TECHNO, NSTYLE };   /* a scene's style (stored: append only) */
/* the players this file names (synth.h's PL_* numbers: plpages.h asserts them) */
enum { MACH_PL_OFF = 0, MACH_PL_ARP = 1, MACH_PL_STARS = 6, MACH_PL_NEBULA = 7, MACH_PL_BASS = 10, MACH_PL_CHORDS = 11,
       MACH_PL_GROOVE = 12, MACH_PL_FUGUE = 13 };   /* (FUGUE: fugue Task 1; synth.h's PL_FUGUE with the fugue module, Task
                                                     * 5a, plpages.h asserting it; without the module 13 is NPL: OFF) */
#define MACH_SPEED_DEF 2              /* the speed index of 1x */
#define MACH_ENTROPY_DEF 30

typedef struct {
    uint8_t pl;                       /* the player (PL_*): through plp_load on load */
    uint8_t speed;                    /* 0..4 = 1/4x, 1/2x, 1x, 2x, 4x (mach_speed_q2; the player's range: mach_speed_range) */
    uint8_t entropy;                  /* 0..100 % */
    uint8_t baked;                    /* 0 live, else the scene's own pattern + 1 (1..NPATT): the player is off there */
    uint16_t seed;                    /* the player's seed: the scene sounds the same each time it plays */
    uint16_t snd;                     /* the sound: 0 keeps the track's, else a preset of engine eng (Task 5) */
    uint8_t eng;                      /* the engine snd belongs to */
    uint8_t pre;                      /* baked: the scene's pattern before the bake + 1 (0 none): an un-bake goes back to it */
} mach_trk_t;                         /* 10 bytes */
typedef struct {
    uint8_t used;                     /* 1: a machine scene (the machine's settings in force on tracks 1-4) */
    uint8_t style;                    /* ST_* */
    uint8_t fam;                      /* the groove family pinned: 0 auto, 1..4 */
    uint8_t rsv;                      /* the fugue's scene byte (fugue Task 1): bits 0-6 Strictness, 0 the default (80),
                                       * 1..101 = 0..100; bit 7 ENTRY (0 exposition, 1 development): mach_strict,
                                       * mach_entry_dev, mach_rsv_put. Every scene before it holds 0: strict 80, exposition */
    mach_trk_t trk[MACH_NTRK];
} mach_sc_t;                          /* 44 bytes */
typedef struct {
    uint8_t ver;                      /* MACH_VER; any other: the block reads as none (mach_clamp zeroes it) */
    uint8_t mode;                     /* MODE_*: the project's (S13) */
    uint8_t flags, rsv;               /* flags: MACH_F_*; rsv zero */
    mach_sc_t sc[MACH_NSC];
    uint8_t hand[6];                  /* the page-2 picks: scene s's nibble (mach_hand, below) */
    uint8_t rsv2[10];
} mach_block_t;                       /* 504 bytes */
/* the block's flags: MACH_F_SCALE the project's scale chosen by hand (HOME page 1's SCALE, the conductor's): a machine mode's
 * first entry no longer sets it to the style's usual one (ui.c mach_mode_go; Task 13). A bit of a byte format 22 always
 * had (zero before): no format change */
#define MACH_F_SCALE 1u
/* the signature rhythm track (sig SIG1; the owner 2026-11-24): a song build with one sound pack (Deep Hauser's Fiber Art,
 * BeatNick's PhotoSynthesis: tools/packs.py sig_pack) plays the scenes' percussion lanes on the pack's kit on track 5.
 * MACH_F_SIG is the project's SIGNATURE (HOME page 2, track 5's row): set, track 1's Groove in a machine scene sends its
 * P lanes that style.h STYLE_SIG maps (tools/styles.py SIG_ROLES) as hits of track 5 (its mix, sends, mute and voices),
 * while track 5 holds the pack's kit (its key 1 one of the pack's models, MACH_SIG_M0: seq.c sig_on); track 5's own
 * player and steps play as ever. A bit of a byte format 22 always had, as MACH_F_SCALE: another build's mach_clamp zeroes
 * it, so the project plays there as before SIG1 (the lanes on track 1's style kit); no format change */
#define MACH_F_SIG 2u
#define SIG_BUILT (MOD_SONG && SONG_LIVE && SIG_PACK)   /* (the builds that have it; every other build is as before) */
#define MACH_SIG_TRK 4                /* track 5 */
#define MACH_SIG_M0 (SIG_PACK == 2 ? 68 : 64)   /* the pack's first model (drumline.h DM_SHUTTER, DM_SEW: ui.c asserts it) */
/* a signature scene's bake (seq.h seq_bake_arm on track 1): the pack's lanes recorded into a pattern of track 5, which the
 * scene then plays (track 1 baked, its Groove off there). Scene s's nibble, rsv2[1 + s / 2] >> 4 * (s & 1): track 5's
 * pattern in the scene before that bake + 1 (an un-bake of track 1 puts it back: ui.c bake_unbake), 0 none. rsv2[0] is the
 * stream's mark (project.c); bytes another build's mach_clamp zeroes, as the flag: no format change */
#if SIG_BUILT
int mach_sig_pre(const mach_block_t *m, int sc);           /* (mach.c: one definition, the main loop's: -Os emitted the
                                                            * inline ones out of line in two units; fix 1, review M1) */
void mach_sig_pre_put(mach_block_t *m, int sc, int v);
#else
static inline int mach_sig_pre(const mach_block_t *m, int sc)   /* (no caller in these builds but the host's mach_test) */
{
    return sc < 0 || sc >= MACH_NSC ? 0 : (int)((unsigned)m->rsv2[1 + (sc >> 1)] >> (4 * (sc & 1)) & 15u);
}
static inline void mach_sig_pre_put(mach_block_t *m, int sc, int v)
{
    if (sc >= 0 && sc < MACH_NSC) {
        unsigned sh = 4u * (unsigned)(sc & 1);
        m->rsv2[1 + (sc >> 1)] = (uint8_t)(((unsigned)m->rsv2[1 + (sc >> 1)] & ~(15u << sh)) | ((unsigned)v & 15u) << sh);
    }
}
#endif
/* the hand picks (spec S18's Task 8 rule; Task 16p fix 1): bit t (1-3: tracks 2-4) of scene s's nibble, hand[s / 2] >>
 * 4 * (s & 1). HOME page 2's sound knob sets it (ui.c mach_knob); a style's write of the track's sound clears it
 * (style_apply, style_sounds_follow_fam). A track picked by hand holds no style's sound, even a member of the style's pools,
 * so no reroll, seed, style or family overwrites it. Bytes format 22 always had, zero before (every track the style's): no
 * format change, as MACH_F_SCALE. Bit 0 (the kit's: no pool) unused, zero */
#define MACH_HAND_BITS 0x0Eu
static inline int mach_hand_of(const mach_block_t *m, int sc)   /* scene sc's nibble (0-based; out of range: 0) */
{
    return sc < 0 || sc >= MACH_NSC ? 0 : (int)((unsigned)m->hand[sc >> 1] >> (4 * (sc & 1)) & MACH_HAND_BITS);
}
static inline void mach_hand_put(mach_block_t *m, int sc, int bits)   /* ... written whole (MACH_HAND_BITS of bits) */
{
    if (sc >= 0 && sc < MACH_NSC) {
        unsigned sh = 4u * (unsigned)(sc & 1);
        m->hand[sc >> 1] = (uint8_t)(((unsigned)m->hand[sc >> 1] & ~(0x0Fu << sh)) | ((unsigned)bits & MACH_HAND_BITS) << sh);
    }
}
static inline int mach_hand(const mach_block_t *m, int sc, int t)   /* track t (0-3) of scene sc picked by hand */
{
    return t > 0 && t < 4 && (mach_hand_of(m, sc) >> t & 1);
}
static inline void mach_hand_set(mach_block_t *m, int sc, int t, int on)
{
    if (t > 0 && t < 4)
        mach_hand_put(m, sc, on ? mach_hand_of(m, sc) | 1 << t : mach_hand_of(m, sc) & ~(1 << t));
}
typedef char mach_trk_layout[(__builtin_offsetof(mach_trk_t, speed) == 1 && __builtin_offsetof(mach_trk_t, entropy) == 2 &&
                              __builtin_offsetof(mach_trk_t, eng) == __builtin_offsetof(mach_trk_t, snd) + 2) ? 1 : -1];   /* (ui.c's
                                                      * U_MACH undo swaps pl..entropy and snd..eng as runs) */
typedef char mach_block_size[(sizeof(mach_trk_t) == 10 && sizeof(mach_sc_t) == 44 && sizeof(mach_block_t) == 504) ? 1 : -1];

/* the fugue's offset-coded Strictness (a scene's rsv bits 0-6, the fugue record's STRICT): 0 the default 80, 1..101 =
 * 0..100; past 101 (a byte no build writes) the default too, as mach_clamp makes it */
#define MACH_STRICT_DEF 80
static inline int mach_strict_of(unsigned raw7)
{
    return raw7 == 0u || raw7 > 101u ? MACH_STRICT_DEF : (int)raw7 - 1;
}
static inline int mach_strict(const mach_sc_t *c) { return mach_strict_of(c->rsv & 0x7Fu); }   /* Strictness 0..100 */
static inline int mach_entry_dev(const mach_sc_t *c) { return c->rsv >> 7 & 1; }   /* ENTRY: 1 development, 0 exposition */
static inline uint8_t mach_rsv_put(int strict, int dev)   /* the byte for Strictness strict (to 0..100) and ENTRY dev */
{
    strict = strict < 0 ? 0 : strict > 100 ? 100 : strict;
    return (uint8_t)((dev ? 0x80u : 0u) | (unsigned)(strict + 1));
}

/* scene sc (0-based) is a machine scene: in range, the block written in this layout, the scene used */
static inline int mach_scene(const mach_block_t *m, int sc)
{
    return sc >= 0 && sc < MACH_NSC && m->ver == MACH_VER && m->sc[sc].used;
}
/* the player of track t (0-based) in scene sc: a machine scene's for tracks 1-4 (off where that track is baked: its own
 * pattern plays), else the track's stored one. Before plp_eff (the kind of track's rule), as the stored byte was */
static inline int mach_pl(const mach_block_t *m, int sc, int t, int stored)
{
    if (t < 0 || t >= MACH_NTRK || !mach_scene(m, sc))
        return stored;
    return m->sc[sc].trk[t].baked ? MACH_PL_OFF : m->sc[sc].trk[t].pl;
}
/* a speed index's multiplier, x4 (1/4x = 1 .. 4x = 16); an index past 4 reads as 4x */
static inline int mach_speed_q2(int idx) { return 1 << (idx < 0 ? 0 : idx > 4 ? 4 : idx); }
/* the speed indices a player takes: Bass, Chords, Groove and the arp lead (its own rate times it: Task 12) 1..3 (1/2x ..
 * 2x); Stars and Nebula 0..4; the others (off, the steps) only 1x: a fixed speed, page 2's "-". The fugue's voice 1..3 too,
 * but its speed byte is its BUSY (low, mid, high: the fugue's ruling "Track 1's speed byte is BUSY"), never a tempo:
 * mach_busy reads it, and the song players read a fugue track 1's as 1x (mach_t1_speed) */
static inline void mach_speed_range(int pl, int *lo, int *hi)
{
#if MOD_FUGUE
    if (pl == MACH_PL_BASS || pl == MACH_PL_CHORDS || pl == MACH_PL_GROOVE || pl == MACH_PL_ARP || pl == MACH_PL_FUGUE) {
#else
    if (pl == MACH_PL_BASS || pl == MACH_PL_CHORDS || pl == MACH_PL_GROOVE || pl == MACH_PL_ARP) {
#endif
        *lo = 1;
        *hi = 3;
    } else if (pl == MACH_PL_STARS || pl == MACH_PL_NEBULA) {
        *lo = 0;
        *hi = 4;
    } else
        *lo = *hi = MACH_SPEED_DEF;
}

/* the player has an entropy (page 2's KNOB 4; "-" where not): Stars, Bass, Chords, Groove, the fugue's voice */
static inline int mach_has_entropy(int pl)
{
#if MOD_FUGUE
    return pl == MACH_PL_STARS || pl == MACH_PL_BASS || pl == MACH_PL_CHORDS || pl == MACH_PL_GROOVE || pl == MACH_PL_FUGUE;
#else
    return pl == MACH_PL_STARS || pl == MACH_PL_BASS || pl == MACH_PL_CHORDS || pl == MACH_PL_GROOVE;
#endif
}
#if MOD_FUGUE
/* a fugue voice's BUSY from its speed byte: 1..3 = low, mid, high; any other byte (a song scene's track switched to the
 * fugue at 1/4x or 4x, a corrupt one) reads mid, as the record's BUSY field reads its 0 (pattern.h FD_FG) */
static inline int mach_busy(const mach_trk_t *m) { return m->speed >= 1 && m->speed <= 3 ? m->speed : 2; }
/* track 1's speed index as the song players read it (the family's tempo, the sections' and the lead's phrase clocks): a
 * fugue track 1's byte is its BUSY, so it reads as 1x */
#define mach_t1_speed(c) ((c)->trk[0].pl == MACH_PL_FUGUE ? MACH_SPEED_DEF : (c)->trk[0].speed)
#else
#define mach_t1_speed(c) ((c)->trk[0].speed)
#endif

/* the cycle a per-scene bake records (seq.h seq_bake_arm), in sixteenths, 16..64: Bass, Chords and the arp lead their
 * progression, 16 x prog_bars (the Bass record's length: 1, 2 or 4 bars; Chords and the arp follow the conductor, which
 * follows the Bass), twice that at 1/2x and half at 2x (speed: the index in force, the scene's; the caller passes Chords' and
 * the arp's the slower of theirs and the Bass's); Groove its 4 bars (the variation bar inside), the fugue's voice 4 bars
 * (BAKE FUGUE's window: fugue Task 13); every other player the track's own length (track_len: its loop in sixteenths).
 * Past 64 (a 4-bar progression at 1/2x): 64, a part */
static inline int mach_cycle_steps(int pl, int prog_bars, int speed, int track_len)
{
    int n = track_len;
    if (pl == MACH_PL_BASS || pl == MACH_PL_CHORDS || pl == MACH_PL_ARP)
        n = 16 * prog_bars * (speed <= 1 ? 2 : 1) / (speed >= 3 ? 2 : 1);
#if MOD_FUGUE
    else if (pl == MACH_PL_GROOVE || pl == MACH_PL_FUGUE)
#else
    else if (pl == MACH_PL_GROOVE)
#endif
        n = 64;
    return n < 16 ? 16 : n > 64 ? 64 : n;
}

/* a scene's sound reference (mach_trk_t.snd; spec S12): 0 the track's own sound; 1..SND_USER-1 a factory preset of the
 * scene's engine, by its name (snd_ref_factory); SND_USER + k user preset slot k. A reference this build does not find
 * among that engine's presets (ui.c ui_snd_find: a name not generated here, a slot emptied) keeps the track's sound */
#define SND_USER 0x8000u
#define NAME_LEN 12                   /* (app.h's: a preset's name; the same definition) */
/* a factory preset's reference: 1 + FNV-1a 32 of its name (to NAME_LEN or its end) mod 32767: never 0, under SND_USER */
uint16_t snd_ref_factory(const char name[NAME_LEN]);
/* REROLL: new seeds for track t (0-3) of machine scene sc, or (t < 0) its four, each another than it had (rnd mixed per
 * track); not a machine scene: nothing */
void mach_reroll(mach_block_t *m, int sc, int t, uint32_t rnd);
/* a LOOM-8 scene copied (COPY SCENE's paste, a white key's new scene): scene to's machine settings become scene from's, seeds
 * and all, its hand picks too (a machine scene), or none (from not one); to past the machine scenes: nothing */
void mach_scene_copy(mach_block_t *m, int to, int from);

/* the load's normalisation: a wrong version zeroes the block; each field to its range (a scene not used: zeroed; a player
 * no track offers, through plp_load: off; baked past the patterns: live; the mode compose while the song machine is held
 * back, and fugue unless the fugue is live (MOD_FUGUE && FUGUE_LIVE); a used scene's rsv: with the fugue module a range
 * clamp (bits 0-6 past 101: the default 0; bit 7 kept), without it zeroed); the reserved bytes zero; the hand picks kept on
 * a used scene's tracks 2-4 (mach_hand). Idempotent */
void mach_clamp(mach_block_t *m);
/* scene sc made a machine scene: from scene `from`'s settings (a machine scene) with fresh seeds from rnd, or (from < 0)
 * the defaults: hip hop, entropy 30, 1x, players Groove / Bass / Chords / the style's lead, the tracks' own sounds (snd 0;
 * ui.c style_apply then gives a scene made so its style's sounds and players).
 * The block's version set. sc or from out of range (or from not a machine scene): nothing */
void mach_scene_new(mach_block_t *m, int sc, int from, uint32_t rnd);
#if MOD_FUGUE && FUGUE_LIVE
/* (fugue Task 9a) scene sc made a fugue scene from the fugue's defaults (ui.c mach_mode_go's fugue branch): tracks 1-4
 * the fugue's voices (MACH_PL_FUGUE), BUSY mid, entropy MACH_FG_ENT_DEF, seeds from rnd as mach_scene_new's, the scene
 * byte 0 (Strictness 80, exposition), track t's sound eng[t] / snd[t] (Task 9b: the consort's voice t), no hand
 * pick; the style byte hip hop as every scene has one (the fugue reads none, and no style is applied). Complete before
 * it reads as a machine scene (used last, as mach_scene_new). The block's version set. sc out of range: nothing */
#define MACH_FG_ENT_DEF 20            /* (pattern.h GEN_FG_ENT_DEF's: the design's default, below the song's 30) */
void mach_scene_fugue(mach_block_t *m, int sc, uint32_t rnd, const uint8_t *eng, const uint16_t *snd);
#endif
/* the project's scale chosen by hand (MACH_F_SCALE): the block written in this layout first (a compose project with none:
 * its scenes stay unused, the mode compose) */
void mach_scale_chosen(mach_block_t *m);
