/* Hot food. What he has cooked steams while he carries it: soup, stew and rice the most, a
 * pizza or fried things less, bread and biscuits only a little; salads, drinks and sweets
 * are cold. It cools down in about two minutes, also while it is put away. An egg out of
 * the hot spring steams too. The game's pictures stay as they are. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "dish.h"
#include "items.h"
#include "smoke.h"
#include "wind.h"
#include "amount.h"

int port_dish = 1;
#define HELD 0x80071A8Au        /* what is in his hands, and how good it is */
#define DAY 0x80070CF4u
#define SEASON 0x80070CF2u
#define DT (1 / 60.0f)
#define MOST 64
enum { PLATE, BOWL, TUB, MUG, EGG, KINDS };
static const struct { float up, wide; } FROM[KINDS] = { { 10, 9 }, { 14, 9 }, { 18, 7 }, { 17, 3 }, { 21, 3 } };       /* where the food is in the picture, in dots over its lower edge, and how far it reaches to each side */
static const struct { u16 code; u8 from; float hot; } FOOD[] = {
    { 0xB0, BOWL, 1.0f }, { 0xB1, BOWL, 1.0f }, { 0xB2, PLATE, 1.0f }, { 0xC7, MUG, 0.8f }, { 0xCA, BOWL, 0.9f }, { 0xCD, TUB, 1.0f }, { 0xCE, TUB, 1.0f }, { 0xCF, TUB, 1.0f }, { 0xDA, BOWL, 1.0f }, { 0xDB, BOWL, 1.0f }, { 0xDC, BOWL, 1.0f }, { 0xFC, BOWL, 0.9f },
    { 0xAD, PLATE, 0.75f }, { 0xAE, PLATE, 0.8f }, { 0xAF, PLATE, 0.8f }, { 0xB9, BOWL, 0.6f }, { 0xC0, PLATE, 0.7f }, { 0xC1, PLATE, 0.6f }, { 0xC2, PLATE, 0.75f }, { 0xC3, BOWL, 0.5f }, { 0xC4, PLATE, 0.6f }, { 0xC5, PLATE, 0.7f }, { 0xC6, EGG, 0.5f }, { 0x87, PLATE, 0.6f },
    { 0xD7, PLATE, 0.7f }, { 0xD8, PLATE, 0.75f }, { 0xD9, PLATE, 0.8f }, { 0xDD, PLATE, 0.8f }, { 0xDE, PLATE, 0.65f }, { 0xE2, PLATE, 0.7f },
    { 0xBE, PLATE, 0.4f }, { 0xCC, PLATE, 0.45f }, { 0xD3, PLATE, 0.4f }, { 0xD4, PLATE, 0.4f }, { 0xD5, PLATE, 0.4f }, { 0xDF, PLATE, 0.35f }, { 0xF4, PLATE, 0.35f } };
typedef struct { float p[3], v[3], age, life, size, turn, own, thick; } puff_t;
static puff_t puff[MOST]; static int npuff, food = -1, code, good, day; static float since, wait_, clock_; static u32 last;       /* since: seconds out of the pot */
static struct { float x, y, away; u32 when; } seen;
static u32 seed = 0x2C1B3C6D;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }

static void hot(int id) {
    int i; food = -1; for (i = 0; i < (int)(sizeof FOOD / sizeof *FOOD); i++) if (FOOD[i].code == id) food = i;
    code = id; good = RD16(HELD + 2); day = RD16(DAY); since = 0; if (food >= 0) rt_log("dish: %x is hot, blank %u\n", (unsigned)id, vblank_count);
}
void dish_cooked(void) { hot(RD16(HELD)); }
static float heat(void) {       /* how much it steams now */
    float t; if (food < 0) return 0; t = since / (60 + 60 * FOOD[food].hot); return t >= 1 ? 0 : FOOD[food].hot * (1 - t) * (1 - 0.45f * t);
}
static int in_hands(void) { return food >= 0 && RD16(HELD) == code && RD16(HELD + 2) == good; }
void dish_see(const glr_vtx_t *v, const glr_prim_t *p) {
    if (p->tpy >= 512) return;       /* not mine */
    float f[2]; int second; if (food < 0 || !port_dish || !gpu_gl || !in_hands() || seen.when == vblank_count || hand_code(v, p, &second, f) != code || second) return;
    seen.x = f[0]; seen.y = f[1]; seen.away = glr_list_index * 16.0f + 8.0f; seen.when = vblank_count;
}
int dish_ready(void) {
    static u32 was, egg; static int had = -1, test = -1; u32 d = vblank_count - was; int id;
    if (d) {
        was = vblank_count; if (test < 0) test = getenv("HMBTN_HOTDISH") != 0;
        if (in_play()) {
            id = RD16(HELD); if (id != had) { if (had == 0xE8 || had >= 0x122 && had <= 0x125) egg = vblank_count; if (id == 0x87 && RD16(AREA_PLACE) == 12 && egg && vblank_count - egg < 900) { hot(id); egg = 0; } else if (test && id) hot(id); had = id; }       /* tests: everything that he holds has just been cooked */
            if (food >= 0) { since += (d > 30 ? 30 : d) * DT; if (heat() <= 0 || RD16(DAY) != day) food = -1; }
        }
    }
    return gpu_gl && port_dish && in_play() && (npuff || food >= 0 && vblank_count - seen.when < 8);
}
static void step(const view_t *v, int out) {
    int i, k; clock_ += DT;
    if (food >= 0 && vblank_count - seen.when < 8 && (wait_ -= DT) <= 0 && npuff < MOST) {
        int from = FOOD[food].from, s = RD16(SEASON) & 3; float much = heat(), away = seen.away - 10, q = away / v->h, a = among(-1, 1), c[3]; puff_t *f = &puff[npuff++];
        if (out) much *= s == 3 ? 1.25f : s == 1 ? 0.75f : 1;        /* one sees it better in the cold */
        memset(f, 0, sizeof *f); c[0] = (seen.x + a * FROM[from].wide + glr_margin - v->ox) * q - v->t[0]; c[1] = (seen.y - FROM[from].up - among(-1.5f, 1) - v->oy) * q - v->t[1]; c[2] = away - v->t[2];
        for (k = 0; k < 3; k++) f->p[k] = v->back[k] * c[0] + v->back[3 + k] * c[1] + v->back[6 + k] * c[2];
        f->v[1] = -among(70, 110); f->size = among(20, 30); f->life = among(1.9f, 3.0f) * (0.65f + 0.45f * much); f->turn = among(0, 6.283f); f->own = rnd(); f->thick = (out ? 1.9f : 1.25f) * 0.24f * powf(much, 0.8f) * AMT(FOOD);
        wait_ = among(0.13f, 0.27f) / (0.35f + 0.65f * much) / fmaxf(0.3f, fminf(1.6f, AMT(FOOD)));
    }
    for (i = 0; i < npuff; i++) {
        puff_t *f = &puff[i]; float gust = out ? wind_at(f->p[0], f->p[2]) : 0; if ((f->age += DT) > f->life) { puff[i--] = puff[--npuff]; continue; }
        for (k = 0; k < 2; k++) f->v[k * 2] += (sinf(clock_ * (1.3f + 0.4f * k) + f->p[1] * 0.018f + k * 2) * 24 + sinf(clock_ * 2.7f + f->own * 40 + k) * 15 + wind_dir[k] * gust * 130 - f->v[k * 2]) * 2.2f * DT;
        f->v[1] += (-(62 + 70 * expf(-f->age * 1.1f)) - f->v[1]) * 2.0f * DT;
        for (k = 0; k < 3; k++) f->p[k] += f->v[k] * DT;
        f->size += (21 + 14 * gust) * DT; f->turn += (f->own - 0.5f) * 1.3f * DT;
    }
}
void dish_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static float inst[MOST][8]; u32 d = vblank_count - last; int i, n = 0, out = outdoors(); last = vblank_count; if (d > 300) { npuff = 0; d = 1; }
    for (; d; d--) step(v, out);
    for (i = 0; i < npuff; i++) {
        const puff_t *f = &puff[i]; float t = f->age / f->life, a = f->thick * fminf(1, t / 0.18f) * powf(1 - t, 1.3f); if (a < 0.004f) continue; if (a > 0.9f) a = 0.9f;
        inst[n][0] = f->p[0]; inst[n][1] = f->p[1]; inst[n][2] = f->p[2]; inst[n][3] = f->size; inst[n][4] = f->turn; inst[n][5] = f->own; inst[n][6] = 0.2f + 0.7f * t; inst[n][7] = a; n++;
    }
    puffs_draw(v, fbo, w, h, inst, n, out ? 1 : 2, sunny);
}
