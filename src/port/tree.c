/* The trees of an area. The game's own are a few flat pictures of leaves, lying
 * one above the other on a trunk. They are found in the area's model by just
 * that, left out while the model is drawn, and a real tree (our own apple tree, tools/apple_tree.py)
 * stands in the same place, as high as the old one, in the look of the season. Outside the farm a table
 * (assets/trees/places.dat, tools/plants.py) says which kind of tree stands where on every map, and which
 * polygons were the old one; each kind has its own new look (tools/world_trees.py).
 * Without the tree files in assets/trees the game keeps its own. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "lumber.h"
#include "smoke.h"
#include "rooms.h"
#include "hide.h"
#include "tree.h"
#include "ship.h"
#include "water.h"
#include "wind.h"
#include "rain.h"
#include "sun.h"
#include "lights.h"
#include "snow.h"
#include "critters.h"

int port_trees = 1;         /* hmbtn.ini: 0 the game's own, 1 new ones on the farm, 2 everywhere */
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */

enum { HEDGE = 9, VINE, KINDS, APPLE = KINDS };
static const char *const kind_name[KINDS] = { "town", "conifer", "maple", "spruce", "round", "cherry", "fir", "bush", "bamboo", "hedge", "vine" };
typedef struct { float x, y, z, s, bend[2], speed[2], push; int kind; float wide, turn[2], mirror; } tree_t;     /* bend: how far the wind has its top over, in tree heights */
static struct { u32 tmd, sum; int tries, n, season; tree_t tree[128]; } area; static hides_t hides;

typedef struct { int first, count, cut, seasons, pic; } part_t;
typedef struct { int state, nparts, npic; part_t part[12]; GLuint pic[12], vao; int nperch, mask, trunks; float (*perch)[6], scale, wide, trunk[14][3], crown[24][16]; } look_t;       /* trunk: every 0.025 of its height the middle x, z and how thick it is */
static look_t looks[KINDS + 4];      /* one for every kind, and the apple tree's four seasons */
static GLuint masks; static int apple_mask = -1;

/* ------------------------------------------------- the game's trees, found */
static int leafy(u32 p) {       /* a picture with many holes */
    int tp = RD16(p + 10), cl = RD16(p + 6), a, b, hole = 0, u0 = 255, u1 = 0, v0 = 255, v1 = 0, k;
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    for (k = 0; k < 4; k++) { int u = RD8(p + 4 + k * 4), v = RD8(p + 5 + k * 4); if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v; }
    if (u1 - u0 < 24 || v1 - v0 < 24) return 0;
    for (b = 0; b < 16; b++) for (a = 0; a < 16; a++) hole += texel_at(tp, cl, u0 + (u1 - u0) * a / 16, v0 + (v1 - v0) * b / 16, 0) == 0;
    return hole > 50 && hole < 220;
}

static int prim_size(u32 mode, int *corners, int *vo) {
    static const u8 f[8][3] = { { 3, 8, 16 }, { 3, 20, 28 }, { 4, 8, 16 }, { 4, 24, 32 }, { 3, 16, 24 }, { 3, 28, 36 }, { 4, 20, 28 }, { 4, 36, 44 } };
    int i = (mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2;
    if ((mode & 0xE0) != 0x20) return 0;
    *corners = f[i][0]; *vo = f[i][1];
    return f[i][2];
}

static void find(u32 tmd) {
    typedef struct { float x, y, z, r; u32 obj, prim; int used; } leaf_t;
    static leaf_t leaf[512];
    u32 base = tmd + 12; int nobj = (int)RD32(tmd + 8), nleaf = 0, o, i, j, k, c, vo, size;
    area.n = hides.n = 0;
    if (nobj <= 0 || nobj > 2000) return;
    for (o = 0; o < nobj; o++) {        /* lying, high up, full of holes */
        u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20);
        for (i = 0; i < np; i++, p += size) {
            u32 mode = RD8(p + 3); float x = 0, z = 0, y0 = 0, r = 0; int flat = 1;
            if (!(size = prim_size(mode, &c, &vo))) break;
            if (c != 4 || !(mode & 4)) continue;
            for (k = 0; k < 4; k++) { u32 v = vt + RD16(p + vo + k * 2) * 8; float y = (s16)RD16(v + 2); x += (s16)RD16(v) / 4.0f; z += (s16)RD16(v + 4) / 4.0f; if (k && y != y0) flat = 0; y0 = y; }
            if (!flat || y0 > -300) continue;
            for (k = 0; k < 4; k++) { u32 v = vt + RD16(p + vo + k * 2) * 8; r = fmaxf(r, hypotf((s16)RD16(v) - x, (s16)RD16(v + 4) - z)); }
            if (r < 250 || r > 1600 || !leafy(p) || nleaf == 512) continue;
            leaf[nleaf++] = (leaf_t){ x, y0, z, r, ob, p, 0 };
        }
    }
    for (i = 0; i < nleaf; i++) {       /* at least three of them over the same spot */
        float top = 0, low = -1e9f, foot = -1e9f; int n = 0;
        if (leaf[i].used) continue;
        for (j = i; j < nleaf; j++) if (hypotf(leaf[j].x - leaf[i].x, leaf[j].z - leaf[i].z) < 60) { n++; top = fminf(top, leaf[j].y); low = fmaxf(low, leaf[j].y); }
        if (n < 3 || area.n == 128) continue;
        for (j = i; j < nleaf; j++) if (hypotf(leaf[j].x - leaf[i].x, leaf[j].z - leaf[i].z) < 60) { leaf[j].used = 1; hides_add(&hides, leaf[j].obj, leaf[j].prim, 24, 4); }
        for (o = 0; o < nobj; o++) {    /* the trunk: standing, close around the middle, under the leaves */
            u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20);
            for (k = 0; k < np; k++, p += size) {
                float lo = 1e9f, hi = -1e9f; int in = 1, q;
                if (!(size = prim_size(RD8(p + 3), &c, &vo))) break;
                for (q = 0; q < c && in; q++) {
                    u32 v = vt + RD16(p + vo + q * 2) * 8; float y = (s16)RD16(v + 2);
                    if (hypotf((s16)RD16(v) - leaf[i].x, (s16)RD16(v + 4) - leaf[i].z) > 230) in = 0;
                    lo = fminf(lo, y); hi = fmaxf(hi, y);
                }
                if (!in || hi - lo < 60 || lo < top - 50) continue;
                hides_add(&hides, ob, p, vo, c); foot = fmaxf(foot, hi);
            }
        }
        if (foot < -1e8f) foot = 0;
        area.tree[area.n++] = (tree_t){ .x = leaf[i].x, .y = foot, .z = leaf[i].z, .s = (foot - top) * 1.06f, .kind = APPLE, .wide = 1, .turn = { 1, 0 }, .mirror = 1 };
        rt_log("trees: one at %.0f %.0f %.0f, %.0f high, %d layers of leaves\n", leaf[i].x, foot, leaf[i].z, foot - top, n);
    }
}

static int by_object(const void *a, const void *b) { u32 x = *(const u32 *)a, y = *(const u32 *)b; return x < y ? -1 : x > y; }       /* as hides_object looks for them */

/* ------------------------------------------------- outside the farm: what the table says */
static u8 *read_file(const char *name, long *size) {
    char path[600]; char *base = SDL_GetBasePath(); FILE *f; u8 *b = 0; long n;
    snprintf(path, sizeof path, "%sassets/trees/%s", base ? base : "", name); SDL_free(base);
    if (!(f = fopen(path, "rb"))) { rt_log("trees: no %s\n", path); return 0; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = 0; }
    fclose(f); if (size) *size = n; return b;
}
static void listed(u32 tmd, u32 sum) {
    static u8 *all; static long size; static int tried; const u8 *p, *end; u32 n, i, k, base = tmd + 12; int nobj = (int)RD32(tmd + 8);
    area.n = hides.n = 0;
    if (!tried) { tried = 1; all = read_file("places.dat", &size); if (all && (size < 8 || memcmp(all, "HMP1", 4))) { free(all); all = 0; } }
    if (!all) return;
    memcpy(&n, all + 4, 4); p = all + 8; end = all + size;
    for (i = 0; i < n && p + 8 <= end; i++) {
        u32 key; u16 nt, nf; const u8 *t; memcpy(&key, p, 4); memcpy(&nt, p + 4, 2); memcpy(&nf, p + 6, 2); t = p + 8; p = t + nt * 16 + nf * 4;
        if (key != sum || p > end) continue;
        for (k = 0; k < nt && area.n < 128; k++) {
            s16 v[8]; tree_t *q = &area.tree[area.n]; memcpy(v, t + k * 16, 16); if (v[0] < 0 || v[0] >= KINDS) continue;
            memset(q, 0, sizeof *q); q->kind = v[0]; q->x = v[1]; q->y = v[2]; q->z = v[3]; q->s = v[4]; q->wide = v[5]; q->turn[0] = cosf(v[6] * 1e-4f); q->turn[1] = sinf(v[6] * 1e-4f); q->mirror = v[7] ? -1.0f : 1.0f;
            if (q->kind <= 1 || q->kind == 6 || q->kind == 7) { float a = fmodf(fabsf(q->x * 0.37f + q->z * 0.71f), 6.2832f); q->turn[0] = cosf(a); q->turn[1] = sinf(a); }      /* round ones: every one from another side */
            area.n++;
        }
        for (k = 0; k < nf; k++) {
            u16 f[2]; u32 ob, a; int c = 0, vo = 0, size_, j; memcpy(f, t + nt * 16 + k * 4, 4); if (f[0] >= nobj) continue;
            ob = base + f[0] * 28u; if (f[1] >= RD32(ob + 20)) continue;
            for (a = base + RD32(ob + 16), j = 0; j < f[1] && (size_ = prim_size(RD8(a + 3), &c, &vo)); j++) a += (u32)size_;
            if (j == f[1] && prim_size(RD8(a + 3), &c, &vo)) hides_add(&hides, ob, a, vo, c);
        }
        rt_log("trees: %d on this map, %d old polygons out\n", area.n, hides.n); return;
    }
}

/* ------------------------------------------------------------- the new tree */
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec2 uv; layout(location=3) in vec4 w;\n"    /* w: shade, sway, phase, flutter */
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_at; uniform vec2 u_turn, u_bend, u_shape; uniform float u_scale; uniform int u_sunpass; uniform vec3 u_lampat; uniform vec4 u_rustle[6], u_bare[48]; uniform int u_bares; out float f_bare;\n"        /* u_shape: how wide it is made, mirrored below 0 */
WIND_GLSL SUN_GLSL
"out float f_dim;\n"
"out vec2 f_uv; out vec3 f_n, f_w; out float f_shade; noperspective out vec2 f_scr; out float f_dist;\n"
"vec3 turn(vec3 p) { return vec3(p.x * u_turn.x - p.z * u_turn.y, p.y, p.x * u_turn.y + p.z * u_turn.x); }\n"
"void main() {\n"
"  vec3 at = pos * u_scale * vec3(u_shape.x * u_shape.y, 1.0, u_shape.x), p = turn(at); float s = u_at.w;\n"
/* the whole tree leans and swings back, each branch gives way to the gust that is at it, the leaves shake */
"  float t = u_wind.w, ph = w.z * 6.283, gust = wind_at(u_at.xz + p.xz * s), h = clamp(p.y, 0.0, 1.1);\n"
"  f_bare = 0.0; for (int i = 0; i < u_bares; i++) { vec4 a = u_bare[i * 2], e = u_bare[i * 2 + 1]; vec3 l = e.xyz - a.xyz, q = p - a.xyz; q -= l * clamp(dot(q, l) / max(dot(l, l), 1e-6), 0.0, 1.0); f_bare = max(f_bare, e.w * (1.0 - smoothstep(0.80, 1.0, length(q) / max(a.w, 1e-3) + 0.40 * (w.z - 0.5)))); }\n"        /* the snow has slid off there, branch by branch */
"  vec2 b = u_bend * pow(h, 1.8), side = vec2(-u_wind.y, u_wind.x);\n"
"  b += w.y * (u_wind.xy * gust * (0.026 + 0.016 * sin(t * 2.3 + ph)) + side * gust * 0.014 * sin(t * 1.9 + ph * 1.7));\n"
"  p.y -= dot(b, b) * 0.6 + w.y * gust * 0.007 * sin(t * 2.9 + ph * 2.3); p.xz += b;\n"
"  float shake = w.w * gust, f = t * 8.5 + w.z * 25.0 + at.x * 40.0 + at.y * 23.0;\n"
"  p += normalize(nrm + 0.001) * shake * 0.0065 * sin(f) + vec3(u_wind.x, 0.25 * sin(f * 0.7), u_wind.y) * shake * 0.005 * (1.0 + sin(f * 0.6 + 2.0));\n"
"  for (int i = 0; i < 6; i++) if (u_rustle[i].w > 0.01) { vec3 e = p - u_rustle[i].xyz; float m = u_rustle[i].w * exp(-dot(e, e) * 60.0) * 1.6 * (0.35 + 0.65 * w.w); p += m * (vec3(0.0, -0.020, 0.0) * sin(t * 17.0) + vec3(0.011 * sin(t * 41.0 + w.z * 40.0), 0.010 * sin(t * 47.0 + at.x * 60.0), 0.011 * sin(t * 37.0 + at.z * 60.0))); }\n"       /* somebody lands there */
"  vec3 g = vec3(u_at.x + p.x * s, u_at.y - p.y * s, u_at.z + p.z * s), v = u_r * g + u_t; vec2 q = u_p.xy * v.z + v.xy * u_p.z;\n"
"  gl_Position = vec4(q / vec2(512.0, 256.0) - v.z, 4.0, v.z); f_dim = 0.0;\n"
"  if (u_sunpass == 2) { vec3 l = g - u_lampat; gl_Position = vec4(l.x / 2.75, l.z / 2.75, l.y - 20.0, l.y); }\n"
"  else if (u_sunpass != 0) gl_Position = vec4(dot(u_sunm[0], vec4(g, 1.0)), dot(u_sunm[1], vec4(g, 1.0)), dot(u_sunm[2], vec4(g, 1.0)), 1.0);\n"
"  else if (u_sunk.x > 0.5) { vec3 k = sun_place(g); if (all(greaterThan(k.xy, vec2(0.01))) && all(lessThan(k.xy, vec2(0.99)))) f_dim = sun_hidden(u_sunwalls, k, vec2(0.0), w.z * 6.283, 4, 2.0); }\n"
"  vec3 n = turn(nrm * vec3(u_shape.y, 1.0, 1.0)) + vec3(u_wind.x, 0.4, u_wind.y) * shake * 0.45 * sin(f); f_n = vec3(n.x, -n.y, n.z); f_w = vec3(p.x, p.y, p.z); f_uv = uv; f_shade = w.x; f_scr = q / v.z; f_dist = v.z;\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_uv; in vec3 f_n, f_w; in float f_shade; noperspective in vec2 f_scr; in float f_dist; in float f_bare; out vec4 o;\n"
"layout(binding=0) uniform sampler2D tex; uniform int u_cut, u_people; uniform vec4 u_person[24]; uniform float u_away[24]; uniform vec3 u_sun, u_eye, u_sunny, u_shady; uniform float u_cloudy, u_white; in float f_dim; uniform vec4 u_at;\n"
SUN_GLSL
/* how much of the sun gets through the tree to one of its own leaves */
"float own_sun(vec3 g) {\n"
"  if (u_sunk.x < 0.5) return smoothstep(0.05, 0.6, f_shade);\n"
"  vec3 q = sun_place(g + u_sun * 9.0); if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 1.0;\n"
"  float s = 0.0; for (int i = 0; i < 4; i++) { vec2 p = q.xy + vec2(i < 2 ? -0.5 : 0.5, (i & 1) == 0 ? -0.5 : 0.5) * 7.0 / u_sunk.z * 0.5, f = fract(p * u_sunk.y - 0.5); vec4 k = vec4(greaterThanEqual(textureGather(u_suntrees, p), vec4(q.z))); s += mix(mix(k.w, k.z, f.x), mix(k.x, k.y, f.x), f.y); }\n"
"  return s * 0.25 * (1.0 - sun_cloud(g));\n"
"}\n"
"void main() {\n"
"  vec4 t = texture(tex, f_uv); float a = 1.0;\n"
"  if (u_cut != 0) a = clamp((t.a - 0.45) / max(fwidth(t.a), 0.06) + 0.5, 0.0, 1.0);\n"
/* whoever stands behind the tree stays visible through it */
"  for (int i = 0; i < u_people; i++) if (f_dist < u_away[i] - 60.0)\n"
"    a *= mix(0.22, 1.0, smoothstep(0.55, 1.15, length((f_scr - u_person[i].xy + vec2(0.0, 20.0)) / vec2(26.0, 34.0))));\n"
"  if (a < 0.02) discard;\n"
"  vec3 c = t.rgb * t.rgb, n = normalize(f_n); bool leaf = u_cut == 1;\n"
"  bool bloom = u_cut == 2 && t.r < t.g * 2.0, fruit = u_cut == 2 && t.r > t.g * 2.0;\n"
"  float white = 0.0;\n"
"  if (u_white > 0.5) { float bump = sin(f_w.x * 190.0 + 3.0 * sin(f_w.z * 87.0)) * sin(f_w.z * 170.0 + f_w.y * 60.0); white = leaf ? 0.96 * smoothstep(0.30, 0.52, -n.y + 0.10 * bump + 0.16 * sin(f_w.x * 31.0 + 2.0 * sin(f_w.y * 23.0)) * sin(f_w.z * 29.0) - 0.25 * (1.0 - f_shade)) : smoothstep(0.12, 0.42, -n.y + 0.16 * bump - 0.20); white *= 1.0 - 0.94 * f_bare; c = mix(c, vec3(0.30, 0.315, 0.345), white); }\n"
"  float through = mix(own_sun(vec3(u_at.x + f_w.x * u_at.w, u_at.y - f_w.y * u_at.w, u_at.z + f_w.z * u_at.w) + vec3(0.0, u_cut == 2 ? -9.0 : 0.0, 0.0)), smoothstep(0.05, 0.6, f_shade), 0.75 * u_cloudy);\n"
"  if (fruit) c *= vec3(1.0, 1.15, 0.85); if (bloom) through = mix(0.45, 1.0, through); if (u_cut == 0) through = mix(0.14, 1.0, through);\n"
"  float sun = dot(n, u_sun), d = leaf || bloom ? clamp(sun * 0.65 + 0.35, 0.0, 1.0) : max(sun, 0.0), sky = 0.5 - 0.5 * n.y;\n"
"  float thr = leaf ? 0.35 * pow(max(dot(-u_eye, u_sun), 0.0), 2.0) : 0.0;\n"
"  float sh = mix(mix(0.30, 1.0, smoothstep(0.0, 0.75, f_shade)), 1.6, white);\n"
"  c *= (mix(vec3(1.0, 0.94, 0.80) * 2.5, vec3(0.80, 0.86, 0.90) * 1.15, u_cloudy) * u_sunny * (1.0 - f_dim) * (d * through + thr) + u_shady * mix(fruit ? vec3(0.24, 0.24, 0.15) : vec3(0.42, 0.45, 0.36), vec3(0.62, 0.74, 0.90), sky) * mix(0.95, 1.20, u_cloudy) * sh);\n"
"  if (leaf) {\n"        /* each leaf by itself: lit from above, glowing when the sun is behind it, a little waxy, in the others' shade */
"    vec3 N = normalize(f_n), dome = normalize(vec3(f_w.x, -(f_w.y - 0.52) * 1.2, f_w.z)), b = mix(t.rgb * t.rgb * mix(vec3(0.72, 0.85, 0.95), vec3(1.06, 1.03, 0.94), smoothstep(0.15, 0.95, f_shade)), vec3(0.30, 0.315, 0.345), white); bool under = dot(N, u_eye) < 0.0;\n"
"    if (under) { N = -N; b = mix(b, vec3(dot(b, vec3(0.35, 0.5, 0.15))) * vec3(1.02, 1.12, 0.92), 0.30); }\n"
"    vec3 M = normalize(mix(N, dome, 0.40)); float nl = dot(M, u_sun), got = own_sun(vec3(u_at.x + f_w.x * u_at.w, u_at.y - f_w.y * u_at.w, u_at.z + f_w.z * u_at.w)) * (1.0 - f_dim), up = 0.5 - 0.5 * M.y;\n"
"    vec3 beam = mix(vec3(1.0, 0.94, 0.80) * 3.3 * (0.72 + 0.28 * smoothstep(0.15, 0.8, f_shade)), vec3(0.80, 0.86, 0.90) * 1.0, u_cloudy) * u_sunny, air = u_shady * mix(vec3(0.34, 0.40, 0.24), vec3(0.66, 0.78, 0.92), up) * mix(0.95, 1.35, u_cloudy) * mix(mix(0.20, 1.12, smoothstep(0.0, 0.9, f_shade)), 1.6, white) * mix(1.75, 1.0, max(clamp(u_sunny.g * 1.6, 0.0, 1.0), max(u_cloudy, white)));\n"
"    float open = mix(got, smoothstep(0.05, 0.6, f_shade), 0.75 * u_cloudy);\n"
"    c = b * (beam * open * max(nl, 0.0) + air) + mix(b * vec3(1.35, 1.20, 0.35), b, white) * beam * open * max(-nl, 0.0) * 0.55;\n"
"    c += beam * open * (1.0 - 0.7 * u_cloudy) * (under ? 0.25 : 1.0) * (1.0 - white) * 0.028 * pow(max(dot(normalize(u_sun + u_eye), N), 0.0), 14.0);\n"
"  }\n"
"  if (fruit) c += u_sunny * (1.0 - f_dim) * through * (1.0 - 0.8 * u_cloudy) * (0.50 * pow(max(dot(normalize(u_sun + u_eye), n), 0.0), 70.0) + 0.05 * pow(max(dot(normalize(u_sun + u_eye), n), 0.0), 8.0));\n"      /* an apple shines */
"  o = vec4(sqrt(min(c, vec3(1.0))), a);\n"
"}\n";
/* the tree as the sun sees it, laid out on the ground */
static const char *SVS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=2) in vec2 uv; uniform vec3 u_sun; uniform vec2 u_turn; uniform float u_scale; out vec2 f_uv;\n"
"void main() { vec3 at = pos * u_scale; vec2 p = vec2(at.x * u_turn.x - at.z * u_turn.y, at.x * u_turn.y + at.z * u_turn.x) + u_sun.xz / u_sun.y * at.y; f_uv = uv; gl_Position = vec4(p / 1.5, 0.5, 1.0); }\n";
static const char *SFS = "#version 450 core\nin vec2 f_uv; layout(binding=0) uniform sampler2D tex; uniform int u_cut; out vec4 o; void main() { if (u_cut != 0 && texture(tex, f_uv).a < 0.45) discard; o = vec4(1.0); }\n";
static const char *DFS = "#version 450 core\nin vec2 f_uv; layout(binding=0) uniform sampler2D tex; uniform int u_cut; void main() { if (u_cut != 0 && texture(tex, f_uv).a < 0.45) discard; }\n";
/* the shadow on what the game has drawn: from the depth back to the place on the ground */
static const char *GVS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *GFS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec3 u_org; out vec4 o;\n"
TREE_SHADOW_GLSL
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy) + ivec2(u_org.xy); float d = texelFetch(u_depth, px, 0).r; if (d <= 0.0) discard;\n"
"  float z = 4.0 / d; vec2 s = (vec2(px) + 0.5) / u_org.z - u_p.xy; vec3 w = inverse(u_r) * (vec3(s * z / u_p.z, z) - u_t);\n"
"  float k = tree_shadow(w); if (k < 0.004) discard;\n"
"  o = vec4(mix(vec3(1.0), vec3(0.58, 0.61, 0.70), k), 1.0);\n"
"}\n";

static GLuint prog, sprog, gprog, dprog, mask_fbo;
static float sun[3] = { -0.60f, -0.75f, -0.28f };       /* towards the sun; y points down */
static int season;

/* branches a bird can sit on: bark that looks up, thin, not too near the trunk */
static void find_perches(look_t *l, const float *v, u32 nv, const u32 *ix) {
    int i, k, j; u8 *seen = calloc(nv + 1, 1); l->perch = malloc(sizeof *l->perch * 256);
    for (i = 0; seen && l->perch && i < l->nparts; i++) if (!l->part[i].cut) for (k = 0; k < l->part[i].count; k++) {
        u32 a = ix[l->part[i].first + k]; const float *p = v + (size_t)a * 12; if (a >= nv || seen[a]) continue; seen[a] = 1;
        if (p[4] < 0.84f || p[1] < 0.38f || hypotf(p[0], p[2]) < 0.085f || l->nperch == 256) continue;
        for (j = 0; j < l->nperch; j++) if (hypotf(hypotf(l->perch[j][0] - p[0], l->perch[j][2] - p[2]), l->perch[j][1] - p[1]) < 0.03f) break;
        if (j == l->nperch) { l->perch[j][0] = p[0]; l->perch[j][1] = p[1]; l->perch[j][2] = p[2]; l->perch[j][3] = p[9]; l->perch[j][4] = p[10]; l->nperch++; }
    }
    free(seen); rt_log("trees: %d branches to sit on\n", l->nperch);
}

static int by_size(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static void find_trunk(look_t *l, const float *v, u32 nv, const u32 *ix) {      /* the bark low down: what most of it goes round */
    int b, i, k, n; float *q = malloc(sizeof(float) * 3 * 4096);
    for (b = 0; q && b < 14; b++) {
        float lo = b * 0.025f - 0.006f, hi = lo + 0.037f, m[2] = { 0, 0 }, r = 0.10f; int pass;
        for (pass = 0; pass < 4; pass++) {
            for (n = i = 0; i < l->nparts; i++) if (!l->part[i].cut) for (k = 0; k < l->part[i].count && n < 4096; k++) { u32 a = ix[l->part[i].first + k]; const float *p = v + (size_t)a * 12; if (a >= nv || p[1] < lo || p[1] > hi || fabsf(p[4]) > 0.75f || hypotf(p[0] - m[0], p[2] - m[1]) > r) continue; q[n * 3] = p[0]; q[n * 3 + 1] = p[2]; n++; }
            if (n < 12) break;
            { float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f, d[4096 / 4]; int j, e = 0; for (j = 0; j < n; j++) { x0 = fminf(x0, q[j * 3]); x1 = fmaxf(x1, q[j * 3]); z0 = fminf(z0, q[j * 3 + 1]); z1 = fmaxf(z1, q[j * 3 + 1]); } m[0] = (x0 + x1) / 2; m[1] = (z0 + z1) / 2;
              for (j = 0; j < n && e < 1024; j += n / 1024 + 1) d[e++] = hypotf(q[j * 3] - m[0], q[j * 3 + 1] - m[1]); qsort(d, e, sizeof *d, by_size); r = d[e / 2] * 1.45f; l->trunk[b][2] = d[e / 2]; }
        }
        if (n < 12) { if (!b) break; memcpy(l->trunk[b], l->trunk[b - 1], 12); } else { l->trunk[b][0] = m[0]; l->trunk[b][1] = m[1]; }
        l->trunks = b + 1;
    }
    free(q); if (l->trunks > 4) rt_log("trees: the trunk is %.3f thick at the foot, %.3f at 0.1, %.3f at 0.3\n", l->trunk[0][2], l->trunk[4][2], l->trunk[l->trunks - 1][2]);
}

static GLuint leaf_picture(const u8 *p, int w, int levels) {
    GLuint t; int e;
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, levels, GL_RGBA8, w, w);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (e = 0; e < levels; e++, w /= 2) { gl.TexSubImage2D(GL_TEXTURE_2D, e, 0, 0, w, w, GL_RGBA, GL_UNSIGNED_BYTE, p); p += (size_t)w * (size_t)w * 4; }
    return t;
}
static size_t picture_size(int w, int levels) { size_t n = 0; for (; levels > 0; levels--, w /= 2) n += (size_t)w * (size_t)w * 4; return n; }
static void find_crown(look_t *l, const float *vert, u32 nv, const char *name) {       /* how far its leaves reach at every height (steps of 0.05 of its height) to each of 16 sides */
    static u32 much[24][16][64]; u32 k; int i, j, r, all; memset(much, 0, sizeof much); memset(l->crown, 0, sizeof l->crown);
    for (k = 0; k < nv; k++) { const float *o = vert + (size_t)k * 12; float d = hypotf(o[0], o[2]); i = (int)floorf(o[1] / 0.05f); r = (int)(d / 0.02f); j = (int)floorf(atan2f(o[2], o[0]) / 6.283186f * 16 + 16.5f) & 15; if (i >= 0 && i < 24 && d > 0.03f) much[i][j][r > 63 ? 63 : r]++; }
    for (i = 0; i < 24; i++) for (j = 0; j < 16; j++) { u32 n = 0, s = 0; for (r = 0; r < 64; r++) n += much[i][j][r]; if (n > nv / 14000 + 3) { for (r = 0; r < 64 && s < n * 0.90f; r++) s += much[i][j][r]; l->crown[i][j] = r * 0.02f; } }
    if (getenv("HMBTN_TREELOG")) for (j = 0; j < 16; j += 4) { char t[300]; for (i = all = 0; i < 22; i++) all += snprintf(t + all, sizeof t - all, " %.2f", l->crown[i][j]); rt_log("trees: %s reaches to %d%s\n", name, j, t); }
}
static int load(int which) {        /* HMT2: the apple tree of one season; HMT3: a kind with all its seasons (see the tools) */
    look_t *l = &looks[which]; char name[64]; long size = 0; int i, k, packed; GLuint b[2]; u8 *file, *p, *end; const u8 *v; const u32 *ix; u32 h[5]; float *vert; int w[12], lv[12]; size_t need;
    Uint64 t0 = SDL_GetPerformanceCounter();
    if (l->state) return l->state > 0;
    l->state = -1; if (which < KINDS) snprintf(name, sizeof name, "%s.hmt", kind_name[which]); else snprintf(name, sizeof name, "apple_%d.hmt", which - KINDS);
    if (!(file = read_file(name, &size))) return 0;
    p = file; end = file + size; packed = size > 24 && !memcmp(p, "HMT3", 4);
    if (size < 24 || (!packed && memcmp(p, "HMT2", 4))) goto bad;
    memcpy(h, p + 4, 20); p += packed ? 24 : 16; l->scale = 1; l->wide = 1;
    if (h[0] < 1 || h[0] > 12 || h[1] > 2000000 || h[2] > 9000000 || (packed && h[3] > 12) || end - p < 24 * 12 + 8 * 12) goto bad;
    l->nparts = (int)h[0];
    if (packed) {
        memcpy(&l->wide, &h[4], 4); l->npic = (int)h[3]; l->scale = 32767 / 16384.0f;
        for (i = 0; i < l->nparts; i++, p += 20) memcpy(&l->part[i], p, 20);
        for (i = 0; i < l->npic; i++, p += 8) { memcpy(&w[i], p, 4); memcpy(&lv[i], p + 4, 4); }
    } else for (l->npic = l->nparts, i = 0; i < l->nparts; i++, p += 24) { s32 q[6]; memcpy(q, p, 24); l->part[i] = (part_t){ q[0], q[1], q[2], 15, i }; w[i] = q[3]; lv[i] = q[5]; }
    need = (size_t)h[1] * (packed ? 20 : 48) + (size_t)h[2] * 4;
    for (i = 0; i < l->npic; i++) { if (w[i] < 1 || w[i] > 4096 || lv[i] < 1 || lv[i] > 13) goto bad; need += picture_size(w[i], lv[i]); }
    for (i = 0; i < l->nparts; i++) if (l->part[i].pic < 0 || l->part[i].pic >= l->npic || l->part[i].first < 0 || l->part[i].count < 0 || (u32)(l->part[i].first + l->part[i].count) > h[2]) goto bad;
    if ((size_t)(end - p) < need) goto bad;
    v = p; ix = (const u32 *)(p + (size_t)h[1] * (packed ? 20 : 48)); p = (u8 *)(ix + h[2]);
    gl.GenVertexArrays(1, &l->vao); gl.BindVertexArray(l->vao); gl.GenBuffers(2, b);
    gl.BindBuffer(GL_ARRAY_BUFFER, b[0]); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)h[1] * (packed ? 20 : 48)), v, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)h[2] * 4), ix, GL_STATIC_DRAW);
    if (packed) {
        gl.VertexAttribPointer(0, 3, GL_SHORT, 1, 20, (void *)0); gl.VertexAttribPointer(1, 3, GL_BYTE, 1, 20, (void *)8); gl.VertexAttribPointer(2, 2, GL_HALF_FLOAT, 0, 20, (void *)12); gl.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)16);
        vert = calloc(h[1] + 1u, 48); for (k = 0; k < (int)h[1]; k++) { const s16 *q = (const s16 *)(v + (size_t)k * 20); const u8 *c = v + (size_t)k * 20; float *o = vert + (size_t)k * 12; for (i = 0; i < 3; i++) { o[i] = q[i] / 16384.0f; o[3 + i] = (s8)c[8 + i] / 127.0f; } o[9] = c[17] / 255.0f; o[10] = c[18] / 255.0f; }
    } else {
        gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, 48, (void *)0); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, 48, (void *)12); gl.VertexAttribPointer(2, 2, GL_FLOAT, 0, 48, (void *)24); gl.VertexAttribPointer(3, 4, GL_FLOAT, 0, 48, (void *)32);
        vert = malloc((size_t)h[1] * 48 + 4); memcpy(vert, v, (size_t)h[1] * 48);
    }
    for (i = 0; i < 4; i++) gl.EnableVertexAttribArray(i);
    find_perches(l, vert, h[1], ix); find_trunk(l, vert, h[1], ix); find_crown(l, vert, h[1], name); free(vert);
    for (i = 0; i < l->npic; i++) { l->pic[i] = leaf_picture(p, w[i], lv[i]); p += picture_size(w[i], lv[i]); }
    rt_log("trees: %s, %u triangles, read in %.0f ms\n", name, h[2] / 3, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
    free(file); l->state = 1; return 1;
bad:
    rt_log("trees: %s is damaged\n", name); free(file); return 0;
}

static int init(void) {
    static int done;
    if (done) return done > 0;
    done = -1;
    prog = glr_program(VS, FS, "tree"); sprog = glr_program(SVS, SFS, "tree shadow"); gprog = glr_program(GVS, GFS, "shadow on the ground"); dprog = glr_program(VS, DFS, "tree in the sun");
    if (!prog || !sprog || !gprog || !dprog) return 0;
    gl.GenFramebuffers(1, &mask_fbo);
    done = 1;
    return 1;
}

static void parts(look_t *l, GLint cut) {
    int i;
    gl.BindVertexArray(l->vao); gl.ActiveTexture(GL_TEXTURE0);
    for (i = 0; i < l->nparts; i++) {
        part_t *p = &l->part[i]; if (!(p->seasons >> season & 1)) continue;
        gl.Uniform1i(cut, p->cut); gl.BindTexture(GL_TEXTURE_2D, l->pic[p->pic]);
        gl.DrawElements(GL_TRIANGLES, p->count, GL_UNSIGNED_INT, (void *)(size_t)(p->first * 4));
    }
}

static look_t *look_of(const tree_t *t) { return &looks[t->kind == APPLE ? KINDS + season : t->kind]; }
static float slim(const tree_t *t) { return t->kind == APPLE ? 1 : t->wide / (look_of(t)->wide * t->s); }        /* how much wider than it grew */
static void make_mask(look_t *l, int layer) {
    float zero[4] = { 0, 0, 0, 0 }; int card = layer != APPLE && layer > 1 && layer != 6 && layer != 7;
    if (!masks) {
        gl.GenTextures(1, &masks); gl.BindTexture(GL_TEXTURE_2D_ARRAY, masks); gl.TexStorage3D(GL_TEXTURE_2D_ARRAY, 6, GL_R8, 512, 512, KINDS + 1);
        gl.TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl.TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    gl.BindFramebuffer(GL_FRAMEBUFFER, mask_fbo); gl.FramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, masks, 0, layer);
    gl.Viewport(0, 0, 512, 512); gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.Disable(GL_DEPTH_TEST); gl.ClearBufferfv(GL_COLOR, 0, zero);
    gl.UseProgram(sprog); gl.Uniform3f(gl.GetUniformLocation(sprog, "u_sun"), sun[0], sun[1], sun[2]); gl.Uniform2f(gl.GetUniformLocation(sprog, "u_turn"), layer == VINE ? 0 : card ? 0.7071f : 1, layer == VINE ? 1 : card ? 0.7071f : 0); gl.Uniform1f(gl.GetUniformLocation(sprog, "u_scale"), l->scale);
    parts(l, gl.GetUniformLocation(sprog, "u_cut"));
    gl.BindTexture(GL_TEXTURE_2D_ARRAY, masks); gl.GenerateMipmap(GL_TEXTURE_2D_ARRAY); gl.BindTexture(GL_TEXTURE_2D_ARRAY, 0);
    l->mask = 1;
}

int tree_ready(void) {
    int s = RD16(SEASON) & 3, i, n; static int test = -2;
    if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;     /* tests: another season's look */
    if (test >= 0) s = test;
    if (!gpu_gl || !port_trees || !area.n || (port_trees == 1 && !outdoors())) return 0;
    season = s;
    if (!init()) return 0;
    for (i = n = 0; i < area.n; i++) {
        look_t *l = look_of(&area.tree[i]); if (!load((int)(l - looks))) continue;
        if (l < looks + KINDS ? !l->mask : apple_mask != season) { make_mask(l, area.tree[i].kind); if (area.tree[i].kind == APPLE) apple_mask = season; }
        n++;
    }
    return n == area.n;
}

/* those nearest to him */
static int nearest(int *at) {
    float d[TREE_MAX], x = (float)(s32)RD32(0x80071B00), z = (float)(s32)RD32(0x80071B08); int i, j, n = 0;
    for (i = 0; i < area.n; i++) {
        if (area.tree[i].kind == HEDGE) continue;        /* too low for that */
        float e = hypotf(area.tree[i].x - x, area.tree[i].z - z);
        for (j = n; j > 0 && d[j - 1] > e; j--) if (j < TREE_MAX) { d[j] = d[j - 1]; at[j] = at[j - 1]; }
        if (j < TREE_MAX) { d[j] = e; at[j] = i; if (n < TREE_MAX) n++; }
    }
    return n;
}
void tree_shadow_uniforms(GLuint p) {
    float at[TREE_MAX][4], bend[TREE_MAX][3]; int i, who[TREE_MAX], n = nearest(who);
    for (i = 0; i < n; i++) { const tree_t *t = &area.tree[who[i]]; at[i][0] = t->x; at[i][1] = t->y; at[i][2] = t->z; at[i][3] = t->s; bend[i][0] = t->bend[0]; bend[i][1] = t->bend[1]; bend[i][2] = (float)t->kind; }
    if (n) { gl.Uniform4fv(gl.GetUniformLocation(p, "u_tree"), n, at[0]); gl.Uniform3fv(gl.GetUniformLocation(p, "u_treebend"), n, bend[0]); }
    gl.Uniform1i(gl.GetUniformLocation(p, "u_trees"), n); gl.Uniform3f(gl.GetUniformLocation(p, "u_sun"), sun[0], sun[1], sun[2]);
    gl.Uniform1f(gl.GetUniformLocation(p, "u_cloudy"), rain_ready() ? 1.0f : 0.0f);
    gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D_ARRAY, masks); gl.ActiveTexture(GL_TEXTURE0);
}

void tree_places(GLuint p) {       /* for the rain: where it is dry */
    float at[TREE_MAX][4]; int i, who[TREE_MAX], n = tree_ready() ? nearest(who) : 0;
    for (i = 0; i < n; i++) { const tree_t *t = &area.tree[who[i]]; at[i][0] = t->x; at[i][1] = t->y; at[i][2] = t->z; at[i][3] = t->kind == APPLE ? t->s : t->wide; }
    if (n) gl.Uniform4fv(gl.GetUniformLocation(p, "u_tree"), n, at[0]);
    gl.Uniform1i(gl.GetUniformLocation(p, "u_trees"), n);
}

static void camera(GLuint p, const view_t *v) {
    gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h);
}

float tree_reach(int i, float h, float ang) {        /* in tree heights; to that side of the world */
    const tree_t *t; const look_t *l; float f = h / 0.05f - 0.5f, x, z, y, w; int k = (int)floorf(f), j, m; if (i < 0 || i >= area.n || k < 0 || k > 22) return 0; t = &area.tree[i]; l = look_of(t); f -= k;
    x = cosf(ang) * t->turn[0] + sinf(ang) * t->turn[1]; z = sinf(ang) * t->turn[0] - cosf(ang) * t->turn[1]; y = atan2f(z, x * t->mirror) / 6.283186f * 16 + 16; j = (int)floorf(y); w = y - j; m = (j + 1) & 15; j &= 15;
    return ((l->crown[k][j] * (1 - w) + l->crown[k][m] * w) * (1 - f) + (l->crown[k + 1][j] * (1 - w) + l->crown[k + 1][m] * w) * f) * slim(t);
}
int tree_info(int i, float q[5]) { const tree_t *t = &area.tree[i]; if (i < 0 || i >= area.n) return -1; q[0] = t->x; q[1] = t->y; q[2] = t->z; q[3] = t->s; q[4] = t->kind == APPLE ? t->s * 0.95f : t->wide; return t->kind; }
int tree_trunk(int i, float up, float q[3]) {
    const tree_t *t = &area.tree[i]; const look_t *l; float f, w, x, z; int b, k; if (i < 0 || i >= area.n) return 0; l = look_of(t); if (l->trunks < 14) return 0;
    f = up / t->s / 0.025f; if (f < 0) f = 0; if (f > 12.99f) f = 12.99f; b = (int)f; f -= b; w = slim(t); x = (l->trunk[b][0] + (l->trunk[b + 1][0] - l->trunk[b][0]) * f) * w * t->mirror; z = (l->trunk[b][1] + (l->trunk[b + 1][1] - l->trunk[b][1]) * f) * w; k = 2;
    q[0] = t->x + (x * t->turn[0] - z * t->turn[1]) * t->s; q[1] = t->z + (x * t->turn[1] + z * t->turn[0]) * t->s; q[2] = (l->trunk[b][k] + (l->trunk[b + 1][k] - l->trunk[b][k]) * f) * w * t->s; return 1;
}
int tree_perches(void) { int i, n = 0; if (tree_ready()) for (i = 0; i < area.n; i++) n += look_of(&area.tree[i])->nperch; return n; }
void tree_perch(int i, float q[3]) {        /* what the shader does to that branch */
    int k = 0; const look_t *l; const tree_t *t; const float *o; float p[2], s, w, now = (vblank_count % 1000000) / 60.0f, ph, g, h, a, e, b[2], y;
    while (k < area.n - 1 && i >= look_of(&area.tree[k])->nperch) i -= look_of(&area.tree[k++])->nperch;
    t = &area.tree[k]; l = look_of(t); if (i >= l->nperch) i = 0;
    o = l->perch[i]; s = t->s; w = slim(t); y = o[1]; p[0] = o[0] * w * t->mirror * t->turn[0] - o[2] * w * t->turn[1]; p[1] = o[0] * w * t->mirror * t->turn[1] + o[2] * w * t->turn[0];
    ph = o[4] * 6.283f; g = wind_at(t->x + p[0] * s, t->z + p[1] * s); h = powf(y, 1.8f); a = g * (0.026f + 0.016f * sinf(now * 2.3f + ph)) * o[3]; e = g * 0.014f * sinf(now * 1.9f + ph * 1.7f) * o[3];
    b[0] = t->bend[0] * h + wind_dir[0] * a - wind_dir[1] * e; b[1] = t->bend[1] * h + wind_dir[1] * a + wind_dir[0] * e;
    q[0] = t->x + (p[0] + b[0]) * s; q[2] = t->z + (p[1] + b[1]) * s; q[1] = t->y - (y - (b[0] * b[0] + b[1] * b[1]) * 0.6f - o[3] * g * 0.007f * sinf(now * 2.9f + ph * 2.3f)) * s;
}
static struct { float p[3], much; u32 at; } rustle[6]; static int nrustle;
void tree_rustle(const float p[3], float much) { rustle[nrustle].at = vblank_count; memcpy(rustle[nrustle].p, p, 12); rustle[nrustle].much = much; nrustle = (nrustle + 1) % 6; }
static void rustles(GLuint p, const tree_t *t) {
    float r[6][4]; int i; for (i = 0; i < 6; i++) { float age = (vblank_count - rustle[i].at) / 60.0f; r[i][0] = (rustle[i].p[0] - t->x) / t->s; r[i][1] = (t->y - rustle[i].p[1]) / t->s; r[i][2] = (rustle[i].p[2] - t->z) / t->s; r[i][3] = age < 1.6f ? rustle[i].much * expf(-age * 3.2f) : 0; }
    gl.Uniform4fv(gl.GetUniformLocation(p, "u_rustle"), 6, r[0]);
}

/* a trunk is a spring: the wind pushes it over, and it swings back when the gust has passed */
void tree_swing(void) {
    static u32 last; u32 d = vblank_count - last; int i, k;
    last = vblank_count; if (d > 60) d = 60;
    for (; d; d--) for (i = 0; i < area.n; i++) {
        tree_t *t = &area.tree[i]; float g = d == 1 || t->push <= 0 ? wind_at(t->x, t->z) : t->push;
        t->push = g; if (t->kind == HEDGE || t->kind == VINE) continue;      /* these stand firm, only their leaves stir */
        for (k = 0; k < 2; k++) { t->speed[k] += ((wind_dir[k] * g * 0.040f - t->bend[k]) * 9.0f - t->speed[k] * 1.1f) / 60; t->bend[k] += t->speed[k] / 60; }
    }
}

void tree_shadows(const view_t *v) {
    tree_swing();
    gl.Viewport(0, 0, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s);
    gl.UseProgram(gprog); camera(gprog, v); tree_shadow_uniforms(gprog);
    gl.Uniform3f(gl.GetUniformLocation(gprog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    gl.BindVertexArray(look_of(&area.tree[0])->vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}

int (*tree_nosnow)(int tree, nosnow_t *q);
static void one(GLuint p, const tree_t *t) {
    gl.Uniform4f(gl.GetUniformLocation(p, "u_at"), t->x, t->y, t->z, t->s); gl.Uniform2f(gl.GetUniformLocation(p, "u_bend"), t->bend[0], t->bend[1]);
    gl.Uniform2f(gl.GetUniformLocation(p, "u_turn"), t->turn[0], t->turn[1]); gl.Uniform2f(gl.GetUniformLocation(p, "u_shape"), slim(t), t->mirror); gl.Uniform1f(gl.GetUniformLocation(p, "u_scale"), look_of(t)->scale);
}
void tree_sunpass(const float *m) {
    int i;
    gl.UseProgram(dprog); wind_uniforms(dprog); gl.Uniform1i(gl.GetUniformLocation(dprog, "u_sunpass"), 1); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m);
    for (i = 0; i < area.n; i++) {
        const tree_t *t = &area.tree[i]; float r = fmaxf(t->s, t->kind == APPLE ? 0 : t->wide * 0.6f) * 1.1f, y = t->y - t->s * 0.5f, a = hypotf(m[0], hypotf(m[1], m[2])) * r + 1;
        if (fabsf(m[0] * t->x + m[1] * y + m[2] * t->z + m[3]) > a || fabsf(m[4] * t->x + m[5] * y + m[6] * t->z + m[7]) > a) continue;
        one(dprog, t); rustles(dprog, t);
        parts(look_of(t), gl.GetUniformLocation(dprog, "u_cut"));
    }
}
void tree_lamppass(const float *at, float reach) {
    int i;
    gl.UseProgram(dprog); wind_uniforms(dprog); gl.Uniform1i(gl.GetUniformLocation(dprog, "u_sunpass"), 2); gl.Uniform3f(gl.GetUniformLocation(dprog, "u_lampat"), at[0], at[1], at[2]);
    for (i = 0; i < area.n; i++) {
        const tree_t *t = &area.tree[i]; if (hypotf(t->x - at[0], t->z - at[2]) > reach + t->s) continue;
        one(dprog, t); rustles(dprog, t); parts(look_of(t), gl.GetUniformLocation(dprog, "u_cut"));
    }
}
int tree_hides(u32 prim) { return hides_has(&hides, prim); }

int tree_near(float x, float z, float r) { int i; for (i = 0; i < area.n; i++) if (hypotf(area.tree[i].x - x, area.tree[i].z - z) < r) return 1; return 0; }
void tree_draw(const view_t *v) {
    int i, lit = sun_ready(); const float *sd = lit ? sun_dir : sun;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s);
    gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.Enable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    gl.UseProgram(prog); camera(prog, v);
    wind_uniforms(prog); gl.Uniform1f(gl.GetUniformLocation(prog, "u_cloudy"), rain_ready() ? 1.0f : 0.0f); gl.Uniform3f(gl.GetUniformLocation(prog, "u_sun"), sd[0], sd[1], sd[2]);
    { float a[3], b[3]; int k; for (k = 0; k < 3; k++) { a[k] = lit ? sun_lit[k] * sun_power : 1; b[k] = lit ? 0.86f + 0.14f * sun_power : 1; }
      gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), a[0], a[1], a[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_shady"), b[0], b[1], b[2]); }
    if (lit) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    gl.Uniform1i(gl.GetUniformLocation(prog, "u_sunpass"), 0); gl.Uniform1f(gl.GetUniformLocation(prog, "u_white"), snow_ready() ? 1.0f : 0.0f);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), -v->m[6], -v->m[7], -v->m[8]);
    gl.Uniform1i(gl.GetUniformLocation(prog, "u_people"), glr_nshadow);
    if (glr_nshadow) { gl.Uniform4fv(gl.GetUniformLocation(prog, "u_person"), glr_nshadow, glr_shadow[0]); gl.Uniform1fv(gl.GetUniformLocation(prog, "u_away"), glr_nshadow, glr_shadow_away); }
    for (i = 0; i < area.n; i++) {
        const tree_t *t = &area.tree[i]; float c[3], r = fmaxf(t->s * 0.95f, t->kind == APPLE ? 0 : t->wide * 0.75f); int k;
        for (k = 0; k < 3; k++) c[k] = v->m[k * 3] * t->x + v->m[k * 3 + 1] * (t->y - t->s * 0.5f) + v->m[k * 3 + 2] * t->z + v->t[k];
        if (c[2] < 50) continue;
        { float sx = v->ox + c[0] * v->h / c[2], sy = v->oy + c[1] * v->h / c[2], pad = r * v->h / fmaxf(c[2] - r, 50) + 4;
          if (sx + pad < v->x1 || sx - pad > v->x2 || sy + pad < v->y1 || sy - pad > v->y2) continue; }
        one(prog, t); rustles(prog, t);
        { nosnow_t q[TREE_BARE]; int n = snow_ready() && tree_nosnow ? tree_nosnow(i, q) : 0; gl.Uniform1i(gl.GetUniformLocation(prog, "u_bares"), n); if (n) gl.Uniform4fv(gl.GetUniformLocation(prog, "u_bare"), n * 2, q[0].a); }
        parts(look_of(t), gl.GetUniformLocation(prog, "u_cut"));
    }
    gl.Disable(GL_SAMPLE_ALPHA_TO_COVERAGE);
}

/* ------------------------------------------------ while the game draws */
static u32 checksum(u32 tmd) {
    u32 s = RD32(tmd + 8), i, ob = tmd + 12, n = s;
    if (n > 2000) return 0;
    for (i = 0; i < n; i++) s = s * 31 + RD32(ob + i * 28 + 4) + RD32(ob + i * 28 + 20) * 7 + RD32(ob + i * 28);
    return s;
}
static u32 sky_tmd;
void tree_area(u32 tmd) {
    u32 sum; sky_tmd = tmd;
    if (!gpu_gl || !port_trees || (port_trees == 1 && !outdoors())) return;
    sum = checksum(tmd);
    if (tmd != area.tmd || sum != area.sum) { area.tmd = tmd; area.sum = sum; area.tries = 0; area.n = hides.n = 0; if (!on_farm()) listed(tmd, sum); }
    if (on_farm() && !area.n && area.tries < 40) { area.tries++; find(tmd); if (hides.n) qsort(hides.e, (size_t)hides.n, sizeof *hides.e, by_object); }        /* the leaves' picture may arrive a little later */
}
/* which old trees are out: snow and shadows laid before that was known are laid again */
u32 tree_out(void) { return gpu_gl && port_trees ? (u32)hides.n * 8191u + (u32)area.n * 131u : 0; }
/* The sky above the summit is painted on a wall that is just wide enough for the old screen. In the
 * wide picture it goes on: what stands at one end of it is drawn again, behind it, at the other. */
#define SKY_WIDE 8499
static int sky_side(u32 of, u32 ob) {
    extern int glr_margin; gte_camera_t c; u32 p, vt; int i, n, base; float lo = 1e9f, hi = -1e9f, end[2] = { 654, 9156 }, at[2];
    if (!gpu_gl || !glr_margin || !sky_tmd || !((RD16(AREA_PLACE) == 15 && outdoors()) || RD32(AREA_MAP) == 233)) return 0;        /* the last: the summit at night, as he remembers it */
    base = (int)sky_tmd + 12; if (of != (u32)base || ob < of || ob >= of + 28 * RD32(sky_tmd + 8) || !(n = (int)RD32(ob + 20))) return 0;        /* people are models of their own */
    p = (u32)base + RD32(ob + 16); if ((RD8(p + 3) & 0xED) != 0x2D || RD16(p + 6) != 14100) return 0;
    for (vt = (u32)base + RD32(ob), i = 0; i < (int)RD32(ob + 4); i++) { float x = ((s16)RD16(vt + i * 8) + (s16)RD16(vt + i * 8 + 4)) * 0.70711f; lo = fminf(lo, x); hi = fmaxf(hi, x); }
    gte_camera(&c); if (c.t[2] < 1000) return 0;
    for (i = 0; i < 2; i++) { float x = -end[i] * 0.70711f, z = 17400; at[i] = c.ofx + (x * (c.r[0][0] + c.r[0][2]) + c.t[0]) * c.h / z; }
    if (at[0] < 330 + glr_margin && lo < -9156 + 2300) return 1;        /* the right end is in the picture */
    if (at[1] > -10 - glr_margin && hi > -654 - 2300) return -1;
    return 0;
}
int area_drawn(void);
void f_8001c37c_orig(void);
/* a thing beside the area's own model: as flat as a door? */
static int door(u32 base, u32 ob) {
    u32 vt = base + RD32(ob); int n = (int)RD32(ob + 4), i, k, d[3], t; s16 lo[3] = { 32767, 32767, 32767 }, hi[3] = { -32768, -32768, -32768 };
    if (n < 3 || n > 4096) return 0;
    for (i = 0; i < n; i++) for (k = 0; k < 3; k++) { s16 v = (s16)RD16(vt + i * 8 + k * 2); if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; }
    for (k = 0; k < 3; k++) d[k] = hi[k] - lo[k];
    t = d[0] < d[1] ? d[0] : d[1]; if (d[2] < t) t = d[2];
    { static int log_ = -1; if (log_ < 0) log_ = getenv("HMBTN_DOORLOG") != 0; if (log_ && vblank_count % 200 < 2) rt_log("thing: %08x %d corners, %d x %d x %d%s\n", ob, n, d[0], d[1], d[2], d[1] > 200 && t * 6 < d[1] ? ", a door" : ""); }
    return d[1] > 200 && t * 6 < d[1];
}
void tree_model_object(void) {      /* the game draws one object of the area: without its trees */
    u32 ob = A1, a0 = A0, a2 = A2, a3 = A3; int side = sky_side(A0, ob);
    hides_object(&hides, ob, 0, hides.n && tree_ready()); water_object(ob, 0); lumber_object(ob, 0); smoke_object(ob, 0); hearth_object(ob, 0); bonfire_object(ob, 0); snow_object(ob, 0); ship_object(ob, 0); gte_model = area_drawn() ? 1 : door(A0, A1) ? 2 : 3; f_8001c37c_orig(); gte_model = 0; ship_object(ob, 1); snow_object(ob, 1); bonfire_object(ob, 1); hearth_object(ob, 1); smoke_object(ob, 1); lumber_object(ob, 1); water_object(ob, 1); hides_object(&hides, ob, 1, 1);
    if (side) { A0 = a0; A1 = ob; A2 = a2; A3 = a3; gte_move(side * SKY_WIDE, 0, 64); gte_model = area_drawn() ? 1 : door(A0, A1) ? 2 : 3; f_8001c37c_orig(); gte_model = 0; gte_move(-side * SKY_WIDE, 0, -64); }
}
