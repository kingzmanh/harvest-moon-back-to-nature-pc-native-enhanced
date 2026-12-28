/* Breath in the cold. In winter, out of doors, whoever breathes sends a small cloud from
 * his mouth now and then: the player, the people he meets, and his animals. It comes out
 * quickly, slows down at once, rises a little and is gone after a second or so; who has
 * just walked breathes faster. On a cold morning, in the evening and at night it is
 * thicker than at noon. The game draws everybody through one of two functions; there it
 * is known where they stand on the screen and which way they look. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "breath.h"
#include "smoke.h"
#include "sun.h"
#include "wind.h"

int port_breath = 1;
#define SEASON 0x80070CF2u
#define HOUR   0x80070CF8u
#define HERO   0x80071B00u
#define DT (1 / 60.0f)
#define WHO 32
#define MOST 260
void f_80016054_orig(void); void o11_80108cd0(void); void o11_8010b1c4(void); void o11_800de8a4(void); void o11_800e047c(void); void o11_8010b67c(void); void o11_800ffe64(void); void f_800132f0(void); void o11_800ca044_orig(void); void o11_800d0198_orig(void);

/* where the mouth is, in dots of the game's own picture: beside the feet and above them, for one who looks towards us
 * and for one who looks away; how big a breath, how long until the next one */
typedef struct { int first, last; float side, up, side2, up2, size, every; } body_t;
static const body_t PERSON = { 0, 0, 6, 19, 6, 17.5f, 1, 3.4f }, ASLEEP = { 1, 1, -9, 24, 0, 0, 0.8f, 4.6f }, BEAST[] = {
    { 0x106, 0x106, 10, 5, 9, 9, 0.62f, 1.5f }, { 0x107, 0x107, 8, 4, 7, 7, 0.5f, 1.4f }, { 0x15B, 0x15B, 10, 5, 9, 9, 0.62f, 1.5f },          /* dogs */
    { 0x108, 0x108, 7, 5, 6, 8, 0.45f, 2.2f },                                                                                 /* a cat */
    { 0x15E, 0x15E, 14, 12, 13, 21, 1.0f, 3.2f }, { 0x15F, 0x15F, 21, 16, 20, 31, 1.45f, 3.8f },                                         /* the horse */
    { 0x160, 0x160, 12, 7, 12, 14, 0.95f, 3.0f }, { 0x161, 0x162, 18, 11, 18, 29, 1.5f, 3.6f },                                         /* cows */
    { 0x163, 0x164, 8, 4, 8, 11, 0.75f, 2.8f }, { 0x165, 0x166, 12, 5, 13, 18, 1.1f, 3.2f },                                          /* sheep */
};
typedef struct { u32 id, seen; const body_t *b; int face; float ref[3], was[3], go[2], phase, calm; u32 rnd; } who_t;
typedef struct { float p[3], v[3], age, life, size, grow, turn, own, thick; } puff_t;
static who_t who[WHO]; static puff_t puff[MOST]; static int npuff;
static u32 seed = 0x2545F491;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }

int breath_ready(void) { return gpu_gl && port_breath && outdoors() && in_play() && (RD16(SEASON) & 3) == 3; }

static void drawn(u32 id, const body_t *b, int face, u32 pos) {
    int i, old = 0; who_t *q; if (!breath_ready() || face < 0 || face > 3) return;
    for (i = 0; i < WHO; i++) { if (who[i].id == id) break; if (who[i].seen < who[old].seen) old = i; }
    if (i == WHO) { i = old; memset(&who[i], 0, sizeof who[i]); who[i].id = id; who[i].phase = rnd() * b->every; }
    q = &who[i]; q->b = b; q->face = face; q->seen = vblank_count;
    q->ref[0] = (float)(s32)RD32(pos) + 150; q->ref[1] = (float)(s32)RD32(pos + 4) - 100; q->ref[2] = (float)(s32)RD32(pos + 8) - 150;       /* the game itself puts them there */
}
static void animal(u32 a) {
    int i, kind = RD16(a); for (i = 0; i < (int)(sizeof BEAST / sizeof *BEAST); i++) if (kind >= BEAST[i].first && kind <= BEAST[i].last) { drawn(a, &BEAST[i], (s16)RD16(a + 0x22), a + 0x38); return; }
}
OVL_HOOK(11, 800d0198, farm_request_project) { if (breath_ready()) animal(A0); o11_800d0198_orig(); }        /* the dog */
HOOK_FN(80016054, sprite_draw_traced) {
    if (breath_ready()) { static int say = -1; if (say < 0) say = getenv("HMBTN_BREATHLOG") != 0; if (say && RA == 0x800C37D8u && vblank_count % 20 < 3) rt_log("breath: villager %d at %d %d %d facing %d\n", RD16(A2 - 0x80), (s32)RD32(A2 - 0x80 + 48), (s32)RD32(A2 - 0x80 + 52), (s32)RD32(A2 - 0x80 + 56), (s16)RD16(A2 - 0x80 + 6)); if (RA == 0x800C37D8u) drawn(A2, &PERSON, (s16)RD16(A2 - 0x80 + 6), A2 - 0x80 + 48); else animal(A2 - 0x78); }
    f_80016054_orig();
}
OVL_HOOK(11, 800ca044, player_draw_body) {
    extern void coop_look(void); u32 from = RD32(RD32(0x8005E3C0u) + 280); s32 at[3] = { (s32)RD32(HERO), (s32)RD32(HERO + 4), (s32)RD32(HERO + 8) }; coop_look();
    int mode = RD16(A0 + 0x3C), lies = mode == 0x2D; if (breath_ready() && mode != 0x2C && mode != 0x54) drawn(1, lies ? &ASLEEP : &PERSON, lies ? 0 : RD16(A0 + 0x38), HERO);
    { extern int coop_self(void); if (!coop_self()) o11_800ca044_orig(); } person_forward(from, RD32(RD32(0x8005E3C0u) + 280), at);
    if (getenv("HMBTN_COOK")) {       /* tests: he cooks: a dish is made of nothing */
        static int part; if (in_play() && vblank_count > 4240 && !part) { part = 1; WR32(0x8006C844u, RD32(0x8006C844u) | 3u << 27); o11_800ffe64(); A0 = 10; A1 = 0; A2 = 2; f_800132f0(); WR32(0x801273DCu, 0x8010289Cu); }
    }
    if (getenv("HMBTN_BEASTSBY") && in_play()) {       /* tests: his animals, all beside him, looking the way that is given */
        static const struct { int kind, x, z; } WHAT[6] = { { 0x106, 250, -250 + 700 }, { 0x15F, 900, 300 }, { 0x162, -800, -400 }, { 0x165, 100, -800 }, { 0x15E, 1300, 500 }, { 0x107, -1100, 0 } }; static u32 at[6]; static int put; int i, k;
        if (!put++) for (i = 0; i < 4; i++) { A0 = (u32)WHAT[i].kind; A1 = 1; A2 = 0; if (i == 0) o11_80108cd0(); else if (i == 1) o11_8010b1c4(); else if (i == 2) o11_800de8a4(); else o11_800e047c(); at[i] = V0; if (i == 1) { A0 = V0; o11_8010b67c(); } if (!i && !V0) { u32 a; for (a = 0x80075000u; a < 0x80075ad4u; a += 4) if (RD16(a) == 0x106 || RD16(a) == 0x107) at[0] = a; } rt_log("tests: animal %x at %x\n", WHAT[i].kind, at[i]); }
        for (i = 0; i < 4; i++) if (at[i]) { for (k = 0; k < 3; k++) WR32(at[i] + 0x38 + k * 4, RD32(HERO + k * 4) + (u32)(k == 0 ? WHAT[i].x : k == 2 ? WHAT[i].z : 0)); WR32(at[i] + 0x2C, RD32(HERO - 4)); WR16(at[i] + 0x30, RD16(HERO - 2)); WR16(at[i] + 0x2E, RD16(HERO - 4)); WR16(at[i] + 0x22, atoi(getenv("HMBTN_BEASTSBY"))); }
    }
}

static const float WAY[4][2] = { { 0, -1 }, { -1, 0 }, { 0, 1 }, { 1, 0 } };        /* down, left, up, right on the pad: along the world's x and z */
static void step(const view_t *v) {
    float hour = RD16(HOUR) + RD16(HOUR + 2) / 60.0f, cold = 1 - 0.38f * fmaxf(0, 1 - fabsf(hour - 13) / 4.5f); int i, k;
    for (i = 0; i < WHO; i++) {
        who_t *q = &who[i]; float d, t, long_ = 0.62f, mouth[3], c[3], z, before, px, py; const body_t *b = q->b; if (!q->seen || vblank_count - q->seen > 6) continue;
        d = hypotf(q->ref[0] - q->was[0], q->ref[2] - q->was[2]); for (k = 0; k < 2; k++) q->go[k] += ((d > 200 ? 0 : (q->ref[k * 2] - q->was[k * 2]) / DT) - q->go[k]) * 6 * DT; memcpy(q->was, q->ref, sizeof q->was); q->calm += ((d > 1 ? 0.55f : 1) - q->calm) * DT * 0.5f; if (q->calm < 0.5f) q->calm = 1;
        before = q->phase; q->phase += DT / q->calm; if (q->phase >= b->every) { q->phase -= b->every * among(0.94f, 1.06f); before = -1; }
        t = q->phase; if (t < 0 || t > long_ || (int)(t / 0.07f) == (int)(before / 0.07f) && before >= 0 || npuff >= MOST) continue;
        z = v->m[6] * q->ref[0] + v->m[7] * q->ref[1] + v->m[8] * q->ref[2] + v->t[2]; if (z < v->h) continue;
        { int front = q->face == 0 || q->face == 3; float side = front ? b->side : b->side2; const float *r = q->ref;
          px = v->ox + (v->m[0] * r[0] + v->m[1] * r[1] + v->m[2] * r[2] + v->t[0]) * v->h / z + (q->face < 2 ? -side : side); py = v->oy + (v->m[3] * r[0] + v->m[4] * r[1] + v->m[5] * r[2] + v->t[1]) * v->h / z - (front ? b->up : b->up2); }
        c[0] = (px - v->ox) * z / v->h - v->t[0]; c[1] = (py - v->oy) * z / v->h - v->t[1]; c[2] = z - v->t[2]; for (k = 0; k < 3; k++) mouth[k] = v->back[k] * c[0] + v->back[3 + k] * c[1] + v->back[6 + k] * c[2];
        if (b == &PERSON && getenv("HMBTN_BREATHLOG")) rt_log("breath: %s breathes, blank %u, at %.0f %.0f\n", q->id == 1 ? "he" : "villager", vblank_count, mouth[0], mouth[2]);
        { puff_t *f = &puff[npuff++]; float soft = sinf(3.1416f * fminf(1, t / long_ + 0.12f)), sz = b->size; memset(f, 0, sizeof *f);
          f->p[0] = mouth[0] + WAY[q->face][0] * 26; f->p[1] = mouth[1]; f->p[2] = mouth[2] + WAY[q->face][1] * 26;
          f->v[0] = WAY[q->face][0] * 400 * sqrtf(sz) * among(0.7f, 1.15f) + among(-30, 30) + q->go[0] * 1.05f; f->v[1] = among(-22, 26); f->v[2] = WAY[q->face][1] * 400 * sqrtf(sz) * among(0.7f, 1.15f) + among(-22, 22) + q->go[1] * 1.05f;
          f->size = 24 * sz * among(0.85f, 1.15f); f->grow = 74 * sz; f->life = among(1.0f, 1.55f) * (0.7f + 0.3f * sz); f->turn = among(0, 6.283f); f->own = rnd(); f->thick = cold * (0.45f + 0.55f * soft) * 2.3f; }
    }
    for (i = 0; i < npuff; i++) {
        puff_t *f = &puff[i]; float gust = wind_at(f->p[0], f->p[2]); if ((f->age += DT) > f->life) { puff[i--] = puff[--npuff]; continue; }
        f->v[0] += (wind_dir[0] * gust * 95 - f->v[0]) * 3.0f * DT; f->v[2] += (wind_dir[1] * gust * 95 - f->v[2]) * 3.0f * DT; f->v[1] += (-42 - f->v[1]) * 1.8f * DT;
        for (k = 0; k < 3; k++) f->p[k] += f->v[k] * DT;
        f->size += f->grow * DT * (1 - 0.45f * f->age / f->life);
    }
}
void breath_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static u32 last; static float inst[MOST][8]; u32 d = vblank_count - last; int i, n = 0; last = vblank_count;
    if (d > 200) { npuff = 0; d = 1; }
    for (; d; d--) step(v);
    for (i = 0; i < npuff; i++) {
        const puff_t *f = &puff[i]; float t = f->age / f->life, a = f->thick * fminf(1, t / 0.10f) * powf(1 - t, 1.5f); if (a < 0.004f) continue;
        inst[n][0] = f->p[0]; inst[n][1] = f->p[1]; inst[n][2] = f->p[2]; inst[n][3] = f->size; inst[n][4] = f->turn; inst[n][5] = f->own; inst[n][6] = 0.25f + 0.6f * t; inst[n][7] = a; n++;
    }
    { static int log_on = -1; if (log_on < 0) log_on = getenv("HMBTN_BREATHLOG") != 0; if (log_on && n) rt_log("breath: blank %u, %d puffs, first at %.0f %.0f %.0f size %.0f thick %.2f; him %.0f %.0f %.0f\n", vblank_count, n, inst[0][0], inst[0][1], inst[0][2], inst[0][3], inst[0][7], (float)(s32)RD32(HERO), (float)(s32)RD32(HERO + 4), (float)(s32)RD32(HERO + 8)); }
    puffs_draw(v, fbo, w, h, inst, n, 1, sunny);
}
