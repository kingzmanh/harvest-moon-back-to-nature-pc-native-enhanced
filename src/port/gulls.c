/* Seagulls. They belong to the sea, not to the player: each time the beach comes up
 * another number of them is at other places. They sail in wide circles over the
 * water, beating their wings only when they must, come down against the wind on the
 * sand or on the pier, walk about there, or sit on the waves. They take no notice of
 * the player as long as he does not walk right into them. Gulls stay all year, in
 * winter their white heads are streaked. In a storm they rest; at dusk
 * they fly off to where they sleep, out at sea, and in the morning they come back. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "gulls.h"
#include "wings.h"
#include "mirror.h"
#include "water.h"
#include "wind.h"
#include "sun.h"

int port_gulls = 1;
#define SEA_PLACE 44
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define PI 3.14159265f
#define DT (1 / 60.0f)
#define LEVEL 945.0f                /* the sea */
#define PIER  560.0f                /* the planks over it, and the sand above */
#define LONG  236.0f                /* a gull from beak to tail, in the world's units */
#define GULLS 9

static u32 seed = 1;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float apart(float a, float b) { return fmodf(b - a + 9 * PI, 2 * PI) - PI; }     /* the short way from a to b */

/* ------------------------------------------------------------ the model */
typedef struct { float p[3], n[3], q[4]; int group; } rest_t;        /* x forward, y up, z to a side */
typedef struct { float p[3], n[3], q[4], own[4]; } corner_t;
enum { BODY, WING, FOLDED, TAIL, LEG };
enum { P_BODY = 1, P_WING, P_FOLDED, P_TAIL, P_BEAK, P_EYE, P_LEG };
static rest_t *mesh; static int nmesh, meshcap, nix; static u16 *ix;
static corner_t *out; static int nout, outcap;
static const int quad[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
static void rest(float x, float y, float z, float nx, float ny, float nz, float a, float b, float c, int paint, int group) {
    rest_t *r; float l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-6f) l = 1;
    if (nmesh == meshcap) { meshcap = meshcap ? meshcap * 2 : 8192; mesh = realloc(mesh, sizeof *mesh * meshcap); }
    r = &mesh[nmesh++]; r->p[0] = x; r->p[1] = y; r->p[2] = z; r->n[0] = nx / l; r->n[1] = ny / l; r->n[2] = nz / l; r->q[0] = a; r->q[1] = b; r->q[2] = c; r->q[3] = (float)paint; r->group = group;
}
/* from the beak to the tail: x, middle, half height, half width */
static const float ring[][4] = {
    { .402f, .040f, .012f, .012f }, { .392f, .041f, .036f, .032f }, { .372f, .045f, .054f, .047f }, { .342f, .050f, .067f, .058f }, { .305f, .050f, .072f, .063f }, { .265f, .043f, .071f, .064f }, { .220f, .030f, .071f, .068f }, { .170f, .016f, .080f, .080f },
    { .110f, .006f, .094f, .096f }, { .040f, .000f, .106f, .109f }, { -.040f, -.002f, .110f, .113f }, { -.120f, .001f, .102f, .106f }, { -.200f, .009f, .084f, .090f }, { -.280f, .020f, .060f, .070f }, { -.350f, .028f, .036f, .050f }, { -.410f, .031f, .016f, .030f } };
#define RINGS (int)(sizeof ring / sizeof ring[0])
static void on_body(float x, float a, float more, float p[3], float n[3]) {
    int i = 0, k; float t, r[4], g; while (i < RINGS - 2 && x < ring[i + 1][0]) i++;
    t = clampf((x - ring[i][0]) / (ring[i + 1][0] - ring[i][0]), 0, 1); for (k = 1; k < 4; k++) r[k] = ring[i][k] + (ring[i + 1][k] - ring[i][k]) * t;
    { int b = i > 0 ? i - 1 : 0, e = i < RINGS - 2 ? i + 2 : RINGS - 1; g = (ring[b][2] + ring[b][3] - ring[e][2] - ring[e][3]) / 2 / (ring[b][0] - ring[e][0]); }
    p[0] = x; p[1] = r[1] + (r[2] + more) * cosf(a); p[2] = (r[3] + more) * sinf(a); n[0] = -g; n[1] = cosf(a) * r[3] / fmaxf(r[2], .01f); n[2] = sinf(a);
}
/* a wing spread out: how far out, front edge, back edge. Long, narrow, bent at the wrist, pointed */
static const float span[][3] = { { 0, .135f, -.115f }, { .10f, .155f, -.120f }, { .22f, .185f, -.112f }, { .34f, .222f, -.090f }, { .45f, .238f, -.076f }, { .56f, .222f, -.082f }, { .68f, .172f, -.100f }, { .80f, .100f, -.128f }, { .92f, .010f, -.168f }, { 1.02f, -.078f, -.208f }, { 1.10f, -.160f, -.242f }, { 1.155f, -.232f, -.262f } };
#define SPANS (int)(sizeof span / sizeof span[0])
static void stick(float x0, float y0, float z0, float x1, float y1, float z1, float r, int side) {
    int i, k; for (i = 0; i < 4; i++) for (k = 0; k < 6; k++) { float a = 2 * PI * (i + quad[k][0]) / 4, t = (float)quad[k][1], c = r * cosf(a), s = r * sinf(a); rest(x0 + (x1 - x0) * t + c, y0 + (y1 - y0) * t, z0 + (z1 - z0) * t + s, c, 0.1f, s, t, 0, (float)side, P_LEG, LEG); }
}
static void make(void) {
    int i, j, k, s, n;
    for (i = 0; i < RINGS - 1; i++) for (j = 0; j < 18; j++) for (k = 0; k < 6; k++) { float p[3], m[3], a = 2 * PI * (j + quad[k][1]) / 18; on_body(ring[i + quad[k][0]][0], a, 0, p, m); rest(p[0], p[1], p[2], m[0], m[1], m[2], p[0], cosf(a), sinf(a), P_BODY, BODY); }
    for (i = 0; i < 6; i++) for (j = 0; j < 8; j++) for (k = 0; k < 6; k++) {      /* the beak: strong, hooked at the end */
        float t = (i + quad[k][0]) / 6.0f, a = 2 * PI * (j + quad[k][1]) / 8, h = (t < .6f ? .023f - .004f * t : .0206f * (1 - (t - .6f) / .4f)) + .001f, x = .388f + .122f * t, y = .036f - .034f * powf(fmaxf(t - .55f, 0) / .45f, 1.5f); if (t > .5f && t < .8f && cosf(a) < -.3f) y -= .005f;
        rest(x, y + h * cosf(a), h * .62f * sinf(a), .1f, cosf(a), sinf(a), t, cosf(a), sinf(a), P_BEAK, BODY);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 3; i++) for (j = 0; j < 10; j++) for (k = 0; k < 6; k++) {
        float e = (i + quad[k][0]) / 3.0f, a = 2 * PI * (j + quad[k][1]) / 10, r = .0165f * e, p[3], m[3]; on_body(.348f, s * 1.18f, -.001f + .004f * (1 - e * e), p, m);
        rest(p[0] + r * cosf(a), p[1] + r * sinf(a), p[2] + s * .001f, .15f * cosf(a), .3f + .2f * sinf(a), (float)s, e, cosf(a), sinf(a), P_EYE, BODY);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < SPANS - 1; i++) for (j = 0; j < 5; j++) for (k = 0; k < 6; k++) {
        const float *w = span[i + quad[k][0]]; float v = (j + quad[k][1]) / 5.0f; rest(w[1] + (w[2] - w[1]) * v, .020f * sinf(PI * powf(v, .7f)) * (1 - .6f * w[0]), s * w[0], .30f * (.4f - v), 1, 0, w[0] / 1.155f, v, 0, P_WING, WING);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 14; i++) for (j = 0; j < 6; j++) for (k = 0; k < 6; k++) {        /* folded along its sides, the black tips cross behind the tail */
        float t = (i + quad[k][0]) / 14.0f, v = (j + quad[k][1]) / 6.0f, x = .165f - .725f * t, wide = powf(sinf(PI * powf(clampf(t * .95f + .04f, 0, 1), .60f)), .8f), a = 1.02f - .55f * t + (v - .5f) * 1.45f * wide, p[3], m[3], bx = fmaxf(x, -.29f);
        on_body(bx, a, .010f + .016f * sinf(PI * v) * wide, p, m); if (x < bx) { float g = (bx - x) / .27f; p[0] = x; p[1] += .020f * g * (1 - g) + .006f * g; p[2] *= 1 - .74f * g; }
        rest(p[0], p[1], s * p[2], m[0], m[1] + .2f, s * m[2], t, v, 0, P_FOLDED, FOLDED);
    }
    for (s = -1; s <= 1; s += 2) for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) for (k = 0; k < 6; k++) { float t = (i + quad[k][0]) / 4.0f, v = (j + quad[k][1]) / 4.0f; rest(-.36f - .175f * t + .014f * v * t, .030f - .010f * v, s * v * (.048f + .034f * t), -.05f, 1, s * .25f * v, t, v, 0, P_TAIL, TAIL); }
    for (s = -1; s <= 1; s += 2) {          /* y 1: the hip; the foot has a web between three toes */
        static const float toe[3][2] = { { .066f, -.034f }, { .078f, .002f }, { .062f, .036f } };
        stick(-.045f, 1, s * .048f, -.020f, .012f, s * .050f, .0088f, s);
        for (i = 0; i < 2; i++) { rest(-.022f, .012f, s * .050f, 0, 1, 0, 0, 1, (float)s, P_LEG, LEG); rest(-.02f + toe[i][0], .004f, s * .050f + toe[i][1], 0, 1, 0, 1, 1, (float)s, P_LEG, LEG); rest(-.02f + toe[i + 1][0], .004f, s * .050f + toe[i + 1][1], 0, 1, 0, 1, 1, (float)s, P_LEG, LEG); }
    }
    ix = malloc(sizeof *ix * nmesh); nix = nmesh;        /* corners that several triangles share are worked out once */
    for (n = i = 0; i < nmesh; i++) { for (j = n - 1; j >= 0; j--) if (!memcmp(&mesh[j], &mesh[i], sizeof *mesh)) break; if (j < 0) { j = n++; mesh[j] = mesh[i]; } ix[i] = (u16)j; }
    nmesh = n;
}

/* ------------------------------------------------------------ what they do */
enum { GONE, SAILS, PATH, SAND, SEA };
typedef struct {
    int state, to, young, leaves; float p[3], size, own, face, pitch, roll, open, flap, beat, lift, legs, look, look_to, nod, nod_to, wait, act, walk, stride, burst;
    float cx, cz, r, way, h, vy, speed, path[4][3], t, T, ground;
} gull_t;
static gull_t gull[GULLS]; static int ngull, minutes, stormy, winter; static float hero[3], hero_speed, clock_; static u32 since; MIRROR_MEN

static void bez(const gull_t *b, float s, float *p, float *d) {
    float r = 1 - s; int k;
    for (k = 0; k < 3; k++) { float a = b->path[0][k], q = b->path[1][k], c = b->path[2][k], e = b->path[3][k]; if (p) p[k] = r * r * r * a + 3 * r * r * s * q + 3 * r * s * s * c + s * s * s * e; if (d) d[k] = 3 * r * r * (q - a) + 6 * r * s * (c - q) + 3 * s * s * (e - c); }
}
static int taken(const gull_t *me, float x, float z, float r) {
    int i; for (i = 0; i < ngull; i++) { const gull_t *b = &gull[i]; const float *p = b->state == PATH ? b->path[3] : b->p; if (b != me && b->state >= PATH && hypotf(p[0] - x, p[2] - z) < r) return 1; }
    return 0;
}
/* somewhere to come down, anywhere on the shore: where the player is makes no difference, only not on his head */
static int find_sand(const gull_t *me, float *q) {
    int i; for (i = 0; i < 80; i++) {
        float x = among(-5000, 200), z = among(-4000, 7000);
        if (rnd() < .22f) { x = among(-300, 4300); z = among(3150, 3850); if (!water_covers(x, z) || fabsf(wings_top(x, z) - PIER) > 3 || fabsf(wings_top(x, z - 110) - PIER) > 3 || fabsf(wings_top(x, z + 110) - PIER) > 3) continue; q[0] = x; q[1] = PIER; q[2] = z; }
        else if (!wings_spot(x, z, q) || q[1] < 500 || q[1] > 900) continue;
        if (hypotf(x - hero[0], z - hero[2]) < 520 || taken(me, x, z, 210)) continue;
        return 1;
    }
    return 0;
}
static int find_sea(const gull_t *me, float *q) {
    int i; for (i = 0; i < 60; i++) { float x = among(-3000, 3200), z = among(-4000, 7400); if (!water_covers(x, z) || wings_top(x, z) < 925 || wings_top(x - 160, z) < 900 || wings_top(x + 160, z) < 900 || wings_top(x, z + 160) < 900 || wings_top(x, z - 160) < 900 || taken(me, x, z, 260)) continue; q[0] = x; q[1] = LEVEL; q[2] = z; return 1; }
    return 0;
}
static void circle(gull_t *b) {     /* another piece of the sea to sail over */
    b->cx = among(-2900, 2600); b->cz = among(-3400, 6600); b->r = among(480, 1350); b->way = rnd() < .5f ? -1.0f : 1.0f; b->h = among(330, 1050); b->wait = among(14, 40); b->leaves = 0;
}
static void upwind(float *x, float *z) { *x = -wind_dir[0]; *z = -wind_dir[1]; }
static void go_down(gull_t *b, const float *to, int state) {
    float dx = to[0] - b->p[0], dz = to[2] - b->p[2], l = hypotf(dx, dz) + 1, ux, uz, m, len = 0, a[3], c[3]; int i;
    upwind(&ux, &uz); ux = ux * .7f + dx / l; uz = uz * .7f + dz / l; m = hypotf(ux, uz) + 1e-3f; ux /= m; uz /= m;
    memcpy(b->path[0], b->p, 12); memcpy(b->path[3], to, 12); m = clampf(l * .36f, 200, 900);
    b->path[1][0] = b->p[0] + cosf(b->face) * m; b->path[1][1] = b->p[1] + 20; b->path[1][2] = b->p[2] + sinf(b->face) * m;
    b->path[2][0] = to[0] - ux * m; b->path[2][1] = to[1] - clampf(m * .30f, 80, 230); b->path[2][2] = to[2] - uz * m;
    memcpy(a, b->p, 12); for (i = 1; i <= 16; i++) { bez(b, i / 16.0f, c, 0); len += sqrtf((c[0] - a[0]) * (c[0] - a[0]) + (c[1] - a[1]) * (c[1] - a[1]) + (c[2] - a[2]) * (c[2] - a[2])); memcpy(a, c, 12); }
    b->T = len / 560 + .7f; b->t = 0; b->to = state; b->state = PATH;
}
static void go_up(gull_t *b, float a) {         /* it runs into the wind, or away from who frightens it */
    float l = among(900, 1150), up = among(330, 460), s = sinf(a), c = cosf(a), bend = among(-.35f, .35f); int k;
    for (k = 0; k < 4; k++) { static const float f[4] = { 0, .30f, .66f, 1 }, u[4] = { 0, .16f, .62f, 1 }; float q = f[k] * l, w = bend * q * f[k]; b->path[k][0] = b->p[0] + c * q - s * w; b->path[k][2] = b->p[2] + s * q + c * w; b->path[k][1] = b->p[1] - up * u[k]; }
    b->T = 2.5f; b->t = 0; b->to = SAILS; b->state = PATH; b->flap = 1; circle(b);
    if (hypotf(b->cx - b->p[0], b->cz - b->p[2]) > 3000) { b->cx = b->p[0] + (b->cx - b->p[0]) * .5f; b->cz = b->p[2] + (b->cz - b->p[2]) * .5f; if (b->cx < -2900) b->cx = -2900; }
}
static void sits(gull_t *b, int state) { b->state = state; b->T = 0; b->act = among(.4f, 2); b->wait = state == SEA ? among(18, 60) : among(10, 45); b->ground = b->p[1]; b->walk = 0; b->look_to = 0; b->nod_to = 0; b->vy = 0; }
static void arrive(void) {          /* the beach comes up: they were there before you came */
    int i, night = minutes < 330 || minutes >= 1140, rests = stormy || night; float q[3];
    memset(gull, 0, sizeof gull); ngull = 0; { int n = 4 + (int)(rnd() * (GULLS - 3)); if (n > GULLS) n = GULLS;
    for (i = 0; i < n; i++) {
        gull_t *b = &gull[i]; float r = rnd(); ngull = i + 1; b->own = rnd(); b->young = rnd() < .22f; b->size = LONG * among(.93f, 1.07f); b->face = among(0, 2 * PI); b->beat = among(0, 6); b->speed = among(520, 640); b->burst = among(1, 7);
        circle(b); b->wait = among(3, 30); if (night) { b->state = GONE; continue; }
        if (r < (rests ? .75f : .30f) && find_sand(b, q)) { memcpy(b->p, q, 12); sits(b, SAND); b->lift = 1; b->legs = 1; b->wait = among(3, 35); }
        else if (r < (rests ? 1.1f : .52f) && !stormy && find_sea(b, q)) { memcpy(b->p, q, 12); sits(b, SEA); b->lift = .8f; b->wait = among(3, 40); }
        else if (rests) b->state = GONE;
        else { float a = among(0, 2 * PI); b->state = SAILS; b->open = 1; b->p[0] = b->cx + cosf(a) * b->r; b->p[2] = b->cz + sinf(a) * b->r; b->p[1] = LEVEL - b->h; b->face = a + b->way * PI / 2; }
    } }
    { int c[5] = { 0 }; for (i = 0; i < ngull; i++) c[gull[i].state]++; rt_log("gulls: %d here, %d in the air, %d on the sand, %d on the water\n", ngull, c[SAILS], c[SAND], c[SEA]); }
}
static void sail(gull_t *b) {
    float a = atan2f(b->p[2] - b->cz, b->p[0] - b->cx) + b->way * .85f, gx = b->cx + cosf(a) * b->r, gz = b->cz + sinf(a) * b->r, d = apart(b->face, atan2f(gz - b->p[2], gx - b->p[0])), turn = clampf(d * 1.1f, -.72f, .72f), want, air, up, l;
    b->stride += (turn - b->stride) * .035f; b->face += b->stride * DT;                                        /* it leans in first, then it turns */
    b->roll += (-b->stride * .95f - b->roll) * .08f;
    b->p[0] += (cosf(b->face) * b->speed + wind_dir[0] * wind_strength * 40) * DT; b->p[2] += (sinf(b->face) * b->speed + wind_dir[1] * wind_strength * 40) * DT;
    want = LEVEL - b->h - 60 * sinf(clock_ * .23f + b->own * 9); air = wings_top(b->p[0] + cosf(b->face) * 500, b->p[2] + sinf(b->face) * 500) - 240; if (want > air) want = air;
    up = clampf((want - b->p[1]) * .5f, -190, 90); b->vy += (up - b->vy) * .03f; b->p[1] += b->vy * DT;
    b->burst -= DT; if (b->burst < -1.4f) b->burst = among(4, 11);              /* mostly it only sails */
    l = b->vy < -45 ? 1.0f : b->burst < 0 ? .62f : 0; b->flap += (l - b->flap) * .05f; b->pitch += (clampf(-b->vy / b->speed, -.25f, .35f) + .04f - b->pitch) * .06f;
    b->open += (1 - b->open) * .1f; b->legs += (0 - b->legs) * .05f; b->lift += (0 - b->lift) * .05f; b->nod_to = -.10f; b->look_to = .5f * sinf(clock_ * .4f + b->own * 20) + b->stride * .4f;
}
static void live(void) {
    int i, night = minutes < 330 || minutes >= 1140, rests = night || stormy; clock_ += DT;
    for (i = 0; i < ngull; i++) {
        gull_t *b = (near_to(gull[i].p[0], gull[i].p[2]), &gull[i]); float q[3], d[3], s, u, l, near_ = hypotf(b->p[0] - hero[0], b->p[2] - hero[2]);
        if (b->state == GONE) {
            if (rests || (b->wait -= DT) > 0) continue;
            circle(b); b->state = SAILS; b->open = 1; b->p[0] = 7600; b->p[2] = among(-3000, 6500); b->p[1] = LEVEL - b->h; b->face = PI; continue;
        }
        b->beat += DT * 2 * PI * (2.5f + .4f * b->own); b->look += (b->look_to - b->look) * .10f; b->nod += (b->nod_to - b->nod) * .14f;
        if (b->state == SAILS) {
            sail(b); if (b->leaves) { if (b->p[0] > 7200) { b->state = GONE; b->wait = among(8, 45); } continue; }
            if ((b->wait -= DT) > 0) continue;
            u = rnd(); if (night) u = 1; else if (rests) u *= .6f;
            if (u < .34f && find_sand(b, q)) go_down(b, q, SAND); else if (u < .62f && find_sea(b, q)) go_down(b, q, SEA);
            else if (u > .90f || rests) { b->leaves = 1; b->cx = 9500; b->r = 600; } else circle(b);
            continue;
        }
        if (b->state == PATH) {
            float old = b->face, last, first, up; b->t += DT; u = clampf(b->t / b->T, 0, 1);
            if (b->to == SAILS) { s = powf(u, 1.6f); last = 0; first = 1 - smooth(.3f, 1.1f, b->t); } else { float e = clampf(1.5f / b->T, .1f, .6f), top = 1 / (1 - e / 2); s = u < 1 - e ? top * u : 1 - top * (1 - u) * (1 - u) / (2 * e); last = 1 - smooth(.15f, 1.35f, b->T - b->t); first = 0; }
            bez(b, s, b->p, d); l = hypotf(d[0], d[2]); up = -d[1] / (l + 1); if (l > 4) { float a = apart(b->face, atan2f(d[2], d[0])); b->face += clampf(a, -3.0f * DT, 3.0f * DT); }
            b->roll += (clampf(-apart(old, b->face) * 60 * .8f, -.7f, .7f) - b->roll) * .08f; b->pitch += (clampf(up * .7f, -.35f, .4f) + .62f * last + .25f * first - b->pitch) * .10f;
            b->flap += ((b->to == SAILS ? 1.0f : last > .25f ? .85f : up > .05f ? .7f : 0) - b->flap) * .10f; if (last > .3f || first > .3f) b->beat += DT * 2 * PI * 1.1f;
            b->open += (1 - b->open) * .16f; b->legs += ((last > .05f || first > .5f ? 1.0f : 0) - b->legs) * .10f; b->lift += (.35f * last - b->lift) * .08f; b->look_to = 0; b->nod_to = -.15f - .5f * last;
            if (b->t >= b->T) { if (b->to == SAILS) { b->state = SAILS; b->stride = 0; b->speed = among(520, 640); b->vy = -120; } else { memcpy(b->p, b->path[3], 12); sits(b, b->to); } }
            continue;
        }
        /* it stands on the sand or sits on the water */
        b->open += (0 - b->open) * .055f; b->flap *= .9f; b->roll *= .92f; b->act -= DT; b->lift += ((rests ? .25f : 1.0f) - b->lift) * .05f; b->legs += ((b->state == SAND ? 1.0f : 0) - b->legs) * .1f;
        if (near_ < 230 + hero_speed * .25f && fabsf(hero[1] - b->p[1]) < 350) { go_up(b, atan2f(b->p[2] - hero[2], b->p[0] - hero[0]) + among(-.5f, .5f)); b->flap = 1; continue; }
        if (night && b->wait > 25) b->wait = among(1, 25);          /* one after the other */
        if (night && (b->wait -= DT) < 0) { float x, z; upwind(&x, &z); go_up(b, atan2f(z, x) + among(-.7f, .7f)); b->wait = 0; continue; }
        if (!rests && (b->wait -= DT) < 0 && b->walk <= 0) { float x, z; upwind(&x, &z); go_up(b, atan2f(z, x) + among(-.7f, .7f)); continue; }
        if (b->state == SEA) {
            float x, z, w; upwind(&x, &z); w = atan2f(z, x) + .7f * sinf(clock_ * .11f + b->own * 30); b->face += clampf(apart(b->face, w), -.25f * DT, .25f * DT);
            b->p[1] = LEVEL + 7 * sinf(clock_ * 1.35f + b->own * 40 + b->p[0] * .004f); b->pitch = .05f * cosf(clock_ * 1.35f + b->own * 40 + b->p[0] * .004f); b->roll = .05f * sinf(clock_ * 1.02f + b->own * 17);
            if (b->act < 0 && !rests) { u = rnd(); if (u < .16f) { b->nod_to = -1.15f; b->act = .55f; } else { b->nod_to = among(-.12f, .12f); b->look_to = among(-1.3f, 1.3f); b->act = among(1, 4); } }
            if (rests) { b->look_to = 0; b->nod_to = 0; }
            continue;
        }
        b->pitch += (.07f - b->pitch) * .08f;
        if (rests) { float x, z; upwind(&x, &z); b->face += clampf(apart(b->face, atan2f(z, x) + (b->own - .5f)), -.8f * DT, .8f * DT); b->look_to = 0; b->nod_to = 0; b->walk = 0; continue; }
        if (near_ < 420 && b->walk <= 0) { b->walk = 1.2f; b->act = 0; b->way = apart(b->face, atan2f(b->p[2] - hero[2], b->p[0] - hero[0])); }     /* it steps aside */
        if (b->walk > 0) {
            float go = 100 * DT, x, z; b->walk -= DT; l = clampf(b->way, -2.6f * DT, 2.6f * DT); b->face += l; b->way -= l; b->stride += go / 34; b->look_to = 0; b->nod_to = 0;
            x = b->p[0] + cosf(b->face) * go; z = b->p[2] + sinf(b->face) * go;
            if (b->ground == PIER && water_covers(x, z) ? fabsf(wings_top(x + cosf(b->face) * 60, z + sinf(b->face) * 60) - PIER) < 3 : wings_spot(x, z, q) && q[1] > 500 && q[1] < 900 && !taken(b, x, z, 90)) { b->p[0] = x; b->p[2] = z; if (!water_covers(x, z)) b->ground += clampf(q[1] - b->ground, -.8f, .8f); b->p[1] = b->ground; }
            else { b->walk = 0; b->way = 2.4f; }
            if (b->walk <= 0) b->act = among(.6f, 2.5f);
            continue;
        }
        if (b->act > 0) continue;
        u = rnd();
        if (u < .42f) { b->walk = among(.8f, 3.2f); b->way = fabsf(b->way) > 2 ? b->way : among(-1.2f, 1.2f); }
        else if (u < .58f) { b->nod_to = -1.25f; b->act = .45f; }           /* something in the sand */
        else { b->look_to = among(-1.5f, 1.5f); b->nod_to = among(-.12f, .15f); b->act = among(.8f, 3.4f); }
    }
}

/* ------------------------------------------------------------ bending it */
static void rot(float *a, float *b, float s, float c) { float t = *a * c - *b * s; *b = *a * s + *b * c; *a = t; }      /* a turns towards b */
static void bend(const gull_t *b) {
    int i, k; corner_t *o; float ps = sinf(b->pitch), pc = cosf(b->pitch), rs = sinf(b->roll), rc = cosf(b->roll), hs, hc, ls = sinf(b->look), lc = cosf(b->look), fs = sinf(b->face), fc = cosf(b->face);
    float open = smooth(.12f, .85f, b->open), beat = sinf(b->beat), late = sinf(b->beat - .85f), a1 = .17f * (1 - b->flap) + b->flap * (.16f + .62f * beat) + (1 - open) * .5f, a2 = -.09f * (1 - b->flap) + b->flap * (-.02f + .80f * late) + (1 - open) * .3f, in = 1 - .16f * b->flap * fmaxf(cosf(b->beat), 0);
    float s1 = sinf(a1), c1 = cosf(a1), s2 = sinf(a2), c2 = cosf(a2), high = b->state == SEA ? .050f : b->legs * .225f, hp = -b->pitch * .8f + b->nod, elbow = .36f * in;
    hs = sinf(hp); hc = cosf(hp);
    if (nout + nmesh > outcap) { outcap = (nout + nmesh) * 2; out = realloc(out, sizeof *out * outcap); }
    o = out + nout; nout += nmesh;
    for (i = 0; i < nmesh; i++, o++) {
        const rest_t *r = &mesh[i]; float p[3], n[3]; memcpy(p, r->p, 12); memcpy(n, r->n, 12);
        if (r->group == BODY) {
            float w = smooth(.10f, .27f, p[0]), nw = smooth(.07f, .30f, p[0]);
            if (w > 0) { float a[3] = { p[0] - .19f, p[1] - .02f, p[2] }, m[3] = { n[0], n[1], n[2] }; rot(&a[0], &a[1], hs, hc); rot(&m[0], &m[1], hs, hc); rot(&a[0], &a[2], ls, lc); rot(&m[0], &m[2], ls, lc); a[0] += .19f; a[1] += .02f; for (k = 0; k < 3; k++) { p[k] += (a[k] - p[k]) * w; n[k] += (m[k] - n[k]) * w; } }
            p[1] += b->lift * nw * .125f; p[0] -= b->lift * nw * .085f;
        } else if (r->group == WING) {
            float z = fabsf(p[2]) * in, side = p[2] < 0 ? -1.0f : 1.0f, y, zz; if (open < .03f) { memset(p, 0, 12); goto done; }
            p[0] = p[0] * (.55f + .45f * open) - (1 - open) * z * .62f; z *= open; p[0] -= (1 - in) * z * .8f;
            if (z < elbow) { y = z * s1; zz = z * c1; n[1] = c1; n[2] = -side * s1; } else { y = elbow * s1 + (z - elbow) * s2; zz = elbow * c1 + (z - elbow) * c2; n[1] = c2; n[2] = -side * s2; }
            { float t = smooth(elbow - .12f, elbow + .12f, z); n[1] = c1 + (c2 - c1) * t; n[2] = -side * (s1 + (s2 - s1) * t); }
            p[1] += .045f + y; p[2] = side * (.055f + zz);
        } else if (r->group == FOLDED) { if (open > .35f) { memset(p, 0, 12); goto done; } }
        else if (r->group == TAIL) p[2] *= 1 + 1.3f * open * (.4f + .6f * r->q[0]);
        else {
            float side = r->q[2], sw = b->walk > 0 ? sinf(b->stride * PI + (side > 0 ? 0 : PI)) : 0, up = b->walk > 0 ? fmaxf(cosf(b->stride * PI + (side > 0 ? 0 : PI)), 0) * .035f : 0; if (b->legs < .15f || b->state == SEA) { memset(p, 0, 12); goto done; }
            if (p[1] > .5f) p[1] = high - .075f; else { p[0] += .065f * sw; p[1] += up; } if (b->state == PATH) { p[0] += (p[1] < .1f ? .06f : 0); }
        }
        if (r->group != LEG) { rot(&p[0], &p[1], ps, pc); rot(&n[0], &n[1], ps, pc); rot(&p[1], &p[2], -rs, rc); rot(&n[1], &n[2], -rs, rc); p[1] += high; }
    done:
        o->p[0] = b->p[0] + (p[0] * fc - p[2] * fs) * b->size; o->p[2] = b->p[2] + (p[0] * fs + p[2] * fc) * b->size; o->p[1] = b->p[1] - p[1] * b->size;
        o->n[0] = n[0] * fc - n[2] * fs; o->n[2] = n[0] * fs + n[2] * fc; o->n[1] = -n[1]; memcpy(o->q, r->q, 16); o->own[0] = (float)b->young; o->own[1] = b->own; o->own[2] = (float)winter; o->own[3] = 0;
    }
}

/* ------------------------------------------------------------ painting it */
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
"const vec3 WHITE = vec3(0.98, 0.98, 0.97), GREY = vec3(0.63, 0.68, 0.74), BLACK = vec3(0.09, 0.09, 0.11);\n"
"vec3 brown(vec2 p) { float m = noise(p) * 0.6 + 0.4 * noise(p * 2.3 + 7.0); return mix(vec3(0.53, 0.45, 0.37), vec3(0.76, 0.69, 0.60), smoothstep(0.25, 0.70, m)); }\n"
"void main() {\n"
"  int what = int(f_q.w + 0.5); bool young = f_own.x > 0.5; vec3 n = normalize(f_n), c = WHITE; bool back = dot(n, u_eye) > 0.0; float t = f_q.x, v = f_q.y, glow = 0.0, shine = 0.0;\n"
"  if (what == 1) {\n"
"    float mantle = smoothstep(0.15, 0.40, v) * smoothstep(0.165, 0.115, t) * smoothstep(-0.27, -0.20, t); c = mix(WHITE, GREY, mantle);\n"
"    if (f_own.z > 0.5) c = mix(c, vec3(0.62, 0.57, 0.51), 0.55 * smoothstep(0.52, 0.72, noise(vec2(t * 60.0, v * 15.0 + f_q.z * 6.0))) * smoothstep(0.17, 0.24, t) * smoothstep(-0.75, -0.2, v));\n"
"    if (young) c = mix(mix(vec3(0.88, 0.85, 0.80), brown(vec2(t * 44.0, v * 7.0 + f_q.z * 4.0)), 0.75), vec3(0.90, 0.87, 0.82), 0.45 * smoothstep(0.24, 0.32, t));\n"
"  } else if (what == 2 || what == 3) {\n"
"    bool fold = what == 3; float quill = abs(fract(fold ? v * 6.0 - t * 2.0 : t * 15.0 + v * 0.8) - 0.5) * 2.0, tip = fold ? smoothstep(0.66, 0.70, t) : smoothstep(0.735, 0.765, t - 0.09 * (v - 0.5)); c = GREY * (1.0 - 0.10 * smoothstep(0.72, 1.0, quill));\n"
"    if (fold) c = mix(c, WHITE, 0.9 * smoothstep(0.80, 0.86, v) * smoothstep(0.42, 0.50, t) * (1.0 - tip)); else { c = mix(c, WHITE, smoothstep(0.84, 0.90, v) * (1.0 - tip)); c = mix(c, WHITE, 0.7 * smoothstep(0.08, 0.03, v)); }\n"
"    c = mix(c, BLACK, tip); if (fold) { for (int i = 0; i < 3; i++) c = mix(c, WHITE, spot(vec2(t, v), vec2(0.78 + 0.075 * float(i), 0.62), vec2(0.012, 0.13))); } else { c = mix(c, WHITE, spot(vec2(t, v), vec2(0.925, 0.55), vec2(0.026, 0.26))); c = mix(c, WHITE, smoothstep(0.985, 0.993, t)); }\n"
"    if (young) c = mix(brown(vec2(t * 26.0, v * 8.0)) * (1.0 - 0.18 * smoothstep(0.6, 1.0, quill)), vec3(0.22, 0.18, 0.16), max(tip, fold ? 0.0 : 0.75 * smoothstep(0.76, 0.84, v)));\n"
"    if (!fold && back) { c = mix(young ? vec3(0.74, 0.68, 0.61) : vec3(0.95, 0.96, 0.97), c, young ? 0.35 : 0.22 + 0.60 * tip); } glow = fold ? 0.0 : 0.30;\n"
"  } else if (what == 4) { c = WHITE * (1.0 - 0.08 * smoothstep(0.7, 1.0, abs(fract(v * 3.0) - 0.5) * 2.0)); if (young) c = mix(c, vec3(0.28, 0.22, 0.18), smoothstep(0.45, 0.62, t) * smoothstep(1.02, 0.93, t)); glow = 0.2; }\n"
"  else if (what == 5) { c = young ? mix(vec3(0.42, 0.34, 0.32), vec3(0.12), smoothstep(0.45, 0.6, t)) : vec3(0.97, 0.76, 0.18); if (!young) c = mix(c, vec3(0.86, 0.18, 0.10), smoothstep(0.52, 0.60, t) * smoothstep(0.86, 0.78, t) * smoothstep(-0.25, -0.45, v)); }\n"
"  else if (what == 6) { c = mix(vec3(0.03), young ? vec3(0.10, 0.08, 0.07) : vec3(0.95, 0.86, 0.45), smoothstep(0.52, 0.60, t)); c = mix(c, young ? vec3(0.10) : vec3(0.80, 0.42, 0.14), smoothstep(0.84, 0.90, t)); shine = spot(vec2(v, f_q.z) * t, vec2(0.2, 0.28), vec2(0.17)); }\n"
"  else c = mix(vec3(0.92, 0.60, 0.58), vec3(0.96, 0.68, 0.64), v);\n"
"  if (back) n = -n; float d = dot(n, normalize(u_sunny)), sky = 0.5 - 0.5 * n.y, form = 0.66 + 0.20 * sky + 0.30 * max(d, 0.0) * mix(0.4, 1.0, f_open) + glow * max(-d, 0.0) * f_open;\n"
"  c *= f_light * form * mix(vec3(0.93, 0.97, 1.03), vec3(1.0), clamp(d, 0.0, 1.0)); o = vec4(min(c + shine * 0.9, vec3(1.0)), 0.0);\n"
"}\n";
static int init(void) {
    static int done; int i; if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "gulls"); if (!prog) return 0;
    make(); gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ebo); gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof *ix * nix, ix, GL_STATIC_DRAW); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, p)); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, n)); gl.VertexAttribPointer(2, 4, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, q)); gl.VertexAttribPointer(3, 4, GL_FLOAT, 0, sizeof(corner_t), (void *)offsetof(corner_t, own));
    for (i = 0; i < 4; i++) gl.EnableVertexAttribArray(i);
    rt_log("gulls: %d triangles on %d corners\n", nix / 3, nmesh); done = 1; return 1;
}
int gulls_ready(void) { return gpu_gl && port_gulls && outdoors() && RD16(AREA_PLACE) == SEA_PLACE && init(); }
static void step(const view_t *v);
void gulls_step(const view_t *v) { MIRROR(MR_GULLS, since, PIECE(gull), PIECE(ngull), PIECE(seed), PIECE(clock_), PIECE(since)); if (mirror_new) { static const span_t s[] = { { 0, 4 }, { 0, 4 }, { 0, 1 }, { 0, 1 } }; guard_list(gull, sizeof *gull, GULLS, s, 4); ngull = guard_int(ngull, 0, GULLS); guard_floats(&clock_, 4, 1e9f); } step(v); TRACE('g', gull, ngull, state); }
static void step(const view_t *v) {
    u32 d = vblank_count - since; float p[3]; int k, w = RD16(WEATHER), now = wings_land() * 64 + RD16(SEASON + 2); static int was = -1; since = vblank_count; (void)v;
    for (k = 0; k < 3; k++) p[k] = (float)(s32)RD32(HERO + k * 4);
    minutes = RD16(HOUR) * 60 + RD16(MINUTE); stormy = w == 3 || w == 4; winter = (RD16(SEASON) & 3) == 3;
    if (!ngull || now != was || (d > 120 && hypotf(p[0] - hero[0], p[2] - hero[2]) > 600)) {        /* a while in the menu changes nothing */
        was = now; seed = getenv("HMBTN_SEED") ? (u32)atoi(getenv("HMBTN_SEED")) * 2654435761u | 1 : (seed ^ vblank_count * 2654435761u ^ (u32)SDL_GetPerformanceCounter()) | 1; for (k = 0; k < 8; k++) rnd(); memcpy(hero, p, 12); hero_speed = 0; arrive(); d = 1; }      /* he comes to the beach */
    if (d > 120) d = 1;
    hero_speed += (hypotf(p[0] - hero[0], p[2] - hero[2]) / (d ? d : 1) * 60 - hero_speed) * .2f; memcpy(hero, p, 12);
    men_in(); for (; d; d--) live(); men_out();
    { static int on = -1; static char was_[GULLS + 1]; char b[GULLS + 1] = ""; if (on < 0) on = getenv("HMBTN_GULLLOG") != 0; if (on) { for (k = 0; k < ngull; k++) b[k] = "-sPSW"[gull[k].state]; if (strcmp(b, was_)) { strcpy(was_, b); rt_log("gulls: %d:%02d %s\n", minutes / 60, minutes % 60, b); } } }        /* tests: -: away, s: sails, P: comes down or goes up, S: on the sand, W: on the water */
}
static int seen(const view_t *v, const float *p, float pad) {
    float z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2], x, y; if (z < v->h * .5f) return 0;
    x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z;
    return x > v->x1 - pad && x < v->x2 + pad && y > v->y1 - pad && y < v->y2 + pad;
}
void gulls_draw(const view_t *v, int sunny) {
    static const float still[3] = { -.60f, -.75f, -.28f }; const float *s = sunny ? sun_dir : still; float who[GULLS][8]; int i, n = 0;
    nout = 0;
    for (i = 0; i < ngull; i++) {
        const gull_t *b = &gull[i]; float *w = who[n], open = smooth(.12f, .85f, b->open); if (b->state == GONE) continue;
        if (seen(v, b->p, 40)) bend(b);
        if (b->state == SEA || !seen(v, b->p, 260)) continue;
        memcpy(w, b->p, 12); w[1] -= b->size * (.12f + .12f * b->legs); w[3] = b->face; w[4] = b->size * .46f; w[5] = b->size * .10f; w[6] = b->size * 1.1f * open * cosf(b->flap * .6f * sinf(b->beat)); w[7] = b->size * .13f; n++;
    }
    if (n) wings_shadows(v, sunny, (const float (*)[8])who, n);
    if (wings_shade == 1) return;
    if (!nout) return;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *out * nout, out, GL_STREAM_DRAW);
    gl.UseProgram(prog); gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), v->m[6], v->m[7], v->m[8]);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    for (i = 0; i < nout / nmesh; i++) gl.DrawElementsBaseVertex(GL_TRIANGLES, nix, GL_UNSIGNED_SHORT, 0, i * nmesh);
}
