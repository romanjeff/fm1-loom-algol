/* SPDX-License-Identifier: GPL-3.0-only */
#include "gen_edit.h"
#include "con_tables.h"               /* CON_NUM_CATALOGS, CON_MAX_STARS */
#include "pattern.h"                  /* gen_note_use, NDRUM, KIT_ALL, GEN_DRUMS8, KMAP_*: the record helpers' constants */
#include "nebula.h"                   /* neb_speed_text, neb_rate_cap, neb_chord_name / _n: what Nebula's knobs show */
#include "mods.h"                     /* MOD_SONG, SONG_LIVE: the Groove's pages only while the song machine is live */
#define GE_GV (MOD_SONG && SONG_LIVE) /* (the Groove's and the Bass's records, pattern.c FD_GV and FD_BS, are every build's: they
                                       * survive a load and a save; their pages only while the song machine is live) */
#define GE_FG (MOD_FUGUE && FUGUE_LIVE && SONG_LIVE)   /* (the fugue's pages: only while the fugue machine is live) */

enum { GEF_NONE, GEF_PULSE, GEF_STEPS, GEF_ROT, GEF_NOTE, GEF_VEL, GEF_ON, GEF_LOGIC, GEF_GEN, GEF_LAYER, GEF_CAT, GEF_SPIN, GEF_TILT, GEF_DENS,
       GEF_SPREAD, GEF_MAP, GEF_SVEL, GEF_ENTR, GEF_GATE, GEF_POLY, GEF_OCT, GEF_SOUNDS, GEF_PROB };

/* the record's bit offsets (persistence spec, section 7; LSB first) */
#define GEB_LOGIC 2u
#define GEB_REPL 5u
#define GEB_G0 6u                       /* four generators of 35 bits */
#define GEB_GB 35u
#define GEB_QUIRK 146u
#define GEG_EN 0u                       /* inside a generator */
#define GEG_STEPS 1u
#define GEG_PULSES 7u
#define GEG_ROT 14u
#define GEG_NOTE 21u
#define GEG_VEL 28u
#define GES_CAT 2u                      /* Stars */
#define GES_SPIN 7u
#define GES_TILT 15u
#define GES_DENS 22u
#define GES_SPREAD 29u
#define GES_VEL 32u
#define GES_ENTR 39u
#define GES_GATE 46u
#define GES_POLY 54u
#define GES_OCT 57u
#define GES_PROB 61u
#define GES_POLY_HI 77u                 /* bit 3 of poly - 1 (pattern.c GS_POLY_HI) */
#define GE_K_MAP 29u                     /* the kit view's map selector: bits 29-30 */

static const struct { uint16_t mask; const char *name; } GE_SP[6] = {
    {0x0FF, "DRUMS8"}, {0x7FF, "ALL11"}, {0x01F, "BASIC5"}, {0x007, "K+S+H"}, {0x1E0, "PERC"}, {0x600, "TONAL"}};
static const char *const GE_LOGIC_N[EL_N] = {"or", "and", "xor", "nor", "nand", "sub"};
#define GE_GN(a) {a " 1", a " 2", a " 3", a " 4"}
static const char *const GE_N_PULSE[4] = GE_GN("PULSE");
static const char *const GE_N_STEPS[4] = GE_GN("STEPS");
static const char *const GE_N_ROT[4] = GE_GN("ROTATE");
static const char *const GE_N_NOTE[4] = GE_GN("NOTE");
static const char *const GE_N_SOUND[4] = GE_GN("SOUND");
static const char *const GE_N_VEL[4] = GE_GN("VEL");
static const char *const GE_N_ON[4] = GE_GN("ON");

static uint32_t ge_bget(const uint8_t *b, unsigned pos, unsigned n)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < n; i++, pos++)
        v |= (uint32_t)((b[pos >> 3] >> (pos & 7u)) & 1u) << i;
    return v;
}
static void ge_bput(uint8_t *b, unsigned pos, unsigned n, uint32_t v)
{
    for (unsigned i = 0; i < n; i++, pos++) {
        uint8_t m = (uint8_t)(1u << (pos & 7u));
        if ((v >> i) & 1u)
            b[pos >> 3] |= m;
        else
            b[pos >> 3] &= (uint8_t)~m;
    }
}
static int ge_clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void ge_rcopy(uint8_t *d, const uint8_t *s)
{
    for (unsigned i = 0; i < GE_REC; i++)
        d[i] = s[i];
}
static int ge_rdiff(const uint8_t *a, const uint8_t *b)
{
    for (unsigned i = 0; i < GE_REC; i++)
        if (a[i] != b[i])
            return 1;
    return 0;
}
static char *ge_sput(char *o, const char *s)                  /* at most 22 characters: val[] is 24 */
{
    unsigned n = 0;
    while (*s && n++ < 22u)
        *o++ = *s++;
    *o = 0;
    return o;
}
static char *ge_nput(char *o, int v)
{
    char t[12];
    unsigned u, n = 0;
    if (v < 0) {
        *o++ = '-';
        u = 0u - (unsigned)v;
    } else
        u = (unsigned)v;
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u);
    while (n)
        *o++ = t[--n];
    *o = 0;
    return o;
}
static unsigned ge_gbase(int g) { return GEB_G0 + GEB_GB * (unsigned)(g & 3); }
static int ge_sp_index(unsigned mask)
{
    for (int i = 0; i < 6; i++)
        if (GE_SP[i].mask == mask)
            return i;
    return -1;
}

/* the kit's view of a Stars record: the sound mask rides in the bits a synth uses for octave, own-scale, scale and root
 * (mask bit k = sound k + 1), the star-to-sound map in bits 29-30 (spec section 7; pattern.h gen_kit_mask / gen_kit_map /
 * gen_kit_set read the same bits). A stored mask of 0 reads as DRUMS8; the spare bits 31, 75 and 76 are written as 0. */
static const uint8_t ge_kbits[NDRUM] = {57, 58, 59, 60, 68, 69, 70, 71, 72, 73, 74};
static unsigned ge_kmask(const uint8_t *r)
{
    unsigned m = 0;
    for (unsigned i = 0; i < NDRUM; i++)
        m |= (unsigned)ge_bget(r, ge_kbits[i], 1) << i;
    return m ? m : GEN_DRUMS8;
}
static int ge_kmap(const uint8_t *r) { return ge_bget(r, GE_K_MAP, 2) == 1u ? KMAP_STAR : KMAP_HEIGHT; }   /* 2 and 3 read HEIGHT */
static void ge_kview_put(uint8_t *r, unsigned mask, int map)
{
    mask &= KIT_ALL;
    if (!mask)
        mask = GEN_DRUMS8;
    for (unsigned i = 0; i < NDRUM; i++)
        ge_bput(r, ge_kbits[i], 1, mask >> i & 1u);
    ge_bput(r, GE_K_MAP, 2, map == KMAP_STAR ? 1u : 0u);
    ge_bput(r, GE_K_MAP + 2u, 1, 0);
    ge_bput(r, 75, 1, 0);
    ge_bput(r, 76, 1, 0);
}

typedef char ge_kinds_agree[(GE_KIND_EUCLID == GK_EUCLID && GE_KIND_STARS == GK_STARS && GE_KIND_NEBULA == GK_NEBULA &&
                             GE_KIND_TURING == GK_TURING && GE_KIND_GRIDS == GK_GRIDS && GE_KIND_BASS == GK_BASS &&
                             GE_KIND_CHORDS == GK_CHORDS && GE_KIND_GROOVE == GK_GROOVE) ? 1 : -1];   /* the editor and the codec number the kinds alike */
#if MOD_FUGUE
typedef char ge_kind_fugue[(GE_KIND_FUGUE == GK_FUGUE) ? 1 : -1];   /* (fugue Task 1; its editor: Task 11b) */
#endif
typedef char ge_neb_chords_fit[(NEB_NCHORD == 15 && NEB_RATE_N == 128) ? 1 : -1];   /* pattern.c FD_NE's chord and rate ranges */

int ge_kind(const uint8_t rec[GE_REC])
{
    uint32_t v = ge_bget(rec, 0, 2);
    if (v == GX_TAG)
        return gen_x_kind(ge_bget(rec, GX_SUB, 3));             /* (GE_KIND_* = GK_*: ge_kinds_agree) */
    return v == 1u || v == 2u ? (int)v : GE_KIND_NONE;
}

void ge_default(uint8_t rec[GE_REC], int kind, int kit, const ge_env_t *env)
{
    for (unsigned i = 0; i < GE_REC; i++)
        rec[i] = 0;
    if (gen_is_x(kind)) {                                       /* NEBULA .. GRIDS: the codec's defaults (pattern.c) */
        gen_t g;
        gen_defaults(&g, kind, kit);
        gen_pack(&g, rec);
        return;
    }
    if (kind == GE_KIND_EUCLID) {
        ge_bput(rec, 0, 2, GE_KIND_EUCLID);
        for (unsigned i = 0; i < 4; i++) {
            unsigned g = GEB_G0 + GEB_GB * i;
            ge_bput(rec, g + GEG_STEPS, 6, 15u);                /* steps - 1 */
            ge_bput(rec, g + GEG_PULSES, 7, 4u);
            ge_bput(rec, g + GEG_ROT, 7, 64u);                  /* rotate 0 */
            ge_bput(rec, g + GEG_NOTE, 7, kit ? i + 1u : 60u);
            ge_bput(rec, g + GEG_VEL, 7, 100u);
        }
    } else if (kind == GE_KIND_STARS) {
        ge_bput(rec, 0, 2, GE_KIND_STARS);
        ge_bput(rec, GES_SPIN, 8, env->spin_def);
        ge_bput(rec, GES_TILT, 7, 64u);                         /* 0 degrees */
        ge_bput(rec, GES_DENS, 7, 100u);
        ge_bput(rec, GES_SPREAD, 3, 2u);                        /* 3 octaves */
        ge_bput(rec, GES_VEL, 7, 100u);
        ge_bput(rec, GES_GATE, 8, 50u);
        ge_bput(rec, GES_POLY, 3, 2u);                          /* 3 voices */
        ge_bput(rec, GES_OCT, 4, 5u);                           /* base octave 4 */
        ge_bput(rec, GES_PROB, 7, 100u);
        if (kit) {                                         /* the kit view: mask 0 (reads as DRUMS8) and map HEIGHT, as pattern.c's gen_defaults */
            ge_bput(rec, GES_SPREAD, 3, 0u);
            ge_bput(rec, GES_OCT, 4, 0u);
        }
    }
}

static void ge_effective(const uint8_t *rec, int kind, int kit, const ge_env_t *env, uint8_t *eff)
{
    if (ge_kind(rec) == kind)
        ge_rcopy(eff, rec);
    else
        ge_default(eff, kind, kit, env);
}

static int ge_field_of(int kind, int kit, int slot, int k)
{
    static const uint8_t ES[4] = {GEF_NOTE, GEF_VEL, GEF_ON, GEF_LOGIC};
    static const uint8_t EK[4] = {GEF_NOTE, GEF_VEL, GEF_LOGIC, GEF_ON};
    static const uint8_t SS1[4] = {GEF_DENS, GEF_SPREAD, GEF_SVEL, GEF_ENTR};
    static const uint8_t SK1[4] = {GEF_DENS, GEF_MAP, GEF_SVEL, GEF_ENTR};
    static const uint8_t SS2[4] = {GEF_GATE, GEF_POLY, GEF_OCT, GEF_PROB};
    static const uint8_t SK2[4] = {GEF_GATE, GEF_POLY, GEF_SOUNDS, GEF_PROB};
    if (k < 0 || k > 3 || slot < 0 || slot > 2)
        return GEF_NONE;
    if (kind == GE_KIND_EUCLID) {
        if (slot == 0)
            return k == 1 ? GEF_PULSE : k == 2 ? GEF_STEPS : k == 3 ? GEF_ROT : GEF_NONE;   /* (knob 1 is the PLAYER) */
        if (slot == 1)
            return (kit ? EK : ES)[k];
        return k == 0 ? GEF_GEN : k == 1 ? GEF_LAYER : GEF_NONE;
    }
    if (kind == GE_KIND_STARS) {
        if (slot == 0)
            return k == 1 ? GEF_CAT : k == 2 ? GEF_SPIN : k == 3 ? GEF_TILT : GEF_NONE;
        return slot == 1 ? (kit ? SK1 : SS1)[k] : (kit ? SK2 : SS2)[k];
    }
    return GEF_NONE;
}

static void ge_frange(int f, int kit, const ge_env_t *env, int *lo, int *hi)
{
    *lo = 0;
    *hi = 1;                                               /* ON, BAKE, MAP */
    switch (f) {
    case GEF_PULSE: *hi = 64; break;
    case GEF_STEPS: *lo = 1; *hi = 64; break;
    case GEF_ROT: *lo = -63; *hi = 63; break;
    case GEF_NOTE: *lo = 1; *hi = kit ? 11 : 127; break;
    case GEF_VEL: case GEF_SVEL: *lo = 1; *hi = 127; break;
    case GEF_LOGIC: *hi = EL_N - 1; break;
    case GEF_GEN: *hi = 3; break;
    case GEF_CAT: *hi = CON_NUM_CATALOGS - 1; break;
    case GEF_SPIN: *hi = env->spin_max[kit ? 1 : 0]; break;
    case GEF_TILT: *hi = 127; break;
    case GEF_DENS: case GEF_ENTR: case GEF_PROB: *hi = 100; break;
    case GEF_SPREAD: *lo = 1; *hi = 8; break;
    case GEF_POLY: *lo = 1; *hi = CON_MAX_STARS; break;
    case GEF_GATE: *lo = kit ? 4 : 1; *hi = kit ? 99 : 100; break;   /* a kit cannot hold: 100 is a synth's */
    case GEF_OCT: *lo = -1; *hi = 9; break;
    default: break;
    }
}

static int ge_fget(const uint8_t *r, int f, int kit, int gsel, const ge_env_t *env)
{
    unsigned g = ge_gbase(gsel);
    int lo, hi, v = 0;
    switch (f) {
    case GEF_PULSE: v = (int)ge_bget(r, g + GEG_PULSES, 7); break;
    case GEF_STEPS: v = (int)ge_bget(r, g + GEG_STEPS, 6) + 1; break;
    case GEF_ROT: v = (int)ge_bget(r, g + GEG_ROT, 7) - 64; break;
    case GEF_NOTE: v = (int)ge_bget(r, g + GEG_NOTE, 7); break;
    case GEF_VEL: v = (int)ge_bget(r, g + GEG_VEL, 7); break;
    case GEF_ON: v = (int)ge_bget(r, g + GEG_EN, 1); break;
    case GEF_LOGIC: v = (int)ge_bget(r, GEB_LOGIC, 3); break;
    case GEF_LAYER: v = (int)ge_bget(r, GEB_REPL, 1); break;
    case GEF_GEN: v = gsel & 3; break;
    case GEF_CAT: v = (int)ge_bget(r, GES_CAT, 5); break;
    case GEF_SPIN: v = (int)ge_bget(r, GES_SPIN, 8); break;
    case GEF_TILT: v = (int)ge_bget(r, GES_TILT, 7); break;
    case GEF_DENS: v = (int)ge_bget(r, GES_DENS, 7); break;
    case GEF_SPREAD: v = (int)ge_bget(r, GES_SPREAD, 3) + 1; break;
    case GEF_MAP: v = (int)(ge_bget(r, GE_K_MAP, 1) | ge_bget(r, GE_K_MAP + 1, 1) << 1); v = v == 1 ? 1 : 0; break;   /* 2, 3 read HEIGHT, as pattern.h gen_kit_map */
    case GEF_SVEL: v = (int)ge_bget(r, GES_VEL, 7); break;
    case GEF_ENTR: v = (int)ge_bget(r, GES_ENTR, 7); break;
    case GEF_GATE: v = (int)ge_bget(r, GES_GATE, 8); break;
    case GEF_POLY: v = (int)(ge_bget(r, GES_POLY, 3) | ge_bget(r, GES_POLY_HI, 1) << 3) + 1; break;
    case GEF_OCT: v = (int)ge_bget(r, GES_OCT, 4) - 1; break;
    case GEF_PROB: v = (int)ge_bget(r, GES_PROB, 7); break;
    default: break;
    }
    ge_frange(f, kit, env, &lo, &hi);
    return ge_clampi(v, lo, hi);
}

static void ge_fput(uint8_t *r, int f, int gsel, int v)
{
    unsigned g = ge_gbase(gsel);
    switch (f) {
    case GEF_PULSE: ge_bput(r, g + GEG_PULSES, 7, (uint32_t)v); break;
    case GEF_STEPS: ge_bput(r, g + GEG_STEPS, 6, (uint32_t)(v - 1)); break;
    case GEF_ROT: ge_bput(r, g + GEG_ROT, 7, (uint32_t)(v + 64)); break;
    case GEF_NOTE: ge_bput(r, g + GEG_NOTE, 7, (uint32_t)v); break;
    case GEF_VEL: ge_bput(r, g + GEG_VEL, 7, (uint32_t)v); break;
    case GEF_ON: ge_bput(r, g + GEG_EN, 1, (uint32_t)v); break;
    case GEF_LOGIC: ge_bput(r, GEB_LOGIC, 3, (uint32_t)v); break;
    case GEF_LAYER: ge_bput(r, GEB_REPL, 1, (uint32_t)v); break;
    case GEF_CAT: ge_bput(r, GES_CAT, 5, (uint32_t)v); break;
    case GEF_SPIN: ge_bput(r, GES_SPIN, 8, (uint32_t)v); break;
    case GEF_TILT: ge_bput(r, GES_TILT, 7, (uint32_t)v); break;
    case GEF_DENS: ge_bput(r, GES_DENS, 7, (uint32_t)v); break;
    case GEF_SPREAD: ge_bput(r, GES_SPREAD, 3, (uint32_t)(v - 1)); break;
    case GEF_MAP: ge_bput(r, GE_K_MAP, 1, (uint32_t)(v & 1)); ge_bput(r, GE_K_MAP + 1, 1, 0); break;
    case GEF_SVEL: ge_bput(r, GES_VEL, 7, (uint32_t)v); break;
    case GEF_ENTR: ge_bput(r, GES_ENTR, 7, (uint32_t)v); break;
    case GEF_GATE: ge_bput(r, GES_GATE, 8, (uint32_t)v); break;
    case GEF_POLY: ge_bput(r, GES_POLY, 3, (uint32_t)(v - 1)); ge_bput(r, GES_POLY_HI, 1, (uint32_t)(v - 1) >> 3); break;
    case GEF_OCT: ge_bput(r, GES_OCT, 4, (uint32_t)(v + 1)); break;
    case GEF_PROB: ge_bput(r, GES_PROB, 7, (uint32_t)v); break;
    default: break;
    }
}

static const char *ge_name_of(int f, int kit, int g)
{
    g &= 3;
    switch (f) {
    case GEF_PULSE: return GE_N_PULSE[g];
    case GEF_STEPS: return GE_N_STEPS[g];
    case GEF_ROT: return GE_N_ROT[g];
    case GEF_NOTE: return kit ? GE_N_SOUND[g] : GE_N_NOTE[g];
    case GEF_VEL: return GE_N_VEL[g];
    case GEF_ON: return GE_N_ON[g];
    case GEF_LOGIC: return "LOGIC";
    case GEF_GEN: return "GEN";
    case GEF_LAYER: return "LAYER";
    case GEF_CAT: return "CATALOG";
    case GEF_SPIN: return "SPIN";
    case GEF_TILT: return "TILT";
    case GEF_DENS: return "DENSITY";
    case GEF_SPREAD: return "SPREAD";
    case GEF_MAP: return "MAP";
    case GEF_SVEL: return "VEL";
    case GEF_ENTR: return "ENTROPY";
    case GEF_GATE: return "GATE";
    case GEF_POLY: return "POLY";
    case GEF_OCT: return "OCTAVE";
    case GEF_SOUNDS: return "SOUNDS";
    case GEF_PROB: return "PROB";
    default: return 0;
    }
}

/* ---- NEBULA: its knobs are the codec's fields (pattern.c FD_NE), read and written through gen_fd_get / gen_fd_put ---- */
/* Nebula (slot 0, knob 1 is the PLAYER): particles, speed, density; Nebula 2: spread, octaves, octave, drone; Drone: chord,
 * degree, inversion, pulse. -1: no knob */
static const int8_t GE_NB_F[3][4] = {{-1, GFNB_COUNT, GFNB_RATE, GFNB_DENS},
                                     {GFNB_SPREAD, GFNB_OCTS, GFNB_OCT, GFNB_DRONE},
                                     {GFNB_CHORD, GFNB_DEGREE, GFNB_INV, GFNB_PULSE}};
static const char *const GE_NB_NAME[GFNB_SET] = {"COUNT", "SPEED", "SPREAD", "DENSITY", "OCTAVES", "OCTAVE", "DRONE",
                                               "CHORD", "DEGREE", "INVERT", "PULSE"};
static const char *const GE_NB_DEG[12] = {"root", "m2", "M2", "m3", "M3", "P4", "tritone", "P5", "m6", "M6", "m7", "M7"};
static const char *const GE_NB_PULSE[6] = {"off", "4 beats", "2 beats", "1 beat", "1/2", "1/4"};
static int ge_nb_field(int slot, int k) { return slot < 0 || slot > 2 || k < 0 || k > 3 ? -1 : GE_NB_F[slot][k]; }
/* the field as the knob shows it, and its knob range: the inversion up to the chord's voices - 1; the speed as it runs (capped
 * for the particles and density: nebula.c neb_rate_cap) */
static int ge_nb_get(const uint8_t *eff, int f, int *lo, int *hi)
{
    const gen_fd_t *d = gen_fd(GK_NEBULA, f);
    int v = (int)gen_fd_get(eff, GK_NEBULA, f);
    *lo = d->lo;
    *hi = d->hi;
    if (f == GFNB_INV) {
        *hi = neb_chord_n[gen_fd_get(eff, GK_NEBULA, GFNB_CHORD)] - 1;
        v = ge_clampi(v, 0, *hi);
    } else if (f == GFNB_RATE)
        v = (int)neb_rate_cap((unsigned)v, (int)gen_fd_get(eff, GK_NEBULA, GFNB_COUNT), (int)gen_fd_get(eff, GK_NEBULA, GFNB_DENS));
    return v;
}
static void ge_nb_view(const uint8_t *eff, int f, ge_view_t *out)
{
    int lo, hi, v = ge_nb_get(eff, f, &lo, &hi);
    char *e = out->val;
    out->name = GE_NB_NAME[f];
    out->num = v - lo;
    out->max = hi - lo;
    switch (f) {
    case GFNB_RATE: neb_speed_text((unsigned)v, e); break;    /* (capped: the speed it runs at) */
    case GFNB_DENS: e = ge_nput(e, v); ge_sput(e, "%"); break;
    case GFNB_SPREAD:                                          /* sigma 0.00 .. 0.50 */
        *e++ = '0';
        *e++ = '.';
        *e++ = (char)('0' + v / 10);
        *e++ = (char)('0' + v % 10);
        *e = 0;
        break;
    case GFNB_OCT: ge_nput(e, v - 1); break;                   /* stored 0..10, shown -1..9 (Stars' octave) */
    case GFNB_DRONE:
        if (v)
            ge_nput(e, v);
        else
            ge_sput(e, "off");
        break;
    case GFNB_CHORD: ge_sput(e, neb_chord_name[v]); out->num = v; out->max = 0; break;
    case GFNB_DEGREE: ge_sput(e, GE_NB_DEG[v]); out->num = v; out->max = 0; break;
    case GFNB_PULSE: ge_sput(e, GE_NB_PULSE[v]); out->num = v; out->max = 0; break;
    default: ge_nput(e, v); break;                             /* particles, octaves, inversion: the number */
    }
}
/* a turn: from the value shown (so a capped speed or a clamped inversion moves at the first detent), into the knob's range, only
 * the field's bits written; the first real change on another kind's record writes Nebula's defaults first (lazy overwrite) */
static int ge_nb_edit(uint8_t rec[GE_REC], int f, int kit, int d, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    int lo, hi, v, was;
    ge_effective(rec, GE_KIND_NEBULA, kit, env, eff);
    was = (int)gen_fd_get(eff, GK_NEBULA, f);
    v = ge_nb_get(eff, f, &lo, &hi);
    if (f == GFNB_INV && d > 0 && was > hi)
        return 0;                                              /* (an inversion stored above the chord's: up is no lower write) */
    if (f == GFNB_RATE && d > 0)
        v = was;                                               /* (up from the stored speed: the cap may lift later) */
    v = ge_clampi(v + d, lo, hi);
    if (v == was)
        return 0;                                              /* (no change: nothing to write, not even the defaults) */
    gen_fd_put(eff, GK_NEBULA, f, (uint32_t)v);
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}

#if GE_GV
/* ---- GROOVE (song machine Task 10): its knobs are the codec's fields (pattern.c FD_GV), as Nebula's ---- */
static const int8_t GE_GV_F[2][4] = {{-1, GFGV_STYLE, GFGV_FAM, GFGV_FILL}, {GFGV_SPEED, GFGV_ENT, GFGV_CRASH, GFGV_SEED}};
static const char *const GE_GV_NAME[GFGV_N] = {"FAMILY", "FILL", "CRASH", "STYLE", "SPEED", "ENTROPY", "SEED"};
static const char *const GE_GV_STYLE[NSTYLE] = {"hip hop", "new wave", "goth", "house", "trance", "techno"};   /* (machpages.c
                                                      * STYLE_NAME's words) */
static const char *const GE_GV_SPEED[3] = {"1/2x", "1x", "2x"};
int ge_gv_field(int slot, int k) { return slot < 0 || slot > 1 || k < 0 || k > 3 ? -1 : GE_GV_F[slot][k]; }
static void ge_gv_view(const uint8_t *eff, int f, ge_view_t *out)
{
    const gen_fd_t *d = gen_fd(GK_GROOVE, f);
    int v = (int)gen_fd_get(eff, GK_GROOVE, f);
    char *e = out->val;
    out->name = GE_GV_NAME[f];
    out->num = v - d->lo;
    out->max = d->hi - d->lo;
    switch (f) {
    case GFGV_STYLE: ge_sput(e, GE_GV_STYLE[v % NSTYLE]); break;
    case GFGV_FAM: if (v) ge_nput(e, v); else ge_sput(e, "auto"); break;
    case GFGV_FILL: ge_sput(ge_nput(e, gen_gv_fill((unsigned)v)), " bars"); break;
    case GFGV_SPEED: ge_sput(e, GE_GV_SPEED[(v - 1) % 3]); break;
    case GFGV_ENT: ge_sput(ge_nput(e, v), "%"); break;
    case GFGV_CRASH: ge_sput(e, v ? "on" : "off"); out->num = v; out->max = 0; break;
    default:                                                   /* the seed: 0 = auto (the track index) */
        if (v)
            ge_nput(e, v);
        else
            ge_sput(e, "auto");
        out->num = v;
        out->max = 0;
        break;
    }
}
/* a turn: only the field's bits written (the seed wraps inside 0..65535; crash: up on, down off); the first real change on
 * another kind's record writes Groove's defaults first (lazy overwrite) */
static int ge_gv_edit(uint8_t rec[GE_REC], int f, int kit, int d, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    const gen_fd_t *fd = gen_fd(GK_GROOVE, f);
    int was, v;
    ge_effective(rec, GE_KIND_GROOVE, kit, env, eff);
    was = (int)gen_fd_get(eff, GK_GROOVE, f);
    if (f == GFGV_SEED)
        v = (int)(((unsigned)(was + d) % 65536u + 65536u) % 65536u);
    else if (f == GFGV_CRASH)
        v = d > 0;
    else
        v = ge_clampi(was + d, fd->lo, fd->hi);
    if (v == was)
        return 0;
    gen_fd_put(eff, GK_GROOVE, f, (uint32_t)v);
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}
/* ---- BASS (song machine Task 11; spec S7): its knobs are the codec's fields (pattern.c FD_BS). Bass: NOTES, ANCHOR, LEAP (the
 * interval spread: "INTERVAL" is past a knob's width); Bass 2: OCTAVES (the spread), LENGTH (the progression's), OCTAVE (the
 * root's), STYLE; Bass 3: FAMILY, SPEED, ENTROPY, SEED */
static const int8_t GE_BS_F[3][4] = {{-1, GFBS_NOTE, GFBS_ANCHOR, GFBS_INTERVAL}, {GFBS_OCTAVE, GFBS_LEN, GFBS_OCT, GFBS_STYLE},
                                     {GFBS_FAM, GFBS_SPEED, GFBS_ENT, GFBS_SEED}};
static const char *const GE_BS_NAME[GFBS_N] = {"NOTES", "ANCHOR", "LEAP", "OCTAVES", "LENGTH", "OCTAVE", "STYLE", "FAMILY",
                                               "SPEED", "ENTROPY", "SEED"};
int ge_bs_field(int slot, int k) { return slot < 0 || slot > 2 || k < 0 || k > 3 ? -1 : GE_BS_F[slot][k]; }
static void ge_bs_view(const uint8_t *eff, int f, ge_view_t *out)
{
    const gen_fd_t *d = gen_fd(GK_BASS, f);
    int v = (int)gen_fd_get(eff, GK_BASS, f);
    char *e = out->val;
    out->name = GE_BS_NAME[f];
    out->num = v - d->lo;
    out->max = d->hi - d->lo;
    switch (f) {
    case GFBS_NOTE: case GFBS_ANCHOR: case GFBS_ENT: ge_sput(ge_nput(e, v), "%"); break;
    case GFBS_INTERVAL: ge_sput(ge_nput(e, v), v == 1 ? " step" : " steps"); break;
    case GFBS_OCTAVE: if (v) ge_sput(ge_nput(ge_sput(e, "+"), v), " oct"); else ge_sput(e, "off"); break;   /* (no jumps) */
    case GFBS_LEN: ge_sput(ge_nput(e, gen_bs_len((unsigned)v)), v ? " bars" : " bar"); break;
    case GFBS_STYLE: ge_sput(e, GE_GV_STYLE[v % NSTYLE]); break;
    case GFBS_FAM: if (v) ge_nput(e, v); else ge_sput(e, "auto"); break;
    case GFBS_SPEED: ge_sput(e, GE_GV_SPEED[(v - 1) % 3]); break;
    case GFBS_OCT: ge_nput(ge_sput(e, "E"), v + 1); break;   /* (the register: the sounding roots from E1, E2, ..) */
    default:                                           /* the seed */
        ge_nput(e, v);
        out->num = v;
        out->max = 0;
        break;
    }
}
static int ge_bs_edit(uint8_t rec[GE_REC], int f, int kit, int d, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    const gen_fd_t *fd = gen_fd(GK_BASS, f);
    int was, v;
    ge_effective(rec, GE_KIND_BASS, kit, env, eff);
    was = (int)gen_fd_get(eff, GK_BASS, f);
    v = f == GFBS_SEED ? (int)(((unsigned)(was + d) % 65536u + 65536u) % 65536u) : ge_clampi(was + d, fd->lo, fd->hi);
    if (v == was)
        return 0;
    gen_fd_put(eff, GK_BASS, f, (uint32_t)v);
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}
/* ---- CHORDS (song machine Task 12; spec S8): its knobs are the codec's fields (pattern.c FD_CH). Chords: CHANGE, HOLD,
 * COMPLEX; Chords 2: PLAYFUL, OCTAVE, VEL, STYLE; Variation: VEL VAR, LEN VAR, GATE VAR, ENTROPY; Notes: NOTE 1..4 (each
 * chord note's probability). The speed: page 2's in a machine scene (the record's 1x elsewhere); the seed: PRESET */
static const int8_t GE_CH_F[4][4] = {{-1, GFCH_CHANGE, GFCH_HOLD, GFCH_CPLX}, {GFCH_PLAY, GFCH_OCT, GFCH_VEL, GFCH_STYLE},
                                     {GFCH_VVAR, GFCH_LVAR, GFCH_GVAR, GFCH_ENT}, {GFCH_P1, GFCH_P2, GFCH_P3, GFCH_P4}};
static const char *const GE_CH_NAME[GFCH_N] = {"CHANGE", "HOLD", "COMPLEX", "PLAYFUL", "OCTAVE", "VEL", "VEL VAR", "LEN VAR",
                                               "GATE VAR", "NOTE 1", "NOTE 2", "NOTE 3", "NOTE 4", "STYLE", "SPEED", "ENTROPY",
                                               "SEED"};
int ge_ch_field(int slot, int k) { return slot < 0 || slot > 3 || k < 0 || k > 3 ? -1 : GE_CH_F[slot][k]; }
static void ge_ch_view(const uint8_t *eff, int f, ge_view_t *out)
{
    const gen_fd_t *d = gen_fd(GK_CHORDS, f);
    int v = (int)gen_fd_get(eff, GK_CHORDS, f);
    char *e = out->val;
    out->name = GE_CH_NAME[f];
    out->num = v - d->lo;
    out->max = d->hi - d->lo;
    switch (f) {
    case GFCH_CPLX: if (v) ge_sput(ge_nput(e, v), "%"); else ge_sput(e, "style"); break;   /* (0: the style's own) */
    case GFCH_OCT: ge_nput(ge_sput(e, "C"), v); break;
    case GFCH_VEL: ge_nput(e, v); break;
    case GFCH_STYLE: ge_sput(e, GE_GV_STYLE[v % NSTYLE]); break;
    case GFCH_SPEED: ge_sput(e, GE_GV_SPEED[(v - 1) % 3]); break;
    case GFCH_SEED: ge_nput(e, v); out->num = v; out->max = 0; break;
    default: ge_sput(ge_nput(e, v), "%"); break;   /* (the densities, playfulness, the variations, entropy, the notes) */
    }
}
static int ge_ch_edit(uint8_t rec[GE_REC], int f, int kit, int d, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    const gen_fd_t *fd = gen_fd(GK_CHORDS, f);
    int was, v;
    ge_effective(rec, GE_KIND_CHORDS, kit, env, eff);
    was = (int)gen_fd_get(eff, GK_CHORDS, f);
    v = f == GFCH_SEED ? (int)(((unsigned)(was + d) % 65536u + 65536u) % 65536u) : ge_clampi(was + d, fd->lo, fd->hi);
    if (v == was)
        return 0;
    gen_fd_put(eff, GK_CHORDS, f, (uint32_t)v);
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}
#else
int ge_gv_field(int slot, int k) { (void)slot, (void)k; return -1; }   /* (held back: no Groove page) */
int ge_bs_field(int slot, int k) { (void)slot, (void)k; return -1; }   /* (held back: no Bass page) */
int ge_ch_field(int slot, int k) { (void)slot, (void)k; return -1; }   /* (held back: no Chords page) */
#endif
#if GE_FG
/* ---- FUGUE (fugue Task 11b; the design's "Fugue player page"): its knobs are the codec's fields (pattern.c FD_FG). Fugue:
 * THEME, OCTAVE, STRICT (knob 1 the PLAYER); Fugue 2: BUSY, ENTROPY; PRESET the seed. A machine scene's voice (tracks 1-4)
 * takes the scene's Strictness, BUSY, entropy and seed (shown and turned there: pages.c gen_rec_shown, ui.c
 * grv_scene_knob); THEME and OCTAVE are the record's in every scene (fugue_glue.c fug_read). STRICT is offset-coded as the
 * scene's rsv: shown 0..100 (a stored 0: the default 80), written + 1; OCTAVE stored + 1 */
static const int8_t GE_FG_F[2][4] = {{-1, GFFG_THEME, GFFG_OCT, GFFG_STRICT}, {GFFG_BUSY, GFFG_ENT, -1, -1}};
static const char *const GE_FG_NAME[GFFG_N] = {"THEME", "OCTAVE", "STRICT", "VEL", "BUSY", "ENTROPY", "SEED"};
static const char *const GE_FG_SHOW[6] = {"auto", "1 bar", "2 bars", "low", "mid", "high"};   /* (THEME's, BUSY's) */
int ge_fg_field(int slot, int k) { return slot < 0 || slot > 1 || k < 0 || k > 3 ? -1 : GE_FG_F[slot][k]; }
/* the field as its knob shows it, and its knob range */
static int ge_fg_get(const uint8_t *eff, int f, int *lo, int *hi)
{
    int v = (int)gen_fd_get(eff, GK_FUGUE, f);
    *lo = f == GFFG_OCT ? -1 : f == GFFG_BUSY ? 1 : 0;
    *hi = f == GFFG_THEME ? 2 : f == GFFG_OCT ? 1 : f == GFFG_BUSY ? 3 : 100;
    return f == GFFG_STRICT ? mach_strict_of((unsigned)v) : f == GFFG_OCT ? v - 1 : v;
}
static void ge_fg_view(const uint8_t *eff, int f, ge_view_t *out)
{
    int lo, hi, v = ge_fg_get(eff, f, &lo, &hi);
    char *e = out->val;
    out->name = GE_FG_NAME[f];
    out->num = v - lo;
    out->max = hi - lo;
    if (f == GFFG_THEME || f == GFFG_BUSY)
        ge_sput(e, GE_FG_SHOW[f == GFFG_BUSY ? v + 2 : v]);   /* (THEME 0..2; BUSY 1..3 at 3..5) */
    else if (f == GFFG_ENT)
        ge_sput(ge_nput(e, v), "%");
    else
        ge_nput(v > 0 && f == GFFG_OCT ? ge_sput(e, "+") : e, v);   /* (OCTAVE -1, 0, +1; STRICT the number) */
}
/* a turn: only the field's bits written; the first real change on another kind's record writes the fugue's defaults first
 * (lazy overwrite, as Nebula's) */
static int ge_fg_edit(uint8_t rec[GE_REC], int f, int kit, int d, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    int lo, hi, was, v;
    ge_effective(rec, GE_KIND_FUGUE, kit, env, eff);
    was = ge_fg_get(eff, f, &lo, &hi);
    v = ge_clampi(was + d, lo, hi);
    if (v == was)
        return 0;
    gen_fd_put(eff, GK_FUGUE, f, (uint32_t)(f == GFFG_STRICT || f == GFFG_OCT ? v + 1 : v));
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}
#endif

void ge_view(const uint8_t rec[GE_REC], int kind, int kit, int slot, int k, int gsel, const ge_env_t *env, ge_view_t *out)
{
    uint8_t eff[GE_REC];
    int f = ge_field_of(kind, kit, slot, k), lo, hi, v;
    char *e = out->val;
    out->name = 0;
    out->val[0] = 0;
    out->num = 0;
    out->max = 0;
    if (kind == GE_KIND_NEBULA && ge_nb_field(slot, k) >= 0) {
        ge_effective(rec, kind, kit, env, eff);
        ge_nb_view(eff, ge_nb_field(slot, k), out);
        return;
    }
#if GE_GV
    if (kind == GE_KIND_GROOVE) {
        if (ge_gv_field(slot, k) >= 0) {
            ge_effective(rec, kind, kit, env, eff);
            ge_gv_view(eff, ge_gv_field(slot, k), out);
        }
        return;
    }
    if (kind == GE_KIND_BASS) {
        if (ge_bs_field(slot, k) >= 0) {
            ge_effective(rec, kind, kit, env, eff);
            ge_bs_view(eff, ge_bs_field(slot, k), out);
        }
        return;
    }
    if (kind == GE_KIND_CHORDS) {
        if (ge_ch_field(slot, k) >= 0) {
            ge_effective(rec, kind, kit, env, eff);
            ge_ch_view(eff, ge_ch_field(slot, k), out);
        }
        return;
    }
#endif
#if GE_FG
    if (kind == GE_KIND_FUGUE) {
        if (ge_fg_field(slot, k) >= 0) {
            ge_effective(rec, kind, kit, env, eff);
            ge_fg_view(eff, ge_fg_field(slot, k), out);
        }
        return;
    }
#endif
    if (f == GEF_NONE)
        return;
    ge_effective(rec, kind, kit, env, eff);
    ge_frange(f, kit, env, &lo, &hi);
    v = f == GEF_SOUNDS ? 0 : ge_fget(eff, f, kit, gsel, env);
    out->name = ge_name_of(f, kit, gsel);
    out->num = v - lo;
    out->max = hi - lo;
    switch (f) {
    case GEF_ROT:
        if (v > 0)
            *e++ = '+';
        ge_nput(e, v);
        break;
    case GEF_NOTE:
        if (kit)
            ge_sput(e, env->sound_name(v - 1));
        else
            env->note_text(v, e);
        break;
    case GEF_ON: ge_sput(e, v ? "on" : "off"); out->num = v; out->max = 0; break;
    case GEF_LOGIC: ge_sput(e, GE_LOGIC_N[v]); out->num = v; out->max = 0; break;
    case GEF_GEN: ge_nput(e, v + 1); out->num = v; out->max = 0; break;
    case GEF_LAYER: ge_sput(e, v ? "replace" : "overlay"); out->num = v; out->max = 0; break;
    case GEF_CAT: ge_sput(e, env->catalog_name((unsigned)v)); out->num = v; out->max = 0; break;
    case GEF_SPIN: env->spin_text((unsigned)v, e); break;     /* v is ge_fget's, already clamped to spin_max[kit]: a kit shows the rate it runs */
    case GEF_TILT: e = ge_nput(e, env->tilt_deg((unsigned)v)); ge_sput(e, " deg"); break;
    case GEF_DENS: case GEF_ENTR: case GEF_PROB: e = ge_nput(e, v); ge_sput(e, "%"); break;
    case GEF_SPREAD: e = ge_nput(e, v); ge_sput(e, " oct"); break;
    case GEF_MAP: ge_sput(e, v ? "star" : "height"); out->num = v; out->max = 0; break;
    case GEF_GATE:
        if (!kit && v >= 100) {
            ge_sput(e, "hold");
        } else {
            e = ge_nput(e, v);
            ge_sput(e, "%");
        }
        break;
    case GEF_SOUNDS: {
        int p = ge_sp_index(ge_kmask(eff));
        ge_sput(e, p < 0 ? "CUSTOM" : GE_SP[p].name);
        out->num = p < 0 ? 6 : p;
        out->max = 0;
        break;
    }
    default: ge_nput(e, v); break;                            /* pulse, steps, vel, poly, octave: the number */
    }
}

int ge_edit(uint8_t rec[GE_REC], int kind, int kit, int slot, int k, uint8_t *gsel, int d, const ge_env_t *env)
{
    uint8_t eff[GE_REC], was[GE_REC];
    int f = ge_field_of(kind, kit, slot, k), lo, hi, v;
    d = ge_clampi(d, -1000, 1000);                           /* callers pass small steps; this keeps v + d from overflowing */
    if (kind == GE_KIND_NEBULA && ge_nb_field(slot, k) >= 0 && d != 0)
        return ge_nb_edit(rec, ge_nb_field(slot, k), kit, d, env);
#if GE_GV
    if (kind == GE_KIND_GROOVE)
        return ge_gv_field(slot, k) >= 0 && d != 0 ? ge_gv_edit(rec, ge_gv_field(slot, k), kit, d, env) : 0;
    if (kind == GE_KIND_BASS)
        return ge_bs_field(slot, k) >= 0 && d != 0 ? ge_bs_edit(rec, ge_bs_field(slot, k), kit, d, env) : 0;
    if (kind == GE_KIND_CHORDS)
        return ge_ch_field(slot, k) >= 0 && d != 0 ? ge_ch_edit(rec, ge_ch_field(slot, k), kit, d, env) : 0;
#endif
#if GE_FG
    if (kind == GE_KIND_FUGUE)
        return ge_fg_field(slot, k) >= 0 && d != 0 ? ge_fg_edit(rec, ge_fg_field(slot, k), kit, d, env) : 0;
#endif
    if (f == GEF_NONE || d == 0)
        return 0;
    if (f == GEF_GEN) {                                      /* the UI's own state: no record bits, no lazy overwrite */
        int n = ge_clampi((int)*gsel + d, 0, 3), ch = n != (int)*gsel ? GE_CH_SEL : 0;
        *gsel = (uint8_t)n;
        return ch;
    }
    ge_effective(rec, kind, kit, env, eff);
    ge_rcopy(was, eff);
    if (f == GEF_SOUNDS) {
        int p = ge_sp_index(ge_kmask(eff));
        p = p < 0 ? (d > 0 ? 0 : 5) : ge_clampi(p + (d > 0 ? 1 : -1), 0, 5);
        if (GE_SP[p].mask == ge_kmask(eff))
            return 0;                                      /* the same set (a stored 0 already reads as DRUMS8): nothing to write */
        ge_kview_put(eff, GE_SP[p].mask, ge_kmap(eff));
    } else {
        ge_frange(f, kit, env, &lo, &hi);
        v = ge_fget(eff, f, kit, *gsel, env);
        v = (f == GEF_ON || f == GEF_LAYER || f == GEF_MAP) ? d > 0 : ge_clampi(v + d, lo, hi);
        ge_fput(eff, f, *gsel, v);
    }
    if (!ge_rdiff(eff, was))
        return 0;
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}

static int ge_seed_step(uint8_t rec[GE_REC], int kind, int kit, int s, const ge_env_t *env)   /* TURING, GROOVE, BASS, CHORDS: the seed one detent, inside 1..65535 */
{
    uint8_t eff[GE_REC];
    int f = GE_GV && kind == GE_KIND_GROOVE ? GFGV_SEED : GE_GV && kind == GE_KIND_BASS ? GFBS_SEED
          : GE_GV && kind == GE_KIND_CHORDS ? GFCH_SEED : GFT_SEED;
    uint32_t v;
#if GE_FG
    if (kind == GE_KIND_FUGUE)                         /* (FUGUE's too: fugue Task 11b) */
        f = GFFG_SEED;
#endif
    ge_effective(rec, kind, kit, env, eff);
    v = gen_fd_get(eff, kind, f);
    v = s > 0 ? (v >= 65535u ? 1u : v + 1u) : (v <= 1u ? 65535u : v - 1u);
    gen_fd_put(eff, kind, f, v);
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}

int ge_preset(uint8_t rec[GE_REC], int kind, int kit, uint8_t *gsel, int d, const ge_env_t *env)
{
    int s = d > 0 ? 1 : -1, c;
    uint8_t eff[GE_REC];
#if GE_FG
    if (kind == GE_KIND_FUGUE)                         /* (the fugue's PRESET: its seed, fugue Task 11b) */
        return ge_seed_step(rec, kind, kit, s, env);
#endif
    if (kind == GE_KIND_TURING || (GE_GV && (kind == GE_KIND_GROOVE || kind == GE_KIND_BASS || kind == GE_KIND_CHORDS)))
        return ge_seed_step(rec, kind, kit, s, env);       /* the sequencer restarts the engine (seq_gen_restart, called by the UI);
                                                            * Groove's bars follow the new seed from the next bar */
    if (kind != GE_KIND_EUCLID && kind != GE_KIND_STARS)
        return 0;                                          /* GRIDS: its lattice walk is Part D's; NEBULA: none (its footer says no PRESET) */
    if (kind == GE_KIND_EUCLID) {                          /* a shortcut for the GEN knob; the record is not touched */
        *gsel = (uint8_t)((*gsel + 4 + s) & 3);
        return GE_CH_SEL;
    }
    ge_effective(rec, kind, kit, env, eff);
    c = ge_fget(eff, GEF_CAT, kit, 0, env);
    ge_fput(eff, GEF_CAT, 0, (c + CON_NUM_CATALOGS + s) % CON_NUM_CATALOGS);
    ge_rcopy(rec, eff);
    return GE_CH_REC;
}

void ge_euclid_get(const uint8_t rec[GE_REC], int kit, const ge_env_t *env, ge_euclid_t *e)
{
    uint8_t eff[GE_REC];
    ge_effective(rec, GE_KIND_EUCLID, kit, env, eff);
    e->logic = (uint8_t)ge_fget(eff, GEF_LOGIC, kit, 0, env);
    e->replace = (uint8_t)ge_fget(eff, GEF_LAYER, kit, 0, env);
    e->quirk = (uint8_t)ge_bget(eff, GEB_QUIRK, 1);
    for (int g = 0; g < 4; g++) {
        e->g[g].on = (uint8_t)ge_fget(eff, GEF_ON, kit, g, env);
        e->g[g].steps = (uint8_t)ge_fget(eff, GEF_STEPS, kit, g, env);
        e->g[g].pulses = (uint8_t)ge_fget(eff, GEF_PULSE, kit, g, env);
        e->g[g].rot = (int8_t)ge_fget(eff, GEF_ROT, kit, g, env);
        e->g[g].note = (uint8_t)gen_note_use((int)ge_bget(eff, ge_gbase(g) + GEG_NOTE, 7), kit);   /* the rule the bake applies (a synth's 0 is no note) */
        e->g[g].vel = (uint8_t)ge_fget(eff, GEF_VEL, kit, g, env);
    }
}

int ge_quirk_get(const uint8_t rec[GE_REC])
{
    return ge_kind(rec) == GE_KIND_EUCLID ? (int)ge_bget(rec, GEB_QUIRK, 1) : 0;
}

int ge_quirk_toggle(uint8_t rec[GE_REC], int kit, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    if (gen_is_x(ge_kind(rec)))
        return 0;                                          /* Euclid's ownership flag: inert for NEBULA, TURING and GRIDS (their record is not overwritten) */
    ge_effective(rec, GE_KIND_EUCLID, kit, env, eff);
    ge_bput(eff, GEB_QUIRK, 1, ge_bget(eff, GEB_QUIRK, 1) ^ 1u);
    ge_rcopy(rec, eff);
    return (int)ge_bget(rec, GEB_QUIRK, 1);
}

unsigned ge_kit_sounds(const uint8_t rec[GE_REC], const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    ge_effective(rec, GE_KIND_STARS, 1, env, eff);
    return ge_kmask(eff);
}

int ge_kit_map(const uint8_t rec[GE_REC], const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    ge_effective(rec, GE_KIND_STARS, 1, env, eff);
    return ge_kmap(eff);
}

int ge_kit_toggle(uint8_t rec[GE_REC], int s0, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    unsigned m;
    if (s0 < 0 || s0 >= (int)NDRUM)
        return 0;
    ge_effective(rec, GE_KIND_STARS, 1, env, eff);
    m = (ge_kmask(eff) ^ (1u << s0)) & KIT_ALL;
    if (!m)
        return 0;                                          /* the last sound stays on */
    ge_kview_put(eff, m, ge_kmap(eff));
    ge_rcopy(rec, eff);
    return 1;
}

unsigned ge_kit_sounds_k(const uint8_t rec[GE_REC], int kind, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    if (kind == GE_KIND_TURING) {
        ge_effective(rec, kind, 1, env, eff);
        return gen_mask_use(gen_fd_get(eff, kind, GFT_KMASK));
    }
    return kind == GE_KIND_STARS ? ge_kit_sounds(rec, env) : 0u;
}

int ge_kit_toggle_k(uint8_t rec[GE_REC], int kind, int s0, const ge_env_t *env)
{
    uint8_t eff[GE_REC];
    unsigned m;
    int f;
    if (kind != GE_KIND_TURING)
        return kind == GE_KIND_STARS ? ge_kit_toggle(rec, s0, env) : 0;
    if (s0 < 0 || s0 >= (int)NDRUM)
        return 0;
    f = GFT_KMASK;
    ge_effective(rec, kind, 1, env, eff);
    m = (gen_mask_use(gen_fd_get(eff, kind, f)) ^ (1u << s0)) & KIT_ALL;
    if (!m)
        return 0;                                          /* the last sound stays on */
    gen_fd_put(eff, kind, f, m);
    ge_rcopy(rec, eff);
    return 1;
}

int ge_grids_node(const uint8_t rec[GE_REC])
{
    unsigned i = (gen_fd_get(rec, GK_GRIDS, GFG_X) + 32u) / 64u, j = (gen_fd_get(rec, GK_GRIDS, GFG_Y) + 32u) / 64u;
    if (i > 4u)
        i = 4u;
    if (j > 4u)
        j = 4u;
    return (int)(j * 5u + i);
}

void ge_preset_text(const uint8_t rec[GE_REC], int kind, int kit, int gsel, const ge_env_t *env, char title[16], char val[24])
{
    ge_view_t v;
    title[0] = 0;
    val[0] = 0;
    switch (kind) {
    case GE_KIND_EUCLID:
        ge_sput(title, "GENERATOR");
        ge_nput(val, (gsel & 3) + 1);
        break;
    case GE_KIND_STARS:
        ge_sput(title, "CATALOG");
        ge_view(rec, GE_KIND_STARS, kit, 0, 1, 0, env, &v);
        ge_sput(val, v.val);
        break;
    case GE_KIND_TURING:
        ge_sput(title, "SEED");
        ge_nput(val, (int)gen_fd_get(rec, kind, GFT_SEED));
        break;
#if GE_GV
    case GE_KIND_GROOVE:
        ge_sput(title, "SEED");
        ge_nput(val, (int)gen_fd_get(rec, kind, GFGV_SEED));
        break;
    case GE_KIND_BASS:
        ge_sput(title, "SEED");
        ge_nput(val, (int)gen_fd_get(rec, kind, GFBS_SEED));
        break;
    case GE_KIND_CHORDS:
        ge_sput(title, "SEED");
        ge_nput(val, (int)gen_fd_get(rec, kind, GFCH_SEED));
        break;
#endif
#if GE_FG
    case GE_KIND_FUGUE:
        ge_sput(title, "SEED");
        ge_nput(val, (int)gen_fd_get(rec, kind, GFFG_SEED));
        break;
#endif
    case GE_KIND_GRIDS:
        ge_sput(title, "NODE");
        ge_sput(ge_nput(val, ge_grids_node(rec) + 1), " of 25");
        break;
    default:
        break;
    }
}
