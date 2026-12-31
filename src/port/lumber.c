/* The wood in the forest. The game has it as boxes with pictures of bark on them; here
 * are round logs, a stump with roots, a chopping block and split wood, each where the
 * old one lay, as long and as thick. stones.c gives them bark, rings and snow. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "lumber.h"
#include "hide.h"
#include "stones.h"
#include "rope.h"
#define FOREST 52
static hides_t hides; static wood_t *w; static int nw, cap; static lumber_t things[40]; static int nthing;
static const float box[5][7] = {      /* x, y, z from; to; which picture (0: any) */
    { -6260, -280, 7270, -5310, 4, 7770, 7 }, { -7460, -280, 7270, -6390, 4, 7770, 7 }, { -4990, -164, 6394, -4630, 4, 6806, 0 }, { -5364, -276, 3890, -5174, 4, 4072, 0 }, { -5450, -290, 4080, -5150, 4, 6040, -1 },
};

static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x3C6EF372u) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
static float rnd(int a, int b) { return (dice((u32)a, (u32)b) & 0xFFFF) / 65535.0f; }
static float wave(float x, int seed) { int i = (int)floorf(x); float f = x - i; f = f * f * (3 - 2 * f); return (rnd(i, seed) + (rnd(i + 1, seed) - rnd(i, seed)) * f) * 2 - 1; }
static float round_(float turn, float x, int seed, int parts) { float t = turn / 6.2832f * parts, f; int i = (int)floorf(t); f = t - i; f = f * f * (3 - 2 * f); return wave(x, seed + (i % parts + parts) % parts) * (1 - f) + wave(x, seed + ((i + 1) % parts + parts) % parts) * f; }
static wood_t *corner(void) { if (nw == cap) { cap = cap ? cap * 2 : 32768; w = realloc(w, sizeof *w * (size_t)cap); } memset(&w[nw], 0, sizeof *w); return &w[nw++]; }
static void tri(const wood_t *a, const wood_t *b, const wood_t *c) { *corner() = *a; *corner() = *b; *corner() = *c; }
static lumber_t *begin(float x, float y, float z, float dot, float kind) {
    lumber_t *t = &things[nthing]; t->first = nw; t->root[0] = x; t->root[1] = y; t->root[2] = z; t->root[3] = dot; t->own[0] = 0; t->own[1] = rnd(nthing, 77); t->own[2] = kind; t->own[3] = 0; nthing++; return t;
}

/* a log that lies along x; five to a pile, and each takes light from the others */
#define ROUND 24
#define ALONG 30
static const float heap[5][2] = { { 7360, 69 }, { 7520, 69 }, { 7680, 69 }, { 7440, 207 }, { 7600, 207 } };
static float open_at(int me, float y, float z, float ny, float nz) {
    float o = 1; int i; y += ny * 26; z += nz * 26;
    for (i = 0; i < 5; i++) if (i != me) { float d = hypotf(y - heap[i][1], z - heap[i][0]) - 74; o *= 0.25f + 0.75f * fminf(fmaxf(d + 22, 0) / 60, 1); }
    return o * (0.35f + 0.65f * fminf(fmaxf(y, 0) / 60, 1));
}
static void log_(int me, float x0, float x1, int seed) {
    const float R = 76, dot = R / 9; float z0 = heap[me][0], y0 = heap[me][1], len = x1 - x0; static wood_t g[ALONG + 1][ROUND + 1]; int i, j, e; lumber_t *t;
    x1 -= 16 * rnd(seed, 1); x0 += 22 * rnd(seed, 2); t = begin((x0 + x1) / 2, 0, z0, dot, 7);
#define THICK(a, s) (R * (0.985f + 0.030f * (rnd(seed, 9) - 0.5f) + 0.05f * ((s) - 0.5f) * (rnd(seed, 3) > 0.5f ? 1 : -1) + 0.030f * round_(a, (s) * len / 210, seed * 31, 5) + 0.014f * round_(a, (s) * len / 60, seed * 57, 9)))
    for (i = 0; i <= ALONG; i++) for (j = 0; j <= ROUND; j++) {
        float s = (float)i / ALONG, a = 6.2832f * (j % ROUND) / ROUND, r = THICK(a, s), dr = (THICK(a + 0.1f, s) - THICK(a - 0.1f, s)) / 0.2f, dl = (THICK(a, s + 0.01f) - THICK(a, s - 0.01f)) / (0.02f * len), c = cosf(a), q = sinf(a), n[3], l; wood_t *o = &g[i][j];
        n[0] = -dl; n[1] = q - dr / r * c; n[2] = c + dr / r * q; l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        o->p[0] = (x0 + (x1 - x0) * s - t->root[0]) / dot; o->p[1] = (y0 + q * r) / dot; o->p[2] = c * r / dot; o->n[0] = n[0] / l; o->n[1] = n[1] / l; o->n[2] = n[2] / l;
        o->at[0] = c * r / dot; o->at[1] = q * r / dot; o->at[2] = o->p[0]; o->at[3] = 0; o->open = open_at(me, y0 + q * r, z0 + c * r, q, c);
    }
    for (i = 0; i < ALONG; i++) for (j = 0; j < ROUND; j++) { tri(&g[i][j], &g[i + 1][j], &g[i][j + 1]); tri(&g[i][j + 1], &g[i + 1][j], &g[i + 1][j + 1]); }
    for (e = 0; e < 2; e++) {       /* cut at both ends; the bark stands a little over the wood */
        static const float in[5] = { 1, 0.93f, 0.62f, 0.31f, 0 }; float d = e ? 1.0f : -1.0f, x = g[e * ALONG][0].p[0]; wood_t c[5][ROUND + 1];
        for (i = 0; i < 5; i++) for (j = 0; j <= ROUND; j++) { const wood_t *b = &g[e * ALONG][j]; wood_t *o = &c[i][j]; *o = *b; o->at[0] *= in[i]; o->at[1] *= in[i]; o->p[0] = x - (i ? d * 0.25f : 0); o->p[1] = y0 / dot + o->at[1]; o->p[2] = o->at[0]; o->n[0] = d; o->n[1] = o->n[2] = 0; o->at[3] = i ? 1.0f : 0.0f; o->open = 0.72f + 0.28f * fminf(o->p[1] * dot / 90, 1); }
        for (i = 0; i < 4; i++) for (j = 0; j < ROUND; j++) { tri(&c[i][j], &c[i + 1][j], &c[i][j + 1]); if (i < 3) tri(&c[i][j + 1], &c[i + 1][j], &c[i + 1][j + 1]); }
    }
    t->count = nw - t->first;
}

/* what stands: the stump with its roots, the block */
static void post(float x, float z, float R, float high, float foot, int seed, float kind, float dots) {
    enum { UP = 14, N_ = 40 }; const float dot = R / dots; static wood_t g[UP + 1][N_ + 1]; int i, j; lumber_t *t = begin(x, 0, z, dot, kind);
#define WIDE(a, h) (R * (0.985f + 0.030f * round_(a, (h) / 90, seed * 31, 7) + 0.012f * round_(a, (h) / 40, seed * 57, 13)) + (foot - R) * powf(fmaxf(1 - (h) / (high * 0.62f), 0), 2) * (0.72f + 0.55f * powf(0.5f + 0.5f * cosf(5 * (a) + 1.1f * sinf((a) * 2 + seed)), 1.5f)))
    for (i = 0; i <= UP; i++) for (j = 0; j <= N_; j++) {
        float h = high * i / UP, a = 6.2832f * (j % N_) / N_, r = WIDE(a, h), dr = (WIDE(a + 0.05f, h) - WIDE(a - 0.05f, h)) / 0.1f, dh = (WIDE(a, h + 3) - WIDE(a, fmaxf(h - 3, 0))) / (h < 3 ? h + 3 : 6), c = cosf(a), q = sinf(a), n[3], l; wood_t *o = &g[i][j];
        n[0] = c + dr / r * q; n[1] = -dh; n[2] = q - dr / r * c; l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        o->p[0] = c * r / dot; o->p[1] = h / dot; o->p[2] = q * r / dot; o->n[0] = n[0] / l; o->n[1] = n[1] / l; o->n[2] = n[2] / l; o->at[0] = o->p[0]; o->at[1] = o->p[2]; o->at[2] = o->p[1]; o->at[3] = 0; o->open = 0.45f + 0.55f * fminf(h / 70, 1);
    }
    for (i = 0; i < UP; i++) for (j = 0; j < N_; j++) { tri(&g[i][j], &g[i][j + 1], &g[i + 1][j]); tri(&g[i][j + 1], &g[i + 1][j + 1], &g[i + 1][j]); }
    { static const float in[6] = { 1, 0.95f, 0.7f, 0.45f, 0.2f, 0 }; wood_t c[6][N_ + 1];
      for (i = 0; i < 6; i++) for (j = 0; j <= N_; j++) { wood_t *o = &c[i][j]; *o = g[UP][j]; o->at[0] *= in[i]; o->at[1] *= in[i]; o->p[0] = o->at[0]; o->p[2] = o->at[1]; o->p[1] -= i ? 0.3f : 0; o->n[0] = o->n[2] = 0; o->n[1] = 1; o->at[3] = i ? 1.0f : 0.0f; o->open = 1; }
      for (i = 0; i < 5; i++) for (j = 0; j < N_; j++) { tri(&c[i][j], &c[i][j + 1], &c[i + 1][j]); if (i < 4) tri(&c[i][j + 1], &c[i + 1][j + 1], &c[i + 1][j]); } }
    t->count = nw - t->first;
}

/* a quarter of a log that leans on the hut: two split faces that meet in front, bark behind */
static void split(float z, int seed) {
    const float R = 80, dot = R / 9; enum { L_ = 6, B_ = 6 }; float lean = 0.05f * (rnd(seed, 1) - 0.5f), long_ = 257 * (1 + 0.05f * (rnd(seed, 2) - 0.6f)), l[2] = { -156 / 257.0f + lean, 204 / 257.0f }, o[2] = { 204 / 257.0f, 156 / 257.0f }, big = 0.94f + 0.08f * rnd(seed, 3), twist = 0.10f * (rnd(seed, 4) - 0.5f); int i, j, k; wood_t g[L_ + 1][3 + B_ + 1 + 2]; lumber_t *t = begin(-5224, 0, z + 56, dot, 8);
#define PUT(q, u_, o_, s_, nu, no, nl) { float s__ = (s_) * long_; (q)->p[0] = (o[0] * (o_) + l[0] * s__) / dot; (q)->p[1] = (16 + o[1] * (o_) + l[1] * s__) / dot; (q)->p[2] = (u_) / dot; (q)->n[0] = o[0] * (no) + l[0] * (nl); (q)->n[1] = o[1] * (no) + l[1] * (nl); (q)->n[2] = (nu); }
    for (i = 0; i <= L_; i++) {
        float s = (float)i / L_, bow = 3.5f * wave(s * 2.3f, seed * 7), wide = R * big * (1 + 0.03f * wave(s * 3, seed * 11)); wood_t *q;
#define FACE(j_, a_, d_, na_, cut_) { float a__ = (a_) + twist, u__ = cosf(a__) * (d_), v__ = sinf(a__) * (d_); q = &g[i][j_]; memset(q, 0, sizeof *q); PUT(q, u__, 57 + v__ + bow, s, cosf((na_) + twist), sinf((na_) + twist), 0) q->at[0] = (cut_) ? (d_) / dot : 9 * cosf(a__); q->at[1] = (cut_) ? 0 : 9 * sinf(a__); q->at[2] = s * long_ / dot; q->at[3] = (cut_); q->open = 0.45f + 0.55f * fminf((q->p[1] * dot) / 60, 1); }
        FACE(0, -2.3562f, wide, -3.9270f, 1.0f) q->open *= 0.75f; FACE(1, -2.3562f, 0, -3.9270f, 1.0f)        /* the edge in front, and to both sides from it */
        FACE(2, -0.7854f, 0, 0.7854f, 1.0f) FACE(3, -0.7854f, wide, 0.7854f, 1.0f) q->open *= 0.75f;
        for (j = 0; j <= B_; j++) { float a = -2.3562f + 1.5708f * j / B_; FACE(4 + j, a, wide * 1.03f, a, 0.0f) }
    }
    for (i = 0; i < L_; i++) for (j = 0; j < 4 + B_; j++) { if (j == 1 || j == 3) continue; tri(&g[i][j], &g[i + 1][j], &g[i][j + 1]); tri(&g[i][j + 1], &g[i + 1][j], &g[i + 1][j + 1]); }
    for (j = 0; j < B_; j++) { wood_t c[3]; for (k = 0; k < 3; k++) { c[k] = k ? g[L_][4 + j + k - 1] : g[L_][1]; c[k].n[0] = l[0]; c[k].n[1] = l[1]; c[k].n[2] = 0; if (!k) c[k].at[0] = c[k].at[1] = 0; c[k].at[3] = 1; c[k].open = 0.9f; } tri(&c[0], &c[1], &c[2]); }
    t->count = nw - t->first;
}

void lumber_area(u32 tmd) {
    static const u8 F[8][5] = { { 3, 0, 8, 16, 0 }, { 3, 4, 20, 28, 1 }, { 4, 0, 8, 16, 0 }, { 4, 4, 24, 32, 1 }, { 3, 0, 16, 24, 0 }, { 3, 4, 28, 36, 1 }, { 4, 0, 20, 28, 0 }, { 4, 4, 36, 44, 1 } };
    static const s16 along[13] = { 4100, 4216, 4332, 4448, 4572, 4688, 5180, 5296, 5404, 5520, 5632, 5752, 5884 }; u32 base = tmd + 12; int nobj = (int)RD32(tmd + 8), o, i, k, b;
    hides.n = nthing = 0;
    if (!gpu_gl || !outdoors() || RD16(AREA_PLACE) != FOREST || nobj <= 0 || nobj > 2000) return;
    for (o = 0; o < nobj; o++) {
        u32 ob = base + (u32)o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), n = (int)RD32(ob + 4);
        for (i = 0; i < np && i < 20000; i++) {
            u32 mode = RD8(p + 3); const u8 *q = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; int page = q[4] ? RD16(p + q[1] + 6) & 31 : -1;
            if ((mode & 0xE0) != 0x20) break;
            for (k = 0; k < q[0]; k++) { int vi = RD16(p + q[2] + k * 2), e; u32 a = vt + (u32)(vi < n ? vi : 0) * 8; for (e = 0; e < 3; e++) { float c = (s16)RD16(a + (u32)e * 2); lo[e] = fminf(lo[e], c); hi[e] = fmaxf(hi[e], c); } }
            for (b = 0; b < 5; b++) if (lo[0] >= box[b][0] && lo[1] >= box[b][1] && lo[2] >= box[b][2] && hi[0] <= box[b][3] && hi[1] <= box[b][4] && hi[2] <= box[b][5] && (box[b][6] == 0 ? hi[1] - lo[1] > 20 || hi[1] < -100 : box[b][6] < 0 ? hi[2] - lo[2] < 200 && (page == 7 || (page == 5 && hi[1] - lo[1] > 150)) : page == (int)box[b][6]))        /* the porch's steps are wider than split wood; in winter they are on the same page */ { hides_add(&hides, ob, p, q[2], q[0]); break; }
            p += q[3];
        }
    }
    if (!nw || nthing == 0) {        /* always the same */
        nw = 0; for (i = 0; i < 5; i++) { log_(i, -6248, -5320, 11 + i); log_(i, -7448, -6400, 31 + i); }
        post(-4812, 6600, 137, 160, 192, 5, 6, 19); post(-5270, 3981, 91, 272, 96, 8, 4, 9); for (i = 0; i < 13; i++) split(along[i], 50 + i);
    }
    rt_log("lumber: %d pieces of wood, %d corners, %d old faces out\n", nthing, nw, hides.n);
}
int lumber_things(const lumber_t **list, const wood_t **corners, int *ncorner) { if (RD16(AREA_PLACE) == 44) return rope_things(list, corners, ncorner); if (!port_wood) return 0; *list = things; *corners = w; *ncorner = nw; return hides.n && nthing && RD16(AREA_PLACE) == FOREST ? nthing : 0; }
void lumber_object(u32 ob, int back) { hides_object(&hides, ob, back, port_wood && stones_ready()); }
int lumber_hides(u32 prim) { return port_wood && hides_has(&hides, prim); }
