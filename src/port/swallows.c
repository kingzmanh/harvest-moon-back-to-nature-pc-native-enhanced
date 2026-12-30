/* Swallows. They come back on the first days of spring, mend or build a cup of mud high on
 * a wall under a roof's edge, sit on their eggs, and feed the four that look out of it
 * until these fly themselves early in summer. All day they hunt over grass and water,
 * low and fast, and sip from the water in flight; early in autumn they gather on the
 * edges of the roofs, and one morning they are gone. The nests stay. In rain and storm
 * and at night they keep to their nests or to wherever they sleep. They have their own
 * roads all over the land; the player is only something to fly around. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "swallows.h"
#include "wings.h"
#include "mirror.h"
#include "gulls.h"
#include "critters.h"
#include "water.h"
#include "amount.h"
#include "sun.h"

int port_swallows = 1;
#define WEATHER 0x8007AD00u
#define YEAR    0x80070CF0u
#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define PI 3.14159265f
#define DT (1 / 60.0f)
#define LONG 124.0f                 /* a swallow from beak to the ends of its tail, in the world's units */

static u32 seed = 1;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float apart(float a, float b) { return fmodf(b - a + 9 * PI, 2 * PI) - PI; }     /* the short way from a to b */

/* ------------------------------------------------------------ the models */
typedef struct { float p[3], n[3], q[4]; int group; } rest_t;        /* x forward, y up, z to a side */
typedef struct { float p[3], n[3], q[4], own[4]; } corner_t;
enum { BODY, WING, FOLDED, TAIL, LEG };
enum { P_BODY = 1, P_WING, P_FOLDED, P_TAIL, P_BEAK, P_EYE, P_LEG, P_MUD, P_LINING, P_CHICK, P_GAPE };
enum { BIRD, CUP, CHICK, MODELS };
static rest_t *mesh; static int nmesh, meshcap, nix; static u16 *ix;
static struct { int first, n, ix, nix; } model[MODELS];
static corner_t *out; static int nout, outcap; static struct { int model, at; } shown[96]; static int nshown;
static const int quad[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
static void rest(float x, float y, float z, float nx, float ny, float nz, float a, float b, float c, int paint, int group) {
    rest_t *r; float l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-6f) l = 1;
    if (nmesh == meshcap) { meshcap = meshcap ? meshcap * 2 : 8192; mesh = realloc(mesh, sizeof *mesh * meshcap); }
    r = &mesh[nmesh++]; r->p[0] = x; r->p[1] = y; r->p[2] = z; r->n[0] = nx / l; r->n[1] = ny / l; r->n[2] = nz / l; r->q[0] = a; r->q[1] = b; r->q[2] = c; r->q[3] = (float)paint; r->group = group;
}
/* from the beak to the tail: x, middle, half height, half width */
static const float ring[][4] = {
    { .358f, .030f, .008f, .010f }, { .347f, .031f, .032f, .033f }, { .322f, .034f, .053f, .051f }, { .288f, .036f, .066f, .063f }, { .248f, .031f, .071f, .070f }, { .202f, .020f, .076f, .079f },
    { .142f, .006f, .090f, .094f }, { .070f, -.002f, .097f, .102f }, { -.010f, -.002f, .093f, .097f }, { -.090f, .004f, .077f, .083f }, { -.170f, .012f, .055f, .063f }, { -.240f, .019f, .035f, .046f }, { -.300f, .022f, .012f, .024f } };
#define RINGS (int)(sizeof ring / sizeof ring[0])
static void on_body(float x, float a, float more, float p[3], float n[3]) {
    int i = 0, k; float t, r[4], g; while (i < RINGS - 2 && x < ring[i + 1][0]) i++;
    t = clampf((x - ring[i][0]) / (ring[i + 1][0] - ring[i][0]), 0, 1); for (k = 1; k < 4; k++) r[k] = ring[i][k] + (ring[i + 1][k] - ring[i][k]) * t;
    { int b = i > 0 ? i - 1 : 0, e = i < RINGS - 2 ? i + 2 : RINGS - 1; g = (ring[b][2] + ring[b][3] - ring[e][2] - ring[e][3]) / 2 / (ring[b][0] - ring[e][0]); }
    p[0] = x; p[1] = r[1] + (r[2] + more) * cosf(a); p[2] = (r[3] + more) * sinf(a); n[0] = -g; n[1] = cosf(a) * r[3] / fmaxf(r[2], .01f); n[2] = sinf(a);
}
/* a wing spread out: how far out, front edge, back edge. Narrow, bent back from the wrist on, pointed */
static const float span[][3] = { { 0, .120f, -.100f }, { .09f, .145f, -.108f }, { .18f, .172f, -.104f }, { .27f, .188f, -.090f }, { .36f, .172f, -.086f }, { .46f, .122f, -.102f }, { .56f, .055f, -.134f }, { .66f, -.028f, -.176f }, { .76f, -.120f, -.226f }, { .85f, -.212f, -.280f }, { .92f, -.292f, -.326f } };
#define SPANS (int)(sizeof span / sizeof span[0])
#define FAR_ .92f
static void begin(int k) { model[k].first = nmesh; }
static void end(int k) { model[k].n = nmesh - model[k].first; }
static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x51ED270Bu) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
/* the cup: x away from the wall, y 0 its rim, pellets of mud in rows */
static void cup(float a, float v, float p[3]) {
    float d = sinf(v * PI / 2), r = powf(cosf(v * PI / 2), .55f), s = sinf(a), c = cosf(a), low = .05f * s * s; int i = (int)floorf(a * 5.1f + 40 + (int)(v * 7) * .5f), j = (int)(v * 7); float lump = .016f * ((dice((u32)i, (u32)j) & 255) / 255.0f - .3f) * (v < .98f ? 1 : 0);
    p[0] = (.36f + lump) * r * c + .004f; p[2] = (.46f + lump) * r * s; p[1] = -.56f * d * (1 - .12f * s * s) + (v < .01f ? .012f * sinf(a * 7) - low * .3f : 0);
}
static void make(void) {
    int i, j, k, s, n, m;
    begin(BIRD);
    for (i = 0; i < RINGS - 1; i++) for (j = 0; j < 14; j++) for (k = 0; k < 6; k++) { float p[3], m_[3], a = 2 * PI * (j + quad[k][1]) / 14; on_body(ring[i + quad[k][0]][0], a, 0, p, m_); rest(p[0], p[1], p[2], m_[0], m_[1], m_[2], p[0], cosf(a), sinf(a), P_BODY, BODY); }
    for (i = 0; i < 3; i++) for (j = 0; j < 6; j++) for (k = 0; k < 6; k++) {      /* the beak: short, flat and wide */
        float t = (i + quad[k][0]) / 3.0f, a = 2 * PI * (j + quad[k][1]) / 6, h = .013f * (1 - t) + .001f; rest(.345f + .056f * t, .026f - .006f * t * t + h * cosf(a), h * 1.5f * sinf(a), .1f, cosf(a), sinf(a), t, cosf(a), sinf(a), P_BEAK, BODY); }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 2; i++) for (j = 0; j < 8; j++) for (k = 0; k < 6; k++) {
        float e = (i + quad[k][0]) / 2.0f, a = 2 * PI * (j + quad[k][1]) / 8, r = .0135f * e, p[3], m_[3]; on_body(.312f, s * 1.20f, .001f + .003f * (1 - e * e), p, m_);
        rest(p[0] + r * cosf(a), p[1] + r * sinf(a), p[2] + s * .001f, .15f * cosf(a), .3f + .2f * sinf(a), (float)s, e, cosf(a), sinf(a), P_EYE, BODY); }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < SPANS - 1; i++) for (j = 0; j < 4; j++) for (k = 0; k < 6; k++) {
        const float *w = span[i + quad[k][0]]; float v = (j + quad[k][1]) / 4.0f; rest(w[1] + (w[2] - w[1]) * v, .016f * sinf(PI * powf(v, .7f)) * (1 - .6f * w[0]), s * w[0], .30f * (.4f - v), 1, 0, w[0] / FAR_, v, 0, P_WING, WING); }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 12; i++) for (j = 0; j < 5; j++) for (k = 0; k < 6; k++) {        /* folded along its sides, longer than the body */
        float t = (i + quad[k][0]) / 12.0f, v = (j + quad[k][1]) / 5.0f, x = .165f - .625f * t, wide = powf(sinf(PI * powf(clampf(t * .95f + .04f, 0, 1), .60f)), .8f), a = 1.00f - .50f * t + (v - .5f) * 1.40f * wide, p[3], m_[3], bx = fmaxf(x, -.24f);
        on_body(bx, a, .009f + .014f * sinf(PI * v) * wide, p, m_); if (x < bx) { float g = (bx - x) / .22f; p[0] = x; p[1] += .012f * g * (1 - g) + .004f * g; p[2] *= 1 - .55f * g; }
        rest(p[0], p[1], s * p[2], m_[0], m_[1] + .2f, s * m_[2], t, v, 0, P_FOLDED, FOLDED); }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 10; i++) for (j = 0; j < 2; j++) for (k = 0; k < 6; k++) {      /* each half ends in a long thin feather */
        float t = (i + quad[k][0]) / 10.0f, v = (j + quad[k][1]) / 2.0f, g = smooth(.12f, .52f, t), wide = (.034f + .030f * t) * (1 - g) + .0085f * g * (1 - .7f * t), z = .030f + .092f * t;
        rest(-.265f - .365f * t, .021f - .012f * v * (1 - t) - .010f * t, s * (z - wide * (1 - v)), -.05f, 1, s * .2f * v, t, v, 0, P_TAIL, TAIL); }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 2; i++) { static const float f[3][2] = { { .034f, -.012f }, { .038f, .004f }, { .026f, .018f } };
        rest(.0f, 1, s * .034f, 0, .3f, (float)s, 0, 0, (float)s, P_LEG, LEG); rest(.010f, .004f, s * .040f, 0, .3f, (float)s, 1, 0, (float)s, P_LEG, LEG); rest(.012f, 1, s * .030f, 1, .3f, 0, 0, 0, (float)s, P_LEG, LEG);
        rest(.002f, .006f, s * .040f, 0, 1, 0, 1, 0, (float)s, P_LEG, LEG); rest(f[i][0], .003f, s * .040f + f[i][1], 0, 1, 0, 1, 0, (float)s, P_LEG, LEG); rest(f[i + 1][0], .003f, s * .040f + f[i + 1][1], 0, 1, 0, 1, 0, (float)s, P_LEG, LEG); }
    end(BIRD);
    begin(CUP);
    for (i = 0; i < 22; i++) for (j = 0; j < 9; j++) for (k = 0; k < 6; k++) {
        float a = -PI / 2 + PI * (i + quad[k][0]) / 22, v = (j + quad[k][1]) / 9.0f, p[3], q[3], r[3], u[3], w[3]; int e; cup(a, v, p); cup(a + .02f, v, q); cup(a, v < .5f ? v + .02f : v - .02f, r);
        for (e = 0; e < 3; e++) { u[e] = q[e] - p[e]; w[e] = (r[e] - p[e]) * (v < .5f ? 1 : -1); }
        { float nx = u[1] * w[2] - u[2] * w[1], ny = u[2] * w[0] - u[0] * w[2], nz = u[0] * w[1] - u[1] * w[0]; if (nx * cosf(a) + nz * sinf(a) - ny * .2f < 0) nx = -nx, ny = -ny, nz = -nz; if (nx * nx + ny * ny + nz * nz < 1e-12f) nx = .3f, ny = -1; rest(p[0], p[1], p[2], nx, ny, nz, a, v, 0, P_MUD, 0); } }
    for (i = 0; i < 22; i++) for (j = 0; j < 3; j++) for (k = 0; k < 6; k++) {     /* the rim, and what lies in it */
        float a = -PI / 2 + PI * (i + quad[k][0]) / 22, t = (j + quad[k][1]) / 3.0f, p[3]; cup(a, 0, p); { float f = t < .4f ? 1 - .28f * t / .4f : .72f * (1 - (t - .4f) / .6f), y = p[1] - (t < .4f ? .02f * t / .4f : .10f); rest(p[0] * f, y, p[2] * f, 0, 1, 0, a, t, 0, t < .2f ? P_MUD : P_LINING, 0); } }
    end(CUP);
    begin(CHICK);       /* a head with next to no feathers, and a mouth that is wider than it */
    for (i = 0; i < 6; i++) for (j = 0; j < 10; j++) for (k = 0; k < 6; k++) { float a = PI * (i + quad[k][0]) / 6, b = 2 * PI * (j + quad[k][1]) / 10, x = sinf(a) * cosf(b), y = cosf(a), z = sinf(a) * sinf(b); rest(x * .095f, y * .098f, z * .090f, x, y, z, x, y, z, P_CHICK, 0); }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 2; i++) for (j = 0; j < 8; j++) for (k = 0; k < 6; k++) {      /* q.x: 0 the throat .. 1 the edge; group 1 upper, 2 lower half */
        float t = (i + quad[k][0]) / 2.0f, b = -PI / 2 + PI * (j + quad[k][1]) / 8, x = .030f + .145f * t * cosf(b), z = .106f * t * sinf(b); rest(x, .004f * s, z, .3f, (float)-s, 0, t, fabsf(sinf(b)), (float)s, P_GAPE, s > 0 ? 1 : 2); }
    end(CHICK);
    ix = malloc(sizeof *ix * nmesh);        /* corners that several triangles share are worked out once */
    for (n = nix = m = 0; m < MODELS; m++) {
        int from = n; model[m].ix = nix;
        for (i = model[m].first; i < model[m].first + model[m].n; i++) { rest_t t = mesh[i]; for (j = n - 1; j >= from; j--) if (!memcmp(&mesh[j], &t, sizeof t)) break; if (j < 0 || j < from) { j = n++; mesh[j] = t; } ix[nix++] = (u16)(j - from); }
        model[m].nix = nix - model[m].ix; model[m].first = from; model[m].n = n - from;
    }
    nmesh = n;
}

/* ------------------------------------------------------------ where they nest: on a wall under a roof's edge, where one can see it */
typedef struct { float c[3], n[2]; int seen; float order; } site_t;         /* c: the middle of the rim, on the wall */
typedef struct { float p[3], n[2]; } perch_t;
static site_t site[64]; static int nsite; static perch_t perch[256]; static int nperch; static u32 seen_tmd, seen_sum; static int fresh;
static int hit(const wall_t *w, int n, const float *o, const float *d, float most, float *t, float *nn) {
    int i, any = 0; *t = most;
    for (i = 0; i + 2 < n; i += 3) {
        const wall_t *a = &w[i]; float e[3] = { a[1].x - a->x, a[1].y - a->y, a[1].z - a->z }, f[3] = { a[2].x - a->x, a[2].y - a->y, a[2].z - a->z }, h[3] = { d[1] * f[2] - d[2] * f[1], d[2] * f[0] - d[0] * f[2], d[0] * f[1] - d[1] * f[0] }, det = e[0] * h[0] + e[1] * h[1] + e[2] * h[2], s[3], q[3], u, v, g;
        if (fabsf(det) < 1e-3f) continue; s[0] = o[0] - a->x; s[1] = o[1] - a->y; s[2] = o[2] - a->z; u = (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]) / det; if (u < 0 || u > 1) continue;
        q[0] = s[1] * e[2] - s[2] * e[1]; q[1] = s[2] * e[0] - s[0] * e[2]; q[2] = s[0] * e[1] - s[1] * e[0]; v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det; if (v < 0 || u + v > 1) continue;
        g = (f[0] * q[0] + f[1] * q[1] + f[2] * q[2]) / det; if (g < 1 || g >= *t) continue; *t = g; any = 1;
        if (nn) { nn[0] = e[1] * f[2] - e[2] * f[1]; nn[1] = e[2] * f[0] - e[0] * f[2]; nn[2] = e[0] * f[1] - e[1] * f[0]; }
    }
    return any;
}
/* the wall's picture there: 0..31 each; 0 it is not to be had */
static int paint(const wall_t *w, int n, const float *o, const float *d, float c[3]) {
    float best = 430; int i, got = 0;
    for (i = 0; i + 2 < n; i += 3) {
        const wall_t *a = &w[i]; float e[3] = { a[1].x - a->x, a[1].y - a->y, a[1].z - a->z }, f[3] = { a[2].x - a->x, a[2].y - a->y, a[2].z - a->z }, h[3] = { d[1] * f[2] - d[2] * f[1], d[2] * f[0] - d[0] * f[2], d[0] * f[1] - d[1] * f[0] }, det = e[0] * h[0] + e[1] * h[1] + e[2] * h[2], s[3], q[3], u, v, g;
        if (fabsf(det) < 1e-3f) continue; s[0] = o[0] - a->x; s[1] = o[1] - a->y; s[2] = o[2] - a->z; u = (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]) / det; if (u < 0 || u > 1) continue;
        q[0] = s[1] * e[2] - s[2] * e[1]; q[1] = s[2] * e[0] - s[0] * e[2]; q[2] = s[0] * e[1] - s[1] * e[0]; v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det; if (v < 0 || u + v > 1) continue;
        g = (f[0] * q[0] + f[1] * q[1] + f[2] * q[2]) / det; if (g < 1 || g >= best) continue; best = g; got = 0; if (a->page == 0xFFFFFFFFu) continue;
        { int tu = (int)(a->u + (a[1].u - a->u) * u + (a[2].u - a->u) * v) & 255, tv = (int)(a->v + (a[1].v - a->v) * u + (a[2].v - a->v) * v) & 255, page = a->page & 0xFFFF, clut = a->page >> 16, x0 = (page & 15) * 64, y0 = (page >> 4 & 1) * 256 + tv, mode = page >> 7 & 3, cx = (clut & 63) * 16, cy = clut >> 6 & 511, t;
          if (mode == 0) t = vram[((cy * 1024) + cx + (vram[(y0 & 511) * 1024 + ((x0 + tu / 4) & 1023)] >> (tu & 3) * 4 & 15)) & 0x7FFFF]; else if (mode == 1) t = vram[(cy * 1024 + cx + (vram[(y0 & 511) * 1024 + ((x0 + tu / 2) & 1023)] >> (tu & 1) * 8 & 255)) & 0x7FFFF]; else t = vram[(y0 & 511) * 1024 + ((x0 + tu) & 1023)];
          c[0] = (float)(t & 31); c[1] = (float)(t >> 5 & 31); c[2] = (float)(t >> 10 & 31); got = t != 0; }
    }
    return got;
}
/* plain wall, no window, door or sign: how uneven the picture is there, 0 even */
static float uneven(const wall_t *w, int n, const float *c, float ox, float oz) {
    float in[3] = { -ox, 0, -oz }, lum[54], mean = 0, q[3], off = 0; int i, j, k = 0, odd = 0;
    for (j = 0; j < 6; j++) for (i = 0; i < 9; i++) { float s = (i - 4) * 19.0f, o[3] = { c[0] + ox * 24 + s * -oz, c[1] - 18 + j * 23.0f, c[2] + oz * 24 + s * ox }; if (!paint(w, n, o, in, q)) return 9; if (q[2] > q[0] * 1.02f) odd++; lum[k] = .3f * q[0] + .6f * q[1] + .1f * q[2]; mean += lum[k++]; }
    mean /= k; if (mean < 5) return 9; for (i = 0; i < k; i++) { off += fabsf(lum[i] - mean); if (lum[i] < mean * .45f || lum[i] > mean * 1.8f) odd++; } return off / k / mean + odd * .02f;
}
/* a house stands behind that edge, not a sign, a box or a fence */
static int a_house(float x, float y, float z, float ox, float oz) {
    static const float at[8][2] = { { 60, 0 }, { 130, 0 }, { 330, 0 }, { 560, 0 }, { 300, 250 }, { 300, -250 }, { 520, 180 }, { 520, -180 } }; int i, ok = 0;
    float box[4]; wings_box(box);
    for (i = 0; i < 8; i++) { float px = x - ox * at[i][0] - oz * at[i][1], pz = z - oz * at[i][0] + ox * at[i][1]; int is = px < box[0] || pz < box[1] || px > box[2] || pz > box[3] || wings_top(px, pz) < y + 60; if (i < 2 && !is) return 0; ok += is; }
    return ok >= 6;
}
static int by_order(const void *a, const void *b) { float x = ((const site_t *)a)->order, y = ((const site_t *)b)->order; return x < y ? -1 : x > y; }
static u32 want_tmd, want_sum;
void swallows_area(u32 tmd, u32 sum) { want_tmd = tmd; want_sum = sum; }
static void look(const view_t *v) {
    wall_t *w = 0; const wall_t **up; int n, m = 0, i, j, q, k; float eye[3] = { -v->m[6], -v->m[7], -v->m[8] }, t, l = sqrtf(eye[0] * eye[0] + eye[1] * eye[1] + eye[2] * eye[2]); static site_t all[1024]; int nall = 0; Uint64 t0 = SDL_GetPerformanceCounter();
    if (!want_tmd || (want_tmd == seen_tmd && want_sum == seen_sum)) return;
    seen_tmd = want_tmd; seen_sum = want_sum; nsite = nperch = 0; fresh = 1; if (RD32(0x800A046Cu) >= 56 && RD32(0x800A046Cu) < 80) return;      /* out there are only rocks */
    for (k = 0; k < 3; k++) eye[k] /= l;
    n = sun_faces(want_tmd, &w); up = malloc(sizeof *up * (n / 3 + 1)); if (!up) { free(w); return; }
    for (i = 0; i + 2 < n; i += 3) { const wall_t *a = &w[i]; float ux = a[1].x - a[0].x, uy = a[1].y - a[0].y, uz = a[1].z - a[0].z, vx = a[2].x - a[0].x, vy = a[2].y - a[0].y, vz = a[2].z - a[0].z, nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx; if (fabsf(ny) < .30f * sqrtf(nx * nx + ny * ny + nz * nz) || fabsf(ny) < 200) continue; up[m++] = a; }
#define SAME(p, r) (fabsf((p).x - (r).x) + fabsf((p).y - (r).y) + fabsf((p).z - (r).z) < 4)
    for (i = 0; i < m; i++) for (j = 0; j < 3; j++) {
        const wall_t *a = &up[i][j], *b = &up[i][(j + 1) % 3], *c = &up[i][(j + 2) % 3]; float ex = b->x - a->x, ez = b->z - a->z, el = hypotf(ex, ez), ox, oz, at; int shared = 0;
        if (el < 150 || fabsf(b->y - a->y) > .06f * el || c->y > fmaxf(a->y, b->y) + 5) continue;
        ox = -ez / el; oz = ex / el; if ((c->x - a->x) * ox + (c->z - a->z) * oz > 0) ox = -ox, oz = -oz;
        if (ox * eye[0] + oz * eye[2] < .12f) continue;         /* that side cannot be seen */
        for (q = 0; q < m && !shared; q++) if (q != i) for (k = 0; k < 3; k++) { const wall_t *r = &up[q][k], *s = &up[q][(k + 1) % 3]; if ((SAME(*a, *r) && SAME(*b, *s)) || (SAME(*a, *s) && SAME(*b, *r))) { shared = 1; break; } }
        if (shared) continue;
        for (at = 40; at < el - 30; at += 74) {
            float g = at / el, x = a->x + ex * g, y = a->y + (b->y - a->y) * g, z = a->z + ez * g, low = fmaxf(wings_top(x + ox * 30, z + oz * 30), wings_top(x + ox * 70, z + oz * 70)), in[3] = { -ox, 0, -oz }, nn[3]; int h, over = 0;
            if (low < y + 430 || !a_house(x, y, z, ox, oz)) continue;
            { float o[3] = { x - ox * 4, y - 30, z - oz * 4 }; if (nperch < 256 && !hit(w, n, o, eye, 4000, &t, 0)) { for (q = 0; q < nperch && !over; q++) over = hypotf(perch[q].p[0] - x, perch[q].p[2] - z) < 60; if (!over) perch[nperch++] = (perch_t){ { x + ox * 8, y, z + oz * 8 }, { ox, oz } }; } }
            if (nall >= 1024 || at < 70 || at > el - 70) continue;
            for (h = 0; h < 4; h++) {
                float drop = 22 + 34 * h, o[3] = { x + ox * 20, y + drop, z + oz * 20 }, wall, side, c_[3], nl; int bad_ = 0, s; if (!hit(w, n, o, in, 420, &wall, nn)) continue;
                nl = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]); if (fabsf(nn[1]) > .15f * nl || fabsf(nn[0] * ox + nn[2] * oz) < .96f * nl) continue;
                for (s = -1; s <= 1 && !bad_; s += 2) { float q_[3] = { o[0] + s * 80 * -oz, o[1], o[2] + s * 80 * ox }; bad_ |= !hit(w, n, q_, in, 420, &side, 0) || fabsf(side - wall) > 5; q_[1] += 90; bad_ |= !hit(w, n, q_, in, 420, &side, 0) || fabsf(side - wall) > 5; }
                if (bad_) continue;
                c_[0] = o[0] - ox * wall; c_[1] = y + drop; c_[2] = o[2] - oz * wall;
                for (s = -1; s <= 1 && !bad_; s++) { float q_[3] = { c_[0] + ox * 34 + s * 44 * -oz, c_[1] + 4, c_[2] + oz * 34 + s * 44 * ox }; bad_ = hit(w, n, q_, eye, 4000, &t, 0); }
                if (bad_) continue;
                { float rough = uneven(w, n, c_, ox, oz); if (rough > .34f || (RD32(0x800A046Cu) < 24 && c_[0] < -6600 && c_[0] > -9000 && c_[2] > 200 && c_[2] < 2800)) continue;      /* the greenhouse on the farm: glass and metal hold no mud */
                  all[nall++] = (site_t){ { c_[0], c_[1], c_[2] }, { ox, oz }, 1, .45f * (dice((u32)(int)floorf(c_[0] / 40), (u32)(int)floorf(c_[2] / 40)) & 1023) / 1024.0f + h * .30f + 4 * rough + (c_[1] < -1150 ? .5f : 0) }; break; }
            }
        }
    }
    qsort(all, nall, sizeof *all, by_order);
    for (i = 0; i < nall && nsite < 64; i++) { for (j = 0; j < nsite; j++) if (hypotf(site[j].c[0] - all[i].c[0], site[j].c[2] - all[i].c[2]) < 420) break; if (j == nsite) site[nsite++] = all[i]; }
    /* first one at every house, then the second ones */
    { int left = nsite, put = 0; for (i = 0; i < nsite; i++) site[i].seen = 0; while (put < nsite && left) { left = 0; for (i = put; i < nsite; i++) { int near_ = 0; for (j = 0; j < put; j++) near_ |= hypotf(site[j].c[0] - site[i].c[0], site[j].c[2] - site[i].c[2]) < 1500; if (!near_) { site_t s = site[i]; memmove(&site[put + 1], &site[put], sizeof s * (i - put)); site[put++] = s; left = 1; } } } }
    free(up); free(w); rt_log("swallows: %d places for a nest, %d to sit on, %.1f ms\n", nsite, nperch, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
    if (getenv("HMBTN_SWALLOG")) for (i = 0; i < nsite; i++) rt_log("  nest %d at %.0f %.0f %.0f looks %.1f %.1f, %.2f\n", i, site[i].c[0], site[i].c[1], site[i].c[2], site[i].n[0], site[i].n[1], site[i].order);
}

/* ------------------------------------------------------------ what they do */
enum { AWAY, HUNTS, COMES, PATH, CLINGS, SITS_IN, ON_ROOF };
enum { NONE, BUILDS, EGGS, CHICKS, FLOWN };
#define NESTS 9
#define BIRDS 48
typedef struct { site_t s; int stage, sitter; float built, grown, gape, near_, wake[4], up[4]; } nest_t;
typedef struct {
    int state, to, nest, young, leaves, first; float p[3], tgt[3], n[2], size, own, face, want, pitch, roll, open, flap, beat, look, look_to, nod, nod_to, legs, fan, wait, act, burst, speed, vy, rate, h, high, sip, fail, goal[2], path[4][3], t, T;
} bird_t;
static nest_t nest[NESTS]; static int nnest; static bird_t bird[BIRDS]; static int nbird, minutes, season, bad, day, wants; static float hero[3], date; static u32 since; static int tick, sips, feeds; static float hero_speed; MIRROR_MEN
static struct { float x, z; u32 at; } ring_[4]; static int nring;
static int test_all(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_SWALLOG") != 0; return on; }

static void bez(const bird_t *b, float s, float *p, float *d) {
    float r = 1 - s; int k;
    for (k = 0; k < 3; k++) { float a = b->path[0][k], q = b->path[1][k], c = b->path[2][k], e = b->path[3][k]; if (p) p[k] = r * r * r * a + 3 * r * r * s * q + 3 * r * s * s * c + s * s * s * e; if (d) d[k] = 3 * r * r * (q - a) + 6 * r * s * (c - q) + 3 * s * s * (e - c); }
}
/* the highest thing there; of water its surface */
static float top(float x, float z) { float y = wings_top(x, z), l; if (y > 0 && water_covers(x, z) && water_mirror(x, z, &l) && l < y) y = l; return y; }
static int over_water(float x, float z, float *l) { return water_mirror(x, z, l) && (RD16(AREA_PLACE) == 1 ? wings_top(x, z) > *l + 12 : water_covers(x, z)); }
static int in_crown(float x, float y, float z) { int i; float q[5]; for (i = 0; tree_info(i, q) >= 0; i++) if (y > q[1] - q[3] * 1.04f && y < q[1] - q[3] * .16f && hypotf(x - q[0], z - q[2]) < q[4] * .46f + 40) return 1; return 0; }

/* the nest's year: when they come, what is in it */
static float came(int k) { return 2.2f + 1.3f * (k % 3) + .4f * (k / 3); }        /* days of spring */
static float left(void) { return 102.3f; }                                 /* the 13th of autumn: days since the first of spring + 30 a season */
static void ages(void) {
    int k, here = season * 30 + day, first = RD16(YEAR) == 0; date = here + minutes / 1440.0f;
    for (k = 0; k < nnest; k++) {
        nest_t *q = &nest[k]; float d = date - came(k), lay = first ? 9 : 5;
        q->built = !first ? 1 : clampf(d / 7, 0, 1); q->stage = d < 0 || date > left() - 30 ? NONE : d < lay ? BUILDS : d < 19 ? EGGS : d < 36 ? CHICKS : FLOWN; q->grown = clampf((d - 19) / 14, 0, 1);
    }
}
static void hunt(bird_t *b) {       /* somewhere else over the land: grass and water have the most flies */
    float box[4], best = -9; int i; wings_box(box); b->state = HUNTS; b->fail = 0;
    for (i = 0; i < 14; i++) {
        float x = among(box[0] + 500, box[2] - 500), z = among(box[1] + 500, box[3] - 500), l, much = rnd() * .8f, far_ = hypotf(x - b->p[0], z - b->p[2]);
        if (wings_grass(x, z)) much += .7f; if (over_water(x, z, &l)) much += 1.1f; if (wings_top(x, z) == 0 && !wings_grass(x, z)) much -= .2f; if (wings_top(x, z) < -500) much -= 1;
        if (far_ < 700) much -= .6f; if (b->nest >= 0) much -= hypotf(x - nest[b->nest].s.c[0], z - nest[b->nest].s.c[2]) / 5200;       /* not too far from the nest */
        if (much > best) { best = much; b->goal[0] = x; b->goal[1] = z; }
    }
}
static int taken(const bird_t *me, const float *p) { int i; for (i = 0; i < nbird; i++) if (&bird[i] != me && (bird[i].state == ON_ROOF || ((bird[i].state == PATH || bird[i].state == COMES) && bird[i].to == ON_ROOF)) && hypotf(bird[i].tgt[0] - p[0], bird[i].tgt[2] - p[2]) < 62) return 1; return 0; }
static int find_roof(bird_t *b) {       /* beside the others, when some sit there already */
    int i, j, best = -1; float much = -1e9f; for (i = 0; i < nperch; i++) {
        float m = rnd() * 900 - .9f * fmaxf(-perch[i].p[1] - 900, 0), d = 0; if (taken(b, perch[i].p)) continue; for (j = 0; j < nbird; j++) if (&bird[j] != b && bird[j].state == ON_ROOF) { d = hypotf(bird[j].tgt[0] - perch[i].p[0], bird[j].tgt[2] - perch[i].p[2]); if (d < 400) m += 500; }
        if (b->nest >= 0) m -= .35f * hypotf(perch[i].p[0] - nest[b->nest].s.c[0], perch[i].p[2] - nest[b->nest].s.c[2]); if (m > much) much = m, best = i; }
    if (best < 0) return 0; memcpy(b->tgt, perch[best].p, 12); memcpy(b->n, perch[best].n, 8); return 1;
}
static void come(bird_t *b, int to) {
    if (to != ON_ROOF) { const nest_t *q = &nest[b->nest]; float side = b->first ? .20f : -.20f, s = LONG, wide = .55f + .45f * smooth(0, .6f, q->built), low = .39f * (1 - q->built); side *= wide; if (to == SITS_IN) side = 0; b->n[0] = q->s.n[0]; b->n[1] = q->s.n[1];
        b->tgt[0] = q->s.c[0] + b->n[0] * s * (to == CLINGS ? .43f * wide : .19f) - b->n[1] * side * s; b->tgt[2] = q->s.c[2] + b->n[1] * s * (to == CLINGS ? .43f * wide : .19f) + b->n[0] * side * s; b->tgt[1] = q->s.c[1] + s * (.07f + low); }
    b->to = to; b->state = COMES; b->fail = 0;
}
static void path_length(bird_t *b, float speed) { float a[3], c[3], len = 0; int i; memcpy(a, b->path[0], 12); for (i = 1; i <= 12; i++) { bez(b, i / 12.0f, c, 0); len += sqrtf((c[0] - a[0]) * (c[0] - a[0]) + (c[1] - a[1]) * (c[1] - a[1]) + (c[2] - a[2]) * (c[2] - a[2])); memcpy(a, c, 12); } b->T = len / speed; b->t = 0; b->state = PATH; }
static void go_in(bird_t *b) {
    float l = sqrtf((b->tgt[0] - b->p[0]) * (b->tgt[0] - b->p[0]) + (b->tgt[2] - b->p[2]) * (b->tgt[2] - b->p[2])), m = l * .36f, low = b->to == ON_ROOF ? 60 : 110; memcpy(b->path[0], b->p, 12); memcpy(b->path[3], b->tgt, 12);
    b->path[1][0] = b->p[0] + cosf(b->face) * m; b->path[1][1] = b->p[1] + b->vy * .2f; b->path[1][2] = b->p[2] + sinf(b->face) * m;
    b->path[2][0] = b->tgt[0] + b->n[0] * m; b->path[2][1] = b->tgt[1] + low; b->path[2][2] = b->tgt[2] + b->n[1] * m; path_length(b, 850); b->T += .25f;
}
static void drop_off(bird_t *b) {       /* it lets go, falls a little and is off */
    float side = among(-300, 300), y; memcpy(b->path[0], b->p, 12); if (b->state == ON_ROOF && rnd() < .5f) side *= 2;
    b->path[1][0] = b->p[0] + b->n[0] * 150; b->path[1][1] = b->p[1] + 40; b->path[1][2] = b->p[2] + b->n[1] * 150;
    b->path[2][0] = b->p[0] + b->n[0] * 420 - b->n[1] * side * .3f; b->path[2][2] = b->p[2] + b->n[1] * 420 + b->n[0] * side * .3f; b->path[3][0] = b->p[0] + b->n[0] * 780 - b->n[1] * side; b->path[3][2] = b->p[2] + b->n[1] * 780 + b->n[0] * side;
    y = fminf(top(b->path[3][0], b->path[3][2]) - 130, b->p[1] + 260); b->path[3][1] = y; b->path[2][1] = fminf(b->p[1] + 170, top(b->path[2][0], b->path[2][2]) - 90); b->to = HUNTS; path_length(b, 900); b->flap = 1;
}
/* along the edge, its breast a little outwards: behind it there may be a wall */
static float roof_face(const bird_t *b) { float k = b->own * 7.3f - floorf(b->own * 7.3f); return atan2f(b->n[1], b->n[0]) + (b->own < .5f ? 1 : -1) * (.95f + .45f * k); }
static void sits(bird_t *b, int state) {
    b->state = state; b->act = among(.5f, 2); b->look_to = b->nod_to = 0; b->vy = b->rate = 0; memcpy(b->p, b->tgt, 12);
    if (state == CLINGS) { nest_t *q = &nest[b->nest]; b->wait = q->stage == CHICKS ? among(1.3f, 3) : q->stage == BUILDS ? among(3, 8) : among(1, 2); feeds++; if (test_all()) rt_log("swallows: at nest %d, day %.2f, blank %u for %.1f\n", b->nest, date, vblank_count, b->wait); }
    else if (state == SITS_IN) { b->wait = among(25, 70); if (b->nest >= 0) nest[b->nest].sitter = (int)(b - bird) + 1; }
    else b->wait = season == 2 ? among(15, 60) : among(6, 25);
}
/* one step through the air towards x, z: over what is low, around what is high */
static void fly(bird_t *b, float gx, float gz, float h, int out_) {
    static const float ways[13] = { 0, .25f, -.25f, .5f, -.5f, .85f, -.85f, 1.3f, -1.3f, 1.8f, -1.8f, 2.5f, -2.5f }, far_[5] = { 0, 110, 230, 400, 620 }; float box[4], aim, turn, up = 0, down = 1e9f, v, c, s, y; int i, j;
    wings_box(box);
    if (((tick + (int)(b - bird)) & 3) == 0) {
        float best = 1e9f; aim = atan2f(gz - b->p[2], gx - b->p[0]); aim = b->face + clampf(apart(b->face, aim), -2.2f, 2.2f);
        for (i = 0; i < 13; i++) {
            float a = aim + ways[i], cost = fabsf(ways[i]) * .55f + .12f * fabsf(apart(b->want, a)); if (fabsf(apart(b->face, a)) > 2.6f) continue;
            for (j = 1; j < 5; j++) {
                float x = b->p[0] + cosf(a) * far_[j], z = b->p[2] + sinf(a) * far_[j], rise = b->p[1] - (top(x, z) - 60);
                if (rise > 0) cost += fmaxf(rise / far_[j] - .55f, 0) * 3; if (in_crown(x, b->p[1], z)) cost += 2.4f - .4f * j;
                if (hypotf(x - hero[0], z - hero[2]) < 330 && b->p[1] > hero[1] - 620) cost += 2.5f - .4f * j;
                if (!out_ && (x < box[0] + 150 || z < box[1] + 150 || x > box[2] - 150 || z > box[3] - 150)) cost += 1.5f;
            }
            if (cost < best) best = cost, b->want = a;
        }
    }
    turn = clampf(apart(b->face, b->want) * 4, -3.1f, 3.1f); b->rate += (turn - b->rate) * .09f; b->face += b->rate * DT; b->roll += (clampf(-b->rate * .42f, -1.15f, 1.15f) - b->roll) * .12f;
    v = b->speed * (1 + .10f * sinf(tick * .021f + b->own * 40)); c = cosf(b->face); s = sinf(b->face);
    for (i = 0; i < 5; i++) { float gap = top(b->p[0] + c * far_[i], b->p[2] + s * far_[i]) - h - b->p[1]; if (gap < 0) up = fminf(up, gap / (fmaxf(far_[i], 90) / v)); down = fminf(down, gap); }
    v *= 1 - .25f * clampf(-up / 900, 0, 1); y = up < 0 ? fmaxf(up, -1300) : fminf(down * 1.8f, 420); b->vy += (y - b->vy) * (y < b->vy ? .16f : .07f);
    b->p[0] += c * v * DT; b->p[2] += s * v * DT; b->p[1] += b->vy * DT; y = top(b->p[0], b->p[2]) - 16; if (b->p[1] > y) b->p[1] += (y - b->p[1]) * .4f, b->vy = fminf(b->vy, -60);
    b->burst -= DT; if (b->burst < -b->own * .5f - .35f) b->burst = among(.5f, 1.5f);         /* a few fast beats, then it glides */
    { float f = b->vy < -160 ? 1.0f : b->burst > 0 ? .85f : 0; b->flap += (f - b->flap) * .14f; b->open += ((b->burst > 0 || b->vy < -100 ? 1.0f : .72f) - b->open) * .10f; }
    b->pitch += (clampf(-b->vy / v * .85f, -.6f, .75f) + .03f - b->pitch) * .12f; b->fan += (clampf(fabsf(b->rate) * .35f, 0, 1) - b->fan) * .1f; b->legs += (0 - b->legs) * .2f; b->look_to = b->rate * .12f; b->nod_to = 0;
}
static void live(void) {
    int i, k, night = minutes < 300 || minutes >= 1170, rests = night || bad; tick++;
    for (k = 0; k < nnest; k++) {
        nest_t *q = &nest[k]; q->near_ = 0; if (q->sitter && (bird[q->sitter - 1].state != SITS_IN || bird[q->sitter - 1].nest != k)) q->sitter = 0;
        for (i = 0; i < nbird; i++) { const bird_t *b = &bird[i]; if (b->nest == k && !b->young && (b->state == CLINGS || ((b->state == COMES || b->state == PATH) && b->to == CLINGS && hypotf(b->p[0] - q->s.c[0], b->p[2] - q->s.c[2]) < 900))) q->near_ = 1; }
        for (i = 0; i < 4; i++) { float u = q->near_ ? 1 : rests || q->sitter ? 0 : .30f + .30f * (dice((u32)(tick / 130 + i * 17), (u32)(k * 4 + i)) & 1), g = q->near_ ? .75f + .25f * sinf(tick * (.21f + .03f * i) + i * 2) : 0; q->up[i] += (u - q->up[i]) * .08f; q->wake[i] += (g - q->wake[i]) * .2f; }
    }
    for (i = 0; i < nbird; i++) {
        bird_t *b = &bird[i]; nest_t *q = b->nest >= 0 ? &nest[b->nest] : 0; int stage = q ? q->stage : FLOWN; float s, d[3], u; if (season == 2 && date > left() - 30 - .2f) stage = NONE;
        if (b->state == AWAY) {
            float box[4]; if (rests || stage == NONE || (b->wait -= DT) > 0) continue; wings_box(box); u = among(0, 1); k = (int)(rnd() * 4);
            b->p[0] = k == 0 ? box[0] : k == 1 ? box[2] : box[0] + u * (box[2] - box[0]); b->p[2] = k == 2 ? box[1] : k == 3 ? box[3] : box[1] + u * (box[3] - box[1]); b->p[1] = fminf(top(b->p[0], b->p[2]), 0) - 900; b->open = 1; b->leaves = 0; hunt(b); b->face = b->want = atan2f(b->goal[1] - b->p[2], b->goal[0] - b->p[0]); b->wait = among(3, 9); continue;
        }
        b->beat += DT * 2 * PI * (5.4f + b->own); b->look += (b->look_to - b->look) * .14f; b->nod += (b->nod_to - b->nod) * .18f;
        if (b->state == HUNTS) {
            float l, h = b->h; if ((b->high -= DT) < 0) { b->high = among(3, 9); b->h = rnd() < .24f ? among(330, 820) : among(55, 150); }
            if (b->leaves) { float box[4]; wings_box(box); fly(b, b->goal[0], b->goal[1], 800, 1); if (b->p[0] < box[0] || b->p[2] < box[1] || b->p[0] > box[2] || b->p[2] > box[3]) { b->state = AWAY; b->wait = among(5, 40); } continue; }
            if ((b->sip -= DT) < 0 && over_water(b->p[0], b->p[2], &l) && over_water(b->p[0] + cosf(b->face) * 330, b->p[2] + sinf(b->face) * 330, &l)) { h = 1; if (b->p[1] > l - 15) { b->sip = among(9, 40); ring_[nring].x = b->p[0] + cosf(b->face) * 30; ring_[nring].z = b->p[2] + sinf(b->face) * 30; ring_[nring].at = vblank_count | 1; nring = (nring + 1) % 4; sips++; } else if (b->sip < -4) b->sip = among(6, 20); }
            fly(b, b->goal[0], b->goal[1], h, 0);
            if (hypotf(b->goal[0] - b->p[0], b->goal[1] - b->p[2]) < 420 || (b->fail += DT) > 7) hunt(b);
            if ((b->wait -= DT) > 0) continue;
            if (stage == NONE || (rests && (!q || !b->first || q->sitter))) { b->leaves = 1; { float a = atan2f(b->p[2], b->p[0]) + among(-.6f, .6f); b->goal[0] = b->p[0] + cosf(a) * 14000; b->goal[1] = b->p[2] + sinf(a) * 14000; } continue; }
            if (rests) { come(b, SITS_IN); continue; }
            u = rnd(); b->wait = among(5, 14);
            if (stage == FLOWN) { if (u < (season == 2 ? .75f : .45f) && find_roof(b)) come(b, ON_ROOF); }
            else if (stage == EGGS && !q->sitter && u < .7f) come(b, SITS_IN); else if (u < .12f && find_roof(b)) come(b, ON_ROOF); else if (stage != EGGS || u < .5f) come(b, CLINGS);
            continue;
        }
        if (b->state == COMES) {
            float nx = b->p[0] - b->tgt[0], nz = b->p[2] - b->tgt[2], before = nx * b->n[0] + nz * b->n[1], aside = fabsf(-nx * b->n[1] + nz * b->n[0]), ax = b->tgt[0] + b->n[0] * 760, az = b->tgt[2] + b->n[1] * 760, h = fmaxf(80, top(ax, az) - b->tgt[1] - 60);
            fly(b, ax, az, fminf(h, 700), 0); u = cosf(apart(b->face, atan2f(-nz, -nx)));
            if (before > 380 && before < 1250 && aside < before * .7f && u > -.35f && fabsf(b->p[1] - b->tgt[1]) < 420) go_in(b); else if ((b->fail += DT) > 9) { hunt(b); b->wait = among(3, 8); }
            continue;
        }
        if (b->state == PATH) {
            float old = b->face, last = 0, l, r; b->t += DT; u = clampf(b->t / b->T, 0, 1);
            if (b->to == HUNTS) { s = powf(u, 1.7f); s = s * .8f + u * .2f; } else { float e = clampf(.45f / b->T, .1f, .6f), m = 1 / (1 - e / 2); s = u < 1 - e ? m * u : 1 - m * (1 - u) * (1 - u) / (2 * e); last = 1 - smooth(.05f, .42f, b->T - b->t); }
            bez(b, s, b->p, d); l = hypotf(d[0], d[2]); r = b->to == HUNTS ? 11 : 6; { float a = last > .3f ? atan2f(-b->n[1], -b->n[0]) : atan2f(d[2], d[0]); if (l > 4 || last > .3f) b->face += clampf(apart(b->face, a), -r * DT, r * DT); }
            b->roll += (clampf(-apart(old, b->face) * 60 * .3f, -1, 1) - b->roll) * .12f; b->pitch += (clampf(-d[1] / (l + 1) * .7f, -.6f, .6f) * (1 - last) + 1.0f * last - b->pitch) * .16f;
            b->flap += (1 - b->flap) * .2f; b->open += (1 - b->open) * .25f; b->fan += (last - b->fan) * .2f; b->legs += (last - b->legs) * .2f; b->look_to = b->nod_to = 0;
            if (b->t >= b->T) { if (b->to == HUNTS) { b->want = b->face; b->rate = 0; b->vy = -40; b->high = 0; hunt(b); b->wait = q && stage == CHICKS ? among(5, 13) : stage == BUILDS ? among(8, 20) : among(10, 26); } else sits(b, b->to); }
            continue;
        }
        /* it sits */
        b->open += (0 - b->open) * .16f; b->flap *= .8f; b->roll *= .85f; b->fan *= .9f; b->legs += (1 - b->legs) * .2f; b->act -= DT; b->wait -= DT;
        if (b->state == CLINGS) {
            b->pitch += (.95f - b->pitch) * .15f; b->face += clampf(apart(b->face, atan2f(-b->n[1], -b->n[0])), -9 * DT, 9 * DT);
            if (b->act < 0) { b->act = among(.35f, .8f); b->nod_to = b->nod_to < -.2f ? 0 : -.75f; b->look_to = among(-.5f, .5f); }        /* it gives, or presses the mud on */
            if (b->wait < 0) { if (stage == EGGS && q->sitter) { bird[q->sitter - 1].wait = 0; b->wait = 1.2f; } else if (stage == EGGS && rnd() < .8f) { come(b, SITS_IN); sits(b, SITS_IN); } else drop_off(b); }
            continue;
        }
        if (b->state == SITS_IN) {
            float a = atan2f(b->n[0], -b->n[1]) + (b->own < .5f ? 0 : PI); b->pitch += (.06f - b->pitch) * .1f; b->face += clampf(apart(b->face, a), -5 * DT, 5 * DT);
            if (rests) { b->look_to = 0; b->nod_to = -.25f; if (stage != NONE) { b->wait = fmaxf(b->wait, among(1, 20)); continue; } }
            if (b->act < 0) { b->act = among(1, 5); b->look_to = among(-1.2f, 1.2f); b->nod_to = among(-.1f, .25f); }
            if (b->wait < 0) { if (stage == EGGS && b->wait > -40) { int j, back = 0; for (j = 0; j < nbird; j++) back |= bird[j].nest == b->nest && bird[j].state == CLINGS; if (!back) continue; } if (q) q->sitter = 0; drop_off(b); }
            continue;
        }
        b->pitch += (.74f - b->pitch) * .10f; b->face += clampf(apart(b->face, roof_face(b)), -6 * DT, 6 * DT);
        if (rests || stage == NONE || (hypotf(b->p[0] - hero[0], b->p[2] - hero[2]) < 150 && fabsf(hero[1] - b->p[1]) < 500)) b->wait = fminf(b->wait, 2 * b->own);
        if (b->act < 0) { u = rnd(); if (u < .28f) { b->nod_to = -.9f; b->look_to = b->own < .5f ? 1.5f : -1.5f; b->act = among(.7f, 1.6f); } else { b->nod_to = among(-.2f, .2f); b->look_to = among(-1.3f, 1.3f); b->act = among(.7f, 3); } if (rnd() < .1f) b->open = .5f; }
        if (b->wait < 0) drop_off(b);
    }
}
static bird_t *add(int n, int young, int first) {
    bird_t *b; float box[4]; if (nbird >= BIRDS) return 0; b = &bird[nbird++]; memset(b, 0, sizeof *b); wings_box(box); b->nest = n; b->young = young; b->first = first; b->own = rnd(); b->size = LONG * among(.96f, 1.04f) * (young ? .94f : 1); b->speed = among(1120, 1380); b->beat = among(0, 6); b->sip = among(2, 25); b->burst = among(0, 1); b->face = b->want = among(0, 2 * PI);
    b->state = HUNTS; b->open = 1; b->p[0] = among(box[0] + 600, box[2] - 600); b->p[2] = among(box[1] + 600, box[3] - 600); b->p[1] = top(b->p[0], b->p[2]) - among(200, 500); b->h = 120; b->wait = among(1, 14); hunt(b); return b;
}
static void arrive(void) {          /* the area comes up: they were there before */
    int place = RD16(AREA_PLACE), i, k, usual = place == 1 ? 3 : 2, flock = 0, n; float much = port_amount[AM_SWALLOWS] / 100.0f;
    nnest = (int)(usual * much + .5f); if (much > 0 && !nnest) nnest = 1; if (nnest > NESTS) nnest = NESTS; if (nnest > nsite) { if (nsite) flock = (nnest - nsite) * 2; nnest = nsite; } memset(nest, 0, sizeof nest); nbird = 0; for (k = 0; k < nnest; k++) nest[k].s = site[k];
    ages(); wants = minutes < 300 || minutes >= 1170 || bad;
    if (much > 0 && date > 2.2f && date < left() - 30) {
        for (k = 0; k < nnest; k++) if (nest[k].stage != NONE) {
            add(k, 0, 1); add(k, 0, 0); if (nest[k].stage == FLOWN) { add(k, 1, 0); add(k, 1, 0); }
            if (nest[k].stage == EGGS || (wants && nest[k].stage != NONE)) { bird_t *b = &bird[nbird - (nest[k].stage == FLOWN ? 4 : 2)]; come(b, SITS_IN); b->open = 0; b->legs = 1; sits(b, SITS_IN); b->face = atan2f(b->n[0], -b->n[1]) + (b->own < .5f ? 0 : PI); }
        }
        if (!nnest && RD32(0x800A046Cu) >= 60 && RD32(0x800A046Cu) < 80) flock = (int)((place == 13 ? 4 : 2) * much + .5f);           /* they come here to hunt and drink */
        if (season == 2 && nperch > 6) flock += (int)((place == 1 ? 6 : 4) * much + .5f);         /* they gather */
        for (i = 0; i < flock; i++) add(-1, i & 1, 0);
        for (i = 0; i < nbird; i++) { bird_t *b = &bird[i]; if (b->state == SITS_IN) continue; if (wants) { b->state = AWAY; b->wait = among(1, 30); } else if ((b->nest < 0 || nest[b->nest].stage == FLOWN) && nperch && rnd() < (season == 2 ? .6f : .3f) && find_roof(b)) { b->open = 0; b->legs = 1; b->pitch = .6f; sits(b, ON_ROOF); b->face = roof_face(b); b->wait = among(3, 45); } }
    }
    n = 0; for (i = 0; i < nbird; i++) n += bird[i].state != AWAY; rt_log("swallows: day %.1f since the first of spring, year %d: %d nests (%s), %d birds here\n", date, RD16(YEAR), nnest, nnest ? (const char *[]){ "empty", "being built", "eggs", "young", "flown" }[nest[0].stage] : "none", n);
}

/* ------------------------------------------------------------ bending them */
static void rot(float *a, float *b, float s, float c) { float t = *a * c - *b * s; *b = *a * s + *b * c; *a = t; }      /* a turns towards b */
static corner_t *room(int m) { corner_t *o; if (nshown >= 96) return 0; if (nout + model[m].n > outcap) { outcap = (nout + model[m].n) * 2; out = realloc(out, sizeof *out * outcap); } o = out + nout; shown[nshown].model = m; shown[nshown++].at = nout; nout += model[m].n; return o; }
static void place(corner_t *o, const float *p, const float *n, const float *at, float size, float fc, float fs, const float *q) {
    o->p[0] = at[0] + (p[0] * fc - p[2] * fs) * size; o->p[2] = at[2] + (p[0] * fs + p[2] * fc) * size; o->p[1] = at[1] - p[1] * size; o->n[0] = n[0] * fc - n[2] * fs; o->n[2] = n[0] * fs + n[2] * fc; o->n[1] = -n[1]; memcpy(o->q, q, 16);
}
static void bend(const bird_t *b) {
    int i, k; corner_t *o = room(BIRD); const rest_t *r = mesh + model[BIRD].first; float ps = sinf(b->pitch), pc = cosf(b->pitch), rs = sinf(b->roll), rc = cosf(b->roll), hs, hc, ls = sinf(b->look), lc = cosf(b->look), fs = sinf(b->face), fc = cosf(b->face);
    float open = smooth(.10f, .80f, b->open), sweep = clampf((1 - b->open) / .5f, 0, 1), beat = sinf(b->beat), late = sinf(b->beat - .7f), a1 = .10f * (1 - b->flap) + b->flap * (.12f + .78f * beat) + (1 - open) * .5f, a2 = -.05f * (1 - b->flap) + b->flap * (-.02f + .92f * late) + (1 - open) * .3f, in = 1 - .18f * b->flap * fmaxf(cosf(b->beat), 0);
    float s1 = sinf(a1), c1 = cosf(a1), s2 = sinf(a2), c2 = cosf(a2), high = b->state == SITS_IN ? .02f : b->legs * (b->state == ON_ROOF ? .150f : .115f), hp = -b->pitch * (b->state == ON_ROOF ? .9f : .55f) + b->nod, elbow = .27f * in;
    if (!o) return; hs = sinf(hp); hc = cosf(hp);
    for (i = 0; i < model[BIRD].n; i++, o++, r++) {
        float p[3], n[3]; memcpy(p, r->p, 12); memcpy(n, r->n, 12);
        if (r->group == BODY) {
            float w = smooth(.09f, .24f, p[0]);
            if (w > 0) { float a[3] = { p[0] - .17f, p[1] - .02f, p[2] }, m[3] = { n[0], n[1], n[2] }; rot(&a[0], &a[1], hs, hc); rot(&m[0], &m[1], hs, hc); rot(&a[0], &a[2], ls, lc); rot(&m[0], &m[2], ls, lc); a[0] += .17f; a[1] += .02f; for (k = 0; k < 3; k++) { p[k] += (a[k] - p[k]) * w; n[k] += (m[k] - n[k]) * w; } }
        } else if (r->group == WING) {
            float z = fabsf(p[2]) * in, side = p[2] < 0 ? -1.0f : 1.0f, y, zz; if (open < .03f) { memset(p, 0, 12); goto done; }
            p[0] = p[0] * (.55f + .45f * open) - (1 - open) * z * .62f - sweep * .22f * fmaxf(z - .2f, 0); z *= open * (1 - .10f * sweep); p[0] -= (1 - in) * z * .8f;
            if (z < elbow) { y = z * s1; zz = z * c1; } else { y = elbow * s1 + (z - elbow) * s2; zz = elbow * c1 + (z - elbow) * c2; }
            { float t = smooth(elbow - .10f, elbow + .10f, z); n[1] = c1 + (c2 - c1) * t; n[2] = -side * (s1 + (s2 - s1) * t); }
            p[1] += .045f + y; p[2] = side * (.050f + zz);
        } else if (r->group == FOLDED) { if (open > .35f) { memset(p, 0, 12); goto done; } }
        else if (r->group == TAIL) { float t = r->q[0]; if (b->young) p[0] += .20f * smooth(.3f, 1, t); if (b->state == SITS_IN) p[1] += .30f * t; if (b->state == ON_ROOF) p[1] += .16f * t; p[2] *= .55f + .55f * open * (1 - sweep * .5f) + .75f * b->fan; }
        else { if (b->legs < .15f || b->state == SITS_IN) { memset(p, 0, 12); goto done; } if (p[1] > .5f) { p[1] = high - .06f; p[0] -= .02f; } else { p[0] += .01f; } if (b->state == CLINGS) { float t = p[0]; p[0] = .06f - p[1] * .3f; p[1] = high - .06f + t; } }
        if (r->group != LEG) { rot(&p[0], &p[1], ps, pc); rot(&n[0], &n[1], ps, pc); rot(&p[1], &p[2], -rs, rc); rot(&n[1], &n[2], -rs, rc); p[1] += high; }
    done:
        place(o, p, n, b->p, b->size, fc, fs, r->q); o->own[0] = (float)b->young; o->own[1] = b->own; o->own[2] = o->own[3] = 0;
    }
}
static void put_nest(const nest_t *q) {
    corner_t *o; const rest_t *r; int i, k, m; float fc = q->s.n[0], fs = q->s.n[1], up = .30f + .70f * q->built, wide = .55f + .45f * smooth(0, .6f, q->built);
    if (q->built <= .02f || !(o = room(CUP))) return; r = mesh + model[CUP].first;
    for (i = 0; i < model[CUP].n; i++, o++, r++) { float p[3] = { r->p[0] * wide, (r->p[1] + .56f) * up - .56f, r->p[2] * wide }, n[3] = { r->n[0], r->n[1], r->n[2] }; place(o, p, n, q->s.c, LONG, fc, fs, r->q); o->own[0] = 0; o->own[1] = (q->s.order - floorf(q->s.order)); o->own[2] = (1 - q->built) * .8f; o->own[3] = 0; }
    if (q->stage != CHICKS) return;
    for (k = 0; k < 4; k++) {
        float size = LONG * (.62f + .50f * q->grown), side = (k - 1.5f) * .205f, h = q->up[k] * (.10f + .06f * q->grown) - .055f, gape = q->wake[k] * 1.0f, tip = .25f + .55f * q->wake[k], turn = -side * .6f + .25f * sinf(tick * .013f + k * 2.1f) * (1 - q->wake[k]), at[3], c = cosf(turn), s = sinf(turn), gc = fc * c - fs * s, gs = fc * s + fs * c, ts = sinf(tip), tc = cosf(tip);
        if (q->sitter) h = -.12f; at[0] = q->s.c[0] + (fc * (.21f + .05f * (k & 1)) - fs * side) * LONG; at[2] = q->s.c[2] + (fs * (.21f + .05f * (k & 1)) + fc * side) * LONG; at[1] = q->s.c[1] - h * LONG; if (!(o = room(CHICK))) return; r = mesh + model[CHICK].first;
        for (i = 0; i < model[CHICK].n; i++, o++, r++) { float p[3], n[3]; memcpy(p, r->p, 12); memcpy(n, r->n, 12); m = r->group; if (m) { float a = (m == 1 ? .62f : -.55f) * gape + (m == 1 ? .04f : 0); p[0] -= .03f; rot(&p[0], &p[1], sinf(a), cosf(a)); p[0] += .045f; } rot(&p[0], &p[1], ts, tc); rot(&n[0], &n[1], ts, tc); place(o, p, n, at, size, gc, gs, r->q); o->own[0] = q->grown; o->own[1] = k * .23f; o->own[2] = gape; o->own[3] = 0; }
    }
}

/* ------------------------------------------------------------ painting them */
static GLuint prog, vao, vbo, ebo;
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec4 q; layout(location=3) in vec4 own; uniform mat3 u_r; uniform vec3 u_t, u_p;\n"
SUN_GLSL
"out vec3 f_n, f_light; out vec4 f_q; flat out vec4 f_own; out float f_open;\n"
"void main() {\n"
"  vec3 v = u_r * pos + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  f_open = 1.0 - (u_sunk.x > 0.5 ? max(sun_shadow(pos + vec3(0.0, -6.0, 0.0), vec3(0.0), own.y * 6.0, 5), 0.0) : 0.0); f_light = u_sunk.x > 0.5 ? mix(u_dark, u_lit, f_open) : vec3(1.0); f_n = nrm; f_q = q; f_own = own;\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec3 f_n, f_light; in vec4 f_q; flat in vec4 f_own; in float f_open; out vec4 o; uniform vec3 u_sunny, u_eye;\n"
"float h1(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h1(i), h1(i + vec2(1, 0)), f.x), mix(h1(i + vec2(0, 1)), h1(i + vec2(1, 1)), f.x), f.y); }\n"
"float spot(vec2 p, vec2 c, vec2 r) { float d = length((p - c) / r), a = fwidth(d) + 1e-4; return 1.0 - smoothstep(1.0 - a, 1.0 + a, d); }\n"
"void main() {\n"
"  int what = int(f_q.w + 0.5); bool young = f_own.x > 0.5; vec3 n = normalize(f_n), BLUE = young ? vec3(0.17, 0.20, 0.31) : vec3(0.11, 0.17, 0.35), DARK = young ? vec3(0.15, 0.16, 0.21) : vec3(0.09, 0.11, 0.18), CREAM = vec3(0.98, 0.93, 0.85), RUST = young ? vec3(0.80, 0.56, 0.40) : vec3(0.62, 0.24, 0.14), c = CREAM;\n"
"  bool back = dot(n, u_eye) > 0.0; float t = f_q.x, v = f_q.y, glow = 0.0, shine = 0.0, gloss = 0.0;\n"
"  if (what == 1) {\n"
"    float up = smoothstep(-0.12, 0.06, v + 0.25 * smoothstep(0.17, 0.24, t)), face = smoothstep(0.215, 0.235, t) * smoothstep(0.10, -0.06, v), brow = smoothstep(0.322, 0.334, t), band = smoothstep(0.160, 0.175, t) * smoothstep(0.232, 0.215, t);\n"
"    c = mix(CREAM, BLUE, up); c = mix(c, RUST, max(face, brow)); c = mix(c, BLUE * 0.85, band); c = mix(c, DARK, 0.7 * smoothstep(0.018, 0.006, abs(v - 0.20)) * smoothstep(0.29, 0.31, t) * (1.0 - brow)); gloss = max(up, band) * (1.0 - max(face, brow) * (1.0 - band));\n"
"  } else if (what == 2 || what == 3) {\n"
"    bool fold = what == 3; float quill = abs(fract(fold ? v * 5.0 - t * 2.0 : t * 12.0 + v * 0.8) - 0.5) * 2.0, cover = fold ? smoothstep(0.34, 0.22, t) : smoothstep(0.42, 0.34, v); c = mix(DARK, BLUE, cover) * (1.0 - 0.14 * smoothstep(0.72, 1.0, quill)); gloss = 0.4 + 0.6 * cover;\n"
"    if (!fold && back) { c = mix(CREAM * 0.93, DARK * 1.9, smoothstep(0.34, 0.46, v)); gloss = 0.0; } glow = fold ? 0.0 : 0.25;\n"
"  } else if (what == 4) { c = mix(DARK, BLUE, 0.4); gloss = 0.5; c = mix(c, CREAM, 0.9 * spot(vec2(t, v), vec2(0.20, 0.5), vec2(0.045, 0.33))); if (back) c = mix(c, vec3(0.62), 0.25); }\n"
"  else if (what == 5) c = vec3(0.10);\n"
"  else if (what == 6) { c = vec3(0.05, 0.04, 0.04); shine = spot(vec2(v, f_q.z) * t, vec2(0.25, 0.3), vec2(0.24)); }\n"
"  else if (what == 7) c = vec3(0.25, 0.20, 0.19);\n"
"  else if (what == 8) { float row = floor(v * 7.0), a = t * 5.1 + 40.0 + row * 0.5; vec2 e = vec2(fract(a), fract(v * 7.0)) - 0.5; float k = h1(vec2(floor(a), row + f_own.y * 50.0)); c = mix(vec3(0.47, 0.36, 0.26), vec3(0.66, 0.54, 0.41), k * 0.8 + 0.2 * noise(vec2(t, v) * 40.0)); c *= 1.0 - 0.34 * smoothstep(0.20, 0.52, length(e)); c *= 1.0 - 0.45 * f_own.z * k; float s = smoothstep(0.93, 0.97, noise(vec2(t * 11.0 + v * 26.0, v * 5.0 - t * 2.0) + f_own.y * 30.0) * 1.12); c = mix(c, vec3(0.86, 0.76, 0.50), s * 0.8); }\n"
"  else if (what == 9) { c = mix(vec3(0.30, 0.23, 0.16), vec3(0.80, 0.70, 0.48), 0.75 * step(0.62, noise(vec2(t * 9.0 + v * 5.0, v * 11.0 - t * 4.0) * 2.0))); c *= 0.45; }\n"
"  else if (what == 10) { c = mix(vec3(0.62, 0.47, 0.42), mix(vec3(0.42, 0.41, 0.46), BLUE * 1.5, f_own.x * 0.6), smoothstep(-0.2, 0.5, v) * (0.55 + 0.45 * f_own.x)); c = mix(c, vec3(0.80, 0.55, 0.40), smoothstep(0.0, -0.4, v) * f_own.x); c = mix(c, vec3(0.05), spot(vec2(t, v), vec2(0.36, 0.34), vec2(0.17, 0.17)) * step(0.45, abs(f_q.z))); }\n"
"  else { c = mix(vec3(0.95, 0.42, 0.20), vec3(1.0, 0.86, 0.28), smoothstep(0.45, 0.80, t)); glow = 0.35; if (f_own.z > 0.25) c = mix(c * vec3(0.80, 0.60, 0.55), c, smoothstep(0.0, 0.45, t)); }\n"
"  if (back) n = -n; vec3 l = normalize(u_sunny); float d = dot(n, l), sky = 0.5 - 0.5 * n.y, form = 0.66 + 0.20 * sky + 0.30 * max(d, 0.0) * mix(0.4, 1.0, f_open) + glow * max(-d, 0.0) * f_open;\n"
"  vec3 e = -normalize(u_eye); float hi = pow(max(dot(n, normalize(l + e)), 0.0), 14.0); c *= f_light * form * mix(vec3(0.93, 0.97, 1.03), vec3(1.0), clamp(d, 0.0, 1.0));\n"
"  c += gloss * f_light * (vec3(0.15, 0.22, 0.38) * hi * mix(0.35, 1.0, f_open) + vec3(0.03, 0.05, 0.08) * pow(sky, 2.0)); o = vec4(min(c + shine * 0.9 * f_light, vec3(1.0)), 0.0);\n"
"}\n";
static int init(void) {
    static int done; int i; if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "swallows"); if (!prog) return 0;
    make(); gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ebo); gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof *ix * nix, ix, GL_STATIC_DRAW); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, p)); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, n)); gl.VertexAttribPointer(2, 4, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, q)); gl.VertexAttribPointer(3, 4, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, own));
    for (i = 0; i < 4; i++) gl.EnableVertexAttribArray(i);
    rt_log("swallows: %d, %d and %d triangles\n", model[BIRD].nix / 3, model[CUP].nix / 3, model[CHICK].nix / 3); done = 1; return 1;
}
static int seen(const view_t *v, const float *p, float pad) {
    float z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2], x, y; if (z < v->h * .5f) return 0;
    x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z;
    return x > v->x1 - pad && x < v->x2 + pad && y > v->y1 - pad && y < v->y2 + pad;
}
int swallows_ready(void) { int p = RD16(AREA_PLACE); return gpu_gl && port_swallows && outdoors() && p != 44 && p != 15 && p != 54 && init(); }
static void step(const view_t *v);
void swallows_step(const view_t *v) { MIRROR(MR_SWALLOWS, since, PIECE(nest), PIECE(nnest), PIECE(bird), PIECE(nbird), PIECE(wants), PIECE(tick), PIECE(ring_), PIECE(nring), PIECE(seed), PIECE(since)); if (mirror_new) {
        static const span_t b[] = { { 0, 99 }, { 0, 99 }, { -1, NESTS - 1 }, { 0, 1 }, { 0, 1 }, { 0, 1 } }; int i; guard_list(bird, sizeof *bird, BIRDS, b, 6); nnest = guard_int(nnest, 0, NESTS); nbird = guard_int(nbird, 0, BIRDS); nring = guard_int(nring, 0, 4);
        for (i = 0; i < NESTS; i++) { int s = guard_int(nest[i].stage, 0, 9), w = guard_int(nest[i].sitter, 0, BIRDS), v = nest[i].s.seen; guard_floats(&nest[i], sizeof *nest, 1e6f); nest[i].stage = s; nest[i].sitter = w; nest[i].s.seen = v; } for (i = 0; i < 4; i++) guard_floats(&ring_[i], 8, 1e6f); } step(v); TRACE('s', bird, nbird, state); }
static void step(const view_t *v) {
    u32 d = vblank_count - since; float p[3]; int k, w = RD16(WEATHER), now; static int was = -1; since = vblank_count;
    look(v); now = wings_land() * 128 + (RD16(SEASON) & 3) * 32 + RD16(DAY) + port_amount[AM_SWALLOWS] * 100000;
    for (k = 0; k < 3; k++) p[k] = (float)(s32)RD32(HERO + k * 4);
    minutes = RD16(HOUR) * 60 + RD16(MINUTE); bad = w != 0; season = RD16(SEASON) & 3; day = RD16(DAY);
    if (fresh || now != was || (d > 120 && hypotf(p[0] - hero[0], p[2] - hero[2]) > 600)) { fresh = 0; was = now; seed = getenv("HMBTN_SEED") ? (u32)atoi(getenv("HMBTN_SEED")) * 2654435761u | 1 : (seed ^ vblank_count * 2654435761u ^ (u32)SDL_GetPerformanceCounter()) | 1; for (k = 0; k < 8; k++) rnd(); memcpy(hero, p, 12); arrive(); d = 1; }
    if (d > 120) d = 1; memcpy(hero, p, 12); ages();
    men_in(); for (; d; d--) live(); men_out();
    if (test_all() && vblank_count % 120 < 2) { char t[BIRDS + 1] = ""; float slow = 0; static int looks, sees; int sight = 0; for (k = 0; k < nbird; k++) sight += bird[k].state != AWAY && seen(v, bird[k].p, 0); looks++; sees += sight > 0; for (k = 0; k < nbird; k++) { t[k] = "-h>pCSR"[bird[k].state]; if (bird[k].p[1] > wings_top(bird[k].p[0], bird[k].p[2]) + 5 && bird[k].state == HUNTS) slow++; } rt_log("swallows: %u %d:%02d %s, %d at nests, %d sips, %.0f inside something, %d in sight, some at %d of %d looks\n", vblank_count, minutes / 60, minutes % 60, t, feeds, sips, slow, sight, sees, looks); { static int once; if (once != RD16(DAY) + 1) for (once = RD16(DAY) + 1, k = 0; k < nbird; k++) if (bird[k].state == ON_ROOF) rt_log("  sits at %.0f %.0f %.0f\n", bird[k].p[0], bird[k].p[1], bird[k].p[2]); } }
}
void swallows_draw(const view_t *v, int sunny) {
    static const float still[3] = { -.60f, -.75f, -.28f }; const float *s = sunny ? sun_dir : still; float who[BIRDS][8]; int i, n = 0; nout = nshown = 0;
    for (i = 0; i < nnest; i++) if (seen(v, nest[i].s.c, 60)) put_nest(&nest[i]);
    for (i = 0; i < nbird; i++) {
        const bird_t *b = &bird[i]; float *w = who[n], open = smooth(.10f, .80f, b->open); if (b->state == AWAY) continue; if (seen(v, b->p, 30)) bend(b);
        if (b->state == SITS_IN || b->state == CLINGS || b->state == ON_ROOF || !seen(v, b->p, 260)) continue;
        memcpy(w, b->p, 12); w[3] = b->face; w[4] = b->size * .42f; w[5] = b->size * .09f; w[6] = b->size * .88f * open * fmaxf(cosf(b->flap * .7f * sinf(b->beat)), .3f) * fmaxf(cosf(b->roll), .3f); w[7] = b->size * .12f; n++;
    }
    if (n) wings_shadows(v, sunny, (const float (*)[8])who, n);
    if (wings_shade == 1) return;
    if (!nout) return;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *out * nout, out, GL_STREAM_DRAW);
    gl.UseProgram(prog); gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), v->m[6], v->m[7], v->m[8]);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    for (i = 0; i < nshown; i++) gl.DrawElementsBaseVertex(GL_TRIANGLES, model[shown[i].model].nix, GL_UNSIGNED_SHORT, (void *)(size_t)(model[shown[i].model].ix * sizeof *ix), shown[i].at);
}
void swallows_rises(float r[4][4]) {
    int i, k; if (!swallows_ready()) return;
    for (i = 0; i < 4; i++) { float age = (vblank_count - ring_[i].at) / 60.0f; if (!ring_[i].at || age > 2.0f) continue; for (k = 0; k < 4 && r[k][3] > 0; k++) {} if (k == 4) return; r[k][0] = ring_[i].x; r[k][1] = ring_[i].z; r[k][2] = age; r[k][3] = .55f; }
}
