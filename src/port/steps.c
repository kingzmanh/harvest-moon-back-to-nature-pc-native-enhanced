/* What he walks on is heard: the face of the area under his foot tells what it is. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "glr.h"
#include "rain.h"
#include "wet.h"
#include "snow.h"
#include "thaw.h"
#include "steps.h"
#include "mud.h"

int port_steps = 1;
#define HERO 0x80071B00u
#define SEASON 0x80070CF2u
#define WEATHER 0x8007AD00u

static u32 area[4]; static int nareas;
static void make_all(void);
void steps_begin(void) { nareas = 0; if (port_steps) make_all(); }
typedef struct { float y; int page, clut, u, v; u8 r, g, b; } floor_t;      /* page -1: plain colour */

static int form(u32 mode, int *n, int *tex, int *gour, int *to, int *co, int *vo, int *size) {
    static const u8 f[8][7] = { { 3, 0, 0, 0, 4, 8, 16 }, { 3, 1, 0, 4, 16, 20, 28 }, { 4, 0, 0, 0, 4, 8, 16 }, { 4, 1, 0, 4, 20, 24, 32 }, { 3, 0, 1, 0, 4, 16, 24 }, { 3, 1, 1, 4, 16, 28, 36 }, { 4, 0, 1, 0, 4, 20, 28 }, { 4, 1, 1, 4, 20, 36, 44 } };
    const u8 *q; if ((mode & 0xE0) != 0x20) return 0;
    q = f[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; *n = q[0]; *tex = q[1]; *gour = q[2]; *to = q[3]; *co = q[4]; *vo = q[5]; *size = q[6]; return 1;
}
/* every face that looks up, handed to `see` with its corners */
typedef void see_t(void *me, const float (*c)[3], const float (*uv)[2], int page, int clut, const u8 *rgb);
static void faces(u32 tmd, see_t *see, void *me) {
    int nobj = (int)RD32(tmd + 8), o, i, k; u32 base = tmd + 12; if (nobj <= 0 || nobj > 2000) return;
    for (o = 0; o < nobj; o++) {
        u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), nv = (int)RD32(ob + 4);
        for (i = 0; i < np; i++) {
            int n, tex, gour, to, co, vo, size, page = -1, clut = 0; float c[4][3], uv[4][2]; u8 rgb[3];
            if (!form(RD32(p) >> 24, &n, &tex, &gour, &to, &co, &vo, &size)) break;
            for (k = 0; k < n; k++) { int vi = RD16(p + vo + k * 2); u32 a = vt + (vi < nv ? vi : 0) * 8; c[k][0] = (s16)RD16(a); c[k][1] = (s16)RD16(a + 2); c[k][2] = (s16)RD16(a + 4); uv[k][0] = tex ? RD8(p + to + k * 4) : 0; uv[k][1] = tex ? RD8(p + to + k * 4 + 1) : 0; }
            for (k = 0; k < 3; k++) rgb[k] = RD8(p + co + k);
            if (tex) { page = RD16(p + to + 6); clut = RD16(p + to + 2); }
            for (k = 0; k < n - 2; k++) {
                float ux = c[k + 1][0] - c[k][0], uy = c[k + 1][1] - c[k][1], uz = c[k + 1][2] - c[k][2], vx = c[k + 2][0] - c[k][0], vy = c[k + 2][1] - c[k][1], vz = c[k + 2][2] - c[k][2], ny = uz * vx - ux * vz, nx = uy * vz - uz * vy, nz = ux * vy - uy * vx;
                if (fabsf(ny) > 0.5f * sqrtf(nx * nx + ny * ny + nz * nz) && fabsf(ny) > 1) see(me, (const float (*)[3])&c[k], (const float (*)[2])&uv[k], page, clut, rgb);
            }
            p += size;
        }
    }
}
extern float spu_master(void);
extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
/* where the point lies on the face; 0 beside it or through a hole in its picture */
static int on_face(const float (*c)[3], const float (*uv)[2], int page, int clut, const u8 *rgb, float x, float z, floor_t *f) {
    float ux = c[1][0] - c[0][0], uz = c[1][2] - c[0][2], vx = c[2][0] - c[0][0], vz = c[2][2] - c[0][2], det = ux * vz - vx * uz, a = ((x - c[0][0]) * vz - vx * (z - c[0][2])) / det, b = (ux * (z - c[0][2]) - (x - c[0][0]) * uz) / det;
    if (a < -0.001f || b < -0.001f || a + b > 1.001f) return 0;
    f->y = c[0][1] + a * (c[1][1] - c[0][1]) + b * (c[2][1] - c[0][1]); f->page = page; f->clut = clut; f->u = (int)(uv[0][0] + a * (uv[1][0] - uv[0][0]) + b * (uv[2][0] - uv[0][0])); f->v = (int)(uv[0][1] + a * (uv[1][1] - uv[0][1]) + b * (uv[2][1] - uv[0][1])); f->r = rgb[0]; f->g = rgb[1]; f->b = rgb[2];
    if (page >= 0) { u16 q = texel_at(page, clut, f->u, f->v, 0); if (!q) return 0; f->r = (u8)((q & 31) << 3); f->g = (u8)((q >> 5 & 31) << 3); f->b = (u8)((q >> 10 & 31) << 3); }
    return 1;
}


/* ------------------------------------------------------------ what the floor is made of */
/* rugs, tiles and bridges by their place, x and z from .. to; map: the first of its four seasons */
static const struct { s16 map, x0, z0, x1, z1; u8 kind; } spots[] = {
    { 84, 0, -1160, 1580, 420, RUG }, { 88, -170, 230, 1810, 2210, RUG }, { 88, -2800, -2790, -410, -420, RUG }, { 128, 110, -710, 1460, 490, RUG }, { 128, -790, -1520, -30, -410, RUG }, { 132, -880, -790, -10, 400, RUG }, { 132, -10, -1170, 1220, 780, RUG },
    { 132, -1620, -1190, -800, -810, RUG }, { 136, -1220, -860, 400, 420, RUG }, { 140, -1340, -1490, 0, -380, RUG }, { 140, 370, -1380, 1020, -750, RUG }, { 148, -2010, -1410, -410, -390, RUG }, { 148, 800, -1470, 1540, -510, RUG }, { 156, -1800, -1800, 1820, 1590, STONE },
    { 164, -780, -1570, 10, 790, TILE }, { 168, -930, -1570, 1610, 810, RUG }, { 172, -420, 740, 780, 1560, RUG }, { 180, -410, -1220, 400, -390, RUG }, { 184, -400, -400, 1200, 780, RUG }, { 192, -1590, -1980, 0, -410, RUG }, { 196, -360, -2590, 360, 1270, RUG },
    { 200, -930, -1200, 840, 570, RUG }, { 208, -2000, 630, 1990, 4010, TILE }, { 208, -1580, -1400, -30, 330, RUG }, { 212, -1170, 410, -410, 1070, RUG }, { 212, -370, 410, 390, 1190, RUG }, { 212, 10, 10, 770, 840, RUG },
    { 56, 0, 3200, 5300, 4100, HOLLOW }, { 68, -4560, 8350, -3860, 10050, HOLLOW }, { 28, -800, 4600, -20, 9700, STONE }, { 32, 500, -5150, 1650, 9700, STONE } };
/* paving, steps and bridges by their picture */
static const struct { s16 map; u8 page, u0, u1, v0, v1, kind; } paint[] = {
    { 36, 6, 0, 94, 0, 95, STONE }, { 40, 6, 0, 94, 0, 95, STONE }, { 44, 6, 0, 94, 0, 95, STONE }, { 48, 6, 0, 94, 0, 95, STONE }, { 52, 7, 0, 255, 0, 255, STONE }, { 52, 6, 64, 126, 0, 95, STONE }, { 52, 6, 168, 230, 143, 234, STONE },
    { 56, 8, 0, 255, 0, 255, STONE }, { 56, 9, 0, 62, 0, 95, STONE }, { 56, 5, 65, 142, 9, 71, STONE }, { 24, 6, 0, 52, 177, 213, STONE }, { 24, 8, 104, 135, 200, 247, HOLLOW }, { 72, 5, 0, 63, 107, 121, STONE } };
static int season(void) { return RD16(SEASON) & 3; }
static int what(const floor_t *f, float x, float z) {
    int map = (int)RD32(AREA_MAP), base = map & ~3, i, r = f->r, g = f->g, b = f->b, hi = r > g ? r : g, lo = r < g ? r : g; hi = hi > b ? hi : b; lo = lo < b ? lo : b;
    floor_t bare; u8 q[6]; if (base < 80 && season() == 3 && thaw_floor(x, z, q)) { bare = *f; bare.page = q[0] == 255 ? -1 : q[0]; bare.u = q[1]; bare.v = q[2]; bare.r = q[3]; bare.g = q[4]; bare.b = q[5]; f = &bare; r = f->r; g = f->g; b = f->b; hi = r > g ? r : g; lo = r < g ? r : g; hi = hi > b ? hi : b; lo = lo < b ? lo : b; }        /* the snow is gone there */
    if (map >= 221 && map <= 229) base = 52;
    if (map >= 230 && map <= 233) base = 0;
    if (base >= 216 && (map < 230 || map > 233)) return map == 220 || map == 244 ? STONE : EARTH;      /* the mines, and the cave behind the waterfall */
    if (base < 24 && x > -5270 && x < -4360 && z > -11200 && z < -9600) return HOLLOW;
    for (i = 0; i < (int)(sizeof spots / sizeof *spots); i++) if (spots[i].kind == HOLLOW && spots[i].map == base && x >= spots[i].x0 && x <= spots[i].x1 && z >= spots[i].z0 && z <= spots[i].z1) return HOLLOW;
    if ((base < 80 || base == 124) && g > b * 1.35f && g > r * 1.0f) return GRASS;
    if (season() == 3 && base < 80 && lo > 120 && hi - lo < 0.2f * hi && !snow_ready()) return NONE;        /* the game's own snow lies on the paving too */
    for (i = 0; i < (int)(sizeof spots / sizeof *spots); i++) if (spots[i].map == base && x >= spots[i].x0 && x <= spots[i].x1 && z >= spots[i].z0 && z <= spots[i].z1) return spots[i].kind;
    if (f->page >= 0) for (i = 0; i < (int)(sizeof paint / sizeof *paint); i++) if (paint[i].map == base && paint[i].page == (f->page & 31) && f->u >= paint[i].u0 && f->u <= paint[i].u1 && f->v >= paint[i].v0 && f->v <= paint[i].v1) return paint[i].kind;
    if (base < 80 || base == 124) {
        if (b > g * 1.2f && b > r * 1.3f) return WATER;
        if (season() == 3 && base < 80 && lo > 120 && hi - lo < 0.2f * hi) return NONE;        /* the game's own snow */
        if (hi > 70 && hi - lo < 0.17f * hi) return STONE;
        if ((base == 52 || base == 56) && r > 140 && b > r * 0.6f) return NONE;                /* the game's own sand */
        return EARTH;
    }
    if (base == 160) return f->y > -1000 ? TILE : WOOD;
    return base == 92 ? EARTH : base >= 96 && base < 124 ? STRAW : base == 188 ? TILE : WOOD;
}

/* The puddles as pools.c lays them, for one place: how high the water stands. */
static u32 hash(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }
static void cell(int i, int j, u32 s, float r[4]) { u32 x = hash((u32)(i + 20000) * 7919u + (u32)(j + 20000) * 104729u + s * 15485863u), y = hash(x + 0x9E3779B9u); r[0] = (x & 0xFFFF) / 65535.0f; r[1] = (x >> 16) / 65535.0f; r[2] = (y & 0xFFFF) / 65535.0f; r[3] = (y >> 16) / 65535.0f; }
static float bump(float x, float z) { int i = (int)floorf(x), j = (int)floorf(z); float u = x - i, v = z - j, a[4], b[4], c[4], d[4]; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); cell(i, j, 9, a); cell(i + 1, j, 9, b); cell(i, j + 1, 9, c); cell(i + 1, j + 1, 9, d); a[0] += (b[0] - a[0]) * u; c[0] += (d[0] - c[0]) * u; return a[0] + (c[0] - a[0]) * v; }
static float hollows(float x, float z, float size, float often, u32 s) {
    float a = 0; int c = (int)floorf(x / size), d = (int)floorf(z / size), i, j;
    for (j = -1; j <= 1; j++) for (i = -1; i <= 1; i++) { float r[4], e[4], t, u, v, p, q; cell(c + i, d + j, s, r); cell(c + i, d + j, s + 7, e); if (r[2] > often) continue;
        u = x - (c + i + 0.12f + 0.76f * r[0]) * size; v = z - (d + j + 0.12f + 0.76f * r[1]) * size; t = e[0] * 6.283f; p = (u * cosf(t) + v * sinf(t)) / (size * (0.20f + 0.24f * e[1] * e[1])); q = (v * cosf(t) - u * sinf(t)) / (size * (0.13f + 0.14f * e[2])); a += expf(-(p * p + q * q) * 1.5f); }
    return a;
}
static float full(float x, float z) {
    float u = x + 70 * (bump(x / 260, z / 260) - 0.5f) + 26 * (bump(x / 88 + 5, z / 88 + 5) - 0.5f), v = z + 70 * (bump(x / 260 + 31.7f, z / 260 + 31.7f) - 0.5f) + 26 * (bump(x / 88 + 77, z / 88 + 77) - 0.5f);
    return hollows(u, v, 1250, 0.66f, 1) + 0.95f * hollows(u, v, 640, 0.50f, 2) + 0.62f * hollows(u, v, 330, 0.22f, 3) + 0.16f * (bump(x / 47, z / 47) - 0.5f) + 0.07f * (bump(x / 17, z / 17) - 0.5f);
}
static int hoed(float x, float z) {
    int glass = RD16(AREA_PLACE) == 6, i = (int)floorf((x - (glass ? -1600 : -4372)) / 400), j = (int)floorf(((glass ? 1200 : 1586) - z) / 400), n = glass ? 7 : 45, g;
    if (!(glass || on_farm()) || i < 0 || j < 0 || i >= n || j >= (glass ? 7 : 25)) return 0;
    g = RD16((glass ? 0x80074124u : 0x80071DFCu) + (u32)(j * n + i) * 8 + 2) - 0x167; return g >= 1 && g <= 4 ? g : 0;
}
int steps_hoed(float x, float z) { return hoed(x, z); }

/* five places under his foot; of each the floor he stands on */
typedef struct { float x[5], y, z[5]; floor_t f[5]; int have[5]; } probe_t;
static void probe_see(void *me, const float (*c)[3], const float (*uv)[2], int page, int clut, const u8 *rgb) {
    probe_t *p = me; int k; floor_t f;
    if (fminf(c[0][0], fminf(c[1][0], c[2][0])) > p->x[0] + 50 || fmaxf(c[0][0], fmaxf(c[1][0], c[2][0])) < p->x[0] - 50 || fminf(c[0][2], fminf(c[1][2], c[2][2])) > p->z[0] + 50 || fmaxf(c[0][2], fmaxf(c[1][2], c[2][2])) < p->z[0] - 50) return;
    for (k = 0; k < 5; k++) if (on_face(c, uv, page, clut, rgb, p->x[k], p->z[k], &f)) {
        float d = fabsf(f.y - p->y), was = fabsf(p->f[k].y - p->y);
        if (d < 260 && (!p->have[k] || (d < 50 ? was >= 50 || f.y < p->f[k].y : d < was))) { p->f[k] = f; p->have[k] = 1; }
    }
}
int steps_ground(float x, float y, float z, float *floor_) {
    static const float at[5][2] = { { 0, 0 }, { 45, 20 }, { -45, -20 }, { -20, 45 }, { 20, -45 } }; probe_t p; int k, votes[MADE] = { 0 }, best = NONE;
    memset(&p, 0, sizeof p); p.y = y; for (k = 0; k < 5; k++) { p.x[k] = x + at[k][0]; p.z[k] = z + at[k][1]; }
    for (k = 0; k < nareas; k++) faces(area[k], probe_see, &p);
    for (k = 0; k < 5; k++) if (p.have[k]) votes[what(&p.f[k], p.x[k], p.z[k])] += k ? 2 : 3;
    for (k = 1; k < MADE; k++) if (votes[k] > votes[best]) best = k;
    if (floor_) for (k = 0; k < 5; k++) if (p.have[k]) { *floor_ = p.f[k].y; break; }
    if (best == EARTH && hoed(x, z)) best = SOIL;
    if ((best == EARTH || best == STONE) && outdoors() && (rain_ready() || wet_ready())) {
        float much = rain_ready() ? RD16(WEATHER) == 3 ? 0.40f : 0.47f : wet_pools(); if (full(x, z) > much + 0.02f) return WATER;
        if (best == EARTH && rain_ready()) return SOIL;
    }
    return best;
}


/* ------------------------------------------------------------ the sounds */
/* A step is a heel and, a moment later, the ball of the foot. Each strikes something that rings (boards, stone),
 * gives way (soil) or brushes past it (grass, straw, carpet). Several takes of every kind, so none comes twice in a row. */
#define KINDS 6
#define DOWN 1                      /* pictures 1 and 5 */
#define RATE 44100
#define LONG 15400
static float *take[MADE][KINDS]; static SDL_atomic_t made;
static u32 seed_ = 4711; static float chance(void) { seed_ = seed_ * 1664525u + 1013904223u; return (seed_ >> 8) / 16777216.0f; }
static float noise(void) { return chance() * 2 - 1; }
static void ring(float *w, float at, float hz, float low, float loud) { int i, a = (int)(at * RATE), n = (int)(low * 7 * RATE); float ph = chance() * 0.6f; for (i = 0; i < n && a + i < LONG; i++) { float t = i / (float)RATE; w[a + i] += loud * expf(-t / low) * (1 - expf(-t / 0.0006f)) * sinf(6.2832f * hz * t + ph); } }
/* noise between two pitches; it swells for `up` seconds and dies away in `down`; rough: how torn it is */
static void brush(float *w, float at, float up, float down, float lohz, float hihz, float loud, float rough) {
    int i, a = (int)(at * RATE), n = (int)((up + down * 6) * RATE); float l1 = 0, l2 = 0, h1 = 0, h2 = 0, tear = 0, kh = 1 - expf(-6.2832f * lohz / RATE), kl = 1 - expf(-6.2832f * hihz / RATE), scale = sqrtf(6000.0f / (hihz - lohz + 300));
    for (i = 0; i < n && a + i < LONG; i++) {
        float t = i / (float)RATE, e = t < up ? 0.5f - 0.5f * cosf(3.1416f * t / up) : expf(-(t - up) / down), x = noise();
        l1 += kl * (x - l1); l2 += kl * (l1 - l2); h1 += kh * (l2 - h1); h2 += kh * (l2 - h1 - h2); if (chance() < 0.0022f) tear = chance(); 
        if (a + i >= 0) w[a + i] += loud * scale * e * (l2 - h1 - h2) * (1 - rough + 2 * rough * tear);
    }
}
/* many small things break or tumble: stalks, grains, crumbs */
static void bits(float *w, float at, float wide, int n, float lohz, float hihz, float low, float loud) {
    while (n--) { float t = at + (chance() + chance() - 0.7f) * wide, f = lohz * powf(hihz / lohz, chance()), q = low * (0.4f + 1.2f * chance()), a = loud * (0.15f + chance() * chance()); int i, b = (int)(t * RATE), m = (int)(q * 6 * RATE); if (b < 0) continue; for (i = 0; i < m && b + i < LONG; i++) { float s = i / (float)RATE; w[b + i] += a * expf(-s / q) * (0.7f * sinf(6.2832f * f * s) + 0.5f * noise()); } }
}
static void make(int kind, int take_) {
    float *w = calloc(LONG, sizeof *w), h = 0.006f + 0.004f * chance(), t = h + 0.080f + 0.025f * chance(), v = 0.94f + 0.12f * chance(), sum = 0, low = 0, low2 = 0, peak = 1e-6f, best = 0; int i, k;
    switch (kind) {
    case GRASS:  ring(w, h, 92 * v, 0.018f, 0.30f); brush(w, 0, 0.030f, 0.026f, 800, 3200, 0.50f, 0.6f); brush(w, t - 0.035f, 0.045f, 0.040f, 1000, 4200, 0.62f, 0.7f); bits(w, h + 0.02f, 0.05f, 9, 1800, 5000, 0.0012f, 0.16f); bits(w, t, 0.08f, 16, 2000, 6000, 0.0012f, 0.18f); break;
    case EARTH:  ring(w, h, 112 * v, 0.018f, 0.45f); brush(w, h - 0.002f, 0.003f, 0.014f, 150, 700, 0.70f, 0.1f); brush(w, h - 0.003f, 0.004f, 0.016f, 500, 2400, 0.80f, 0.3f); brush(w, t - 0.012f, 0.016f, 0.028f, 500, 3000, 0.62f, 0.6f); bits(w, t + 0.01f, 0.05f, 18, 1200, 3800, 0.0013f, 0.30f); break;
    case SOIL:   ring(w, h, 80 * v, 0.024f, 0.40f); brush(w, 0, 0.014f, 0.034f, 150, 1000, 1.05f, 0.4f); brush(w, t - 0.020f, 0.030f, 0.045f, 200, 1700, 0.90f, 0.7f); bits(w, t, 0.08f, 24, 500, 2000, 0.0026f, 0.26f); break;
    case STONE:  ring(w, h, 165 * v, 0.010f, 0.28f); ring(w, h, 910 * v, 0.0045f, 0.50f); ring(w, h, 1730 * v, 0.0032f, 0.42f); ring(w, h + 0.0006f, 3120 * v, 0.0020f, 0.30f); brush(w, h - 0.001f, 0.001f, 0.004f, 900, 6500, 0.85f, 0); ring(w, t, 760 * v, 0.0038f, 0.20f); brush(w, t - 0.002f, 0.004f, 0.014f, 1500, 6000, 0.30f, 0.5f); bits(w, t + 0.012f, 0.04f, 8, 2500, 6500, 0.0008f, 0.14f); break;
    case TILE:   ring(w, h, 180 * v, 0.009f, 0.20f); ring(w, h, 1180 * v, 0.0065f, 0.50f); ring(w, h, 2310 * v, 0.0060f, 0.42f); ring(w, h, 3890 * v, 0.0036f, 0.26f); brush(w, h - 0.001f, 0.001f, 0.003f, 1500, 8000, 0.75f, 0); ring(w, t, 1060 * v, 0.0050f, 0.22f); ring(w, t, 2150 * v, 0.0040f, 0.15f); brush(w, t - 0.001f, 0.002f, 0.007f, 1500, 6500, 0.28f, 0.2f); break;
    case WOOD:   ring(w, h, 142 * v, 0.026f, 0.42f); ring(w, h, 233 * v, 0.018f, 0.40f); ring(w, h, 418 * v, 0.012f, 0.42f); ring(w, h, 795 * v, 0.0065f, 0.34f); ring(w, h, 1240 * v, 0.0040f, 0.18f); brush(w, h - 0.001f, 0.001f, 0.014f, 160, 900, 0.90f, 0); brush(w, h - 0.001f, 0.001f, 0.004f, 900, 4200, 0.70f, 0); ring(w, t, 388 * v, 0.011f, 0.24f); brush(w, t - 0.001f, 0.002f, 0.012f, 200, 1300, 0.45f, 0); brush(w, t, 0.004f, 0.014f, 1000, 4000, 0.22f, 0.5f); break;
    case HOLLOW: ring(w, h, 104 * v, 0.042f, 0.45f); ring(w, h, 187 * v, 0.034f, 0.50f); ring(w, h, 311 * v, 0.024f, 0.50f); ring(w, h, 566 * v, 0.012f, 0.42f); ring(w, h, 930 * v, 0.0060f, 0.24f); brush(w, h - 0.001f, 0.001f, 0.024f, 120, 700, 1.00f, 0); brush(w, h - 0.001f, 0.001f, 0.005f, 800, 3800, 0.65f, 0); ring(w, t, 262 * v, 0.022f, 0.28f); brush(w, t - 0.001f, 0.002f, 0.020f, 150, 1000, 0.52f, 0); brush(w, t, 0.004f, 0.014f, 900, 3600, 0.20f, 0.5f); break;
    case RUG:    ring(w, h, 96 * v, 0.016f, 0.35f); brush(w, h - 0.004f, 0.005f, 0.016f, 120, 620, 1.00f, 0.1f); brush(w, t - 0.004f, 0.006f, 0.014f, 120, 600, 0.40f, 0.1f); brush(w, t - 0.025f, 0.030f, 0.030f, 700, 2600, 0.38f, 0.3f); break;
    case STRAW:  ring(w, h, 90 * v, 0.022f, 0.45f); brush(w, 0, 0.018f, 0.024f, 1100, 6000, 0.36f, 0.8f); brush(w, t - 0.030f, 0.035f, 0.045f, 1200, 7000, 0.42f, 0.9f); bits(w, h + 0.02f, 0.05f, 30, 1300, 6500, 0.0012f, 0.36f); bits(w, t + 0.02f, 0.09f, 52, 1500, 7500, 0.0011f, 0.36f); break;
    case WATER:  ring(w, h, 98 * v, 0.018f, 0.35f); brush(w, h - 0.004f, 0.006f, 0.030f, 500, 3800, 0.85f, 0.4f); brush(w, t - 0.02f, 0.030f, 0.050f, 900, 5200, 0.50f, 0.7f);
        for (k = 0; k < 13; k++) { float at = h + 0.015f + 0.21f * chance() * (0.4f + 0.6f * chance()), f = 520 + 1500 * chance() * chance(), q = 0.004f + 0.011f * chance(), a = 0.10f + 0.24f * chance(), ph = 0; int b = (int)(at * RATE); for (i = 0; i < (int)(q * 7 * RATE) && b + i < LONG; i++) { float s = i / (float)RATE; ph += 6.2832f * f * (1 + 9 * s) / RATE; w[b + i] += a * expf(-s / q) * (1 - expf(-s / 0.001f)) * sinf(ph); } }      /* bubbles: they rise in pitch */
        break;
    }
    for (i = 0; i < LONG; i++) { if (i > LONG - 2500) w[i] *= (LONG - i) / 2500.0f; { float q = w[i], d; low += 0.0418f * (q - low); q -= low; low2 += 0.0418f * (q - low2); d = q - low2; q = d; sum += (q * q - sum) * 0.0008f; } if (sum > best) best = sum; if (fabsf(w[i]) > peak) peak = fabsf(w[i]); }
    peak = fminf(0.17f / sqrtf(best + 1e-9f), 1.5f / peak); for (i = 0; i < LONG; i++) w[i] = tanhf(w[i] * peak);           /* all as loud to the ear, which hardly hears the deep part */
    { const char *d = getenv("HMBTN_STEPTAKES"); if (d) { char n[260]; FILE *o; snprintf(n, sizeof n, "%s/t%d_%d.f32", d, kind, take_); if ((o = fopen(n, "wb")) != 0) { fwrite(w, 4, LONG, o); fclose(o); } } }      /* tests */
    take[kind][take_] = w;
}
static int maker(void *me) { int k, n; (void)me; SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW); for (k = 1; k < MADE; k++) for (n = 0; n < KINDS; n++) make(k, n); SDL_AtomicSet(&made, 1); return 0; }
static void make_all(void) { static int begun; SDL_Thread *t; if (begun) return; begun = 1; if ((t = SDL_CreateThread(maker, "steps", 0)) != 0) SDL_DetachThread(t); else maker(0); }

/* how loud each one is beside the others */
static const float loud[MADE] = { 0, 0.66f, 0.80f, 0.72f, 1.25f, 0.95f, 1.05f, 0.90f, 0.62f, 0.75f, 0.95f };
static struct { const float *w; int at; float left, right, room; } foot[8];
static u32 dice = 99; static float roll(void) { dice = dice * 1664525u + 1013904223u; return (dice >> 8) / 16777216.0f; }
static float volume(void) { static float v = -1; if (v < 0) v = getenv("HMBTN_STEPVOL") ? (float)atof(getenv("HMBTN_STEPVOL")) : 1; return v; }      /* tests */
static struct { u32 asked, heard, moved; float x, z, dx, dz, gone; int left, pose, side, was[MADE]; } hero;
static void sound_foot(int kind, int run, float mine_);
static int tread(void) {        /* one foot comes down: 1 if there is a sound of ours for it */
    int kind; u32 gap = vblank_count - hero.heard; float x = (float)(s32)RD32(HERO), y = (float)(s32)RD32(HERO + 4), z = (float)(s32)RD32(HERO + 8);
    Uint64 t0 = SDL_GetPerformanceCounter(); kind = steps_ground(x, y, z, 0); t0 = SDL_GetPerformanceCounter() - t0;
    { static int on = -1; if (on < 0) on = getenv("HMBTN_STEPLOG") != 0; if (on) rt_log("step: blank %u at %.0f %.0f %.0f, %u after the last, picture %d of him, kind %d, %.2f ms\n", vblank_count, x, y, z, gap, hero.pose, kind, t0 * 1000.0 / SDL_GetPerformanceFrequency()); }
    if (kind == NONE) return 0;
    hero.heard = vblank_count; hear_step(kind, gap < 20); sound_foot(kind, gap < 20, 1);
    return 1;
}
static void sound_foot(int kind, int run, float mine_) {
    int n, i, best = 0; float v, half;
    do n = (int)(roll() * (KINDS - 0.01f)); while (n == hero.was[kind]);
    hero.was[kind] = n; hero.side ^= 1;
    for (i = 0; i < 8; i++) { if (!foot[i].w) { best = i; break; } if (foot[i].at > foot[best].at) best = i; }
    v = mine_ * 5200 * volume() * loud[kind] * (0.82f + 0.28f * roll()) * (run ? 1.18f : 1); half = hero.side ? 0.06f : -0.06f; i = (int)RD32(AREA_MAP);
    foot[best].left = v * (1 + half); foot[best].right = v * (1 - half); foot[best].at = 0; foot[best].room = i == 220 || i == 244 ? 0.34f : i >= 216 && (i < 221 || i > 233) ? 0.22f : (i & ~3) == 196 ? 0.24f : 0; foot[best].w = take[kind][n];
}
int steps_his(int kind, int run) { if (!port_steps || kind <= NONE || kind >= MADE || !SDL_AtomicGet(&made)) return 0; sound_foot(kind, run, 0.8f); return 1; }        /* the other player's foot */
/* The game plays its one step every 28 blanks or so while he goes, whatever his feet do. 1: ours are heard instead. */
int steps_sound(void) {
    if (!port_steps || !nareas || !SDL_AtomicGet(&made) || (RD32(0x80071A00u + 108) & 0x100)) return 0;        /* he rides: those are not his feet */
    hero.asked = vblank_count; if (vblank_count - hero.heard < (vblank_count - hero.moved < 8 ? 34u : 18u)) return 1;
    return tread();         /* he sets off, or walks against a wall */
}
/* every vertical blank: in two of the eight pictures of his gait a foot comes down */
static void gait(void) {
    float x = (float)(s32)RD32(HERO), z = (float)(s32)RD32(HERO + 8); int pose = RD8(HERO + 357);
    if (x != hero.x || z != hero.z) { if (fabsf(x - hero.x) + fabsf(z - hero.z) < 400) { hero.moved = vblank_count; hero.dx = x - hero.x; hero.dz = z - hero.z;  hero.gone += hypotf(hero.dx, hero.dz); if (hero.gone >= 287) { hero.gone = 0; hero.left ^= 1; if (nareas && in_play() && !(RD32(0x80071A00u + 108) & 0x100)) mud_foot(x, (float)(s32)RD32(HERO + 4), z, hero.dx, hero.dz, hero.left); } }        /* as far apart as in the snow */ hero.x = x; hero.z = z; }
    if (pose != hero.pose) { hero.pose = pose; if (port_steps && (pose & 3) == DOWN && nareas && vblank_count - hero.asked < 32 && vblank_count - hero.moved < 6 && vblank_count - hero.heard > 9 && in_play()) tread(); }
}
void steps_mix(s16 *pcm, int frames) {
    static const int back[4] = { 1870, 3050, 4730, 7410 }; static const float weak[4] = { 0.62f, 0.45f, 0.30f, 0.18f }; int i, j, k; float master = spu_master(); gait();       /* bare walls give it back */
    for (k = 0; k < 8; k++) if (foot[k].w) for (i = 0; i < frames; i++) {
        int a = foot[k].at++, l, r; float s = a < LONG ? foot[k].w[a] : 0; if (a >= (foot[k].room > 0 ? LONG + 7410 : LONG)) { foot[k].w = 0; break; }
        if (foot[k].room > 0) for (j = 0; j < 4; j++) if (a >= back[j] && a - back[j] < LONG) s += foot[k].room * weak[j] * foot[k].w[a - back[j]];
        s *= master; l = pcm[i * 2] + (int)(s * foot[k].left); r = pcm[i * 2 + 1] + (int)(s * foot[k].right);
        pcm[i * 2] = (s16)(l > 32767 ? 32767 : l < -32768 ? -32768 : l); pcm[i * 2 + 1] = (s16)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
}

/* tests: the whole area from above into a file, the highest floor and the lowest */
#define CELL 32
typedef struct { float x, z; int w, h, pass; floor_t *top, *low; float hix, hiz; } sheet_t;
static void sheet_see(void *me, const float (*c)[3], const float (*uv)[2], int page, int clut, const u8 *rgb) {
    sheet_t *s = me; int i, j; float lx = fminf(c[0][0], fminf(c[1][0], c[2][0])), hx = fmaxf(c[0][0], fmaxf(c[1][0], c[2][0])), lz = fminf(c[0][2], fminf(c[1][2], c[2][2])), hz = fmaxf(c[0][2], fmaxf(c[1][2], c[2][2])); floor_t f;
    if (!s->pass) { s->x = fminf(s->x, lx); s->z = fminf(s->z, lz); s->hix = fmaxf(s->hix, hx); s->hiz = fmaxf(s->hiz, hz); return; }
    for (j = (int)((lz - s->z) / CELL); j < s->h && s->z + j * CELL <= hz; j++) for (i = (int)((lx - s->x) / CELL); i < s->w && s->x + i * CELL <= hx; i++) if (on_face(c, uv, page, clut, rgb, s->x + (i + 0.5f) * CELL, s->z + (j + 0.5f) * CELL, &f)) { floor_t *t = &s->top[j * s->w + i], *l = &s->low[j * s->w + i]; if (f.y < t->y) *t = f; if (f.y > l->y) *l = f; }
}
static void sheet(u32 tmd) {
    sheet_t s = { 1e9f, 1e9f, 0, 0, 0, 0, 0, -1e9f, -1e9f }; int i, k; FILE *o; char name[200];
    faces(tmd, sheet_see, &s); s.w = (int)((s.hix - s.x) / CELL) + 1; s.h = (int)((s.hiz - s.z) / CELL) + 1; if (s.w < 2 || s.w > 3000 || s.h > 3000) return;
    s.top = calloc((size_t)s.w * s.h, sizeof *s.top); s.low = calloc((size_t)s.w * s.h, sizeof *s.low); for (i = 0; i < s.w * s.h; i++) { s.top[i].y = 1e9f; s.low[i].y = -1e9f; } s.pass = 1; faces(tmd, sheet_see, &s);
    snprintf(name, sizeof name, "%s/floor_%03u.bin", getenv("HMBTN_STEPDUMP"), RD32(0x800A046Cu)); if ((o = fopen(name, "wb")) != 0) {
        fwrite(&s.w, 4, 1, o); fwrite(&s.h, 4, 1, o); fwrite(&s.x, 4, 1, o); fwrite(&s.z, 4, 1, o);
        for (k = 0; k < 2; k++) for (i = 0; i < s.w * s.h; i++) { const floor_t *f = k ? &s.low[i] : &s.top[i]; float y = f->y; s16 q[7]; int none = fabsf(y) > 1e8f; q[0] = none ? 32767 : (s16)y; q[1] = (s16)f->page; q[2] = (s16)f->clut; q[3] = (s16)(f->u | f->v << 8); q[4] = f->r | (none ? 0 : what(f, s.x + (i % s.w + 0.5f) * CELL, s.z + (i / s.w + 0.5f) * CELL)) << 8; q[5] = f->g; q[6] = f->b; fwrite(q, 2, 7, o); }
        fclose(o); rt_log("steps: floor of map %u written, %d x %d, place %d\n", RD32(0x800A046Cu), s.w, s.h, RD16(AREA_PLACE)); }
    free(s.top); free(s.low);
}

void steps_area(u32 tmd) {
    if (nareas < 4) area[nareas++] = tmd;
    { static int on = -1; static u32 last, since; if (on < 0) on = getenv("HMBTN_STEPDUMP") != 0; if (on) { if (last != tmd + RD32(0x800A046Cu)) { last = tmd + RD32(0x800A046Cu); since = vblank_count; } else if (since && vblank_count - since > 40) { since = 0; sheet(tmd); } } }
}
