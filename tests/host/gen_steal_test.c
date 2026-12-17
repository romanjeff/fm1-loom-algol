/* SPDX-License-Identifier: GPL-3.0-only */
/* G3 (spec 2026-10-30, generators as an instrument): before a note-on on a track a generator runs, the sequencer makes room at
 * the track's voice cap (the sink's voices hook) by firing the track's soonest pending note-off; held notes (keys, sustained stars)
 * are never fired by it. Notes are driven straight through gen_note and the key ring; the note budget is off
 * (-DGEN_NOTE_MAX=65535) and the queue budget is cleared before each note, so only G3 decides. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"
#include "seq.c"
#include "gen_harness.h"

#if GEN_NOTE_MAX < 64
#error "build with -DGEN_NOTE_MAX=65535: this test isolates G3 from the note budget"
#endif

static int st_cap = 6;
static int st_voices(void *x, int trk) { (void)x; (void)trk; return st_cap; }
static const seq_sink_t ST_HOOK = {.note_on = tg_on, .note_off = tg_off, .drum = tg_drum, .lock = tg_lock, .bend = tg_bend,
                                   .punch = tg_punch, .midi = tg_midi, .step = tg_step, .scene = tg_scene, .metro = tg_metro,
                                   .pan = tg_pan, .drum_off = tg_doff, .ghost = tg_ghost, .voices = st_voices, .ctx = 0};
static const seq_sink_t ST_NONE = {.note_on = tg_on, .note_off = tg_off, .drum = tg_drum, .lock = tg_lock, .bend = tg_bend,
                                   .punch = tg_punch, .midi = tg_midi, .step = tg_step, .scene = tg_scene, .metro = tg_metro,
                                   .pan = tg_pan, .drum_off = tg_doff, .ghost = tg_ghost, .voices = 0, .ctx = 0};

/* track 0 a knit track running STARS, not started: notes go straight through gen_note */
static void st_setup(int pl)
{
    tg_reset();
    tg_par[0][TP_PLAYER] = (uint8_t)pl;
    tg_S.gen_six = 24u * 230u << 8;           /* a tick of 230 samples (120 BPM) */
    tg_S.gen[0].cfg.poly = 8;
}
/* star `star` fires with a gate of `gate` ticks (0 holds it) */
static void st_note(int star, int gate, const seq_sink_t *o)
{
    con_event_t e;
    e.star = (uint8_t)star;
    e.pitch = (uint8_t)(48 + star);
    e.vel = 100;
    tg_S.gen_n = 0;
    tg_S.gen_q = 0;
    tg_S.gen[0].cfg.gate_ticks = (uint8_t)gate;
    gen_note(&tg_S, 0, &e, 100, o);
}
static void st_key(int note, int on, int midi_in, const seq_sink_t *o)
{
    if (midi_in)
        seq_key_midi(&tg_S, 0, note, on, 100);
    else
        seq_key(&tg_S, 0, note, on, 100);
    keys_play(&tg_S, o);
}
static int count_from(int i0, int kind)
{
    int i, n = 0;
    for (i = i0; i < tg_nev; i++)
        n += tg_ev[i].kind == kind;
    return n;
}
static int first_from(int i0, int kind)
{
    int i;
    for (i = i0; i < tg_nev; i++)
        if (tg_ev[i].kind == kind)
            return i;
    return -1;
}
static int any_off_tag(int i0, uint32_t lo, uint32_t hi)
{
    int i;
    for (i = i0; i < tg_nev; i++)
        if (tg_ev[i].kind == E_OFF && tg_ev[i].tag >= lo && tg_ev[i].tag < hi)
            return 1;
    return 0;
}

static void t_soonest_goes(void)
{
    static const int gate[6] = {30, 20, 50, 10, 40, 60};   /* star 3 ends first, and is not the oldest */
    int i, n0, on, off;
    tg_cur = "soonest_goes";
    st_setup(PL_STARS);
    st_cap = 6;
    for (i = 0; i < 6; i++)
        st_note(i, gate[i], &ST_HOOK);
    TG_CHECK(count_from(0, E_OFF) == 0);
    n0 = tg_nev;
    st_note(6, 30, &ST_HOOK);
    on = first_from(n0, E_ON);
    off = first_from(n0, E_OFF);
    TG_CHECK(on >= 0 && tg_ev[on].tag == (TAG_GEN | 6u));
    TG_CHECK(count_from(n0, E_OFF) == 1 && off >= 0 && off < on);
    TG_CHECK(tg_ev[off].tag == (TAG_GEN | 3u));
    printf("ok %s\n", tg_cur);
}

static void t_key_survives(void)
{
    int i, n0;
    tg_cur = "key_survives";
    st_setup(PL_STARS);
    st_cap = 6;
    st_key(60, 1, 0, &ST_HOOK);
    for (i = 0; i < 5; i++)
        st_note(i, 20 + 10 * i, &ST_HOOK);
    TG_CHECK(count_from(0, E_OFF) == 0);
    n0 = tg_nev;
    st_note(5, 30, &ST_HOOK);                  /* six open (one key): a generator note goes, never the key */
    TG_CHECK(count_from(n0, E_OFF) == 1 && tg_ev[first_from(n0, E_OFF)].tag == (TAG_GEN | 0u));
    for (i = 6; i < 8; i++)
        st_note(i, 30, &ST_HOOK);
    TG_CHECK(!any_off_tag(0, TAG_KEY, TAG_KEY + 128u));
    TG_CHECK(count_from(n0, E_OFF) == 3);
    printf("ok %s\n", tg_cur);
}

static void t_all_held_none_fired(void)
{
    int i, n0;
    tg_cur = "all_held_none_fired";
    st_setup(PL_STARS);
    st_cap = 6;
    for (i = 0; i < 6; i++)
        st_key(60 + i, 1, 0, &ST_HOOK);
    n0 = tg_nev;
    st_note(0, 30, &ST_HOOK);
    TG_CHECK(count_from(n0, E_OFF) == 0 && count_from(n0, E_ON) == 1);   /* the synth's cap takes its oldest voice */
    printf("ok %s\n", tg_cur);
}

static void t_key_makes_room(void)
{
    int i, n0, on, off;
    tg_cur = "key_makes_room";
    st_setup(PL_STARS);
    st_cap = 6;
    for (i = 0; i < 6; i++)
        st_note(i, 60 - 5 * i, &ST_HOOK);      /* star 5 ends first */
    n0 = tg_nev;
    st_key(64, 1, 0, &ST_HOOK);
    on = first_from(n0, E_ON);
    off = first_from(n0, E_OFF);
    TG_CHECK(on >= 0 && tg_ev[on].tag == (TAG_KEY | 64u));
    TG_CHECK(count_from(n0, E_OFF) == 1 && off >= 0 && off < on && tg_ev[off].tag == (TAG_GEN | 5u));
    n0 = tg_nev;
    st_key(65, 1, 1, &ST_HOOK);                /* a MIDI-in note the same */
    on = first_from(n0, E_ON);
    off = first_from(n0, E_OFF);
    TG_CHECK(on >= 0 && tg_ev[on].tag == (TAG_KEY | 65u));
    TG_CHECK(count_from(n0, E_OFF) == 1 && off >= 0 && off < on && tg_ev[off].tag == (TAG_GEN | 4u));
    printf("ok %s\n", tg_cur);
}

/* the same run through two sinks: event for event equal */
static tg_ev_t st_a[512];
static int st_na;
static void st_keep(void)
{
    memcpy(st_a, tg_ev, sizeof st_a[0] * (size_t)tg_nev);
    st_na = tg_nev;
}
static int st_same(void)
{
    int i;
    if (st_na != tg_nev)
        return 0;
    for (i = 0; i < tg_nev; i++)
        if (st_a[i].kind != tg_ev[i].kind || st_a[i].trk != tg_ev[i].trk || st_a[i].tag != tg_ev[i].tag ||
            st_a[i].a != tg_ev[i].a || st_a[i].b != tg_ev[i].b || st_a[i].t != tg_ev[i].t)
            return 0;
    return 1;
}
static void mono_run(const seq_sink_t *o)
{
    int i;
    st_setup(PL_STARS);
    st_key(60, 1, 0, o);
    for (i = 0; i < 8; i++)
        st_note(i, 10 + 7 * (i % 3), o);
    st_note(1, 0, o);
    st_key(61, 1, 1, o);
    st_key(60, 0, 0, o);
}
static void t_mono_untouched(void)
{
    tg_cur = "mono_untouched";
    st_cap = 1;
    mono_run(&ST_NONE);
    TG_CHECK(tg_nev < 512 && tg_nev > 8);
    st_keep();
    mono_run(&ST_HOOK);
    TG_CHECK(st_same());
    printf("ok %s\n", tg_cur);
}

/* the transport through sink o: steps on track 0, keys pressed while it plays */
static void st_run(const seq_sink_t *o, uint32_t n)
{
    while (n) {
        uint32_t b = n < 256u ? n : 256u, k;
        seq_advance(&tg_S, 0, o);
        while (b) {
            k = seq_until_event(&tg_S, b);
            tg_now += k;
            seq_advance(&tg_S, k, o);
            b -= k;
            n -= k;
        }
    }
}
static void plain_run(const seq_sink_t *o, int pl)
{
    int i;
    tg_reset();
    tg_par[0][TP_PLAYER] = (uint8_t)pl;
    if (pl == PL_STARS) {
        gen_t g;
        gen_defaults(&g, GK_STARS, 0);
        TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
    }
    for (i = 0; i < 16; i++) {
        tg_P.pat[0][0].st[i].note[0] = (uint8_t)(48 + i);
        tg_P.pat[0][0].st[i].vel = 100;
    }
    seq_start(&tg_S, 1);
    st_run(o, 2u * TG_L16);
    seq_key(&tg_S, 0, 72, 1, 100);
    st_run(o, 2u * TG_L16);
    seq_key_midi(&tg_S, 0, 74, 1, 100);
    st_run(o, 2u * TG_L16);
    seq_key(&tg_S, 0, 72, 0, 100);
    seq_key_midi(&tg_S, 0, 74, 0, 100);
    st_run(o, 2u * TG_L16);
    seq_stop(&tg_S);
    seq_advance(&tg_S, 0, o);
}
static void t_plain_track_untouched(void)
{
    int i, steps = 0;
    tg_cur = "plain_track_untouched";
    st_cap = 6;
    plain_run(&ST_NONE, PL_OFF);
    for (i = 0; i < tg_nev; i++)
        steps += tg_ev[i].kind == E_ON && (tg_ev[i].tag & TAG_STEP);
    TG_CHECK(steps >= 6 && tg_nev < 512);
    st_keep();
    plain_run(&ST_HOOK, PL_OFF);
    TG_CHECK(st_same());
    printf("ok %s\n", tg_cur);
}

static void t_steps_silent_keys_play(void)
{
    int i, steps = 0, key = 0, midi_in = 0;
    tg_cur = "steps_silent_keys_play";
    st_cap = 6;
    plain_run(&ST_HOOK, PL_STARS);
    TG_CHECK(tg_S.gen[0].ready && tg_S.gen[0].pl == PL_STARS);
    for (i = 0; i < tg_nev; i++) {
        if (tg_ev[i].kind != E_ON)
            continue;
        steps += (tg_ev[i].tag & TAG_STEP) != 0;
        key += tg_ev[i].tag == (TAG_KEY | 72u);
        midi_in += tg_ev[i].tag == (TAG_KEY | 74u);
    }
    TG_CHECK(steps == 0 && key == 1 && midi_in == 1);
    printf("ok %s\n", tg_cur);
}

/* held stars (gate 100: off_at NEVER) beside timed ones at the cap: a timed one's off goes, never a held one's */
static void t_held_stars_kept(void)
{
    int i, n0, off;
    tg_cur = "held_stars_kept";
    st_setup(PL_STARS);
    st_cap = 6;
    for (i = 0; i < 3; i++)
        st_note(i, 0, &ST_HOOK);
    st_note(3, 30, &ST_HOOK);
    st_note(4, 20, &ST_HOOK);
    st_note(5, 40, &ST_HOOK);
    TG_CHECK(count_from(0, E_OFF) == 0 && tg_S.gen[0].sus_on == 7u);
    n0 = tg_nev;
    st_note(6, 30, &ST_HOOK);
    off = first_from(n0, E_OFF);
    TG_CHECK(count_from(n0, E_OFF) == 1 && off >= 0 && tg_ev[off].tag == (TAG_GEN | 4u));
    printf("ok %s\n", tg_cur);
}
/* every star held at the cap: the sequencer fires no off (the synth's cap takes its oldest voice) */
static void t_held_stars_none_fired(void)
{
    int i, n0;
    tg_cur = "held_stars_none_fired";
    st_setup(PL_STARS);
    st_cap = 6;
    for (i = 0; i < 6; i++)
        st_note(i, 0, &ST_HOOK);
    TG_CHECK(count_from(0, E_OFF) == 0 && tg_S.gen[0].sus_on == 0x3Fu);
    n0 = tg_nev;
    st_note(6, 30, &ST_HOOK);                  /* (timed: Stars' own sustain cap stays out of it) */
    TG_CHECK(count_from(n0, E_OFF) == 0 && count_from(n0, E_ON) == 1);
    printf("ok %s\n", tg_cur);
}

/* 16 stars: star 12 at gate 100 holds (sus_on bit 12) and its refire clears the bit; the sustain cap's kill of star 12 clears
 * bit 12 (the star tag is masked & 15, not & 7). G3 is off (no voices hook): only Stars' own bookkeeping acts */
static unsigned st_sus(void) { return tg_S.gen[0].sus_on; }
static void t_sus16(void)
{
    int i, n0, off;
    tg_cur = "sus16";
    st_setup(PL_STARS);
    st_note(12, 0, &ST_NONE);
    TG_CHECK(st_sus() == 1u << 12);
    n0 = tg_nev;
    st_note(12, 30, &ST_NONE);                 /* the refire, timed: the held note ends, the bit goes */
    off = first_from(n0, E_OFF);
    TG_CHECK(off >= 0 && tg_ev[off].tag == (TAG_GEN | 12u) && st_sus() == 0);
    st_setup(PL_STARS);                        /* the cap min(poly 8, NVOICE_TRK 6) ends the oldest held star: 12 */
    st_note(12, 0, &ST_NONE);
    tg_S.gen[0].st.age[12] = 200;
    for (i = 0; i < 5; i++)
        st_note(i, 0, &ST_NONE);
    TG_CHECK(st_sus() == (1u << 12 | 0x1Fu) && count_from(0, E_OFF) == 0);
    n0 = tg_nev;
    st_note(5, 0, &ST_NONE);
    off = first_from(n0, E_OFF);
    TG_CHECK(count_from(n0, E_OFF) == 1 && off >= 0 && tg_ev[off].tag == (TAG_GEN | 12u));
    TG_CHECK(st_sus() == 0x3Fu);
    printf("ok %s\n", tg_cur);
}

/* the look-ahead (engine.c engine_render): the ahead pass queues its calls (REC), the block's keys come through
 * seq_keys_live on the live sink before the queue plays. A note whose on is still queued must not lose its off to a key. */
static uint32_t la_act[32];
static int la_nact, la_orphan;
static uint32_t la_live_off[8];
static int la_nlive_off;
static void la_on(uint32_t tag) { if (la_nact < 32) la_act[la_nact++] = tag; }
static void la_off(uint32_t tag)
{
    int i;
    for (i = 0; i < la_nact; i++)
        if (la_act[i] == tag) { la_act[i] = la_act[--la_nact]; return; }
    la_orphan++;                               /* an off before its on (or twice) */
}
static void LV_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; la_on(tag); }
static void LV_off(void *x, int t, uint32_t tag)
{
    (void)x; (void)t;
    if (la_nlive_off < 8)
        la_live_off[la_nlive_off++] = tag;
    la_off(tag);
}
static struct { int on; uint32_t tag; } la_q[32];
static int la_qn;
static void RQ_on(void *x, int t, int n, int v, int g, uint32_t tag)
{
    (void)x; (void)t; (void)n; (void)v; (void)g;
    if (la_qn < 32) { la_q[la_qn].on = 1; la_q[la_qn++].tag = tag; }
}
static void RQ_off(void *x, int t, uint32_t tag)
{
    (void)x; (void)t;
    if (la_qn < 32) { la_q[la_qn].on = 0; la_q[la_qn++].tag = tag; }
}
static const seq_sink_t LA_LIVE = {.note_on = LV_on, .note_off = LV_off, .voices = st_voices, .ctx = 0};
static const seq_sink_t LA_REC = {.note_on = RQ_on, .note_off = RQ_off, .voices = st_voices, .ctx = 0};
static void t_la_key_queued(void)
{
    int i;
    tg_cur = "la_key_queued";
    st_setup(PL_STARS);
    st_cap = 6;
    la_nact = la_orphan = la_nlive_off = la_qn = 0;
    seq_advance(&tg_S, 0, &LA_LIVE);           /* an earlier block: five notes sounding, long gates */
    for (i = 0; i < 5; i++)
        st_note(i, 60 + 5 * i, &LA_LIVE);
    seq_advance(&tg_S, 0, &LA_REC);            /* the ahead pass: a short note, its on queued */
    st_note(5, 10, &LA_REC);
    TG_CHECK(la_qn == 1 && la_q[0].on && la_q[0].tag == (TAG_GEN | 5u));
    seq_key(&tg_S, 0, 64, 1, 100);             /* the next block: the key first, live */
    seq_keys_live(&tg_S, 256u << 8, &LA_LIVE);
    TG_CHECK(la_nlive_off == 1 && la_live_off[0] == (TAG_GEN | 0u));   /* a sounding note made the room, not the queued one */
    for (i = 0; i < la_qn; i++)                /* the queue plays */
        if (la_q[i].on)
            la_on(la_q[i].tag);
        else
            la_off(la_q[i].tag);
    TG_CHECK(la_orphan == 0);
    seq_key(&tg_S, 0, 64, 0, 100);
    seq_keys_live(&tg_S, 256u << 8, &LA_LIVE);
    cancel_offs(&tg_S, 0, &LA_LIVE);           /* every pending off now: each on has had its off */
    TG_CHECK(la_nact == 0 && la_orphan == 0);
    printf("ok %s\n", tg_cur);
}

/* ---------------------------------------------------------------- acid ---
 * upstream's acid (EG_ACID, X0X's 303): one voice a track, at most NACID (2) in all, through the real synth. The sink plays
 * the synth as engine.c does (s_voices: the track's cap is synth_voice_cap) and renders it between blocks. */
int gss_acid_find(const synth_t *s, int trk);
int gss_voice_trk(const synth_t *s, int vi);
int gss_voice_acid(const synth_t *s, int vi);
int gss_voice_live(const synth_t *s, int vi);
int gss_voice_pending(const synth_t *s, int vi);
int gss_track_live(const synth_t *s, int trk);
static _Alignas(16) uint8_t sy_mem[SYNTH_BYTES];
static synth_t *const SY = (synth_t *)sy_mem;
static int sy_open[NTRK];                      /* the notes the sequencer holds open on a track: on, its off not yet */
static int sy_open_max, sy_live_max;          /* track 0's most, at any note-on: notes open, synth voices held */
static int sy_non;
static int sy_trk[8], sy_pred[8], sy_took[8]; /* each note-on: its track, acid_find's voice just before it, the voice it took */
static void SY_on(void *x, int trk, int note, int vel, int glide, uint32_t tag)
{
    int i, took = -1;
    tg_on(x, trk, note, vel, glide, tag);
    if (sy_non < 8)
        sy_pred[sy_non] = gss_acid_find(SY, trk);
    synth_note_on(SY, trk, note, vel, glide, tag);
    for (i = 0; i < NVOICE; i++)               /* the voice it took: a stolen one (fading for it) first, else its sounding one */
        if (gss_voice_trk(SY, i) == trk && gss_voice_live(SY, i) && (took < 0 || gss_voice_pending(SY, i)))
            took = i;
    if (sy_non < 8) {
        sy_trk[sy_non] = trk;
        sy_took[sy_non] = took;
    }
    sy_non++;
    if (trk >= 0 && trk < NTRK)
        sy_open[trk]++;
    if (sy_open[0] > sy_open_max)
        sy_open_max = sy_open[0];
    if (gss_track_live(SY, 0) > sy_live_max)
        sy_live_max = gss_track_live(SY, 0);
}
static void SY_off(void *x, int trk, uint32_t tag)
{
    tg_off(x, trk, tag);
    synth_note_off(SY, trk, tag);
    if (trk >= 0 && trk < NTRK && sy_open[trk] > 0)
        sy_open[trk]--;
}
static int SY_voices(void *x, int trk) { (void)x; return synth_voice_cap(SY, trk); }
static const seq_sink_t SY_SINK = {.note_on = SY_on, .note_off = SY_off, .drum = tg_drum, .lock = tg_lock, .bend = tg_bend,
                                   .punch = tg_punch, .midi = tg_midi, .step = tg_step, .scene = tg_scene, .metro = tg_metro,
                                   .pan = tg_pan, .drum_off = tg_doff, .ghost = tg_ghost, .voices = SY_voices, .ctx = 0};
static const seq_sink_t SY_NOHOOK = {.note_on = SY_on, .note_off = SY_off, .drum = tg_drum, .lock = tg_lock, .bend = tg_bend,
                                     .punch = tg_punch, .midi = tg_midi, .step = tg_step, .scene = tg_scene, .metro = tg_metro,
                                     .pan = tg_pan, .drum_off = tg_doff, .ghost = tg_ghost, .voices = 0, .ctx = 0};
static const seq_sink_t *sy_hook = &SY_SINK;   /* the sink sy_run plays through */
#define TG_TRACE_ACID() printf("    stars on acid: %d notes, at most %d open on the 303, %d voice(s)\n", sy_non, sy_open_max, \
                               sy_live_max)
static void sy_setup(int nacid)                /* tracks 0 .. nacid-1 fresh acid tracks (their stored mode: poly, the default) */
{
    int t;
    tg_reset();
    for (t = 0; t < nacid; t++)
        sound_default(tg_par[t], EG_ACID);
    synth_init(SY, tg_par);
    sy_hook = &SY_SINK;
    memset(sy_open, 0, sizeof sy_open);
    sy_open_max = sy_live_max = sy_non = 0;
}
static void sy_run(uint32_t n)                 /* the transport and the synth, in blocks of 256 frames */
{
    static float l[256], r[256], s1[256], s2[256];
    while (n) {
        uint32_t b = n < 256u ? n : 256u, left = b, k;
        seq_advance(&tg_S, 0, sy_hook);
        while (left) {
            k = seq_until_event(&tg_S, left);
            tg_now += k;
            seq_advance(&tg_S, k, sy_hook);
            left -= k;
        }
        memset(l, 0, sizeof l);
        memset(r, 0, sizeof r);
        memset(s1, 0, sizeof s1);
        memset(s2, 0, sizeof s2);
        synth_prepare(SY, b);
        synth_render(SY, 0, NVOICE, l, r, s1, s2, b);
        n -= b;
    }
}

/* Stars on an acid track, two bars, busy (eight stars a tick, gate 99 %: timed and long), two keys held under it: the
 * notes open on the track pass NVOICE_TRK.
 * acid's cap is 1 whatever the stored mode (a fresh acid track's is 0, poly) and the player, so G3 leaves the track to the
 * synth's mono stack, as any legato track (t_mono_untouched): the events are the same as with no voices hook, and the one 303
 * is never more than one sounding voice. (Before the cap: the stored poly gave NVOICE_TRK, and G3 ended the overlapping notes
 * early as if each had a voice of its own.) */
static tg_ev_t sy_a[4096];
static int sy_na;
static void sy_stars_run(const seq_sink_t *o)
{
    gen_t g;
    sy_setup(1);
    tg_par[0][TP_PLAYER] = PL_STARS;
    gen_defaults(&g, GK_STARS, 0);
    g.st.poly = 8;
    g.st.gate = 99;
    TG_CHECK(gen_store(&tg_P, 0, &g) == 0);
    sy_hook = o;
    seq_start(&tg_S, 1);
    seq_key(&tg_S, 0, 36, 1, 100);             /* two keys held under it all (G3 counts them as open notes) */
    seq_key_midi(&tg_S, 0, 43, 1, 100);
    sy_run(32u * TG_L16);                      /* two bars */
    seq_key(&tg_S, 0, 36, 0, 100);
    seq_key_midi(&tg_S, 0, 43, 0, 100);
    sy_run(256u);
    seq_stop(&tg_S);
    seq_advance(&tg_S, 0, o);
}
static void t_acid_gen_cap_one(void)
{
    int pl, vm, i, same;
    tg_cur = "acid_gen_cap_one";
    sy_setup(1);
    for (pl = 0; pl < NPL; pl++)               /* under any player, any stored mode */
        for (vm = VM_POLY; vm <= VM_LEGATO; vm++) {
            tg_par[0][TP_PLAYER] = (uint8_t)pl;
            tg_par[0][TP_VMODE] = (uint8_t)vm;
            TG_CHECK(synth_voice_cap(SY, 0) == 1);
        }
    sy_stars_run(&SY_NOHOOK);                  /* no voices hook (G3 off): the reference */
    TG_TRACE_ACID();
    TG_CHECK(sy_non >= 16 && sy_open_max > NVOICE_TRK);   /* (busy enough that a poly cap would have acted) */
    TG_CHECK(sy_live_max == 1 && tg_nev <= 4096);
    memcpy(sy_a, tg_ev, sizeof sy_a[0] * (size_t)tg_nev);
    sy_na = tg_nev;
    sy_stars_run(&SY_SINK);                    /* the engine's sink: the cap from synth_voice_cap */
    TG_TRACE_ACID();
    TG_CHECK(sy_live_max == 1);
    same = sy_na == tg_nev;
    for (i = 0; same && i < tg_nev; i++)
        same = sy_a[i].kind == tg_ev[i].kind && sy_a[i].trk == tg_ev[i].trk && sy_a[i].tag == tg_ev[i].tag &&
               sy_a[i].a == tg_ev[i].a && sy_a[i].b == tg_ev[i].b && sy_a[i].t == tg_ev[i].t;
    TG_CHECK(same);
    printf("ok %s\n", tg_cur);
}

/* three acid tracks (player off) each start a note on the first step, the same tick: NACID 303s, so the third steals. Tracks 0
 * and 1 take free voices; track 2's note takes the voice acid_find names, which is track 0's: no acid voice is releasing and none
 * is track 2's own, so the oldest goes (the owner-accepted steal, scope section 5). Afterwards tracks 1 and 2 sound. */
static void t_acid_third_steals(void)
{
    int t, i, n;
    tg_cur = "acid_third_steals";
    sy_setup(3);
    for (t = 0; t < 3; t++) {
        tg_P.pat[t][0].st[0].note[0] = (uint8_t)(36 + 7 * t);
        tg_P.pat[t][0].st[0].vel = 100;
    }
    seq_start(&tg_S, 1);
    sy_run(TG_L16 / 2u);                       /* half a step: past the steal's 15 ms fade */
    TG_CHECK(sy_non == 3);
    TG_CHECK(sy_trk[0] == 0 && sy_trk[1] == 1 && sy_trk[2] == 2);
    for (i = n = 0; i < tg_nev; i++)           /* one tick */
        if (tg_ev[i].kind == E_ON)
            n += tg_ev[i].t == tg_ev[first_from(0, E_ON)].t;
    TG_CHECK(n == 3);
    for (i = 0; i < 3; i++)                    /* each note had a voice as it started */
        TG_CHECK(sy_took[i] >= 0);
    TG_CHECK(sy_pred[0] < 0 && sy_pred[1] < 0);   /* (free 303s) */
    TG_CHECK(sy_pred[2] >= 0 && sy_took[2] == sy_pred[2] && sy_pred[2] == sy_took[0]);
    for (i = n = 0; i < NVOICE; i++)
        n += gss_voice_acid(SY, i);
    TG_CHECK(n == 2);
    TG_CHECK(gss_track_live(SY, 0) == 0 && gss_track_live(SY, 1) == 1 && gss_track_live(SY, 2) == 1);
    seq_stop(&tg_S);
    seq_advance(&tg_S, 0, &SY_SINK);
    printf("ok %s\n", tg_cur);
}

int main(void)
{
    t_soonest_goes();
    t_key_survives();
    t_all_held_none_fired();
    t_key_makes_room();
    t_mono_untouched();
    t_plain_track_untouched();
    t_steps_silent_keys_play();
    t_held_stars_kept();
    t_held_stars_none_fired();
    t_la_key_queued();
    t_sus16();
    t_acid_gen_cap_one();
    t_acid_third_steals();
    printf("gen_steal: all ok\n");
    return 0;
}
