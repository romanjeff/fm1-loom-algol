/* SPDX-License-Identifier: GPL-3.0-only */
/* The project load and save, against a store (projload_test.sh, run by projstream_test.sh): app/project.c whole, its
 * engine and sequencer calls stubbed, over a store in RAM that keeps the copy before (as the simulator's host.c) and
 * pools the projects' objects in APP_STORE_POOL_N sectors (as fm1-base storage.c: a save needs a sector that holds no
 * current copy; plat_store_room counts them). Store files are the simulator's storesave format (per object an int32
 * length, then the bytes). What it checks:
 *   - format 21 (ours: upstream's 20 plus the generator block): our builds' old 19 (71,726-byte stream, its tracks
 *     NTP - 1 wide) is refused before its settings are read, the slot left unclaimed; upstream's 18, 19 and 20 load;
 *     21 round trips; a torn save (settings 21, an older stream) loads that stream as a prefix;
 *   - the store pool: three slots of five objects (15,332 packed bytes each, generator block included) save and save
 *     again; past it MEMORY FULL, nothing written;
 *   - the flash map: nothing the store writes or erases lies in 0x93000..0x93FFF or 0xE9000..0xFBFFF (V15's factory
 *     settings, per-unit Bluetooth data and voices);
 *   - format 24 (fg D-FMT, the owner's (a)): 23 with a new number. t_f24_identity: a 23 project (one saved here, its
 *     settings' format word made 23, as RC1 and the fugue tree before D-FMT wrote it) loads with every byte of the
 *     pattern store (the machine and generator blocks in it) and every setting but its format word as the same project
 *     loaded at 24: nothing migrated, and its next touch writes its settings alone, as 24, the stream left as saved
 *     (fg D-FMT fix, review I-2: 23 is 24's layout, so a build that holds a machine back never rewrites the stream).
 *     t_newer_refused: a project of the format past this build's (PROJ_FORMAT + 1: what a format 23 reader, RC1's,
 *     meets in a 24 project) is refused before its settings are read: the defaults (no partial load), no slot claimed,
 *     nothing written, and power-on would not open it; yet the slot is taken (project_exists: the magic, whatever the
 *     format: fg D-FMT fix, review I-1), so NEW PROJECT never picks it and SAVE TO asks first. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "engine.h"
#include "dsp/sample.h"

static int fails;
#define CHECK(c) do { if (!(c) && fails++ < 40) printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)

/* ---- what project.c calls outside itself ---- */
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

/* ---- the store: current and previous copies, the projects' objects pooled ---- */
static uint8_t store[OBJ_NOBJ][PLAT_STORE_MAX], store_prev[OBJ_NOBJ][PLAT_STORE_MAX];
static int store_len[OBJ_NOBJ], store_prev_len[OBJ_NOBJ];
static int writes;                                        /* objects written or erased since reset */
static int pooled(uint32_t o) { return o >= APP_STORE_POOL_OBJ0 && o < APP_STORE_POOL_OBJ0 + APP_STORE_POOL_OBJN; }
static int pool_current(void)
{
    int n = 0;
    for (uint32_t o = 0; o < OBJ_NOBJ; o++)
        n += pooled(o) && store_len[o] > 0;
    return n;
}
int plat_store_room(void) { return (int)APP_STORE_POOL_N - pool_current(); }
int plat_store_load(uint32_t obj, void *dst, uint32_t max)
{
    int n;
    if (obj >= OBJ_NOBJ || (n = store_len[obj]) <= 0)
        return -1;
    if ((uint32_t)n > max)
        n = (int)max;
    memcpy(dst, store[obj], (size_t)n);
    return n;
}
int plat_store_load_prev(uint32_t obj, void *dst, uint32_t max)
{
    int n;
    if (obj >= OBJ_NOBJ || (n = store_prev_len[obj]) <= 0)
        return -1;
    if ((uint32_t)n > max)
        n = (int)max;
    memcpy(dst, store_prev[obj], (size_t)n);
    return n;
}
int loom_store_save(uint32_t obj, const void *src, uint32_t len)
{
    if (obj >= OBJ_NOBJ || len > PLAT_STORE_MAX)
        return -1;
    if (pooled(obj) && len && plat_store_room() < 1)
        return -8;                                        /* (storage.c: no sector without a current copy) */
    if (store_len[obj] > 0) {
        memcpy(store_prev[obj], store[obj], (size_t)store_len[obj]);
        store_prev_len[obj] = store_len[obj];
    }
    memcpy(store[obj], src, len);
    store_len[obj] = len ? (int)len : -1;                 /* (an empty object: none, its copies erased in a pool) */
    if (!len)
        store_prev_len[obj] = -1;
    writes++;
    return 0;
}

static void store_reset(void)
{
    for (int o = 0; o < OBJ_NOBJ; o++)
        store_len[o] = store_prev_len[o] = -1;
    for (int o = 0; o < OBJ_NOBJ; o++)
        stored_known[o] = 0;
    proj.magic = 0;
    migrated = 0xFF;
    writes = 0;
}
static int store_file(const char *path)                   /* host.c storeload */
{
    FILE *f = fopen(path, "rb");
    store_reset();
    if (!f) {
        printf("projload: cannot read %s\n", path);
        return -1;
    }
    for (uint32_t o = 0; o < OBJ_NOBJ; o++) {
        int32_t n;
        if (fread(&n, 4, 1, f) != 1) {
            if (o == OBJ_BLE)
                break;                                    /* (a file from before OBJ_BLE) */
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
static uint32_t word_at(uint32_t obj, uint32_t at) { return store_len[obj] >= (int)(at + 4u) ? get32(store[obj] + at) : 0u; }
static void set_word(uint32_t obj, uint32_t at, uint32_t v) { put32(store[obj] + at, v); }
static int all_zero(const void *p, uint32_t n)
{
    const uint8_t *b = p;
    while (n--)
        if (*b++)
            return 0;
    return 1;
}

/* a slot's objects, as bytes, to compare before and after */
static uint8_t snap[PROJ_NOBJ][PLAT_STORE_MAX];
static int snap_len[PROJ_NOBJ];
static void slot_snap(int slot)
{
    for (int k = 0; k < PROJ_NOBJ; k++) {
        snap_len[k] = store_len[OBJ_PROJ(slot, k)];
        if (snap_len[k] > 0)
            memcpy(snap[k], store[OBJ_PROJ(slot, k)], (size_t)snap_len[k]);
    }
}
static int stream_same(int slot)                         /* (fg D-FMT fix) the stream objects as slot_snap kept them */
{
    for (int k = 1; k < PROJ_NOBJ; k++) {
        if (store_len[OBJ_PROJ(slot, k)] != snap_len[k])
            return 0;
        if (snap_len[k] > 0 && memcmp(snap[k], store[OBJ_PROJ(slot, k)], (size_t)snap_len[k]))
            return 0;
    }
    return 1;
}
static int slot_same(int slot)
{
    for (int k = 0; k < PROJ_NOBJ; k++) {
        if (store_len[OBJ_PROJ(slot, k)] != snap_len[k])
            return 0;
        if (snap_len[k] > 0 && memcmp(snap[k], store[OBJ_PROJ(slot, k)], (size_t)snap_len[k]))
            return 0;
    }
    return 1;
}

static int read_stars(uint8_t rec[2][GEN_B])              /* tests/fixtures/gen_stars_f19.txt: two records */
{
    char line[256];
    int n = 0;
    FILE *f = fopen("tests/fixtures/gen_stars_f19.txt", "r");
    if (!f)
        return 0;
    while (n < 2 && fgets(line, sizeof line, f)) {
        unsigned v[GEN_B];
        int i, k = 0, off = 0, used;
        if (line[0] == '#')
            continue;
        for (i = 0; i < GEN_B && sscanf(line + off, "%x%n", &v[i], &used) == 1; i++, off += used)
            k++;
        if (k != GEN_B)
            break;
        for (i = 0; i < GEN_B; i++)
            rec[n][i] = (uint8_t)v[i];
        n++;
    }
    fclose(f);
    return n;
}

/* our builds' old format 19 as they saved it: the settings' tracks NTP - 1 wide (no TP_RUP), format word 19, a
 * 71,726-byte stream with the generator block (two Stars records from gen_stars_f19.txt on T3, T4). Into slot `slot` */
static int make_ours19(int slot, int tempo_x10)
{
    static uint8_t trk[NALLTRK][NTP - 1 + NAME_LEN + 4];
    uint8_t rec[2][GEN_B];
    const uint32_t ntp = NTP - 1, tl = ntp + NAME_LEN + 4u;
    set_out_t o = {SET_HDR + 4u};
    lz_sink_t sink = {set_put, &o};
    if (read_stars(rec) != 2)
        return -1;
    project_defaults();
    proj.tempo_x10 = (uint16_t)tempo_x10;
    proj.format = 19u;
    proj.trk[1].par[TP_PLAYER] = 4;                       /* our old euclid's number */
    proj.trk[2].par[TP_PLAYER] = 5;                       /* our old stars' */
    memcpy(pats.gen.rec[2], rec[0], GEN_B);
    memcpy(pats.gen.rec[3], rec[1], GEN_B);
    pats.gen.ver = GEN_VER;
    for (int t = 0; t < NALLTRK; t++) {
        memcpy(trk[t], proj.trk[t].par, ntp);
        memcpy(trk[t] + ntp, proj.trk[t].name, NAME_LEN);
        memcpy(trk[t] + ntp + NAME_LEN, proj.trk[t].rsv, 4);
    }
    for (uint32_t i = 0; i < SET_HDR; i++)
        io_buf[i] = ((const uint8_t *)&proj)[i];
    if (lz_compress(&trk[0][0], NALLTRK * tl, &sink))
        return -1;
    put32(io_buf + SET_HDR, o.fill - SET_HDR - 4u);
    slot_objects(slot);
    if (loom_store_save(OBJ_PROJ(slot, 0), io_buf, o.fill) || stream_measure() || save_stream())
        return -1;
    return 0;
}

static void expect_rejected(int slot, const char *what)
{
    int rc;
    slot_snap(slot);
    writes = 0;
    rc = project_load(slot);
    if (rc != -1 || proj_slot != NPROJ)
        printf("  (%s: load %d, proj_slot %d)\n", what, rc, proj_slot);
    CHECK(rc == -1);
    CHECK(proj_slot == NPROJ);                            /* no slot: autosave and SAVE have none to write */
    CHECK(proj.tempo_x10 == 1200 && proj.format == PROJ_FORMAT);   /* the defaults, none of its settings */
    CHECK(all_zero(&pats.gen, sizeof pats.gen));          /* none of its patterns */
    CHECK(proj.trk[1].par[TP_PLAYER] == 0 && proj.trk[2].par[TP_PLAYER] == 0);
    CHECK(project_exists(slot));                          /* the slot is not shown empty: SAVE TO asks before replacing */
    CHECK(writes == 0 && slot_same(slot));
}

/* ---- format 21 against our old 19 and upstream's 18, 19, 20 ---- */
static void t_reject_ours19(void)
{
    store_reset();
    CHECK(make_ours19(0, 1310) == 0);
    CHECK(word_at(OBJ_PROJ(0, 0), 4) == 19u && word_at(OBJ_PROJ(0, 1), 4) == PAT_RAW_LEN);
    expect_rejected(0, "ours 19");
    printf("ok reject_ours19\n");
}

static void t_ours19_slot_unclaimed(void)                 /* after t_reject_ours19's load */
{
    slot_snap(0);
    writes = 0;
    CHECK(project_touch(proj_slot) == -1);                /* the autosave's tick (ui.c: the loaded slot's settings) */
    CHECK(project_save(proj_slot) == -1);                 /* SAVE (the slot loaded) */
    CHECK(writes == 0 && slot_same(0));
    CHECK(project_last_slot() == 0);                      /* (it is not the slot used last: none is) */
    {   /* the old 19 saved last, a valid project in slot 2 before it: the power-on load takes slot 2, not the old 19 */
        CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
        for (int k = 0; k < PROJ_NOBJ; k++) {             /* up20's slot 1 moved to slot 2 */
            memcpy(store[OBJ_PROJ(1, k)], store[OBJ_PROJ(0, k)], PLAT_STORE_MAX);
            store_len[OBJ_PROJ(1, k)] = store_len[OBJ_PROJ(0, k)];
            store_len[OBJ_PROJ(0, k)] = -1;
        }
        CHECK(make_ours19(0, 1310) == 0);
        put32(store[OBJ_PROJ(0, 0)] + COUNT_AT, 0x7FFFFFFFu);
        put32(store[OBJ_PROJ(1, 0)] + COUNT_AT, 5u);
        CHECK(project_last_slot() == 1);
        CHECK(project_load(project_last_slot()) == 0 && proj_slot == 1 && proj.tempo_x10 == 990);
    }
    printf("ok ours19_slot_unclaimed\n");
}

static void t_reject_ours19_interim(void)                 /* Task 1's fixture: the renumbered interim build's 19 */
{
    CHECK(store_file("tests/fixtures/store_ours19_interim.bin") == 0);
    CHECK(word_at(OBJ_PROJ(0, 0), 4) == 19u && word_at(OBJ_PROJ(0, 1), 4) == PAT_RAW_LEN21);
    expect_rejected(0, "ours 19 interim");
    CHECK(project_touch(proj_slot) == -1 && project_save(proj_slot) == -1 && slot_same(0));
    printf("ok reject_ours19_interim\n");
}

static void t_reject_ours19_torn(void)                    /* its stream's first object unreadable: 19 alone is ambiguous */
{
    store_reset();
    CHECK(make_ours19(0, 1310) == 0);
    store_len[OBJ_PROJ(0, 1)] = -1;
    store_prev_len[OBJ_PROJ(0, 1)] = -1;
    expect_rejected(0, "ours 19, no stream header");
    printf("ok reject_ours19_torn\n");
}

/* our old 19's settings (tracks NTP - 1 wide) beside an upstream-length stream (71,572: slot_format_ok lets a 19 with
 * it through): the settings fail to unpack at NTP. Any 19 that fails is ours or broken: refused, the slot unclaimed */
static void t_reject_ours19_settings_upstream_stream(void)
{
    CHECK(store_file("tests/fixtures/store_up19.bin") == 0);
    CHECK(word_at(OBJ_PROJ(0, 0), 4) == 19u && word_at(OBJ_PROJ(0, 1), 4) == PAT_RAW_LEN18);
    CHECK(make_ours19(1, 1310) == 0);                     /* (slot 1: only its settings object is taken) */
    memcpy(store[OBJ_PROJ(0, 0)], store[OBJ_PROJ(1, 0)], PLAT_STORE_MAX);
    store_len[OBJ_PROJ(0, 0)] = store_len[OBJ_PROJ(1, 0)];
    store_prev_len[OBJ_PROJ(0, 0)] = -1;
    CHECK(word_at(OBJ_PROJ(0, 0), 4) == 19u && word_at(OBJ_PROJ(0, 1), 4) == PAT_RAW_LEN18);
    expect_rejected(0, "ours 19 settings, upstream stream");
    printf("ok reject_ours19_settings_upstream_stream\n");
}

static void t_upstream18_loads(void)                      /* upstream's random player before 19: OLD_OCT */
{
    static const uint8_t OLD[25] = {15, 11, 7, 14, 10, 6, 13, 9, 5, 12, 8, 4, 0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15};
    CHECK(store_file("tests/fixtures/store_v18.bin") == 0);
    CHECK(project_load(0) == 0 && proj_slot == 0);
    CHECK(proj.tempo_x10 == 970);
    CHECK(proj.trk[1].par[TP_PLAYER] == PL_RAND && proj.trk[2].par[TP_PLAYER] == PL_RAND);
    CHECK(proj.trk[1].par[TP_P4] == OLD[14] >> 2 && proj.trk[1].par[TP_RUP] == (OLD[14] & 3));   /* (14: 0 down, 2 up) */
    CHECK(proj.trk[2].par[TP_P4] == OLD[16] >> 2 && proj.trk[2].par[TP_RUP] == (OLD[16] & 3));   /* (16: 1, 1) */
    for (int t = 0; t < NALLTRK; t++)
        if (t != 1 && t != 2)
            CHECK(proj.trk[t].par[TP_RUP] == 0);
    CHECK(all_zero(&pats.gen, sizeof pats.gen) && migrated == 0);
    printf("ok upstream18_loads\n");
}

static void t_upstream19_loads(void)
{
    CHECK(store_file("tests/fixtures/store_up19.bin") == 0);
    CHECK(word_at(OBJ_PROJ(0, 0), 4) == 19u && word_at(OBJ_PROJ(0, 1), 4) == PAT_RAW_LEN18);
    CHECK(project_load(0) == 0 && proj_slot == 0);
    CHECK(proj.tempo_x10 == 980);
    CHECK(all_zero(&pats.gen, sizeof pats.gen));                                   /* generators off */
    CHECK(proj.trk[AUX_FX1].par[TP_FX_WIDTH] == 127 && proj.trk[AUX_FX2].par[TP_FX_WIDTH] == 127);   /* (33 saved) */
    CHECK(proj.trk[1].par[TP_PLAYER] == PL_RAND);
    CHECK(proj.trk[1].par[TP_P4] == 1 && proj.trk[1].par[TP_RUP] == 3);           /* 19 has TP_RUP: as saved, no OLD_OCT */
    for (int t = 0; t < NALLTRK; t++)
        if (t != 1)
            CHECK(proj.trk[t].par[TP_RUP] == 0);
    CHECK(migrated == 0);                                                         /* saved whole at its first touch */
    CHECK(store_file("tests/fixtures/store_v19.bin") == 0);                       /* upstream's own 19 (bd54e6e) */
    CHECK(project_load(0) == 0 && proj_slot == 0 && proj.tempo_x10 == 1010);
    CHECK(proj.trk[AUX_FX1].par[TP_FX_WIDTH] == 127 && proj.trk[AUX_FX2].par[TP_FX_WIDTH] == 127);
    printf("ok upstream19_loads\n");
}

static void t_upstream20_loads(void)
{
    CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
    CHECK(word_at(OBJ_PROJ(0, 0), 4) == 20u && word_at(OBJ_PROJ(0, 1), 4) == PAT_RAW_LEN18);
    CHECK(project_load(0) == 0 && proj_slot == 0);
    CHECK(proj.tempo_x10 == 990);
    CHECK(proj.trk[AUX_FX1].par[TP_FX_WIDTH] == 90 && proj.trk[AUX_FX2].par[TP_FX_WIDTH] == 45);   /* PING WIDTH kept */
    CHECK(proj.trk[1].par[TP_PLAYER] == PL_RAND && proj.trk[1].par[TP_P4] == 2 && proj.trk[1].par[TP_RUP] == 1);
    CHECK(proj.trk[2].par[TP_PLAYER] == PL_ARP);
    for (int t = 0; t < NALLTRK; t++)
        if (t != 1)
            CHECK(proj.trk[t].par[TP_RUP] == 0);
    CHECK(all_zero(&pats.gen, sizeof pats.gen) && migrated == 0);
    printf("ok upstream20_loads\n");
}

static void t_f21_roundtrip(void)
{
    uint8_t rec[2][GEN_B];
    CHECK(read_stars(rec) == 2);
    CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
    CHECK(project_load(0) == 0);
    seq.bpm = (float)proj.tempo_x10 * 0.1f;
    proj.trk[3].par[TP_PLAYER] = PL_STARS;
    memcpy(pats.gen.rec[3], rec[0], GEN_B);
    pats.gen.ver = GEN_VER;
    proj.trk[1].par[TP_RUP] = 2;
    CHECK(project_save(1) == 0);
    CHECK(word_at(OBJ_PROJ(1, 0), 4) == PROJ_FORMAT && word_at(OBJ_PROJ(1, 1), 4) == PAT_RAW_LEN);   /* (22 since song machine Task 3) */
    memset(&pats, 0xA5, sizeof pats);
    CHECK(project_load(1) == 0 && proj_slot == 1 && migrated == 0xFF);
    CHECK(pats.gen.ver == GEN_VER && memcmp(pats.gen.rec[3], rec[0], GEN_B) == 0);
    CHECK(all_zero(pats.gen.rec[2], GEN_B));
    CHECK(proj.trk[3].par[TP_PLAYER] == PL_STARS && proj.trk[1].par[TP_RUP] == 2 && proj.trk[1].par[TP_PLAYER] == PL_RAND);
    CHECK(proj.trk[AUX_FX1].par[TP_FX_WIDTH] == 90 && proj.tempo_x10 == 990);
    printf("ok f21_roundtrip\n");
}

/* a kit's key models on load (keys_fix, Fiber Art F9): a number past the models (30..63, 73+) is a kick at the kick's
 * knobs; the reserved pack numbers 64..72 stay as stored (they play silent where the build has no row for them).
 * PhotoSynthesis' 68..71 (ps P1) on keys 6 and 7 and a lock: kept as stored in every build (a keys_fix that kept only
 * Fiber Art's 64..67, or only the numbers this build has a row for, makes them kicks or drops the lock), played where
 * PhotoSynthesis is live (the photo-live build: --keys) */
static void t_keys_fix_pack(void)
{
    static const uint8_t M[4] = {50, DM_SEW, 72, 80};
    int t = -1;
    CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
    CHECK(project_load(0) == 0);
    for (int i = 0; i < NTRK && t < 0; i++)
        if (proj.trk[i].par[TP_ENGINE] == EG_DRUMLINE)
            t = i;
    CHECK(t >= 0);
    if (t < 0)
        return;
    seq.bpm = (float)proj.tempo_x10 * 0.1f;
    for (int k = 0; k < 4; k++) {
        proj.trk[t].par[TP_DRUM(k, DP_MODEL)] = M[k];
        proj.trk[t].par[TP_DRUM(k, DP_K1)] = 11;
    }
    int ln = lane_alloc(pats.lane, t, 0, TP_DRUM(4, DP_MODEL));   /* locks on key 5's model past the scale: a pack */
    CHECK(ln >= 0);                                               /* number, a reserved one, two holes */
    if (ln >= 0) {
        pats.lane[ln].val[0] = DM_SEW;
        pats.lane[ln].val[1] = 72;
        pats.lane[ln].val[2] = 40;
        pats.lane[ln].val[3] = 80;
        pats.lane[ln].val[4] = DM_HIHAT;
        pats.lane[ln].val[5] = DM_ADVANCE;
    }
    proj.trk[t].par[TP_DRUM(5, DP_MODEL)] = DM_FLASH;
    proj.trk[t].par[TP_DRUM(6, DP_MODEL)] = DM_REWIND;
    proj.trk[t].par[TP_DRUM(5, DP_K1)] = 11;
    CHECK(project_save(2) == 0);
    memset(&proj, 0, sizeof proj);
    CHECK(project_load(2) == 0);
    for (int k = 0; k < 4; k++) {
        int m = proj.trk[t].par[TP_DRUM(k, DP_MODEL)], kick = k == 0 || k == 3;
        CHECK(m == (kick ? DM_KICK : M[k]));
        CHECK(proj.trk[t].par[TP_DRUM(k, DP_K1)] == (kick ? DM_DEFAULT[DM_KICK][0] : 11));   /* (kept: the stored knobs) */
    }
    CHECK(dm_row(proj.trk[t].par[TP_DRUM(2, DP_MODEL)]) == -1);                     /* 72: no row in any build */
    ln = lane_find(pats.lane, t, 0, TP_DRUM(4, DP_MODEL));
    CHECK(ln >= 0);                                  /* the locks: 64..72 kept as stored (silent without a row: the
                                                      * same rule as a key's model), a hole none, a model kept */
    if (ln >= 0)
        CHECK(pats.lane[ln].val[0] == DM_SEW && pats.lane[ln].val[1] == 72 && pats.lane[ln].val[2] == LOCK_NONE &&
              pats.lane[ln].val[3] == LOCK_NONE && pats.lane[ln].val[4] == DM_HIHAT &&
              pats.lane[ln].val[5] == DM_ADVANCE);
    CHECK(proj.trk[t].par[TP_DRUM(5, DP_MODEL)] == DM_FLASH && proj.trk[t].par[TP_DRUM(6, DP_MODEL)] == DM_REWIND &&
          proj.trk[t].par[TP_DRUM(5, DP_K1)] == 11);                                  /* (68..71 kept, their knobs too) */
    CHECK(dm_row(DM_SEW) == (FIBER_LIVE && MOD_FIBER ? NDM : -1));                 /* (the build this test ran in) */
    CHECK(dm_row(DM_FLASH) == (PHOTO_LIVE && MOD_PHOTO ? NDM + 4 * MOD_FIBER + 1 : -1));
    printf("ok keys_fix_pack\n");
}

/* a torn first save after an upgrade (the settings are written first): settings 21, the stream still upstream's 71,572
 * bytes. That stream is a prefix of 21's (genpersist.xy's torn cases): it loads, the generators off, the slot kept */
static void t_f21_short_torn_loads(void)
{
    CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
    set_word(OBJ_PROJ(0, 0), 4, 21u);
    memset(&pats, 0xA5, sizeof pats);                     /* (poisoned: the load must set every byte it keeps) */
    CHECK(project_load(0) == 0 && proj_slot == 0);
    CHECK(migrated == 0);                                 /* (project.c load_stream: 21's settings beside 18..20's stream
                                                           * read as 20: migrated, so the first touch saves it whole) */
    CHECK(proj.tempo_x10 == 990 && proj.trk[AUX_FX1].par[TP_FX_WIDTH] == 90);
    CHECK(all_zero(&pats.gen, sizeof pats.gen));
    printf("ok f21_short_torn_loads\n");
}

/* upstream's 20 never had the generator block: a 20 with a 71,726-byte stream is no project this build knows */
static void t_reject_f20_long(void)
{
    CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
    CHECK(project_load(0) == 0);
    seq.bpm = (float)proj.tempo_x10 * 0.1f;
    CHECK(project_save(0) == 0);                          /* 21 now, its stream 71,726 */
    set_word(OBJ_PROJ(0, 0), 4, 20u);
    expect_rejected(0, "20 with a generator block");
    printf("ok reject_f20_long\n");
}

/* ---- the store pool: three slots of five objects, our stream ---- */
static uint32_t rs = 1;
static uint32_t rnd(void) { rs ^= rs << 13, rs ^= rs >> 17, rs ^= rs << 5; return rs; }
static void fill(uint32_t nsteps, uint32_t seed)          /* the first nsteps steps random, the block random: the worst */
{
    rs = seed;
    patterns_init(&pats);
    for (uint32_t i = 0; i < nsteps; i++) {
        uint32_t pi = i / NSTEP;
        uint8_t *x = (uint8_t *)&pats.pat[pi / NPATT][pi % NPATT].st[i % NSTEP];
        for (uint32_t b = 0; b < sizeof(step_t); b++)
            x[b] = (uint8_t)rnd();
    }
    pats.gen.ver = GEN_VER;
    for (uint32_t i = 0; i < sizeof pats.gen.rec; i++)
        ((uint8_t *)pats.gen.rec)[i] = (uint8_t)rnd();
    patterns_clamp();                                     /* (as a load leaves them: the load gives the same bytes back) */
}
static uint32_t fill_to_objects(int objs, uint32_t seed)  /* the most steps whose save writes objs objects */
{
    uint32_t lo = 0, hi = NSEQT * NPATT * NSTEP / 2;
    while (lo < hi) {
        uint32_t mid = (lo + hi + 1) / 2;
        fill(mid, seed);
        if (stream_measure() == 0 && save_objects() <= objs)
            lo = mid;
        else
            hi = mid - 1;
    }
    fill(lo, seed);
    stream_measure();
    return lo;
}
static void t_pool_three_slots(void)
{
    const uint32_t five = (PLAT_STORE_MAX - STREAM_HDR) + 3u * (PLAT_STORE_MAX - 4u);   /* a stream in four objects */
    uint32_t biggest = 0;
    store_reset();
    project_defaults();
    seq.bpm = 120.0f;
    CHECK(five == 15332u && APP_STORE_POOL_N == 20u && NPROJ * 5 + 5 <= (int)APP_STORE_POOL_N);
    for (int round = 0; round < 3; round++)
        for (int s = 0; s < NPROJ; s++) {
            fill_to_objects(5, 1000u + (uint32_t)s);      /* each slot its own project, as big as five objects allow */
            CHECK(save_objects() == 5 && packed_len <= five);
            biggest = packed_len > biggest ? packed_len : biggest;
            CHECK(project_save(s) == 0);                  /* three of them, each saved again: room for every save */
        }
    CHECK(pool_current() == NPROJ * 5);
    for (int s = 0; s < NPROJ; s++) {                     /* and each loads back whole */
        fill_to_objects(5, 1000u + (uint32_t)s);
        {
            static patterns_t want;
            memcpy(&want, &pats, sizeof want);
            memset(&pats, 0, sizeof pats);
            CHECK(project_load(s) == 0 && memcmp(&pats, &want, sizeof want) == 0);
        }
    }
    fill_to_objects(6, 2000u);                            /* past five objects with the others at five: MEMORY FULL */
    CHECK(save_objects() == 6);
    slot_snap(1);
    writes = 0;
    CHECK(project_save(1) == -7 && writes == 0 && slot_same(1));   /* nothing written */
    printf("projload: pool %u sectors, three slots of five objects (stream <= %u packed, generator block in it): "
           "largest saved %u\n", (unsigned)APP_STORE_POOL_N, (unsigned)five, (unsigned)biggest);
    printf("ok pool_three_slots\n");
}

/* ---- the flash map: the protected ranges (V15's factory settings sector, its per-unit Bluetooth data and its voices) ---- */
typedef struct { uint32_t lo, hi; const char *what; } range_t;   /* [lo, hi) */
static const range_t PROTECTED[2] = {{0x93000u, 0x94000u, "V15 factory settings"}, {0xE9000u, 0xFC000u, "V15 Bluetooth data and voices"}};
static int overlaps(range_t r, range_t p) { return r.lo < p.hi && p.lo < r.hi; }
/* ---- format 24 (fg D-FMT) ---- */
static uint8_t f24_pats[sizeof pats];
static settings_t f24_proj;
static int proj_same_but_format(const settings_t *a, const settings_t *b)   /* (and the save count, rsv[4..7]) */
{
    settings_t x = *a, y = *b;
    x.format = y.format = 0;
    memset(x.rsv + 4, 0, 4), memset(y.rsv + 4, 0, 4);
    return memcmp(&x, &y, sizeof x) == 0;
}
static void t_f24_identity(void)
{
    CHECK(PROJ_FORMAT == 24u);
    CHECK(proj_len_ok(24u, PAT_RAW_LEN) && proj_stream_ok(24u, PAT_RAW_LEN) && proj_stream_ok(23u, PAT_RAW_LEN));
    CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
    CHECK(project_load(0) == 0);
    seq.bpm = (float)proj.tempo_x10 * 0.1f;
    pats.pat[2][1].st[4].note[0] = 67;                 /* (an edit: the project is this build's, saved whole) */
    CHECK(project_save(1) == 0 && word_at(OBJ_PROJ(1, 0), 4) == 24u && word_at(OBJ_PROJ(1, 1), 4) == PAT_RAW_LEN);
    memset(&pats, 0xA5, sizeof pats);
    CHECK(project_load(1) == 0 && proj_slot == 1 && migrated == 0xFF && load_format == 24u);
    memcpy(f24_pats, &pats, sizeof pats);
    f24_proj = proj;
    set_word(OBJ_PROJ(1, 0), 4, 23u);                 /* (the same project as a 23 build saved it) */
    memset(&pats, 0x5A, sizeof pats);
    CHECK(project_load(1) == 0 && proj_slot == 1 && load_format == 23u && proj.format == PROJ_FORMAT &&
          migrated == 0xFF);                          /* (fg D-FMT fix, review I-2: 23 is 24's layout, not migrated: a
                                                       * build that holds a machine back keeps its block on the flash) */
    CHECK(memcmp(&pats, f24_pats, PAT_RAW_LEN) == 0);
    CHECK(memcmp(&pats.mach, &((const patterns_t *)(const void *)f24_pats)->mach, sizeof pats.mach) == 0 &&
          memcmp(&pats.gen, &((const patterns_t *)(const void *)f24_pats)->gen, sizeof pats.gen) == 0);
    CHECK(proj_same_but_format(&proj, &f24_proj));
    slot_snap(1);
    writes = 0;
    CHECK(project_touch(1) == 0 && word_at(OBJ_PROJ(1, 0), 4) == 24u && migrated == 0xFF);   /* (do_load_proj's touch) */
    CHECK(writes == 1 && stream_same(1));               /* the settings alone, as 24: the stream as the 23 build wrote it */
    memset(&pats, 0xA5, sizeof pats);
    CHECK(project_load(1) == 0 && load_format == 24u && memcmp(&pats, f24_pats, PAT_RAW_LEN) == 0);
    printf("ok f24_identity\n");
}
static void t_newer_refused(void)
{
    static uint8_t def[sizeof pats];
    settings_t dproj;
    CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
    CHECK(project_load(0) == 0);
    seq.bpm = (float)proj.tempo_x10 * 0.1f;
    CHECK(project_save(1) == 0);
    set_word(OBJ_PROJ(1, 0), 4, PROJ_FORMAT + 1u);    /* (a 24 project before a 23 reader) */
    project_defaults();
    memcpy(def, &pats, sizeof pats);
    dproj = proj;
    slot_snap(1);
    writes = 0;
    memset(&pats, 0xA5, sizeof pats);
    CHECK(project_load(1) == -1 && proj_slot == NPROJ && migrated == 0xFF);
    CHECK(memcmp(&pats, def, PAT_RAW_LEN) == 0 && proj_same_but_format(&proj, &dproj));
    CHECK(slot_same(1) && writes == 0);
    CHECK(slot_count(1) == 0 && project_last_slot() != 1);
    slot_known = 0;
    CHECK(project_exists(1));                           /* (fg D-FMT fix, review I-1: a newer format's project is a
                                                         * project: never NEW PROJECT's free slot, SAVE TO asks first) */
    set_word(OBJ_PROJ(1, 0), 4, 0xE7u);                 /* (any format word, past or before: the magic says a project) */
    slot_known = 0;
    CHECK(project_exists(1));
    set_word(OBJ_PROJ(1, 0), 0, 0x31595858u);           /* ("XXY1": not ours, a free slot as before) */
    slot_known = 0;
    CHECK(!project_exists(1));
    printf("ok newer_refused\n");
}

static void t_store_writes_clear_of_protected(void)
{
    static const uint32_t map[OBJ_NOBJ] = APP_STORE_MAP;
    range_t w[OBJ_NOBJ + 3];
    int n = 0;
    w[n++] = (range_t){APP_STORE_POOL_BASE, APP_STORE_POOL_BASE + APP_STORE_POOL_N * 0x1000u, "the pool"};
    w[n++] = (range_t){APP_STORE_POOL_BASE, APP_STORE_POOL_BASE + APP_STORE_POOL_OLD * 0x1000u,
                       "the A/B pairs st_pool_boot reads and erases"};
    w[n++] = (range_t){APP_RES_BASE, APP_RES_BASE + APP_RES_SECTORS * 0x1000u, "the resource region"};
    for (int o = 0; o < OBJ_NOBJ; o++)                    /* every object's pair as the map has it (pooled ones: the old */
        w[n++] = (range_t){map[o], map[o] + 0x2000u, "a store object's pair"};   /* pairs, erased at the move) */
    CHECK(APP_RES_BASE == 0xAB000u && APP_RES_SECTORS == 22u && APP_STORE_POOL_BASE == 0x97000u && APP_STORE_POOL_N == 20u);
    CHECK(APP_RES_BASE >= APP_STORE_POOL_BASE + APP_STORE_POOL_N * 0x1000u);     /* resources after the pool */
    CHECK(APP_RES_BASE + APP_RES_SECTORS * 0x1000u == APP_STORE_POOL_BASE + APP_STORE_POOL_OLD * 0x1000u);   /* in the freed pairs */
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 2; k++)
            if (overlaps(w[i], PROTECTED[k])) {
                printf("FAIL: %s 0x%05X..0x%05X writes in %s 0x%05X..0x%05X\n", w[i].what, (unsigned)w[i].lo,
                       (unsigned)w[i].hi - 1u, PROTECTED[k].what, (unsigned)PROTECTED[k].lo, (unsigned)PROTECTED[k].hi - 1u);
                fails++;
            }
    printf("ok store_writes_clear_of_protected (%d ranges)\n", n);
}
/* the sample bank (written only by an upload over USB, LOOM-8's sounds: samples.c sb_erase / sb_write). Owner
 * decision (2026-11-03, option B): V15's protected ranges are protected in every build, so the bank's windows end before
 * them (window 1 0xE5000..0xE8FFF, window 2 0x94000..0x96FFF: 136 KB, was 216 and then 140) and sb_erase / sb_write refuse any
 * sector in them (smp_flash_protected) whatever the windows say */
static void t_bank_windows_clear_of_protected(void)
{
    for (int r = 0; r < SMP_NREG; r++)
        for (int k = 0; k < 2; k++) {
            range_t w = {smp_reg_off(r), smp_reg_off(r) + smp_reg_size(r), "bank"};
            if (overlaps(w, PROTECTED[k])) {
                printf("FAIL: the bank's window %d 0x%05X..0x%05X writes in %s\n", r, (unsigned)w.lo, (unsigned)w.hi - 1u,
                       PROTECTED[k].what);
                fails++;
            }
        }
    CHECK(SMP_BANK_SIZE == 136u * 1024u);
    CHECK(smp_reg_off(1) == 0xE5000u && smp_reg_off(1) + smp_reg_size(1) == 0xE9000u);   /* up to the Bluetooth data */
    CHECK(smp_reg_off(2) == 0x94000u && smp_reg_off(2) + smp_reg_size(2) == 0x97000u);   /* after the settings, to the pool */
    CHECK(smp_flash_protected(0x93000u, 1u) && smp_flash_protected(0x93FFFu, 1u) && smp_flash_protected(0x92000u, 0x2000u));
    CHECK(!smp_flash_protected(0x92FFFu, 1u) && !smp_flash_protected(0x94000u, 0x1000u) && !smp_flash_protected(0x92000u, 0x1000u));
    CHECK(smp_flash_protected(0xE9000u, 1u) && smp_flash_protected(0xEA000u, 1u) && smp_flash_protected(0xFBFFFu, 1u) &&
          smp_flash_protected(0xE9FFFu, 2u) && smp_flash_protected(0xE8FFFu, 2u));
    CHECK(!smp_flash_protected(0xE8000u, 0x1000u) && !smp_flash_protected(0xE5000u, 0x4000u) && !smp_flash_protected(0xFC000u, 0x1000u) &&
          !smp_flash_protected(0xC1000u, 0x1B000u));
    CHECK(smp_flash_protected(0x80000u, 0x80000u));                                      /* (one range over both) */
    CHECK(smp_flash_protected(0xFFFFF000u, 0x2000u));                                    /* (an end past 4 GB: refused) */
    printf("ok bank_windows_clear_of_protected (bank %u KB)\n", (unsigned)(SMP_BANK_SIZE / 1024u));
}

/* t_no_legacy_8_9 (Turing/Grids round Task 1C, before Grids is renumbered 10 -> 9 and Life's 9 is cut): no saved project
 * can hold a player 8, 9 or 10. Every fixture (the store files given on the command line: tests/fixtures/ *.bin) loads with
 * no track's TP_PLAYER at 8..10, in every slot that loads; and a project saved with 8, 9 and 10 on a synth and a kit
 * (written raw, as no live path can: synth_test's t_player_writes_ranged) loads them as OFF (settings_valid: the range,
 * then plp_load) */
static void t_no_legacy_8_9(int nfix, char **fix)
{
    int loaded = 0;
    for (int f = 0; f < nfix; f++) {
        if (store_file(fix[f]) != 0) {
            printf("  (%s: not a store file)\n", fix[f]);
            continue;
        }
        for (int slot = 0; slot < NPROJ; slot++) {
            if (project_load(slot) != 0)
                continue;
            loaded++;
            for (int t = 0; t < NTRK; t++) {
                int v = proj.trk[t].par[TP_PLAYER];
                if (v >= 8 && v <= 10)
                    printf("  %s slot %d T%d: player %d\n", fix[f], slot + 1, t + 1, v);
                CHECK(v < 8 || v > 10);
            }
        }
    }
    CHECK(nfix == 0 || loaded > 0);
    for (int v = 8; v <= 10; v++) {
        int syn = -1, kit = -1;
        CHECK(store_file("tests/fixtures/store_up20.bin") == 0);
        CHECK(project_load(0) == 0);
        seq.bpm = (float)proj.tempo_x10 * 0.1f;
        for (int t = 0; t < NTRK; t++) {
            int e = proj.trk[t].par[TP_ENGINE];
            if (e == EG_DRUMLINE && kit < 0)
                kit = t;
            else if (e != EG_DRUMLINE && e != EG_MIDI && syn < 0)
                syn = t;
        }
        if (kit < 0) {                                    /* (a kit of its own: T8 made one) */
            kit = 7;
            proj.trk[kit].par[TP_ENGINE] = EG_DRUMLINE;
        }
        CHECK(syn >= 0 && syn != kit);
        proj.trk[syn].par[TP_PLAYER] = (uint8_t)v;
        proj.trk[kit].par[TP_PLAYER] = (uint8_t)v;
        CHECK(project_save(1) == 0);
        memset(&proj, 0, sizeof proj);
        CHECK(project_load(1) == 0);
        CHECK(proj.trk[syn].par[TP_PLAYER] == PL_OFF && proj.trk[kit].par[TP_PLAYER] == PL_OFF);
        CHECK(proj.trk[kit].par[TP_ENGINE] == EG_DRUMLINE);
    }
    printf("ok no_legacy_8_9 (%d fixtures, %d slots loaded)\n", nfix, loaded);
}

/* t_neb_proj_unchanged (Task 1C): a Nebula project saved by neb-algol (tests/fixtures/neb_proj.bin, make_neb_proj.xy) loads
 * byte-identically across the renumber: T1 (the kit) on Euclid (5), T2 on Nebula (7), T3 on Stars (6), their records the
 * bytes the build before it read (host: expect genraw), and so again after a save and a load */
static void t_neb_proj_unchanged(void)
{
    static const uint8_t R1[GEN_B] = {0x81, 0xe7, 0x00, 0x0c, 0x90, 0x3d, 0x04, 0xa0, 0x80, 0xec, 0x21, 0x00, 0x07, 0x64,
                                      0x0f, 0x01, 0x48, 0x20, 0x03};
    static const uint8_t R2[GEN_B] = {0xef, 0x1a, 0x79, 0x41, 0x15, 0xaa, 0xae, 0x05};
    static const uint8_t R3[GEN_B] = {0x8e, 0x1e, 0x1b, 0x59, 0x64, 0x80, 0x8c, 0x8a, 0x0c};
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 0) {
            CHECK(store_file("tests/fixtures/neb_proj.bin") == 0);
            CHECK(project_load(0) == 0);
        } else {
            seq.bpm = (float)proj.tempo_x10 * 0.1f;
            CHECK(project_save(1) == 0);
            memset(&proj, 0, sizeof proj);
            memset(&pats.gen, 0, sizeof pats.gen);
            CHECK(project_load(1) == 0);
        }
        CHECK(proj.tempo_x10 == 1170 && proj.trk[0].par[TP_ENGINE] == EG_DRUMLINE);
        CHECK(proj.trk[0].par[TP_PLAYER] == 5 && proj.trk[1].par[TP_PLAYER] == 7 && proj.trk[2].par[TP_PLAYER] == 6);
        CHECK(memcmp(pats.gen.rec[0], R1, GEN_B) == 0 && memcmp(pats.gen.rec[1], R2, GEN_B) == 0 &&
              memcmp(pats.gen.rec[2], R3, GEN_B) == 0);
        for (int t = 3; t < NTRK; t++)
            CHECK(proj.trk[t].par[TP_PLAYER] == 0 && all_zero(pats.gen.rec[t], GEN_B));
    }
    printf("ok neb_proj_unchanged\n");
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--keys")) {   /* (the live build, projload_test.sh: the pack numbers alone) */
        t_keys_fix_pack();
        printf("projload keys (MOD_FIBER %d FIBER_LIVE %d, MOD_PHOTO %d PHOTO_LIVE %d): %s\n", MOD_FIBER, FIBER_LIVE,
               MOD_PHOTO, PHOTO_LIVE, fails ? "FAILED" : "ok");
        return fails != 0;
    }
    t_neb_proj_unchanged();
    t_no_legacy_8_9(argc - 1, argv + 1);
    t_reject_ours19();
    t_ours19_slot_unclaimed();
    t_reject_ours19_interim();
    t_reject_ours19_torn();
    t_reject_ours19_settings_upstream_stream();
    t_upstream18_loads();
    t_upstream19_loads();
    t_upstream20_loads();
    t_f21_roundtrip();
    t_f21_short_torn_loads();
    t_keys_fix_pack();
    t_reject_f20_long();
    t_pool_three_slots();
    t_f24_identity();
    t_newer_refused();
    t_store_writes_clear_of_protected();
    t_bank_windows_clear_of_protected();
    printf("projload: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
