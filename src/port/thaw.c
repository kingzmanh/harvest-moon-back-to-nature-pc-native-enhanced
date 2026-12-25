/* Snow that melts. Every clear day takes some of it: first where the sun gets at it, last in the shade of
 * houses and trees and where the wind has piled it up. What comes out is the game's own ground: the map of
 * the same place in autumn is read from the disc, and seen from above it says what lies under every spot, on
 * the roofs too. The days without snow are counted in shed.c and kept with each save; the next snowfall
 * covers it all again. */
#include <SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "amount.h"
#include "thaw.h"
#include "snow.h"
#include "shed.h"
#include "wind.h"

int port_thaw = 1, port_drops = 1;
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define SECTIONS 0x69988u                   /* in the farm's program: where the maps are in A_FILE.BIN, four numbers each */
#ifndef GL_MIRRORED_REPEAT
#define GL_MIRRORED_REPEAT 0x8370     /* beyond the map it goes on as in a mirror */
#endif
#define DOT dot_                            /* a dot of the picture from above */
static float dot_ = 8;
#define STEPS 128
static float *order; static int OW, OH, built = -1, usable; static float ox, oz, ostep;      /* for each spot: the higher, the later it melts; ground, roof */
static float ranks[2][STEPS + 1];           /* the order's value that this share of all spots lies below */
static GLuint t_autumn, t_high, t_order, t_under, t_roof, gprog, gvao;
static u8 (*floor_)[6];                      /* the autumn ground of each spot: page, u, v, colour */
static float small_ = 1, gone = 0, fresh = 0, line_[2] = { -9, -9 }, bare_share, drip;

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

/* ------------------------------------------------------------ the same place in autumn, from the disc */
static u8 *piece(u32 lba, u32 from, u32 n) {          /* from: a whole number of sectors */
    u8 sec[2352], *d = malloc(n + 2048); u32 i; if (!d) return 0;
    for (i = 0; i * 2048 < n; i++) { if (!disc_read_sector(lba + from / 2048 + i, sec)) { free(d); return 0; } memcpy(d + i * 2048, sec + 24, 2048); }
    return d;
}
static u32 L32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u32 L16(const u8 *p) { return p[0] | p[1] << 8; }
static void pictures(const u8 *b, u32 len, u16 *vr) {      /* the map's textures: packed line by line, or in two halves */
    u32 n = L16(b + 2), p = 4, i, k; if (b[0] != 0x0D) return;
    for (i = 0; i < n && p + 12 <= len; i++) {
        u32 size = L32(b + p) & 0xFFFFFF, fl = b[p + 3], x = L16(b + p + 4), y = L16(b + p + 6), w = L16(b + p + 8), h = L16(b + p + 10), s = p + 12, e = s + size, need = w * h * 2, m = 0, r, c; u8 *o = calloc(need + 256, 1);
        if (!o) return; if (e > len) e = len;
        if ((fl & 12) == 4) memcpy(o, b + s, need < e - s ? need : e - s);
        else while (m < need && s < e) { r = b[s++]; if (r > 127) { r = 256 - r; while (r-- && s < e && m < need) o[m++] = b[s++]; } else { u8 v = b[s++]; while (r-- && m < need) o[m++] = v; } }
        for (r = 0; r < h && y + r < 512; r++) for (c = 0; c < w && x + c < 1024; c++) {
            if ((fl & 8) && (fl & 12) != 4) { u32 at = c * 2 * h + r; k = o[at] | o[at + h] << 8; } else k = o[(r * w + c) * 2] | o[(r * w + c) * 2 + 1] << 8;       /* columns, first the low bytes and then the high ones */
            vr[(y + r) * 1024 + x + c] = (u16)k; }
        free(o); p += (size + 3) / 4 * 4 + 12;
    }
}
static u16 dot_at(const u16 *vr, u32 tp, u32 cl, int u, int v) {
    u32 x = (tp & 15) * 64, y = (tp >> 4 & 1) * 256, dep = tp >> 7 & 3, i; u &= 255; v &= 255;
    if (dep == 0) i = vr[(y + v) * 1024 + ((x + (u >> 2)) & 1023)] >> ((u & 3) * 4) & 15; else if (dep == 1) i = vr[(y + v) * 1024 + ((x + (u >> 1)) & 1023)] >> ((u & 1) * 8) & 255; else return vr[(y + v) * 1024 + ((x + u) & 1023)];
    return vr[(cl >> 6 & 511) * 1024 + (((cl & 63) * 16 + i) & 1023)];
}
typedef struct { u8 r, g, b, a; } rgba_t;
/* places without a colour take it from around them */
static void fill(rgba_t *c, u8 *have, int w, int h) {
    if (w < 2 || h < 2) return;
    int W2 = (w + 1) / 2, H2 = (h + 1) / 2, x, y, i, j, k; rgba_t *c2 = calloc((size_t)W2 * H2, 4); u8 *h2 = calloc((size_t)W2 * H2, 1); if (!c2 || !h2) { free(c2); free(h2); return; }
    for (y = 0; y < H2; y++) for (x = 0; x < W2; x++) { int s[4] = { 0 }, n = 0; for (j = 0; j < 2; j++) for (i = 0; i < 2; i++) { int a = x * 2 + i, b = y * 2 + j; if (a < w && b < h && have[b * w + a]) { const rgba_t *q = &c[b * w + a]; s[0] += q->r; s[1] += q->g; s[2] += q->b; s[3] += q->a; n++; } } if (n) { c2[y * W2 + x] = (rgba_t){ (u8)(s[0] / n), (u8)(s[1] / n), (u8)(s[2] / n), (u8)(s[3] / n) }; h2[y * W2 + x] = 1; } }
    for (k = y = 0; y < h && !k; y++) for (x = 0; x < w; x++) if (!have[y * w + x]) { k = 1; break; }
    if (k) { fill(c2, h2, W2, H2); for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (!have[y * w + x]) c[y * w + x] = c2[y / 2 * W2 + x / 2]; }
    free(c2); free(h2);
}
static GLuint sheet(const rgba_t *p, int w, int h) {
    GLuint t; int n = 1; while ((w | h) >> n) n++; gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, n, GL_RGBA8, w, h); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p); gl.GenerateMipmap(GL_TEXTURE_2D);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT); return t;
}
/* the ground and the roofs of that map from above; top: how high it is at every spot, whatever stands there */
static int below(int map, const float *ground, const float *deep, float *top) {
    static const u8 F[8][6] = { { 3, 0, 8, 16, 0, 4 }, { 3, 4, 20, 28, 1, 16 }, { 4, 0, 8, 16, 0, 4 }, { 4, 4, 24, 32, 1, 20 }, { 3, 0, 16, 24, 0, 4 }, { 3, 4, 28, 36, 1, 16 }, { 4, 0, 20, 28, 0, 4 }, { 4, 4, 36, 44, 1, 20 } };        /* corners, texture, corner list, size, textured, colour */
    u32 lba, size, off, secs[5], base, len; u8 *h, *sec = 0, *pics = 0; u16 *vr = 0; rgba_t *G = 0, *R = 0; float *gy = 0, *ry = 0; u8 *mask = 0; int w = (int)(OW * ostep / DOT), hh = (int)(OH * ostep / DOT), i, k, t, o, nobj, ok = 0, x, y;
    if (!disc_find_file("\\A_FILE.HDT;1", &lba, &size) || !(h = piece(lba, 0, 132))) return 0; off = L32(h + 44); free(h);        /* the farm's program is the eleventh piece */
    if (!disc_find_file("\\A_FILE.BIN;1", &lba, &size)) return 0;
    { u32 at = off + SECTIONS + (u32)map * 16; if (!(h = piece(lba, at & ~2047u, (at & 2047) + 20))) return 0; for (i = 0; i < 5; i++) secs[i] = L32(h + (at & 2047) + i * 4); free(h); }
    if (secs[0] >= secs[1] || secs[1] >= secs[2] || secs[2] > size || secs[2] - secs[0] > 0x200000) { rt_log("thaw: no map %d on this disc\n", map); return 0; }
    len = secs[1] - secs[0]; sec = piece(lba, secs[0], len); pics = piece(lba, secs[1], secs[2] - secs[1]); vr = calloc(1024 * 512, 2); G = calloc((size_t)w * hh, 4); R = calloc((size_t)w * hh, 4); gy = malloc(sizeof(float) * w * hh); ry = malloc(sizeof(float) * w * hh); mask = malloc((size_t)w * hh);
    if (!sec || !pics || !vr || !G || !R || !gy || !ry || !mask) goto out;
    pictures(pics, secs[2] - secs[1], vr); for (i = 0; i < w * hh; i++) { gy[i] = 1e9f; ry[i] = 1e9f; } for (i = 0; i < OW * OH; i++) top[i] = 1e9f;
    base = 0x2000 + 12; nobj = (int)L32(sec + 0x2008); if (nobj <= 0 || nobj > 2000) goto out;
    for (o = 0; o < nobj; o++) {
        u32 ob = base + (u32)o * 28, vt, p; int np, nv; if (ob + 28 > len) break; vt = base + L32(sec + ob); nv = (int)L32(sec + ob + 4); p = base + L32(sec + ob + 16); np = (int)L32(sec + ob + 20);
        for (i = 0; i < np && p + 44 <= len; i++) {
            u32 mode = sec[p + 3]; const u8 *q = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; float P[4][3], C[4][3]; if ((mode & 0xE0) != 0x20) break;
            for (k = 0; k < q[0]; k++) { u32 vi = L16(sec + p + q[2] + k * 2), a = vt + (vi < (u32)nv ? vi : 0) * 8; const u8 *c = sec + p + q[5] + (mode & 16 ? k * 4 : 0); if (a + 8 > len) a = vt; P[k][0] = (s16)L16(sec + a); P[k][1] = (s16)L16(sec + a + 2); P[k][2] = (s16)L16(sec + a + 4); for (t = 0; t < 3; t++) C[k][t] = c[t] / (q[4] ? 128.0f : 255.0f); }
            for (t = 0; t < q[0] - 2; t++) {
                const float *A = P[t], *B = P[t + 1], *D = P[t + 2]; float det = (B[0] - A[0]) * (D[2] - A[2]) - (D[0] - A[0]) * (B[2] - A[2]), n0 = (B[1] - A[1]) * (D[2] - A[2]) - (B[2] - A[2]) * (D[1] - A[1]), n2 = (B[0] - A[0]) * (D[1] - A[1]) - (B[1] - A[1]) * (D[0] - A[0]); const u8 *uv = sec + p + q[1]; u32 tp = q[4] ? L16(uv + 6) : 0, cl = q[4] ? L16(uv + 2) : 0;
                int x0, x1, y0, y1; if ((mode & 2) || fabsf(det) < 1 || fabsf(det) < 0.15f * sqrtf(n0 * n0 + det * det + n2 * n2)) continue;        /* a wall; or see-through: the shadow the game paints under a tree */
                x0 = (int)ceilf((fminf(A[0], fminf(B[0], D[0])) - ox) / DOT - 0.5f); x1 = (int)floorf((fmaxf(A[0], fmaxf(B[0], D[0])) - ox) / DOT - 0.5f); y0 = (int)ceilf((fminf(A[2], fminf(B[2], D[2])) - oz) / DOT - 0.5f); y1 = (int)floorf((fmaxf(A[2], fmaxf(B[2], D[2])) - oz) / DOT - 0.5f);
                if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= w) x1 = w - 1; if (y1 >= hh) y1 = hh - 1;
                for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) {
                    float X = ox + (x + 0.5f) * DOT, Z = oz + (y + 0.5f) * DOT, l1 = ((X - A[0]) * (D[2] - A[2]) - (D[0] - A[0]) * (Z - A[2])) / det, l2 = ((B[0] - A[0]) * (Z - A[2]) - (X - A[0]) * (B[2] - A[2])) / det, l0 = 1 - l1 - l2, Y, c[3], g, l; int at = y * w + x, s, hit, spot = (int)((Z - oz) / ostep) * OW + (int)((X - ox) / ostep); rgba_t e;
                    if (l0 < -0.0005f || l1 < -0.0005f || l2 < -0.0005f) continue;
                    Y = l0 * A[1] + l1 * B[1] + l2 * D[1]; g = ground[spot]; hit = fabsf(Y - g) < 60 && fabsf(Y - g) < gy[at]; if (!hit && Y >= ry[at]) continue;
                    for (s = 0; s < 3; s++) c[s] = l0 * C[t][s] + l1 * C[t + 1][s] + l2 * C[t + 2][s];
                    if (q[4]) { u16 d = dot_at(vr, tp, cl, (int)(l0 * uv[t * 4] + l1 * uv[t * 4 + 4] + l2 * uv[t * 4 + 8] + 0.01f), (int)(l0 * uv[t * 4 + 1] + l1 * uv[t * 4 + 5] + l2 * uv[t * 4 + 9] + 0.01f)); if (!d) continue; c[0] *= (d & 31) / 31.0f; c[1] *= (d >> 5 & 31) / 31.0f; c[2] *= (d >> 10 & 31) / 31.0f; }
                    if (map >= 56 && map < 60 && c[2] > c[0] * 1.15f) continue;        /* the sea is no ground */
                    l = 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2] + 0.02f; e.r = (u8)(255 * fminf(c[0], 1)); e.g = (u8)(255 * fminf(c[1], 1)); e.b = (u8)(255 * fminf(c[2], 1)); e.a = (u8)(255 * smooth(-0.10f, 0.10f, (c[1] - c[0]) / l) * smooth(0.10f, 0.35f, (c[1] - c[2]) / l));       /* how much it is grass */
                    if (hit) { gy[at] = fabsf(Y - g); G[at] = e; if (floor_) { u8 *f = floor_[spot]; f[0] = (u8)(q[4] ? tp & 31 : 255); f[1] = q[4] ? (u8)(l0 * uv[t * 4] + l1 * uv[t * 4 + 4] + l2 * uv[t * 4 + 8]) : 0; f[2] = q[4] ? (u8)(l0 * uv[t * 4 + 1] + l1 * uv[t * 4 + 5] + l2 * uv[t * 4 + 9]) : 0; } }
                    if (Y < ry[at]) { ry[at] = Y; R[at] = e; if (Y < top[spot]) top[spot] = Y; }
                }
            }
            p += q[3];
        }
    }
    (void)deep; for (i = 0; i < w * hh; i++) mask[i] = gy[i] < 1e8f; fill(G, mask, w, hh); for (i = 0; i < w * hh; i++) mask[i] = ry[i] < 1e8f; fill(R, mask, w, hh);
    if (floor_) for (i = 0; i < OW * OH; i++) { int s[3] = { 0 }, n = 0, X = (int)((i % OW) * ostep / DOT), Z = (int)((i / OW) * ostep / DOT); for (y = Z; y < Z + 4 && y < hh; y++) for (x = X; x < X + 4 && x < w; x++) { s[0] += G[y * w + x].r; s[1] += G[y * w + x].g; s[2] += G[y * w + x].b; n++; } if (n) for (k = 0; k < 3; k++) floor_[i][3 + k] = (u8)(s[k] / n); }
    t_under = sheet(G, w, hh); t_roof = sheet(R, w, hh); ok = 1;
    gl.GenTextures(1, &t_autumn); gl.BindTexture(GL_TEXTURE_2D, t_autumn); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_R16UI, 1024, 512); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 2); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1024, 512, GL_RED_INTEGER, GL_UNSIGNED_SHORT, vr); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (getenv("HMBTN_THAWDUMP")) { FILE *f = fopen("thaw_below.raw", "wb"); int s[2] = { w, hh }; if (f) { fwrite(s, 4, 2, f); fwrite(G, 4, (size_t)w * hh, f); fwrite(R, 4, (size_t)w * hh, f); fclose(f); } }
out:
    free(sec); free(pics); free(vr); free(G); free(R); free(gy); free(ry); free(mask); return ok;
}

/* ------------------------------------------------------------ what melts first */
static int by(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static void sort_out(const float *ground, const float *deep, const float *top) {
    static const float at[5] = { 0.27f, 0.37f, 0.5f, 0.63f, 0.73f };      /* how much of the sun's way it has gone */
    int w2 = (OW + 1) / 2, h2 = (OH + 1) / 2, x, z, i, k, s, n[2] = { 0, 0 }; float *shade = calloc((size_t)w2 * h2 * 2, sizeof *shade), *tree = malloc(sizeof(float) * OW * OH), *val[2]; float q[5];
    val[0] = malloc(sizeof(float) * (OW * OH + 1)); val[1] = malloc(sizeof(float) * (OW * OH + 1)); if (!shade || !tree || !val[0] || !val[1]) { free(shade); free(tree); free(val[0]); free(val[1]); return; }
    for (i = 0; i < OW * OH; i++) tree[i] = 1e9f;
    for (i = 0; i < 400 && (k = tree_info(i, q)) >= 0; i++) { float r = q[4] * 0.42f; for (z = (int)((q[2] - r - oz) / ostep); z <= (q[2] + r - oz) / ostep; z++) for (x = (int)((q[0] - r - ox) / ostep); x <= (q[0] + r - ox) / ostep; x++) if (x >= 0 && z >= 0 && x < OW && z < OH) { float d = hypotf(ox + (x + 0.5f) * ostep - q[0], oz + (z + 0.5f) * ostep - q[2]) / r; if (d < 1) tree[z * OW + x] = fminf(tree[z * OW + x], q[1] - q[3] * (1 - 0.6f * d)); } }
    for (z = 0; z < h2; z++) for (x = 0; x < w2; x++) for (k = 0; k < 2; k++) {
        int c = z * 2 * OW + x * 2, m; float y = k ? top[c] : ground[c], dark = 0; if (y > 1e8f) continue; if (k && fabsf(top[c] - ground[c]) < 40) { shade[(z * w2 + x) * 2 + 1] = shade[(z * w2 + x) * 2]; continue; }
        for (m = 0; m < 5; m++) {
            float e = (10 + 48 * sinf(3.14159f * at[m])) * 3.14159f / 180, a = 3.14159f * at[m], dx = cosf(a), dz = -sinf(a), rise = tanf(e), hid = 0;
            for (s = 1; s < 34; s++) { float d = s * 52.0f, h = y - 24 - d * rise; int X = (int)(x * 2 + dx * d / ostep), Z = (int)(z * 2 + dz * d / ostep), j; if (X < 0 || Z < 0 || X >= OW || Z >= OH) break; j = Z * OW + X; if (top[j] < h) { hid = 1; break; } if (tree[j] < h && h < tree[j] + 1500 && s > 1) hid = fminf(hid + 0.25f, 0.8f); if (h < -3200) break; }
            dark += hid * (m == 2 ? 0.28f : m == 0 || m == 4 ? 0.14f : 0.22f);
        }
        shade[(z * w2 + x) * 2 + k] = dark;
    }
    for (z = 0; z < OH; z++) for (x = 0; x < OW; x++) for (k = 0; k < 2; k++) {
        int i_ = z * OW + x, a, b; float sum = 0, X = ox + (x + 0.5f) * ostep, Z = oz + (z + 0.5f) * ostep, o; for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) { int u = x / 2 + a, v = z / 2 + b; u = u < 0 ? 0 : u >= w2 ? w2 - 1 : u; v = v < 0 ? 0 : v >= h2 ? h2 - 1 : v; sum += shade[(v * w2 + u) * 2 + k] / 9; }
        o = 0.42f + 0.34f * snow_noise((X * 0.84f + Z * 0.54f) * 0.29f + 210 + 700 * k, (Z * 0.84f - X * 0.54f) * 0.29f) + 0.34f * snow_noise((X * 0.93f - Z * 0.37f) * 0.67f + 90, (Z * 0.93f + X * 0.37f) * 0.67f + 400 * k) + 0.30f * snow_noise((X * 0.68f + Z * 0.73f) * 1.93f, (Z * 0.68f - X * 0.73f) * 1.93f + 330) + 0.55f * (sum - 0.3f); if (!k) o += 0.0085f * fmaxf(deep[i_] - 26, -14); if (tree[i_] < 1e8f && !k) o += 0.10f;
        order[i_ * 2 + k] = o; if (k ? top[i_] < ground[i_] - 150 : deep[i_] > 4) val[k][n[k]++] = o;
    }
    for (k = 0; k < 2; k++) { if (n[k]) qsort(val[k], n[k], sizeof(float), by); for (i = 0; i <= STEPS; i++) ranks[k][i] = n[k] ? val[k][(int)((n[k] - 1) * (double)i / STEPS)] : 9; }
    free(shade); free(tree); free(val[0]); free(val[1]);
}
static void forget(void) { if (t_order) gl.DeleteTextures(1, &t_order); if (t_under) gl.DeleteTextures(1, &t_under); if (t_roof) gl.DeleteTextures(1, &t_roof); if (t_high) gl.DeleteTextures(1, &t_high); if (t_autumn) gl.DeleteTextures(1, &t_autumn); t_autumn = 0; t_order = t_under = t_roof = t_high = 0; usable = 0; }
static void make(int w, int h, float x, float z, float step, const float *ground, const float *deep) {
    Uint64 t0 = SDL_GetPerformanceCounter(); float *top = malloc(sizeof(float) * w * h); int map = (int)RD32(AREA_MAP); double ms;
    forget(); if (!top || map >= 80 || (map & 3) != 3) { free(top); return; }          /* the race course has no autumn */
    OW = w; OH = h; ox = x; oz = z; ostep = step; free(order); order = malloc(sizeof(float) * 2 * w * h); free(floor_); floor_ = calloc((size_t)w * h, 6); dot_ = (float)w * h * step * step > 4.0e8f ? 12.0f : 8.0f; if (!order || !below(map - 1, ground, deep, top)) { free(top); return; }
    ms = (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency(); sort_out(ground, deep, top); free(top);
    gl.GenTextures(1, &t_order); gl.BindTexture(GL_TEXTURE_2D, t_order); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG16F, w, h); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RG, GL_FLOAT, order);
    gl.GenTextures(1, &t_high); gl.ActiveTexture(GL_TEXTURE0); { float (*g)[2] = malloc(sizeof *g * w * h); int i; if (g) for (i = 0; i < w * h; i++) { g[i][0] = ground[i]; g[i][1] = deep[i]; } gl.BindTexture(GL_TEXTURE_2D, t_high); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG32F, w, h); if (g) gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RG, GL_FLOAT, g); free(g); }
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT); gl.BindTexture(GL_TEXTURE_2D, t_order);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
    if (getenv("HMBTN_THAWDUMP")) { FILE *f = fopen("thaw_order.raw", "wb"); int s[2] = { w, h }; if (f) { fwrite(s, 4, 2, f); fwrite(order, 8, (size_t)w * h, f); fwrite(deep, 4, (size_t)w * h, f); fclose(f); } }
    usable = 1; rt_log("thaw: map %d from the disc %.1f ms, order %.1f ms\n", map - 1, ms, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency() - ms);
}

/* ------------------------------------------------------------ how far it has come */
static float share_after(float days) {          /* how much of the ground is bare after so many clear days */
    static const float B[9] = { 0, 0.004f, 0.10f, 0.36f, 0.62f, 0.80f, 0.90f, 0.96f, 0.98f }; int i = (int)days; if (days <= 0) return 0; if (i >= 8) return B[8]; return B[i] + (B[i + 1] - B[i]) * (days - i);
}
static float level(int k, float share, float days) { float f = share * STEPS, v; int i = (int)f; if (i >= STEPS) i = STEPS - 1; v = ranks[k][i] + (ranks[k][i + 1] - ranks[k][i]) * (f - i); return days < 0.5f ? v - 0.60f * (1 - days / 0.5f) : v; }
void thaw_step(int w, int h, float x, float z, float step, const float *ground, const float *deep, int area) {
    static float minute = -1; static float forced = -2; static u32 last; float t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), days, s; int sky = RD16(WEATHER), date = RD16(SEASON + 2); u32 b = vblank_count - last; last = vblank_count;
    if (forced < -1) forced = getenv("HMBTN_THAWDAYS") ? (float)atof(getenv("HMBTN_THAWDAYS")) : -1;       /* tests: so many clear days */
    { static int at[2], ramp = -1; static float full; if (ramp < 0) ramp = getenv("HMBTN_THAWRAMP") && sscanf(getenv("HMBTN_THAWRAMP"), "%d,%d,%f", &at[0], &at[1], &full) == 3; if (ramp) { float a = ((int)vblank_count - at[0]) / (float)(at[1] - at[0]); forced = full * (a < 0 ? 0 : a > 1 ? 1 : a); } }        /* films: from none to so many days between two blanks */
    if (minute < 0 || fabsf(t - minute) > 15) minute = t; else minute += (t - minute) * (1 - powf(0.985f, b > 600 ? 600 : (float)b));        /* the clock goes in steps */
    small_ = 1; gone = 0; drip = 0; bare_share = 0; if (!port_thaw || !ground || !snow_ready()) return;
    if (built != area) { built = area; make(w, h, x, z, step, ground, deep); } if (!usable) return;          /* with the map, not when the first of it melts */
    s = sky == 0 ? smooth(510, 960, minute) : 0; days = shed_dry() + s; if (date >= 26 && date < 30 && sky == 0) days += 0.5f * (date - 26 + s);        /* the last four days: spring is near (the first day is 0) */
    { int p = RD16(AREA_PLACE); if (p == 15) days *= 0.45f; else if (p >= 12 && p <= 14) days *= 0.8f; }      /* up on the mountain it stays longer */
    days *= AMT(THAW); if (forced >= 0) days = forced; if (days <= 0.01f) return;
    fresh = sky == 2 || sky == 4 ? (vblank_count - shed_dawn()) / 60.0f / (sky == 4 ? 90 : 210) : 0; if (fresh >= 1) return;
    gone = days; s = share_after(days) * (1 - fresh); line_[0] = level(0, s, days); s = fminf(share_after(days * 1.1f), 0.97f) * (1 - fresh); line_[1] = level(1, s, days); bare_share = share_after(days) * (1 - fresh); small_ = 1 - smooth(0.8f, 5.2f, days) * (1 - fresh); fresh = fresh * fresh * fresh;        /* first the old patches grow, then the rest turns white too */
    drip = sky == 0 ? smooth(500, 600, minute) * (1 - smooth(940, 1030, minute)) * smooth(0, 0.25f, days) * (1 - smooth(3.5f, 6, days)) : 0;
    { static int n; if (getenv("HMBTN_THAWLOG") && ++n % 120 == 1) rt_log("thaw: day %d, %.2f days, %.0f %% bare, line %.2f %.2f, new %.2f, drips %.2f\n", date, days, 100 * bare_share, line_[0], line_[1], fresh, drip); }
}
float thaw_left(float x, float z) {
    int i = (int)floorf((x - ox) / ostep), j = (int)floorf((z - oz) / ostep); float o; if (gone <= 0 || i < 0 || j < 0 || i >= OW || j >= OH) return 1;
    o = order[(j * OW + i) * 2] + 0.10f * snow_noise(x * 1500 / 310 + 300, z * 1500 / 310 + 300) + 0.05f * snow_noise(z * 12.5f, x * 12.5f); o = smooth(0, 0.42f, o - line_[0]); return o + (1 - o) * fresh;
}
int thaw_floor(float x, float z, u8 q[6]) {
    int i = (int)floorf((x - ox) / ostep), j = (int)floorf((z - oz) / ostep); if (gone <= 0 || !usable || !floor_ || i < 0 || j < 0 || i >= OW || j >= OH || thaw_left(x, z) > 0.12f) return 0; memcpy(q, floor_[j * OW + i], 6); return 1;
}
float thaw_lift(void) { int p = RD16(AREA_PLACE); return on_farm() || p == 44 ? 5 : p == 15 ? 80 : 26; }
float thaw_small(void) { return small_; }
float thaw_share(void) { return bare_share; }
float thaw_drip(void) { return port_drops ? drip : 0; }
void thaw_uniforms(GLuint p, int roofs) {
    gl.Uniform4f(gl.GetUniformLocation(p, "u_thaw"), line_[roofs ? 1 : 0], fresh, gone > 0 ? 1.0f : 0.0f, (float)roofs); if (gone <= 0) return;
    gl.Uniform4f(gl.GetUniformLocation(p, "u_where"), ox, oz, 1 / (OW * ostep), 1 / (OH * ostep));
    gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_order); gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D, roofs ? t_roof : t_under); gl.ActiveTexture(GL_TEXTURE0);
}
/* ------------------------------------------------------------ crates and the like: the same picture, but the one of autumn */
static wall_t face[3000]; static int nface;
static const char *TVS =
"#version 450 core\n" SNOW_GLSL
"layout(location=0) in vec3 pos; layout(location=1) in vec2 uv; layout(location=2) in uint page; out vec2 f_uv; out vec3 f_w; flat out uint f_page;\n"
"void main() { vec3 v = u_r * pos + u_t; f_uv = uv; f_page = page; f_w = pos; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.004, v.z); }\n";
static const char *TFS =
"#version 450 core\n" SNOW_GLSL
"in vec2 f_uv; in vec3 f_w; flat in uint f_page; layout(binding=2) uniform usampler2D u_autumn; out vec4 o;\n"
"uint word(uint x, uint y) { return texelFetch(u_autumn, ivec2(x & 1023u, y & 511u), 0).r; }\n"
"void main() {\n"
"  uvec2 t = uvec2(clamp(f_uv, 0.0, 255.0)); uint x = (f_page & 15u) * 64u, y = (f_page >> 4 & 1u) * 256u + t.y, dep = f_page >> 7 & 3u, cx = (f_page >> 16 & 63u) * 16u, cy = f_page >> 22, c;\n"
"  if (dep == 0u) c = word(cx + (word(x + (t.x >> 2), y) >> ((t.x & 3u) * 4u) & 15u), cy); else if (dep == 1u) c = word(cx + (word(x + (t.x >> 1), y) >> ((t.x & 1u) * 8u) & 255u), cy); else c = word(x + t.x, y);\n"
"  if (c == 0u) discard; vec3 col = vec3(c & 31u, c >> 5 & 31u, c >> 10 & 31u) / 31.0, n = normalize(cross(dFdx(f_w), dFdy(f_w))); if (n.y > 0.0) n = -n;\n"
"  float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832, dark = u_sunk.x > 0.5 ? max(sun_shadow(f_w + n * 12.0, n, noise, 12), sun_cards(f_w + n * 14.0, noise, 8)) : tree_shadow(f_w) * 0.8;\n"
"  o = vec4(min(col * 0.88 * (u_sunk.x > 0.5 ? mix(u_lit, u_dark, dark) : mix(vec3(1.0), vec3(0.58, 0.61, 0.70), dark)), vec3(1.0)), 0.0);\n"
"}\n";
void thaw_face(const wall_t *c) {
    wall_t *f = &face[nface]; int k; float a, b; if (gone <= 0 || !usable || nface > 2997 || c[0].page == 0xFFFFFFFFu) return;
    memcpy(f, c, sizeof *c * 3); nface += 3; if ((c[0].page & 0x1F) != 5 || c[0].page >> 16 != 0x3C97 || !on_farm()) return;
    /* the shipping bin has a picture of its own for its snowy roof; the one of its planks lies elsewhere */
    a = fminf(c[0].u, fminf(c[1].u, c[2].u)); b = fmaxf(c[0].u, fmaxf(c[1].u, c[2].u)); if (a < 23 || b > 101 || b - a < 4) return;
    for (k = 0; k < 3; k++) { f[k].u = 88 - (c[k].v - 12) * 56 / 90; f[k].v = 239.9f - 15.8f * (c[k].u - a) / (b - a); f[k].page = 8 | 0x3EA1u << 16; }
}
void thaw_faces(const view_t *v, int sunny, int trees) {
    static GLuint p, va, vb; static int done; int n = nface; nface = 0; if (!n || gone <= 0 || !usable || !t_autumn) return;
    if (!done) { done = -1; p = glr_program(TVS, TFS, "things without snow"); if (p) { done = 1; gl.GenVertexArrays(1, &va); gl.BindVertexArray(va); gl.GenBuffers(1, &vb); gl.BindBuffer(GL_ARRAY_BUFFER, vb); gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(wall_t), (void *)0); gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(wall_t), (void *)12); gl.VertexAttribIPointer(2, 1, GL_UNSIGNED_INT, sizeof(wall_t), (void *)20); for (done = 0; done < 3; done++) gl.EnableVertexAttribArray(done); done = 1; } }
    if (done < 0) return;
    snow_uniforms(p, v, sunny, trees); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_autumn); gl.ActiveTexture(GL_TEXTURE0);
    gl.BindVertexArray(va); gl.BindBuffer(GL_ARRAY_BUFFER, vb); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(wall_t) * n, face, GL_STREAM_DRAW); gl.DrawArrays(GL_TRIANGLES, 0, n);
}

/* ------------------------------------------------------------ dead grass, on a grid that lies still on the ground */
#define GAP 21.0f
#define BLADES 6
static const char *GVS =
"#version 450 core\n" SNOW_GLSL THAW_GLSL WIND_GLSL
"layout(binding=5) uniform sampler2D u_high; uniform vec4 u_grid; uniform vec2 u_along; uniform int u_many; out vec3 f_col;\n"        /* u_grid: first place along the picture and into it, gap; u_along: the way along the picture */
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n"
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n"
"void main() {\n"
"  gl_Position = vec4(0.0, 0.0, -1.0, 1.0); f_col = vec3(0.0); ivec2 c = ivec2(gl_InstanceID % u_many, gl_InstanceID / u_many); vec2 g = u_grid.xy + vec2(c) * u_grid.z; ivec2 id = ivec2(floor(g / u_grid.z + 0.5)); g = u_along * g.x + vec2(-u_along.y, u_along.x) * g.y; uint seed = uint(id.x + 40000) * 7919u + uint(id.y + 40000) * 104729u;\n"
"  vec4 s = rnd(seed); vec2 at = g + (s.xy - 0.5) * u_grid.z * 1.3; vec2 q = (at - u_where.xy) * u_where.zw; if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0) return;\n"
"  float grass = textureLod(u_below, q, 2.0).a; if (grass < 0.30 + 0.40 * s.z) return; float k = thaw_keep(at); if (k > 0.16) return; vec2 hd = textureLod(u_high, q, 0.0).rg; if (hd.y < 4.0) return;\n"
"  int i = gl_VertexID / 3, v = gl_VertexID % 3; vec4 a = rnd(seed + uint(i + 1) * 77u), b = rnd(seed + uint(i + 1) * 577u); vec3 foot = vec3(at.x + (a.x - 0.5) * 26.0, hd.x - 2.0, at.y + (a.y - 0.5) * 26.0);\n"
"  float len = (13.0 + 25.0 * a.z * a.z + 7.0 * texture(u_grain, at / 900.0).r) * smoothstep(0.25, 0.7, grass), way = a.w * 6.2832, lean = 0.55 + 0.85 * b.x, gust = wind_at(at); vec2 d = vec2(cos(way), sin(way)); vec3 tip = foot + vec3(d.x * lean, -1.0, d.y * lean) * len; tip.xz += u_wind.xy * gust * len * (0.22 + 0.10 * sin(u_wind.w * (3.0 + b.y) + b.z * 6.28));\n"
"  vec3 side = normalize(vec3(u_r[0][0], 0.0, u_r[2][0])) * (1.7 + 1.3 * b.y); vec3 p = v == 0 ? foot - side : v == 1 ? foot + side : tip;\n"
"  vec3 e = u_r * p + u_t; gl_Position = vec4((u_p.xy * e.z + e.xy * u_p.z) / vec2(512.0, 256.0) - e.z, 4.0 + 4.0 * u_grid.w / e.z, e.z);\n"
"  vec3 up = foot - vec3(0.0, 9.0, 0.0); float dark = 0.0; if (u_sunk.x > 0.5) dark = max(sun_shadow(up, vec3(0.0), s.w * 6.28, 5), sun_cards(up, s.w * 6.28, 5)); else dark = 0.85 * tree_shadow(foot);\n"
"  vec3 col = textureLod(u_below, q, 3.0).rgb; float l = dot(col, vec3(0.30, 0.59, 0.11)); col = l * mix(vec3(1.32, 1.08, 0.66), mix(vec3(1.12, 0.86, 0.56), vec3(0.92, 1.0, 0.52), step(0.72, b.w)), a.z);\n"
"  f_col = col * (v == 2 ? 1.22 + 0.25 * b.z : 0.66) * (u_sunk.x > 0.5 ? mix(u_lit, u_dark, dark) : mix(vec3(1.0), vec3(0.58, 0.61, 0.70), dark));\n"
"}\n";
static const char *GFS = "#version 450 core\nin vec3 f_col; out vec4 o; void main() { o = vec4(min(f_col, vec3(1.0)), 0.0); }\n";
void thaw_draw(const view_t *v, int sunny, int trees) {
    static int done; float U[2], l, eye[3], lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, level = on_mountain() ? (float)(s32)RD32(0x80071B04) : 0, tall = on_mountain() ? 700 : 0; int i, j, h, nx, nz;
    if (gone <= 0 || !usable || bare_share < 0.002f) return;
    if (!done) { done = -1; gprog = glr_program(GVS, GFS, "dead grass"); if (gprog) { done = 1; gl.GenVertexArrays(1, &gvao); } } if (done < 0) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    l = hypotf(v->m[0], v->m[2]); if (l < 0.01f) return; U[0] = v->m[0] / l; U[1] = v->m[2] / l;
    for (j = 0; j < 4; j++) for (h = -1; h < 2; h += 2) {
        float s[3] = { (j & 1 ? v->x2 + 4 : v->x1 - 4) - v->ox, (j & 2 ? v->y2 + 6 : v->y1 - 4) - v->oy, v->h }, d[3], g; for (i = 0; i < 3; i++) d[i] = v->back[i] * s[0] + v->back[3 + i] * s[1] + v->back[6 + i] * s[2];
        g = d[1] > 1e-3f ? (level + h * tall - eye[1]) / d[1] : 1e9f; if (g < 0) g = 0; if (g * v->h > 16000) g = 16000 / v->h;
        { float X = eye[0] + d[0] * g, Z = eye[2] + d[2] * g, a = X * U[0] + Z * U[1], b = Z * U[0] - X * U[1]; lo[0] = fminf(lo[0], a); hi[0] = fmaxf(hi[0], a); lo[1] = fminf(lo[1], b); hi[1] = fmaxf(hi[1], b); }
    }
    for (i = 0; i < 2; i++) lo[i] = floorf(lo[i] / GAP) * GAP;
    nx = (int)((hi[0] - lo[0]) / GAP) + 1; nz = (int)((hi[1] - lo[1]) / GAP) + 1; if (nx > 460) { lo[0] += (nx - 460) / 2 * GAP; nx = 460; } if (nz > 460) nz = 460; { static int n; if (getenv("HMBTN_THAWLOG") && ++n % 240 == 1) rt_log("thaw: grass on %d x %d places\n", nx, nz); }
    snow_uniforms(gprog, v, sunny, trees); thaw_uniforms(gprog, 0); wind_uniforms(gprog); gl.Uniform4f(gl.GetUniformLocation(gprog, "u_grid"), lo[0], lo[1], GAP, thaw_lift() + 1); gl.Uniform1i(gl.GetUniformLocation(gprog, "u_many"), nx); gl.Uniform2f(gl.GetUniformLocation(gprog, "u_along"), U[0], U[1]);
    gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_high); gl.ActiveTexture(GL_TEXTURE0);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1); gl.Disable(GL_BLEND);
    gl.BindVertexArray(gvao); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 3 * BLADES, nx * nz, 0);
}
