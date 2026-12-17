/* Fixed-point Constellation engine. See constellation.h. int32/uint32 only. */
#include "constellation.h"
#include "con_tables.h"

#ifdef CON_COUNT
uint32_t con_cnt[5];
#define CNT(m, a, l, s, b) do { con_cnt[0] += (m); con_cnt[1] += (a); con_cnt[2] += (l); con_cnt[3] += (s); con_cnt[4] += (b); } while (0)
#else
#define CNT(m, a, l, s, b) do { } while (0)
#endif

#ifdef CON_DEBUG
int32_t con_dbg_y[CON_MAX_STARS];
int32_t con_dbg_x[CON_MAX_STARS], con_dbg_z[CON_MAX_STARS];
int con_dbg_refract_blocked;
#endif

#define Q15_ONE 32768
#define NEVER 255u
#define AGE_MAX 254u

/* ---- sine ------------------------------------------------------------------
 * ph: 2^32 = one turn. Quadrant = top two bits; the position inside the quadrant
 * (30 bits) is reflected for odd quadrants so a single quarter-wave table serves
 * all four. 8 index bits (256 segments) + 16 interpolation bits at shift 0.
 * Result is signed Q15 in [-32768, 32768]. All arithmetic fits int32:
 * |tab[i+1]-tab[i]| <= 202, frac < 65536 -> product < 1.4e7. */
#ifdef CON_SIN_NOINLINE
__attribute__((noinline))
#endif
static int32_t sin_q15(uint32_t ph)
{
    uint32_t quad = ph >> 30;
    uint32_t pos = ph & 0x3FFFFFFFu;
    uint32_t i, frac;
    int32_t t0, t1, v;

    if (quad & 1u)
        pos = 0x40000000u - pos;                       /* 1..2^30 */
    i = pos >> (22 + CON_SIN_SHIFT);                   /* segment, 0..256>>k */
    frac = (pos >> (6 + CON_SIN_SHIFT)) & 0xFFFFu;     /* position inside segment, 16 bit */
    t0 = (int32_t)con_sin_q15[i << CON_SIN_SHIFT];
    t1 = (int32_t)con_sin_q15[(i + 1u) << CON_SIN_SHIFT];
    v = t0 + (((t1 - t0) * (int32_t)frac + 32768) >> 16);
    CNT(1, 11, 2, 0, 2);
    return (quad & 2u) ? -v : v;
}

uint32_t con_sin_q15_dbg(uint32_t phase) { return (uint32_t)sin_q15(phase); }

/* ---- rotation R = Rz * Ry * Rx, Q15 ------------------------------------------
 * Rows (cX = cos, sX = sin of the X/Y/Z angle):
 *  row0 = [ cz*cy,  cz*sy*sx - sz*cx,  cz*sy*cx + sz*sx ]
 *  row1 = [ sz*cy,  sz*sy*sx + cz*cx,  sz*sy*cx - cz*sx ]
 *  row2 = [ -sy,    cy*sx,             cy*cx            ]
 * Only row1 (y) is needed every tick; rows 0 and 2 are composed lazily when a
 * star fires. Intermediate products sy*sx and sy*cx are rounded to Q15. */
typedef struct {
    int32_t sx, cx, sy, cy, sz, cz, p1, p2;
    int32_t m1[3];
} rot_t;

static int32_t r15(int32_t a, int32_t b) { return (a * b + 16384) >> 15; }

static void rot_row1(rot_t *r, uint32_t ax, uint32_t ay, uint32_t az)
{
    int32_t sx = sin_q15(ax), cx = sin_q15(ax + 0x40000000u);
    int32_t sy = sin_q15(ay), cy = sin_q15(ay + 0x40000000u);
    int32_t sz = sin_q15(az), cz = sin_q15(az + 0x40000000u);
    r->sx = sx; r->cx = cx; r->sy = sy; r->cy = cy; r->sz = sz; r->cz = cz;
    r->p1 = r15(sy, sx);
    r->p2 = r15(sy, cx);
    r->m1[0] = r15(sz, cy);
    r->m1[1] = (sz * r->p1 + cz * cx + 16384) >> 15;
    r->m1[2] = (sz * r->p2 - cz * sx + 16384) >> 15;
    CNT(7, 20, 0, 8, 0);
}

static void rot_rows02(const rot_t *r, int32_t m0[3], int32_t m2[3])
{
    m0[0] = r15(r->cz, r->cy);
    m0[1] = (r->cz * r->p1 - r->sz * r->cx + 16384) >> 15;
    m0[2] = (r->cz * r->p2 + r->sz * r->sx + 16384) >> 15;
    m2[0] = -r->sy;
    m2[1] = r15(r->cy, r->sx);
    m2[2] = r15(r->cy, r->cx);
    CNT(7, 18, 0, 6, 0);
}

/* Per-star "disarmed" bit (1 = previous y was > 0). With CON_HYST == 0 this is exactly the
 * reference's prev_y > 0 test; with CON_HYST > 0 it re-arms only below -CON_HYST. */
static uint8_t disarm_update(uint8_t m, uint8_t bit, int32_t y)
{
    if (y > 0) return (uint8_t)(m | bit);
    if (y <= -(int32_t)CON_HYST) return (uint8_t)(m & ~bit);
    return m;
}

static int32_t dot3(const int32_t m[3], const con_star_t *st)
{
    return m[0] * (int32_t)st->x + m[1] * (int32_t)st->y + m[2] * (int32_t)st->z;  /* Q30 */
}

/* ---- scale snap ---------------------------------------------------------------
 * Exact port of quantize_to_scale(force_nearest): for each pitch class degree
 * relative to root, walk in-scale degrees ascending, keep the first strictly
 * closer one, or an equally close one that is below the degree (ties go down
 * except across the octave wrap). Table is indexed by ABSOLUTE pitch class
 * (pitch % 12) so the tick path does not need root. mask 0 -> all zero. */
void con_build_snap(uint16_t scale_mask, int root, int8_t snap[12])
{
    int pc, d;
    uint16_t mask = (uint16_t)(scale_mask & 0x0FFFu);

    if (root < 0) root = 0;      /* root is 0..11 by contract; setup path only */
    if (root > 11) root = 11;
    for (pc = 0; pc < 12; pc++) {
        int degree = pc - root;
        if (degree < 0) degree += 12;
        int best_off = 0, best_dist = 13;
        if (mask == 0 || (mask & (1u << degree))) {
            snap[pc] = 0;
            continue;
        }
        for (d = 0; d < 12; d++) {
            int dist_up, dist_down, dist;
            if (!(mask & (1u << d)))
                continue;
            dist_up = d - degree;   if (dist_up < 0) dist_up += 12;
            dist_down = degree - d; if (dist_down < 0) dist_down += 12;
            dist = dist_up < dist_down ? dist_up : dist_down;
            if (dist < best_dist || (dist == best_dist && d < degree)) {
                best_dist = dist;
                best_off = (dist_down <= dist_up) ? -dist_down : dist_up;
            }
        }
        snap[pc] = (int8_t)best_off;
    }
}

uint16_t con_dens_thr(int density_pct)
{
    /* skip iff h/65535 > pct/100  <=>  h*100 > pct*65535  <=>  h > floor(pct*65535/100) */
    if (density_pct >= 100) return 65535u;
    if (density_pct <= 0) return 0u;
    /* floor(pct*655.35) = pct*655 + floor(pct*35/100); x/100 as (x*5243)>>19, exact for x < 43698 */
    return (uint16_t)((uint32_t)density_pct * 655u + (((uint32_t)density_pct * 35u * 5243u) >> 19));
}

uint8_t con_gate_ticks(int gate_pct)
{
    int t;
    if (gate_pct >= 100) return 0;
    t = ((gate_pct * 96 + 50) * 5243) >> 19;   /* /100, exact below 43698; no ties: 96p = 100m+50 has no solution */
    return (uint8_t)(t < 4 ? 4 : t);
}

/* n/3 for n < 2^29 using 32-bit multiplies only: 65536 = 3*21845 + 1, so with n = h*65536 + l
 * n/3 = 21845*h + (h + l)/3, and x/3 = (x*43691)>>17 is exact for x < 98304 (h + l < 73728). */
static uint32_t div3(uint32_t n)
{
    uint32_t h = n >> 16, l = n & 0xFFFFu;
    return 21845u * h + (((h + l) * 43691u) >> 17);
}

int32_t con_rate_to_delta(int32_t q24)
{
    /* delta = q24 * 2^32 / (96 * 2^24) = q24 * 8 / 3, rounded to nearest, |q24| < 2^26 */
    uint32_t n = (uint32_t)(q24 < 0 ? -q24 : q24) * 8u + 1u;
    int32_t d = (int32_t)div3(n);
    return q24 < 0 ? -d : d;
}

uint32_t con_div3_dbg(uint32_t n) { return div3(n); }

static uint32_t xorshift32(uint32_t x)
{
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

void con_reset(con_state_t *s, const con_cfg_t *c, uint32_t seed)
{
    rot_t r;
    uint32_t i;

    s->ph[0] = s->ph[1] = s->ph[2] = 0;
#if CON_PHASE_FRAC
    s->fr[0] = s->fr[1] = s->fr[2] = 0;
#endif
    s->rng = (seed + 1u) * 2654435761u;
    if (s->rng == 0) s->rng = 1;
    s->pos = 0;
    rot_row1(&r, c->tilt[0], c->tilt[1], c->tilt[2]);
    for (i = 0; i < CON_MAX_STARS; i++) {
        s->age[i] = (uint8_t)NEVER;
        if (i < c->n_stars && dot3(r.m1, &c->stars[i]) > 0)
            s->pos |= (uint8_t)(1u << i);   /* previous y > 0: disarmed until y <= -CON_HYST */
    }
}

/* ---- one tick ------------------------------------------------------------------ */
int con_tick(con_state_t *s, const con_cfg_t *c, uint32_t clock_tick, con_event_t *out)
{
    uint32_t ax, ay, az, hash_t;
    rot_t r;
    int32_t m0[3], m2[3];
    int rows02 = 0, nev = 0, n = c->n_stars, i;
    uint32_t hash_i = 0;
    const int gate = (c->dens_thr != 65535u);

    /* 1. advance the three accumulators, add tilt */
#if CON_PHASE_FRAC
    {
        int k;
        for (k = 0; k < 3; k++) {
            uint32_t f = (uint32_t)s->fr[k] + c->rate_fr[k];
            s->fr[k] = (uint16_t)f;
            s->ph[k] += (uint32_t)c->rate[k] + (f >> 16);
        }
        CNT(0, 9, 6, 0, 0);
    }
#else
    s->ph[0] += (uint32_t)c->rate[0];
    s->ph[1] += (uint32_t)c->rate[1];
    s->ph[2] += (uint32_t)c->rate[2];
#endif
    ax = s->ph[0] + c->tilt[0];
    ay = s->ph[1] + c->tilt[1];
    az = s->ph[2] + c->tilt[2];
    CNT(0, 6, 9, 3, 0);

    if (n == 0)
        return 0;

    /* 2. fire_age++ (saturating), 3. y row of the rotation */
    for (i = 0; i < n; i++) {
        uint8_t a = s->age[i];
        if (a < AGE_MAX) s->age[i] = (uint8_t)(a + 1u);
        CNT(0, 2, 1, 1, 2);
    }
    rot_row1(&r, ax, ay, az);
    hash_t = clock_tick * 2246822519u;
    CNT(1, 2, 0, 0, 0);

#ifdef CON_DEBUG
    {
        int32_t m0d[3], m2d[3];
        rot_rows02(&r, m0d, m2d);
        for (i = 0; i < n; i++) {
            con_dbg_x[i] = dot3(m0d, &c->stars[i]);
            con_dbg_y[i] = dot3(r.m1, &c->stars[i]);
            con_dbg_z[i] = dot3(m2d, &c->stars[i]);
        }
    }
#endif

    for (i = 0; i < n; i++) {
        const con_star_t *st = &c->stars[i];
        int32_t y = dot3(r.m1, st);
        uint32_t bit = 1u << i;
        int pos = y > 0;
        int was = (s->pos & bit) != 0;
        CNT(3, 8, 4, 0, 2);

        if (gate) {
            uint32_t h = (hash_i ^ hash_t) & 0xFFFFu;   /* hash_i = i * 2654435761 */
            CNT(0, 4, 0, 0, 1);
            if (h > c->dens_thr) {
                s->pos = disarm_update(s->pos, (uint8_t)bit, y);
                hash_i += 2654435761u;
                CNT(0, 3, 0, 1, 1);
                continue;
            }
        }
        hash_i += 2654435761u;
        s->pos = disarm_update(s->pos, (uint8_t)bit, y);
        CNT(0, 3, 0, 1, 1);

        if (!(pos && !was))
            continue;
        /* rising crossing; refractory guard (age is NEVER or > REFRACT after a quiet spell) */
        if (s->age[i] <= CON_REFRACT_TICKS) {
#ifdef CON_DEBUG
            con_dbg_refract_blocked++;
#endif
            continue;
        }
        s->age[i] = 0;
        if (nev >= c->poly)
            continue;

        /* ---- event: rows 0 and 2 on demand ---- */
        if (!rows02) {
            rot_rows02(&r, m0, m2);
            rows02 = 1;
        }
        {
            int32_t x30 = dot3(m0, st), z30 = dot3(m2, st);
            uint32_t zup16, xv16, blended16, t16, th, tl, sf, tot;
            int32_t pm, tw = 0, sfs, off, raw, vel, span1;
            int pc;

            CNT(12, 40, 6, 3, 8);
            if (x30 > 0x40000000) x30 = 0x40000000;
            if (x30 < -0x40000000) x30 = -0x40000000;
            if (z30 > 0x40000000) z30 = 0x40000000;
            if (z30 < -0x40000000) z30 = -0x40000000;

            /* pitch: offset = round(z_up * (span-1)), z_up in Q16, half-up */
            zup16 = ((uint32_t)z30 + 0x40000000u) >> 15;            /* 0..65536 */
            span1 = (int32_t)c->spread * 12 - 1;
            off = (int32_t)((zup16 * (uint32_t)span1 + 32768u) >> 16);
            raw = (int32_t)c->base_oct * 12 + off;
            if (raw < 0) raw = 0;
            if (raw > 127) raw = 127;
            pc = raw - 12 * ((raw * 43) >> 9);          /* raw % 12 for 0..127, 32-bit multiply only */
            raw += c->snap[pc];
            if (raw < 0) raw = 0;
            if (raw > 127) raw = 127;

            /* velocity */
            xv16 = ((uint32_t)x30 + 0x40000000u) >> 15;             /* vel_from_x, Q16 */
            blended16 = (uint32_t)st->w + ((xv16 + 1u) >> 1);       /* 0.5*(w + vfx), Q16 */
            t16 = (uint32_t)c->base_vel * blended16;                /* <= 127*65536, Q16 */
            pm = (((int32_t)((ax >> 16)) - 32768) * 52429 + 131072) >> 18;  /* (phase-0.5)*0.2, Q16 */
            if (c->entropy_q15) {
                int32_t r16;
                s->rng = xorshift32(s->rng);
                r16 = (int32_t)(s->rng >> 16);
                tw = ((r16 - 32768) * (int32_t)c->entropy_q15) >> 14;  /* +-entropy, Q16 */
            }
            sfs = 65536 + pm + tw;
            if (sfs < 0) sfs = 0;
            sf = (uint32_t)sfs;                                      /* < 2^18 */
            th = t16 >> 12;                                          /* < 2^11 */
            tl = t16 & 4095u;
            tot = th * sf + ((tl * sf + 2048u) >> 12);               /* t16*sf16 / 2^12, Q20 */
            vel = (int32_t)((tot + 524288u) >> 20);
            if (vel < 1) vel = 1;
            if (vel > 127) vel = 127;

            out[nev].star = (uint8_t)i;
            out[nev].pitch = (uint8_t)raw;
            out[nev].vel = (uint8_t)vel;
            nev++;
        }
    }
    return nev;
}
