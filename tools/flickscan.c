/* flickscan <folder> <map> [views] [seed]: the area seen from many places, once with the console's whole dots, once sharp (4x).
 * Says which surfaces are seen in the sharp picture where the console shows nothing of them within a dot. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#pragma pack(push,1)
typedef struct { int kind, flags, tpage, clut, obj; short v[4][3]; unsigned char uv[4][2], c[4][3]; } poly_t;
#pragma pack(pop)
#define M 53
#define W (320 + 2 * M)
#define H 240
#define S 4
static poly_t *P; static int np, map; static unsigned short vram[512 * 1024];
static const double R[3][3] = { { .708252, 0, .708496 }, { .317383, .898438, -.317627 }, { -.634277, .448242, .634033 } };
static int *ido, *idh; static unsigned char *colh, *cut; static float *zh; static int *order, *key, *next_;
static unsigned rs; static double rnd(void) { rs = rs * 1664525u + 1013904223u; return (rs >> 8) / 16777216.0; }
static int texel(const poly_t *p, int u, int v) {
    int x = (p->tpage & 15) * 64, y = (p->tpage >> 4 & 1) * 256, d = p->tpage >> 7 & 3, i; u &= 255; v &= 255;
    if (d == 0) i = vram[(y + v) * 1024 + ((x + (u >> 2)) & 1023)] >> ((u & 3) * 4) & 15; else if (d == 1) i = vram[(y + v) * 1024 + ((x + (u >> 1)) & 1023)] >> ((u & 1) * 8) & 255; else return vram[(y + v) * 1024 + ((x + u) & 1023)];
    return vram[((p->clut >> 6) & 511) * 1024 + (((p->clut & 63) * 16 + i) & 1023)];
}
typedef struct { double x, y, z; int ix, iy; } pt;
/* sharp: middles of dots; console: the top left corner of a dot, edges on the right and below left out (nearly) */
static unsigned char *joint; static int joints, tolj = 6;     /* bit e: edge e of the face (0: 0-1, 1: 1-3 or 1-2, 2: 3-2, 3: 2-0) runs along another one without sharing its corners */
static const int E4[4][2] = { { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 } }, E3[3][2] = { { 0, 1 }, { 1, 2 }, { 2, 0 } };
static double off(const double *p, const double *a, const double *b, double *t) { double d = 0, l = 0, r = 0; int j; for (j = 0; j < 3; j++) d += (p[j] - a[j]) * (b[j] - a[j]), l += (b[j] - a[j]) * (b[j] - a[j]); *t = l > 0 ? d / l : 0; if (*t < 0) *t = 0; if (*t > 1) *t = 1; for (j = 0; j < 3; j++) { double q = a[j] + *t * (b[j] - a[j]) - p[j]; r += q * q; } return sqrt(r); }
static void find_joints(void) {
    int n = 0, i, k, j, m, *f = malloc(4 * 4 * np), *g = malloc(4 * 4 * np); double (*e)[6] = malloc(sizeof(double) * 6 * 4 * np), (*bb)[6] = malloc(sizeof(double) * 6 * 4 * np); joint = calloc(np, 1);
    for (i = 0; i < np; i++) { int c = P[i].kind & 7; if (P[i].kind & 32) continue; for (k = 0; k < c; k++) { const int *q = c == 4 ? E4[k] : E3[k]; f[n] = i; g[n] = k; for (j = 0; j < 3; j++) { e[n][j] = P[i].v[q[0]][j]; e[n][3 + j] = P[i].v[q[1]][j]; bb[n][j] = fmin(e[n][j], e[n][3 + j]) - tolj; bb[n][3 + j] = fmax(e[n][j], e[n][3 + j]) + tolj; } n++; } }
    for (i = 0; i < n; i++) for (m = i + 1; m < n; m++) { double t[4], d[4]; double *a = e[i], *b = e[m]; if (bb[i][0] > bb[m][3] || bb[m][0] > bb[i][3] || bb[i][2] > bb[m][5] || bb[m][2] > bb[i][5] || bb[i][1] > bb[m][4] || bb[m][1] > bb[i][4] || f[i] == f[m]) continue;
        if (!memcmp(a, b, 48) || (!memcmp(a, b + 3, 24) && !memcmp(a + 3, b, 24))) continue;
        d[0] = off(b, a, a + 3, &t[0]); d[1] = off(b + 3, a, a + 3, &t[1]); d[2] = off(a, b, b + 3, &t[2]); d[3] = off(a + 3, b, b + 3, &t[3]);
        { int near_ = 0; double far_ = 0, p[4][3]; int c = 0, u, v; for (j = 0; j < 4; j++) if (d[j] <= tolj) { double *q = j == 0 ? b : j == 1 ? b + 3 : j == 2 ? a : a + 3; memcpy(p[c++], q, 24); near_++; } if (near_ < 2) continue; for (u = 0; u < c; u++) for (v = u + 1; v < c; v++) { double l = hypot(hypot(p[u][0] - p[v][0], p[u][1] - p[v][1]), p[u][2] - p[v][2]); if (l > far_) far_ = l; } if (far_ < 4 * tolj) continue; }
        joint[f[i]] |= 1 << g[i]; joint[f[m]] |= 1 << g[m]; }
    for (i = 0; i < np; i++) for (k = 0; k < 4; k++) joints += joint[i] >> k & 1; printf("joints %d of %d edges\n", joints, n); free(e); free(bb); free(f); free(g);
}
static double thinner; static float *zn; static int *idn; static double order_tol; static int depthall; static double grow, behind = 10; static int rim, rimblack;
static void tri(int id, const pt *a, const pt *b, const pt *c, const int *k, int sharp) {
    const poly_t *p = &P[id]; int w = sharp ? W * S : W, h = sharp ? H * S : H, x, y, x0, x1, y0, y1; const pt *q[3] = { a, b, c };
    double X[3], Y[3], ar; int i, lo[2] = { 255, 255 }, hi[2] = { 0, 0 };
    for (i = 0; i < 3; i++) { X[i] = sharp ? (q[i]->x + M) * S : q[i]->ix + M; Y[i] = sharp ? q[i]->y * S : q[i]->iy; }
    for (i = 0; i < (p->kind & 7); i++) { int t; for (t = 0; t < 2; t++) { if (p->uv[i][t] < lo[t]) lo[t] = p->uv[i][t]; if (p->uv[i][t] > hi[t]) hi[t] = p->uv[i][t]; } }
    ar = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (fabs(ar) < 1e-9) return; int sliver = sharp && thinner > 0 && fabs(ar) / fmax(fmax(hypot(X[1] - X[0], Y[1] - Y[0]), hypot(X[2] - X[1], Y[2] - Y[1])), hypot(X[0] - X[2], Y[0] - Y[2])) < thinner * S;
    x0 = (int)floor(fmin(fmin(X[0], X[1]), X[2])); x1 = (int)ceil(fmax(fmax(X[0], X[1]), X[2])); y0 = (int)floor(fmin(fmin(Y[0], Y[1]), Y[2])); y1 = (int)ceil(fmax(fmax(Y[0], Y[1]), Y[2]));
    if (sharp && grow > 0) x0 -= 4, y0 -= 4, x1 += 4, y1 += 4;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > w) x1 = w; if (y1 > h) y1 = h;
    for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) {
        double px = x + (sharp ? .5 : .0001), py = y + (sharp ? .5 : .0002), l1 = ((px - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (py - Y[0])) / ar, l2 = ((X[1] - X[0]) * (py - Y[0]) - (px - X[0]) * (Y[1] - Y[0])) / ar, l0 = 1 - l1 - l2; int col[3], j;
        if (sharp && grow > 0 && joint[id]) {
            double g = grow * S, h0 = fabs(ar) / hypot(X[1] - X[2], Y[1] - Y[2]), h1 = fabs(ar) / hypot(X[2] - X[0], Y[2] - Y[0]), h2 = fabs(ar) / hypot(X[0] - X[1], Y[0] - Y[1]); int four = (p->kind & 7) == 4, J = joint[id];
            int b0 = k[0] ? J >> 2 & 1 : four ? 0 : J >> 1 & 1, b1 = k[0] ? J >> 1 & 1 : four ? J >> 3 & 1 : J >> 2 & 1, b2 = k[0] ? 0 : J & 1;
            if (l0 * h0 < (b0 ? -g : 0) || l1 * h1 < (b1 ? -g : 0) || l2 * h2 < (b2 ? -g : 0) || (l0 < 0) + (l1 < 0) + (l2 < 0) > 1) continue;
        } else if (l0 < 0 || l1 < 0 || l2 < 0) continue;
        if (sharp) { double w0 = l0 / q[0]->z, w1 = l1 / q[1]->z, w2 = l2 / q[2]->z, s = w0 + w1 + w2; l0 = w0 / s; l1 = w1 / s; l2 = w2 / s; }
        for (j = 0; j < 3; j++) col[j] = (int)(l0 * p->c[k[0]][j] + l1 * p->c[k[1]][j] + l2 * p->c[k[2]][j]);
        if (p->kind & 16) {
            int u = (int)floor(l0 * p->uv[k[0]][0] + l1 * p->uv[k[1]][0] + l2 * p->uv[k[2]][0] + 1e-4), v = (int)floor(l0 * p->uv[k[0]][1] + l1 * p->uv[k[1]][1] + l2 * p->uv[k[2]][1] + 1e-4), t;
            u = u < lo[0] ? lo[0] : u > hi[0] ? hi[0] : u; v = v < lo[1] ? lo[1] : v > hi[1] ? hi[1] : v; t = texel(p, u, v);
            if (!t || ((p->kind & 32) && (t & 0x8000))) continue;
            for (j = 0; j < 3; j++) { if (col[j] < 0) col[j] = 0; col[j] = col[j] * ((t >> (5 * j) & 31) * 8) / 128; if (col[j] > 255) col[j] = 255; }
        } else if (p->kind & 32) continue;
        if (sharp) { int o = y * w + x; if (sliver && idh[o] >= 0 && zh[o] < l0 * q[0]->z + l1 * q[1]->z + l2 * q[2]->z - 2) continue; { double z = l0 * q[0]->z + l1 * q[1]->z + l2 * q[2]->z; if (depthall && idh[o] >= 0 && zh[o] < z - depthall) continue; if (z < zn[o]) zn[o] = (float)z, idn[o] = id; } idh[o] = id; colh[o * 3] = col[0]; colh[o * 3 + 1] = col[1]; colh[o * 3 + 2] = col[2]; zh[o] = (float)(l0 * q[0]->z + l1 * q[1]->z + l2 * q[2]->z); } else ido[y * w + x] = id;
    }
}
static double crossd(const pt *a, const pt *b, const pt *c) { return (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y); }
static long long crossi(const pt *a, const pt *b, const pt *c) { return (long long)(b->ix - a->ix) * (c->iy - a->iy) - (long long)(c->ix - a->ix) * (b->iy - a->iy); }
typedef struct { int ones, dots, views, best, x, y, look[3], col[3], beside; double strong; } hit_t;
static hit_t *hits, empty; typedef struct { int a, b, views, last, dots, best, x, y, look[3], col[3]; double gap; } pair_t; static pair_t *pairs; static int npair, viewno, *seen_, *seenlast;
static void pair(int a, int b, int best, int x, int y, const int *look, const unsigned char *col, double gap) { unsigned h = ((unsigned)(a + 1) * 2654435761u ^ (unsigned)(b + 1) * 40503u) & 65535; while (pairs[h].views && (pairs[h].a != a || pairs[h].b != b)) h = (h + 1) & 65535; if (!pairs[h].views) { if (npair > 50000) return; npair++; pairs[h].a = a; pairs[h].b = b; pairs[h].last = -1; } { pair_t *p = &pairs[h]; if (p->last != viewno) p->views++, p->last = viewno; p->dots++; if (best > p->best) { p->best = best; p->x = x; p->y = y; memcpy(p->look, look, 12); p->col[0] = col[0]; p->col[1] = col[1]; p->col[2] = col[2]; p->gap = gap; } } }
typedef struct { int views, px, best, x, y, look[3], by; double gap; } order_t; static order_t *ord;
static int mark_[W * H * S * S]; static int *bent, *half; static short (*cen)[3]; static int ncen; typedef struct { int views, px, look[3], x, y; } lost_t; static lost_t *lost_obj, *lost_far, *lost_span; static int lostpx;
static int object_seen(int ob, const int *look) { static const int N[4][3] = { { -2271, -397, -3395 }, { 3393, -397, 2272 }, { 1655, 3381, -1657 }, { -947, -3890, 947 } }, AT[3] = { 11560, -8172, -11558 }; int i, j; if (ob >= ncen) return 1; for (i = 0; i < 4; i++) { double d = 0; for (j = 0; j < 3; j++) d += (double)N[i][j] * (look[j] + AT[j] - cen[ob][j]); if (d < 0) return 0; } return 1; }
/* dots of the console's picture a half of a face covers */
static int covers(const pt *a, const pt *b, const pt *c, int *ax, int *ay) { int x, y, n = 0; double ar = crossd(a, b, c), x0 = fmax(-M, floor(fmin(fmin(a->x, b->x), c->x))), x1 = fmin(320 + M, ceil(fmax(fmax(a->x, b->x), c->x))), y0 = fmax(0, floor(fmin(fmin(a->y, b->y), c->y))), y1 = fmin(H, ceil(fmax(fmax(a->y, b->y), c->y))); if (ar <= 0) return 0;
    for (y = (int)y0; y < y1; y++) for (x = (int)x0; x < x1; x++) { pt p; p.x = x + .5; p.y = y + .5; if (crossd(a, b, &p) >= 0 && crossd(b, c, &p) >= 0 && crossd(c, a, &p) >= 0) n++, *ax = x, *ay = y; } return n; }
static void lose(lost_t *t, int px, const int *look, int x, int y) { t->views++; if (px > t->px) { t->px = px; memcpy(t->look, look, 12); t->x = x; t->y = y; } }
static void view(const int *look, const char *shot) {
    static int head[4096]; int i, k, y, x, n = 0; memset(ido, 255, sizeof(int) * W * H); memset(idh, 255, sizeof(int) * W * H * S * S); memset(colh, 0, W * H * S * S * 3); for (i = 0; i < W * H * S * S; i++) zn[i] = 1e9f;
    for (i = 0; i < 4096; i++) head[i] = -1;
    static pt (*Q)[4]; if (!Q) Q = malloc(sizeof(pt) * 4 * np);
    for (i = 0; i < np; i++) {
        const poly_t *p = &P[i]; int c = p->kind & 7, bad = 0; double z = 0; key[i] = -1;
        for (k = 0; k < c; k++) { double v[3], t[3]; int j; for (j = 0; j < 3; j++) v[j] = p->v[k][j] - look[j]; for (j = 0; j < 3; j++) t[j] = floor(R[j][0] * v[0] + R[j][1] * v[1] + R[j][2] * v[2] + (j == 2 ? 10087 : 2)) ; for (j = 0; j < 3; j++) v[j] = R[j][0] * v[0] * 0 + t[j];
            { double e[3]; for (j = 0; j < 3; j++) e[j] = R[j][0] * (p->v[k][0] - look[0]) + R[j][1] * (p->v[k][1] - look[1]) + R[j][2] * (p->v[k][2] - look[2]) + (j == 2 ? 10087 : 2); if (e[2] < 510) { bad = 1; break; } Q[i][k].x = 160 + e[0] * 1000 / e[2]; Q[i][k].y = 120 + e[1] * 1000 / e[2]; Q[i][k].z = e[2]; }
            Q[i][k].ix = (int)floor(160 + t[0] * 1000 / t[2]); Q[i][k].iy = (int)floor(120 + t[1] * 1000 / t[2]); if (abs(Q[i][k].ix) > 1020 || abs(Q[i][k].iy) > 1020) bad = 1; z += t[2]; }
        { int in = 0, x2 = 0, y2 = 0, px; for (k = 0; k < c; k++) if (Q[i][k].ix >= -19 - M && Q[i][k].ix < 320 + M) in = 1; if (bad == 1 && z == 0) in = 1;
          if (bad || !in || !object_seen(p->obj, look)) { int near_ = 0; for (k = 0; k < c; k++) { double e2 = R[2][0] * (p->v[k][0] - look[0]) + R[2][1] * (p->v[k][1] - look[1]) + R[2][2] * (p->v[k][2] - look[2]) + 10087; if (e2 < 510) near_ = 1; } if (!near_) { px = covers(&Q[i][0], &Q[i][1], &Q[i][2], &x2, &y2); if (c == 4) px += covers(&Q[i][1], &Q[i][3], &Q[i][2], &x2, &y2); if (px > 0) lose(bad ? &lost_far[i] : !in ? &lost_span[i] : &lost_obj[i], px, look, x2, y2); } } if (!object_seen(p->obj, look)) continue; }
        if (bad) continue; k = (int)(z / c / 4); if (!(p->flags & 0x8000)) k += 35; if (p->flags & 0x4000) k += 1; k >>= 2; if (k < 0 || k > 4095) continue; key[i] = k; next_[i] = head[k]; head[k] = i;
    }
    for (k = 4095; k >= 0; k--) for (i = head[k]; i >= 0; i = next_[i]) {
        const poly_t *p = &P[i]; int q = (p->kind & 7) == 4; static const int A[3] = { 0, 1, 2 }, B[3] = { 1, 2, 3 }; double a, b = 0;
        if (crossi(&Q[i][0], &Q[i][1], &Q[i][2]) > 0) { tri(i, &Q[i][0], &Q[i][1], &Q[i][2], A, 0); if (q) tri(i, &Q[i][1], &Q[i][2], &Q[i][3], B, 0); }
        a = crossd(&Q[i][0], &Q[i][1], &Q[i][2]); if (q) b = crossd(&Q[i][1], &Q[i][3], &Q[i][2]);
        if (a > .002) { tri(i, &Q[i][0], &Q[i][1], &Q[i][2], A, 1); if (q) { tri(i, &Q[i][1], &Q[i][2], &Q[i][3], B, 1); if (b < -.5) half[i]++; } } else if (b > .002) { tri(i, &Q[i][1], &Q[i][2], &Q[i][3], B, 1); if (b > .25) bent[i]++; }
        n++;
    }
    viewno++; { static int *wp, *wx; int nw = 0; if (!wp) wp = calloc(np, 4), wx = malloc(4 * np); memset(wp, 0, 4 * np); for (i = 0; i < W * H * S * S; i++) { int q = idh[i]; if (q >= 0 && !cut[q] && !cut[idn[i]] && zh[i] > zn[i] + 40) { if (!wp[q]++) nw++; wx[q] = i; } } for (i = 0; i < np && nw; i++) if (wp[i] >= 16) { int o = wx[i]; order_t *t = &ord[i]; t->views++; t->px += wp[i]; if (wp[i] > t->best) t->best = wp[i], t->x = o % (W * S), t->y = o / (W * S), t->by = idn[o], t->gap = zh[o] - zn[o], memcpy(t->look, look, 12); } } for (i = 0; i < W * H * S * S; i++) { int q = idh[i]; if (q >= 0 && seenlast[q] != viewno) seenlast[q] = viewno, seen_[q]++; }
    int G = 3; n = 0;
    for (y = 2 * S; y < (H - 2) * S; y++) for (x = 2 * S; x < (W - 2) * S; x++) {
        int o = y * W * S + x, id = idh[o], d, best = 0, beside = -1, thin = 99; double gap = 0; static const int D[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
        if (id >= 0 && cut[id]) continue;
        for (d = 0; d < 4; d++) { int e[2] = { 0, 0 }, i2[2] = { -1, -1 }, t; for (t = 0; t < 2; t++) { int r; for (r = 1; r <= G; r++) { int o2 = o + (t ? -r : r) * (D[d][1] * W * S + D[d][0]); if (idh[o2] != id && idh[o2] >= 0 && !cut[idh[o2]] && (id < 0 || zh[o2] < zh[o] - (float)12)) { e[t] = r; i2[t] = o2; break; } } }
            if (e[0] && e[1] && e[0] + e[1] - 1 <= G) { int m[2] = { 0, 0 }, j; for (t = 0; t < 2; t++) for (j = 0; j < 3; j++) m[t] += abs(colh[o * 3 + j] - colh[i2[t] * 3 + j]); if (m[1] < m[0]) m[0] = m[1]; if (e[0] + e[1] - 1 < thin) thin = e[0] + e[1] - 1; if (m[0] > best || beside < 0) best = m[0], beside = idh[i2[0]], gap = id < 0 ? 0 : zh[o] - fmaxf(zh[i2[0]], zh[i2[1]]); } }
        if (beside < 0 || best < 45) continue;
        { int dx, dy, near_ = 0; if (id >= 0) for (dy = -1; dy <= 1 && !near_; dy++) for (dx = -1; dx <= 1; dx++) if (ido[(y / S + dy) * W + x / S + dx] == id) { near_ = 1; break; } if (near_) continue; }
        { hit_t *t = id < 0 ? &empty : &hits[id]; if (t->look[0] != look[0] || t->look[2] != look[2] || !t->dots) t->views++; t->dots++; pair(id, beside, best, x, y, look, colh + o * 3, gap); if (thin == 1) t->ones++; t->look[0] = look[0]; t->look[1] = look[1]; t->look[2] = look[2]; t->x = x; t->y = y; if (best > t->best) t->best = best, t->beside = beside, t->strong = gap, t->col[0] = colh[o * 3], t->col[1] = colh[o * 3 + 1], t->col[2] = colh[o * 3 + 2]; }
        if (shot && !getenv("NOMARK")) mark_[n++] = o;
    }
    if (shot) while (n) { int o = mark_[--n]; colh[o * 3] = 255; colh[o * 3 + 1] = 0; colh[o * 3 + 2] = 255; }
    if (shot) { FILE *f = fopen(shot, "wb"); fprintf(f, "P6 %d %d 255\n", W * S, H * S); fwrite(colh, 3, W * H * S * S, f); fclose(f); }
}
static int ground(double x, double z, int *y) {     /* the lowest floor there */
    int i, t, found = 0; for (i = 0; i < np; i++) for (t = 0; t < (P[i].kind & 7) - 2; t++) { const short *a = P[i].v[t], *b = P[i].v[t + 1], *c = P[i].v[t + 2]; double ar = (double)(b[0] - a[0]) * (c[2] - a[2]) - (double)(c[0] - a[0]) * (b[2] - a[2]), l1, l2, h; if (fabs(ar) < 2000) continue;
        l1 = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / ar; l2 = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / ar; if (l1 < 0 || l2 < 0 || l1 + l2 > 1) continue; h = a[1] + l1 * (b[1] - a[1]) + l2 * (c[1] - a[1]); if (!found || h > *y) *y = (int)h; found = 1; }
    return found;
}
int main(int c, char **v) {
    depthall = getenv("DEPTH") ? atoi(getenv("DEPTH")) : 0; thinner = getenv("THIN") ? atof(getenv("THIN")) : 0; grow = getenv("GROW") ? atof(getenv("GROW")) : 0; rimblack = getenv("BLACK") != 0; if (getenv("TOL")) tolj = atoi(getenv("TOL"));
    char name[300]; FILE *f; int i, k, n, views = c > 3 ? atoi(v[3]) : 60, lo[3] = { 99999, 99999, 99999 }, hi[3] = { -99999, -99999, -99999 }, tries = 0, done = 0; char mg[4];
    sprintf(name, "%s/m%03d.flk", v[1], atoi(v[2])); f = fopen(name, "rb"); if (!f) return 0; fread(mg, 1, 4, f); fread(&map, 4, 1, f); fread(&np, 4, 1, f); P = malloc(sizeof(poly_t) * np); fread(P, sizeof(poly_t), np, f); fread(vram, 2, 512 * 1024, f); fclose(f);
    if (grow > 0) find_joints();
    ido = malloc(sizeof(int) * W * H); idh = malloc(sizeof(int) * W * H * S * S); colh = malloc(W * H * S * S * 3); key = malloc(4 * np); next_ = malloc(4 * np); lost_obj = calloc(np, sizeof(lost_t)); lost_far = calloc(np, sizeof(lost_t)); lost_span = calloc(np, sizeof(lost_t)); { char cn[300]; FILE *g; sprintf(cn, "%s/m%03d.cen", v[1], atoi(v[2])); g = fopen(cn, "rb"); cen = malloc(6 * 4096); if (g) { ncen = (int)fread(cen, 6, 4096, g); fclose(g); } }
    zn = malloc(4 * W * H * S * S); idn = calloc(W * H * S * S, 4); ord = calloc(np, sizeof(order_t)); pairs = calloc(65536, sizeof(pair_t)); seen_ = calloc(np, 4); seenlast = calloc(np, 4); hits = calloc(np, sizeof(hit_t)); zh = malloc(sizeof(float) * W * H * S * S); cut = calloc(np, 1);
    for (i = 0; i < np; i++) if (P[i].kind & 16) { int u, v2, l[2] = { 255, 255 }, h2[2] = { 0, 0 }; for (k = 0; k < (P[i].kind & 7); k++) for (n = 0; n < 2; n++) { if (P[i].uv[k][n] < l[n]) l[n] = P[i].uv[k][n]; if (P[i].uv[k][n] > h2[n]) h2[n] = P[i].uv[k][n]; } for (u = l[0]; u <= h2[0]; u++) for (v2 = l[1]; v2 <= h2[1]; v2++) if (!texel(&P[i], u, v2)) cut[i] = 1; } bent = calloc(np, 4); half = calloc(np, 4); rs = 12345 + map * 77 + (c > 4 ? atoi(v[4]) : 0);
    if (c > 6) { int look[3] = { atoi(v[4]), atoi(v[5]), atoi(v[6]) }; view(look, v[7]); return 0; }
    for (i = 0; i < np; i++) for (k = 0; k < (P[i].kind & 7); k++) for (n = 0; n < 3; n++) { if (P[i].v[k][n] < lo[n]) lo[n] = P[i].v[k][n]; if (P[i].v[k][n] > hi[n]) hi[n] = P[i].v[k][n]; }
    while (done < views && tries++ < views * 20) { int look[3]; double x = lo[0] + (hi[0] - lo[0]) * rnd(), z = lo[2] + (hi[2] - lo[2]) * rnd(); look[0] = (int)x; look[2] = (int)z; if (!ground(x, z, &look[1])) continue; view(look, 0); done++; }
    for (i = 0; i < np; i++) { if (hits[i].dots) printf("slit %d %d views %d/%d dots %d best %d gap %.0f at %d %d look %d %d %d col %d %d %d beside %d obj %d kind %d\n", map, i, hits[i].views, done, hits[i].dots, hits[i].best, hits[i].strong, hits[i].x, hits[i].y, hits[i].look[0], hits[i].look[1], hits[i].look[2], hits[i].col[0], hits[i].col[1], hits[i].col[2], hits[i].beside, P[i].obj, P[i].kind);
        if (bent[i]) printf("bent %d %d views %d/%d\n", map, i, bent[i], done); if (half[i]) printf("half %d %d views %d/%d\n", map, i, half[i], done); }
    { lost_t *L[3] = { lost_obj, lost_far, lost_span }; const char *nm[3] = { "lostobj", "lostfar", "lostspan" }; int j; for (j = 0; j < 3; j++) for (i = 0; i < np; i++) if (L[j][i].px) printf("%s %d %d views %d/%d px %d at %d %d look %d %d %d obj %d\n", nm[j], map, i, L[j][i].views, done, L[j][i].px, L[j][i].x, L[j][i].y, L[j][i].look[0], L[j][i].look[1], L[j][i].look[2], P[i].obj); }
    for (i = 0; i < 65536; i++) if (pairs[i].views >= 3 && pairs[i].views * 3 >= seen_[pairs[i].b]) { pair_t *p = &pairs[i]; printf("crack %d %d %d views %d/%d dots %d best %d gap %.0f at %d %d look %d %d %d col %d %d %d\n", map, p->a, p->b, p->views, seen_[p->b], p->dots, p->best, p->gap, p->x, p->y, p->look[0], p->look[1], p->look[2], p->col[0], p->col[1], p->col[2]); }
    for (i = 0; i < np; i++) if (ord[i].views) printf("order %d %d %d views %d/%d dots %d best %d gap %.0f at %d %d look %d %d %d flags %x %x\n", map, i, ord[i].by, ord[i].views, seen_[i], ord[i].px, ord[i].best, ord[i].gap, ord[i].x, ord[i].y, ord[i].look[0], ord[i].look[1], ord[i].look[2], P[i].flags, P[ord[i].by].flags);
    { long a = 0, b = 0; for (i = 0; i < np; i++) a += hits[i].dots, b += hits[i].ones; printf("sum %d slits %ld hair %ld black %d %d\n", map, a, b, empty.dots, empty.ones); }
    if (empty.dots) printf("empty %d views %d/%d dots %d at %d %d look %d %d %d\n", map, empty.views, done, empty.dots, empty.x, empty.y, empty.look[0], empty.look[1], empty.look[2]);
    return 0;
}
