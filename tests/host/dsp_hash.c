/* SPDX-License-Identifier: MPL-2.0 */
/* Fingerprints of the DSP's output, for refactors that must not change a sample: the cases of tests/host/dsp_cases.c
 * (every synth engine through every filter type and character type, every factory preset, every drum model through
 * every key filter and the dynamic filter, every send effect and reverb mode, the master at its EQ / compressor's
 * settings, the packs' models), driven here on the host. One line per case: its name and a 64-bit FNV-1a of the
 * output's float bits, and the energy. Run it before and after a change and compare (tests/host/dsp_hash.sh does both:
 * `dsp_hash.sh save`, then `dsp_hash.sh`). Nothing here plays audio.
 *   dsp_hash          that text (the reference's)
 *   dsp_hash --h32    (up U12d) the device self-test's columns, a line per case, tab-separated: "h32", the name, the
 *                     FNV-1a 32 of the float bits (8 hex), the energy's and the peak's float bits (8 hex each), the
 *                     floats hashed (decimal): the comparison column for the FM-1 (app/selftest.c, tools/selftest_cmp.py)
 *   dsp_hash --flip K (with --h32) case K's first sample's last bit flipped before it is hashed (the unit test: its h32
 *                     must move)
 *   dsp_hash --ulp    (up U12d, the divergence list: up/tools/ulp_perturb) each case twice from the same state (a fork
 *                     before it): as it is, and with every float of the state its DSP carries across blocks (dc_state:
 *                     each normal one, |v| in [1e-6, 1e6], not half of a pointer) moved by 1 ulp at its 10th block; a
 *                     line per case: "ulp", the name, the residual's energy against the case's in dB (-999: none), the
 *                     peak's float bits, the status (ok; nostate: no state in reach, the pack voices'; unmoved: no float
 *                     found; crashed; length) */
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1                     /* (fork, mmap: --ulp) */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "dsp_cases.h"
#include "synth.h"
#include "drumline.h"
#include "fx.h"
#include "bass303.h"
#if defined(DSP_HASH_NO_BANK) || defined(DSP_HASH_BANK)
#include "sample.h"
#else
#include "breaks.h"                           /* the break pack as the user bank */
#endif

static int h32_mode, flip_case = -1, case_k;
/* --ulp: the case's floats into cap (cap_max at most), the perturbation at its 10th block */
static float *cap;
static uint32_t cap_n, cap_max;
static int perturb_on, outs, *perturbed;
static int dc_state_has(const char *name)
{
    void *p;
    uint32_t n;
    dc_state(name, &p, &n);
    return p != 0;
}
static void perturb(const char *name)
{
    void *p;
    uint32_t n, *w;
    dc_state(name, &p, &n);
    if (!p)
        return;
    w = p;
    for (uint32_t i = 0; i < n / 4u; i++) {
        uint32_t e = w[i] >> 23 & 0xFFu;
        float v;
        if (!(i & 1u) && i + 1u < n / 4u && w[i + 1] >= 0x5000u && w[i + 1] < 0x8000u) {
            i++;                              /* (a pointer's two halves: the host's user space) */
            continue;
        }
        memcpy(&v, &w[i], 4);
        if (e > 0u && e < 255u && fabsf(v) >= 1e-6f && fabsf(v) <= 1e6f) {
            w[i] += 1u;
            ++*perturbed;
        }
    }
    if (!*perturbed)
        *perturbed = -1;
}
static uint64_t h;
static uint32_t h32, nfl;
static float energy, peak;                    /* (shown: a silent case would prove nothing) */
static int begun;
static void begin(void)
{
    h = 1469598103934665603ull;
    h32 = 2166136261u;
    energy = 0.0f;
    peak = 0.0f;
    nfl = 0;
    begun = 1;
}
void case_out(const char *name, const float *x, int n)
{
    int i;
    (void)name;
    if (!begun)
        begin();
    if (cap)
        for (i = 0; i < n && cap_n < cap_max; i++)
            cap[cap_n++] = x[i];
    if (perturb_on && ++outs == 10)
        perturb(name);
    for (i = 0; i < n; i++) {
        uint32_t u;
        int k;
        memcpy(&u, &x[i], 4);
        if (case_k == flip_case && nfl == 0 && i == 0)
            u ^= 1u;
        energy += x[i] * x[i];
        if (x[i] > peak)
            peak = x[i];
        else if (-x[i] > peak)
            peak = -x[i];
        for (k = 0; k < 4; k++) {
            h ^= (u >> (8 * k)) & 0xFFu;
            h *= 1099511628211ull;
            h32 ^= (u >> (8 * k)) & 0xFFu;
            h32 *= 16777619u;
        }
    }
    nfl += (uint32_t)n;
}
void case_end(const char *name)
{
    uint32_t eb, pb;
    if (!begun)
        begin();
    if (h32_mode == 2)
        ;
    else if (h32_mode) {
        memcpy(&eb, &energy, 4);
        memcpy(&pb, &peak, 4);
        printf("h32\t%s\t%08x\t%08x\t%08x\t%u\n", name, (unsigned)h32, (unsigned)eb, (unsigned)pb, (unsigned)nfl);
    } else
        printf("%-40s %016llx %10.4g\n", name, (unsigned long long)h, (double)energy);
    begun = 0;
    case_k++;
}
void case_note(const char *name, const char *what)
{
    if (h32_mode == 2)
        ;
    else if (h32_mode)
        printf("h32\t%s\t%s\n", name, what);
    else
        printf("%-40s %s\n", name, what);
    begun = 0;
    case_k++;
}

/* the cases' buffers: statics (the FM-1's driver lends the engine's) */
static _Alignas(16) uint8_t smem[SYNTH_BYTES];
static uint8_t dbuf[DRUMLINE_BYTES] __attribute__((aligned(8)));
static uint8_t fxb[FXSLOT_BYTES] __attribute__((aligned(8)));
static uint8_t msb[MASTER_BYTES] __attribute__((aligned(8)));
static int16_t dly_l[FX_DLY_LEN], dly_r[FX_DLY_LEN], rv[FX_RV_LEN];
static float fbuf[DC_NF][DC_N], abuf[BASS303_MAX_BLOCK];
static uint64_t small[4096];
/* the 909 cymbals on their samples: the resource region as the FM-1 holds it (build/gen/res909.bin) */
static uint8_t res909[96 * 1024];
static uint32_t res909_len;
static const uint8_t *res_get(uint32_t *len)
{
    *len = res909_len;
    return res909_len ? res909 : 0;
}

/* --ulp: each case run twice from the same state, the second through a fork with its state moved 1 ulp */
static void ulp(const dc_mem_t *m)
{
    enum { CAP = 1u << 20 };                  /* floats (the longest case: 640,000) */
    float *mine = malloc(CAP * sizeof(float));
    float *theirs = mmap(0, CAP * sizeof(float) + 64, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    int *shared = (int *)(void *)(theirs + CAP), nc = dc_count();
    if (!mine || theirs == MAP_FAILED) {
        fprintf(stderr, "dsp_hash --ulp: no memory\n");
        exit(2);
    }
    h32_mode = 2;                             /* (case_end prints nothing) */
    fflush(stdout);
    for (int k = 0; k < nc; k++) {
        const char *name = dc_name(k);
        char nm[64];
        int st;
        pid_t pid;
        snprintf(nm, sizeof nm, "%s", name ? name : "?");
        shared[0] = shared[1] = 0;
        pid = fork();
        if (pid == 0) {                       /* the perturbed run */
            cap = theirs, cap_n = 0, cap_max = CAP;
            perturbed = &shared[1];
            perturb_on = 1, outs = 0;
            dc_run(m, k);
            shared[0] = (int)cap_n;
            _exit(0);
        }
        cap = mine, cap_n = 0, cap_max = CAP;
        perturb_on = 0;
        dc_run(m, k);
        cap = 0;
        waitpid(pid, &st, 0);
        {
            double num = 0.0, den = 0.0, db = -999.0;
            float pk = 0.0f;
            uint32_t pb;
            const char *status = "ok";
            for (uint32_t i = 0; i < cap_n; i++) {
                float a = mine[i];
                den += (double)a * (double)a;
                if (fabsf(a) > pk)
                    pk = fabsf(a);
            }
            if (!WIFEXITED(st) || WEXITSTATUS(st))
                status = "crashed";
            else if (shared[1] == 0)
                status = dc_state_has(nm) ? "unreached" : "nostate";
            else if (shared[1] < 0)
                status = "unmoved";
            else if ((uint32_t)shared[0] != cap_n)
                status = "length";
            else {
                for (uint32_t i = 0; i < cap_n; i++) {
                    double d = (double)theirs[i] - (double)mine[i];
                    num += d * d;
                }
                if (num > 0.0)
                    db = den > 0.0 ? 10.0 * log10(num / den) : 999.0;
            }
            memcpy(&pb, &pk, 4);
            printf("ulp\t%s\t%.1f\t%08x\t%s\n", nm, db, (unsigned)pb, status);
            fflush(stdout);
        }
    }
}

int main(int argc, char **argv)
{
    dc_mem_t m = {smem, dbuf, fxb, msb, dly_l, dly_r, rv, {0}, abuf, small, res_get};
    FILE *f;
    int ulp_mode = 0;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--h32"))
            h32_mode = 1;
        else if (!strcmp(argv[i], "--ulp"))
            ulp_mode = 1;
        else if (!strcmp(argv[i], "--flip") && i + 1 < argc)
            flip_case = atoi(argv[++i]);
        else {
            fprintf(stderr, "dsp_hash [--h32 [--flip K] | --ulp]\n");
            return 2;
        }
    if (dc_small_bytes() > sizeof small) {
        fprintf(stderr, "dsp_hash: the cases' state (%u B) over its room\n", (unsigned)dc_small_bytes());
        return 2;
    }
    for (int i = 0; i < DC_NF; i++)
        m.f[i] = fbuf[i];
    f = fopen("build/gen/res909.bin", "rb");
    res909_len = f ? (uint32_t)fread(res909, 1, sizeof res909, f) : 0u;
    if (f)
        fclose(f);
#if defined(DSP_HASH_NO_BANK)                    /* (up U12d, tools/selftest_host.sh: no bank, a unit with nothing in it) */
#elif defined(DSP_HASH_BANK)                     /* (... or that bank image: the cases that read the bank move) */
    {
        static uint8_t w0[SMP_REG0_SIZE], w1[SMP_REG1_SIZE], w2[SMP_REG2_SIZE];
        static const uint8_t *w[SMP_NREG] = {w0, w1, w2};
        uint8_t *const dst[SMP_NREG] = {w0, w1, w2};
        FILE *b = fopen(DSP_HASH_BANK, "rb");
        if (!b) {
            fprintf(stderr, "dsp_hash: no bank %s\n", DSP_HASH_BANK);
            return 2;
        }
        for (int r = 0; r < SMP_NREG; r++) {
            memset(dst[r], 0xFF, smp_reg_size(r));
            if (fread(dst[r], 1, smp_reg_size(r), b) < smp_reg_size(r))
                break;
        }
        fclose(b);
        smp_user_attach(w);
        smp_user_scan();
    }
#else
    breaks_attach();                             /* the breaks installed, as a player has them */
#endif
    if (ulp_mode)
        ulp(&m);
    else
        dc_run_all(&m);
    return 0;
}
