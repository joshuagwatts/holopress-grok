/* Flat, value-set, and photo modes for HoloPress Grok Version.
 *
 * Own implementation. Public HoloPress lab notes described value sets,
 * neighbor-equality coding, and fitted photo prediction. No HoloPress
 * source was copied.
 */
#include "ui_mode.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>

static int absi(int v) { return v < 0 ? -v : v; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static uint32_t pack_px(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void unpack_px(uint32_t k, uint8_t *p) {
    p[0] = (uint8_t)k;
    p[1] = (uint8_t)(k >> 8);
    p[2] = (uint8_t)(k >> 16);
    p[3] = (uint8_t)(k >> 24);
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
static void adapt_bit(uint16_t *p1, int bit) {
    /* p1 is P(bit == 1) in 1/4096 units. Move toward the bit just seen. */
    if (bit) *p1 = (uint16_t)(*p1 + ((4096 - *p1) >> 5));
    else *p1 = (uint16_t)(*p1 - ((*p1) >> 5));
    if (*p1 < 1) *p1 = 1;
    if (*p1 > 4095) *p1 = 4095;
}
static void enc_bit(Enc *e, uint16_t *p1, int bit) {
    uint32_t r = e->range >> 12;
    uint32_t bound = r * (*p1);
    if (bit) {
        e->range = bound;
    } else {
        e->low += bound;
        e->range -= bound;
    }
    adapt_bit(p1, bit);
    while (e->range < (1u << 24)) {
        e->range <<= 8;
        shift_low(e);
    }
}
static int dec_bit(Dec *d, uint16_t *p1) {
    uint32_t r = d->range >> 12;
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
    adapt_bit(p1, bit);
    while (d->range < (1u << 24)) {
        d->range <<= 8;
        uint8_t b = 0;
        if (d->p < d->end) b = *d->p++;
        else d->bad = 1;
        d->code = (d->code << 8) | b;
    }
    return bit;
}

#define NSYM 64
static void freq_init(uint16_t *freq, uint16_t *tot, int nsym) {
    for (int i = 0; i < nsym; i++) freq[i] = 1;
    *tot = (uint16_t)nsym;
}
static void freq_bump_renorm(uint16_t *freq, uint16_t *tot, int nsym) {
    if (*tot < 0x3fff) return;
    uint16_t t = 0;
    for (int i = 0; i < nsym; i++) {
        freq[i] = (uint16_t)((freq[i] >> 1) | 1);
        t = (uint16_t)(t + freq[i]);
    }
    *tot = t;
}
static void enc_sym(Enc *e, uint16_t *freq, uint16_t *tot, int nsym, int sym) {
    uint32_t cum = 0;
    for (int i = 0; i < sym; i++) cum += freq[i];
    uint32_t r = e->range / *tot;
    e->low += (uint64_t)r * cum;
    e->range = freq[sym] * r;
    while (e->range < (1u << 24)) {
        e->range <<= 8;
        shift_low(e);
    }
    freq[sym]++;
    (*tot)++;
    freq_bump_renorm(freq, tot, nsym);
}
static int dec_sym(Dec *d, uint16_t *freq, uint16_t *tot, int nsym) {
    if (!*tot) { d->bad = 1; return 0; }
    uint32_t r = d->range / *tot;
    if (!r) { d->bad = 1; return 0; }
    uint32_t count = d->code / r;
    if (count >= *tot) count = *tot - 1;
    int sym = 0;
    uint32_t cum = 0;
    while (sym + 1 < nsym && cum + freq[sym] <= count) {
        cum += freq[sym];
        sym++;
    }
    d->code -= r * cum;
    d->range = freq[sym] * r;
    while (d->range < (1u << 24)) {
        d->range <<= 8;
        uint8_t b = 0;
        if (d->p < d->end) b = *d->p++;
        else d->bad = 1;
        d->code = (d->code << 8) | b;
    }
    freq[sym]++;
    (*tot)++;
    freq_bump_renorm(freq, tot, nsym);
    return sym;
}

static uint32_t left_px(const uint32_t *p, int w, int x, int y) {
    if (x > 0) return p[y * w + x - 1];
    if (y > 0) return p[(y - 1) * w + x];
    return 0;
}
static uint32_t up_px(const uint32_t *p, int w, int x, int y) {
    if (y > 0) return p[(y - 1) * w + x];
    if (x > 0) return p[y * w + x - 1];
    return 0;
}
static uint32_t neigh_px(const uint32_t *p, int w, int h, int x, int y, int dx, int dy, uint32_t fb) {
    int xx = x + dx, yy = y + dy;
    if (xx < 0 || yy < 0 || xx >= w || yy >= h) return fb;
    return p[yy * w + xx];
}
static int copy_kind(const uint32_t *p, int w, int h, int x, int y, uint32_t cur) {
    uint32_t W = left_px(p, w, x, y);
    uint32_t N = up_px(p, w, x, y);
    uint32_t NW = neigh_px(p, w, h, x, y, -1, -1, W);
    uint32_t NE = neigh_px(p, w, h, x, y, 1, -1, N);
    uint32_t WW = neigh_px(p, w, h, x, y, -2, 0, W);
    uint32_t NN = neigh_px(p, w, h, x, y, 0, -2, N);
    if (cur == W) return 0;
    if (cur == N) return 1;
    if (cur == NW) return 2;
    if (cur == NE) return 3;
    if (cur == WW) return 4;
    if (cur == NN) return 5;
    return -1;
}
static uint32_t copy_pixel(const uint32_t *p, int w, int h, int x, int y, int kind) {
    uint32_t W = left_px(p, w, x, y);
    uint32_t N = up_px(p, w, x, y);
    if (kind == 0) return W;
    if (kind == 1) return N;
    if (kind == 2) return neigh_px(p, w, h, x, y, -1, -1, W);
    if (kind == 3) return neigh_px(p, w, h, x, y, 1, -1, N);
    if (kind == 4) return neigh_px(p, w, h, x, y, -2, 0, W);
    return neigh_px(p, w, h, x, y, 0, -2, N);
}
static int eq_ctx(const uint32_t *p, int w, int h, int x, int y, int prev_copy) {
    uint32_t W = left_px(p, w, x, y);
    uint32_t N = up_px(p, w, x, y);
    uint32_t NW = neigh_px(p, w, h, x, y, -1, -1, W);
    uint32_t NE = neigh_px(p, w, h, x, y, 1, -1, N);
    uint32_t WW = neigh_px(p, w, h, x, y, -2, 0, W);
    uint32_t NN = neigh_px(p, w, h, x, y, 0, -2, N);
    int c = 0;
    if (W == N) c |= 1;
    if (W == NW) c |= 2;
    if (N == NE) c |= 4;
    if (W == WW) c |= 8;
    if (N == NN) c |= 16;
    if (prev_copy) c |= 32;
    return c;
}
static int find_pal(const uint32_t *pal, int n, uint32_t k) {
    for (int i = 0; i < n; i++) if (pal[i] == k) return i;
    return -1;
}

static uint8_t *encode_flat_ex(const uint8_t *rgba, int w, int h, size_t *out_n, int cpal, int mtf_syms) {
    int n = w * h;
    uint32_t *pix = malloc((size_t)n * 4);
    uint32_t *pal = malloc(4096 * 4);
    int *index = malloc((size_t)n * sizeof(int));
    int *mtf = malloc(4096 * sizeof(int));
    if (!pix || !pal || !index || !mtf) {
        free(pix); free(pal); free(index); free(mtf);
        return NULL;
    }
    int np = 0;
    for (int i = 0; i < n; i++) {
        pix[i] = pack_px(rgba + i * 4);
        if (find_pal(pal, np, pix[i]) < 0) {
            if (np >= 4096) {
                free(pix); free(pal); free(index); free(mtf);
                return NULL;
            }
            pal[np++] = pix[i];
        }
    }
    for (int i = 0; i < np; i++)
        for (int j = i + 1; j < np; j++)
            if (pal[j] < pal[i]) { uint32_t t = pal[i]; pal[i] = pal[j]; pal[j] = t; }
    /* Nearest-neighbor palette order. The decoder uses the transmitted order.
     * Compressed-palette mode keeps numeric order so channel deltas stay small. */
    if (!cpal && np > 1) {
        uint8_t *used = calloc((size_t)np, 1);
        uint32_t *ordered = malloc((size_t)np * 4);
        if (!used || !ordered) {
            free(used); free(ordered); free(pix); free(pal); free(index); free(mtf);
            return NULL;
        }
        ordered[0] = pal[0];
        used[0] = 1;
        for (int i = 1; i < np; i++) {
            int best = -1, bestd = 0x7fffffff;
            uint32_t prev = ordered[i - 1];
            int pr = prev & 255, pg = (prev >> 8) & 255, pb = (prev >> 16) & 255, pa = (prev >> 24) & 255;
            for (int j = 0; j < np; j++) {
                if (used[j]) continue;
                int dr = (int)(pal[j] & 255) - pr;
                int dg = (int)((pal[j] >> 8) & 255) - pg;
                int db = (int)((pal[j] >> 16) & 255) - pb;
                int da = (int)((pal[j] >> 24) & 255) - pa;
                int dist = dr * dr + dg * dg + db * db + da * da;
                if (dist < bestd) { bestd = dist; best = j; }
            }
            ordered[i] = pal[best];
            used[best] = 1;
        }
        memcpy(pal, ordered, (size_t)np * 4);
        free(used);
        free(ordered);
    }
    for (int i = 0; i < n; i++) index[i] = find_pal(pal, np, pix[i]);
    for (int i = 0; i < np; i++) mtf[i] = i;

    Enc enc;
    if (!enc_init(&enc)) {
        free(pix); free(pal); free(index); free(mtf);
        return NULL;
    }
    uint16_t tok_f[64][8], tok_t[64];
    uint16_t mtf_f[256], raw0[NSYM], raw1[NSYM];
    uint16_t mtf_t, raw0_t, raw1_t;
    if (mtf_syms < 2 || mtf_syms > 256) {
        free(enc.out); free(pix); free(pal); free(index); free(mtf);
        return NULL;
    }
    for (int c = 0; c < 64; c++) freq_init(tok_f[c], &tok_t[c], 7);
    freq_init(mtf_f, &mtf_t, mtf_syms);
    freq_init(raw0, &raw0_t, NSYM);
    freq_init(raw1, &raw1_t, NSYM);

    int prev_copy = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int i = y * w + x;
        int ctx = eq_ctx(pix, w, h, x, y, prev_copy);
        int kind = copy_kind(pix, w, h, x, y, pix[i]);
        int idx = index[i];
        int rank = 0;
        while (mtf[rank] != idx) rank++;
        if (kind >= 0) {
            double copy_cost = -log((tok_f[ctx][kind] + 0.5) / (tok_t[ctx] + 3.5));
            double lit_cost = -log((tok_f[ctx][6] + 0.5) / (tok_t[ctx] + 3.5));
            if (rank < mtf_syms - 1) lit_cost += -log((mtf_f[rank] + 0.5) / (mtf_t + 3.5));
            else lit_cost += -log((mtf_f[mtf_syms - 1] + 0.5) / (mtf_t + 3.5)) + 12.0;
            if (copy_cost <= lit_cost) {
                enc_sym(&enc, tok_f[ctx], &tok_t[ctx], 7, kind);
                prev_copy = 1;
                continue;
            }
        }
        enc_sym(&enc, tok_f[ctx], &tok_t[ctx], 7, 6);
        prev_copy = 0;
        if (rank < mtf_syms - 1) enc_sym(&enc, mtf_f, &mtf_t, mtf_syms, rank);
        else {
            enc_sym(&enc, mtf_f, &mtf_t, mtf_syms, mtf_syms - 1);
            enc_sym(&enc, raw0, &raw0_t, NSYM, idx & 63);
            enc_sym(&enc, raw1, &raw1_t, NSYM, (idx >> 6) & 63);
        }
        int val = mtf[rank];
        memmove(mtf + 1, mtf, (size_t)rank * sizeof(int));
        mtf[0] = val;
    }
    enc_finish(&enc);

    uint8_t *pal_blob = NULL;
    size_t pal_n = 0;
    if (cpal) {
        size_t raw_n = np > 1 ? (size_t)(np - 1) * 8 : 0;
        uint8_t *raw = malloc(raw_n ? raw_n : 1);
        if (!raw) {
            free(enc.out); free(pix); free(pal); free(index); free(mtf);
            return NULL;
        }
        for (int i = 1; i < np; i++) {
            for (int c = 0; c < 4; c++) {
                int16_t d = (int16_t)((int)((pal[i] >> (8 * c)) & 255) - (int)((pal[i - 1] >> (8 * c)) & 255));
                raw[(size_t)(i - 1) * 8 + (size_t)c * 2] = (uint8_t)((uint16_t)d & 255);
                raw[(size_t)(i - 1) * 8 + (size_t)c * 2 + 1] = (uint8_t)((uint16_t)d >> 8);
            }
        }
        size_t bound = ZSTD_compressBound(raw_n ? raw_n : 1);
        pal_blob = malloc(bound);
        if (!pal_blob) {
            free(raw); free(enc.out); free(pix); free(pal); free(index); free(mtf);
            return NULL;
        }
        pal_n = ZSTD_compress(pal_blob, bound, raw, raw_n, 19);
        free(raw);
        if (ZSTD_isError(pal_n)) {
            free(pal_blob); free(enc.out); free(pix); free(pal); free(index); free(mtf);
            return NULL;
        }
    }
    size_t hdr = cpal ? (size_t)(2 + 4 + 4 + pal_n) : (2 + (size_t)np * 4);
    size_t total = hdr + 4 + enc.len;
    uint8_t *out = malloc(total);
    if (!out) {
        free(pal_blob); free(enc.out); free(pix); free(pal); free(index); free(mtf);
        return NULL;
    }
    out[0] = (uint8_t)(np & 255);
    out[1] = (uint8_t)(np >> 8);
    if (cpal) {
        out[2] = (uint8_t)pal[0];
        out[3] = (uint8_t)(pal[0] >> 8);
        out[4] = (uint8_t)(pal[0] >> 16);
        out[5] = (uint8_t)(pal[0] >> 24);
        out[6] = (uint8_t)pal_n;
        out[7] = (uint8_t)(pal_n >> 8);
        out[8] = (uint8_t)(pal_n >> 16);
        out[9] = (uint8_t)(pal_n >> 24);
        memcpy(out + 10, pal_blob, pal_n);
    } else {
        for (int i = 0; i < np; i++) {
            out[2 + i * 4 + 0] = (uint8_t)pal[i];
            out[2 + i * 4 + 1] = (uint8_t)(pal[i] >> 8);
            out[2 + i * 4 + 2] = (uint8_t)(pal[i] >> 16);
            out[2 + i * 4 + 3] = (uint8_t)(pal[i] >> 24);
        }
    }
    out[hdr + 0] = (uint8_t)enc.len;
    out[hdr + 1] = (uint8_t)(enc.len >> 8);
    out[hdr + 2] = (uint8_t)(enc.len >> 16);
    out[hdr + 3] = (uint8_t)(enc.len >> 24);
    memcpy(out + hdr + 4, enc.out, enc.len);
    *out_n = total;
    free(pal_blob); free(enc.out); free(pix); free(pal); free(index); free(mtf);
    return out;
}

uint8_t *hpg_encode_flat(const uint8_t *rgba, int w, int h, size_t *out_n) {
    return encode_flat_ex(rgba, w, h, out_n, 0, NSYM);
}

uint8_t *hpg_encode_flat_cpal(const uint8_t *rgba, int w, int h, size_t *out_n) {
    return encode_flat_ex(rgba, w, h, out_n, 1, NSYM);
}

uint8_t *hpg_encode_flat_cpal_wide(const uint8_t *rgba, int w, int h, size_t *out_n) {
    return encode_flat_ex(rgba, w, h, out_n, 1, 256);
}

static int decode_flat_ex(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h, int mtf_syms) {
    if (n < 6) return 0;
    int np = in[0] | (in[1] << 8);
    if (np < 1 || np > 4096) return 0;
    size_t hdr = 2 + (size_t)np * 4;
    if (n < hdr + 4) return 0;
    uint32_t pal[4096];
    for (int i = 0; i < np; i++) {
        pal[i] = (uint32_t)in[2 + i * 4] | ((uint32_t)in[3 + i * 4] << 8) |
                 ((uint32_t)in[4 + i * 4] << 16) | ((uint32_t)in[5 + i * 4] << 24);
    }
    uint32_t an = (uint32_t)in[hdr] | ((uint32_t)in[hdr + 1] << 8) |
                  ((uint32_t)in[hdr + 2] << 16) | ((uint32_t)in[hdr + 3] << 24);
    if (hdr + 4 + an != n) return 0;
    Dec dec;
    if (!dec_init(&dec, in + hdr + 4, an)) return 0;
    uint16_t tok_f[64][8], tok_t[64];
    uint16_t mtf_f[256], raw0[NSYM], raw1[NSYM];
    uint16_t mtf_t, raw0_t, raw1_t;
    if (mtf_syms < 2 || mtf_syms > 256) return 0;
    for (int c = 0; c < 64; c++) freq_init(tok_f[c], &tok_t[c], 7);
    freq_init(mtf_f, &mtf_t, mtf_syms);
    freq_init(raw0, &raw0_t, NSYM);
    freq_init(raw1, &raw1_t, NSYM);
    int *mtf = malloc((size_t)np * sizeof(int));
    uint32_t *pix = calloc((size_t)w * h, 4);
    if (!mtf || !pix) { free(mtf); free(pix); return 0; }
    for (int i = 0; i < np; i++) mtf[i] = i;
    int prev_copy = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int i = y * w + x;
        int ctx = eq_ctx(pix, w, h, x, y, prev_copy);
        int tok = dec_sym(&dec, tok_f[ctx], &tok_t[ctx], 7);
        if (dec.bad || tok < 0 || tok > 6) { free(mtf); free(pix); return 0; }
        if (tok < 6) {
            pix[i] = copy_pixel(pix, w, h, x, y, tok);
            prev_copy = 1;
        } else {
            prev_copy = 0;
            int rank = dec_sym(&dec, mtf_f, &mtf_t, mtf_syms);
            int idx;
            if (rank < mtf_syms - 1) {
                if (rank >= np) { free(mtf); free(pix); return 0; }
                idx = mtf[rank];
            } else {
                int lo = dec_sym(&dec, raw0, &raw0_t, NSYM);
                int hi = dec_sym(&dec, raw1, &raw1_t, NSYM);
                idx = lo | (hi << 6);
                if (dec.bad || idx < 0 || idx >= np) { free(mtf); free(pix); return 0; }
                rank = 0;
                while (rank < np && mtf[rank] != idx) rank++;
                if (rank >= np) { free(mtf); free(pix); return 0; }
            }
            pix[i] = pal[idx];
            int val = mtf[rank];
            memmove(mtf + 1, mtf, (size_t)rank * sizeof(int));
            mtf[0] = val;
        }
        unpack_px(pix[i], rgba + i * 4);
    }
    int ok = !dec.bad;
    free(mtf); free(pix);
    return ok;
}

int hpg_decode_flat(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    return decode_flat_ex(in, n, rgba, w, h, NSYM);
}

int hpg_decode_flat_wide(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    return decode_flat_ex(in, n, rgba, w, h, 256);
}

static int decode_flat_cpal_ex(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h, int wide) {
    if (n < 14) return 0;
    int np = in[0] | (in[1] << 8);
    if (np < 1 || np > 4096) return 0;
    uint32_t pal_n = (uint32_t)in[6] | ((uint32_t)in[7] << 8) | ((uint32_t)in[8] << 16) | ((uint32_t)in[9] << 24);
    if (10 + pal_n + 4 > n) return 0;
    size_t raw_n = np > 1 ? (size_t)(np - 1) * 8 : 0;
    uint8_t *raw = malloc(raw_n ? raw_n : 1);
    uint32_t *pal = malloc((size_t)np * 4);
    if (!raw || !pal) { free(raw); free(pal); return 0; }
    if (raw_n) {
        size_t got = ZSTD_decompress(raw, raw_n, in + 10, pal_n);
        if (ZSTD_isError(got) || got != raw_n) { free(raw); free(pal); return 0; }
    }
    pal[0] = (uint32_t)in[2] | ((uint32_t)in[3] << 8) | ((uint32_t)in[4] << 16) | ((uint32_t)in[5] << 24);
    for (int i = 1; i < np; i++) {
        uint32_t prev = pal[i - 1];
        uint32_t cur = 0;
        for (int c = 0; c < 4; c++) {
            int d = (int)raw[(size_t)(i - 1) * 8 + (size_t)c * 2] |
                    ((int)raw[(size_t)(i - 1) * 8 + (size_t)c * 2 + 1] << 8);
            if (d >= 32768) d -= 65536;
            int v = (int)((prev >> (8 * c)) & 255) + d;
            if (v < 0 || v > 255) { free(raw); free(pal); return 0; }
            cur |= (uint32_t)v << (8 * c);
        }
        pal[i] = cur;
    }
    free(raw);
    size_t tok_off = 10 + pal_n;
    size_t raw_pal = 2 + (size_t)np * 4;
    size_t rebuilt_n = raw_pal + (n - tok_off);
    uint8_t *rebuilt = malloc(rebuilt_n);
    if (!rebuilt) { free(pal); return 0; }
    rebuilt[0] = in[0];
    rebuilt[1] = in[1];
    for (int i = 0; i < np; i++) {
        rebuilt[2 + i * 4 + 0] = (uint8_t)pal[i];
        rebuilt[2 + i * 4 + 1] = (uint8_t)(pal[i] >> 8);
        rebuilt[2 + i * 4 + 2] = (uint8_t)(pal[i] >> 16);
        rebuilt[2 + i * 4 + 3] = (uint8_t)(pal[i] >> 24);
    }
    memcpy(rebuilt + raw_pal, in + tok_off, n - tok_off);
    int ok = wide ? hpg_decode_flat_wide(rebuilt, rebuilt_n, rgba, w, h)
                  : hpg_decode_flat(rebuilt, rebuilt_n, rgba, w, h);
    free(rebuilt);
    free(pal);
    return ok;
}

int hpg_decode_flat_cpal(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    return decode_flat_cpal_ex(in, n, rgba, w, h, 0);
}

int hpg_decode_flat_cpal_wide(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    return decode_flat_cpal_ex(in, n, rgba, w, h, 1);
}

/* ---------- value sets ---------- */

#define VSET_MAX 32

typedef struct {
    int16_t v[VSET_MAX];
    uint8_t n;
} VSet;

static int vset_find(const VSet *s, int16_t v) {
    for (int i = 0; i < s->n; i++) if (s->v[i] == v) return i;
    return -1;
}
static void vset_add(VSet *s, int16_t v) {
    int at = vset_find(s, v);
    if (at == 0) return;
    if (at > 0) {
        int16_t t = s->v[at];
        memmove(s->v + 1, s->v, (size_t)at * sizeof(int16_t));
        s->v[0] = t;
        return;
    }
    if (s->n < VSET_MAX) s->n++;
    memmove(s->v + 1, s->v, (size_t)(s->n - 1) * sizeof(int16_t));
    s->v[0] = v;
}

static int16_t plane_at(const int16_t *p, int w, int h, int x, int y, int fb) {
    if (x < 0 || y < 0 || x >= w || y >= h) return (int16_t)fb;
    return p[y * w + x];
}
static int plane_left(const int16_t *p, int w, int x, int y) {
    if (x > 0) return p[y * w + x - 1];
    if (y > 0) return p[(y - 1) * w + x];
    return 0;
}
static int plane_up(const int16_t *p, int w, int x, int y) {
    if (y > 0) return p[(y - 1) * w + x];
    if (x > 0) return p[y * w + x - 1];
    return 0;
}
static int plane_med(const int16_t *p, int w, int h, int x, int y) {
    int L = plane_left(p, w, x, y), T = plane_up(p, w, x, y);
    int TL = (x && y) ? p[(y - 1) * w + x - 1] : (x ? L : T);
    int mn = L < T ? L : T, mx = L > T ? L : T;
    if (TL >= mx) return mn;
    if (TL <= mn) return mx;
    return L + T - TL;
}

static void split_order(const uint8_t *rgba, int n, int order, int16_t *pl[4]) {
    for (int i = 0; i < n; i++) {
        int R = rgba[i * 4], G = rgba[i * 4 + 1], B = rgba[i * 4 + 2], A = rgba[i * 4 + 3];
        if (order == 0) {
            pl[0][i] = (int16_t)G;
            pl[1][i] = (int16_t)(R - G);
            pl[2][i] = (int16_t)(B - G);
            pl[3][i] = (int16_t)A;
        } else {
            pl[0][i] = (int16_t)A;
            pl[1][i] = (int16_t)G;
            pl[2][i] = (int16_t)R;
            pl[3][i] = (int16_t)B;
        }
    }
}
static int key_of(int order, int oi, const int16_t *prev_plane, const int16_t *green, int i) {
    if (oi == 0) return 0;
    /* Subtract-green chroma is keyed by the already coded green plane. */
    if (order == 0 && oi >= 2) return green[i];
    int v = prev_plane[i];
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return v;
}
static int key_count(int oi) {
    return oi == 0 ? 1 : 256;
}

static uint8_t *encode_vset_cfg(const uint8_t *rgba, int w, int h, int order, size_t *out_n) {
    int n = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) pl[c] = malloc((size_t)n * 2);
    split_order(rgba, n, order, pl);
    Enc enc;
    if (!enc_init(&enc)) {
        for (int c = 0; c < 4; c++) free(pl[c]);
        return NULL;
    }
    int seq[4] = {3, 0, 1, 2};
    if (order == 1) { seq[0] = 0; seq[1] = 1; seq[2] = 2; seq[3] = 3; }

    for (int oi = 0; oi < 4; oi++) {
        int ch = seq[oi];
        int nk = key_count(oi);
        VSet *sets = calloc((size_t)nk, sizeof(VSet));
        uint16_t *hit = malloc((size_t)nk * sizeof(uint16_t));
        uint16_t idx_f[VSET_MAX], idx_t;
        uint16_t res_f[NSYM], res_t;
        freq_init(idx_f, &idx_t, VSET_MAX);
        freq_init(res_f, &res_t, NSYM);
        for (int k = 0; k < nk; k++) hit[k] = 2048;
        const int16_t *prevp = oi ? pl[seq[oi - 1]] : NULL;
        const int16_t *green = order == 0 ? pl[0] : NULL;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int i = y * w + x;
            int key = key_of(order, oi, prevp, green, i);
            if (key < 0) key = 0;
            if (key >= nk) key = nk - 1;
            int16_t cur = pl[ch][i];
            int at = vset_find(&sets[key], cur);
            if (at >= 0 && sets[key].n > 0) {
                enc_bit(&enc, &hit[key], 1);
                enc_sym(&enc, idx_f, &idx_t, VSET_MAX, at);
            } else {
                enc_bit(&enc, &hit[key], 0);
                int pred = plane_med(pl[ch], w, h, x, y);
                int r = cur - pred;
                unsigned zz = r >= 0 ? (unsigned)r * 2u : (unsigned)(-r) * 2u - 1u;
                if (zz < NSYM - 1) enc_sym(&enc, res_f, &res_t, NSYM, (int)zz);
                else {
                    enc_sym(&enc, res_f, &res_t, NSYM, NSYM - 1);
                    /* 10 extra bits cover zigzag up to 1023, enough for +/-511. */
                    for (int b = 9; b >= 0; b--) {
                        uint16_t p = 2048;
                        enc_bit(&enc, &p, (int)((zz >> b) & 1));
                    }
                }
            }
            vset_add(&sets[key], cur);
        }
        free(sets); free(hit);
    }
    enc_finish(&enc);
    size_t total = 1 + 4 + enc.len;
    uint8_t *out = malloc(total);
    out[0] = (uint8_t)order;
    out[1] = (uint8_t)enc.len;
    out[2] = (uint8_t)(enc.len >> 8);
    out[3] = (uint8_t)(enc.len >> 16);
    out[4] = (uint8_t)(enc.len >> 24);
    memcpy(out + 5, enc.out, enc.len);
    *out_n = total;
    free(enc.out);
    for (int c = 0; c < 4; c++) free(pl[c]);
    return out;
}

uint8_t *hpg_encode_vset(const uint8_t *rgba, int w, int h, int fast, size_t *out_n) {
    size_t n0 = 0, n1 = 0;
    uint8_t *a = encode_vset_cfg(rgba, w, h, 0, &n0);
    uint8_t *best = a;
    size_t best_n = n0;
    if (!fast) {
        uint8_t *b = encode_vset_cfg(rgba, w, h, 1, &n1);
        if (b && (!best || n1 < best_n)) {
            free(best);
            best = b;
            best_n = n1;
        } else free(b);
    }
    *out_n = best_n;
    return best;
}

int hpg_decode_vset(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    if (n < 6) return 0;
    int order = in[0];
    if (order < 0 || order > 1) return 0;
    uint32_t an = (uint32_t)in[1] | ((uint32_t)in[2] << 8) | ((uint32_t)in[3] << 16) | ((uint32_t)in[4] << 24);
    if (5 + an != n) return 0;
    Dec dec;
    if (!dec_init(&dec, in + 5, an)) return 0;
    int npx = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) pl[c] = calloc((size_t)npx, 2);
    int seq[4] = {3, 0, 1, 2};
    if (order == 1) { seq[0] = 0; seq[1] = 1; seq[2] = 2; seq[3] = 3; }
    for (int oi = 0; oi < 4; oi++) {
        int ch = seq[oi];
        int nk = key_count(oi);
        VSet *sets = calloc((size_t)nk, sizeof(VSet));
        uint16_t *hit = malloc((size_t)nk * sizeof(uint16_t));
        uint16_t idx_f[VSET_MAX], idx_t;
        uint16_t res_f[NSYM], res_t;
        freq_init(idx_f, &idx_t, VSET_MAX);
        freq_init(res_f, &res_t, NSYM);
        for (int k = 0; k < nk; k++) hit[k] = 2048;
        const int16_t *prevp = oi ? pl[seq[oi - 1]] : NULL;
        const int16_t *green = order == 0 ? pl[0] : NULL;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int i = y * w + x;
            int key = key_of(order, oi, prevp, green, i);
            if (key < 0) key = 0;
            if (key >= nk) key = nk - 1;
            int16_t cur;
            if (dec_bit(&dec, &hit[key])) {
                int at = dec_sym(&dec, idx_f, &idx_t, VSET_MAX);
                if (dec.bad || at < 0 || at >= sets[key].n) {
                    free(sets); free(hit);
                    goto vset_fail;
                }
                cur = sets[key].v[at];
            } else {
                int zz = dec_sym(&dec, res_f, &res_t, NSYM);
                if (zz == NSYM - 1) {
                    zz = 0;
                    for (int b = 9; b >= 0; b--) {
                        uint16_t p = 2048;
                        zz = (zz << 1) | dec_bit(&dec, &p);
                    }
                }
                int r = (zz & 1) ? -(int)((zz + 1) >> 1) : (zz >> 1);
                int pred = plane_med(pl[ch], w, h, x, y);
                cur = (int16_t)(pred + r);
            }
            if (dec.bad) { free(sets); free(hit); goto vset_fail; }
            pl[ch][i] = cur;
            vset_add(&sets[key], cur);
        }
        free(sets); free(hit);
    }
    if (dec.bad) goto vset_fail;
    for (int i = 0; i < npx; i++) {
        int r, g, b, a;
        if (order == 0) {
            g = pl[0][i];
            r = pl[1][i] + g;
            b = pl[2][i] + g;
            a = pl[3][i];
        } else {
            a = pl[0][i];
            g = pl[1][i];
            r = pl[2][i];
            b = pl[3][i];
        }
        if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255 || a < 0 || a > 255) goto vset_fail;
        rgba[i * 4 + 0] = (uint8_t)r;
        rgba[i * 4 + 1] = (uint8_t)g;
        rgba[i * 4 + 2] = (uint8_t)b;
        rgba[i * 4 + 3] = (uint8_t)a;
    }
    for (int c = 0; c < 4; c++) free(pl[c]);
    return 1;
vset_fail:
    for (int c = 0; c < 4; c++) free(pl[c]);
    return 0;
}

/* ---------- photo: median plus fitted correction ---------- */

#define NREG 8
#define NFEAT 8

static int photo_feat(const int16_t *p, int w, int h, int x, int y, int prev, int16_t *f) {
    int L = plane_left(p, w, x, y);
    int T = plane_up(p, w, x, y);
    int NW = plane_at(p, w, h, x - 1, y - 1, L);
    int NE = plane_at(p, w, h, x + 1, y - 1, T);
    int WW = plane_at(p, w, h, x - 2, y, L);
    int NN = plane_at(p, w, h, x, y - 2, T);
    int med = plane_med(p, w, h, x, y);
    f[0] = (int16_t)(L - med);
    f[1] = (int16_t)(T - med);
    f[2] = (int16_t)(NW - med);
    f[3] = (int16_t)(NE - med);
    f[4] = (int16_t)(WW - L);
    f[5] = (int16_t)(NN - T);
    f[6] = (int16_t)prev;
    f[7] = (int16_t)(L - T);
    int act = absi(L - T) + absi(L - NW) + absi(T - NW);
    int reg = 0;
    if (act > 4) reg++;
    if (act > 12) reg++;
    if (act > 28) reg++;
    if (act > 56) reg++;
    if (act > 100) reg++;
    if (act > 180) reg++;
    if (reg > NREG - 1) reg = NREG - 1;
    return reg;
}

static int apply_corr(const int16_t *wt, const int16_t *f) {
    int s = 0;
    for (int i = 0; i < NFEAT; i++) s += (int)wt[i] * (int)f[i];
    return s >> 8;
}

/* Ridge least squares, integer normal equations, weights stored Q8. */
static void fit_regime(const int16_t *feat, const int16_t *resid, const uint8_t *reg, int n, int want, int16_t *wt) {
    double A[NFEAT][NFEAT];
    double b[NFEAT];
    memset(A, 0, sizeof A);
    memset(b, 0, sizeof b);
    int used = 0;
    int step = n > 200000 ? n / 200000 : 1;
    for (int i = 0; i < n; i += step) {
        if (reg[i] != want) continue;
        used++;
        for (int r = 0; r < NFEAT; r++) {
            b[r] += (double)feat[i * NFEAT + r] * (double)resid[i];
            for (int c = 0; c < NFEAT; c++)
                A[r][c] += (double)feat[i * NFEAT + r] * (double)feat[i * NFEAT + c];
        }
    }
    for (int i = 0; i < NFEAT; i++) A[i][i] += 8.0;
    if (used < 32) {
        memset(wt, 0, NFEAT * sizeof(int16_t));
        return;
    }
    /* Gaussian elimination */
    for (int col = 0; col < NFEAT; col++) {
        int piv = col;
        for (int r = col + 1; r < NFEAT; r++) if (fabs(A[r][col]) > fabs(A[piv][col])) piv = r;
        if (piv != col) {
            for (int c = 0; c < NFEAT; c++) { double t = A[col][c]; A[col][c] = A[piv][c]; A[piv][c] = t; }
            double t = b[col]; b[col] = b[piv]; b[piv] = t;
        }
        double diag = A[col][col];
        if (diag < 1e-9 && diag > -1e-9) { memset(wt, 0, NFEAT * sizeof(int16_t)); return; }
        for (int r = col + 1; r < NFEAT; r++) {
            double f = A[r][col] / diag;
            b[r] -= f * b[col];
            for (int c = col; c < NFEAT; c++) A[r][c] -= f * A[col][c];
        }
    }
    double x[NFEAT];
    for (int i = NFEAT - 1; i >= 0; i--) {
        double s = b[i];
        for (int c = i + 1; c < NFEAT; c++) s -= A[i][c] * x[c];
        x[i] = s / A[i][i];
    }
    for (int i = 0; i < NFEAT; i++) {
        int q = (int)(x[i] * 256.0 + (x[i] >= 0 ? 0.5 : -0.5));
        wt[i] = (int16_t)clampi(q, -2048, 2048);
    }
}

uint8_t *hpg_encode_photo(const uint8_t *rgba, int w, int h, int fast, size_t *out_n) {
    (void)fast;
    int n = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) pl[c] = malloc((size_t)n * 2);
    for (int i = 0; i < n; i++) {
        int R = rgba[i * 4], G = rgba[i * 4 + 1], B = rgba[i * 4 + 2], A = rgba[i * 4 + 3];
        pl[0][i] = (int16_t)G;
        pl[1][i] = (int16_t)(R - G);
        pl[2][i] = (int16_t)(B - G);
        pl[3][i] = (int16_t)A;
    }
    int16_t weights[4][NREG][NFEAT];
    memset(weights, 0, sizeof weights);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int ch = order[oi];
        int16_t *feat = malloc((size_t)n * NFEAT * 2);
        int16_t *resid = malloc((size_t)n * 2);
        uint8_t *reg = malloc((size_t)n);
        int prev = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int i = y * w + x;
            int16_t f[NFEAT];
            reg[i] = (uint8_t)photo_feat(pl[ch], w, h, x, y, prev, f);
            memcpy(feat + i * NFEAT, f, sizeof f);
            int med = plane_med(pl[ch], w, h, x, y);
            resid[i] = (int16_t)(pl[ch][i] - med);
            prev = resid[i];
        }
        for (int r = 0; r < NREG; r++) fit_regime(feat, resid, reg, n, r, weights[ch][r]);
        free(feat); free(resid); free(reg);
    }

    Enc enc;
    if (!enc_init(&enc)) {
        for (int c = 0; c < 4; c++) free(pl[c]);
        return NULL;
    }
    for (int oi = 0; oi < 4; oi++) {
        int ch = order[oi];
        uint16_t res_f[NREG][NSYM], res_t[NREG];
        for (int r = 0; r < NREG; r++) freq_init(res_f[r], &res_t[r], NSYM);
        int prev = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int16_t f[NFEAT];
            int reg = photo_feat(pl[ch], w, h, x, y, prev, f);
            int med = plane_med(pl[ch], w, h, x, y);
            int pred = med + apply_corr(weights[ch][reg], f);
            int lo = (ch == 0 || ch == 3) ? 0 : -255;
            pred = clampi(pred, lo, 255);
            int r = pl[ch][y * w + x] - pred;
            unsigned zz = r >= 0 ? (unsigned)r * 2u : (unsigned)(-r) * 2u - 1u;
            if (zz < NSYM - 1) enc_sym(&enc, res_f[reg], &res_t[reg], NSYM, (int)zz);
            else {
                enc_sym(&enc, res_f[reg], &res_t[reg], NSYM, NSYM - 1);
                for (int b = 9; b >= 0; b--) {
                    uint16_t p = 2048;
                    enc_bit(&enc, &p, (int)((zz >> b) & 1));
                }
            }
            prev = r;
        }
    }
    enc_finish(&enc);
    size_t wbytes = (size_t)4 * NREG * NFEAT * 2;
    size_t total = wbytes + 4 + enc.len;
    uint8_t *out = malloc(total);
    size_t p = 0;
    for (int ch = 0; ch < 4; ch++) for (int r = 0; r < NREG; r++) for (int k = 0; k < NFEAT; k++) {
        int16_t v = weights[ch][r][k];
        out[p++] = (uint8_t)v;
        out[p++] = (uint8_t)((uint16_t)v >> 8);
    }
    out[p++] = (uint8_t)enc.len;
    out[p++] = (uint8_t)(enc.len >> 8);
    out[p++] = (uint8_t)(enc.len >> 16);
    out[p++] = (uint8_t)(enc.len >> 24);
    memcpy(out + p, enc.out, enc.len);
    *out_n = total;
    free(enc.out);
    for (int c = 0; c < 4; c++) free(pl[c]);
    return out;
}

int hpg_decode_photo(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    size_t wbytes = (size_t)4 * NREG * NFEAT * 2;
    if (n < wbytes + 4) return 0;
    int16_t weights[4][NREG][NFEAT];
    size_t p = 0;
    for (int ch = 0; ch < 4; ch++) for (int r = 0; r < NREG; r++) for (int k = 0; k < NFEAT; k++) {
        weights[ch][r][k] = (int16_t)(in[p] | (in[p + 1] << 8));
        p += 2;
    }
    uint32_t an = (uint32_t)in[p] | ((uint32_t)in[p + 1] << 8) | ((uint32_t)in[p + 2] << 16) | ((uint32_t)in[p + 3] << 24);
    p += 4;
    if (p + an != n) return 0;
    Dec dec;
    if (!dec_init(&dec, in + p, an)) return 0;
    int npx = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) pl[c] = calloc((size_t)npx, 2);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int ch = order[oi];
        uint16_t res_f[NREG][NSYM], res_t[NREG];
        for (int r = 0; r < NREG; r++) freq_init(res_f[r], &res_t[r], NSYM);
        int prev = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int16_t f[NFEAT];
            int reg = photo_feat(pl[ch], w, h, x, y, prev, f);
            int med = plane_med(pl[ch], w, h, x, y);
            int pred = med + apply_corr(weights[ch][reg], f);
            int lo = (ch == 0 || ch == 3) ? 0 : -255;
            pred = clampi(pred, lo, 255);
            int zz = dec_sym(&dec, res_f[reg], &res_t[reg], NSYM);
            if (zz == NSYM - 1) {
                zz = 0;
                for (int b = 9; b >= 0; b--) {
                    uint16_t pb = 2048;
                    zz = (zz << 1) | dec_bit(&dec, &pb);
                }
            }
            if (dec.bad) goto photo_fail;
            int r = (zz & 1) ? -(int)((zz + 1) >> 1) : (zz >> 1);
            int truth = pred + r;
            if (truth < lo || truth > 255) goto photo_fail;
            pl[ch][y * w + x] = (int16_t)truth;
            prev = r;
        }
    }
    if (dec.bad) goto photo_fail;
    for (int i = 0; i < npx; i++) {
        int g = pl[0][i], r = pl[1][i] + g, b = pl[2][i] + g, a = pl[3][i];
        if (r < 0 || r > 255 || b < 0 || b > 255 || g < 0 || g > 255 || a < 0 || a > 255) goto photo_fail;
        rgba[i * 4 + 0] = (uint8_t)r;
        rgba[i * 4 + 1] = (uint8_t)g;
        rgba[i * 4 + 2] = (uint8_t)b;
        rgba[i * 4 + 3] = (uint8_t)a;
    }
    for (int c = 0; c < 4; c++) free(pl[c]);
    return 1;
photo_fail:
    for (int c = 0; c < 4; c++) free(pl[c]);
    return 0;
}
