/* Fish that jump. One of the fish that swim in the farm's river or pond, or one that nobody has seen yet in
 * the other waters, shoots up through the surface, hangs in the air for a moment, bends and beats with its
 * tail, and falls back head first or flat on its side. Water is torn along on the way out; on the way in it is
 * thrown up in a crown and drops, foam stays for a while and rings run away. Where and when is left to chance
 * over the whole map, wherever he is: more often early in the morning and towards evening, seldom in winter,
 * never in a storm, and never where the water is frozen. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "amount.h"
#include "jump.h"
#include "mirror.h"
#include "lilies.h"
#include "catch.h"
#include "fish.h"
#include "water.h"
#include "hotspring.h"
#include "sun.h"
#include "wings.h"

int port_jump = 1;
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define PI 3.14159265f
#define PULL 2700.0f                /* how fast things fall */
#define RISEN 14.0f                 /* our water stands so much above the game's */
#define LEAPS 6
#define SPRING 12
#define LAKE 13
#define SEA 44
#define BITS 1400
#define RINGS 10
#define LONG 40000                  /* of a splash that is heard */
#define TAKES 5
#define RESTS 24
#define AROUND 2500.0f              /* after a leap the water is quiet for a while so far around it */
extern float spu_master(void); extern void wings_box(float b[4]); extern float wings_top(float x, float z);

typedef struct { int on, who, kind, out, in, flat; u32 own; float x, y, z, vx, vy, vz, yaw, size, phase, roll, spin, bend, top, wait; int left; } leap_t;     /* y: the middle of the fish; top: the surface */
typedef struct { float x, y, z, vx, vy, vz, size, age, life, kind, seed, top; } bit_t;       /* kind: 0 a drop, 1 spray, 2 foam that lies on the water, 3 a ring of it that grows */
static leap_t leap[LEAPS], more[LEAPS]; static struct { float x, z; u32 till; } rest[RESTS]; static int nrest;       /* more: those that will leap once more */
static bit_t bits[BITS]; static int nbit;
static struct { float x, z, much; u32 at; } ring[RINGS]; static int nring;
static struct { int take, at; float l, r; } voice[4]; static s16 *heard_[TAKES]; static int nvoice;
static float place_[2]; static u32 dice = 0x6B8B4567u; static view_t eye;
static float rnd(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return (dice & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

int jump_ready(void) { return gpu_gl && ((port_jump && port_fish) || port_cast) && outdoors() && water_ready(); }
static int seen(float x, float y, float z, float pad) {
    const view_t *v = &eye; float d = v->m[6] * x + v->m[7] * y + v->m[8] * z + v->t[2], sx, sy; if (d < v->h * 0.5f) return 0;
    sx = v->ox + (v->m[0] * x + v->m[1] * y + v->m[2] * z + v->t[0]) * v->h / d; sy = v->oy + (v->m[3] * x + v->m[4] * y + v->m[5] * z + v->t[1]) * v->h / d;
    place_[0] = (sx - v->x1) / (v->x2 - v->x1); place_[1] = (sy - v->y1) / (v->y2 - v->y1);
    return sx > v->x1 - pad && sx < v->x2 + pad && sy > v->y1 - pad && sy < v->y2 + pad;
}
static int wet_at(float x, float z, float *y) { return (water_wet(x, z, y) && !water_iced(x, z)) || water_open_sea(x, z, y); }
static int room(float x, float z, float r, float *y) {        /* open water all round, and nothing over it: no bridge, no pier */
    int i; float q; if (!wet_at(x, z, y) || hotspring_in(x, z) || lilies_at(x, z, r * 0.7f)) return 0;
    for (i = 0; i < 9; i++) { float a = i * PI / 4, d = i < 8 ? r : 0, px = x + cosf(a) * d, pz = z + sinf(a) * d, t; if (!wet_at(px, pz, &q)) return 0; t = wings_top(px, pz); if (t != 0 && t < *y - 60) return 0; }
    return 1;
}
static void rings(float x, float z, float much, int wait) { ring[nring].x = x; ring[nring].z = z; ring[nring].much = much; ring[nring].at = vblank_count + wait; nring = (nring + 1) % RINGS; }
void jump_rises(float r[4][4]) {
    int i, k; if (!jump_ready()) return;
    for (i = 0; i < RINGS; i++) {
        int j = (nring + RINGS - 1 - i) % RINGS, low = 0; float age; if (ring[j].much <= 0 || (s32)(vblank_count - ring[j].at) < 0 || !seen(ring[j].x, 0, ring[j].z, 400)) continue;
        age = (vblank_count - ring[j].at) / 60.0f; if (age > 2.6f) continue;
        for (k = 1; k < 4; k++) if (r[k][3] < r[low][3]) low = k;
        if (r[low][3] >= ring[j].much) return;
        r[low][0] = ring[j].x; r[low][1] = ring[j].z; r[low][2] = age; r[low][3] = ring[j].much;
    }
}
static void put(float x, float y, float z, float vx, float vy, float vz, float size, float life, float kind, float top) { if (nbit < BITS) bits[nbit++] = (bit_t){ x, y, z, vx, vy, vz, size, 0, life, kind, rnd(), top }; }

/* ------------------------------------------------------------ what is heard: a slap, the hole that closes, bubbles, and the drops that come down */
static s16 *make_take(void) {
    s16 *w = (s16 *)calloc(LONG, sizeof(s16)); float *f = (float *)calloc(LONG, sizeof(float)), a = 0, b = 0, c = 0, peak = 1e-6f, body = among(0.060f, 0.085f), tone = among(0.10f, 0.16f); int i, k; if (!w || !f) { free(w); free(f); return 0; }
    for (i = 0; i < LONG; i++) {
        float t = i / 44100.0f, x = rnd() * 2 - 1, slap, whoosh; a += 0.30f * (x - a); b += tone * (x - b); c += 0.022f * (x - c);
        slap = (a - c) * expf(-t * 30) * fminf(t * 400, 1); whoosh = (b - c) * 1.5f * expf(-powf((t - body) / 0.075f, 2)); f[i] = 0.8f * slap + whoosh + (a - b) * 0.16f * smooth(0.10f, 0.24f, t) * expf(-t * 5.5f);
    }
    for (k = 0; k < 26; k++) {       /* bubbles: each rings, a little higher as it comes up; the late, high ones are drops */
        float at = 0.07f + 0.62f * powf(rnd(), 1.5f), late = smooth(0.15f, 0.45f, at), hz = among(420, 900) + late * among(500, 1700), much = among(0.03f, 0.13f) * (1 - 0.6f * late), ph = 0, fall = among(28, 60); int o = (int)(at * 44100);
        for (i = 0; i < 6000 && o + i < LONG; i++) { float t = i / 44100.0f; ph += 2 * PI * hz * (1 + 5 * t) / 44100; f[o + i] += much * sinf(ph) * expf(-t * fall) * fminf(t * 900, 1); }
    }
    for (i = 0; i < LONG; i++) peak = fmaxf(peak, fabsf(f[i]));
    for (i = 0; i < LONG; i++) w[i] = (s16)(f[i] / peak * 26000 * fminf((LONG - i) / 3000.0f, 1));
    free(f); return w;
}
static void heard(float x, float z, float loud) {
    float dx = x - (float)(s32)RD32(HERO), dz = z - (float)(s32)RD32(HERO + 8), d = hypotf(dx, dz), p = 0.7f * (dx * eye.m[0] + dz * eye.m[2]) / (d + 500); int t = (int)(rnd() * TAKES);
    if (d > 6500 || !heard_[t]) return;
    loud /= 1 + d * d / (1500.0f * 1500.0f); nvoice = (nvoice + 1) & 3; voice[nvoice].at = -1; voice[nvoice].take = t; voice[nvoice].l = loud * sqrtf(1 - p); voice[nvoice].r = loud * sqrtf(1 + p); voice[nvoice].at = 0;
}
void jump_sound(s16 *pcm, int frames) {
    int i, k, c; float m = spu_master() * port_jump;
    for (k = 0; k < 4; k++) if (voice[k].l + voice[k].r > 0 && voice[k].at >= 0) for (i = 0; i < frames; i++) {
        float x; if (voice[k].at >= LONG) { voice[k].l = voice[k].r = 0; break; }
        x = heard_[voice[k].take][voice[k].at++] * m;
        for (c = 0; c < 2; c++) { float y = pcm[i * 2 + c] + x * (c ? voice[k].r : voice[k].l); pcm[i * 2 + c] = (s16)(y > 32767 ? 32767 : y < -32768 ? -32768 : y); }
    }
}

/* ------------------------------------------------------------ the leap */
static int resting(float x, float z) { int i; for (i = 0; i < RESTS; i++) if (rest[i].till && (s32)(rest[i].till - vblank_count) > 0 && hypotf(rest[i].x - x, rest[i].z - z) < AROUND) return 1; return 0; }
static int begin(int must, const leap_t *same) {        /* must: a test wants to see it; same: this one has leapt just now */
    int i, k; leap_t q; float at[2], y, T, D;
    for (i = 0; i < LEAPS && leap[i].on; i++) {} if (i == LEAPS) return 0;
    memset(&q, 0, sizeof q); q.who = -1;
    if (same) { q = *same; q.out = q.in = 0; q.roll = 0; q.left--; if (q.who >= 0) { if (!fish_again(q.who, at, &q.yaw, &q.size, &q.kind, &q.own)) return 0; q.x = at[0]; q.z = at[1]; } else { q.yaw += among(-0.9f, 0.9f); q.x += cosf(q.yaw) * q.wait * 60; q.z += sinf(q.yaw) * q.wait * 60; } }
    else if (RD16(AREA_PLACE) == 1) { q.who = fish_pick(rnd(), at, &q.yaw, &q.size, &q.kind, &q.own); if (q.who < 0) return 0; q.x = at[0]; q.z = at[1]; }
    else {
        /* where a fish has a name, only the kinds that leap in life: the lake's carp and the spring's char; of those in the sea, sea bream, squid and angler, none */
        static const int what[6] = { 1, 1, 2, 1, 0, 2 }; int place = RD16(AREA_PLACE); float b[4]; if (place == SEA) return 0;
        wings_box(b); q.x = among(b[0], b[2]); q.z = among(b[1], b[3]); q.yaw = among(-PI, PI); q.own = (u32)(rnd() * 65536);
        q.kind = place == LAKE ? LEAP_CARP : place == SPRING ? LEAP_CHAR : what[(int)(rnd() * 5.99f)]; q.size = (q.kind == LEAP_CARP ? 235 : q.kind == LEAP_CHAR ? 190 : q.kind == 0 ? 250 : q.kind == 1 ? 176 : 125) * among(0.90f, 1.15f);
        if (place == SPRING && hypotf(q.x + 9000, q.z - 6460) < 1500) return 0;       /* the hot water */
    }
    if (!same && !must && resting(q.x, q.z)) return 0;
    if (!wet_at(q.x, q.z, &y) || (must && !seen(q.x, y, q.z, -20))) return 0;
    q.top = y - RISEN; q.vy = -sqrtf(2 * PULL * (q.size * among(0.85f, 1.75f) + 0.55f * q.size + 40)); T = -2 * q.vy / PULL; D = q.size * among(1.7f, 3.0f);
    for (k = 0; k < 8; k++) { float a = q.yaw + (k & 1 ? -1 : 1) * ((k + 1) / 2) * PI / 4, py; if (room(q.x + cosf(a) * D, q.z + sinf(a) * D, 110, &py) && room(q.x + cosf(a) * D * 0.5f, q.z + sinf(a) * D * 0.5f, 60, &py) && fabsf(py - y) < 6) { q.yaw = a; break; } }
    if (k == 8 || !room(q.x, q.z, 60, &y)) return 0;
    if (hypotf(q.x + cosf(q.yaw) * D - (float)(s32)RD32(HERO), q.z + sinf(q.yaw) * D - (float)(s32)RD32(HERO + 8)) < 200) return 0;       /* not into him */
    q.on = 1; q.vx = cosf(q.yaw) * D / T; q.vz = sinf(q.yaw) * D / T; q.y = q.top + 0.55f * q.size; q.phase = among(0, 6); q.flat = rnd() < 0.35f; q.spin = q.flat ? (rnd() < 0.5f ? -1 : 1) * among(1.3f, 1.9f) / T : among(-0.5f, 0.5f) / T; if (!same) { q.left = rnd() < 0.30f ? 1 + (rnd() < 0.25f) : 0; } leap[i] = q; fish_gone(q.who); mirror_tell(MR_LEAP, &q, sizeof q);
    rest[nrest].x = q.x; rest[nrest].z = q.z; rest[nrest].till = (vblank_count + (u32)(60 * among(25, 75) / clampf(AMT(JUMP), 0.25f, 4))) | 1; nrest = (nrest + 1) % RESTS;
    if (getenv("HMBTN_JUMPLOG")) rt_log("jump: blank %u, kind %d%s, %.0f long, at %.0f %.0f %.0f, %.0f far, %.2f s%s%s\n", vblank_count, q.kind, same ? " again" : "", q.size, q.x, q.top, q.z, D, T, q.flat ? ", flat" : "", seen(q.x, q.top, q.z, 0) ? ", in sight" : ""); if (getenv("HMBTN_JUMPLOG")) { seen(q.x + cosf(q.yaw) * D / 2, q.top - 150, q.z + sinf(q.yaw) * D / 2, 0); rt_log("jump: seen at %.3f %.3f\n", place_[0], place_[1]); }
    return 1;
}
static void splash(const leap_t *q, int in) {
    float s = q->size / 176, c = cosf(q->yaw), f = sinf(q->yaw), much = in ? (q->flat ? 1.35f : 1) : 0.55f; int i, n;
    for (n = (int)(30 * much * (0.6f + 0.4f * s)), i = 0; i < n; i++) {          /* a ring of drops, higher in the middle of its thickness */
        float a = 2 * PI * (i + rnd()) / n, o = among(90, 260) * sqrtf(s) * much, up = among(330, 860) * sqrtf(s) * (in ? 1 : 0.75f), r = q->size * (q->flat && in ? 0.30f : 0.14f), ex = q->flat && in ? 1.7f : 1, u = cosf(a) * ex, w = sinf(a);
        put(q->x + (u * c - w * f) * r, q->top - 3, q->z + (u * f + w * c) * r, (u * c - w * f) * o + q->vx * 0.3f, -up, (u * f + w * c) * o + q->vz * 0.3f, among(3.0f, 8.0f) * (0.7f + 0.3f * s), 2, 0, q->top);
    }
    for (n = (int)(20 * much), i = 0; i < n; i++) { float a = 2 * PI * (i + rnd()) / n, o = among(50, 150) * sqrtf(s) * much, r = q->size * 0.15f; put(q->x + cosf(a) * r, q->top - 6, q->z + sinf(a) * r, cosf(a) * o + q->vx * 0.2f, -among(220, 620) * sqrtf(s) * (in ? 1 : 0.8f), sinf(a) * o + q->vz * 0.2f, among(13, 26) * (0.6f + 0.4f * s), among(0.34f, 0.58f), 1, q->top); }
    if (in) for (i = 0; i < 8; i++) put(q->x + among(-9, 9), q->top + 60, q->z + among(-9, 9), among(-45, 45), -among(650, 960) * sqrtf(s), among(-45, 45), among(4, 8.5f), 2, 0, q->top);        /* the water that shoots up when the hole has closed */
    for (i = 0; i < (in ? 3 : 1); i++) put(q->x + among(-0.2f, 0.2f) * q->size, q->top - 1.5f - 0.4f * i, q->z + among(-0.2f, 0.2f) * q->size, q->vx * 0.08f, 0, q->vz * 0.08f, q->size * among(0.34f, 0.52f) * (in ? 1 : 0.75f), among(1.3f, 2.1f), 2, q->top);
    rings(q->x, q->z, (in ? 2.3f : 1.3f) * (0.7f + 0.3f * s) * much, 0); if (in) rings(q->x, q->z, 1.4f * much, 15);
    heard(q->x, q->z, (in ? 0.26f : 0.10f) * much * (0.65f + 0.35f * s));
}
/* The line, or something that he throws, comes down on the water. The game keeps a place on the ground for it and shows it at a
 * point beside and over that; where the lower end of it is seen on the water, there it goes in. */
static int wet_too(float x, float z, float *y) { return water_wet(x, z, y) || water_open_sea(x, z, y); }       /* also through the thin ice along the river */
static int seen_at(float x, float y, float z, float at[3]) {
    const view_t *v = &eye; float e[3], d[3], q, w = y; int i, k; if (v->h <= 0) return 0;
    for (i = 0; i < 3; i++) e[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    d[0] = x + 150 - e[0]; d[1] = y - 52 - e[1]; d[2] = z - 150 - e[2]; if (d[1] < 1) return 0;
    if (!wet_too(x, z, &w)) w = y;
    for (k = 0; k < 3; k++) { float now; q = (w - RISEN - e[1]) / d[1]; at[0] = e[0] + d[0] * q; at[1] = w - RISEN; at[2] = e[2] + d[2] * q; if (!wet_too(at[0], at[2], &now)) return 0; if (fabsf(now - w) < 1) break; w = now; }
    return 1;
}
int jump_hit(float x, float y, float z, float big, int in) {       /* as wide and as high as the game's own picture of it; 0: not our water */
    float at[3], s = sqrtf(big), much = in ? 1 : 0.62f; int i, n, k;
    if (!seen_at(x, y, z, at)) return 0;
    if (getenv("HMBTN_JUMPLOG")) rt_log("cast: blank %u, %.2f %s at %.0f %.0f %.0f\n", vblank_count, big, in ? "in" : "out", at[0], at[1], at[2]);
    for (k = 0; k < 2; k++) for (n = (int)((k ? 26 : 34) * much * s), i = 0; i < n; i++) {       /* the crown: jets that lean outwards, drops at their tips */
        float a = 2 * PI * (i + 0.7f * rnd()) / n, jet = 0.5f + 0.5f * cosf(a * 11 + k), o = (k ? among(120, 200) : among(190, 330)) * s * much, up = (k ? among(420, 760) : among(700, 1000) * (0.72f + 0.36f * jet)) * s * (0.6f + 0.4f * much), r = (k ? 10 : 20) * s;
        put(at[0] + cosf(a) * r, at[1] - 3, at[2] + sinf(a) * r, cosf(a) * o, -up, sinf(a) * o, among(4.0f, 9.5f) * (0.75f + 0.25f * s), 2, 0, at[1]);
    }
    for (n = (int)(20 * much * s), i = 0; i < n; i++) { float a = 2 * PI * (i + rnd()) / n, o = among(90, 230) * s * much, r = 16 * s; put(at[0] + cosf(a) * r, at[1] - 6, at[2] + sinf(a) * r, cosf(a) * o, -among(320, 720) * s, sinf(a) * o, among(15, 30) * (0.6f + 0.4f * s), among(0.30f, 0.52f), 1, at[1]); }
    for (n = (int)((in ? 9 : 16) * s), i = 0; i < n; i++) put(at[0] + among(-8, 8), at[1] - among(2, 26), at[2] + among(-8, 8), among(-46, 46) * (in ? 1 : 1.6f), -among(700, 1120) * s, among(-46, 46) * (in ? 1 : 1.6f), among(4.5f, 9.5f), 2, 0, at[1]);        /* the drop that jumps up in the middle; or what the line takes along */
    put(at[0], at[1] - 1.5f, at[2], 0, 0, 0, 92 * s * much, among(1.2f, 1.7f), 2, at[1]);
    put(at[0], at[1] - 2.0f, at[2], 0, 0, 0, 330 * s * (0.4f + 0.6f * much), in ? 1.5f : 1.1f, 3, at[1]); if (in) put(at[0], at[1] - 1.8f, at[2], 0, 0, 0, 200 * s, 1.9f, 3, at[1]);
    rings(at[0], at[2], 2.6f * s * much, 0); if (in) rings(at[0], at[2], 1.7f * s, 14);
    return 1;
}
void jump_float(float x, float y, float z, int pulls, int n) {
    float at[3]; int i; if (n % (pulls ? 6 : 47) || !seen_at(x, y, z, at)) return;
    if (!pulls || n % 12 == 0) rings(at[0], at[2], pulls ? 1.7f : 0.9f, 0);
    if (pulls) { put(at[0], at[1] - 1.8f, at[2], 0, 0, 0, among(80, 120), 0.8f, 3, at[1]); for (i = 0; i < 5; i++) { float a = among(0, 2 * PI); put(at[0] + cosf(a) * 14, at[1] - 3, at[2] + sinf(a) * 14, cosf(a) * among(50, 150), -among(200, 430), sinf(a) * among(50, 150), among(2.8f, 5.4f), 2, 0, at[1]); } }
    else put(at[0], at[1] - 1.8f, at[2], 0, 0, 0, 90, 1.5f, 3, at[1]);
}
static float often(void) {          /* how many a minute there would be among a hundred fish */
    float t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), k; int w = RD16(WEATHER); static int test = -2; if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;
    if (w > 2) return 0;
    k = 0.75f + 0.75f * smooth(290, 330, t) * (1 - smooth(480, 570, t)) + 0.75f * smooth(960, 1040, t) * (1 - smooth(1170, 1260, t)) - 0.40f * (1 - smooth(270, 320, t) * (1 - smooth(1200, 1300, t)));
    return k * ((test >= 0 ? test : RD16(SEASON) & 3) == 3 ? 0.25f : 1) * (w == 1 ? 1.15f : 1) * AMT(JUMP);
}
void jump_hear(const void *p, u32 n) { int i; for (i = 0; i < LEAPS && leap[i].on; i++) {} if (i == LEAPS || n != sizeof *leap || !port_jump || !port_fish) return; memcpy(&leap[i], p, n); { static const span_t s[] = { { 0, 1 }, { -1, 9999 }, { 0, 9 }, { 0, 1 }, { 0, 1 }, { 0, 1 } }; int left = guard_int(leap[i].left, 0, 3); guard_list(&leap[i], sizeof *leap, 1, s, 6); leap[i].left = left; } fish_gone(leap[i].who); }
void jump_step(const view_t *v) {
    static u32 last; static int map = -1; static float test = -1, wait; float dt = (vblank_count - last) / 60.0f, t; int i, k; if (vblank_count == last) { eye = *v; return; } last = vblank_count; eye = *v;
    for (i = 0; i < TAKES; i++) if (!heard_[i]) { heard_[i] = make_take(); break; }
    if (test < 0) test = getenv("HMBTN_JUMP") ? (float)atof(getenv("HMBTN_JUMP")) : 0;      /* tests: one in sight every so many seconds */
    if (dt > 1 || map != (int)RD32(AREA_MAP)) { map = (int)RD32(AREA_MAP); for (i = 0; i < LEAPS; i++) if (leap[i].on) fish_land(leap[i].who, leap[i].x, leap[i].z, leap[i].yaw); memset(leap, 0, sizeof leap); memset(more, 0, sizeof more); memset(rest, 0, sizeof rest); memset(ring, 0, sizeof ring); nbit = 0; wait = 0.5f; dice ^= (getenv("HMBTN_SEED") ? (u32)atoi(getenv("HMBTN_SEED")) : vblank_count) * 2654435761u; if (!dice) dice = 1; dt = 0; }
    if (!port_jump || !port_fish || mirror_led()) {}        /* led: they leap when they do over there */
    else if (test > 0) { if ((wait -= dt) <= 0) for (k = 0; k < 400; k++) if (begin(1, 0)) { wait = test; break; } }
    else if (RD16(AREA_PLACE) == 1) { if (rnd() < fish_many() * often() * dt / 150) begin(0, 0); }
    else { float b[4]; wings_box(b); t = (b[2] - b[0]) * (b[3] - b[1]) / 1e6f * often() * dt / (RD16(AREA_PLACE) == LAKE ? 360 : 90); while (t > 0) { if (rnd() < t) begin(0, 0); t -= 1; } }      /* so many for a piece of the map; where that is dry, none */
    for (i = 0; i < LEAPS; i++) if (more[i].on && (more[i].vx -= dt) <= 0) { more[i].on = 0; if (!mirror_led()) begin(0, &more[i]); }
    for (i = 0; i < LEAPS; i++) if (leap[i].on) {
        leap_t *q = &leap[i]; float nose, was = q->y; q->vy += PULL * dt; q->x += q->vx * dt; q->y += q->vy * dt; q->z += q->vz * dt; q->phase += dt * 27; q->roll += q->spin * dt * PI * 0.5f; q->bend = 0.55f * sinf(q->phase * 0.37f);
        nose = q->flat ? 0.1f : 0.36f;
        if (!q->out && q->y < q->top + 0.15f * q->size) { q->out = 1; splash(q, 0); }
        if (q->out && !q->in && q->y < q->top - 20 && rnd() < dt * 42) put(q->x - q->vx * 0.05f + among(-14, 14), q->y + among(0, 0.3f) * q->size, q->z - q->vz * 0.05f + among(-14, 14), q->vx * 0.5f + among(-40, 40), q->vy * 0.35f, q->vz * 0.5f + among(-40, 40), among(2.6f, 5.5f), 2, 0, q->top);        /* it drips */
        if (q->out && !q->in && q->vy > 0 && q->y + nose * q->size > q->top) { q->in = 1; splash(q, 1); }
        if (q->in) { q->vy *= expf(-dt * 5); q->vx *= expf(-dt * 3); q->vz *= expf(-dt * 3); if (q->y > q->top + 0.62f * q->size || (q->y - was < 0.5f && dt > 0)) { fish_land(q->who, q->x, q->z, q->yaw); q->on = 0; if (q->left > 0) { more[i] = *q; more[i].on = 1; more[i].wait = among(2.0f, 6.0f); more[i].vx = more[i].wait; } } }
    }
    for (i = k = 0; i < nbit; i++) {
        bit_t *b = &bits[i]; b->age += dt; if (b->kind < 1.5f) { float d = b->kind > 0.5f ? expf(-dt * 2.2f) : 1; b->vx *= d; b->vz *= d; b->vy += (b->kind > 0.5f ? 0.75f : 1) * PULL * dt; if (b->vy > 0 && b->y > b->top + 4) b->age = b->life + 1; }
        b->x += b->vx * dt; b->y += b->vy * dt; b->z += b->vz * dt; if (b->age < b->life) bits[k++] = *b;
    }
    nbit = k;
}
void jump_draw(const view_t *v, int sunny) {
    leaper_t list[LEAPS]; int i, n = 0;
    for (i = 0; i < LEAPS; i++) if (leap[i].on && seen(leap[i].x, leap[i].y, leap[i].z, 60)) {
        const leap_t *q = &leap[i]; leaper_t *o = &list[n++]; float h = hypotf(q->vx, q->vz), a = atan2f(-q->vy * (q->flat && q->vy > 0 ? 0.25f : 0.80f), h), c = cosf(q->yaw), f = sinf(q->yaw), cr = cosf(q->roll), sr = sinf(q->roll), U[3], S[3]; int k;
        o->p[0] = q->x; o->p[1] = q->y; o->p[2] = q->z; o->f[0] = c * cosf(a); o->f[1] = -sinf(a); o->f[2] = f * cosf(a); U[0] = -c * sinf(a); U[1] = -cosf(a); U[2] = -f * sinf(a); S[0] = -f; S[1] = 0; S[2] = c;
        for (k = 0; k < 3; k++) o->u[k] = U[k] * cr + S[k] * sr;
        o->size = q->size; o->phase = q->phase; o->amp = 1.15f; o->bend = q->bend; o->kind = q->kind; o->seed = q->own;
    }
    if (n) fish_air(v, sunny, list, n);
}

/* ------------------------------------------------------------ the splash */
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec4 own; layout(location=2) in vec4 run; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform float u_dot; out vec2 f_c; flat out vec4 f_own; flat out vec3 f_col;\n"      /* own: kind, how old 0..1, dice */
SUN_GLSL
"vec2 dot_at(vec3 v) { return u_p.xy + v.xy * u_p.z / v.z; }\n"
"void main() {\n"
"  const vec2 corner[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1)); f_c = corner[gl_VertexID]; f_own = own; float hid = u_sunk.x > 0.5 ? max(sun_shadow(at.xyz, vec3(0.0), own.z * 6.283, 5), 0.0) : 0.0;\n"
"  f_col = u_sunk.x > 0.5 ? mix(mix(u_dark, vec3(1.0), 0.35), mix(u_lit, vec3(1.0), 0.5), 1.0 - hid) : vec3(0.90, 0.95, 1.0); vec3 v; float z; vec2 q; gl_Position = vec4(0.0, 0.0, -1.0, 1.0);\n"
"  if (own.x > 1.5) { float r = own.x > 2.5 ? at.w : at.w * (0.55 + 0.75 * sqrt(own.y)); v = u_r * (at.xyz + vec3(f_c.x * r, 0.0, f_c.y * r)) + u_t; if (v.z < 900.0) return; q = dot_at(v); z = v.z - 6.0; }\n"
"  else { v = u_r * at.xyz + u_t; if (v.z < 900.0) return; float size = at.w * (own.x > 0.5 ? 0.7 + 1.5 * sqrt(own.y) : 1.0), r = max(size * u_p.z / v.z, 0.8 * u_dot); q = dot_at(v); vec2 e = f_c * r;\n"
"    if (own.x < 0.5) { vec2 d = dot_at(u_r * (at.xyz + run.xyz * 0.014) + u_t) - q; float l = length(d); if (l > 0.01) { d /= l; e = d * f_c.x * (r + 0.5 * l) + vec2(-d.y, d.x) * f_c.y * r; } }\n"
"    q += e; z = v.z - size * 0.4; }\n"
"  gl_Position = vec4((q / vec2(512.0, 256.0) - 1.0) * z, 4.0, z);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_c; flat in vec4 f_own; flat in vec3 f_col; out vec4 o;\n"
"float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"float b(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + 1.0), f.x), f.y); }\n"
"void main() {\n"
"  float d = length(f_c), a; vec3 c = f_col;\n"
"  if (f_own.x < 0.5) { a = (1.0 - smoothstep(0.55, 1.0, d)) * 0.92; c *= mix(vec3(0.70, 0.84, 0.95), vec3(1.0), smoothstep(0.75, 0.10, length(f_c - vec2(-0.2, -0.25)))); }\n"
"  else if (f_own.x < 1.5) { float n = b(f_c * 2.4 + f_own.z * 90.0) * 0.6 + b(f_c * 5.5 + f_own.z * 50.0) * 0.4; c *= mix(vec3(0.80, 0.90, 0.97), vec3(1.0), n); a = pow(max(1.0 - d, 0.0), 0.9) * smoothstep(0.25, 0.75, n) * 0.95 * (1.0 - f_own.y * f_own.y); }\n"
"  else if (f_own.x > 2.5) { float t = f_own.y, a_ = atan(f_c.y, f_c.x), R = 0.10 + 0.82 * pow(t, 0.62), wide = mix(0.10, 0.045, t), n = b(f_c * 8.0 + f_own.z * 50.0) * 0.5 + b(f_c * 19.0 + f_own.z * 40.0) * 0.5, w = (d - R - 0.05 * (n - 0.5) - 0.018 * sin(a_ * 11.0 + f_own.z * 40.0)) / wide;\n"
"    a = (exp(-w * w) * smoothstep(0.22 + 0.30 * t, 0.66 + 0.22 * t, n) * 0.70 * smoothstep(0.0, 0.10, t) + 0.30 * exp(-pow((d - R * 0.62) / wide * 0.8, 2.0)) * smoothstep(0.40, 0.75, n)) * pow(1.0 - t, 0.8) * (1.0 - smoothstep(0.94, 1.0, d)); c *= vec3(0.92, 0.97, 1.0); }\n"
"  else { vec2 q = f_c * 3.4 + f_own.z * 90.0; float l = 1.0 - abs(2.0 * b(q + 0.6 * b(q * 2.0)) - 1.0), n = b(f_c * 9.0 + f_own.z * 40.0), t = f_own.y; c *= vec3(0.93, 0.97, 1.0); a = smoothstep(0.42 + 0.45 * t, 0.80 + 0.22 * t, l * 0.8 + 0.35 * n) * smoothstep(1.0, 0.45, d + 0.3 * (n - 0.5)) * (1.0 - t) * smoothstep(0.0, 0.05, t) * 0.85; }\n"
"  if (a < 0.006) discard; o = vec4(min(c, 1.0), min(a, 1.0));\n"
"}\n";
void jump_over(const view_t *v, int sunny) {
    static GLuint prog, vao, vbo; static int bad; static float g[BITS][12]; int i, n = 0, k; if (!nbit || bad) return;
    if (!prog) { prog = glr_program(VS, FS, "splash of a fish"); if (!prog) { bad = 1; return; } gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); for (i = 0; i < 3; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribPointer(i, 4, GL_FLOAT, 0, 48, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(i, 1); } }
    for (k = 3; k >= 0; k--) for (i = 0; i < nbit; i++) { const bit_t *b = &bits[i]; float *q = g[n]; if ((int)(b->kind + 0.5f) != k) continue; q[0] = b->x; q[1] = b->y; q[2] = b->z; q[3] = b->size; q[4] = b->kind; q[5] = b->age / b->life; q[6] = b->seed; q[7] = 0; q[8] = b->vx; q[9] = b->vy; q[10] = b->vz; q[11] = 0; n++; }       /* the foam lies lowest */
    gl.UseProgram(prog); if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform1f(gl.GetUniformLocation(prog, "u_dot"), 1.0f / v->s);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(0);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof g[0] * n, g, GL_STREAM_DRAW); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, n, 0);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
