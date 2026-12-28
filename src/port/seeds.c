/* Dandelion seeds. The dandelions stand among the other flowers (flowers.c), some in
 * bloom, some as white clocks. In a gust a clock lets go of a few seeds; each hangs
 * under its umbrella of fine hairs, rises in the gusts and over the slopes, sinks when
 * the air is still, and comes to rest somewhere else. Whoever brushes past a clock
 * shakes some loose. The clocks only give when it is dry and by day; a real one
 * shuts in the rain and at night. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "amount.h"
#include "seeds.h"
#include "flowers.h"
#include "water.h"
#include "wind.h"
#include "wet.h"
#include "mirror.h"
#include "dew.h"
#include "sun.h"

int port_seeds = 1;
#define SEASON  0x80070CF2u
#define HERO    0x80071B00u
#define HOUR    0x80070CF8u
#define PI 3.14159265f
#define DT (1 / 60.0f)
#define MOST 900
#define EACH 70.0f              /* about so many seconds pass until a clock lets go again, in a middling wind */

static u32 seed = 0x5EED1234u;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

static struct { int w, h, fresh; float x, z, step, *y; } land;
void seeds_ground(int w, int h, float x, float z, float step, const float *height) {
    free(land.y); land.w = w; land.h = h; land.x = x; land.z = z; land.step = step; land.fresh = 1;
    land.y = malloc(sizeof(float) * w * h); if (!land.y) { land.w = land.h = 0; return; }
    memcpy(land.y, height, sizeof(float) * w * h);
}
static int cell(float x, float z) { int i = (int)floorf((x - land.x) / land.step), j = (int)floorf((z - land.z) / land.step); return land.w && i >= 0 && j >= 0 && i < land.w && j < land.h ? j * land.w + i : -1; }

enum { GONE, FLIES, LIES };
typedef struct { float p[3], v[3], tilt, own, phase, life, grow; int state; } seed_t;
static seed_t fly[MOST]; static float clock_, brushed[256]; static int was_map = -1, let_go, by_him;
MIRROR_WALKERS
#define hero men__[who__]
#define walk pace__[who__]

static void loose(const float *head, float push_x, float push_z, float up) {
    int i; float a = among(0, 2 * PI), e = among(-0.3f, 1.2f);       /* one after the other */
    for (i = 0; i < MOST; i++) if (fly[i].state == GONE) {
        seed_t *f = &fly[i]; memset(f, 0, sizeof *f);
        f->p[0] = head[0] + cosf(a) * cosf(e) * 20; f->p[1] = head[1] - sinf(e) * 20; f->p[2] = head[2] + sinf(a) * cosf(e) * 20;
        f->v[0] = push_x * among(0.4f, 1.6f) + cosf(a) * 55; f->v[2] = push_z * among(0.4f, 1.6f) + sinf(a) * 55; f->v[1] = -up * among(0.5f, 1.3f);
        f->own = rnd(); f->phase = among(0, 2 * PI); f->life = among(9, 26); f->state = FLIES; f->grow = -among(0, 1.3f); let_go++; return;
    }
}

static int giving(int rain) {       /* do the clocks stand open? */
    int h = RD16(HOUR); return !rain && h >= 7 && h < 18 && wet_plants() < 0.25f && dew_plants() < 0.25f;
}
static float lively(void) { int s = flowers_season(); return s == 0 ? 1.0f : s == 1 ? 0.75f : 0.5f; }

static void live(seed_t *f, int wet) {
    nearest_to(f->p[0], f->p[2]); float gust = wind_at(f->p[0], f->p[2]), calm = 0.35f * wind_strength, eddy = 0.55f * sinf(clock_ * (0.21f + 0.17f * f->own) + f->own * 40), wx = wind_dir[0] * cosf(eddy) - wind_dir[1] * sinf(eddy), wz = wind_dir[0] * sinf(eddy) + wind_dir[1] * cosf(eddy), fast = 38 + 270 * gust, high, sink, ax, az, away, pace; int c = cell(f->p[0], f->p[2]), k;
    if (f->grow < 0) { f->grow += DT; return; }
    if (f->state == LIES) { f->grow -= DT / 2.5f; if (f->grow <= 0) f->state = GONE; return; }
    if (c < 0) { f->grow -= DT / 0.8f; if (f->grow <= 0) { f->state = GONE; return; } }        /* over the edge of the land */
    else f->grow = fminf(f->grow + DT / 0.25f, 1);
    high = c < 0 ? 200 : land.y[c] - f->p[1]; f->life -= DT; f->phase += (1.3f + 0.8f * f->own) * DT;
    sink = 13 + 9 * f->own + 16 * sinf(f->phase * 0.37f + f->own * 9) - clampf((gust - calm) / fmaxf(wind_strength, 0.2f), -0.2f, 1) * 85;        /* the gusts carry it up */
    if (f->life < 0) sink = 34 + 14 * f->own;                                                                 /* then it has had its flight */
    else if (high < 60) sink -= 26; else if (high > 430) sink += (high - 430) * 0.12f;
    if (wet) { sink = 230; fast *= 0.5f; }
    if (c >= 0 && f->life > 0 && !wet) { int d = cell(f->p[0] + f->v[0] * 0.9f, f->p[2] + f->v[2] * 0.9f); if (d >= 0 && land.y[d] < f->p[1] + 50) sink -= fminf(f->p[1] + 50 - land.y[d], 220) * 0.7f; }     /* up the slope, and over the roof */
    f->v[0] += (wx * fast - f->v[0]) * 1.3f * DT; f->v[2] += (wz * fast - f->v[2]) * 1.3f * DT; f->v[1] += (sink - f->v[1]) * 1.1f * DT;
    ax = f->p[0] - hero[0]; az = f->p[2] - hero[2]; away = hypotf(ax, az) + 1; pace = hypotf(walk[0], walk[2]);
    if (pace > 40 && away < 150 && f->p[1] > hero[1] - 420 && f->p[1] < hero[1] + 30) { float q = (1 - away / 150) * 2.6f * DT; f->v[0] += (walk[0] * 0.5f + ax / away * 130) * q; f->v[2] += (walk[2] * 0.5f + az / away * 130) * q; f->v[1] -= pace * 0.3f * q; }     /* the air he pushes aside */
    for (k = 0; k < 3; k++) f->p[k] += f->v[k] * DT;
    f->tilt += (clampf((wx * fast - f->v[0]) * 0.004f + 0.17f * sinf(f->phase * 1.9f), -0.6f, 0.6f) - f->tilt) * 2.5f * DT;
    c = cell(f->p[0], f->p[2]); if (c >= 0 && f->p[1] > land.y[c] - 14) { f->p[1] = land.y[c] - 14; if (f->life < 0 || wet) f->state = LIES; else if (f->v[1] > 0) f->v[1] = 0; }
}

static void step(int rain) {
    static u32 last; MIRROR(MR_SEEDS, last, PIECE(fly), PIECE(brushed), PIECE(seed), PIECE(clock_), PIECE(last)); if (mirror_new) { guard_list(fly, sizeof *fly, MOST, 0, 0); guard_floats(brushed, sizeof brushed, 1e6f); guard_floats(&clock_, 4, 1e9f); } u32 d = vblank_count - last; int i, k, n = flowers_clocks(), open; float at[3], q[3], gives; last = vblank_count; if (d > 120) d = 1; if (!d) return;
    for (k = 0; k < 3; k++) at[k] = (float)(s32)RD32(HERO + k * 4);
    who__ = 0; walkers(at, d);
    open = giving(rain); gives = open ? lively() * AMT(SEEDS) / EACH * DT * 3 : 0;
    for (; d; d--) {
        clock_ += DT; if (clock_ > 7200) clock_ -= 7200;
        for (i = 0; i < n && open; i++) {
            float g;
            if (rnd() < gives) {        /* all over the land, wherever he is */
                flowers_clock(i, q); g = wind_at(q[0], q[2]) / fmaxf(wind_strength, 0.2f); if (rnd() * 1.5f > g * g) continue;
                for (k = 1 + (int)(rnd() * rnd() * 4); k > 0; k--) loose(q, wind_dir[0] * g * 60, wind_dir[1] * g * 60, 30);
            }
        }
        for (i = 0; i < n && i < 256; i++) if (brushed[i] > 0) brushed[i] -= DT;
        for (i = 0; i < MOST; i++) if (fly[i].state != GONE) live(&fly[i], rain);
    }
    for (who__ = 0; who__ <= two__; who__++) if (open && port_amount[AM_SEEDS] > 0 && hypotf(walk[0], walk[2]) > 40) for (i = 0; i < n && i < 256; i++) {        /* he brushes past one */
        if (brushed[i] > 0) continue; flowers_clock(i, q); if (hypotf(q[0] - hero[0], q[2] - hero[2]) > 95 || fabsf(q[1] - hero[1]) > 260) continue;
        brushed[i] = 25; by_him++; for (k = 3 + (int)(rnd() * 4); k > 0; k--) loose(q, walk[0] * 0.25f, walk[2] * 0.25f, 75);
    }
    who__ = 0; TRACE('d', fly, MOST, state);
}

/* he comes to a place: some are on their way already */
static void settle(int rain) {
    int i, k, n = flowers_clocks(), many; float q[3];
    memset(fly, 0, sizeof fly); memset(brushed, 0, sizeof brushed); seed = 0x5EED1234u ^ (u32)RD32(AREA_MAP) * 40503u ^ (u32)RD16(SEASON + 2) * 2654435761u ^ (u32)RD16(HOUR) * 7919u; if (!seed) seed = 1;
    many = n && giving(rain) ? (int)(n * lively() * AMT(SEEDS) * 0.62f) : 0; if (many > MOST / 2) many = MOST / 2;
    for (i = 0; i < many; i++) {
        seed_t *f = &fly[i]; float t = among(0, 14); int c; flowers_clock((int)(rnd() * n), q); loose(q, 0, 0, 0); if (f->state == GONE) break;
        f->p[0] += (wind_dir[0] + among(-0.4f, 0.4f)) * t * 90; f->p[2] += (wind_dir[1] + among(-0.4f, 0.4f)) * t * 90; f->life -= t * 0.6f; c = cell(f->p[0], f->p[2]); if (c < 0) { f->state = GONE; continue; }
        f->p[1] = fminf(f->p[1], land.y[c]) - among(20, 60 + 22 * t); f->grow = 1; for (k = 0; k < 3; k += 2) f->v[k] = wind_dir[k / 2] * 80;
    }
}

int seeds_ready(void) { return gpu_gl && port_seeds && flowers_ready() && flowers_clocks() > 0; }

/* ------------------------------------------------------------ drawing */
typedef struct { float p[4], own[4]; } inst_t;        /* where, how large; tilt, own number, how visible, where the hairs point */
static inst_t inst[MOST]; static GLuint prog, vao, ibo;
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec4 own;\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform float u_soft;\n"
TREE_SHADOW_GLSL WIND_GLSL SUN_GLSL
"out vec2 f_uv; flat out vec4 f_own; flat out vec3 f_light;\n"
"void main() {\n"
"  vec2 e = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; float c = cos(own.x), s = sin(own.x);\n"
"  vec3 v = u_r * at.xyz + u_t; vec2 q = vec2(e.x * c - e.y * s, e.x * s + e.y * c) * at.w; v.xy += q;\n"
"  vec2 o = u_p.xy * v.z + v.xy * u_p.z; gl_Position = vec4(o / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  float shut = u_sunk.x > 0.5 ? sun_shadow(at.xyz, vec3(0.0), own.y * 6.283, 5) : tree_shadow(at.xyz);\n"
"  f_light = u_sunk.x > 0.5 ? mix(u_lit, u_dark, shut) : mix(vec3(1.0), vec3(0.58, 0.61, 0.70), shut);\n"
"  f_uv = vec2(e.x, -e.y); f_own = own;\n"         /* up is up */
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_uv; flat in vec4 f_own; flat in vec3 f_light; out vec4 o;\n"
"void main() {\n"
"  float w = max(fwidth(f_uv.x), 0.004);\n"
/* the umbrella, seen a little from above: hairs from the middle out, thicker at the rim */
"  vec2 d = f_uv - vec2(0.0, 0.34); d.y /= 0.52; float r = length(d) / 0.90, a = atan(d.y, d.x);\n"
"  float hair = pow(abs(cos(a * 9.0 + f_own.y * 6.0)), 6.0), seen = clamp(1.0 - w * 9.0, 0.0, 1.0);\n"
"  float shade = mix(0.42 + 0.20 * smoothstep(0.35, 0.95, r), 0.12 + 0.88 * hair, seen) * (1.0 - smoothstep(1.0 - 2.5 * w, 1.0 + w, r));\n"
"  shade = max(shade, 0.95 * (1.0 - smoothstep(0.10, 0.10 + 1.6 * w, length(f_uv - vec2(0.0, 0.34)))));\n"
/* the thread and the seed at its end */
"  float on = step(-0.70, f_uv.y) * step(f_uv.y, 0.34), thread = on * (1.0 - smoothstep(0.02, 0.02 + 1.3 * w, abs(f_uv.x))) * clamp(0.075 / w, 0.25, 0.8);\n"
"  vec2 g = (f_uv - vec2(0.0, -0.76)) / vec2(0.085, 0.20); float grain = 1.0 - smoothstep(1.0 - 5.0 * w, 1.0 + 9.0 * w, length(g));\n"
"  vec3 c = mix(vec3(0.97, 0.98, 1.0), vec3(0.93, 0.94, 0.90), step(shade, thread)); float k = max(shade, thread); c = mix(c, vec3(0.44, 0.31, 0.17), grain); k = max(k, 0.9 * grain);\n"
"  k *= f_own.z; if (k < 0.01) discard; o = vec4(min(c * f_light * 1.06, vec3(1.0)), k);\n"
"}\n";

static int init(void) {
    static int done; int i;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "seeds"); if (!prog) return 0;
    gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &ibo); gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    gl.VertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof *inst, (void *)offsetof(inst_t, p)); gl.VertexAttribPointer(1, 4, GL_FLOAT, 0, sizeof *inst, (void *)offsetof(inst_t, own));
    for (i = 0; i < 2; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribDivisor(i, 1); }
    done = 1; return 1;
}

void seeds_draw(const view_t *v, int sunny, int trees, int rain) {
    int i, n = 0, map = (int)RD32(AREA_MAP); static int log_on = -1;
    if (map != was_map) { if (!land.fresh) return; was_map = map; settle(rain); } land.fresh = 0;
    if (!init()) return;
    step(rain);
    for (i = 0; i < MOST; i++) {
        const seed_t *f = &fly[i]; const float *p = f->p; inst_t *o = &inst[n]; float x, y, z; if (f->state == GONE || f->grow < 0.02f) continue;
        z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2]; if (z < v->h * 0.5f) continue;
        x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z;
        if (x < v->x1 - 12 || x > v->x2 + 12 || y < v->y1 - 12 || y > v->y2 + 12) continue;
        memcpy(o->p, p, 12); o->p[3] = 25.0f * (0.88f + 0.24f * f->own); o->own[0] = f->tilt; o->own[1] = f->own; o->own[2] = f->grow * 0.95f; o->own[3] = 0; n++;
    }
    if (log_on < 0) log_on = getenv("HMBTN_SEEDLOG") != 0;
    if (log_on && vblank_count % 30 < 2) { int all = 0, near_ = 0; float hi = 0; for (i = 0; i < MOST; i++) if (fly[i].state) { int c = cell(fly[i].p[0], fly[i].p[2]); all++; near_ += hypotf(fly[i].p[0] - hero[0], fly[i].p[2] - hero[2]) < 700; if (c >= 0) hi = fmaxf(hi, land.y[c] - fly[i].p[1]); }
        rt_log("seeds: he is at %.0f,%.0f; %d clocks, open %d, %d in the air, %d in the picture, %d near him, highest %.0f; %d let go so far, he shook %d clocks\n", hero[0], hero[2], flowers_clocks(), giving(rain), all, n, near_, hi, let_go, by_him); }
    if (!n) return;
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *inst * n, inst, GL_STREAM_DRAW);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(0);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.UseProgram(prog); gl.BindVertexArray(vao);
#define U(name) gl.GetUniformLocation(prog, name)
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(U("u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(U("u_trees"), 0);
    gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h);
    gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, n, 0);
#undef U
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
