/* Petals and leaves. In spring the cherry trees let go of their petals, in autumn the
 * trees that turn let go of their leaves, each in the colours it wears: maples red and
 * orange, the round ones golden, the cherries fiery, and now and then a yellow one
 * from those that stay green. They come loose in the gusts, swing down through
 * the air and drift with the wind, and lie under the trees, in the grass and on the
 * water. Whoever walks through them stirs them up. In the rain they are heavy and
 * stick to the ground. Each stays where it lies until something moves it. */
#include <math.h>
#include "amount.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "leaves.h"
#include "water.h"
#include "wind.h"
#include "sun.h"
#include "rain.h"
#include "after.h"
#include "wet.h"
#include "mirror.h"

int port_leaves = 1;
#define SEASON  0x80070CF2u
#define HERO    0x80071B00u
#define PI 3.14159265f
#define DT (1 / 60.0f)
#define MOST 10800
#define FAR_ 4200.0f

static u32 seed = 0x1B56C4E9;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

/* ------------------------------------------------------------ the land */
static struct { int w, h, fresh; float x, z, step, *y; u8 *ok, *raw; } land;       /* ok: 0 not here (a roof, a wall), 1 bare, 2 grass, 3 water */
void leaves_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall) {
    int i; free(land.y); free(land.ok); free(land.raw); land.w = w; land.h = h; land.x = x; land.z = z; land.step = step; land.fresh = 1;
    land.y = malloc(sizeof(float) * w * h); land.ok = calloc((size_t)w * h, 1); land.raw = malloc((size_t)w * h); if (!land.y || !land.ok || !land.raw) { land.w = land.h = 0; return; }
    memcpy(land.y, height, sizeof(float) * w * h);
    for (i = 0; i < w * h; i++) land.raw[i] = !kind[i * 4 + 3] || wall[i] ? 0 : kind[i * 4 + 2] ? 2 : 1;
}
static int cell(float x, float z) { int i = (int)floorf((x - land.x) / land.step), j = (int)floorf((z - land.z) / land.step); return land.w && i >= 0 && j >= 0 && i < land.w && j < land.h ? j * land.w + i : -1; }
static void slope(int c, float s[2]) {      /* how the ground leans there */
    int i = c % land.w, j = c / land.w; s[0] = s[1] = 0;
    if (i < 1 || j < 1 || i >= land.w - 1 || j >= land.h - 1 || !land.ok[c - 1] || !land.ok[c + 1] || !land.ok[c - land.w] || !land.ok[c + land.w] || land.ok[c] == 3) return;
    s[0] = clampf((land.y[c + 1] - land.y[c - 1]) / (2 * land.step), -1, 1); s[1] = clampf((land.y[c + land.w] - land.y[c - land.w]) / (2 * land.step), -1, 1);
}
static float ground(float x, float z, int c, const float s[2]) {        /* between the squares too */
    float cx = land.x + (c % land.w + 0.5f) * land.step, cz = land.z + (c / land.w + 0.5f) * land.step; return land.y[c] + s[0] * (x - cx) + s[1] * (z - cz);
}

/* ------------------------------------------------------------ what falls from which tree */
enum { PETAL, OVAL, LOBED, SHAPES };
enum { T_TOWN, T_CONIFER, T_MAPLE, T_SPRUCE, T_ROUND, T_CHERRY, T_APPLE = 11 };
typedef struct { int shape, lie; float rate, size; u8 col[5][3]; } shed_t;     /* lie: how many belong to a tree; rate: how many a second come loose in a middling wind */
static const shed_t blossom = { PETAL, 115, 1.30f, 15.5f, { { 255, 204, 220 }, { 252, 184, 206 }, { 255, 224, 234 }, { 255, 212, 226 }, { 248, 172, 198 } } },
    maple = { LOBED, 44, 0.36f, 22.0f, { { 184, 48, 30 }, { 212, 100, 36 }, { 148, 32, 34 }, { 218, 146, 46 }, { 136, 78, 40 } } },
    gold = { OVAL, 40, 0.34f, 18.0f, { { 206, 164, 62 }, { 172, 126, 48 }, { 222, 190, 88 }, { 148, 106, 48 }, { 190, 140, 50 } } },
    fire = { OVAL, 46, 0.42f, 18.0f, { { 214, 78, 38 }, { 186, 56, 32 }, { 228, 122, 52 }, { 156, 48, 34 }, { 208, 150, 58 } } },
    apple = { OVAL, 40, 0.32f, 18.0f, { { 222, 150, 48 }, { 206, 104, 38 }, { 226, 176, 60 }, { 184, 76, 34 }, { 150, 92, 42 } } },
    green = { OVAL, 14, 0.11f, 17.0f, { { 204, 184, 74 }, { 168, 164, 68 }, { 214, 166, 62 }, { 146, 152, 66 }, { 170, 124, 52 } } };
/* what a storm tore off, in summer: still green (after.c knows for how long it lies there) */
static const shed_t torn = { OVAL, 95, 0.004f, 21.0f, { { 86, 138, 40 }, { 62, 116, 34 }, { 116, 158, 52 }, { 74, 126, 44 }, { 150, 150, 60 } } },
    torn_maple = { LOBED, 95, 0.004f, 24.0f, { { 96, 140, 58 }, { 74, 118, 50 }, { 122, 156, 70 }, { 86, 126, 58 }, { 150, 156, 76 } } };
static const shed_t *shed_of(int kind, int season) {
    if (season == 1) return kind == T_CONIFER || kind == T_SPRUCE || after_share() <= 0 ? 0 : kind == T_MAPLE ? &torn_maple : &torn;
    if (season == 0) return kind == T_CHERRY ? &blossom : 0;
    if (season != 2) return 0;
    return kind == T_MAPLE ? &maple : kind == T_ROUND ? &gold : kind == T_CHERRY ? &fire : kind == T_APPLE ? &apple : kind == T_TOWN ? &green : 0;
}

typedef struct { float at[4]; const shed_t *shed; int first, n; } source_t;      /* x, z of the trunk, height, width */
static source_t from[128]; static float from_y[128]; static int nfrom;
enum { GONE, FALLS, LIES, SWIMS };
typedef struct { float p[3], v[3], yaw, spin, tip[2], rest[2], lean[2], phase, own, life, grow; int state; u8 shape, col[3]; float size, lift; } leaf_t;
static leaf_t leaf[MOST]; static int nleaf, was_map = -1, was_season = -1, was_n = -1; static float clock_; static int stirred; static u32 tick;
MIRROR_WALKERS
#define hero men__[who__]
#define walk pace__[who__]

static int season_now(void) {
    static int test = -2; if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;
    return test >= 0 ? test : RD16(SEASON) & 3;
}

static void rests(leaf_t *f, int c) {       /* it has come down */
    f->state = land.ok[c] == 3 ? SWIMS : LIES; f->v[0] = f->v[1] = f->v[2] = 0; f->rest[0] = among(-0.34f, 0.34f); f->rest[1] = among(-0.34f, 0.34f); f->spin = 0;
    if (f->state == SWIMS) { f->rest[0] = f->rest[1] = 0; f->life = fminf(f->life, among(10, 26)); }
    f->lift = land.ok[c] == 2 ? 30 + 14 * f->own : land.ok[c] == 3 ? 17 : 2.5f + 2 * f->own;
}
static void loose(leaf_t *f, const source_t *s, int k) {       /* from somewhere in the crown */
    float a = among(0, 2 * PI), r = s->at[3] * 0.5f * sqrtf(rnd()) * 0.95f, up = among(0.40f, 0.80f) - 0.18f * r / (s->at[3] * 0.5f);
    f->p[0] = s->at[0] + cosf(a) * r; f->p[2] = s->at[1] + sinf(a) * r; f->p[1] = from_y[k] - s->at[2] * up;
    f->v[0] = f->v[2] = 0; f->v[1] = 20; f->state = FALLS; f->grow = 0; f->lean[0] = f->lean[1] = 0; f->spin = among(-1.6f, 1.6f); f->phase = among(0, 2 * PI);
    f->life = s->n / s->shed->rate * among(0.6f, 1.3f);
}

/* the land is new: what can be walked to from the trees, without the roofs */
static void survey(void) {
    int n = land.w * land.h, i, k, a, b, head = 0, tail = 0, *line; float level; static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
    land.fresh = 0; if (n <= 0 || !(line = malloc(sizeof(int) * n))) return;
    memset(land.ok, 0, n);
    for (i = 0; i < n; i++) if (water_wet(land.x + (i % land.w + 0.5f) * land.step, land.z + (i / land.w + 0.5f) * land.step, &level)) { land.raw[i] = 3; land.y[i] = level; }
    for (k = 0; k < nfrom; k++) {
        int c = cell(from[k].at[0], from[k].at[1]), best = -1, near_ = 1 << 20; if (c < 0) continue;
        for (b = -12; b <= 12; b++) for (a = -12; a <= 12; a++) { int x = c % land.w + a, z = c / land.w + b, q = z * land.w + x; if (x < 0 || z < 0 || x >= land.w || z >= land.h || !land.raw[q] || land.raw[q] == 3 || fabsf(land.y[q] - from_y[k]) > 70 || a * a + b * b >= near_) continue; near_ = a * a + b * b; best = q; }
        if (best >= 0 && !land.ok[best]) { land.ok[best] = land.raw[best]; line[tail++] = best; }
    }
    while (head < tail) {
        int c = line[head++];
        for (k = 0; k < 4; k++) {
            int x = c % land.w + DX[k], z = c / land.w + DZ[k], q = z * land.w + x; if (x < 0 || z < 0 || x >= land.w || z >= land.h || land.ok[q] || !land.raw[q]) continue;
            if (fabsf(land.y[q] - land.y[c]) > (land.raw[c] == 3 || land.raw[q] == 3 ? 330 : 45)) continue;
            land.ok[q] = land.raw[q]; line[tail++] = q;
        }
    }
    free(line);
}

static void settle(int season) {
    int i, k, c, tries, lie = 0, storm = season == 1; float q[6], much = storm ? fminf(after_share(), 3) : AMT(LEAVES); nfrom = nleaf = 0;
    seed = 0x1B56C4E9u ^ (u32)RD32(AREA_MAP) * 40503u ^ (u32)RD16(SEASON + 2) * 2654435761u; if (getenv("HMBTN_SEED")) seed ^= (u32)atoi(getenv("HMBTN_SEED")) * 7919u; if (!seed) seed = 1;
    for (i = 0; (k = tree_info(i, q)) >= 0 && nfrom < 128; i++) {
        const shed_t *s = shed_of(k, season); if (!s) continue;
        from[nfrom].at[0] = q[0]; from[nfrom].at[1] = q[2]; from[nfrom].at[2] = q[3]; from[nfrom].at[3] = q[4]; from_y[nfrom] = q[1]; from[nfrom++].shed = s;
    }
    survey();
    for (k = 0; k < nfrom; k++) {
        source_t *s = &from[k]; const shed_t *h = s->shed; int n = (int)(h->lie * clampf(s->at[3] / 900, 0.5f, 1.3f) * 1.2f * much); { int cap = much > 1 ? (int)(3600 * fmaxf(much, 1)) : 3600; if (nleaf + n > cap) n = cap - nleaf; }
        s->first = nleaf; s->n = n;
        for (i = 0; i < n; i++) {
            leaf_t *f = &leaf[nleaf++]; const u8 *col = h->col[(int)(rnd() * 5)]; int j; float dim = among(0.90f, 1.06f);
            memset(f, 0, sizeof *f); f->shape = (u8)h->shape; f->own = rnd(); f->size = h->size * among(0.74f, 1.16f); f->yaw = among(0, 2 * PI); for (j = 0; j < 3; j++) f->col[j] = (u8)clampf(col[j] * dim, 0, 255);
            if (!storm && i >= n * 5 / 6) { loose(f, s, k); if (rnd() < 0.5f) { f->state = GONE; continue; } f->p[1] += (from_y[k] - 60 - f->p[1]) * rnd(); f->grow = 1; continue; }
            for (tries = 0; tries < 12; tries++) {       /* thicker near the trunk, further out where the wind blows to */
                float a = among(0, 2 * PI), r = s->at[3] * 0.5f * (0.10f + (storm ? 4.0f : h == &blossom ? 4.1f : h == &fire ? 3.3f : 1.9f) * powf(rnd(), 0.85f)), drift = storm ? 0.45f : h == &blossom || h == &fire ? 0.10f : 0.30f, x = s->at[0] + cosf(a) * r + wind_dir[0] * r * drift, z = s->at[1] + sinf(a) * r + wind_dir[1] * r * drift;
                c = cell(x, z); if (c < 0 || !land.ok[c] || (storm && !after_open(x, z)) || (drift < 0.2f && land.ok[c] == 2 && tries < 8 && rnd() < 0.5f)) continue;       /* in the grass many sink out of sight */
                f->p[0] = x; f->p[2] = z; f->life = storm ? 1e6f : s->n / h->rate * among(0.05f, 1.2f); f->grow = 1; rests(f, c); slope(c, f->lean); f->p[1] = ground(x, z, c, f->lean) - f->lift; f->tip[0] = f->rest[0]; f->tip[1] = f->rest[1]; lie++; break;
            }
        }
    }
    if (storm && nfrom) {        /* and the wind carried them everywhere */
        int n = 0, many; for (i = 0; i < land.w * land.h; i++) n += land.ok[i] == 1 || land.ok[i] == 2; many = (int)(fminf(n * land.step * land.step / 62000.0f, 3200) * much); if (many > MOST - nleaf) many = MOST - nleaf;
        for (i = 0; i < many; i++) for (tries = 0; tries < 8; tries++) {
            float x = land.x + rnd() * land.w * land.step, z = land.z + rnd() * land.h * land.step; leaf_t *f = &leaf[nleaf]; const shed_t *h = from[(int)(rnd() * nfrom)].shed; const u8 *col = h->col[(int)(rnd() * 5)]; int j; c = cell(x, z); if (c < 0 || !land.ok[c] || !after_open(x, z)) continue;
            memset(f, 0, sizeof *f); f->shape = (u8)h->shape; f->own = rnd(); f->size = h->size * among(0.74f, 1.16f); f->yaw = among(0, 2 * PI); for (j = 0; j < 3; j++) f->col[j] = col[j]; f->p[0] = x; f->p[2] = z; f->life = 1e6f; f->grow = 1;
            rests(f, c); if (f->state == SWIMS) f->life = 1e6f; slope(c, f->lean); f->p[1] = ground(x, z, c, f->lean) - f->lift; f->tip[0] = f->rest[0]; f->tip[1] = f->rest[1]; lie++; nleaf++; break;
        }
    }
    if (getenv("HMBTN_LEAFLOG")) for (k = 0; k < nfrom; k++) { int on = 0, at_ = 0, any = 0; for (i = from[k].first; i < from[k].first + from[k].n; i++) { on += leaf[i].state == LIES; at_ += leaf[i].state == SWIMS; if (leaf[i].state == SWIMS) any = i; } rt_log("leaves: tree %d at %.0f %.0f %.0f, %.0f wide: %d lie, %d swim (%.0f %.0f %.0f)\n", k, from[k].at[0], from_y[k], from[k].at[1], from[k].at[3], on, at_, leaf[any].p[0], leaf[any].p[1], leaf[any].p[2]); }
    rt_log("leaves: %d trees that shed on map %u, season %d, %d pieces, %d of them lie\n", nfrom, RD32(AREA_MAP), season, nleaf, lie);
}

static void stir(leaf_t *f, float vx, float vz, float up) { f->state = FALLS; f->v[0] = vx; f->v[2] = vz; f->v[1] = -up; f->spin = among(-5, 5); f->phase = among(0, 2 * PI); }

static void live(leaf_t *f, int i, int wet) {
    nearest_to(f->p[0], f->p[2]); float ax = f->p[0] - hero[0], az = f->p[2] - hero[2], away = sqrtf(ax * ax + az * az) + 0.1f, pace = hypotf(walk[0], walk[2]), gust; int c = cell(f->p[0], f->p[2]), k;
    f->life -= DT;
    if (f->life < 0 && f->state != FALLS) { f->grow -= DT * 0.8f; if (f->grow <= 0) { f->state = GONE; f->grow = 0; } return; }
    f->grow = fminf(f->grow + DT * 2.5f, 1);
    if (f->state == LIES) {
        for (k = 0; k < 2; k++) f->tip[k] += (f->rest[k] - f->tip[k]) * 0.12f;
        if (pace > 40 && away < 175 && fabsf(f->p[1] - hero[1]) < 130) {       /* his feet; wet ones hardly come off the ground */
            float hard = clampf(pace / 420, 0.25f, 1.2f) * (wet ? 0.35f : 1) * among(0.6f, 1.2f) * (away < 100 ? 1 : 0.6f), out = 150 * hard; if (rnd() < (away < 100 ? 0.32f : 0.07f)) { stir(f, walk[0] * 0.55f * hard + ax / away * out + among(-40, 40), walk[2] * 0.55f * hard + az / away * out + among(-40, 40), 400 * hard + 40); stirred++; }
            return;
        }
        if (!wet && ((u32)i + tick) % 24 == 0 && (gust = wind_at(f->p[0], f->p[2])) > 0.62f + 0.55f * f->own && rnd() < 0.20f) stir(f, wind_dir[0] * gust * 200, wind_dir[1] * gust * 200, among(40, 190) * gust);      /* a gust takes it along */
        return;
    }
    if (f->state == SWIMS) {
        float flow[2] = { 0, 0 }, shore = 0, deep, nx, nz, bob = clock_ * 1.7f + f->own * 40; gust = wind_at(f->p[0], f->p[2]);
        if (on_farm() && water_body(0)) { water_place(0, f->p[0], f->p[2], &shore, &deep, flow); if (shore <= 0) flow[0] = flow[1] = 0; }
        nx = f->p[0] + (flow[0] + wind_dir[0] * gust * 16) * DT; nz = f->p[2] + (flow[1] + wind_dir[1] * gust * 16) * DT; k = cell(nx, nz);
        if (k >= 0 && land.ok[k] == 3) { f->p[0] = nx; f->p[2] = nz; f->p[1] = land.y[k] - f->lift; }
        f->yaw += sinf(clock_ * 0.4f + f->own * 17) * 0.35f * DT; f->tip[0] = 0.10f * sinf(bob); f->tip[1] = 0.10f * cosf(bob * 0.83f); f->lean[0] = f->lean[1] = 0;
        return;
    }
    {   /* in the air: it swings to and fro and tips over as it does */
        float fall = (f->shape == PETAL ? 74 : 104) * (0.8f + 0.45f * f->own) * (wet ? 1.7f : 1), beat = f->shape == PETAL ? 2.9f : 2.3f, swing, y, s[2] = { 0, 0 }, eddy = (f->own - 0.5f) * (f->shape == PETAL ? 4.4f : 1.6f), wx = wind_dir[0] * cosf(eddy) - wind_dir[1] * sinf(eddy), wz = wind_dir[0] * sinf(eddy) + wind_dir[1] * cosf(eddy), push = f->shape == PETAL ? 230 : 150; gust = wind_at(f->p[0], f->p[2]);      /* each is caught by an eddy of its own */
        f->phase += (beat + 1.1f * f->own + 0.8f * gust) * DT; swing = cosf(f->phase) * (wet ? 40 : 95);
        f->v[0] += (wx * gust * push + cosf(f->yaw) * swing - f->v[0]) * 2.1f * DT; f->v[2] += (wz * gust * push + sinf(f->yaw) * swing - f->v[2]) * 2.1f * DT;
        f->v[1] += (fall * (1 + 0.45f * cosf(2 * f->phase)) - f->v[1]) * 2.6f * DT;
        if (pace > 40 && away < 170 && f->p[1] > hero[1] - 280 && f->p[1] < hero[1] + 30) { float k_ = (1 - away / 170) * 3.4f * DT; f->v[0] += (walk[0] * 0.9f + ax / away * 160) * k_; f->v[2] += (walk[2] * 0.9f + az / away * 160) * k_; f->v[1] -= pace * 0.5f * k_; }        /* the air he pushes along */
        for (k = 0; k < 3; k++) f->p[k] += f->v[k] * DT;
        f->spin += (sinf(f->phase * 0.6f + f->own * 9) * 1.4f - f->spin) * 0.8f * DT; f->yaw += f->spin * DT;
        f->tip[0] += (0.95f * sinf(f->phase) - f->tip[0]) * 0.10f; f->tip[1] += (0.75f * cosf(f->phase * 0.77f + f->own * 6) - f->tip[1]) * 0.10f; f->lean[0] *= 0.94f; f->lean[1] *= 0.94f;
        c = cell(f->p[0], f->p[2]); if (c < 0) { f->state = GONE; f->grow = 0; return; }
        if (!land.ok[c]) { if (f->p[1] > land.y[c] - 6 && (land.raw[c] || f->p[1] > hero[1] + 60)) { f->life = -1; f->state = LIES; f->p[1] = fminf(f->p[1], f->p[1] - 0.1f); } return; }      /* on a roof: it blows away */
        slope(c, s); { float rise = -(s[0] * f->v[0] + s[1] * f->v[2]), high = land.y[c] - f->p[1]; if (rise > 0 && high < 260 && !wet) f->v[1] -= rise * (1 - high / 260) * 2.4f * DT; }       /* the air goes up the slope, and they with it */
        y = ground(f->p[0], f->p[2], c, s) - (land.ok[c] == 2 ? 30 + 14 * f->own : 4);
        if (f->p[1] >= y && f->v[1] > -20) { memcpy(f->lean, s, sizeof s); rests(f, c); f->p[1] = ground(f->p[0], f->p[2], c, s) - f->lift; } else if (f->p[1] > y) f->p[1] = y;
    }
}

int leaves_ready(void) {
    int s = season_now(), i, k; float q[6]; if (!gpu_gl || s == 3 || (s == 1 ? after_share() <= 0 : !port_leaves) || !outdoors() || !tree_ready()) return 0;
    for (i = 0; (k = tree_info(i, q)) >= 0; i++) if (shed_of(k, s)) return 1;
    return 0;
}

/* ------------------------------------------------------------ drawing */
typedef struct { float p[3], n[3], uv[2]; } corner_t;
typedef struct { float p[4], turn[4], lean[2]; u8 col[4]; } inst_t;       /* turn: yaw, tip, tip, own */
static corner_t mesh[4096]; static int nmesh, first[SHAPES], count[SHAPES]; static GLuint prog, vao, vbo, ibo; static inst_t inst[MOST];

/* an outline around the middle; the leaf is bent a little, so that it catches the light */
static void shape(int which, const float (*o)[2], int n, float cup, float fold) {
    int i, k, r; first[which] = nmesh;
#define UP(x, z) (cup * ((x) * (x) + (z) * (z)) + fold * fabsf(x))
    for (i = 0; i < n; i++) for (r = 0; r < 3; r++) {      /* a fan in the middle, a ring around it */
        const float *a = o[i], *b = o[(i + 1) % n]; float t[3][2];
        if (r == 0) { t[0][0] = t[0][1] = 0; for (k = 0; k < 2; k++) { t[1][k] = a[k] * 0.5f; t[2][k] = b[k] * 0.5f; } }
        if (r == 1) for (k = 0; k < 2; k++) { t[0][k] = a[k] * 0.5f; t[1][k] = a[k]; t[2][k] = b[k]; }
        if (r == 2) for (k = 0; k < 2; k++) { t[0][k] = a[k] * 0.5f; t[1][k] = b[k]; t[2][k] = b[k] * 0.5f; }
        for (k = 0; k < 3; k++) {
            corner_t *c = &mesh[nmesh++]; float x = t[k][0], z = t[k][1], nx = -(2 * cup * x + (x > 0.01f ? fold : x < -0.01f ? -fold : 0)), nz = -2 * cup * z, l = sqrtf(nx * nx + 1 + nz * nz);
            c->p[0] = x; c->p[1] = UP(x, z); c->p[2] = z; c->n[0] = nx / l; c->n[1] = 1 / l; c->n[2] = nz / l; c->uv[0] = x; c->uv[1] = z;
        }
    }
#undef UP
    count[which] = nmesh - first[which];
}
static void make_shapes(void) {
    static const float petal[][2] = { { 0, -0.95f }, { 0.34f, -0.72f }, { 0.62f, -0.30f }, { 0.74f, 0.16f }, { 0.64f, 0.58f }, { 0.36f, 0.86f }, { 0.12f, 0.84f }, { 0, 0.62f }, { -0.12f, 0.84f }, { -0.36f, 0.86f }, { -0.64f, 0.58f }, { -0.74f, 0.16f }, { -0.62f, -0.30f }, { -0.34f, -0.72f } };
    static const float oval[][2] = { { 0.05f, -1.35f }, { 0.07f, -0.92f }, { 0.30f, -0.74f }, { 0.50f, -0.38f }, { 0.55f, 0.02f }, { 0.44f, 0.42f }, { 0.22f, 0.76f }, { 0, 1.05f }, { -0.22f, 0.76f }, { -0.44f, 0.42f }, { -0.55f, 0.02f }, { -0.50f, -0.38f }, { -0.30f, -0.74f }, { -0.05f, -0.92f }, { -0.03f, -1.35f } };
    /* five lobes, half of it; the other half is its mirror */
    static const float half[][2] = { { 0, 1.10f }, { 0.13f, 0.78f }, { 0.27f, 0.80f }, { 0.20f, 0.40f }, { 0.48f, 0.60f }, { 0.52f, 0.80f }, { 0.66f, 0.58f }, { 0.98f, 0.56f }, { 0.80f, 0.32f }, { 0.86f, 0.18f }, { 0.44f, 0.04f }, { 0.62f, -0.14f }, { 0.86f, -0.26f }, { 0.54f, -0.38f }, { 0.12f, -0.36f }, { 0.05f, -1.00f } };
    float lobed[32][2]; int i, n = (int)(sizeof half / sizeof *half);
    for (i = 0; i < n; i++) { lobed[i][0] = half[i][0]; lobed[i][1] = half[i][1]; }
    for (i = n; i < 2 * n - 1; i++) { lobed[i][0] = -half[2 * n - 1 - i][0]; lobed[i][1] = half[2 * n - 1 - i][1]; }
    shape(PETAL, petal, 14, 0.30f, 0); shape(OVAL, oval, 15, 0.10f, 0.26f); shape(LOBED, lobed, 2 * n - 1, 0.16f, 0.10f);
}

static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec2 uv; layout(location=3) in vec4 at; layout(location=4) in vec4 way; layout(location=5) in vec2 lean; layout(location=6) in vec4 col;\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_sunny; uniform float u_wet; uniform vec4 u_shadow[24]; uniform int u_shadows;\n"
TREE_SHADOW_GLSL WIND_GLSL SUN_GLSL
"out vec3 f_light, f_glow; out vec2 f_uv; flat out vec4 f_col;\n"
"void main() {\n"
"  vec3 a = vec3(way.yz, way.x), c = cos(a), s = sin(a);\n"
"  vec3 q = pos * vec3(1.0, mix(1.0, 0.45, u_wet), 1.0), n = nrm;\n"
"  q = vec3(q.x, q.y * c.x - q.z * s.x, q.y * s.x + q.z * c.x); n = vec3(n.x, n.y * c.x - n.z * s.x, n.y * s.x + n.z * c.x);\n"
"  q = vec3(q.x * c.y - q.y * s.y, q.x * s.y + q.y * c.y, q.z); n = vec3(n.x * c.y - n.y * s.y, n.x * s.y + n.y * c.y, n.z);\n"
"  q = vec3(q.x * c.z - q.z * s.z, q.y, q.x * s.z + q.z * c.z) * at.w; n = vec3(n.x * c.z - n.z * s.z, n.y, n.x * s.z + n.z * c.z);\n"
"  vec3 p = at.xyz + vec3(q.x, dot(lean, q.xz) - q.y, q.z); n = normalize(vec3(n.x + lean.x * n.y, -n.y, n.z + lean.y * n.y));\n"       /* y points down */
"  vec3 v = u_r * p + u_t; vec2 o = u_p.xy * v.z + v.xy * u_p.z; gl_Position = vec4(o / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  vec3 g = u_r * at.xyz + u_t; vec2 fs = u_p.xy + g.xy * u_p.z / g.z; float dark = 0.0;\n"
"  for (int i = 0; i < u_shadows; i++) dark = max(dark, 1.0 - smoothstep(0.55, 1.0, length((fs - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  vec3 foot = at.xyz - vec3(0.0, 16.0, 0.0);\n"
"  float shut = u_sunk.x > 0.5 ? max(sun_shadow(foot, vec3(0.0), way.w * 6.283, 5), sun_cards(foot, way.w * 6.283, 5)) : tree_shadow(at.xyz);\n"
"  vec3 light = (1.0 - 0.4 * dark) * (u_sunk.x > 0.5 ? mix(u_lit, u_dark, shut) : mix(vec3(1.0), vec3(0.58, 0.61, 0.70), shut));\n"
"  float d = dot(n, normalize(u_sunny)); f_light = light * (0.80 + 0.30 * max(abs(d), 0.0) + (d < 0.0 ? -0.08 : 0.0)) * mix(1.0, 0.80, u_wet); f_glow = light * u_wet * 0.10 * smoothstep(0.80, 1.0, abs(d));\n"
"  f_uv = uv; f_col = col;\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec3 f_light, f_glow; in vec2 f_uv; flat in vec4 f_col; out vec4 o; uniform int u_shape;\n"
"void main() {\n"
"  vec3 c = f_col.rgb; float r = length(f_uv), w = max(fwidth(f_uv.x), 0.02);\n"
"  if (u_shape == 0) c = mix(c * vec3(1.0, 0.86, 0.91), c, smoothstep(-0.9, 0.3, f_uv.y));\n"        /* deeper pink where it was held */
"  else {\n"
"    float rib = 1.0 - smoothstep(0.03, 0.03 + w, abs(f_uv.x)), side = 0.0;\n"
"    if (u_shape == 2) for (int i = 0; i < 2; i++) { vec2 e = i == 0 ? vec2(0.866, 0.5) : vec2(0.95, -0.31); vec2 q = vec2(abs(f_uv.x), f_uv.y + 0.3); side = max(side, (1.0 - smoothstep(0.03, 0.03 + w, abs(q.x * e.y - q.y * e.x))) * step(0.0, dot(q, e))); }\n"
"    else side = 0.6 * (1.0 - smoothstep(0.05, 0.05 + 4.0 * w, abs(fract((f_uv.y - 0.7 * abs(f_uv.x)) * 3.2) - 0.5)));\n"
"    c *= mix(1.0, 0.86, smoothstep(0.35, 1.0, r)) * (1.0 + 0.10 * f_col.a); c = mix(c, c * 1.22 + 0.03, 0.75 * max(rib, side) * clamp(0.09 / w, 0.0, 1.0));\n"
"  }\n"
"  o = vec4(min(c * f_light + f_glow, vec3(1.0)), 0.0);\n"
"}\n";

static int init(void) {
    static int done; int i;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "leaves"); if (!prog) return 0;
    make_shapes();
    gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *mesh * nmesh, mesh, GL_STATIC_DRAW);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof *mesh, (void *)offsetof(corner_t, p)); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof *mesh, (void *)offsetof(corner_t, n)); gl.VertexAttribPointer(2, 2, GL_FLOAT, 0, sizeof *mesh, (void *)offsetof(corner_t, uv));
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    gl.VertexAttribPointer(3, 4, GL_FLOAT, 0, sizeof *inst, (void *)offsetof(inst_t, p)); gl.VertexAttribPointer(4, 4, GL_FLOAT, 0, sizeof *inst, (void *)offsetof(inst_t, turn)); gl.VertexAttribPointer(5, 2, GL_FLOAT, 0, sizeof *inst, (void *)offsetof(inst_t, lean)); gl.VertexAttribPointer(6, 4, GL_UNSIGNED_BYTE, 1, sizeof *inst, (void *)offsetof(inst_t, col));
    for (i = 0; i < 7; i++) { gl.EnableVertexAttribArray(i); if (i > 2) gl.VertexAttribDivisor(i, 1); }
    done = 1; return 1;
}

static void step(int wet) {
    static u32 last; { const mirrored_t p[] = { { leaf, (u32)(sizeof *leaf * (size_t)nleaf) }, PIECE(seed), PIECE(clock_), PIECE(last) }; mirror(MR_LEAVES, p, 4, last); if (mirror_new) for (int i = 0; i < nleaf; i++) { guard_floats(&leaf[i], (u32)((char *)&leaf[i].state - (char *)&leaf[i]), 1e6f); guard_floats(&leaf[i].size, 8, 1e5f); leaf[i].state = guard_int(leaf[i].state, 0, 15); leaf[i].shape = (u8)(leaf[i].shape > 15 ? 0 : leaf[i].shape); } }
    u32 d = vblank_count - last; int i, k; float at[3]; last = vblank_count; who__ = 0; if (d > 120) d = 1; if (!d) return;
    for (k = 0; k < 3; k++) at[k] = (float)(s32)RD32(HERO + k * 4);
    walkers(at, d);        /* a jump is no walk */
    for (; d; d--) {
        tick = vblank_count - d + 1; clock_ += DT; if (clock_ > 7200) clock_ -= 7200;
        for (k = 0; k < nfrom; k++) {        /* who lets go now? */
            const source_t *s = &from[k]; float g; if (!near_any(s->at[0], s->at[1], FAR_) || s->n <= 0) continue;
            if (rnd() > s->shed->rate * 3.2f * DT * AMT(LEAVES)) continue;
            g = wind_at(s->at[0], s->at[1]); if (rnd() * 3.2f > 0.30f + 1.9f * g * g) continue;
            for (i = 0; i < 12; i++) { leaf_t *f = &leaf[s->first + (int)(rnd() * s->n)]; if (f->state != GONE) continue; loose(f, s, k); break; }
        }
        for (i = 0; i < nleaf; i++) if (leaf[i].state != GONE && near_any(leaf[i].p[0], leaf[i].p[2], FAR_)) live(&leaf[i], i, wet);
    }
    who__ = 0; TRACE('l', leaf, nleaf, state == FALLS);
}

void leaves_draw(const view_t *v, int sunny, int trees, int rain) {
    int i, k, n = 0, s = season_now(), map = (int)RD32(AREA_MAP), at[SHAPES + 1], nt = 0; float q[6]; const float *sd = sun_dir;
    while (tree_info(nt, q) >= 0) nt++;
    { static int many = 100; int now = s == 1 ? (int)(after_share() * 1000) : port_amount[AM_LEAVES]; if (many != now) { many = now; was_n = -1; } }        /* the slider */
    if (map != was_map || s != was_season || nt != was_n) { if (!land.fresh && map != was_map) return; settle(s); was_map = map; was_season = s; was_n = nt; } else if (land.fresh) survey();
    if (!nleaf || !init()) return;
    step(rain || (s == 1 && wet_plants() > 0.5f));
    if (getenv("HMBTN_LEAFLOG") && vblank_count % 30 < 2) { int st[4] = { 0 }, near_ = 0; for (i = 0; i < nleaf; i++) { st[leaf[i].state]++; near_ += leaf[i].state != GONE && hypotf(leaf[i].p[0] - hero[0], leaf[i].p[2] - hero[2]) < 700; }
        rt_log("leaves: he is at %.0f %.0f %.0f, goes %.0f; %d fall, %d lie, %d swim, %d gone; %d near him, %d stirred up so far\n", hero[0], hero[1], hero[2], hypotf(walk[0], walk[2]), st[FALLS], st[LIES], st[SWIMS], st[GONE], near_, stirred); }
    int goes = s == 1 && after_leaving();       /* the half that goes in the evening */
    for (k = 0; k < SHAPES; k++) {
        at[k] = n;
        for (i = 0; i < nleaf; i++) {
            const leaf_t *f = &leaf[i]; const float *p = f->p; inst_t *o = &inst[n]; float x, y, z; if (f->shape != k || f->state == GONE || f->grow < 0.02f) continue;
            z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2]; if (z < v->h * 0.5f) { if (goes && i % 2) leaf[i].state = GONE; continue; }
            x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z;
            if (x < v->x1 - 12 || x > v->x2 + 12 || y < v->y1 - 12 || y > v->y2 + 12) { if (goes && i % 2) leaf[i].state = GONE; continue; }
            memcpy(o->p, p, 12); o->p[3] = f->size * f->grow; o->turn[0] = f->yaw; o->turn[1] = f->tip[0]; o->turn[2] = f->tip[1]; o->turn[3] = f->own; o->lean[0] = f->lean[0]; o->lean[1] = f->lean[1]; memcpy(o->col, f->col, 3); o->col[3] = (u8)(f->own * 255); n++;
        }
    }
    at[SHAPES] = n; if (!n) return;
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *inst * n, inst, GL_STREAM_DRAW);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1); gl.Disable(GL_BLEND);
    gl.UseProgram(prog); gl.BindVertexArray(vao);
#define U(name) gl.GetUniformLocation(prog, name)
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(U("u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(U("u_trees"), 0);
    gl.Uniform3f(U("u_sunny"), sd[0], sd[1], sd[2]); gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform1f(U("u_wet"), rain ? 1.0f : 0.0f);
    gl.Uniform1i(U("u_shadows"), glr_nshadow); if (glr_nshadow) gl.Uniform4fv(U("u_shadow"), glr_nshadow, glr_shadow[0]);
    for (k = 0; k < SHAPES; k++) if (at[k + 1] > at[k]) { gl.Uniform1i(U("u_shape"), k); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, first[k], count[k], at[k + 1] - at[k], at[k]); }
#undef U
}
