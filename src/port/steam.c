/* Steam in his kitchen. When he has cooked, steam rises from the ring he used, up to the
 * hood above the stove; thick at first, then less and less, and after some forty seconds
 * the stove is cold again. The rings are where the game's rooms have them. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "steam.h"
#include "smoke.h"
#include "dish.h"

int port_steam = 1;
#define HERO 0x80071B00u
#define DT (1 / 60.0f)
#define LONG 42.0f          /* seconds */
#define TOP (-760.0f)       /* where the hood takes it in */
#define MOST 120
void o11_80102b6c_orig(void); void o11_8010289c(void);
typedef struct { float p[3], v[2], age, life, size, turn, own; } puff_t;
static const struct { int map; float x, z; } RING[] = { { 84, -2600, 1400 }, { 88, -3000, 2200 }, { 88, -3000, 2600 } };
static puff_t puff[MOST]; static int npuff, ring = -1; static float left, wait_, clock_; static u32 last;
static u32 seed = 0x1F123BB5;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }

static void cooked(void) {
    int i, map = (int)RD32(AREA_MAP) & ~3; float x = (float)(s32)RD32(HERO), z = (float)(s32)RD32(HERO + 8), best = 1e9f; ring = -1; npuff = 0;
    for (i = 0; i < (int)(sizeof RING / sizeof *RING); i++) if (RING[i].map == map) { float d = hypotf(RING[i].x - x, RING[i].z - z); if (d < best) { best = d; ring = i; } }
    left = ring >= 0 ? LONG : 0; last = vblank_count; wait_ = 0; rt_log("steam: he has cooked in map %d, ring %d\n", map, ring);
}
OVL_HOOK(11, 80102b6c, cooking_hold_result) { o11_80102b6c_orig(); cooked(); dish_cooked(); }

int steam_ready(void) {
    static int test = -1; if (test < 0) test = getenv("HMBTN_COOKED") ? atoi(getenv("HMBTN_COOKED")) : 0;       /* tests: he has cooked, at that blank */
    if (test && vblank_count >= (u32)test && in_play()) { test = 0; cooked(); }
    return gpu_gl && port_steam && ring >= 0 && (left > 0 || npuff) && ((int)RD32(AREA_MAP) & ~3) == RING[ring].map && in_play();
}
static void step(void) {
    int i; float much = fminf(1, left / 26); clock_ += DT; left -= DT; if (left < 0) left = 0;
    if (left > 0 && (wait_ -= DT) <= 0 && npuff < MOST) {
        puff_t *q = &puff[npuff++]; float a = among(0, 6.283f), r = 62 * sqrtf(rnd()); memset(q, 0, sizeof *q);
        q->p[0] = RING[ring].x + cosf(a) * r; q->p[2] = RING[ring].z + sinf(a) * r; q->p[1] = -212; q->life = among(2.6f, 3.8f) * (0.6f + 0.4f * much); q->size = among(34, 50); q->turn = among(0, 6.283f); q->own = rnd();
        wait_ = among(0.05f, 0.11f) / (0.35f + 0.65f * much);
    }
    for (i = 0; i < npuff; i++) {
        puff_t *q = &puff[i]; float up = -(105 + 120 * expf(-q->age * 0.9f)); if ((q->age += DT) > q->life) { puff[i--] = puff[--npuff]; continue; }
        q->v[0] += (sinf(clock_ * 1.1f + q->p[1] * 0.012f) * 26 + sinf(clock_ * 2.3f + q->own * 30) * 14 - q->v[0]) * 1.6f * DT; q->v[1] += (cosf(clock_ * 0.9f + q->p[1] * 0.010f) * 26 + sinf(clock_ * 1.9f + q->own * 50) * 14 - q->v[1]) * 1.6f * DT;
        q->p[0] += q->v[0] * DT; q->p[2] += q->v[1] * DT; q->p[1] += up * DT; q->size += 26 * DT; q->turn += (q->own - 0.5f) * 0.9f * DT;
    }
}
void steam_draw(const view_t *v, GLuint fbo, int w, int h) {
    static float inst[MOST][8]; u32 d = vblank_count - last; int i, n = 0; float much = 0.35f + 0.65f * fminf(1, left / 26); last = vblank_count; if (d > 300) d = 300;
    for (; d; d--) step();
    for (i = 0; i < npuff; i++) {
        const puff_t *q = &puff[i]; float t = q->age / q->life, a = 0.62f * much * fminf(1, q->age / 0.35f) * powf(1 - t, 1.2f) * fminf(1, fmaxf(0, (q->p[1] - TOP) / 160)); if (a < 0.004f) continue;
        inst[n][0] = q->p[0]; inst[n][1] = q->p[1]; inst[n][2] = q->p[2]; inst[n][3] = q->size; inst[n][4] = q->turn; inst[n][5] = q->own; inst[n][6] = t; inst[n][7] = a; n++;
    }
    puffs_draw(v, fbo, w, h, inst, n, 2, 0);
}
