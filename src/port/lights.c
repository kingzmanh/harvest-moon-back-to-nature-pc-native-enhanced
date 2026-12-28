/* Lights at night. The game only makes the whole picture darker in the evening: it takes
 * the same bit of colour away everywhere. Here that is done by us, and what lies in the light
 * of a street lamp or a window keeps its colours: the light comes from a place, gets weaker
 * with the distance, falls on what faces it, and everybody and everything throws a shadow
 * away from it. The lamps are found in the area's model by their shape, the windows are listed
 * in night_spots.h. Each lamp and each window has its own hours.
 * On the evening of the bonfire the fire on Rose Square is one more light, low above the ground:
 * it sways and flickers, and the shadows of all who stand around it point away from it. */
#include <math.h>
#include "amount.h"
#include <stdio.h>
#include <string.h>
#include "lights.h"
#include "hide.h"
#include "sun.h"
#include "flats.h"
#include "rain.h"
#include "fog.h"
#include "night_spots.h"

int port_lights = 1;
#define WEATHER 0x8007AD00u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define TINT    0x8007AF80u         /* red, green, blue that the game takes away, in 1/4096 */
#define FILL    0x8005E930u         /* its two packets for that, one for each half of the picture */
#define LAMPS   8
#define PANES   24
#define TILE    1024                /* what one lamp sees, straight down */
#define REACH   2700.0f
#define BLAZE_Y -430.0f
#define BLAZE_REACH 4600.0f

typedef struct { float x, y, z, own, level, warm; int on; u32 since; } lamp_t;
typedef struct { const window_t *w; float c[3], side[2], half[2], own, level; int on; } pane_t;
static lamp_t lamp[LAMPS]; static pane_t pane[PANES]; static int nlamp, npane, fresh, begun;
static struct { u32 tmd, sum, map; } area;
static view_t seen; static int due, W, H;
static GLuint prog, mprog, vao, cvao, cvbo, atlas, afbo, dfbo, t_dep, cfbo, t_col, bfbo, t_day;
static float dark[3];
static struct { int here; float at[3], level; } blaze; static GLuint bprog, bmap, bzfbo;      /* the bonfire; what it sees to its four sides */

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float dice(int a, int b, int c) { u32 h = (u32)a * 374761393u + (u32)b * 668265263u + (u32)c * 2246822519u; h = (h ^ h >> 13) * 1274126177u; h ^= h >> 16; h *= 0x85EBCA6Bu; return ((h ^ h >> 13) & 0xFFFF) / 65535.0f; }

/* the kinds of windows: the glass on the picture, how bright */
static const struct { float box[4], bright; } KIND[] = {
    [W_SHUTTER] = { { 1.2f, 6, 30, 28.5f }, 1 }, [W_DORMER] = { { 6.5f, 0, 25.5f, 15 }, 0.9f }, [W_GABLE] = { { 5.5f, 7.5f, 25, 19 }, 0.9f }, [W_BROWN] = { { 4, 4, 36, 24 }, 1 },
    [W_BARN] = { { 0.5f, 3, 21.5f, 19.3f }, 0.55f }, [W_WHITE] = { { 0, 2.5f, 21.5f, 23 }, 0.6f }, [W_STALL] = { { 0, 3, 16, 13 }, 0.45f }, [W_LATTICE] = { { 31, 35, 65, 63 }, 0.5f },
    [W_STAINED] = { { 0, 0, 44, 77 }, 0.8f }, [W_CABIN] = { { 6.5f, 3, 45, 36 }, 1 } };

static hides_t flat_fire;
/* ------------------------------------------------------------ what there is */
void lights_area(u32 tmd, u32 sum) {
    static const u8 F[8][4] = { { 3, 0, 8, 16 }, { 3, 4, 20, 28 }, { 4, 0, 8, 16 }, { 4, 4, 24, 32 }, { 3, 0, 16, 24 }, { 3, 4, 28, 36 }, { 4, 0, 20, 28 }, { 4, 4, 36, 44 } };
    u32 base = tmd + 12, map = RD32(AREA_MAP); int nobj = (int)RD32(tmd + 8), o, i, k;
    if (area.tmd == tmd && area.sum == sum && area.map == map) return;
    area.tmd = tmd; area.sum = sum; area.map = map; nlamp = npane = 0; flat_fire.n = 0; fresh = 1; begun = 0;
    if (nobj <= 0 || nobj > 2000) return;
    for (o = 0; o < nobj; o++) {
        u32 ob = base + (u32)o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), nv = (int)RD32(ob + 4);
        for (i = 0; i < np && i < 20000; i++) {         /* the glass of a lamp is a small upright square around its post */
            u32 mode = RD32(p) >> 24; const u8 *f; int lo[3] = { 99999, 99999, 99999 }, hi[3] = { -99999, -99999, -99999 }, q, j; float x, z;
            if ((mode & 0xE0) != 0x20) break;
            f = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2];
            for (k = 0; k < f[0]; k++) { int vi = RD16(p + f[2] + k * 2); for (j = 0; j < 3; j++) { q = (s16)RD16(vt + (vi < nv ? vi : 0) * 8 + j * 2); if (q < lo[j]) lo[j] = q; if (q > hi[j]) hi[j] = q; } }
            if (BONFIRE_MAP(map) && lo[1] == -1068 && hi[1] == -144 && lo[0] == -148 && hi[0] == 508) hides_add(&flat_fire, ob, p, f[2], f[0]);
            p += f[3];
            if (lo[1] != -1044 || hi[1] != -976 || hi[0] - lo[0] != 48 || hi[2] - lo[2] != 48) continue;
            x = (lo[0] + hi[0]) / 2.0f; z = (lo[2] + hi[2]) / 2.0f;
            for (k = 0; k < nlamp; k++) if (fabsf(lamp[k].x - x) < 90 && fabsf(lamp[k].z - z) < 90) break;
            if (k == nlamp) { if (nlamp == LAMPS) continue; memset(&lamp[nlamp], 0, sizeof lamp[0]); lamp[nlamp].x = x; lamp[nlamp].z = z; lamp[nlamp].warm = 0; nlamp++; }
            else { lamp_t *l = &lamp[k]; if (!l->warm) { l->x = (l->x + x) / 2; l->z = (l->z + z) / 2; if (fabsf(l->x - x) > 20 && fabsf(l->z - z) > 20) l->warm = 1; } }        /* two faces across from each other: the middle */
        }
    }
    for (i = 0; i < nlamp; i++) { lamp[i].y = -1010; lamp[i].own = dice((int)lamp[i].x, (int)lamp[i].z, 7); }
    for (i = 0; i < (int)(sizeof windows / sizeof windows[0]); i++) if (windows[i].map == (int)map && npane < PANES) {
        const window_t *w = &windows[i]; pane_t *p = &pane[npane++]; const float *b = KIND[w->kind].box; float al = hypotf(w->a[0], w->a[2]), g, u, d; memset(p, 0, sizeof *p); p->w = w;
        p->side[0] = w->a[0] / al; p->side[1] = w->a[2] / al; g = w->b[1];        /* across and down on the wall; it stands upright */
        u = ((b[0] + b[2]) / 2 - w->a[3]) / al; d = w->n[3];
        p->c[0] = p->side[0] * u + w->n[0] * d; p->c[2] = p->side[1] * u + w->n[2] * d; p->c[1] = ((b[1] + b[3]) / 2 - w->b[3]) / g;
        p->half[0] = (b[2] - b[0]) / 2 / al; p->half[1] = (b[3] - b[1]) / 2 / g; p->own = dice((int)p->c[0], (int)p->c[2], (int)p->c[1] + 3);
    }
    rt_log("lights: map %u, %d street lamps, %d windows\n", map, nlamp, npane);
}

/* ------------------------------------------------------------ when they burn */
static int window_on(const pane_t *p, float t) {
    float to = 1290 + 150 * p->own; int k = p->w->kind; if (t < 300) t += 1440;
    if (k == W_BARN || k == W_WHITE || k == W_STALL || k == W_LATTICE) to = 1215 + 45 * p->own; else if (k == W_STAINED) to = 1320; else if (k == W_BROWN && on_farm()) to = 1560;
    return (t >= 1005 + 45 * dice((int)(p->own * 9999), 3, 1) && t < to) || (t < 390 && t >= 300 + 40 * p->own && p->own < 0.6f);
}
static float step(void) {
    static u32 last; static int fixed = -2; float t, dt = (vblank_count - last > 60 ? 60 : vblank_count - last) / 60.0f, most = 0; int i;
    if (fixed == -2) fixed = getenv("HMBTN_LIGHTTIME") ? atoi(getenv("HMBTN_LIGHTTIME")) : -1;       /* tests: the lights of that minute */
    t = fixed >= 0 ? (float)fixed : (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)); last = vblank_count;
    for (i = 0; i < nlamp; i++) {
        lamp_t *l = &lamp[i]; int on = t >= 1000 + 24 * l->own || t < 300 + 30 * l->own; float k, a;
        if (on != l->on) { l->on = on; l->since = begun ? vblank_count : 0; }
        a = l->since ? (vblank_count - l->since) / 60.0f : 99; k = on ? smooth(0, 1.6f, a) : 1 - smooth(0, 0.5f, a);
        if (on && a < 1.1f) k = fmaxf(k, 0.6f) * (sinf(a * 47 + l->own * 9) + sinf(a * 31) > 0.2f ? 1 : 0.12f);        /* it flickers when it starts */
        l->level = k * (1 + 0.012f * sinf(vblank_count * 0.031f + l->own * 40)); most = fmaxf(most, l->level);
    }
    for (i = 0; i < npane; i++) {
        pane_t *p = &pane[i]; p->on = window_on(p, t); p->level = !begun ? (float)p->on : p->level + (p->on - p->level) * fminf(1, dt * 7); if (p->level < 0.004f) p->level = 0; most = fmaxf(most, p->level);
    }
    begun = 1; blaze.here = BONFIRE_MAP(area.map);
    if (blaze.here) {       /* flames: slow swaying, quick flicker */
        float a = (vblank_count % 1000000) / 60.0f;
        blaze.at[0] = 34 * sinf(a * 2.3f) + 20 * sinf(a * 5.1f + 1); blaze.at[1] = BLAZE_Y + 26 * sinf(a * 3.7f + 2) + 14 * sinf(a * 8.3f); blaze.at[2] = 34 * sinf(a * 1.9f + 4) + 20 * sinf(a * 6.1f + 3);
        blaze.level = 1 + 0.07f * sinf(a * 7.9f) + 0.05f * sinf(a * 13.7f + 1) + 0.06f * sinf(a * 3.1f + 2); most = fmaxf(most, 1);
    }
    return most;
}

/* ------------------------------------------------------------ drawing */
static const char *MVS =         /* what a lamp sees, looking straight down: distances below it */
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec2 uv; layout(location=2) in uint page; uniform vec3 u_lamp; out vec2 f_uv; out vec3 f_at; flat out uint f_page;\n"
"void main() { vec3 v = pos - u_lamp; f_uv = uv; f_page = page; f_at = v; gl_Position = vec4(v.x / 2.75, v.z / 2.75, v.y - 20.0, v.y); }\n";
static const char *MFS =
"#version 450 core\n"
"in vec2 f_uv; in vec3 f_at; flat in uint f_page; layout(binding=0) uniform usampler2D vram;\n"
"uint word(uint x, uint y) { return texelFetch(vram, ivec2(x & 1023u, y & 1023u), 0).r; }\n"
"void main() {\n"
"  if (dot(f_at.xz, f_at.xz) < 5200.0) discard;\n"          /* its own post */
"  if (f_page == 0xFFFFFFFFu) return;\n"
"  if ((f_page >> 12 & 15u) > uint[16](0u, 8u, 2u, 10u, 12u, 4u, 14u, 6u, 3u, 11u, 1u, 9u, 15u, 7u, 13u, 5u)[(uint(gl_FragCoord.x) & 3u) + (uint(gl_FragCoord.y) & 3u) * 4u]) discard;\n"
"  uvec2 t = uvec2(clamp(f_uv, 0.0, 255.0)); uint x = (f_page & 15u) * 64u, y = (f_page >> 4 & 1u) * 256u + (f_page >> 11 & 1u) * 512u + t.y, dep = f_page >> 7 & 3u, cx = (f_page >> 16 & 63u) * 16u, cy = f_page >> 22, c;\n"
"  if (dep == 0u) c = word(cx + (word(x + (t.x >> 2), y) >> ((t.x & 3u) * 4u) & 15u), cy);\n"
"  else if (dep == 1u) c = word(cx + (word(x + (t.x >> 1), y) >> ((t.x & 1u) * 8u) & 255u), cy);\n"
"  else c = word(x + t.x, y);\n"
"  if (c == 0u) discard;\n"
"}\n";
static const char *BVS =         /* what the bonfire sees to one side: a quarter of the way round, a little up and far down */
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec2 uv; layout(location=2) in uint page; uniform vec3 u_lamp; uniform vec2 u_way; out vec2 f_uv; out vec3 f_at; flat out uint f_page;\n"
"void main() { vec3 v = pos - u_lamp; float d = dot(v.xz, u_way); f_uv = uv; f_page = page; f_at = v * 0.28; gl_Position = vec4(dot(v.xz, vec2(-u_way.y, u_way.x)), (v.y - 0.5 * d) / 1.1, d - 60.0, d);\n"
"  if (abs(pos.x - pos.z - 360.0) < 1.0 && abs(pos.x - 180.0) < 330.0 && (pos.y < -1000.0 || abs(pos.y + 144.0) < 1.0)) gl_Position = vec4(0.0, 0.0, 2.0, 1.0); }\n";
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *FS1 =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; layout(binding=3) uniform sampler2D u_day; layout(binding=4) uniform sampler2D u_atlas; layout(binding=5) uniform sampler2D u_height; layout(binding=6) uniform sampler2D u_kind; uniform vec4 u_map;\n"
"uniform mat3 u_r, u_back; uniform vec3 u_t, u_p, u_org, u_take; uniform vec4 u_rain; uniform vec4 u_air;\n"       /* u_air: how much the air scatters, how dark it is, puddles, snow */
"uniform vec4 u_lamp[8]; uniform int u_lamps, u_lampcards; uniform vec4 u_pn[24], u_pa[24], u_pb[24], u_pc[24], u_ps[24], u_pe[24]; uniform int u_panes; out vec4 o;\n"    /* a window: wall, picture across, picture down, middle + how bright, across x z + half sizes, colour + kind */
"uniform vec4 u_beam;\n"       /* towards the moon; how much of its shadows a lamp takes away */
"layout(binding=10) uniform sampler2D u_around; uniform vec4 u_blaze;\n"
"const vec3 LAMP = vec3(1.00, 0.74, 0.40), FIRE = vec3(1.00, 0.66, 0.32);\n";
static const char *FS2 =
"vec3 seen(ivec2 px, float z) { vec2 s = (vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy; return vec3(s * z / u_p.z, z); }\n"
"float away(ivec2 px) { float d = texelFetch(u_depth, clamp(px, ivec2(0), textureSize(u_depth, 0) - 1), 0).r; return d > 0.0 ? 4.0 / d : 1e6; }\n"
"float box(vec2 p, vec4 b, float e) { vec2 a = smoothstep(b.xy - e, b.xy + e, p) * (1.0 - smoothstep(b.zw - e, b.zw + e, p)); return a.x * a.y; }\n"
/* the glass of a window; t: the place on its picture, was: the game's own picture there */
"float glass(int kind, vec2 t, vec3 was, float e) {\n"
"  float l = dot(was, vec3(0.3, 0.59, 0.11));\n"
"  if (kind == 0) return max(box(t, vec4(1.4, 6.0, 13.6, 28.4), e), box(t, vec4(18.0, 6.0, 29.8, 28.4), e)) * (1.0 - 0.75 * box(t, vec4(0.0, 24.2, 31.0, 25.3), e));\n"
"  if (kind == 1) return max(box(t, vec4(6.8, -1.0, 14.6, 15.0), e), box(t, vec4(17.2, -1.0, 25.4, 15.0), e));\n"
"  if (kind == 2) return max(box(t, vec4(5.6, 7.8, 13.6, 30.0), e), box(t, vec4(17.4, 7.8, 24.8, 30.0), e));\n"
"  if (kind == 3) return max(max(box(t, vec4(4.0, 4.4, 18.0, 12.0), e), box(t, vec4(22.0, 4.4, 35.6, 12.0), e)), max(box(t, vec4(4.0, 16.0, 18.0, 23.8), e), box(t, vec4(22.0, 16.0, 35.6, 23.8), e)));\n"
"  if (kind == 4) return box(t, vec4(0.0, 3.2, 21.2, 19.0), e);\n"
"  if (kind == 5) return max(max(box(t, vec4(-1.0, 2.6, 7.0, 10.0), e), box(t, vec4(14.0, 2.6, 21.6, 10.0), e)), max(box(t, vec4(-1.0, 14.6, 7.0, 24.0), e), box(t, vec4(14.0, 14.6, 21.6, 24.0), e)));\n"
"  if (kind == 6) return box(t, vec4(0.0, 3.2, 16.0, 13.0), e);\n"
"  if (kind == 7) return box(t, vec4(32.0, 36.0, 64.6, 62.5), 0.4) * (1.0 - smoothstep(0.16, 0.30, l));\n"
"  if (kind == 8) return smoothstep(0.22, 0.42, l) * box(t, vec4(2.2, 3.0, 43.0, 80.0), 0.8) * (1.0 - smoothstep(18.0, 20.5, length(vec2(t.x - 22.5, min(t.y - 23.0, 0.0)))));\n"
"  return max(max(box(t, vec4(6.8, 3.2, 23.0, 18.6), e), box(t, vec4(27.0, 3.2, 46.0, 18.6), e)), max(box(t, vec4(6.8, 22.4, 23.0, 35.6), e), box(t, vec4(27.0, 22.4, 46.0, 35.6), e)));\n"
"}\n"
/* the room behind it: a lamp somewhere above, curtains at the sides, darker below */
"vec3 room(int i, vec2 t, vec3 was) {\n"
"  int kind = int(u_pe[i].w); vec2 q = vec2(dot(vec3(u_pa[i].xyz), u_pc[i].xyz) + u_pa[i].w, dot(u_pb[i].xyz, u_pc[i].xyz) + u_pb[i].w), h = vec2(length(u_pa[i].xyz), length(u_pb[i].xyz)) * u_ps[i].zw, f = (t - q) / max(h, 0.1);\n"
"  if (kind == 8) { vec3 g = clamp(mix(vec3(dot(was, vec3(0.3, 0.59, 0.11))), was, 1.9), 0.0, 1.0); return g * (0.35 + 0.75 * g) * vec3(1.12, 1.0, 0.86); }\n"
"  float l = dot(was, vec3(0.3, 0.59, 0.11)), lamp = exp(-dot(f - vec2(0.15, -0.35), f - vec2(0.15, -0.35)) * 0.9), cloth = smoothstep(0.62, 0.95, abs(f.x)) * (0.75 + 0.25 * sin(f.x * 40.0));\n"
"  vec3 c = u_pe[i].rgb * (0.62 + 0.62 * lamp + 0.55 * (l - 0.45)) * mix(vec3(1.0), vec3(0.72, 0.58, 0.46), cloth * (kind < 4 ? 0.8 : 0.0));\n"
"  return c + vec3(0.30, 0.26, 0.16) * lamp * lamp;\n"
"}\n"
/* 1 it shines there, 0 something stands between */
"float reaches(int i, vec3 w, float turn) {\n"
"  vec3 v = w - u_lamp[i].xyz; if (v.y < 60.0) return 1.0;\n"
"  vec2 q = v.xz / (v.y * 2.75); float rim = max(abs(q.x), abs(q.y)); if (rim > 0.975) return 1.0;\n"
"  vec2 at = q * 0.5 + 0.5, s = vec2(0.25); float lit = 0.0, sum = 0.0, there = v.y * 0.994 - 5.0;\n"
"  for (int k = 0; k < 14; k++) {\n"
"    float a = float(k) * 2.399963 + turn, r = sqrt((float(k) + 0.5) / 14.0) * 2.6 / 1024.0; vec2 e = clamp(at + vec2(cos(a), sin(a)) * r, 0.001, 0.999);\n"
"    float d = textureLod(u_atlas, (e + vec2(i & 3, i >> 2)) * s, 0.0).r, c = u_lampcards > 0 ? textureLod(u_atlas, (e + vec2(i & 3, (i >> 2) + 2)) * s, 0.0).r : 1.0; d = min(d, c);\n"
"    sum += d >= 1.0 || 20.0 / (1.0 - d) > there ? 1.0 : 0.0;\n"
"  }\n"
"  return mix(sum / 14.0, 1.0, smoothstep(0.90, 0.975, rim));\n"
"}\n"
/* the same for the bonfire; the flames are wide, so a shadow gets softer the further it falls */
"float around(vec3 w, float turn) {\n"
"  vec3 v = w - u_blaze.xyz; int k = abs(v.x) > abs(v.z) ? (v.x > 0.0 ? 0 : 2) : (v.z > 0.0 ? 1 : 3); vec2 way = k == 0 ? vec2(1.0, 0.0) : k == 1 ? vec2(0.0, 1.0) : k == 2 ? vec2(-1.0, 0.0) : vec2(0.0, -1.0);\n"
"  float d = dot(v.xz, way), there = d * 0.99 - 8.0; vec2 q = vec2(dot(v.xz, vec2(-way.y, way.x)), (v.y - 0.5 * d) / 1.1) / max(d, 1.0); if (d < 150.0 || abs(q.y) > 0.98) return 1.0;\n"
"  vec2 at = q * 0.5 + 0.5; float near_ = 0.0, n = 0.0, lit = 0.0;\n"
"  for (int i = 0; i < 10; i++) { float a = float(i) * 2.399963 + turn, r = sqrt((float(i) + 0.5) / 10.0) * 45.0 / d; vec2 e = clamp(at + vec2(cos(a), sin(a)) * r, 0.001, 0.999); float z = textureLod(u_around, vec2((e.x + float(k)) * 0.25, e.y), 0.0).r; if (z < 1.0) { z = 60.0 / (1.0 - z); if (z < there) { near_ += z; n += 1.0; } } }\n"
"  if (n < 0.5) return 1.0; near_ /= n; float wide = clamp(48.0 * (d - near_) / near_, 5.0, 130.0) * 0.5 / d;\n"
"  for (int i = 0; i < 18; i++) { float a = float(i) * 2.399963 + turn, r = sqrt((float(i) + 0.5) / 18.0) * wide; vec2 e = clamp(at + vec2(cos(a), sin(a)) * r, 0.001, 0.999); float z = textureLod(u_around, vec2((e.x + float(k)) * 0.25, e.y), 0.0).r; lit += z >= 1.0 || 60.0 / (1.0 - z) > there ? 1.0 : 0.0; }\n"
"  return lit / 18.0;\n"
"}\n";
static const char *FS3 =
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); vec4 p = texelFetch(u_color, px - ivec2(u_org.xy), 0); px -= ivec2(u_org.xy); vec3 now = p.rgb, was = texelFetch(u_day, px, 0).rgb, c = max(now - u_take, 0.0); float z = away(px);\n"
"  vec3 at = seen(px, min(z, 60000.0)), eye = -u_back * u_t, w = u_back * (at - u_t), ray = normalize(w - eye); float far = length(w - eye), turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;\n"
"  float zl = away(px - ivec2(1, 0)), zr = away(px + ivec2(1, 0)), zu = away(px - ivec2(0, 1)), zd = away(px + ivec2(0, 1)), zl2 = away(px - ivec2(2, 0)), zr2 = away(px + ivec2(2, 0)), zu2 = away(px - ivec2(0, 2)), zd2 = away(px + ivec2(0, 2));\n"
"  vec4 off = abs(2.0 / vec4(zl, zr, zu, zd) - 1.0 / vec4(zl2, zr2, zu2, zd2) - 1.0 / z) * z * z;\n"
"  vec3 dx = off.y < off.x ? seen(px + ivec2(1, 0), zr) - at : at - seen(px - ivec2(1, 0), zl), dy = off.w < off.z ? seen(px + ivec2(0, 1), zd) - at : at - seen(px - ivec2(0, 1), zu);\n"
"  vec3 n = cross(dy, dx); n = dot(n, n) > 0.0 ? normalize(n) : vec3(0.0, 0.0, -1.0); if (dot(n, at) > 0.0) n = -n; n = transpose(u_r) * n;\n"
"  float card = zl == z && zr == z && zu == z && zd == z ? 1.0 : 0.0, rough = max(card, smoothstep(3.0, 16.0, max(min(off.x, off.y), min(off.z, off.w))));\n"      /* a flat picture; leaves and grass: no surface to speak of */
"  vec3 light = vec3(0.0), glow = vec3(0.0), self = vec3(0.0), shine = vec3(0.0); float own = 0.0;\n"
/* water on the ground */
"  float pool = 0.0, wet = 0.0; vec3 R = vec3(0.0);\n"
"  if (u_air.z > 0.0 && z < 5e4) { vec2 uv = (w.xz - u_map.xy) * u_map.zw; if (n.y < -0.8 && all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0))) && abs(textureLod(u_height, uv, 0.0).r - w.y) < 9.0) {\n"
"    float bare = smoothstep(0.72, 1.0, textureLod(u_kind, uv, 0.0).r); wet = 0.35 + 0.65 * bare; if (bare > 0.0) pool = smoothstep(0.0, 0.05, full(w.xz) - (1.0 - bare) * 0.8 - u_air.z);\n"
"    vec2 g = 0.009 * vec2(sin(dot(w.xz, vec2(0.071, 0.043)) - u_rain.z * 5.1), sin(dot(w.xz, vec2(-0.037, 0.083)) - u_rain.z * 4.3)) + 0.030 * (vec2(bump(w.xz / 24.0 + u_rain.z * 2.2), bump(w.xz / 24.0 + 40.0 - u_rain.z * 2.2)) - 0.5);\n"
"    R = normalize(reflect(ray, normalize(vec3(g.x, -1.0, g.y)))); } }\n"
"  for (int i = 0; i < u_lamps; i++) {\n"
"    float k = u_lamp[i].w; if (k <= 0.0) continue; vec3 l = u_lamp[i].xyz - w; float d = length(l);\n"
/* the glass itself */
"    if (d < 90.0 && w.y > u_lamp[i].y - 38.0 && w.y < u_lamp[i].y + 38.0 && dot(l.xz, l.xz) < 3600.0) { float up = abs(w.y - u_lamp[i].y) / 36.0; self += k * mix(vec3(1.35, 1.16, 0.80), vec3(1.10, 0.78, 0.42), up * up); own = max(own, k); }\n"
"    else if (d < 2700.0) {\n"
"      l /= d; float hood = 1.0 - smoothstep(0.10, 0.42, l.y), face = mix(max(dot(n, l), 0.0), card > 0.5 ? 0.80 : 0.62, rough), fade = 1.0 - smoothstep(1150.0, 2500.0, d);\n"
"      float a = 1.55e6 / (d * d + 1.5e5) * fade * hood * face * k; if (a > 0.003) { a *= reaches(i, w + (card > 0.5 ? l * 60.0 : n * 7.0), turn); light += LAMP * a; }\n"
"    }\n"
/* the air around it: light that is scattered towards who looks, along the way to what is behind */
"    vec3 q = u_lamp[i].xyz - eye; float b = dot(q, ray), h = sqrt(max(dot(q, q) - b * b, 1.0)); if (b > 0.0 && h < 1500.0) {\n"
"      float s = (atan((far - b) / h) + 1.5708) / h, hide = smoothstep(-70.0, 40.0, far - b); glow += LAMP * k * (u_air.x * 60.0 * s * (1.0 - smoothstep(500.0, 1500.0, h)) + hide * (0.42 * exp(-h * h / 5200.0) + 0.17 * exp(-h / 130.0))); }\n"
"    if (wet > 0.0) { vec3 m = u_lamp[i].xyz - w; float t = dot(m, R); if (t > 0.0) { vec3 e = m - R * t; vec3 side = normalize(vec3(-m.z, 0.0, m.x)); float x = dot(e, side), y = length(e - side * x);\n"
"      shine += k * LAMP * (pool * 1.15 * exp(-x * x / 5200.0 - y * y / 52000.0) + (1.0 - pool) * wet * 0.46 * exp(-x * x / 30000.0 - y * y / 260000.0)); } }\n"
"  }\n"
"  if (u_blaze.w > 0.0) {\n"
"    vec3 l = u_blaze.xyz - w; float d = length(l), k = u_blaze.w; l /= d; vec2 look = normalize(ray.xz);\n"
"    float face = card > 0.5 ? mix(0.42, 1.0, smoothstep(-0.75, 0.55, -dot(normalize(l.xz), look))) : mix((dot(n, l) * 0.8 + 0.2) * smoothstep(0.0, 0.07, dot(n, l)), 0.55, rough);\n"       /* who has the fire behind him shows his dark side */
"    float a = 2.7e6 / (d * d + 3.0e5) * (1.0 - smoothstep(2600.0, 4600.0, d)) * k; if (a > 0.003) { if (face > 0.0) face *= around(w + (card > 0.5 ? l * min(340.0, d * 0.4) : n * 12.0), turn); light += FIRE * a * (0.09 * (1.0 - card) * (1.0 - smoothstep(0.0, 0.07, dot(n, l))) + face); }\n"
"    vec3 q = u_blaze.xyz - eye; float b = dot(q, ray), h = sqrt(max(dot(q, q) - b * b, 1.0)); if (b > 0.0) glow += FIRE * k * (0.05 + u_air.x) * 1.3 * exp(-h / 420.0) * smoothstep(-300.0, 100.0, far - b);\n"
"  }\n"
"  for (int i = 0; i < u_panes; i++) {\n"
"    float k = u_pc[i].w; if (k <= 0.0) continue; vec3 v = w - u_pc[i].xyz, wall = u_pn[i].xyz, side = vec3(u_ps[i].x, 0.0, u_ps[i].y); float s = dot(v, wall); vec2 h = u_ps[i].zw, q = vec2(dot(v, side), v.y); vec3 tone = u_pe[i].rgb;\n"
"    if (abs(s) < 9.0 && all(lessThan(abs(q), h + 60.0))) {\n"
"      vec2 t = vec2(dot(u_pa[i].xyz, w) + u_pa[i].w, dot(u_pb[i].xyz, w) + u_pb[i].w); float e = clamp(0.6 * z / u_p.z / u_org.z * length(u_pa[i].xyz), 0.12, 0.8), m = rough > 0.5 ? 0.0 : glass(int(u_pe[i].w), t, was, e) * step(abs(q.x), h.x + 4.0) * step(abs(q.y), h.y + 4.0);\n"
"      if (m > 0.0) { self = mix(self, room(i, t, was) * min(k * 1.25, 1.12), m * min(k * 3.0, 1.0)); own = max(own, m * min(k * 3.0, 1.0)); }\n"
"      vec2 g = max(abs(q) - h, 0.0); light += tone * k * 0.55 * exp(-length(g) / 26.0) * (1.0 - m);\n"
"    }\n"
"    if (s > 2.0 && s < 1700.0 && dot(v, v) < 3.6e6) {\n"
"      vec3 from = u_pc[i].xyz - wall * 240.0 - vec3(0.0, 190.0, 0.0), to = w - from; float f = 240.0 / (s + 240.0), blur = 14.0 + s * 0.085; vec2 a = vec2(dot(to, side) * f, to.y * f - 190.0);\n"        /* where the way from the lamp in the room goes through the glass */
"      vec2 b = smoothstep(-h - blur, -h + blur, a) * (1.0 - smoothstep(h - blur, h + blur, a)); vec3 l = normalize(-to); float face = mix(max(dot(n, l), 0.0), 0.62, rough);\n"
"      float patch_ = b.x * b.y * (0.80 + 0.20 * smoothstep(4.0, 4.0 + blur * 0.6, abs(a.x))) * 2.3 / (1.0 + s * s / 5.2e5) * (1.0 - smoothstep(900.0, 1700.0, s));\n"
"      vec3 l2 = u_pc[i].xyz + wall * 20.0 - w; float d2 = dot(l2, l2); l2 = normalize(l2); float soft = 6.5e4 / (d2 + 9.0e4) * (0.25 + 0.75 * max(dot(-l2, wall), 0.0)) * mix(max(dot(n, l2), 0.0), 0.62, rough);\n"
"      light += tone * k * (patch_ * face + 0.85 * soft * (1.0 - smoothstep(800.0, 1700.0, sqrt(d2))));\n"
"    }\n"
/* its light in the air before the glass, and on wet ground */
"    { vec3 q2 = u_pc[i].xyz - eye; float b = dot(q2, ray); vec3 e = eye + ray * b - u_pc[i].xyz; float g = length(max(abs(vec2(dot(e, side), e.y)) - h * 0.7, 0.0)); if (far - b > -60.0) glow += tone * k * (0.050 + u_air.x * 1.2) * exp(-g / 85.0); }\n"
"    if (wet > 0.0) { float t = dot(-v, wall) / dot(R, wall); if (dot(R, wall) < -0.02 && t > 0.0) { vec3 e = v + R * t; vec2 a = vec2(dot(e, side), e.y), b = (1.0 - smoothstep(h * 0.6, h + 55.0, abs(a))), b2 = exp(-max(abs(a) - h, 0.0) / vec2(90.0, 260.0)); shine += tone * k * (pool * 1.0 * b.x * b.y + (1.0 - pool) * wet * 0.24 * b2.x * b2.y); } }\n"
"  }\n"
"  shine = vec3(1.0, 0.80, 0.48) * (1.0 - exp(-shine * vec3(1.0, 1.25, 1.7)));\n"
"  light *= u_air.y; float much = max(light.r, max(light.g, light.b));\n"
/* the moon's shadow is already in the picture: where a lamp shines it is hardly seen, so what the lamp shows is the ground without it */
"  if (much > 0.01 && u_beam.w > 0.0 && u_sunk.x > 0.5 && card < 0.5) {\n"
"    float noise = fract(52.9829189 * fract(dot(vec2(px) + 0.5, vec2(0.06711056, 0.00583715)))) * 6.2832, hid = max(sun_shadow(w + n * 9.0 + u_beam.xyz * 2.0, n, noise, 20), sun_cards(w + n * 4.0 + u_beam.xyz * 2.0, noise, 20)) * u_beam.w * mix(1.0, smoothstep(-300.0, -120.0, w.y), rough);\n"
"    if (hid > 0.0) {\n"
"      float snow = u_air.w * step(was.r, was.b) * smoothstep(0.30, 0.45, was.r) * smoothstep(0.1, 0.5, -n.y), d = dot(n, u_beam.xyz) / max(-u_beam.y, 0.30);\n"
"      vec3 bare = was * u_lit / mix(u_lit, u_dark, hid), white = was + vec3(0.375, 0.285, 0.105) * u_lit * u_lit * 0.65 * clamp(1.0 + 1.9 * (d - 1.0), 0.0, 1.55) * hid; was = min(mix(bare, white, snow), 1.0);\n"
"    }\n"
"  }\n"
"  if (much > 0.0) { vec3 tone = mix(vec3(1.0), light / much, 0.86); c = mix(c, was * tone * 1.12, 1.0 - exp(-much * mix(1.7, 1.25, u_air.w))); } c = mix(c, self, own); c += shine * (1.0 - own) + glow * (1.0 - 0.6 * own) * mix(0.55, 1.0, u_air.y);\n"
"  vec3 over = max(c - 0.78, 0.0); c = min(c, 0.78) + 0.22 * (1.0 - exp(-over / 0.22)); if (dot(light + glow + shine, vec3(1.0)) + own < 0.002) c = max(now - u_take, 0.0);\n"
"  o = vec4(c, p.a);\n"
"}\n";

static int init(void) {
    static int done; static char fs[48000]; int i;
    if (done) return done > 0;
    done = -1; snprintf(fs, sizeof fs, "%s%s%s%s%s", FS1, SUN_GLSL, POOL_GLSL, FS2, FS3);
    prog = glr_program(VS, fs, "night lights"); mprog = glr_program(MVS, MFS, "what a lamp sees"); bprog = glr_program(BVS, MFS, "what the bonfire sees"); if (!prog || !mprog || !bprog) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenVertexArrays(1, &cvao); gl.BindVertexArray(cvao); gl.GenBuffers(1, &cvbo); gl.BindBuffer(GL_ARRAY_BUFFER, cvbo);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(wall_t), (void *)0); gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(wall_t), (void *)12); gl.VertexAttribIPointer(2, 1, GL_UNSIGNED_INT, sizeof(wall_t), (void *)20);
    for (i = 0; i < 3; i++) gl.EnableVertexAttribArray((GLuint)i);
    gl.GenTextures(1, &atlas); gl.BindTexture(GL_TEXTURE_2D, atlas); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, TILE * 4, TILE * 4);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.GenFramebuffers(1, &afbo); gl.BindFramebuffer(GL_FRAMEBUFFER, afbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, atlas, 0);
    gl.GenTextures(1, &bmap); gl.BindTexture(GL_TEXTURE_2D, bmap); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, TILE * 4, TILE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.GenFramebuffers(1, &bzfbo); gl.BindFramebuffer(GL_FRAMEBUFFER, bzfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, bmap, 0);
    gl.GenFramebuffers(1, &dfbo); gl.GenFramebuffers(1, &cfbo); gl.GenFramebuffers(1, &bfbo); done = 1;
    return 1;
}
void lights_begin(void) { due = 0; }
int lights_ready(void) { return gpu_gl && port_lights && outdoors() && init(); }

static void plain(GLuint t) { gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); (void)t; }
static void sizes(int w, int h) {
    if (w == W && h == H) return;
    if (t_dep) { gl.DeleteTextures(1, &t_dep); gl.DeleteTextures(1, &t_col); gl.DeleteTextures(1, &t_day); }
    gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); plain(t_dep);
    gl.GenTextures(1, &t_col); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); plain(t_col);
    gl.BindFramebuffer(GL_FRAMEBUFFER, dfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0);
    gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0);
    gl.GenTextures(1, &t_day); gl.BindTexture(GL_TEXTURE_2D, t_day); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); plain(t_day);
    gl.BindFramebuffer(GL_FRAMEBUFFER, bfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_day, 0); W = w; H = h;
}
static void look_down(int i, int cards) { int x = (i & 3) * TILE, y = ((i >> 2) + (cards ? 2 : 0)) * TILE; float far_[1] = { 1 }; gl.Viewport(x, y, TILE, TILE); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(x, y, TILE, TILE); gl.ClearBufferfv(GL_DEPTH, 0, far_); }

static int ncards;
#include "bonfire.h"
static void depths(const view_t *v, GLuint fbo, int w, int h) {
    seen = *v; sizes(w, h); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}
void lights_scene(const view_t *v, GLuint fbo, GLuint done, int w, int h) {
    static int had_trees, had_walls; int i, n, trees = tree_ready(), walls; GLuint wvao; float most = step();
    int dim = (RD32(TINT) | RD32(TINT + 4) | RD32(TINT + 8)) != 0;
    due = 0; if (most > 0 || blaze.here) depths(v, fbo, w, h);
    if (blaze.here && (most <= 0 || !dim)) { gl.BindFramebuffer(GL_FRAMEBUFFER, done); bonfire_draw(v, v->x1 * v->s, v->y1 * v->s); gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); }      /* no evening yet: it burns at once */
    if (most <= 0) return;
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, bfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);          /* before the moon takes the colours */
    gl.BindFramebuffer(GL_FRAMEBUFFER, afbo); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_LESS); gl.Disable(GL_BLEND); gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, glr_vram());
    walls = sun_walls(&wvao);
    if (fresh || trees != had_trees || walls != had_walls) for (i = 0; i < nlamp; i++) {          /* what never moves is looked at once */
        float at[3] = { lamp[i].x, lamp[i].y, lamp[i].z }; look_down(i, 0);
        if (walls) { gl.UseProgram(mprog); gl.Uniform3f(gl.GetUniformLocation(mprog, "u_lamp"), at[0], at[1], at[2]); gl.BindVertexArray(wvao); gl.DrawArrays(GL_TRIANGLES, 0, walls); }
        if (trees) tree_lamppass(at, REACH);
    }
    fresh = 0; had_trees = trees; had_walls = walls; ncards = 0;
    for (i = 0; i < nlamp; i++) {
        const wall_t *c; float at[3] = { lamp[i].x, lamp[i].y, lamp[i].z }; if (lamp[i].level <= 0) continue;
        n = flats_cards_at(v, at, REACH, &c); look_down(i, 1); if (n <= 0) continue; ncards += n;
        gl.UseProgram(mprog); gl.Uniform3f(gl.GetUniformLocation(mprog, "u_lamp"), at[0], at[1], at[2]); gl.BindVertexArray(cvao); gl.BindBuffer(GL_ARRAY_BUFFER, cvbo);
        gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(wall_t) * n, c, GL_STREAM_DRAW); gl.DrawArrays(GL_TRIANGLES, 0, n);
    }
    if (blaze.here) {       /* it sways, so all is looked at anew each time */
        const wall_t *c; float far_[1] = { 1 }; gl.BindFramebuffer(GL_FRAMEBUFFER, bzfbo); gl.Disable(GL_SCISSOR_TEST); gl.ClearBufferfv(GL_DEPTH, 0, far_);
        n = flats_cards_at(v, blaze.at, BLAZE_REACH, &c); if (n < 0) n = 0;
        gl.UseProgram(bprog); gl.Uniform3f(gl.GetUniformLocation(bprog, "u_lamp"), blaze.at[0], blaze.at[1], blaze.at[2]);
        if (n) { gl.BindVertexArray(cvao); gl.BindBuffer(GL_ARRAY_BUFFER, cvbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(wall_t) * n, c, GL_STREAM_DRAW); }
        for (i = 0; i < 4; i++) {
            static const float way[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } }; gl.Viewport(i * TILE, 0, TILE, TILE); gl.Uniform2f(gl.GetUniformLocation(bprog, "u_way"), way[i][0], way[i][1]);
            gl.Enable(GL_SCISSOR_TEST); gl.Scissor(i * TILE, 0, TILE, TILE);
            if (walls) { gl.BindVertexArray(wvao); gl.DrawArrays(GL_TRIANGLES, 0, walls); }
            if (n) { gl.BindVertexArray(cvao); gl.DrawArrays(GL_TRIANGLES, 0, n); }
        }
        if (getenv("HMBTN_LIGHTLOG") && vblank_count % 100 < 2) rt_log("lights: the bonfire sees %d corners of cards\n", n);
    }
    if (getenv("HMBTN_LIGHTLOG") && vblank_count % 100 < 2) rt_log("lights: %d corners of walls, %d of cards, he is at %.0f %.0f\n", walls, ncards, (float)(s32)RD32(0x80071B00), (float)(s32)RD32(0x80071B08));
    gl.Disable(GL_SCISSOR_TEST); gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); due = 1;
}

/* the packet comes from the weather, not from a menu that dims the picture */
void o11_800bff74_orig(void);
static u32 took[2];
OVL_HOOK(11, 800bff74, drift_step) {
    int i, sum = 0; u32 which; for (i = 0; i < 3; i++) sum += (int)RD32(TINT + i * 4);
    o11_800bff74_orig(); which = RD32(0x8005E3A4u) & 1; took[which] = sum ? RD32(FILL + which * 24 + 4) & 0xFFFFFF : 0xFFFFFFFFu;
}

int lights_is_tint(u32 packet, int r, int g, int b) { return packet >= FILL && packet < FILL + 48 && took[packet >= FILL + 24] == ((u32)r | (u32)g << 8 | (u32)b << 16); }
int lights_tint(u32 packet, int r, int g, int b) {
    const view_t *v = &seen; int which = packet >= FILL + 24, x = v->x1 * v->s, y = v->y1 * v->s, i; float a[PANES][4], c[LAMPS][4]; GLuint f;
    if (packet < FILL || packet >= FILL + 48 || !due) return 0;
    if (due == 2) return 1;
    if (took[which] != ((u32)r | (u32)g << 8 | (u32)b << 16)) return 0;
    due = 2; glr_flush(); f = glr_shown_fbo();
    dark[0] = r / 255.0f; dark[1] = g / 255.0f; dark[2] = b / 255.0f;
    gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, f); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.BlitFramebuffer(x, y, x + W, y + H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, f); gl.Viewport(x, y, W, H); gl.UseProgram(prog);
#define U(name) gl.GetUniformLocation(prog, name)
    gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.UniformMatrix3fv(U("u_back"), 1, 0, v->back); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(U("u_org"), (float)x, (float)y, (float)v->s); gl.Uniform3f(U("u_take"), dark[0], dark[1], dark[2]);
    { int wet = rain_ready(), storm = RD16(WEATHER) == 3; if (wet) { rain_kind(prog); rain_height(); }
      gl.Uniform4f(U("u_air"), 0.030f + 0.16f * fog_now + (wet ? 0.045f : 0) + (RD16(WEATHER) == 2 || RD16(WEATHER) == 4 ? 0.05f : 0), smooth(0.02f, 0.27f, dark[0]), wet ? storm ? 0.40f : 0.47f : 0, (RD16(0x80070CF2u) & 3) == 3);
      gl.Uniform4f(U("u_rain"), 0, 0, (vblank_count % 1000000) / 60.0f, (float)storm); }
    for (i = 0; i < nlamp; i++) { c[i][0] = lamp[i].x; c[i][1] = lamp[i].y; c[i][2] = lamp[i].z; c[i][3] = lamp[i].level * AMT(LAMPS); }
    if (sun_ready()) sun_uniforms(prog); else gl.Uniform4f(U("u_sunk"), 0, 1, 1, 1);
    gl.Uniform4f(U("u_beam"), sun_dir[0], sun_dir[1], sun_dir[2], 1 - smooth(0.45f, 0.80f, sun_power));
    gl.Uniform1i(U("u_lamps"), nlamp); gl.Uniform1i(U("u_lampcards"), ncards); if (nlamp) gl.Uniform4fv(U("u_lamp"), nlamp, c[0]);
    gl.Uniform1i(U("u_panes"), npane); gl.Uniform4f(U("u_blaze"), blaze.at[0], blaze.at[1], blaze.at[2], blaze.here ? blaze.level * AMT(LAMPS) : 0); gl.ActiveTexture(GL_TEXTURE10); gl.BindTexture(GL_TEXTURE_2D, bmap); gl.ActiveTexture(GL_TEXTURE0);
    if (npane) {
#define EACH(name, A, B, C, D) for (i = 0; i < npane; i++) { const pane_t *p = &pane[i]; const window_t *q = p->w; (void)q; a[i][0] = A; a[i][1] = B; a[i][2] = C; a[i][3] = D; } gl.Uniform4fv(U(name), npane, a[0]);
        EACH("u_pn", q->n[0], q->n[1], q->n[2], q->n[3]) EACH("u_pa", q->a[0], q->a[1], q->a[2], q->a[3]) EACH("u_pb", q->b[0], q->b[1], q->b[2], q->b[3])
        EACH("u_pc", p->c[0], p->c[1], p->c[2], p->level * KIND[q->kind].bright * AMT(LAMPS)) EACH("u_ps", p->side[0], p->side[1], p->half[0], p->half[1])
        EACH("u_pe", 1.0f, 0.70f + 0.08f * p->own, 0.30f + 0.16f * p->own, q->kind)
    }
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D, t_day); gl.ActiveTexture(GL_TEXTURE4); gl.BindTexture(GL_TEXTURE_2D, atlas); gl.ActiveTexture(GL_TEXTURE0);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.DepthMask(1); bonfire_draw(v, x, y);
    return 1;
}
