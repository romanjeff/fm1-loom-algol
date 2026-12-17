/* SPDX-License-Identifier: GPL-3.0-only */
/* gen_steal_test's synth: dsp/synth.c itself (this file IS its translation unit for that test), with a look at its voices,
 * which synth.h keeps opaque. Only gen_steal_test.sh builds it. */
#include "synth.c"

int gss_acid_find(const synth_t *s, int trk) { return acid_find(s, trk); }   /* the voice an acid note would take, -1 */
int gss_voice_trk(const synth_t *s, int vi) { return s->v[vi].trk; }
int gss_voice_acid(const synth_t *s, int vi) { return acid_voice(&s->v[vi]); }   /* plays acid, or will (a steal's) */
int gss_voice_live(const synth_t *s, int vi) { return v_sounding(&s->v[vi]) || s->v[vi].steal_phase == 1; }
int gss_voice_pending(const synth_t *s, int vi) { return s->v[vi].steal_phase == 1; }   /* taken: its note after the fade */
int gss_track_live(const synth_t *s, int trk)   /* the voices track trk holds (sounding, or taken for its note) */
{
    int i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += s->v[i].trk == trk && gss_voice_live(s, i);
    return n;
}
