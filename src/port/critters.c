/* The small animals of the land. All of them are only there to be seen: they cannot be
 * caught, they do not touch the crops, and none of them minds the player as long as he keeps
 * away. They live where they would live, at the hours and in the seasons that are theirs:
 *
 *   squirrels    in the forest and among the firs by day, most in autumn; on the ground they are
 *                never far from a trunk, and up it they go
 *   rabbits      on the meadow, in the forest and along the farm, early and towards evening
 *                (in winter all day, and they leave tracks)
 *   frogs        on the banks of the river, the pond and the lake in spring and summer
 *   dragonflies  over the water on clear summer days
 *   a hedgehog   on summer and autumn nights
 *   crabs        on the beach in summer
 *   ducks        on the lake, until it freezes
 *
 * Their places are drawn by lot from the whole map when he comes there; where he walks makes no
 * difference to them, but for keeping out of his way. critshape.h makes their bodies. */
#include <math.h>
#include "tracks.h"
#include "amount.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "critters.h"
#include "mirror.h"
#include "lilies.h"
#include "gulls.h"
#include "wings.h"
#include "water.h"
#include "hotspring.h"
#include "snow.h"
#include "sun.h"
#include "wind.h"

int port_critters = 1;
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define PI 3.14159265f
#define DT (1 / 60.0f)

static u32 seed = 0x7A3D91C5;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float apart(float a, float b) { return fmodf(b - a + 9 * PI, 2 * PI) - PI; }     /* the short way from a to b */
static void ease(float *x, float to, float part) { *x += (to - *x) * part; }
#include "critshape.h"

/* ------------------------------------------------------------ what they do */
enum { FREE_, REST, WALK, FLEE, CLIMB, HIDDEN, DOWN, LEAP, COMES };
typedef struct {
    int kind, state, tree, count, look_out, out_of_sight; float p[3], face, size, own, wait, act, t, T, speed, hop, amp, len;     /* hop: where in a hop it is, below 0 none */
    float look, look_to, nod, nod_to, stand, stand_to, run, curl, sink, lean, tilt, beat, way, home[2], from[3], to[3], up, round_, puff, ear, alarm;
} beast_t;
#define MOST 36
static beast_t beast[MOST + 1]; static puss_t puss; static int minutes, season, weather, eye_on; static float hero[3], hero_speed, clock_; static u32 since; static view_t eye; MIRROR_MEN
static struct { float x, z, much; u32 at; } ring[6]; static int nring;

static int seen(const float *p, float pad) {
    const view_t *v = &eye; float z, x, y; if (!eye_on) return 0; if (he_sees(p[0], p[2])) return 1;
    z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2]; if (z < v->h * .5f) return 0;
    x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z;
    return x > v->x1 - pad && x < v->x2 + pad && y > v->y1 - pad && y < v->y2 + pad;
}
static int calm; static float big = 1;      /* tests: they do not mind him; how much larger they are */
static float hero_far(const float *p) { float d = hypotf(p[0] - hero[0], p[2] - hero[2]); if (calm) return 5000; return both__ && he_here__ ? fminf(d, fminf(hypotf(p[0] - he__.p[0], p[2] - he__.p[2]), hypotf(p[0] - me__.p[0], p[2] - me__.p[2]))) : d; }
static float from_hero(const float *p) { return atan2f(p[2] - hero[2], p[0] - hero[0]); }
static void rise(float x, float z, float much) { ring[nring].x = x; ring[nring].z = z; ring[nring].much = much; ring[nring].at = vblank_count; nring = (nring + 1) % 6; }
void critters_rises(float r[4][4]) {
    int i, k, n = 0; if (!critters_ready()) return;
    for (i = 0; i < 6 && n < 4; i++) { int j = (nring + 5 - i) % 6; float age = (vblank_count - ring[j].at) / 60.0f; if (ring[j].much <= 0 || age > 2.6f) continue; for (k = n; k < 4 && r[k][3] > 0; k++) {} if (k == 4) return; r[k][0] = ring[j].x; r[k][1] = ring[j].z; r[k][2] = age; r[k][3] = ring[j].much; n = k + 1; }
}
void critters_wakes(float w[3][4]) {
    int i, n = 0; if (!critters_ready()) return;
    for (i = 0; i < MOST && n < 3; i++) { const beast_t *b = &beast[i]; if (!b->state || b->kind != DUCK || b->speed < 8 || !seen(b->p, 200)) continue; w[n][0] = b->p[0]; w[n][1] = b->p[2]; w[n][2] = b->face; w[n][3] = smooth(8, 95, b->speed) * (1 + .5f * smooth(110, 230, b->speed)); n++; }
}
/* how many of a kind there are here now */
static int usual(int kind) {
    int place = RD16(AREA_PLACE), day = minutes >= 360 && minutes < 1080, wild = weather == 3 || weather == 4; static int only = -2;
    if (only == -2) only = getenv("HMBTN_CRITTERONLY") ? atoi(getenv("HMBTN_CRITTERONLY")) : -1;      /* tests */
    if (kind == CAT || (only >= 0 && only != kind)) return 0;
    if (big > 1) return 3;
    switch (kind) {
    case RABBIT: if (wild || weather == 1 || !((minutes >= 300 && minutes < 600) || (minutes >= 960 && minutes < 1230) || (season == 3 && day))) return 0; return place == 1 ? 4 : place == 52 ? 4 : place == 14 ? 3 : 0;
    case SQUIRREL: { static const int n[4] = { 1, 1, 4, 0 }; return day && !wild && weather != 1 && (place == 14 || place == 52) ? n[season] : 0; }
    case FROG: return season > 1 ? 0 : (place == 1 ? 4 : place == 13 ? 4 : place == 12 ? 2 : 0) + (weather == 1 && (place == 1 || place == 13) ? 2 : 0);
    case DRAGONFLY: return season == 1 && !weather && minutes >= 510 && minutes < 1050 ? (place == 1 ? 4 : place == 13 ? 4 : place == 12 ? 3 : 0) : 0;
    case HEDGEHOG: return (season == 1 || season == 2) && !weather && (minutes >= 1140 || minutes < 300) ? (place == 1 ? 2 : place == 52 || place == 14 ? 1 : 0) : 0;
    case CRAB: return place == 44 && season == 1 && !weather && minutes >= 420 && minutes < 1140 ? 6 : 0;
    case DUCK: return place == 13 && season != 3 ? 3 : 0;
    }
    return 0;
}
static int wanted(int kind) { return (usual(kind) * port_amount[AM_CRITTERS] + 99) / 100; }        /* the slider */
static float ground(float x, float z) { return wings_top(x, z) - (snow_ready() ? snow_top(x, z) : 0); }
static int spot(const beast_t *me, float x, float z, float *q) { (void)me; return wings_spot(x, z, q); }
static int sandy(float x, float z, float *q) { return wings_spot(x, z, q) && q[1] > 500 && q[1] < 900; }
static int taken(const beast_t *me, float x, float z, float r) { int i; for (i = 0; i < MOST; i++) if (&beast[i] != me && beast[i].state && beast[i].kind == me->kind && hypotf(beast[i].p[0] - x, beast[i].p[2] - z) < r) return 1; return 0; }
static void anywhere(float *x, float *z) { float b[4]; wings_box(b); *x = among(b[0], b[2]); *z = among(b[1], b[3]); }
static int near_water(float x, float z, float r) { int i; for (i = 0; i < 12; i++) if (water_covers(x + cosf(i * PI / 6) * r, z + sinf(i * PI / 6) * r)) return 1; return 0; }
/* a frog's place on the bank: p, and where it jumps into the water: w */
static int bank(const beast_t *me, float *p, float *w) {
    int i, k; float b[4], y, x, z, a, d, q[3];
    if (lilies_ready() && rnd() < .40f) for (i = 0; i < 12; i++) {         /* a leaf on the water is a good place too */
        for (k = 0; lilies_leaf(k, q, &d); k++) {} if (!k) break; if (!lilies_leaf((int)(rnd() * k), q, &d)) break;
        if (hero_far(q) < 520 || taken(me, q[0], q[2], 260)) continue;
        for (k = 0; k < 16; k++) { a = among(0, 2 * PI); w[0] = q[0] + cosf(a) * (d + 70); w[2] = q[2] + sinf(a) * (d + 70); if (water_wet(w[0], w[2], &y) && !lilies_at(w[0], w[2], 16)) break; } if (k == 16) continue;
        w[1] = y; memcpy(p, q, 12); return 1;
    }
    for (i = 0; i < 700; i++) {
        if (RD16(AREA_PLACE) == 1 && i % 2 && water_body(1)) { water_box(1, b); x = among(b[0], b[2]); z = among(b[1], b[3]); } else anywhere(&x, &z);
        if (!water_wet(x, z, &y) || hotspring_in(x, z)) continue;
        a = among(0, 2 * PI); for (k = 1, d = 0; k < 80; k++) { d = k * 16; if (!water_wet(x + cosf(a) * d, z + sinf(a) * d, &q[1])) break; } if (k == 80) continue;
        q[0] = x + cosf(a) * (d + 46); q[2] = z + sinf(a) * (d + 46); q[1] = wings_top(q[0], q[2]);
        if (q[1] > y + 20 || q[1] < y - 120 || fabsf(wings_top(q[0] + 32, q[2]) - q[1]) > 34 || fabsf(wings_top(q[0] - 32, q[2]) - q[1]) > 34 || fabsf(wings_top(q[0], q[2] + 32) - q[1]) > 34 || fabsf(wings_top(q[0], q[2] - 32) - q[1]) > 34) continue;
        d -= 130; if (d < 0 || !water_wet(x + cosf(a) * d, z + sinf(a) * d, &y)) continue;
        for (k = 0; k < 8; k++) { float g[3]; if (wings_spot(q[0] + cosf(k * PI / 4) * 420, q[2] + sinf(k * PI / 4) * 420, g)) break; } if (k == 8) continue;
        if (hero_far(q) < 640 || taken(me, q[0], q[2], 260)) continue;
        memcpy(p, q, 12); w[0] = x + cosf(a) * d; w[1] = y; w[2] = z + sinf(a) * d; return 1;
    }
    return 0;
}
static int open_water(float x, float z, float r, float *y) { int i; float q; if (!water_wet(x, z, y) || hotspring_in(x, z) || lilies_at(x, z, fminf(r, 90))) return 0; for (i = 0; i < 8; i++) if (!water_wet(x + cosf(i * PI / 4) * r, z + sinf(i * PI / 4) * r, &q)) return 0; return 1; }
static int swim_to(const beast_t *b, float *q, float from, float to) {
    int i, k; float y, shore = 420, here; if (!open_water(b->p[0], b->p[2], 420, &here)) shore = 190; for (i = 0; i < 50; i++) { float a = among(0, 2 * PI), r = among(from, to), x = b->p[0] + cosf(a) * r, z = b->p[2] + sinf(a) * r; for (k = 1; k <= 12; k++) if (!open_water(b->p[0] + (x - b->p[0]) * k / 12, b->p[2] + (z - b->p[2]) * k / 12, shore, &y)) break; if (k <= 12 || !open_water(x, z, i < 40 ? 420 : 190, &y)) continue; q[0] = x; q[1] = y; q[2] = z; return 1; }
    return 0;
}
static int climbable(int i, float *t) { float q[5]; int k = tree_info(i, q); if (k < 0) return -1; return (k == 1 || k == 2 || k == 3 || k == 4 || k == 6) && q[3] > 700 && tree_trunk(i, 100, t); }
static int pick_tree(const float *p, float reach, float *t, int away) {        /* the nearest, or with p 0 any */
    int i, best = -1, r; float q[3], d, bd = 1e9f; for (i = 0; (r = climbable(i, q)) >= 0; i++) { if (!r) continue; if (!p) d = rnd(); else { d = hypotf(q[0] - p[0], q[1] - p[2]); if (d > reach) continue; if (away && cosf(atan2f(q[1] - p[2], q[0] - p[0]) - from_hero(p)) < -.2f) d += 900; } if (d < bd) { bd = d; best = i; memcpy(t, q, 12); } }
    return best;
}

static int settle(beast_t *b, int kind, const beast_t *mate, int hidden) {        /* a new one, somewhere on the map */
    int i; float q[3], w[3], x, z; static int test = -1; static float tx, tz; memset(b, 0, sizeof *b); b->kind = kind; b->own = rnd(); b->hop = -1; b->face = among(0, 2 * PI); b->act = among(.2f, 2); b->size = kinds[kind].size * big * among(.92f, 1.08f);
    if (test < 0) test = getenv("HMBTN_CRITTERAT") && sscanf(getenv("HMBTN_CRITTERAT"), "%f,%f", &tx, &tz) == 2;       /* tests: where they are */
    for (i = 0; i < 400; i++) {
        if (kind == FROG) { if (!bank(b, q, w)) return 0; if (test && i < 300 && hypotf(q[0] - tx, q[2] - tz) > 900) continue; if (hidden && seen(q, 30)) continue; memcpy(b->to, w, 12); b->face = atan2f(w[2] - q[2], w[0] - q[0]) + among(-.7f, .7f); break; }
        if (kind == SQUIRREL) { float t[3]; b->tree = pick_tree(0, 0, t, 0); if (b->tree < 0) return 0; if (test && i < 390 && hypotf(t[0] - tx, t[1] - tz) > 900) continue; q[0] = t[0]; q[2] = t[1]; { float g[5]; tree_info(b->tree, g); q[1] = g[1]; } if (taken(b, t[0], t[1], 300)) continue; b->state = HIDDEN; b->wait = among(.5f, 12); b->up = 300; memcpy(b->p, q, 12); b->home[0] = q[0]; b->home[1] = q[2]; if (test && calm) { b->state = REST; b->wait = 60; b->p[0] += 130 * big + 60; b->p[2] -= 130 * big + 60; b->p[1] = wings_top(b->p[0], b->p[2]); b->home[0] = b->p[0]; b->home[1] = b->p[2]; b->face = among(-1.5f, 0); }
            else if (!hidden && (test || rnd() < .6f)) { int k; for (k = 0; k < 20; k++) { float a = among(0, 2 * PI), d = t[2] + among(150, 420), g[3]; if (!spot(b, t[0] + cosf(a) * d, t[1] + sinf(a) * d, g) || hero_far(g) < 620) continue; memcpy(b->p, g, 12); b->home[0] = g[0]; b->home[1] = g[2]; b->state = REST; b->wait = among(12, 40); break; } }
            return 1; }
        anywhere(&x, &z); if (test) { x = tx + among(-420, 420) * (big > 1 ? 2 : 1); z = tz + among(-420, 420) * (big > 1 ? 2 : 1); } if (mate) { x = mate->p[0] + among(-330, 330) * (kind == DUCK ? 1.7f : 1); z = mate->p[2] + among(-330, 330) * (kind == DUCK ? 1.7f : 1); }
        if (kind == DUCK) { if (!open_water(x, z, i < 300 ? 480 : 190, &q[1])) continue; q[0] = x; q[2] = z; }
        else if (kind == DRAGONFLY) { float y; if (!water_wet(x, z, &y)) continue; q[0] = x; q[1] = y - among(130, 240); q[2] = z; }
        else if (kind == CRAB) { if (!sandy(x, z, q) || !near_water(x, z, 700)) continue; }
        else if (!spot(b, x, z, q) || (!wings_grass(x, z) && !snow_ready())) continue;
        if (hero_far(q) < 620 || (hidden && seen(q, 40)) || taken(b, q[0], q[2], (kind == DUCK ? 340 : 110) * big)) continue;
        break;
    }
    if (i == 400) return 0;
    memcpy(b->p, q, 12); b->state = REST; b->home[0] = q[0]; b->home[1] = q[2]; b->wait = among(1, 8); if (kind == DRAGONFLY) { memcpy(b->to, q, 12); b->state = WALK; } return 1;
}
static void people(int hidden) {        /* as many as there should be */
    int kind, i, n, want; for (kind = 0; kind < SPECIES; kind++) {
        beast_t *mate = 0, *none = 0; want = wanted(kind); for (n = i = 0; i < MOST; i++) if (beast[i].state && beast[i].kind == kind) { n++; mate = &beast[i]; } else if (!beast[i].state && !none) none = &beast[i];
        if (n > want) { for (i = 0; i < MOST; i++) if (beast[i].state && beast[i].kind == kind && (beast[i].state == HIDDEN || !seen(beast[i].p, 60))) { beast[i].state = FREE_; break; } continue; }
        if (n < want && none && !(hidden && rnd() < .5f)) { settle(none, kind, kind == RABBIT && n % 2 ? mate : kind == DUCK ? mate : 0, hidden); if (!hidden) for (n++; n < want; n++) { for (none = 0, i = 0; i < MOST; i++) if (beast[i].state && beast[i].kind == kind) mate = &beast[i]; else if (!beast[i].state && !none) none = &beast[i]; if (none) settle(none, kind, (kind == RABBIT && n % 2) || kind == DUCK ? mate : 0, 0); } }
    }
}

static int step_on(beast_t *b, float go) {      /* a step over the ground, if there is some */
    float q[3], x = b->p[0] + cosf(b->face) * go, z = b->p[2] + sinf(b->face) * go; if (!(b->kind == CRAB ? sandy(x, z, q) : spot(b, x, z, q))) return 0;
    { float ahead = ground(x + cosf(b->face) * b->size * .3f, z + sinf(b->face) * b->size * .3f), back = ground(x - cosf(b->face) * b->size * .3f, z - sinf(b->face) * b->size * .3f); ease(&b->tilt, clampf(atan2f(back - ahead, b->size * .6f), -.7f, .7f), .2f); }
    b->p[0] = x; b->p[2] = z; b->p[1] += clampf(ground(x, z) - b->p[1], -9, 9); return 1;
}
static void steer(beast_t *b, float want, float most) { b->face += clampf(apart(b->face, want), -most * DT, most * DT); }

static void tracks(const beast_t *b) {      /* two long prints beside each other, two small ones behind */
    float c = cosf(b->face), s = sinf(b->face), n = b->size, x = b->p[0], z = b->p[2]; int k; if (!snow_ready() || snow_ground(x, z) < b->p[1] - 80) return;       /* under a roof: the print would show up on it */
    (void)k; tracks_rabbit(x, z, c, s, n, 1);
}
/* one hop, or bound: along the ground and through the air */
static int hopping(beast_t *b, float T) { float go; if (b->hop < 0) return 0; go = b->len * DT / T; if (!step_on(b, go)) { b->way = b->face + among(1.6f, 2.6f) * (b->own < .5f ? -1 : 1); b->alarm = fmaxf(b->alarm, .01f); } b->hop += DT / T; if (b->hop >= 1) { b->hop = -1; if (b->kind == RABBIT) tracks(b); return 2; } return 1; }

static void rabbit(beast_t *b) {
    float far_ = hero_far(b->p), u; int r;
    if (b->state != FLEE && far_ < 470 + hero_speed * .35f) { b->state = FLEE; b->way = from_hero(b->p) + among(-.4f, .4f); b->t = 0; b->T = among(2.6f, 3.8f); if (b->hop < 0) b->act = 0; }
    if (b->state == FLEE) {
        b->stand_to = 0; b->nod_to = 0; b->look_to = 0; ease(&b->ear, 1, .15f); b->t += DT; steer(b, b->way, 9); r = hopping(b, .27f); if (r == 1) return;
        if (b->t > b->T || far_ > 1900) { b->state = REST; b->act = among(1, 3); b->stand_to = 1; b->home[0] = b->p[0]; b->home[1] = b->p[2]; b->wait = 0; return; }
        b->way = from_hero(b->p) + (rnd() < .3f ? among(-1.1f, 1.1f) : among(-.35f, .35f)); { float q[3]; int k; for (k = 0; k < 12 && !(spot(b, b->p[0] + cosf(b->way) * 230, b->p[2] + sinf(b->way) * 230, q) && spot(b, b->p[0] + cosf(b->way) * 110, b->p[2] + sinf(b->way) * 110, q)); k++) b->way = from_hero(b->p) + (k & 1 ? -1 : 1) * (.35f + k * .17f); }
        b->hop = 0; b->amp = 1; b->len = b->size * among(1.15f, 1.4f); return;
    }
    if (b->hop >= 0) { steer(b, b->way, 5); if (hopping(b, .36f) == 2) { if (--b->count > 0) b->act = among(.05f, .30f); else { b->state = REST; b->act = among(.4f, 2); } } return; }
    b->act -= DT; if (far_ < 900) { b->stand_to = 1; b->look_to = clampf(apart(b->face, from_hero(b->p) + PI), -1.0f, 1.0f); b->nod_to = 0; ease(&b->ear, 1, .1f); if (b->act < .5f) b->act = .5f; return; }      /* it has seen him: sits up and looks */
    ease(&b->ear, .55f + .3f * sinf(clock_ * .7f + b->own * 20), .05f); if (b->stand_to < .5f && b->state == REST) b->nod_to = -.55f + .05f * sinf(clock_ * 19 + b->own * 9);
    if (b->act > 0) return;
    if (b->state == WALK && b->count > 0) { b->hop = 0; b->amp = .45f; b->len = b->size * among(.40f, .60f); return; }
    u = rnd();
    if (u < .45f) { b->state = WALK; b->count = 1 + (int)(rnd() * 5); b->way = hypotf(b->p[0] - b->home[0], b->p[2] - b->home[1]) > 700 ? atan2f(b->home[1] - b->p[2], b->home[0] - b->p[0]) : b->face + among(-1.4f, 1.4f); b->stand_to = 0; b->nod_to = 0; b->look_to = 0; b->act = .15f; }
    else if (u < .62f) { b->stand_to = 1; b->nod_to = 0; b->look_to = among(-.8f, .8f); b->act = among(1.5f, 4); }
    else { b->stand_to = 0; b->look_to = among(-.3f, .3f); b->act = among(1.5f, 5); }
}
static void onto(beast_t *b) {      /* its place on the trunk */
    float t[3], g[5]; tree_info(b->tree, g); tree_trunk(b->tree, b->up, t); b->p[0] = t[0] + cosf(b->round_) * t[2]; b->p[2] = t[1] + sinf(b->round_) * t[2]; b->p[1] = g[1] - b->up;
}
static float crown(int i) { float g[5]; tree_info(i, g); return clampf(g[3] * .30f, 260, 620); }       /* from there on the leaves hide it */
static void squirrel(beast_t *b) {
    float far_ = hero_far(b->p), t[3], u; int r;
    if (b->state == HIDDEN) {
        if ((b->wait -= DT) > 0) return; tree_trunk(b->tree, 100, t); { float q[3] = { t[0], 0, t[1] }; if (hero_far(q) < 900) { b->wait = among(1, 4); return; } }
        b->state = DOWN; b->up = crown(b->tree); b->round_ = -PI / 4 + among(-1.1f, 1.1f); b->t = 0; b->run = 1; onto(b); return;
    }
    if (b->state == CLIMB || b->state == DOWN) {
        float v = b->state == CLIMB ? (b->alarm > 0 ? 620 : 380) : -300; b->t += DT; if (b->state == DOWN && fmodf(b->t + b->own, 1.1f) < .35f && b->up > 90) v = 0;       /* it stops and looks */
        if (b->state == DOWN && far_ < 480) { b->state = CLIMB; b->alarm = 1; }
        b->up += v * DT; b->hop = v ? fmodf(fmaxf(b->hop, 0) + DT * 6.5f, 1) : 0; b->amp = v ? .55f : 0; b->round_ += v / 380 * DT * (b->own < .5f ? .5f : -.5f); onto(b); ease(&b->run, 1, .2f); b->stand_to = 0; b->nod_to = v ? 0 : .5f; b->look_to = v ? 0 : .5f * sinf(clock_ * 2);
        if (b->state == CLIMB && b->up > crown(b->tree)) { b->state = HIDDEN; b->wait = b->alarm > 0 ? among(9, 25) : among(4, 18); b->alarm = 0; b->hop = -1; tree_rustle(b->p, 1); }
        if (b->state == DOWN && b->up < b->size * .35f) { b->state = REST; b->act = .15f; b->count = 0; b->hop = -1; b->face = b->round_; b->p[0] += cosf(b->round_) * b->size * .4f; b->p[2] += sinf(b->round_) * b->size * .4f; b->p[1] = ground(b->p[0], b->p[2]); b->home[0] = b->p[0]; b->home[1] = b->p[2]; b->wait = among(14, 40); }
        return;
    }
    b->wait -= DT;
    if (far_ < 560 + hero_speed * .3f && b->alarm <= 0) { b->alarm = 1; b->tree = pick_tree(b->p, 1e8f, t, 1); }
    if (b->alarm > 0 || b->wait < 0) {        /* to the trunk and up */
        tree_trunk(b->tree, 30, t); { float dx = t[0] - b->p[0], dz = t[1] - b->p[2], l = hypotf(dx, dz); steer(b, atan2f(dz, dx), 14); b->stand_to = b->nod_to = b->look_to = 0; ease(&b->run, 1, .2f);
          if (l < t[2] + b->size * .55f) { b->state = CLIMB; b->up = b->size * .3f; b->round_ = atan2f(-dz, -dx); { float side = apart(-PI / 4, b->round_); if (fabsf(side) > 1.25f) b->round_ += clampf(-side * .4f, -.8f, .8f); } onto(b); return; }
          if (b->hop < 0) b->hop = 0; b->hop += DT / .20f; if (b->hop >= 1) b->hop -= 1; b->amp = .9f; l = (b->alarm > 0 ? 640 : 430) * DT; b->p[0] += cosf(b->face) * l; b->p[2] += sinf(b->face) * l; b->p[1] += clampf(ground(b->p[0], b->p[2]) - b->p[1], -12, 12); }
        return;
    }
    if (b->hop >= 0) { steer(b, b->way, 10); r = hopping(b, .21f); ease(&b->run, 1, .2f); if (r == 2) { if (--b->count > 0) { b->hop = 0; if (rnd() < .4f) b->way += among(-.5f, .5f); } else b->act = among(.2f, .9f); } return; }
    ease(&b->run, 0, .10f); if ((b->act -= DT) > 0) { if (b->stand_to > .5f) b->nod_to = -.15f + .10f * sinf(clock_ * 17 + b->own * 9); return; }
    u = rnd();
    if (u < .55f) { b->count = 2 + (int)(rnd() * 4); b->hop = 0; b->amp = .75f; b->len = b->size * among(.7f, .95f); b->way = hypotf(b->p[0] - b->home[0], b->p[2] - b->home[1]) > 480 ? atan2f(b->home[1] - b->p[2], b->home[0] - b->p[0]) : b->face + among(-1.5f, 1.5f); b->stand_to = b->nod_to = b->look_to = 0; }
    else if (u < .85f) { b->stand_to = 1; b->look_to = among(-.4f, .4f); b->act = among(2, 5.5f); }        /* sits up with something in its paws */
    else { b->stand_to = 0; b->nod_to = -.7f; b->act = among(.8f, 2); }           /* digs */
}
static void leap(beast_t *b, const float *to, float T, int then) { memcpy(b->from, b->p, 12); memcpy(b->to, to, 12); b->t = 0; b->T = T; b->state = LEAP; b->count = then; b->way = atan2f(to[2] - b->p[2], to[0] - b->p[0]); }
static void frog(beast_t *b) {
    float far_ = hero_far(b->p), q[3], w[3];
    b->puff = fmaxf(b->puff - DT, 0);
    if (b->state == LEAP) {
        float s, h = hypotf(b->to[0] - b->from[0], b->to[2] - b->from[2]) * .42f + 14; int k; b->t += DT; steer(b, b->way, 12); if (b->t < .10f) return; s = clampf((b->t - .10f) / b->T, 0, 1); for (k = 0; k < 3; k++) b->p[k] = b->from[k] + (b->to[k] - b->from[k]) * s; b->p[1] -= h * 4 * s * (1 - s); b->hop = s;
        if (s < 1) return;
        b->hop = -1; memcpy(b->p, b->to, 12); if (b->count == HIDDEN) { rise(b->p[0], b->p[2], 1.5f); nature_frog(b->p, 1); b->state = HIDDEN; b->wait = among(7, 26); } else { b->state = REST; b->act = among(1, 5); memcpy(b->to, b->home, 8); }
        return;
    }
    if (b->state == HIDDEN) {          /* down there. It comes up again elsewhere, when nobody is near */
        if ((b->wait -= DT) > 0) return; b->wait = among(1, 4); if (!bank(b, q, w)) return;
        if (seen(w, 0)) { memcpy(b->p, w, 12); rise(w[0], w[2], 1.0f); nature_frog(w, 1); b->home[0] = w[0]; b->home[1] = w[2]; leap(b, q, .42f, REST); b->face = b->way; } else { memcpy(b->p, q, 12); b->state = REST; b->face = among(0, 2 * PI); }
        memcpy(b->from, w, 12); b->look = 0; { b->home[0] = w[0]; b->home[1] = w[2]; } return;
    }
    if (far_ < 400 + hero_speed * .25f) { float y; w[0] = b->home[0]; w[2] = b->home[1]; if (!water_wet(w[0], w[2], &y)) { b->state = FREE_; return; } w[1] = y + 6; leap(b, w, .40f, HIDDEN); return; }
    if (water_wet(b->p[0], b->p[2], &q[1])) {         /* on a leaf: it lies level, and when it is gone so is the frog */
        if (!lilies_at(b->p[0], b->p[2], 0)) { b->act = 0; w[0] = b->home[0]; w[2] = b->home[1]; w[1] = q[1] + 6; leap(b, w, .40f, HIDDEN); return; } ease(&b->tilt, 0, .1f);
    } else ease(&b->tilt, clampf(atan2f(ground(b->p[0] - cosf(b->face) * 26, b->p[2] - sinf(b->face) * 26) - ground(b->p[0] + cosf(b->face) * 26, b->p[2] + sinf(b->face) * 26), 52), -.5f, .5f), .1f);
    if ((b->act -= DT) > 0) return; b->act = among(1.5f, 7);
    if (rnd() < (weather == 1 ? .75f : minutes >= 1080 || minutes < 300 ? .6f : .12f)) { b->puff = 1.5f; nature_frog(b->p, 0); }
    else if (rnd() < .35f) b->face += among(-.9f, .9f);
}
static void dragonfly(beast_t *b) {
    float d[3], l, far_ = hero_far(b->p), y; int k, i; b->beat += DT; b->act -= DT;
    if (far_ < 330 && b->t <= 0) { b->act = 0; b->t = .7f; } b->t -= DT;
    if (b->act <= 0) {
        for (i = 0; i < 60; i++) { float a = b->t > 0 ? from_hero(b->p) + among(-1, 1) : among(0, 2 * PI), r = among(120, 620), x = b->p[0] + cosf(a) * r, z = b->p[2] + sinf(a) * r; if (hypotf(x - b->home[0], z - b->home[1]) > 1300 || !water_wet(x, z, &y) || hotspring_in(x, z) || hypotf(x - hero[0], z - hero[2]) < 380) continue; b->to[0] = x; b->to[2] = z; b->to[1] = fminf(y, wings_top(x, z)) - among(110, 260); break; }
        b->act = among(1.2f, 4.2f); if (i == 60) b->act = .3f;
    }
    for (l = 0, k = 0; k < 3; k++) { d[k] = b->to[k] - b->p[k]; l += d[k] * d[k]; } l = sqrtf(l);
    { float v = clampf(l * 5.5f, 0, 980); ease(&b->speed, v, v > b->speed ? .13f : .35f); }
    if (l > 1) for (k = 0; k < 3; k++) b->p[k] += d[k] / l * fminf(b->speed * DT, l);
    if (l > 25) steer(b, atan2f(d[2], d[0]), 11); else b->face += .35f * sinf(clock_ * 1.7f + b->own * 30) * DT;
    ease(&b->lean, -.35f * clampf(b->speed / 900, 0, 1), .15f);
}
static void hedgehog(beast_t *b) {
    float far_ = hero_far(b->p); int fear = far_ < (b->curl > .5f ? 520 : 400); if (fear) b->alarm = among(2, 4); else b->alarm -= DT;
    ease(&b->curl, b->alarm > 0 ? 1.0f : 0, b->alarm > 0 ? .13f : .03f); if (b->curl > .04f) { ease(&b->nod, 0, .1f); b->run = 0; return; }
    if (b->state == WALK) { steer(b, b->way + .5f * sinf(clock_ * .8f + b->own * 20), 1.6f); b->run = 1; b->beat += DT * 2.1f; b->nod_to = .06f * sinf(clock_ * 7); if (!step_on(b, 62 * DT)) b->way = b->face + 2.2f; if ((b->act -= DT) < 0) { b->state = REST; b->act = among(1, 4); } return; }
    b->run = 0; b->nod_to = -.18f + .10f * sinf(clock_ * 9 + b->own * 7); b->look_to = .5f * sinf(clock_ * 1.3f + b->own * 11); if ((b->act -= DT) < 0) { b->state = WALK; b->act = among(4, 13); b->look_to = 0; b->way = hypotf(b->p[0] - b->home[0], b->p[2] - b->home[1]) > 1100 ? atan2f(b->home[1] - b->p[2], b->home[0] - b->p[0]) : b->face + among(-1.2f, 1.2f); }
}
static void crab(beast_t *b) {      /* the way it looks and the way it goes are not the same */
    float far_ = hero_far(b->p), go = 0, keep, q[3];
    if (b->state == HIDDEN) { ease(&b->sink, 1, .10f); if (far_ < 760) b->wait = among(2, 6); else if ((b->wait -= DT) < 0) { b->state = REST; b->act = among(1, 2.5f); } b->run = 0; return; }
    ease(&b->sink, 0, .035f); if (b->state != FLEE && far_ < 520 + hero_speed * .3f) { b->state = FLEE; b->t = among(.7f, 1.8f); { float a = from_hero(b->p); b->own = fmodf(b->own * 7.3f + .31f, 1); b->count = rnd() < .5f ? 1 : -1; b->way = a - b->count * PI / 2; } }
    if (b->state == FLEE) { steer(b, b->way, 7); go = 330; if ((b->t -= DT) < 0 || far_ < 230) { b->state = HIDDEN; b->wait = among(3, 7); b->run = 0; return; } }
    else if (b->state == WALK) { go = 105; if ((b->act -= DT) < 0) { b->state = REST; b->act = among(.6f, 4.5f); } }
    else { b->run = 0; b->nod_to = rnd() < .01f ? 1 : b->nod_to * .97f; if ((b->act -= DT) < 0) { b->state = WALK; b->act = among(.4f, 1.9f); b->count = rnd() < .5f ? 1 : -1; b->face += among(-.5f, .5f); if (hypotf(b->p[0] - b->home[0], b->p[2] - b->home[1]) > 450) b->count = cosf(atan2f(b->home[1] - b->p[2], b->home[0] - b->p[0]) - b->face - PI / 2) > 0 ? 1 : -1; } return; }
    b->run = 1; b->beat += DT * go / 26; keep = b->face + b->count * PI / 2;
    { float x = b->p[0] + cosf(keep) * go * DT, z = b->p[2] + sinf(keep) * go * DT; if (sandy(x, z, q)) { b->p[0] = x; b->p[2] = z; ease(&b->p[1], ground(x, z), .3f); } else if (b->state == FLEE) { b->state = HIDDEN; b->wait = among(3, 7); } else b->count = -b->count; }
}
/* They keep a duck's length between each other: they swim round one another, and drift apart where they lie too close */
#define APART_ 340.0f
static int swim_free(const beast_t *b, float *q, float from, float to) { int i; float t[3]; for (i = 0; i < 8; i++) if (swim_to(b, t, from, to) && !taken(b, t[0], t[2], APART_)) { memcpy(q, t, 12); return 1; } return 0; }
/* The head is never still for long: it looks about, stretches up, drinks, preens the back, shakes itself, or runs the bill along
 * the water. In a turn it goes first and the body follows; in every stroke it pumps to and fro. For a duck the fields mean:
 * count what the head does, wait and T how long, way where it looks, ear and puff the neck and how fast it moves, stand how far
 * it is stretched, alarm the shaking, curl the tail's */
enum { GLANCE, ALERT, SIP, PREEN, SHAKE, WAG, DABBLE };
static void duck_head(beast_t *b, int moving, int night, float a) {
    float g, neck = moving ? -.05f : 0, pitch = 0, tall = 0, shake = 0, wag = 0, look = 0, was = b->T - b->wait; b->wait -= DT; g = b->T - b->wait;
    if (b->run > 0 || night) { b->wait = night ? among(.5f, 3) : .25f; b->T = b->wait; b->count = GLANCE; b->way = 0; if (night) { look = 2.5f; pitch = -.25f; } }
    else {
        if (b->wait <= 0) {
            float u = rnd(); g = was = 0; b->way = among(.35f, 1.3f) * (rnd() < .5f ? -1 : 1);
            if (b->state == FLEE) { b->count = ALERT; b->T = among(.5f, 1.2f); b->way *= .5f; }
            else if (moving) { if (u < .74f) { b->count = GLANCE; b->T = among(.6f, 1.7f); b->way *= rnd() < .3f ? 0 : .75f; } else if (u < .82f) { b->count = SHAKE; b->T = .8f; } else { b->count = DABBLE; b->T = among(1.4f, 3); } }
            else if (u < .44f) { b->count = GLANCE; b->T = among(.6f, 1.9f); } else if (u < .54f) { b->count = ALERT; b->T = among(1.4f, 2.8f); } else if (u < .69f) { b->count = SIP; b->T = 2.0f; }
            else if (u < .81f) { b->count = PREEN; b->T = among(2.4f, 4.4f); } else if (u < .88f) { b->count = SHAKE; b->T = .9f; } else if (u < .92f) { b->count = WAG; b->T = 1.0f; } else { b->count = DABBLE; b->T = among(2, 4); }
            b->wait = b->T;
        }
        switch (b->count) {
        case GLANCE: look = b->way; pitch = .06f * sinf(b->way * 7); break;
        case ALERT: tall = 1; look = b->way * (g < b->T * .5f ? 1 : -.7f); break;
        case SIP: if (g < .80f) { neck = -1.18f; pitch = -.62f; if (was < .42f && g >= .42f) rise(b->p[0] + cosf(b->face) * 150, b->p[2] + sinf(b->face) * 150, .35f); } else if (g < 1.55f) { neck = .06f; pitch = .50f; tall = .4f; } break;
        case PREEN: look = b->way < 0 ? -2.35f : 2.35f; pitch = -.22f + .13f * sinf(clock_ * 21); break;
        case SHAKE: if (g > .12f && g < .62f) shake = 1; wag = g > .5f; break;
        case WAG: wag = 1; look = .3f * b->way; break;
        case DABBLE: neck = -1.16f; pitch = -.56f + .11f * sinf(clock_ * 19); look = .45f * sinf(clock_ * 1.9f + b->own * 30); break;
        }
        if (moving && b->count != DABBLE && fabsf(a) > .12f) look = clampf(a * 1.1f, -1.1f, 1.1f) + look * .25f;        /* where it is going to */
    }
    b->look_to = look; b->nod_to = pitch; b->stand_to = tall; ease(&b->look, look, .07f); ease(&b->alarm, shake, .18f); ease(&b->curl, wag, .15f);
    b->puff += ((neck - b->ear) * 85 - b->puff * 16.5f) * DT; b->ear += b->puff * DT;
}
static void duck(beast_t *b) {
    float far_ = hero_far(b->p), y, v = 0, q[3], px = 0, pz = 0, gap = 1, turn = 0, a = 0; int night = minutes < 330 || minutes >= 1170, i; const beast_t *lead = 0; for (i = 0; i < MOST; i++) if (beast[i].state && beast[i].kind == DUCK) { lead = &beast[i]; break; }
    for (i = 0; i < MOST; i++) if (&beast[i] != b && beast[i].state && beast[i].kind == DUCK) {
        float dx = b->p[0] - beast[i].p[0], dz = b->p[2] - beast[i].p[2], d = hypotf(dx, dz); if (d > APART_) continue; if (d < 1) { dx = b < &beast[i] ? 1.0f : -1.0f; dz = 0; d = 1; }
        px += dx / d * (1 - d / APART_); pz += dz / d * (1 - d / APART_); if (-(dx * cosf(b->face) + dz * sinf(b->face)) / d > .35f) gap = fminf(gap, clampf((d - 230) / 100, 0, 1));
    }
    if (water_wet(b->p[0], b->p[2], &y)) b->p[1] = y + 3 + 3.0f * sinf(clock_ * 1.5f + b->own * 30); b->lean = .03f * cosf(clock_ * 1.5f + b->own * 30); b->act -= DT;
    if (b->state != FLEE && far_ < 720) { float best = 0; for (i = 0; i < 12; i++) if (swim_free(b, q, 350, 1100)) { float d = hypotf(q[0] - hero[0], q[2] - hero[2]); if (d > best) { best = d; memcpy(b->to, q, 12); } } if (best > far_ + 100) { b->state = FLEE; b->run = 0; } }
    if (b->state == FLEE || b->state == WALK) {
        float dx = b->to[0] - b->p[0], dz = b->to[2] - b->p[2], l = hypotf(dx, dz); v = b->state == FLEE ? 230 : 75 + 20 * b->own;
        if (l < 60 || (l < APART_ && taken(b, b->to[0], b->to[2], APART_ * .8f))) { b->state = REST; b->act = among(1, 5); v = 0; }
        else { a = apart(b->face, atan2f(dz / l + pz * 2.5f, dx / l + px * 2.5f)); turn = clampf(a * 1.8f, b->state == FLEE ? -2.4f : -.9f, b->state == FLEE ? 2.4f : .9f); v *= clampf(cosf(a), .40f, 1) * clampf(l / 200, .3f, 1) * gap; if (b->count == DABBLE) v *= .45f; }
    } else if (b->run > 0) {        /* head down, tail up */
        float was = b->run; b->run -= DT; if (was > .5f && b->run <= .5f) rise(b->p[0], b->p[2], .5f);
    } else if (!night && b->act < 0 && !(b->wait > 0 && (b->count == SIP || b->count == PREEN))) {
        float u = rnd(); if (lead && lead != b && (y = hypotf(lead->p[0] - b->p[0], lead->p[2] - b->p[2])) > 760) { for (i = 0; i < 12; i++) if (swim_free(b, q, 200, 1100) && hypotf(q[0] - lead->p[0], q[2] - lead->p[2]) < fmaxf(620, y - 200)) { memcpy(b->to, q, 12); b->state = WALK; break; } b->act = 1; }
        else if (u < .45f && swim_free(b, b->to, 250, 1300)) b->state = WALK; else if (u < .75f) { b->run = among(2.6f, 4.7f); b->act = b->run + among(.8f, 2.7f); rise(b->p[0], b->p[2], .7f); } else b->act = among(1.5f, 4);
    }
    duck_head(b, b->state == WALK || b->state == FLEE, night, a);
    b->up += (((b->run > .7f ? 1.0f : 0) - b->sink) * 24 - b->up * 9.3f) * DT; b->sink += b->up * DT; if (b->sink > .12f) { v = 0; turn = 0; }        /* it tips over and comes back up with some weight */
    ease(&b->speed, v, .035f); ease(&b->amp, turn, .06f); b->face += b->amp * DT; b->beat += DT * (b->state == FLEE ? 2.6f : 1.6f) * smooth(3, 30, b->speed);        /* the strokes keep their time, whatever the speed */
    { float s = 60 * DT, x = b->p[0] + (cosf(b->face) * b->speed * (1 + .25f * sinf(b->beat * 4 * PI)) + px * s * 60) * DT, z = b->p[2] + (sinf(b->face) * b->speed * (1 + .25f * sinf(b->beat * 4 * PI)) + pz * s * 60) * DT; if (open_water(x, z, 110, &y)) { b->p[0] = x; b->p[2] = z; } else { if (b->state != REST) { b->state = REST; b->act = .5f; } b->speed *= .90f; } }
    { static int asked = -1; if (asked < 0) asked = getenv("HMBTN_DUCKLOG") != 0; if (asked && eye_on) { const view_t *e = &eye; const float *p = b->p; float z = e->m[6] * p[0] + e->m[7] * p[1] + e->m[8] * p[2] + e->t[2], X = e->ox + (e->m[0] * p[0] + e->m[1] * p[1] + e->m[2] * p[2] + e->t[0]) * e->h / z, Y = e->oy + (e->m[3] * p[0] + e->m[4] * p[1] + e->m[5] * p[2] + e->t[1]) * e->h / z;
        rt_log("duck %d %d %d %.1f %.1f %.3f %.1f %.3f %.3f %.3f %.3f %.0f %d at %u px %.0f %.0f does %d\n", (int)(b - beast), (int)(clock_ * 60 + .5f), b->state, b->p[0], b->p[2], b->face, b->speed, b->sink, b->look, b->nod, b->ear, far_, seen(b->p, 10), vblank_count, (X - e->x1) * e->s, (Y - e->y1) * e->s, b->count); } }
    if (b->speed > 40 && (b->t += DT * b->speed / 80) > 1.6f) { b->t = 0; rise(b->p[0] - cosf(b->face) * 40, b->p[2] - sinf(b->face) * 40, b->speed > 130 ? .55f : .30f); }
}
static void live(void) {
    int i; clock_ += DT; if (fmodf(clock_, 1.7f) < DT) people(1);
    for (i = 0; i < MOST; i++) {
        beast_t *b = &beast[i]; if (!b->state) continue; near_to(b->p[0], b->p[2]);
        ease(&b->look, b->look_to, .10f); ease(&b->nod, b->nod_to, .16f); ease(&b->stand, b->stand_to, .10f);
        switch (b->kind) { case RABBIT: rabbit(b); break; case SQUIRREL: squirrel(b); break; case FROG: frog(b); break; case DRAGONFLY: dragonfly(b); break; case HEDGEHOG: hedgehog(b); break; case CRAB: crab(b); break; case DUCK: duck(b); break; }
        if ((b->kind == RABBIT || b->kind == HEDGEHOG || b->kind == CRAB) && b->state && !seen(b->p, 80)) { if (++b->out_of_sight > 1200 && rnd() < .001f) b->state = FREE_; } else b->out_of_sight = 0;       /* some go home, others come */
    }
}

/* ------------------------------------------------------------ how they are bent */
static float bone[BONES][12];
static void mul(const float *a, const float *b, float *o) { int i, j; float t[12]; for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) t[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + (j == 3 ? a[i * 4 + 3] : 0); memcpy(o, t, sizeof t); }
/* about its joint: ax sideways (up towards the side), ay to a side, az upwards; then a push, and how large */
static void joint(const kind_t *k, int i, float ax, float ay, float az, float x, float y, float z, float sx, float sy) {
    const float *at = k->bone[i].at; float sX = sinf(ax), cX = cosf(ax), sY = sinf(ay), cY = cosf(ay), sZ = sinf(az), cZ = cosf(az), r[12], m[9]; int j;
    m[0] = cY * cZ; m[1] = -cY * sZ; m[2] = -sY; m[3] = sZ; m[4] = cZ; m[5] = 0; m[6] = sY * cZ; m[7] = -sY * sZ; m[8] = cY;
    for (j = 0; j < 3; j++) { float a = m[j * 3], b = m[j * 3 + 1], c = m[j * 3 + 2]; r[j * 4] = a * sx; r[j * 4 + 1] = (b * cX + c * sX) * sy; r[j * 4 + 2] = (-b * sX + c * cX) * sx; }
    r[3] = at[0] + x - r[0] * at[0] - r[1] * at[1] - r[2] * at[2]; r[7] = at[1] + y - r[4] * at[0] - r[5] * at[1] - r[6] * at[2]; r[11] = at[2] + z - r[8] * at[0] - r[9] * at[1] - r[10] * at[2];
    if (k->bone[i].up < 0) memcpy(bone[i], r, sizeof r); else mul(bone[(int)k->bone[i].up], r, bone[i]);
}
#define J(i, ax, ay, az) joint(k, i, ax, ay, az, 0, 0, 0, 1, 1)
#define STEP .135f
#define ONGROUND .62f
/* one leg of the cat: where its foot is in the step, and how the joints have to stand for that */
static void leg(const kind_t *k, int up, int u, int l, int e, float toe, float shift, float when, float run) {
    const float *H = k->bone[u].at, *K = k->bone[l].at, *E = k->bone[e].at, *P; float x, y = 0, phi, ph = when - floorf(when), T[3], q[2], a, b, d, base, bend, first, second, kx, ky, side; int i;
    if (ph < ONGROUND) { float t = ph / ONGROUND; x = STEP - 2 * STEP * t; phi = -.75f * smooth(.55f, 1, t); }
    else { float t = (ph - ONGROUND) / (1 - ONGROUND); x = -STEP + 2 * STEP * smooth(0, 1, t); y = .050f * sinf(PI * t); phi = -.75f * (1 - smooth(.3f, 1, t)) - .45f * sinf(PI * t); }
    x *= run; y *= run; phi *= run;
    T[0] = toe + shift + x + cosf(phi) * (E[0] - toe) - sinf(phi) * (E[1] - .012f); T[1] = .012f + y + sinf(phi) * (E[0] - toe) + cosf(phi) * (E[1] - .012f); T[2] = E[2];
    P = bone[up]; for (i = 0; i < 2; i++) q[i] = P[i] * (T[0] - P[3]) + P[4 + i] * (T[1] - P[7]) + P[8 + i] * (T[2] - P[11]);
    a = hypotf(K[0] - H[0], K[1] - H[1]); b = hypotf(E[0] - K[0], E[1] - K[1]); d = clampf(hypotf(q[0] - H[0], q[1] - H[1]), fabsf(a - b) + .001f, a + b - .001f);
    base = atan2f(q[1] - H[1], q[0] - H[0]); bend = acosf(clampf((a * a + d * d - b * b) / (2 * a * d), -1, 1)); side = (K[0] - H[0]) * (E[1] - H[1]) - (K[1] - H[1]) * (E[0] - H[0]) > 0 ? -1.0f : 1.0f;
    first = base + side * bend; kx = H[0] + a * cosf(first); ky = H[1] + a * sinf(first); second = atan2f(q[1] - ky, q[0] - kx); first = apart(atan2f(K[1] - H[1], K[0] - H[0]), first); second = apart(atan2f(E[1] - K[1], E[0] - K[0]), second);
    J(u, 0, 0, first); J(l, 0, 0, second - first); J(e, 0, 0, phi - second - atan2f(P[4], P[0]));
}
static void pose(const beast_t *b) {
    const kind_t *k = &kinds[b->kind]; float h = b->hop, a = h >= 0 ? b->amp : 0, s = b->stand, br = .012f * sinf(clock_ * 3.4f + b->own * 9), n = b->size, F[3], U[3], S[3], root[12], c = cosf(b->face), f = sinf(b->face), rise_ = 0; int i;
    if (b->kind == RABBIT) {
        float kick = h >= 0 ? 1 - smooth(.25f, .75f, h) : 0, tuck = h >= 0 ? sinf(PI * h) : 0, p = h >= 0 ? .42f * cosf(PI * h) * a : 0; rise_ = tuck * (.13f + .20f * a) * (h >= 0);
        joint(k, 0, 0, 0, p + s * .42f, 0, rise_, 0, 1, 1 + br); J(1, 0, 0, s * .62f - .30f * p); J(2, 0, b->look, -(p * .6f + s * .95f) + b->nod); for (i = 0; i < 2; i++) J(3 + i, 0, (i ? -1 : 1) * .15f, .62f * (1 - b->ear) + .35f * a * tuck + (fmodf(clock_ + b->own * 9 + i * 1.7f, 4.3f) < .14f ? .35f : 0));
        for (i = 0; i < 2; i++) { J(5 + i, 0, 0, h >= 0 ? a * (-1.0f + 1.9f * smooth(.1f, .9f, h)) + .1f * i : -s * .55f); J(7 + i, 0, 0, h >= 0 ? a * (-1.05f * kick + .75f * tuck * h) : -s * .30f); J(9 + i, 0, 0, h >= 0 ? a * (-1.15f * kick + .5f * tuck * h) : -s * .12f); } J(11, 0, 0, .2f);
    } else if (b->kind == SQUIRREL) {
        float kick = h >= 0 ? 1 - smooth(.25f, .75f, h) : 0, tuck = h >= 0 ? sinf(PI * h) : 0, p = h >= 0 ? .35f * cosf(PI * h) * a : 0, r = b->run, w = .10f * sinf(clock_ * 2.3f + b->own * 20) + .12f * r * sinf(clock_ * 13); int up = b->state == CLIMB || b->state == DOWN; rise_ = up ? .03f * tuck : tuck * .20f * a;
        joint(k, 0, 0, 0, p + s * .55f, 0, rise_, 0, 1, 1 + br); J(1, 0, 0, s * .50f - .3f * p); J(2, 0, b->look, -(p * .6f + s * .85f) + b->nod);
        for (i = 0; i < 2; i++) { J(3 + i, 0, (i ? 1 : -1) * .35f * s, h >= 0 ? a * (-1.0f + 1.9f * smooth(.1f, .9f, h)) + .15f * i : s * .75f); J(5 + i, 0, 0, h >= 0 ? a * (-1.0f * kick + .7f * tuck * h) : -s * .40f); J(7 + i, 0, 0, h >= 0 ? a * (-1.0f * kick + .4f * tuck * h) : -s * .15f); }
        J(9, 0, 0, -.25f * s + .08f * r + w * .3f); J(10, 0, 0, .95f * r - .25f * s + w * .5f); J(11, 0, 0, .50f * r - .10f * s + w); J(12, 0, 0, -.45f * r + .25f * s + w * 1.4f);
    } else if (b->kind == FROG) {
        float o = h >= 0 ? smooth(0, .18f, h) * (1 - smooth(.62f, 1, h)) : b->state == LEAP ? 0 : 0, p = h >= 0 ? .55f * cosf(PI * h) : 0, breath = .5f + .5f * sinf(clock_ * 9 + b->own * 9), puff = b->puff > 0 ? fabsf(sinf(b->puff * 2 * PI)) : 0;
        joint(k, 0, 0, 0, p, 0, 0, 0, 1, 1); J(1, 0, 0, -.3f * p + .06f); joint(k, 2, 0, 0, 0, 0, 0, 0, 1 + .05f * breath + .55f * puff, 1 + .06f * breath + .60f * puff);
        for (i = 0; i < 2; i++) { float q = i ? -1.0f : 1.0f; J(3 + i, 0, q * .7f * o, -1.2f * o); J(5 + i, 0, q * 1.95f * o, 0); J(7 + i, 0, -q * 2.55f * o, 0); J(9 + i, 0, q * 2.6f * o, 0); }
    } else if (b->kind == DRAGONFLY) {
        float w = .55f * sinf(clock_ * 73 + b->own * 40), w2 = .55f * sinf(clock_ * 73 + 1.9f + b->own * 40); J(0, 0, 0, b->lean); J(1, 0, .3f * sinf(clock_ * 1.3f + b->own * 9), 0); J(2, 0, .05f * sinf(clock_ * 3), .06f + .05f * sinf(clock_ * 2.1f + b->own * 5)); J(3, w + .12f, 0, 0); J(4, -w - .12f, 0, 0); J(5, w2 + .06f, 0, 0); J(6, -w2 - .06f, 0, 0);
    } else if (b->kind == HEDGEHOG) {
        float q = b->curl, st = b->beat * 2 * PI; joint(k, 0, .05f * b->run * sinf(st), 0, 0, 0, (.025f + .008f * sinf(2 * st) * b->run) * (1 - q) - .02f * q, 0, 1 - .10f * q, 1 + .13f * q + br); joint(k, 1, 0, b->look, b->nod - 1.5f * q, -.13f * q, .02f * q, 0, 1 - .45f * q, 1 - .45f * q);
        for (i = 0; i < 4; i++) joint(k, 2 + i, 0, 0, .6f * b->run * sinf(st + (i == 1 || i == 2 ? PI : 0)), 0, .07f * q, 0, 1 - .7f * q, 1 - .7f * q);
    } else if (b->kind == CRAB) {
        float st = b->beat * 2 * PI, w = b->nod; joint(k, 0, 0, 0, .10f * s, 0, (b->run ? .015f * sinf(2 * st) : 0) + br - 1.05f * b->sink * .5f, 0, 1, 1);
        for (i = 0; i < 2; i++) { float q = i ? -1.0f : 1.0f; J(1 + i, q * (.10f + .5f * w * (i == 0)), q * .10f * sinf(clock_ * 1.1f + i * 2 + b->own * 9), 0); J(3 + i, 0, q * (.1f + .14f * sinf(clock_ * 1.7f + i * 3 + b->own * 5)), .25f * w * (i == 0)); }
        for (i = 0; i < 8; i++) { float q = i & 1 ? -1.0f : 1.0f, ph = st + (i >> 1) * PI + (i & 1) * PI * .5f; J(5 + i, q * b->run * .30f * sinf(ph) + (b->run ? q * .22f * fmaxf(cosf(ph), 0) : 0), q * b->run * .10f * cosf(ph), 0); }
    } else if (b->kind == CAT) {
        float r = b->run, st = b->beat * 2 * PI, w = clock_ * (1.1f + .4f * r), e = puss.eat, j_ = puss.joy, q = puss.held, lo = puss.low, bw = puss.bow, wa = puss.wash;
        joint(k, 0, .035f * r * sinf(st), .05f * r * sinf(st + .6f), .012f * r * sinf(2 * st) - .16f * e - .05f * j_ - .30f * bw, 0, r * (-.010f + .006f * sinf(2 * st + .8f)) - .085f * lo - .02f * bw, .012f * lo * (1 - r) * sinf(clock_ * 28), 1 + br * .6f, 1 + br * .6f); J(1, -.05f * r * sinf(st + .9f), -.09f * r * sinf(st + .6f), -.02f * r * sinf(2 * st + .5f) - .22f * e);
        J(2, .02f * r * sinf(st) + .10f * j_ * sinf(clock_ * 5), b->look + .04f * r * sinf(st + .6f), -.06f * r + .025f * r * sinf(2 * st + 1.4f) - e * (.62f + .06f * sinf(clock_ * 9)) + .20f * j_ + .34f * bw - .12f * lo - wa * (.42f + .12f * sinf(clock_ * 9)) - .45f * puss.rear);
        if (puss.nap > .02f) {        /* she lies rolled up: the back round, the head on her side, the tail at her nose */
            float z = puss.nap, bre = .02f * sinf(clock_ * 1.7f); joint(k, 0, 0, 0, 0, 0, -.175f * z, 0, 1 + bre, 1 + bre); J(1, 0, -.70f * z, -.25f * z); J(2, 0, -1.2f * z, -.60f * z);
            for (i = 0; i < 2; i++) { joint(k, 7 + i, 0, 0, .9f * z, 0, .02f * z, 0, 1 - .15f * z, 1 - .15f * z); J(9 + i, 0, 0, .75f * z); J(11 + i, 0, 0, -.2f * z); joint(k, 3 + i, 0, 0, .95f * z, 0, .03f * z, 0, 1 - .2f * z, 1 - .2f * z); J(5 + i, 0, 0, .55f * z); J(16 + i, 0, 0, 0); }
        } else if (q > .5f) for (i = 0; i < 2; i++) { J(7 + i, 0, 0, -.35f); J(9 + i, 0, 0, .5f); J(11 + i, 0, 0, -.3f); J(3 + i, 0, 0, .30f); J(5 + i, 0, 0, -.45f); J(16 + i, 0, 0, -.2f); }
        else if (puss.air != 0) for (i = 0; i < 2; i++) { J(7 + i, 0, 0, -.75f); J(9 + i, 0, 0, .15f); J(11 + i, 0, 0, -.3f); J(3 + i, 0, 0, 1.15f); J(5 + i, 0, 0, -.10f); J(16 + i, 0, 0, -.3f); }
        else if (puss.rear > .02f) for (i = 0; i < 2; i++) { float z = puss.rear, w_ = i ? -puss.paw : puss.paw; J(7 + i, 0, 0, -.80f * z); J(9 + i, 0, 0, 0); J(11 + i, 0, 0, 0); J(3 + i, 0, 0, z * (.55f + .50f * w_)); J(5 + i, 0, 0, z * (.25f + .35f * w_)); J(16 + i, 0, 0, -.2f * z); }
        else for (i = 0; i < 2; i++) { leg(k, 0, 7 + i, 9 + i, 11 + i, -.225f, 0, b->beat + .5f * i, r); if (wa > .05f && i == 0) { J(3, 0, 0, wa * (1.05f + .15f * sinf(clock_ * 9))); J(5, 0, 0, wa * (.85f + .2f * sinf(clock_ * 9))); J(16, 0, 0, -.4f * wa); } else leg(k, 1, 3 + i, 5 + i, 16 + i, .175f, -.032f + .11f * bw * puss.reach, b->beat - .25f + .5f * i, r); }
        J(13, 0, .16f * sinf(w), .10f * r - .10f * (1 - r) + .04f * sinf(2 * st) * r - .55f * j_ + 1.1f * q); J(14, 0, .26f * sinf(w - .7f), .06f * sinf(w * .7f) - .25f * j_ + .3f * q); J(15, .30f * sinf(w - 1.4f), .30f * sinf(w - 1.4f), .16f * sinf(w * .7f - .9f) - .15f);
        if (puss.nap > .02f) { float z = puss.nap; J(13, 0, 1.4f * z, 1.3f * z); J(14, 0, 1.2f * z, .8f * z); J(15, 0, .8f * z, .3f * z); }
    } else {
        float d = b->sink, st = b->beat * 2 * PI, go = smooth(5, 60, b->speed), r = smooth(1, 2.4f, fabsf(b->look)), pump = .15f * sinf(st) * go * (1 - r), neck = b->ear + pump, sh = b->alarm * sinf(clock_ * 44);
        joint(k, 0, .02f * sinf(clock_ * 1.1f + b->own * 9) + .045f * sinf(st) * go + .04f * sh, .05f * sinf(st + .7f) * go, -1.25f * d + b->lean + .05f * b->ear + .016f * sinf(2 * st) * go, .06f * d, -.10f * d + (d > .5f ? .02f * sinf(clock_ * 7) : 0), 0, 1, 1);
        joint(k, 1, 0, b->look * .45f, .55f * r - .35f * d + neck, -.03f * r, -.06f * r + .014f * b->stand, 0, 1, 1); joint(k, 2, .55f * sh, b->look * .67f + .25f * b->alarm * sinf(clock_ * 44 + .9f), b->nod - .5f * d - .2f * r - neck, 0, .050f * b->stand, 0, 1, 1);
        J(3, 0, .12f * sinf(clock_ * 6) * (fmodf(clock_ + b->own * 13, 7) < .7f) + .42f * b->curl * sinf(clock_ * 38), .25f * d + .10f * b->curl); { float up = b->count == PREEN ? r * (.16f + .05f * sinf(clock_ * 21)) : 0; J(4, b->look > 0 ? up : 0, 0, 0); J(5, b->look < 0 ? -up : 0, 0, 0); }
    }
    if (b->kind == SQUIRREL && (b->state == CLIMB || b->state == DOWN)) { float q = b->state == CLIMB ? -1.0f : 1.0f; F[0] = F[2] = 0; F[1] = q; U[0] = cosf(b->round_); U[1] = 0; U[2] = sinf(b->round_); }
    else { float tl = b->kind == RABBIT || b->kind == SQUIRREL || b->kind == HEDGEHOG || b->kind == FROG || b->kind == CAT ? b->tilt : 0, ct = cosf(tl), sn = sinf(tl); F[0] = c * ct; F[1] = -sn; F[2] = f * ct; U[0] = -c * sn; U[1] = -ct; U[2] = -f * sn; }
    S[0] = U[1] * F[2] - U[2] * F[1]; S[1] = U[2] * F[0] - U[0] * F[2]; S[2] = U[0] * F[1] - U[1] * F[0];
    for (i = 0; i < 3; i++) { root[i * 4] = F[i] * n; root[i * 4 + 1] = U[i] * n; root[i * 4 + 2] = S[i] * n; root[i * 4 + 3] = b->p[i]; }
    for (i = 0; i < k->nbone; i++) mul(root, bone[i], bone[i]);
}

/* ------------------------------------------------------------ painting them */
static GLuint prog; static struct { GLuint vao; int n, corners, furry; } shape_[SPECIES];
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec4 col; layout(location=3) in vec4 extra; layout(location=4) in vec4 bone; layout(location=5) in vec4 much;\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_floor; uniform vec4 u_bone[54], u_own; uniform float u_coats, u_near; uniform vec2 u_flip; out float f_dry;\n"
SUN_GLSL
"out vec3 f_n, f_rest, f_restn, f_light; out vec4 f_col, f_extra; out float f_open, f_coat;\n"
"void main() {\n"
"  vec4 r[3] = vec4[3](vec4(0.0), vec4(0.0), vec4(0.0)); for (int i = 0; i < 4; i++) { int b = int(bone[i] + 0.5) * 3; for (int j = 0; j < 3; j++) r[j] += u_bone[b + j] * much[i]; }\n"
"  float coat = float(gl_InstanceID) / max(u_coats, 1.0), fur = col.a * 255.0 / 2000.0; vec3 p = pos + (nrm + vec3(-0.75, -0.25, 0.0) * coat) * fur * coat;\n"      /* the hair lies backwards */
"  vec3 w = vec3(dot(r[0], vec4(p, 1.0)), dot(r[1], vec4(p, 1.0)), dot(r[2], vec4(p, 1.0))), n = normalize(vec3(dot(r[0].xyz, nrm), dot(r[1].xyz, nrm), dot(r[2].xyz, nrm)));\n"
"  f_dry = u_flip.y > 0.0 ? u_flip.x - w.y : 1.0; if (u_flip.y > 0.0) w.y = 2.0 * u_flip.x - w.y;\n"        /* its mirror image: upside down below the water */
"  vec3 v = u_r * w + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, u_near > 0.0 ? 4.0 * v.z / (u_near + 0.02 * (v.z - (u_r * u_floor + u_t).z)) : 4.0, v.z);\n"
"  f_open = 1.0 - (u_sunk.x > 0.5 ? max(sun_shadow(u_floor, vec3(0.0), u_own.y * 6.0, 5), 0.0) : 0.0); f_light = u_sunk.x > 0.5 ? mix(u_dark, u_lit, f_open) : vec3(1.0);\n"
"  f_n = n; f_rest = pos; f_restn = nrm; f_col = col; f_extra = extra * 255.0; f_coat = coat;\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec3 f_n, f_rest, f_restn, f_light; in vec4 f_col, f_extra; in float f_open, f_coat; out vec4 o; uniform vec3 u_sunny, u_eye; uniform vec4 u_own; uniform int u_kind; uniform vec2 u_flip; in float f_dry;\n"
"float h3(vec3 p) { return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453); }\n"
"float noise(vec3 p) { vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(mix(h3(i), h3(i + vec3(1, 0, 0)), f.x), mix(h3(i + vec3(0, 1, 0)), h3(i + vec3(1, 1, 0)), f.x), f.y), mix(mix(h3(i + vec3(0, 0, 1)), h3(i + vec3(1, 0, 1)), f.x), mix(h3(i + vec3(0, 1, 1)), h3(i + vec3(1, 1, 1)), f.x), f.y), f.z); }\n"
"void main() {\n"
"  if (f_dry < 0.0 || (f_coat > 0.0 && f_col.a < 0.002)) discard;\n"        /* no hair on the bare skin, its eyes, its spines */
"  vec3 c = f_col.rgb, n = normalize(f_n), r = f_rest; float gloss = f_extra.x / 255.0, tag = f_extra.y / 100.0, a = 0.0, glow = 0.0; vec4 cateye = vec4(0.0); int what = int(f_extra.z / 40.0 + 0.5); bool back = dot(n, u_eye) > 0.0;\n"
"  if (f_coat > 0.0) { float len = 0.45 + 0.55 * h3(floor(r * vec3(74.0, 92.0, 92.0))); if (f_coat > len) discard; }\n"
"  if (what == 0) {\n"
"    if (u_kind == 0) { c *= mix(vec3(0.86, 0.84, 0.82), vec3(1.10, 1.08, 1.04), u_own.y); c *= 0.80 + 0.42 * noise(r * vec3(26.0, 60.0, 60.0)); if (tag > 0.5 && f_restn.x > 0.25) c = mix(c, vec3(0.90, 0.66, 0.60), 0.75); float ring = length((r - vec3(0.372, 0.464, sign(r.z) * 0.079)) * vec3(1.0, 1.15, 0.7)); c = mix(vec3(0.93, 0.86, 0.76), c, smoothstep(0.034, 0.046, ring) ); }\n"
"    else if (u_kind == 1) { c *= 0.80 + 0.42 * noise(r * vec3(34.0, 70.0, 70.0)); if (tag > 1.2) c *= 0.82 + 0.40 * noise(r * vec3(18.0, 18.0, 50.0)); float ring = length((r - vec3(0.300, 0.336, sign(r.z) * 0.0545)) * vec3(1.0, 1.1, 0.7)); c = mix(vec3(0.97, 0.88, 0.74), c, smoothstep(0.026, 0.036, ring)); }\n"
"    else if (u_kind == 2) {\n"
"      vec3 tint = u_own.x < 0.4 ? vec3(1.0) : u_own.x < 0.75 ? vec3(0.80, 1.06, 0.72) : vec3(1.32, 0.92, 0.95); float pale = smoothstep(0.62, 0.80, c.r), spot = smoothstep(0.60, 0.66, noise(r * vec3(15.0, 9.0, 13.0) + u_own.y * 40.0)), up = smoothstep(-0.1, 0.4, f_restn.y); c = mix(c * tint, c, pale);\n"
"      c = mix(c, vec3(0.16, 0.26, 0.09), 0.80 * spot * (1.0 - pale) * max(up, 0.35)); c = mix(c, vec3(0.80, 0.88, 0.42), 0.75 * (1.0 - smoothstep(0.010, 0.017, abs(r.z))) * up * step(-0.36, r.x)); float band = 1.0 - smoothstep(0.018, 0.032, abs(r.y - 0.235 + (r.x - 0.2) * 0.25)); c = mix(c, vec3(0.20, 0.17, 0.08), 0.75 * band * step(0.09, abs(r.z)) * step(0.04, r.x) * (1.0 - pale));\n"
"      c *= 0.90 + 0.18 * noise(r * 70.0);\n"
"    }\n"
"    else if (u_kind == 3) { vec3 k = u_own.x < 0.45 ? vec3(1.0, 0.26, 0.12) : u_own.x < 0.75 ? vec3(0.35, 0.85, 1.0) : vec3(1.0, 0.70, 0.16); bool tail = r.x < 0.07; c = tail ? k * (0.62 + 0.5 * smoothstep(0.10, 0.25, abs(fract(r.x * 13.0) - 0.5))) : k * 0.72; if (tail && r.x < -0.49) c = mix(c, vec3(0.06, 0.07, 0.10), 0.85); if (!tail && f_restn.y > 0.2) c = mix(c, vec3(0.10, 0.11, 0.12), 0.7 * step(0.012, abs(r.z)) * step(abs(r.z), 0.034)); }\n"
"    else if (u_kind == 4) c *= 0.74 + 0.50 * noise(r * vec3(40.0, 60.0, 60.0));\n"
"    else if (u_kind == 5) { vec3 tint = u_own.x < 0.5 ? vec3(1.0) : vec3(0.92, 1.12, 1.05); c *= tint * (0.86 + 0.24 * noise(r * 30.0)); if (tag > 0.6 && f_restn.y > 0.2) { float s = noise(r * vec3(26.0, 26.0, 26.0) + 9.0); c = mix(c, vec3(0.98, 0.74, 0.50), 0.7 * smoothstep(0.66, 0.74, s)); c = mix(c, c * 0.62, 0.8 * (1.0 - smoothstep(0.006, 0.016, abs(length(vec2(r.x + 0.10, abs(r.z) - 0.11)) - 0.09)))); } }\n"
"    else if (u_kind == 7) {\n"
"      int k = int(u_own.x + 0.5); vec3 base = vec3(0.90, 0.55, 0.24), dark = vec3(0.68, 0.31, 0.10), white = vec3(0.98, 0.95, 0.90); if (k == 1) { base = vec3(0.15, 0.14, 0.15); dark = vec3(0.10, 0.09, 0.10); } if (k == 2) { base = vec3(0.60, 0.59, 0.57); dark = vec3(0.29, 0.28, 0.28); }\n"
"      float wild = noise(r * 9.0) - 0.5, st;\n"
"      if (r.x < -0.385) st = sin(r.y * 46.0 - r.x * 18.0);\n"
"      else if (r.x > 0.24 && r.y > 0.43) st = r.y > 0.585 ? (abs(r.z) < 0.055 ? cos(r.z * 170.0) : -1.0) : abs(r.z) > 0.070 && r.x < 0.40 ? sin(r.y * 95.0 + r.x * 30.0) : -1.0;\n"
"      else if (r.y < 0.235) st = sin(r.y * 75.0) - 0.15;\n"
"      else { st = sin(r.x * 46.0 + wild * 3.2 + (r.y - 0.35) * 5.0) - 1.6 * (1.0 - smoothstep(0.24, 0.36, r.y)); st = max(st, 1.3 - abs(r.z) * 46.0 - (r.y < 0.40 ? 2.0 : 0.0)); }\n"
"      c = mix(base, dark, 0.80 * smoothstep(0.05, 0.65, st)); float w = f_col.r + (noise(r * 42.0) - 0.5) * 0.35, belly = 1.0 - smoothstep(0.225, 0.262, r.y); if (r.x > -0.28 && r.x < 0.2 && r.y > 0.185) w = max(w, belly * (1.0 - smoothstep(0.030, 0.055, abs(r.z))));\n"
"      if (k == 3) { float a1 = noise(r * vec3(6.5, 6.5, 6.5) + 3.1), a2 = noise(r * vec3(6.0, 6.0, 6.0) + 17.7); vec3 warm = mix(vec3(0.88, 0.52, 0.22), vec3(0.70, 0.34, 0.12), 0.6 * smoothstep(0.05, 0.65, st)); c = white; c = mix(c, warm, smoothstep(0.50, 0.55, a1)); c = mix(c, vec3(0.16, 0.14, 0.14), smoothstep(0.55, 0.60, a2)); if (r.x < -0.40) c = r.y > 0.55 ? vec3(0.16, 0.14, 0.14) : warm; }\n"
"      c = mix(c, white, smoothstep(0.38, 0.62, w)); c *= 0.86 + 0.26 * noise(r * vec3(34.0, 70.0, 70.0));\n"
"      float et = (r.y - 0.62) / 0.092; if (tag > 0.5 && f_restn.x > 0.20) c = mix(c, k == 1 ? vec3(0.52, 0.36, 0.36) : vec3(0.93, 0.68, 0.62), 0.80 * (1.0 - smoothstep(0.55, 0.75, abs(abs(r.z) - 0.066 - 0.026 * et) / mix(0.050, 0.010, clamp(et, 0.0, 1.0)))) * smoothstep(-0.1, 0.15, et));\n"
"      if (r.x > 0.36 && r.y > 0.49) {\n"        /* its eyes lie in the face: an almond, a touch higher at the outer end, with a fine lid above */
"        float s = sign(r.z); vec3 look = normalize(vec3(0.85, 0.06, s * 0.53)), side = normalize(vec3(-look.z, 0.0, look.x)) * s, e = r - vec3(0.443, 0.541, s * 0.063); vec2 q = vec2(dot(e, side), e.y); q.y -= 0.05 * q.x;\n"
"        float bow = max(1.0 - q.x * q.x / (0.0285 * 0.0285), 0.0), top = q.y - 0.0240 * sqrt(bow), low = -0.0190 * sqrt(bow) - q.y, d = max(max(top, low), abs(q.x) - 0.0285); if (f_coat > 0.0 && d < 0.004 && u_own.w < 0.5) discard;\n"
"        vec3 iris = mix(vec3(0.93, 0.80, 0.34), vec3(0.50, 0.60, 0.20), smoothstep(-0.014, 0.016, q.y)); iris = mix(vec3(0.05, 0.04, 0.04), iris, smoothstep(0.90, 1.12, length(q / vec2(0.0150, 0.0195)))); iris = mix(vec3(1.0), iris, smoothstep(0.0035, 0.0055, length(q - vec2(-0.006 * s, 0.0085))));\n"
"        cateye = vec4(iris, 1.0 - smoothstep(-0.001, 0.001, d)); float lid = smoothstep(0.0045, 0.0020, abs(top)) * step(abs(q.x), 0.0285) * step(-0.004, q.y + 0.004); cateye = mix(cateye, vec4(vec3(0.20, 0.12, 0.09), 1.0), lid * 0.85); if (u_own.w > 0.5) cateye = vec4(vec3(0.16, 0.10, 0.08), smoothstep(0.0050, 0.0025, abs(q.y + 0.010 - 9.0 * q.x * q.x)) * step(abs(q.x), 0.026));\n"
"      }\n"
"      float lip = min(abs(r.y - 0.468 - 0.35 * abs(abs(r.z) - 0.018)) + (abs(r.z) > 0.030 ? 1.0 : 0.0), abs(r.z) + (r.y > 0.495 || r.y < 0.470 ? 1.0 : 0.0)); if (r.x > 0.43) c = mix(vec3(0.42, 0.24, 0.20), c, smoothstep(0.0025, 0.0060, lip));\n"
"    }\n"
"    else {\n"
"      bool hen = u_own.x > 0.4; float m = noise(vec3(r.x * 34.0, r.y * 26.0, r.z * 26.0)), fine = noise(vec3(r.x * 90.0, r.y * 50.0, r.z * 50.0)); bool wing = tag > 0.2 && tag < 0.8, bill = tag >= 0.8, high = r.x > 0.17 && r.y > 0.205 + (r.x - 0.24) * 0.25;\n"
"      if (bill) c = hen ? mix(vec3(0.86, 0.52, 0.20), vec3(0.28, 0.20, 0.14), smoothstep(0.35, 0.65, noise(r * 24.0))) : vec3(0.93, 0.76, 0.22);\n"
"      else if (hen) { float scale_ = smoothstep(0.25, 0.75, abs(fract(r.x * 13.0 + 0.6 * m + 0.35 * sin(r.y * 40.0)) - 0.5) * 2.0); c = mix(vec3(0.42, 0.30, 0.20), vec3(0.66, 0.51, 0.35), 0.25 + 0.45 * scale_ * (0.6 + 0.5 * m) + 0.25 * fine); if (high) { c = mix(vec3(0.72, 0.57, 0.40), vec3(0.45, 0.32, 0.20), m); c = mix(c, vec3(0.26, 0.18, 0.12), 0.8 * max(smoothstep(0.415, 0.435, r.y), 1.0 - smoothstep(0.008, 0.016, abs(r.y - 0.402 )))); } if (r.x < -0.47) c = mix(c, vec3(0.88, 0.80, 0.68), 0.6); }\n"
"      else { c = mix(vec3(0.80, 0.80, 0.79), vec3(0.62, 0.62, 0.62), fine); if (wing) c = mix(vec3(0.55, 0.49, 0.44), vec3(0.42, 0.37, 0.33), smoothstep(0.6, 1.0, abs(fract(r.x * 9.0 + r.y * 6.0) - 0.5) * 2.0)); if (r.x > 0.115 + 0.12 * (r.y - 0.05)) c = vec3(0.44, 0.24, 0.15) * (0.86 + 0.3 * m); if (r.x < -0.335 && !wing) c = r.x < -0.455 ? vec3(0.95) : vec3(0.08, 0.09, 0.10); float y = r.y - 0.205 - (r.x - 0.24) * 0.25; if (r.x > 0.17 && y > 0.0) c = y < 0.026 ? vec3(0.97) : vec3(0.05, 0.36, 0.20); if (r.x > 0.17 && y > 0.026) { gloss = 0.7; c = mix(c, vec3(0.10, 0.22, 0.42), 0.6 * smoothstep(0.1, 0.8, dot(n, normalize(vec3(-0.5, -0.4, 0.3))))); } }\n"
"      if (wing) {\n"        /* the mirror on its wing: the ends of a few feathers low at the back of the folded wing, blue that shimmers, with a fine black and white edge before and behind */
"        vec2 p = vec2(r.x + 0.235, r.y - 0.132), q = vec2(abs(p.x + 0.75 * p.y), p.y - 0.16 * p.x); float soft = max(0.004, fwidth(r.x) * 0.8), tall = 1.0 - smoothstep(0.030 - soft, 0.030 + soft, abs(q.y)), sheen = 0.5 + 0.5 * dot(n, normalize(vec3(0.5, -0.8, 0.2)));\n"
"        vec3 blue = mix(vec3(0.12, 0.19, 0.46), vec3(0.20, 0.36, 0.72), sheen) * (0.84 + 0.22 * smoothstep(0.2, 0.8, abs(fract(q.y * 62.0) - 0.5) * 2.0));\n"
"        c = mix(c, vec3(0.86, 0.85, 0.82), 0.95 * tall * (1.0 - smoothstep(0.077 - soft, 0.077 + soft, q.x))); c = mix(c, vec3(0.10, 0.09, 0.10), tall * (1.0 - smoothstep(0.053 - soft, 0.053 + soft, q.x))); c = mix(c, blue, tall * (1.0 - smoothstep(0.047 - soft, 0.047 + soft, q.x)));\n"
"      }\n"
"    }\n"
"    c *= mix(0.70, 1.06, f_col.a > 0.0 ? smoothstep(-0.1, 0.8, f_coat + (f_col.a * 255.0 / 2000.0 < 0.012 ? 0.5 : 0.0)) : 0.94); if (cateye.a > 0.0) { c = mix(c, cateye.rgb, cateye.a); glow = 0.25; }\n"
"  } else if (what == 1) c = tag < 0.6 ? mix(vec3(0.27, 0.19, 0.12), vec3(0.92, 0.82, 0.64), smoothstep(0.25, 0.5, tag)) : mix(vec3(0.92, 0.82, 0.64), vec3(0.24, 0.17, 0.11), smoothstep(0.66, 0.84, tag));\n"
"  else if (what == 3) { vec2 p = vec2(f_col.r, f_col.g); float vein = max(1.0 - smoothstep(0.03, 0.10, abs(fract(p.x * 13.0 + p.y * 1.5) - 0.5)), max(1.0 - smoothstep(0.0, 0.07, p.y), 1.0 - smoothstep(0.02, 0.07, abs(p.y - 0.33)))); float spot = step(0.86, p.x) * step(p.x, 0.93) * (1.0 - smoothstep(0.25, 0.32, p.y)); c = mix(vec3(0.86, 0.94, 0.98), vec3(0.16, 0.18, 0.20), max(0.75 * vein, spot)); a = 0.42 + 0.34 * vein + 0.5 * spot; glow = 0.4; a += 0.35 * pow(max(dot(reflect(u_eye, n), normalize(u_sunny)), 0.0), 8.0); }\n"
"  if (back) n = -n; float d = dot(n, normalize(u_sunny)), sky = 0.5 - 0.5 * n.y, form = 0.64 + 0.22 * sky + 0.34 * max(d, 0.0) * mix(0.35, 1.0, f_open) + glow * 0.3;\n"
"  vec3 h = normalize(normalize(u_sunny) - u_eye); float shine = gloss * (pow(max(dot(n, h), 0.0), what == 2 ? 60.0 : 26.0) * (what == 2 ? 1.1 : 0.42) * mix(0.35, 1.0, f_open) + 0.08 * sky);\n"
"  if (what == 2) shine += gloss * 0.7 * smoothstep(0.90, 0.95, dot(n, normalize(vec3(-0.25, -0.85, -0.3) - 0.8 * u_eye)));\n"
"  c = c * f_light * form * mix(vec3(0.94, 0.97, 1.03), vec3(1.0), clamp(d, 0.0, 1.0)) + shine * mix(vec3(1.0), f_light, 0.7); c *= 1.0 + u_own.z * (u_kind == 4 ? 0.75 : 0.4); c += u_own.z * (u_kind == 4 ? 0.035 : 0.02) * vec3(0.62, 0.72, 0.90) * sky; o = vec4(min(c, vec3(1.0)), u_flip.y > 0.0 ? 1.0 : a);\n"
"}\n";
static int shaped(int s) {        /* its body is on the card? */
    GLuint b[2]; int i, nskin_, n; const skin_t *k; if (shape_[s].n) return shape_[s].n > 0;
    if (!SDL_AtomicGet(&made_[s].ready)) return 0; SDL_MemoryBarrierAcquire(); k = made_[s].skin; nskin_ = made_[s].nskin; n = made_[s].nix; for (i = 0; i < nskin_; i++) if (k[i].col[3]) shape_[s].furry = 1;
    gl.GenVertexArrays(1, &shape_[s].vao); gl.BindVertexArray(shape_[s].vao); gl.GenBuffers(2, b); gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof(u16) * n, made_[s].ix, GL_STATIC_DRAW); gl.BindBuffer(GL_ARRAY_BUFFER, b[0]); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(skin_t) * nskin_, k, GL_STATIC_DRAW);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(skin_t), (void *)offsetof(skin_t, p)); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(skin_t), (void *)offsetof(skin_t, n)); gl.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(skin_t), (void *)offsetof(skin_t, col)); gl.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, sizeof(skin_t), (void *)offsetof(skin_t, extra)); gl.VertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, 0, sizeof(skin_t), (void *)offsetof(skin_t, bone)); gl.VertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, 1, sizeof(skin_t), (void *)offsetof(skin_t, much));
    for (i = 0; i < 6; i++) gl.EnableVertexAttribArray(i);
    shape_[s].n = n; shape_[s].corners = nskin_; rt_log("animals: kind %d, %d triangles on %d corners, made in %d ms\n", s, n / 3, nskin_, made_[s].ms); free(made_[s].skin); free(made_[s].ix); return 1;
}
static int init(void) { static int done; if (!done) { prog = glr_program(VS, FS, "small animals"); done = prog ? 1 : -1; if (prog) { extern int timers_turbo; SDL_Thread *t = SDL_CreateThread(make_all, "animals", 0); if (timers_turbo) SDL_WaitThread(t, 0); else SDL_DetachThread(t); } } return done > 0; }
int critters_ready(void) { int p = RD16(AREA_PLACE); return gpu_gl && port_critters && outdoors() && (p == 1 || p == 12 || p == 13 || p == 14 || p == 44 || p == 52) && init(); }
static void step(const view_t *v);
void critters_step(const view_t *v) { MIRROR(MR_CRITTERS, since, PIECE(beast), PIECE(ring), PIECE(nring), PIECE(seed), PIECE(clock_), PIECE(since)); if (mirror_new) { static const span_t s[] = { { 0, SPECIES - 1 }, { 0, 8 }, { -1, 9999 }, { -9999, 9999 }, { -99999, 99999 }, { -99999, 99999 } }; guard_list(beast, sizeof *beast, MOST + 1, s, 6); nring = guard_int(nring, 0, 6); for (int i = 0; i < 6; i++) guard_floats(&ring[i], 12, 1e6f); guard_floats(&clock_, 4, 1e9f); } step(v); TRACE('a', beast, MOST, state); }
static void step(const view_t *v) {
    static int was = -1, test = -2, land; u32 d = vblank_count - since; float p[3]; int k, now = RD16(AREA_MAP) * 64 + RD16(SEASON + 2); eye = *v; eye_on = 1; since = vblank_count;
    if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;
    calm = getenv("HMBTN_CRITTERCALM") != 0; if (getenv("HMBTN_CRITTERBIG")) big = (float)atof(getenv("HMBTN_CRITTERBIG")); for (k = 0; k < 3; k++) p[k] = (float)(s32)RD32(HERO + k * 4); minutes = RD16(HOUR) * 60 + RD16(MINUTE); weather = RD16(WEATHER); season = test >= 0 ? test : RD16(SEASON) & 3;
    if (now != was || (d > 120 && hypotf(p[0] - hero[0], p[2] - hero[2]) > 600) || (land != wings_land() && d > 20)) {
        was = now; land = wings_land(); seed = getenv("HMBTN_SEED") ? (u32)atoi(getenv("HMBTN_SEED")) * 2654435761u | 1 : (seed ^ vblank_count * 2654435761u ^ (u32)SDL_GetPerformanceCounter()) | 1; for (k = 0; k < 8; k++) rnd(); memcpy(hero, p, 12); hero_speed = 0; memset(beast, 0, sizeof beast); memset(ring, 0, sizeof ring); people(0); d = 1;
        if (getenv("HMBTN_CRITTERLOG")) { float q[5], t[3]; int r; for (k = 0; (r = tree_info(k, q)) >= 0; k++) { t[2] = 0; tree_trunk(k, 100, t); rt_log("tree %d: kind %d at %.0f %.0f %.0f, %.0f high, trunk %.0f %.0f, %.0f\n", k, r, q[0], q[1], q[2], q[3], t[0], t[1], t[2]); } }
        if (getenv("HMBTN_CRITTERLOG")) for (k = 0; k < MOST; k++) if (beast[k].state) rt_log("animals: %d kind %d at %.0f %.0f %.0f, he %.0f away\n", k, beast[k].kind, beast[k].p[0], beast[k].p[1], beast[k].p[2], hero_far(beast[k].p));
    }
    if (d > 120) d = 1;
    hero_speed += (hypotf(p[0] - hero[0], p[2] - hero[2]) / (d ? d : 1) * 60 - hero_speed) * .2f; memcpy(hero, p, 12); men_in(); for (; d; d--) live(); men_out();
    if (getenv("HMBTN_CRITTERLOG") && vblank_count % 60 < 2) for (k = 0; k < MOST; k++) if (beast[k].state) rt_log("animal %d: kind %d does %d at %.0f %.0f %.0f, he %.0f away%s\n", k, beast[k].kind, beast[k].state, beast[k].p[0], beast[k].p[1], beast[k].p[2], hero_far(beast[k].p), seen(beast[k].p, 10) ? ", in sight" : "");
}
static float flip_[2];        /* the ducks upside down: at which height the water is, 1 */
static void paint(const view_t *v, int sunny, int over, int from, int to) {
    static const float still[3] = { -.60f, -.75f, -.28f }; const float *s = sunny ? sun_dir : still; int i, on = 0; (void)v;
    for (i = from; i < to; i++) {
        const beast_t *b = &beast[i]; int coats; if (!b->state || (b->kind == DRAGONFLY) != over || (b->state == HIDDEN && b->kind != CRAB) || (b->kind == CRAB && b->sink > .98f) || (flip_[1] > 0 && b->kind != DUCK) || !seen(b->p, 60) || !shaped(b->kind)) continue;
        if (!on) {
            on = 1; gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
            gl.UseProgram(prog); gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
            gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), v->m[6], flip_[1] > 0 ? -v->m[7] : v->m[7], v->m[8]); gl.Uniform2f(gl.GetUniformLocation(prog, "u_flip"), flip_[0], flip_[1]); if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
        }
        pose(b); coats = shape_[b->kind].furry ? 14 : 1;
        gl.Uniform4fv(gl.GetUniformLocation(prog, "u_bone"), kinds[b->kind].nbone * 3, bone[0]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_own"), b->kind == DUCK ? (i % 3 ? .9f : .1f) : b->kind == CAT ? (float)b->count : b->own, fmodf(b->own * 7.7f, 1), minutes >= 720 ? smooth(1080, 1200, (float)minutes) : 1 - smooth(290, 380, (float)minutes), b->kind == CAT ? puss.nap : 0); gl.Uniform1i(gl.GetUniformLocation(prog, "u_kind"), b->kind); gl.Uniform1f(gl.GetUniformLocation(prog, "u_coats"), (float)(coats - 1)); gl.Uniform3f(gl.GetUniformLocation(prog, "u_floor"), b->p[0], b->p[1] - b->size * .25f, b->p[2]);
        gl.Uniform1f(gl.GetUniformLocation(prog, "u_near"), b->kind == CAT ? puss.near_ : 0);
        gl.BindVertexArray(shape_[b->kind].vao);
        gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, b->kind == DRAGONFLY ? wing_from : shape_[b->kind].n, GL_UNSIGNED_SHORT, 0, coats, 0);
        if (b->kind == DRAGONFLY) { gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); gl.DepthMask(0); gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, shape_[DRAGONFLY].n - wing_from, GL_UNSIGNED_SHORT, (void *)(size_t)(wing_from * 2), 1, 0); gl.Disable(GL_BLEND); gl.DepthMask(1); }
    }
}
void critters_draw(const view_t *v, int sunny) {
    float who[MOST][8]; int i, n = 0;
    for (i = 0; i < MOST; i++) {
        static const float half[SPECIES][2] = { { .40f, .17f }, { .30f, .12f }, { .33f, .27f }, { .42f, .06f }, { .38f, .20f }, { .22f, .42f }, { 0, 0 }, { .37f, .115f } }; const beast_t *b = &beast[i]; float *w = who[n], y;
        if (!b->state || b->state == HIDDEN || b->state == CLIMB || b->state == DOWN || b->kind == DUCK || b->sink > .4f || !seen(b->p, 160) || (b->kind == DRAGONFLY && water_wet(b->p[0], b->p[2], &y))) continue;
        memcpy(w, b->p, 12); w[1] -= b->size * (b->kind == DRAGONFLY ? 0 : .10f + (b->hop >= 0 && b->kind != FROG ? .25f * sinf(PI * b->hop) * b->amp : 0)); w[3] = b->face; w[4] = b->size * half[b->kind][0] * (1 - .25f * b->stand); w[5] = b->size * half[b->kind][1]; w[6] = b->kind == DRAGONFLY ? b->size * .40f : 1; w[7] = b->kind == DRAGONFLY ? b->size * .10f : 1; n++;
    }
    if (n) wings_shadows(v, sunny, (const float (*)[8])who, n);
    if (wings_shade == 1) return;
    paint(v, sunny, 0, 0, MOST);
}
/* the ducks as the water shows them, on a sheet of their own; where each of them is: x, z, how far around it nothing else is mirrored */
GLuint critters_mirror(const view_t *v, int w, int h, int sunny, float level, float at[3][4]) {
    static GLuint fbo, tex, dep; static int tw, th; static const float none[4] = { 0, 0, 0, 0 }; int i, n = 0; if (!critters_ready()) return 0;
    for (i = 0; i < MOST && n < 3; i++) if (beast[i].state && beast[i].kind == DUCK && seen(beast[i].p, 60)) { at[n][0] = beast[i].p[0]; at[n][1] = beast[i].p[2]; at[n][2] = beast[i].size * .72f; at[n][3] = beast[i].size * .60f; n++; }
    if (!n) return 0;
    if (w != tw || h != th) {
        if (tex) { gl.DeleteTextures(1, &tex); gl.DeleteTextures(1, &dep); } if (!fbo) gl.GenFramebuffers(1, &fbo); gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
        gl.GenTextures(1, &tex); gl.BindTexture(GL_TEXTURE_2D, tex); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.GenTextures(1, &dep); gl.BindTexture(GL_TEXTURE_2D, dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dep, 0); tw = w; th = h;
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.ClearBufferfv(GL_COLOR, 0, none); gl.ClearBufferfv(GL_DEPTH, 0, none);
    flip_[0] = level; flip_[1] = 1; paint(v, sunny, 0, 0, MOST); flip_[0] = flip_[1] = 0; return tex;
}
void critters_over(const view_t *v, int sunny) { paint(v, sunny, 1, 0, MOST); }
void critters_puss(const view_t *v, int sunny, const puss_t *c) {
    beast_t *b = &beast[MOST]; if (!init()) return; eye = *v; eye_on = 1; puss = *c; minutes = RD16(HOUR) * 60 + RD16(MINUTE); if (!critters_ready()) clock_ = vblank_count / 60.0f;
    memset(b, 0, sizeof *b); b->kind = CAT; b->state = REST; memcpy(b->p, c->p, 12); b->face = c->face; b->size = kinds[CAT].size; b->run = c->run; b->beat = c->beat; b->look = c->look; b->count = c->coat; b->hop = -1; b->own = .37f; b->tilt = c->air + .80f * c->rear; b->p[1] -= c->up + .22f * b->size * sinf(.80f * c->rear);
    paint(v, sunny, 0, MOST, MOST + 1); b->state = FREE_;
}
