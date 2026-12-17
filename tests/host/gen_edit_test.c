/* SPDX-License-Identifier: GPL-3.0-only */
/* gen_edit.c against the persistence spec's bit layout (section 7): defaults, lazy overwrite, each knob's field and
 * nothing else, the kit view, the PRESET steps, and totality on any bytes. */
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "gen_edit.h"
#include "pattern.h"
#include "nebula.h"                   /* neb_speed_text, neb_rate_cap, neb_chord_name: what Nebula's views show */

_Static_assert(GE_REC == GEN_B, "gen_edit's record size is pattern.h's GEN_B");   /* the module stays free of pattern.h; the test ties them */

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static unsigned rd(const uint8_t *r, unsigned pos, unsigned n)
{
    unsigned v = 0;
    for (unsigned i = 0; i < n; i++, pos++)
        v |= (unsigned)((r[pos >> 3] >> (pos & 7u)) & 1u) << i;
    return v;
}
static void wr(uint8_t *r, unsigned pos, unsigned n, unsigned v)
{
    for (unsigned i = 0; i < n; i++, pos++) {
        uint8_t m = (uint8_t)(1u << (pos & 7u));
        if ((v >> i) & 1u)
            r[pos >> 3] |= m;
        else
            r[pos >> 3] &= (uint8_t)~m;
    }
}

static const char *const CAT[27] = {"c0", "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8", "c9", "c10",
                                    "c11", "c12", "c13", "c14", "c15", "c16", "c17", "c18", "c19", "c20",
                                    "c21", "c22", "c23", "c24", "c25", "c26"};
static void put_uns(char *o, unsigned v)
{
    char t[12];
    unsigned n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n)
        *o++ = t[--n];
    *o = 0;
}
static const char *e_cat(unsigned i) { return i < 27u ? CAT[i] : "?"; }
static void e_spin(unsigned i, char *o) { *o++ = 's'; put_uns(o, i); }
static int e_tilt(unsigned v) { return (int)(v * 360u / 128u) - 180; }
static void e_note(int n, char *o) { *o++ = 'n'; put_uns(o, (unsigned)n); }
static const char *e_snd(int s)
{
    static const char *const N[11] = {"kick", "snare", "hat", "open", "clap", "ltom", "htom", "conga", "shaker", "string", "fm"};
    return s >= 0 && s < 11 ? N[s] : "?";
}
static const ge_env_t ENV = {e_cat, e_spin, e_tilt, e_note, e_snd, 128, {200, 120}};

static ge_view_t V;
static const char *vname(const uint8_t *r, int kind, int kit, int slot, int k, int g)
{
    ge_view(r, kind, kit, slot, k, g, &ENV, &V);
    return V.name;
}
static const char *vtext(const uint8_t *r, int kind, int kit, int slot, int k, int g)
{
    ge_view(r, kind, kit, slot, k, g, &ENV, &V);
    return V.name ? V.val : 0;
}
/* a default record, one edit of d, and what the knob shows */
static const char *after(int kind, int kit, int slot, int k, int g, int d)
{
    uint8_t r[GE_REC];
    uint8_t gs = (uint8_t)g;
    ge_default(r, kind, kit, &ENV);
    ge_edit(r, kind, kit, slot, k, &gs, d, &ENV);
    return vtext(r, kind, kit, slot, k, g);
}

static void t_defaults(void)
{
    uint8_t r[GE_REC];
    ge_euclid_t e;
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    CHECK(ge_kind(r) == GE_KIND_EUCLID && rd(r, 0, 2) == 1);
    ge_euclid_get(r, 0, &ENV, &e);
    CHECK(e.logic == 0 && e.replace == 0 && e.quirk == 0);
    for (int g = 0; g < 4; g++)
        CHECK(!e.g[g].on && e.g[g].steps == 16 && e.g[g].pulses == 4 && e.g[g].rot == 0 && e.g[g].note == 60 &&
              e.g[g].vel == 100);                                                /* an untouched record bakes nothing */
    CHECK(rd(r, 6 + 1, 6) == 15 && rd(r, 6 + 7, 7) == 4 && rd(r, 6 + 14, 7) == 64 && rd(r, 6 + 21, 7) == 60 &&
          rd(r, 6 + 28, 7) == 100 && rd(r, 6, 1) == 0);                           /* generator 0 at the spec's offsets */
    CHECK(rd(r, 6 + 35 + 21, 7) == 60 && rd(r, 6 + 3 * 35 + 28, 7) == 100 && rd(r, 146, 1) == 0);
    ge_default(r, GE_KIND_EUCLID, 1, &ENV);
    ge_euclid_get(r, 1, &ENV, &e);
    for (int g = 0; g < 4; g++)
        CHECK(e.g[g].note == g + 1);                                              /* a kit: sounds 1 to 4, not pitch 60 */

    ge_default(r, GE_KIND_STARS, 0, &ENV);
    CHECK(ge_kind(r) == GE_KIND_STARS);
    CHECK(rd(r, 2, 5) == 0 && rd(r, 7, 8) == 128 && rd(r, 15, 7) == 64 && rd(r, 22, 7) == 100 && rd(r, 29, 3) == 2);
    CHECK(rd(r, 32, 7) == 100 && rd(r, 39, 7) == 0 && rd(r, 46, 8) == 50 && rd(r, 54, 3) == 2 && rd(r, 57, 4) == 5);
    CHECK(rd(r, 61, 7) == 100 && rd(r, 68, 1) == 0 && rd(r, 69, 4) == 0 && rd(r, 73, 4) == 0);
    ge_default(r, GE_KIND_STARS, 1, &ENV);
    CHECK(ge_kit_map(r, &ENV) == KMAP_HEIGHT && ge_kit_sounds(r, &ENV) == 0x0FFu);
    CHECK(rd(r, 57, 4) == 0 && rd(r, 68, 7) == 0 && rd(r, 29, 3) == 0);          /* a stored mask of 0 reads as DRUMS8: the all-zero kit view, as pattern.c's gen_defaults writes it */
    CHECK(rd(r, 31, 1) == 0 && rd(r, 75, 1) == 0 && rd(r, 76, 1) == 0);          /* the kit view's spare bits */
    CHECK(ge_kit_sounds(r, &ENV) == 0x0FFu);
    printf("ok defaults\n");
}

static void t_names(void)
{
    static const char *const ES[3][4] = {{0, "PULSE 1", "STEPS 1", "ROTATE 1"}, {"NOTE 1", "VEL 1", "ON 1", "LOGIC"}, {"GEN", "LAYER", 0, 0}};
    static const char *const EK[3][4] = {{0, "PULSE 1", "STEPS 1", "ROTATE 1"}, {"SOUND 1", "VEL 1", "LOGIC", "ON 1"}, {"GEN", "LAYER", 0, 0}};
    static const char *const SS[3][4] = {{0, "CATALOG", "SPIN", "TILT"}, {"DENSITY", "SPREAD", "VEL", "ENTROPY"}, {"GATE", "POLY", "OCTAVE", "PROB"}};
    static const char *const SK[3][4] = {{0, "CATALOG", "SPIN", "TILT"}, {"DENSITY", "MAP", "VEL", "ENTROPY"}, {"GATE", "POLY", "SOUNDS", "PROB"}};
    uint8_t r[GE_REC];
    for (int kit = 0; kit < 2; kit++)
        for (int kind = GE_KIND_EUCLID; kind <= GE_KIND_STARS; kind++) {
            const char *const (*want)[4] = kind == GE_KIND_EUCLID ? (kit ? EK : ES) : (kit ? SK : SS);
            ge_default(r, kind, kit, &ENV);
            for (int slot = 0; slot < 3; slot++)
                for (int k = 0; k < 4; k++) {
                    const char *n = vname(r, kind, kit, slot, k, 0);
                    CHECK((n == 0) == (want[slot][k] == 0));
                    if (n && want[slot][k])
                        CHECK(!strcmp(n, want[slot][k]));
                }
        }
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    CHECK(!strcmp(vname(r, GE_KIND_EUCLID, 0, 0, 1, 2), "PULSE 3"));              /* the selected generator's number */
    CHECK(vname(r, GE_KIND_EUCLID, 0, 3, 0, 0) == 0 && vname(r, GE_KIND_NONE, 0, 0, 1, 0) == 0);
    printf("ok names\n");
}

static void t_values(void)
{
    /* every field clamps at both ends; texts as the strip prints them */
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 0, 1, 0, 200), "64") && !strcmp(after(GE_KIND_EUCLID, 0, 0, 1, 0, -200), "0"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 0, 2, 0, 200), "64") && !strcmp(after(GE_KIND_EUCLID, 0, 0, 2, 0, -200), "1"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 0, 3, 0, 200), "+63") && !strcmp(after(GE_KIND_EUCLID, 0, 0, 3, 0, -200), "-63"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 1, 0, 0, 200), "n127") && !strcmp(after(GE_KIND_EUCLID, 0, 1, 0, 0, -200), "n1"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 1, 1, 0, 0, 200), "fm") && !strcmp(after(GE_KIND_EUCLID, 1, 1, 0, 0, -200), "kick"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 1, 1, 0, 200), "127") && !strcmp(after(GE_KIND_EUCLID, 0, 1, 1, 0, -200), "1"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 1, 2, 0, 1), "on") && !strcmp(after(GE_KIND_EUCLID, 0, 1, 2, 0, -1), "off"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 1, 1, 3, 0, 1), "on"));                    /* a kit: ON is knob 4 */
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 1, 3, 0, 200), "sub") && !strcmp(after(GE_KIND_EUCLID, 0, 1, 3, 0, -200), "or"));
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 1, 3, 0, 5), "sub") && !strcmp(after(GE_KIND_EUCLID, 0, 1, 3, 0, 4), "nand"));   /* sub is the sixth */
    CHECK(!strcmp(after(GE_KIND_EUCLID, 1, 1, 2, 0, 200), "sub"));                 /* a kit: LOGIC is knob 3 */
    CHECK(!strcmp(after(GE_KIND_EUCLID, 0, 2, 1, 0, 1), "replace") && !strcmp(after(GE_KIND_EUCLID, 0, 2, 1, 0, -1), "overlay"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 0, 1, 0, 200), "c26") && !strcmp(after(GE_KIND_STARS, 0, 0, 1, 0, -200), "c0"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 0, 2, 0, 300), "s200") && !strcmp(after(GE_KIND_STARS, 1, 0, 2, 0, 300), "s120"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 0, 2, 0, -300), "s0"));                  /* the spin ceiling per kind */
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 0, 3, 0, 200), "177 deg") && !strcmp(after(GE_KIND_STARS, 0, 0, 3, 0, -200), "-180 deg"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 1, 0, 0, 200), "100%") && !strcmp(after(GE_KIND_STARS, 0, 1, 0, 0, -200), "0%"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 1, 1, 0, 200), "8 oct") && !strcmp(after(GE_KIND_STARS, 0, 1, 1, 0, -200), "1 oct"));
    CHECK(!strcmp(after(GE_KIND_STARS, 1, 1, 1, 0, 1), "star") && !strcmp(after(GE_KIND_STARS, 1, 1, 1, 0, -1), "height"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 1, 2, 0, 200), "127") && !strcmp(after(GE_KIND_STARS, 0, 1, 2, 0, -200), "1"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 1, 3, 0, 200), "100%") && !strcmp(after(GE_KIND_STARS, 0, 1, 3, 0, -200), "0%"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 2, 0, 0, 200), "hold") && !strcmp(after(GE_KIND_STARS, 0, 2, 0, 0, 49), "99%"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 2, 0, 0, -200), "1%"));                  /* synth gate 1 to 100, 100 = hold */
    CHECK(!strcmp(after(GE_KIND_STARS, 1, 2, 0, 0, 200), "99%") && !strcmp(after(GE_KIND_STARS, 1, 2, 0, 0, -200), "4%"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 2, 1, 0, 200), "16") && !strcmp(after(GE_KIND_STARS, 0, 2, 1, 0, -200), "1"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 2, 2, 0, 200), "9") && !strcmp(after(GE_KIND_STARS, 0, 2, 2, 0, -200), "-1"));
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 2, 3, 0, 200), "100%") && !strcmp(after(GE_KIND_STARS, 0, 2, 3, 0, -200), "0%"));
    /* a bar for the numeric knobs: num 0..max; the name-like ones max 0 */
    {
        uint8_t r[GE_REC];
        ge_default(r, GE_KIND_EUCLID, 0, &ENV);
        ge_view(r, GE_KIND_EUCLID, 0, 0, 2, 0, &ENV, &V);
        CHECK(V.num == 15 && V.max == 63);                                        /* steps 16 of 1..64 */
        ge_view(r, GE_KIND_EUCLID, 0, 1, 3, 0, &ENV, &V);
        CHECK(V.max == 0);
    }
    printf("ok values\n");
}

static void t_lazy(void)
{
    uint8_t r[GE_REC], was[GE_REC], gs = 0;
    ge_euclid_t e;
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    wr(r, 22, 7, 37);                                                             /* a Stars setup: density 37 */
    memcpy(was, r, GE_REC);
    CHECK(!strcmp(vtext(r, GE_KIND_EUCLID, 0, 1, 0, 0), "n60"));                  /* the Euclid page reads defaults ... */
    CHECK(!memcmp(r, was, GE_REC) && ge_kind(r) == GE_KIND_STARS);                /* ... and browsing wrote nothing */
    CHECK(ge_edit(r, GE_KIND_EUCLID, 0, 1, 2, &gs, -1, &ENV) == 0);               /* ON is off already: a no-op writes nothing */
    CHECK(!memcmp(r, was, GE_REC));
    CHECK(ge_edit(r, GE_KIND_EUCLID, 0, 0, 1, &gs, 0, &ENV) == 0);                /* a zero turn too */
    CHECK(ge_edit(r, GE_KIND_EUCLID, 0, 1, 2, &gs, 1, &ENV) == GE_CH_REC);        /* the first real edit: Euclid defaults + ON */
    CHECK(ge_kind(r) == GE_KIND_EUCLID);
    ge_euclid_get(r, 0, &ENV, &e);
    CHECK(e.g[0].on == 1 && !e.g[1].on && e.g[0].steps == 16 && e.g[0].note == 60);
    CHECK(rd(r, 22, 7) != 37 || ge_kind(r) == GE_KIND_EUCLID);                    /* the Stars density is gone (an edit discards it) */
    /* and back: Stars reads defaults, density 100, until an edit */
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 0, 1, 0, 0), "100%"));
    /* an edit that hits the end writes nothing either */
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    wr(r, 6 + 7, 7, 64);
    memcpy(was, r, GE_REC);
    CHECK(ge_edit(r, GE_KIND_EUCLID, 0, 0, 1, &gs, 1, &ENV) == 0 && !memcmp(r, was, GE_REC));
    /* a record of kind none (an old project): both pages read defaults */
    memset(r, 0, GE_REC);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 0, 1, 0, 0), "100%") && !strcmp(vtext(r, GE_KIND_EUCLID, 0, 0, 2, 0), "16"));
    memset(r, 0xFF, GE_REC);
#if MOD_FUGUE && FUGUE_LIVE
    CHECK(ge_kind(r) == GE_KIND_FUGUE);                                           /* tag 3, sub-kind 7: the fugue's, live */
#else
    CHECK(ge_kind(r) == GE_KIND_NONE);                                            /* kind 3 reads as none */
#endif
    printf("ok lazy\n");
}

/* which bits a knob may change: the spec's offsets, written down independently of gen_edit.c */
static void setw(uint8_t *m, unsigned off, unsigned w)
{
    for (unsigned i = 0; i < w; i++)
        m[(off + i) >> 3] |= (uint8_t)(1u << ((off + i) & 7u));
}
/* the kit view's record bits (spec section 7): sound mask bits 0-10, map bits 29-30, spare 31, 75, 76 */
static const uint8_t KB[16] = {57, 58, 59, 60, 68, 69, 70, 71, 72, 73, 74, 29, 30, 31, 75, 76};
static int allow(uint8_t *m, int kind, int kit, int slot, int k, int g)
{
    unsigned b = 6u + 35u * (unsigned)g;
    memset(m, 0, GE_REC);
    if (kind == GE_KIND_EUCLID) {
        if (slot == 0 && k == 1) setw(m, b + 7, 7);
        else if (slot == 0 && k == 2) setw(m, b + 1, 6);
        else if (slot == 0 && k == 3) setw(m, b + 14, 7);
        else if (slot == 1 && k == 0) setw(m, b + 21, 7);
        else if (slot == 1 && k == 1) setw(m, b + 28, 7);
        else if (slot == 1 && k == (kit ? 3 : 2)) setw(m, b, 1);
        else if (slot == 1 && k == (kit ? 2 : 3)) setw(m, 2, 3);
        else if (slot == 2 && k == 1) setw(m, 5, 1);
        else if (slot == 2 && k == 0) return 1;                                   /* GEN: the UI's own, no record bits */
        else return 0;
        return 1;
    }
    if (slot == 0 && k == 1) setw(m, 2, 5);
    else if (slot == 0 && k == 2) setw(m, 7, 8);
    else if (slot == 0 && k == 3) setw(m, 15, 7);
    else if (slot == 1 && k == 0) setw(m, 22, 7);
    else if (slot == 1 && k == 1) setw(m, 29, kit ? 2 : 3);
    else if (slot == 1 && k == 2) setw(m, 32, 7);
    else if (slot == 1 && k == 3) setw(m, 39, 7);
    else if (slot == 2 && k == 0) setw(m, 46, 8);
    else if (slot == 2 && k == 1) { setw(m, 54, 3); setw(m, 77, 1); }             /* POLY: bits 54..56 and its high bit 77 */
    else if (slot == 2 && k == 2) {
        if (kit)
            for (unsigned i = 0; i < 16u; i++)
                setw(m, KB[i], 1);                                                /* SOUNDS: the kit view's bits */
        else
            setw(m, 57, 4);
    } else if (slot == 2 && k == 3) setw(m, 61, 7);
    else return 0;
    return 1;
}

static uint32_t rng = 2463534242u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static void t_bits_only(void)
{
    static const int D[4] = {1, -1, 9, -9};
    long edits = 0;
    for (int iter = 0; iter < 150; iter++)
        for (int kind = GE_KIND_EUCLID; kind <= GE_KIND_STARS; kind++)
            for (int kit = 0; kit < 2; kit++) {
                uint8_t base[GE_REC];
                for (unsigned i = 0; i < GE_REC; i++)
                    base[i] = (uint8_t)rnd();
                wr(base, 0, 2, (unsigned)kind);
                for (int slot = 0; slot < 3; slot++)
                    for (int k = 0; k < 4; k++)
                        for (int g = 0; g < 4; g++)
                            for (int di = 0; di < 4; di++) {
                                uint8_t r[GE_REC], m[GE_REC], gs = (uint8_t)g;
                                int ok;
                                memcpy(r, base, GE_REC);
                                ok = allow(m, kind, kit, slot, k, g);
                                ge_edit(r, kind, kit, slot, k, &gs, D[di], &ENV);
                                CHECK(ge_kind(r) == kind);
                                if (!ok) {
                                    CHECK(!memcmp(r, base, GE_REC));              /* an unused knob changes nothing */
                                    continue;
                                }
                                for (unsigned i = 0; i < GE_REC; i++)
                                    if ((uint8_t)((r[i] ^ base[i]) & ~m[i])) {
                                        printf("  kind %d kit %d slot %d k %d g %d d %d byte %u\n", kind, kit, slot, k, g, D[di], i);
                                        CHECK(0);
                                    }
                                CHECK(gs == (slot == 2 && k == 0 && kind == GE_KIND_EUCLID ? gs : (uint8_t)g));
                                edits++;
                            }
            }
    CHECK(edits > 10000);
    printf("ok bits_only (%ld edits)\n", edits);
}

static void t_total(void)
{
    /* page_knobs must be total: any bytes, any state, every knob of every page */
    for (int iter = 0; iter < 400; iter++)
        for (int kind = GE_KIND_NONE; kind <= GE_KIND_STARS; kind++)
            for (int kit = 0; kit < 2; kit++) {
                uint8_t r[GE_REC];
                for (unsigned i = 0; i < GE_REC; i++)
                    r[i] = (uint8_t)rnd();
                for (int slot = -1; slot < 4; slot++)
                    for (int k = -1; k < 5; k++)
                        for (int g = 0; g < 8; g++) {
                            ge_view(r, kind, kit, slot, k, g, &ENV, &V);
                            if (V.name) {
                                CHECK(strlen(V.val) <= 23);
                                CHECK(V.num >= 0 && (V.max == 0 || V.num <= V.max));
                            }
                        }
            }
    printf("ok total\n");
}

static void t_sounds(void)
{
    uint8_t r[GE_REC], gs = 0;
    ge_default(r, GE_KIND_STARS, 1, &ENV);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 1, 2, 2, 0), "DRUMS8"));
    CHECK(ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, -1, &ENV) == 0);                /* DRUMS8 is the first: stays */
    CHECK(ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV) == GE_CH_REC && !strcmp(vtext(r, GE_KIND_STARS, 1, 2, 2, 0), "ALL11"));
    CHECK(ge_kit_sounds(r, &ENV) == 0x7FFu);
    ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 1, 2, 2, 0), "BASIC5") && ge_kit_sounds(r, &ENV) == 0x01Fu);
    ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 1, 2, 2, 0), "K+S+H") && ge_kit_sounds(r, &ENV) == 0x007u);
    ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 1, 2, 2, 0), "PERC") && ge_kit_sounds(r, &ENV) == 0x1E0u);
    ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 1, 2, 2, 0), "TONAL") && ge_kit_sounds(r, &ENV) == 0x600u);
    CHECK(ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV) == 0);                 /* the last preset: stays */
    /* black keys toggle sounds; CUSTOM names any other set; the last sound cannot be switched off */
    ge_default(r, GE_KIND_STARS, 1, &ENV);
    CHECK(ge_kit_toggle(r, 0, &ENV) == 1 && ge_kit_sounds(r, &ENV) == 0x0FEu);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 1, 2, 2, 0), "CUSTOM"));
    ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV);                             /* from CUSTOM, forward: the first preset */
    CHECK(ge_kit_sounds(r, &ENV) == 0x0FFu);
    ge_kit_toggle(r, 0, &ENV);
    ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, -1, &ENV);                            /* from CUSTOM, back: the last preset */
    CHECK(ge_kit_sounds(r, &ENV) == 0x600u);
    memset(r, 0, GE_REC);
    wr(r, 0, 2, 2);
    wr(r, 57, 1, 1);                                                              /* mask bit 0 only (a raw one-sound set) */
    CHECK(ge_kit_sounds(r, &ENV) == 0x001u);
    CHECK(ge_kit_toggle(r, 0, &ENV) == 0 && ge_kit_sounds(r, &ENV) == 0x001u);    /* the last one stays on */
    CHECK(ge_kit_toggle(r, 3, &ENV) == 1 && ge_kit_sounds(r, &ENV) == 0x009u);
    CHECK(ge_kit_toggle(r, 11, &ENV) == 0 && ge_kit_toggle(r, -1, &ENV) == 0);    /* not a sound */
    /* a zero mask reads as DRUMS8 */
    memset(r, 0, GE_REC);
    wr(r, 0, 2, 2);
    CHECK(ge_kit_sounds(r, &ENV) == 0x0FFu);
    printf("ok sounds\n");
}

static void t_preset(void)
{
    uint8_t r[GE_REC], gs = 3;
    /* Euclid: PRESET walks the generator (wraps), the record is not touched */
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    {
        uint8_t was[GE_REC];
        memcpy(was, r, GE_REC);
        CHECK(ge_preset(r, GE_KIND_EUCLID, 0, &gs, 1, &ENV) == GE_CH_SEL && gs == 0);
        CHECK(ge_preset(r, GE_KIND_EUCLID, 0, &gs, -1, &ENV) == GE_CH_SEL && gs == 3);
        CHECK(!memcmp(r, was, GE_REC));
    }
    /* a stars record under the Euclid player: browsing generators does not overwrite it */
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    {
        uint8_t was[GE_REC];
        memcpy(was, r, GE_REC);
        ge_preset(r, GE_KIND_EUCLID, 0, &gs, 1, &ENV);
        CHECK(!memcmp(r, was, GE_REC) && ge_kind(r) == GE_KIND_STARS);
    }
    /* Stars: PRESET walks the catalog, wrapping 26 to 0 and 0 to 26 (27 catalogs since Phase 1 Task 4) */
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    CHECK(ge_preset(r, GE_KIND_STARS, 0, &gs, -1, &ENV) == GE_CH_REC && rd(r, 2, 5) == 26);
    CHECK(ge_preset(r, GE_KIND_STARS, 0, &gs, 1, &ENV) == GE_CH_REC && rd(r, 2, 5) == 0);
    CHECK(ge_preset(r, GE_KIND_STARS, 0, &gs, 1, &ENV) == GE_CH_REC && rd(r, 2, 5) == 1);
    /* on a Euclid record it is the lazy overwrite, like any Stars edit */
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    CHECK(ge_preset(r, GE_KIND_STARS, 0, &gs, 1, &ENV) == GE_CH_REC && ge_kind(r) == GE_KIND_STARS && rd(r, 2, 5) == 1);
    printf("ok preset\n");
}

static void t_quirk_reset(void)
{
    uint8_t r[GE_REC], d[GE_REC], gs = 0;
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    CHECK(ge_quirk_get(r) == 0);
    CHECK(ge_quirk_toggle(r, 0, &ENV) == 1 && rd(r, 146, 1) == 1 && ge_quirk_get(r) == 1);
    {
        ge_euclid_t e;
        ge_euclid_get(r, 0, &ENV, &e);
        CHECK(e.quirk == 1);
    }
    CHECK(ge_quirk_toggle(r, 0, &ENV) == 0 && rd(r, 146, 1) == 0);
    /* on a Stars record the first toggle is the lazy overwrite */
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    CHECK(ge_quirk_get(r) == 0 && ge_quirk_toggle(r, 0, &ENV) == 1 && ge_kind(r) == GE_KIND_EUCLID);
    /* RESET GENERATORS is ge_default: edits, the quirk and a raw tail are all gone */
    ge_edit(r, GE_KIND_EUCLID, 0, 0, 1, &gs, 5, &ENV);
    r[18] = 0xA5;
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    ge_default(d, GE_KIND_EUCLID, 0, &ENV);
    CHECK(!memcmp(r, d, GE_REC) && ge_quirk_get(r) == 0);
    printf("ok quirk_reset\n");
}

static void t_stale(void)
{
    /* a synth Euclid record read on a kit: notes clamp into the sounds 1..11 on read, the raw bits stay */
    uint8_t r[GE_REC], gs = 0;
    ge_euclid_t e;
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    ge_euclid_get(r, 1, &ENV, &e);
    CHECK(e.g[0].note == 11 && rd(r, 6 + 21, 7) == 60);
    CHECK(!strcmp(vtext(r, GE_KIND_EUCLID, 1, 1, 0, 0), "fm"));
    ge_edit(r, GE_KIND_EUCLID, 1, 1, 1, &gs, 1, &ENV);                            /* another field: the note is not rewritten */
    CHECK(rd(r, 6 + 21, 7) == 60);
    /* and a kit's low notes read on a synth as those (very low) notes */
    ge_default(r, GE_KIND_EUCLID, 1, &ENV);
    ge_euclid_get(r, 0, &ENV, &e);
    CHECK(e.g[0].note == 1 && e.g[3].note == 4);
    /* a Stars record written for a synth, read on a kit: its scale/root/octave bits are the sound mask */
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    CHECK(ge_kit_sounds(r, &ENV) == 0x005u);                                      /* octave+1 = 5 = 0101 in bits 57-60: sounds 1 and 3 */
    printf("ok stale\n");
}

/* the record codec of pattern.c (Part 1's gen_*) and this module read and write the same bits */
static void t_agree(void)
{
    ge_env_t env = ENV;
    env.spin_def = GEN_SPIN_DEF;
    for (int kit = 0; kit < 2; kit++)
        for (int kind = GE_KIND_EUCLID; kind <= GE_KIND_STARS; kind++) {
            uint8_t a[GE_REC], b[GE_REC];
            gen_t g;
            ge_default(a, kind, kit, &env);
            gen_defaults(&g, kind == GE_KIND_EUCLID ? GK_EUCLID : GK_STARS, kit);
            gen_pack(&g, b);
            CHECK(!memcmp(a, b, GE_REC));                                         /* the same untouched record, byte for byte */
        }
    for (int iter = 0; iter < 20000; iter++) {
        uint8_t r[GE_REC];
        gen_t g;
        ge_euclid_t e;
        int kit = iter & 1;
        for (unsigned i = 0; i < GE_REC; i++)
            r[i] = (uint8_t)rnd();
        wr(r, 0, 2, GK_EUCLID);
        ge_euclid_get(r, kit, &ENV, &e);
        CHECK(gen_unpack(r, GK_EUCLID, kit, &g) == 1);
        CHECK(e.logic == g.eu.logic && e.replace == g.eu.replace && e.quirk == g.eu.quirk);
        for (int i = 0; i < 4; i++)
            CHECK(e.g[i].on == g.eu.g[i].en && e.g[i].steps == g.eu.g[i].steps && e.g[i].pulses == g.eu.g[i].pulses &&
                  e.g[i].rot == g.eu.g[i].rot && e.g[i].vel == g.eu.g[i].vel &&
                  e.g[i].note == gen_note_use(g.eu.g[i].note, kit));
        wr(r, 0, 2, GK_STARS);
        CHECK(gen_unpack(r, GK_STARS, 1, &g) == 1);
        CHECK(ge_kit_sounds(r, &ENV) == gen_kit_mask(&g.st) && ge_kit_map(r, &ENV) == gen_kit_map(&g.st));
    }
    printf("ok agree\n");
}

static void t_spare_and_kind(void)
{
    /* (a) the kit view's spare bits 31, 75 and 76 are written as 0 by every kit-view write */
    uint8_t r[GE_REC], gs = 0;
    ge_default(r, GE_KIND_STARS, 1, &ENV);
    wr(r, 31, 1, 1);
    wr(r, 75, 1, 1);
    wr(r, 76, 1, 1);
    CHECK(ge_edit(r, GE_KIND_STARS, 1, 2, 2, &gs, 1, &ENV) == GE_CH_REC);        /* SOUNDS: DRUMS8 -> ALL11 */
    CHECK(rd(r, 31, 1) == 0 && rd(r, 75, 1) == 0 && rd(r, 76, 1) == 0);
    ge_default(r, GE_KIND_STARS, 1, &ENV);
    wr(r, 31, 1, 1);
    wr(r, 75, 1, 1);
    wr(r, 76, 1, 1);
    CHECK(ge_kit_toggle(r, 3, &ENV) == 1);
    CHECK(rd(r, 31, 1) == 0 && rd(r, 75, 1) == 0 && rd(r, 76, 1) == 0);
    /* (b) PRESET on a kind that is neither Euclid nor Stars does nothing */
    memset(r, 0, GE_REC);
    {
        uint8_t was[GE_REC];
        gs = 2;
        memcpy(was, r, GE_REC);
        CHECK(ge_preset(r, GE_KIND_NONE, 0, &gs, 1, &ENV) == 0 && gs == 2 && !memcmp(r, was, GE_REC));
        CHECK(ge_preset(r, GE_KIND_GRIDS, 1, &gs, -1, &ENV) == 0 && gs == 2 && !memcmp(r, was, GE_REC));   /* (Grids:
                                                                                       * no PRESET in any build; Chords' 7
                                                                                       * steps its seed where the song
                                                                                       * machine is live, GE_GV) */
    }
    /* (d) a huge turn is clamped, not an overflow */
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    ge_edit(r, GE_KIND_STARS, 0, 1, 0, &gs, INT_MAX, &ENV);
    CHECK(rd(r, 22, 7) == 100);
    ge_edit(r, GE_KIND_STARS, 0, 1, 0, &gs, INT_MIN, &ENV);
    CHECK(rd(r, 22, 7) == 0);
    printf("ok spare_and_kind\n");
}

/* a kit's spin index above its ceiling shows the clamped rate (the one con_cfg_build uses), not the raw byte's */
/* 16 stars: POLY 1..16, bit 77 the high bit of poly - 1 (the codec's GS_POLY_HI); the editor and the codec agree */
static void t_poly16(void)
{
    uint8_t r[GE_REC], gs = 0;
    CHECK(!strcmp(after(GE_KIND_STARS, 0, 2, 1, 0, 13), "16"));                  /* 3 + 13, from the default 3 */
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    CHECK(ge_edit(r, GE_KIND_STARS, 0, 2, 1, &gs, 200, &ENV) == GE_CH_REC && rd(r, 54, 3) == 7 && rd(r, 77, 1) == 1);
    CHECK(ge_edit(r, GE_KIND_STARS, 0, 2, 1, &gs, -7, &ENV) == GE_CH_REC && rd(r, 54, 3) == 0 && rd(r, 77, 1) == 1);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 0, 2, 1, 0), "9"));
    CHECK(ge_edit(r, GE_KIND_STARS, 0, 2, 1, &gs, -1, &ENV) == GE_CH_REC && rd(r, 54, 3) == 7 && rd(r, 77, 1) == 0);
    CHECK(!strcmp(vtext(r, GE_KIND_STARS, 0, 2, 1, 0), "8"));
    ge_default(r, GE_KIND_STARS, 1, &ENV);                                        /* a kit too */
    CHECK(!strcmp(after(GE_KIND_STARS, 1, 2, 1, 0, 200), "16"));
    for (int iter = 0; iter < 20000; iter++) {
        gen_t g;
        int kit = iter & 1;
        for (unsigned i = 0; i < GE_REC; i++)
            r[i] = (uint8_t)rnd();
        wr(r, 0, 2, GK_STARS);
        CHECK(gen_unpack(r, GK_STARS, kit, &g) == 1);
        ge_view(r, GE_KIND_STARS, kit, 2, 1, 0, &ENV, &V);
        CHECK(V.num + 1 == g.st.poly && V.max == 15);
        ge_view(r, GE_KIND_STARS, kit, 0, 1, 0, &ENV, &V);
        CHECK(V.num == g.st.catalog);
    }
    printf("ok poly16\n");
}

static void t_spin_clamped_text(void)
{
    uint8_t r[GE_REC];
    char want[16];
    ge_default(r, GE_KIND_STARS, 1, &ENV);
    wr(r, 7, 8, 200);                                                             /* raw index 200, over the kit ceiling 120 */
    ge_view(r, GE_KIND_STARS, 1, 0, 2, 0, &ENV, &V);
    e_spin(ENV.spin_max[1], want);
    CHECK(!strcmp(V.val, want) && !strcmp(V.val, "s120"));
    CHECK(V.num == 120 && V.max == 120);
    ge_default(r, GE_KIND_STARS, 0, &ENV);                                        /* a synth shows its own: 200 is its ceiling */
    wr(r, 7, 8, 255);
    ge_view(r, GE_KIND_STARS, 0, 0, 2, 0, &ENV, &V);
    CHECK(!strcmp(V.val, "s200"));
    printf("ok spin_clamped_text\n");
}

/* the EXTENDED kinds (addendum 9): the kind of a record, the codec's defaults, the inert Euclid helpers, the seed PRESET, the
 * kit mask helpers, the PRESET text, the Grids node. Part D replaces the GRIDS PRESET assertion when it adds the lattice walk. */
static void t_ext(void)
{
    uint8_t r[GE_REC], was[GE_REC], d[GE_REC], gs = 0;
    gen_t g;
    char title[16], val[24];
    int kind;
    unsigned i;
    for (kind = GE_KIND_TURING; kind <= GE_KIND_GRIDS; kind++) {
        ge_default(r, kind, 0, &ENV);
        CHECK(ge_kind(r) == kind && rd(r, 0, 2) == 3 && rd(r, 2, 3) == (kind == GE_KIND_TURING ? 0u : 2u));   /* (stored: Turing 0, Grids 2) */
        gen_defaults(&g, kind, 0);
        gen_pack(&g, was);
        CHECK(!memcmp(r, was, GE_REC));                                               /* ge_default is the codec's default, packed */
    }
    memset(r, 0, GE_REC);
    wr(r, 0, 2, 3);
    for (i = 4; i <= 7; i++) {
        wr(r, 2, 3, i);
        CHECK(ge_kind(r) == (i == 6 ? GE_KIND_GROOVE : i == 4 ? GE_KIND_BASS : i == 5 ? GE_KIND_CHORDS :
                             i == 7 && MOD_FUGUE && FUGUE_LIVE ? GE_KIND_FUGUE : GE_KIND_NONE));   /* 7 the fugue's, live; a
                                                                                       * spare sub-kind reads none; 6 is
                                                                                       * Groove's (song machine Task 10), 4
                                                                                       * Bass's (Task 11), 5 Chords' (Task 12) */
    }
    wr(r, 2, 3, 1);
    CHECK(ge_kind(r) == GE_KIND_NONE);                                                /* 1, Life's (cut 2026-11-04): none */
    for (kind = GE_KIND_TURING; kind <= GE_KIND_GRIDS; kind++) {                      /* Euclid's ownership flag is inert for them */
        ge_default(r, kind, 0, &ENV);
        memcpy(was, r, GE_REC);
        CHECK(ge_quirk_get(r) == 0 && ge_quirk_toggle(r, 0, &ENV) == 0 && !memcmp(r, was, GE_REC) && ge_kind(r) == kind);
    }
    for (kind = GE_KIND_TURING; kind <= GE_KIND_TURING; kind++) {                     /* the seed PRESET (Life's: cut) */
        int f = GFT_SEED;
        ge_default(r, kind, 0, &ENV);
        gen_fd_put(r, kind, f, 100);
        memcpy(was, r, GE_REC);
        CHECK(ge_preset(r, kind, 0, &gs, 1, &ENV) == GE_CH_REC && gen_fd_get(r, kind, f) == 101);
        CHECK(ge_preset(r, kind, 0, &gs, 1, &ENV) == GE_CH_REC && gen_fd_get(r, kind, f) == 102);
        CHECK(ge_preset(r, kind, 0, &gs, -1, &ENV) == GE_CH_REC && gen_fd_get(r, kind, f) == 101);
        CHECK(ge_preset(r, kind, 0, &gs, -1, &ENV) == GE_CH_REC && gen_fd_get(r, kind, f) == 100);
        CHECK(!memcmp(r, was, GE_REC));                                               /* two forward and two back: the same record */
        gen_fd_put(r, kind, f, 65535);
        ge_preset(r, kind, 0, &gs, 1, &ENV);
        CHECK(gen_fd_get(r, kind, f) == 1);                                           /* wraps past 65535, skipping 0 */
        ge_preset(r, kind, 0, &gs, -1, &ENV);
        CHECK(gen_fd_get(r, kind, f) == 65535);
        gen_fd_put(r, kind, f, 0);
        ge_preset(r, kind, 0, &gs, 1, &ENV);
        CHECK(gen_fd_get(r, kind, f) == 1);                                           /* auto (0) is left upward ... */
        gen_fd_put(r, kind, f, 0);
        ge_preset(r, kind, 0, &gs, -1, &ENV);
        CHECK(gen_fd_get(r, kind, f) == 65535);                                       /* ... and downward, and never reached */
        ge_default(r, kind, 0, &ENV);                                                 /* nothing but the seed changes */
        ge_preset(r, kind, 0, &gs, 1, &ENV);
        ge_default(d, kind, 0, &ENV);
        gen_fd_put(d, kind, f, 1);
        CHECK(!memcmp(r, d, GE_REC));
        ge_default(r, GE_KIND_STARS, 0, &ENV);                                        /* another kind's record: the lazy overwrite */
        CHECK(ge_preset(r, kind, 0, &gs, 1, &ENV) == GE_CH_REC && ge_kind(r) == kind && gen_fd_get(r, kind, f) == 1);
    }
    ge_default(r, GE_KIND_GRIDS, 0, &ENV);                                            /* GRIDS: no walk yet (Part D) */
    memcpy(was, r, GE_REC);
    CHECK(ge_preset(r, GE_KIND_GRIDS, 0, &gs, 1, &ENV) == 0 && !memcmp(r, was, GE_REC));
    for (kind = GE_KIND_TURING; kind <= GE_KIND_TURING; kind++) {                     /* the kit sound set (Life's: cut) */
        unsigned pos = 137u;
        ge_default(r, kind, 1, &ENV);
        CHECK(ge_kit_sounds_k(r, kind, &ENV) == 0x0FFu && rd(r, pos, 11) == 0);        /* a stored 0 reads as the default eight */
        CHECK(ge_kit_toggle_k(r, kind, 0, &ENV) == 1 && ge_kit_sounds_k(r, kind, &ENV) == 0x0FEu && rd(r, pos, 11) == 0x0FEu);
        memcpy(was, r, GE_REC);
        CHECK(ge_kit_toggle_k(r, kind, 10, &ENV) == 1 && ge_kit_sounds_k(r, kind, &ENV) == 0x4FEu);
        wr(was, pos, 11, 0x4FEu);
        CHECK(!memcmp(r, was, GE_REC));                                               /* only the mask's bits moved */
        wr(r, pos, 11, 1);
        CHECK(ge_kit_toggle_k(r, kind, 0, &ENV) == 0 && rd(r, pos, 11) == 1);          /* the last sound stays on */
        CHECK(ge_kit_toggle_k(r, kind, -1, &ENV) == 0 && ge_kit_toggle_k(r, kind, 11, &ENV) == 0);
        ge_default(r, GE_KIND_STARS, 1, &ENV);                                        /* another kind's record: overwritten, then toggled */
        CHECK(ge_kit_toggle_k(r, kind, 1, &ENV) == 1 && ge_kind(r) == kind && ge_kit_sounds_k(r, kind, &ENV) == 0x0FDu);
    }
    ge_default(r, GE_KIND_STARS, 1, &ENV);                                            /* Stars through the kind-aware call = the old call */
    memcpy(d, r, GE_REC);
    CHECK(ge_kit_toggle_k(r, GE_KIND_STARS, 3, &ENV) == ge_kit_toggle(d, 3, &ENV) && !memcmp(r, d, GE_REC));
    CHECK(ge_kit_sounds_k(r, GE_KIND_STARS, &ENV) == ge_kit_sounds(d, &ENV));
    ge_default(r, GE_KIND_GRIDS, 1, &ENV);                                            /* Grids and Euclid have no sound set */
    memcpy(was, r, GE_REC);
    CHECK(ge_kit_toggle_k(r, GE_KIND_GRIDS, 0, &ENV) == 0 && !memcmp(r, was, GE_REC));
    CHECK(ge_kit_toggle_k(r, GE_KIND_EUCLID, 0, &ENV) == 0 && ge_kit_toggle_k(r, GE_KIND_NONE, 0, &ENV) == 0);
    ge_default(r, GE_KIND_GRIDS, 0, &ENV);                                            /* the Grids lattice node: row-major, X fastest */
    CHECK(ge_grids_node(r) == 12);
    gen_fd_put(r, GK_GRIDS, GFG_X, 0);
    gen_fd_put(r, GK_GRIDS, GFG_Y, 0);
    CHECK(ge_grids_node(r) == 0);
    gen_fd_put(r, GK_GRIDS, GFG_X, 64);
    CHECK(ge_grids_node(r) == 1);
    gen_fd_put(r, GK_GRIDS, GFG_X, 31);
    CHECK(ge_grids_node(r) == 0);                                                     /* (v + 32) / 64: 31 rounds down ... */
    gen_fd_put(r, GK_GRIDS, GFG_X, 32);
    CHECK(ge_grids_node(r) == 1);                                                     /* ... 32 rounds up */
    gen_fd_put(r, GK_GRIDS, GFG_X, 255);
    gen_fd_put(r, GK_GRIDS, GFG_Y, 255);
    CHECK(ge_grids_node(r) == 24);
    gen_fd_put(r, GK_GRIDS, GFG_X, 192);
    gen_fd_put(r, GK_GRIDS, GFG_Y, 192);
    CHECK(ge_grids_node(r) == 18);
    memset(r, 0, GE_REC);
    CHECK(ge_grids_node(r) == 12);                                                    /* not a Grids record: the default's node */
    ge_default(r, GE_KIND_TURING, 0, &ENV);                                           /* the PRESET message */
    gen_fd_put(r, GK_TURING, GFT_SEED, 1234);
    ge_preset_text(r, GE_KIND_TURING, 0, 0, &ENV, title, val);
    CHECK(!strcmp(title, "SEED") && !strcmp(val, "1234"));
    ge_default(r, GE_KIND_GRIDS, 0, &ENV);
    ge_preset_text(r, GE_KIND_GRIDS, 0, 0, &ENV, title, val);
    CHECK(!strcmp(title, "NODE") && !strcmp(val, "13 of 25"));
    ge_default(r, GE_KIND_EUCLID, 0, &ENV);
    ge_preset_text(r, GE_KIND_EUCLID, 0, 2, &ENV, title, val);
    CHECK(!strcmp(title, "GENERATOR") && !strcmp(val, "3"));
    ge_default(r, GE_KIND_STARS, 0, &ENV);
    ge_preset_text(r, GE_KIND_STARS, 0, 0, &ENV, title, val);
    CHECK(!strcmp(title, "CATALOG") && !strcmp(val, "c0"));
    ge_preset_text(r, GE_KIND_NONE, 0, 0, &ENV, title, val);
    CHECK(title[0] == 0 && val[0] == 0);
    printf("ok ext\n");
}

/* NEBULA (Nebula round Task 6): its three pages through the field tables, the speed shown capped, PRESET none */
static const char *nvtext(const uint8_t *r, int slot, int k)
{
    ge_view(r, GE_KIND_NEBULA, 0, slot, k, 0, &ENV, &V);
    return V.name ? V.val : "(none)";
}
static void t_neb_views(void)
{
    static const char *const NAME[3][4] = {{0, "COUNT", "SPEED", "DENSITY"}, {"SPREAD", "OCTAVES", "OCTAVE", "DRONE"},
                                           {"CHORD", "DEGREE", "INVERT", "PULSE"}};
    static const char *const DEF[3][4] = {{0, "16", 0, "75%"}, {"0.50", "1", "4", "70"}, {"Degree", "root", "0", "off"}};
    static const char *const PULSE[6] = {"off", "4 beats", "2 beats", "1 beat", "1/2", "1/4"};
    uint8_t r[GE_REC], was[GE_REC], gs = 0;
    char sp[12], title[16], val[24];
    int s, k;
    CHECK(GE_KIND_NEBULA == 3 && GE_KIND_NEBULA == GK_NEBULA && GE_KIND_TURING == GK_TURING && GE_KIND_GRIDS == GK_GRIDS);
    memset(r, 0, GE_REC);                                                             /* an empty record: the defaults */
    neb_speed_text(neb_rate_cap(35, 16, 75), sp);
    for (s = 0; s < 3; s++)
        for (k = 0; k < 4; k++) {
            const char *want = s == 0 && k == 2 ? sp : DEF[s][k];
            const char *n = vname(r, GE_KIND_NEBULA, 0, s, k, 0);
            CHECK(n == 0 ? NAME[s][k] == 0 : NAME[s][k] && !strcmp(n, NAME[s][k]));
            if (want)
                CHECK(!strcmp(V.val, want));
        }
    CHECK(ge_kind(r) == GE_KIND_NONE);                                                /* a view writes nothing */
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 0, 1, &gs, 1, &ENV) == GE_CH_REC);           /* the first change writes the defaults */
    CHECK(ge_kind(r) == GE_KIND_NEBULA && rd(r, 0, 2) == 3 && rd(r, 2, 3) == 3);     /* stored sub-kind 3 */
    CHECK(!strcmp(nvtext(r, 0, 1), "17") && gen_fd_get(r, GK_NEBULA, GFNB_COUNT) == 17 && gen_fd_get(r, GK_NEBULA, GFNB_RATE) == 35);
    {                                                                                 /* = the codec's defaults, count 17 */
        gen_t g;
        gen_defaults(&g, GK_NEBULA, 0);
        g.ne.count = 17;
        gen_pack(&g, was);
        CHECK(!memcmp(r, was, GE_REC));
    }
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 0, 1, &gs, 1000, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 0, 1), "64"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 0, 1, &gs, 1, &ENV) == 0);                    /* clamped: nothing to write */
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 0, 3, &gs, 100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 0, 3), "100%"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 0, 2, &gs, 1000, &ENV) == GE_CH_REC && gen_fd_get(r, GK_NEBULA, GFNB_RATE) == 127);
    neb_speed_text(neb_rate_cap(127, 64, 100), sp);                                  /* the speed shows its effective (capped) value */
    CHECK(neb_rate_cap(127, 64, 100) < 127 && !strcmp(nvtext(r, 0, 2), sp));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 0, 2, &gs, -1, &ENV) == GE_CH_REC &&         /* turned down: from the speed shown */
          gen_fd_get(r, GK_NEBULA, GFNB_RATE) == neb_rate_cap(127, 64, 100) - 1u);
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 0, &gs, -13, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 0), "0.37"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 0, &gs, -32, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 0), "0.05"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 0, &gs, -100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 0), "0.00"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 1, &gs, 100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 1), "8"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 2, &gs, -100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 2), "-1") &&
          gen_fd_get(r, GK_NEBULA, GFNB_OCT) == 0);
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 2, &gs, 100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 2), "9"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 3, &gs, -100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 3), "off"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 1, 3, &gs, 1, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 1, 3), "1"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 1, &gs, 7, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 2, 1), "P5"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 1, &gs, 100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 2, 1), "M7"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 2, &gs, 1, &ENV) == 0 && !strcmp(nvtext(r, 2, 2), "0"));   /* Degree: one voice, inversion 0 only */
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 0, &gs, 8, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 2, 0), neb_chord_name[8]));
    CHECK(neb_chord_n[8] == 4);
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 2, &gs, 100, &ENV) == GE_CH_REC && !strcmp(nvtext(r, 2, 2), "3"));
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 0, &gs, -3, &ENV) == GE_CH_REC && neb_chord_n[5] == 3);   /* a 3-voice chord */
    CHECK(gen_fd_get(r, GK_NEBULA, GFNB_INV) == 3 && !strcmp(nvtext(r, 2, 2), "2"));  /* the stored 3 shown clamped */
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 2, &gs, -1, &ENV) == GE_CH_REC && gen_fd_get(r, GK_NEBULA, GFNB_INV) == 1);
    CHECK(ge_edit(r, GE_KIND_NEBULA, 0, 2, 2, &gs, 5, &ENV) == GE_CH_REC && gen_fd_get(r, GK_NEBULA, GFNB_INV) == 2);
    for (k = 0; k < 6; k++) {
        gen_fd_put(r, GK_NEBULA, GFNB_PULSE, (uint32_t)k);
        CHECK(!strcmp(nvtext(r, 2, 3), PULSE[k]));
    }
    memcpy(was, r, GE_REC);                                                           /* PRESET: nothing on Nebula */
    CHECK(ge_preset(r, GE_KIND_NEBULA, 0, &gs, 1, &ENV) == 0 && !memcmp(r, was, GE_REC));
    ge_preset_text(r, GE_KIND_NEBULA, 0, 0, &ENV, title, val);
    CHECK(title[0] == 0 && val[0] == 0);
    CHECK(ge_kit_sounds_k(r, GE_KIND_NEBULA, &ENV) == 0 && ge_kit_toggle_k(r, GE_KIND_NEBULA, 0, &ENV) == 0 && !memcmp(r, was, GE_REC));
    CHECK(ge_quirk_toggle(r, 0, &ENV) == 0 && !memcmp(r, was, GE_REC));             /* Euclid's flag: inert */
    ge_default(r, GE_KIND_NEBULA, 0, &ENV);                                           /* RESET: the codec's defaults */
    {
        gen_t g;
        gen_defaults(&g, GK_NEBULA, 0);
        gen_pack(&g, was);
        CHECK(!memcmp(r, was, GE_REC) && ge_kind(r) == GE_KIND_NEBULA);
    }
    ge_default(r, GE_KIND_STARS, 0, &ENV);                                            /* a Stars record read by Nebula's pages: defaults */
    memcpy(was, r, GE_REC);
    CHECK(!strcmp(nvtext(r, 1, 3), "70") && !memcmp(r, was, GE_REC));
    {                                                                                 /* fix 1 (I1): every knob at its lowest */
        static const char *const MIN[3][4] = {{0, "1", 0, "0%"}, {"0.00", "1", "-1", "off"}, {"Degree", "root", "0", "off"}};
        uint8_t m[GE_REC];
        ge_default(m, GE_KIND_NEBULA, 0, &ENV);
        for (s = 0; s < 3; s++)
            for (k = 0; k < 4; k++)
                ge_edit(m, GE_KIND_NEBULA, 0, s, k, &gs, -1000, &ENV);
        neb_speed_text(0, sp);
        CHECK(ge_kind(m) == GE_KIND_NEBULA && !strcmp(nvtext(m, 0, 2), sp));
        for (s = 0; s < 3; s++)
            for (k = 0; k < 4; k++)
                if (MIN[s][k])
                    CHECK(!strcmp(nvtext(m, s, k), MIN[s][k]));
        ge_edit(m, GE_KIND_NEBULA, 0, 2, 0, &gs, 8, &ENV);                            /* (minor 1) a 4-voice chord, inversion 3, */
        ge_edit(m, GE_KIND_NEBULA, 0, 2, 2, &gs, 3, &ENV);
        ge_edit(m, GE_KIND_NEBULA, 0, 2, 0, &gs, -8, &ENV);                           /* then Degree: inversion shown 0, stored 3 */
        CHECK(gen_fd_get(m, GK_NEBULA, GFNB_INV) == 3 && !strcmp(nvtext(m, 2, 2), "0"));
        CHECK(ge_edit(m, GE_KIND_NEBULA, 0, 2, 2, &gs, 1, &ENV) == 0 && gen_fd_get(m, GK_NEBULA, GFNB_INV) == 3);   /* up: nothing written */
    }
    printf("ok neb_views\n");
}

int main(void)
{
    t_neb_views();
    t_defaults();
    t_names();
    t_values();
    t_lazy();
    t_bits_only();
    t_total();
    t_sounds();
    t_preset();
    t_quirk_reset();
    t_stale();
    t_agree();
    t_spare_and_kind();
    t_spin_clamped_text();
    t_poly16();
    t_ext();
    if (fails)
        printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
