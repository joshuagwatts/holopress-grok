/* Context-tree photo mode for HoloPress Grok Version.
 *
 * Own implementation. Ideas used here, including ones also described in the
 * public HoloPress lab notes, are listed in README.md. No HoloPress source
 * was copied.
 */
#include "tree_prev.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
static int absi(int v) { return v < 0 ? -v : v; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int at(const int16_t *p, int w, int h, int x, int y, int fb) {
    if (x < 0 || y < 0 || x >= w || y >= h) return fb;
    return p[y * w + x];
}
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
static int med(const int16_t *p, int w, int h, int x, int y) {
    int L = leftv(p, w, x, y), T = upv(p, w, x, y);
    int TL = (x && y) ? p[(y - 1) * w + x - 1] : (x ? L : T);
    int mn = L < T ? L : T, mx = L > T ? L : T;
    if (TL >= mx) return mn;
    if (TL <= mn) return mx;
    return L + T - TL;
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
static void enc_init(Enc *e) {
    memset(e, 0, sizeof *e);
    e->range = 0xffffffffu;
    e->cache_size = 1;
    e->cap = 1 << 16;
    e->out = malloc(e->cap);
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

#define NP 13
#define NS 1024
typedef struct { uint8_t prop[NP]; uint16_t sym; } Sample;
typedef struct { int leaf, prop, thr, left, right, id; } Node;

typedef struct {
    Node *nodes;
    int nnodes, node_cap;
} Tree;

static int new_node(Tree *t) {
    if (t->nnodes == t->node_cap) {
        t->node_cap = t->node_cap ? t->node_cap * 2 : 256;
        t->nodes = realloc(t->nodes, (size_t)t->node_cap * sizeof(Node));
    }
    memset(&t->nodes[t->nnodes], 0, sizeof(Node));
    return t->nnodes++;
}

static double hist_entropy(const uint32_t *hist, int n) {
    if (n <= 0) return 0;
    double bits = 0;
    for (int k = 0; k < NS; k++)
        if (hist[k]) bits -= hist[k] * log2((double)hist[k] / (double)n);
    return bits;
}

static int build(Tree *tr, int *idx, int n, Sample *s, int depth, double min_gain) {
    int id = new_node(tr);
    uint32_t base_hist[NS];
    memset(base_hist, 0, sizeof base_hist);
    for (int i = 0; i < n; i++) base_hist[s[idx[i]].sym]++;
    double base = hist_entropy(base_hist, n);
    if (depth >= 12 || n < 96) {
        tr->nodes[id].leaf = 1;
        return id;
    }
    int bestp = -1, bestt = 0;
    double bestgain = 0;
    uint32_t *bucket = malloc((size_t)256 * NS * sizeof(uint32_t));
    int bcount[256];
    for (int p = 0; p < NP; p++) {
        memset(bucket, 0, (size_t)256 * NS * sizeof(uint32_t));
        memset(bcount, 0, sizeof bcount);
        int lo = 255, hi = 0;
        for (int i = 0; i < n; i++) {
            int v = s[idx[i]].prop[p];
            bucket[(size_t)v * NS + s[idx[i]].sym]++;
            bcount[v]++;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        uint32_t left_hist[NS];
        memset(left_hist, 0, sizeof left_hist);
        int nl = 0;
        for (int t = lo; t < hi; t++) {
            for (int k = 0; k < NS; k++) left_hist[k] += bucket[(size_t)t * NS + k];
            nl += bcount[t];
            int nr = n - nl;
            if (nl < 48 || nr < 48) continue;
            uint32_t right_hist[NS];
            for (int k = 0; k < NS; k++) right_hist[k] = base_hist[k] - left_hist[k];
            double gain = base - hist_entropy(left_hist, nl) - hist_entropy(right_hist, nr);
            if (gain > bestgain) {
                bestgain = gain;
                bestp = p;
                bestt = t;
            }
        }
    }
    free(bucket);
    if (bestp < 0 || bestgain < min_gain) {
        tr->nodes[id].leaf = 1;
        return id;
    }
    int *left = malloc((size_t)n * sizeof(int));
    int *right = malloc((size_t)n * sizeof(int));
    int nl = 0, nr = 0;
    for (int i = 0; i < n; i++) {
        if (s[idx[i]].prop[bestp] <= bestt) left[nl++] = idx[i];
        else right[nr++] = idx[i];
    }
    tr->nodes[id].leaf = 0;
    tr->nodes[id].prop = bestp;
    tr->nodes[id].thr = bestt;
    tr->nodes[id].left = build(tr, left, nl, s, depth + 1, min_gain);
    tr->nodes[id].right = build(tr, right, nr, s, depth + 1, min_gain);
    free(left);
    free(right);
    return id;
}

static void props_at(const int16_t *p, int w, int h, int x, int y, int prev, int plane,
                     const int16_t *green, uint8_t *prp, int *sign, int *pred) {
    int W = leftv(p, w, x, y), N = upv(p, w, x, y);
    int NW = at(p, w, h, x - 1, y - 1, W), W2 = at(p, w, h, x - 2, y, W);
    int NE = at(p, w, h, x + 1, y - 1, N), EE = at(p, w, h, x - 3, y, W2), NN = at(p, w, h, x, y - 2, N);
    int q1 = qls(W - W2), q2 = qls(NW - W), q3 = qls(N - NW), q4 = qls(NE - N);
    *sign = 1;
    if (q1 < 0 || (q1 == 0 && q2 < 0) || (q1 == 0 && q2 == 0 && q3 < 0)) {
        q1 = -q1; q2 = -q2; q3 = -q3; q4 = -q4; *sign = -1;
    }
    int q5 = qls(W2 - EE); if (*sign < 0) q5 = -q5;
    int q6 = qls(N - NN); if (*sign < 0) q6 = -q6;
    int pr = med(p, w, h, x, y);
    if (plane == 0 || plane == 3) pr = clampi(pr, 0, 255);
    else pr = clampi(pr, -255, 255);
    *pred = pr;
    int eb = 0, ar = absi(prev);
    if (ar > 2) eb++;
    if (ar > 8) eb++;
    if (ar > 24) eb++;
    prp[0] = (uint8_t)(q1 + 4);
    prp[1] = (uint8_t)(q2 + 4);
    prp[2] = (uint8_t)(q3 + 4);
    prp[3] = (uint8_t)(q4 + 4);
    prp[4] = (uint8_t)(q5 + 4);
    prp[5] = (uint8_t)(q6 + 4);
    prp[6] = (uint8_t)eb;
    prp[7] = (uint8_t)(absi(W - N) > 31 ? 31 : absi(W - N));
    prp[8] = (uint8_t)(absi(pr - ((plane == 0 || plane == 3) ? 128 : 0)) >> 3);
    prp[9] = (uint8_t)(absi(prev) > 31 ? 31 : absi(prev));
    int gw = 0;
    if (plane != 0 && green) gw = absi(at(green, w, h, x, y, 0) - at(green, w, h, x - 1, y, 0));
    prp[10] = (uint8_t)(gw > 31 ? 31 : gw);
    prp[11] = (uint8_t)((x * 8) / (w ? w : 1));
    int maxerr = absi(W - N);
    if (absi(W - NW) > maxerr) maxerr = absi(W - NW);
    if (absi(N - NW) > maxerr) maxerr = absi(N - NW);
    if (absi(N - NE) > maxerr) maxerr = absi(N - NE);
    prp[12] = (uint8_t)(maxerr > 63 ? 63 : maxerr);
}

static int walk(const Tree *tr, int id, const uint8_t *prp) {
    int guard = 0;
    while (!tr->nodes[id].leaf) {
        id = prp[tr->nodes[id].prop] <= tr->nodes[id].thr ? tr->nodes[id].left : tr->nodes[id].right;
        if (++guard > 64) return -1;
    }
    return id;
}

static void ser_tree(uint8_t **buf, size_t *len, size_t *cap, const Tree *tr, int id) {
    if (*len + 4 > *cap) {
        *cap = (*cap + 8) * 2;
        *buf = realloc(*buf, *cap);
    }
    if (tr->nodes[id].leaf) {
        (*buf)[(*len)++] = 0;
        return;
    }
    (*buf)[(*len)++] = 1;
    (*buf)[(*len)++] = (uint8_t)tr->nodes[id].prop;
    (*buf)[(*len)++] = (uint8_t)tr->nodes[id].thr;
    ser_tree(buf, len, cap, tr, tr->nodes[id].left);
    ser_tree(buf, len, cap, tr, tr->nodes[id].right);
}

static int deser_tree(Tree *tr, const uint8_t *buf, size_t n, size_t *pos, int depth) {
    if (*pos >= n || depth > 32 || tr->nnodes > 200000) return -1;
    int id = new_node(tr);
    if (buf[(*pos)++] == 0) {
        tr->nodes[id].leaf = 1;
        return id;
    }
    if (*pos + 2 > n) return -1;
    int prop = buf[(*pos)++];
    int thr = buf[(*pos)++];
    if (prop < 0 || prop >= NP) return -1;
    tr->nodes[id].leaf = 0;
    tr->nodes[id].prop = prop;
    tr->nodes[id].thr = thr;
    tr->nodes[id].left = deser_tree(tr, buf, n, pos, depth + 1);
    tr->nodes[id].right = deser_tree(tr, buf, n, pos, depth + 1);
    if (tr->nodes[id].left < 0 || tr->nodes[id].right < 0) return -1;
    return id;
}

static void enc_sym(Enc *e, const uint32_t *cum, uint32_t total, int sym) {
    uint32_t r = e->range / total;
    e->low += (uint64_t)r * cum[sym];
    e->range = (sym + 1 < NS ? cum[sym + 1] - cum[sym] : total - cum[sym]) * r;
    while (e->range < (1u << 24)) {
        e->range <<= 8;
        shift_low(e);
    }
}
static int dec_sym(Dec *d, const uint32_t *cum, uint32_t total, int hi) {
    if (!total) { d->bad = 1; return 0; }
    uint32_t r = d->range / total;
    if (!r) { d->bad = 1; return 0; }
    uint32_t count = d->code / r;
    if (count >= total) count = total - 1;
    int lo = 0;
    /* Symbols above the live limit have no mass. The escape symbol is NS-1. */
    if (hi < NS - 1 && count >= cum[NS - 1]) {
        lo = NS - 1;
    } else {
        while (lo < hi) {
            int mid = (lo + hi + 1) >> 1;
            if (cum[mid] <= count) lo = mid;
            else hi = mid - 1;
        }
    }
    int sym = lo;
    d->code -= r * cum[sym];
    d->range = (sym + 1 < NS ? cum[sym + 1] - cum[sym] : total - cum[sym]) * r;
    while (d->range < (1u << 24)) {
        d->range <<= 8;
        uint8_t b = 0;
        if (d->p < d->end) b = *d->p++;
        else d->bad = 1;
        d->code = (d->code << 8) | b;
    }
    return sym;
}

typedef struct {
    unsigned prior, pq, pww, pe, pp;
    int maxseen;
} ModelCfg;

static void build_cum(uint32_t *cum, const uint16_t *leaf, const uint16_t *qc, uint16_t qt,
                      const uint16_t *wc, uint16_t wt, const uint16_t *ec, uint16_t et,
                      const uint16_t *pc, uint16_t pt,
                      const uint32_t *glob, uint32_t gt, const ModelCfg *cfg) {
    uint32_t total = 0;
    int limit = cfg->maxseen + 4;
    if (limit > NS - 2) limit = NS - 2;
    for (int s = 0; s <= limit; s++) {
        uint32_t f = (uint32_t)leaf[s] * 64u + 1u;
        if (qt) f += (uint32_t)(((uint64_t)qc[s] * cfg->pq * 64u) / qt);
        if (wt && cfg->pww) f += (uint32_t)(((uint64_t)wc[s] * cfg->pww * 64u) / wt);
        if (et) f += (uint32_t)(((uint64_t)ec[s] * cfg->pe * 64u) / et);
        if (pt && cfg->pp) f += (uint32_t)(((uint64_t)pc[s] * cfg->pp * 64u) / pt);
        if (gt) f += (uint32_t)(((uint64_t)glob[s] * cfg->prior * 64u) / gt);
        cum[s] = total;
        total += f;
    }
    /* Only the live prefix, the first slot past it, and the escape slot are read. */
    cum[limit + 1] = total;
    if (limit + 1 < NS - 1) cum[NS - 1] = total;
    total += 2;
    cum[NS] = total;
}
static void build_tail(uint32_t *cum, const uint32_t *glob, uint32_t gt) {
    uint32_t total = 0;
    for (int s = 0; s < NS - 1; s++) {
        uint32_t f = 1;
        if (gt) f += (uint32_t)(((uint64_t)glob[s] * 256u) / gt);
        cum[s] = total;
        total += f;
    }
    cum[NS - 1] = total;
    cum[NS] = total;
}
static void bumpq(uint16_t *qc, uint16_t *qt, int sym) {
    if (*qt >= 4096) {
        for (int s = 0; s < NS; s++) qc[s] >>= 1;
        *qt >>= 1;
    }
    qc[sym]++;
    (*qt)++;
}
static void bump(uint16_t *leaf, uint16_t *lt, uint32_t *glob, uint32_t *gt, int sym) {
    if (*lt >= 4096) {
        for (int s = 0; s < NS; s++) leaf[s] >>= 1;
        *lt >>= 1;
    }
    leaf[sym]++;
    (*lt)++;
    if (*gt >= 1000000u) {
        for (int s = 0; s < NS; s++) glob[s] = (glob[s] >> 1) + 1;
        *gt = 0;
        for (int s = 0; s < NS; s++) *gt += glob[s];
    }
    glob[sym]++;
    (*gt)++;
}

static void split_planes(const uint8_t *rgba, int n, int16_t *pl[4]) {
    for (int i = 0; i < n; i++) {
        int R = rgba[i * 4], G = rgba[i * 4 + 1], B = rgba[i * 4 + 2], A = rgba[i * 4 + 3];
        pl[0][i] = (int16_t)G;
        pl[1][i] = (int16_t)(R - G);
        pl[2][i] = (int16_t)(B - G);
        pl[3][i] = (int16_t)A;
    }
}

static uint8_t *encode_cfg(const uint8_t *rgba, int w, int h, double mg, ModelCfg cfg, size_t *out_n) {
    int n = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) pl[c] = malloc((size_t)n * 2);
    split_planes(rgba, n, pl);
    uint8_t *trees = NULL;
    size_t treelen = 0, treecap = 0;
    Enc enc;
    enc_init(&enc);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        Tree tr = {0};
        Sample *s = malloc((size_t)n * sizeof(Sample));
        int prev = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int sign, pred;
            uint8_t prp[NP];
            props_at(pl[c], w, h, x, y, prev, c, (c == 1 || c == 2) ? pl[0] : NULL, prp, &sign, &pred);
            int r = pl[c][y * w + x] - pred;
            int uu = r * sign;
            unsigned zz = uu >= 0 ? (unsigned)uu * 2u : (unsigned)(-uu) * 2u - 1u;
            if (zz >= NS - 1) zz = NS - 2;
            s[y * w + x].sym = (uint16_t)zz;
            memcpy(s[y * w + x].prop, prp, NP);
            prev = r;
        }
        int *idx = malloc((size_t)n * sizeof(int));
        for (int i = 0; i < n; i++) idx[i] = i;
        int root = build(&tr, idx, n, s, 0, mg);
        int leaves = 0;
        for (int i = 0; i < tr.nnodes; i++) if (tr.nodes[i].leaf) tr.nodes[i].id = leaves++;
        uint8_t *tmp = NULL;
        size_t tn = 0, tc = 0;
        ser_tree(&tmp, &tn, &tc, &tr, root);
        if (treelen + 4 + tn > treecap) {
            treecap = (treelen + 4 + tn) * 2 + 64;
            trees = realloc(trees, treecap);
        }
        trees[treelen++] = (uint8_t)tn;
        trees[treelen++] = (uint8_t)(tn >> 8);
        trees[treelen++] = (uint8_t)(tn >> 16);
        trees[treelen++] = (uint8_t)(tn >> 24);
        memcpy(trees + treelen, tmp, tn);
        treelen += tn;
        free(tmp);

        uint16_t *H = calloc((size_t)leaves * NS, 2), *T = calloc((size_t)leaves, 2);
        uint16_t *QH = calloc((size_t)6561 * NS, 2), *QT = calloc(6561, 2);
        uint16_t *WH = calloc((size_t)6561 * NS, 2), *WT = calloc(6561, 2);
        uint16_t *EH = calloc((size_t)64 * NS, 2), *ET = calloc(64, 2);
        uint16_t *PH = calloc((size_t)32 * NS, 2), *PT = calloc(32, 2);
        uint32_t glob[NS];
        memset(glob, 0, sizeof glob);
        uint32_t gt = 0;
        uint32_t cum[NS + 1];
        cfg.maxseen = 0;
        prev = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int sign, pred;
            uint8_t prp[NP];
            props_at(pl[c], w, h, x, y, prev, c, (c == 1 || c == 2) ? pl[0] : NULL, prp, &sign, &pred);
            int r = pl[c][y * w + x] - pred;
            int uu = r * sign;
            unsigned zz = uu >= 0 ? (unsigned)uu * 2u : (unsigned)(-uu) * 2u - 1u;
            if (zz >= NS - 1) { free(H); free(T); free(QH); free(QT); free(WH); free(WT); free(EH); free(ET); free(PH); free(PT); free(s); free(idx); free(tr.nodes); for (int k = 0; k < 4; k++) free(pl[k]); free(trees); free(enc.out); return NULL; }
            int node = walk(&tr, root, prp);
            int lf = tr.nodes[node].id;
            int q4 = prp[0] + 9 * prp[1] + 81 * prp[2] + 729 * prp[3];
            int wwc = prp[0] + 9 * prp[1] + 81 * prp[2] + 729 * prp[4];
            int eb = prp[12];
            int pb = prp[9];
            build_cum(cum, H + lf * NS, QH + q4 * NS, QT[q4], WH + wwc * NS, WT[wwc], EH + eb * NS, ET[eb], PH + pb * NS, PT[pb], glob, gt, &cfg);
            if ((int)zz <= cfg.maxseen + 4) enc_sym(&enc, cum, cum[NS], (int)zz);
            else {
                enc_sym(&enc, cum, cum[NS], NS - 1);
                uint32_t tail[NS + 1];
                build_tail(tail, glob, gt);
                enc_sym(&enc, tail, tail[NS], (int)zz);
            }
            bump(H + lf * NS, &T[lf], glob, &gt, (int)zz);
            bumpq(QH + q4 * NS, &QT[q4], (int)zz);
            bumpq(WH + wwc * NS, &WT[wwc], (int)zz);
            bumpq(EH + eb * NS, &ET[eb], (int)zz);
            bumpq(PH + pb * NS, &PT[pb], (int)zz);
            if ((int)zz > cfg.maxseen) cfg.maxseen = (int)zz;
            prev = r;
        }
        free(H); free(T); free(QH); free(QT); free(WH); free(WT); free(EH); free(ET); free(PH); free(PT);
        free(s); free(idx); free(tr.nodes);
    }
    enc_finish(&enc);
    size_t total = 1 + treelen + 4 + enc.len;
    uint8_t *out = malloc(total);
    out[0] = 0; /* cfg filled by caller */
    memcpy(out + 1, trees, treelen);
    size_t p = 1 + treelen;
    out[p++] = (uint8_t)enc.len;
    out[p++] = (uint8_t)(enc.len >> 8);
    out[p++] = (uint8_t)(enc.len >> 16);
    out[p++] = (uint8_t)(enc.len >> 24);
    memcpy(out + p, enc.out, enc.len);
    *out_n = total;
    free(trees);
    free(enc.out);
    for (int c = 0; c < 4; c++) free(pl[c]);
    return out;
}

uint8_t *hpg_encode_tree_prev(const uint8_t *rgba, int w, int h, int fast, size_t *out_n) {
    static const struct { double mg; unsigned prior, pq, pww, pe, pp; } cfgs[3] = {
        {160, 32, 32, 32, 24, 24},
        {240, 64, 32, 32, 24, 24},
        {100, 32, 32, 32, 24, 24},
    };
    int ncfg = fast ? 1 : 3;
    uint8_t *best = NULL;
    size_t best_n = 0;
    for (int i = 0; i < ncfg; i++) {
        ModelCfg cfg = {cfgs[i].prior, cfgs[i].pq, cfgs[i].pww, cfgs[i].pe, cfgs[i].pp, 0};
        size_t n = 0;
        uint8_t *cand = encode_cfg(rgba, w, h, cfgs[i].mg, cfg, &n);
        if (!cand) continue;
        cand[0] = (uint8_t)i;
        if (!best || n < best_n) {
            free(best);
            best = cand;
            best_n = n;
        } else free(cand);
    }
    *out_n = best_n;
    return best;
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int hpg_decode_tree_prev(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h) {
    if (n < 6) return 0;
    int cfg_id = in[0];
    if (cfg_id < 0 || cfg_id > 2) return 0;
    static const struct { unsigned prior, pq, pww, pe, pp; } cfgs[3] = {
        {32, 32, 32, 24, 24},
        {64, 32, 32, 24, 24},
        {32, 32, 32, 24, 24},
    };
    ModelCfg cfg = {cfgs[cfg_id].prior, cfgs[cfg_id].pq, cfgs[cfg_id].pww, cfgs[cfg_id].pe, cfgs[cfg_id].pp, 0};
    size_t pos = 1;
    Tree trees[4];
    int roots[4];
    memset(trees, 0, sizeof trees);
    int order[4] = {3, 0, 1, 2};
    for (int oi = 0; oi < 4; oi++) {
        if (pos + 4 > n) goto fail;
        uint32_t tn = rd32(in + pos);
        pos += 4;
        if (pos + tn > n) goto fail;
        size_t tp = 0;
        roots[oi] = deser_tree(&trees[oi], in + pos, tn, &tp, 0);
        if (roots[oi] < 0 || tp != tn) goto fail;
        pos += tn;
        int leaves = 0;
        for (int i = 0; i < trees[oi].nnodes; i++)
            if (trees[oi].nodes[i].leaf) trees[oi].nodes[i].id = leaves++;
    }
    if (pos + 4 > n) goto fail;
    uint32_t an = rd32(in + pos);
    pos += 4;
    if (pos + an != n) goto fail;
    Dec dec;
    if (!dec_init(&dec, in + pos, an)) goto fail;
    int npx = w * h;
    int16_t *pl[4];
    for (int c = 0; c < 4; c++) pl[c] = calloc((size_t)npx, 2);
    for (int oi = 0; oi < 4; oi++) {
        int c = order[oi];
        int leaves = 0;
        for (int i = 0; i < trees[oi].nnodes; i++) if (trees[oi].nodes[i].leaf) leaves++;
        uint16_t *H = calloc((size_t)leaves * NS, 2), *T = calloc((size_t)leaves, 2);
        uint16_t *QH = calloc((size_t)6561 * NS, 2), *QT = calloc(6561, 2);
        uint16_t *WH = calloc((size_t)6561 * NS, 2), *WT = calloc(6561, 2);
        uint16_t *EH = calloc((size_t)64 * NS, 2), *ET = calloc(64, 2);
        uint16_t *PH = calloc((size_t)32 * NS, 2), *PT = calloc(32, 2);
        uint32_t glob[NS];
        memset(glob, 0, sizeof glob);
        uint32_t gt = 0;
        uint32_t cum[NS + 1];
        cfg.maxseen = 0;
        int prev = 0;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int sign, pred;
            uint8_t prp[NP];
            props_at(pl[c], w, h, x, y, prev, c, (c == 1 || c == 2) ? pl[0] : NULL, prp, &sign, &pred);
            int node = walk(&trees[oi], roots[oi], prp);
            if (node < 0) { free(H); free(T); free(QH); free(QT); free(WH); free(WT); free(EH); free(ET); free(PH); free(PT); goto fail_planes; }
            int lf = trees[oi].nodes[node].id;
            int q4 = prp[0] + 9 * prp[1] + 81 * prp[2] + 729 * prp[3];
            int wwc = prp[0] + 9 * prp[1] + 81 * prp[2] + 729 * prp[4];
            int eb = prp[12];
            int pb = prp[9];
            build_cum(cum, H + lf * NS, QH + q4 * NS, QT[q4], WH + wwc * NS, WT[wwc], EH + eb * NS, ET[eb], PH + pb * NS, PT[pb], glob, gt, &cfg);
            int limit = cfg.maxseen + 4;
            if (limit > NS - 2) limit = NS - 2;
            int zz = dec_sym(&dec, cum, cum[NS], limit);
            if (zz == NS - 1) {
                uint32_t tail[NS + 1];
                build_tail(tail, glob, gt);
                zz = dec_sym(&dec, tail, tail[NS], NS - 1);
            }
            if (dec.bad || zz < 0 || zz >= NS - 1) { free(H); free(T); free(QH); free(QT); free(WH); free(WT); free(EH); free(ET); free(PH); free(PT); goto fail_planes; }
            bump(H + lf * NS, &T[lf], glob, &gt, zz);
            bumpq(QH + q4 * NS, &QT[q4], zz);
            bumpq(WH + wwc * NS, &WT[wwc], zz);
            bumpq(EH + eb * NS, &ET[eb], zz);
            bumpq(PH + pb * NS, &PT[pb], zz);
            if (zz > cfg.maxseen) cfg.maxseen = zz;
            int uu = (zz & 1) ? -(int)((zz + 1) >> 1) : (int)(zz >> 1);
            int r = uu * sign;
            int truth = pred + r;
            int lo = (c == 0 || c == 3) ? 0 : -255;
            int hi = 255;
            if (truth < lo || truth > hi) { free(H); free(T); free(QH); free(QT); free(WH); free(WT); free(EH); free(ET); free(PH); free(PT); goto fail_planes; }
            pl[c][y * w + x] = (int16_t)truth;
            prev = r;
        }
        free(H); free(T); free(QH); free(QT); free(WH); free(WT); free(EH); free(ET); free(PH); free(PT);
    }
    if (dec.bad) goto fail_planes;
    for (int i = 0; i < npx; i++) {
        int g = pl[0][i], r = pl[1][i] + g, b = pl[2][i] + g, a = pl[3][i];
        if (r < 0 || r > 255 || b < 0 || b > 255 || g < 0 || g > 255 || a < 0 || a > 255) goto fail_planes;
        rgba[i * 4 + 0] = (uint8_t)r;
        rgba[i * 4 + 1] = (uint8_t)g;
        rgba[i * 4 + 2] = (uint8_t)b;
        rgba[i * 4 + 3] = (uint8_t)a;
    }
    for (int c = 0; c < 4; c++) free(pl[c]);
    for (int i = 0; i < 4; i++) free(trees[i].nodes);
    return 1;
fail_planes:
    for (int c = 0; c < 4; c++) free(pl[c]);
fail:
    for (int i = 0; i < 4; i++) free(trees[i].nodes);
    return 0;
}
