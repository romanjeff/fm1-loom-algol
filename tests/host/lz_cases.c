/* SPDX-License-Identifier: MPL-2.0 */
/* lz.c's fingerprint cases (up U12d), included where lz.c's statics are: the device's unity build (app/selftest.c, after
 * project.c's lz.c) and the host's seq_cases main (tests/host/seq_cases.c, SEQ_CASES_MAIN, after its own copy of
 * app/lz.c). After the sequencer's cases, in this order:
 *   lz project   lz_compress then lz_decompress of the patterns as the last sequencer case left them (a 64 KB prefix)
 *   lz runs      16 KB of runs of a byte with noisy stretches between
 *   lz noise     8 KB of noise
 * each: the packed stream, the unpacked bytes (four to a word, little-endian, the last padded with 0), then the return
 * codes (compress, packed length, decompress, unpacked == input). Every name here starts lzc_ (the unity's namespace). */
#define LZC_MAX 65536u                        /* the most a case packs */
#define LZC_OUT_CAP 22400u                    /* the packed stream's room, whatever the driver lends (the FM-1: a delay line) */
typedef struct {
    uint8_t *in;                              /* the input's room, LZC_MAX: the patterns (a case writes over them) */
    uint32_t in_n;                            /* its bytes (the patterns' size) */
    uint8_t *out;                             /* the packed stream, out_cap bytes */
    uint32_t out_cap;
    uint8_t *back;                            /* the unpacked bytes, LZC_MAX */
} lzc_mem_t;
#define LZC_N 3
static const char *const lzc_names[LZC_N] = {"lz project", "lz runs", "lz noise"};
typedef struct { uint8_t *p; uint32_t n, cap; } lzc_o_t;
static int lzc_put(void *ctx, const uint8_t *p, uint32_t n)
{
    lzc_o_t *o = ctx;
    if (n > o->cap - o->n)
        return 1;
    memcpy(o->p + o->n, p, n);
    o->n += n;
    return 0;
}
typedef struct { const uint8_t *p; uint32_t i, n; } lzc_i_t;
static int lzc_get(void *ctx)
{
    lzc_i_t *s = ctx;
    return s->i < s->n ? s->p[s->i++] : -1;
}
static void lzc_words(const char *name, const uint8_t *p, uint32_t n)
{
    uint32_t i, w[16], k = 0;
    for (i = 0; i < n; i += 4u) {
        uint32_t v = 0;
        for (uint32_t j = 0; j < 4u && i + j < n; j++)
            v |= (uint32_t)p[i + j] << (8u * j);
        w[k++] = v;
        if (k == 16u) {
            case_words(name, w, 16);
            k = 0;
        }
    }
    if (k)
        case_words(name, w, (int)k);
}
static uint32_t lzc_mod(uint32_t a, uint32_t b)   /* (no 64-bit multiply by the reciprocal: dsp_cases.c dc_div) */
{
    volatile uint32_t v = b;
    return a - b * (a / v);
}
static const char *lzc_name(int k) { return k >= 0 && k < LZC_N ? lzc_names[k] : 0; }
static int lzc_run(const lzc_mem_t *m, int k)
{
    static const uint32_t LEN[LZC_N] = {LZC_MAX, 16384u, 8192u};
    const char *name = lzc_name(k);
    lzc_o_t o = {m->out, 0, m->out_cap < LZC_OUT_CAP ? m->out_cap : LZC_OUT_CAP};
    lz_sink_t sink = {lzc_put, &o};
    lzc_i_t src;
    lz_src_t s = {lzc_get, &src};
    uint32_t rc[4], n;
    if (!name || m->in_n < LZC_MAX)
        return -1;
    n = LEN[k];
    if (k) {                                  /* (1: runs of a byte with short noisy stretches between; 2: noise) */
        uint32_t r = 12345u + (uint32_t)k;
        for (uint32_t i = 0; i < n;) {
            uint32_t run, b;
            r = r * 1664525u + 1013904223u;
            run = k == 2 ? 1u : 1u + lzc_mod(r >> 24, 40u);
            b = r >> 16 & 0xFFu;
            for (uint32_t j = 0; j < run && i < n; j++, i++) {
                if (k == 2 || (r >> 8 & 3u) == 0u) {
                    r = r * 1664525u + 1013904223u;
                    b = r >> 24;
                }
                m->in[i] = (uint8_t)b;
            }
        }
    }
    /* each length a constant at its own call: the release calls lz_compress with 4,342 and 72,230 (project.c), and the
     * optimiser (LLVM's range analysis) knows the length is in [4342, 72231) from those; these three keep it there, so
     * lz_compress stays the release's (up/tools/u12d/samecode.py) */
    rc[0] = (uint32_t)(k == 0 ? lz_compress(m->in, 65536u, &sink) : k == 1 ? lz_compress(m->in, 16384u, &sink)
                                                                   : lz_compress(m->in, 8192u, &sink));
    rc[1] = o.n;
    lzc_words(name, m->out, o.n);
    src = (lzc_i_t){m->out, 0, o.n};
    memset(m->back, 0, n);
    rc[2] = (uint32_t)lz_decompress(&s, m->back, n);
    rc[3] = memcmp(m->back, m->in, n) == 0;
    lzc_words(name, m->back, n);
    case_words(name, rc, 4);
    case_end(name);
    return 0;
}
