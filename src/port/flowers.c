/* Wild flowers on the farm. Every kind is a small model made here, petal by
 * petal; the vertex shader bends its stem with the wind the grass and the tree
 * feel (wind.c), and the head swings after it. They stand in drifts of one kind,
 * with single ones between, always at the same places, and only well inside the
 * grass. Spring, summer and autumn each have their own; in winter
 * a few small groups that really bloom then stand in the snow (only with our snow). */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "dew.h"
#include "wet.h"
#include "flowers.h"
#include "wind.h"
#include "sun.h"
#include "snow.h"
#include "stones.h"
#include "weeds.h"
#include "apples.h"
#include "crops.h"
#include "seeds.h"
#include "cat.h"
extern float snow_top(float x, float z), snow_untouched(float x, float z);

int port_flowers = 1;
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */
#define PI 3.14159265f

/* ------------------------------------------------------------ the models */
/* A corner hangs on the stem at a height (at: 0 the ground, 1 the head), off it by p. */
typedef struct { float p[3], n[3], at, loose; u8 col[4]; } corner_t;       /* y up; col[3]: how much of the plant's own colour it takes; loose: flutters */
static corner_t *mesh; static int nmesh, meshcap;
typedef struct { float r, g, b, own; } paint_t;
enum { DAISY, TULIP, POPPY, BUTTERCUP, FORGET, LUPINE, ASTER, BELL, SNOWDROP, HELLEBORE, ACONITE, DANDELION, CLOCK, BLOWN, KINDS };
static struct { int first, count; float tall, give; } kind[KINDS] = {      /* length of the stem, how easily it bends */
    { 0, 0, 84, 0.62f }, { 0, 0, 92, 0.42f }, { 0, 0, 98, 0.72f }, { 0, 0, 72, 0.62f }, { 0, 0, 58, 0.50f }, { 0, 0, 128, 0.46f }, { 0, 0, 92, 0.58f }, { 0, 0, 96, 0.60f }, { 0, 0, 74, 0.50f }, { 0, 0, 58, 0.34f }, { 0, 0, 40, 0.34f }, { 0, 0, 62, 0.40f }, { 0, 0, 96, 0.50f }, { 0, 0, 92, 0.50f } };

static float head_tilt;             /* the head leans forward, to +x */
static void corner(float x, float y, float z, float nx, float ny, float nz, float at, float loose, paint_t c) {
    corner_t *q; float l = sqrtf(nx * nx + ny * ny + nz * nz), s = sinf(head_tilt), k = cosf(head_tilt);
    if (nmesh == meshcap) { meshcap = meshcap ? meshcap * 2 : 4096; mesh = (corner_t *)realloc(mesh, sizeof *mesh * meshcap); }
    q = &mesh[nmesh++]; if (l < 1e-6f) l = 1;
    nx /= l; ny /= l; nz /= l;
    q->p[0] = x * k + y * s; q->p[1] = y * k - x * s; q->p[2] = z;
    q->n[0] = nx * k + ny * s; q->n[1] = ny * k - nx * s; q->n[2] = nz;
    q->at = at; q->loose = loose;
    q->col[0] = (u8)(255 * fminf(c.r, 1)); q->col[1] = (u8)(255 * fminf(c.g, 1)); q->col[2] = (u8)(255 * fminf(c.b, 1)); q->col[3] = (u8)(255 * c.own);
}
static paint_t mixed(paint_t a, paint_t b, float t) { paint_t c = { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.own + (b.own - a.own) * t }; return c; }

/* A petal grows out of (cx, cy, cz), its way out turned by `turn`; it starts at the slope up0 and ends at up1. full: where it is widest. */
static void petal(float cx, float cy, float cz, float r0, float turn, float len, float wide, float up0, float up1, float full, float cup, int n, float at, float loose, paint_t in, paint_t out) {
    float r[9], y[9], e[9], w[9], c = cosf(turn), s = sinf(turn), pw = logf(0.5f) / logf(full); int i, k;
    r[0] = r0; y[0] = 0;
    for (i = 0; i <= n; i++) {
        float t = (float)i / n, q = 2 * powf(t, pw) - 1;
        e[i] = up0 + (up1 - up0) * t; w[i] = wide * 0.5f * powf(fmaxf(1 - q * q, 0), 0.5f); if (i == 0) w[i] = wide * 0.10f; if (i == n) w[i] = wide * 0.12f;
        if (i) { float m = (e[i] + e[i - 1]) / 2; r[i] = r[i - 1] + cosf(m) * len / n; y[i] = y[i - 1] + sinf(m) * len / n; }
    }
    for (i = 0; i < n; i++) for (k = 0; k < 2; k++) {
        static const int order[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }; int j;
        for (j = 0; j < 6; j++) {
            int a = i + order[j][0], side = k + order[j][1] - 1; float t = (float)a / n, z = side * w[a], lift = side ? cup * w[a] : 0;
            float nr = -sinf(e[a]), ny = cosf(e[a]), nz = -side * cup * 1.2f, pr = r[a] + nr * lift, py = y[a] + ny * lift; paint_t p = mixed(in, out, t);
            if (!side) { p.r *= 0.93f; p.g *= 0.93f; p.b *= 0.93f; }
            corner(cx + pr * c - z * s, cy + py, cz + pr * s + z * c, nr * c - nz * s, ny, nr * s + nz * c, at, loose * t, p);
        }
    }
}
static void dome(float cx, float cy, float cz, float r, float h, int n, float at, paint_t rim, paint_t top) {
    int i, j, k;
    for (i = 0; i < n; i++) for (j = 0; j < 2; j++) {
        float a[2] = { 2 * PI * i / n, 2 * PI * (i + 1) / n }, u[2] = { j * PI / 4, (j + 1) * PI / 4 };
        static const int order[6][2] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
        for (k = 0; k < 6; k++) { float q = a[order[k][0]], e = u[order[k][1]], c = cosf(e), s = sinf(e); corner(cx + r * c * cosf(q), cy + h * s, cz + r * c * sinf(q), c * cosf(q), s + 0.3f, c * sinf(q), at, 0, mixed(rim, top, s)); }
    }
}
static const paint_t stalk = { 0.26f, 0.50f, 0.17f, 0 }, stalk_low = { 0.16f, 0.34f, 0.12f, 0 }, leaf_a = { 0.17f, 0.40f, 0.15f, 0 }, leaf_b = { 0.38f, 0.64f, 0.26f, 0 };
static void stem(float thick, float to, int n) {
    int i, j, k; static const int order[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }; float keep = head_tilt;
    head_tilt = 0;
    for (i = 0; i < n; i++) for (j = 0; j < 3; j++) for (k = 0; k < 6; k++) {
        float t = to * (i + order[k][1]) / n, a = 2 * PI * (j + order[k][0]) / 3, r = thick * (1.15f - 0.3f * t);
        corner(r * cosf(a), 0, r * sinf(a), cosf(a), 0.2f, sinf(a), t, 0, mixed(stalk_low, stalk, t));
    }
    head_tilt = keep;
}
/* a leaf that rises along the stem, from at0 to at1, and away from it */
static void leaf(float turn, float at0, float at1, float away, float wide, int n) {
    int i, k, j; float c = cosf(turn), s = sinf(turn), keep = head_tilt; static const int order[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    head_tilt = 0;
    for (i = 0; i < n; i++) for (k = 0; k < 2; k++) for (j = 0; j < 6; j++) {
        int a = i + order[j][0], side = k + order[j][1] - 1; float t = (float)a / n, w = wide * 0.5f * sinf(PI * powf(t * 0.94f + 0.03f, 0.8f)), out = away * t * (0.6f + 0.4f * t) + (side ? w * 0.3f : 0), z = side * w, at = at0 + (at1 - at0) * sinf(t * 1.9f) / sinf(1.9f > PI / 2 ? PI / 2 : 1.9f);
        corner(out * c - z * s, 0, out * s + z * c, -0.7f * c + side * 0.3f * s, 0.8f, -0.7f * s - side * 0.3f * c, at, 0.5f * t, mixed(leaf_a, leaf_b, side ? t * 0.8f : t));
    }
    head_tilt = keep;
}

/* a second stem of the same plant: from (x, z) on the ground to (x1, z1) at the height `to` */
static void side_stem(float x, float z, float x1, float z1, float to, float thick, paint_t low, paint_t high) {
    int i, j, k; static const int order[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }; float keep = head_tilt;
    head_tilt = 0;
    for (i = 0; i < 4; i++) for (j = 0; j < 3; j++) for (k = 0; k < 6; k++) { float t = (i + order[k][1]) / 4.0f, a = 2 * PI * (j + order[k][0]) / 3; corner(x + (x1 - x) * t * t + thick * cosf(a), 0, z + (z1 - z) * t * t + thick * sinf(a), cosf(a), 0.2f, sinf(a), to * t, 0, mixed(low, high, t)); }
    head_tilt = keep;
}
static void make_kinds(void) {
    const paint_t own = { 1, 1, 1, 1 }, own_deep = { 0.72f, 0.70f, 0.74f, 1 }, own_soft = { 0.86f, 0.84f, 0.84f, 1 }, yolk = { 1.0f, 0.80f, 0.12f, 0 }, yolk_rim = { 0.86f, 0.52f, 0.05f, 0 }, black = { 0.10f, 0.06f, 0.09f, 0 }, green = { 0.45f, 0.62f, 0.25f, 0 };
    int k, i, j;
    for (k = 0; k < KINDS; k++) {
        kind[k].first = nmesh; head_tilt = 0;
        switch (k) {
        case DAISY:
            stem(2.0f, 1, 4); leaf(0.4f, 0.02f, 0.34f, 24, 11, 3); leaf(3.3f, 0.02f, 0.28f, 22, 10, 3); head_tilt = 0.42f;
            for (i = 0; i < 13; i++) petal(0, 0, 0, 5, 2 * PI * i / 13 + 0.05f * (i % 3), 22 + (i * 7 % 5) * 0.6f, 11, 0.22f, -0.12f - 0.05f * (i % 2), 0.62f, 0.16f, 3, 1, 1, own_deep, own);
            dome(0, 0.5f, 0, 8, 5.5f, 9, 1, yolk_rim, yolk); break;
        case ASTER:
            stem(2.0f, 1, 4); leaf(0.9f, 0.10f, 0.45f, 22, 9, 3); leaf(3.6f, 0.02f, 0.35f, 22, 9, 3); head_tilt = 0.40f;
            for (i = 0; i < 17; i++) petal(0, (i & 1) * 1.5f, 0, 5, 2 * PI * i / 17, (i & 1) ? 19 : 23, 8, 0.30f, -0.05f, 0.60f, 0.14f, 3, 1, 1, own_deep, own);
            dome(0, 1, 0, 7.5f, 5, 9, 1, yolk_rim, yolk); break;
        case TULIP:
            stem(2.6f, 1, 4); leaf(0.6f, 0.0f, 0.62f, 26, 19, 5); leaf(3.5f, 0.0f, 0.50f, 30, 20, 5); head_tilt = 0.16f;
            for (i = 0; i < 6; i++) petal(0, 0, 0, i & 1 ? 1.5f : 3, PI * i / 3, i & 1 ? 39 : 41, i & 1 ? 25 : 27, 0.25f, i & 1 ? 1.95f : 1.80f, 0.56f, 0.30f, 5, 1, 0.5f, own_soft, own);
            dome(0, 1, 0, 6, 9, 6, 1, green, yolk); break;
        case POPPY:
            stem(1.7f, 1, 5); leaf(1.2f, 0.02f, 0.26f, 26, 12, 3); leaf(4.2f, 0.02f, 0.22f, 24, 12, 3); head_tilt = 0.38f;
            for (i = 0; i < 5; i++) petal(0, (i & 1) * 1.5f, 0, 2, 2 * PI * i / 5, 28, 33, 0.75f, 0.05f, 0.66f, 0.16f, 4, 1, 1.2f, own_deep, own);
            for (i = 0; i < 5; i++) petal(0, 2.6f, 0, 2, 2 * PI * i / 5, 9, 9, 0.75f, 0.60f, 0.60f, 0.1f, 1, 1, 0, black, black);
            dome(0, 2, 0, 5.5f, 7, 7, 1, black, green); break;
        case BUTTERCUP:
            stem(1.5f, 1, 4); leaf(0.2f, 0.02f, 0.30f, 20, 12, 3); leaf(2.4f, 0.02f, 0.26f, 20, 12, 3); leaf(4.4f, 0.02f, 0.24f, 18, 11, 3); head_tilt = 0.36f;
            for (i = 0; i < 5; i++) petal(0, 0, 0, 2, 2 * PI * i / 5, 16, 16, 0.80f, 0.20f, 0.64f, 0.20f, 3, 1, 0.8f, own_deep, own);
            dome(0, 1.5f, 0, 4.5f, 4, 7, 1, yolk_rim, yolk); break;
        case FORGET: {      /* a low cushion of little stars */
            static const float at[9][4] = { { 0, 0, 0, 1 }, { 17, 3, -3, .90f }, { -15, 8, 0, .93f }, { 4, 17, -2, .94f }, { -3, -17, -4, .88f }, { 27, 17, -8, .74f }, { -27, -8, -7, .76f }, { 19, -19, -8, .72f }, { -16, 26, -9, .74f } };
            stem(1.6f, 1, 3); leaf(0.5f, 0.0f, 0.46f, 28, 13, 3); leaf(2.6f, 0.0f, 0.42f, 28, 13, 3); leaf(4.6f, 0.0f, 0.44f, 26, 13, 3);
            for (j = 0; j < 9; j++) {
                float x = at[j][0], z = at[j][1], y = at[j][2];
                head_tilt = 0.18f;
                for (i = 0; i < 5; i++) petal(x, y, z, 1.5f, 2 * PI * i / 5 + j, 10, 10.5f, 0.25f, 0.0f, 0.62f, 0.12f, 2, at[j][3], 0.4f, own, own);
                dome(x, y + 0.8f, z, 2.6f, 2, 5, at[j][3], yolk, yolk);
                head_tilt = 0; if (j) petal(0, 0, 0, 1, atan2f(z, x), hypotf(x, z), 2.6f, 0.1f, 0.1f, 0.5f, 0, 1, at[j][3] - 0.04f, 0, stalk, stalk);
            }
            break; }
        case LUPINE:        /* a tall candle, palest at the top */
            stem(2.3f, 1, 6); for (i = 0; i < 6; i++) leaf(1.05f * i, 0.04f + 0.03f * (i % 3), 0.34f + 0.05f * (i % 3), 27, 9, 3);
            for (j = 0; j < 10; j++) {
                float t = j / 9.0f, r = 17.0f - 11.5f * t; paint_t c = { 1 - 0.30f * (1 - t), 1 - 0.34f * (1 - t), 1 - 0.20f * (1 - t), 1 }, d = { c.r + 0.22f, c.g + 0.24f, c.b + 0.14f, 1 };
                for (i = 0; i < 7; i++) petal(0, 0, 0, 1.5f, 2 * PI * (i + (j & 1) * 0.5f) / 7, r, r * 0.86f, 0.65f, -0.35f, 0.62f, 0.30f, 2, 0.46f + 0.54f * t, 0.3f, c, d);
            }
            dome(0, 0, 0, 3, 7, 5, 1, green, own); break;
        case BELL:          /* bells hanging from an arched stem */
            stem(1.8f, 1, 5); leaf(0.3f, 0.0f, 0.52f, 28, 10, 4); leaf(2.5f, 0.0f, 0.46f, 30, 10, 4); leaf(4.5f, 0.0f, 0.48f, 26, 10, 4);
            for (j = 0; j < 6; j++) {
                float a = j * 2.4f, t = 0.60f + 0.075f * j, r = 13 - j * 0.9f, x = cosf(a) * r, z = sinf(a) * r;
                petal(0, 0, 0, 0.5f, a, r, 2.4f, 0.5f, -0.3f, 0.5f, 0, 2, t, 0, stalk, stalk);
                for (i = 0; i < 6; i++) petal(x, 3, z, 2.0f, 2 * PI * i / 6, 17, 8.5f, -0.75f, i % 2 ? -1.15f : -0.95f, 0.60f, 0.20f, 3, t, 0.4f, own_deep, own);
            }
            break;
        case SNOWDROP: {    /* a small clump: white drops hanging from bent stems */
            static const float at[5][5] = { { 0, 0, 3, 2, 1 }, { 5, 9, 15, 20, .86f }, { -5, -7, -17, -13, .92f }, { 5, -9, 18, -24, .74f }, { -6, 7, -14, 23, .70f } }; const paint_t low = { .42f, .58f, .34f, 0 }, high = { .40f, .62f, .30f, 0 }, white = { .97f, 1, .97f, 0 }, shade = { .80f, .88f, .86f, 0 }, mark = { .30f, .62f, .22f, 0 }, cap = { .36f, .60f, .24f, 0 };
            for (j = 0; j < 7; j++) leaf(0.9f * j + 0.3f, 0, 0.44f + 0.09f * (j * 3 % 4), 20 + (j * 5 % 3) * 5.0f, 7, 4);
            for (j = 0; j < 5; j++) {
                float x = at[j][2], z = at[j][3], t = at[j][4], a = j ? atan2f(z, x) : 0.4f, hx = x + cosf(a) * 9, hz = z + sinf(a) * 9;
                side_stem(at[j][0], at[j][1], x, z, t, 1.5f, low, high); petal(x, 0, z, 0, a, 10, 2.8f, 0.7f, -1.0f, 0.5f, 0, 3, t, 0, high, high);
                dome(hx, -3, hz, 3.2f, 4, 6, t, cap, cap);
                for (i = 0; i < 3; i++) petal(hx, -3, hz, 1.2f, a + 2 * PI * i / 3 + 0.5f, 23, 13, -0.62f, -1.35f, 0.62f, 0.32f, 4, t, 0.3f, shade, white);
                for (i = 0; i < 3; i++) petal(hx, -4, hz, 1.0f, a + 2 * PI * (i + 0.5f) / 3 + 0.5f, 12, 8, -1.05f, -1.35f, 0.62f, 0.2f, 2, t, 0, white, mark);
            }
            break; }
        case HELLEBORE: {   /* the Christmas rose: wide white cups with golden threads, over dark leaves like open hands */
            static const float at[4][4] = { { 6, 4, 1, 1 }, { 25, -22, .80f, .86f }, { -18, 24, .88f, .90f }, { 10, 34, .62f, .50f } }; const paint_t low = { .30f, .38f, .20f, 0 }, high = { .52f, .58f, .34f, 0 }, thread = { 1, .90f, .42f, 0 }, tip = { 1, .80f, .16f, 0 }, heart = { .62f, .76f, .34f, 0 }, dark = { .10f, .25f, .13f, 0 }, rim = { .19f, .40f, .21f, 0 };
            for (j = 0; j < 5; j++) for (i = -2; i <= 2; i++) { float a = 1.257f * j + 0.5f; petal(cosf(a) * 13, 0, sinf(a) * 13, 1, a + i * 0.52f, 34 - 4.0f * abs(i), 11, 0.16f, -0.30f, 0.58f, 0.16f, 3, 0.24f + 0.05f * (j % 3), 0.2f, dark, rim); }
            for (j = 0; j < 4; j++) {
                float x = at[j][0], z = at[j][1], t = at[j][2], k_ = at[j][3];
                side_stem(x * 0.15f, z * 0.15f, x, z, t, 2.0f, low, high); head_tilt = 0.46f;
                if (j == 3) { for (i = 0; i < 5; i++) petal(x, 0, z, 2, 2 * PI * i / 5, 17, 14, 0.3f, 1.9f, 0.55f, 0.3f, 3, t, 0.2f, own_soft, own); head_tilt = 0; continue; }     /* one still closed */
                for (i = 0; i < 5; i++) petal(x, (i & 1) * 1.2f, z, 2, 2 * PI * i / 5, 26 * k_, 27 * k_, 0.50f, 0.02f, 0.60f, 0.16f, 4, t, 0.6f, own_deep, own);
                for (i = 0; i < 14; i++) petal(x, 1.5f, z, 3, 2 * PI * i / 14, (i & 1 ? 9 : 11) * k_, 2.8f, 1.05f, 0.65f, 0.75f, 0, 2, t, 0.3f, thread, tip);
                dome(x, 1.5f, z, 4 * k_, 6 * k_, 6, t, heart, heart); head_tilt = 0;
            }
            break; }
        case ACONITE: {     /* winter aconite: golden cups, each on a green ruff */
            static const float at[5][4] = { { 0, 0, 1, 1 }, { 23, 14, .82f, .90f }, { -20, 18, .90f, .94f }, { 10, -25, .78f, .88f }, { -24, -14, .70f, .80f } }; const paint_t low = { .36f, .50f, .24f, 0 }, high = { .40f, .60f, .24f, 0 }, ruff = { .20f, .46f, .15f, 0 }, ruff_tip = { .40f, .68f, .26f, 0 };
            for (j = 0; j < 5; j++) {
                float x = at[j][0], z = at[j][1], t = at[j][2], k_ = at[j][3];
                side_stem(x * 0.6f, z * 0.6f, x, z, t, 1.8f, low, high); head_tilt = 0.34f;
                for (i = 0; i < 9; i++) petal(x, -1.5f, z, 2, 2 * PI * i / 9 + j, 19 * k_, 5.5f, 0.10f, -0.22f, 0.60f, 0.1f, 2, t, 0.3f, ruff, ruff_tip);
                for (i = 0; i < 6; i++) petal(x, (i & 1) * 0.8f, z, 1.5f, 2 * PI * i / 6 + j, 17 * k_, 14 * k_, 0.55f, 1.15f, 0.62f, 0.30f, 3, t, 0.3f, own_deep, own);
                dome(x, 2, z, 5 * k_, 5 * k_, 7, t, yolk_rim, yolk); head_tilt = 0;
            }
            break; }
        case DANDELION:     /* a full golden head, over leaves flat on the ground */
            stem(2.4f, 1, 4); for (i = 0; i < 6; i++) { float a = 2 * PI * i / 6 + 0.3f; for (j = -2; j <= 2; j++) petal(cosf(a) * (14 + 5 * abs(j)), 0, sinf(a) * (14 + 5 * abs(j)), 1, a + j * 0.55f, j ? 13 : 30, j ? 7 : 11, 0.30f, -0.20f, 0.6f, 0.1f, 2, 0.10f + 0.03f * (i % 3), 0.2f, leaf_a, leaf_b); }
            head_tilt = 0.30f;
            for (i = 0; i < 20; i++) petal(0, 0, 0, 3, 2 * PI * i / 20 + 0.05f * (i % 3), 20 + (i * 7 % 4), 6.5f, 0.20f, -0.10f, 0.70f, 0.10f, 2, 1, 0.8f, own_deep, own);
            for (i = 0; i < 16; i++) petal(0, 1.5f, 0, 2, 2 * PI * (i + 0.5f) / 16, 16, 5.5f, 0.62f, 0.25f, 0.70f, 0.10f, 2, 1, 0.5f, own_deep, own);
            for (i = 0; i < 10; i++) petal(0, 2.5f, 0, 1, 2 * PI * i / 10, 10, 5, 1.05f, 0.85f, 0.70f, 0.10f, 1, 1, 0.2f, yolk_rim, own);
            break;
        case CLOCK: case BLOWN: {       /* the ball of umbrellas; the wind has had half of the other one */
            const paint_t down = { .74f, .78f, .76f, 0 }, fluff = { 1, 1, 1, 0 }, thread = { .74f, .76f, .72f, 0 }, heart = { .50f, .44f, .32f, 0 }; const float R = 21;
            stem(2.2f, 1, 4); for (i = 0; i < 6; i++) { float a = 2 * PI * i / 6 + 0.7f; for (j = -2; j <= 2; j++) petal(cosf(a) * (14 + 5 * abs(j)), 0, sinf(a) * (14 + 5 * abs(j)), 1, a + j * 0.55f, j ? 13 : 30, j ? 7 : 11, 0.30f, -0.20f, 0.6f, 0.1f, 2, 0.10f + 0.03f * (i % 3), 0.2f, leaf_a, leaf_b); }
            dome(0, -3, 0, 5, 8, 7, 1, heart, heart);
            for (i = 0; i < 64; i++) {
                float y = 1 - 1.85f * (i + 0.5f) / 64, q = sqrtf(1 - y * y), a = i * 2.399963f, d[3] = { q * cosf(a), y, q * sinf(a) }, s[3], t[3], l, r = 6.8f; int e;
                if (k == BLOWN && d[0] + 0.35f * d[1] + 0.25f * sinf(i * 7.1f) > -0.05f) continue;
                s[0] = -d[2]; s[1] = 0; s[2] = d[0]; l = hypotf(s[0], s[2]) + 1e-4f; s[0] /= l; s[2] /= l; t[0] = d[1] * s[2]; t[1] = d[2] * s[0] - d[0] * s[2]; t[2] = -d[1] * s[0];
                for (e = 0; e < 3; e++) corner((e == 2 ? R : 3) * d[0] + (e - 0.5f) * (e < 2) * 1.6f * s[0], (e == 2 ? R : 3) * d[1], (e == 2 ? R : 3) * d[2] + (e - 0.5f) * (e < 2) * 1.6f * s[2], d[0], d[1], d[2], 1, 0, thread);
                for (j = 0; j < 7; j++) {       /* seven hairs, dished outwards */
                    float b = j * 2 * PI / 7 + i, c0 = cosf(b), s0 = sinf(b), c1 = cosf(b + 0.30f), s1 = sinf(b + 0.30f); const paint_t col = mixed(down, fluff, 0.5f + 0.5f * d[1]);
                    corner(R * d[0], R * d[1], R * d[2], d[0], d[1], d[2], 1, 0.3f, down);
                    corner((R + 2) * d[0] + r * (c0 * s[0] + s0 * t[0]), (R + 2) * d[1] + r * (c0 * s[1] + s0 * t[1]), (R + 2) * d[2] + r * (c0 * s[2] + s0 * t[2]), d[0], d[1], d[2], 1, 0.3f, col);
                    corner((R + 2) * d[0] + r * (c1 * s[0] + s1 * t[0]), (R + 2) * d[1] + r * (c1 * s[1] + s1 * t[1]), (R + 2) * d[2] + r * (c1 * s[2] + s1 * t[2]), d[0], d[1], d[2], 1, 0.3f, col);
                }
            }
            break; }
        }
        kind[k].count = nmesh - kind[k].first;
    }
}

/* ------------------------------------------------------------ where they stand */
typedef struct { float x, y, z, size; u8 col[4]; float turn, kind_; } plant_t;      /* col[3]: its own number, for all that differs */
static bed_t *bed; static int nbed, planted = -1;
static plant_t *plant, *seen; static int nplant, nwild, with_seeds = -1;      /* nwild: those without the dandelions */

static u32 rnd(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x3C6EF372u) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
static float part(u32 r, int k) { return ((r >> (k * 8)) & 255) / 255.0f; }

void flowers_ground(const bed_t *b, int n) {
    free(bed); bed = (bed_t *)malloc(sizeof *bed * (n ? n : 1)); if (!bed) { nbed = 0; return; }
    memcpy(bed, b, sizeof *bed * n); nbed = n; planted = -1;
}

typedef struct { int kind; float r, g, b; } sort_t;
int flowers_ready(void);
static const sort_t drifts[4][8] = {
    { { TULIP, .93f, .16f, .15f }, { TULIP, 1.0f, .90f, .20f }, { TULIP, .97f, .50f, .66f }, { FORGET, .46f, .66f, .98f }, { BELL, .50f, .44f, .93f }, { DAISY, 1.0f, .99f, .96f }, { BUTTERCUP, 1.0f, .86f, .10f }, { FORGET, .52f, .72f, 1.0f } },
    { { POPPY, .95f, .17f, .10f }, { LUPINE, .62f, .42f, .93f }, { DAISY, 1.0f, .99f, .96f }, { POPPY, .98f, .30f, .12f }, { LUPINE, .95f, .50f, .72f }, { BUTTERCUP, 1.0f, .86f, .10f }, { ASTER, .36f, .52f, .98f }, { DAISY, 1.0f, .99f, .96f } },
    { { ASTER, .66f, .42f, .90f }, { DAISY, 1.0f, .62f, .13f }, { ASTER, .88f, .40f, .66f }, { DAISY, .93f, .34f, .12f }, { ASTER, .56f, .44f, .94f }, { BUTTERCUP, 1.0f, .80f, .10f }, { DAISY, 1.0f, .80f, .20f }, { DAISY, 1.0f, .98f, .94f } },
    { { SNOWDROP, 1, 1, 1 }, { HELLEBORE, 1.0f, .97f, .94f }, { ACONITE, 1.0f, .84f, .10f }, { SNOWDROP, 1, 1, 1 }, { HELLEBORE, .97f, .74f, .80f }, { SNOWDROP, 1, 1, 1 }, { ACONITE, 1.0f, .84f, .10f }, { HELLEBORE, 1.0f, .97f, .94f } } };
static const sort_t singles[4][3] = {
    { { DAISY, 1.0f, .99f, .96f }, { BUTTERCUP, 1.0f, .86f, .10f }, { DAISY, 1.0f, .90f, .94f } },
    { { DAISY, 1.0f, .99f, .96f }, { BUTTERCUP, 1.0f, .86f, .10f }, { POPPY, .95f, .17f, .10f } },
    { { DAISY, 1.0f, .98f, .94f }, { ASTER, .66f, .42f, .90f }, { DAISY, 1.0f, .62f, .13f } },
    { { SNOWDROP, 1, 1, 1 }, { HELLEBORE, 1.0f, .97f, .94f }, { SNOWDROP, 1, 1, 1 } } };

#define DRIFT 1150.0f
static int snowed_in(float x, float z);
/* Dandelions, in small groups of their own; they come after all the others and move none of them. */
static void dandelions(int season, int *count) {
    static const float often[3] = { 0.40f, 0.28f, 0.16f }, white[3] = { 0.40f, 0.55f, 0.50f }; int i, j, a, b, n = *count, had = n; extern int tree_near(float x, float z, float r);
    nwild = n; if (!port_seeds || season > 2) return;
    for (i = 0; i < nbed; i++) {
        const bed_t *s = &bed[i]; u32 r = rnd((u32)(int)(s->x * 8) + 77u, (u32)(int)(s->z * 8)), m = rnd(r, 21), q = rnd(r, 22); int gx = (int)floorf(s->x / 1500.0f), gz = (int)floorf(s->z / 1500.0f), ok = (m >> 4 & 0xFFFF) < 65536 / 900; plant_t *p;
        for (b = -1; b <= 1 && !ok; b++) for (a = -1; a <= 1 && !ok; a++) {
            u32 d = rnd((u32)(gx + a) * 11u + (u32)season + 500u, (u32)(gz + b)); float dx, dz, R = 150 + 170 * part(d, 2); if (part(d, 3) > often[season]) continue;
            dx = s->x - (gx + a + 0.15f + 0.7f * part(d, 0)) * 1500; dz = s->z - (gz + b + 0.15f + 0.7f * part(d, 1)) * 1500; if (dx * dx + dz * dz < R * R && (r >> 8 & 0xFFFF) < 65536 * 0.026f) ok = 1;
        }
        if (!ok || tree_near(s->x, s->z, 150) || (on_farm() && s->x > -2450 && s->x < -1460 && s->z > 2600 && s->z < 3420)) continue;
        for (j = 0; j < n; j++) if (hypotf(plant[j].x - s->x, plant[j].z - s->z) < (j < had ? 46 : 74)) break;
        if (j < n || n >= nbed) continue;
        p = &plant[n++]; p->x = s->x; p->y = s->y + 1; p->z = s->z; p->size = 0.90f + 0.26f * part(q, 1); p->turn = part(q, 2) - 0.5f; p->kind_ = (float)(part(q, 0) > white[season] ? DANDELION : part(m, 1) < 0.72f ? CLOCK : BLOWN);
        p->col[0] = 255; p->col[1] = (u8)(204 + 18 * part(m, 0)); p->col[2] = 20; p->col[3] = (u8)(q >> 24);
    }
    *count = n;
}

static int by_kind(const void *a, const void *b) { return (int)((const plant_t *)a)->kind_ - (int)((const plant_t *)b)->kind_; }
static void sow(int season) {
    static u8 taken[4096]; Uint64 t0 = SDL_GetPerformanceCounter(); int i, a, b, n = 0; extern int tree_near(float x, float z, float r);
    planted = season; with_seeds = port_seeds; nplant = nwild = 0; free(plant); free(seen); plant = seen = 0;
    if (!nbed) return;
    plant = (plant_t *)malloc(sizeof *plant * nbed); seen = (plant_t *)malloc(sizeof *seen * nbed); if (!plant || !seen) { free(plant); free(seen); plant = seen = 0; return; }
    memset(taken, 0, sizeof taken);
    for (i = 0; i < nbed; i++) {
        const bed_t *s = &bed[i]; const sort_t *what = 0; u32 r = rnd((u32)(int)(s->x * 8), (u32)(int)(s->z * 8)), q = rnd(r, 5), m = rnd(r, 9); int gx = (int)floorf(s->x / DRIFT), gz = (int)floorf(s->z / DRIFT), hx = (int)floorf(s->x / (season == 3 ? 78 : 44)), hz = (int)floorf(s->z / (season == 3 ? 78 : 44)), clash = 0; float edge = 0;
        if (tree_near(s->x, s->z, 150)) continue;
        if (part(r, 2) < 0.26f) for (b = -1; b <= 1 && !what; b++) for (a = -1; a <= 1 && !what; a++) {
            u32 d = rnd((u32)(gx + a) * 7u + (u32)season, (u32)(gz + b)), e = rnd(d, 3); float cx = (gx + a + 0.15f + 0.7f * part(d, 0)) * DRIFT, cz = (gz + b + 0.15f + 0.7f * part(d, 1)) * DRIFT, R = season == 3 ? 170 + 120 * part(d, 2) : 210 + 260 * part(d, 2), k, turn = part(e, 1) * PI, ux = s->x - cx, uz = s->z - cz, px = ux * cosf(turn) + uz * sinf(turn), pz = (uz * cosf(turn) - ux * sinf(turn)) * (1.2f + part(e, 2));
            if (part(d, 3) > (season == 3 ? 0.42f : 0.80f)) continue;
            k = 1 - (px * px + pz * pz) / (R * R);
            if (k > 0 && part(r, 2) < 0.24f * k + 0.02f) { what = &drifts[season][e & 7]; edge = k; }
        }
        if (!what && (r >> 8 & 0xFFFF) < 65536 / (season == 3 ? 3500 : 150)) { what = &singles[season][q % 3]; edge = 0.6f; }
        if (!what || (season == 3 && !snowed_in(s->x, s->z))) continue;
        for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) if (taken[rnd((u32)(hx + a), (u32)(hz + b)) & 4095] == (u8)(1 + (rnd((u32)(hz + b), (u32)(hx + a)) & 127)) && (!a || !b || season == 3)) clash = 1;     /* no head inside another one */
        if (clash && (season == 3 || part(m, 3) > 0.25f)) continue;
        taken[rnd((u32)hx, (u32)hz) & 4095] = (u8)(1 + (rnd((u32)hz, (u32)hx) & 127));
        if (on_farm() && s->x > -2450 && s->x < -1460 && s->z > 2600 && s->z < 3420) continue;       /* the way into the dog's house stays free */
        {
            plant_t *p = &plant[n++]; float v = 0.93f + 0.14f * part(m, 0), w = 0.06f * (part(m, 1) - 0.5f);
            p->x = s->x; p->y = s->y + 1; p->z = s->z; p->size = (0.92f + 0.38f * part(q, 1)) * (0.86f + 0.16f * edge); p->kind_ = (float)what->kind; p->turn = part(q, 2) - 0.5f;
            p->col[0] = (u8)(255 * fminf(what->r * v + w, 1)); p->col[1] = (u8)(255 * fminf(fmaxf(what->g * v - w, 0), 1)); p->col[2] = (u8)(255 * fminf(fmaxf(what->b * v + w, 0), 1)); p->col[3] = (u8)(q >> 24);
        }
    }
    dandelions(season, &n); nplant = n; qsort(plant, n, sizeof *plant, by_kind);
    if (getenv("HMBTN_FLOWERLOG")) for (i = 0; i < n; i++) rt_log("flower: %d at %.0f,%.0f ground %.0f snow %.0f\n", (int)plant[i].kind_, plant[i].x, plant[i].z, plant[i].y + fmaxf(snow_top(plant[i].x, plant[i].z) - 5, 0), snow_top(plant[i].x, plant[i].z));
    rt_log("flowers: %d in season %d, %d of them dandelions, %d places, sown in %.1f ms\n", n, season, n - nwild, nbed, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
}

/* for the butterflies: the same bend the shader gives the stem */
int flowers_count(void) { return flowers_ready() ? nwild : 0; }
void flowers_head(int i, float q[3]);
int flowers_season(void) { return planted; }
/* for the seeds: the white clocks; they stand at the end of the list */
static int clock_first(void) { int i = nplant; while (i > nwild && (int)plant[i - 1].kind_ >= CLOCK) i--; return i; }
int flowers_clocks(void) { return nplant - clock_first(); }
void flowers_clock(int i, float q[3]) { flowers_head(clock_first() + i, q); q[1] += 5 * plant[clock_first() + i].size; }
void flowers_head(int i, float q[3]) {
    const plant_t *p = &plant[i]; int k = (int)p->kind_; float s = p->size, len = kind[k].tall * s, give = kind[k].give, own = p->col[3] / 255.0f, ph = own * 6.283f, gust = wind_at(p->x, p->z), t = (vblank_count % 1000000) / 60.0f, sx = -wind_dir[1], sz = wind_dir[0], dx = cosf(ph * 3.7f), dz = sinf(ph * 3.7f), f = own * 7.3f, beat = t * (2.5f + 1.3f * (f - floorf(f))) + ph, a = gust * give * 1.45f, b = 0.46f * gust * give, lx, lz, lean, arc;
    lx = dx * 0.13f + (wind_dir[0] + 0.22f * dx) * a + (wind_dir[0] * sinf(beat) + sx * 0.65f * sinf(beat * 0.77f + 1.3f)) * b; lz = dz * 0.13f + (wind_dir[1] + 0.22f * dz) * a + (wind_dir[1] * sinf(beat) + sz * 0.65f * sinf(beat * 0.77f + 1.3f)) * b;
    lean = hypotf(lx, lz) + 1e-4f; arc = 1.45f * tanhf(lean * 0.85f) + 1e-3f;
    q[0] = p->x + lx / lean * len * (1 - cosf(arc)) / arc; q[2] = p->z + lz / lean * len * (1 - cosf(arc)) / arc; q[1] = p->y - len * sinf(arc) / arc - 5 * s;
}

/* winter: they stand on the open field too, so not where something lies or where he worked the soil */
static int in_the_way(float x, float z) {
    int c = (int)floorf((x + 4400) / 400), q = (int)floorf((1600 - z) / 400);
    if (on_farm() && c >= 0 && q >= 0 && c < 45 && q < 25 && RD16(0x80071DFCu + (u32)(q * 45 + c) * 8) != 0x167) return 1;
    return stones_at(x, z, 200) || weeds_at(x, z, 170) || crops_at(x, z, 170) || apples_at(x, z, 120);
}
static int snowed_in(float x, float z) { int i; for (i = 0; i < 5; i++) if (snow_untouched(x + (i == 1 ? 60 : i == 2 ? -60 : 0), z + (i == 3 ? 60 : i == 4 ? -60 : 0)) < 14) return 0; return 1; }

/* ------------------------------------------------------------ drawing */
static GLuint prog, vao, vbo, ibo;
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec2 at; layout(location=3) in vec4 col;\n"
"layout(location=4) in vec4 root; layout(location=5) in vec4 own; layout(location=6) in float yaw;\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_sunny; uniform vec2 u_stem; uniform float u_face, u_wet, u_snowy; uniform vec4 u_shadow[24]; uniform int u_shadows;\n"     /* u_stem: length, how easily it bends */
TREE_SHADOW_GLSL WIND_GLSL SUN_GLSL
"out vec3 f_col;\n"
"void main() {\n"
"  float s = root.w, len = u_stem.x * s, ph = own.a * 6.283, gust = wind_at(root.xz), t = u_wind.w;\n"
/* a stem gives way to the gust and swings back past where it stood; heavier heads swing slower than the grass */
"  vec2 side = vec2(-u_wind.y, u_wind.x), dir = vec2(cos(ph * 3.7), sin(ph * 3.7)); float beat = t * (2.5 + 1.3 * fract(own.a * 7.3)) + ph;\n"
"  vec2 l = dir * 0.13 + (u_wind.xy + 0.22 * dir) * gust * u_stem.y * 1.45 + (u_wind.xy * sin(beat) + side * 0.65 * sin(beat * 0.77 + 1.3)) * 0.46 * gust * u_stem.y;\n"
"  float lean = length(l) + 1e-4; dir = l / lean; float arc = 1.45 * tanh(lean * 0.85) + 1e-3, bend = arc * at.x, k = at.x > 0.9 ? 0.13 * gust * sin(beat * 1.9 + 0.8) : 0.0;\n"
"  float c = cos(yaw * 2.6 + u_face), z = sin(yaw * 2.6 + u_face), cb = cos(bend + k), sb = sin(bend + k);\n"
"  vec3 q = pos + nrm * at.y * gust * 1.3 * sin(t * 12.0 + ph * 3.0 + pos.x * 0.31 + pos.z * 0.23);\n"
"  q = vec3(q.x * c - q.z * z, q.y, q.x * z + q.z * c) * s; vec3 n = vec3(nrm.x * c - nrm.z * z, nrm.y, nrm.x * z + nrm.z * c);\n"
"  float a = dot(q.xz, dir), b = dot(n.xz, dir);\n"
"  q = vec3(q.xz + dir * (a * cb + q.y * sb - a), q.y * cb - a * sb).xzy; n = vec3(n.xz + dir * (b * cb + n.y * sb - b), n.y * cb - b * sb).xzy;\n"
"  vec3 p = root.xyz + vec3(q.x, -q.y, q.z); p.xz += dir * (len * (1.0 - cos(bend)) / arc); p.y -= len * sin(bend) / arc;\n"
"  vec3 v = u_r * p + u_t; vec2 o = u_p.xy * v.z + v.xy * u_p.z; gl_Position = vec4(o / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  vec3 foot = root.xyz + vec3(0.0, -30.0, 0.0), g = u_r * root.xyz + u_t; vec2 fs = u_p.xy + g.xy * u_p.z / g.z; float dark = 0.0;\n"
"  for (int i = 0; i < u_shadows; i++) dark = max(dark, 1.0 - smoothstep(0.55, 1.0, length((fs - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  vec3 light = (1.0 - 0.4 * dark) * (u_sunk.x > 0.5 ? mix(u_lit, u_dark, max(sun_shadow(foot, vec3(0.0), ph, 5), sun_cards(foot, ph, 5))) : mix(vec3(1.0), vec3(0.58, 0.61, 0.70), tree_shadow(root.xyz)));\n"
/* thin petals: light also comes through from behind */
"  vec3 up = vec3(n.x, -n.y, n.z); float d = dot(up, normalize(u_sunny)), form = 0.88 + 0.22 * max(d, 0.0) + 0.10 * max(-d, 0.0) + 0.07 * n.y;\n"
"  vec3 paint = col.rgb * mix(vec3(1.0), own.rgb, col.a);\n"
"  form *= mix(mix(mix(0.55, 0.85, u_snowy), 1.0, smoothstep(0.0, 0.7, at.x)), 1.0, col.a);\n"                        /* deep in the grass it is darker */
"  f_col = paint * light * form * mix(vec3(1.0), vec3(0.86, 0.91, 0.92), u_wet);\n"
"  f_col += u_wet * vec3(0.16, 0.18, 0.20) * smoothstep(0.75, 1.0, fract(own.a * 13.0 + pos.x * 0.37 + pos.z * 0.61)) * col.a;\n"       /* drops on the petals */
"}\n";
static const char *FS = "#version 450 core\nin vec3 f_col; out vec4 o; void main() { o = vec4(min(f_col, vec3(1.0)), 0.0); }\n";

static int init(void) {
    static int done; int i;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "flowers"); if (!prog) return 0;
    make_kinds();
    gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *mesh * nmesh, mesh, GL_STATIC_DRAW);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof *mesh, (void *)offsetof(corner_t, p)); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof *mesh, (void *)offsetof(corner_t, n));
    gl.VertexAttribPointer(2, 2, GL_FLOAT, 0, sizeof *mesh, (void *)offsetof(corner_t, at)); gl.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, sizeof *mesh, (void *)offsetof(corner_t, col));
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    gl.VertexAttribPointer(4, 4, GL_FLOAT, 0, sizeof *plant, (void *)offsetof(plant_t, x)); gl.VertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, 1, sizeof *plant, (void *)offsetof(plant_t, col)); gl.VertexAttribPointer(6, 1, GL_FLOAT, 0, sizeof *plant, (void *)offsetof(plant_t, turn));
    for (i = 0; i < 7; i++) { gl.EnableVertexAttribArray(i); if (i > 3) gl.VertexAttribDivisor(i, 1); }
    rt_log("flowers: %d kinds, %d triangles\n", KINDS, nmesh / 3);
    done = 1; return 1;
}

int flowers_ready(void) {
    int s = RD16(SEASON) & 3; static int test = -2;
    if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;     /* tests: the flowers of another season */
    if (test >= 0) s = test;
    if (!gpu_gl || !port_flowers || !outdoors() || (s == 3 && !snow_ready())) return 0;
    if (planted != s || with_seeds != port_seeds) sow(s);
    return init();
}

void flowers_draw(const view_t *v, int sunny, int trees, int rain) {
    int i, j, k, n = 0, first[KINDS + 1], nbox; const float *sd = sun_dir, (*box)[4];
    if (!nplant) return;
    nbox = sun_things(v, &box); float bowl_[2]; const int bowl = cat_bowl(bowl_);
    for (i = k = 0; k < KINDS; k++) {           /* only what is in the picture */
        first[k] = n;
        for (; i < nplant && (int)plant[i].kind_ == k; i++) {
            const plant_t *p = &plant[i]; float z = v->m[6] * p->x + v->m[7] * p->y + v->m[8] * p->z + v->t[2], x, y;
            if (z < v->h * 0.5f) continue;
            x = v->ox + (v->m[0] * p->x + v->m[1] * p->y + v->m[2] * p->z + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p->x + v->m[4] * p->y + v->m[5] * p->z + v->t[1]) * v->h / z;
            for (j = 0; j < nbox; j++) if (p->x > box[j][0] - 45 && p->x < box[j][2] + 45 && p->z > box[j][1] - 45 && p->z < box[j][3] + 45) break;
            if (j < nbox) continue;         /* the crate, the dog's house: none grow through them */
            if (x > v->x1 - 20 && x < v->x2 + 20 && y > v->y1 - 6 && y < v->y2 + 24 && !(planted == 3 && in_the_way(p->x, p->z)) && !(bowl && hypotf(p->x - bowl_[0], p->z - bowl_[1]) < 125)) { seen[n] = *p; if (planted == 3) seen[n].y -= fmaxf(snow_top(p->x, p->z) - 5, 0); n++; }
        }
    }
    first[KINDS] = n;
    if (!n) return;
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *seen * n, seen, GL_STREAM_DRAW);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s);
    gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1); gl.Disable(GL_BLEND);
    gl.UseProgram(prog); gl.BindVertexArray(vao);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(gl.GetUniformLocation(prog, "u_trees"), 0);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), sd[0], sd[1], sd[2]);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform1f(gl.GetUniformLocation(prog, "u_face"), atan2f(-v->m[8], -v->m[6])); gl.Uniform1f(gl.GetUniformLocation(prog, "u_wet"), rain ? 1.0f : fmaxf(wet_plants(), dew_plants())); gl.Uniform1f(gl.GetUniformLocation(prog, "u_snowy"), planted == 3 ? 1.0f : 0.0f);
    gl.Uniform1i(gl.GetUniformLocation(prog, "u_shadows"), glr_nshadow); if (glr_nshadow) gl.Uniform4fv(gl.GetUniformLocation(prog, "u_shadow"), glr_nshadow, glr_shadow[0]);
    wind_uniforms(prog);
    for (k = 0; k < KINDS; k++) if (first[k + 1] > first[k]) {
        gl.Uniform2f(gl.GetUniformLocation(prog, "u_stem"), kind[k].tall, kind[k].give);
        gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, kind[k].first, kind[k].count, first[k + 1] - first[k], first[k]);
    }
}
