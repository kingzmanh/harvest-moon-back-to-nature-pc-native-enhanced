#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "thaw.h"
#include "wet.h"
#include "ship.h"
#include "amount.h"
#include "tree.h"
#include "frost.h"
#include "rain.h"
#include "fog.h"

int port_wet = 1, port_raindrops = 1;
#define WEATHER 0x8007AD00u
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */
#define HOUR     0x80070CF8u
#define MINUTE   0x80070CFAu
static float hard, soil, pool, plants, drip; static int always = -1;

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x51ED270Bu) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }

/* The weather changes at six in the morning. Then the sun dries it: smooth stone and roofs first, soil later,
 * the puddles last; faster in summer, slower in autumn and after a storm. In winter there is snow. */
void wet_step(void) {
    static const float till[4] = { 690, 600, 750, 0 }; static float minute = -1; static u32 last; u32 b = vblank_count - last; int season = RD16(SEASON) & 3, sky; float t, s;
    last = vblank_count; hard = soil = plants = drip = 0; pool = 9;
    if (always < 0) always = getenv("HMBTN_WETDAY") ? atoi(getenv("HMBTN_WETDAY")) : 0;        /* tests: every clear day follows a rainy one (1) or a stormy one (3) */
    if (!gpu_gl || !port_wet || !port_rain || !outdoors() || RD16(WEATHER) || season == 3) { minute = -1; return; }
    sky = always ? always : fog_wet_yesterday() ? fog_sky_before() : 0; if (sky != 1 && sky != 3) { minute = -1; return; }
    t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)); if (t < 355) { minute = -1; return; }       /* the night after: dry long ago */
    if (minute < 0 || fabsf(t - minute) > 15) minute = t; else minute += (t - minute) * (1 - powf(0.985f, b > 600 ? 600 : (float)b));        /* the clock goes in steps */
    s = (minute - 360) / (till[season] + (sky == 3 ? 60 : 0) - 360); if (s < 0) s = 0; if (s >= 1) return;
    hard = 1 - smooth(0.18f, 0.92f, s); soil = 1 - smooth(0.25f, 1.0f, s); plants = (1 - smooth(0.10f, 0.60f, s)) * (1 - frost_ice()); drip = port_raindrops ? (1 - smooth(0.0f, 0.62f, s)) * (1 - frost_ice()) : 0; pool = 0.47f + 1.75f * s;
}
int wet_ready(void) { return pool < 8; }
float wet_plants(void) { return plants; }
float wet_soil(void) { return soil; }
float wet_pools(void) { return RD32(AREA_MAP) / 4 == 14 ? 9 : pool; }        /* the sand of the beach has drunk them */

/* ------------------------------------------------------------ the edges of the roofs */
typedef struct { float x, y, z, low, seed, more; } drop_t;
static struct { float *y, x, z, step; int w, h; } land; static drop_t *drops; static int ndrop, dropcap, fresh; static u32 seen_tmd, seen_sum;
static GLuint prog, dprog, vao, dvao, dvbo, cfbo, t_col, t_dep; static int cw, ch;

void wet_ground(int w, int h, float x, float z, float step, const float *height) {
    free(land.y); land.y = malloc(sizeof(float) * w * h); if (!land.y) { land.w = 0; return; }
    memcpy(land.y, height, sizeof(float) * w * h); land.w = w; land.h = h; land.x = x; land.z = z; land.step = step; seen_tmd = 0;
}
static float low_at(float x, float z) { int i = (int)floorf((x - land.x) / land.step), j = (int)floorf((z - land.z) / land.step); return i < 0 || j < 0 || i >= land.w || j >= land.h ? -1e9f : land.y[j * land.w + i]; }

void wet_area(u32 tmd, u32 sum) {
    wall_t *w = 0; int n, m = 0, i, j, q, k; const wall_t **up;
    if (!land.w || (tmd == seen_tmd && sum == seen_sum)) return;
    seen_tmd = tmd; seen_sum = sum; ndrop = 0; fresh = 1; n = sun_faces(tmd, &w); up = malloc(sizeof *up * (n / 3 + 1)); if (!up) { free(w); return; }
    for (i = 0; i + 2 < n; i += 3) {        /* what looks up and is high enough */
        const wall_t *a = &w[i]; float ux = a[1].x - a[0].x, uy = a[1].y - a[0].y, uz = a[1].z - a[0].z, vx = a[2].x - a[0].x, vy = a[2].y - a[0].y, vz = a[2].z - a[0].z, nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        if (fabsf(ny) < 0.30f * sqrtf(nx * nx + ny * ny + nz * nz) || fabsf(ny) < 200) continue; up[m++] = a;
    }
#define SAME(p, r) (fabsf((p).x - (r).x) + fabsf((p).y - (r).y) + fabsf((p).z - (r).z) < 4)
    for (i = 0; i < m; i++) for (j = 0; j < 3; j++) {
        const wall_t *a = &up[i][j], *b = &up[i][(j + 1) % 3], *c = &up[i][(j + 2) % 3]; float ex = b->x - a->x, ez = b->z - a->z, el = hypotf(ex, ez), ox, oz, at; int shared = 0;
        if (el < 24 || fabsf(b->y - a->y) > 0.22f * el || c->y > fmaxf(a->y, b->y) + 5) continue;       /* only a level edge, and the lower one */
        ox = -ez / el; oz = ex / el; if ((c->x - a->x) * ox + (c->z - a->z) * oz > 0) ox = -ox, oz = -oz;
        for (q = 0; q < m && !shared; q++) if (q != i) for (k = 0; k < 3; k++) { const wall_t *r = &up[q][k], *s = &up[q][(k + 1) % 3]; if ((SAME(*a, *r) && SAME(*b, *s)) || (SAME(*a, *s) && SAME(*b, *r))) { shared = 1; break; } }
        if (shared) continue;
        for (at = 20; at < el - 6; ) {
            float g = at / el, x = a->x + ex * g, y = a->y + (b->y - a->y) * g, z = a->z + ez * g, low = fmaxf(low_at(x + ox * 14, z + oz * 14), low_at(x + ox * 40, z + oz * 40)); u32 d = dice((u32)(int)(x * 3), (u32)(int)(z * 3) + (u32)(int)y * 7u); int over = 0;
            at += 26 + 78 * ((d & 255) / 255.0f);
            if (low < y + 230 || fminf(low_at(x + ox * 14, z + oz * 14), low_at(x + ox * 40, z + oz * 40)) < y - 40) continue;       /* not high enough, or under another roof */
            for (q = 0; q < ndrop && !over; q++) over = fabsf(drops[q].x - x - ox * 6) + fabsf(drops[q].z - z - oz * 6) < 16;       /* two faces lie on each other, or one roof ends above another */
            if (over) continue;
            if (ndrop == dropcap) { dropcap = dropcap ? dropcap * 2 : 512; drops = realloc(drops, sizeof *drops * dropcap); }
            drops[ndrop++] = (drop_t){ x + ox * 6, y, z + oz * 6, low, ((d >> 8) & 1023) / 1024.0f, ((d >> 18) & 1023) / 1024.0f };
        }
    }
    free(up); free(w); rt_log("wet: %d places drip\n", ndrop);
}

/* ------------------------------------------------------------ shaders */
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; layout(binding=5) uniform sampler2D u_height; layout(binding=6) uniform sampler2D u_kind; uniform vec4 u_map;\n"
"uniform mat3 u_back; uniform vec3 u_t, u_p, u_org, u_sun; uniform vec4 u_wet; out vec4 o;\n"          /* u_wet: hard things, soil, sunlight, sand */
POOL_GLSL SUN_GLSL SHIP_GLSL
"vec3 place(ivec2 px) { float d = texelFetch(u_depth, px, 0).r, z = 4.0 / max(d, 1e-6); return u_back * (vec3(((vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy) / u_p.z, 1.0) * z - u_t); }\n"
"float light(ivec2 px) { return dot(texelFetch(u_color, px, 0).rgb, vec3(0.3, 0.59, 0.11)); }\n"
"float fromhoed(vec2 p) { float r = 300.0; if (u_hoed.z <= 0.0) return r; vec2 c = vec2(p.x - u_hoed.x, u_hoed.y - p.y) / 400.0; ivec2 n = ivec2(floor(c));\n"
"  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { ivec2 k = n + ivec2(i, j); if (k.x < 0 || k.y < 0 || k.x >= int(u_hoed.z) || k.y >= int(u_hoed.w) || texelFetch(u_squares, k, 0).r < 0.5) continue; r = min(r, length(max(abs((c - vec2(k) - 0.5) * 400.0) - 200.0, 0.0))); } return r; }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); if (texelFetch(u_depth, px, 0).r <= 0.0) discard; vec3 w = place(px), at = ship_still(w); vec2 uv = (at.xz - u_map.xy) * u_map.zw; if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) discard;\n"
"  vec4 k = textureLod(u_kind, uv, 0.0); vec3 c = texelFetch(u_color, px, 0).rgb; bool sandy = u_wet.w > 0.5 && c.r > c.b * 1.2; if (sandy) k = vec4(1.0, 0.0, 0.0, 1.0); if (k.g > 0.45) discard; float y = textureLod(u_height, uv, 0.0).r, off = abs(y - at.y);\n"
"  vec3 ax = place(px + ivec2(1, 0)) - w, bx = w - place(px - ivec2(1, 0)), ay = place(px + ivec2(0, 1)) - w, by = w - place(px - ivec2(0, 1)); vec3 n = normalize(cross(dot(ax, ax) < dot(bx, bx) ? ax : bx, dot(ay, ay) < dot(by, by) ? ay : by)); if (n.y > 0.0) n = -n;\n"
"  float sharp = 1.0 - smoothstep(0.25, 0.8, (abs(dot(n, ax)) + abs(dot(n, bx)) + abs(dot(n, ay)) + abs(dot(n, by))) / (0.5 * (min(length(ax), length(bx)) + min(length(ay), length(by)))));\n"        /* no glints along an edge: they would flicker */
"  float level = -n.y; if (level < 0.24 || abs(dot(n, u_back[2])) > 0.9925) discard;\n"        /* what faces the camera is a flat picture: people and animals */
"  float flat_ = u_wet.w > 0.5 ? smoothstep(0.76, 0.82, level) : smoothstep(0.86, 0.95, level), earth = max(k.r, k.b); float bare = smoothstep(0.03, 0.35, k.r) * (1.0 - smoothstep(6.0, 10.0, off - 60.0 * u_wet.w)), other = smoothstep(0.6, 1.0, 1.0 - max(k.r, k.b)) * (1.0 - smoothstep(0.0, 14.0, off - 24.0));\n"
"  if (k.a < 0.5) other = 0.0;\n  if (flat_ < 1.0 || (other < 1.0 && at.y < y - 14.0)) {\n"        /* a slope: the picture from above knows the roof beside it, but nothing of a stone or a crate that stands there. The steep foot of the farm house's roof is not in it, and the row above has gaps: look past them */
"    float top = 1e9, low = -1e9, held = 0.0; for (int i = 0; i < 8; i++) { float a = 0.7854 * float(i); vec2 c = vec2(cos(a), sin(a)) * u_map.zw; for (float r = 50.0; r < 320.0; r += 65.0) { float h = textureLod(u_height, uv + c * r, 0.0).r; top = min(top, h); if (r < 130.0) low = max(low, h); } }\n"
"    held = (1.0 - smoothstep(0.0, 14.0, top - at.y)) * (1.0 - smoothstep(60.0, 90.0, at.y - y)); other = max(other, held * smoothstep(90.0, 130.0, low - at.y)); earth *= 1.0 - smoothstep(110.0, 150.0, low - at.y); }\n"
"  if (sandy) bare = flat_;\n"
"  float on = max(bare, other) * (1.0 - smoothstep(0.05, 0.42, k.g)) * smoothstep(0.24, 0.42, level); if (on <= 0.0) discard;\n"
"  on *= smoothstep(2.0, 20.0, fromhoed(w.xz) + 6.0 * (bump(w.xz / 47.0) - 0.5)); if (on <= 0.0) discard;\n"        /* there the colour says what is watered */
"  float l = light(px), turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;\n"
"  float shade = sun_shadow(w + n * 6.0, n, turn, 10), stone = max(other * (1.0 - earth), smoothstep(0.34, 0.52, l / mix(1.0, 0.72, shade)) * smoothstep(0.38, 0.56, c.b / max(c.r, 0.02)) * 0.9) * (1.0 - u_wet.w);\n"
"  float hold = bump(at.xz / 430.0) * 0.50 + bump(at.xz / 150.0 + 9.0) * 0.32 + bump(at.xz / 43.0 + 3.0) * 0.18 + 0.10 * shade + 0.12 * clamp(full(w.xz), 0.0, 1.0) * bare + 0.25 * u_wet.w, left_ = mix(u_wet.y, u_wet.x, stone), rim = mix(1.10, -0.16, left_);\n"
"  float wet = smoothstep(rim - 0.13, rim + 0.13, hold) * on; if (wet <= 0.003) discard;\n"
/* water fills the pores: darker, with more colour */
"  float g = dot(c, vec3(0.3, 0.59, 0.11)); vec3 damp = max(mix(vec3(g), c, 1.32), 0.0); damp *= mix(mix(0.86, mix(0.60, 0.70, stone), smoothstep(0.08, 0.32, g)), 0.80, smoothstep(0.5, 0.95, g));\n"
/* the film on it: smooth on stone, broken up by the grain of the picture */
"  ivec2 e = ivec2(max(int(u_org.z * 0.75), 1)); vec2 slope = vec2(light(px + ivec2(e.x, 0)) - light(px - ivec2(e.x, 0)), light(px + ivec2(0, e.y)) - light(px - ivec2(0, e.y)));\n"
"  float far = 0.0; for (int i = 0; i < 4; i++) { vec3 a = place(px + (i < 2 ? ivec2(i * 2 - 1, 0) : ivec2(0, i * 2 - 5)) * e) - w; far = max(far, abs(dot(n, a)) / max(length(a), 1.0)); }\n"
"  float whole = 1.0 - smoothstep(0.20, 0.55, far); slope *= whole;\n"        /* over the edge lies something else: its colour is no bump */
"  vec2 q = w.xz / 21.0; slope = clamp(slope, -0.35, 0.35) * 1.5 + 0.20 * vec2(bump(q + 0.35) - bump(q - 0.35), bump(q + vec2(0.35, -0.35)) - bump(q + vec2(-0.35, 0.35)));\n"
"  vec3 m = normalize(n + u_back * vec3(-slope, 0.0)), V = normalize(w + u_back * u_t), R = reflect(V, m); float face = clamp(1.0 - dot(-V, m), 0.0, 1.0), fresnel = 0.04 + 0.96 * face * face * face * face * face;\n"
"  vec3 sky = mix(vec3(0.80, 0.86, 0.90), vec3(0.42, 0.60, 0.88), smoothstep(0.05, 0.85, -R.y)) * mix(0.55, 1.0, u_wet.z) * mix(1.0, 0.72, shade);\n"
"  float lie = (1.0 - u_wet.w) * smoothstep(0.46, 0.74, bump(w.xz / 97.0 + 4.0) * 0.6 + bump(w.xz / 31.0) * 0.4 + 0.5 * (g - 0.5));\n"        /* where a film of water stays */
"  float film = wet * mix(0.02, 0.05, stone) + wet * lie * mix(0.06, 0.20, stone) * (0.4 + 0.6 * smoothstep(0.08, 0.40, g)) + wet * min(fresnel, 0.20) * mix(0.3, 0.8, stone) * (0.35 + 0.65 * smoothstep(0.08, 0.45, g));\n"
"  vec3 H = normalize(u_sun - V); float s = max(dot(m, H), 0.0), shine = (0.9 * pow(s, 70.0) + 0.13 * pow(s, 12.0)) * mix(0.30, 1.0, stone) * (0.35 + 0.65 * lie);\n"
"  film *= sharp; shine *= sharp * whole; c = mix(c, damp, wet); c = mix(c, sky, clamp(film, 0.0, 0.7)); c += wet * shine * (1.0 - shade) * u_wet.z * vec3(1.0, 0.92, 0.76) * step(u_sun.y, -0.02);\n"
"  o = vec4(min(c, 1.0), 1.0);\n"
"}\n";

/* one place that drips: a bead grows, falls, splashes. 0..5 the drop, 6..11 the ring, 12..29 what jumps up */
static const char *DVS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec2 own; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_drip; uniform vec2 u_few; out vec2 f_c; flat out int f_kind; out float f_a;\n"        /* u_drip: seconds, how much still drips, size of a dot */
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n"
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n"
"vec3 see(vec3 w) { vec3 v = u_r * w + u_t; return vec3(u_p.xy + v.xy * u_p.z / v.z, v.z); }\n"
"void put(vec2 q, float z) { gl_Position = vec4((q / vec2(512.0, 256.0) - 1.0) * z, 4.0, z); }\n"
"void main() {\n"
"  const vec2 corner[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1)); vec2 c = corner[gl_VertexID % 6]; f_c = c; f_kind = 0; f_a = 0.0; gl_Position = vec4(0.0, 0.0, -1.0, 1.0);\n"
"  bool slow = own.x > 1.5 && u_few.y < 0.5; float rare = own.x > 1.5 ? own.x - 2.0 : own.x, drop = at.w - at.y - 6.0, pull = slow ? 1150.0 : 3100.0, fall = sqrt(2.0 * drop / pull), T = fall + 0.30 + mix(0.55, 3.4, rare * rare) * (slow ? 3.0 : 1.0) + (slow ? 1.5 : 0.0), tt = u_drip.x / T + own.y * 37.0, turn = floor(tt), t = (tt - turn) * T, wait = T - fall - 0.30; vec4 b = rnd(uint(gl_InstanceID) * 7919u + uint(turn) * 104729u);\n"
"  if (b.x > u_drip.y * 1.15 || rnd(uint(gl_InstanceID) * 2654435u + 77u).x > (own.x > 1.5 ? u_few.y : u_few.x)) return;\n"          /* the drier it gets, the more often a drop does not come */
"  if (gl_VertexID < 6) {\n"
"    float s = t - wait; if (s > fall) return; vec3 p; float long_ = 0.0, grown = 1.0; if (s < 0.0) { grown = smoothstep(slow ? -2.0 : -0.7, 0.0, s); if (grown <= 0.02) return; p = vec3(at.x, at.y + 9.0 * grown, at.z); } else { p = vec3(at.x, at.y + 9.0 + 0.5 * pull * s * s, at.z); long_ = pull * s * 0.030; }\n"
"    vec3 a = see(p), z = see(p - vec3(0.0, 7.0 + long_, 0.0)); if (a.z < 1000.0) return; vec2 side = vec2(1.0, 0.0) * max(0.52, 0.62 * u_drip.z) * mix(0.5, 1.0, grown) * 9000.0 / a.z; put((c.y > 0.0 ? a.xy + vec2(0.0, 0.4) : z.xy) + side * c.x, a.z - 30.0); f_a = 0.85 * mix(0.4, 1.0, grown);\n"
"    return;\n"
"  }\n"
"  float s = (t - wait - fall) / 0.30; if (s < 0.0 || s > 1.0) return;\n"
"  if (gl_VertexID < 12) { vec2 r = c * (7.0 + 30.0 * sqrt(s)); vec3 p = see(vec3(at.x + r.x, at.w - 6.0, at.z + r.y)); put(p.xy, p.z - 20.0); f_kind = 1; f_a = 0.75 * (1.0 - s) * (1.0 - s); return; }\n"
"  int k = (gl_VertexID - 12) / 6; vec4 e = rnd(uint(gl_InstanceID) * 31u + uint(turn) * 17u + uint(k) * 1013u); float way = (float(k) + e.x) * 2.094, up = (70.0 + 80.0 * e.y) * 4.0 * s * (0.95 - s); if (s > 0.9) return;\n"
"  vec3 p = see(vec3(at.x + cos(way) * (6.0 + 38.0 * s), at.w - 6.0 - up, at.z + sin(way) * (6.0 + 38.0 * s))); put(p.xy + c * max(0.42, 0.6 * u_drip.z) * 9000.0 / p.z, p.z - 20.0); f_kind = 2; f_a = 0.8 * (1.0 - s);\n"
"}\n";
static const char *DFS =
"#version 450 core\n"
"in vec2 f_c; flat in int f_kind; in float f_a; uniform vec4 u_drip; out vec4 o;\n"
"void main() { float d = length(f_c), a = f_a * (f_kind == 0 ? (0.25 + 0.75 * smoothstep(-1.0, 0.6, f_c.y)) * (1.0 - 0.7 * f_c.x * f_c.x) : f_kind == 1 ? smoothstep(0.50, 0.80, d) * (1.0 - smoothstep(0.84, 1.0, d)) : 1.0 - smoothstep(0.5, 1.0, d)); if (a < 0.004) discard; o = vec4(vec3(0.90, 0.96, 1.0) * mix(0.6, 1.0, u_drip.w), a); }\n";

static int init(void) {
    static int done; if (done) return done > 0; done = -1;
    prog = glr_program(VS, FS, "wet things"); dprog = glr_program(DVS, DFS, "dripping roofs"); if (!prog || !dprog) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &cfbo); gl.GenVertexArrays(1, &dvao); gl.GenBuffers(1, &dvbo); gl.BindVertexArray(dvao); gl.BindBuffer(GL_ARRAY_BUFFER, dvbo);
    gl.EnableVertexAttribArray(0); gl.VertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(drop_t), 0); gl.VertexAttribDivisor(0, 1); gl.EnableVertexAttribArray(1); gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(drop_t), (void *)16); gl.VertexAttribDivisor(1, 1);
    done = 1; return 1;
}
static void view(GLuint p, const view_t *v) {
    gl.UseProgram(p); gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_back"), 1, 0, v->back); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h);
}
void wet_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still;
    if ((hard <= 0 && soil <= 0) || !land.w || !init()) return;
    if (w != cw || h != ch) {
        if (t_col) { gl.DeleteTextures(1, &t_col); gl.DeleteTextures(1, &t_dep); }
        gl.GenTextures(1, &t_col); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); cw = w; ch = h;
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); view(prog, v); rain_kind(prog); rain_height(); ship_uniforms(prog);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s); gl.Uniform3f(gl.GetUniformLocation(prog, "u_sun"), s[0], s[1], s[2]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_wet"), hard, soil, sunny ? sun_power : 1, RD32(AREA_MAP) / 4 == 14 ? 1.0f : 0.0f);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Disable(GL_BLEND); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.DepthMask(1);
}
void wet_drips(const view_t *v) {
    static double clock_; static u32 last; float much = fmaxf(drip, thaw_drip()); int rained = drip > 0.01f; float few = rained ? AMT(RAINDROPS) : AMT(DROPS), fast = rained ? AMT(RAINDROPSPEED) : AMT(DROPSPEED);
    clock_ = fmod(clock_ + (double)(u32)(vblank_count - last) * fmaxf(fast, 0.1f), 1e6); last = vblank_count;        /* they have their own clock: a slider makes it all go faster or slower */
    if (much <= 0.01f || !ndrop || !init()) return;
    if (fresh) { int i, k, n = 0; float q[5];         /* which of them hang on a tree: 2 more in "seed" */
        for (i = 0; i < ndrop; i++) { drop_t *d = &drops[i]; if (d->seed > 1.5f) d->seed -= 2; for (k = 0; tree_info(k, q) >= 0; k++) if (hypotf(d->x - q[0], d->z - q[2]) < 0.62f * q[4] && q[1] - d->y > 0.25f * q[3] && q[1] - d->y < 1.2f * q[3]) { d->seed += 2; n++; break; } }
        rt_log("wet: %d of them on trees\n", n);
        fresh = 0; gl.BindBuffer(GL_ARRAY_BUFFER, dvbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *drops * ndrop, drops, GL_STATIC_DRAW); }
    /* melting snow gives little water: a few places, each of them now and then; on the morning after rain it is some more */
    view(dprog, v); gl.Uniform2f(gl.GetUniformLocation(dprog, "u_few"), fminf((rained ? 0.20f : 0.16f) * few, 1), fminf((rained ? 0.06f : 0.048f) * few, 0.49f));         /* roofs, trees; from a tree a drop comes slowly, and falls softly */ gl.Uniform4f(gl.GetUniformLocation(dprog, "u_drip"), (float)clock_ / 60.0f, rained ? much : much * 0.45f, 1.0f / v->s, sun_ready() ? sun_power : 1);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(0);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(dvao); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 30, ndrop, 0); gl.Disable(GL_BLEND); gl.DepthMask(1);
}
