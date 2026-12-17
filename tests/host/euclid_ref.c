#include "euclid_ref.h"

uint64_t eref_mask(int n)
{
    if (n <= 0) return 0;
    if (n >= 64) return ~(uint64_t)0;
    return ((uint64_t)1 << n) - 1u;
}

uint64_t eref_bjorklund(int pulses, int steps)
{
    uint64_t A, B, out;
    int la, lb, ca, cb, pos, i;

    if (steps <= 0) return 0;
    if (steps > EREF_MAX_STEPS) steps = EREF_MAX_STEPS;
    if (pulses < 0) pulses = 0;
    if (pulses > steps) pulses = steps;
    if (pulses == 0) return 0;
    if (pulses == steps) return eref_mask(steps);

    /* Strings are LSB-first: first element is bit 0, so "X followed by Y"
     * is X | (Y << len(X)). A = group "1", B = group "0". */
    A = 1; B = 0; la = 1; lb = 1; ca = pulses; cb = steps - pulses;

    while (cb > 1) {
        int m = (ca < cb) ? ca : cb;
        uint64_t nA = A | (B << la);
        int nla = la + lb;
        if (ca > cb)      { B = A; lb = la; cb = ca - cb; }  /* leftover = old groups */
        else if (cb > ca) { cb = cb - ca; }                  /* leftover = old remainder */
        else              { cb = 0; }
        A = nA; la = nla; ca = m;
    }

    out = 0; pos = 0;
    for (i = 0; i < ca; i++) { out |= A << pos; pos += la; }
    for (i = 0; i < cb; i++) { out |= B << pos; pos += lb; }
    return out;
}

uint64_t eref_rotate(uint64_t w, int steps, int32_t rot)
{
    int32_t r;
    uint64_t m;
    if (steps <= 0) return 0;
    if (steps > EREF_MAX_STEPS) steps = EREF_MAX_STEPS;
    r = rot % steps;
    if (r < 0) r += steps;
    if (r == 0) return w;
    m = eref_mask(steps);
    /* r in 1..steps-1, so both shift counts are in 1..63 */
    return ((w << r) | (w >> (steps - r))) & m;
}

uint64_t eref_rhythm(int pulses, int steps, int32_t rot)
{
    return eref_rotate(eref_bjorklund(pulses, steps), steps, rot);
}

uint64_t eref_gen_pattern(const eref_gen_t *g, int total)
{
    int s = g->steps;
    if (total > EREF_MAX_STEPS) total = EREF_MAX_STEPS;
    if (s > total) s = total;
    return eref_rhythm(g->pulses, s, g->rot) & eref_mask(total);
}

void eref_combine(const eref_gen_t g[EREF_NGEN], eref_logic_t logic,
                    int total, uint64_t out[EREF_NGEN])
{
    uint64_t p[EREF_NGEN], all = ~(uint64_t)0, any = 0, ones = 0, twos = 0;
    uint64_t m = eref_mask(total), x;
    int i, n = 0;

    for (i = 0; i < EREF_NGEN; i++) {
        out[i] = 0;
        p[i] = 0;
        if (!g[i].enabled) continue;
        p[i] = eref_gen_pattern(&g[i], total);
        n++;
        all &= p[i];
        any |= p[i];
        twos |= ones & p[i];
        ones |= p[i];
    }
    if (n == 0) return;
    all &= m;
    x = ones & ~twos;                 /* exactly one generator active */

    for (i = 0; i < EREF_NGEN; i++) {
        if (!g[i].enabled) continue;
        switch (logic) {
        case EREF_AND:  out[i] = all; break;
        case EREF_XOR:  out[i] = p[i] & x; break;
        case EREF_NOR:  out[i] = ~any & m; break;
        case EREF_NAND: out[i] = ~p[i] & m; break; /* inactive => not all active */
        case EREF_OR:
        default:          out[i] = p[i]; break;
        }
    }
}
