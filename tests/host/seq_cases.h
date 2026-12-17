/* SPDX-License-Identifier: GPL-3.0-only */
/* The sequencer's, the song machine's and lz.c's fingerprint cases (tests/host/seq_cases.c; up U12d), apart from any
 * driver, as dsp_cases.h: the host's own main (seq_cases --h32, SEQ_CASES_MAIN) and the device's self-test
 * (app/selftest.c, XY_SELFTEST=1) run the same list. A case hands its output to the driver as 32-bit words (case_words:
 * each event's kind, sample time, track and fields), then case_end. lz.c's cases: tests/host/lz_cases.c. */
#pragma once
#include <stdint.h>
#if __has_include("seq.h")
#include "seq.h"
#else
#include "seq/seq.h"                         /* (the device's unity build: app/ on its path) */
#endif

void case_words(const char *name, const uint32_t *w, int n);
void case_end(const char *name);

typedef struct {
    patterns_t *P;                              /* the project's patterns (the FM-1: project.c's pats) */
    uint8_t (*par)[NTP];                        /* NALLTRK tracks' parameters (proj_par) */
    seq_t *S;                                   /* a sequencer (engine.c's seq: the engine not started) */
} sc_mem_t;

int sc_count(void);
int sc_run(const sc_mem_t *m, int k);           /* case k alone (the ones before it run, in order); -1 none */
const char *sc_name(int k);
void sc_run_all(const sc_mem_t *m);
/* the projects alone (into m's patterns and parameters; the sequencer initialised on them, not started): seq basic's, and
 * a song case's (MOD_SONG and SONG_LIVE builds): app/selftest.c's engine cases play them through engine_render */
void sc_setup_basic(const sc_mem_t *m);
void sc_setup_song(const sc_mem_t *m, int sty, int ent, int sig);
