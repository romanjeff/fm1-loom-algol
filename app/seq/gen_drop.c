/* SPDX-License-Identifier: GPL-3.0-only */
#include "gen_drop.h"

void gdu_init(gdu_t *u)
{
    unsigned i;
    uint8_t *b = (uint8_t *)u;
    for (i = 0; i < sizeof *u; i++)
        b[i] = 0;
}

int gdu_poll(gdu_t *u, const uint16_t cnt[GDU_N], uint32_t now)
{
    int t, ret = -1;
    for (t = 0; t < GDU_N; t++) {
        if (cnt[t] < u->seen[t]) {                       /* cleared by a start from the top: a new run */
            u->seen[t] = cnt[t];
            u->active = (uint8_t)(u->active & ~(1u << t));
            continue;
        }
        if (cnt[t] == u->seen[t])
            continue;
        u->seen[t] = cnt[t];                             /* a refusal, or several, since the last poll */
        u->active = (uint8_t)(u->active | (1u << t));
        u->last_ms[t] = now;
        if (ret < 0 && (!u->any || (uint32_t)(now - u->any_ms) >= GDU_QUIET_MS) &&
            (!u->msg || (uint32_t)(now - u->msg_ms) >= GDU_MSG_GAP_MS)) {
            ret = t;
            u->msg = 1;
            u->msg_ms = now;
        }
        u->any = 1;
        u->any_ms = now;
    }
    return ret;
}

unsigned gdu_tag(const gdu_t *u, int trk, uint32_t now)
{
    if (trk < 0 || trk >= GDU_N || !(u->active >> trk & 1u) || (uint32_t)(now - u->last_ms[trk]) >= GDU_TAG_MS)
        return 0;
    return u->seen[trk];
}
