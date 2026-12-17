/* SPDX-License-Identifier: GPL-3.0-only */
/* A project loaded by a build's own app/project.c, dumped (tests/host/m12_compat_test.sh builds it twice: against this tree
 * and against the m12 build's, 9568aea, the build before the Nebula round). The store is the simulator's storesave format
 * (per object an int32 length, then the bytes), as projload_test.c reads it.
 *   projdump load STORE SLOT OUT    project_load(SLOT) of STORE; OUT = the result, the tracks' settings, patterns_t
 *   projdump make STORE OUT          STORE's slot 1 loaded, Euclid and Stars records set on T1, T3, T4 through this build's
 *                                    codec (gen_store), saved to slot 2 (format 21), the store written to OUT
 *   projdump cmp A B T              two dumps equal; T >= 1: but track T's player and record, which B (the m12 build's) has
 *                                    OFF and zeroed and A holds as a NEBULA record (sub-kind 3); T -1: the patterns only */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "engine.h"
#include "dsp/sample.h"

/* ---- what project.c calls outside itself (as projload_test.c) ---- */
seq_t seq;
float seq_tempo(const seq_t *s) { return s->bpm; }
void engine_set_all(int trk) { (void)trk; }
void engine_master(int p, int val) { (void)p, (void)val; }
void engine_fx(int slot, int pick, const uint8_t knob[4], int hp, int lp, int width) { (void)slot, (void)pick, (void)knob, (void)hp, (void)lp, (void)width; }
void engine_metronome(int mode) { (void)mode; }
void engine_tempo(int bpm_x10) { (void)bpm_x10; }
void engine_groove(int type) { (void)type; }
void engine_scene(int scene, int when) { (void)scene, (void)when; }
#include "project.c"

static uint8_t store[OBJ_NOBJ][PLAT_STORE_MAX], store_prev[OBJ_NOBJ][PLAT_STORE_MAX];
static int store_len[OBJ_NOBJ], store_prev_len[OBJ_NOBJ];
static int pooled(uint32_t o) { return o >= APP_STORE_POOL_OBJ0 && o < APP_STORE_POOL_OBJ0 + APP_STORE_POOL_OBJN; }
int plat_store_room(void)
{
    int n = 0;
    for (uint32_t o = 0; o < OBJ_NOBJ; o++)
        n += pooled(o) && store_len[o] > 0;
    return (int)APP_STORE_POOL_N - n;
}
static int copy_out(int n, const uint8_t *src, void *dst, uint32_t max)
{
    if (n <= 0)
        return -1;
    if ((uint32_t)n > max)
        n = (int)max;
    memcpy(dst, src, (size_t)n);
    return n;
}
int plat_store_load(uint32_t obj, void *dst, uint32_t max) { return obj < OBJ_NOBJ ? copy_out(store_len[obj], store[obj], dst, max) : -1; }
int plat_store_load_prev(uint32_t obj, void *dst, uint32_t max)
{
    return obj < OBJ_NOBJ ? copy_out(store_prev_len[obj], store_prev[obj], dst, max) : -1;
}
int loom_store_save(uint32_t obj, const void *src, uint32_t len)
{
    if (obj >= OBJ_NOBJ || len > PLAT_STORE_MAX)
        return -1;
    if (pooled(obj) && len && plat_store_room() < 1)
        return -8;
    if (store_len[obj] > 0) {
        memcpy(store_prev[obj], store[obj], (size_t)store_len[obj]);
        store_prev_len[obj] = store_len[obj];
    }
    memcpy(store[obj], src, len);
    store_len[obj] = len ? (int)len : -1;
    if (!len)
        store_prev_len[obj] = -1;
    return 0;
}

static int store_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    for (int o = 0; o < OBJ_NOBJ; o++)
        store_len[o] = store_prev_len[o] = -1, stored_known[o] = 0;
    proj.magic = 0;
    migrated = 0xFF;
    if (!f)
        return -1;
    for (uint32_t o = 0; o < OBJ_NOBJ; o++) {
        int32_t n;
        if (fread(&n, 4, 1, f) != 1) {
            if (o == OBJ_BLE)
                break;
            fclose(f);
            return -1;
        }
        if (n > (int32_t)PLAT_STORE_MAX || (n > 0 && fread(store[o], 1, (size_t)n, f) != (size_t)n)) {
            fclose(f);
            return -1;
        }
        store_len[o] = n;
    }
    fclose(f);
    return 0;
}
static int store_write(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    for (uint32_t o = 0; o < OBJ_NOBJ; o++) {
        int32_t n = store_len[o] > 0 ? store_len[o] : -1;
        fwrite(&n, 4, 1, f);
        if (n > 0)
            fwrite(store[o], 1, (size_t)n, f);
    }
    return fclose(f);
}

#ifndef PAT_RAW_LEN21                                     /* (a tree before format 22: its stream is format 21's) */
#define PAT_RAW_LEN21 PAT_RAW_LEN
#endif
/* the dump: a header (sizes, so two builds' dumps compare only when the layouts agree), then the result, the settings, the patterns */
typedef struct {
    uint32_t pat_len, ntrk, ntp;
    int32_t rc;
} dump_hdr_t;
static uint8_t dpar[2][NALLTRK][NTP];
static patterns_t dpat[2];

static int do_load(const char *path, int slot, const char *out)
{
    dump_hdr_t h = {(uint32_t)sizeof(patterns_t), NALLTRK, NTP, -9};
    FILE *f;
    if (store_file(path)) {
        printf("projdump: cannot read %s\n", path);
        return 2;
    }
    memset(&pats, 0xA5, sizeof pats);
    h.rc = project_load(slot);
    if (!(f = fopen(out, "wb")))
        return 2;
    fwrite(&h, sizeof h, 1, f);
    for (int t = 0; t < NALLTRK; t++)
        fwrite(proj.trk[t].par, 1, NTP, f);
    fwrite(&pats, 1, sizeof pats, f);
    fclose(f);
    printf("projdump: %s slot %d: load %d, format %u\n", path, slot, (int)h.rc, (unsigned)proj.format);
    return h.rc == 0 ? 0 : 1;
}

static int do_make(const char *in, const char *out)
{
    gen_t g;
    if (store_file(in) || project_load(0)) {
        printf("projdump: cannot load slot 1 of %s\n", in);
        return 2;
    }
    seq.bpm = (float)proj.tempo_x10 * 0.1f;
    proj.trk[0].par[TP_ENGINE] = EG_DRUMLINE;            /* T1 a kit under Euclid, T3 Stars, T4 Euclid (numbers 5, 6: the same
                                                          * in both builds) */
    proj.trk[0].par[TP_PLAYER] = PL_EUCLID;
    proj.trk[2].par[TP_ENGINE] = EG_KNIT;
    proj.trk[2].par[TP_PLAYER] = PL_STARS;
    proj.trk[3].par[TP_ENGINE] = EG_KNIT;
    proj.trk[3].par[TP_PLAYER] = PL_EUCLID;
    gen_defaults(&g, GK_EUCLID, 1);
    g.eu.g[0].en = 1, g.eu.g[0].pulses = 5, g.eu.g[0].steps = 13, g.eu.g[0].rot = -3, g.eu.logic = 2;
    gen_store(&pats, 0, &g);
    gen_defaults(&g, GK_STARS, 0);
    g.st.catalog = 2, g.st.spin = 100, g.st.tilt = 30, g.st.density = 80, g.st.poly = 11, g.st.oct_raw = 3, g.st.scale_raw = 4;
    gen_store(&pats, 2, &g);
    gen_defaults(&g, GK_EUCLID, 0);
    g.eu.g[1].en = 1, g.eu.g[1].pulses = 3, g.eu.g[1].steps = 8, g.eu.g[1].note = 48, g.eu.replace = 1;
    gen_store(&pats, 3, &g);
    if (project_save(1)) {
        printf("projdump: save failed\n");
        return 2;
    }
    if (store_write(out))
        return 2;
    printf("projdump: %s: slot 2 saved, format %u\n", out, (unsigned)proj.format);
    return 0;
}

static int read_dump(const char *path, int i)
{
    dump_hdr_t h;
    FILE *f = fopen(path, "rb");
    int ok;
    memset(&dpat[i], 0, sizeof dpat[i]);                  /* (an older build's dump, before the machine block: its layout is
                                                          * this one's prefix, the tail zero as this build loads it) */
    ok = f && fread(&h, sizeof h, 1, f) == 1 && h.pat_len <= sizeof(patterns_t) && h.pat_len >= PAT_RAW_LEN21 &&
         h.ntrk == NALLTRK && h.ntp == NTP && fread(dpar[i], 1, sizeof dpar[i], f) == sizeof dpar[i] &&
         fread(&dpat[i], 1, h.pat_len, f) == h.pat_len;
    if (f)
        fclose(f);
    if (!ok)
        printf("projdump: %s is no dump of this layout\n", path);
    return ok ? (int)h.rc : -99;
}

static int do_cmp(const char *a, const char *b, int trk)
{
    int bad = 0, ra = read_dump(a, 0), rb = read_dump(b, 1), t = trk - 1;
    if (ra != 0 || rb != 0) {
        printf("FAIL cmp: loads %d %d\n", ra, rb);
        return 1;
    }
    if (t >= 0) {                                         /* the m12 build: OFF and a zeroed record; this one: a NEBULA record */
        static const uint8_t z[GEN_B];
        const uint8_t *r = dpat[0].gen.rec[t];
        if (dpar[1][t][TP_PLAYER] != PL_OFF || memcmp(dpat[1].gen.rec[t], z, GEN_B)) {
            printf("FAIL cmp: the m12 build kept T%d's player %d or record\n", trk, dpar[1][t][TP_PLAYER]);
            bad = 1;
        }
        if ((r[0] & 3u) != GX_TAG || ((r[0] >> GX_SUB) & 7u) != 3u) {
            printf("FAIL cmp: this build lost T%d's Nebula record\n", trk);
            bad = 1;
        }
        memcpy(dpat[0].gen.rec[t], z, GEN_B);
        dpar[0][t][TP_PLAYER] = dpar[1][t][TP_PLAYER];
    }
    for (int u = 0; trk >= 0 && u < NALLTRK; u++)
        if (memcmp(dpar[0][u], dpar[1][u], NTP)) {
            printf("FAIL cmp: T%d's settings differ\n", u + 1);
            bad = 1;
        }
    if (memcmp(&dpat[0], &dpat[1], sizeof(patterns_t))) {
        const uint8_t *x = (const uint8_t *)&dpat[0], *y = (const uint8_t *)&dpat[1];
        uint32_t i = 0;
        while (x[i] == y[i])
            i++;
        printf("FAIL cmp: the patterns differ from byte %u (the generator block starts at %u)\n", (unsigned)i,
               (unsigned)offsetof(patterns_t, gen));
        bad = 1;
    }
    printf("%s cmp %s %s\n", bad ? "FAIL" : "ok", a, b);
    return bad;
}

int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "load"))
        return do_load(argv[2], atoi(argv[3]), argv[4]);
    if (argc == 4 && !strcmp(argv[1], "make"))
        return do_make(argv[2], argv[3]);
    if (argc == 5 && !strcmp(argv[1], "cmp"))
        return do_cmp(argv[2], argv[3], atoi(argv[4]));
    printf("projdump load STORE SLOT OUT | make STORE OUT | cmp A B T\n");
    return 2;
}
