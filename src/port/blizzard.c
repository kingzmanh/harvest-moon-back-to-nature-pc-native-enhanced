/* A real blizzard. It is not a lot of snow falling but a storm that carries it: it comes
 * nearly level, in streaks; the wind tears the loose snow off the ground, the roofs and
 * the trees and drives it along in long streams, and with every gust a white wall rolls
 * over the land in which one hardly sees the next house. Between the gusts it clears a
 * little. The gusts are those of wind.c, so the trees bend, the snow flies and the wind
 * howls all at the same time. Walls that face the wind slowly turn white. Behind a
 * house, a tree or a man it is calmer. */
#include <math.h>
#include "amount.h"
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "blizzard.h"
#include "hotspring.h"
#include "nature.h"
#include "snow.h"
#include "sun.h"
#include "wind.h"

int port_blizzard = 1;
#define WEATHER 0x8007AD00u         /* 4 blizzard */
#define YEAR    0x80070CF0u
#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define RATE    44100
#define FLAKES  26000
#define BOX     7600.0f

int blizzard_ready(void) { return port_blizzard && snow_falls() == 2; }

/* Two blizzards of ten are as bad as they can be (1), the others blow at a quarter to a half
 * of that. The day decides, so a day that is played again has the same weather. */
static float fury_of(int day) { u32 x = (u32)day * 0x9E3779B9u + 0x5bd1e995u; x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x % 10 < 2 ? 1 : 0.25f + 0.25f * ((x >> 8) % 100) / 99; }
float blizzard_fury(void) {
    static int test = -2, shown = -1; int key = (s16)RD16(YEAR) * 120 + (RD16(SEASON) & 3) * 30 + (s16)RD16(DAY); float f;
    if (test == -2) { int d, n = 0; test = getenv("HMBTN_FURY") ? atoi(getenv("HMBTN_FURY")) : -1; for (d = 0; d < 3000; d++) n += fury_of(d / 30 * 120 + 90 + d % 30) >= 1; rt_log("blizzard: %d of 3000 winter days would have the worst kind\n", n); }       /* tests: 0 .. 100 percent, every day */
    f = test >= 0 ? test / 100.0f : fury_of(key); if (key != shown) { shown = key; rt_log("blizzard: day %d, fury %.2f\n", key, f); }
    return f;
}

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

/* ------------------------------------------------------------ the land from above: ground and roofs, and the same with the trees */
static float *land; static int lw, lh, stale; static float lx, lz, lstep; static GLuint t_land;
void blizzard_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind) {
    int i; free(land); land = malloc(sizeof(float) * 2 * w * h); lw = w; lh = h; lx = x; lz = z; lstep = step; stale = 1;
    if (land) for (i = 0; i < w * h; i++) land[i * 2] = land[i * 2 + 1] = kind[i * 4 + 3] && fabsf(height[i]) < 6000 ? height[i] : 5000;
}
static void make_land(void) {
    float q[5]; int k, i, j; if (!stale || !land) return;
    stale = 0;
    for (k = 0; tree_info(k, q) >= 0; k++) {        /* a round crown */
        float r = q[4] * 0.5f; int i0 = (int)((q[0] - r - lx) / lstep), i1 = (int)((q[0] + r - lx) / lstep) + 1, j0 = (int)((q[2] - r - lz) / lstep), j1 = (int)((q[2] + r - lz) / lstep) + 1;
        for (j = j0 < 0 ? 0 : j0; j <= j1 && j < lh; j++) for (i = i0 < 0 ? 0 : i0; i <= i1 && i < lw; i++) { float dx = (lx + (i + 0.5f) * lstep - q[0]) / r, dz = (lz + (j + 0.5f) * lstep - q[2]) / r, d = dx * dx + dz * dz, y; if (d > 1) continue; y = q[1] - q[3] * (0.55f + 0.40f * sqrtf(1 - d)); if (y < land[(j * lw + i) * 2 + 1]) land[(j * lw + i) * 2 + 1] = y; }
    }
    if (t_land) gl.DeleteTextures(1, &t_land);
    gl.GenTextures(1, &t_land); gl.BindTexture(GL_TEXTURE_2D, t_land); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG32F, lw, lh); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, lw, lh, GL_RG, GL_FLOAT, land);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    rt_log("blizzard: land %d x %d, %d trees\n", lw, lh, k);
}

/* ------------------------------------------------------------ shaders */
#define PLACE_GLSL \
"uniform mat3 u_back; uniform vec3 u_t, u_p, u_org, u_hero; uniform vec4 u_map; layout(binding=5) uniform sampler2D u_land;\n" \
"vec2 land(vec2 p) { return textureLod(u_land, (p - u_map.xy) * u_map.zw, 0.0).rg; }\n"
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
/* the snow in the air, looked through step by step, at half the size */
static const char *FS =
"#version 450 core\n" PLACE_GLSL WIND_GLSL
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler3D u_noise; uniform vec4 u_run, u_much; uniform vec2 u_size; uniform int u_steps, u_taps; out vec4 o;\n"       /* the numbers of steps come from outside, so that the driver need not unroll them; u_run: how far the streams, the fine ones and the clouds have come, and seconds */
"float snow(vec3 p, float turn, out float lit) {\n"
"  vec2 D = u_wind.xy, l = land(p.xz); float g = min(l.r, u_hero.y + 900.0), up = g - p.y; lit = 1.0; if (up < 0.0) up = 0.0;\n"
"  float gust = clamp(wind_at(p.xz) / 1.9, 0.0, 1.3); vec3 q = vec3(dot(p.xz, D), up, dot(p.xz, vec2(-D.y, D.x)));\n"
"  q.z += 90.0 * sin(q.x / 1300.0 - u_run.w * 1.1);\n"
"  vec3 c = vec3(q.x / 3000.0 - u_run.x, up / 950.0 + 0.05 * u_run.w, q.z / 760.0), f = vec3(q.x / 1150.0 - u_run.y, up / 330.0 - 0.11 * u_run.w, q.z / 250.0);\n"
"  float a = textureLod(u_noise, c, 0.0).r, b = textureLod(u_noise, f, 0.0).g, n = 0.56 * a + 0.44 * b, m = textureLod(u_noise, vec3(q.x / 5600.0 - u_run.z, up / 2900.0, q.z / 3700.0), 0.0).b;\n"
"  float over = textureLod(u_noise, c + vec3(-0.02, 0.10, 0.03), 0.0).r; lit = clamp(0.52 + 1.9 * (a - over) + 0.0007 * up, 0.0, 1.0);\n"
/* what the wind meets first: a roof or a tree upwind lets its snow go, and what is lower behind it lies in its lee */
"  float plume = 0.0, lee = 0.0; for (int i = 0; i < u_taps; i++) { float L = i == 0 ? 120.0 : i == 1 ? 360.0 : 800.0; L *= 0.75 + 0.5 * turn; float top = land(p.xz - D * L).g, h = p.y - top; if (top > g - 240.0) continue;\n"
"    float w = 45.0 + 0.17 * L, e = (h + 25.0 - 0.10 * L) / w; plume += exp(-e * e) * exp(-L / 520.0); lee = max(lee, smoothstep(40.0, 200.0, h) * exp(-L / 700.0)); }\n"
"  vec2 r = p.xz - u_hero.xz; float x = dot(r, D), y = dot(r, vec2(-D.y, D.x)), s = 62.0 + 0.16 * max(x, 0.0); if (x > -30.0) lee = max(lee, exp(-y * y / (s * s)) * exp(-max(x, 0.0) / 420.0) * (1.0 - smoothstep(430.0, 620.0, u_hero.y - p.y)));\n"
"  float low = exp(-up / (55.0 + 190.0 * gust)) * smoothstep(0.43, 0.70, n) * gust * (1.0 - 0.80 * lee), wall = smoothstep(0.40, 0.72, 0.68 * m + 0.32 * n) * exp(-up / 1250.0) * gust * gust * (1.0 - 0.35 * lee);\n"
"  return u_much.x * exp(-up / 2200.0) + u_much.y * low + u_much.z * wall + u_much.w * plume * smoothstep(0.36, 0.66, n) * gust;\n"
"}\n"
"void main() {\n"
"  ivec2 px = min(ivec2(gl_FragCoord.xy) * 2, ivec2(u_size) - 1); float d = texelFetch(u_depth, px, 0).r, far_ = d > 0.0 ? 4.0 / d : 15000.0;\n"
"  vec3 eye = -(u_back * u_t), dir = u_back * vec3(((vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy) / u_p.z, 1.0); float top = u_hero.y - 2100.0, z1 = far_, z0 = dir.y > 0.02 ? max((top - eye.y) / dir.y, 1200.0) : 1200.0;\n"
"  z0 = max(z0, z1 - 5200.0); if (z0 >= z1) z0 = z1 - 60.0; float len = length(dir), turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), through = 1.0, was = 1.0; vec3 sum = vec3(0.0); int N = u_steps;\n"
"  for (int i = 0; i < N; i++) {\n"         /* the steps get shorter towards the ground, there the streams are thin */
"    float now = 1.0 - (float(i) + 1.0) / float(N); now *= sqrt(now); float at = mix(was, now, turn), wide = (was - now) * (z1 - z0) * len; was = now;\n"
"    vec3 p = eye + dir * (z1 - at * (z1 - z0)); float lit, k = 1.0 - exp(-snow(p, turn, lit) * wide * 0.001); sum += through * k * mix(vec3(0.70, 0.76, 0.87), vec3(0.96, 0.975, 1.0), lit); through *= 1.0 - k; if (through < 0.02) break;\n"
"  }\n"
"  float back = smoothstep(0.55, -0.15, (float(px.y) + 0.5) / u_size.y), veil = back * 0.36 * u_much.x * 4.0 * clamp(u_wind.z / 1.8, 0.4, 1.2); veil = min(veil, 0.45); sum += through * veil * vec3(0.90, 0.925, 0.965); through *= 1.0 - veil;\n"        /* what is further away is whiter still */
"  vec3 q = eye + dir * z1 - u_hero; float most = mix(0.80, 0.36, (1.0 - smoothstep(130.0, 230.0, length(q.xz))) * smoothstep(-20.0, -50.0, q.y) * (1.0 - smoothstep(560.0, 700.0, -q.y))); if (d <= 0.0) { sum = mix(sum + through * vec3(0.86, 0.89, 0.94), vec3(0.86, 0.89, 0.94), 0.6); through = 0.0; most = 1.0; } if (1.0 - through > most) { sum *= most / (1.0 - through); through = 1.0 - most; }\n"          /* he can always find his way */
"  o = vec4(sum, 1.0 - through);\n"
"}\n";
static const char *JFS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_air; uniform vec2 u_size; out vec4 o;\n"
"float deep(ivec2 p) { return 4.0 / max(texelFetch(u_depth, clamp(p, ivec2(0), ivec2(u_size) - 1), 0).r, 1e-4); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy), end = textureSize(u_air, 0) - 1; float z = deep(px), n = 0.0; vec2 at = gl_FragCoord.xy * 0.5 - 0.5; ivec2 mid = ivec2(floor(at + 0.5)); o = vec4(0.0);\n"
"  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { ivec2 q = clamp(mid + ivec2(i, j), ivec2(0), end); vec2 e = vec2(q) - at; float k = exp(-dot(e, e) * 0.75 - abs(deep(q * 2) - z) / 90.0) + 1e-5; o += k * texelFetch(u_air, q, 0); n += k; }\n"
"  o /= n;\n"
"}\n";
/* snow that sticks to walls and trunks where the wind blows against them */
static const char *SFS =
"#version 450 core\n" PLACE_GLSL
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler3D u_noise; uniform vec4 u_stick; out vec4 o;\n"       /* the way of the wind, how much sticks */
"vec3 place(ivec2 px) { float z = 4.0 / max(texelFetch(u_depth, px, 0).r, 1e-6); return u_back * (vec3(((vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy) / u_p.z, 1.0) * z - u_t); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); if (texelFetch(u_depth, px, 0).r <= 0.0) discard; vec3 w = place(px);\n"
"  vec3 ax = place(px + ivec2(1, 0)) - w, bx = w - place(px - ivec2(1, 0)), ay = place(px + ivec2(0, 1)) - w, by = w - place(px - ivec2(0, 1)); vec3 n = normalize(cross(dot(ax, ax) < dot(bx, bx) ? ax : bx, dot(ay, ay) < dot(by, by) ? ay : by));\n"
"  if (dot(n, u_back[2]) > 0.0) n = -n; if (abs(n.y) > 0.45 || abs(dot(n, u_back[2])) > 0.9925) discard;\n"        /* people and animals are flat pictures that face the camera */
"  float sharp = 1.0 - smoothstep(0.25, 0.8, (abs(dot(n, ax)) + abs(dot(n, bx)) + abs(dot(n, ay)) + abs(dot(n, by))) / (0.5 * (min(length(ax), length(bx)) + min(length(ay), length(by)))));\n"
"  float against = smoothstep(0.20, 0.75, -dot(n.xz, u_stick.xy)) * sharp; if (against <= 0.0) discard;\n"
"  vec2 l = land(w.xz + n.xz * 110.0); float up = l.r - w.y; if (up < 8.0 || up > 2500.0) discard; vec2 s = vec2(dot(w.xz, normalize(vec2(-n.z, n.x))), w.y);\n"
"  float a = textureLod(u_noise, vec3(s / vec2(1900.0, 1100.0), 0.35), 0.0).r, b = textureLod(u_noise, vec3(s / vec2(640.0, 380.0), 0.7), 0.0).g, c = textureLod(u_noise, vec3(s / 70.0, 0.1), 0.0).b, h = 0.60 * a + 0.32 * b + 0.05 * c + 0.42 * exp(-up / 120.0);\n"
"  float rim = mix(0.95, 0.38, u_stick.z), k = smoothstep(rim - 0.07, rim + 0.09, h), thick = smoothstep(rim - 0.05, rim + 0.30, h); k *= against * mix(0.72, 1.0, thick); if (k <= 0.004) discard;\n"
"  o = vec4(mix(vec3(0.76, 0.80, 0.88), vec3(0.89, 0.90, 0.925), thick) + 0.05 * (c - 0.5), 0.95 * k);\n"
"}\n";
/* single flakes: they fly with the wind, each class of size at its own speed */
static const char *AVS =
"#version 450 core\n"
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n"
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n" WIND_GLSL
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_mid; uniform vec4 u_way[4]; uniform vec4 u_look; layout(binding=5) uniform sampler2D u_land; uniform vec4 u_map; out vec2 f_c; flat out float f_a;\n"    /* u_way: how far each class has come (x, y, z); u_look: seconds, size of a dot, speed on the ground, speed down */
"vec3 see(vec3 w) { vec3 v = u_r * w + u_t; return vec3(u_p.xy + v.xy * u_p.z / v.z, v.z); }\n"
"void main() {\n"
"  const vec2 corner[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1)); uint id = uint(gl_InstanceID); vec4 a = rnd(id * 3u + 11u), b = rnd(id * 7919u + 5u); int k = int(id & 3u);\n"
"  const vec3 box = vec3(7600.0, 2400.0, 7600.0); vec3 at = a.xyz + u_way[k].xyz, lo = u_mid / box; vec3 w = (lo + fract(at - lo) - 0.5) * box;\n"
"  float ph = b.x * 6.283, t = u_look.x; w += vec3(sin(t * (2.3 + b.y) + ph), 0.8 * sin(t * (3.1 + b.z) + ph * 2.0), cos(t * (1.9 + b.w) + ph * 1.7)) * 34.0;\n"
"  f_c = vec2(0.0); f_a = 0.0; gl_Position = vec4(0.0, 0.0, -1.0, 1.0); float g = wind_at(w.xz) / 1.9; if (b.w > 0.34 + 0.72 * g) return;\n"          /* a gust brings more of them */
"  vec2 uv = (w.xz - u_map.xy) * u_map.zw; if (w.y > textureLod(u_land, uv, 0.0).r + 30.0) return;\n"
"  float speed = 0.85 + 0.10 * float(k); vec3 fly = vec3(u_wind.x * u_look.z, u_look.w, u_wind.y * u_look.z) * speed; vec3 p = see(w), p2 = see(w - fly * mix(0.012, 0.024, b.z)); if (p.z < 1500.0 || p2.z < 1500.0) return;\n"
"  float big = pow(a.w, 4.0), r = mix(0.62, 1.75, 0.3 * b.y + 0.7 * big) * 9000.0 / p.z, show = max(r, 0.55 * u_look.y); vec2 along = p.xy - p2.xy; float len = length(along); vec2 x = len > 0.01 ? along / len : vec2(1.0, 0.0), n = vec2(-x.y, x.x), c = corner[gl_VertexID];\n"
"  vec2 s = 0.5 * (p.xy + p2.xy) + c.x * (show + len * 0.5) * x + c.y * show * n; f_c = c; f_a = min(1.0, r * r / (show * show)) * 0.95 / (1.0 + 0.16 * len / show); vec3 e = (w - u_mid) / box; e = 1.0 - smoothstep(vec3(0.42), vec3(0.5), abs(e)); f_a *= e.x * e.z * e.y;\n"
"  gl_Position = vec4((s / vec2(512.0, 256.0) - 1.0) * p.z, 4.0, p.z);\n"
"}\n";
static const char *AFS = "#version 450 core\nin vec2 f_c; flat in float f_a; out vec4 o;\nvoid main() { float a = f_a * (1.0 - smoothstep(0.35, 1.0, abs(f_c.y))) * (1.0 - smoothstep(0.55, 1.0, abs(f_c.x))); if (a < 0.006) discard; o = vec4(0.97, 0.98, 1.0, a); }\n";

static GLuint prog, join, stick, fprog, vao, t_dep, t_air, dfbo, afbo; static int W, H;
static int init(void) {
    static int done; if (done) return done > 0;
    u32 t0 = SDL_GetTicks(); done = -1; prog = glr_program(VS, FS, "blizzard"); join = glr_program(VS, JFS, "blizzard on the picture"); stick = glr_program(VS, SFS, "snow on walls"); fprog = glr_program(AVS, AFS, "driven snow"); if (!prog || !join || !stick || !fprog) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &dfbo); gl.GenFramebuffers(1, &afbo); rt_log("blizzard: shaders ready in %u ms\n", SDL_GetTicks() - t0); done = 1; return 1;
}
static GLuint sheet(GLenum store, int w, int h) { GLuint t; gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, store, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); return t; }

/* ------------------------------------------------------------ drawing */
static void at_place(GLuint p, const view_t *v) {
    gl.UseProgram(p); gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_back"), 1, 0, v->back); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(p, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_hero"), (float)(s32)RD32(HERO), (float)(s32)RD32(HERO + 4), (float)(s32)RD32(HERO + 8)); gl.Uniform4f(gl.GetUniformLocation(p, "u_map"), lx, lz, 1 / (lw * lstep), 1 / (lh * lstep)); gl.Uniform2f(gl.GetUniformLocation(p, "u_size"), (float)W, (float)H);
    gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_land); gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE0);
}
static double way[4][3]; static float run[3];
void blizzard_draw(const view_t *v, GLuint fbo) {
    static u32 last; int w = (v->x2 - v->x1) * v->s, h = (v->y2 - v->y1) * v->s, i, k; float dt = (vblank_count - last > 30 ? 30 : vblank_count - last) / 60.0f, over = 1300 + 1500 * wind_strength, down = 620, eye[3], ahead, mid[3], fury = blizzard_fury(), t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), much; const float *m = v->m;
    last = vblank_count; if (!land || !init()) return;
    static int part = -1; if (part < 0) part = getenv("HMBTN_BLIZPART") ? atoi(getenv("HMBTN_BLIZPART")) : 7;       /* tests: 1 walls, 2 the air, 4 flakes */
    make_land(); if (!t_land || !hotspring_noise()) return;
    { static const float size[3] = { 3000, 1150, 5600 }, pace[3] = { 0.80f, 1.0f, 0.55f }; for (i = 0; i < 3; i++) run[i] = fmodf(run[i] + dt * over * pace[i] / size[i], 1); }
    for (k = 0; k < 4; k++) { float s = 0.85f + 0.10f * k; way[k][0] = fmod(way[k][0] + dt * s * over * wind_dir[0] / BOX, 1); way[k][1] = fmod(way[k][1] + dt * s * down / 2400, 1); way[k][2] = fmod(way[k][2] + dt * s * over * wind_dir[1] / BOX, 1); }
    if (w != W || h != H) {
        if (t_dep) { gl.DeleteTextures(1, &t_dep); gl.DeleteTextures(1, &t_air); }
        W = w; H = h; t_dep = sheet(GL_DEPTH_COMPONENT32F, w, h); t_air = sheet(GL_RGBA16F, (w + 1) / 2, (h + 1) / 2);
        gl.BindFramebuffer(GL_FRAMEBUFFER, dfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); gl.BindFramebuffer(GL_FRAMEBUFFER, afbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_air, 0);
    }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.BindVertexArray(vao); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    /* on the walls: it has blown all night, and goes on */
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); at_place(stick, v); much = (0.45f + 0.40f * smooth(360, 960, t < 300 ? t + 1440 : t)) * (0.60f + 0.40f * fury) * fminf(AMT(BLIZZARD), 1.2f); gl.Uniform4f(gl.GetUniformLocation(stick, "u_stick"), WIND_AX, WIND_AZ, much, 0);
    gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_3D, hotspring_noise()); gl.ActiveTexture(GL_TEXTURE0);
    gl.Enable(GL_BLEND); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); if (part & 1) gl.DrawArrays(GL_TRIANGLES, 0, 3);
    /* the snow in the air */
    gl.BindFramebuffer(GL_FRAMEBUFFER, afbo); gl.Viewport(0, 0, (w + 1) / 2, (h + 1) / 2); gl.Disable(GL_BLEND); at_place(prog, v); wind_uniforms(prog); gl.Uniform4f(gl.GetUniformLocation(prog, "u_run"), run[0], run[1], run[2], (vblank_count % 1000000) / 60.0f); gl.Uniform4f(gl.GetUniformLocation(prog, "u_much"), 0.10f * (0.45f + 0.55f * fury) * AMT(BLIZZARD), 2.6f * (0.40f + 0.60f * fury) * AMT(BLIZZARD), 0.85f * fury * AMT(BLIZZARD), 2.2f * (0.40f + 0.60f * fury) * AMT(BLIZZARD)); gl.Uniform1i(gl.GetUniformLocation(prog, "u_steps"), 20); gl.Uniform1i(gl.GetUniformLocation(prog, "u_taps"), 3);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); at_place(join, v); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_air); gl.ActiveTexture(GL_TEXTURE0); gl.Enable(GL_BLEND); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); if (part & 2) gl.DrawArrays(GL_TRIANGLES, 0, 3);
    /* and the flakes */
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    { float level = (float)(s32)RD32(HERO + 4); ahead = m[7] > 0.05f ? (level - eye[1]) / m[7] : 9000; mid[0] = eye[0] + m[6] * (ahead - 900); mid[1] = level - 1100; mid[2] = eye[2] + m[8] * (ahead - 900); }
    gl.UseProgram(fprog); gl.UniformMatrix3fv(gl.GetUniformLocation(fprog, "u_r"), 1, 1, m); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_mid"), mid[0], mid[1], mid[2]);
    { float q[4][4]; for (k = 0; k < 4; k++) { for (i = 0; i < 3; i++) q[k][i] = (float)way[k][i]; q[k][3] = 0; } gl.Uniform4fv(gl.GetUniformLocation(fprog, "u_way"), 4, q[0]); }
    gl.Uniform4f(gl.GetUniformLocation(fprog, "u_look"), (vblank_count % 1000000) / 60.0f, 1.0f / v->s, over, down); gl.Uniform4f(gl.GetUniformLocation(fprog, "u_map"), lx, lz, 1 / (lw * lstep), 1 / (lh * lstep)); gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_land); gl.ActiveTexture(GL_TEXTURE0); wind_uniforms(fprog);
    gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
    if (part & 4) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, (int)(FLAKES * (0.35f + 0.65f * fury)) * port_amount[AM_BLIZZARD] / 100, 0);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}

/* ------------------------------------------------------------ the howl */
/* Wind hisses in the snow, and howls round corners and roofs: each has its own pitch, which
 * rises with the gust and falls again. All of it is noise through filters. */
typedef struct { float lo, bp; } filt_t;
static float band(filt_t *f, float x, float hz, float q) { float k = 2 * sinf(3.14159f * hz / RATE), hi; f->lo += k * f->bp; hi = x - f->lo - q * f->bp; f->bp += k * hi; return f->bp; }
void blizzard_sound(s16 *pcm, int frames) {
    static filt_t roar[2], hiss[2], pipe[3][2]; static u32 s = 0x2545F491u; static float loud, blow, ph[3]; int i, c, k; float to = blizzard_ready() ? spu_master() : 0, dl = (to - loud) / frames, target = blizzard_ready() ? wind_at((float)(s32)RD32(HERO), (float)(s32)RD32(HERO + 8)) / 1.9f : 0;
    if (to <= 0 && loud <= 0.0005f) { loud = 0; return; }
    if (target > 1.3f) target = 1.3f;
    for (i = 0; i < frames; i++, loud += dl) {
        float hz[3], amp[3];
        blow += (target - blow) * 0.000035f;
        for (k = 0; k < 3; k++) { static const float rate[3] = { 0.13f, 0.21f, 0.09f }, base[3] = { 290, 445, 690 }; float w; ph[k] += rate[k] / RATE; if (ph[k] > 1) ph[k] -= 1; w = 0.5f + 0.5f * sinf(6.2832f * ph[k]); hz[k] = base[k] * (0.72f + 0.55f * blow + 0.16f * w); amp[k] = blow * blow * (0.25f + 0.75f * w); }
        for (c = 0; c < 2; c++) {
            float x, y; s ^= s << 13; s ^= s >> 17; s ^= s << 5; x = (float)(s32)s / 2147483648.0f;
            y = 3400 * (0.30f + 0.9f * blow) * band(&roar[c], x, 95 + 150 * blow, 0.9f) + 310 * blow * band(&hiss[c], x, 2600 + 1500 * blow, 1.3f);
            for (k = 0; k < 3; k++) y += (k == 2 ? 105 : k ? 170 : 210) * amp[k] * band(&pipe[k][c], x, hz[k], 0.035f);
            y = pcm[i * 2 + c] + y * 3.7f * loud; pcm[i * 2 + c] = (s16)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
        }
    }
    loud = to;
}
