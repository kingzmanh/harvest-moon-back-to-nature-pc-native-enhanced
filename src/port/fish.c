/* Fish in the farm's water. The game counts the fish one lets go in the pond by
 * the coop, small, medium and large ones, but never shows them: here each of them
 * swims there. In the river a few hold their place against the stream. A fish is
 * a small model that bends as it swims. It is drawn where the bent light shows it,
 * on a sheet of its own; the water (water.c) then lays its blue, its waves and its
 * net of light over it. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "fish.h"
#include "mirror.h"
#include "water.h"
#include "sun.h"

int port_fish = 1;
#define PLACE_ID 0x8009F78Eu        /* 1 = the outdoor farm */
#define SEASON   0x80070CF2u        /* 3 winter */
#define POND     0x80075854u        /* 99 fish: what it is, the days it has been there */
#define PLAYER   0x80071B00u        /* x, y, z */
#define LARGE 0xA1
#define SMALL 0xA3
#define PI 3.14159265f
#define PONDFISH 99
#define GROUPS 9                    /* places in the river where some live */
#define NAMED (PONDFISH + GROUPS * 3)        /* from here on: the ones he catches, for a test in the pond */
#define NNAMED 7                    /* carp, char, angler, large, medium, small, sea bream, as in assets/leap.hml */
#define MOST (NAMED + NNAMED)

typedef struct {
    int item, body, kind, alive; u32 seed;
    float x, z, d, yaw, speed, want_d, want_yaw, burst, next, size, phase, amp, bend, fear, bed, home, lane, rise; int away;
} fish_t;
static fish_t fish[MOST]; static int awake, nseen; static float hero[3], hero_speed; static u32 last_; MIRROR_MEN
static struct { float x, z, age, much; } ring[4];

static u32 seed = 0x2F6E2B1u;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float turn_to(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

int fish_ready(void) { return gpu_gl && port_fish && RD16(PLACE_ID) == 1 && water_ready(); }
void fish_area(void) { memset(fish, 0, sizeof fish); memset(ring, 0, sizeof ring); awake = 0; }
void fish_rises(float r[4][4]) { int i, on = fish_ready(); for (i = 0; i < 4; i++) { r[i][0] = ring[i].x; r[i][1] = ring[i].z; r[i][2] = ring[i].age; r[i][3] = on && ring[i].age < 2.6f ? ring[i].much : 0; } }
static void touch(float x, float z, float much) { int i, k = 0; for (i = 1; i < 4; i++) if (ring[i].age > ring[k].age || ring[i].much == 0) k = i; ring[k].x = x; ring[k].z = z; ring[k].age = 0; ring[k].much = much; }

/* ------------------------------------------------------------ those that leap out of it */
static int able(const fish_t *f) { return f->alive && !f->away && f->fear < 0.05f && f->kind < LEAP_CARP; }
int fish_many(void) { int i, a = 0, b = 0; if (!fish_ready() || !awake) return 0; for (i = 0; i < MOST; i++) if (able(&fish[i])) { if (i < PONDFISH) a++; else b++; } return (a > 12 ? 12 : a) + b; }
int fish_pick(float r, float p[2], float *yaw, float *size, int *kind, u32 *own) {
    int i, a = 0, b = 0, k, pond; if (!fish_ready() || !awake) return -1;
    for (i = 0; i < MOST; i++) if (able(&fish[i])) { if (i < PONDFISH) a++; else b++; }
    if (!a && !b) return -1;
    { float all = (a > 12 ? 12 : a) + b, at = r * all, first = (float)(a > 12 ? 12 : a); pond = at < first && a; k = pond ? (int)(at / first * a) : (int)(at - first); if (k < 0) k = 0; if (k >= (pond ? a : b)) k = (pond ? a : b) - 1; }
    for (i = pond ? 0 : PONDFISH; i < MOST; i++) if (able(&fish[i]) && k-- == 0) break;
    if (i >= MOST) return -1;
    p[0] = fish[i].x; p[1] = fish[i].z; *yaw = fish[i].yaw; *size = fish[i].size; *kind = fish[i].kind; *own = fish[i].seed; return i;
}
int fish_again(int i, float p[2], float *yaw, float *size, int *kind, u32 *own) { if (i < 0 || i >= MOST || !fish_ready() || !able(&fish[i])) return 0; p[0] = fish[i].x; p[1] = fish[i].z; *yaw = fish[i].yaw; *size = fish[i].size; *kind = fish[i].kind; *own = fish[i].seed; return 1; }
void fish_gone(int i) { if (i >= 0 && i < MOST) fish[i].away = 1; }
void fish_land(int i, float x, float z, float yaw) { fish_t *f; if (i < 0 || i >= MOST || !fish[i].alive || !fish[i].away) return; f = &fish[i]; f->away = 0; f->x = x; f->z = z; f->yaw = f->want_yaw = yaw; f->d = 45; f->want_d = 55; f->speed = 220; f->burst = f->body ? 1 : 0; f->next = 2; }

/* ------------------------------------------------------------ how they live */
static void looks(fish_t *f, int item) {
    f->item = item; f->kind = item - LARGE; f->size = (item == LARGE ? 250 : item == SMALL ? 112 : 176) * among(0.90f, 1.12f);
    f->phase = among(0, 6.28f); f->seed = (u32)(rnd() * 65536); f->yaw = f->want_yaw = among(-PI, PI); f->want_d = f->d = among(16, 55); f->next = among(0, 3); f->alive = 1;
}
static void born_pond(fish_t *f, int item, int thrown) {
    float b[4], s, d, w[2], best = -1e9f, x, z; int k;
    memset(f, 0, sizeof *f); f->body = 1; looks(f, item); water_box(1, b); f->x = (b[0] + b[2]) / 2; f->z = (b[1] + b[3]) / 2;
    for (k = 0; k < 40; k++) {
        float q; x = among(b[0], b[2]); z = among(b[1], b[3]); water_place(1, x, z, &s, &d, w); if (s < 60) continue;
        q = thrown ? -hypotf(x - hero[0], z - hero[2]) : rnd() + 10; if (q > best) { best = q; f->x = x; f->z = z; if (!thrown) break; }
    }
    if (thrown) { f->d = 8; f->fear = 0.8f; f->yaw = f->want_yaw = atan2f(f->z - hero[2], f->x - hero[0]); touch(f->x, f->z, 1.3f); }      /* he has just let it go */
}
static void born_river(fish_t *f, int g, int k) {
    static const int what[4] = { 1, 1, 2, 0 }; float b[4]; memset(f, 0, sizeof *f);
    water_box(0, b); looks(f, LARGE + (k ? what[(int)(rnd() * 4)] : 0)); f->home = b[0] + (b[2] - b[0]) * (g + among(0.25f, 0.75f)) / GROUPS; f->lane = among(0.28f, 0.72f); f->x = f->home + among(-300, 300); water_across(f->x, f->lane, &f->z);
}

static void swim(fish_t *f, float dt, int cold) {
    float s, deep, w[2], ux = 0, uz = 0, cruise = (52 + f->size * 0.42f) * (cold ? 0.55f : 1) * (f->kind == POND_ANGLER ? 0.62f : 1), want, turn, limit, dx, dz, l, hx = f->x - hero[0], hz = f->z - hero[2], hl = hypotf(hx, hz) + 1; int i;
    water_place(f->body, f->x, f->z, &s, &deep, w);
    f->next -= dt; f->fear = fmaxf(f->fear - dt * 0.7f, 0);
    if (hl < 430 && hero_speed > 150 && f->fear < 0.25f) f->fear = among(0.7f, 1.1f);        /* steps on the bank: away */
    if (f->body) {
        if (f->next < 0) { f->next = among(1.2f, 4.5f); f->burst = rnd() < 0.6f ? among(0.5f, 1.3f) : 0; f->want_yaw = f->yaw + among(-1.3f, 1.3f); f->want_d = among(14, 66); if (!cold && rnd() < 0.06f) { f->rise = 1; f->want_d = 5; f->next = 2.5f; } }
        ux = cosf(f->want_yaw); uz = sinf(f->want_yaw);
        for (i = 0; i < PONDFISH; i++) {        /* its own kind draws it a little, too near is too near */
            const fish_t *o = &fish[i]; if (o == f || !o->alive) continue;
            dx = o->x - f->x; dz = o->z - f->z; l = dx * dx + dz * dz; if (l > 330 * 330) continue; l = sqrtf(l) + 1;
            { float r = (o->size + f->size) * 0.42f; if (l < r) { float k = 1.6f * (r - l) / r; ux -= dx / l * k; uz -= dz / l * k; } else if (o->kind == f->kind) { ux += (cosf(o->yaw) * 0.10f + dx / l * 0.05f); uz += (sinf(o->yaw) * 0.10f + dz / l * 0.05f); } }
        }
        if (f->fear > 0) { ux += hx / hl * 3 * f->fear; uz += hz / hl * 3 * f->fear; }
        limit = 70 + f->size * 0.45f;
        if (s < limit) { float a, b, c, d, q; water_place(1, f->x + 24, f->z, &a, &q, w); water_place(1, f->x - 24, f->z, &b, &q, w); water_place(1, f->x, f->z + 24, &c, &q, w); water_place(1, f->x, f->z - 24, &d, &q, w); w[0] = w[1] = 0;
            { float k = 3.4f * (limit - s) / limit + (s < 40 ? 4 : 0), gl_ = hypotf(a - b, c - d) + 1e-3f, gx = (a - b) / gl_, gz = (c - d) / gl_, along = ux * -gz + uz * gx; ux += gx * k + (along < 0 ? gz : -gz) * k * 0.5f; uz += gz * k + (along < 0 ? -gx : gx) * k * 0.5f; f->want_yaw = atan2f(uz, ux); } }
        want = cruise * (0.32f + f->burst) * (1 + 3.0f * f->fear);
        turn = turn_to(atan2f(uz, ux) - f->yaw);
    } else {        /* the head against the stream: it swims as fast as the water runs, a little more, a little less */
        float gx, gz, tz, stream = cold ? 90 : 130;
        if (f->next < 0) { f->next = among(2.0f, 7.0f); f->lane = clampf(f->lane + among(-0.22f, 0.22f), 0.26f, 0.74f); f->burst = among(-260, 260); f->want_d = among(16, 60); if (!cold && rnd() < 0.05f) { f->rise = 1; f->want_d = 5; f->next = 3; } }
        water_across(f->x, f->lane, &tz); gx = clampf((f->home + f->burst - f->x) * 0.35f, -75, 75); gz = clampf((tz - f->z) * 0.5f, -60, 60);
        if (f->fear > 0) { gx -= 330 * f->fear; gz += (hz > 0 ? 1 : -1) * 130 * f->fear; }
        if (s < 110) { float a, b, q; water_place(0, f->x, f->z + 10, &a, &q, w); water_place(0, f->x, f->z - 10, &b, &q, w); gz += (a > b ? 1 : -1) * (110 - s) * 2.2f; water_place(0, f->x, f->z, &s, &deep, w); }
        ux = gx + w[0] * stream; uz = gz + w[1] * stream; ux -= 2 * w[0] * stream; uz -= 2 * w[1] * stream; want = hypotf(ux, uz); turn = turn_to(atan2f(uz, ux) - f->yaw);
        w[0] *= stream; w[1] *= stream;
    }
    f->speed += (want - f->speed) * fminf(dt * (want > f->speed ? 3.5f : 1.1f), 1);      /* off quickly, then it glides */
    limit = (1.5f + 2.6f * f->fear + 90 / f->size) * dt; turn = clampf(turn * dt * (2.2f + 3 * f->fear), -limit, limit); f->yaw = turn_to(f->yaw + turn);
    f->bend += (clampf(turn / dt * 0.55f, -1, 1) - f->bend) * fminf(dt * 5, 1);
    { float x = f->x + (cosf(f->yaw) * f->speed + w[0]) * dt, z = f->z + (sinf(f->yaw) * f->speed + w[1]) * dt, ns, nd, nw[2]; water_place(f->body, x, z, &ns, &nd, nw); if (ns > 26 || ns > s) { f->x = x; f->z = z; } else { f->want_yaw = turn_to(f->want_yaw + PI * 0.6f); f->next = 1; } }
    f->amp += (clampf(0.25f + f->speed / (f->size * 1.25f), 0.25f, 1.25f) - f->amp) * fminf(dt * 4, 1); f->phase += dt * (2.2f + f->speed / f->size * 5.2f); if (f->phase > 628) f->phase -= 628.3185f;
    f->bed = deep; f->d += (clampf(f->want_d + 30 * f->fear, f->kind >= LEAP_CARP ? f->size * 0.20f : 4, fmaxf(deep - f->size * 0.16f - 8, 10)) - f->d) * fminf(dt * 0.9f, 1);
    if (f->rise > 0 && f->d < 11) { f->rise = 0; f->next = 0.3f; touch(f->x + cosf(f->yaw) * f->size * 0.45f, f->z + sinf(f->yaw) * f->size * 0.45f, 0.5f + f->size / 300); }
}

static void step(void) {
    static int test = -2; float dt, was[2] = { hero[0], hero[2] }; int i, n, cold = (RD16(SEASON) & 3) == 3, pond = water_body(1), river = water_body(0);
    if (vblank_count == last_) return; if (awake) MIRROR(MR_FISH, last_, PIECE(fish), PIECE(ring), PIECE(seed), PIECE(last_)); if (mirror_new) {
        int i; for (i = 0; i < MOST; i++) { fish_t *f = &fish[i]; int away = f->away != 0; f->body = guard_int(f->body, 0, 1); f->kind = guard_int(f->kind, 0, LEAP_CARP + NNAMED); f->alive = f->alive != 0; guard_floats(&f->x, (u32)((char *)&f->away - (char *)&f->x), 1e6f); f->away = away; } guard_floats(ring, sizeof ring, 1e6f); }
    dt = clampf((vblank_count - last_) / 60.0f, 0, 0.2f); last_ = vblank_count;
    if (test == -2) test = getenv("HMBTN_FISHES") ? atoi(getenv("HMBTN_FISHES")) : -1;
    if (test >= 0) { for (i = 0; i < PONDFISH; i++) WR16(POND + i * 4, i < test ? LARGE + (i * 7 + i / 3) % 3 : 0); test = -1; }        /* tests: so many have been let go */
    for (i = 0; i < 3; i++) hero[i] = (float)(s32)RD32(PLAYER + i * 4);
    hero_speed = awake && dt > 0 ? hypotf(hero[0] - was[0], hero[2] - was[1]) / dt : 0; if (hero_speed > 3000) hero_speed = 0;
    for (i = 0; i < 4; i++) ring[i].age += dt;
    for (i = 0; i < PONDFISH; i++) {
        int item = pond ? RD16(POND + i * 4) : 0; if (item < LARGE || item > SMALL) item = 0;
        if (!item) fish[i].alive = 0; else if (!fish[i].alive) born_pond(&fish[i], item, awake); else if (fish[i].item != item) { float x = fish[i].x, z = fish[i].z; looks(&fish[i], item); fish[i].x = x; fish[i].z = z; }
    }
    if (river && !awake) for (n = PONDFISH, i = 0; i < GROUPS; i++) { int k, m = 1 + (int)(rnd() * 2.6f); for (k = 0; k < m && n < NAMED; k++) born_river(&fish[n++], i, k); }
    { static int want = -1; static const float big[NNAMED] = { 215, 185, 175, 225, 170, 118, 185 }; if (want < 0) want = getenv("HMBTN_PONDNEW") ? atoi(getenv("HMBTN_PONDNEW")) : 0;       /* tests only: a bit for each */
      for (i = 0; i < NNAMED; i++) { fish_t *f = &fish[NAMED + i]; if (!pond || !(want >> i & 1)) f->alive = 0; else if (!f->alive) { born_pond(f, LARGE, 0); f->kind = LEAP_CARP + i; f->size = big[i]; f->want_d = f->d = 30; } } }
    awake = 1;
    men_in(); for (i = 0; i < MOST; i++) { near_to(fish[i].x, fish[i].z); if (fish[i].alive && !fish[i].away && dt > 0 && (i < PONDFISH || fabsf(fish[i].x - hero[0]) < 6000)) swim(&fish[i], dt, cold); } men_out();
}

/* ------------------------------------------------------------ the model: nose at +x, one unit long, y up */
typedef struct { float p[3], n[3], u, v, part; } corner_t;      /* u: 0 nose .. 1 tail; v: 1 the back, -1 the belly; part: 0 body, 1 fin */
static corner_t *mesh; static int nmesh;
static void corner(float x, float y, float z, float nx, float ny, float nz, float v, float part) {
    corner_t *q; float l = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-6f; if (!(nmesh & 1023)) mesh = (corner_t *)realloc(mesh, sizeof *mesh * (nmesh + 1024));
    q = &mesh[nmesh++]; q->p[0] = x; q->p[1] = y; q->p[2] = z; q->n[0] = nx / l; q->n[1] = ny / l; q->n[2] = nz / l; q->u = 0.5f - x; q->v = v; q->part = part;
}
static void fin(const float (*p)[3], int n, float nx, float ny, float nz) { int i; for (i = 1; i + 1 < n; i++) { corner(p[0][0], p[0][1], p[0][2], nx, ny, nz, 0, 0.6f); corner(p[i][0], p[i][1], p[i][2], nx, ny, nz, 0, 1); corner(p[i + 1][0], p[i + 1][1], p[i + 1][2], nx, ny, nz, 0, 1); } }
static void make(void) {
#define RINGS 13
#define ROUND 12
    /* how far from the nose, how high above and below the middle, how wide */
    static const float s[RINGS][4] = { { 0, .004f, .004f, .004f }, { .02f, .024f, .022f, .024f }, { .06f, .048f, .044f, .045f }, { .13f, .076f, .070f, .064f }, { .22f, .098f, .092f, .074f }, { .32f, .108f, .102f, .075f }, { .43f, .104f, .098f, .069f }, { .54f, .088f, .082f, .057f }, { .64f, .067f, .062f, .043f }, { .72f, .048f, .045f, .030f }, { .78f, .037f, .035f, .020f }, { .81f, .036f, .034f, .013f }, { .83f, .034f, .032f, .004f } };
    int i, k, j;
    for (i = 0; i + 1 < RINGS; i++) for (k = 0; k < ROUND; k++) {
        static const int o[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        for (j = 0; j < 6; j++) { int r = i + o[j][0]; float a = 2 * PI * (k + o[j][1]) / ROUND, c = cosf(a), z = sinf(a), h = z > 0 ? s[r][1] : s[r][2], w = s[r][3] * 1.30f, lean = r ? (s[r][3] - s[r - 1][3]) / (s[r][0] - s[r - 1][0]) : 1.5f; corner(0.5f - s[r][0], h * z, w * c, clampf(lean, -1.5f, 1.5f), z / h * 0.05f, c / fmaxf(w, 0.01f) * 0.05f, z, 0); }
    }
    { static const float tail[7][3] = { { -.31f, 0, 0 }, { -.335f, .034f, 0 }, { -.44f, .120f, 0 }, { -.50f, .128f, 0 }, { -.445f, .0f, 0 }, { -.50f, -.120f, 0 }, { -.44f, -.112f, 0 } }; float t[8][3]; memcpy(t, tail, sizeof tail); t[7][0] = -.335f; t[7][1] = -.032f; t[7][2] = 0; fin(t, 8, 0, 0.35f, 1); }
    { static const float top[6][3] = { { .02f, .10f, 0 }, { .10f, .105f, 0 }, { .055f, .165f, 0 }, { -.02f, .172f, 0 }, { -.10f, .128f, 0 }, { -.13f, .078f, 0 } }; fin(top, 6, 0, 0.5f, 1); }
    { static const float low[4][3] = { { -.12f, -.075f, 0 }, { -.08f, -.090f, 0 }, { -.17f, -.135f, 0 }, { -.21f, -.055f, 0 } }; fin(low, 4, 0, -0.3f, 1); }
    for (k = -1; k < 2; k += 2) {       /* beside the gills and under the belly */
        float a[5][3] = { { .25f, -.030f, .060f }, { .27f, -.020f, .062f }, { .20f, -.045f, .150f }, { .13f, -.055f, .165f }, { .15f, -.050f, .090f } }, b[4][3] = { { .02f, -.085f, .045f }, { .05f, -.080f, .045f }, { -.03f, -.100f, .105f }, { -.08f, -.100f, .095f } };
        for (i = 0; i < 5; i++) a[i][2] *= k; for (i = 0; i < 4; i++) b[i][2] *= k;
        fin(a, 5, 0, 1, 0); fin(b, 4, 0, 1, 0);
    }
}

/* ------------------------------------------------------------ drawing */
static GLuint prog, vao, vbo, ibo, fbo[2], tex[4]; static int tw, th;
static const char *AIR_VS =
"#version 450 core\n"
"#ifdef MODEL\n"
"layout(location=0) in vec3 pos_; layout(location=1) in vec3 nrm; layout(location=2) in vec4 col; layout(location=7) in vec2 look; out vec4 f_col; out float f_wet;\n"
"#else\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec3 at;\n"
"#endif\n"
"layout(location=3) in vec4 own; layout(location=4) in vec4 move; layout(location=5) in vec4 nose; layout(location=6) in vec4 back;\n"        /* own: place, size; move: phase, amp, bend, kind; nose: the way it points, its number */
"uniform mat3 u_r; uniform vec3 u_t, u_p;\n"
SUN_GLSL
"out vec3 f_at, f_n, f_p; out float f_d; flat out vec2 f_look; flat out vec3 f_light; flat out float f_open;\n"
"void main() {\n"
"#ifdef MODEL\n"
"  vec3 pos = pos_ * (32767.0 / 30000.0), at = vec3(0.5 - pos.x, 0.0, look.x); f_col = col; f_wet = look.y;\n"
"#endif\n"
"  float a = 0.5 - pos.x, k = 0.12 + 0.95 * a * a, w = move.x - a * 4.6, side = 0.105 * move.y * k * sin(w) - 0.34 * move.z * (a - 0.35) * abs(a - 0.35), twist = 0.105 * move.y * (1.9 * a * sin(w) - 4.6 * k * cos(w)) - 0.68 * move.z * abs(a - 0.35);\n"
"  vec3 q = pos; q.z += side; float ct = cos(twist), st = sin(twist); vec3 n = vec3(nrm.x * ct + nrm.z * st, nrm.y, nrm.z * ct - nrm.x * st); q *= own.w;\n"
"  mat3 M = mat3(nose.xyz, back.xyz, cross(back.xyz, nose.xyz)); vec3 g = own.xyz + M * q, v = u_r * g + u_t; f_n = M * n; f_at = at; f_p = pos; f_look = vec2(move.w, nose.w); f_d = 0.0;\n"
"  f_open = 1.0 - (u_sunk.x > 0.5 ? max(sun_shadow(own.xyz, vec3(0.0), nose.w, 6), 0.0) : 0.35); f_light = u_sunk.x > 0.5 ? mix(u_dark, u_lit, f_open) : vec3(1.0);\n"
"  gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"}\n";
static const char *VS =
"#version 450 core\n"
"#ifdef MODEL\n"
"layout(location=0) in vec3 pos_; layout(location=1) in vec3 nrm; layout(location=2) in vec4 col; layout(location=7) in vec2 skin; out vec4 f_col; out float f_wet;\n"
"#else\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec3 at;\n"
"#endif\n"
"layout(location=3) in vec4 own; layout(location=4) in vec4 move; layout(location=5) in vec4 look;\n"      /* own: x, z, how deep, yaw; move: size, phase, amp, bend; look: kind, its number, bed, surface */
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_sunny; uniform int u_shade;\n"
"out vec3 f_at, f_n, f_p; out float f_d; flat out vec2 f_look;\n"
"void main() {\n"
"#ifdef MODEL\n"
"  vec3 pos = pos_ * (32767.0 / 30000.0), at = vec3(0.5 - pos.x, 0.0, skin.x); f_col = col; f_wet = skin.y;\n"
"#endif\n"
"  float a = 0.5 - pos.x, k = 0.12 + 0.95 * a * a, w = move.y - a * 4.6, side = 0.105 * move.z * k * sin(w) - 0.34 * move.w * (a - 0.35) * abs(a - 0.35), twist = 0.105 * move.z * (1.9 * a * sin(w) - 4.6 * k * cos(w)) - 0.68 * move.w * abs(a - 0.35);\n"
"  vec3 q = pos; q.z += side; float ct = cos(twist), st = sin(twist); vec3 n = vec3(nrm.x * ct + nrm.z * st, nrm.y, nrm.z * ct - nrm.x * st); q *= move.x;\n"
"  float c = cos(own.w), s = sin(own.w); vec2 g = own.xy + vec2(q.x * c - q.z * s, q.x * s + q.z * c); float d = max(own.z - q.y, 1.0);\n"
"  f_n = vec3(n.x * c - n.z * s, -n.y, n.x * s + n.z * c); f_at = at; f_p = pos; f_look = look.xy;\n"
"  if (u_shade == 1) { g += u_sunny.xz / min(u_sunny.y, -0.35) * max(look.z - d, 0.0) * 0.6; d = look.z; }\n"
/* where the eye sees it: the place on the surface through which its light comes */
"  vec3 eye = -inverse(u_r) * u_t, S = vec3(g.x, look.w, g.y); for (int i = 0; i < 3; i++) { vec3 R = refract(normalize(S - eye), vec3(0.0, -1.0, 0.0), 1.0 / 1.33); S.xz = g - R.xz / R.y * d; }\n"
"  vec3 v = u_r * S + u_t; f_d = d; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, (1.0 - d / 400.0) * v.z, v.z);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec3 f_at, f_n, f_p; in float f_d; flat in vec2 f_look;\n"
"#ifdef AIR\n"
"flat in vec3 f_light; flat in float f_open; uniform vec3 u_eye;\n"
"#endif\n"
"#ifdef MODEL\n"
"in vec4 f_col; in float f_wet;\n"
"#endif\n"
"layout(location=0) out vec4 o; layout(location=1) out vec4 o2; uniform vec3 u_sunny; uniform int u_shade;\n"
"float h(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233)) + f_look.y * 0.001) * 43758.5453); }\n"
"void main() {\n"
"  if (u_shade == 1) { o = vec4(1.0); o2 = vec4(0.0); return; }\n"
"#if defined(MODEL) && !defined(AIR)\n"     /* the angler under water */
"  { vec3 m = normalize(f_n); float thin = step(0.5, f_at.z); if (thin > 0.5 && m.y > 0.0) m = -m; vec3 c = f_col.rgb * f_col.rgb * (0.70 + 0.45 * max(-m.y, 0.0) + 0.25 * max(dot(m, u_sunny), 0.0)) * mix(0.62, 1.06, f_col.a); o = vec4(min(c, vec3(1.0)), 1.0); o2 = vec4(f_d / 256.0); return; }\n"
"#elif defined(MODEL)\n"             /* a carp or a char, as he catches them */
"  { vec3 m = normalize(f_n), c = f_col.rgb * f_col.rgb, h_ = normalize(normalize(u_sunny) - u_eye); float thin = step(0.5, f_at.z), g = 0.35 + 0.65 * f_wet; if (thin > 0.5 && dot(m, u_eye) > 0.0) m = -m;\n"
"  float sun_ = thin > 0.5 ? abs(dot(m, u_sunny)) : max(dot(m, u_sunny), 0.0), up = 0.5 - 0.5 * m.y; c *= (0.60 + 0.42 * up + 0.40 * sun_ * f_open) * mix(0.62, 1.06, f_col.a);\n"
"  c += g * (0.75 * pow(max(dot(m, h_), 0.0), 34.0) * (0.25 + 0.75 * f_open) + 0.07 * up * up) * (1.0 - 0.7 * thin); o = vec4(min(sqrt(c) * f_light, vec3(1.0)), 1.0); return; }\n"
"#endif\n"
"  int k = int(f_look.x + 0.5); float own = fract(f_look.y * 0.01337), v = f_at.y, u = f_at.x;\n"
"  vec3 back = k == 0 ? vec3(0.88, 0.36, 0.03) : k == 1 ? vec3(0.34, 0.34, 0.08) : vec3(0.30, 0.38, 0.44), side = k == 0 ? vec3(1.0, 0.66, 0.14) : k == 1 ? vec3(0.92, 0.82, 0.34) : vec3(0.88, 0.93, 0.95), belly = k == 0 ? vec3(0.95, 0.86, 0.62) : vec3(0.94, 0.94, 0.90), fin = k == 0 ? vec3(1.0, 0.50, 0.08) : k == 1 ? vec3(0.86, 0.52, 0.24) : vec3(0.70, 0.78, 0.82);\n"
"  back *= 0.85 + 0.35 * own; side *= 0.92 + 0.16 * own;\n"
"  vec3 c = mix(mix(belly, side, smoothstep(-0.75, -0.15, v)), back, smoothstep(0.10, 0.75, v));\n"
"  if (k == 1) { vec2 q = vec2(u * 26.0, v * 4.0), e = floor(q); float r = length(q - e - 0.3 - 0.4 * vec2(h(e), h(e + 7.0))); c = mix(c, vec3(0.16, 0.17, 0.11), (1.0 - smoothstep(0.16, 0.30, r)) * step(0.35, h(e + 3.0)) * smoothstep(-0.2, 0.2, v) * step(0.12, u)); c = mix(c, vec3(0.80, 0.42, 0.36), 0.45 * (1.0 - smoothstep(0.0, 0.22, abs(v + 0.02)))); }\n"
"  else { vec2 q = vec2(u * 44.0, v * 6.0 + 0.5 * mod(floor(u * 44.0), 2.0)); c *= 0.90 + 0.16 * smoothstep(0.1, 0.5, length(fract(q) - 0.5)) * step(0.17, u); if (k == 2) c = mix(c, vec3(0.30, 0.52, 0.66), 0.6 * (1.0 - smoothstep(0.0, 0.14, abs(v - 0.30)))); }\n"
"  c = mix(c, c * 0.72, (1.0 - smoothstep(0.0, 0.012, abs(u - 0.17 - 0.02 * v * v))) * step(v, 0.8));\n"          /* the gills */
"  vec2 e = vec2((u - 0.070) / 0.020, (v - 0.36) / 0.30); float r = length(e); if (f_at.z < 0.3) c = mix(mix(c, vec3(0.92, 0.80, 0.45), 1.0 - smoothstep(0.85, 1.1, r)), vec3(0.03), 1.0 - smoothstep(0.5, 0.7, r));\n"
"  if (f_at.z > 0.3) c = mix(back, fin, smoothstep(0.6, 0.9, f_at.z)) * (0.88 + 0.16 * sin(atan(f_p.y, f_p.x + 0.31) * 26.0));\n"
"  vec3 n = normalize(f_n); float up = max(-n.y, 0.0), lit = 0.62 + 0.38 * up + 0.22 * max(dot(n, u_sunny), 0.0); if (f_at.z > 0.3) lit = 0.95;\n"
"  c = c * c * lit; if (f_at.z < 0.3) c += 0.20 * pow(max(dot(n, normalize(u_sunny + vec3(0.0, -0.6, 0.0))), 0.0), 18.0);\n"
"  float a = f_at.z > 0.7 ? 0.80 : 1.0;\n"
"#ifdef AIR\n"            /* out of the water: wet and shining */
"  vec3 h_ = normalize(normalize(u_sunny) - u_eye); float up_ = 0.5 - 0.5 * n.y; c *= 1.0 + 0.25 * max(dot(n, u_sunny), 0.0) * f_open; c += (0.9 * pow(max(dot(n, h_), 0.0), 34.0) * (0.25 + 0.75 * f_open) + 0.09 * up_ * up_) * step(f_at.z, 0.3); o = vec4(min(sqrt(c) * f_light, vec3(1.0)) * a, a); return;\n"
"#endif\n"
"  o = vec4(min(c, vec3(1.0)) * a, a); o2 = vec4(f_d / 256.0 * a);\n"
"}\n";

static int init(void) {
    static int done; int i;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "fish"); if (!prog) return 0;
    make(); gl.GenFramebuffers(2, fbo);
    gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *mesh * nmesh, mesh, GL_STATIC_DRAW);
    for (i = 0; i < 3; i++) gl.VertexAttribPointer(i, 3, GL_FLOAT, 0, sizeof *mesh, (void *)(size_t)(i * 12));
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 3; i++) { gl.VertexAttribPointer(3 + i, 4, GL_FLOAT, 0, 48, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(3 + i, 1); }
    for (i = 0; i < 6; i++) gl.EnableVertexAttribArray(i);
    rt_log("fish: %d triangles\n", nmesh / 3);
    done = 1; return 1;
}
static void sheets(int w, int h) {
    static const GLenum how[4] = { GL_RGBA8, GL_R8, GL_R8, GL_DEPTH_COMPONENT32F }; int i;
    if (w == tw && h == th) return;
    for (i = 0; i < 4; i++) {
        if (tex[i]) gl.DeleteTextures(1, &tex[i]);
        gl.GenTextures(1, &tex[i]); gl.BindTexture(GL_TEXTURE_2D, tex[i]); gl.TexStorage2D(GL_TEXTURE_2D, 1, how[i], w, h);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[0], 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, tex[1], 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex[3], 0);
    { static const GLenum both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 }; gl.DrawBuffers(2, both); }
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) rt_log("fish: error, no sheet\n");
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo[1]); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[2], 0);
    tw = w; th = h;
}

/* the carp and the char that leap, and the angler in the pond, are the ones he catches (tools/leap.py) */
static struct { GLuint vao, pond; struct { u32 code, first, count; } m[NNAMED]; } own_look;
static GLuint abo;
static void looks_of_catch(void) {
    static int done; char path[600], *base; FILE *f; u8 *b; long n; u32 nv, ni; GLuint vb, eb; int i, k, at;
    if (done) return;
    done = 1; base = SDL_GetBasePath(); snprintf(path, sizeof path, "%sassets/leap.hml", base ? base : ""); SDL_free(base);
    if (!(f = fopen(path, "rb"))) { rt_log("fish: no %s\n", path); return; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = (u8 *)malloc((size_t)n + 1);
    if (!b || n < 16 + NNAMED * 12 || fread(b, 1, (size_t)n, f) != (size_t)n || memcmp(b, "HML1", 4) || b[4] != NNAMED) { fclose(f); free(b); return; }
    fclose(f); at = 8 + NNAMED * 12; memcpy(own_look.m, b + 8, NNAMED * 12); memcpy(&nv, b + at, 4); memcpy(&ni, b + at + 4, 4); at += 8;
    for (i = 0; i < NNAMED; i++) if ((u64)own_look.m[i].first + own_look.m[i].count > ni) { free(b); return; }
    if ((long long)nv * 20 + (long long)ni * 4 + at > n) { free(b); return; }
    if (!abo) gl.GenBuffers(1, &abo);
    gl.GenBuffers(1, &vb); gl.GenBuffers(1, &eb);
    for (k = 0; k < 2; k++) {        /* in the air, under water */
        GLuint *a = k ? &own_look.pond : &own_look.vao; gl.GenVertexArrays(1, a); gl.BindVertexArray(*a);
        gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, eb); if (!k) gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ni * 4, b + at + (size_t)nv * 20, GL_STATIC_DRAW);
        gl.BindBuffer(GL_ARRAY_BUFFER, vb); if (!k) gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)nv * 20, b + at, GL_STATIC_DRAW);
        gl.VertexAttribPointer(0, 3, GL_SHORT, 1, 20, (void *)0); gl.VertexAttribPointer(1, 3, GL_BYTE, 1, 20, (void *)8); gl.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)12); gl.VertexAttribPointer(7, 2, GL_UNSIGNED_BYTE, 1, 20, (void *)16);
        gl.BindBuffer(GL_ARRAY_BUFFER, k ? ibo : abo); for (i = 0; i < 4 - k; i++) { gl.VertexAttribPointer(3 + i, 4, GL_FLOAT, 0, k ? 48 : 64, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(3 + i, 1); gl.EnableVertexAttribArray(3 + i); }
        for (i = 0; i < 3; i++) gl.EnableVertexAttribArray(i);
        gl.EnableVertexAttribArray(7);
    }
    rt_log("fish: %d of those he catches, %u triangles\n", NNAMED, ni / 3); free(b);
}
static struct { fish_t f; int on; float level; view_t v; } lit;
/* the light of its lamp comes up through the surface: bent as in the shader */
int fish_lamp(const view_t *v, float o[4]) {
    static const float at[3] = { 0.469f, 0.177f, 0 }; const fish_t *f = &lit.f; float a = 0.5f - at[0], k = 0.12f + 0.95f * a * a, side = 0.105f * f->amp * k * sinf(f->phase - a * 4.6f) - 0.34f * f->bend * (a - 0.35f) * fabsf(a - 0.35f), c = cosf(f->yaw), s = sinf(f->yaw), x = at[0] * f->size, z = side * f->size, g[2], d, e[3], S[3], q[3]; int i, j;
    if (!lit.on || !fish_ready()) return 0;
    g[0] = f->x + x * c - z * s; g[1] = f->z + x * s + z * c; d = fmaxf(f->d - at[1] * f->size, 1);
    for (i = 0; i < 3; i++) e[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    S[0] = g[0]; S[1] = lit.level; S[2] = g[1];
    for (j = 0; j < 3; j++) { float I[3], l, n = 1 / 1.33f, w; for (i = 0; i < 3; i++) I[i] = S[i] - e[i]; l = sqrtf(I[0] * I[0] + I[1] * I[1] + I[2] * I[2]) + 1e-6f; for (i = 0; i < 3; i++) I[i] /= l; w = 1 - n * n * (1 - I[1] * I[1]); w = n * -I[1] + sqrtf(fmaxf(w, 0)); I[0] *= n; I[2] *= n; I[1] = n * I[1] + w; if (fabsf(I[1]) < 0.05f) return 0; S[0] = g[0] - I[0] / I[1] * d; S[2] = g[1] - I[2] / I[1] * d; }
    for (i = 0; i < 3; i++) q[i] = v->m[i * 3] * S[0] + v->m[i * 3 + 1] * S[1] + v->m[i * 3 + 2] * S[2] + v->t[i];
    if (q[2] < v->h * 0.5f) return 0;
    o[0] = v->ox + q[0] * v->h / q[2]; o[1] = v->oy + q[1] * v->h / q[2]; o[2] = q[2]; o[3] = f->size / 26.6f * v->h / q[2]; return 1;
}
static GLuint pond_prog(void) { static GLuint p; static int done; if (!done) { char *a = (char *)malloc(strlen(VS) + 64), *f = (char *)malloc(strlen(FS) + 64); done = 1; looks_of_catch(); strcat(strcpy(a, "#version 450 core\n#define MODEL\n"), strchr(VS, '\n') + 1); strcat(strcpy(f, "#version 450 core\n#define MODEL\n"), strchr(FS, '\n') + 1); if (own_look.pond) p = glr_program(a, f, "the angler in the pond"); free(a); free(f); } return p; }
int fish_draw(const view_t *v, int w, int h, const float sun[3], GLuint out[3]) {
    static float list[MOST][12]; static const float none[4] = { 0, 0, 0, 0 }; int i, k, n = 0, last = 0, pass; static int log_on = -1; GLuint own = 0;
    lit.on = 0; if (!init()) return 0;
    step(); for (i = NAMED; i < MOST; i++) if (fish[i].alive && !own && !(own = pond_prog())) fish[i].alive = 0;
    for (i = 0; i < MOST; i++) if (fish[i].alive && !fish[i].away) {
        const fish_t *f = &fish[i]; float y = water_level(f->body), z = v->m[6] * f->x + v->m[7] * y + v->m[8] * f->z + v->t[2], sx, sy, r; float *q = list[n];
        if (z < v->h * 0.5f) continue;
        sx = v->ox + (v->m[0] * f->x + v->m[1] * y + v->m[2] * f->z + v->t[0]) * v->h / z; sy = v->oy + (v->m[3] * f->x + v->m[4] * y + v->m[5] * f->z + v->t[1]) * v->h / z; r = (f->size + 150) * v->h / z;
        if (sx < v->x1 - r || sx > v->x2 + r || sy < v->y1 - r || sy > v->y2 + r) continue;
        q[0] = f->x; q[1] = f->z; q[2] = f->d; q[3] = f->yaw; q[4] = f->size; q[5] = f->phase; q[6] = f->amp; q[7] = f->bend; q[8] = (float)f->kind; q[9] = (float)f->seed; q[10] = f->bed; q[11] = y; if (i >= NAMED) last++; if (f->kind == POND_ANGLER) { lit.f = *f; lit.level = y; lit.on = 1; } n++;        /* the named ones are the last, always */
    }
    if (log_on < 0) log_on = getenv("HMBTN_FISHLOG") != 0;
    if (log_on && vblank_count % 120 < 2) { int all = 0; for (i = 0; i < MOST; i++) all += fish[i].alive; rt_log("fish: %d alive, %d in sight\n", all, n); }
    nseen = n; if (!n) return 0;
    sheets(w, h);
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)48 * n, list, GL_STREAM_DRAW);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST);
    for (i = 0; i < 1 + (last > 0); i++) {
        GLuint p = i ? own : prog; gl.UseProgram(p); gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(p, "u_sunny"), sun[0], sun[1], sun[2]);
    }
    for (pass = 1; pass >= 0; pass--) {        /* their shadow on the bed, then they themselves */
        gl.BindFramebuffer(GL_FRAMEBUFFER, fbo[pass]);
        if (pass) { gl.ClearBufferfv(GL_COLOR, 0, none); gl.Disable(GL_DEPTH_TEST); } else { gl.DepthMask(1); gl.ClearBufferfv(GL_COLOR, 0, none); gl.ClearBufferfv(GL_COLOR, 1, none); gl.ClearBufferfv(GL_DEPTH, 0, none); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); }
        gl.UseProgram(prog); gl.BindVertexArray(vao); gl.Uniform1i(gl.GetUniformLocation(prog, "u_shade"), pass); if (n - last > 0) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, nmesh, n - last, 0);
        if (last) { gl.UseProgram(own); gl.BindVertexArray(own_look.pond); gl.Uniform1i(gl.GetUniformLocation(own, "u_shade"), pass); }
        for (k = n - last; k < n; k++) { i = (int)list[k][8] - LEAP_CARP; gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, (GLsizei)own_look.m[i].count, GL_UNSIGNED_INT, (void *)((size_t)own_look.m[i].first * 4), 1, (GLuint)k); }
    }
    for (i = 0; i < 3; i++) out[i] = tex[i];
    return n;
}

static GLuint air_program(const char *more, const char *name) {
    char *a = (char *)malloc(strlen(AIR_VS) + 96), *f = (char *)malloc(strlen(FS) + 96); GLuint p;
    strcat(strcat(strcpy(a, "#version 450 core\n"), more), strchr(AIR_VS, '\n') + 1); strcat(strcat(strcpy(f, "#version 450 core\n#define AIR\n"), more), strchr(FS, '\n') + 1); p = glr_program(a, f, name); free(a); free(f); return p;
}
void fish_air(const view_t *v, int sunny, const leaper_t *q, int n) {
    static GLuint air, named, avao; static int bad; static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; float g[8][16]; int i, k, plain = 0;
    if (n > 8) n = 8;
    if (n <= 0 || bad || !init()) return;
    if (!air) {
        air = air_program("", "fish in the air"); if (!air) { bad = 1; return; }
        if (!abo) gl.GenBuffers(1, &abo);
        gl.GenVertexArrays(1, &avao); gl.BindVertexArray(avao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); for (i = 0; i < 3; i++) gl.VertexAttribPointer(i, 3, GL_FLOAT, 0, sizeof *mesh, (void *)(size_t)(i * 12));
        gl.BindBuffer(GL_ARRAY_BUFFER, abo); for (i = 0; i < 4; i++) { gl.VertexAttribPointer(3 + i, 4, GL_FLOAT, 0, 64, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(3 + i, 1); }
        for (i = 0; i < 7; i++) gl.EnableVertexAttribArray(i);
        looks_of_catch(); if (own_look.vao) named = air_program("#define MODEL\n", "carp and char in the air");
    }
    for (k = 0, i = 0; k < 2; k++) {        /* the nameless ones first */
        int j; for (j = 0; j < n; j++) {
            float *o = g[i]; int own = named && q[j].kind >= LEAP_CARP; if (own != k) continue;
            memcpy(o, q[j].p, 12); o[3] = q[j].size; o[4] = q[j].phase; o[5] = q[j].amp; o[6] = q[j].bend; o[7] = own || q[j].kind < LEAP_CARP ? (float)q[j].kind : 1; memcpy(o + 8, q[j].f, 12); o[11] = (float)q[j].seed; memcpy(o + 12, q[j].u, 12); o[15] = 0; i++;
        }
        if (!k) plain = i;
    }
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindBuffer(GL_ARRAY_BUFFER, abo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof g[0] * n, g, GL_STREAM_DRAW);
    for (k = 0; k < 2; k++) {
        GLuint p = k ? named : air; if (k ? plain == n : !plain) continue;
        gl.UseProgram(p); if (sunny) sun_uniforms(p); else gl.Uniform4f(gl.GetUniformLocation(p, "u_sunk"), 0, 1, 1, 1);
        gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h);
        gl.Uniform3f(gl.GetUniformLocation(p, "u_sunny"), s[0], s[1], s[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_eye"), v->m[6], v->m[7], v->m[8]); gl.Uniform1i(gl.GetUniformLocation(p, "u_shade"), 0);
        if (!k) { gl.BindVertexArray(avao); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, nmesh, plain, 0); continue; }
        gl.BindVertexArray(own_look.vao);
        for (i = plain; i < n; i++) { int w = g[i][7] > 3.5f; gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, (GLsizei)own_look.m[w].count, GL_UNSIGNED_INT, (void *)((size_t)own_look.m[w].first * 4), 1, (GLuint)i); }
    }
    gl.Disable(GL_BLEND);
}
