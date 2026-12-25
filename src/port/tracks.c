/* Tracks of the animals in the snow. snow.c keeps the picture of all tracks; here is who
 * makes which: the game's own table of animals tells who walks there, so a dog leaves
 * paws, a cow split hooves, a hen three toes. And in the morning there are some already:
 * a rabbit has gone by in the night, birds have looked for seeds, the cat was out. */
#include <math.h>
#include <stdlib.h>
#include <SDL.h>
#include <string.h>
#include "tracks.h"
#include "wings.h"
#include "snow.h"
#include "weeds.h"
#include "crops.h"
#include "cat.h"
#include "amount.h"

#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u
#define YEAR    0x80070CF0u
#define PLACE   0x8009F78Eu
#define ANIMALS 0x800742ECu         /* the game's animals: ten chickens, twenty cows and sheep, the pond, dog, horse, six visitors, three chickens of others */
#define PI 3.14159265f
int port_tracks = 1;

int tracks_on(void) { return port_tracks && snow_ready(); }
int tracks_plain(int kind) { static const int k[] = { 0, 1, 2, 3, 1, 1, 2, 2, 1 }; return kind < 0 || kind > T_HARE ? 1 : k[kind]; }

/* ------------------------------------------------------------ who is it? */
static const gait_t HEN = { T_BIRD, 1, 27, 18, 92, 13, 0 }, CHICK = { T_BIRD, 1, 13, 9, 46, 7, 0 }, DOG = { T_PAW, 1, 27, 24, 165, 25, .45f }, PUP = { T_PAW, 1, 21, 19, 125, 19, .45f }, SMALL = { T_PAW, 1, 11, 9, 80, 10, .45f },
    COW = { T_CLOVEN, 1, 32, 27, 225, 36, .42f }, CALF = { T_CLOVEN, 1, 23, 19, 160, 25, .42f }, SHEEP = { T_CLOVEN, 1, 21, 16, 145, 25, .42f }, LAMB = { T_CLOVEN, 1, 15, 12, 105, 17, .42f }, HORSE = { T_HORSE, 1, 36, 31, 270, 34, .42f }, PONY = { T_HORSE, 1, 27, 23, 200, 26, .42f };
static const gait_t *animal(int kind) {
    switch (kind) {
    case 0x106: case 0x15B: return &DOG; case 0x107: return &PUP; case 0x109: return &HEN; case 0x10A: return &CHICK;
    case 0x108: case 0x10B: case 0x10C: case 0x10D: case 0x10E: case 0x10F: return &SMALL;
    case 0x15E: return &PONY; case 0x15F: return &HORSE;
    case 0x160: case 0x161: return &CALF; case 0x162: case 0x163: return &COW; case 0x164: return &LAMB; case 0x165: case 0x166: return &SHEEP;
    }
    return 0;
}
const gait_t *tracks_of(float x, float z, float size) {
    static const struct { u32 at, one; int n; } part[] = { { 0, 0xB4, 10 }, { 0x708, 0xB8, 20 }, { 0x16F8, 0xF0, 2 }, { 0x18D8, 0xB0, 6 }, { 0x1CF8, 0xB4, 3 } };
    static gait_t man; const gait_t *g, *best = 0; float d, near_ = 110, k; int i, j;
    for (i = 0; i < 5; i++) for (j = 0; j < part[i].n; j++) {
        u32 a = ANIMALS + part[i].at + part[i].one * j; if (!(g = animal(RD16(a)))) continue;
        d = hypotf((s32)RD32(a + 0x38) - x, (s32)RD32(a + 0x40) - z); if (d < near_) { near_ = d; best = g; }
    }
    if (best) return best; if (size < 80) return &SMALL;
    k = fminf(fmaxf(size / 165, .6f), 1.15f); man = (gait_t){ T_BOOT, 0, 54 * k, 27 * k, 262 * k, 32 * k, 0 }; return &man;
}

/* ------------------------------------------------------------ one print after the other */
void tracks_bird(float x, float y, float z, float face, float size, float deep) {
    float c = cosf(face), s = sinf(face); int k; if (!tracks_on() || snow_ground(x, z) < y - 80) return;       /* under a roof */
    for (k = -1; k <= 1; k += 2) snow_press(x - s * k * 9 * size, z + c * k * 9 * size, c - s * k * .10f, s + c * k * .10f, 14 * size, 9.5f * size, T_BIRD, .55f * deep);
}
void tracks_rabbit(float x, float z, float c, float s, float n, float deep) {       /* two long prints beside each other, two small ones behind */
    int k; if (!tracks_on()) return;
    for (k = -1; k <= 1; k += 2) snow_press(x + c * n * .12f - s * k * n * .14f, z + s * n * .12f + c * k * n * .14f, c - s * k * .08f, s + c * k * .08f, n * .15f, n * .062f, T_HARE, deep);
    snow_press(x - c * n * .28f - s * n * .04f, z - s * n * .28f + c * n * .04f, c, s, n * .065f, n * .05f, T_HARE, deep * .85f); snow_press(x - c * n * .52f + s * n * .03f, z - s * n * .52f - c * n * .03f, c, s, n * .065f, n * .05f, T_HARE, deep * .85f);
}
void tracks_cat(float x, float z, float dx, float dz, float deep) { if (tracks_on()) snow_press(x, z, dx, dz, 15, 13, T_PAW, deep); }

/* ------------------------------------------------------------ what went by before he came */
static u32 seed;
static float rnd(void) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static int free_(float x, float z) {
    float q[3]; int k; if (snow_ground(x, z) > 9e5f || !wings_spot(x, z, q) || snow_ground(x, z) < q[1] - 80 || weeds_at(x, z, 150) || crops_at(x, z, 120)) return 0;
    for (k = 0; k < 4; k++) if (!wings_spot(x + (k == 0 ? 45 : k == 1 ? -45 : 0), z + (k == 2 ? 45 : k == 3 ? -45 : 0), q)) return 0;
    return 1;
}
static int way(float x, float z, float a, float l) { float d; for (d = 40; d < l + 40; d += 40) if (!free_(x + cosf(a) * fminf(d, l), z + sinf(a) * fminf(d, l))) return 0; return 1; }
static int start(float *x, float *z) {
    float b[4]; int i; static int test = -1; static float tx, tz; wings_box(b); if (test < 0) test = getenv("HMBTN_TRACKAT") && sscanf(getenv("HMBTN_TRACKAT"), "%f,%f", &tx, &tz) == 2;       /* tests: there */
    if (test) for (i = 0; i < 100; i++) { *x = tx + among(-700, 700); *z = tz + among(-700, 700); if (free_(*x, *z)) return 1; }
    for (i = 0; i < 300; i++) { *x = among(b[0], b[2]); *z = among(b[1], b[3]); if (free_(*x, *z)) return 1; } return 0;
}
/* the next step's direction: mostly straight on, around what is in the way */
static int turn(float x, float z, float *a, float l, float *bend, float wild) {
    int i; float t; *bend += among(-wild, wild); *bend *= .86f; t = *a + *bend; if (way(x, z, t, l * 1.6f)) { *a = t; return 1; }
    for (i = 1; i < 9; i++) { int s = (i & 1) ? 1 : -1; t = *a + s * ((i + 1) / 2) * .38f; if (way(x, z, t, l * 1.3f)) { *a = t; *bend = 0; return 1; } }
    return 0;
}
static int rabbit(float deep) {
    float x, z, sx, sz, a0, n = 118 * among(.94f, 1.06f); int side, i, made = 0; if (!start(&sx, &sz)) return 0; a0 = among(0, 2 * PI);
    for (side = 0; side < 2; side++) {
        float a = a0 + side * PI, bend = 0; x = sx; z = sz;
        for (i = 0; i < 70; i++) {
            float l = i % 23 > 19 ? among(70, 100) : among(185, 290), c, s; if (!turn(x, z, &a, l, &bend, .10f)) break; x += cosf(a) * l; z += sinf(a) * l; c = cosf(a); s = sinf(a); if (side) c = -c, s = -s;       /* all of it one way */
            tracks_rabbit(x, z, c, s, n, deep); made++;
        }
    }
    return made;
}
static int birds(float deep) {
    float x, z; int n = 2 + (int)(rnd() * 2), i, k, made = 0; if (!start(&x, &z)) return 0;
    for (i = 0; i < n; i++) {
        float a = among(0, 2 * PI), bend = 0, bx = x + among(-170, 170), bz = z + among(-170, 170), size = among(.9f, 1.05f); int hops = 7 + (int)(rnd() * 14);
        for (k = 0; k < hops && free_(bx, bz); k++) { float q[3], l = among(34, 62); wings_spot(bx, bz, q); tracks_bird(bx, q[1], bz, a, size, deep); made++; if (rnd() < .18f) a += among(-1.2f, 1.2f); if (!turn(bx, bz, &a, l, &bend, .16f)) break; bx += cosf(a) * l; bz += sinf(a) * l; }
    }
    return made;
}
static int cats(float deep) {       /* from her bowl across the farm: one print before the other */
    float at[2], x, z, a, bend = 0; int i, k; if (!port_cat || RD16(PLACE) != 1) return 0; cat_bowl(at); x = at[0]; z = at[1];
    for (i = 0; i < 40 && !free_(x, z); i++) { x = at[0] + among(-420, 420); z = at[1] + among(-420, 420); } if (i == 40) return 0; a = among(0, 2 * PI);
    for (i = k = 0; i < 190; i++) { float s = (i & 1) ? 7 : -7; if (!turn(x, z, &a, 57, &bend, .035f)) { if (++k > 3) break; a += among(1.8f, 2.6f); continue; } x += cosf(a) * 57; z += sinf(a) * 57; tracks_cat(x - sinf(a) * s, z + cosf(a) * s, cosf(a), sinf(a), deep); }
    return i;
}
/* tests: every animal's prints in rows beside each other, from there on */
static int sheet(void) {
    static const gait_t *const all[] = { &HORSE, &PONY, &COW, &CALF, &SHEEP, &LAMB, &DOG, &PUP, &HEN, &CHICK }; float x0, z0, d; int i, k; if (!getenv("HMBTN_TRACKSHEET") || sscanf(getenv("HMBTN_TRACKSHEET"), "%f,%f", &x0, &z0) != 2) return 0;
    for (i = 0; i < 10; i++) for (k = 0, d = 0; d < 1500; k++, d += all[i]->step) {
        const gait_t *g = all[i]; float x = x0 + d, z = z0 - i * 130, s = (k & 1) ? g->side : -g->side; snow_press(x, z + s, 1, 0, g->len, g->wide, g->kind, 1);
        if (g->back > 0) snow_press(x - g->step * g->back, z - s * .9f, 1, 0, g->len * .92f, g->wide * .92f, g->kind, 1);
    }
    return 1;
}
static int times(float n) { int k = (int)n; return k + (rnd() < n - k); }
void tracks_step(int fresh) {
    static int wait = -1; int place = RD16(PLACE), falls, i, r, b, c, n[3] = { 0, 0, 0 }, minutes = (s16)RD16(0x80070CF8u) * 60 + (s16)RD16(0x80070CFAu); float many = AMT(TRACKS), deep = 1, box[4], area;
    if (fresh) wait = 3; if (wait < 0 || --wait >= 0) return;         /* first the others learn where they are */
    if (!tracks_on() || sheet()) return;
    u64 t0 = SDL_GetPerformanceCounter(); seed = (u32)(place * 7919 + (s16)RD16(DAY) * 104729 + (RD16(SEASON) & 3) * 31 + (s16)RD16(YEAR) * 65537); for (i = 0; i < 5; i++) rnd();
    falls = snow_falls(); if (minutes < 360) minutes += 1440;
    if (falls) { many *= falls == 2 ? 0 : .5f; deep = .65f - (minutes - 360) * .0019f; if (deep < .12f) return; }        /* what the night has left, less with every hour */
    wings_box(box); area = 0; { int k, in = 0; float x, z, q[3]; for (k = 0; k < 400; k++) { x = among(box[0], box[2]); z = among(box[1], box[3]); in += wings_spot(x, z, q); } area = in / 400.0f * (box[2] - box[0]) * (box[3] - box[1]) / 1e8f; }        /* the farm: about 3 */
    r = times((place == 1 || place == 52 || place == 14 || place == 13 || place == 12 ? fminf(1.0f + area * .4f, 2.2f) : 0) * many); b = times(fminf(1.5f + area * 1.6f, 7) * many); c = times((place == 1 ? 1.0f : 0) * fminf(many, 2));
    for (i = 0; i < r; i++) n[0] += rabbit(.85f * deep); for (i = 0; i < b; i++) n[1] += birds(deep); for (i = 0; i < c; i++) n[2] += cats(.8f * deep);
    if (getenv("HMBTN_TRACKLOG")) rt_log("tracks: place %d, area %.2f, at %d: %d rabbits %d hops, %d flocks %d hops, %d cats %d steps, deep %.2f, %.1f ms\n", place, area, minutes, r, n[0], b, n[1], c, n[2], deep, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
}
