/* SPDX-License-Identifier: MPL-2.0 */
/* LOOM-8 project: the settings (tempo, tracks' sounds and mix, master), the patterns, lanes, scenes
 * and song, and the user presets; three slots in flash.
 *
 * The settings are one storage object, stored raw (small, validated on load). The patterns, lanes,
 * scenes and song (~64 KB, mostly empty steps) are one stream packed with lz.c across the slot's
 * other six objects (X0X's project.c). The first carries the raw length and a CRC of the raw bytes,
 * so a stream torn by a power cut between two objects, or one that does not unpack, is never loaded
 * as garbage: the objects' previous copies (storage.c keeps two) are tried instead, which give the
 * save before; only when no mix of copies checks out, the defaults. A save packs once to measure
 * (nothing is written if it would not fit: "MEMORY FULL") and once to write; an object whose bytes
 * did not change is not written again.
 *
 * Aux tracks keep their settings in the same par[] as the instruments: FX I / II: TP_ENGINE the
 * effect (a pick, fx.h: the effect and the reverb's mode), TP_E1..E4 its four knobs, TP_FENV its
 * high-pass, TP_CUT its low-pass, TP_LEVEL the return, TP_SEND2 of FX I its feed into FX II; BRAIN:
 * TP_E1..E4 mode, key, scale, degree; PUNCH: TP_E1 latch.
 * Part of the unity build, after app.h and engine.h. */
#include <stddef.h>
#include "app.h"
#include "engine.h"
#include "dsp/drumline.h"
#include "seq/plpages.h"                                   /* plp_load: settings_valid's player rule */
#include "lz.c"

settings_t proj;
uint8_t proj_par[NALLTRK][NTP] PLAT_POOL;
patterns_t pats PLAT_POOL;
user_preset_t user_presets[NUSER_PRESETS];
char user_kit_name[NUSER_KITS][NAME_LEN];
uint8_t proj_slot;

#define PROJ_STREAM 2u                  /* the format word of the packed objects */
#define NSTREAM (PROJ_NOBJ - 1)
#define STREAM_HDR 16u                  /* in the first object: format, raw length, raw CRC, packed length */
#define STREAM_CAP ((uint32_t)NSTREAM * (PLAT_STORE_MAX - 4u) - (STREAM_HDR - 4u))
/* the raw lengths (pattern.h): the stream's own length says its layout. 22: 21's and the song machine's block; 21: the
 * kits' hit settings and the generator block; 18 to 20 (upstream LOOM-8 0.10 to 0.12): the hit settings, no generator block; 12 to 17: neither (each a prefix
 * of the next layout); 11: 32 scenes of scene11_t (one kit mute mask for every kit); 10 (0.5-beta): 16 scenes of
 * scene10_t, the song after them. Our builds' old 19 wrote 21's stream beside 18's tracks (NTP - 1 wide): the slot's
 * stream length is read before its settings (slot_format_ok), and that 19 is refused */
#define RAW_LEN PAT_RAW_LEN
#define RAW_LEN21 PAT_RAW_LEN21
#define RAW_LEN18 PAT_RAW_LEN18
#define RAW_LEN_PRE PAT_RAW_LEN_PRE
#define RAW_LEN10 PAT_RAW_LEN10
#define RAW_LEN11 PAT_RAW_LEN11
typedef char raw_lens[(RAW_LEN_PRE == 71332u && RAW_LEN10 == 70788u && RAW_LEN11 == 71140u && RAW_LEN18 == 71572u &&
                       RAW_LEN21 == 71726u && RAW_LEN == 72230u) ? 1 : -1];
typedef char format_24[(PROJ_FORMAT == 24u) ? 1 : -1];   /* (pattern.h proj_len_ok / proj_stream_ok name 19..24: a new format revisits them) */
typedef char stream_cap[(STREAM_CAP == 23004u) ? 1 : -1];   /* (6 objects of 3836 bytes less the 12 of the header; PLAT_STORE_MAX 3840 is base/include/plat.h:215) */
typedef char scene_sizes[(sizeof(scene10_t) == 18 && sizeof(scene11_t) == 20 && sizeof(scene_t) == 26) ? 1 : -1];
typedef char songs_apart[(NSCENE10 * sizeof(scene10_t) + sizeof(song_t) <= NSCENE * sizeof(scene_t) &&
                          NSCENE * sizeof(scene11_t) + sizeof(song_t) <= NSCENE * sizeof(scene_t)) ? 1 : -1];   /* (an
                                                   * old song's bytes end before the new song's start) */
static uint8_t load_format;                       /* the format of the project being loaded (10, 11: migrated) */
static uint8_t migrated = 0xFF;                   /* the slot loaded from an older format and not saved since (0xFF
                                                   * none): its next touch saves it whole, never its settings alone
                                                   * beside the old format's patterns */
#define FORMAT_OK(f) ((f) >= 10u && (f) <= PROJ_FORMAT)   /* the formats a slot loads (migrate_old, before 13 glfo_defaults);
                                                             * 19..24 with their stream's length too (slot_format_ok) */
typedef char raw_fits[(RAW_LEN < 0x100000u) ? 1 : -1];   /* (lz.c packs up to 16 MB; the header's length is a u32) */
/* the settings object (format 15 on): the settings before the tracks as they are (SET_HDR), the packed tracks' length,
 * then the tracks packed (lz.c: a synth track's kit keys and an aux track's sound are mostly defaults). Formats 10..14
 * stored them raw, each track's par[] TP_DRUMX0 long (the keys' knobs 5..8 came in 15): SET_OLD bytes in all */
#define SET_HDR ((uint32_t)offsetof(settings_t, trk))
#define NTP14 ((uint32_t)TP_DRUMX0)
#define TRK14 (NTP14 + NAME_LEN + 4u)
#define SET_OLD ((SET_HDR + NALLTRK * TRK14 + 3u) & ~3u)   /* (the struct padded to its 4-byte alignment) */
#define NTP15 ((uint32_t)TP_O2FINE)                       /* format 15's par[]: up to the keys' knobs 5..8 */
#define TRK15 (NTP15 + NAME_LEN + 4u)
#define NTP18 ((uint32_t)TP_RUP)                          /* formats 16..18's: up to knit's osc 2 fine */
/* the random player's one octave knob before 19 (TP_P4, 0..24: PR #13's path about its centre) as down * 4 + up */
static const uint8_t OLD_OCT[25] = {15, 11, 7, 14, 10, 6, 13, 9, 5, 12, 8, 4, 0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15};
/* before 23 (upstream 48f22b6's 21): the arp's nine speeds without the dotted ones (1/4 1/4T 1/8 1/8T 1/16 1/16T 1/32
 * 1/32T 1/64; past 8 played as 1/64) and the delay's eight times, the knob in eighths (1/32 1/32D 1/16 1/16D 1/8 1/8D 1/4
 * 1/2). Each moves to the same speed or time in today's tables (synth.h ARPSPD, fx.h FX_DL_N), so the project plays as it
 * did, at any tempo (tests/host/migrate23_audio.sh). Only an arp track's speed and its speed's locks: elsewhere TP_P1 is a
 * strum's roll or random's note % (and zero on any other player: settings_valid) */
static const uint8_t OLD_DLY[8] = {0, 2, 3, 5, 6, 8, 9, 10};   /* the old eighth's time in fx.h's elevenths */
/* a lock's old speed: past 8 the old sequencer played 1/64 (seq.c's clamp then) */
static uint8_t old_arp(uint8_t v) { return v == LOCK_NONE ? v : v > 8u ? 10u : (uint8_t)(v + (v > 0u) + (v > 2u)); }
static int arp_par(const uint8_t *p)            /* the stored player in force is the arp (seq.c gen_pl's rule) */
{
    return plp_eff(p[TP_ENGINE] == EG_DRUMLINE ? PLK_KIT : PLK_SYNTH, p[TP_PLAYER]) == PL_ARP;
}
static int arp_track(int t) { return arp_par(proj.trk[t].par); }
/* an arp track's stored speed before 23, moved in settings_valid BEFORE its range clamp (sm B3 fix 1, I1): past 8 the old
 * load clamped it to its default, 1/16 (old 4), so it moves to 1/16 (ARP_1_16), not to 1/64 as a lock past 8 does */
static uint8_t old_arp_par(uint8_t v) { return v > 8u ? (uint8_t)ARP_1_16 : old_arp(v); }
/* FX I's delay time before 23 (sm B3 fix 1, I2: a fixed fact, not engine_fx_has: at power-on project_load runs before
 * engine_init, its slots empty). Only FX I has the delay's lines (engine.c engine_init: FX II the reverb's), so a delay
 * picked on FX II, which no picker offers, plays the chorus and its TIME is the chorus's rate: kept */
static __attribute__((noinline)) void migrate23_settings(void)
{
    uint8_t *p = proj.trk[AUX_FX1].par;
    int d = OLD_DLY[(p[TP_E1] & 127u) >> 4];
    if (fx_pick_type(p[TP_ENGINE] % NFXPICK) == FXT_DELAY && fx_delay_div(p[TP_E1]) != d)
        p[TP_E1] = (uint8_t)fx_delay_mid(d);       /* (the middle of its eleventh; a time already in it kept: 72, the
                                                    * old default 1/8, stays) */
}
/* The stream's own format (sm B3 fix 2): the settings and the stream are saved apart (settings first), and 22's stream and
 * 23's have the same length, so the settings' format cannot say whether the stream's arp-speed locks have moved (a torn
 * save leaves 23's settings beside 22's stream, or the other way). The stream carries a mark: the machine block's rsv2[0]
 * in the saved bytes (project_write sets it around the measure and the save, then puts RAM's byte back), read by
 * load_stream before the load's normalisation and cleared in RAM. Every stream before 23 has it zero: shorter layouts have
 * no machine block (patterns_upgrade zeroes the tail), and format 22's writer (2974d03) never wrote rsv2: only mach_clamp
 * names it, zeroing it at every load, and no other code copies a whole block or patterns_t over it. The mark is the
 * stream's format: a later format's stream migration (the fugue's 24) sets 24 and runs its own move iff the mark is
 * under 24, as migrate23_locks runs iff it is under 23 */
#define STREAM_MARK 23u
static uint8_t stream_mark;                     /* the loaded stream's mark (0: format 22 or older) */
/* formats 15..18 (sm B5 fix 1, M4): a random track's locks on its one octave knob (TP_P4, 0..24) split as the knob is
 * (OLD_OCT): the octaves down stay in the lane, the octaves up go to a TP_RUP lane of the same pattern. With no lane slot
 * free for it the up part is dropped (the down part kept): a project of 96 lanes, none seen. Run before patterns_clamp,
 * which would hold 14 at 3 */
static __attribute__((noinline)) void migrate19_locks(void)
{
    for (int k = 0; k < NLANE; k++) {
        lane_t *L = &pats.lane[k];
        int u;
        if (!L->used || L->param != TP_P4 || L->trk >= NTRK || L->pat >= NPATT ||
            plp_load(proj.trk[L->trk].par[TP_ENGINE] == EG_DRUMLINE ? PLK_KIT : PLK_SYNTH, proj.trk[L->trk].par[TP_PLAYER]) != PL_RAND)
            continue;
        u = lane_alloc(pats.lane, L->trk, L->pat, TP_RUP);
        for (int i = 0; i < NSTEP; i++)
            if (L->val[i] != LOCK_NONE) {
                uint8_t v = OLD_OCT[L->val[i] < 25u ? L->val[i] : 12u];
                L->val[i] = (uint8_t)(v >> 2);
                if (u >= 0)
                    pats.lane[u].val[i] = (uint8_t)(v & 3u);
            }
    }
}
static __attribute__((noinline)) void migrate23_locks(void)   /* (after the stream: the tracks' players as loaded) */
{
    for (int k = 0; k < NLANE; k++) {
        lane_t *L = &pats.lane[k];
        if (L->used && L->param == TP_P1 && L->trk < NTRK && arp_track(L->trk))
            for (int i = 0; i < NSTEP; i++)
                L->val[i] = old_arp(L->val[i]);
    }
}
typedef char settings_head_fits[(SET_HDR + 4u + 64u <= PLAT_STORE_MAX && SET_OLD == 3804u) ? 1 : -1];   /* (format 14's size) */
typedef char trk_layout[(offsetof(trk_t, name) == NTP && sizeof(trk_t) == NTP + NAME_LEN + 4u) ? 1 : -1];
typedef char preset_packed[(sizeof(user_preset_t) == NAME_LEN + 2u + NTP_SOUND) ? 1 : -1];   /* (no padding) */
#define PRESET_OLD (NAME_LEN + 1u + NTP_SOUND)                    /* formats 6..8: a user preset without its fine */
#define PRESETS_V7 (4u + NUSER_PRESETS * PRESET_OLD)              /* 6, 7: the user presets alone */
#define OLD_KITS 4u                                               /* formats 8..10: four user kits */
#define PRESETS_V8 (PRESETS_V7 + OLD_KITS * KIT_LEN)              /* 8: the user kits after them */
#define PRESETS_KITS (4u + (uint32_t)sizeof user_presets)         /* 9: where the kits start */
#define PRESETS_LEN (PRESETS_KITS + NUSER_KITS * KIT_LEN)
#define PRESETS_V10 (PRESETS_KITS + OLD_KITS * KIT_LEN)          /* 9, 10: four kits */
typedef char presets_fit[(PRESETS_LEN <= PLAT_STORE_MAX && PRESETS_V7 == 836u) ? 1 : -1];
#define PRESETS_FORMAT 11u               /* 11: eight user kits (10 and 9 held four, loaded as K1..K4);
                                          * 10: as 9, its kits' keys on the new models (11..20: keys_fix leaves them);
                                          * 9: knit's osc 2 fine (user_preset_t o2fine), the kits after; 8: the user kits;
                                          * 7: the filter type off (FT_DYNAMIC) moved past bp12 (TP_FTYPE 4/5 swap, below);
                                          * 6: the octave (TP_OCT); 5: the engine's second page (TP_X1..X4); 4: no tape send (TP_SENDT);
                                          * 3: the character stage; 2: engine 0 is weft */

static uint32_t packed_len;             /* the last save's (or load's) packed stream, bytes */
int project_mem_pct(void) { return (int)((packed_len * 100u + STREAM_CAP - 1u) / STREAM_CAP); }

/* ---- defaults ------------------------------------------------------------------------------- */
#if MOD_SONG
int preset_of_ref(int eng, uint16_t ref)        /* the factory preset of engine eng a scene's reference names (seq/mach.h) */
{
    for (int k = 0; ref && ref < SND_USER && k < NPRESETS; k++)
        if (PRESETS[k].par[TP_ENGINE] == eng && snd_ref_factory(PRESETS[k].name) == ref)
            return k;
    return -1;
}
#endif

static void apply_preset(trk_t *t, int k)
{
    int i;
    if (k < 0 || k >= NPRESETS)
        return;
    for (i = 0; i < NTP_SOUND; i++)
        t->par[i] = PRESETS[k].par[i];
    t->par[TP_O2FINE] = 64;
    for (i = 0; i < NAME_LEN - 1 && PRESETS[k].name[i]; i++)
        t->name[i] = PRESETS[k].name[i];
    t->name[i] = 0;
}

static int preset_named(int engine, const char *word)   /* the engine's first preset whose name has the word */
{
    int k, first = preset_first(engine);
    for (k = 0; k < NPRESETS; k++) {
        const char *n = PRESETS[k].name, *w;
        int j;
        if (PRESETS[k].par[TP_ENGINE] != engine)
            continue;
        for (j = 0; n[j]; j++) {
            int m = 0;
            for (w = word; w[m] && n[j + m]; m++) {
                char a = n[j + m], b = w[m];
                if (a >= 'A' && a <= 'Z')
                    a = (char)(a + 32);
                if (a != b)
                    break;
            }
            if (!w[m])
                return k;
        }
    }
    return first;
}

static void set_name(trk_t *t, const char *s)
{
    int i;
    for (i = 0; i < NAME_LEN - 1 && s[i]; i++)
        t->name[i] = s[i];
    t->name[i] = 0;
}

/* the shared LFO's knobs (synth.h: the conductor's LFO slots) at their start: off, 1 bar, no amount, the cutoff,
 * no track, on a kit every sound */
static void glfo_defaults(uint8_t *p)
{
    p[TP_LTYPE] = 0;
    p[TP_LSPEED] = 4;
    p[TP_LAMT] = 64;
    p[TP_LDEST] = GD_CUT;
    p[TP_LX] = p[TP_LX2] = 0;
    p[TP_P1] = 0;                                         /* (on a kit: every sound) */
}
static void aux_defaults(void)
{
    int t, k;
    for (t = NTRK; t < NALLTRK; t++) {
        uint8_t *p = proj.trk[t].par;
        sound_default(p, EG_KNIT);                       /* mix and sends at their defaults */
        for (k = TP_ENGINE; k <= TP_E4; k++)
            p[k] = 0;
        p[TP_LEVEL] = 100;
        p[TP_PAN] = 64;
        p[TP_SEND1] = p[TP_SEND2] = 0;
        p[TP_CHAN] = 0;
        p[TP_BRAIN] = 0;
    }
    glfo_defaults(proj.trk[AUX_BRAIN].par);
    set_name(&proj.trk[AUX_BRAIN], "conductor");
    set_name(&proj.trk[AUX_PUNCH], "throws");
    set_name(&proj.trk[AUX_FX1], "delay");
    set_name(&proj.trk[AUX_FX2], "reverb");
    /* the notebook's default project: FX I a delay, FX II the lush reverb, each with its printed defaults
     * (fx.h FXT_DEFAULT, RV_LUSH_DEFAULT); the FX I track's second send feeds its return into FX II */
    proj.trk[AUX_FX1].par[TP_ENGINE] = FXT_DELAY;
    proj.trk[AUX_FX2].par[TP_ENGINE] = FXT_REVERB + RV_LUSH;
    for (k = 0; k < 4; k++) {
        proj.trk[AUX_FX1].par[TP_E1 + k] = FXT_DEFAULT[FXT_DELAY][k];
        proj.trk[AUX_FX2].par[TP_E1 + k] = RV_LUSH_DEFAULT[k];
    }
    proj.trk[AUX_FX1].par[TP_CUT] = 127;                 /* low-pass open */
    proj.trk[AUX_FX1].par[TP_FENV] = 40;                 /* the high-pass: the echoes from 130 Hz (no mud) */
    proj.trk[AUX_FX2].par[TP_CUT] = 127;
    proj.trk[AUX_FX2].par[TP_FENV] = 52;                 /* the reverb from 230 Hz: the kick and the bass stay dry */
    proj.trk[AUX_FX1].par[TP_FX_WIDTH] = proj.trk[AUX_FX2].par[TP_FX_WIDTH] = 127;   /* the delay's bounce: full */
}

/* a new band: T2-T8 each a random factory preset of a part, so a project starts as one: a bass, a polyphonic synth,
 * a pad, a mono lead, keys, an effect, a pluck or bell (never an absent engine's: synth.h eg_absent); the kit (T1)
 * stays. The tracks keep their mix, player and following (a preset is the sound part) */
void project_random_sounds(uint32_t seed)
{
    static const uint8_t ROLES[NTRK - 1][3] = {
        {RL_BASS, RL_BASS, RL_BASS}, {RL_CHORD, RL_STAB, RL_BRASS}, {RL_PAD, RL_PAD, RL_STRINGS},
        {RL_LEAD, RL_LEAD, RL_LEAD}, {RL_KEYS, RL_KEYS, RL_KEYS}, {RL_FX, RL_FX, RL_FX}, {RL_PLUCK, RL_BELL, RL_VOICE}};
    static const uint8_t VMODE[NTRK - 1] = {VM_MONO, VM_POLY, VM_POLY, VM_MONO, VM_POLY, 0xFF, 0xFF};   /* 0xFF: its own */
    uint32_t r = seed ? seed : 0x9E3779B9u;
    for (int t = 1; t < NTRK; t++) {
        int n = 0, k, pick = -1;
        const uint8_t *rl;
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        rl = ROLES[t - 1];
        for (k = 0; k < NPRESETS; k++) {                 /* reservoir: one of the matching presets, evenly */
            int eg = PRESETS[k].par[TP_ENGINE], role = PRESETS[k].role;
            if (eg_absent(eg) || eg == EG_DRUMLINE ||
                (role != rl[0] && role != rl[1] && role != rl[2]))
                continue;
            n++;
            r ^= r << 13, r ^= r >> 17, r ^= r << 5;
            if (r % (uint32_t)n == 0)
                pick = k;
        }
        if (pick < 0)
            continue;
        apply_preset(&proj.trk[t], pick);
        if (VMODE[t - 1] != 0xFF && PRESETS[pick].par[TP_ENGINE] != EG_ACID)   /* (acid: its one mode) */
            proj.trk[t].par[TP_VMODE] = VMODE[t - 1];
    }
}

/* the FM-1's own settings, not a project's: Setup's list (the lights, the clock, MIDI notes, USB audio, the autosave,
 * loop throws, CC OUT, SCENES OUT, Bluetooth) and the theme. A new project starts with them and a project loaded
 * takes them (app.h project_device_get / put around the load) */
#define DEV_BITS (4u | 8u | 16u | 32u | 64u | 128u)   /* rsv[2]: pages.c AUTOSAVE_OFF, LOOP_FREE, CC_OUT_OFF, SCENES_OUT,
                                                        * bt.c BT_AUDIO_ON, BT_MIDI_OFF */
#define DEV_BITS3 1u                                   /* rsv[3]: pages.c CC_IN_ENDLESS */
static struct { uint8_t theme, bits, bits3, lights, clock, notes, usb; } dev;
void project_device_get(void)
{
    dev.theme = proj.rsv[1];
    dev.bits = (uint8_t)(proj.rsv[2] & DEV_BITS);
    dev.bits3 = (uint8_t)(proj.rsv[3] & DEV_BITS3);
    dev.lights = proj.lights;
    dev.clock = proj.clock;                               /* (Setup sets them and seq's together) */
    dev.notes = proj.send_notes;
    dev.usb = proj.usb_full;
}
void project_device_put(void)
{
    proj.rsv[1] = dev.theme;
    proj.rsv[2] = (uint8_t)((proj.rsv[2] & ~DEV_BITS) | dev.bits);
    proj.rsv[3] = (uint8_t)((proj.rsv[3] & ~DEV_BITS3) | dev.bits3);
    proj.lights = dev.lights;
    proj.clock = dev.clock;
    proj.send_notes = dev.notes;
    proj.usb_full = dev.usb;
}

void project_defaults(void)
{
    static const uint8_t ORDER[NTRK] = {EG_DRUMLINE, EG_KNIT, EG_RAYON, MOD_JACQUARD ? EG_JACQUARD : EG_KNIT,   /* (T4:
                                        * knit in a build without the jacquard module, tools/mods.py) */
                                        EG_KNIT, EG_BELLOWS, EG_CANE, MOD_VOILE ? EG_VOILE : EG_KNIT};   /* (T8
                                        * likewise without the voile module) */
    int t, k;
    uint8_t *z = (uint8_t *)&proj, keep = proj.magic == PROJ_MAGIC;   /* (a project before it: the FM-1's settings
                                                                     * carried over; at the first start, none) */
    if (keep)
        project_device_get();
    for (k = 0; k < (int)sizeof proj; k++)
        z[k] = 0;
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    proj.name[0] = 'N';
    proj.name[1] = 'E';
    proj.name[2] = 'W';
    proj.name[3] = 0;
    proj.tempo_x10 = 1200;
    proj.swing = 0;                                       /* unused (a reserved byte) */
    proj.groove = GR_SWING;                               /* the project's groove type; each track's amount is 0 */
    proj.metronome = 1;                                   /* while recording */
    proj.lights = 1;
    proj.clock = SEQ_CLK_RECEIVE;                         /* follows a MIDI clock in (0.7: sent clock, followed one) */
    proj.send_notes = 1;                                  /* MIDI notes out (each track on its channel: below) */
    proj.one_core = 0;
    proj.usb_full = 0;
    if (keep)
        project_device_put();
    proj.scene = 0;
    proj.trk_sel = 0;
    for (t = 0; t < NTRK; t++) {
        trk_t *tr = &proj.trk[t];
        sound_default(tr->par, ORDER[t]);
        if (ORDER[t] == EG_DRUMLINE) {
            for (k = 0; k < DL_NSOUND; k++) {
                int j;
                for (j = 0; j < DP_N; j++)
                    tr->par[TP_DRUM(k, j)] = DL_DEFAULT_KIT[k][j];
            }
            tr->par[TP_A] = 0;                            /* the track-wide drum envelope, neutral (drumline.c): */
            tr->par[TP_D] = 0;                            /* funk 0, attack 0, random 0, length 64 */
            tr->par[TP_S] = 0;
            tr->par[TP_R] = 64;
            set_name(tr, "kit");
        } else if (t == 1) {
            apply_preset(tr, preset_named(EG_KNIT, "sub"));     /* knit's round sub under everything */
        } else {
            apply_preset(tr, preset_first(ORDER[t]));
        }
        if (!tr->name[0])
            set_name(tr, EG_NAME[ORDER[t]]);
        tr->par[TP_ENGINE] = ORDER[t];                    /* (a preset carries its engine; the kit keeps its own) */
        tr->par[TP_BRAIN] = t ? 1 : 0;                    /* the melodic tracks follow the brain from the start
                                                           * (the notebook: "several tracks are routed by default") */
        tr->par[TP_CHAN] = 1;                             /* MIDI OUT on: track N's notes on channel N
                                                           * (with Setup's NOTES) */
    }
    aux_defaults();
    /* the master: the EQ flat, the color off (tape when on: amount 40, tone 64, all wet), the groups at unity, a touch
     * of compression */
    for (k = 0; k < NMS; k++)
        proj.master[k] = 64;
    proj.master[MS_RSV3] = 0;
    proj.master[MS_CTYPE] = MC_OFF;
    proj.master[MS_CAMT] = 40;
    proj.master[MS_CMIX] = 127;
    proj.master[MS_PERC] = 100;
    proj.master[MS_MEL] = 100;
    proj.master[MS_COMP] = 30;
    proj.master[MS_PUMP] = 0;                             /* the pump off; when on: by the kick, X0X's release, */
    proj.master[MS_PUMP_BY] = PB_KICK;                    /* accented hits deeper */
    proj.master[MS_PUMP_REL] = MS_PUMP_REL_DEF;
    proj.master[MS_PUMP_ACC] = 1;
    proj.master[MS_LEVEL] = 100;
    patterns_init(&pats);
}

/* ---- validation ----------------------------------------------------------------------------- */

/* the settings came whole (CRC): what the engine indexes with is checked, a knob out of its range
 * (a build whose ranges moved) is clamped, not a reason to lose the project */
/* development builds had 21 more kit models (11..31, removed 2026-10-23): a key saved with one, in a project before format
 * 17 or a kit before presets format 10 (dev: those numbers are now the x models, sophie and clang), gets the built-in model
 * for its part, from its defaults (an open hat's long). Any other number past the models: a kick */
static void keys_fix(uint8_t *p, int dev)
{
    static const uint8_t PART[21] = {DM_KICK, DM_TOM, DM_CONGA, DM_FM, DM_SNARE, DM_CLAP, DM_KICK, DM_HIHAT,
                                     DM_HIHAT, DM_HIHAT, DM_CLAP, DM_SHAKER, DM_RESO, DM_KICK, DM_SNARE, DM_TOM,
                                     DM_CLAP, DM_CLAP, DM_FM, DM_HIHAT, DM_HIHAT};
    for (int key = 0; key < DL_NSOUND; key++) {
        int m = p[TP_DRUM(key, DP_MODEL)];
        if (dev ? m < DM_SAMPLE + 1 : m < NDM || (m >= DM_PACK0 && m < DM_RESERVED_END))
            continue;                            /* (a model, or a reserved pack number 64..72: kept as stored, silent
                                                  * where this build has no row for it, Fiber Art F9) */
        p[TP_DRUM(key, DP_MODEL)] = dev && m - (DM_SAMPLE + 1) < 21 ? PART[m - (DM_SAMPLE + 1)] : DM_KICK;
        for (int k = 0; k < 4; k++) {
            p[TP_DRUM(key, DP_K1 + k)] = DM_DEFAULT[dm_row(p[TP_DRUM(key, DP_MODEL)])][k];   /* (a core model: its row) */
            p[TP_DRUMX(key, k)] = 0;
        }
        if (dev && (m == 19 || m == 20 || m == 31))   /* (the open hat and the cymbals) */
            p[TP_DRUM(key, DP_K2)] = 88;
    }
}

/* a key's knob 1..8 (p's parameter k) on a model number this build has no row for (a reserved pack number kept by
 * keys_fix): it has no range here, its value kept as stored for a build that plays it */
static int knob_rowless(const uint8_t *p, int k)
{
    int key = tp_is_dkey(k) ? (k - TP_DRUM0) / DP_N : tp_is_dknob2(k) ? (k - TP_DRUMX0) / DPX_N : -1;
    int j = tp_is_dkey(k) ? (k - TP_DRUM0) % DP_N : DP_K1;
    return key >= 0 && j >= DP_K1 && j <= DP_K4 && dm_row(p[TP_DRUM(key, DP_MODEL)]) < 0;
}

/* a sound that holds an absent engine (synth.h eg_absent: sample and slice, removed by cut 1, 2026-11-04; jacquard in a
 * build without the module, S11) is knit's, its
 * four knobs and second page at knit's defaults, the rest of the sound kept (a project, a user preset, an engine write) */
static void sound_to_knit(uint8_t *p)
{
    p[TP_ENGINE] = EG_KNIT;
    for (int k = 0; k < 4; k++) {
        p[TP_E1 + k] = tp_info(TP_E1 + k, EG_KNIT)->def;
        p[TP_X1 + k] = tp_info(TP_X1 + k, EG_KNIT)->def;
    }
}

static int settings_valid(settings_t *s)
{
    int t, k;
    if (s->magic != PROJ_MAGIC || !FORMAT_OK(s->format))
        return 0;
    if (s->tempo_x10 < 400u || s->tempo_x10 > 3000u || s->scene >= NSCENE || s->trk_sel >= NALLTRK)
        return 0;
    if (s->trk_sel == AUX_WEAVE)                 /* (the WEAVE track: stubbed since 2026-11-04, never selected: T1) */
        s->trk_sel = 0;
    if (s->groove >= NGROOVE)
        s->groove = GR_SWING;
    s->name[NAME_LEN - 1] = 0;
    for (t = 0; t < NALLTRK; t++) {
        uint8_t *p = s->trk[t].par;
        s->trk[t].name[NAME_LEN - 1] = 0;
        if (t < NTRK && p[TP_ENGINE] >= NENGINE)
            return 0;
        if (t >= AUX_FX1 && p[TP_ENGINE] >= NFXPICK)
            return 0;
        if ((t == AUX_FX1 || t == AUX_FX2) && fx_pick_load(p[TP_ENGINE]) != p[TP_ENGINE]) {   /* the phaser (cut
                                                  * 2026-11-04): the chorus at the chorus's knobs; its filter page kept */
            p[TP_ENGINE] = (uint8_t)fx_pick_load(p[TP_ENGINE]);
            for (k = 0; k < 4; k++)
                p[TP_E1 + k] = FXT_DEFAULT[FXT_CHORUS][k];
        }
        if (t < NTRK && eg_absent(p[TP_ENGINE]))   /* sample, slice, an absent jacquard (knit, its four knobs and second page at their
                                                  * defaults) */
            sound_to_knit(p);
        if (t < NTRK && ct_gone(p[TP_CTYPE]))   /* the ring (cut 2026-11-15, synth.h CT_GONE4): off, the stage's other
                                                  * knobs kept */
            p[TP_CTYPE] = CT_OFF;
        if (t < NTRK)
            keys_fix(p, s->format < 17u);
        if (t < NTRK && s->format < 23u && arp_par(p))   /* (before the clamp: an old speed past 8 is the old load's 1/16) */
            p[TP_P1] = old_arp_par(p[TP_P1]);
        if (t < NTRK)
            for (k = 0; k < NTP; k++) {
                const tp_info_t *i = tp_info_par(k, p);   /* the ranges depend on the player and LFO type */
                if (i && i->kind != PK_DMODEL && !knob_rowless(p, k) && (p[k] < i->lo || p[k] > i->hi))   /* (a key's
                                                  * model: keys_fix's) */
                    p[k] = i->def;
            }
        if (t < NTRK)                                 /* a player the track does not offer (the reserved 4, a stub) loads as OFF; the */
            p[TP_PLAYER] = (uint8_t)plp_load(p[TP_ENGINE] == EG_DRUMLINE ? PLK_KIT : PLK_SYNTH, p[TP_PLAYER]);   /* byte is read raw */
    }
    for (k = 0; k < NMS; k++)
        if (s->master[k] > master_max(k))
            s->master[k] = (uint8_t)master_max(k);
    return 1;
}

/* the patterns came from the flash whole (CRC): only the fields the sequencer indexes with are
 * clamped, so a stray value never reaches past an array */
static void patterns_clamp(void)
{
    int t, p, k;
    for (t = 0; t < NSEQT; t++)
        for (p = 0; p < NPATT; p++) {
            tpat_t *tp = &pats.pat[t][p];
            if (tp->len < 1 || tp->len > NSTEP)
                tp->len = 16;
            if (tp->scale >= NTS)
                tp->scale = TS_1;
            if (tp->groove < -99 || tp->groove > 99)      /* the track's groove amount */
                tp->groove = 0;
            if (tp->nlen > 100)                           /* the note length, % of a step */
                tp->nlen = 50;
            if (tp->quant > 100)
                tp->quant = 100;
            for (k = 0; k < NSTEP; k++) {
                step_t *s = &tp->st[k];
                if (t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE)
                    kit_set(s, kit_mask(s));              /* a kit step: its sounds' bits only */
                if (s->comp >= NSC)
                    s->comp = SC_NONE;
                if (s->comp2 >= NSC)
                    s->comp2 = SC_NONE;
                if (s->cond >= COND_AB + COND_NAB)
                    s->cond = 0;
            }
        }
    for (k = 0; k < NLANE; k++) {
        lane_t *l = &pats.lane[k];
        if (l->used && (l->trk >= NALLTRK || l->pat >= NPATT || (l->param >= NTP && !lane_is_note(l->param))))
            l->used = 0;                  /* (a drum step's tune lane is no parameter: kept; it was dropped before 10) */
        if (l->used && lane_is_hit(l->param))                   /* a kit hit's settings: an index into pats.hit */
            for (int st = 0; st < NSTEP; st++)
                if (l->val[st] >= NHIT)
                    l->val[st] = LOCK_NONE;
        if (l->used && !lane_is_note(l->param)) {                /* a value past the parameter's range would reach the voices unclamped */
            const tp_info_t *i = tp_info_par(l->param, proj.trk[l->trk].par);
            int st;
            if (i)
                for (st = 0; st < NSTEP; st++) {
                    int v = l->val[st];
                    if (v == LOCK_NONE)
                        continue;
                    if (i->kind == PK_DMODEL) {           /* a key's model: as keys_fix, a model or a reserved pack
                                                           * number 64..72 kept as stored (silent without a row here);
                                                           * any other number (a hole, also inside a live scale) no lock:
                                                           * never a model it was not */
                        if (dm_row(v) < 0 && !(v >= DM_PACK0 && v < DM_RESERVED_END))
                            l->val[st] = LOCK_NONE;
                    } else if (v > i->hi)
                        l->val[st] = i->hi;
                    else if (l->param == TP_CTYPE && ct_gone(v))   /* a lock on the cut ring: off's (as a track's) */
                        l->val[st] = CT_OFF;
                }
        }
    }
    for (k = 0; k < NHIT; k++) {
        hit_t *h = &pats.hit[k];
        if (h->comp >= NSC)
            h->comp = SC_NONE;
        if (h->comp2 >= NSC)
            h->comp2 = SC_NONE;
        if (h->cond >= COND_AB + COND_NAB)
            h->cond = 0;
    }
    for (k = 0; k < NSCENE; k++) {
        scene_t *sc = &pats.scene[k];
        for (t = 0; t < NSEQT; t++)
            if (sc->pat[t] >= NPATT)
                sc->pat[t] = 0;
        if (sc->brain_scale >= NBS)
            sc->brain_scale = 0;
        if (sc->brain_key >= 12)
            sc->brain_key = 0;
    }
    if (pats.song.len > NSONG)
        pats.song.len = NSONG;
    for (k = 0; k < NSONG; k++) {
        if (pats.song.slot[k].scene >= NSCENE)
            pats.song.slot[k].scene = 0;
        if (pats.song.slot[k].rep < 1)
            pats.song.slot[k].rep = 1;
        if (pats.song.slot[k].rep > SONG_BARS)
            pats.song.slot[k].rep = SONG_BARS;
    }
    gen_clamp(&pats);                                         /* the generator block: version, tags, ranges (kit view kept raw) */
    mach_clamp(&pats.mach);                                   /* the machine block: version, ranges, the players offered (seq/mach.h) */
#if MOD_SONG
    for (k = 0; k < MACH_NSC * MACH_NTRK; k++) {              /* a scene's sound (Task 5, ruling M6): an engine this build
                                                               * leaves out is knit's, as a track's; a factory reference no
                                                               * preset of that engine has here, the track's own (a user
                                                               * slot's: checked at use, the presets load apart) */
        mach_trk_t *m = &pats.mach.sc[k / MACH_NTRK].trk[k % MACH_NTRK];
        if (eg_absent(m->eng))
            m->eng = EG_KNIT;
        if (m->snd && m->snd < SND_USER && m->eng != EG_DRUMLINE && preset_of_ref(m->eng, m->snd) < 0)
            m->snd = 0;
    }
#endif
}

/* ---- objects -------------------------------------------------------------------------------- */

/* the object buffer: an object read or written within one call (and samples.c's upload staging, between the frames
 * of an upload); in the pool, and lent to fm1-base's restore and resource transfer (app.h APP_BACKUP_BUF, sm B2c):
 * after one, nothing in it is kept */
uint8_t loom_io_buf[PLAT_STORE_MAX] __attribute__((aligned(4))) PLAT_POOL;
#define io_buf loom_io_buf

/* what each object last held on the flash (a hash of its payload), so a save writes only the
 * objects that changed: a save of a tweaked pattern usually erases one or two sectors, not seven */
static uint32_t stored_hash[OBJ_NOBJ];
static uint8_t stored_known[OBJ_NOBJ];
/* which slots hold a project, as project_exists last read them (a bit a slot): HOME's list asks every frame (LOAD
 * PROJECT, SAVE TO on another slot), and a store read keeps interrupts off a while, so the LED scan stalls (the black
 * keys' mid level flickered). Forgotten at every write and a restore (upstream 969c5c0) */
static uint8_t slot_known, slot_have;
_Static_assert(NPROJ <= 8, "a bit a slot");
static uint32_t hash_of(const uint8_t *p, uint32_t n)        /* FNV-1a */
{
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static uint32_t crc32_of(const uint8_t *p, uint32_t n)       /* zlib CRC-32, 4 bits per step */
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return ~c;
}

/* the object is the n bytes of io_buf; written only if they changed. Not while a backup streams (app_backup_hold:
 * it reads the objects one by one) */
static uint8_t store_held;
static int save_buf(uint32_t obj, uint32_t n)
{
    uint32_t h = hash_of(io_buf, n);
    int rc;
    if (stored_known[obj] && stored_hash[obj] == h)
        return 0;                                    /* the flash already holds exactly this */
    if (store_held)
        return -2;
    rc = loom_store_save(obj, io_buf, n);
    slot_known = 0;
    stored_known[obj] = rc == 0;
    stored_hash[obj] = h;
    return rc;
}

/* ---- the packed stream ---------------------------------------------------------------------- */

static uint8_t stream_obj[NSTREAM];                   /* the slot's stream objects, OBJ_PROJ(slot, 1..) */

/* the writer: fills io_buf after the object's header and writes it when full (measure: counts only) */
typedef struct {
    int measure, k, err;
    uint32_t fill, total;
} st_out_t;

static int st_flush(st_out_t *o)
{
    int rc = save_buf(stream_obj[o->k], o->fill);
    o->k++;
    o->fill = 4u;
    put32(io_buf, PROJ_STREAM);
    return rc;
}

static int st_put(void *ctx, const uint8_t *p, uint32_t n)
{
    st_out_t *o = ctx;
    o->total += n;
    if (o->measure)
        return o->total > STREAM_CAP ? -1 : 0;
    while (n) {
        if (o->fill == PLAT_STORE_MAX) {
            if (o->k + 1 >= NSTREAM || st_flush(o)) {
                o->err = 1;
                return -1;
            }
        }
        io_buf[o->fill++] = *p++;
        n--;
    }
    return 0;
}

/* the packed stream's length (packed_len); -7: over STREAM_CAP */
static int stream_measure(void)
{
    st_out_t o = {1, 0, 0, 0, 0};
    lz_sink_t sink = {st_put, &o};
    if (lz_compress((const uint8_t *)&pats, RAW_LEN, &sink))
        return -7;
    packed_len = o.total;
    return 0;
}
/* the objects a save of the settings and a stream of packed_len writes: the pool's room it needs */
static int save_objects(void)
{
    uint32_t first = PLAT_STORE_MAX - STREAM_HDR, rest = PLAT_STORE_MAX - 4u;
    return 2 + (packed_len > first ? (int)((packed_len - first + rest - 1u) / rest) : 0);
}
/* the stream written (stream_measure first: packed_len) */
static int save_stream(void)
{
    const uint8_t *raw = (const uint8_t *)&pats;
    uint32_t crc = crc32_of(raw, RAW_LEN);
    st_out_t o = {0, 0, 0, 0, 0};
    lz_sink_t sink = {st_put, &o};
    o.total = 0;
    o.fill = STREAM_HDR;
    put32(io_buf, PROJ_STREAM);
    put32(io_buf + 4, RAW_LEN);
    put32(io_buf + 8, crc);
    put32(io_buf + 12, packed_len);
    if (lz_compress(raw, RAW_LEN, &sink) || o.err || st_flush(&o))
        return -3;
    while (o.k < NSTREAM)                             /* the objects past the stream: empty (none: in a pooled store
                                                       * they take no sector; nothing reads past the packed length) */
        if (save_buf(stream_obj[o.k++], 0))
            return -3;
    return 0;
}

/* the reader: the objects in turn, from io_buf */
typedef struct {
    int k, n;
    uint32_t pos, left, prev;                         /* prev: bit k, object k from its previous copy */
} st_in_t;

static int stream_obj_load(int k, uint32_t prev)      /* object k of the stream into io_buf, its copy per prev */
{
    return (prev >> k) & 1u ? plat_store_load_prev(stream_obj[k], io_buf, sizeof io_buf)
                            : plat_store_load(stream_obj[k], io_buf, sizeof io_buf);
}

static int st_get(void *ctx)
{
    st_in_t *s = ctx;
    if (!s->left)
        return -1;
    while (s->pos >= (uint32_t)s->n) {
        if (++s->k >= NSTREAM)
            return -1;
        s->n = stream_obj_load(s->k, s->prev);
        if (s->n < 4 || get32(io_buf) != PROJ_STREAM)
            return -1;
        stored_known[stream_obj[s->k]] = !((s->prev >> s->k) & 1u);   /* a previous copy: written again next save */
        stored_hash[stream_obj[s->k]] = hash_of(io_buf, (uint32_t)s->n);
        s->pos = 4u;
    }
    s->left--;
    return io_buf[s->pos++];
}

/* 0 = loaded; -1 = not there or not good (pats then holds garbage). An older layout's stream (formats 12 to 17 without
 * the generator block, 11, 10: its own length says which) is a prefix of this one: the rest is zeroed (a failed longer
 * attempt among the previous copies may have left garbage there: the generators then read off) and 10 and 11 are migrated */
static int load_stream(int n, uint32_t prev)
{
    uint8_t *raw = (uint8_t *)&pats;
    uint32_t crc = get32(io_buf + 8), plen = get32(io_buf + 12), len = get32(io_buf + 4);
    int kind = patterns_stream_kind(len);
    st_in_t s = {0, n, STREAM_HDR, plen, prev};
    lz_src_t src = {st_get, &s};
    if (n < (int)STREAM_HDR || kind == PS_BAD || plen > STREAM_CAP || !proj_stream_ok(load_format, len))
        return -1;                                /* (its own length says its layout: settings saved alone, as this
                                                   * format's, before a power cut beside format 10's patterns, load it
                                                   * as a prefix; 19 and 20 never take the generator block, a previous
                                                   * copy's neither) */
    stored_known[stream_obj[0]] = !(prev & 1u);
    stored_hash[stream_obj[0]] = hash_of(io_buf, (uint32_t)n);
    if (lz_decompress(&src, raw, len) || crc32_of(raw, len) != crc)
        return -1;
    patterns_upgrade(&pats, len);                 /* the tail an older layout lacks is zeroed (the hit settings, the generators); 10 and 11 migrated */
    stream_mark = pats.mach.rsv2[0];              /* (the stream's own format, before any normalisation: STREAM_MARK) */
    pats.mach.rsv2[0] = 0;
    if (kind == PS_F10 || kind == PS_F11)
        load_format = kind == PS_F10 ? 10u : 11u;
    else if (kind == PS_PRE && load_format > 17u)
        load_format = 17u;
    else if (kind == PS_F18 && load_format > 20u)
        load_format = 20u;                        /* (21's settings beside 18..20's stream, a torn save: saved whole next) */
    else if (kind == PS_F21 && load_format > 21u)
        load_format = 21u;                        /* (22's settings beside 21's stream: the same, the machine block zero) */
    packed_len = plen;
    return 0;
}

/* ---- the settings object ------------------------------------------------------------------- */

typedef struct { uint32_t fill; } set_out_t;
static int set_put(void *ctx, const uint8_t *p, uint32_t n)
{
    set_out_t *o = ctx;
    if (n > PLAT_STORE_MAX - o->fill)
        return -1;                                    /* (it would not fit: nothing written) */
    while (n--)
        io_buf[o->fill++] = *p++;
    return 0;
}
/* proj into io_buf as the settings object: its size, or -1 (the tracks do not pack into one object: never seen;
 * a project of eight kits with every knob of every key random packs into about two thirds of it) */
static int settings_pack(void)
{
    set_out_t o = {SET_HDR + 4u};
    lz_sink_t sink = {set_put, &o};
    for (uint32_t i = 0; i < SET_HDR; i++)
        io_buf[i] = ((const uint8_t *)&proj)[i];
    if (lz_compress((const uint8_t *)proj.trk, (uint32_t)sizeof proj.trk, &sink))
        return -1;
    put32(io_buf + SET_HDR, o.fill - SET_HDR - 4u);
    return (int)o.fill;
}
typedef struct { const uint8_t *p; uint32_t left; } set_in_t;
static int set_get(void *ctx)
{
    set_in_t *s = ctx;
    if (!s->left)
        return -1;
    s->left--;
    return *s->p++;
}
/* the settings object in io_buf (n bytes) into proj: this format's packed, or format 10..14's raw (each key's knobs
 * 5..8 then its model's defaults); 0 = done (proj then needs settings_valid), -1 = not one */
static int settings_unpack(int n)
{
    uint32_t fmt, i;
    if (n < (int)(SET_HDR + 4u) || get32(io_buf) != PROJ_MAGIC)
        return -1;
    fmt = get32(io_buf + 4);
    if (fmt >= 15u && fmt <= PROJ_FORMAT) {
        set_in_t in = {io_buf + SET_HDR + 4u, get32(io_buf + SET_HDR)};
        lz_src_t src = {set_get, &in};
        if (in.left > (uint32_t)n - SET_HDR - 4u)
            return -1;
        for (i = 0; i < SET_HDR; i++)
            ((uint8_t *)&proj)[i] = io_buf[i];
        uint32_t ntp = fmt >= 19u ? (uint32_t)NTP : fmt >= 16u ? NTP18 : NTP15, tl = ntp + NAME_LEN + 4u;
        if (fmt >= 19u)
            return lz_decompress(&src, (uint8_t *)proj.trk, (uint32_t)sizeof proj.trk) ? -1 : 0;
        if (lz_decompress(&src, (uint8_t *)proj.trk, NALLTRK * tl))   /* formats 15..18: their tracks shorter, */
            return -1;
        for (int t = NALLTRK - 1; t >= 0; t--) {  /* spread from the last (each moves up: copied from its end) */
            const uint8_t *o = (const uint8_t *)proj.trk + (uint32_t)t * tl;
            uint8_t *d = (uint8_t *)&proj.trk[t];
            uint8_t *par = proj.trk[t].par;
            for (i = tl; i-- > ntp;)            /* the name and rsv after the new parameters */
                d[i + (NTP - ntp)] = o[i];
            for (i = ntp; i-- > 0;)
                d[i] = o[i];
            if (ntp <= (uint32_t)TP_O2FINE)
                par[TP_O2FINE] = 64;
            par[TP_RUP] = 0;
            if (t < NTRK && plp_load(par[TP_ENGINE] == EG_DRUMLINE ? PLK_KIT : PLK_SYNTH, par[TP_PLAYER]) == PL_RAND) {
                /* (formats 15..18 only: upstream's random player had one octave knob, now down and up. A stored 4 is
                 * upstream's random there: our builds' 18 had players 0..3, and our old 19 is refused before this) */
                uint8_t v = OLD_OCT[par[TP_P4] < 25u ? par[TP_P4] : 12u];
                par[TP_P4] = (uint8_t)(v >> 2);
                par[TP_RUP] = (uint8_t)(v & 3u);
            }
        }
        return 0;
    }
    if (n != (int)SET_OLD || !FORMAT_OK(fmt))
        return -1;
    for (i = 0; i < SET_HDR; i++)
        ((uint8_t *)&proj)[i] = io_buf[i];
    for (int t = 0; t < NALLTRK; t++) {
        const uint8_t *o = io_buf + SET_HDR + (uint32_t)t * TRK14;
        trk_t *tr = &proj.trk[t];
        memcpy(tr->par, o, NTP14);
        memcpy(tr->name, o + NTP14, NAME_LEN);
        memcpy(tr->rsv, o + NTP14 + NAME_LEN, 4);
        for (int k = 0; k < DL_NSOUND; k++)
            for (int j = 0; j < DPX_N; j++)
                tr->par[TP_DRUMX(k, j)] = dm_row(tr->par[TP_DRUM(k, DP_MODEL)]) < 0 ? 0
                                        : DM_DEFAULT2[dm_row(tr->par[TP_DRUM(k, DP_MODEL)])][j];
        tr->par[TP_O2FINE] = 64;
        tr->par[TP_RUP] = 0;
    }
    return 0;
}

/* ---- load, save ----------------------------------------------------------------------------- */

static void slot_objects(int slot)
{
    int k;
    for (k = 0; k < NSTREAM; k++)
        stream_obj[k] = (uint8_t)OBJ_PROJ(slot, k + 1);
}

/* the raw length in the slot's stream header (its first stream object, else the copy before: a torn one); 0 none */
static uint32_t slot_raw_len(int slot)
{
    uint8_t h[8];
    int n = plat_store_load(OBJ_PROJ(slot, 1), h, sizeof h);
    if (n < 8 || get32(h) != PROJ_STREAM)
        n = plat_store_load_prev(OBJ_PROJ(slot, 1), h, sizeof h);
    return n >= 8 && get32(h) == PROJ_STREAM ? get32(h + 4) : 0u;
}
/* a slot whose settings say format fmt holds a project this build loads. 19..21 share the tracks' width but not the
 * stream: our builds' old 19 (proj_ours_old: the generator block's stream, its tracks NTP - 1 wide) is refused, read
 * at no width; so is a 19 or 20 beside the block's stream, and a 19 whose stream header is gone (ours or upstream's:
 * unknown). A 20 or 21 without one loads as before (its settings, the patterns' defaults) */
static int slot_format_ok(int slot, uint32_t fmt)
{
    uint32_t len;
    if (!FORMAT_OK(fmt))
        return 0;
    if (fmt < 19u)
        return 1;
    len = slot_raw_len(slot);
    if (!len)
        return fmt != 19u;
    return !proj_ours_old(fmt, len) && proj_stream_ok(fmt, len);
}

/* the defaults, then each object into its place: a load copies only what checks out */
int project_load(int slot)
{
    int bad = 0, n;
    if (slot < 0 || slot >= NPROJ)
        slot = 0;
    proj_slot = (uint8_t)slot;
    slot_objects(slot);
    project_defaults();
    packed_len = 0;
    load_format = PROJ_FORMAT;
    stream_mark = 0;
    n = plat_store_load(OBJ_PROJ(slot, 0), io_buf, sizeof io_buf);
    if (n >= 8 && get32(io_buf) == PROJ_MAGIC && !slot_format_ok(slot, get32(io_buf + 4))) {
        project_defaults();                       /* another format's project there (our old 19 among them: its
                                                   * stream's length says so, read first): none of it is read, and no
                                                   * slot, so nothing (autosave, SAVE) writes over it unasked (it took
                                                   * a song once, 2026-10-19); SAVE TO chooses a slot */
        proj_slot = NPROJ;
        migrated = 0xFF;
        return -1;
    }
    if (n > 0)
        stored_hash[OBJ_PROJ(slot, 0)] = hash_of(io_buf, (uint32_t)n);
    if (settings_unpack(n) == 0 && settings_valid(&proj)) {
        load_format = (uint8_t)proj.format;
        proj.format = PROJ_FORMAT;                    /* (an older one migrated: saved as this format next) */
        if (load_format < 13u)                        /* (before 13 the conductor's LFO slots held a knit's defaults:
                                                       * the shared LFO from its start) */
            glfo_defaults(proj.trk[AUX_BRAIN].par);
        if (load_format < 20u)                        /* (before 20 no PING WIDTH: the full bounce they had) */
            proj.trk[AUX_FX1].par[TP_FX_WIDTH] = proj.trk[AUX_FX2].par[TP_FX_WIDTH] = 127;
        if (load_format < 23u)                        /* (before 23 no dotted arp speeds, the delay's times eight) */
            migrate23_settings();
        if (load_format < 14u)                        /* (before 14, off (FT_DYNAMIC) sat at 4 and bp12 at 5: swap) */
            for (int t = 0; t < NTRK; t++) {
                uint8_t ft = proj.trk[t].par[TP_FTYPE];
                if (ft == 4u || ft == 5u)
                    proj.trk[t].par[TP_FTYPE] = (uint8_t)(9u - ft);
            }
        if (load_format == 10u) {                     /* 0.5-beta had no way to set a track's MIDI channel: they are
                                                       * all off there. As a new project's: notes out, MIDI OUT on */
            proj.send_notes = 1;
            for (int t = 0; t < NTRK; t++)
                if (!proj.trk[t].par[TP_CHAN])
                    proj.trk[t].par[TP_CHAN] = 1;
        }
        for (int t = 0; t < NTRK; t++)                /* (before C3 a track held its channel, 1-16: now MIDI OUT on) */
            if (proj.trk[t].par[TP_CHAN])
                proj.trk[t].par[TP_CHAN] = 1;
        stored_known[OBJ_PROJ(slot, 0)] = 1;
    } else if (n >= 8 && get32(io_buf + 4) == 19u) {
        project_defaults();                           /* a 19 whose tracks do not unpack at NTP: our old 19 (NTP - 1
                                                       * wide) beside an upstream-length stream, or broken. Refused as
                                                       * slot_format_ok refuses: nothing read, no slot claimed */
        proj_slot = NPROJ;
        migrated = 0xFF;
        return -1;
    } else {
        project_defaults();                           /* (an unpack may have left part of it) */
        bad = 1;
    }
    n = plat_store_load(stream_obj[0], io_buf, sizeof io_buf);
    if (n >= 4 && get32(io_buf) == PROJ_STREAM) {
        if (load_stream(n, 0)) {                      /* torn (a power cut mid-save) or broken: the previous
                                                       * copies, fewest first (the newest save that checks out) */
            uint32_t prev;
            int ok = 0, b;
            for (b = 1; b <= NSTREAM && !ok; b++)
                for (prev = 1; prev < (1u << NSTREAM) && !ok; prev++) {
                    if (__builtin_popcount(prev) != b)
                        continue;
                    n = stream_obj_load(0, prev);
                    ok = n >= 4 && get32(io_buf) == PROJ_STREAM && load_stream(n, prev) == 0;
                }
            if (!ok) {                                /* nothing checks out: the defaults, not garbage */
                patterns_init(&pats);
                bad = 1;
            }
        }
        if (load_format >= 15u && load_format <= 18u)
            migrate19_locks();                        /* (random's octave locks, before the clamp: as the knob, unpack_tracks) */
        patterns_clamp();
    } else {
        bad = 1;
    }
    if (stream_mark < 23u)                            /* (the arp speeds' locks too: by the stream's own mark, whatever the
                                                       * settings' format: a torn save's 23 settings beside 22's stream move
                                                       * them, 22's settings beside 23's stream do not move them twice) */
        migrate23_locks();
    migrated = !bad && load_format < STREAM_MARK ? (uint8_t)slot : 0xFF;   /* (fg D-FMT fix, review I-2: only a format
                                                  * older than the layout saved here, 23's (STREAM_MARK). 24 is 23 with a new
                                                  * number, so a 23 open writes its settings alone, as 24 (format 23 builds
                                                  * refuse it from then on), and its patterns stay on the flash as saved: a
                                                  * build that holds the song or fugue machine back never rewrites a 23
                                                  * project's stream from its clamped copy just by opening it) */
    return bad ? -1 : 0;
}

static void count_next(void);                         /* (below: the save count) */
/* 0 = saved and verified; -1 = the settings failed; -7 = the patterns do not fit (nothing written) */
static int project_write(int slot);
int project_save(int slot)
{
    uint32_t i;
    if (slot < 0 || slot >= NPROJ)
        return -1;
    if (slot != proj_slot) {                          /* a new slot: nothing known about its flash */
        for (i = 0; i < PROJ_NOBJ; i++)
            stored_known[OBJ_PROJ(slot, i)] = 0;
    }
    proj_slot = (uint8_t)slot;
    slot_objects(slot);
    proj.tempo_x10 = (uint16_t)(seq_tempo(&seq) * 10.0f + 0.5f);
    proj.clock = seq.clock;
    proj.send_notes = seq.send_notes;
    proj.metronome = seq.metronome;
    proj.scene = seq.scene;
    return project_write(slot);
}
/* the project as it is in proj and pats, into its slot (project_save takes the sequencer's live values first; a
 * migrated project's first touch does not: just loaded, they are not the sequencer's yet) */
static int project_write(int slot)
{
    int rc, n;
    uint8_t mark_keep;
    count_next();
    if ((n = settings_pack()) < 0)
        return -1;
    mark_keep = pats.mach.rsv2[0];
    pats.mach.rsv2[0] = STREAM_MARK;                  /* (the stream's mark in the bytes measured and saved; RAM's back after) */
    if (stream_measure()) {
        pats.mach.rsv2[0] = mark_keep;
        return -7;                                    /* would not fit: nothing written (MEMORY FULL) */
    }
    {   /* the store's pool (app.h APP_STORE_POOL): room for every object it writes, else nothing written (MEMORY
         * FULL): the three slots' projects share it */
        int room = plat_store_room();
        if (room >= 0 && room < save_objects()) {
            pats.mach.rsv2[0] = mark_keep;
            return -7;
        }
    }
    if ((rc = save_buf(OBJ_PROJ(slot, 0), (uint32_t)n)) != 0) {
        pats.mach.rsv2[0] = mark_keep;
        return rc < 0 ? -1 : rc;
    }
    rc = save_stream();
    pats.mach.rsv2[0] = mark_keep;
    if (rc == 0 && migrated == slot)
        migrated = 0xFF;                          /* (saved whole: this format now) */
    return rc;
}

/* the save count (settings rsv[4..7]): every save and every load takes the next, so the highest is the slot used
 * last; app_init opens it */
#define COUNT_AT offsetof(settings_t, rsv) + 4u
static uint32_t count_max;
static uint32_t slot_count(int slot)
{
    int n = plat_store_load(OBJ_PROJ(slot, 0), io_buf, (uint32_t)(COUNT_AT + 4u));
    if (n < (int)(COUNT_AT + 4u) || get32(io_buf) != PROJ_MAGIC || !slot_format_ok(slot, get32(io_buf + 4)))
        return 0;                                 /* (one it would not load does not open at power-on) */
    return get32(io_buf + COUNT_AT);
}
static void count_next(void)
{
    uint32_t c = ++count_max;
    for (uint32_t i = 0; i < 4u; i++)
        proj.rsv[4 + i] = (uint8_t)(c >> (8u * i));
}
int project_last_slot(void)
{
    int best = 0;
    count_max = 0;
    for (int s = 0; s < NPROJ; s++) {
        uint32_t c = slot_count(s);
        if (c > count_max) {
            count_max = c;
            best = s;
        }
    }
    return best;
}
int project_touch(int slot)                       /* (only the settings change: the patterns' objects stay) */
{
    int n;
    if (slot < 0 || slot >= NPROJ)
        return -1;
    if (migrated == slot)                         /* (an older format's patterns there: the whole project, now) */
        return project_write(slot) == 0 ? 0 : -1;
    count_next();
    n = settings_pack();
    return n < 0 || save_buf(OBJ_PROJ(slot, 0), (uint32_t)n) < 0 ? -1 : 0;
}

/* a project is there: the project magic, of any format (our old 19 too, and since 24 (fg D-FMT fix, review I-1) a
 * format past this build's, a newer build's project: shown, asked before SAVE TO replaces it, never taken as a free slot,
 * so neither NEW PROJECT nor the autosave after it writes over it unasked. A format 23 reader (RC1) counts only the
 * formats it reads, so a 24 project is a free slot to it: the MANUAL says so) */
#ifdef PLAT_HOST
static uint32_t slot_reads;                           /* (the simulator's count: expect slot_reads) */
#endif
int project_exists(int slot)
{
    int n;
    if (slot < 0 || slot >= NPROJ)
        return 0;
    if (slot_known >> slot & 1u)
        return slot_have >> slot & 1u;
#ifdef PLAT_HOST
    slot_reads++;
#endif
    n = plat_store_load(OBJ_PROJ(slot, 0), io_buf, 8);
    n = n >= 8 && get32(io_buf) == PROJ_MAGIC;
    slot_known |= (uint8_t)(1u << slot);
    slot_have = (uint8_t)(n ? slot_have | 1u << slot : slot_have & ~(1u << slot));
    return n;
}

int presets_load(void)
{
    int n = plat_store_load(OBJ_PRESETS, io_buf, sizeof io_buf), k;
    uint32_t i, fmt = get32(io_buf);
    for (k = 0; k < NUSER_PRESETS; k++)
        user_presets[k].name[0] = 0;
    for (k = 0; k < NUSER_KITS; k++)
        user_kit_name[k][0] = 0;
    if (!(fmt == PRESETS_FORMAT && n == (int)PRESETS_LEN) && !((fmt == 10u || fmt == 9u) && n == (int)PRESETS_V10) &&
        !(fmt == 8u && n == (int)PRESETS_V8) &&
        !((fmt == 6u || fmt == 7u) && n == (int)PRESETS_V7))
        return -1;
    if (fmt >= 9u)
        for (i = 0; i < sizeof user_presets; i++)
            ((uint8_t *)user_presets)[i] = io_buf[4u + i];
    else
        for (k = 0; k < NUSER_PRESETS; k++) {     /* (before 9: a preset without its fine) */
            for (i = 0; i < PRESET_OLD; i++)
                ((uint8_t *)&user_presets[k])[i] = io_buf[4u + (uint32_t)k * PRESET_OLD + i];
            user_presets[k].o2fine = 64;
        }
    for (k = 0; k < NUSER_PRESETS; k++)
        if (user_presets[k].o2fine < 14u || user_presets[k].o2fine > 114u)
            user_presets[k].o2fine = 64;
    if (fmt < 7u)                                /* (before 7, off (FT_DYNAMIC) sat at 4 and bp12 at 5: swap) */
        for (k = 0; k < NUSER_PRESETS; k++) {
            uint8_t ft = user_presets[k].par[TP_FTYPE];
            if (ft == 4u || ft == 5u)
                user_presets[k].par[TP_FTYPE] = (uint8_t)(9u - ft);
        }
    for (k = 0; k < NUSER_PRESETS; k++) {
        user_presets[k].name[NAME_LEN - 1] = 0;
        if (user_presets[k].engine >= NENGINE)
            user_presets[k].name[0] = 0;
        if (ct_gone(user_presets[k].par[TP_CTYPE]))   /* the cut ring (synth.h CT_GONE4): off */
            user_presets[k].par[TP_CTYPE] = CT_OFF;
    }
    if (fmt >= 8u)
        for (k = 0; k < (fmt == PRESETS_FORMAT ? NUSER_KITS : (int)OLD_KITS); k++) {
            const uint8_t *img = io_buf + (fmt == 8u ? PRESETS_V7 : PRESETS_KITS) + (uint32_t)k * KIT_LEN;
            for (i = 0; i < NAME_LEN; i++)
                user_kit_name[k][i] = (char)img[i];
            user_kit_name[k][NAME_LEN - 1] = 0;
            if (img[NAME_LEN + TP_ENGINE] != EG_DRUMLINE)
                user_kit_name[k][0] = 0;
        }
    stored_known[OBJ_PRESETS] = 1;
    stored_hash[OBJ_PRESETS] = hash_of(io_buf, (uint32_t)n);
    return 0;
}

/* the presets object in io_buf as it will be saved: the user presets as they are in RAM, the kits as the flash
 * holds them (moved up from format 8's place; none, from an older format) */
static void presets_image(void)
{
    int n = plat_store_load(OBJ_PRESETS, io_buf, sizeof io_buf);
    uint32_t i, fmt = get32(io_buf);
    uint32_t keep = 0;                          /* the kits' bytes kept: the rest of the slots empty */
    if (fmt == 8u && n == (int)PRESETS_V8) {
        for (i = OLD_KITS * KIT_LEN; i-- > 0;)       /* (up: copied from the end) */
            io_buf[PRESETS_KITS + i] = io_buf[PRESETS_V7 + i];
        keep = OLD_KITS * KIT_LEN;
    } else if ((fmt == 10u || fmt == 9u) && n == (int)PRESETS_V10)
        keep = OLD_KITS * KIT_LEN;
    else if (fmt == PRESETS_FORMAT && n == (int)PRESETS_LEN)
        keep = NUSER_KITS * KIT_LEN;
    for (i = PRESETS_KITS + keep; i < PRESETS_LEN; i++)
        io_buf[i] = 0;
    put32(io_buf, PRESETS_FORMAT);
    for (i = 0; i < sizeof user_presets; i++)
        io_buf[4u + i] = ((const uint8_t *)user_presets)[i];
}

int presets_save(void)
{
    presets_image();
    return save_buf(OBJ_PRESETS, PRESETS_LEN);
}

int kit_load(int slot, uint8_t *img)
{
    int n;
    uint32_t i, at, fmt;
    if (slot < 0 || slot >= NUSER_KITS || !user_kit_name[slot][0])
        return -1;
    n = plat_store_load(OBJ_PRESETS, io_buf, sizeof io_buf);
    fmt = get32(io_buf);
    if (fmt == PRESETS_FORMAT && n == (int)PRESETS_LEN)
        at = PRESETS_KITS;
    else if ((fmt == 10u || fmt == 9u) && n == (int)PRESETS_V10 && slot < (int)OLD_KITS)
        at = PRESETS_KITS;
    else if (fmt == 8u && n == (int)PRESETS_V8 && slot < (int)OLD_KITS)
        at = PRESETS_V7;
    else
        return -1;
    for (i = 0; i < KIT_LEN; i++)
        img[i] = io_buf[at + (uint32_t)slot * KIT_LEN + i];
    img[NAME_LEN - 1] = 0;
    if (ct_gone(img[NAME_LEN + TP_CTYPE]))        /* the cut ring (synth.h CT_GONE4): off */
        img[NAME_LEN + TP_CTYPE] = CT_OFF;
    return img[NAME_LEN + TP_ENGINE] != EG_DRUMLINE ? -1 : fmt >= 10u ? 0 : 1;
}

int kit_save(int slot, const uint8_t *img)
{
    uint32_t i;
    int rc;
    if (slot < 0 || slot >= NUSER_KITS)
        return -1;
    presets_image();
    for (i = 0; i < KIT_LEN; i++)
        io_buf[PRESETS_KITS + (uint32_t)slot * KIT_LEN + i] = img[i];
    rc = save_buf(OBJ_PRESETS, PRESETS_LEN);
    if (rc == 0) {
        for (i = 0; i < NAME_LEN; i++)
            user_kit_name[slot][i] = (char)img[i];
        user_kit_name[slot][NAME_LEN - 1] = 0;
    }
    return rc;
}

/* every value to the engine (boot, load): the tracks, the FX, the master, the transport */
void project_apply(void)
{
    int t, k;
    for (t = 0; t < NALLTRK; t++)
        engine_set_all(t);
    for (k = 0; k < 2; k++) {
        const uint8_t *p = proj.trk[AUX_FX1 + k].par;
        engine_fx(k, p[TP_ENGINE], p + TP_E1, p[TP_FENV], p[TP_CUT], p[TP_FX_WIDTH]);
    }
    for (k = 0; k < NMS; k++)
        engine_master(k, proj.master[k]);
    seq.bpm = (float)proj.tempo_x10 * 0.1f;               /* at once (a save right after reads it back) */
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
    seq.clock = proj.clock < SEQ_NCLK ? proj.clock : SEQ_CLK_RECEIVE;
    seq.send_notes = proj.send_notes;
    seq.loop_free = (uint8_t)((proj.rsv[2] & 8u) != 0);   /* (pages.c LOOP_FREE: a loop throw let go drifts) */
    seq.metronome = proj.metronome;
    engine_scene(proj.scene < NSCENE ? proj.scene : 0, 0);
    engine_metronome(proj.metronome);
}
