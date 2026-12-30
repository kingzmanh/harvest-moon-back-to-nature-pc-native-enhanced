/* Butterflies and birds on the farm.
 *
 * Butterflies flutter from flower to flower: they look for a real head (flowers.c),
 * sit on it while the wind sways it, open and close their wings, and are off again.
 * Birds come in small flocks: they peck on the open ground, hop, look about, fly up
 * when somebody comes near, and land on the branches of a tree (tree.c), where the
 * leaves hide them and shake for a moment. At night and in the rain they stay there.
 * Every flock has a part of the map that is its own and goes about there, wherever the
 * player is; only now and then one comes down near him.
 *
 * Both are small models made here. The processor bends them, the card paints them:
 * the shader knows from a corner's place on the animal which feather it is. */
#include <math.h>
#include "tracks.h"
#include "amount.h"
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "wings.h"
#include "mirror.h"
#include "gulls.h"
#include "critters.h"
#include "weeds.h"
#include "water.h"
#include "hotspring.h"
#include "crops.h"
#include "stones.h"
#include "apples.h"
#include "wild.h"
#include "wind.h"
#include "sun.h"
#include "rain.h"
#include "snow.h"
#include "flats.h"

int port_butterflies = 1, port_birds = 1;
#define WEATHER  0x8007AD00u        /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard */
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */
#define HOUR     0x80070CF8u
#define MINUTE   0x80070CFAu
#define HERO     0x80071B00u        /* where the player stands: x, y, z */
#define PI 3.14159265f
#define DT (1 / 60.0f)

static u32 seed = 0x1234567;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float turn_to(float a, float b, float most) { float d = fmodf(b - a + 9 * PI, 2 * PI) - PI; return a + clampf(d, -most, most); }

/* ------------------------------------------------------------ the ground */
static struct { int w, h; float x, z, step, *y; u8 *kind; } land;    /* kind: 1 bare and level, 2 grass, 0 nowhere to land */
static int land_new; int wings_land(void) { return land_new; }
void wings_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall) {
    int i, j, a, b;
    free(land.y); free(land.kind);
    land_new++;
    land.w = w; land.h = h; land.x = x; land.z = z; land.step = step; land.y = malloc(sizeof(float) * w * h); land.kind = calloc((size_t)w * h, 1);
    if (!land.y || !land.kind) { land.w = land.h = 0; return; }
    memcpy(land.y, height, sizeof(float) * w * h);
    for (j = 4; j < h - 4; j++) for (i = 4; i < w - 4; i++) {
        const u8 *q = kind + (j * w + i) * 4; int ok = q[3] && !q[1] && (on_mountain() || fabsf(height[j * w + i]) < 40);
        for (b = -4; ok && b <= 4; b++) for (a = -4; ok && a <= 4; a++) { int c = (j + b) * w + i + a; if (wall[c] || !kind[c * 4 + 3] || kind[c * 4 + 1] || fabsf(height[c] - height[j * w + i]) > 25) ok = 0; }
        if (ok) land.kind[j * w + i] = q[2] ? 2 : 1;
    }
}
static int cell(float x, float z) { int i = (int)floorf((x - land.x) / land.step), j = (int)floorf((z - land.z) / land.step); return land.w && i >= 0 && j >= 0 && i < land.w && j < land.h ? j * land.w + i : -1; }
static float top_at(float x, float z) { int c = cell(x, z); return c < 0 ? 0 : land.y[c]; }      /* the highest thing there; y grows downwards */
static float floor_at(float x, float z) { return top_at(x, z) - (snow_ready() ? snow_top(x, z) : 0); }

/* ------------------------------------------------------------ the models */
typedef struct { float p[3], n[3], q[4]; int group; } rest_t;        /* x forward, y up, z to its right; q: what the shader paints by, and which part it is */
typedef struct { float p[3], n[3], q[4], own[4]; } corner_t;         /* in the world; own: kind, its own number, how dark, - */
enum { BODY, WING, FOLDED, TAIL, LEG };                              /* what moves how */
enum { P_BODY = 1, P_WING, P_FOLDED, P_TAIL, P_PLAIN, P_FORE = 10, P_HIND, P_FUR };       /* what is painted how */
static rest_t *mesh; static int nmesh, meshcap, bird_n, fly_first, fly_n, bird_ix, fly_ix; static u16 *corners;
static corner_t *out; static int nout, outcap; static struct { int at, bird; } drawn[512]; static int ndrawn;

static void rest(float x, float y, float z, float nx, float ny, float nz, float a, float b, float c, int paint, int group) {
    rest_t *r; float l = sqrtf(nx * nx + ny * ny + nz * nz);
    if (nmesh == meshcap) { meshcap = meshcap ? meshcap * 2 : 4096; mesh = realloc(mesh, sizeof *mesh * meshcap); }
    if (l < 1e-6f) l = 1;
    r = &mesh[nmesh++]; r->p[0] = x; r->p[1] = y; r->p[2] = z; r->n[0] = nx / l; r->n[1] = ny / l; r->n[2] = nz / l; r->q[0] = a; r->q[1] = b; r->q[2] = c; r->q[3] = (float)paint; r->group = group;
}
static const int quad[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };

/* the bird from the beak to the tail: x, middle, half height, half width */
static const float ring[][4] = {
    { .505f, .170f, .010f, .010f }, { .490f, .172f, .062f, .058f }, { .462f, .178f, .104f, .098f }, { .415f, .184f, .136f, .128f }, { .355f, .180f, .150f, .141f }, { .290f, .158f, .150f, .142f }, { .225f, .122f, .152f, .148f },
    { .150f, .075f, .172f, .168f }, { .060f, .036f, .192f, .187f }, { -.040f, .015f, .197f, .190f }, { -.140f, .012f, .182f, .172f }, { -.235f, .028f, .146f, .138f }, { -.320f, .048f, .099f, .096f }, { -.390f, .060f, .060f, .062f }, { -.440f, .064f, .022f, .034f } };
#define RINGS (int)(sizeof ring / sizeof ring[0])
static void body_at(float x, float *y, float *h, float *w) {
    int i = 0; float t;
    while (i < RINGS - 2 && x < ring[i + 1][0]) i++;
    t = clampf((x - ring[i][0]) / (ring[i + 1][0] - ring[i][0]), 0, 1);
    *y = ring[i][1] + (ring[i + 1][1] - ring[i][1]) * t; *h = ring[i][2] + (ring[i + 1][2] - ring[i][2]) * t; *w = ring[i][3] + (ring[i + 1][3] - ring[i][3]) * t;
}
static void on_body(float x, float a, float out_, float p[3], float n[3]) {       /* a: 0 the back, pi the belly */
    float y, h, w, y2, h2, w2, s; body_at(x, &y, &h, &w); body_at(x - 0.02f, &y2, &h2, &w2);
    s = ((h - h2) + (w - w2)) / 2 / 0.02f;                      /* it gets thinner */
    p[0] = x; p[1] = y + (h + out_) * cosf(a); p[2] = (w + out_) * sinf(a);
    n[0] = -s; n[1] = cosf(a) - (y - y2) / 0.02f * 0; n[2] = sinf(a);
}
static void stick(float x0, float y0, float z0, float x1, float y1, float z1, float r, float shade, int group) {
    int i, k; for (i = 0; i < 3; i++) for (k = 0; k < 6; k++) { float a = 2 * PI * (i + quad[k][0]) / 3, t = (float)quad[k][1], s = r * sinf(a), c = r * cosf(a); rest(x0 + (x1 - x0) * t + c, y0 + (y1 - y0) * t + (fabsf(y1 - y0) < 0.02f ? s : 0), z0 + (z1 - z0) * t + (fabsf(y1 - y0) < 0.02f ? 0 : s), c, 0.3f, s, 0, shade, t, P_PLAIN, group); }
}
static void make_bird(void) {
    /* a wing spread out: front and back edge at each step outwards */
    static const float span[9][3] = { { 0, .10f, -.20f }, { .08f, .125f, -.23f }, { .17f, .145f, -.24f }, { .26f, .15f, -.235f }, { .35f, .135f, -.235f }, { .44f, .10f, -.23f }, { .53f, .04f, -.225f }, { .60f, -.045f, -.215f }, { .655f, -.15f, -.185f } };
    int i, j, k, s;
    for (i = 0; i < RINGS - 1; i++) for (j = 0; j < 14; j++) for (k = 0; k < 6; k++) {
        float p[3], n[3], a = 2 * PI * (j + quad[k][1]) / 14; const float *r = ring[i + quad[k][0]]; on_body(r[0], a, 0, p, n);
        rest(p[0], p[1], p[2], n[0], n[1], n[2], p[0], cosf(a), sinf(a), P_BODY, BODY);
    }
    for (j = 0; j < 8; j++) for (i = 0; i < 2; i++) for (k = 0; k < 6; k++) {      /* the beak: a short cone, dark at the tip */
        float t = (i + quad[k][0]) / 2.0f, a = 2 * PI * (j + quad[k][1]) / 8, r = 0.034f * powf(1 - t, 0.8f); rest(.485f + .115f * t, .165f - .022f * t * t + r * cosf(a), r * 0.85f * sinf(a), 0.25f, cosf(a), sinf(a), 1, cosf(a), t, P_PLAIN, BODY);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 3; i++) for (j = 0; j < 9; j++) for (k = 0; k < 6; k++) {       /* an eye */
        float e = (i + quad[k][0]) / 3.0f * PI / 2, a = 2 * PI * (j + quad[k][1]) / 9, r = 0.027f, p[3], n[3]; on_body(.425f, s * 1.32f, -0.004f, p, n);
        rest(p[0] + r * sinf(e) * cosf(a), p[1] + r * sinf(e) * sinf(a), p[2] + s * r * 0.75f * cosf(e), sinf(e) * cosf(a), sinf(e) * sinf(a), s * cosf(e), 2, 0, 0, P_PLAIN, BODY);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 8; i++) for (j = 0; j < 4; j++) for (k = 0; k < 6; k++) {
        const float *w = span[i + quad[k][0]]; float t = (j + quad[k][1]) / 4.0f; rest(w[1] + (w[2] - w[1]) * t, 0.012f * sinf(PI * t), s * w[0], 0.25f * (0.5f - t), 1, 0, w[0] / .655f, t, 0, P_WING, WING);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 10; i++) for (j = 0; j < 5; j++) for (k = 0; k < 6; k++) {       /* folded against its side; the tips cross over the tail */
        float t = (i + quad[k][0]) / 10.0f, v = (j + quad[k][1]) / 5.0f, x = .165f - .70f * t, wide = sinf(PI * powf(t * 0.93f + 0.05f, 0.62f)), mid = 1.12f - 0.52f * t, a = mid + (v - 0.5f) * 1.38f * wide, p[3], n[3], bx = x < -.30f ? -.30f : x;
        on_body(bx, a, 0.016f + 0.018f * sinf(PI * v) * wide, p, n); if (x < bx) { float g = (bx - x) / .235f; p[0] = x; p[1] = p[1] * (1 - 0.25f * g) + .012f * g; p[2] *= 1 - 0.62f * g; }
        rest(p[0], p[1], s * p[2], n[0], n[1] + 0.35f * (0.5f - v), s * n[2], t, v, 0, P_FOLDED, FOLDED);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 5; i++) for (j = 0; j < 3; j++) for (k = 0; k < 6; k++) {
        float t = (i + quad[k][0]) / 5.0f, v = (j + quad[k][1]) / 3.0f; rest(-.36f - .43f * t + 0.03f * v * t, .072f - .010f * v - .03f * t, s * v * (.045f + .035f * t), -0.1f, 1, s * 0.3f * v, t, v, 0, P_TAIL, TAIL);
    }
    for (s = -1; s <= 1; s += 2) {      /* legs: x, z of the foot; y 1 is the hip */
        stick(-.02f, 1, s * .060f, .005f, 0.02f, s * .068f, .0095f, 0, LEG);
        stick(.005f, .010f, s * .068f, .085f, .006f, s * .068f, .008f, 0, LEG); stick(.005f, .010f, s * .068f, .070f, .006f, s * .108f, .008f, 0, LEG); stick(.005f, .010f, s * .068f, .070f, .006f, s * .030f, .008f, 0, LEG); stick(.005f, .010f, s * .068f, -.050f, .006f, s * .068f, .008f, 0, LEG);
    }
    bird_n = nmesh;
}
static void make_fly(void) {
    static const float fore[][2] = { { .06f, .02f }, { .22f, .20f }, { .38f, .42f }, { .52f, .66f }, { .60f, .86f }, { .585f, .97f }, { .48f, 1.0f }, { .33f, .95f }, { .19f, .87f }, { .07f, .77f }, { .00f, .62f }, { -.03f, .42f }, { -.04f, .20f }, { -.03f, .02f } };
    static const float hind[][2] = { { -.01f, .02f }, { .03f, .22f }, { .035f, .44f }, { .00f, .62f }, { -.10f, .74f }, { -.24f, .775f }, { -.38f, .73f }, { -.50f, .62f }, { -.575f, .48f }, { -.585f, .34f }, { -.53f, .21f }, { -.42f, .11f }, { -.26f, .05f }, { -.10f, .02f } };
    static const float bug[7][3] = { { .30f, .00f, .012f }, { .25f, .004f, .042f }, { .17f, .006f, .036f }, { .06f, .012f, .058f }, { -.08f, .004f, .044f }, { -.28f, -.010f, .034f }, { -.42f, -.022f, .006f } };
    int w, s, i, j, k; fly_first = nmesh;
    for (w = 0; w < 2; w++) for (s = -1; s <= 1; s += 2) for (i = 0; i < 14; i++) for (j = 0; j < 4; j++) for (k = 0; k < 6; k++) {       /* rings around a middle, the outermost is the edge */
        const float (*o)[2] = w ? hind : fore; int a = (i + quad[k][0]) % 14; float t = (j + quad[k][1]) / 4.0f, cx = w ? -.24f : .22f, cz = w ? .38f : .58f, x, z; t = 1 - (1 - t) * (1 - t) * 0.6f - (1 - t) * 0.4f;
        x = cx + (o[a][0] - cx) * t; z = cz + (o[a][1] - cz) * t; rest(x, (w ? -.004f : .004f), s * z, 0, 1, 0, x, z, 1 - t, w ? P_HIND : P_FORE, WING);
    }
    for (i = 0; i < 6; i++) for (j = 0; j < 7; j++) for (k = 0; k < 6; k++) { const float *b = bug[i + quad[k][0]]; float a = 2 * PI * (j + quad[k][1]) / 7; rest(b[0], b[1] + b[2] * cosf(a), b[2] * sinf(a), 0, cosf(a), sinf(a), b[0], cosf(a), 0, P_FUR, BODY); }
    for (s = -1; s <= 1; s += 2) for (k = 0; k < 3; k++) rest(k == 1 ? .56f : .27f, k == 1 ? .10f : .02f, s * (k == 1 ? .17f : k ? .030f : .012f), 0, 1, 0, .3f, 0, 0, P_FUR, BODY);
    fly_n = nmesh - fly_first;
}

/* corners that several triangles share are worked out once: `from` .. nmesh becomes a list without doubles */
static int share(int from, u16 *ix) {
    int i, j, n = from; for (i = from; i < nmesh; i++) { for (j = n - 1; j >= from; j--) if (!memcmp(&mesh[j], &mesh[i], sizeof *mesh)) break; if (j < from) { j = n++; mesh[j] = mesh[i]; } ix[i - from] = (u16)(j - from); }
    return n - from;
}

/* ------------------------------------------------------------ the eye that sees them */
static view_t eye; static int have_eye;
static int in_view(const float *p, float pad) {
    float x, y, z; const view_t *v = &eye; if (!have_eye) return 0;
    z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2]; if (z < v->h * 0.5f) return 0;
    x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z;
    return x > v->x1 - pad && x < v->x2 + pad && y > v->y1 - pad && y < v->y2 + pad;
}
static float hero[3], hero_speed; static int minutes, season, bad, young; static u32 last_f, last_b; MIRROR_MEN
static int hidden_view(const float *p, float pad);     /* young: seconds * 60 since the farm came up */

static int hidden_view(const float *p, float pad) { return in_view(p, pad) || he_sees(p[0], p[2]); }        /* one of the two would see it */
/* ------------------------------------------------------------ butterflies */
#define THIN 2.5e6f
#define FLIES 320                   /* on the largest maps; each keeps to the flowers round its home and minds nobody */
typedef struct { int alive, sits, goal, kind; float p[3], v[3], wish[3], face, wait, beat, wing, was, size, own, jolt, chase, tilt, home[2]; } fly_t;
static fly_t fly[FLIES]; static int nflies; static u32 led;
int link_him(float *p, int *facing); static float him[3]; static int him_here;
int wings_tell(void *to, int most) { int n = nflies * (int)sizeof *fly; if (!port_butterflies || n > most) return 0; memcpy(to, fly, (size_t)n); return n; }
static void flies_ok(void) { static const span_t s[] = { { 0, 1 }, { 0, 1 }, { -1, 1 << 30 }, { 0, 6 } }; int i, n = flowers_count(); if (!mirror_new) return; nflies = guard_int(nflies, 0, FLIES); guard_list(fly, sizeof *fly, FLIES, s, 4); for (i = 0; i < FLIES; i++) if (fly[i].goal >= n) { fly[i].goal = -1; fly[i].sits = 0; } }
void wings_hear(const void *from, int n) { if (n % (int)sizeof *fly || n > (int)sizeof fly) return; nflies = n / (int)sizeof *fly; memcpy(fly, from, (size_t)n); mirror_new = 1; flies_ok(); led = vblank_count | 1; }
static const u8 fly_kinds[3][6] = { { 0, 1, 2, 0, 3, 1 }, { 3, 4, 2, 6, 0, 3 }, { 5, 3, 6, 0, 5, 1 } };       /* white, brimstone, blue, orange, swallowtail, admiral, peacock */

static int flower_near(const float *p, float from, float to, int hidden) {
    int i, n = flowers_count(), best = -1; float d, bd = 1e9f, q[3];
    for (i = 0; n && i < 120; i++) { int k = (int)(rnd() * n), j; flowers_head(k, q); d = hypotf(q[0] - p[0], q[2] - p[2]); if (d < from || d > to || (hidden && hidden_view(q, 8)) || hypotf(q[0] - hero[0], q[2] - hero[2]) < 260) continue; for (j = 0; j < FLIES && fly[j].goal != k; j++) {} if (j < FLIES) continue; d *= among(0.6f, 1.4f); if (d < bd) { bd = d; best = k; } }
    return best;
}
static int flower_any(int hidden) {        /* one somewhere on the land */
    int i, j, n = flowers_count(); float q[3];
    for (i = 0; n && i < 30; i++) { int k = (int)(rnd() * n); flowers_head(k, q); if ((hidden && hidden_view(q, 8)) || hypotf(q[0] - hero[0], q[2] - hero[2]) < 260) continue; for (j = 0; j < FLIES && fly[j].goal != k; j++) {} if (j == FLIES) return k; }
    return -1;
}
static void fly_off(fly_t *f) {
    float q[3]; int back = hypotf(f->p[0] - f->home[0], f->p[2] - f->home[1]) > 1800;
    f->sits = 0; f->goal = -1; f->wait = among(4, 11);
    if (!back && rnd() < 0.8f && (f->goal = flower_near(f->p, 130, 1100, 0)) >= 0) { flowers_head(f->goal, q); f->wish[0] = q[0]; f->wish[1] = q[1]; f->wish[2] = q[2]; }
    else { float a = back ? atan2f(f->home[1] - f->p[2], f->home[0] - f->p[0]) + among(-0.5f, 0.5f) : among(0, 2 * PI), d = among(250, 700); f->wish[0] = f->p[0] + cosf(a) * d; f->wish[2] = f->p[2] + sinf(a) * d; f->wish[1] = top_at(f->wish[0], f->wish[2]) - among(110, 260); f->wait = among(1.5f, 3.5f); }
}
int wings_fly(int i, float p[3]) { if (i >= nflies || !port_butterflies) return -1; memcpy(p, fly[i].p, 12); return !fly[i].alive ? 0 : fly[i].sits ? 1 : 2; }
void wings_shoo(int i, const float p[3]) {
    fly_t *f = &fly[i]; float dx = f->p[0] - p[0], dz = f->p[2] - p[2], l = hypotf(dx, dz) + 1; if (i >= nflies || !f->alive) return; if (f->sits) fly_off(f);
    f->beat = 0; f->chase = 0; f->v[0] = dx / l * 260 + among(-90, 90); f->v[2] = dz / l * 260 + among(-90, 90); f->v[1] = -330; f->jolt = .25f;
}
static void flies_live(void) {
    int i, k, day = season != 3 && !bad && minutes >= 360 && minutes < 1080;
    if (young == 1) { float area = 0; for (i = 0; i < land.w * land.h; i++) area += land.kind[i] == 2; nflies = (int)(clampf(area * land.step * land.step / THIN, 8, FLIES / 2) * AMT(BUTTERFLIES)); if (getenv("HMBTN_FLYLOG")) rt_log("butterflies: %d for %.0f of grass and %d flowers\n", nflies, area * land.step * land.step, flowers_count()); }
    for (i = 0; i < nflies; i++) {
        fly_t *f = &fly[i]; float d[3], l, q[3], g, away;
        if (!f->alive) {
            if (!day || rnd() > (young < 90 ? 0.5f : 0.004f)) continue;
            k = i % 2 && fly[i - 1].alive && fly[i - 1].own < 0.6f ? flower_near(fly[i - 1].p, 60, 700, young >= 90) : -1; if (k < 0) k = flower_any(young >= 90);        /* some of them by twos */
            if (k >= 0) { flowers_head(k, q); f->sits = 1; }
            else if (flowers_count()) continue;
            else { int c; q[0] = land.x + rnd() * land.w * land.step; q[2] = land.z + rnd() * land.h * land.step; if (hypotf(q[0] - hero[0], q[2] - hero[2]) < 400) continue; q[1] = top_at(q[0], q[2]) - 150; c = cell(q[0], q[2]); if (c < 0 || land.kind[c] != 2 || (young >= 90 && in_view(q, 8))) continue; f->sits = 0; }
            memcpy(f->p, q, sizeof q); memset(f->v, 0, sizeof f->v); f->alive = 1; f->goal = k; f->home[0] = q[0]; f->home[1] = q[2]; f->wait = f->sits ? among(0.2f, 5) : 0; f->face = among(0, 2 * PI); f->beat = among(0, 6); f->own = rnd(); f->wing = 1.2f; f->chase = 0; f->tilt = 0;
            f->kind = fly_kinds[season][(int)(rnd() * 6)]; f->size = (f->kind == 2 ? 36.0f : f->kind == 4 ? 54.0f : f->kind == 0 || f->kind == 1 ? 44.0f : 48.0f) * among(0.92f, 1.08f);
            if (!f->sits) fly_off(f);
            continue;
        }
        { const float *man = him_here && hypotf(f->p[0] - him[0], f->p[2] - him[2]) < hypotf(f->p[0] - hero[0], f->p[2] - hero[2]) ? him : hero; away = hypotf(f->p[0] - man[0], f->p[2] - man[2]);
        if (away > 5200 && day) continue;       /* too far off for anyone to tell */
        f->was = f->wing;
        if (f->sits) {
            if (f->goal >= 0 && f->goal < flowers_count()) { flowers_head(f->goal, q); for (k = 0; k < 3; k++) { f->p[k] += (q[k] - f->p[k]) * 0.35f; f->v[k] = 0; } }
            f->beat += DT * (0.9f + f->own); f->tilt += (0.12f - f->tilt) * 0.1f;
            g = 0.5f + 0.5f * sinf(f->beat * 1.7f) * (0.6f + 0.4f * sinf(f->beat * 0.43f)); g = day ? 0.22f + 1.15f * smooth(0.2f, 0.8f, g) : 1.42f; f->wing += (g - f->wing) * 0.12f;
            if (day && ((f->wait -= DT) < 0 || away < 150 + 70 * f->own)) { fly_off(f); f->v[1] = -150; f->beat = 0; }
            if (!day && !hidden_view(f->p, 10)) f->alive = 0;
            if (!day && bad && (f->wait -= DT) < -4) f->alive = 0;
            continue;
        }
        /* a zigzag that somehow gets there: each beat throws it up and to a side */
        for (k = 0; k < 3; k++) d[k] = f->wish[k] - f->p[k];
        l = sqrtf(d[0] * d[0] + d[2] * d[2]) + 1; g = top_at(f->p[0], f->p[2]);
        if (f->goal >= 0) { if (f->goal < flowers_count()) flowers_head(f->goal, q); else memcpy(q, f->wish, sizeof q);        memcpy(f->wish, q, sizeof q); d[1] = q[1] - (l > 140 ? among(90, 170) : l * 0.45f) - f->p[1]; }
        if (f->chase > 0) { fly_t *o = &fly[(i ^ 1) < nflies ? i ^ 1 : i]; f->chase -= DT; if (o->alive && !o->sits) { d[0] = o->p[0] - f->p[0] + 60 * cosf(f->beat); d[2] = o->p[2] - f->p[2] + 60 * sinf(f->beat); d[1] = o->p[1] - f->p[1]; l = hypotf(d[0], d[2]) + 1; } }
        else if (rnd() < 0.001f) { fly_t *o = &fly[(i ^ 1) < nflies ? i ^ 1 : i]; if (o->alive && !o->sits && hypotf(o->p[0] - f->p[0], o->p[2] - f->p[2]) < 420) f->chase = among(1.5f, 3.5f); }
        if ((f->jolt -= DT) < 0) { float a = among(0, 2 * PI), p = l < 120 && f->goal >= 0 ? 60 : 210; f->jolt = among(0.12f, 0.38f); f->v[0] += cosf(a) * p; f->v[2] += sinf(a) * p; f->v[1] += among(-150, 120) * p / 210; }
        { float want = l < 110 && f->goal >= 0 ? 60 + l : 270; f->v[0] += (d[0] / l * want - f->v[0]) * 2.4f * DT; f->v[2] += (d[2] / l * want - f->v[2]) * 2.4f * DT; f->v[1] += (clampf(d[1] * 2.2f, -230, 200) - f->v[1]) * 3.0f * DT; }
        f->v[0] += wind_dir[0] * wind_strength * 45 * DT; f->v[2] += wind_dir[1] * wind_strength * 45 * DT;
        if (away < 200) { f->v[0] += (f->p[0] - man[0]) / away * 900 * DT; f->v[2] += (f->p[2] - man[2]) / away * 900 * DT; }
        for (k = 0; k < 3; k++) f->p[k] += f->v[k] * DT;
        if (f->p[1] > g - 25 && f->goal < 0) { f->p[1] = g - 25; f->v[1] = -90; }
        if (f->p[1] < g - 420) f->v[1] += 500 * DT;
        f->beat += DT * 2 * PI * (8.2f + 2.4f * f->own); g = sinf(f->beat); f->wing = 0.55f + 0.88f * g; if (sinf(f->beat * 0.071f + f->own * 40) > 0.86f) f->wing = 0.42f + 0.10f * g;        /* now and then it sails */
        f->p[1] += cosf(f->beat) * 1.3f;
        if (hypotf(f->v[0], f->v[2]) > 30) f->face = turn_to(f->face, atan2f(f->v[2], f->v[0]), 7 * DT);
        f->tilt += (clampf(-f->v[1] / 420, -0.35f, 0.65f) + 0.22f - f->tilt) * 0.12f;
        if (f->goal >= 0 && l < 15 && fabsf(f->wish[1] - f->p[1]) < 22) { f->sits = 1; f->wait = among(3, 10); f->beat = among(0, 3); }
        else if ((f->wait -= DT) < 0 && (f->goal < 0 || f->wait < -9)) { if (day) fly_off(f); else if (f->goal < 0) { f->goal = flower_near(f->p, 0, 900, 0); if (f->goal < 0) f->alive = in_view(f->p, 10); f->wait = 8; } }
        }
    }
}

/* ------------------------------------------------------------ birds */
#define FLOCKS 28                   /* on the largest maps; every flock has a part of the land where it lives */
#define BIRDS (FLOCKS * 3 + 1)
#define LONG 112.0f                 /* a bird of size 1, in the world's units */
enum { GONE, FLIES_, GROUND, BRANCH };
typedef struct {
    int state, to, flock, kind, perch, hops, pecks; float p[3], size, own, face, pitch, roll, fold, beat, wing, spread, wait, delay, look, look_to, nod, nod_to, act, hop, speed;
    float path[4][3], t, T, from[2], step[2], ground;
} bird_t;
static bird_t bird[BIRDS];
static struct { int first, n, where, homed; float wait, x, z, home[2]; } flock[FLOCKS];      /* x, z: where it is; home: the middle of its part of the land */
static int nperch, nflock;

static float fright = 1;
static void bez(const bird_t *b, float s, float *p, float *d) {
    float r = 1 - s; int k;
    for (k = 0; k < 3; k++) {
        const float a = b->path[0][k], q = b->path[1][k], c = b->path[2][k], e = b->path[3][k];
        if (p) p[k] = r * r * r * a + 3 * r * r * s * q + 3 * r * s * s * c + s * s * s * e;
        if (d) d[k] = 3 * r * r * (q - a) + 6 * r * s * (c - q) + 3 * s * s * (e - c);
    }
}
static void fly_to(bird_t *b, const float *to, int state, float delay) {
    float dx = to[0] - b->p[0], dz = to[2] - b->p[2], l = hypotf(dx, dz) + 1, up = clampf(l * 0.30f, 40, 620), side = among(-0.28f, 0.28f) * l, len = 0, a[3], c[3]; int i, k, tries;
    memcpy(b->path[0], b->p, 12); memcpy(b->path[3], to, 12);
    for (k = 0; k < 2; k++) { float t = k ? 0.70f : 0.30f; b->path[1 + k][0] = b->p[0] + dx * t - dz / l * side; b->path[1 + k][2] = b->p[2] + dz * t + dx / l * side; }
    b->path[1][1] = b->p[1] - up * (b->state == BRANCH ? 0.35f : 1.0f); b->path[2][1] = to[1] - up * (state == GROUND ? 0.75f : state == BRANCH ? 0.10f : 0.8f);
    if (state == BRANCH && l > 300) { b->path[2][1] = to[1] + 60; b->path[1][1] = fminf(b->path[1][1], to[1] - 120); }       /* into the crown from the side, the last bit upwards */
    { float ax = b->p[0] - hero[0], az = b->p[2] - hero[2], ad = hypotf(ax, az) + 1, r = clampf(l * 0.35f, 150, 480), px = -az / ad, pz = ax / ad, k_ = px * dx + pz * dz < 0 ? -1.0f : 1.0f;      /* away from him first, then round him */
      if (b->state == GROUND && ad < 1100) { b->path[1][0] = b->p[0] + (ax / ad * 0.9f + k_ * px * 0.55f) * r; b->path[1][2] = b->p[2] + (az / ad * 0.9f + k_ * pz * 0.55f) * r; if (dx * ax + dz * az < 0 && l > 500) { b->path[2][0] += k_ * px * 420; b->path[2][2] += k_ * pz * 420; } } }
    for (tries = 0; tries < 6; tries++) {       /* over the roofs, not through them */
        float miss = 0; for (i = 1; i < 16; i++) { bez(b, i / 16.0f, a, 0); if (i > 1 && i < 15 && hypotf(a[0] - hero[0], a[2] - hero[2]) < 230) miss = fmaxf(miss, a[1] - (hero[1] - 640)); if (i > 1 && i < 15 && top_at(a[0], a[2]) < -120) miss = fmaxf(miss, a[1] - (top_at(a[0], a[2]) - 130)); }
        if (miss <= 0) break;
        b->path[1][1] -= miss * 1.2f; b->path[2][1] -= miss * 1.2f;
    }
    memcpy(a, b->p, 12); for (i = 1; i <= 16; i++) { bez(b, i / 16.0f, c, 0); len += sqrtf((c[0] - a[0]) * (c[0] - a[0]) + (c[1] - a[1]) * (c[1] - a[1]) + (c[2] - a[2]) * (c[2] - a[2])); memcpy(a, c, 12); }
    b->T = len / (820 + 160 * b->own) + 0.55f; if (l < 420) b->T = len / 520 + 0.40f;
    b->T *= fright; b->t = -delay; b->to = state;
}
static int perch_free(int k) { int i; for (i = 0; i < BIRDS; i++) if (bird[i].perch == k) return 0; return 1; }
static int to_branch(bird_t *b, const float *near_, float delay, float reach) {      /* a free one near that place: the nearest of some, not further off than that */
    int i, k; float q[3], best = 1e9f, d; int pick = -1;
    for (i = 0; nperch && i < 60; i++) { k = (int)(rnd() * nperch); if (!perch_free(k)) continue; tree_perch(k, q); d = sqrtf((q[0] - near_[0]) * (q[0] - near_[0]) + (q[1] - near_[1]) * (q[1] - near_[1]) + (q[2] - near_[2]) * (q[2] - near_[2])); if (d > reach || d < 60) continue; d *= among(0.8f, 1.2f); if (d < best) { best = d; pick = k; } }
    if (pick < 0) return 0;
    tree_perch(pick, q); fly_to(b, q, BRANCH, delay); b->perch = pick;
    return 1;
}
static int in_spring(float x, float z) {       /* the hot spring and its rim: its picture is grey, so it was taken for bare ground */
    int i; if (hotspring_in(x, z)) return 1; for (i = 0; i < 8; i++) if (hotspring_in(x + 130 * cosf(i * 0.7854f), z + 130 * sinf(i * 0.7854f))) return 1; return 0;
}
static int landing(float x, float z, float *q) {        /* may one stand there? */
    int c = cell(x, z), i, n; const wall_t *card;
    if (c < 0 || !land.kind[c] || hypotf(x - hero[0], z - hero[2]) < 430 || in_spring(x, z)) return 0;
    n = have_eye ? flats_cards(&eye, &card) : 0; for (i = 0; i < n; i += 6) if (fabsf(card[i].x - x) < 130 && fabsf(card[i].z - z) < 130) return 0;        /* a stone, a branch, a dog */
    if (weeds_at(x, z, 190) || stones_at(x, z, 190) || apples_at(x, z, 190) || wild_at(x, z, 190) || crops_at(x, z, 190)) return 0;
    q[0] = x; q[2] = z; q[1] = floor_at(x, z) - (land.kind[c] == 2 && !snow_ready() ? 14 : 0);
    return 1;
}
static int crowded(int f, float x, float z, float r, int most) { int i, n = 0; for (i = 0; i < nflock; i++) if (i != f && flock[i].where > FLIES_ && hypotf(flock[i].x - x, flock[i].z - z) < r) n++; return n > most; }
/* Where a flock comes down: anywhere from `from` to `to` around a place, or (to 0) anywhere on the map.
 * The player has no part in it, only not right beside him: they live here, he is the one who walks by. */
static int ground_spot(int f, float cx, float cz, float from, float to, float *q) {
    int i, bare = rnd() < 0.55f;
    for (i = 0; i < 160; i++) {
        float x, z; int c;
        if (to > 0) { float a = among(0, 2 * PI), r = among(from, to); x = cx + cosf(a) * r; z = cz + sinf(a) * r; } else { x = land.x + rnd() * land.w * land.step; z = land.z + rnd() * land.h * land.step; }
        c = cell(x, z); if (c < 0 || !land.kind[c] || (i < 60 && bare != (land.kind[c] == 1)) || crowded(f, x, z, 1000, 0) || hypotf(x - hero[0], z - hero[2]) < 700) continue;
        if (landing(x, z, q)) return 1;
    }
    return 0;
}
static int tree_spot(int f, float cx, float cz, float reach, float *q) {      /* a tree that not everybody sits in already */
    int i, k = -1; float p[3], d, best = 1e9f;
    for (i = 0; nperch && i < 40; i++) { tree_perch((int)(rnd() * nperch), p); d = hypotf(p[0] - cx, p[2] - cz); if (d > reach || crowded(f, p[0], p[2], 800, 1)) continue; d *= among(0.6f, 1.6f); if (d < best) { best = d; memcpy(q, p, 12); k = i; } }
    return k >= 0;
}
static void far_place(const float *p, float *q) { float a = among(0, 2 * PI), d = among(3300, 4200); q[0] = p[0] + cosf(a) * d; q[2] = p[2] + sinf(a) * d; q[1] = -among(700, 1500) + (on_mountain() ? p[1] : 0); }

static void flock_goes(int f, int where, float hurry) {
    const bird_t *lead = &bird[flock[f].first]; float q[3], g[3], at[3]; int i, k, was = flock[f].where, scared = hurry < 0.5f, near_him = 0; static int log_on = -1;
    memcpy(at, was == GONE ? flock[f].home : &flock[f].x, 4); at[1] = 0; at[2] = was == GONE ? flock[f].home[1] : flock[f].z;
    fright = scared ? 0.74f : 1;
    if (was == GONE && (!flock[f].homed || rnd() < 0.4f) && ground_spot(f, 0, 0, 0, 0, g)) { flock[f].home[0] = at[0] = g[0]; flock[f].home[1] = at[2] = g[2]; flock[f].homed = 1; }       /* another part of the land */
    if (scared) {         /* to the side where he is not: a tree there, a place further off, or right away */
        float ax = at[0] - hero[0], az = at[2] - hero[2], l = hypotf(ax, az) + 1, a = atan2f(az, ax) + among(-0.7f, 0.7f); int ok = 0;
        if (where == BRANCH) ok = tree_spot(f, at[0], at[2], 3600, g) && ((g[0] - at[0]) * ax + (g[2] - at[2]) * az) / l / (hypotf(g[0] - at[0], g[2] - at[2]) + 1) > -0.35f;
        if (!ok && where != GONE) { where = GROUND; for (i = 0; i < 6 && !ok; i++) { a = atan2f(az, ax) + among(-0.8f, 0.8f); l = among(1700, 3600); ok = ground_spot(f, at[0] + cosf(a) * l, at[2] + sinf(a) * l, 0, 500, g); } }
        if (!ok) { where = GONE; g[0] = at[0] + cosf(a) * 3600; g[2] = at[2] + sinf(a) * 3600; g[1] = lead->p[1] - among(800, 1500); }
    } else {
        if (where == BRANCH && !tree_spot(f, at[0], at[2], bad || minutes < 330 || minutes >= 1110 ? 6500 : 4500, g)) where = was == GONE ? GROUND : GONE;
        if (where == GROUND) {      /* every third time that one comes down it is near him, if none is there yet */
            static int landings; if (++landings >= 3 && !crowded(f, hero[0], hero[2], 1700, 0) && (was == GONE || hypotf(at[0] - hero[0], at[2] - hero[2]) < 7000) && ground_spot(f, hero[0], hero[2], 700, 1500, g)) { near_him = 1; landings = 0; }
        }
        if (where == GROUND && !near_him && !ground_spot(f, flock[f].home[0], flock[f].home[1], 0, 2300, g) && !ground_spot(f, 0, 0, 0, 0, g)) where = GONE;
        if (where == GONE) { if (was == GONE) { flock[f].wait = among(8, 25); return; } far_place(lead->p, g); }
    }
    if (log_on < 0) log_on = getenv("HMBTN_BIRDLOG") != 0;
    if (log_on) rt_log("birds: flock %d from %d to %d at %d:%02d, blank %u, %.0f %.0f to %.0f %.0f, he %.0f away%s\n", f, was, where, minutes / 60, minutes % 60, vblank_count, at[0], at[2], g[0], g[2], hypotf(g[0] - hero[0], g[2] - hero[2]), scared ? ", scared" : near_him ? ", to him" : "");
    for (i = flock[f].first; i < flock[f].first + flock[f].n; i++) {
        bird_t *b = &bird[i]; float delay = among(0, hurry);
        if (b->state == GONE) { if (where == GONE) continue; if (i == flock[f].first) far_place(g, b->p); else for (k = 0; k < 3; k++) b->p[k] = lead->path[0][k] + among(-160, 160); b->face = 0; }
        b->perch = -1;
        if (where == BRANCH) { if (!to_branch(b, g, delay, 900)) { far_place(b->p, q); fly_to(b, q, GONE, delay); } }
        else if (where == GROUND) { for (k = 0; k < 24; k++) if (landing(g[0] + among(-210, 210), g[2] + among(-210, 210), q)) break; if (k == 24) memcpy(q, g, 12); fly_to(b, q, GROUND, delay); }
        else { for (k = 0; k < 3; k++) q[k] = g[k] + among(-140, 140); fly_to(b, q, GONE, delay); }
        if (b->state == GONE) { b->state = FLIES_; b->fold = 0; }
    }
    fright = 1; flock[f].where = where; flock[f].x = g[0]; flock[f].z = g[2];
    flock[f].wait = where == GROUND ? among(20, 70) : where == BRANCH ? among(15, 50) : among(10, 40);
}
static void birds_live(void) {
    int f, i, k, night = minutes < 330 || minutes >= 1110, home = night || bad; 
    nperch = tree_ready() ? tree_perches() : 0;
    if (young == 1) {       /* they were there before you came, each flock in its own part of the land */
        static const int many[3] = { 4, 3, 2 }; float area = 0; for (i = 0; i < land.w * land.h; i++) area += land.kind[i] != 0;
        nflock = (int)((int)clampf(area * land.step * land.step / 2.8e7f, 3, FLOCKS / 2) * AMT(BIRDS) + 0.5f); for (i = f = 0; f < FLOCKS; f++) { memset(&flock[f], 0, sizeof flock[f]); flock[f].first = i; if (f < nflock) i += flock[f].n = many[f % 3]; } memset(bird, 0, sizeof bird); for (i = 0; i < BIRDS; i++) bird[i].perch = -1;
        for (f = 0; f < nflock; f++) {
            int where, kind = f % 3; float g[3] = { 0, 0, 0 }, r = rnd(); if (ground_spot(f, 0, 0, 0, 0, g)) { flock[f].home[0] = g[0]; flock[f].home[1] = g[2]; flock[f].homed = 1; }
            if (f < 2 && getenv("HMBTN_BIRDAT")) { float tx = 0, tz = 0; sscanf(getenv("HMBTN_BIRDAT"), "%f,%f", &tx, &tz); tx += f * 420; tz += f * 260; if (landing(tx, tz, g)) { flock[f].home[0] = g[0]; flock[f].home[1] = g[2]; flock[f].homed = 1; r = 0.5f; } }      /* tests: two of them there */
            where = home || r < 0.30f ? BRANCH : r < 0.90f ? GROUND : GONE; if (where == BRANCH && !tree_spot(f, g[0], g[2], home ? 1e8f : 5000, g)) where = home ? GONE : GROUND; if (where == GROUND && !flock[f].homed) where = GONE;
            flock[f].where = where; flock[f].x = g[0]; flock[f].z = g[2]; flock[f].wait = home ? 20 : among(4, 50);
            for (i = flock[f].first; i < flock[f].first + flock[f].n; i++) {
                bird_t *b = &bird[i]; b->flock = f; b->own = rnd(); b->size = (kind == 0 ? 1.0f : kind == 1 ? 0.88f : 1.04f) * among(0.95f, 1.05f); b->kind = kind == 0 ? 0 : kind == 1 ? (season == 3 ? 3 : 2) : 1; b->fold = 1; b->face = among(0, 2 * PI); b->state = where; b->act = among(0.2f, 2);
                if (where == BRANCH) { if (!to_branch(b, g, 0, 900)) b->state = GONE; else { b->T = 0; memcpy(b->p, b->path[3], 12); } }
                if (where == GROUND) { for (k = 0; k < 30; k++) if (landing(g[0] + among(-210, 210), g[2] + among(-210, 210), b->p)) break; if (k == 30) memcpy(b->p, g, 12); }
            }
        }
        if (getenv("HMBTN_BIRDLOG")) for (f = 0; f < nflock; f++) rt_log("birds: flock %d of %d is %d at %.0f %.0f, he %.0f %.0f\n", f, nflock, flock[f].where, flock[f].x, flock[f].z, hero[0], hero[2]);
    }
    for (f = 0; f < nflock; f++) {
        int scared = 0, busy = 0, where = flock[f].where; float r;
        for (i = flock[f].first; i < flock[f].first + flock[f].n; i++) { const bird_t *b = &bird[i]; float d; near_to(b->p[0], b->p[2]); d = hypotf(b->p[0] - hero[0], b->p[2] - hero[2]); if (b->state == FLIES_ || b->t < 0) busy = 1; if (b->state == GROUND && !(b->T > 0 && b->t < b->T) && d < 430 + hero_speed * 0.5f) scared = 1; }
        near_to(flock[f].x, flock[f].z); if (scared && where == GROUND) { r = rnd(); flock_goes(f, r < 0.55f ? BRANCH : r < 0.85f ? GROUND : GONE, 0.30f); continue; }
        if (busy || (flock[f].wait -= DT) > 0) continue;
        if (home) { if (where == GROUND) flock_goes(f, BRANCH, 0.8f); flock[f].wait = among(4, 9); continue; }
        r = rnd();
        flock_goes(f, where == GONE ? (r < 0.25f ? BRANCH : GROUND) : where == GROUND ? (r < 0.40f ? BRANCH : r < 0.85f ? GROUND : GONE) : (r < 0.70f ? GROUND : r < 0.88f ? BRANCH : GONE), 0.9f);
    }
    for (i = 0; i < BIRDS; i++) {
        bird_t *b = &bird[i]; float q[3], d[3], s, u, l; int c;
        if (b->state == GONE) continue;
        if (b->T > 0 && b->t < b->T) {      /* on its way, or about to be */
            float before = b->t; b->t += DT;
            if (b->t < 0) { if (b->state == BRANCH) { b->nod_to = 0.1f; } goto sits; }
            if (before < 0 || b->state != FLIES_) { if (b->state == BRANCH) tree_rustle(b->p, 1.0f); b->state = FLIES_; b->hop = 0; b->pecks = 0; b->beat = 0; }
            u = b->t / b->T; { float a = clampf(0.22f / b->T, 0.02f, 0.3f), e = clampf(0.42f / b->T, 0.04f, 0.4f), top = 1 / (1 - a / 2 - e / 2); s = u < a ? top * u * u / (2 * a) : u < 1 - e ? top * (u - a / 2) : 1 - top * (1 - u) * (1 - u) / (2 * e); }
            bez(b, clampf(s, 0, 1), b->p, d); l = hypotf(d[0], d[2]);
            { float left = (b->T - b->t), last = b->to == GONE ? 0 : 1 - smooth(0.05f, 0.50f, left), first = 1 - smooth(0.0f, 0.35f, b->t), sail, climb = atan2f(-d[1], l + 1), way = atan2f(d[2], d[0]), old = b->face;
              if (l > 5) b->face = turn_to(b->face, way, (b->t < 0.3f ? 16 : 7) * DT);
              b->roll += (clampf(-(fmodf(b->face - old + 9 * PI, 2 * PI) - PI) * 60 * 0.42f, -0.8f, 0.8f) - b->roll) * 0.15f;
              b->pitch += (clampf(climb * 0.75f, -0.5f, 0.8f) + 0.95f * last + 0.35f * first - b->pitch) * 0.22f;
              /* small birds beat a few times, then shoot along with closed wings */
              sail = b->T > 1.6f && last < 0.05f && first < 0.05f && climb < 0.25f && fmodf(b->t * 1.75f + b->own * 5, 1.0f) > 0.64f; b->fold += ((sail ? 1.0f : 0.0f) - b->fold) * 0.28f; if (sail) b->p[1] += 0; else if (b->fold < 0.04f) b->fold = 0;
              b->p[1] += (last < 0.5f && first < 0.5f && b->T > 1.6f ? 1 : 0) * 13 * sinf(2 * PI * (b->t * 1.75f + b->own * 5));
              b->beat += DT * 2 * PI * (7.6f + 1.4f * b->own + 3.0f * fmaxf(last, first)); b->wing = 0.18f + (0.82f + 0.22f * fmaxf(last, first)) * sinf(b->beat); b->spread += ((last > 0.1f || first > 0.4f ? 1.0f : 0.25f) - b->spread) * 0.15f;
              b->look += (0 - b->look) * 0.2f; b->nod += (0 - b->nod) * 0.2f; }
            if (b->t >= b->T) {
                b->state = b->to; b->T = 0; b->t = 0; memcpy(b->p, b->path[3], 12); b->act = among(0.3f, 1.2f); b->wait = among(5, 14); b->hop = 0; b->pecks = 0; b->look_to = among(-0.8f, 0.8f); b->ground = b->p[1]; if (b->state == GROUND) tracks_bird(b->p[0], b->p[1], b->p[2], b->face, b->size, 1);
                if (b->state == BRANCH) tree_rustle(b->p, 1.25f);
            }
            continue;
        }
    sits:
        b->fold += (1 - b->fold) * 0.25f; b->roll *= 0.8f; b->spread *= 0.9f; b->wing = 0.2f; b->act -= DT; b->look += (b->look_to - b->look) * 0.30f; b->nod += (b->nod_to - b->nod) * 0.34f;
        if (b->state == BRANCH) {
            if (b->perch < nperch) tree_perch(b->perch, b->p); b->pitch += (0.62f - b->pitch) * 0.12f;
            if (b->t < 0) continue;
            if (b->act < 0) { b->act = among(0.5f, 2.6f); b->look_to = among(-1.2f, 1.2f); b->nod_to = among(-0.15f, 0.2f); if (rnd() < 0.2f) b->face += among(-1.4f, 1.4f); }
            if (!night && (b->wait -= DT) < 0) { b->wait = among(5, 15); to_branch(b, b->p, 0.01f, 420); }
            continue;
        }
        if (b->hop > 0) {           /* two feet at once */
            b->hop -= DT / 0.17f; s = clampf(1 - b->hop, 0, 1); b->p[0] = b->from[0] + b->step[0] * s; b->p[2] = b->from[1] + b->step[1] * s; b->p[1] = b->ground - 20 * sinf(PI * s); b->pitch += (0.55f - b->pitch) * 0.2f;
            if (b->hop <= 0) { c = cell(b->p[0], b->p[2]); b->ground = floor_at(b->p[0], b->p[2]) - (c >= 0 && land.kind[c] == 2 && !snow_ready() ? 14 : 0); b->p[1] = b->ground; tracks_bird(b->p[0], b->p[1], b->p[2], b->face, b->size, 1); b->act = b->hops > 0 ? 0.03f : among(0.2f, 1.0f); }
            continue;
        }
        if (b->pecks > 0) {         /* down, up, down, up */
            s = b->act / 0.24f; b->nod_to = s > 0.45f ? -1.05f : -0.25f; b->pitch += ((s > 0.45f ? -0.42f : 0.05f) - b->pitch) * 0.30f; b->look_to = 0;
            if (b->act < 0) { if (--b->pecks) b->act = among(0.18f, 0.30f); else { b->act = among(0.3f, 1.3f); b->nod_to = 0.1f; } }
            continue;
        }
        b->pitch += (0.48f - b->pitch) * 0.14f;
        if (b->t < 0 || b->act > 0) continue;
        u = rnd();
        if (b->hops > 0 || u < 0.40f) {
            float a, r = among(36, 62), x, z; if (b->hops <= 0) { b->hops = 1 + (int)(rnd() * 4); b->face += among(-1.3f, 1.3f); if (hypotf(b->p[0] - flock[b->flock].x, b->p[2] - flock[b->flock].z) > 300) b->face = atan2f(flock[b->flock].z - b->p[2], flock[b->flock].x - b->p[0]); }
            b->hops--; a = b->face; x = b->p[0] + cosf(a) * r; z = b->p[2] + sinf(a) * r;
            if (landing(x, z, q)) { b->from[0] = b->p[0]; b->from[1] = b->p[2]; b->step[0] = x - b->p[0]; b->step[1] = z - b->p[2]; b->hop = 1; b->ground = b->p[1]; b->look_to = 0; b->nod_to = 0; } else { b->hops = 0; b->face += among(1, 2.5f); b->act = 0.3f; }
        } else if (u < 0.75f) { b->pecks = 2 + (int)(rnd() * 4); b->act = 0.26f; }
        else { b->look_to = among(-1.3f, 1.3f); b->nod_to = among(-0.1f, 0.25f); b->act = among(0.4f, 1.6f); }
    }
}

/* ------------------------------------------------------------ bending the models */
static corner_t *more(int n) { corner_t *r; if (nout + n > outcap) { outcap = (nout + n) * 2; out = realloc(out, sizeof *out * outcap); } r = out + nout; nout += n; return r; }
static void rot(float *a, float *b, float s, float c) { float t = *a * c - *b * s; *b = *a * s + *b * c; *a = t; }      /* a turns towards b */
static void place(corner_t *c, const float *p, const float *n, const float *at, float size, float face) {
    float s = sinf(face), k = cosf(face);
    c->p[0] = at[0] + (p[0] * k - p[2] * s) * size; c->p[2] = at[2] + (p[0] * s + p[2] * k) * size; c->p[1] = at[1] - p[1] * size;
    c->n[0] = n[0] * k - n[2] * s; c->n[2] = n[0] * s + n[2] * k; c->n[1] = -n[1];
}
static void bend_fly(const fly_t *f) {
    int i; corner_t *o; drawn[ndrawn].at = nout; drawn[ndrawn++].bird = 0; o = more(fly_n); float lag = clampf(f->was - f->wing, -0.3f, 0.3f), ts = sinf(f->tilt), tc = cosf(f->tilt);
    for (i = 0; i < fly_n; i++, o++) {
        const rest_t *r = &mesh[fly_first + i]; float p[3], n[3]; memcpy(p, r->p, 12); memcpy(n, r->n, 12);
        if (r->group == WING) { float z = fabsf(p[2]), side = p[2] < 0 ? -1.0f : 1.0f, a = f->wing * (r->q[3] > 10.5f ? 0.92f : 1) + lag * z * 0.9f, s = sinf(a), c = cosf(a); p[2] = side * (z * c + 0.02f); p[1] += z * s + 0.03f; n[1] = c; n[2] = -side * s; }
        p[1] += 0.06f; rot(&p[0], &p[1], ts, tc); rot(&n[0], &n[1], ts, tc); place(o, p, n, f->p, f->size, f->face);
        memcpy(o->q, r->q, 16); o->own[0] = (float)f->kind; o->own[1] = f->own; o->own[2] = 0; o->own[3] = 0;
    }
}
static void bend_bird(const bird_t *b) {
    int i, air = b->state == FLIES_, at = nout; corner_t *o = more(bird_n); float ps = sinf(b->pitch), pc = cosf(b->pitch), rs = sinf(b->roll), rc = cosf(b->roll), high = air ? 0.12f : 0.315f + 0.05f * clampf(b->pitch, -0.4f, 0.6f);
    float ls = sinf(b->look), lc = cosf(b->look), hp = (air ? -0.8f : -0.88f) * b->pitch + b->nod, hs = sinf(hp), hc = cosf(hp), open = 1 - smooth(0.35f, 0.75f, b->fold), up = b->wing, fast = cosf(b->beat);
    float in = 1 - 0.30f * fmaxf(fast, 0) * (air ? 1 : 0), ws = sinf(up), wc = cosf(up), up2 = up * 1.05f - 0.42f * fast, us = sinf(up2), uc = cosf(up2);      /* on the way up the wing is half drawn in and the hand hangs behind */
    drawn[ndrawn].at = at; drawn[ndrawn++].bird = 1;
    for (i = 0; i < bird_n; i++, o++) {
        const rest_t *r = &mesh[i]; float p[3], n[3], size = b->size * LONG; memcpy(p, r->p, 12); memcpy(n, r->n, 12);
        switch (r->group) {
        case BODY: { float w = smooth(0.13f, 0.33f, p[0]);
            if (w > 0) { float x = p[0] - 0.20f, y = p[1] - 0.10f, z = p[2], a[3] = { x, y, z }, m[3] = { n[0], n[1], n[2] }; int k; rot(&a[0], &a[2], ls, lc); rot(&m[0], &m[2], ls, lc); rot(&a[0], &a[1], hs, hc); rot(&m[0], &m[1], hs, hc); a[0] += 0.20f; a[1] += 0.10f; for (k = 0; k < 3; k++) { p[k] += (a[k] - p[k]) * w; n[k] += (m[k] - n[k]) * w; } }
            break; }
        case WING: { float z = fabsf(p[2]) * in, side = p[2] < 0 ? -1.0f : 1.0f, e = 0.25f * in, y, zz; if (open < 0.02f) { memset(p, 0, 12); break; }
            p[0] -= (1 - in) * z * 0.9f + (1 - open) * z * 1.2f; z *= open; if (z < e) { y = z * ws; zz = z * wc; n[1] = wc; n[2] = -side * ws; } else { y = e * ws + (z - e) * us; zz = e * wc + (z - e) * uc; n[1] = uc; n[2] = -side * us; }
            p[1] += 0.115f + y; p[2] = side * (0.115f + zz); break; }
        case FOLDED: if (open > 0.6f) memset(p, 0, 12); break;
        case TAIL: { float t = r->q[0]; p[2] *= 1 + 2.4f * b->spread * t; p[1] += (0.10f * b->spread + 0.02f) * -t; break; }
        case LEG: if (air && b->T - b->t > 0.35f && b->t > 0.2f) memset(p, 0, 12); else { if (p[1] > 0.5f) p[1] = high - 0.13f; if (air) { p[1] -= 0.20f; p[0] += 0.10f * p[1]; } } break;
        }
        if (r->group == LEG) { if (air) { p[1] += 0.10f; } rot(&n[1], &n[2], rs, rc); }
        else { rot(&p[0], &p[1], ps, pc); rot(&n[0], &n[1], ps, pc); rot(&p[1], &p[2], -rs, rc); rot(&n[1], &n[2], -rs, rc); p[1] += high; }
        place(o, p, n, b->p, size, b->face);
        memcpy(o->q, r->q, 16); o->own[0] = 20.0f + b->kind; o->own[1] = b->own; o->own[2] = r->group == LEG ? 0.75f : 1; o->own[3] = 0;
    }
}

/* ------------------------------------------------------------ shaders */
static GLuint prog, sprog, vao, svao, vbo, ebo;
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec4 q; layout(location=3) in vec4 own;\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p;\n"
TREE_SHADOW_GLSL SUN_GLSL
"out vec3 f_n, f_w, f_light; out vec4 f_q; flat out vec4 f_own; out float f_open;\n"
"void main() {\n"
"  vec3 v = u_r * pos + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  vec3 c = pos + vec3(0.0, -6.0, 0.0); f_open = 1.0 - (u_sunk.x > 0.5 ? max(sun_shadow(c, vec3(0.0), own.y * 6.0, 5), 0.0) : tree_shadow(c));\n"
"  f_light = u_sunk.x > 0.5 ? mix(u_dark, u_lit, f_open) : mix(vec3(0.58, 0.61, 0.70), vec3(1.0), f_open);\n"
"  f_n = nrm; f_w = pos; f_q = q; f_own = own;\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec3 f_n, f_w, f_light; in vec4 f_q; flat in vec4 f_own; in float f_open; out vec4 o; uniform vec3 u_sunny, u_eye; uniform float u_dot;\n"
"float h1(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h1(i), h1(i + vec2(1, 0)), f.x), mix(h1(i + vec2(0, 1)), h1(i + vec2(1, 1)), f.x), f.y); }\n"
"float line(float d, float w) { float a = fwidth(d) * 0.75 + 1e-4; return 1.0 - smoothstep(w - a, w + a, abs(d)); }\n"
"float disc(vec2 p, vec2 c, float r) { float d = length(p - c), a = fwidth(d) * 0.75 + 1e-4; return 1.0 - smoothstep(r - a, r + a, d); }\n"
/* what a butterfly wears: p on the wing, x forward, y outwards; e how far from the edge */
"vec3 wing(vec2 p, float e, bool hind, int k, bool under) {\n"
"  float a = atan(p.x + (hind ? 0.02 : 0.04), p.y), vein = line(fract(a * (hind ? 3.4 : 4.6) + 0.3) - 0.5, 0.030) * smoothstep(0.10, 0.35, length(p)); vec3 c, ink = vec3(0.09, 0.07, 0.07);\n"
"  float dots = disc(vec2(fract(a * (hind ? 3.4 : 4.6) + 0.8) - 0.5, e * 3.4 - 0.40), vec2(0.0), 0.17);\n"
"  if (k == 0) { c = vec3(0.98, 0.98, 0.94); c = mix(c, vec3(0.80, 0.83, 0.80), 0.35 * vein); if (!hind) { c = mix(c, vec3(0.24, 0.23, 0.25), smoothstep(0.80, 0.92, p.y + 0.30 * p.x)); c = mix(c, ink, 0.85 * disc(p, vec2(0.24, 0.60), 0.065)); } }\n"
"  else if (k == 1) { c = mix(vec3(0.99, 0.95, 0.35), vec3(0.93, 0.90, 0.30), vein); c = mix(c, vec3(0.95, 0.50, 0.12), disc(p, hind ? vec2(-0.20, 0.36) : vec2(0.26, 0.52), 0.045)); }\n"
"  else if (k == 2) { c = mix(vec3(0.36, 0.57, 0.98), vec3(0.26, 0.42, 0.86), vein); c = mix(c, vec3(0.16, 0.18, 0.36), 1.0 - smoothstep(0.10, 0.20, e)); c = mix(c, vec3(0.94, 0.95, 1.0), 1.0 - smoothstep(0.02, 0.07, e)); }\n"
"  else if (k == 3) { c = mix(vec3(0.99, 0.58, 0.12), vec3(0.95, 0.42, 0.08), smoothstep(0.2, 0.9, p.y)); c = mix(c, ink, max(0.9 * vein, 1.0 - smoothstep(0.16, 0.24, e))); if (!hind) c = mix(c, ink, smoothstep(0.80, 0.86, p.y + 0.35 * p.x)); c = mix(c, vec3(0.98), dots * step(e, 0.3)); }\n"
"  else if (k == 4) { c = vec3(0.99, 0.91, 0.46); c = mix(c, ink, max(0.75 * vein, 1.0 - smoothstep(0.22, 0.30, e))); if (!hind) { float b = max(max(disc(p, vec2(0.17, 0.28), 0.07), disc(p, vec2(0.30, 0.46), 0.08)), disc(p, vec2(0.42, 0.62), 0.07)); c = mix(c, ink, b); } else { c = mix(c, vec3(0.30, 0.48, 0.92), 0.9 * smoothstep(0.14, 0.18, e) * (1.0 - smoothstep(0.22, 0.27, e))); c = mix(c, vec3(0.90, 0.22, 0.14), disc(p, vec2(-0.47, 0.24), 0.07)); } c = mix(c, vec3(0.99, 0.91, 0.46), dots * step(e, 0.22)); }\n"
"  else if (k == 5) { c = vec3(0.17, 0.11, 0.10); if (!hind) { c = mix(c, vec3(0.93, 0.27, 0.12), line(p.y * 0.75 - p.x * 0.75 - 0.21, 0.065) * smoothstep(0.04, 0.10, e)); c = mix(c, vec3(0.98), max(max(disc(p, vec2(0.46, 0.76), 0.055), disc(p, vec2(0.36, 0.84), 0.035)), disc(p, vec2(0.52, 0.88), 0.03))); } else c = mix(c, vec3(0.93, 0.30, 0.12), smoothstep(-0.30, -0.42, p.x) * smoothstep(0.02, 0.06, e)); }\n"
"  else { c = mix(vec3(0.70, 0.20, 0.13), vec3(0.42, 0.13, 0.10), vein); c = mix(c, vec3(0.30, 0.22, 0.20), 1.0 - smoothstep(0.08, 0.16, e)); vec2 m = hind ? vec2(-0.20, 0.54) : vec2(0.42, 0.76); c = mix(c, vec3(0.96, 0.84, 0.50), disc(p, m, 0.155)); c = mix(c, vec3(0.12, 0.10, 0.16), disc(p, m, 0.115)); c = mix(c, vec3(0.38, 0.55, 0.95), disc(p, m + vec2(0.02, 0.02), 0.062)); }\n"
"  if (under) c = mix(c, k > 4 ? vec3(0.22, 0.18, 0.16) : k == 2 ? vec3(0.74, 0.74, 0.78) : vec3(0.88, 0.84, 0.66), k > 4 ? 0.8 : 0.45);\n"
"  return c * mix(0.80, 1.0, smoothstep(0.02, 0.22, p.y));\n"
"}\n"
/* a bird's feathers: 0 sparrow, 1 robin, 2 blue tit, 3 bullfinch; x along it, up -1 belly .. 1 back */
"vec3 coat(int k, float x, float up, float side) {\n"
"  float n = noise(vec2(x * 46.0, up * 9.0 + side * 3.0)) - 0.5, streak = noise(vec2(x * 13.0, up * 26.0)); vec3 c; up += 0.10 * n; x += 0.010 * n;\n"
"  if (k == 0) { c = mix(vec3(0.86, 0.80, 0.70), vec3(0.60, 0.42, 0.26), smoothstep(-0.10, 0.25, up)); c *= 1.0 - 0.38 * smoothstep(0.52, 0.70, streak) * smoothstep(0.15, 0.4, up) * step(x, 0.26);\n"
"    if (x > 0.24) { c = mix(vec3(0.90, 0.86, 0.80), vec3(0.50, 0.26, 0.14), smoothstep(0.18, 0.28, up)); c = mix(c, vec3(0.55, 0.52, 0.50), smoothstep(0.62, 0.72, up)); c = mix(c, vec3(0.12, 0.10, 0.10), max(smoothstep(-0.52, -0.60, up) * smoothstep(0.25, 0.30, x), line(up - 0.24, 0.07) * smoothstep(0.38, 0.42, x))); c = mix(c, vec3(0.12, 0.10, 0.10), 0.8 * smoothstep(0.47, 0.485, x)); } }\n"
"  else if (k == 1) { c = mix(vec3(0.95, 0.92, 0.86), vec3(0.52, 0.44, 0.32), smoothstep(-0.05, 0.20, up)); float red = smoothstep(-0.04, 0.04, x) * (1.0 - smoothstep(0.25, 0.36, up - 0.55 * smoothstep(0.38, 0.46, x))); c = mix(c, vec3(0.66, 0.68, 0.70), smoothstep(-0.10, 0.0, x) * smoothstep(0.62, 0.45, up) * smoothstep(-0.35, 0.1, up)); c = mix(c, vec3(0.95, 0.43, 0.14), red); }\n"
"  else if (k == 2) { c = mix(vec3(0.99, 0.87, 0.28), vec3(0.47, 0.62, 0.44), smoothstep(0.05, 0.30, up)); if (x > 0.22) { c = mix(vec3(0.97, 0.98, 0.98), vec3(0.24, 0.50, 0.90), smoothstep(0.58, 0.68, up)); c = mix(c, vec3(0.10, 0.14, 0.30), max(line(up - 0.24, 0.085), max(smoothstep(0.29, 0.26, x) * smoothstep(-0.75, -0.6, up), smoothstep(-0.60, -0.72, up) * smoothstep(0.33, 0.37, x)))); } }\n"
"  else { c = mix(vec3(0.94, 0.42, 0.38), vec3(0.58, 0.62, 0.68), smoothstep(0.20, 0.40, up)); c = mix(c, vec3(0.97, 0.97, 0.97), smoothstep(-0.22, -0.30, x)); float cap = max(smoothstep(0.30, 0.33, x) * smoothstep(0.32, 0.42, up), smoothstep(0.445, 0.465, x)); c = mix(c, vec3(0.08, 0.08, 0.11), cap); }\n"
"  return c * (1.0 + 0.16 * n);\n"
"}\n"
"vec3 plume(int k, float t, float v, bool folded) {\n"       /* t: along the wing outwards, v: 0 its front edge */
"  vec3 dark = k == 0 ? vec3(0.34, 0.24, 0.17) : k == 1 ? vec3(0.42, 0.36, 0.27) : k == 2 ? vec3(0.25, 0.42, 0.72) : vec3(0.10, 0.11, 0.16), fore_ = k == 0 ? vec3(0.62, 0.36, 0.20) : k == 1 ? vec3(0.52, 0.45, 0.33) : k == 2 ? vec3(0.34, 0.56, 0.88) : vec3(0.52, 0.56, 0.62), bar = k == 1 ? vec3(0.62, 0.55, 0.42) : vec3(0.96, 0.95, 0.92);\n"
"  float f = folded ? v * 7.0 - 2.4 * t : (t * 11.0 + v * 1.2), quill = abs(fract(f) - 0.5) * 2.0; float cover = folded ? smoothstep(0.42, 0.34, t + 0.15 * (0.5 - v)) : smoothstep(0.50, 0.42, v + 0.15 * t);\n"
"  vec3 c = mix(dark * mix(1.18, 0.70, smoothstep(0.55, 1.0, quill)), fore_ * (0.90 + 0.2 * noise(vec2(t * 26.0, v * 14.0))), cover); float at_ = folded ? t + 0.15 * (0.5 - v) - 0.39 : v + 0.15 * t - 0.47; c = mix(c, bar, 0.85 * (1.0 - smoothstep(0.014, 0.034, abs(at_)))); return c;\n"
"}\n"
"void main() {\n"
"  int what = int(f_q.w + 0.5), k = int(f_own.x + 0.5); vec3 n = normalize(f_n), c; bool back = dot(n, u_eye) > 0.0; float glow = 0.0, shine = 0.0;\n"
"  if (what >= 10) { if (what < 12) { c = wing(f_q.xy, f_q.z, what == 11, k, back != (gl_FrontFacing != gl_FrontFacing)); glow = 0.35; } else c = mix(vec3(0.13, 0.11, 0.11), k == 1 || k == 0 ? vec3(0.62, 0.60, 0.52) : vec3(0.30, 0.22, 0.16), 0.5 * smoothstep(0.0, 0.2, f_q.x)); }\n"
"  else { k -= 20;\n"
"    if (what == 1) c = coat(k, f_q.x, f_q.y, f_q.z); else if (what == 2) { c = plume(k, f_q.x, f_q.y, false); if (back) c = mix(c, vec3(0.80, 0.77, 0.72), 0.55); glow = 0.25; } else if (what == 3) c = plume(k, f_q.x, f_q.y, true);\n"
"    else if (what == 4) { c = k == 0 ? vec3(0.36, 0.27, 0.20) : k == 1 ? vec3(0.46, 0.38, 0.27) : k == 2 ? vec3(0.26, 0.46, 0.80) : vec3(0.09, 0.10, 0.15); c *= mix(1.12, 0.72, smoothstep(0.5, 1.0, abs(fract(f_q.y * 3.0) - 0.5) * 2.0)); if (back) c = mix(c, vec3(0.75), 0.3); }\n"
"    else { c = f_q.x > 1.5 ? vec3(0.03) : f_q.x > 0.5 ? mix(k == 0 ? vec3(0.42, 0.38, 0.34) : vec3(0.22, 0.20, 0.20), vec3(0.13), f_q.z) : k == 2 ? vec3(0.36, 0.42, 0.52) : vec3(0.62, 0.42, 0.33); if (f_q.x > 1.5) shine = smoothstep(0.86, 0.93, dot(n, normalize(vec3(-0.25, -0.85, -0.3) - 0.8 * u_eye))); }\n"
"  }\n"
"  if (back) n = -n; float d = dot(n, normalize(u_sunny)), sky = 0.5 - 0.5 * n.y, form = 0.70 + 0.16 * sky + 0.36 * max(d, 0.0) * mix(0.4, 1.0, f_open) + glow * max(-d, 0.0) * f_open;\n"
"  if (what >= 10 && what < 12) form = 0.86 + 0.20 * max(d, 0.0) + 0.14 * max(-d, 0.0) * f_open; c = c * f_light * form + shine * 0.9;\n"
"  o = vec4(min(c, vec3(1.0)), 0.0);\n"
"}\n";
/* a shadow: from each dot of the ground back towards the sun, and is somebody in between? */
static const char *SVS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_spot; void main() { vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; vec3 v = u_r * vec3(u_spot.x + c.x * u_spot.w, u_spot.y, u_spot.z + c.y * u_spot.w) + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); }\n";
static const char *SFS =
"#version 450 core\n" SUN_GLSL
"layout(binding=1) uniform sampler2D u_depth; uniform mat3 u_r; uniform vec3 u_t, u_p, u_org, u_sunny; uniform vec4 u_who, u_form; uniform float u_much; out vec4 o;\n"    /* who: place, which way it looks; form: half length, half width, wings half span, half depth */
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy) + ivec2(u_org.xy); float d = texelFetch(u_depth, px, 0).r; if (d <= 0.0) discard;\n"
"  float z = 4.0 / d; vec2 s = (vec2(px) + 0.5) / u_org.z - u_p.xy; vec3 w = inverse(u_r) * (vec3(s * z / u_p.z, z) - u_t); float up = w.y - u_who.y; if (up < -30.0) discard; up = max(up, 0.0);\n"
"  vec2 e = w.xz + u_sunny.xz * (up / max(-u_sunny.y, 0.2)) - u_who.xz, q = vec2(dot(e, vec2(cos(u_who.w), sin(u_who.w))), dot(e, vec2(-sin(u_who.w), cos(u_who.w)))); float soft = 5.0 + up * 0.045;\n"
"  float a = (length(q / u_form.xy) - 1.0) * min(u_form.x, u_form.y), b = (length((q - vec2(u_form.x * 0.1, 0.0)) / u_form.wz) - 1.0) * min(u_form.z, u_form.w), k = 1.0 - smoothstep(-soft, soft, min(a, b));\n"
"  k *= u_much * exp(-up / 1500.0); if (k < 0.004) discard; if (u_sunk.x > 0.5) k *= 1.0 - sun_shadow(w, vec3(0.0, -1.0, 0.0), 0.0, 6);\n"
"  o = vec4(mix(vec3(1.0), vec3(0.42, 0.46, 0.58), k), 1.0);\n"
"}\n";

static int init(void) {
    static int done; int i;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "wings"); sprog = glr_program(SVS, SFS, "their shadows"); if (!prog || !sprog) return 0;
    make_bird(); bird_ix = nmesh; corners = malloc(sizeof *corners * 16384); bird_n = share(0, corners); nmesh = bird_n;
    make_fly(); fly_ix = nmesh - fly_first; fly_n = share(fly_first, corners + bird_ix); nmesh = fly_first + fly_n;
    gl.GenVertexArrays(1, &vao); gl.GenVertexArrays(1, &svao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ebo); gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof *corners * (bird_ix + fly_ix), corners, GL_STATIC_DRAW); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, p)); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, n));
    gl.VertexAttribPointer(2, 4, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, q)); gl.VertexAttribPointer(3, 4, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, own));
    for (i = 0; i < 4; i++) gl.EnableVertexAttribArray(i);
    seed ^= vblank_count * 2654435761u; if (!seed) seed = 1; if (getenv("HMBTN_SEED")) seed = (u32)atoi(getenv("HMBTN_SEED")) * 2654435761u | 1;
    rt_log("wings: a bird has %d triangles on %d corners, a butterfly %d on %d\n", bird_ix / 3, bird_n, fly_ix / 3, fly_n);
    done = 1; return 1;
}
static void land_dump(void) {      /* tests: the ground as the birds know it, a file per map */
    static int n; char name[64]; FILE *f; int i; if (!getenv("HMBTN_LANDDUMP") || !land.w) return;
    sprintf(name, "land%d.bin", n++); f = fopen(name, "wb"); if (!f) return; fwrite(&land.w, 4, 1, f); fwrite(&land.h, 4, 1, f); fwrite(&land.x, 4, 1, f); fwrite(&land.z, 4, 1, f); fwrite(&land.step, 4, 1, f); fwrite(land.y, 4, (size_t)land.w * land.h, f); fwrite(land.kind, 1, (size_t)land.w * land.h, f);
    for (i = 0; i < land.w * land.h; i++) fputc(water_covers(land.x + (i % land.w + 0.5f) * land.step, land.z + (i / land.w + 0.5f) * land.step) ? 1 : 0, f); fclose(f);
}
int wings_bird(int i, float p[3], int *kind) { if (i >= BIRDS) return -1; if (!port_birds) return 0; memcpy(p, bird[i].p, 12); *kind = bird[i].kind; return bird[i].state; }
int wings_ready(void) { return gpu_gl && (port_butterflies || port_birds) && outdoors() && land.w && init(); }

void wings_step(const view_t *v) {
    static int day; u32 d, df, db; float p[3]; int k, w = RD16(WEATHER), now = RD16(SEASON - 2) * 64 + RD16(SEASON) * 8 + RD16(SEASON + 2) * 4096 + (int)RD16(0x800A046Cu) * 1048576; static int test = -2;
    if (RD16(0x8009F78Eu) != 1 && port_butterflies && !led) { MIRROR(MR_FLIES, last_f, PIECE(fly), PIECE(nflies), PIECE(last_f)); flies_ok(); }        /* on the farm they go with the cat */
    if (port_birds) MIRROR(MR_BIRDS, last_b, PIECE(bird), PIECE(flock), PIECE(nflock), PIECE(seed), PIECE(last_b));
    if (port_birds && mirror_new) { static const span_t b[] = { { 0, 99 }, { 0, 99 }, { 0, FLOCKS - 1 }, { 0, 3 }, { -1, 99999 }, { -99, 9999 }, { -99, 9999 } }; int i; guard_list(bird, sizeof *bird, BIRDS, b, 7); for (i = 0; i < FLOCKS; i++) { flock[i].first = guard_int(flock[i].first, 0, BIRDS - 3); flock[i].n = guard_int(flock[i].n, 0, 3); guard_floats(&flock[i].wait, 20, 1e7f); } nflock = guard_int(nflock, 0, FLOCKS); }
    df = vblank_count - last_f; db = vblank_count - last_b; d = df > db ? df : db; eye = *v; have_eye = 1; last_f = last_b = vblank_count;
    if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;
    for (k = 0; k < 3; k++) p[k] = (float)(s32)RD32(HERO + k * 4);
    season = test >= 0 ? test : RD16(SEASON) & 3; bad = w == 1 || w == 3 || w == 4; minutes = (int)RD16(HOUR) * 60 + RD16(MINUTE);
    if ((d > 120 && hypotf(p[0] - hero[0], p[2] - hero[2]) > 600) || now != day || hypotf(p[0] - hero[0], p[2] - hero[2]) > 1500) { land_dump(); young = 0; day = now; memset(fly, 0, sizeof fly); for (k = 0; k < FLIES; k++) fly[k].goal = -1; for (k = 0; k < BIRDS; k++) bird[k].perch = -1; memcpy(hero, p, 12); hero_speed = 0; d = df = db = 1; }      /* a while in the menu changes nothing */
    { static int many; int now_ = port_amount[AM_BUTTERFLIES] + port_amount[AM_BIRDS] * 1000; if (many && many != now_ && young > 1) { young = 0; for (k = 0; k < FLIES; k++) fly[k].alive = 0; } many = now_; }        /* the slider: they come anew */
    if (d > 120) d = 1; if (df > 120) df = 1; if (db > 120) db = 1;
    hero_speed += (hypotf(p[0] - hero[0], p[2] - hero[2]) / (d ? d : 1) * 60 - hero_speed) * 0.2f; memcpy(hero, p, 12);
    { int f; him_here = link_him(him, &f); } if (led && vblank_count - led > 20) led = 0;
    men_in(); for (; d; d--) { young++; if (port_butterflies && !led && df) { df--; flies_live(); } if (port_birds && db) { db--; birds_live(); } } men_out(); TRACE('f', fly, FLIES, alive); TRACE('b', bird, BIRDS, state);
}

static void camera(GLuint p, const view_t *v, const float *s) {
    gl.UseProgram(p); gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_sunny"), s[0], s[1], s[2]);
}
static void shadow(const float *p, float face, float a, float b, float c, float e, const float *s, float much) {
    float g[2] = { p[0], p[2] }, y = p[1], up; int k; if (wings_shade == 2) return;
    for (k = 0; k < 3; k++) { y = floor_at(g[0], g[1]); up = fmaxf(y - p[1], 0) / fmaxf(-s[1], 0.2f); g[0] = p[0] - s[0] * up; g[1] = p[2] - s[2] * up; }
    gl.Uniform4f(gl.GetUniformLocation(sprog, "u_spot"), g[0], y - 2, g[1], 1.5f * fmaxf(a, fmaxf(b, c)) + 14 + up * 0.09f); gl.Uniform4f(gl.GetUniformLocation(sprog, "u_who"), p[0], p[1], p[2], face); gl.Uniform4f(gl.GetUniformLocation(sprog, "u_form"), a, b, fmaxf(c, 1), fmaxf(e, 1)); gl.Uniform1f(gl.GetUniformLocation(sprog, "u_much"), much);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void shadows_begin(const view_t *v, const float *s, int sunny) {
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s);
    camera(sprog, v, s); gl.Uniform3f(gl.GetUniformLocation(sprog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    if (sunny) sun_uniforms(sprog); else gl.Uniform4f(gl.GetUniformLocation(sprog, "u_sunk"), 0, 1, 1, 1);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE0); gl.BindVertexArray(svao);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
}
/* for the gulls and the small animals */
void wings_box(float b[4]) { b[0] = land.x; b[1] = land.z; b[2] = land.x + land.w * land.step; b[3] = land.z + land.h * land.step; }
int wings_grass(float x, float z) { int c = cell(x, z); return c >= 0 && land.kind[c] == 2; }
int wings_spot(float x, float z, float *q) { int c = cell(x, z); if (c < 0 || !land.kind[c] || in_spring(x, z) || stones_at(x, z, 120) || apples_at(x, z, 120)) return 0; q[0] = x; q[1] = floor_at(x, z); q[2] = z; return 1; }
float wings_top(float x, float z) { return top_at(x, z); }
int wings_shade;
void wings_shadows(const view_t *v, int sunny, const float (*w)[8], int n) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; float much = sunny ? 0.25f + 0.60f * clampf(sun_power * 1.3f, 0, 1) : 0.40f; int i; if (wings_shade == 2 || !land.w || !init()) return; if (RD16(WEATHER)) much *= 0.4f;
    shadows_begin(v, s, sunny); for (i = 0; i < n; i++) shadow(w[i], w[i][3], w[i][4], w[i][5], w[i][6], w[i][7], s, much);
    gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
}
void wings_draw(const view_t *v, int sunny, int trees) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int i, any = 0; float much = sunny ? 0.25f + 0.60f * clampf(sun_power * 1.3f, 0, 1) : 0.40f; if (bad) much *= 0.4f;
    nout = ndrawn = 0;
    shadows_begin(v, s, sunny);
    if (getenv("HMBTN_FLYLOG") && vblank_count % 120 < 2) { int v_ = 0, n_ = 0; for (i = 0; i < nflies; i++) if (fly[i].alive) { n_++; v_ += in_view(fly[i].p, 0); } rt_log("butterflies: %d alive, %d in sight\n", n_, v_); }
    if (port_butterflies) for (i = 0; i < nflies; i++) { const fly_t *f = &fly[i]; if (!f->alive || !in_view(f->p, 60)) continue; any = 1; if (in_view(f->p, 12)) bend_fly(f); shadow(f->p, f->face, f->size * 0.36f, f->size * 0.07f, f->size * 0.92f * fmaxf(cosf(f->wing), 0.06f), f->size * 0.48f, s, much * 0.8f); }
    if (port_birds) for (i = 0; i < BIRDS; i++) { const bird_t *b = &bird[i]; float n = b->size * LONG, q[3] = { b->p[0], b->p[1] - n * 0.12f, b->p[2] }; if (b->state == GONE) continue; if (in_view(b->p, 20)) bend_bird(b); if (b->state != BRANCH && in_view(b->p, 160)) shadow(q, b->face, n * 0.52f, n * 0.17f, b->state == FLIES_ && b->fold < 0.5f ? n * 0.75f * fmaxf(cosf(b->wing), 0.2f) : 1, n * 0.19f, s, much); }
    gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); (void)any;
    if (!nout || wings_shade == 1) return;
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *out * nout, out, GL_STREAM_DRAW);
    camera(prog, v, s); gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), v->m[6], v->m[7], v->m[8]);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(gl.GetUniformLocation(prog, "u_trees"), 0);
    for (i = 0; i < ndrawn; i++) gl.DrawElementsBaseVertex(GL_TRIANGLES, drawn[i].bird ? bird_ix : fly_ix, GL_UNSIGNED_SHORT, (void *)(size_t)(drawn[i].bird ? 0 : bird_ix * 2), drawn[i].at);
}
