/* Water lilies and reeds. They grow in the lake only; the farm's pond and the
 * river stay clear. The lilies lie in a few groups a little way out, so that the fish can still be
 * seen; the reeds stand in the shallows, mostly on the far bank, where they hide neither
 * the water nor the player. Everything keeps its place all year and follows the calendar:
 * leaves and green shoots in spring, flowers in summer (open by day, shut at night and
 * half shut in the rain), yellow leaves and golden reeds in autumn, dry stalks in winter.
 * The wind of the grass bends the reeds, the leaves ride on the water. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "amount.h"
#include "lilies.h"
#include "water.h"
#include "wind.h"
#include "wet.h"
#include "dew.h"
#include "sun.h"
#include "snow.h"

int port_lilies = 1;
#define SEASON  0x80070CF2u
#define HERO    0x80071B00u
#define HOUR    0x80070CF8u
#define PI 3.14159265f
#define DT (1 / 60.0f)

static u32 seed = 1;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }

/* ------------------------------------------------------------ the shapes */
typedef struct { float p[3], n[3], at[4], c[4]; } corner_t;     /* c: colour and which part it is */
enum { BLADE, STEM, HEAD, LEAF, PETAL, HEART };
enum { REED, CATTAIL = 3, PAD = 5, BLOOM = 8, SHAPES };         /* three of the reeds, two with brown heads, three leaves, the flower */
static corner_t *mesh; static int ncorner, room; static struct { int first, count; } shape[SHAPES];
static void put(const float *p, const float *n, float a, float b, float c, float d, const float *col, int part) {
    corner_t *q; if (ncorner == room) { room = room ? room * 2 : 8192; mesh = realloc(mesh, sizeof *mesh * (size_t)room); }
    q = &mesh[ncorner++]; memcpy(q->p, p, 12); memcpy(q->n, n, 12); q->at[0] = a; q->at[1] = b; q->at[2] = c; q->at[3] = d; memcpy(q->c, col, 12); q->c[3] = (float)part;
}
/* one blade: up from its foot, leaning over, with a fold along the middle */
static void blade(float x, float z, float a, float high, float lean, float droop, float wide, const float *lo, const float *hi) {
    enum { N = 8 }; float P[N + 1][3][3], nl[N + 1][2][3], id = rnd(), face = a + PI / 2 + among(-0.5f, 0.5f); int i, k;
    for (i = 0; i <= N; i++) {
        float t = (float)i / N, out = lean * t * t + droop * t * t * t * t, up = high * (t - 0.42f * droop * t * t * t * t), w = wide * (0.55f + 0.45f * smooth(0, 0.18f, t)) * (1 - powf(t, 2.6f)) + 0.0006f, m[3] = { x + cosf(a) * out, up - 0.10f, z + sinf(a) * out };
        for (k = 0; k < 3; k++) { float s = (float)(k - 1); P[i][k][0] = m[0] + cosf(face) * w * s + (k == 1 ? cosf(a) * w * 0.35f : 0); P[i][k][1] = m[1]; P[i][k][2] = m[2] + sinf(face) * w * s + (k == 1 ? sinf(a) * w * 0.35f : 0); }
        for (k = 0; k < 2; k++) { float s = k ? 0.45f : -0.45f, over = clampf((2 * lean * t + 4 * droop * t * t * t) / high, 0, 1.5f); nl[i][k][0] = -cosf(a) * 0.9f + cosf(face) * s; nl[i][k][1] = 0.25f + over; nl[i][k][2] = -sinf(a) * 0.9f + sinf(face) * s; }
    }
    for (i = 0; i < N; i++) for (k = 0; k < 2; k++) {
        static const int q[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } }; int j;
        for (j = 0; j < 6; j++) { int r = i + q[j][0], s = k + q[j][1], b; float t = (float)r / N, col[3]; for (b = 0; b < 3; b++) col[b] = lo[b] + (hi[b] - lo[b]) * smooth(0, 0.75f, t); put(P[r][s], nl[r][k], P[r][s][1], (float)(s - 1), id, 0.3f + 0.7f * smooth(0, 0.35f, t), col, BLADE); }
    }
}
/* a round stalk, or the brown head on it, between two heights */
static void rod(float x, float z, float a, float lean, float y0, float y1, float r0, float r1, int bulge, const float *col, int part) {
    enum { N = 7, M = 6 }; int i, j, k; float id = rnd();
    for (i = 0; i < M; i++) for (j = 0; j < N; j++) for (k = 0; k < 6; k++) {
        static const int q[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } }; float t = (float)(i + q[k][0]) / M, w = (j + q[k][1]) * 2 * PI / N, y = y0 + (y1 - y0) * t, r = r0 + (r1 - r0) * t, out = lean * y * y, p[3], n[3];
        if (bulge) r = r0 * sqrtf(fmaxf(1 - powf(fabsf(2 * t - 1), 5.0f), 0.01f)); p[0] = x + cosf(a) * out + cosf(w) * r; p[1] = y; p[2] = z + sinf(a) * out + sinf(w) * r; n[0] = cosf(w); n[1] = bulge ? (t - 0.5f) * 0.9f : 0.1f; n[2] = sinf(w); put(p, n, y, t, id, 1, col, part);
    }
}
static void reeds(int heads) {
    static const float lo[3] = { 0.30f, 0.40f, 0.16f }, hi[3] = { 0.42f, 0.60f, 0.22f }, brown[3] = { 0.36f, 0.20f, 0.09f }, stalk[3] = { 0.44f, 0.55f, 0.24f }, spike[3] = { 0.66f, 0.56f, 0.32f }; int i, n = heads ? 13 : 19;
    for (i = 0; i < n; i++) { float a = (i + among(-0.4f, 0.4f)) * 2 * PI * 0.382f * 1.0f, r = 0.20f * sqrtf(rnd()), high = among(0.55f, 0.98f); blade(cosf(a) * r, sinf(a) * r, a + among(-0.6f, 0.6f), high, high * among(0.05f, 0.30f), rnd() < 0.4f ? among(0.10f, 0.34f) : among(0, 0.08f), among(0.014f, 0.021f), lo, hi); }
    for (i = 0; i < heads; i++) {
        float a = among(0, 2 * PI), r = 0.13f * sqrtf(rnd()), x = cosf(a) * r, z = sinf(a) * r, top = among(0.88f, 1.12f), l = among(0.02f, 0.13f), h = among(0.15f, 0.20f);
        rod(x, z, a, l, -0.10f, top, 0.0075f, 0.0055f, 0, stalk, STEM); rod(x, z, a, l, top - h - 0.07f, top - 0.07f, 0.030f, 0.030f, 1, brown, HEAD); rod(x, z, a, l, top - 0.07f, top + 0.05f, 0.006f, 0.002f, 0, spike, STEM);
    }
}
/* a leaf: a disc with a slit, its rim a little up and down */
static void pad(int which) {
    enum { R = 5, N = 40 }; static const float slit[3] = { 0.16f, 0.24f, 0.10f }; static const float green[3] = { 0.22f, 0.44f, 0.15f }; float ph = among(0, 6), P[R + 1][N + 1][3], Q[R + 1][N + 1][3]; int i, j, k;
    for (i = 0; i <= R; i++) for (j = 0; j <= N; j++) {
        float t = (float)i / R, a = slit[which] + (2 * PI - 2 * slit[which]) * j / N, near_ = fminf(a, 2 * PI - a) - slit[which], r = t * (1 + 0.025f * sinf(a * 5 + ph) + 0.018f * sinf(a * 9 + ph * 2)) * (1 - 0.10f * expf(-near_ * near_ * 60) * t), up = 0.055f * t * t * t * (0.55f + 0.45f * sinf(a * 3 + ph * 1.3f)) + 0.030f * smooth(0.80f, 1, t) + 0.008f * (1 - t);
        P[i][j][0] = cosf(a) * r; P[i][j][1] = up; P[i][j][2] = sinf(a) * r; Q[i][j][0] = -cosf(a) * 0.20f * t * t * (0.55f + 0.45f * sinf(a * 3 + ph * 1.3f)); Q[i][j][1] = 1; Q[i][j][2] = -sinf(a) * 0.20f * t * t * (0.55f + 0.45f * sinf(a * 3 + ph * 1.3f));
    }
    for (i = 0; i < R; i++) for (j = 0; j < N; j++) for (k = 0; k < 6; k++) {
        static const int q[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } }; int r = i + q[k][0], s = j + q[k][1]; put(P[r][s], Q[r][s], (float)r / R, (slit[which] + (2 * PI - 2 * slit[which]) * s / N) / (2 * PI), 0, 1, green, LEAF);
    }
}
/* the flower: each petal lies along its own way out; the shader folds it up. p: across, out of its own face, along */
static void petal(float turn, int ring, float len, float wide, float cup) {
    enum { N = 6, M = 4 }; static const float white[3] = { 1, 1, 1 }; int i, j, k; float id = rnd();
    for (i = 0; i < N; i++) for (j = 0; j < M; j++) for (k = 0; k < 6; k++) {
        static const int q[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } }; float t = (float)(i + q[k][0]) / N, x = (float)(j + q[k][1]) / M * 2 - 1, w = wide * powf(sinf(PI * powf(fminf(t, 0.999f), 0.80f)), 0.72f) * (1 - 0.15f * t) + 0.012f * (1 - t), p[3], n[3];
        p[0] = x * w; p[1] = cup * x * x * w * 2.2f + 0.10f * t * t * len; p[2] = 0.04f + t * len; n[0] = -x * cup * 1.6f; n[1] = 1; n[2] = -0.2f * t; put(p, n, t, x, turn, ring + 0.9f * id, white, PETAL);
    }
}
static void bloom(void) {
    static const float yellow[3] = { 0.98f, 0.74f, 0.14f }; int i, k;
    for (i = 0; i < 9; i++) petal((i + among(-0.12f, 0.12f)) * 2 * PI / 9, 0, 1.00f, 0.25f, 0.55f);
    for (i = 0; i < 9; i++) petal((i + 0.5f + among(-0.12f, 0.12f)) * 2 * PI / 9, 1, 0.90f, 0.22f, 0.65f);
    for (i = 0; i < 7; i++) petal((i + 0.25f + among(-0.12f, 0.12f)) * 2 * PI / 7, 2, 0.70f, 0.17f, 0.75f);
    for (i = 0; i < 26; i++) {      /* the yellow threads in the middle */
        float a = i * 2.4f, r = 0.17f * sqrtf((i + 0.5f) / 26), l = 0.20f + 0.10f * rnd(), w = 0.022f, c = cosf(a), s = sinf(a); static const int q[6][2] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
        for (k = 0; k < 6; k++) { float t = (float)q[k][0], x = q[k][1] * 2.0f - 1, o = r + t * r * 0.8f, p[3] = { c * o - s * x * w * (0.6f + t), t * l + 0.03f, s * o + c * x * w * (0.6f + t) }, n[3] = { c * 0.6f, 0.8f, s * 0.6f }; put(p, n, t, x, 0, 1, yellow, HEART); }
    }
}
static void make(void) {
    int i; seed = 0x11E7u; for (i = 0; i < SHAPES; i++) { shape[i].first = ncorner; if (i < CATTAIL) reeds(0); else if (i < PAD) reeds(i == CATTAIL ? 3 : 5); else if (i < BLOOM) pad(i - PAD); else bloom(); shape[i].count = ncorner - shape[i].first; }
}

/* ------------------------------------------------------------ where they grow */
typedef struct { float x, y, z, size, yaw, own, more, kind; } plant_t;      /* as the shader takes it. more: how old the year has made it, or how far the flower is open; kind: 0 reeds, 1 leaf, 2 flower (.0 white .1 pink .2 yellow) */
typedef struct { plant_t p; int shape; float rank; } grown_t;       /* rank: which come first when there are fewer */
#define MOST 520
static grown_t grown[MOST]; static int ngrown; static plant_t inst[MOST]; static struct { int from, n; } batch[SHAPES]; static int nseen, seen_map = -1, seen_day = -1, seen_much = -1;
static float level_, clock_, much_reed, much_pad, reed_high, pad_size, autumn, winter;

static int still(float x, float z, float *shore) { float y; return water_still(x, z, shore, &y) && (level_ = y, *shore > 0); }
static void inland(float x, float z, float *dx, float *dz) {         /* the way to the bank */
    float a = 0, b = 0, c = 0, d = 0, y, l; water_still(x + 40, z, &a, &y); water_still(x - 40, z, &b, &y); water_still(x, z + 40, &c, &y); water_still(x, z - 40, &d, &y); *dx = b - a; *dz = d - c; l = hypotf(*dx, *dz) + 1e-4f; *dx /= l; *dz /= l;
}
static int add(int shape_, float x, float z, float size, float kind, float rank) {
    grown_t *g; if (ngrown == MOST) return 0; g = &grown[ngrown++]; g->shape = shape_; g->rank = rank; g->p = (plant_t){ x, level_, z, size, among(0, 2 * PI), rnd(), 0, kind }; return 1;
}
static int beside(float x, float z, float r, float share) {      /* does it lie free of the other leaves? */
    int i; for (i = 0; i < ngrown; i++) if (grown[i].shape >= PAD && grown[i].shape < BLOOM && hypotf(grown[i].p.x - x, grown[i].p.z - z) < (grown[i].p.size + r) * share) return 0; return 1;
}
static void sow(void) {
    float b[4], s; int groups = 7, stands = 17, i, k, t; float mid[8][3]; int nmid = 0; ngrown = 0;
    seed = 0x3A7F21u ^ (u32)RD16(AREA_PLACE) * 2654435761u;
    b[0] = -13600; b[1] = 5600; b[2] = -7600; b[3] = 11200;
    /* the lilies: groups, the first the largest */
    for (i = 0; i < groups; i++) {
        float R = 470.0f * (i ? among(0.55f, 0.85f) : 1), x = 0, z = 0, tone = rnd() < 0.5f ? 2.0f : rnd() < 0.7f ? 2.1f : 2.2f; int many = (int)(R * R / 8200) + 3;
        for (t = 0; t < 900; t++) { float want = among(200, 620); x = among(b[0], b[2]); z = among(b[1], b[3]); if (!still(x, z, &s) || s < want * 0.8f || s > want * 1.35f) continue; for (k = 0; k < nmid && hypotf(mid[k][0] - x, mid[k][1] - z) > (mid[k][2] + R) * 1.5f; k++) {} if (k == nmid) break; }
        if (t == 900) continue; mid[nmid][0] = x; mid[nmid][1] = z; mid[nmid++][2] = R;
        for (k = 0; k < many; k++) for (t = 0; t < 40; t++) {
            float a = among(0, 2 * PI), d = R * powf(rnd(), 0.62f), r = among(48, 88) * (1 - 0.22f * d / R), px = x + cosf(a) * d * 1.25f, pz = z + sinf(a) * d * 0.80f;
            if (!still(px, pz, &s) || s < r + 26 || !beside(px, pz, r, 0.90f)) continue; add(PAD + (int)(rnd() * 3), px, pz, r, 1, rnd()); break;
        }
        for (k = 0; k < 2 + many / 5; k++) for (t = 0; t < 60; t++) {        /* flowers in the gaps */
            float a = among(0, 2 * PI), d = R * 0.85f * sqrtf(rnd()), px = x + cosf(a) * d * 1.25f, pz = z + sinf(a) * d * 0.80f; int j, near_ = 0; if (!still(px, pz, &s) || s < 70 || !beside(px, pz, 10, 0.80f)) continue;
            for (j = 0; j < ngrown; j++) { float q = hypotf(grown[j].p.x - px, grown[j].p.z - pz); if (grown[j].shape == BLOOM && q < 150) near_ = -99; if (grown[j].shape < BLOOM && grown[j].shape >= PAD && q < 150) near_++; }
            if (near_ < 1) continue; add(BLOOM, px, pz, among(40, 52), tone, rnd()); break;
        }
    }
    /* the reeds: stands along the bank */
    for (i = 0; i < stands; i++) {
        float x = 0, z = 0, dx, dz, up = 0, tall = among(0.82f, 1.10f); int many = 3 + (int)(rnd() * 8), brown = rnd() < 0.55f;
        for (t = 0; t < 1500; t++) { x = among(b[0], b[2]); z = among(b[1], b[3]); if (!still(x, z, &s) || s > 60) continue; inland(x, z, &dx, &dz); up = (dz - dx) * 0.7071f; if (rnd() < (up > 0.25f ? 1 : up > -0.2f ? 0.30f : 0.04f)) break; }
        if (t == 1500) continue;
        for (k = 0; k < many; k++) for (t = 0; t < 60; t++) {
            float px = x + among(-230, 230), pz = z + among(-230, 230), ax, az, a2; int j; if (!still(px, pz, &s) || s < 14 || s > 78 || !beside(px, pz, 30, 1)) continue; inland(px, pz, &ax, &az); a2 = (az - ax) * 0.7071f;
            for (j = 0; j < ngrown && !(grown[j].shape < PAD && hypotf(grown[j].p.x - px, grown[j].p.z - pz) < 52); j++) {} if (j < ngrown) continue;
            add(brown && rnd() < 0.6f ? CATTAIL + (int)(rnd() * 2) : REED + (int)(rnd() * 3), px, pz, 300 * tall * among(0.78f, 1.08f) * (a2 > -0.1f ? 1 : 0.55f), 0, rnd()); break;
        }
    }
    rt_log("lilies: place %d, %d plants, water at %.0f, from %.0f,%.0f to %.0f,%.0f\n", RD16(AREA_PLACE), ngrown, level_, b[0], b[1], b[2], b[3]);
    if (getenv("HMBTN_LILYLOG")) { for (i = 0; i < nmid; i++) rt_log("lilies: group at %.0f,%.0f wide %.0f\n", mid[i][0], mid[i][1], mid[i][2]); for (i = 0; i < ngrown; i++) rt_log("RR { { %.0f, 0, %.0f, %.0f, %.2ff, %.3ff, 0, %.1ff }, %d, %.3ff },\n", grown[i].p.x, grown[i].p.z, grown[i].p.size, grown[i].p.yaw, grown[i].p.own, grown[i].p.kind, grown[i].shape, grown[i].rank); }
}
#include "lilyplaces.h"
static void plant_all(void) {
    const grown_t *t = of_lake; int n = (int)sizeof of_lake / (int)sizeof *t, i, cold = (RD16(SEASON) & 3) == 3; float s, lo = 1e9f, hi = -1e9f;
    if (getenv("HMBTN_LILYLOG")) { sow(); return; }        /* find the places anew and write them down */
    level_ = -1550;
    for (i = ngrown = 0; i < n; i++) if (cold ? t[i].shape < PAD : still(t[i].p.x, t[i].p.z, &s)) { grown[ngrown] = t[i]; grown[ngrown++].p.y = level_; lo = fminf(lo, level_); hi = fmaxf(hi, level_); }        /* in winter there is only the game's own ice */
    rt_log("lilies: %d plants at place %d, the water from %.0f to %.0f\n", ngrown, RD16(AREA_PLACE), lo, hi);
}
static int today(void) { static int test = -2; if (test == -2) test = getenv("HMBTN_LILYDAY") ? atoi(getenv("HMBTN_LILYDAY")) : -1; return test >= 0 ? test : RD16(SEASON + 2); }      /* 0..29 */
/* what the calendar makes of them */
static void year(void) {
    int s = RD16(SEASON) & 3, d = today();
    autumn = s == 2 ? smooth(4, 27, (float)d) : s == 3 ? 1.0f : 0; winter = s == 3 ? 1.0f : 0;
    reed_high = s == 0 ? 0.42f + 0.50f * smooth(0, 29, (float)d) : s == 3 ? 0.86f - 0.12f * d / 29 : 1; much_reed = s == 3 ? 0.70f : 1;
    pad_size = s == 0 ? 0.45f + 0.50f * smooth(2, 28, (float)d) : s == 1 ? 1 : s == 2 ? 1 - 0.18f * smooth(12, 29, (float)d) : 0;
    much_pad = s == 0 ? smooth(-6, 18, (float)d) : s == 1 ? 1 : s == 2 ? 1 - 0.75f * smooth(14, 30, (float)d) : 0;
}
static float blooming(void) { int s = RD16(SEASON) & 3, d = today(); return s == 1 ? 1 : s == 0 ? 0.55f * smooth(21, 29, (float)d) : s == 2 ? 0.6f * (1 - smooth(2, 11, (float)d)) : 0; }
static float opened(void) { float h = RD16(HOUR) + RD16(HOUR + 2) / 60.0f; int w = RD16(0x8007AD00u); return smooth(6.3f, 8.5f, h) * (1 - smooth(16.8f, 19.0f, h)) * (w == 1 ? 0.45f : w ? 0.12f : 1); }

static int here(void) { return RD16(AREA_PLACE) == 13 && outdoors() && ((RD16(SEASON) & 3) == 3 ? port_water : water_ready()); }
static int init(void);
int lilies_ready(void) { return gpu_gl && port_lilies && port_amount[AM_LILIES] > 0 && here() && init(); }
static int there(const grown_t *g) {        /* does this one stand there today? */
    float m = AMT(LILIES) * 0.5f; if (g->shape < PAD) return g->rank < fminf(much_reed * m * 2, 1); return g->rank < fminf((g->shape == BLOOM ? blooming() : much_pad) * m * 2, 1);
}
int lilies_at(float x, float z, float r) {
    int i; if (!lilies_ready() || seen_map != (int)RD32(AREA_MAP)) return 0;
    for (i = 0; i < ngrown; i++) if (there(&grown[i]) && hypotf(grown[i].p.x - x, grown[i].p.z - z) < r + (grown[i].shape < PAD ? 45 : grown[i].p.size * pad_size)) return 1;
    return 0;
}
int lilies_leaf(int i, float p[3], float *r) {
    int k; if (!lilies_ready() || seen_map != (int)RD32(AREA_MAP) || pad_size < 0.7f) return 0;
    for (k = 0; k < ngrown; k++) if (grown[k].shape >= PAD && grown[k].shape < BLOOM && grown[k].p.size * pad_size > 58 && there(&grown[k]) && i-- == 0) { p[0] = grown[k].p.x; p[1] = grown[k].p.y - 6; p[2] = grown[k].p.z; *r = grown[k].p.size * pad_size; return 1; }
    return 0;
}

static GLuint prog, dprog, vao, vbo, ibo; static u32 last;
int lilies_step(const view_t *v) {
    static plant_t all[MOST]; static u8 which[MOST]; int map = (int)RD32(AREA_MAP), i, n = 0, j; float open;
    nseen = 0; if (!lilies_ready()) return 0;
    if (map != seen_map || seen_much != port_amount[AM_LILIES]) { if ((map & ~31) != (seen_map & ~31) || seen_map < 0 || map != seen_map) plant_all(); seen_map = map; seen_much = port_amount[AM_LILIES]; }
    if (vblank_count != last) { u32 d = vblank_count - last; if (d > 6) d = 1; clock_ += d * DT; if (clock_ > 7200) clock_ -= 7200; last = vblank_count; }
    year(); open = opened(); seen_day = RD16(SEASON + 2);
    for (i = 0; i < ngrown; i++) {
        const grown_t *g = &grown[i]; plant_t *q = &all[n]; float z, x, y; if (!there(g)) continue;
        z = v->m[6] * g->p.x + v->m[7] * g->p.y + v->m[8] * g->p.z + v->t[2]; if (z < v->h * 0.5f) continue;
        x = v->ox + (v->m[0] * g->p.x + v->m[1] * g->p.y + v->m[2] * g->p.z + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * g->p.x + v->m[4] * g->p.y + v->m[5] * g->p.z + v->t[1]) * v->h / z;
        if (x < v->x1 - 60 || x > v->x2 + 60 || y < v->y1 - 40 || y > v->y2 + 60) continue;
        *q = g->p; which[n++] = (u8)g->shape;
        if (g->shape < PAD) { q->size *= reed_high * (0.94f + 0.12f * g->p.own); q->more = clampf(autumn * 1.5f - 0.5f * g->p.own, 0, 1); }
        else if (g->shape < BLOOM) { q->size *= pad_size; q->more = clampf(autumn * 1.7f - 0.7f * g->p.own, 0, 1); }
        else q->more = clampf(open * 1.25f - 0.25f * g->p.own, 0, 1);
    }
    memset(batch, 0, sizeof batch); for (i = 0; i < n; i++) batch[which[i]].n++;
    for (i = j = 0; i < SHAPES; i++) { batch[i].from = j; j += batch[i].n; batch[i].n = 0; }
    for (i = 0; i < n; i++) inst[batch[which[i]].from + batch[which[i]].n++] = all[i];
    nseen = n; if (n) { gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *inst * n, inst, GL_STREAM_DRAW); }
    return n;
}

/* ------------------------------------------------------------ drawing */
#define BODY \
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec4 at; layout(location=3) in vec4 col; layout(location=4) in vec4 root; layout(location=5) in vec4 own; uniform vec4 u_man; uniform float u_time;\n" \
WIND_GLSL \
"vec3 plant(out vec3 n) {\n" \
"  float c = cos(own.x), s = sin(own.x), g = wind_at(root.xz), t = u_time, ph = own.y * 6.283; vec3 p = pos, q; n = nrm;\n" \
"  if (own.w > 1.5 && col.a > 3.5 && col.a < 4.5) {\n"        /* a petal: folded up about its foot, the inner rings steeper */ \
"    float ring = floor(at.w), lie = ring < 0.5 ? 0.16 : ring < 1.5 ? 0.62 : 1.05, e = mix(1.50 - 0.05 * ring, lie, own.z) + (at.w - ring - 0.45) * 0.16, a = at.z, l = pos.z, r = 0.05 * (1.0 - ring * 0.25) + l * cos(e) - pos.y * sin(e), narrow = mix(0.72, 1.0, own.z); vec2 o = vec2(cos(a), sin(a)), w = vec2(-o.y, o.x);\n" \
"    r += (1.0 - own.z) * 0.20 * sin(l * 3.1416) * (1.0 - ring * 0.3); p = vec3(o * r + w * pos.x * narrow, l * sin(e) + pos.y * cos(e)).xzy; float f = nrm.y * -sin(e) + nrm.z * cos(e); n = vec3(o * f + w * nrm.x, nrm.y * cos(e) + nrm.z * sin(e)).xzy;\n" \
"  }\n" \
"  q = vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c) * root.w; n = vec3(n.x * c - n.z * s, n.y, n.x * s + n.z * c);\n" \
"  if (own.w < 0.5) {\n"        /* reeds: the whole stand leans, the tips tremble; whoever stands beside it presses it away */ \
"    float b = clamp(pos.y, 0.0, 1.2); b *= b; float push = 105.0 * tanh(g * (46.0 + 17.0 * sin(t * 1.7 + ph) + 7.0 * sin(t * 3.9 + ph * 1.7 + at.z * 5.0)) / 95.0) * b; q.xz += u_wind.xy * push; q.y -= push * push * 0.0016;\n" \
"    q += vec3(sin(t * 5.1 + at.z * 40.0 + ph), 0.0, cos(t * 4.3 + at.z * 31.0)) * min(g, 1.6) * b * 4.5;\n" \
"    vec2 d = root.xz + q.xz - u_man.xz; float l = length(d) + 1.0, near = 1.0 - smoothstep(50.0, 190.0, l); q.xz += d / l * near * b * 70.0;\n" \
"  } else {\n"          /* on the water: it carries them up and down and a little to and fro, on their long stalks */ \
"    vec2 k = root.xz * 0.011; float up = 2.2 * sin(t * 1.25 + k.x + k.y) + 1.1 * sin(t * 2.1 - k.x * 1.7 + ph); vec2 slope = vec2(cos(t * 1.25 + k.x + k.y), cos(t * 1.7 + k.y * 1.6 + ph)) * 0.022 * (0.6 + g); q.y += dot(q.xz, slope) * (own.w < 1.5 ? 1.0 : 0.4) + up;\n" \
"    q.xz += u_wind.xy * (9.0 * g + 3.5 * sin(t * 0.55 + ph)) + vec2(sin(t * 0.37 + ph), cos(t * 0.31 + ph * 1.3)) * 3.0; q.y = own.w < 1.5 ? max(q.y + 4.5, 1.2) : q.y + 5.0; n = normalize(vec3(n.x - slope.x * 3.0, n.y, n.z - slope.y * 3.0));\n" \
"  }\n" \
"  return root.xyz + vec3(q.x, -q.y, q.z);\n" \
"}\n"
static const char *VS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p;\n"
BODY SUN_GLSL TREE_SHADOW_GLSL
"out vec4 f_at; out vec3 f_col, f_n, f_w; out float f_dark; flat out vec4 f_own; flat out float f_part;\n"
"void main() {\n"
"  vec3 n, p = plant(n), v = u_r * p + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  f_at = at; f_col = col.rgb; f_part = col.a; f_n = vec3(n.x, -n.y, n.z); f_w = p; f_own = own;\n"
"  f_dark = u_sunk.x > 0.5 ? sun_shadow(p + vec3(0.0, -20.0, 0.0), vec3(0.0), own.y * 6.28, 5) : tree_shadow(root.xyz);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
SUN_GLSL
"in vec4 f_at; in vec3 f_col, f_n, f_w; in float f_dark; flat in vec4 f_own; flat in float f_part; out vec4 o; uniform vec3 u_sunny, u_eye; uniform vec4 u_day;\n"        /* u_day: wet, winter, snow lies */
"float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }\n"
"float noise(vec2 p) { vec2 i = floor(p), f = p - i; f *= f * (3.0 - 2.0 * f); return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + 1.0), f.x), f.y); }\n"
"void main() {\n"
"  int part = int(f_part + 0.5); vec3 E = normalize(u_eye - f_w), n = normalize(f_n), L = u_sunny, c = f_col, light; float age = f_own.z, one = f_own.y, through = 0.0, gloss = 0.10, shut = 1.0, hid = 0.0;\n"
"  if (dot(n, E) < 0.0 && part != 3) n = -n;\n"
"  if (part < 2) {\n"         /* blades and stalks */
"    vec3 dry = mix(vec3(0.72, 0.56, 0.25), vec3(0.66, 0.58, 0.42), u_day.y); float h = clamp(f_at.x, 0.0, 1.0), turn = smoothstep(0.0, 0.6, age * 1.6 - 0.6 * (1.0 - h) - 0.25 * fract(f_at.z * 7.0));\n"
"    c = mix(c, dry * (0.82 + 0.30 * fract(f_at.z * 13.0)), turn); c *= 0.88 + 0.24 * fract(f_at.z * 5.0 + one); if (part == 0) { c = mix(c, c * 1.22 + 0.03, (1.0 - smoothstep(0.0, 0.35, abs(f_at.y))) * 0.6); through = 0.35; }\n"
"    shut = mix(0.42, 1.0, smoothstep(-0.02, 0.55, f_at.x)); gloss = part == 0 ? 0.20 * (1.0 - turn) : 0.10;\n"
"    if (u_day.z > 0.5) c = mix(c, vec3(0.93, 0.95, 0.99), 0.75 * smoothstep(0.45, 0.85, h) * smoothstep(0.25, 0.75, noise(vec2(f_at.x * 26.0, f_at.z * 50.0))));\n"
"  } else if (part == 2) {\n"      /* the brown head: velvet, with down coming off it in winter */
"    c *= 0.82 + 0.36 * noise(vec2(f_at.y * 40.0, f_at.z * 30.0 + atan(f_n.z, f_n.x) * 9.0)); c += 0.16 * pow(1.0 - max(dot(n, E), 0.0), 2.0); c = mix(c, vec3(0.70, 0.60, 0.46), 0.75 * u_day.y * smoothstep(0.35, 0.7, noise(vec2(f_at.y * 9.0, f_at.z * 40.0)))); gloss = 0.03;\n"
"    if (u_day.z > 0.5) c = mix(c, vec3(0.93, 0.95, 0.99), 0.8 * smoothstep(0.72, 0.95, f_at.y));\n"
"  } else if (part == 3) {\n"      /* a leaf on the water: veins from the middle out, forked near the rim */
"    float r = f_at.x, a = f_at.y * 6.2832, q = a * 2.864789, w = fwidth(q), clear = 1.0 - smoothstep(0.20, 0.60, w), v = abs(fract(q) - 0.5) * 2.0, v2 = abs(fract(q * 2.0 + 0.25) - 0.5) * 2.0, blot = noise(vec2(cos(a), sin(a)) * r * 3.1 + one * 40.0), fine = noise(vec2(cos(a), sin(a)) * r * 14.0 + one * 90.0);\n"
"    c = mix(c, vec3(0.36, 0.55, 0.20), 0.65 * fract(one * 7.3)); c = mix(c, vec3(0.30, 0.30, 0.13), 0.55 * step(0.80, fract(one * 3.7)));\n"        /* every one a little different; some older and bronze */
"    c *= 0.88 + 0.22 * blot; c = mix(c, c * 1.30 + vec3(0.05, 0.06, 0.02), 0.62 * clear * (1.0 - smoothstep(0.04, 0.30, v)) * (1.0 - smoothstep(0.75, 1.0, r))); c = mix(c, c * 1.18 + 0.02, 0.45 * clear * clear * (1.0 - smoothstep(0.05, 0.35, v2)) * smoothstep(0.55, 0.75, r));\n"
"    c = mix(c, vec3(0.44, 0.27, 0.13), 0.55 * smoothstep(0.90, 1.0, r)); c = mix(c, vec3(0.62, 0.70, 0.36), 0.7 * (1.0 - smoothstep(0.03, 0.12, r)));\n"
"    float sick = smoothstep(0.0, 0.35, age * 1.55 - 0.62 * blot - 0.45 * (1.0 - r)); c = mix(c, mix(vec3(0.60, 0.53, 0.20), vec3(0.37, 0.25, 0.13), smoothstep(0.40, 1.10, age * 0.8 + 0.35 * fine - 0.10)), sick);\n"
"    c = mix(c, vec3(0.28, 0.19, 0.10), 0.55 * smoothstep(0.78, 0.90, fine) * smoothstep(0.15, 0.6, age)); gloss = 0.42 * (1.0 - 0.7 * sick); n = normalize(n + 0.10 * clear * (v - 0.5) * vec3(-sin(a + f_own.x), 0.0, cos(a + f_own.x)));\n"
"  } else if (part == 4) {\n"      /* petals: white, pink or yellow, deeper at the foot or at the tip */
"    float tone = fract(f_own.w) * 10.0, t = f_at.x, x = abs(f_at.y), ring = floor(f_at.w); vec3 tip = tone < 0.5 ? vec3(0.97, 0.97, 0.95) : tone < 1.5 ? vec3(0.98, 0.74, 0.84) : vec3(0.99, 0.93, 0.62), foot = tone < 0.5 ? vec3(0.95, 0.95, 0.80) : tone < 1.5 ? vec3(0.90, 0.42, 0.62) : vec3(0.97, 0.80, 0.30);\n"
"    c = mix(foot, tip, smoothstep(0.02, 0.62, t)); if (tone > 0.5 && tone < 1.5) c = mix(c, vec3(0.93, 0.50, 0.68), 0.45 * smoothstep(0.75, 1.0, t)); float q = f_at.y * 5.0, clear = 1.0 - smoothstep(0.25, 0.6, fwidth(q)); c *= 1.0 - 0.06 * clear * (1.0 - smoothstep(0.0, 0.3, abs(fract(q) - 0.5)));\n"
"    if (ring < 0.5) c = mix(c, vec3(0.50, 0.62, 0.36), 0.75 * (1.0 - age) * smoothstep(0.95, 0.4, t));\n"        /* shut, one sees the green outside */
"    through = 0.45; shut = mix(0.62, 1.0, smoothstep(0.0, 0.40, t)) * mix(1.0, 0.92, x * x); gloss = 0.10;\n"
"  } else { shut = mix(0.65, 1.05, f_at.x); if (age < 0.25) discard; }\n"
"  float d = dot(n, L), form = 0.76 + 0.40 * max(d, 0.0) - 0.10 * max(-d, 0.0) * (1.0 - 2.0 * through) + 0.08 * max(-n.y, 0.0);\n"
"  if (u_sunk.x > 0.5) { float g = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832; hid = max(f_dark, 0.75 * sun_cards(f_w + L * 34.0 + n * 6.0, g, 7)); light = mix(u_lit, u_dark, hid); form = mix(form, 0.86, hid * 0.7); }\n"
"  else light = mix(vec3(1.0), vec3(0.58, 0.61, 0.70), f_dark);\n"
"  float wet = u_day.x, up = max(-n.y, 0.0), shine = pow(max(dot(n, normalize(L + E)), 0.0), part == 3 ? 40.0 : 24.0) * gloss * (1.0 - hid) + (part == 3 ? 0.10 * pow(1.0 - max(dot(n, E), 0.0), 3.0) + 0.05 : 0.0) + wet * 0.12 * pow(up, 8.0);\n"
"  c = c * light * form * shut * 1.04 + shine * shut * light;\n"
"  if (wet > 0.0 && part == 3) { vec2 k = vec2(cos(f_at.y * 6.2832), sin(f_at.y * 6.2832)) * f_at.x * 7.0; float b = hash(floor(k) + floor(one * 90.0)); c += wet * vec3(0.24, 0.27, 0.30) * step(0.62, b) * (1.0 - smoothstep(0.10, 0.30, length(fract(k) - 0.5))) * light; }\n"       /* drops lie on it */
"  o = vec4(clamp(c, 0.0, 1.0), 0.0);\n"
"}\n";
static const char *DVS = "#version 450 core\nuniform vec4 u_sunm[3];\n" BODY "void main() { vec3 n; vec4 p = vec4(plant(n), 1.0); gl_Position = vec4(dot(u_sunm[0], p), dot(u_sunm[1], p), dot(u_sunm[2], p), 1.0); }\n";
static const char *DFS = "#version 450 core\nvoid main() { }\n";

static int init(void) {
    static int done; int i; static const int off[4] = { 0, 12, 24, 40 };
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "water lilies"); dprog = glr_program(DVS, DFS, "water lilies and sun"); if (!prog || !dprog) return 0;
    { u32 was = seed; make(); seed = was; }
    gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *mesh * ncorner, mesh, GL_STATIC_DRAW); free(mesh); mesh = 0;
    for (i = 0; i < 4; i++) gl.VertexAttribPointer(i, i < 2 ? 3 : 4, GL_FLOAT, 0, sizeof(corner_t), (void *)(size_t)off[i]);
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(4 + i, 4, GL_FLOAT, 0, sizeof *inst, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(4 + i, 1); }
    for (i = 0; i < 6; i++) gl.EnableVertexAttribArray(i);
    rt_log("lilies: reeds %d, leaf %d, flower %d triangles\n", shape[0].count / 3, shape[PAD].count / 3, shape[BLOOM].count / 3);
    done = 1; return 1;
}
static void all_of_them(GLuint p) {
    int i; wind_uniforms(p); gl.Uniform4f(gl.GetUniformLocation(p, "u_man"), (float)(s32)RD32(HERO), 0, (float)(s32)RD32(HERO + 8), 0); gl.Uniform1f(gl.GetUniformLocation(p, "u_time"), clock_); gl.BindVertexArray(vao);
    for (i = 0; i < SHAPES; i++) if (batch[i].n) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, shape[i].first, shape[i].count, batch[i].n, (GLuint)batch[i].from);
}
void lilies_sunpass(const float *m) { if (nseen) { gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); all_of_them(dprog); } }
void lilies_draw(const view_t *v, int sunny, int rain) {
    static const float still_[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still_; float eye[3]; int i;
    if (!nseen) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1); gl.Disable(GL_BLEND);
    gl.UseProgram(prog);
#define U(name) gl.GetUniformLocation(prog, name)
    gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform3f(U("u_eye"), eye[0], eye[1], eye[2]);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(U("u_sunk"), 0, 1, 1, 1);
    if (!sunny && port_trees) tree_shadow_uniforms(prog); else gl.Uniform1i(U("u_trees"), 0);
    gl.Uniform3f(U("u_sunny"), s[0], s[1], s[2]); gl.Uniform4f(U("u_day"), rain ? 1.0f : fmaxf(wet_plants(), dew_plants()), winter, winter > 0 && snow_ready() ? 1.0f : 0, 0);
#undef U
    all_of_them(prog);
}
