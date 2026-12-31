/* The river on the farm. The game shows one flat sheet of blue with nothing
 * under it. Here that sheet is left out, and in its place lies a surface that is
 * worked out dot by dot: waves that run with the stream, slower along the banks,
 * and ripples of the wind; through them one looks down, bent as water bends the
 * light, on a bed of sand and stones that the water makes bluer the deeper it
 * lies, with the net of light that waves throw on the ground; and on top the
 * sky and the banks are mirrored. The river is a strip along x: for every x
 * there is a table with its two banks and how far down the stream it is.
 * The pond by the coop has the same water, only that it stands still: its table is a
 * picture of the ground, how far the rim is and how deep it is there. Its old
 * basin is left out with the sheet, the walls just under the water stay. Fish (fish.c)
 * are drawn on a sheet of their own first and seen through the water with the bed. */
#include <math.h>
#include <string.h>
#include <SDL.h>
#include "water.h"
#include "thaw.h"
#include "amount.h"
#include "jump.h"
#include "rooms.h"
#include "wind.h"
#include "sun.h"
#include "storm.h"
#include "rain.h"
#include "snow.h"
#include "hotspring.h"
#include "fish.h"
#include "fog.h"
#include "lights.h"
#include "moon.h"
#include "rainbow.h"
#include "swallows.h"
#include "critters.h"

int port_water = 1, port_nightsky = 1, port_ice = 1;
#define WEATHER  0x8007AD00u        /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard */
#define SEASON   0x80070CF2u        /* 3 winter */
#define STEP 16.0f                  /* between two entries of the table */
#define MOST 2048
#define LIFT 14.0f                  /* our water stands so much higher than the game's: its edge lies on the stones, not at their end */
#define N 256

static GLuint progs[2], vao, t_pool, t_way, t_noise, t_col, t_dep, rfbo; static int tw, th;
static float way[MOST][4], level, x0; static int nway, fresh, works;       /* the two banks, the way down the stream, its slope */
static u32 look_page, look_clut; static float bank[3];
/* the pond: corners of its sheet, its rim, and from above how far the rim is (below 0: outside) and how deep the water is */
#define POOL 128
#define POOL_EDGES 64
static struct { int ntri, nedge, nhide, fresh; float tri[POOL_EDGES][3][2], edge[POOL_EDGES][4], level, x0, z0, wide, long_, map[POOL * POOL][2]; struct { u32 obj, prim; int vo, n; u16 keep[4]; } hide[96]; } pool;
static void pool_done(void);

/* ------------------------------------------------------------ where it is */
static void hide_prim(u32 ob, u32 p, int vo, int n) { if (pool.nhide < 96) { pool.hide[pool.nhide].obj = ob; pool.hide[pool.nhide].prim = p; pool.hide[pool.nhide].vo = vo; pool.hide[pool.nhide++].n = n; } }
static int in_pool(float (*P)[3], int n) {         /* does it lie under the pond's sheet, give or take a stone? */
    int i, k; float x0_ = 1e9f, x1_ = -1e9f, z0_ = 1e9f, z1_ = -1e9f;
    for (i = 0; i < pool.ntri; i++) for (k = 0; k < 3; k++) { x0_ = fminf(x0_, pool.tri[i][k][0]); x1_ = fmaxf(x1_, pool.tri[i][k][0]); z0_ = fminf(z0_, pool.tri[i][k][1]); z1_ = fmaxf(z1_, pool.tri[i][k][1]); }
    for (k = 0; k < n; k++) if (P[k][0] < x0_ - 40 || P[k][0] > x1_ + 40 || P[k][2] < z0_ - 40 || P[k][2] > z1_ + 40) return 0;
    return 1;
}
static void lake_area(u32 tmd);
void water_area(u32 tmd) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    static const u8 F[8][5] = { { 3, 0, 8, 16, 0 }, { 3, 4, 20, 28, 1 }, { 4, 0, 8, 16, 0 }, { 4, 4, 24, 32, 1 }, { 3, 0, 16, 24, 0 }, { 3, 4, 28, 36, 1 }, { 4, 0, 20, 28, 0 }, { 4, 4, 36, 44, 1 } };
    int nobj = (int)RD32(tmd + 8), o, i, k, t, pass, e, nb = 0; u32 base = tmd + 12; float x1 = -1e9f, sum[3] = { 0, 0, 0 };
    nway = 0; x0 = 1e9f; pool.ntri = pool.nedge = pool.nhide = 0;
    lake_area(tmd); if (!gpu_gl || !on_farm() || nobj <= 0 || nobj > 2000) return;
    for (pass = 0; pass < 2; pass++) {
        for (o = 0; o < nobj; o++) {
            u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), n = (int)RD32(ob + 4);
            for (i = 0; i < np && i < 20000; i++) {
                u32 mode = RD8(p + 3); const u8 *q = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; float P[4][3], lo = 1e9f, hi = -1e9f;
                if ((mode & 0xE0) != 0x20) break;
                const int vo = q[2]; for (k = 0; k < q[0]; k++) { int vi = RD16(p + q[2] + k * 2); u32 a = vt + (vi < n ? vi : 0) * 8; P[k][0] = (s16)RD16(a); P[k][1] = (s16)RD16(a + 2); P[k][2] = (s16)RD16(a + 4); lo = fminf(lo, P[k][1]); hi = fmaxf(hi, P[k][1]); }
                if (q[4] && (mode & 2) && lo == hi && lo > 0 && lo <= 100) {          /* level, see-through, just under the ground: the pond */
                    if (!pass) { for (t = 0; t < q[0] - 2 && pool.ntri < POOL_EDGES; t++) { for (e = 0; e < 3; e++) { pool.tri[pool.ntri][e][0] = P[t + e][0]; pool.tri[pool.ntri][e][1] = P[t + e][2]; } pool.ntri++; } pool.level = lo; }
                    else hide_prim(ob, p, vo, q[0]);
                } else if (pass && pool.ntri && lo >= 100 && hi > 400 && in_pool(P, q[0])) hide_prim(ob, p, vo, q[0]);         /* its basin */
                else if (q[4] && lo == hi && lo > 100 && ((mode & 2) || (lo == 200 && RD16(p + q[1] + 2) == 0x3E54 && (RD16(p + q[1] + 6) & 0x1F) == 5))) {       /* level, see-through and deep down; on the farm whose hen house alone is enlarged (maps 4 to 6) the game forgot the see-through */
                    if (!pass) { level = lo; look_page = RD16(p + q[1] + 6) & 0x1F; look_clut = RD16(p + q[1] + 2); for (k = 0; k < q[0]; k++) { x0 = fminf(x0, P[k][0]); x1 = fmaxf(x1, P[k][0]); } }
                    else for (t = 0; t < q[0] - 2; t++) for (e = 0; e < 3; e++) {         /* each edge, wherever it crosses a line of the table */
                        const float *a = P[t + e], *b = P[t + (e + 1) % 3]; int c, c0, c1;
                        if (a[0] > b[0]) { const float *s = a; a = b; b = s; }
                        c0 = (int)ceilf((a[0] - x0) / STEP); c1 = (int)floorf((b[0] - x0) / STEP);
                        for (c = c0; c <= c1 && c < nway; c++) { float z = b[0] > a[0] ? a[2] + (b[2] - a[2]) * (x0 + c * STEP - a[0]) / (b[0] - a[0]) : a[2]; way[c][0] = fminf(way[c][0], z); way[c][1] = fmaxf(way[c][1], z); }
                    }
                } else if (!pass && q[4] && !(mode & 2) && hi == 200 && lo == 0) {      /* the stones of the banks: their colour */
                    int tp = RD16(p + q[1] + 6), cl = RD16(p + q[1] + 2);
                    for (k = 0; k < 16; k++) { int c = k % 3; float a = (k * 7 % 16 + 0.5f) / 16, b = (k + 0.5f) / 16; u32 u = q[1] + p; u16 x = texel_at(tp, cl, (int)(RD8(u + c * 4) * a + RD8(u + (c + 1) % 3 * 4) * (1 - a)), (int)(RD8(u + c * 4 + 1) * b + RD8(u + (c + 1) % 3 * 4 + 1) * (1 - b)), 0);
                        if (x) { sum[0] += (x & 31) / 31.0f; sum[1] += (x >> 5 & 31) / 31.0f; sum[2] += (x >> 10 & 31) / 31.0f; nb++; } }
                }
                p += q[3];
            }
        }
        if (!pass) {
            if (x1 <= x0) { pool.ntri = 0; return; }
            nway = (int)((x1 - x0) / STEP) + 1; if (nway > MOST) nway = MOST;
            for (i = 0; i < nway; i++) { way[i][0] = 1e9f; way[i][1] = -1e9f; }
        }
    }
    for (i = 0; i < nway; i++) if (way[i][1] < way[i][0]) { if (i) { way[i][0] = way[i - 1][0]; way[i][1] = way[i - 1][1]; } else way[i][0] = way[i][1] = -10500; }
    for (i = 0; i < nway; i++) {        /* the stream turns smoothly where the banks have corners */
        int a = i < 24 ? 0 : i - 24, b = i > nway - 25 ? nway - 1 : i + 24; float m = b > a ? (way[b][0] + way[b][1] - way[a][0] - way[a][1]) / 2 / ((b - a) * STEP) : 0;
        way[i][3] = m; way[i][2] = i ? way[i - 1][2] + STEP * sqrtf(1 + m * m) : 0;
    }
    for (k = 0; k < 3; k++) bank[k] = nb ? sum[k] / nb : 0.5f;
    fresh = 1; pool_done(); fish_area();
    rt_log("water: river from %.0f to %.0f at %.0f, page %02x clut %04x, banks %.2f %.2f %.2f\n", x0, x1, level, look_page, look_clut, bank[0], bank[1], bank[2]);
}
/* the pond's rim: the edges that only one triangle has; then the picture from above */
static void pool_done(void) {
    int i, j, k, e, n; float x1 = -1e9f, z1 = -1e9f, dx, dz;
    if (!pool.ntri) return;
    pool.x0 = pool.z0 = 1e9f;
    for (i = 0; i < pool.ntri; i++) for (e = 0; e < 3; e++) {
        const float *a = pool.tri[i][e], *b = pool.tri[i][(e + 1) % 3]; pool.x0 = fminf(pool.x0, a[0]); x1 = fmaxf(x1, a[0]); pool.z0 = fminf(pool.z0, a[1]); z1 = fmaxf(z1, a[1]);
        for (n = j = 0; j < pool.ntri; j++) for (k = 0; k < 3; k++) { const float *c = pool.tri[j][k], *d = pool.tri[j][(k + 1) % 3]; n += (!memcmp(a, c, 8) && !memcmp(b, d, 8)) || (!memcmp(a, d, 8) && !memcmp(b, c, 8)); }
        if (n == 1 && pool.nedge < POOL_EDGES) { float *q = pool.edge[pool.nedge++]; q[0] = a[0]; q[1] = a[1]; q[2] = b[0]; q[3] = b[1]; }
    }
    pool.x0 -= 90; pool.z0 -= 90; pool.wide = x1 + 90 - pool.x0; pool.long_ = z1 + 90 - pool.z0;
    for (j = 0; j < POOL; j++) for (i = 0; i < POOL; i++) {
        float x = pool.x0 + (i + 0.5f) * pool.wide / POOL, z = pool.z0 + (j + 0.5f) * pool.long_ / POOL, best = 1e9f, soft = 0, d; int in = 0;
        for (e = 0; e < pool.nedge; e++) {
            const float *q = pool.edge[e]; float t; dx = q[2] - q[0]; dz = q[3] - q[1]; t = ((x - q[0]) * dx + (z - q[1]) * dz) / (dx * dx + dz * dz); t = t < 0 ? 0 : t > 1 ? 1 : t;
            d = hypotf(q[0] + dx * t - x, q[1] + dz * t - z); best = fminf(best, d); soft += expf(-d / 90);
            if ((q[1] > z) != (q[3] > z) && x < q[0] + (z - q[1]) * dx / dz) in ^= 1;
        }
        soft = fmaxf(-90 * logf(soft), 0); d = in ? best : -best;          /* soft: no creases where two edges are as near */
        pool.map[j * POOL + i][0] = d; pool.map[j * POOL + i][1] = in ? 60 * (1 - expf(-d / 30)) + 150 * (1 - expf(-soft / 170)) : 0.5f * d;
    }
    pool.fresh = 1;
    rt_log("water: pond with %d edges at %.0f, %d parts of the old one left out\n", pool.nedge, pool.level, pool.nhide);
}
static const float *pool_at(float x, float z) { int i = (int)((x - pool.x0) / pool.wide * POOL), j = (int)((z - pool.z0) / pool.long_ * POOL); i = i < 0 ? 0 : i >= POOL ? POOL - 1 : i; j = j < 0 ? 0 : j >= POOL ? POOL - 1 : j; return pool.map[j * POOL + i]; }

/* for the fish: how far the bank is, how deep it is, the way the water runs */
int water_body(int which) { return water_ready() && (which ? pool.ntri > 0 : nway > 1); }
float water_level(int which) { return (which ? pool.level : level) - LIFT; }
void water_box(int which, float b[4]) { if (which) { b[0] = pool.x0; b[1] = pool.z0; b[2] = pool.x0 + pool.wide; b[3] = pool.z0 + pool.long_; } else { b[0] = x0; b[2] = x0 + (nway - 1) * STEP; b[1] = way[0][0]; b[3] = way[0][1]; } }
void water_place(int which, float x, float z, float *shore, float *deep, float flow[2]) {
    if (which) { const float *q = pool_at(x, z); *shore = q[0]; *deep = fmaxf(q[1], 1); flow[0] = flow[1] = 0; }
    else {
        int i = (int)((x - x0) / STEP); const float *k; float l; i = i < 0 ? 0 : i >= nway ? nway - 1 : i; k = way[i]; l = sqrtf(1 + k[3] * k[3]);
        *shore = fminf(z - k[0], k[1] - z) / l; *deep = *shore < 0 ? 1 : 150 * (1 - expf(-*shore / 230)) + 8; flow[0] = 1 / l; flow[1] = k[3] / l;
    }
}
void water_across(float x, float part, float *z) { int i = (int)((x - x0) / STEP); i = i < 0 ? 0 : i >= nway ? nway - 1 : i; *z = way[i][0] + (way[i][1] - way[i][0]) * part; }

/* the game draws one object of the area: without its pond */
static int pool_out; static void lake_object(u32 ob, int back);
void water_object(u32 ob, int back) {
    int i, k;
    lake_object(ob, back);
    if (!back) pool_out = pool.nhide && water_ready();
    if (pool_out) for (i = 0; i < pool.nhide; i++) if (pool.hide[i].obj == ob) for (k = 0; k < pool.hide[i].n; k++) { u32 a = pool.hide[i].prim + pool.hide[i].vo + k * 2; if (!back) { pool.hide[i].keep[k] = RD16(a); WR16(a, pool.hide[i].keep[0]); } else WR16(a, pool.hide[i].keep[k]); }
}
static int init(void);
#include "lake.h"
int water_wet(float x, float z, float *y) {
    if (!on_farm()) { if (!lake.on || lake.sea || !water_covers(x, z)) return 0; *y = lake.level; return 1; }
    if (pool.ntri && x > pool.x0 && z > pool.z0 && x < pool.x0 + pool.wide && z < pool.z0 + pool.long_ && pool_at(x, z)[0] > 0) { *y = pool.level; return 1; }
    if (nway > 1 && x >= x0 && x < x0 + (nway - 1) * STEP) { const float *k = way[(int)((x - x0) / STEP)]; if (z > k[0] && z < k[1]) { *y = level; return 1; } }
    return 0;
}
int water_still(float x, float z, float *shore, float *y) {        /* the pond of the farm, the lake: how far the bank is; below 0 on land */
    if (on_farm()) { *shore = -1; if (!pool.ntri || x < pool.x0 || z < pool.z0 || x > pool.x0 + pool.wide || z > pool.z0 + pool.long_) return 0; *shore = pool_at(x, z)[0]; *y = pool.level - LIFT; return 1; }
    *shore = -1; if (!lake.on || lake.place != 13 || !lake.map) return 0;
    { int i = (int)((x - lake.x0) / lake.cell + 0.5f), j = (int)((z - lake.z0) / lake.cell + 0.5f); if (i < 0 || j < 0 || i >= lake.w || j >= lake.h) return 0; *shore = lake.map[4 * (j * lake.w + i)]; *y = lake.level - LIFT; if (lake.high) { int a, b; float l = 1e9f; for (b = j - 1; b <= j + 1; b++) for (a = i - 1; a <= i + 1; a++) if (a >= 0 && b >= 0 && a < lake.w && b < lake.h) l = fminf(l, lake.high[b * lake.w + a]); if (l < 1e7f && fabsf(l - lake.level) < 60) *y = l - LIFT; } return 1; }
}
int water_mirror(float x, float z, float *y) { (void)x; (void)z; if (!water_ready()) return 0; *y = (on_farm() ? level : lake.level) - LIFT; return on_farm() ? 1 | (pool.ntri > 0) << 1 : !lake.sea; }
int water_hot(float x, float z, float *y) { return !on_farm() && lake.on && lake.place == 12 && in_lake(x, z, y); }        /* the caller knows where the hot spring lies */
int water_falls(float p[3]) { if (on_farm() || !lake.on || lake.sea || lake.nfallv <= 0) return 0; p[0] = drop.x; p[1] = lake.level; p[2] = drop.z; return 1; }
float water_pond(void) { return pool.level - LIFT; }
int water_ready(void) { return gpu_gl && port_water && (on_farm() ? nway > 1 : lake.on && (outdoors() || (cave_here() && lake.place == RD16(AREA_PLACE)))) && init(); }
int water_hides(const glr_prim_t *p) { return works && p->textured && nway > 1 && port_water && (u32)(p->clutx / 16 | p->cluty << 6) == look_clut && (u32)(p->tpx / 64 | p->tpy / 256 << 4) == look_page && on_farm(); }

/* ------------------------------------------------------------ shaders */
#define HEAD \
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_way, u_pool; layout(binding=5) uniform sampler2D u_table;\n"        /* first x, 1 / length, level, entries; the pond: from x, z, its size */ \
"#ifdef POND\n" \
"vec4 at(float x) { return vec4(0.0); }\n" \
"#else\n" \
"vec4 at(float x) { return textureLod(u_table, vec2((x - u_way.x) * u_way.y + 0.5 / u_way.w, 0.5), 0.0); }\n" \
"#endif\n"
static const char *VS =
HEAD
"out vec3 f_w;\n"
"#ifdef LAKE\n"
"layout(location=0) in vec3 pos;\n"
"#endif\n"
"void main() {\n"
"#ifdef LAKE\n"
"  f_w = pos;\n"
"#elif defined(POND)\n"
"  f_w = vec3(u_pool.x + float(gl_VertexID >> 1) * u_pool.z, u_way.z, u_pool.y + float(gl_VertexID & 1) * u_pool.w);\n"
"#else\n"
"  float x = u_way.x + float(gl_VertexID >> 1) * 16.0; vec4 k = at(x); f_w = vec3(x, u_way.z, (gl_VertexID & 1) == 0 ? k.x - 60.0 : k.y + 60.0);\n"
"#endif\n"
"  vec3 v = u_r * f_w + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); }\n";
static const char *FS =
HEAD SUN_GLSL TREE_SHADOW_GLSL WIND_GLSL RAINBOW_GLSL
"in vec3 f_w; out vec4 o;\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_scene; layout(binding=6) uniform sampler2D u_shown; layout(binding=10) uniform sampler2D u_noise;\n"
"layout(binding=11) uniform sampler2D u_skin; layout(binding=12) uniform sampler2D u_under; layout(binding=13) uniform sampler2D u_shade; uniform vec4 u_rise[4], u_wake[3];\n"
"layout(binding=14) uniform sampler2D u_ducks; uniform vec4 u_duck[3]; uniform int u_nducks; uniform int u_fish;\n"        /* the ducks upside down, and where they are */      /* fish: their colour, how deep, their shadow on the bed; where one has touched the surface */
"uniform vec3 u_org, u_sunny, u_bank; uniform vec4 u_day, u_mood, u_lamp; uniform vec3 u_glow;\n"        /* u_day: sunlight, clouds, seconds, size of a dot; u_mood: storm, winter, rain, lightning */
"uint h1(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n"
"vec4 h4(ivec2 p, uint s) { uint x = h1(uint(p.x + 40000) * 7919u + uint(p.y + 40000) * 104729u + s), y = h1(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n"
"float away(ivec2 e) { float d = texelFetch(u_depth, clamp(e, ivec2(0), textureSize(u_depth, 0) - 1), 0).r; return d > 0.0 ? 4.0 / d : 1e6; }\n"
/* place in the river: along the stream, across it, how far from the nearer bank */
"#ifdef POND\n"
"#define RUN 0.12\n"
"#define WALL 150.0\n"
"vec3 stream(vec2 p) { return vec3(p, textureLod(u_table, (p - u_pool.xy) / u_pool.zw, 0.0).r); }\n"
"#else\n"
"#define RUN 1.0\n"
"#define WALL 90.0\n"
"vec3 stream(vec2 p) { vec4 k = at(p.x); vec2 d = normalize(vec2(1.0, k.w)); float c = p.y - 0.5 * (k.x + k.y); return vec3(k.z + c * d.y, c * d.x, min(p.y - k.x, k.y - p.y) * d.x); }\n"
"#endif\n"
/* what the waves do to the surface: slope along, across, and height */
"vec3 wave(vec2 q, vec2 size) { vec4 a = texture(u_noise, q / size); return vec3(a.xy, a.z); }\n"
"uniform vec4 u_foot;\n"         /* where a fall comes down: x, z, how wide */
"#ifdef SEA\n"
/* the sea: long waves that come in, steeper and whiter the shallower it gets, and run up the sand */
"vec4 bay(vec2 p) { return textureLod(u_table, (p - u_pool.xy) / u_pool.zw, 0.0); }\n"
"float roll(vec2 p, float shore) { return shore / 760.0 + u_day.z / 6.4 + 0.17 * texture(u_noise, p / vec2(7200.0, 8100.0)).z; }\n"
"float runup(vec2 p) { float f = fract(u_day.z / 6.4 + 0.10 * texture(u_noise, p / vec2(27000.0, 31000.0)).z + 0.55); return 150.0 * (1.0 + 0.5 * u_mood.x) * smoothstep(0.0, 0.30, f) * (1.0 - smoothstep(0.30, 1.0, f)) + 9.0 * texture(u_noise, p / 900.0).z + 4.0 * texture(u_noise, p / 260.0).z; }\n"
"float film(vec2 p) { float d = bay(p).g; return d + runup(p) * (1.0 - smoothstep(0.0, 130.0, d)); }\n"
"vec3 waves(vec3 s, vec2 w) {\n"
"  float t = u_day.z, gust = wind_at(w); vec4 b = bay(w); vec3 g = 0.55 * (1.0 + u_mood.x) * (wave(w + t * vec2(-46.0, 22.0), vec2(1750.0, 1480.0)) + 0.7 * wave(w.yx + 371.0 - t * vec2(30.0, 38.0), vec2(900.0, 1060.0)).yxz);\n"
"  g.xy += wave(w - u_wind.xy * t * 80.0, vec2(400.0)).xy * (0.12 + 0.60 * gust); float f = fract(roll(w, b.r)), near = smoothstep(4200.0, 1100.0, b.r) * smoothstep(20.0, 120.0, b.g);\n"
"  g.xy += b.ba * near * 3.4 * (exp(-f * f * 160.0) - 0.42 * smoothstep(0.05, 0.30, f) * (1.0 - smoothstep(0.30, 0.95, f))); return g;\n"
"}\n"
"float deep(vec2 p) { return max(film(p) + 6.0, 1.0); }\n"
"#elif defined(LAKE)\n"
"vec3 waves(vec3 s, vec2 w) {\n"         /* still where it is wide, and where it narrows it runs */
"  float t = u_day.z, gust = wind_at(w); vec2 way = textureLod(u_table, (w - u_pool.xy) / u_pool.zw, 0.0).ba; float go = min(length(way), 1.0);\n"
"  vec3 g = (1.0 - 0.6 * go) * 0.40 * (1.0 + u_mood.x) * (wave(w + t * vec2(15.0, 9.0), vec2(1150.0, 980.0)) + 0.7 * wave(w.yx + 371.0 - t * vec2(10.0, 13.0), vec2(640.0, 760.0)).yxz);\n"
"  if (go > 0.03) for (int i = 0; i < 2; i++) { float ph = t / 3.0 + 0.5 * float(i), turn = floor(ph), f = ph - turn, much = 1.0 - abs(2.0 * f - 1.0); vec2 q = w - way * 330.0 * 3.0 * (f - 0.5) + vec2(turn * 0.37 + float(i) * 0.51, turn * 0.21) * 1700.0;\n"
"    g += go * much * (wave(q, vec2(1100.0, 1000.0)) + 0.62 * wave(q.yx + 311.0, vec2(610.0, 660.0)).yxz); }\n"
"  if (u_foot.z > 0.0) { vec2 e = w - u_foot.xy; e.y -= clamp(e.y, -u_foot.w, u_foot.w); float d = length(e); g.xy += e / max(d, 1.0) * sin(d * 0.040 - t * 6.0 + 1.6 * texture(u_noise, w / 1500.0).z) * 1.7 * exp(-max(d - u_foot.z, 0.0) / 380.0) + 1.6 * wave(w * 1.0 + e / max(d, 1.0) * -t * 160.0, vec2(420.0)).xy * exp(-max(d - u_foot.z, 0.0) / 260.0); }\n"
"  g.xy += wave(w - u_wind.xy * t * 80.0, vec2(400.0)).xy * (0.10 + 0.60 * gust); return g;\n"
"}\n"
"float deep(vec2 p) { float d = textureLod(u_table, (p - u_pool.xy) / u_pool.zw, 0.0).g; return max(d + 14.0 * texture(u_noise, p / 1000.0).z * smoothstep(20.0, 120.0, d) + 14.0, 1.0); }\n"
"#elif defined(POND)\n"
"vec3 waves(vec3 s, vec2 w) {\n"         /* it only breathes, and the wind draws ripples on it */
"  float t = u_day.z, gust = wind_at(w); vec3 g = 0.40 * (1.0 + u_mood.x) * (wave(w + t * vec2(15.0, 9.0), vec2(1150.0, 980.0)) + 0.7 * wave(w.yx + 371.0 - t * vec2(10.0, 13.0), vec2(640.0, 760.0)).yxz);\n"
"  g.xy += wave(w - u_wind.xy * t * 80.0, vec2(400.0)).xy * (0.10 + 0.60 * gust); return g;\n"
"}\n"
"float deep(vec2 p) { float d = textureLod(u_table, (p - u_pool.xy) / u_pool.zw, 0.0).g; return max(d + 14.0 * texture(u_noise, p / 1000.0).z * smoothstep(20.0, 120.0, d) + 14.0, 1.0); }\n"
"#else\n"
"vec3 waves(vec3 s, vec2 w) {\n"
"  float shore = smoothstep(0.0, 170.0, s.z), run = mix(70.0, 250.0, shore) * (1.0 + 0.7 * u_mood.x); vec3 g = vec3(0.0);\n"
"  for (int i = 0; i < 2; i++) {\n"         /* water in the middle is faster: each picture of waves is carried on for a while, then the other takes over */
"    float ph = u_day.z / 3.6 + 0.5 * float(i), turn = floor(ph), f = ph - turn, much = 1.0 - abs(2.0 * f - 1.0); vec2 q = vec2(s.x - run * 3.6 * (f - 0.5) - 90.0 * u_day.z, s.y) + vec2(turn * 0.37 + float(i) * 0.51, turn * 0.21) * 1700.0;\n"
"    g += much * (wave(q, vec2(1500.0, 900.0)) + 0.62 * wave(q.yx + 311.0, vec2(610.0, 760.0)).yxz);\n"
"  }\n"
"  float gust = wind_at(w); vec2 b = w - u_wind.xy * u_day.z * 95.0; vec3 r = wave(b, vec2(430.0)); vec4 k = at(w.x); vec2 d = normalize(vec2(1.0, k.w));\n"
"  g.xy += vec2(dot(r.xy, d), dot(r.xy, vec2(-d.y, d.x))) * (0.10 + 0.55 * gust); return g;\n"
"}\n"
"float deep(vec2 p) { vec3 s = stream(p); float d = s.z < 0.0 ? 0.5 * s.z : 150.0 * (1.0 - exp(-s.z / 230.0)) + 22.0 * texture(u_noise, p / 1300.0).z * smoothstep(20.0, 140.0, s.z); return max(d + 14.0, 1.0); }\n"
"#endif\n"
/* stones: the way they face, how high (0 none), which one */
"vec4 stones(vec2 p, float size, float many, uint kind) {\n"
"  vec4 best = vec4(0.0); vec2 q = p / size; ivec2 c = ivec2(floor(q));\n"
"  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {\n"
"    ivec2 n = c + ivec2(i, j); vec4 a = h4(n, kind), b = h4(n, kind + 9u); if (b.x > many) continue;\n"
"    vec2 e = q - vec2(n) - 0.15 - 0.7 * a.xy; float t = a.z * 3.1416, r = 0.24 + 0.27 * a.w; e = vec2(dot(e, vec2(cos(t), sin(t))), dot(e, vec2(-sin(t), cos(t)))) / (r * vec2(1.15, 0.72 + 0.25 * b.y));\n"
"    float l = dot(e, e) * (1.0 + 0.12 * sin(atan(e.y, e.x) * 3.0 + b.z * 6.0)), h = sqrt(max(1.0 - l, 0.0)) * (0.5 + 0.5 * r / 0.5);\n"
"    if (h > best.z) { vec2 f = e.x * vec2(cos(t), sin(t)) + e.y * vec2(-sin(t), cos(t)); best = vec4(f, h, b.w); }\n"
"  }\n"
"  return best;\n"
"}\n"
/* the net of light: where the lines of two slow waves meet it is brightest */
"float net(vec2 p, float blur) {\n"
"  float t = u_day.z; vec2 bend = 26.0 * texture(u_noise, p / 700.0 + vec2(t * 0.021, -t * 0.013)).xy; p += bend;\n"
"  float a = textureLod(u_noise, p / vec2(560.0, 470.0) + vec2(t * 0.060, t * 0.022), blur).z, b = textureLod(u_noise, p.yx / vec2(520.0, 610.0) + vec2(-t * 0.031, t * 0.052) + 0.4, blur).z;\n"
"  float l = 1.0 - min(abs(a + 0.35 * b), 1.0), m = 1.0 - min(abs(b - 0.4 * a), 1.0); return pow(l, 9.0) + pow(m, 9.0) * 0.8 + 1.5 * pow(l * m, 6.0);\n"
"}\n"
"float rings(vec2 p, float size, float rate) {\n"
"  float r = 0.0; vec2 q = p / size; ivec2 c = ivec2(floor(q));\n"
"  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {\n"
"    ivec2 n = c + ivec2(i, j); vec4 a = h4(n, 3u); float t = u_day.z * rate * (0.8 + 0.4 * a.x) + a.y * 50.0, turn = floor(t); t -= turn; vec4 b = h4(n, uint(turn) * 31337u);\n"
"    float d = length(q - vec2(n) - b.xy) - t * 0.95; if (b.z < 0.55) r += sin(clamp(d * 22.0, -6.283, 3.1416)) * smoothstep(-0.29, -0.05, d) * (1.0 - smoothstep(0.02, 0.15, d)) * (1.0 - t) * (1.0 - t);\n"
"  }\n"
"  return r;\n"
"}\n"
/* ice that has grown out from the bank: how far inside its edge a place lies, below 0 open water. Quick water stays open longer. */
"uniform vec4 u_ice, u_warm;\n"        /* u_ice: how wide, snow on it; u_warm: x, z, how far: the hot spring */
"#ifndef SEA\n"
"float ice_at(vec2 p, float shore) {\n"
"  if (u_ice.x <= 0.0) return -99.0; float reach = u_ice.x * (1.0 + 0.62 * texture(u_noise, p / vec2(2900.0, 2300.0) + 0.37).z + 0.38 * texture(u_noise, p / vec2(830.0, 910.0)).z);\n"
"#ifdef LAKE\n"
"  if (u_warm.z > 0.0) reach *= smoothstep(u_warm.z, u_warm.z * 1.25, length(p - u_warm.xy)); if (u_foot.z > 0.0) { vec2 e = p - u_foot.xy; e.y -= clamp(e.y, -u_foot.w, u_foot.w); reach *= smoothstep(u_foot.z * 1.2, u_foot.z * 3.6, length(e)); }\n"
"#endif\n"
"  return reach - max(shore, 0.0) + (6.0 * texture(u_noise, p / 330.0).z + 1.2 * texture(u_noise, p.yx / 95.0).z) * smoothstep(0.0, 40.0, reach) - 6.0;\n"
"}\n"
"#endif\n"
"vec3 lin(vec3 c) { return c * c; }\n"
"#ifdef LAKE\n"
"float foam_at() {\n"
"  float white_ = 0.0; if (u_foot.z > 0.0) {\n"        /* foam: boils up at the foot, is carried outward and comes apart into lace */
"    vec2 e = f_w.xz - u_foot.xy; e.y -= clamp(e.y, -u_foot.w, u_foot.w); float d = length(e), F = 0.0; vec2 out_ = e / max(d, 1.0), way = textureLod(u_table, (f_w.xz - u_pool.xy) / u_pool.zw, 0.0).ba;\n"
"    vec2 run = (out_ * 230.0 * smoothstep(1100.0, 200.0, d) + way * 170.0);\n"
"    for (int i = 0; i < 2; i++) { float ph = u_day.z / 2.4 + 0.5 * float(i), turn = floor(ph), f = ph - turn; vec2 q = f_w.xz - run * 2.4 * (f - 0.5) + vec2(turn * 0.37 + float(i) * 0.51, turn * 0.21) * 1300.0; float big = texture(u_noise, q / 900.0).z, n1 = texture(u_noise, q / 420.0 + 0.3).z, n2 = texture(u_noise, q.yx / 190.0).z; F += (1.0 - abs(2.0 * f - 1.0)) * (0.35 * big + 0.60 * (0.9 - 1.9 * abs(n1)) + 0.35 * n2); }\n"
"    float much = 1.0 - smoothstep(u_foot.z * 0.9, u_foot.z * 3.4, d); much = max(much, 0.30 * exp(-max(d - u_foot.z * 2.0, 0.0) / 700.0) * min(length(way), 1.0)); white_ = smoothstep(1.15 - 2.2 * much, 2.35 - 2.2 * much, F + 0.35) * smoothstep(0.0, 0.10, much); }\n"
"  return white_;\n"
"}\n"
"#endif\n"
"void main() {\n"
"  vec3 s = stream(f_w.xz), eye = -inverse(u_r) * u_t, V = normalize(f_w - eye), v = u_r * f_w + u_t; vec4 k = at(f_w.x); vec2 dir = normalize(vec2(1.0, k.w));\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float zs = away(px); float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;\n"
"  vec3 g = waves(s, f_w.xz); float rough = mix(0.036, 0.056, smoothstep(0.0, 120.0, s.z)) * (1.0 + 1.1 * u_mood.x + 0.3 * u_mood.z); vec2 slope = (g.x * dir + g.y * vec2(-dir.y, dir.x)) * rough;\n"
"  for (int i = 0; i < 4; i++) { vec2 e = f_w.xz - u_rise[i].xy; float d = length(e), a = u_rise[i].z, q = d - a * 95.0; if (u_rise[i].w > 0.0 && q > -75.0 && q < 25.0) slope += e / max(d, 1.0) * sin(q * 0.16) * smoothstep(-75.0, -20.0, q) * (1.0 - smoothstep(5.0, 25.0, q)) * u_rise[i].w * 0.30 * max(1.0 - a / 2.6, 0.0); }\n"
"  for (int i = 0; i < 3; i++) if (u_wake[i].w > 0.02) { vec2 d = vec2(cos(u_wake[i].z), sin(u_wake[i].z)), sd = vec2(-d.y, d.x), e = f_w.xz - u_wake[i].xy; float w = u_wake[i].w, l = 95.0 - dot(e, d), c = dot(e, sd), m = abs(c), L = 230.0 + 330.0 * w, q = m - l * 0.36 - 16.0 + 9.0 * texture(u_noise, f_w.xz / 520.0 + 0.1).z * smoothstep(20.0, 200.0, l);\n"        /* the V that follows a duck */
"    if (l > 0.0 && l < L && q < 20.0) { float fade = (1.0 - l / L) * smoothstep(0.0, 45.0, l) * w; slope += (sd * sign(c) * 0.93 + d * 0.36) * sin(q * 0.14) * smoothstep(-95.0, -12.0, q) * (1.0 - smoothstep(4.0, 20.0, q)) * fade * 0.46 + d * sin(l * 0.105) * smoothstep(0.0, -45.0, q) * smoothstep(150.0, 230.0, l) * fade * 0.16; } }\n"
"  vec3 n = normalize(vec3(-slope.x, -1.0, -slope.y));\n"
/* the light */
"  vec3 L = u_sunny; float dark = 0.0; if (u_sunk.x > 0.5) dark = max(sun_shadow(f_w + vec3(0.0, -8.0, 0.0), vec3(0.0, -1.0, 0.0), noise, 16), sun_cards(f_w + vec3(0.0, -6.0, 0.0), noise, 12)); else dark = 0.85 * tree_shadow(f_w);\n"
"  float sun = (1.0 - dark) * u_day.x * (1.0 - 0.85 * u_day.y) + u_mood.w * 0.8; vec3 warm = mix(vec3(1.0), u_lit * u_lit, u_sunk.x * (1.0 - u_day.y)), light = vec3(0.46, 0.52, 0.60) * mix(1.0, 0.90, u_day.y) * (1.0 - 0.22 * dark) + vec3(0.72, 0.66, 0.54) * warm * sun;\n"
/* in a cave there is only the lantern: where it hangs, and the square of the way after which half is left (below 0: the cave as bright as the game paints it) */
"  float hush = 1.0; bool cave = u_lamp.w != 0.0; if (cave) { vec3 l = u_lamp.w > 0.0 ? u_lamp.xyz - f_w : vec3(0.3, -1.0, -0.2); L = normalize(l); dark = 0.0; sun = u_lamp.w > 0.0 ? (0.3 + 0.7 * max(-L.y, 0.0)) / (1.0 + dot(l, l) / u_lamp.w) : 0.55; warm = u_glow * u_glow; hush = u_lamp.w > 0.0 ? 0.20 : 0.75; light = vec3(0.46, 0.52, 0.60) * hush + vec3(0.72, 0.66, 0.54) * warm * sun; }\n"
/* down through it to the bed */
"  vec3 R = refract(V, n, 1.0 / 1.33); float go = deep(f_w.xz); vec2 b = f_w.xz; for (int i = 0; i < 4; i++) { b = f_w.xz + R.xz / R.y * go; go = mix(go, deep(b), 0.8); }\n"
"  float far_ = go / R.y; vec3 sb = stream(b);\n"
"  vec4 big = stones(b, 165.0, 0.22, 5u), mid = stones(b + 31.0, 74.0, 0.34, 21u), tiny = stones(b, 30.0, 0.7, 77u); float grit = texture(u_noise, b / 240.0).z, fine = 1.0 - smoothstep(3.0, 9.0, u_day.w);\n"
"  vec3 sand = lin(vec3(0.90, 0.86, 0.72)) * (1.0 + 0.16 * grit + 0.20 * texture(u_noise, b / 1500.0).z), bed = sand; vec3 bn = vec3(-0.10 * texture(u_noise, b / 420.0).x, -1.0, -0.10 * texture(u_noise, b / 420.0).y);\n"
"#ifdef SEA\n"
"  big.z *= step(1500.0, sb.z) * smoothstep(190.0, 270.0, go); mid.z *= step(1300.0, sb.z) * smoothstep(170.0, 240.0, go); tiny.z *= step(1000.0, sb.z) * smoothstep(150.0, 210.0, go);\n"
"  bool none = zs - v.z >= 600.0 || dot(texelFetch(u_scene, px, 0).rgb, vec3(1.0)) < 0.03; vec3 floor_ = lin(vec3(0.74, 0.665, 0.50) * vec3(0.76, 0.74, 0.71)) * (1.0 + 0.10 * grit) * light / (vec3(0.46, 0.52, 0.60) + vec3(0.72, 0.66, 0.54) * (1.0 - 0.85 * u_day.y) * u_day.x);\n"        /* the game has no ground out there: the same sand goes on */
"#endif\n"
"  vec4 st = big.z > 0.0 ? big : mid.z > 0.0 ? mid : tiny.z > 0.0 && texture(u_noise, b / 900.0 + 0.3).z > 0.35 ? tiny * vec4(1.0, 1.0, fine, 1.0) : vec4(0.0);\n"
"  if (st.z > 0.0) { vec3 c = mix(mix(vec3(0.50, 0.53, 0.54), vec3(0.66, 0.60, 0.50), smoothstep(0.3, 0.7, st.w)), vec3(0.36, 0.42, 0.44), smoothstep(0.75, 0.9, st.w)) * (0.80 + 0.45 * fract(st.w * 7.3)); bed = mix(bed, lin(c * (1.0 + 0.07 * grit)), smoothstep(0.0, 0.25, st.z)); bn = normalize(vec3(st.x * 0.8, -st.z - 0.35, st.y * 0.8)); }\n"
"  else { float close_ = max(stones(b - L.xz * 14.0, 165.0, 0.22, 5u).z, 0.7 * stones(b + 31.0 - L.xz * 8.0, 74.0, 0.34, 21u).z); bed *= 1.0 - 0.50 * smoothstep(0.0, 0.4, close_); }\n"       /* stones lie on the sand: a shadow beside them */
"  bed = mix(lin(u_bank) * (0.75 + 0.25 * grit), bed, smoothstep(-10.0, 90.0, sb.z + 40.0 * grit));\n"
"  float face = max(dot(bn, L), 0.0) / max(-L.y, 0.35), glow = net(b + L.xz / L.y * go * -0.6, 0.6 + go / 160.0) * smoothstep(4.0, 60.0, go);\n"
"  vec2 at_ = (gl_FragCoord.xy + slope * 16.0 * u_org.z / 4.0) / vec2(textureSize(u_depth, 0)); float shade = 0.0; if (u_fish > 0) { vec2 e = 5.0 / u_day.w / vec2(textureSize(u_depth, 0)); shade = 0.72 * (texture(u_shade, at_).r + texture(u_shade, at_ + e).r + texture(u_shade, at_ - e).r + texture(u_shade, at_ + vec2(e.x, -e.y)).r + texture(u_shade, at_ - vec2(e.x, -e.y)).r) / 5.0; }\n"
"  vec3 below = bed * (1.0 - 0.35 * shade) * (vec3(0.42, 0.50, 0.58) * hush * mix(1.0, 0.92, u_day.y) * (1.0 - 0.2 * dark) + vec3(0.62, 0.60, 0.54) * warm * sun * (1.0 - shade) * (0.50 * face + 0.32 + 1.25 * glow));\n"
"  float seen = far_; bool shore = zs - v.z < WALL; if (shore) {\n"         /* the stones of the bank, seen through the last bit of water */
"    ivec2 e = px + ivec2(slope * 90.0 * u_org.z / 4.0); float z2 = away(e); if (z2 < v.z || z2 - v.z > WALL) { e = px; z2 = zs; } seen = max(z2 - v.z, 0.0) * 1.2; below = lin(texelFetch(u_scene, e, 0).rgb) * mix(vec3(0.70, 0.74, 0.76), vec3(1.0), exp(-seen * 0.10)); }\n"
/* water takes the red first, and what it scatters back is blue */
"#ifdef SEA\n"         /* no wall here, the beach itself goes down into it */
"  { ivec2 e = px + ivec2(slope * 60.0 * u_org.z / 4.0 * smoothstep(0.0, 40.0, go)); below = mix((none ? floor_ : lin(texelFetch(u_scene, e, 0).rgb)) * (vec3(0.62, 0.64, 0.66) + 0.75 * glow * sun), below, smoothstep(90.0, 230.0, go)); } shore = false; seen = far_;\n"
"#endif\n"
"  float path = seen + go * 0.55 * (shore ? 0.0 : 1.0);\n"
"  if (u_fish > 0) { vec4 f = texture(u_skin, at_); if (f.a > 0.0) {\n"        /* a fish, with the light of the waves on its back */
"    float d = texture(u_under, at_).r / f.a * 256.0, g2 = net(f_w.xz + R.xz / R.y * d + L.xz / L.y * d * -0.6, 0.8 + d / 160.0); vec3 skin = f.rgb / f.a * (vec3(0.62, 0.70, 0.76) * (1.0 - 0.2 * dark) + vec3(0.72, 0.68, 0.60) * warm * sun * (0.85 + 0.7 * g2));\n"
"    below = mix(below, skin, f.a); path = mix(path, d * 0.80, f.a); seen = mix(seen, max(d, 20.0), f.a); } }\n"
"  vec3 eat = mix(vec3(0.0092, 0.00370, 0.00070), vec3(0.0092, 0.0050, 0.0046), u_mood.x), T = exp(-path * eat * mix(vec3(1.0), vec3(1.25, 1.55, 1.1), u_mood.y));\n"
"  vec3 blue = mix(mix(lin(vec3(0.02, 0.40, 0.92)), lin(vec3(0.05, 0.40, 0.80)), u_mood.y), lin(vec3(0.34, 0.50, 0.55)), max(u_mood.x, 0.45 * u_day.y)); vec3 c = below * T + blue * light * (1.0 - T) * 1.05;\n"
"  c *= 1.0 + 0.10 * g.z * smoothstep(0.0, 80.0, s.z);\n"
"#ifdef LAKE\n"
"  float white_ = foam_at();\n"
"#endif\n"
/* the mirror: first what stands on the banks, else the sky */
"  vec3 M = reflect(V, normalize(vec3(n.x * 0.8, n.y, n.z * 0.8))); M.y = min(M.y, -0.05); M = normalize(M); vec3 sky = mix(mix(vec3(0.62, 0.80, 0.98), vec3(0.20, 0.47, 0.90), clamp(-M.y, 0.0, 1.0)), vec3(0.62, 0.68, 0.74) * mix(1.0, 0.7, u_mood.x), u_day.y);\n"
"  sky = lin(mix(sky, vec3(0.97), (1.0 - u_day.y) * 0.75 * smoothstep(0.15, 0.9, texture(u_noise, (f_w.xz + M.xz / -M.y * 2600.0) / 9000.0 + u_day.z * 0.0008).z))) * mix(0.55, 1.0, u_day.x); if (cave) sky = vec3(0.010, 0.013, 0.016) * (u_lamp.w > 0.0 ? 1.0 : 6.0);\n"
"  float hit = 0.0; vec3 mir = vec3(0.0); { vec3 vm = u_r * M, v0 = v; float t = 14.0;\n"
"#ifdef SEA\n"
"  v0 += u_r * vec3(0.0, -110.0 * (1.0 - smoothstep(20.0, 300.0, bay(f_w.xz).g)), 0.0);\n"         /* what has run up the sand lies as high as the sand: the picture of him begins at his feet */
"#endif\n"
"  for (int i = 0; i < 40 && hit == 0.0; i++) { t *= 1.106; vec3 q = v0 + vm * (t); vec2 e = (u_p.xy + q.xy * u_p.z / q.z) * u_org.z - u_org.xy; if (any(lessThan(e, vec2(1.0))) || any(greaterThan(e, vec2(textureSize(u_depth, 0)) - 2.0))) break;\n"
"    float z = away(ivec2(e)); bool duck = false; for (int k = 0; k < u_nducks; k++) { vec3 hq = f_w + M * t; if (length(hq.xz - u_duck[k].xy) < u_duck[k].z && f_w.y - hq.y < u_duck[k].w) duck = true; } if (!duck && z < q.z && q.z - z < 60.0 + t * 0.35) { mir = lin(texelFetch(u_scene, ivec2(e), 0).rgb); vec2 edge = smoothstep(vec2(0.0), vec2(60.0), min(e, vec2(textureSize(u_depth, 0)) - e)); hit = edge.x * edge.y * (1.0 - smoothstep(500.0, 780.0, t)); } } }\n"
"  vec3 image = mix(sky, mir * 0.92, hit); if (u_nducks > 0) { vec2 sz = vec2(textureSize(u_ducks, 0)), e = (gl_FragCoord.xy + slope * vec2(1.0, 1.7) * 150.0 / u_day.w) / sz, d = 4.5 / u_day.w / sz; vec4 m = texture(u_ducks, e) * 0.36 + 0.16 * (texture(u_ducks, e + d) + texture(u_ducks, e - d) + texture(u_ducks, e + vec2(d.x, -d.y)) + texture(u_ducks, e - vec2(d.x, -d.y)));\n"
"    if (m.a > 0.003) { image = mix(image, lin(m.rgb / m.a) * 0.92, m.a); hit = max(hit, m.a); } }\n"
"  float F = clamp(0.055 + 1.35 * pow(1.0 - max(dot(-V, n), 0.0), 4.0), 0.0, 1.0) * smoothstep(0.0, 14.0, seen); c = mix(c, image, F * mix(1.0, 1.9, hit));\n"
"#ifdef SEA\n"
"  float calm_ = 0.10;\n"
"#else\n"
"  float calm_ = 0.22;\n"
"#endif\n"
"  if (u_bow.w > 0.0) { vec3 W = reflect(V, normalize(vec3(n.x * calm_, n.y, n.z * calm_))); W.y = min(W.y, -0.05); vec4 b = bow_at(f_w, W) * (1.0 - hit) * smoothstep(0.0, 14.0, seen); c = c * (1.0 - 0.55 * b.a) + 0.42 * b.rgb * b.rgb; }\n"
/* glints of the sun: small faces of the waves that turn just the right way */
"  vec4 q1 = texture(u_noise, (vec2(s.x - 170.0 * RUN * u_day.z, s.y)) / vec2(330.0, 210.0)), q2 = texture(u_noise, (vec2(s.y, s.x - 120.0 * RUN * u_day.z)) / vec2(190.0, 260.0)); vec2 ts = (q1.x * dir + q1.y * vec2(-dir.y, dir.x) + q2.y * dir + q2.x * vec2(-dir.y, dir.x)) * 0.15 + slope * 2.4;\n"
"  float glint = pow(max(dot(reflect(V, normalize(vec3(-ts.x, -1.0, -ts.y))), L), 0.0), 120.0); c += vec3(1.0, 0.96, 0.86) * warm * glint * 5.0 * sun * smoothstep(2.0, 20.0, seen);\n"
/* where it touches the stones: a thin bright line that comes and goes */
"  float lap = seen - 5.0 - 5.0 * sin(s.x * 0.013 + 2.0 * g.z + u_day.z * 1.7), surf = 0.45; for (int k = 0; k < u_nducks; k++) if (length(f_w.xz - u_duck[k].xy) < u_duck[k].z) surf = 0.07; if (shore) c = mix(c, light * vec3(0.80, 0.88, 0.90), surf * smoothstep(-5.0, 0.0, lap) * (1.0 - smoothstep(1.0, 9.0, lap)) * smoothstep(-0.5, 0.7, g.z + 0.4));\n"
"  if (u_mood.x > 0.0) c = mix(c, light * vec3(0.72, 0.78, 0.80), 0.5 * u_mood.x * smoothstep(1.15, 2.1, g.z) * smoothstep(20.0, 120.0, s.z));\n"
"  if (u_mood.z > 0.0) { float r = rings(f_w.xz, 135.0, 1.35) + 0.8 * rings(f_w.xz + 61.0, 84.0, 1.8); c = c * (1.0 - 0.30 * clamp(-r, 0.0, 1.0)) + vec3(0.30, 0.38, 0.44) * clamp(r, 0.0, 1.0); }\n"
"#ifndef SEA\n"
"  float in_ = ice_at(f_w.xz, s.z); if (in_ > -16.0) {\n"
"    vec2 p = f_w.xz; float ice = smoothstep(-0.5 * u_day.w - 0.6, 0.5 * u_day.w + 0.6, in_), n1 = texture(u_noise, p / 610.0 + 0.2).z, n2 = texture(u_noise, p / 150.0).z, n3 = texture(u_noise, p.yx / 47.0).z;\n"
"    c *= 1.0 - 0.42 * smoothstep(-15.0, 0.0, in_) * (1.0 - ice);\n"         /* its shadow, and the dark gap under it */
"    float thick = smoothstep(0.0, 70.0, in_ + 12.0 * n1), snow_ = smoothstep(0.62, 0.90, in_ / u_ice.x + 0.26 * n1 + 0.13 * n2 + 0.05 * n3 + u_ice.y);\n"
/* it grew outward night after night: pale lines along the edge, wider apart the older they are */
"    float w_ = sqrt(max(in_ + 5.0 * n1 + 2.0 * n2, 0.0)) * 0.62, line_ = abs(fract(w_) - 0.5) * 2.0, soft = clamp(0.30 * u_day.w / sqrt(max(in_, 4.0)), 0.0, 1.0); line_ = smoothstep(0.62 - soft, 0.98, line_) * (0.45 + 0.35 * n2) * smoothstep(3.0, 12.0, in_);\n"
"    float a1 = abs(texture(u_noise, p / 980.0 + 0.61).z + 0.10 * n2), a2 = abs(texture(u_noise, p.yx / 720.0 + 0.13).x - 0.05 * n3), hair = 0.010 + 0.0022 * u_day.w; float crack = max(1.0 - smoothstep(hair * 0.4, hair * 1.6, a1), 0.7 * (1.0 - smoothstep(hair * 0.4, hair * 1.7, a2))) * smoothstep(4.0, 16.0, in_);\n"
"    vec3 clear_ = mix(c * vec3(0.80, 0.92, 0.98), light * vec3(0.46, 0.66, 0.75), 0.46 + 0.38 * thick); clear_ = mix(clear_, light * vec3(0.80, 0.90, 0.95), clamp(0.50 * line_ + 0.62 * crack + 0.16 * smoothstep(0.2, 1.3, n2 + n1), 0.0, 1.0));\n"
"    vec3 ni = normalize(vec3(-0.035 * n2, -1.0, -0.035 * n3)), Mi = reflect(V, ni); clear_ = mix(clear_, sky, 0.10 + 0.25 * pow(1.0 - max(dot(-V, ni), 0.0), 3.0)); clear_ += vec3(1.0, 0.97, 0.90) * warm * sun * (0.55 * pow(max(dot(normalize(L - V), vec3(0.0, -1.0, 0.0) + vec3(0.05 * n2, 0.0, 0.05 * n3)), 0.0), 60.0));\n"
"    vec3 white_i = light * vec3(0.80, 0.84, 0.90) * (0.97 + 0.05 * n2 + 0.03 * n3); vec3 top = mix(clear_, white_i, snow_ * 0.96);\n"
"    top = mix(top, light * vec3(0.90, 0.97, 1.0), 0.75 * (1.0 - smoothstep(0.8, 2.2 + 1.2 * u_day.w, abs(in_ - 1.6))));\n"         /* the broken edge catches the light */
"    c = mix(c, top, ice);\n"
"  }\n"
"#endif\n"
"#ifdef SEA\n"
"  { vec4 by = bay(f_w.xz); float wat = film(f_w.xz), f = fract(roll(f_w.xz, by.r)), lace = clamp(net(f_w.xz * 1.35 + by.ba * u_day.z * 24.0, 0.4), 0.0, 1.0), fleck = texture(u_noise, f_w.xz / 330.0).z;\n"
"    vec3 dry = none ? floor_ : lin(texelFetch(u_scene, px, 0).rgb); float damp = smoothstep(-215.0, -150.0, by.g + 16.0 * fleck); vec3 ground = dry * mix(vec3(1.0), vec3(0.56, 0.55, 0.55), damp);\n"
"    ground = mix(ground, sky, 0.16 * damp * smoothstep(-130.0, 0.0, by.g + runup(f_w.xz) * 0.6));\n"
"    float brk = smoothstep(2300.0, 1000.0, by.r) * smoothstep(10.0, 90.0, by.g) * (1.0 - smoothstep(0.0, 0.05, 1.0 - f) * 0.0), crest = smoothstep(0.0, 0.03, f) * (1.0 - smoothstep(0.03, 0.12 + 0.30 * brk, f)); float foam = brk * crest * smoothstep(0.12, 0.65, lace + 0.55 * (1.0 - f * 3.0) + 0.25 * fleck);\n"
"    foam = max(foam, (1.0 - smoothstep(0.0, 13.0, abs(wat - 9.0))) * 0.9); foam = max(foam, 0.75 * smoothstep(100.0, 20.0, wat) * step(0.0, wat) * smoothstep(0.30, 0.75, lace + 0.2 * fleck));\n"
"    c = mix(c, light * vec3(0.90, 0.95, 0.97), clamp(foam, 0.0, 1.0) * 0.92); c = mix(ground, c, smoothstep(0.0, 7.0, wat)); }\n"
"#elif defined(LAKE)\n"
"  if (u_foot.z > 0.0) c = mix(c, light * mix(vec3(0.52, 0.72, 0.84), vec3(0.80, 0.87, 0.90), smoothstep(0.15, 1.0, white_ + 0.40 * texture(u_noise, f_w.xz / 130.0 + vec2(0.0, u_day.z * 0.15)).z)), clamp(white_ * 1.3, 0.0, 1.0) * 0.90);\n"
"#endif\n"
"  vec3 col = sqrt(clamp(c, 0.0, 1.0)); if (zs > 9e5) col += texelFetch(u_shown, px + ivec2(u_org.xy), 0).rgb;\n"         /* what the game has thrown on it: splashes */
"  if (shore) col = mix(texelFetch(u_scene, px, 0).rgb, col, smoothstep(0.0, 7.0, seen));\n"
"  o = vec4(min(col, vec3(1.0)), 0.0);\n"
"}\n";

/* ------------------------------------------------------------ getting ready */
static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x51ED270Bu) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
static void make_noise(void) {      /* waves without a seam: slope x, z and height, each about 1 */
    float *h = (float *)calloc(N * N, sizeof *h), *t = (float *)malloc(sizeof(float) * 4 * N * N), amp = 1, ms = 0, mh = 0; int o, i, j;
    for (o = 5; o <= 40; o *= 2, amp *= 0.46f) for (j = 0; j < N; j++) for (i = 0; i < N; i++) {
        float u = (float)i * o / N, v = (float)j * o / N, s = 0, gx, a; int x = (int)u, y = (int)v, k; u -= x; v -= y;
        for (k = 0; k < 4; k++) { int p = k & 1, q = k >> 1; float du = u - p, dv = v - q, w = (1 - fabsf(du)) , z = (1 - fabsf(dv)); w = w * w * w * (w * (w * 6 - 15) + 10); z = z * z * z * (z * (z * 6 - 15) + 10); a = (dice((u32)((x + p) % o) + (u32)o * 131u, (u32)((y + q) % o)) & 0xFFFF) / 65536.0f * 6.2832f; gx = cosf(a) * du + sinf(a) * dv; s += gx * w * z; }
        h[j * N + i] += amp * s;
    }
#define H(x, y) h[((y) & (N - 1)) * N + ((x) & (N - 1))]
    for (j = 0; j < N; j++) for (i = 0; i < N; i++) { float *q = t + 4 * (j * N + i); q[0] = H(i + 1, j) - H(i - 1, j); q[1] = H(i, j + 1) - H(i, j - 1); q[2] = H(i, j); q[3] = 0; ms += q[0] * q[0] + q[1] * q[1]; mh += q[2] * q[2]; }
    ms = sqrtf(ms / (2 * N * N)); mh = sqrtf(mh / (N * N));
    for (i = 0; i < N * N; i++) { t[i * 4] /= ms; t[i * 4 + 1] /= ms; t[i * 4 + 2] /= mh * 1.4f; }
    gl.GenTextures(1, &t_noise); gl.BindTexture(GL_TEXTURE_2D, t_noise); gl.TexStorage2D(GL_TEXTURE_2D, 9, GL_RGBA16F, N, N); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, N, N, GL_RGBA, GL_FLOAT, t);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.GenerateMipmap(GL_TEXTURE_2D);
    free(h); free(t);
}
static int init(void) {
    static int done; int i;
    if (done) return done > 0;
    done = -1;
    for (i = 0; i < 2; i++) {
        static const char *top[2] = { "#version 450 core\n", "#version 450 core\n#define POND\n" }; char *a = (char *)malloc(strlen(VS) + 64), *b = (char *)malloc(strlen(FS) + 64);
        strcat(strcpy(a, top[i]), VS); strcat(strcpy(b, top[i]), FS); progs[i] = glr_program(a, b, i ? "pond" : "river"); free(a); free(b); if (!progs[i]) return 0;
    }
    make_noise(); gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &rfbo);
    gl.GenTextures(1, &t_way); gl.BindTexture(GL_TEXTURE_2D, t_way); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, MOST, 1);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.GenTextures(1, &t_pool); gl.BindTexture(GL_TEXTURE_2D, t_pool); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG32F, POOL, POOL);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    done = works = 1;
    return 1;
}

/* ------------------------------------------------------------ drawing */
static int in_sight(const view_t *v) {      /* most of the farm is far from the river */
    int i, k; float y = level - LIFT;
    for (i = 0; i < nway; i += 8) for (k = 0; k < 3; k++) {
        float x = x0 + i * STEP, z = way[i][0] + (way[i][1] - way[i][0]) * k / 2, p[3], sx, sy; int j; for (j = 0; j < 3; j++) p[j] = v->m[j * 3] * x + v->m[j * 3 + 1] * y + v->m[j * 3 + 2] * z + v->t[j];
        if (p[2] < v->h * 0.5f) continue;
        sx = v->ox + p[0] * v->h / p[2]; sy = v->oy + p[1] * v->h / p[2]; if (sx > v->x1 - 30 && sx < v->x2 + 30 && sy > v->y1 - 40 && sy < v->y2 + 40) return 1;
    }
    return 0;
}
static int pool_in_sight(const view_t *v) {
    int i, k, n = 0, out[4] = { 0, 0, 0, 0 }; float y = pool.level - LIFT;
    if (!pool.ntri) return 0;
    for (i = 0; i < 4; i++) {
        float x = pool.x0 + (i & 1) * pool.wide, z = pool.z0 + (i >> 1) * pool.long_, p[3], sx, sy; for (k = 0; k < 3; k++) p[k] = v->m[k * 3] * x + v->m[k * 3 + 1] * y + v->m[k * 3 + 2] * z + v->t[k];
        if (p[2] < v->h * 0.5f) return 1;
        sx = v->ox + p[0] * v->h / p[2]; sy = v->oy + p[1] * v->h / p[2]; n++; out[0] += sx < v->x1; out[1] += sx > v->x2; out[2] += sy < v->y1; out[3] += sy > v->y2;
    }
    return out[0] < n && out[1] < n && out[2] < n && out[3] < n;
}
/* how wide the ice along the banks is: it grows over the first days of winter, and is less where the snow has melted and when spring is near */
float ice_wide(void) {
    static int test = -2; int date = RD16(SEASON + 2); float g; if (test == -2) test = getenv("HMBTN_ICEDAY") ? atoi(getenv("HMBTN_ICEDAY")) : -1;
    if (!port_ice || (RD16(SEASON) & 3) != 3 || cave_here() || !water_ready() || (!on_farm() && lake.sea)) return 0; if (test >= 0) date = test;
    g = 0.40f + 0.60f * fminf(date / 7.0f, 1); if (date > 25) g *= 1 - 0.14f * (date - 25); g *= 1 - 0.45f * thaw_share();
    return 135 * g * AMT(ICE) * (on_farm() ? 1 : 0.62f);
}
int water_iced(float x, float z) {
    float w = ice_wide(), s = 1e9f, d, f[2]; if (w <= 0) return 0;
    if (on_farm()) water_place(0, x, z, &s, &d, f); else if (lake.place != 12 || hypotf(x + 9000, z - 6460) > 1500) { int i = (int)((x - lake.x0) / lake.cell + 0.5f), j = (int)((z - lake.z0) / lake.cell + 0.5f); if (i >= 0 && j >= 0 && i < lake.w && j < lake.h) s = lake.map[4 * (j * lake.w + i)]; }
    return s < w * 1.7f;
}
static void ice_uniforms(GLuint p) { float w = ice_wide(); gl.Uniform4f(gl.GetUniformLocation(p, "u_ice"), w, -0.8f * thaw_share(), 0, 0); gl.Uniform4f(gl.GetUniformLocation(p, "u_warm"), -9000, 6460, !on_farm() && lake.place == 12 ? 1500 : 0, 0); }
void water_draw(const view_t *v, GLuint fbo, int w, int h, int sunny, int trees) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int wt = RD16(WEATHER), see[3] = { nway > 1 && in_sight(v), pool_in_sight(v), 0 }, i, nfish = 0; GLuint skin[3] = { 0, 0, 0 }, ducks = 0; float rise[4][4], duck_at[3][4] = { { 0 } };
    if (!on_farm()) { see[0] = see[1] = 0; if (lake.on && lake_ready()) { lake_upload(); see[2] = points_in_sight(v, lake.corner, lnv, 3, 18) || points_in_sight(v, lake.fall, lake.nfallv, FV, 5); } }
    if (!see[0] && !see[1] && !see[2]) return;
    if (w != tw || h != th) {
        if (t_col) { gl.DeleteTextures(1, &t_col); gl.DeleteTextures(1, &t_dep); }
        gl.GenTextures(1, &t_col); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, rfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0);
        tw = w; th = h;
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, rfbo); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    if (fish_ready()) nfish = fish_draw(v, w, h, s, skin);
    if (see[2]) ducks = critters_mirror(v, w, h, sunny, lake.level - LIFT, duck_at);
    fish_rises(rise); jump_rises(rise); critters_rises(rise); swallows_rises(rise);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    if (pool.fresh) { pool.fresh = 0; gl.BindTexture(GL_TEXTURE_2D, t_pool); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, POOL, POOL, GL_RG, GL_FLOAT, pool.map); }
    if (fresh) { fresh = 0; gl.BindTexture(GL_TEXTURE_2D, t_way); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, nway, 1, GL_RGBA, GL_FLOAT, way); }
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1);
    for (i = 0; i < 3; i++) if (see[i]) {
    GLuint prog = i == 2 ? lprog[lake.sea] : progs[i]; float wake[3][4] = { { 0 } }; if (i == 2) critters_wakes(wake); gl.UseProgram(prog); gl.Uniform1i(gl.GetUniformLocation(prog, "u_nducks"), i == 2 && ducks ? 3 : 0); if (i == 2 && ducks) { gl.Uniform4fv(gl.GetUniformLocation(prog, "u_duck"), 3, duck_at[0]); gl.ActiveTexture(GL_TEXTURE14); gl.BindTexture(GL_TEXTURE_2D, ducks); gl.ActiveTexture(GL_TEXTURE0); }
    gl.UseProgram(prog); wind_uniforms(prog);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(gl.GetUniformLocation(prog, "u_trees"), 0);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform4fv(gl.GetUniformLocation(prog, "u_wake"), 3, wake[0]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_way"), x0, 1 / (MOST * STEP), (i ? pool.level : level) - LIFT, MOST); if (i == 2) { gl.Uniform4f(gl.GetUniformLocation(prog, "u_pool"), lake.x0 - lake.cell / 2, lake.z0 - lake.cell / 2, lake.w * lake.cell, lake.h * lake.cell); gl.Uniform4fv(gl.GetUniformLocation(prog, "u_foot"), 1, lake.foot[0]); } else gl.Uniform4f(gl.GetUniformLocation(prog, "u_pool"), pool.x0, pool.z0, pool.wide, pool.long_); gl.Uniform1i(gl.GetUniformLocation(prog, "u_fish"), nfish); gl.Uniform4fv(gl.GetUniformLocation(prog, "u_rise"), 4, rise[0]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_bank"), bank[0], bank[1], bank[2]);
    rainbow_uniforms(prog); { float la[4] = { 0 }, gl_[3] = { 1, 1, 1 }; if (i == 2 && cave_here() && !rooms_lantern(la, &la[3], gl_)) la[3] = -1; gl.Uniform4fv(gl.GetUniformLocation(prog, "u_lamp"), 1, la); gl.Uniform3fv(gl.GetUniformLocation(prog, "u_glow"), 1, gl_); }
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_day"), sunny ? sun_power : 1, wt && !cave_here() ? 1.0f : 0.0f, (vblank_count % 1000000) / 60.0f, 11.6f / v->s);
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_mood"), cave_here() ? 0.0f : wt == 3 ? 1.0f : wt == 4 ? 0.5f : wt == 1 ? 0.25f : 0.0f, (RD16(SEASON) & 3) == 3 && !cave_here(), rain_ready() ? 1.0f : 0.0f, storm_ready() ? storm_flash : 0.0f);
    ice_uniforms(prog);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, i == 2 ? t_lake : i ? t_pool : t_way);
    gl.ActiveTexture(GL_TEXTURE6); gl.BindTexture(GL_TEXTURE_2D, glr_shown_tex()); gl.ActiveTexture(GL_TEXTURE10); gl.BindTexture(GL_TEXTURE_2D, t_noise);
    if (nfish) { int k; for (k = 0; k < 3; k++) { gl.ActiveTexture(GL_TEXTURE11 + k); gl.BindTexture(GL_TEXTURE_2D, skin[k]); } }
    gl.ActiveTexture(GL_TEXTURE0);
    if (i == 2) { gl.BindVertexArray(lvao); gl.DrawArrays(GL_TRIANGLES, 0, lnv); } else { gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLE_STRIP, 0, i ? 4 : nway * 2); }
    }
    if (see[2]) falls_draw(v, sunny);
}
#include "shooting.h"
#include "nightsky.h"
int water_sand(u32 at) { int i; if (!lake.on || !lake.sea) return 0; for (i = 0; i < lake.nsand; i++) if (lake.sand[i].at == at) return 1; return 0; }
void water_bay(GLuint p) {
    int on = water_sea() && lake_ready();
    if (on) lake_upload();
    gl.Uniform4f(gl.GetUniformLocation(p, "u_pool"), lake.x0 - lake.cell / 2, lake.z0 - lake.cell / 2, on ? lake.w * lake.cell : 0, lake.h * lake.cell);
    if (on) { gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_lake); gl.ActiveTexture(GL_TEXTURE0); }
}
/* The sand that fills the sharp corners of the beach: real ground, drawn before anything of ours looks at the scene. */
/* How far out in the sea a spot of the beach is: 0 where the water lies when it is still, below 0 on the sand; the waves run up to about -160. -400 far from it */
float water_out(float x, float z) {
    float u = (x - lake.x0) / lake.cell, v = (z - lake.z0) / lake.cell, a, b; int i = (int)u, j = (int)v; const float *m;
    if (!lake.on || !lake.sea || !lake.map || u < 0 || v < 0 || i + 1 >= lake.w || j + 1 >= lake.h) return -400;
    m = lake.map + 4 * (j * lake.w + i) + 1; u -= (float)i; v -= (float)j; a = m[0] + (m[4] - m[0]) * u; m += 4 * lake.w; b = m[0] + (m[4] - m[0]) * u; return a + (b - a) * v;
}
float water_beach(float x, float z) { return lake.level + water_out(x, z) + sunk(x, z); }        /* how high the sand lies there */
float water_floor(float x, float z) {
    float u = (x - lake.x0) / lake.cell, v = (z - lake.z0) / lake.cell, y; int i = (int)u, j = (int)v, k, any = 0;
    if (!lake.on || !lake.sea || !lake.floor || u < 0 || v < 0 || i + 1 >= lake.w || j + 1 >= lake.h) return 1e9f;
    for (k = 0; k < 4; k++) any |= lake.floor[(j + (k >> 1)) * lake.w + i + (k & 1)] < 1e8f;        /* as it is drawn */
    return any && sea_floor(x, z, &y) ? y + sunk(x, z) : 1e9f;
}
void water_heap(const view_t *v, GLuint fbo) {
    static GLuint prog, vao, vbo; static int bad, n; static const float *from; static float was;
    if (bad || !lake.floor || !lake.on || !lake.sea) return;
    if (!prog) {
        prog = glr_program("#version 450 core\nlayout(location=0) in vec3 pos; uniform mat3 u_r; uniform vec3 u_t, u_p; out vec2 f_p;\nvoid main() { f_p = pos.xz; vec3 v = u_r * pos + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); }\n",
                           "#version 450 core\nin vec2 f_p; uniform vec3 u_col; out vec4 o; void main() { o = vec4(u_col * (0.96 + 0.08 * fract(sin(dot(floor(f_p / 13.0), vec2(12.9898, 78.233))) * 43758.5453)), 1.0); }\n", "heaped sand");
        if (!prog) { bad = 1; return; }
        gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, 12, (void *)0); gl.EnableVertexAttribArray(0);
    }
    if (from != lake.floor || was != lake.x0 + lake.sandy[0]) {
        float *p = (float *)malloc(sizeof(float) * 18 * lake.w * lake.h); int i, j, k; n = 0;
        for (j = 0; j < lake.h - 1; j++) for (i = 0; i < lake.w - 1; i++) {
            static const u8 six[6] = { 0, 1, 2, 2, 1, 3 }; int any = 0, ok = 1;
            for (k = 0; k < 4; k++) { int q = (j + (k >> 1)) * lake.w + i + (k & 1); any |= lake.floor[q] < 1e8f; if (lake.map[4 * q + 1] <= -399) ok = 0; }
            if (any && ok) for (k = 0; k < 6; k++) { int a = six[k] & 1, b = six[k] >> 1; float *q = p + 3 * n++; q[0] = lake.x0 + (i + a) * lake.cell; q[1] = lake.level + lake.map[4 * ((j + b) * lake.w + i + a) + 1] + lake.sink[(j + b) * lake.w + i + a];       /* under the snow of the terrace, not through it */ q[2] = lake.z0 + (j + b) * lake.cell; }
        }
        gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(float) * 3 * n, p, GL_STATIC_DRAW); free(p); from = lake.floor; was = lake.x0 + lake.sandy[0];
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, 1024 * v->s, 512 * v->s); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(v->x1 * v->s, v->y1 * v->s, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s);
    gl.Disable(GL_BLEND); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1); gl.UseProgram(prog);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(prog, "u_col"), lake.sandy[0], lake.sandy[1], lake.sandy[2]);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, n); gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_DEPTH_TEST);
}
