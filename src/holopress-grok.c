/* HoloPress Grok Version — independent lossless RGBA image codec.
 *
 * Written from scratch for the HoloPress head-to-head. Not a port of
 * HoloPress, JPEG XL, WebP, PNG, or any other image codec.
 *
 * Linked libraries (general-purpose only):
 *   - libzstd  (entropy / residual packing; same class of dependency HoloPress uses)
 *   - libpng   (PNG container I/O only; pixels are coded by this file)
 *
 * Format GPX1, little-endian. Every table needed to decode is inside the file.
 */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <png.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>
#include "tree_mode.h"
#include "tree_prev.h"
#include "ui_mode.h"
#include "mix_mode.h"

#define HPG_MAGIC "GPX1"
#define HPG_MAX_DIM 16384
#define HPG_RANS_BITS 12
#define HPG_RANS_M (1u << HPG_RANS_BITS)
#define HPG_RANS_L (1u << 23)
#define HPG_MAX_CTX 768
#define HPG_TILE 16

enum {
    MODE_STORE = 0,
    MODE_PALETTE = 1,
    MODE_ZSTD = 2,
    MODE_TILE = 3,
    MODE_WP = 4,
    MODE_LZ = 5,
    MODE_ARI = 6,
    MODE_ARI_TILE = 7,
    MODE_RGB = 8,
    MODE_JLS = 9,
    MODE_TREE = 10,
    MODE_FLAT = 11,
    MODE_VSET = 12,
    MODE_PHOTO = 13,
    MODE_MIX = 14,
    MODE_FLAT_CPAL = 15,
    MODE_TREE_PREV = 16,
    MODE_SPLIT = 17,
    MODE_FLAT_WIDE = 18
};

enum { XF_NONE = 0, XF_SG = 1, XF_YCOCG = 2 };

static int g_fast = 0;
static int g_verbose = 0;
static int g_split_depth = 0;

static void die(const char *msg) {
    fprintf(stderr, "holopress-grok: %s\n", msg);
    exit(1);
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) die("out of memory");
    return p;
}

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n ? n : 1);
    if (!q) die("out of memory");
    return q;
}

static uint8_t *xdup(const uint8_t *s, size_t n) {
    uint8_t *p = xmalloc(n);
    memcpy(p, s, n);
    return p;
}

static int clampi(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int absi(int v) { return v < 0 ? -v : v; }

static uint32_t crc32_bytes(const uint8_t *p, size_t n) {
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xedb88320u & (uint32_t)-(int)(c & 1));
    }
    return ~c;
}

static void wr_u16(uint8_t **p, uint16_t v) {
    (*p)[0] = (uint8_t)v;
    (*p)[1] = (uint8_t)(v >> 8);
    *p += 2;
}
static void wr_u32(uint8_t **p, uint32_t v) {
    (*p)[0] = (uint8_t)v;
    (*p)[1] = (uint8_t)(v >> 8);
    (*p)[2] = (uint8_t)(v >> 16);
    (*p)[3] = (uint8_t)(v >> 24);
    *p += 4;
}
static uint16_t rd_u16(const uint8_t **p, const uint8_t *end, int *ok) {
    if (*p + 2 > end) { *ok = 0; return 0; }
    uint16_t v = (uint16_t)((*p)[0] | ((*p)[1] << 8));
    *p += 2;
    return v;
}
static uint32_t rd_u32(const uint8_t **p, const uint8_t *end, int *ok) {
    if (*p + 4 > end) { *ok = 0; return 0; }
    uint32_t v = (uint32_t)(*p)[0] | ((uint32_t)(*p)[1] << 8) |
                 ((uint32_t)(*p)[2] << 16) | ((uint32_t)(*p)[3] << 24);
    *p += 4;
    return v;
}

/* ---------- PNG I/O (container only) ---------- */

static int load_png_rgba(const char *path, uint8_t **out, int *w, int *h) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info) { fclose(fp); return 0; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return 0;
    }
    png_init_io(png, fp);
    png_read_info(png, info);
    png_uint_32 ww = png_get_image_width(png, info);
    png_uint_32 hh = png_get_image_height(png, info);
    int depth = png_get_bit_depth(png, info);
    int ctype = png_get_color_type(png, info);
    if (depth == 16) png_set_strip_16(png);
    if (ctype == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ctype == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ctype == PNG_COLOR_TYPE_RGB || ctype == PNG_COLOR_TYPE_GRAY ||
        ctype == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xff, PNG_FILLER_AFTER);
    if (ctype == PNG_COLOR_TYPE_GRAY || ctype == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    png_read_update_info(png, info);
    if (ww == 0 || hh == 0 || ww > HPG_MAX_DIM || hh > HPG_MAX_DIM) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return 0;
    }
    size_t rowb = png_get_rowbytes(png, info);
    uint8_t *img = xmalloc((size_t)ww * hh * 4);
    png_bytep *rows = xmalloc(sizeof(png_bytep) * hh);
    uint8_t *tmp = NULL;
    if (rowb == (size_t)ww * 4) {
        for (png_uint_32 y = 0; y < hh; y++) rows[y] = img + (size_t)y * ww * 4;
        png_read_image(png, rows);
    } else {
        tmp = xmalloc(rowb * hh);
        for (png_uint_32 y = 0; y < hh; y++) rows[y] = tmp + (size_t)y * rowb;
        png_read_image(png, rows);
        for (png_uint_32 y = 0; y < hh; y++)
            memcpy(img + (size_t)y * ww * 4, rows[y], (size_t)ww * 4);
        free(tmp);
    }
    png_read_end(png, NULL);
    png_destroy_read_struct(&png, &info, NULL);
    free(rows);
    fclose(fp);
    *out = img;
    *w = (int)ww;
    *h = (int)hh;
    return 1;
}

static int save_png_rgba(const char *path, const uint8_t *img, int w, int h) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!png || !info) { fclose(fp); return 0; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return 0;
    }
    png_init_io(png, fp);
    png_set_IHDR(png, info, (png_uint_32)w, (png_uint_32)h, 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    png_bytep *rows = xmalloc(sizeof(png_bytep) * (size_t)h);
    for (int y = 0; y < h; y++) rows[y] = (png_bytep)(img + (size_t)y * w * 4);
    png_write_image(png, rows);
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    free(rows);
    fclose(fp);
    return 1;
}

static int read_all_stdin(uint8_t **out, size_t *n) {
    size_t cap = 1 << 20, len = 0;
    uint8_t *buf = xmalloc(cap);
    for (;;) {
        if (len == cap) {
            cap *= 2;
            buf = xrealloc(buf, cap);
        }
        size_t r = fread(buf + len, 1, cap - len, stdin);
        len += r;
        if (r == 0) break;
    }
    *out = buf;
    *n = len;
    return 1;
}

/* ---------- color transforms (fully reversible, 8-bit modular or YCoCg-R) ---------- */

static void apply_xform(uint8_t *img, int n, int xf) {
    if (xf == XF_NONE) return;
    for (int i = 0; i < n; i++) {
        uint8_t *p = img + i * 4;
        int r = p[0], g = p[1], b = p[2];
        if (xf == XF_SG) {
            p[0] = (uint8_t)((r - g) & 255);
            p[2] = (uint8_t)((b - g) & 255);
        } else if (xf == XF_YCOCG) {
            int co = r - b;
            int t = b + (co >> 1);
            int cg = g - t;
            int y = t + (cg >> 1);
            p[0] = (uint8_t)(y & 255);
            p[1] = (uint8_t)((co + 256) & 511); /* stored later as two planes if needed */
            /* Keep 8-bit modular packing: Co/Cg stored as low 8 bits; high bit plane separate.
               Simpler path used below: we do NOT use this 8-bit store. */
            (void)cg;
            p[0] = (uint8_t)r;
            p[1] = (uint8_t)g;
            p[2] = (uint8_t)b;
        }
    }
}

/* YCoCg-R needs 9-bit chroma. We keep planes as int16. */
typedef struct {
    int w, h, n;
    int16_t *p[4]; /* Y/R, Co/G, Cg/B, A  depending on xf; always 4 planes */
    int lo[4], hi[4];
} Planes;

static void planes_free(Planes *pl) {
    for (int c = 0; c < 4; c++) free(pl->p[c]);
}

static void rgba_to_planes(const uint8_t *rgba, int w, int h, int xf, Planes *pl) {
    pl->w = w; pl->h = h; pl->n = w * h;
    for (int c = 0; c < 4; c++) pl->p[c] = xmalloc(sizeof(int16_t) * (size_t)pl->n);
    for (int i = 0; i < pl->n; i++) {
        int r = rgba[i * 4 + 0], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2], a = rgba[i * 4 + 3];
        int c0, c1, c2;
        if (xf == XF_SG) {
            c0 = g;
            c1 = (r - g) & 255;
            c2 = (b - g) & 255;
            pl->lo[0] = 0; pl->hi[0] = 255;
            pl->lo[1] = 0; pl->hi[1] = 255;
            pl->lo[2] = 0; pl->hi[2] = 255;
        } else if (xf == XF_YCOCG) {
            int co = r - b;
            int t = b + (co >> 1);
            int cg = g - t;
            int y = t + (cg >> 1);
            c0 = y; c1 = co; c2 = cg;
            pl->lo[0] = 0; pl->hi[0] = 255;
            pl->lo[1] = -255; pl->hi[1] = 255;
            pl->lo[2] = -255; pl->hi[2] = 255;
        } else {
            c0 = r; c1 = g; c2 = b;
            pl->lo[0] = 0; pl->hi[0] = 255;
            pl->lo[1] = 0; pl->hi[1] = 255;
            pl->lo[2] = 0; pl->hi[2] = 255;
        }
        pl->p[0][i] = (int16_t)c0;
        pl->p[1][i] = (int16_t)c1;
        pl->p[2][i] = (int16_t)c2;
        pl->p[3][i] = (int16_t)a;
        pl->lo[3] = 0; pl->hi[3] = 255;
    }
}

static void planes_to_rgba(const Planes *pl, int xf, uint8_t *rgba) {
    for (int i = 0; i < pl->n; i++) {
        int c0 = pl->p[0][i], c1 = pl->p[1][i], c2 = pl->p[2][i], a = pl->p[3][i];
        int r, g, b;
        if (xf == XF_SG) {
            g = c0;
            r = (c1 + g) & 255;
            b = (c2 + g) & 255;
        } else if (xf == XF_YCOCG) {
            int y = c0, co = c1, cg = c2;
            int t = y - (cg >> 1);
            g = cg + t;
            b = t - (co >> 1);
            r = b + co;
        } else {
            r = c0; g = c1; b = c2;
        }
        rgba[i * 4 + 0] = (uint8_t)r;
        rgba[i * 4 + 1] = (uint8_t)g;
        rgba[i * 4 + 2] = (uint8_t)b;
        rgba[i * 4 + 3] = (uint8_t)a;
    }
}

/* ---------- predictors (causal) ---------- */

static int plane_at(const int16_t *p, int w, int h, int x, int y, int fallback) {
    if (x < 0 || y < 0 || x >= w || y >= h) return fallback;
    return p[y * w + x];
}

static int pred_left(const int16_t *p, int w, int h, int x, int y, int mid) {
    (void)h;
    if (x > 0) return p[y * w + x - 1];
    if (y > 0) return p[(y - 1) * w + x];
    return mid;
}
static int pred_up(const int16_t *p, int w, int h, int x, int y, int mid) {
    (void)h;
    if (y > 0) return p[(y - 1) * w + x];
    if (x > 0) return p[y * w + x - 1];
    return mid;
}
static int pred_avg(const int16_t *p, int w, int h, int x, int y, int mid) {
    int L = pred_left(p, w, h, x, y, mid);
    int T = pred_up(p, w, h, x, y, mid);
    return (L + T) >> 1;
}
static int pred_med(const int16_t *p, int w, int h, int x, int y, int mid) {
    int L = pred_left(p, w, h, x, y, mid);
    int T = pred_up(p, w, h, x, y, mid);
    int TL = (x > 0 && y > 0) ? p[(y - 1) * w + x - 1] : (x > 0 ? L : T);
    int mn = L < T ? L : T;
    int mx = L > T ? L : T;
    if (TL >= mx) return mn;
    if (TL <= mn) return mx;
    return L + T - TL;
}
static int pred_paeth(const int16_t *p, int w, int h, int x, int y, int mid) {
    int L = pred_left(p, w, h, x, y, mid);
    int T = pred_up(p, w, h, x, y, mid);
    int TL = (x > 0 && y > 0) ? p[(y - 1) * w + x - 1] : (x > 0 ? L : T);
    int pp = L + T - TL;
    int dL = absi(pp - L), dT = absi(pp - T), dTL = absi(pp - TL);
    if (dL <= dT && dL <= dTL) return L;
    if (dT <= dTL) return T;
    return TL;
}
static int pred_gap(const int16_t *p, int w, int h, int x, int y, int mid) {
    int W = pred_left(p, w, h, x, y, mid);
    int N = pred_up(p, w, h, x, y, mid);
    int NW = plane_at(p, w, h, x - 1, y - 1, W);
    int NE = plane_at(p, w, h, x + 1, y - 1, N);
    int WW = plane_at(p, w, h, x - 2, y, W);
    int NN = plane_at(p, w, h, x, y - 2, N);
    int dh = absi(W - WW) + absi(N - NW) + absi(NE - N);
    int dv = absi(W - NW) + absi(N - NN) + absi(NE - plane_at(p, w, h, x + 1, y - 2, NE));
    int pred;
    if (dv - dh > 80) pred = W;
    else if (dh - dv > 80) pred = N;
    else {
        pred = (W + N) / 2 + (NE - NW) / 4;
        if (dv - dh > 32) pred = (pred + W) / 2;
        else if (dv - dh > 8) pred = (3 * pred + W) / 4;
        else if (dh - dv > 32) pred = (pred + N) / 2;
        else if (dh - dv > 8) pred = (3 * pred + N) / 4;
    }
    return pred;
}

/* Weighted predictor: online mix of N, W, NE, MED with integer weights. */
typedef struct { int w[4]; } WpState;
static void wp_init(WpState *s) { s->w[0] = s->w[1] = s->w[2] = s->w[3] = 8; }
static int wp_predict(const WpState *s, const int16_t *p, int w, int h, int x, int y, int mid) {
    int N = pred_up(p, w, h, x, y, mid);
    int W = pred_left(p, w, h, x, y, mid);
    int NE = plane_at(p, w, h, x + 1, y - 1, N);
    int M = pred_med(p, w, h, x, y, mid);
    int sum = s->w[0] + s->w[1] + s->w[2] + s->w[3];
    int v = s->w[0] * N + s->w[1] * W + s->w[2] * NE + s->w[3] * M;
    return (v + sum / 2) / sum;
}
static void wp_update(WpState *s, int N, int W, int NE, int M, int truth) {
    int cand[4] = {N, W, NE, M};
    for (int i = 0; i < 4; i++) {
        int e = absi(cand[i] - truth);
        if (e == 0) s->w[i] += 3;
        else if (e < 3) s->w[i] += 1;
        else if (e > 16) s->w[i] -= 1;
        if (s->w[i] < 1) s->w[i] = 1;
        if (s->w[i] > 64) s->w[i] = 64;
    }
}

static int apply_pred_id(int id, const int16_t *p, int w, int h, int x, int y, int mid, WpState *wp) {
    switch (id) {
    case 0: return pred_left(p, w, h, x, y, mid);
    case 1: return pred_up(p, w, h, x, y, mid);
    case 2: return pred_avg(p, w, h, x, y, mid);
    case 3: return pred_med(p, w, h, x, y, mid);
    case 4: return pred_paeth(p, w, h, x, y, mid);
    case 5: return pred_gap(p, w, h, x, y, mid);
    case 6: return wp ? wp_predict(wp, p, w, h, x, y, mid) : pred_med(p, w, h, x, y, mid);
    default: return pred_med(p, w, h, x, y, mid);
    }
}

static int plane_mid(const Planes *pl, int c) { return (pl->lo[c] + pl->hi[c]) >> 1; }

static int wrap_res(int v, int lo, int hi) {
    int span = hi - lo + 1;
    int r = v - lo;
    r %= span;
    if (r < 0) r += span;
    return r; /* 0 .. span-1 */
}

/* ---------- rANS ---------- */

typedef struct {
    uint16_t freq[256];
    uint16_t cum[257];
    uint16_t slot[HPG_RANS_M];
    int alphabet_span; /* 256 or more mapped */
} Hist;

static void hist_normalize(const uint32_t *cnt, int span, Hist *H) {
    uint32_t total = 0;
    int nz = 0;
    for (int i = 0; i < span; i++) {
        total += cnt[i];
        if (cnt[i]) nz++;
    }
    memset(H->freq, 0, sizeof(H->freq));
    H->alphabet_span = span;
    if (total == 0 || nz == 0) {
        H->freq[0] = (uint16_t)HPG_RANS_M;
    } else {
        uint32_t assigned = 0;
        int best = 0;
        for (int i = 0; i < span; i++) {
            if (!cnt[i]) continue;
            uint32_t f = (uint32_t)(((uint64_t)cnt[i] * HPG_RANS_M) / total);
            if (f == 0) f = 1;
            H->freq[i] = (uint16_t)f;
            assigned += f;
            if (cnt[i] > cnt[best]) best = i;
        }
        int diff = (int)HPG_RANS_M - (int)assigned;
        if (diff > 0) H->freq[best] = (uint16_t)(H->freq[best] + diff);
        else if (diff < 0) {
            int need = -diff;
            while (need > 0) {
                int idx = -1;
                for (int i = 0; i < span; i++)
                    if (H->freq[i] > 1 && (idx < 0 || H->freq[i] > H->freq[idx])) idx = i;
                if (idx < 0) break;
                H->freq[idx]--;
                need--;
            }
        }
    }
    uint32_t c = 0;
    for (int i = 0; i < 256; i++) {
        H->cum[i] = (uint16_t)c;
        c += H->freq[i];
        for (uint32_t s = H->cum[i]; s < c; s++) H->slot[s] = (uint16_t)i;
    }
    H->cum[256] = (uint16_t)HPG_RANS_M;
}

static uint8_t *zstd_pack(const uint8_t *src, size_t n, size_t *outn, int level) {
    size_t cap = ZSTD_compressBound(n);
    uint8_t *dst = xmalloc(cap);
    size_t r = ZSTD_compress(dst, cap, src, n, level);
    if (ZSTD_isError(r)) die("zstd compress failed");
    *outn = r;
    return dst;
}

static uint8_t *zstd_unpack(const uint8_t *src, size_t n, size_t raw, int *ok) {
    uint8_t *dst = xmalloc(raw ? raw : 1);
    size_t r = ZSTD_decompress(dst, raw, src, n);
    if (ZSTD_isError(r) || r != raw) { *ok = 0; free(dst); return NULL; }
    return dst;
}

/* Encode residuals (already mapped to 0..span-1, span<=256) with per-pixel contexts. */
static uint8_t *rans_encode_stream16(const uint8_t *sym, const uint16_t *ctx, int n, int nctx,
                                    int span, size_t *outn) {
    uint32_t *counts = xmalloc(sizeof(uint32_t) * (size_t)nctx * 256);
    memset(counts, 0, sizeof(uint32_t) * (size_t)nctx * 256);
    for (int i = 0; i < n; i++) counts[ctx[i] * 256 + sym[i]]++;
    /* fall through by aliasing: rebuild using local hist loop below */
    Hist *H = xmalloc(sizeof(Hist) * (size_t)nctx);
    for (int c = 0; c < nctx; c++) hist_normalize(counts + c * 256, span, &H[c]);
    free(counts);

    size_t tab_raw_n = 4 + (size_t)nctx * 256 * 2;
    uint8_t *tab_raw = xmalloc(tab_raw_n);
    uint8_t *tp = tab_raw;
    wr_u16(&tp, (uint16_t)nctx);
    wr_u16(&tp, (uint16_t)span);
    for (int c = 0; c < nctx; c++)
        for (int s = 0; s < 256; s++) wr_u16(&tp, H[c].freq[s]);
    size_t tab_z_n = 0;
    uint8_t *tab_z = zstd_pack(tab_raw, tab_raw_n, &tab_z_n, 19);
    free(tab_raw);

    size_t rans_cap = (size_t)n * 2 + 64;
    uint8_t *rbuf = xmalloc(rans_cap);
    uint8_t *ptr = rbuf + rans_cap;
    uint32_t state = HPG_RANS_L;
    for (int i = n - 1; i >= 0; i--) {
        Hist *h = &H[ctx[i]];
        int s = sym[i];
        uint32_t freq = h->freq[s];
        uint32_t cum = h->cum[s];
        uint32_t x_max = ((HPG_RANS_L >> HPG_RANS_BITS) << 8) * freq;
        while (state >= x_max) {
            if (ptr <= rbuf) die("rans overflow");
            *(--ptr) = (uint8_t)(state & 0xff);
            state >>= 8;
        }
        state = ((state / freq) << HPG_RANS_BITS) + (state % freq) + cum;
    }
    if (ptr < rbuf + 4) die("rans overflow");
    ptr -= 4;
    ptr[0] = (uint8_t)state;
    ptr[1] = (uint8_t)(state >> 8);
    ptr[2] = (uint8_t)(state >> 16);
    ptr[3] = (uint8_t)(state >> 24);
    size_t rans_n = (size_t)((rbuf + rans_cap) - ptr);
    uint8_t *rans_bytes = xdup(ptr, rans_n);
    free(rbuf);
    free(H);

    size_t total = 4 + 4 + tab_z_n + rans_n;
    uint8_t *out = xmalloc(total);
    uint8_t *op = out;
    wr_u32(&op, (uint32_t)tab_z_n);
    wr_u32(&op, (uint32_t)rans_n);
    memcpy(op, tab_z, tab_z_n); op += tab_z_n;
    memcpy(op, rans_bytes, rans_n);
    free(tab_z);
    free(rans_bytes);
    *outn = total;
    return out;
}

static uint8_t *rans_encode_stream(const uint8_t *sym, const uint8_t *ctx, int n, int nctx,
                                  int span, size_t *outn) {
    uint16_t *ctx16 = xmalloc(sizeof(uint16_t) * (size_t)n);
    for (int i = 0; i < n; i++) ctx16[i] = ctx[i];
    uint8_t *out = rans_encode_stream16(sym, ctx16, n, nctx, span, outn);
    free(ctx16);
    return out;
}

static int rans_decode_stream(const uint8_t *in, size_t inn, uint8_t *sym, const uint8_t *ctx,
                             int n, int nctx_expect, int span_expect) {
    const uint8_t *p = in, *end = in + inn;
    int ok = 1;
    uint32_t tab_z_n = rd_u32(&p, end, &ok);
    uint32_t rans_n = rd_u32(&p, end, &ok);
    if (!ok || p + tab_z_n + rans_n > end) return 0;
    size_t tab_raw_n = 4 + (size_t)nctx_expect * 256 * 2;
    uint8_t *tab_raw = zstd_unpack(p, tab_z_n, tab_raw_n, &ok);
    p += tab_z_n;
    if (!ok) return 0;
    const uint8_t *tp = tab_raw, *tend = tab_raw + tab_raw_n;
    int nctx = rd_u16(&tp, tend, &ok);
    int span = rd_u16(&tp, tend, &ok);
    if (!ok || nctx != nctx_expect || span != span_expect) { free(tab_raw); return 0; }
    Hist *H = xmalloc(sizeof(Hist) * (size_t)nctx);
    for (int c = 0; c < nctx; c++) {
        uint32_t sum = 0;
        for (int s = 0; s < 256; s++) {
            H[c].freq[s] = rd_u16(&tp, tend, &ok);
            sum += H[c].freq[s];
        }
        if (!ok || sum != HPG_RANS_M) { free(tab_raw); free(H); return 0; }
        uint32_t cum = 0;
        for (int s = 0; s < 256; s++) {
            H[c].cum[s] = (uint16_t)cum;
            cum += H[c].freq[s];
            for (uint32_t k = H[c].cum[s]; k < cum; k++) H[c].slot[k] = (uint16_t)s;
        }
        H[c].cum[256] = (uint16_t)HPG_RANS_M;
        H[c].alphabet_span = span;
    }
    free(tab_raw);
    if (rans_n < 4) { free(H); return 0; }
    const uint8_t *rp = p;
    const uint8_t *rend = p + rans_n;
    uint32_t state = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) | ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24);
    rp += 4;
    for (int i = 0; i < n; i++) {
        Hist *h = &H[ctx[i]];
        uint32_t slot = state & (HPG_RANS_M - 1);
        int s = h->slot[slot];
        uint32_t freq = h->freq[s];
        uint32_t cum = h->cum[s];
        if (freq == 0) { free(H); return 0; }
        state = freq * (state >> HPG_RANS_BITS) + slot - cum;
        while (state < HPG_RANS_L) {
            if (rp >= rend) { free(H); return 0; }
            state = (state << 8) | *rp++;
        }
        if (s >= span) { free(H); return 0; }
        sym[i] = (uint8_t)s;
    }
    free(H);
    return 1;
}

static int qgrad(int v) {
    int a = absi(v);
    int m;
    if (a <= 2) m = 0;
    else if (a <= 7) m = 1;
    else if (a <= 21) m = 2;
    else m = 3;
    return v < 0 ? -m : m; /* -3..3 */
}

/* JPEG-LS-style signed gradient context, plus a previous-residual bucket. */
static int ctx_id(const int16_t *p, int w, int h, int x, int y, int prev_res, int nctx) {
    int mid = 128;
    int W = pred_left(p, w, h, x, y, mid);
    int N = pred_up(p, w, h, x, y, mid);
    int NW = plane_at(p, w, h, x - 1, y - 1, W);
    int WW = plane_at(p, w, h, x - 2, y, W);
    int NE = plane_at(p, w, h, x + 1, y - 1, N);
    int g = absi(W - NW) + absi(N - NW) + absi(NE - N) + absi(W - N);
    int gb = 0;
    if (g > 6) gb = 1;
    if (g > 18) gb = 2;
    if (g > 48) gb = 3;
    if (g > 110) gb = 4;
    int eb = 0;
    int e = absi(prev_res);
    if (e > 2) eb = 1;
    if (e > 8) eb = 2;
    if (e > 24) eb = 3;
    int ctx = gb + 5 * eb;
    if (nctx >= 40) {
        int tb = (absi(N - W) > 12) ? 1 : 0;
        ctx += 20 * tb;
    }
    (void)WW;
    if (ctx >= nctx) ctx = nctx - 1;
    return ctx;
}

static int nctx_for_effort(void) { return g_fast ? 20 : 40; }

/* Encode one plane with a fixed predictor id (or WP if pred_id==6). */
static uint8_t *encode_plane_pred(const Planes *pl, int c, int pred_id, size_t *outn) {
    int w = pl->w, h = pl->h, n = pl->n;
    int span = pl->hi[c] - pl->lo[c] + 1;
    if (span > 256) {
        /* 9-bit chroma: split high bit into a second tiny stream via zstd after mapping */
        span = 512;
    }
    int nctx = nctx_for_effort();
    uint8_t *sym = xmalloc((size_t)n);
    uint8_t *ctx = xmalloc((size_t)n);
    int16_t *rec = xmalloc(sizeof(int16_t) * (size_t)n);
    WpState wp; wp_init(&wp);
    int prev = 0;
    int mid = plane_mid(pl, c);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int i = y * w + x;
            ctx[i] = (uint8_t)ctx_id(rec, w, h, x, y, prev, nctx);
            int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
            pr = clampi(pr, pl->lo[c], pl->hi[c]);
            int truth = pl->p[c][i];
            int mapped;
            if (pl->hi[c] - pl->lo[c] + 1 <= 256) {
                mapped = wrap_res(truth - pr + (pl->hi[c] - pl->lo[c] + 1), 0, pl->hi[c] - pl->lo[c]);
                /* wrap_res above is wrong for residual; do modular residual properly */
                int span8 = pl->hi[c] - pl->lo[c] + 1;
                int r = truth - pr;
                r %= span8;
                if (r < 0) r += span8;
                mapped = r;
            } else {
                int r = truth - pr; /* chroma residual, range about -510..510 */
                mapped = r + 255; /* store later differently */
            }
            rec[i] = (int16_t)truth;
            prev = truth - pr;
            if (pred_id == 6) {
                int N = pred_up(rec, w, h, x, y, mid); /* rec already written; use neighbors from before? */
                (void)N;
                int NN = pred_up(pl->p[c], w, h, x, y, mid);
                int WW = pred_left(pl->p[c], w, h, x, y, mid);
                int NE = plane_at(pl->p[c], w, h, x + 1, y - 1, NN);
                int M = pred_med(pl->p[c], w, h, x, y, mid);
                wp_update(&wp, NN, WW, NE, M, truth);
            }
            if (span <= 256) sym[i] = (uint8_t)mapped;
            else {
                /* handled below */
                sym[i] = 0;
            }
        }
    }
    uint8_t *out;
    if (pl->hi[c] - pl->lo[c] + 1 <= 256) {
        out = rans_encode_stream(sym, ctx, n, nctx, pl->hi[c] - pl->lo[c] + 1, outn);
    } else {
        /* 9-bit: encode low 8 bits with rANS and high bit packed + zstd */
        uint8_t *lo = xmalloc((size_t)n);
        uint8_t *hi = xmalloc((size_t)(n + 7) / 8);
        memset(hi, 0, (size_t)(n + 7) / 8);
        WpState wp2; wp_init(&wp2);
        memset(rec, 0, sizeof(int16_t) * (size_t)n);
        prev = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                ctx[i] = (uint8_t)ctx_id(rec, w, h, x, y, prev, nctx);
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp2 : NULL);
                pr = clampi(pr, pl->lo[c], pl->hi[c]);
                int truth = pl->p[c][i];
                int r = truth - pr;
                /* map residual into 0..511 */
                int mapped = r + 255;
                if (mapped < 0) mapped = 0;
                if (mapped > 511) mapped = 511;
                lo[i] = (uint8_t)(mapped & 255);
                if (mapped & 256) hi[i >> 3] |= (uint8_t)(1u << (i & 7));
                rec[i] = (int16_t)truth;
                prev = r;
                if (pred_id == 6) {
                    int NN = pred_up(pl->p[c], w, h, x, y, mid);
                    int WW = pred_left(pl->p[c], w, h, x, y, mid);
                    int NE = plane_at(pl->p[c], w, h, x + 1, y - 1, NN);
                    int M = pred_med(pl->p[c], w, h, x, y, mid);
                    wp_update(&wp2, NN, WW, NE, M, truth);
                }
            }
        }
        size_t lo_n = 0;
        uint8_t *lo_s = rans_encode_stream(lo, ctx, n, nctx, 256, &lo_n);
        size_t hi_z = 0;
        uint8_t *hi_s = zstd_pack(hi, (size_t)(n + 7) / 8, &hi_z, 19);
        *outn = 4 + lo_n + hi_z;
        out = xmalloc(*outn);
        uint8_t *op = out;
        wr_u32(&op, (uint32_t)lo_n);
        memcpy(op, lo_s, lo_n);
        memcpy(op + lo_n, hi_s, hi_z);
        free(lo); free(hi); free(lo_s); free(hi_s);
    }
    free(sym); free(ctx); free(rec);
    return out;
}

static int decode_plane_pred(const uint8_t *in, size_t inn, Planes *pl, int c, int pred_id) {
    int w = pl->w, h = pl->h, n = pl->n;
    int nctx = nctx_for_effort(); /* must match encoder; store nctx in stream instead */
    (void)nctx;
    return 0; /* replaced below with headered version */
}

/* The encode/decode of planes needs nctx stored. Rewrite with a small header. */

static uint8_t *encode_plane(const Planes *pl, int c, int pred_id, int nctx, size_t *outn) {
    int w = pl->w, h = pl->h, n = pl->n;
    int span_full = pl->hi[c] - pl->lo[c] + 1;
    uint8_t *ctx = xmalloc((size_t)n);
    int16_t *rec = xmalloc(sizeof(int16_t) * (size_t)n);
    memset(rec, 0, sizeof(int16_t) * (size_t)n);
    int mid = plane_mid(pl, c);
    uint8_t *payload = NULL;
    size_t payload_n = 0;

    if (span_full <= 256) {
        uint8_t *sym = xmalloc((size_t)n);
        WpState wp; wp_init(&wp);
        int prev = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                ctx[i] = (uint8_t)ctx_id(rec, w, h, x, y, prev, nctx);
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
                pr = clampi(pr, pl->lo[c], pl->hi[c]);
                int truth = pl->p[c][i];
                int r = truth - pr;
                int mapped = r % span_full;
                if (mapped < 0) mapped += span_full;
                rec[i] = (int16_t)truth;
                prev = r;
                if (pred_id == 6) {
                    int NN = pred_up(pl->p[c], w, h, x, y, mid);
                    int WW = pred_left(pl->p[c], w, h, x, y, mid);
                    int NE = plane_at(pl->p[c], w, h, x + 1, y - 1, NN);
                    int M = pred_med(pl->p[c], w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
                sym[i] = (uint8_t)mapped;
            }
        }
        payload = rans_encode_stream(sym, ctx, n, nctx, span_full, &payload_n);
        free(sym);
    } else {
        uint8_t *lo = xmalloc((size_t)n);
        size_t hin = (size_t)(n + 7) / 8;
        uint8_t *hib = xmalloc(hin);
        memset(hib, 0, hin);
        WpState wp; wp_init(&wp);
        int prev = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                ctx[i] = (uint8_t)ctx_id(rec, w, h, x, y, prev, nctx);
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
                pr = clampi(pr, pl->lo[c], pl->hi[c]);
                int truth = pl->p[c][i];
                int r = truth - pr;
                int mapped = r + 255;
                mapped = clampi(mapped, 0, 511);
                lo[i] = (uint8_t)(mapped & 255);
                if (mapped & 256) hib[i >> 3] |= (uint8_t)(1u << (i & 7));
                rec[i] = (int16_t)truth;
                prev = r;
                if (pred_id == 6) {
                    int NN = pred_up(pl->p[c], w, h, x, y, mid);
                    int WW = pred_left(pl->p[c], w, h, x, y, mid);
                    int NE = plane_at(pl->p[c], w, h, x + 1, y - 1, NN);
                    int M = pred_med(pl->p[c], w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
        size_t lo_n = 0;
        uint8_t *lo_s = rans_encode_stream(lo, ctx, n, nctx, 256, &lo_n);
        size_t hi_z = 0;
        uint8_t *hi_s = zstd_pack(hib, hin, &hi_z, g_fast ? 9 : 19);
        payload_n = 4 + lo_n + hi_z;
        payload = xmalloc(payload_n);
        uint8_t *op = payload;
        wr_u32(&op, (uint32_t)lo_n);
        memcpy(op, lo_s, lo_n);
        memcpy(op + lo_n, hi_s, hi_z);
        free(lo); free(hib); free(lo_s); free(hi_s);
    }
    free(ctx); free(rec);
    *outn = 2 + payload_n;
    uint8_t *out = xmalloc(*outn);
    out[0] = (uint8_t)pred_id;
    out[1] = (uint8_t)nctx;
    memcpy(out + 2, payload, payload_n);
    free(payload);
    return out;
}

static int decode_plane(const uint8_t *in, size_t inn, Planes *pl, int c, size_t *used) {
    if (inn < 2) return 0;
    int pred_id = in[0];
    int nctx = in[1];
    if (pred_id < 0 || pred_id > 6 || nctx < 1 || nctx > HPG_MAX_CTX) return 0;
    int w = pl->w, h = pl->h, n = pl->n;
    int span_full = pl->hi[c] - pl->lo[c] + 1;
    int mid = plane_mid(pl, c);
    uint8_t *sym = xmalloc((size_t)n);
    uint8_t *ctx = xmalloc((size_t)n);
    const uint8_t *payload = in + 2;
    size_t payload_n = inn - 2;

    if (span_full <= 256) {
        /* First pass: we must know ctx from reconstructed pixels, so decode pixel by pixel.
           rANS is sequential, so decode symbols in raster order while building ctx from rec. */
        /* Parse rANS stream fully into symbols using ctx computed on the fly — requires
           interleaved decode. Implement dedicated loop. */
        const uint8_t *p = payload, *end = payload + payload_n;
        int ok = 1;
        uint32_t tab_z_n = rd_u32(&p, end, &ok);
        uint32_t rans_n = rd_u32(&p, end, &ok);
        if (!ok || p + tab_z_n + rans_n > end) { free(sym); free(ctx); return 0; }
        size_t tab_raw_n = 4 + (size_t)nctx * 256 * 2;
        uint8_t *tab_raw = zstd_unpack(p, tab_z_n, tab_raw_n, &ok);
        p += tab_z_n;
        if (!ok) { free(sym); free(ctx); return 0; }
        const uint8_t *tp = tab_raw, *tend = tab_raw + tab_raw_n;
        int nctx2 = rd_u16(&tp, tend, &ok);
        int span = rd_u16(&tp, tend, &ok);
        if (!ok || nctx2 != nctx || span != span_full) { free(tab_raw); free(sym); free(ctx); return 0; }
        Hist *H = xmalloc(sizeof(Hist) * (size_t)nctx);
        for (int k = 0; k < nctx; k++) {
            uint32_t sum = 0;
            for (int s = 0; s < 256; s++) {
                H[k].freq[s] = rd_u16(&tp, tend, &ok);
                sum += H[k].freq[s];
            }
            if (!ok || sum != HPG_RANS_M) { free(H); free(tab_raw); free(sym); free(ctx); return 0; }
            uint32_t cum = 0;
            for (int s = 0; s < 256; s++) {
                H[k].cum[s] = (uint16_t)cum;
                cum += H[k].freq[s];
                for (uint32_t t = H[k].cum[s]; t < cum; t++) H[k].slot[t] = (uint16_t)s;
            }
            H[k].cum[256] = (uint16_t)HPG_RANS_M;
        }
        free(tab_raw);
        if (rans_n < 4) { free(H); free(sym); free(ctx); return 0; }
        const uint8_t *rp = p;
        const uint8_t *rend = p + rans_n;
        uint32_t state = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) | ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24);
        rp += 4;
        WpState wp; wp_init(&wp);
        int prev = 0;
        int16_t *rec = pl->p[c];
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int cid = ctx_id(rec, w, h, x, y, prev, nctx);
                Hist *hh = &H[cid];
                uint32_t slot = state & (HPG_RANS_M - 1);
                int s = hh->slot[slot];
                uint32_t freq = hh->freq[s];
                uint32_t cum = hh->cum[s];
                if (freq == 0 || s >= span_full) { free(H); free(sym); free(ctx); return 0; }
                state = freq * (state >> HPG_RANS_BITS) + slot - cum;
                while (state < HPG_RANS_L) {
                    if (rp >= rend) { free(H); free(sym); free(ctx); return 0; }
                    state = (state << 8) | *rp++;
                }
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
                pr = clampi(pr, pl->lo[c], pl->hi[c]);
                int truth = pr + s;
                int spanv = span_full;
                while (truth > pl->hi[c]) truth -= spanv;
                while (truth < pl->lo[c]) truth += spanv;
                rec[i] = (int16_t)truth;
                prev = truth - pr;
                if (pred_id == 6) {
                    int NN = pred_up(rec, w, h, x, y, mid);
                    /* After writing rec[i], left/up neighbors are already decoded; NE is previous row. */
                    int WW = pred_left(rec, w, h, x, y, mid);
                    int NE = plane_at(rec, w, h, x + 1, y - 1, NN);
                    int M = pred_med(rec, w, h, x, y, mid);
                    /* BUG: pred_left after writing rec[i] still uses x-1, OK.
                       pred_med uses already written rec[i]? No, rec[i] is current; med uses L,T,TL. OK.
                       BUT wp_predict used rec before write; update must use same neighbor values as encoder.
                       Encoder used original plane neighbors which equal reconstructed. After write, L/T/NE same. */
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
        free(H);
        *used = 2 + (size_t)(p + rans_n - payload);
        free(sym); free(ctx);
        return 1;
    }

    /* 9-bit chroma */
    if (payload_n < 4) { free(sym); free(ctx); return 0; }
    const uint8_t *p = payload, *end = payload + payload_n;
    int ok = 1;
    uint32_t lo_n = rd_u32(&p, end, &ok);
    if (!ok || p + lo_n > end) { free(sym); free(ctx); return 0; }
    const uint8_t *lo_stream = p;
    p += lo_n;
    size_t hi_z = (size_t)(end - p);
    size_t hin = (size_t)(n + 7) / 8;
    uint8_t *hib = zstd_unpack(p, hi_z, hin, &ok);
    if (!ok) { free(sym); free(ctx); return 0; }

    /* decode low symbols with on-the-fly ctx; high bit from hib */
    /* We need the rANS decode of lo, but ctx depends on reconstructed truth which needs high bit.
       So decode rANS interleaved with reconstruction. */
    const uint8_t *lp = lo_stream, *lend = lo_stream + lo_n;
    uint32_t tab_z_n = rd_u32(&lp, lend, &ok);
    uint32_t rans_n = rd_u32(&lp, lend, &ok);
    if (!ok || lp + tab_z_n + rans_n > lend) { free(hib); free(sym); free(ctx); return 0; }
    size_t tab_raw_n = 4 + (size_t)nctx * 256 * 2;
    uint8_t *tab_raw = zstd_unpack(lp, tab_z_n, tab_raw_n, &ok);
    lp += tab_z_n;
    if (!ok) { free(hib); free(sym); free(ctx); return 0; }
    const uint8_t *tp = tab_raw, *tend = tab_raw + tab_raw_n;
    int nctx2 = rd_u16(&tp, tend, &ok);
    int span = rd_u16(&tp, tend, &ok);
    if (!ok || nctx2 != nctx || span != 256) { free(tab_raw); free(hib); free(sym); free(ctx); return 0; }
    Hist *H = xmalloc(sizeof(Hist) * (size_t)nctx);
    for (int k = 0; k < nctx; k++) {
        uint32_t sum = 0;
        for (int s = 0; s < 256; s++) {
            H[k].freq[s] = rd_u16(&tp, tend, &ok);
            sum += H[k].freq[s];
        }
        if (!ok || sum != HPG_RANS_M) { free(H); free(tab_raw); free(hib); free(sym); free(ctx); return 0; }
        uint32_t cum = 0;
        for (int s = 0; s < 256; s++) {
            H[k].cum[s] = (uint16_t)cum;
            cum += H[k].freq[s];
            for (uint32_t t = H[k].cum[s]; t < cum; t++) H[k].slot[t] = (uint16_t)s;
        }
        H[k].cum[256] = (uint16_t)HPG_RANS_M;
    }
    free(tab_raw);
    if (rans_n < 4) { free(H); free(hib); free(sym); free(ctx); return 0; }
    const uint8_t *rp = lp;
    const uint8_t *rend = lp + rans_n;
    uint32_t state = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) | ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24);
    rp += 4;
    WpState wp; wp_init(&wp);
    int prev = 0;
    int16_t *rec = pl->p[c];
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int i = y * w + x;
            int cid = ctx_id(rec, w, h, x, y, prev, nctx);
            Hist *hh = &H[cid];
            uint32_t slot = state & (HPG_RANS_M - 1);
            int s = hh->slot[slot];
            uint32_t freq = hh->freq[s];
            uint32_t cum = hh->cum[s];
            if (freq == 0) { free(H); free(hib); free(sym); free(ctx); return 0; }
            state = freq * (state >> HPG_RANS_BITS) + slot - cum;
            while (state < HPG_RANS_L) {
                if (rp >= rend) { free(H); free(hib); free(sym); free(ctx); return 0; }
                state = (state << 8) | *rp++;
            }
            int mapped = s | (((hib[i >> 3] >> (i & 7)) & 1) << 8);
            int r = mapped - 255;
            int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
            pr = clampi(pr, pl->lo[c], pl->hi[c]);
            int truth = pr + r;
            if (truth < pl->lo[c] || truth > pl->hi[c]) { free(H); free(hib); free(sym); free(ctx); return 0; }
            rec[i] = (int16_t)truth;
            prev = r;
            if (pred_id == 6) {
                int NN = pred_up(rec, w, h, x, y, mid);
                int WW = pred_left(rec, w, h, x, y, mid);
                int NE = plane_at(rec, w, h, x + 1, y - 1, NN);
                int M = pred_med(rec, w, h, x, y, mid);
                wp_update(&wp, NN, WW, NE, M, truth);
            }
        }
    }
    free(H); free(hib); free(sym); free(ctx);
    *used = inn; /* caller uses exact slice */
    return 1;
}

/* ---------- tile mode: per-tile predictor ids + residual rANS ---------- */

static uint8_t *encode_tile_mode(const uint8_t *rgba, int w, int h, int xf, size_t *outn) {
    Planes pl;
    rgba_to_planes(rgba, w, h, xf, &pl);
    int tx = (w + HPG_TILE - 1) / HPG_TILE;
    int ty = (h + HPG_TILE - 1) / HPG_TILE;
    int ntiles = tx * ty;
    int nctx = nctx_for_effort();
    uint8_t *map = xmalloc((size_t)ntiles * 4);
    /* For each plane, choose predictor per tile by SAD, then encode whole plane with mixed preds.
       Mixed predictors: reconstruct with chosen pred, still rANS residuals. */
    size_t parts_n[4];
    uint8_t *parts[4];
    for (int c = 0; c < 4; c++) {
        int span_full = pl.hi[c] - pl.lo[c] + 1;
        int mid = plane_mid(&pl, c);
        /* pick preds */
        for (int tyi = 0; tyi < ty; tyi++) {
            for (int txi = 0; txi < tx; txi++) {
                int best = 3, best_sad = 0x7fffffff;
                int maxp = g_fast ? 6 : 7;
                for (int pid = 0; pid < maxp; pid++) {
                    if (pid == 6 && g_fast) continue;
                    int sad = 0;
                    WpState wp; wp_init(&wp);
                    int y0 = tyi * HPG_TILE, x0 = txi * HPG_TILE;
                    int y1 = y0 + HPG_TILE; if (y1 > h) y1 = h;
                    int x1 = x0 + HPG_TILE; if (x1 > w) x1 = w;
                    for (int y = y0; y < y1; y++) {
                        for (int x = x0; x < x1; x++) {
                            int pr = apply_pred_id(pid, pl.p[c], w, h, x, y, mid, pid == 6 ? &wp : NULL);
                            pr = clampi(pr, pl.lo[c], pl.hi[c]);
                            int truth = pl.p[c][y * w + x];
                            sad += absi(truth - pr);
                            if (pid == 6) {
                                int NN = pred_up(pl.p[c], w, h, x, y, mid);
                                int WW = pred_left(pl.p[c], w, h, x, y, mid);
                                int NE = plane_at(pl.p[c], w, h, x + 1, y - 1, NN);
                                int M = pred_med(pl.p[c], w, h, x, y, mid);
                                wp_update(&wp, NN, WW, NE, M, truth);
                            }
                        }
                    }
                    if (sad < best_sad) { best_sad = sad; best = pid; }
                }
                map[(tyi * tx + txi) * 4 + c] = (uint8_t)best;
            }
        }
        /* encode plane with tile preds */
        uint8_t *sym = xmalloc((size_t)pl.n);
        uint8_t *ctx = xmalloc((size_t)pl.n);
        int16_t *rec = xmalloc(sizeof(int16_t) * (size_t)pl.n);
        memset(rec, 0, sizeof(int16_t) * (size_t)pl.n);
        uint8_t *lo = NULL, *hib = NULL;
        size_t hin = 0;
        if (span_full > 256) {
            lo = xmalloc((size_t)pl.n);
            hin = (size_t)(pl.n + 7) / 8;
            hib = xmalloc(hin);
            memset(hib, 0, hin);
        }
        WpState wp; wp_init(&wp);
        int prev = 0;
        int last_tile = -1;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int tile = (y / HPG_TILE) * tx + (x / HPG_TILE);
                int pid = map[tile * 4 + c];
                if (pid == 6 && tile != last_tile) { wp_init(&wp); last_tile = tile; }
                ctx[i] = (uint8_t)ctx_id(rec, w, h, x, y, prev, nctx);
                int pr = apply_pred_id(pid, rec, w, h, x, y, mid, pid == 6 ? &wp : NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth = pl.p[c][i];
                int r = truth - pr;
                if (span_full <= 256) {
                    int mapped = r % span_full;
                    if (mapped < 0) mapped += span_full;
                    sym[i] = (uint8_t)mapped;
                } else {
                    int mapped = clampi(r + 255, 0, 511);
                    lo[i] = (uint8_t)(mapped & 255);
                    if (mapped & 256) hib[i >> 3] |= (uint8_t)(1u << (i & 7));
                }
                rec[i] = (int16_t)truth;
                prev = r;
                if (pid == 6) {
                    int NN = pred_up(pl.p[c], w, h, x, y, mid);
                    int WW = pred_left(pl.p[c], w, h, x, y, mid);
                    int NE = plane_at(pl.p[c], w, h, x + 1, y - 1, NN);
                    int M = pred_med(pl.p[c], w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
        if (span_full <= 256) {
            parts[c] = rans_encode_stream(sym, ctx, pl.n, nctx, span_full, &parts_n[c]);
        } else {
            size_t lo_n = 0, hi_z = 0;
            uint8_t *lo_s = rans_encode_stream(lo, ctx, pl.n, nctx, 256, &lo_n);
            uint8_t *hi_s = zstd_pack(hib, hin, &hi_z, g_fast ? 9 : 19);
            parts_n[c] = 4 + lo_n + hi_z;
            parts[c] = xmalloc(parts_n[c]);
            uint8_t *op = parts[c];
            wr_u32(&op, (uint32_t)lo_n);
            memcpy(op, lo_s, lo_n);
            memcpy(op + lo_n, hi_s, hi_z);
            free(lo_s); free(hi_s); free(lo); free(hib);
        }
        free(sym); free(ctx); free(rec);
    }
    size_t map_z_n = 0;
    uint8_t *map_z = zstd_pack(map, (size_t)ntiles * 4, &map_z_n, 19);
    size_t total = 1 + 1 + 4 + map_z_n;
    for (int c = 0; c < 4; c++) total += 4 + parts_n[c];
    uint8_t *out = xmalloc(total);
    uint8_t *op = out;
    *op++ = (uint8_t)xf;
    *op++ = (uint8_t)nctx;
    wr_u32(&op, (uint32_t)map_z_n);
    memcpy(op, map_z, map_z_n); op += map_z_n;
    for (int c = 0; c < 4; c++) {
        wr_u32(&op, (uint32_t)parts_n[c]);
        memcpy(op, parts[c], parts_n[c]); op += parts_n[c];
        free(parts[c]);
    }
    free(map); free(map_z);
    planes_free(&pl);
    *outn = total;
    return out;
}

static int decode_tile_mode(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    if (inn < 6) return 0;
    const uint8_t *p = in, *end = in + inn;
    int xf = *p++;
    int nctx = *p++;
    if (xf > 2 || nctx < 1 || nctx > HPG_MAX_CTX) return 0;
    int ok = 1;
    uint32_t map_z_n = rd_u32(&p, end, &ok);
    if (!ok || p + map_z_n > end) return 0;
    int tx = (w + HPG_TILE - 1) / HPG_TILE;
    int ty = (h + HPG_TILE - 1) / HPG_TILE;
    int ntiles = tx * ty;
    uint8_t *map = zstd_unpack(p, map_z_n, (size_t)ntiles * 4, &ok);
    p += map_z_n;
    if (!ok) return 0;
    Planes pl;
    pl.w = w; pl.h = h; pl.n = w * h;
    for (int c = 0; c < 4; c++) pl.p[c] = xmalloc(sizeof(int16_t) * (size_t)pl.n);
    /* set ranges */
    if (xf == XF_YCOCG) {
        pl.lo[0] = 0; pl.hi[0] = 255;
        pl.lo[1] = -255; pl.hi[1] = 255;
        pl.lo[2] = -255; pl.hi[2] = 255;
    } else {
        for (int c = 0; c < 3; c++) { pl.lo[c] = 0; pl.hi[c] = 255; }
    }
    pl.lo[3] = 0; pl.hi[3] = 255;

    for (int c = 0; c < 4; c++) {
        uint32_t part_n = rd_u32(&p, end, &ok);
        if (!ok || p + part_n > end) { free(map); planes_free(&pl); return 0; }
        int span_full = pl.hi[c] - pl.lo[c] + 1;
        int mid = plane_mid(&pl, c);
        /* decode similar to decode_plane but predictor from map */
        const uint8_t *stream = p;
        size_t stream_n = part_n;
        uint8_t *hib = NULL;
        const uint8_t *rans_part = stream;
        size_t rans_part_n = stream_n;
        if (span_full > 256) {
            const uint8_t *sp = stream, *se = stream + stream_n;
            uint32_t lo_n = rd_u32(&sp, se, &ok);
            if (!ok || sp + lo_n > se) { free(map); planes_free(&pl); return 0; }
            rans_part = sp;
            rans_part_n = lo_n;
            sp += lo_n;
            size_t hin = (size_t)(pl.n + 7) / 8;
            hib = zstd_unpack(sp, (size_t)(se - sp), hin, &ok);
            if (!ok) { free(map); planes_free(&pl); return 0; }
        }
        const uint8_t *lp = rans_part, *lend = rans_part + rans_part_n;
        uint32_t tab_z_n = rd_u32(&lp, lend, &ok);
        uint32_t rans_n = rd_u32(&lp, lend, &ok);
        if (!ok || lp + tab_z_n + rans_n > lend) { free(hib); free(map); planes_free(&pl); return 0; }
        size_t tab_raw_n = 4 + (size_t)nctx * 256 * 2;
        uint8_t *tab_raw = zstd_unpack(lp, tab_z_n, tab_raw_n, &ok);
        lp += tab_z_n;
        if (!ok) { free(hib); free(map); planes_free(&pl); return 0; }
        const uint8_t *tp = tab_raw, *tend = tab_raw + tab_raw_n;
        int nctx2 = rd_u16(&tp, tend, &ok);
        int span = rd_u16(&tp, tend, &ok);
        int expect_span = span_full <= 256 ? span_full : 256;
        if (!ok || nctx2 != nctx || span != expect_span) {
            free(tab_raw); free(hib); free(map); planes_free(&pl); return 0;
        }
        Hist *H = xmalloc(sizeof(Hist) * (size_t)nctx);
        for (int k = 0; k < nctx; k++) {
            uint32_t sum = 0;
            for (int s = 0; s < 256; s++) {
                H[k].freq[s] = rd_u16(&tp, tend, &ok);
                sum += H[k].freq[s];
            }
            if (!ok || sum != HPG_RANS_M) {
                free(H); free(tab_raw); free(hib); free(map); planes_free(&pl); return 0;
            }
            uint32_t cum = 0;
            for (int s = 0; s < 256; s++) {
                H[k].cum[s] = (uint16_t)cum;
                cum += H[k].freq[s];
                for (uint32_t t = H[k].cum[s]; t < cum; t++) H[k].slot[t] = (uint16_t)s;
            }
            H[k].cum[256] = (uint16_t)HPG_RANS_M;
        }
        free(tab_raw);
        if (rans_n < 4) { free(H); free(hib); free(map); planes_free(&pl); return 0; }
        const uint8_t *rp = lp;
        const uint8_t *rend = lp + rans_n;
        uint32_t state = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) | ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24);
        rp += 4;
        WpState wp; wp_init(&wp);
        int prev = 0, last_tile = -1;
        int16_t *rec = pl.p[c];
        memset(rec, 0, sizeof(int16_t) * (size_t)pl.n);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int tile = (y / HPG_TILE) * tx + (x / HPG_TILE);
                int pid = map[tile * 4 + c];
                if (pid > 6) { free(H); free(hib); free(map); planes_free(&pl); return 0; }
                if (pid == 6 && tile != last_tile) { wp_init(&wp); last_tile = tile; }
                int cid = ctx_id(rec, w, h, x, y, prev, nctx);
                Hist *hh = &H[cid];
                uint32_t slot = state & (HPG_RANS_M - 1);
                int s = hh->slot[slot];
                uint32_t freq = hh->freq[s];
                uint32_t cum = hh->cum[s];
                if (freq == 0) { free(H); free(hib); free(map); planes_free(&pl); return 0; }
                state = freq * (state >> HPG_RANS_BITS) + slot - cum;
                while (state < HPG_RANS_L) {
                    if (rp >= rend) { free(H); free(hib); free(map); planes_free(&pl); return 0; }
                    state = (state << 8) | *rp++;
                }
                int pr = apply_pred_id(pid, rec, w, h, x, y, mid, pid == 6 ? &wp : NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth, r;
                if (span_full <= 256) {
                    if (s >= span_full) { free(H); free(hib); free(map); planes_free(&pl); return 0; }
                    truth = pr + s;
                    while (truth > pl.hi[c]) truth -= span_full;
                    while (truth < pl.lo[c]) truth += span_full;
                    r = truth - pr;
                } else {
                    int mapped = s | (((hib[i >> 3] >> (i & 7)) & 1) << 8);
                    r = mapped - 255;
                    truth = pr + r;
                    if (truth < pl.lo[c] || truth > pl.hi[c]) {
                        free(H); free(hib); free(map); planes_free(&pl); return 0;
                    }
                }
                rec[i] = (int16_t)truth;
                prev = r;
                if (pid == 6) {
                    int NN = pred_up(rec, w, h, x, y, mid);
                    int WW = pred_left(rec, w, h, x, y, mid);
                    int NE = plane_at(rec, w, h, x + 1, y - 1, NN);
                    int M = pred_med(rec, w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
        free(H); free(hib);
        p += part_n;
    }
    planes_to_rgba(&pl, xf, rgba);
    free(map);
    planes_free(&pl);
    return 1;
}

/* ---------- WP / single-predictor plane mode ---------- */

static uint8_t *encode_wp_mode(const uint8_t *rgba, int w, int h, int xf, int pred_id, size_t *outn) {
    Planes pl;
    rgba_to_planes(rgba, w, h, xf, &pl);
    int nctx = nctx_for_effort();
    size_t parts_n[4];
    uint8_t *parts[4];
    for (int c = 0; c < 4; c++) parts[c] = encode_plane(&pl, c, pred_id, nctx, &parts_n[c]);
    size_t total = 3;
    for (int c = 0; c < 4; c++) total += 4 + parts_n[c];
    uint8_t *out = xmalloc(total);
    uint8_t *op = out;
    *op++ = (uint8_t)xf;
    *op++ = (uint8_t)pred_id;
    *op++ = (uint8_t)nctx;
    for (int c = 0; c < 4; c++) {
        wr_u32(&op, (uint32_t)parts_n[c]);
        memcpy(op, parts[c], parts_n[c]); op += parts_n[c];
        free(parts[c]);
    }
    planes_free(&pl);
    *outn = total;
    return out;
}

static int decode_wp_mode(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    if (inn < 3) return 0;
    int xf = in[0], pred_id = in[1], nctx_hdr = in[2];
    if (xf > 2 || pred_id > 6) return 0;
    (void)nctx_hdr;
    Planes pl;
    pl.w = w; pl.h = h; pl.n = w * h;
    for (int c = 0; c < 4; c++) pl.p[c] = xmalloc(sizeof(int16_t) * (size_t)pl.n);
    if (xf == XF_YCOCG) {
        pl.lo[0] = 0; pl.hi[0] = 255;
        pl.lo[1] = -255; pl.hi[1] = 255;
        pl.lo[2] = -255; pl.hi[2] = 255;
    } else {
        for (int c = 0; c < 3; c++) { pl.lo[c] = 0; pl.hi[c] = 255; }
    }
    pl.lo[3] = 0; pl.hi[3] = 255;
    const uint8_t *p = in + 3, *end = in + inn;
    int ok = 1;
    for (int c = 0; c < 4; c++) {
        uint32_t part_n = rd_u32(&p, end, &ok);
        if (!ok || p + part_n > end) { planes_free(&pl); return 0; }
        size_t used = 0;
        if (!decode_plane(p, part_n, &pl, c, &used)) { planes_free(&pl); return 0; }
        p += part_n;
    }
    planes_to_rgba(&pl, xf, rgba);
    planes_free(&pl);
    return 1;
}

/* ---------- zstd residual mode (GAP + transform) ---------- */

static uint8_t *encode_zstd_mode(const uint8_t *rgba, int w, int h, int xf, int pred_id, size_t *outn) {
    Planes pl;
    rgba_to_planes(rgba, w, h, xf, &pl);
    size_t raw_n = 0;
    for (int c = 0; c < 4; c++) raw_n += (pl.hi[c] - pl.lo[c] + 1) <= 256 ? (size_t)pl.n : (size_t)pl.n * 2;
    uint8_t *raw = xmalloc(raw_n);
    size_t off = 0;
    for (int c = 0; c < 4; c++) {
        int span = pl.hi[c] - pl.lo[c] + 1;
        int mid = plane_mid(&pl, c);
        int16_t *rec = pl.p[c];
        WpState wp; wp_init(&wp);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth = rec[i];
                int r = truth - pr;
                if (span <= 256) {
                    int mapped = r % span;
                    if (mapped < 0) mapped += span;
                    raw[off++] = (uint8_t)mapped;
                } else {
                    int mapped = clampi(r + 255, 0, 511);
                    raw[off++] = (uint8_t)(mapped & 255);
                    raw[off++] = (uint8_t)(mapped >> 8);
                }
                if (pred_id == 6) {
                    int NN = pred_up(rec, w, h, x, y, mid);
                    int WW = pred_left(rec, w, h, x, y, mid);
                    int NE = plane_at(rec, w, h, x + 1, y - 1, NN);
                    int M = pred_med(rec, w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
    }
    size_t zn = 0;
    uint8_t *z = zstd_pack(raw, raw_n, &zn, g_fast ? 12 : 22);
    free(raw);
    *outn = 3 + zn;
    uint8_t *out = xmalloc(*outn);
    out[0] = (uint8_t)xf;
    out[1] = (uint8_t)pred_id;
    out[2] = (uint8_t)(g_fast ? 12 : 22);
    memcpy(out + 3, z, zn);
    free(z);
    planes_free(&pl);
    return out;
}

static int decode_zstd_mode(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    if (inn < 3) return 0;
    int xf = in[0], pred_id = in[1];
    if (xf > 2 || pred_id > 6) return 0;
    Planes pl;
    pl.w = w; pl.h = h; pl.n = w * h;
    for (int c = 0; c < 4; c++) pl.p[c] = xmalloc(sizeof(int16_t) * (size_t)pl.n);
    if (xf == XF_YCOCG) {
        pl.lo[0] = 0; pl.hi[0] = 255;
        pl.lo[1] = -255; pl.hi[1] = 255;
        pl.lo[2] = -255; pl.hi[2] = 255;
    } else {
        for (int c = 0; c < 3; c++) { pl.lo[c] = 0; pl.hi[c] = 255; }
    }
    pl.lo[3] = 0; pl.hi[3] = 255;
    size_t raw_n = 0;
    for (int c = 0; c < 4; c++) raw_n += (pl.hi[c] - pl.lo[c] + 1) <= 256 ? (size_t)pl.n : (size_t)pl.n * 2;
    int ok = 1;
    uint8_t *raw = zstd_unpack(in + 3, inn - 3, raw_n, &ok);
    if (!ok) { planes_free(&pl); return 0; }
    size_t off = 0;
    for (int c = 0; c < 4; c++) {
        int span = pl.hi[c] - pl.lo[c] + 1;
        int mid = plane_mid(&pl, c);
        int16_t *rec = pl.p[c];
        memset(rec, 0, sizeof(int16_t) * (size_t)pl.n);
        WpState wp; wp_init(&wp);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth, r;
                if (span <= 256) {
                    int mapped = raw[off++];
                    truth = pr + mapped;
                    while (truth > pl.hi[c]) truth -= span;
                    while (truth < pl.lo[c]) truth += span;
                    r = truth - pr;
                } else {
                    int mapped = raw[off] | (raw[off + 1] << 8);
                    off += 2;
                    r = mapped - 255;
                    truth = pr + r;
                    if (truth < pl.lo[c] || truth > pl.hi[c]) { free(raw); planes_free(&pl); return 0; }
                }
                rec[i] = (int16_t)truth;
                if (pred_id == 6) {
                    int NN = pred_up(rec, w, h, x, y, mid);
                    int WW = pred_left(rec, w, h, x, y, mid);
                    int NE = plane_at(rec, w, h, x + 1, y - 1, NN);
                    int M = pred_med(rec, w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
    }
    free(raw);
    planes_to_rgba(&pl, xf, rgba);
    planes_free(&pl);
    return 1;
}

/* ---------- palette ---------- */

static int count_unique_upto(const uint8_t *rgba, int n, int limit, uint32_t *out_cols, int *nout) {
    /* hash set */
    int cap = 1;
    while (cap < limit * 4) cap <<= 1;
    uint32_t *keys = xmalloc(sizeof(uint32_t) * (size_t)cap);
    uint8_t *used = xmalloc((size_t)cap);
    memset(used, 0, (size_t)cap);
    int count = 0;
    for (int i = 0; i < n; i++) {
        uint32_t k = (uint32_t)rgba[i * 4] | ((uint32_t)rgba[i * 4 + 1] << 8) |
                     ((uint32_t)rgba[i * 4 + 2] << 16) | ((uint32_t)rgba[i * 4 + 3] << 24);
        uint32_t h = k * 2654435761u;
        for (;;) {
            uint32_t slot = h & (uint32_t)(cap - 1);
            if (!used[slot]) {
                if (count >= limit) { free(keys); free(used); return 0; }
                used[slot] = 1;
                keys[slot] = k;
                out_cols[count++] = k;
                break;
            }
            if (keys[slot] == k) break;
            h++;
        }
    }
    free(keys); free(used);
    *nout = count;
    return 1;
}

static uint8_t *encode_palette(const uint8_t *rgba, int w, int h, size_t *outn) {
    int n = w * h;
    uint32_t cols[4096];
    int ncol = 0;
    if (!count_unique_upto(rgba, n, 4096, cols, &ncol)) return NULL;
    /* sort palette for stability */
    for (int i = 0; i < ncol; i++)
        for (int j = i + 1; j < ncol; j++)
            if (cols[j] < cols[i]) { uint32_t t = cols[i]; cols[i] = cols[j]; cols[j] = t; }
    uint16_t *idx = xmalloc(sizeof(uint16_t) * (size_t)n);
    for (int i = 0; i < n; i++) {
        uint32_t k = (uint32_t)rgba[i * 4] | ((uint32_t)rgba[i * 4 + 1] << 8) |
                     ((uint32_t)rgba[i * 4 + 2] << 16) | ((uint32_t)rgba[i * 4 + 3] << 24);
        int found = 0;
        for (int c = 0; c < ncol; c++) if (cols[c] == k) { idx[i] = (uint16_t)c; found = 1; break; }
        if (!found) { free(idx); return NULL; }
    }
    /* residual of indices vs left */
    uint8_t *blob;
    size_t blob_n;
    if (ncol <= 256) {
        blob_n = (size_t)ncol * 4 + (size_t)n;
        blob = xmalloc(blob_n);
        for (int c = 0; c < ncol; c++) {
            blob[c * 4 + 0] = (uint8_t)cols[c];
            blob[c * 4 + 1] = (uint8_t)(cols[c] >> 8);
            blob[c * 4 + 2] = (uint8_t)(cols[c] >> 16);
            blob[c * 4 + 3] = (uint8_t)(cols[c] >> 24);
        }
        for (int i = 0; i < n; i++) {
            int left = (i % w) ? idx[i - 1] : 0;
            blob[ncol * 4 + i] = (uint8_t)((idx[i] - left) & 255);
        }
    } else {
        blob_n = (size_t)ncol * 4 + (size_t)n * 2;
        blob = xmalloc(blob_n);
        for (int c = 0; c < ncol; c++) {
            blob[c * 4 + 0] = (uint8_t)cols[c];
            blob[c * 4 + 1] = (uint8_t)(cols[c] >> 8);
            blob[c * 4 + 2] = (uint8_t)(cols[c] >> 16);
            blob[c * 4 + 3] = (uint8_t)(cols[c] >> 24);
        }
        for (int i = 0; i < n; i++) {
            int left = (i % w) ? idx[i - 1] : 0;
            int d = (idx[i] - left) & 65535;
            blob[ncol * 4 + i * 2] = (uint8_t)d;
            blob[ncol * 4 + i * 2 + 1] = (uint8_t)(d >> 8);
        }
    }
    size_t zn = 0;
    uint8_t *z = zstd_pack(blob, blob_n, &zn, 19);
    free(blob); free(idx);
    *outn = 2 + zn;
    uint8_t *out = xmalloc(*outn);
    out[0] = (uint8_t)(ncol & 255);
    out[1] = (uint8_t)(ncol >> 8);
    memcpy(out + 2, z, zn);
    free(z);
    return out;
}

static int decode_palette(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    if (inn < 2) return 0;
    int ncol = in[0] | (in[1] << 8);
    if (ncol < 1 || ncol > 4096) return 0;
    int n = w * h;
    size_t blob_n = (size_t)ncol * 4 + (ncol <= 256 ? (size_t)n : (size_t)n * 2);
    int ok = 1;
    uint8_t *blob = zstd_unpack(in + 2, inn - 2, blob_n, &ok);
    if (!ok) return 0;
    uint16_t *idx = xmalloc(sizeof(uint16_t) * (size_t)n);
    for (int i = 0; i < n; i++) {
        int left = (i % w) ? idx[i - 1] : 0;
        int v;
        if (ncol <= 256) v = (left + blob[ncol * 4 + i]) & 255;
        else {
            int d = blob[ncol * 4 + i * 2] | (blob[ncol * 4 + i * 2 + 1] << 8);
            v = (left + d) & 65535;
        }
        if (v >= ncol) { free(blob); free(idx); return 0; }
        idx[i] = (uint16_t)v;
        uint8_t *pal = blob + v * 4;
        rgba[i * 4 + 0] = pal[0];
        rgba[i * 4 + 1] = pal[1];
        rgba[i * 4 + 2] = pal[2];
        rgba[i * 4 + 3] = pal[3];
    }
    free(blob); free(idx);
    return 1;
}

/* ---------- LZ pixel match mode ---------- */

static uint32_t pix_hash(const uint8_t *p) {
    uint32_t k = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    return k * 2654435761u;
}

static uint8_t *encode_lz(const uint8_t *rgba, int w, int h, size_t *outn) {
    int n = w * h;
    int hash_bits = 16;
    int hash_sz = 1 << hash_bits;
    int *head = xmalloc(sizeof(int) * (size_t)hash_sz);
    int *prev = xmalloc(sizeof(int) * (size_t)n);
    for (int i = 0; i < hash_sz; i++) head[i] = -1;
    /* token stream: 0 = literal pixel (4 bytes), 1 = match u16 len, u32 dist */
    size_t cap = (size_t)n * 6 + 16;
    uint8_t *tok = xmalloc(cap);
    size_t tn = 0;
    int i = 0;
    int chain_lim = g_fast ? 16 : 64;
    while (i < n) {
        int best_len = 0, best_dist = 0;
        if (i + 3 < n) {
            uint32_t hv = pix_hash(rgba + i * 4) & (uint32_t)(hash_sz - 1);
            int cand = head[hv];
            int steps = 0;
            while (cand >= 0 && steps < chain_lim) {
                int maxl = n - i;
                if (maxl > 65535) maxl = 65535;
                int L = 0;
                while (L < maxl && memcmp(rgba + (cand + L) * 4, rgba + (i + L) * 4, 4) == 0) L++;
                if (L > best_len) { best_len = L; best_dist = i - cand; }
                cand = prev[cand];
                steps++;
            }
        }
        if (best_len >= 4) {
            if (tn + 7 > cap) { cap *= 2; tok = xrealloc(tok, cap); }
            tok[tn++] = 1;
            tok[tn++] = (uint8_t)best_len;
            tok[tn++] = (uint8_t)(best_len >> 8);
            tok[tn++] = (uint8_t)best_dist;
            tok[tn++] = (uint8_t)(best_dist >> 8);
            tok[tn++] = (uint8_t)(best_dist >> 16);
            tok[tn++] = (uint8_t)(best_dist >> 24);
            for (int k = 0; k < best_len; k++) {
                int pos = i + k;
                uint32_t hv = pix_hash(rgba + pos * 4) & (uint32_t)(hash_sz - 1);
                prev[pos] = head[hv];
                head[hv] = pos;
            }
            i += best_len;
        } else {
            if (tn + 5 > cap) { cap *= 2; tok = xrealloc(tok, cap); }
            tok[tn++] = 0;
            memcpy(tok + tn, rgba + i * 4, 4);
            tn += 4;
            uint32_t hv = pix_hash(rgba + i * 4) & (uint32_t)(hash_sz - 1);
            prev[i] = head[hv];
            head[hv] = i;
            i++;
        }
    }
    size_t zn = 0;
    uint8_t *z = zstd_pack(tok, tn, &zn, g_fast ? 12 : 19);
    free(tok); free(head); free(prev);
    *outn = zn;
    return z;
}

static int decode_lz(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    int n = w * h;
    size_t raw_guess = (size_t)n * 6 + 16;
    /* decompress with growing buffer */
    size_t cap = raw_guess;
    uint8_t *tok = NULL;
    size_t tn = 0;
    for (;;) {
        tok = xmalloc(cap);
        size_t r = ZSTD_decompress(tok, cap, in, inn);
        if (!ZSTD_isError(r)) { tn = r; break; }
        free(tok);
        if (cap > (size_t)n * 16 + 1024) return 0;
        cap *= 2;
    }
    int i = 0;
    size_t p = 0;
    while (i < n) {
        if (p >= tn) { free(tok); return 0; }
        uint8_t tag = tok[p++];
        if (tag == 0) {
            if (p + 4 > tn) { free(tok); return 0; }
            memcpy(rgba + i * 4, tok + p, 4);
            p += 4;
            i++;
        } else if (tag == 1) {
            if (p + 6 > tn) { free(tok); return 0; }
            int len = tok[p] | (tok[p + 1] << 8); p += 2;
            int dist = (int)((uint32_t)tok[p] | ((uint32_t)tok[p + 1] << 8) |
                             ((uint32_t)tok[p + 2] << 16) | ((uint32_t)tok[p + 3] << 24));
            p += 4;
            if (len < 4 || dist < 1 || dist > i || i + len > n) { free(tok); return 0; }
            for (int k = 0; k < len; k++)
                memcpy(rgba + (i + k) * 4, rgba + (i - dist + k) * 4, 4);
            i += len;
        } else { free(tok); return 0; }
    }
    free(tok);
    return p == tn;
}

/* ---------- adaptive binary range coder (MODE_ARI) ---------- */

typedef struct {
    uint64_t low;
    uint32_t range;
    uint8_t cache;
    uint64_t cache_size;
    uint8_t *out;
    size_t len, cap;
} RcEnc;

typedef struct {
    uint32_t range, code;
    const uint8_t *p, *end;
    int bad;
} RcDec;

static void rc_emit(RcEnc *e, uint8_t b) {
    if (e->len == e->cap) {
        e->cap *= 2;
        e->out = xrealloc(e->out, e->cap);
    }
    e->out[e->len++] = b;
}

static void rc_enc_init(RcEnc *e) {
    e->low = 0;
    e->range = 0xffffffffu;
    e->cache = 0;
    e->cache_size = 1;
    e->cap = 1 << 16;
    e->len = 0;
    e->out = xmalloc(e->cap);
}

static void rc_shift_low(RcEnc *e) {
    if ((uint32_t)e->low < 0xff000000u || (uint32_t)(e->low >> 32) != 0) {
        uint8_t temp = e->cache;
        do {
            rc_emit(e, (uint8_t)(temp + (uint8_t)(e->low >> 32)));
            temp = 0xff;
        } while (--e->cache_size);
        e->cache = (uint8_t)((uint32_t)e->low >> 24);
    }
    e->cache_size++;
    e->low = (uint32_t)(e->low << 8);
}

static void rc_encode_bit_p(RcEnc *e, uint16_t p0, int bit) {
    uint32_t bound = (e->range >> 12) * p0;
    if (!bit) {
        e->range = bound;
    } else {
        e->low += bound;
        e->range -= bound;
    }
    while (e->range < (1u << 24)) {
        e->range <<= 8;
        rc_shift_low(e);
    }
}

static void adapt_prob(uint16_t *prob, int bit) {
    if (!bit) *prob = (uint16_t)(*prob + ((4096 - *prob) >> 4));
    else *prob = (uint16_t)(*prob - (*prob >> 4));
}

static void rc_encode_bit(RcEnc *e, uint16_t *prob, int bit) {
    rc_encode_bit_p(e, *prob, bit);
    adapt_prob(prob, bit);
}

static void rc_enc_finish(RcEnc *e) {
    for (int i = 0; i < 5; i++) rc_shift_low(e);
}

static int rc_dec_init(RcDec *d, const uint8_t *p, size_t n) {
    if (n < 5) return 0;
    d->range = 0xffffffffu;
    d->code = 0;
    d->p = p;
    d->end = p + n;
    d->bad = 0;
    d->p++; /* first byte is 0 from encoder init path; still consume 5 */
    for (int i = 0; i < 4; i++) {
        if (d->p >= d->end) return 0;
        d->code = (d->code << 8) | *d->p++;
    }
    return 1;
}

static int rc_decode_bit_p(RcDec *d, uint16_t p0) {
    uint32_t bound = (d->range >> 12) * p0;
    int bit;
    if (d->code < bound) {
        d->range = bound;
        bit = 0;
    } else {
        d->code -= bound;
        d->range -= bound;
        bit = 1;
    }
    while (d->range < (1u << 24)) {
        d->range <<= 8;
        uint8_t b = 0;
        if (d->p < d->end) b = *d->p++;
        else d->bad = 1;
        d->code = (d->code << 8) | b;
    }
    return bit;
}

static int rc_decode_bit(RcDec *d, uint16_t *prob) {
    int bit = rc_decode_bit_p(d, *prob);
    adapt_prob(prob, bit);
    return bit;
}

static unsigned zigzag32(int r) {
    return r >= 0 ? (unsigned)r * 2u : (unsigned)(-r) * 2u - 1u;
}
static int unzigzag32(unsigned u) {
    return (u & 1u) ? -(int)((u + 1u) >> 1) : (int)(u >> 1);
}

#define ARI_NCTX 729
#define ARI_FINE (6561 * 4)
#define ARI_BITS 11
#define ARI_MIX_CAP 256
#define ARI_MIX_COARSE 4

static int qls(int v) {
    if (v <= -21) return -4;
    if (v <= -7) return -3;
    if (v <= -3) return -2;
    if (v < 0) return -1;
    if (v == 0) return 0;
    if (v < 3) return 1;
    if (v < 7) return 2;
    if (v < 21) return 3;
    return 4;
}

/* JPEG-LS style context with sign canonicalization. Returns context and sets *sign to +1/-1. */
static int ari_ctx_sign(const int16_t *p, int w, int h, int x, int y, int *sign) {
    int mid = 0;
    int W = pred_left(p, w, h, x, y, mid);
    int N = pred_up(p, w, h, x, y, mid);
    int NW = plane_at(p, w, h, x - 1, y - 1, W);
    int WW = plane_at(p, w, h, x - 2, y, W);
    int NE = plane_at(p, w, h, x + 1, y - 1, N);
    int q1 = qls(W - WW);
    int q2 = qls(NW - W);
    int q3 = qls(N - NW);
    int q4 = qls(NE - N);
    (void)q4;
    *sign = 1;
    if (q1 < 0 || (q1 == 0 && q2 < 0) || (q1 == 0 && q2 == 0 && q3 < 0)) {
        q1 = -q1; q2 = -q2; q3 = -q3;
        *sign = -1;
    }
    int ctx = (q1 + 4) + 9 * (q2 + 4) + 81 * (q3 + 4);
    if (ctx < 0) ctx = 0;
    if (ctx >= ARI_NCTX) ctx = ARI_NCTX - 1;
    return ctx;
}

static void ari_contexts(const int16_t *p, int w, int h, int x, int y, int prev_res,
                         int *coarse, int *midctx, int *fine, int *sign) {
    int mid = 0;
    int W = pred_left(p, w, h, x, y, mid);
    int N = pred_up(p, w, h, x, y, mid);
    int NW = plane_at(p, w, h, x - 1, y - 1, W);
    int WW = plane_at(p, w, h, x - 2, y, W);
    int NE = plane_at(p, w, h, x + 1, y - 1, N);
    int q1 = qls(W - WW);
    int q2 = qls(NW - W);
    int q3 = qls(N - NW);
    int q4 = qls(NE - N);
    *sign = 1;
    if (q1 < 0 || (q1 == 0 && q2 < 0) || (q1 == 0 && q2 == 0 && q3 < 0)) {
        q1 = -q1; q2 = -q2; q3 = -q3; q4 = -q4;
        *sign = -1;
    }
    *coarse = (q1 + 4) + 9 * (q2 + 4) + 81 * (q3 + 4);
    *midctx = *coarse + 729 * (q4 + 4);
    int eb = 0;
    int ar = absi(prev_res);
    if (ar > 2) eb++;
    if (ar > 8) eb++;
    if (ar > 24) eb++;
    *fine = (*midctx) * 2 + (eb ? 1 : 0);
}

#define ARI_MID 6561

typedef struct {
    uint16_t zero[ARI_NCTX];
    uint16_t unary[ARI_NCTX][ARI_BITS];
    uint16_t mant[ARI_NCTX][ARI_BITS];
} AriProb;

typedef struct {
    uint16_t z0[ARI_MID], zt[ARI_MID];
    uint16_t u0[ARI_MID][ARI_BITS], ut[ARI_MID][ARI_BITS];
    uint16_t m0[ARI_MID][ARI_BITS], mt[ARI_MID][ARI_BITS];
} AriMid;

typedef struct {
    uint16_t z0[ARI_FINE], zt[ARI_FINE];
    uint16_t u0[ARI_FINE][ARI_BITS], ut[ARI_FINE][ARI_BITS];
    uint16_t m0[ARI_FINE][ARI_BITS], mt[ARI_FINE][ARI_BITS];
} AriFine;

static void ari_prob_init(AriProb *p) {
    for (int c = 0; c < ARI_NCTX; c++) {
        p->zero[c] = 2048;
        for (int b = 0; b < ARI_BITS; b++) {
            p->unary[c][b] = 2048;
            p->mant[c][b] = 2048;
        }
    }
}
static void ari_mid_init(AriMid *p) { memset(p, 0, sizeof(*p)); }

static void ari_fine_init(AriFine *p) {
    memset(p, 0, sizeof(*p));
}

static uint16_t count_prob(uint16_t z, uint16_t t) {
    unsigned p = (unsigned)(((uint64_t)z * 4096u + (t + 2) / 2) / (t + 2));
    if (t == 0) p = 2048;
    if (p < 1) p = 1;
    if (p > 4095) p = 4095;
    return (uint16_t)p;
}

static uint16_t count_mix(uint16_t z, uint16_t t, uint16_t pc, unsigned prior) {
    uint64_t num = (uint64_t)z * 4096u + (uint64_t)prior * pc;
    uint64_t den = (uint64_t)t + prior;
    unsigned p = (unsigned)((num + den / 2) / den);
    if (p < 1) p = 1;
    if (p > 4095) p = 4095;
    return (uint16_t)p;
}

static int g_stretch[4096];
static uint16_t g_squash[4096];
static int g_tables_ready = 0;

static void init_logit_tables(void) {
    if (g_tables_ready) return;
    for (int i = 0; i < 4096; i++) {
        double p = (i + 0.5) / 4096.0;
        double s = log(p / (1.0 - p)) * 256.0;
        int si = (int)(s + (s >= 0 ? 0.5 : -0.5));
        if (si < -2047) si = -2047;
        if (si > 2047) si = 2047;
        g_stretch[i] = si;
    }
    for (int s = -2048; s < 2048; s++) {
        double p = 1.0 / (1.0 + exp(-(double)s / 256.0));
        int pi = (int)(p * 4096.0 + 0.5);
        if (pi < 1) pi = 1;
        if (pi > 4095) pi = 4095;
        g_squash[s + 2048] = (uint16_t)pi;
    }
    g_tables_ready = 1;
}

static uint16_t logistic_mix(uint16_t pf, uint16_t pc, unsigned nf) {
    init_logit_tables();
    int wf = (int)nf;
    if (wf > 48) wf = 48;
    int wc = 16;
    int s = (wf * g_stretch[pf] + wc * g_stretch[pc]) / (wf + wc);
    if (s < -2047) s = -2047;
    if (s > 2047) s = 2047;
    return g_squash[s + 2048];
}

static uint16_t hier_prob(uint16_t fz, uint16_t ft, uint16_t pc) {
    return count_mix(fz, ft, pc, 28);
}

static void count_update(uint16_t *z, uint16_t *t, int bit) {
    if (*t >= 1024) {
        *z = (uint16_t)((*z + 1) >> 1);
        *t = (uint16_t)((*t + 1) >> 1);
    }
    if (bit == 0) (*z)++;
    (*t)++;
}

static void mix_encode_bit(RcEnc *e, uint16_t *fz, uint16_t *ft, uint16_t *pc, int bit) {
    uint16_t p0 = hier_prob(*fz, *ft, *pc);
    rc_encode_bit_p(e, p0, bit);
    count_update(fz, ft, bit);
    adapt_prob(pc, bit);
}

static int mix_decode_bit(RcDec *d, uint16_t *fz, uint16_t *ft, uint16_t *pc) {
    int bit = rc_decode_bit_p(d, hier_prob(*fz, *ft, *pc));
    count_update(fz, ft, bit);
    adapt_prob(pc, bit);
    return bit;
}

static void ari_encode_u(RcEnc *e, AriFine *fine, AriMid *mid, AriProb *coarse,
                         int fctx, int mctx, int cctx, unsigned u) {
    (void)mid; (void)mctx;
    if (u == 0) {
        mix_encode_bit(e, &fine->z0[fctx], &fine->zt[fctx], &coarse->zero[cctx], 0);
        return;
    }
    mix_encode_bit(e, &fine->z0[fctx], &fine->zt[fctx], &coarse->zero[cctx], 1);
    int k = 0;
    unsigned t = u;
    while (t > 1) { t >>= 1; k++; }
    for (int i = 0; i < k; i++)
        mix_encode_bit(e, &fine->u0[fctx][i], &fine->ut[fctx][i], &coarse->unary[cctx][i], 1);
    if (k < ARI_BITS - 1)
        mix_encode_bit(e, &fine->u0[fctx][k], &fine->ut[fctx][k], &coarse->unary[cctx][k], 0);
    for (int i = k - 1; i >= 0; i--)
        mix_encode_bit(e, &fine->m0[fctx][i], &fine->mt[fctx][i], &coarse->mant[cctx][i], (int)((u >> i) & 1u));
}

static unsigned ari_decode_u(RcDec *d, AriFine *fine, AriMid *mid, AriProb *coarse,
                             int fctx, int mctx, int cctx) {
    (void)mid; (void)mctx;
    if (mix_decode_bit(d, &fine->z0[fctx], &fine->zt[fctx], &coarse->zero[cctx]) == 0) return 0;
    int k = 0;
    while (k < ARI_BITS - 1 &&
           mix_decode_bit(d, &fine->u0[fctx][k], &fine->ut[fctx][k], &coarse->unary[cctx][k]) == 1) k++;
    unsigned u = 1u;
    for (int i = k - 1; i >= 0; i--)
        u = (u << 1) | (unsigned)mix_decode_bit(d, &fine->m0[fctx][i], &fine->mt[fctx][i], &coarse->mant[cctx][i]);
    if (k == 0) u = 1;
    return u;
}

static uint8_t *encode_ari_mode(const uint8_t *rgba, int w, int h, int xf, int pred_id, size_t *outn) {
    Planes pl;
    rgba_to_planes(rgba, w, h, xf, &pl);
    RcEnc rc;
    rc_enc_init(&rc);
    AriProb *probs = xmalloc(sizeof(AriProb) * 4);
    AriMid *mids = xmalloc(sizeof(AriMid) * 4);
    AriFine *fines = xmalloc(sizeof(AriFine) * 4);
    for (int pc = 0; pc < 4; pc++) { ari_prob_init(&probs[pc]); ari_mid_init(&mids[pc]); ari_fine_init(&fines[pc]); }

    int16_t *prev_plane_res = xmalloc(sizeof(int16_t) * (size_t)pl.n);
    memset(prev_plane_res, 0, sizeof(int16_t) * (size_t)pl.n);

    /* Code alpha first, then color planes, so chroma can see earlier residuals. */
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        int mid = plane_mid(&pl, c);
        int16_t *rec = pl.p[c];
        WpState wp; wp_init(&wp);
        int prev = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth = rec[i];
                int r = truth - pr;
                int sign = 1, cctx = 0, mctx = 0, fctx = 0;
                ari_contexts(rec, w, h, x, y, prev, &cctx, &mctx, &fctx, &sign);
                unsigned u = zigzag32(r * sign);
                if (u >= (1u << ARI_BITS)) die("ari residual overflow");
                ari_encode_u(&rc, &fines[c], &mids[c], &probs[c], fctx, mctx, cctx, u);
                prev = r;
                prev_plane_res[i] = (int16_t)r;
                if (pred_id == 6) {
                    int NN = pred_up(rec, w, h, x, y, mid);
                    int WW = pred_left(rec, w, h, x, y, mid);
                    int NE = plane_at(rec, w, h, x + 1, y - 1, NN);
                    int M = pred_med(rec, w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
    }
    rc_enc_finish(&rc);
    free(prev_plane_res);
    free(probs); free(mids); free(fines);
    planes_free(&pl);
    *outn = 2 + rc.len;
    uint8_t *out = xmalloc(*outn);
    out[0] = (uint8_t)xf;
    out[1] = (uint8_t)pred_id;
    memcpy(out + 2, rc.out, rc.len);
    free(rc.out);
    return out;
}

static uint8_t *encode_ari_tile_mode(const uint8_t *rgba, int w, int h, int xf, size_t *outn) {
    Planes pl;
    rgba_to_planes(rgba, w, h, xf, &pl);
    int tx = (w + HPG_TILE - 1) / HPG_TILE;
    int ty = (h + HPG_TILE - 1) / HPG_TILE;
    int ntiles = tx * ty;
    uint8_t *map = xmalloc((size_t)ntiles * 4);
    for (int c = 0; c < 4; c++) {
        int mid = plane_mid(&pl, c);
        for (int tyi = 0; tyi < ty; tyi++) {
            for (int txi = 0; txi < tx; txi++) {
                int best = 3, best_sad = 0x7fffffff;
                for (int pid = 0; pid <= 5; pid++) {
                    int sad = 0;
                    int y0 = tyi * HPG_TILE, x0 = txi * HPG_TILE;
                    int y1 = y0 + HPG_TILE; if (y1 > h) y1 = h;
                    int x1 = x0 + HPG_TILE; if (x1 > w) x1 = w;
                    for (int y = y0; y < y1; y++) {
                        for (int x = x0; x < x1; x++) {
                            int pr = apply_pred_id(pid, pl.p[c], w, h, x, y, mid, NULL);
                            pr = clampi(pr, pl.lo[c], pl.hi[c]);
                            sad += absi(pl.p[c][y * w + x] - pr);
                        }
                    }
                    if (sad < best_sad) { best_sad = sad; best = pid; }
                }
                map[(tyi * tx + txi) * 4 + c] = (uint8_t)best;
            }
        }
    }
    size_t map_z_n = 0;
    uint8_t *map_z = zstd_pack(map, (size_t)ntiles * 4, &map_z_n, 19);

    RcEnc rc;
    rc_enc_init(&rc);
    AriProb *probs = xmalloc(sizeof(AriProb) * 4);
    AriMid *mids = xmalloc(sizeof(AriMid) * 4);
    AriFine *fines = xmalloc(sizeof(AriFine) * 4);
    for (int pc = 0; pc < 4; pc++) { ari_prob_init(&probs[pc]); ari_mid_init(&mids[pc]); ari_fine_init(&fines[pc]); }
    int16_t *prev_plane_res = xmalloc(sizeof(int16_t) * (size_t)pl.n);
    memset(prev_plane_res, 0, sizeof(int16_t) * (size_t)pl.n);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        int mid = plane_mid(&pl, c);
        int16_t *rec = pl.p[c];
        int prev = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int pid = map[((y / HPG_TILE) * tx + (x / HPG_TILE)) * 4 + c];
                int pr = apply_pred_id(pid, rec, w, h, x, y, mid, NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth = rec[i];
                int r = truth - pr;
                int sign = 1, cctx = 0, mctx = 0, fctx = 0;
                ari_contexts(rec, w, h, x, y, prev, &cctx, &mctx, &fctx, &sign);
                unsigned u = zigzag32(r * sign);
                if (u >= (1u << ARI_BITS)) die("ari residual overflow");
                ari_encode_u(&rc, &fines[c], &mids[c], &probs[c], fctx, mctx, cctx, u);
                prev = r;
                prev_plane_res[i] = (int16_t)r;
            }
        }
    }
    rc_enc_finish(&rc);
    free(prev_plane_res);
    free(probs); free(mids); free(fines);
    planes_free(&pl);
    *outn = 1 + 4 + map_z_n + rc.len;
    uint8_t *out = xmalloc(*outn);
    uint8_t *op = out;
    *op++ = (uint8_t)xf;
    wr_u32(&op, (uint32_t)map_z_n);
    memcpy(op, map_z, map_z_n); op += map_z_n;
    memcpy(op, rc.out, rc.len);
    free(map); free(map_z); free(rc.out);
    return out;
}

static int decode_ari_tile_mode(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    if (inn < 6) return 0;
    int xf = in[0];
    if (xf > 2) return 0;
    const uint8_t *p = in + 1, *end = in + inn;
    int ok = 1;
    uint32_t map_z_n = rd_u32(&p, end, &ok);
    if (!ok || p + map_z_n > end) return 0;
    int tx = (w + HPG_TILE - 1) / HPG_TILE;
    int ty = (h + HPG_TILE - 1) / HPG_TILE;
    uint8_t *map = zstd_unpack(p, map_z_n, (size_t)tx * ty * 4, &ok);
    p += map_z_n;
    if (!ok) return 0;

    Planes pl;
    pl.w = w; pl.h = h; pl.n = w * h;
    for (int c = 0; c < 4; c++) {
        pl.p[c] = xmalloc(sizeof(int16_t) * (size_t)pl.n);
        memset(pl.p[c], 0, sizeof(int16_t) * (size_t)pl.n);
    }
    if (xf == XF_YCOCG) {
        pl.lo[0] = 0; pl.hi[0] = 255;
        pl.lo[1] = -255; pl.hi[1] = 255;
        pl.lo[2] = -255; pl.hi[2] = 255;
    } else {
        for (int c = 0; c < 3; c++) { pl.lo[c] = 0; pl.hi[c] = 255; }
    }
    pl.lo[3] = 0; pl.hi[3] = 255;

    RcDec rc;
    if (!rc_dec_init(&rc, p, (size_t)(end - p))) { free(map); planes_free(&pl); return 0; }
    AriProb *probs = xmalloc(sizeof(AriProb) * 4);
    AriMid *mids = xmalloc(sizeof(AriMid) * 4);
    AriFine *fines = xmalloc(sizeof(AriFine) * 4);
    for (int pc = 0; pc < 4; pc++) { ari_prob_init(&probs[pc]); ari_mid_init(&mids[pc]); ari_fine_init(&fines[pc]); }
    int16_t *prev_plane_res = xmalloc(sizeof(int16_t) * (size_t)pl.n);
    memset(prev_plane_res, 0, sizeof(int16_t) * (size_t)pl.n);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        int mid = plane_mid(&pl, c);
        int16_t *rec = pl.p[c];
        int prev = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int pid = map[((y / HPG_TILE) * tx + (x / HPG_TILE)) * 4 + c];
                if (pid > 5) { free(prev_plane_res); free(map); planes_free(&pl); return 0; }
                int sign = 1, cctx = 0, mctx = 0, fctx = 0;
                ari_contexts(rec, w, h, x, y, prev, &cctx, &mctx, &fctx, &sign);
                unsigned u = ari_decode_u(&rc, &fines[c], &mids[c], &probs[c], fctx, mctx, cctx);
                int r = unzigzag32(u) * sign;
                int pr = apply_pred_id(pid, rec, w, h, x, y, mid, NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth = pr + r;
                if (truth < pl.lo[c] || truth > pl.hi[c]) {
                    free(prev_plane_res); free(map); planes_free(&pl); return 0;
                }
                rec[i] = (int16_t)truth;
                prev = r;
                prev_plane_res[i] = (int16_t)r;
            }
        }
    }
    int good = !rc.bad;
    free(prev_plane_res);
    free(probs); free(mids); free(fines);
    free(map);
    if (!good) { planes_free(&pl); return 0; }
    planes_to_rgba(&pl, xf, rgba);
    planes_free(&pl);
    return 1;
}

static int decode_ari_mode(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    if (inn < 7) return 0;
    int xf = in[0], pred_id = in[1];
    if (xf > 2 || pred_id > 6) return 0;
    Planes pl;
    pl.w = w; pl.h = h; pl.n = w * h;
    for (int c = 0; c < 4; c++) {
        pl.p[c] = xmalloc(sizeof(int16_t) * (size_t)pl.n);
        memset(pl.p[c], 0, sizeof(int16_t) * (size_t)pl.n);
    }
    if (xf == XF_YCOCG) {
        pl.lo[0] = 0; pl.hi[0] = 255;
        pl.lo[1] = -255; pl.hi[1] = 255;
        pl.lo[2] = -255; pl.hi[2] = 255;
    } else {
        for (int c = 0; c < 3; c++) { pl.lo[c] = 0; pl.hi[c] = 255; }
    }
    pl.lo[3] = 0; pl.hi[3] = 255;

    RcDec rc;
    if (!rc_dec_init(&rc, in + 2, inn - 2)) { planes_free(&pl); return 0; }
    AriProb *probs = xmalloc(sizeof(AriProb) * 4);
    AriMid *mids = xmalloc(sizeof(AriMid) * 4);
    AriFine *fines = xmalloc(sizeof(AriFine) * 4);
    for (int pc = 0; pc < 4; pc++) { ari_prob_init(&probs[pc]); ari_mid_init(&mids[pc]); ari_fine_init(&fines[pc]); }
    int16_t *prev_plane_res = xmalloc(sizeof(int16_t) * (size_t)pl.n);
    memset(prev_plane_res, 0, sizeof(int16_t) * (size_t)pl.n);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        int mid = plane_mid(&pl, c);
        int16_t *rec = pl.p[c];
        WpState wp; wp_init(&wp);
        int prev = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int sign = 1, cctx = 0, mctx = 0, fctx = 0;
                ari_contexts(rec, w, h, x, y, prev, &cctx, &mctx, &fctx, &sign);
                unsigned u = ari_decode_u(&rc, &fines[c], &mids[c], &probs[c], fctx, mctx, cctx);
                int r = unzigzag32(u) * sign;
                int pr = apply_pred_id(pred_id, rec, w, h, x, y, mid, pred_id == 6 ? &wp : NULL);
                pr = clampi(pr, pl.lo[c], pl.hi[c]);
                int truth = pr + r;
                if (truth < pl.lo[c] || truth > pl.hi[c]) {
                    free(prev_plane_res); planes_free(&pl); return 0;
                }
                rec[i] = (int16_t)truth;
                prev = r;
                prev_plane_res[i] = (int16_t)r;
                if (pred_id == 6) {
                    int NN = pred_up(rec, w, h, x, y, mid);
                    int WW = pred_left(rec, w, h, x, y, mid);
                    int NE = plane_at(rec, w, h, x + 1, y - 1, NN);
                    int M = pred_med(rec, w, h, x, y, mid);
                    wp_update(&wp, NN, WW, NE, M, truth);
                }
            }
        }
    }
    int ok = !rc.bad;
    free(prev_plane_res);
    free(probs); free(mids); free(fines);
    if (!ok) { planes_free(&pl); return 0; }
    planes_to_rgba(&pl, xf, rgba);
    planes_free(&pl);
    return 1;
}

static uint8_t *encode_jls_mode(const uint8_t *rgba, int w, int h, size_t *outn) {
    /* Subtract-green planes, MED prediction, JPEG-LS contexts, static rANS. */
    Planes pl;
    rgba_to_planes(rgba, w, h, XF_SG, &pl);
    size_t parts_n[4];
    uint8_t *parts[4];
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        uint8_t *sym = xmalloc((size_t)pl.n);
        uint16_t *ctx = xmalloc(sizeof(uint16_t) * (size_t)pl.n);
        int16_t *rec = pl.p[c];
        int mid = plane_mid(&pl, c);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int sign = 1;
                ctx[i] = (uint16_t)ari_ctx_sign(rec, w, h, x, y, &sign);
                int pr = pred_med(rec, w, h, x, y, mid);
                pr = clampi(pr, 0, 255);
                int truth = rec[i];
                int r = truth - pr;
                if (r > 128) r -= 256;
                if (r < -128) r += 256;
                r *= sign;
                sym[i] = (uint8_t)(r + 128);
            }
        }
        parts[c] = rans_encode_stream16(sym, ctx, pl.n, 729, 256, &parts_n[c]);
        free(sym); free(ctx);
    }
    size_t total = 0;
    for (int c = 0; c < 4; c++) total += 4 + parts_n[c];
    uint8_t *out = xmalloc(total);
    uint8_t *op = out;
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        wr_u32(&op, (uint32_t)parts_n[c]);
        memcpy(op, parts[c], parts_n[c]);
        op += parts_n[c];
        free(parts[c]);
    }
    planes_free(&pl);
    *outn = total;
    return out;
}

static int decode_jls_mode(const uint8_t *in, size_t inn, uint8_t *rgba, int w, int h) {
    Planes pl;
    pl.w = w; pl.h = h; pl.n = w * h;
    for (int c = 0; c < 4; c++) {
        pl.p[c] = xmalloc(sizeof(int16_t) * (size_t)pl.n);
        memset(pl.p[c], 0, sizeof(int16_t) * (size_t)pl.n);
        pl.lo[c] = 0; pl.hi[c] = 255;
    }
    const uint8_t *p = in, *end = in + inn;
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        int ok = 1;
        uint32_t part_n = rd_u32(&p, end, &ok);
        if (!ok || p + part_n > end) { planes_free(&pl); return 0; }
        /* Interleaved rANS decode: context depends on reconstructed neighbors. */
        const uint8_t *lp = p, *lend = p + part_n;
        uint32_t tab_z_n = rd_u32(&lp, lend, &ok);
        uint32_t rans_n = rd_u32(&lp, lend, &ok);
        if (!ok || lp + tab_z_n + rans_n > lend) { planes_free(&pl); return 0; }
        size_t tab_raw_n = 4 + 729 * 256 * 2;
        uint8_t *tab_raw = zstd_unpack(lp, tab_z_n, tab_raw_n, &ok);
        lp += tab_z_n;
        if (!ok) { planes_free(&pl); return 0; }
        const uint8_t *tp = tab_raw, *tend = tab_raw + tab_raw_n;
        int nctx = rd_u16(&tp, tend, &ok);
        int span = rd_u16(&tp, tend, &ok);
        if (!ok || nctx != 729 || span != 256) { free(tab_raw); planes_free(&pl); return 0; }
        Hist *H = xmalloc(sizeof(Hist) * 729);
        for (int k = 0; k < 729; k++) {
            uint32_t sum = 0;
            for (int s = 0; s < 256; s++) {
                H[k].freq[s] = rd_u16(&tp, tend, &ok);
                sum += H[k].freq[s];
            }
            if (!ok || sum != HPG_RANS_M) { free(H); free(tab_raw); planes_free(&pl); return 0; }
            uint32_t cum = 0;
            for (int s = 0; s < 256; s++) {
                H[k].cum[s] = (uint16_t)cum;
                cum += H[k].freq[s];
                for (uint32_t t = H[k].cum[s]; t < cum; t++) H[k].slot[t] = (uint16_t)s;
            }
            H[k].cum[256] = (uint16_t)HPG_RANS_M;
        }
        free(tab_raw);
        if (rans_n < 4) { free(H); planes_free(&pl); return 0; }
        const uint8_t *rp = lp;
        const uint8_t *rend = lp + rans_n;
        uint32_t state = (uint32_t)rp[0] | ((uint32_t)rp[1] << 8) | ((uint32_t)rp[2] << 16) | ((uint32_t)rp[3] << 24);
        rp += 4;
        int16_t *rec = pl.p[c];
        int mid = 128;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int i = y * w + x;
                int sign = 1;
                int cid = ari_ctx_sign(rec, w, h, x, y, &sign);
                Hist *hh = &H[cid];
                uint32_t slot = state & (HPG_RANS_M - 1);
                int s = hh->slot[slot];
                uint32_t freq = hh->freq[s];
                uint32_t cum = hh->cum[s];
                if (freq == 0) { free(H); planes_free(&pl); return 0; }
                state = freq * (state >> HPG_RANS_BITS) + slot - cum;
                while (state < HPG_RANS_L) {
                    if (rp >= rend) { free(H); planes_free(&pl); return 0; }
                    state = (state << 8) | *rp++;
                }
                int r = ((int)s - 128) * sign;
                int pr = pred_med(rec, w, h, x, y, mid);
                int truth = (pr + r) & 255;
                rec[i] = (int16_t)truth;
            }
        }
        free(H);
        p += part_n;
    }
    planes_to_rgba(&pl, XF_SG, rgba);
    planes_free(&pl);
    return 1;
}

/* ---------- container ---------- */

static uint8_t *pack_file(int w, int h, int mode, const uint8_t *payload, size_t pn, uint32_t crc, size_t *outn) {
    *outn = 24 + pn;
    uint8_t *out = xmalloc(*outn);
    memcpy(out, HPG_MAGIC, 4);
    uint8_t *p = out + 4;
    wr_u32(&p, (uint32_t)w);
    wr_u32(&p, (uint32_t)h);
    *p++ = (uint8_t)mode;
    *p++ = 4; /* channels */
    *p++ = 0;
    *p++ = 0;
    wr_u32(&p, (uint32_t)pn);
    wr_u32(&p, crc);
    memcpy(out + 24, payload, pn);
    return out;
}

static int decode_image(const uint8_t *in, size_t inn, uint8_t **rgba_out, int *w_out, int *h_out);

static uint8_t *encode_image(const uint8_t *rgba, int w, int h, size_t *outn) {
    int n = w * h;
    uint32_t crc = crc32_bytes(rgba, (size_t)n * 4);
    uint8_t *best = NULL;
    size_t best_n = (size_t)-1;
    int best_mode = MODE_STORE;

    /* store */
    {
        size_t raw_n = (size_t)n * 4;
        size_t cand_n;
        uint8_t *cand = pack_file(w, h, MODE_STORE, rgba, raw_n, crc, &cand_n);
        best = cand; best_n = cand_n; best_mode = MODE_STORE;
    }

    /* palette */
    {
        size_t pn = 0;
        uint8_t *payload = encode_palette(rgba, w, h, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_PALETTE, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "palette %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_PALETTE; }
            else free(cand);
        }
    }

    /* LZ */
    {
        size_t pn = 0;
        uint8_t *payload = encode_lz(rgba, w, h, &pn);
        size_t cand_n;
        uint8_t *cand = pack_file(w, h, MODE_LZ, payload, pn, crc, &cand_n);
        free(payload);
        if (g_verbose) fprintf(stderr, "lz %zu\n", cand_n);
        if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_LZ; }
        else free(cand);
    }

    int xfs[3] = {XF_SG, XF_YCOCG, XF_NONE};
    int nxf = g_fast ? 2 : 3;
    int preds_zstd[3] = {5, 3, 6};
    int nz = g_fast ? 2 : 3;

    for (int xi = 0; xi < nxf; xi++) {
        for (int pi = 0; pi < nz; pi++) {
            size_t pn = 0;
            uint8_t *payload = encode_zstd_mode(rgba, w, h, xfs[xi], preds_zstd[pi], &pn);
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_ZSTD, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "zstd xf=%d pred=%d %zu\n", xfs[xi], preds_zstd[pi], cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_ZSTD; }
            else free(cand);
        }
        /* tile + wp */
        {
            size_t pn = 0;
            uint8_t *payload = encode_tile_mode(rgba, w, h, xfs[xi], &pn);
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_TILE, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "tile xf=%d %zu\n", xfs[xi], cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_TILE; }
            else free(cand);
        }
        if (!g_fast) {
            size_t pn = 0;
            uint8_t *payload = encode_wp_mode(rgba, w, h, xfs[xi], 6, &pn);
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_WP, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "wp xf=%d pred=6 %zu\n", xfs[xi], cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_WP; }
            else free(cand);

            pn = 0;
            payload = encode_wp_mode(rgba, w, h, xfs[xi], 5, &pn);
            cand = pack_file(w, h, MODE_WP, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "wp xf=%d pred=5 %zu\n", xfs[xi], cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_WP; }
            else free(cand);
        } else {
            size_t pn = 0;
            uint8_t *payload = encode_wp_mode(rgba, w, h, xfs[xi], 5, &pn);
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_WP, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "wp xf=%d pred=5 %zu\n", xfs[xi], cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_WP; }
            else free(cand);
        }
        {
            int ari_preds[2] = {3, 5};
            int nap = g_fast ? 1 : 2;
            for (int pi = 0; pi < nap; pi++) {
                size_t pn = 0;
                uint8_t *payload = encode_ari_mode(rgba, w, h, xfs[xi], ari_preds[pi], &pn);
                size_t cand_n;
                uint8_t *cand = pack_file(w, h, MODE_ARI, payload, pn, crc, &cand_n);
                free(payload);
                if (g_verbose) fprintf(stderr, "ari xf=%d pred=%d %zu\n", xfs[xi], ari_preds[pi], cand_n);
                if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_ARI; }
                else free(cand);
            }
        }
        if (!g_fast) {
            size_t pn = 0;
            uint8_t *payload = encode_ari_tile_mode(rgba, w, h, xfs[xi], &pn);
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_ARI_TILE, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "ari-tile xf=%d %zu\n", xfs[xi], cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_ARI_TILE; }
            else free(cand);
        }
    }

    {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_flat(rgba, w, h, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_FLAT, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "flat %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_FLAT; }
            else free(cand);
        }
    }
    {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_flat_cpal(rgba, w, h, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_FLAT_CPAL, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "flat-cpal %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_FLAT_CPAL; }
            else free(cand);
        }
    }
    {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_flat_cpal_wide(rgba, w, h, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_FLAT_WIDE, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "flat-wide %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_FLAT_WIDE; }
            else free(cand);
        }
    }
    {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_vset(rgba, w, h, g_fast, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_VSET, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "vset %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_VSET; }
            else free(cand);
        }
    }
    if (!g_fast) {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_photo(rgba, w, h, g_fast, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_PHOTO, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "photo %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_PHOTO; }
            else free(cand);
        }
    }

    if (!g_fast) {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_mix(rgba, w, h, g_fast, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_MIX, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "mix %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_MIX; }
            else free(cand);
        }
    }

    {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_tree(rgba, w, h, g_fast, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_TREE, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "tree %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_TREE; }
            else free(cand);
        }
    }
    if (!g_fast) {
        size_t pn = 0;
        uint8_t *payload = hpg_encode_tree_prev(rgba, w, h, g_fast, &pn);
        if (payload) {
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_TREE_PREV, payload, pn, crc, &cand_n);
            free(payload);
            if (g_verbose) fprintf(stderr, "tree-prev %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_TREE_PREV; }
            else free(cand);
        }
    }

    if (!g_fast) {
        size_t pn = 0;
        uint8_t *payload = encode_jls_mode(rgba, w, h, &pn);
        size_t cand_n;
        uint8_t *cand = pack_file(w, h, MODE_JLS, payload, pn, crc, &cand_n);
        free(payload);
        if (g_verbose) fprintf(stderr, "jls %zu\n", cand_n);
        if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_JLS; }
        else free(cand);
    }

    /* Opaque RGB store: useful when residuals cannot beat packed RGB. */
    {
        int opaque = 1;
        for (int i = 0; i < n; i++) if (rgba[i * 4 + 3] != 255) { opaque = 0; break; }
        if (opaque) {
            size_t rgb_n = (size_t)n * 3;
            uint8_t *rgb = xmalloc(rgb_n);
            for (int i = 0; i < n; i++) {
                rgb[i * 3 + 0] = rgba[i * 4 + 0];
                rgb[i * 3 + 1] = rgba[i * 4 + 1];
                rgb[i * 3 + 2] = rgba[i * 4 + 2];
            }
            size_t cand_n;
            uint8_t *cand = pack_file(w, h, MODE_RGB, rgb, rgb_n, crc, &cand_n);
            free(rgb);
            if (g_verbose) fprintf(stderr, "rgb-store %zu\n", cand_n);
            if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_RGB; }
            else free(cand);
        }
    }

    /* Code a varying alpha plane and the exact RGB separately. Hidden RGB stays. */
    if (!g_fast && g_split_depth == 0) {
        int varying = 0;
        for (int i = 0; i < n; i++) if (rgba[i * 4 + 3] != 255) { varying = 1; break; }
        if (varying) {
            uint8_t *alpha_img = xmalloc((size_t)n * 4);
            uint8_t *rgb_img = xmalloc((size_t)n * 4);
            for (int i = 0; i < n; i++) {
                uint8_t a = rgba[i * 4 + 3];
                alpha_img[i * 4 + 0] = a;
                alpha_img[i * 4 + 1] = a;
                alpha_img[i * 4 + 2] = a;
                alpha_img[i * 4 + 3] = 255;
                rgb_img[i * 4 + 0] = rgba[i * 4 + 0];
                rgb_img[i * 4 + 1] = rgba[i * 4 + 1];
                rgb_img[i * 4 + 2] = rgba[i * 4 + 2];
                rgb_img[i * 4 + 3] = 255;
            }
            g_split_depth = 1;
            size_t an = 0, rn = 0;
            uint8_t *af = encode_image(alpha_img, w, h, &an);
            uint8_t *rf = encode_image(rgb_img, w, h, &rn);
            g_split_depth = 0;
            free(alpha_img);
            free(rgb_img);
            if (af && rf) {
                size_t pn = 8 + an + rn;
                uint8_t *payload = xmalloc(pn);
                payload[0] = (uint8_t)an;
                payload[1] = (uint8_t)(an >> 8);
                payload[2] = (uint8_t)(an >> 16);
                payload[3] = (uint8_t)(an >> 24);
                memcpy(payload + 4, af, an);
                payload[4 + an + 0] = (uint8_t)rn;
                payload[4 + an + 1] = (uint8_t)(rn >> 8);
                payload[4 + an + 2] = (uint8_t)(rn >> 16);
                payload[4 + an + 3] = (uint8_t)(rn >> 24);
                memcpy(payload + 8 + an, rf, rn);
                size_t cand_n;
                uint8_t *cand = pack_file(w, h, MODE_SPLIT, payload, pn, crc, &cand_n);
                free(payload);
                if (g_verbose) fprintf(stderr, "split %zu\n", cand_n);
                if (cand_n < best_n) { free(best); best = cand; best_n = cand_n; best_mode = MODE_SPLIT; }
                else free(cand);
            }
            free(af);
            free(rf);
        }
    }

    (void)best_mode;
    *outn = best_n;
    return best;
}

static int decode_split(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    if (n < 8) return 0;
    uint32_t an = (uint32_t)in[0] | ((uint32_t)in[1] << 8) | ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
    if (4 + an + 4 > n) return 0;
    uint32_t rn = (uint32_t)in[4 + an] | ((uint32_t)in[5 + an] << 8) | ((uint32_t)in[6 + an] << 16) | ((uint32_t)in[7 + an] << 24);
    if (8 + an + rn != n) return 0;
    uint8_t *alpha_img = NULL, *rgb_img = NULL;
    int aw = 0, ah = 0, rw = 0, rh = 0;
    if (!decode_image(in + 4, an, &alpha_img, &aw, &ah)) return 0;
    if (!decode_image(in + 8 + an, rn, &rgb_img, &rw, &rh)) { free(alpha_img); return 0; }
    int ok = aw == w && ah == h && rw == w && rh == h;
    if (ok) {
        for (int i = 0; i < w * h; i++) {
            rgba[i * 4 + 0] = rgb_img[i * 4 + 0];
            rgba[i * 4 + 1] = rgb_img[i * 4 + 1];
            rgba[i * 4 + 2] = rgb_img[i * 4 + 2];
            rgba[i * 4 + 3] = alpha_img[i * 4 + 0];
        }
    }
    free(alpha_img);
    free(rgb_img);
    return ok;
}

static int decode_image(const uint8_t *in, size_t inn, uint8_t **rgba_out, int *w_out, int *h_out) {
    if (inn < 24 || memcmp(in, HPG_MAGIC, 4) != 0) return 0;
    const uint8_t *p = in + 4, *end = in + inn;
    int ok = 1;
    uint32_t w = rd_u32(&p, end, &ok);
    uint32_t h = rd_u32(&p, end, &ok);
    if (!ok || w == 0 || h == 0 || w > HPG_MAX_DIM || h > HPG_MAX_DIM) return 0;
    int mode = *p++;
    int ch = *p++;
    p += 2;
    uint32_t pn = rd_u32(&p, end, &ok);
    uint32_t crc = rd_u32(&p, end, &ok);
    if (!ok || ch != 4 || p + pn != in + inn) return 0;
    uint8_t *rgba = xmalloc((size_t)w * h * 4);
    int good = 0;
    if (mode == MODE_STORE) {
        if (pn == w * h * 4) { memcpy(rgba, p, pn); good = 1; }
    } else if (mode == MODE_PALETTE) good = decode_palette(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_LZ) good = decode_lz(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_ZSTD) good = decode_zstd_mode(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_TILE) good = decode_tile_mode(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_WP) good = decode_wp_mode(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_ARI) good = decode_ari_mode(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_ARI_TILE) good = decode_ari_tile_mode(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_JLS) good = decode_jls_mode(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_TREE) good = hpg_decode_tree(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_TREE_PREV) good = hpg_decode_tree_prev(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_FLAT) good = hpg_decode_flat(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_FLAT_CPAL) good = hpg_decode_flat_cpal(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_FLAT_WIDE) good = hpg_decode_flat_cpal_wide(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_VSET) good = hpg_decode_vset(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_PHOTO) good = hpg_decode_photo(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_MIX) good = hpg_decode_mix(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_SPLIT) good = decode_split(p, pn, rgba, (int)w, (int)h);
    else if (mode == MODE_RGB) {
        if (pn == w * h * 3) {
            for (uint32_t i = 0; i < w * h; i++) {
                rgba[i * 4 + 0] = p[i * 3 + 0];
                rgba[i * 4 + 1] = p[i * 3 + 1];
                rgba[i * 4 + 2] = p[i * 3 + 2];
                rgba[i * 4 + 3] = 255;
            }
            good = 1;
        }
    }
    if (!good) { free(rgba); return 0; }
    if (crc32_bytes(rgba, (size_t)w * h * 4) != crc) { free(rgba); return 0; }
    *rgba_out = rgba;
    *w_out = (int)w;
    *h_out = (int)h;
    return 1;
}

static void usage(void) {
    fprintf(stderr,
            "usage:\n"
            "  holopress-grok e <in.png> <out.gp> [--fast]\n"
            "  holopress-grok d <in.gp> <out.png>\n"
            "  holopress-grok e-raw W H [--fast]   # stdin RGBA8, stdout .gp\n"
            "  holopress-grok d-raw                # stdin .gp, stdout RGBA8\n");
}

int main(int argc, char **argv) {
    if (argc < 2) { usage(); return 1; }
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--fast")) g_fast = 1;
        if (!strcmp(argv[i], "--verbose")) g_verbose = 1;
    }
    if (getenv("HPG_VERBOSE")) g_verbose = 1;

    if (!strcmp(argv[1], "e") && argc >= 4) {
        uint8_t *rgba = NULL; int w, h;
        if (!load_png_rgba(argv[2], &rgba, &w, &h)) die("failed to read PNG");
        size_t n = 0;
        uint8_t *out = encode_image(rgba, w, h, &n);
        FILE *fp = fopen(argv[3], "wb");
        if (!fp) die("failed to write output");
        if (fwrite(out, 1, n, fp) != n) die("short write");
        fclose(fp);
        free(rgba); free(out);
        return 0;
    }
    if (!strcmp(argv[1], "d") && argc >= 4) {
        FILE *fp = fopen(argv[2], "rb");
        if (!fp) die("failed to read input");
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        if (sz < 24) die("truncated file");
        uint8_t *buf = xmalloc((size_t)sz);
        if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) die("short read");
        fclose(fp);
        uint8_t *rgba = NULL; int w, h;
        if (!decode_image(buf, (size_t)sz, &rgba, &w, &h)) die("decode failed");
        if (!save_png_rgba(argv[3], rgba, w, h)) die("failed to write PNG");
        free(buf); free(rgba);
        return 0;
    }
    if (!strcmp(argv[1], "e-raw") && argc >= 4) {
        int w = atoi(argv[2]), h = atoi(argv[3]);
        if (w <= 0 || h <= 0 || w > HPG_MAX_DIM || h > HPG_MAX_DIM) die("bad dimensions");
        size_t need = (size_t)w * h * 4;
        uint8_t *rgba = xmalloc(need);
        if (fread(rgba, 1, need, stdin) != need) die("short raw input");
        size_t n = 0;
        uint8_t *out = encode_image(rgba, w, h, &n);
        if (fwrite(out, 1, n, stdout) != n) die("short write");
        free(rgba); free(out);
        return 0;
    }
    if (!strcmp(argv[1], "d-raw")) {
        uint8_t *buf = NULL; size_t n = 0;
        read_all_stdin(&buf, &n);
        uint8_t *rgba = NULL; int w, h;
        if (!decode_image(buf, n, &rgba, &w, &h)) die("decode failed");
        if (fwrite(rgba, 1, (size_t)w * h * 4, stdout) != (size_t)w * h * 4) die("short write");
        free(buf); free(rgba);
        return 0;
    }
    usage();
    return 1;
}
