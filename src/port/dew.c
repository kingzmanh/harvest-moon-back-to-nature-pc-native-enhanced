/* Dew. On clear nights in spring and summer the grass gets colder than the air and small drops gather on the
 * tips of the blades. In the morning they hang there, clear and gray in the shade, and in the sun now one and
 * now another throws the light into the eye. Whoever walks through shakes them off: behind him lies a
 * darker trail that stays, because no new ones come. By half past nine the sun has dried them, in the shade a
 * little later. grass.c draws them, one for every tuft, with the same sums as the blade they hang on. */
#include <math.h>
#include "amount.h"
#include <stdlib.h>
#include <string.h>
#include "dew.h"
#include "flats.h"
#include "wet.h"

int port_dew = 1;
#define WEATHER 0x8007AD00u
#define YEAR    0x80070CF0u
#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define N 512
#define CELL 40.0f                  /* the picture of the trails: 20480 units to each side, laid round and round */
#define AREAS 6
static float warm, much, fine; static GLuint t_knock;
static struct { int map, day; u32 used; float at[N * N]; } *area; static int cur_ = -1, fresh, lo, hi; static double base;
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

static float dew_of(int year, int season, int day) {
    u32 h = (u32)(year * 120 + season * 30 + day) * 0x9E3779B1u + 0x7D3A911u; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return season < 2 && h % 100 < 25 ? 0.6f + 0.4f * ((h >> 8) % 256) / 255.0f : 0;
}
static int today(void) { return (s16)RD16(YEAR) * 120 + (RD16(SEASON) & 3) * 30 + (s16)RD16(DAY); }
void dew_step(void) {
    static int test = -2; static float minute = -1; static u32 last; float t, k; u32 b = vblank_count - last; last = vblank_count; much = 0;
    if (test == -2) test = getenv("HMBTN_DEWDAY") ? atoi(getenv("HMBTN_DEWDAY")) : -1;        /* tests: dew of that many percent every morning */
    if (!gpu_gl || !port_dew || !outdoors() || RD16(WEATHER)) { minute = -1; return; }
    t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)); if (t < 270 || t > 620) { minute = -1; return; }
    k = test >= 0 ? test / 100.0f : dew_of((s16)RD16(YEAR), RD16(SEASON) & 3, (s16)RD16(DAY)); if (k <= 0) return;
    if (minute < 0 || fabsf(t - minute) > 15) minute = t; else minute += (t - minute) * (1 - powf(0.985f, b > 600 ? 600 : (float)b));
    warm = 1.05f * smooth(362, 440, minute) + 1.1f * smooth(420, 480, minute); much = k; fine = 1 - smooth(372, 435, minute); if (warm > 2.1f) much = 0;
}
int dew_ready(void) { return much > 0; }
float dew_plants(void) { return much > 0 ? fminf(0.55f * much * AMT(DEW), 1) * fine : 0; }

static void knock(float x, float z, float r, float now) {
    int i, j, x0 = (int)floorf((x - r) / CELL), x1 = (int)floorf((x + r) / CELL), z0 = (int)floorf((z - r) / CELL), z1 = (int)floorf((z + r) / CELL);
    for (j = z0; j <= z1; j++) for (i = x0; i <= x1; i++) {
        float dx = (i + 0.5f) * CELL - x, dz = (j + 0.5f) * CELL - z; int row = j & (N - 1); float *a = &area[cur_].at[row * N + (i & (N - 1))];
        if (dx * dx + dz * dz > r * r || *a > 0) continue;
        *a = now; if (row < lo) lo = row; if (row > hi) hi = row;
    }
}
void dew_walk(void) {
    int m = (int)RD32(AREA_MAP), day = today(), i, old = 0; float foot[24][4], now; static float was[3]; float x = (float)(s32)RD32(HERO), z = (float)(s32)RD32(HERO + 8), d;
    if (!area) { area = calloc(AREAS, sizeof *area); if (!area) return; for (i = 0; i < AREAS; i++) area[i].map = -1; }
    if (cur_ < 0 || area[cur_].map != m || area[cur_].day != day) {     /* an area he comes back to in the same morning still has his trail */
        for (i = 0; i < AREAS; i++) { if (area[i].map == m && area[i].day == day) break; if (area[i].used < area[old].used) old = i; }
        if (i == AREAS) { i = old; memset(area[i].at, 0, sizeof area[i].at); area[i].map = m; area[i].day = day; }
        cur_ = i; fresh = 1; was[0] = x; was[2] = z;
    }
    if (!base) base = vblank_count / 60.0 - 1; now = (float)(vblank_count / 60.0 - base); area[cur_].used = vblank_count; lo = N; hi = -1;
    d = hypotf(x - was[0], z - was[2]); if (d > 600) { was[0] = x; was[2] = z; d = 0; }
    for (i = 0; i <= (int)(d / 60); i++) { float k = d > 0 ? fminf(i * 60 / d, 1) : 1; knock(was[0] + (x - was[0]) * k, was[2] + (z - was[2]) * k, 118, now); }
    was[0] = x; was[2] = z;
    for (i = flats_feet(foot, 24) - 1; i >= 0; i--) if (foot[i][3] > 40) knock(foot[i][0], foot[i][2], fminf(foot[i][3], 150) * 0.8f, now);         /* neighbours, the dog, the cows */
    if (!t_knock) { gl.GenTextures(1, &t_knock); gl.BindTexture(GL_TEXTURE_2D, t_knock); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_R32F, N, N); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); }
    if (fresh) { lo = 0; hi = N - 1; fresh = 0; }
    if (hi >= lo) { gl.ActiveTexture(GL_TEXTURE0 + 16); gl.BindTexture(GL_TEXTURE_2D, t_knock); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, lo, N, hi - lo + 1, GL_RED, GL_FLOAT, area[cur_].at + lo * N); gl.ActiveTexture(GL_TEXTURE0); }
}
void dew_uniforms(GLuint p, const view_t *v, int sunny) {
    gl.Uniform4f(gl.GetUniformLocation(p, "u_dew"), warm, much * AMT(DEW), (float)(vblank_count / 60.0 - base), sunny ? sun_power : 0.35f); gl.Uniform4f(gl.GetUniformLocation(p, "u_area"), 0, 0, 1 / (N * CELL), 1 / (N * CELL)); gl.Uniform1f(gl.GetUniformLocation(p, "u_dot"), 1.0f / v->s);
    gl.ActiveTexture(GL_TEXTURE0 + 16); gl.BindTexture(GL_TEXTURE_2D, t_knock); gl.ActiveTexture(GL_TEXTURE0);
}
