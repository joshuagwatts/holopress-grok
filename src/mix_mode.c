/* Bit-mixer residual mode for HoloPress Grok Version.
 *
 * Own implementation. The public HoloPress lab notes say the fm4 photo
 * gain comes from bit-mixer contexts. No HoloPress or fm4 source was copied.
 *
 * Each signed subtract-green residual is coded as a zero flag, then a
 * bit length, then the magnitude bits. Three adaptive bit predictors are
 * mixed in the logistic domain: a prefix context, an activity context,
 * and a west-plus-north error context.
 */
#include "mix_mode.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define MIX_BITS 12
#define MIX_ONE (1 << MIX_BITS)

static int absi(int v) { return v < 0 ? -v : v; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int leftv(const int16_t *p, int w, int x, int y) {
    if (x > 0) return p[y * w + x - 1];
    if (y > 0) return p[(y - 1) * w + x];
    return 0;
}
static int upv(const int16_t *p, int w, int x, int y) {
    if (y > 0) return p[(y - 1) * w + x];
    if (x > 0) return p[y * w + x - 1];
    return 0;
}
static int med(const int16_t *p, int w, int x, int y) {
    int L = leftv(p, w, x, y), T = upv(p, w, x, y);
    int TL = (x && y) ? p[(y - 1) * w + x - 1] : (x ? L : T);
    int mn = L < T ? L : T, mx = L > T ? L : T;
    if (TL >= mx) return mn;
    if (TL <= mn) return mx;
    return L + T - TL;
}
static int at(const int16_t *p, int w, int h, int x, int y, int fb) {
    if (x < 0 || y < 0 || x >= w || y >= h) return fb;
    return p[y * w + x];
}

typedef struct {
    uint64_t low;
    uint32_t range;
    uint8_t cache;
    uint64_t cache_size;
    uint8_t *out;
    size_t len, cap;
} Enc;
typedef struct {
    uint32_t range, code;
    const uint8_t *p, *end;
    int bad;
} Dec;

static void emit(Enc *e, uint8_t b) {
    if (e->len == e->cap) {
        e->cap *= 2;
        e->out = realloc(e->out, e->cap);
    }
    e->out[e->len++] = b;
}
static int enc_init(Enc *e) {
    memset(e, 0, sizeof *e);
    e->range = 0xffffffffu;
    e->cache_size = 1;
    e->cap = 1 << 16;
    e->out = malloc(e->cap);
    return e->out != NULL;
}
static void shift_low(Enc *e) {
    if ((uint32_t)e->low < 0xff000000u || (uint32_t)(e->low >> 32) != 0) {
        uint8_t temp = e->cache;
        do {
            emit(e, (uint8_t)(temp + (uint8_t)(e->low >> 32)));
            temp = 0xff;
        } while (--e->cache_size);
        e->cache = (uint8_t)((uint32_t)e->low >> 24);
    }
    e->cache_size++;
    e->low = (uint32_t)(e->low << 8);
}
static void enc_finish(Enc *e) {
    for (int i = 0; i < 5; i++) shift_low(e);
}
static int dec_init(Dec *d, const uint8_t *p, size_t n) {
    if (n < 5) return 0;
    d->range = 0xffffffffu;
    d->code = 0;
    d->p = p;
    d->end = p + n;
    d->bad = 0;
    d->p++;
    for (int i = 0; i < 4; i++) {
        if (d->p >= d->end) return 0;
        d->code = (d->code << 8) | *d->p++;
    }
    return 1;
}
static void adapt(uint16_t *p1, int bit) {
    if (bit) *p1 = (uint16_t)(*p1 + ((MIX_ONE - *p1) >> 5));
    else *p1 = (uint16_t)(*p1 - ((*p1) >> 5));
    if (*p1 < 1) *p1 = 1;
    if (*p1 > MIX_ONE - 1) *p1 = MIX_ONE - 1;
}
static void enc_bit(Enc *e, uint16_t *p1, int bit) {
    uint32_t r = e->range >> MIX_BITS;
    uint32_t bound = r * (*p1);
    if (bit) e->range = bound;
    else {
        e->low += bound;
        e->range -= bound;
    }
    adapt(p1, bit);
    while (e->range < (1u << 24)) {
        e->range <<= 8;
        shift_low(e);
    }
}
static int dec_bit(Dec *d, uint16_t *p1) {
    uint32_t r = d->range >> MIX_BITS;
    uint32_t bound = r * (*p1);
    int bit;
    if (d->code < bound) {
        bit = 1;
        d->range = bound;
    } else {
        bit = 0;
        d->code -= bound;
        d->range -= bound;
    }
    adapt(p1, bit);
    while (d->range < (1u << 24)) {
        d->range <<= 8;
        uint8_t b = 0;
        if (d->p < d->end) b = *d->p++;
        else d->bad = 1;
        d->code = (d->code << 8) | b;
    }
    return bit;
}

/* Logistic stretch/squash on 12-bit probabilities. Tables built once. */
static int g_stretch[MIX_ONE];
static uint16_t g_squash[4096];
static int g_tables_ready;

static void init_tables(void) {
    if (g_tables_ready) return;
    for (int i = 0; i < MIX_ONE; i++) {
        double p = (i + 0.5) / (double)MIX_ONE;
        double s = log(p / (1.0 - p)) * 256.0;
        int v = (int)(s + (s >= 0 ? 0.5 : -0.5));
        g_stretch[i] = clampi(v, -2047, 2047);
    }
    for (int i = 0; i < 4096; i++) {
        double s = (i - 2048) / 256.0;
        double p = 1.0 / (1.0 + exp(-s));
        int v = (int)(p * MIX_ONE + 0.5);
        g_squash[i] = (uint16_t)clampi(v, 1, MIX_ONE - 1);
    }
    g_tables_ready = 1;
}

static int squash_i(int s) {
    int i = s + 2048;
    if (i < 0) i = 0;
    if (i > 4095) i = 4095;
    return g_squash[i];
}

typedef struct {
    uint16_t *p0, *p1, *p2;
    int16_t *w; /* two mixer weights, Q8, per mixed context */
    int n0, n1, n2, nw;
} Model;

static int model_init(Model *m, int n0, int n1, int n2, int nw) {
    m->n0 = n0; m->n1 = n1; m->n2 = n2; m->nw = nw;
    m->p0 = malloc((size_t)n0 * sizeof(uint16_t));
    m->p1 = malloc((size_t)n1 * sizeof(uint16_t));
    m->p2 = malloc((size_t)n2 * sizeof(uint16_t));
    m->w = malloc((size_t)nw * 2 * sizeof(int16_t));
    if (!m->p0 || !m->p1 || !m->p2 || !m->w) return 0;
    for (int i = 0; i < n0; i++) m->p0[i] = MIX_ONE / 2;
    for (int i = 0; i < n1; i++) m->p1[i] = MIX_ONE / 2;
    for (int i = 0; i < n2; i++) m->p2[i] = MIX_ONE / 2;
    for (int i = 0; i < nw; i++) {
        m->w[i * 2] = 256;     /* start on the prefix predictor */
        m->w[i * 2 + 1] = 0;
    }
    return 1;
}
static void model_free(Model *m) {
    free(m->p0); free(m->p1); free(m->p2); free(m->w);
}

static int mix_predict(Model *m, int c0, int c1, int c2, int cw, int *s0, int *s1, int *s2) {
    *s0 = g_stretch[m->p0[c0]];
    *s1 = g_stretch[m->p1[c1]];
    *s2 = g_stretch[m->p2[c2]];
    int w0 = m->w[cw * 2];
    int w1 = m->w[cw * 2 + 1];
    int w2 = 256 - w0 - w1;
    int dot = (w0 * (*s0) + w1 * (*s1) + w2 * (*s2)) >> 8;
    return squash_i(dot);
}

static void mix_update(Model *m, int c0, int c1, int c2, int cw, int s0, int s1, int s2, int pr, int bit) {
    adapt(&m->p0[c0], bit);
    adapt(&m->p1[c1], bit);
    adapt(&m->p2[c2], bit);
    int err = ((bit ? MIX_ONE - 1 : 0) - pr);
    /* Small integer weight update. Keep the third weight implicit. */
    int dw0 = (err * s0) >> 16;
    int dw1 = (err * s1) >> 16;
    int w0 = clampi(m->w[cw * 2] + dw0, 0, 256);
    int w1 = clampi(m->w[cw * 2 + 1] + dw1, 0, 256 - w0);
    m->w[cw * 2] = (int16_t)w0;
    m->w[cw * 2 + 1] = (int16_t)w1;
}

static int act_bucket(const int16_t *p, int w, int h, int x, int y) {
    int L = leftv(p, w, x, y);
    int T = upv(p, w, x, y);
    int NW = at(p, w, h, x - 1, y - 1, L);
    int a = absi(L - T) + absi(L - NW) + absi(T - NW);
    if (a < 2) return 0;
    if (a < 6) return 1;
    if (a < 14) return 2;
    if (a < 30) return 3;
    if (a < 60) return 4;
    if (a < 120) return 5;
    return 6;
}
static int err_bucket(int e) {
    int a = absi(e);
    if (a == 0) return 0;
    if (a == 1) return 1;
    if (a < 4) return 2;
    if (a < 8) return 3;
    if (a < 16) return 4;
    if (a < 32) return 5;
    return 6;
}

/* Context layout for one bit decision.
 * kind: 0 zero-flag, 1 length bit, 2 magnitude bit, 3 sign
 * prefix holds the bits already known for this decision, < 256.
 */
static void bit_ctx(int kind, int bitpos, int prefix, int act, int werr, int nerr,
                    int *c0, int *c1, int *c2, int *cw) {
    int pref = prefix & 255;
    *c0 = ((((kind * 12 + bitpos) * 7 + act) << 8) | pref); /* prefix plus activity */
    *c1 = ((kind * 12 + bitpos) * 7 + werr) * 7 + nerr;
    *c2 = ((kind * 12 + bitpos) * 7 + act) * 7 + werr;
    *cw = (kind * 7 + act) * 7 + nerr;
}

#define N0 (4 * 12 * 7 * 256)
#define N1 (4 * 12 * 7 * 7)
#define N2 (4 * 12 * 7 * 7)
#define NW (4 * 7 * 7)

static void code_bit_enc(Enc *e, Model *m, int kind, int bitpos, int prefix,
                         int act, int werr, int nerr, int bit) {
    int c0, c1, c2, cw, s0, s1, s2;
    bit_ctx(kind, bitpos, prefix, act, werr, nerr, &c0, &c1, &c2, &cw);
    int pr = mix_predict(m, c0, c1, c2, cw, &s0, &s1, &s2);
    /* Encode with the mixed probability, then adapt the inputs and weights.
     * The range coder needs a mutable probability cell. Use a scratch cell
     * holding the mixed value; adaptation of that cell is discarded. */
    uint16_t mixed = (uint16_t)pr;
    enc_bit(e, &mixed, bit);
    mix_update(m, c0, c1, c2, cw, s0, s1, s2, pr, bit);
}
static int code_bit_dec(Dec *d, Model *m, int kind, int bitpos, int prefix,
                        int act, int werr, int nerr) {
    int c0, c1, c2, cw, s0, s1, s2;
    bit_ctx(kind, bitpos, prefix, act, werr, nerr, &c0, &c1, &c2, &cw);
    int pr = mix_predict(m, c0, c1, c2, cw, &s0, &s1, &s2);
    uint16_t mixed = (uint16_t)pr;
    int bit = dec_bit(d, &mixed);
    mix_update(m, c0, c1, c2, cw, s0, s1, s2, pr, bit);
    return bit;
}

static int bit_length(unsigned v) {
    int n = 0;
    while (v) { n++; v >>= 1; }
    return n;
}

static void encode_resid(Enc *e, Model *m, int r, int act, int werr, int nerr) {
    int zero = r == 0;
    code_bit_enc(e, m, 0, 0, 0, act, werr, nerr, zero);
    if (zero) return;
    unsigned mag = (unsigned)absi(r);
    int len = bit_length(mag); /* 1..10 for mag <= 511, chroma can be 1020 */
    if (len > 11) len = 11;
    /* length is 1..11, coded as 4 bits, MSB first, prefix grows */
    int prefix = 0;
    for (int b = 3; b >= 0; b--) {
        int bit = (len >> b) & 1;
        code_bit_enc(e, m, 1, 3 - b, prefix, act, werr, nerr, bit);
        prefix = ((prefix << 1) | bit) & 255;
    }
    prefix = 0;
    for (int b = len - 2; b >= 0; b--) {
        int bit = (int)((mag >> b) & 1);
        code_bit_enc(e, m, 2, (len - 2 - b) & 11, prefix, act, werr, nerr, bit);
        prefix = ((prefix << 1) | bit) & 255;
    }
    code_bit_enc(e, m, 3, 0, prefix, act, werr, nerr, r < 0);
}

static int decode_resid(Dec *d, Model *m, int act, int werr, int nerr, int *out) {
    int zero = code_bit_dec(d, m, 0, 0, 0, act, werr, nerr);
    if (d->bad) return 0;
    if (zero) { *out = 0; return 1; }
    int prefix = 0;
    int len = 0;
    for (int b = 3; b >= 0; b--) {
        int bit = code_bit_dec(d, m, 1, 3 - b, prefix, act, werr, nerr);
        len = (len << 1) | bit;
        prefix = ((prefix << 1) | bit) & 255;
    }
    if (len < 1 || len > 11) return 0;
    unsigned mag = 1u << (len - 1);
    prefix = 0;
    for (int b = len - 2; b >= 0; b--) {
        int bit = code_bit_dec(d, m, 2, (len - 2 - b) & 11, prefix, act, werr, nerr);
        mag |= (unsigned)bit << b;
        prefix = ((prefix << 1) | bit) & 255;
    }
    int neg = code_bit_dec(d, m, 3, 0, prefix, act, werr, nerr);
    if (d->bad) return 0;
    *out = neg ? -(int)mag : (int)mag;
    return 1;
}

uint8_t *hpg_encode_mix(const uint8_t *rgba, int w, int h, int fast, size_t *out_n) {
    (void)fast;
    init_tables();
    int n = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) {
        pl[c] = malloc((size_t)n * 2);
        if (!pl[c]) return NULL;
    }
    for (int i = 0; i < n; i++) {
        int R = rgba[i * 4], G = rgba[i * 4 + 1], B = rgba[i * 4 + 2], A = rgba[i * 4 + 3];
        pl[0][i] = (int16_t)G;
        pl[1][i] = (int16_t)(R - G);
        pl[2][i] = (int16_t)(B - G);
        pl[3][i] = (int16_t)A;
    }
    Enc enc;
    if (!enc_init(&enc)) {
        for (int c = 0; c < 4; c++) free(pl[c]);
        return NULL;
    }
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int ch = order[oi];
        Model m;
        if (!model_init(&m, N0, N1, N2, NW)) {
            free(enc.out);
            for (int c = 0; c < 4; c++) free(pl[c]);
            return NULL;
        }
        int16_t *err = calloc((size_t)n, 2);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int i = y * w + x;
            int pred = med(pl[ch], w, x, y);
            int r = pl[ch][i] - pred;
            int act = act_bucket(pl[ch], w, h, x, y);
            int werr = err_bucket(x ? err[i - 1] : 0);
            int nerr = err_bucket(y ? err[i - w] : 0);
            encode_resid(&enc, &m, r, act, werr, nerr);
            err[i] = (int16_t)clampi(r, -32767, 32767);
        }
        free(err);
        model_free(&m);
    }
    enc_finish(&enc);
    size_t total = 4 + enc.len;
    uint8_t *out = malloc(total);
    if (!out) {
        free(enc.out);
        for (int c = 0; c < 4; c++) free(pl[c]);
        return NULL;
    }
    out[0] = (uint8_t)enc.len;
    out[1] = (uint8_t)(enc.len >> 8);
    out[2] = (uint8_t)(enc.len >> 16);
    out[3] = (uint8_t)(enc.len >> 24);
    memcpy(out + 4, enc.out, enc.len);
    *out_n = total;
    free(enc.out);
    for (int c = 0; c < 4; c++) free(pl[c]);
    return out;
}

int hpg_decode_mix(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    init_tables();
    if (n < 9) return 0;
    uint32_t an = (uint32_t)in[0] | ((uint32_t)in[1] << 8) | ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
    if (4 + an != n) return 0;
    Dec dec;
    if (!dec_init(&dec, in + 4, an)) return 0;
    int npx = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) pl[c] = calloc((size_t)npx, 2);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int ch = order[oi];
        Model m;
        if (!model_init(&m, N0, N1, N2, NW)) goto fail;
        int16_t *err = calloc((size_t)npx, 2);
        if (!err) { model_free(&m); goto fail; }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int i = y * w + x;
            int act = act_bucket(pl[ch], w, h, x, y);
            int werr = err_bucket(x ? err[i - 1] : 0);
            int nerr = err_bucket(y ? err[i - w] : 0);
            int r = 0;
            if (!decode_resid(&dec, &m, act, werr, nerr, &r)) {
                free(err); model_free(&m); goto fail;
            }
            int pred = med(pl[ch], w, x, y);
            int truth = pred + r;
            int lo = (ch == 0 || ch == 3) ? 0 : -255;
            if (truth < lo || truth > 255) {
                free(err); model_free(&m); goto fail;
            }
            pl[ch][i] = (int16_t)truth;
            err[i] = (int16_t)clampi(r, -32767, 32767);
        }
        free(err);
        model_free(&m);
    }
    if (dec.bad) goto fail;
    for (int i = 0; i < npx; i++) {
        int g = pl[0][i], r = pl[1][i] + g, b = pl[2][i] + g, a = pl[3][i];
        if (r < 0 || r > 255 || b < 0 || b > 255 || g < 0 || g > 255 || a < 0 || a > 255) goto fail;
        rgba[i * 4 + 0] = (uint8_t)r;
        rgba[i * 4 + 1] = (uint8_t)g;
        rgba[i * 4 + 2] = (uint8_t)b;
        rgba[i * 4 + 3] = (uint8_t)a;
    }
    for (int c = 0; c < 4; c++) free(pl[c]);
    return 1;
fail:
    for (int c = 0; c < 4; c++) free(pl[c]);
    return 0;
}
