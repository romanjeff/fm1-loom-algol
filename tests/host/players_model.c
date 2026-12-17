/* SKETCH (not LOOM-8 code, includes no LOOM-8 or fm1-base file): a model of the ARP group under generators-as-players.
 * Checks: group sizes, page ids, press counts from a cold start (Steps page, ARP never used, SELECT wraps, no
 * per-group memory), the kit K1 skip list, and the direct-key class used by players_follow_par. */
#include <stdio.h>
#include <stdint.h>

enum { PL_OFF, PL_ARP, PL_STRUM, PL_HOLD, PL_RAND, PL_EUCLID, PL_STARS, PL_NEBULA, PL_TURING, PL_LIFE, PL_GRIDS, NPL };   /* (4: upstream's random; 7 Nebula, picker order) */
enum { P_PLAYERS, P_PLAYERS2, P_PLAYERS3 };   /* (the Weave page: cut 2026-11-04) */
static const char *const PN[NPL] = {"OFF", "ARP", "STRUM", "HOLD", "RAND", "EUCLID", "STARS", "NEBULA", "TURING", "LIFE", "GRIDS"};
static const char *const PG[3] = {"Players", "Players 2", "Players 3 / Hold / octaves / GEN"};

/* pl_type: aux -> OFF; a kit keeps only EUCLID and STARS (a stale ARP/STRUM/HOLD/RAND reads OFF); else value % NPL (a synth's
 * GRIDS reads OFF; RAND is a synth's player since merge Task 7) */
static int pl_type(int aux, int kit, int v)
{
    if (aux) return PL_OFF;
    v %= NPL;
    if (kit) return v >= PL_EUCLID && v != PL_NEBULA ? v : PL_OFF;   /* (Nebula: a synth's) */
    return v == PL_GRIDS ? PL_OFF : v;
}
static int group_n(int aux, int kit, int v)
{
    int pl = pl_type(aux, kit, v);
    if (aux) return 1;                       /* (page-less: no Players group, ARP does nothing) */
    return pl == PL_OFF ? 1 : (pl == PL_ARP || pl == PL_RAND || pl >= PL_EUCLID) ? 3 : 2;
}
static int grp_page(int aux, int kit, int v, int i)
{
    int n = group_n(aux, kit, v);
    return P_PLAYERS + (i % n + n) % n;
}
/* presses: ARP (opens index 0), then SELECT clicks, shortest of forward and backward */
static int presses(int n, int idx)
{
    int fwd = idx, back = (n - idx) % n;
    return 1 + (fwd < back ? fwd : back);
}
/* kit K1: the next allowed value in direction d among {OFF, EUCLID, STARS} */
static int kit_k1(int v, int d)
{
    static const uint8_t L[6] = {PL_OFF, PL_EUCLID, PL_STARS, PL_TURING, PL_LIFE, PL_GRIDS};
    int i = 0;
    for (int j = 0; j < 6; j++) if (L[j] == pl_type(0, 1, v)) i = j;
    i += d;
    if (i < 0) i = 0;
    if (i > 5) i = 5;
    return L[i];
}
static int direct(int ty) { return ty == PL_OFF || ty == PL_RAND || (ty >= PL_EUCLID && ty <= PL_GRIDS); }

int main(void)
{
    int bad = 0;
    printf("kind  player  pages  sequence                       presses to page idx 0..n-1 (cold start)\n");
    for (int kit = 0; kit < 2; kit++)
        for (int v = 0; v < NPL; v++) {
            int pl = pl_type(0, kit, v), n;
            if (pl != v) continue;                  /* a kit cannot hold ARP/STRUM/HOLD, a synth not GRIDS */
            n = group_n(0, kit, v);
            printf("%-5s %-7s %d      ", kit ? "kit" : "synth", PN[pl], n);
            for (int i = 0; i < n; i++) printf("%s%s", i ? ", " : "", PG[grp_page(0, kit, v, i)]);
            printf("   [");
            for (int i = 0; i < n; i++) printf("%s%d", i ? " " : "", presses(n, i));
            printf("]\n");
            /* no Weave page (cut 2026-11-04): Players 1..3 only */
            if (grp_page(0, kit, v, n - 1) > P_PLAYERS3) { printf("FAIL a page past Players 3\n"); bad = 1; }
            /* the page list has no duplicates */
            for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)
                if (grp_page(0, kit, v, i) == grp_page(0, kit, v, j)) { printf("FAIL dup\n"); bad = 1; }
        }
    printf("aux: %d page(s), %s\n", group_n(1, 0, 0), PG[grp_page(1, 0, 0, 0)]);
    /* kit K1 walk */
    {
        int v = PL_OFF;
        printf("kit K1 right x3 from OFF:");
        for (int i = 0; i < 3; i++) { v = kit_k1(v, 1); printf(" %s", PN[v]); }
        printf("; left x3:");
        for (int i = 0; i < 3; i++) { v = kit_k1(v, -1); printf(" %s", PN[v]); }
        printf("\n");
        if (v != PL_OFF) bad = 1;
    }
    /* K1 clicks from OFF to each player on a synth track (value steps, clamped at NPL-1) */
    printf("K1 clicks from OFF (synth): ARP 1, STRUM 2, HOLD 3, RAND 4, EUCLID 5, STARS 6; (kit): EUCLID 1, STARS 2\n");
    /* direct class: which player changes cut held keys (type_seen direct -> any change releases phys keys today) */
    printf("changes that keep held keys sounding (direct<->direct):");
    for (int a = 0; a < NPL; a++) for (int b = 0; b < NPL; b++)
        if (a != b && direct(a) && direct(b)) printf(" %s>%s", PN[a], PN[b]);
    printf("\n");
    return bad;
}
