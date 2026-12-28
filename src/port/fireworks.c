/* The fireworks. On that night the game plays a launch and a bang, picks a colour and
 * fills the whole picture with it. Its timing, its sounds and its colours stay; here a
 * rocket climbs from behind the mountain on the launch, and bursts on the bang. Every
 * burst lights the land and the people in its colour, from its own side, and leaves a
 * little smoke that the next one lights. A small one or two go up along with it. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "fireworks.h"
#include "lights.h"
#include "wind.h"
#include "sun.h"

int port_fireworks = 1;
#define VARS  0x80129560u           /* the variables of the game's events */
#define PI    3.14159265f
#define FAR_  13500.0f              /* so far away from who looks: behind the mountain, before the painted sky */
#define SEA_PLACE 44                /* the festival at the beach: seen from above, there is no sky in the picture. They burst low over the water, and are mirrored in it */
#define SEA   945.0f
#define LOW   620.0f                /* so high over it */
#define UP    2.2f                  /* seconds from the launch to the bang */
#define SHELLS 10

enum { PEONY, CHRYS, WILLOW, PALM, RING, TWICE, KINDS };
static const struct { int stars, turns; float size, life, trail; } KIND[KINDS] = {
    { 230, 0, 1.00f, 2.1f, 0.16f }, { 190, 0, 1.08f, 2.7f, 0.50f }, { 150, 0, 1.00f, 4.2f, 1.15f }, { 26, 0, 1.10f, 2.9f, 0.85f }, { 72, 0, 0.92f, 2.1f, 0.20f }, { 260, 0, 1.02f, 2.4f, 0.22f },
};
typedef struct { int on, placed, burst, kind, lead; float age, late, since, from[3], to[3], z, size, col[3], col2[3], own; } shell_t;        /* age: since the launch; since: since the bang; late: after its leader's */
static shell_t shell[SHELLS]; static u32 seed = 77; static float clock_; static int inside, due, W, H, sea; static view_t seen;
static GLuint prog, lprog, gprog, vao, t_dep, t_day, dfbo, cfbo;

static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }

/* ------------------------------------------------------------ the game's own cues */
int fest_dice(u32 *keep, u32 timer); void fest_burst(void);
static void launch(void) {
    int i, k, extra; { u32 d; if (fest_dice(&d, 7777)) { seed = RD32(GP + 28) | 1; WR32(GP + 28, d); } }        /* at a festival for two both see the same */
    extra = rnd() < 0.55f ? rnd() < 0.35f ? 2 : 1 : 0; if (!seed) seed = 1;
    for (k = 0; k <= extra; k++) {
        shell_t *s; for (i = 0; i < SHELLS && shell[i].on; i++) ;
        if (i == SHELLS) return;
        s = &shell[i]; memset(s, 0, sizeof *s); s->on = 1; s->lead = !k; s->own = rnd(); s->late = k ? among(0.18f, 0.62f) : 0; s->age = -s->late;
        s->kind = (int)(rnd() * KINDS * 0.9999f); s->size = k ? among(0.50f, 0.66f) : among(0.92f, 1.12f); if (k && s->kind == WILLOW) s->kind = PEONY;
        s->col[0] = s->col[1] = s->col[2] = 0.6f;
    }
}
/* the game's colours are one or two of red, green and blue: here the flame of that metal */
static void colour(float r, float g, float b, float *o) {
    static const float metal[7][3] = { { 1.00f, 0.16f, 0.10f }, { 0.20f, 1.00f, 0.28f }, { 1.00f, 0.66f, 0.18f }, { 0.22f, 0.42f, 1.00f }, { 0.86f, 0.26f, 1.00f }, { 0.22f, 0.92f, 1.00f }, { 1.00f, 0.92f, 0.78f } };
    float m = fmaxf(r, fmaxf(g, b)) - 50; int k = (r > m) | (g > m) << 1 | (b > m) << 2; memcpy(o, metal[k ? k - 1 : 6], 12);
}
static void bang(void) {
    int i; float c[3], q[3];
    colour((float)RD32(VARS + ((u32)inside - 1 + 1) * 4), (float)RD32(VARS + ((u32)inside - 1 + 2) * 4), (float)RD32(VARS + ((u32)inside - 1 + 3) * 4), c);
    for (i = 0; i < SHELLS; i++) if (shell[i].on && !shell[i].burst) {
        shell_t *s = &shell[i]; float a = s->own; memcpy(s->col, c, 12);
        if (!s->lead) colour(a < 0.4f ? 255.0f : 0, a > 0.3f && a < 0.8f ? 255.0f : 0, a > 0.7f ? 255.0f : 0, s->col);
        colour(a > 0.5f ? 255.0f : 0, a < 0.35f || a > 0.8f ? 255.0f : 0, a > 0.2f && a < 0.65f ? 255.0f : 0, q); memcpy(s->col2, q, 12);
        if (s->kind == WILLOW) { s->col[0] = 1.0f; s->col[1] = 0.62f; s->col[2] = 0.22f; }
        if (s->lead) { s->burst = 1; s->since = 0; } else s->burst = 2;          /* 2: on its own clock */
    }
}
void f_800151b4_orig(void);
HOOK_FN(800151b4, prim_add_rect_mode) { if (inside && fireworks_ready()) return; f_800151b4_orig(); }       /* its flash */
void o11_800ee240_orig(void);
OVL_HOOK(11, 800ee240, event_cmd_fireworks_flash) {
    int base = (s16)A1, again = (s16)A0, was = (s32)RD32(VARS + (u32)base * 4);
    u32 dice; int alike = fest_dice(&dice, (u32)was);
    inside = base + 1; o11_800ee240_orig(); if (alike) WR32(GP + 28, dice); if ((s32)RD32(VARS + (u32)base * 4) < was || again) fest_burst();
    if (!again && fireworks_ready()) { if (was + 5 == 0) launch(); if (was + 5 == 330) bang(); }
    inside = 0;
}

/* ------------------------------------------------------------ where they are */
int fireworks_ready(void) { return gpu_gl && port_fireworks; }
void fireworks_begin(void) { due = 0; }
int fireworks_on(void) { int i; for (i = 0; i < SHELLS; i++) if (shell[i].on) return fireworks_ready(); return 0; }
static void out_there(const view_t *v, float x, float y, float z, float *o) {        /* the place in the picture, 0..1 */
    float p[3]; int i; p[2] = z; p[0] = (v->x1 + x * (v->x2 - v->x1) - v->ox) * z / v->h; p[1] = (v->y1 + y * (v->y2 - v->y1) - v->oy) * z / v->h;
    for (i = 0; i < 3; i++) p[i] -= v->t[i];
    for (i = 0; i < 3; i++) o[i] = v->back[i] * p[0] + v->back[i + 3] * p[1] + v->back[i + 6] * p[2];
}
static void live(const view_t *v, float dt) {
    static float last_x = 0.5f; int i; clock_ += dt; if (clock_ > 3600) clock_ -= 3600;
    for (i = 0; i < SHELLS; i++) {
        shell_t *s = &shell[i]; if (!s->on) continue;
        if (!s->placed) {
            float x, y = among(0.13f, 0.21f); int n = 0; do x = among(0.14f, 0.80f); while (fabsf(x - last_x) < 0.17f && ++n < 20);
            if (!s->lead) y += among(-0.03f, 0.10f);
            if (s->kind == WILLOW) y -= 0.03f;
            last_x = x; s->z = FAR_;
            if (sea) {          /* where the look over there comes down to that height */
                static const float open_[3][4] = { { 0.76f, 0.92f, 0.24f, 0.44f }, { 0.10f, 0.30f, 0.60f, 0.70f }, { 0.62f, 0.86f, 0.54f, 0.66f } };        /* where it is all water: beside the boat, before the pier */
                static int at_ = 0; float a[3], b[3]; const float *q; at_ = s->lead ? rnd() < 0.62f ? 0 : 1 + (rnd() < 0.5f) : (at_ + 1 + (rnd() < 0.5f)) % 3; q = open_[at_]; x = among(q[0], q[1]); y = among(q[2], q[3]); out_there(v, x, y, 1000, a); out_there(v, x, y, 2000, b); s->z = b[1] > a[1] + 1 ? 1000 + 1000 * (SEA - LOW - a[1]) / (b[1] - a[1]) : 7000; if (s->z < 1500 || s->z > 12000) s->z = 7000;
                 out_there(v, x, y, s->z, s->to); s->from[0] = s->to[0] + among(-150, 150); s->from[1] = SEA; s->from[2] = s->to[2] + among(-150, 150);
            } else { out_there(v, x, y, s->z, s->to); out_there(v, x + among(-0.05f, 0.05f), 0.80f, s->z, s->from); }
            s->placed = 1;
        }
        s->age += dt;
        if (s->burst == 2 && s->since == 0 && s->age < UP + 0.02f) { if (s->age >= UP) s->since = 1e-3f; }
        else if (s->burst) s->since += dt;
        if (!s->burst && s->age > UP + 1.5f) s->on = 0;            /* the event ended before its bang */
        if (s->since > KIND[s->kind].life + 2.2f) s->on = 0;
    }
}

/* ------------------------------------------------------------ drawing */
static const char *FULL = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
/* every star is a thread of light: where it was a moment ago glows on */
static const char *VS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_org, u_from, u_to, u_col, u_col2, u_wind; uniform vec4 u_time, u_shape; uniform int u_kind; uniform float u_k, u_mirror; layout(binding=1) uniform sampler2D u_depth; out vec3 f_c; out float f_side; out float f_z;\n"       /* u_time: since the bang, since the launch, how long they live, how long a thread; u_shape: size, own number, clock, threads */
"const int SEG = 14;\n"
"float h1(float n) { return fract(sin(n * 12.9898 + u_shape.y * 78.233) * 43758.5453); }\n"
"vec3 rise(float s) { s = clamp(s, 0.0, 1.0); float k = 1.0 - pow(1.0 - s, 1.9); vec3 p = mix(u_from, u_to, k); p.x += sin(s * 9.0 + u_shape.y * 20.0) * 22.0 * u_k * (1.0 - s); return p; }\n"
"vec3 way(int i) {\n"
"  float n = u_shape.w, z = 1.0 - 2.0 * (float(i) + 0.5) / n, a = float(i) * 2.399963, r = sqrt(max(1.0 - z * z, 0.0)); vec3 d = vec3(cos(a) * r, z, sin(a) * r) + (vec3(h1(float(i)), h1(float(i) + 300.0), h1(float(i) + 600.0)) - 0.5) * 0.13;\n"
"  if (u_kind == 4) { a = float(i) / n * 6.2832; float t = 0.55 + 0.9 * h1(7.0), q = 6.2832 * h1(9.0); d = vec3(cos(a), sin(a) * cos(t), sin(a) * sin(t)); d.xz = mat2(cos(q), -sin(q), sin(q), cos(q)) * d.xz; return d * (0.97 + 0.06 * h1(float(i))); }\n"
"  if (u_kind == 5 && i % 3 == 0) return d * 0.46;\n"                         /* a smaller ball inside */
"  if (u_kind == 3) { d.y = -abs(d.y) * 0.8 + 0.25; return normalize(d) * (0.8 + 0.35 * h1(float(i) + 40.0)); }\n"
"  return d * (0.93 + 0.13 * h1(float(i) + 90.0)); }\n"
"vec3 at(vec3 d, float t) { t = max(t, 0.0); float drag = u_kind == 2 ? 2.1 : u_kind == 3 ? 1.9 : 3.1, k = (1.0 - exp(-drag * t)), fall = (u_kind == 2 ? 330.0 : u_kind == 3 ? 300.0 : 190.0) * u_k; return u_to + d * u_shape.x * k + vec3(0.0, fall * (t - k / drag), 0.0) + u_wind * u_k * t * t * 0.5; }\n"
"vec2 onto(vec3 p, out float z) {\n"
"  if (u_mirror > 0.0) { float up = max(u_mirror - p.y, 0.0); p.y = u_mirror + up; p.x += up * 0.055 * (sin(p.z * 0.011 + p.x * 0.007 + up * 0.031 + u_shape.z * 2.3) + 0.6 * sin(up * 0.083 - u_shape.z * 3.7)); }\n"
"  vec3 v = u_r * p + u_t; z = v.z; return (u_p.xy + v.xy * u_p.z / v.z) * u_org.z; }\n"
"void main() {\n"
"  int k = gl_VertexID >> 1, i = gl_InstanceID; float s = float(k) / float(SEG), side = float(gl_VertexID & 1) * 2.0 - 1.0, z, z2, wide = 0.62, glow = 1.0; vec2 a, b; vec3 c; float since = u_time.x;\n"
"  if (u_shape.w < 0.0) {\n"        /* the climbing one: its sparks fall behind it */
"    float own = h1(float(i) + 3.0), full = 2.2, now = u_time.y, born = now - (float(i) + own) * 0.0125, t = now - born; if (i == 0) { born = now; t = 0.0; }\n"
"    if (born < 0.0 || born > full + 0.01 || t > 0.75) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }\n"
"    vec3 out_ = vec3(h1(float(i) + 11.0) - 0.5, 0.0, h1(float(i) + 21.0) - 0.5) * 120.0 * u_k, p = rise(born / full) + out_ * t + vec3(0.0, 150.0 * t * t + 30.0 * t, 0.0) * u_k, q = i == 0 ? rise((now - 0.055) / full) : p + vec3(0.0, 13.0, 0.0) * u_k + out_ * 0.03;\n"
"    a = onto(p, z); b = onto(q, z2); float fade = i == 0 ? 1.0 : pow(1.0 - t / 0.75, 1.6) * (0.35 + 0.65 * h1(float(i) + floor(u_shape.z * 24.0))); c = mix(vec3(1.0, 0.50, 0.14), vec3(1.0, 0.90, 0.66), fade) * fade * (i == 0 ? 1.5 : 0.62) * smoothstep(1.02, 0.86, now / full * 0.9); wide = i == 0 ? 0.85 : 0.42;\n"
"    vec2 e = b - a; float l = length(e); e = l > 0.01 ? e / l : vec2(0.0, 1.0); vec2 at_ = mix(a, b, s) + vec2(-e.y, e.x) * side * wide * 2.2 * u_org.z / 1.0 + e * (s - 0.5) * wide * u_org.z; f_c = c * (1.0 - s * 0.8); f_side = side; f_z = z; gl_Position = vec4(at_ / vec2(512.0, 256.0) / u_org.z - 1.0, 0.5, 1.0); return;\n"
"  }\n"
"  vec3 d = way(i); float life = u_time.z * (0.78 + 0.30 * h1(float(i) + 150.0)), hold = u_time.w * smoothstep(0.0, 0.25, since), t = since - s * hold, x = since / life;\n"
"  if (x >= 1.0 || since <= 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }\n"
"  a = onto(at(d, t), z); b = onto(at(d, t - 0.02), z2); vec2 e = a - b; float l = length(e); e = l > 0.001 ? e / l : vec2(0.0, 1.0);\n"
"  float head = pow(1.0 - s, u_kind == 2 || u_kind == 3 ? 1.1 : 1.7), old = clamp(t / life, 0.0, 1.0), wink = mix(1.0, step(0.45, h1(float(i) * 3.0 + floor(u_shape.z * 22.0))) * 1.5, smoothstep(0.52, 0.80, x));\n"
"  if (u_kind == 2) wink = mix(1.0, wink, 0.45);\n"
"  vec3 tone = u_col; if (u_kind == 5 && i % 3 == 0) tone = u_col2; else if (u_kind == 1) tone = mix(u_col, u_col2, smoothstep(0.30, 0.48, x)); else if (u_kind == 3) tone = mix(vec3(1.0, 0.70, 0.30), u_col, 0.55);\n"
"  tone = mix(tone, vec3(1.0, 0.93, 0.80), 0.75 * exp(-since * 7.0)); c = mix(tone, vec3(1.0), 0.32 * head * head * (1.0 - x)); if (u_kind != 0) c = mix(c, vec3(1.0, 0.55, 0.20) * 0.75, 0.55 * s);\n"
"  glow = (1.0 - smoothstep(0.55, 1.0, x)) * head * wink * (1.0 + 1.2 * exp(-since * 5.0)) * step(0.0, t); wide = (u_kind == 3 ? 1.15 : u_kind == 2 ? 0.50 : 0.62) * (0.55 + 0.45 * (1.0 - s)) * sqrt(u_shape.x / u_k / 1500.0 + 0.35);\n"
"  f_c = c * glow * 1.05; f_side = side; f_z = z; vec2 to_ = a + vec2(-e.y, e.x) * side * wide * 2.2 * u_org.z + e * (k == 0 ? wide * u_org.z * 0.8 : 0.0);\n"
"  gl_Position = vec4(to_ / vec2(512.0, 256.0) / u_org.z - 1.0, 0.5, 1.0);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec3 f_c; in float f_side; in float f_z; uniform vec3 u_org, u_t, u_p; uniform mat3 u_back; uniform float u_mirror, u_clock; layout(binding=1) uniform sampler2D u_depth; out vec4 o;\n"
"void main() {\n"
"  float d = texelFetch(u_depth, ivec2(gl_FragCoord.xy - u_org.xy), 0).r, k = 1.0; if (d > 0.0 && u_mirror <= 0.0 && 4.0 / d < f_z) discard;\n"
"  if (u_mirror > 0.0) { if (d <= 0.0) discard; float z = 4.0 / d; vec3 w = u_back * (vec3((gl_FragCoord.xy / u_org.z - u_p.xy) * z / u_p.z, z) - u_t); if (abs(w.y - u_mirror) > 26.0) discard;\n"       /* only on the water */
"    k = 0.52 * smoothstep(-0.75, 0.55, sin(w.x * 0.043 + w.z * 0.021 + 2.2 * sin(w.z * 0.013 + u_clock) + u_clock * 2.1) + 0.7 * sin(w.z * 0.061 - w.x * 0.017 + 1.9 * sin(w.x * 0.019 - u_clock * 0.8) - u_clock * 1.7)); }\n"
"  o = vec4(f_c * k * (exp(-f_side * f_side * 7.0) + 0.16 * (1.0 - f_side * f_side)), 0.0); }\n";
/* what they light: the smoke and the air around them, the hills, the land and who stands on it */
static const char *LS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=3) uniform sampler2D u_day; uniform mat3 u_r, u_back; uniform vec3 u_t, u_p, u_org; uniform vec4 u_burst[10], u_tone[10], u_puff[10]; uniform float u_near[10]; uniform int u_n; uniform float u_time, u_level; out vec4 o;\n"       /* where + how bright; its colour + how wide on the picture; the smoke: middle on the picture, how wide, how much */
"float away(ivec2 px) { float d = texelFetch(u_depth, clamp(px, ivec2(0), textureSize(u_depth, 0) - 1), 0).r; return d > 0.0 ? 4.0 / d : 1e6; }\n"
"vec3 seen(ivec2 px, float z) { vec2 s = (vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy; return vec3(s * z / u_p.z, z); }\n"
"float h2(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }\n"
"float mist(vec2 p) { float s = 0.0, a = 0.5; for (int i = 0; i < 5; i++) { vec2 n = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); s += a * mix(mix(h2(n), h2(n + vec2(1, 0)), f.x), mix(h2(n + vec2(0, 1)), h2(n + vec2(1, 1)), f.x), f.y); p = p * 2.03 + 7.1; a *= 0.5; } return s; }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy - u_org.xy); float z = away(px); vec3 was = texelFetch(u_day, px, 0).rgb, light = vec3(0.0), air = vec3(0.0); vec2 at = gl_FragCoord.xy / u_org.z; bool sky = z > 13400.0; vec3 mir = vec3(0.0);\n"
"  vec3 c = seen(px, min(z, 60000.0)), n = vec3(0.0, -1.0, 0.0), w = u_back * (c - u_t); float rough = 0.0;\n"
"  if (!sky) {\n"
"    float zl = away(px - ivec2(1, 0)), zr = away(px + ivec2(1, 0)), zu = away(px - ivec2(0, 1)), zd = away(px + ivec2(0, 1)), zl2 = away(px - ivec2(2, 0)), zr2 = away(px + ivec2(2, 0)), zu2 = away(px - ivec2(0, 2)), zd2 = away(px + ivec2(0, 2));\n"
"    vec4 off = abs(2.0 / vec4(zl, zr, zu, zd) - 1.0 / vec4(zl2, zr2, zu2, zd2) - 1.0 / z) * z * z;\n"
"    vec3 dx = off.y < off.x ? seen(px + ivec2(1, 0), zr) - c : c - seen(px - ivec2(1, 0), zl), dy = off.w < off.z ? seen(px + ivec2(0, 1), zd) - c : c - seen(px - ivec2(0, 1), zu);\n"
"    n = cross(dy, dx); n = dot(n, n) > 0.0 ? normalize(n) : vec3(0.0, 0.0, -1.0); if (dot(n, c) > 0.0) n = -n; n = transpose(u_r) * n; if (u_level <= 0.0) n = normalize(n * 0.45 + vec3(0.0, -1.0, 0.0));\n"
"    float card = zl == z && zr == z && zu == z && zd == z ? 1.0 : 0.0; rough = max(card, smoothstep(3.0, 16.0, max(min(off.x, off.y), min(off.z, off.w))));\n"
"  }\n"
"  for (int i = 0; i < u_n; i++) {\n"
"    float k = u_burst[i].w; vec3 tone = u_tone[i].rgb; vec2 e = at - u_puff[i].xy; float r = length(e), R = u_tone[i].w;\n"
"    if (sky || z > u_near[i]) {\n"
"      air += tone * k * (0.30 * exp(-r * r / (R * R * 0.35)) + 0.13 * exp(-r / (R * 1.1)));\n"
"      if (sky) light += tone * k * 0.75 * exp(-r / (R * 1.6));\n"
"      if (u_puff[i].w > 0.0) for (int j = 0; j < u_n; j++) { float kj = u_burst[j].w; if (kj < 0.02) continue; float q = u_puff[i].z, body = smoothstep(q, q * 0.25, r) * smoothstep(0.36, 0.72, mist(e / q * 1.7 + float(i) * 5.3 + u_time * vec2(0.03, 0.012))); air += u_tone[j].rgb * kj * u_puff[i].w * body * 0.20 * exp(-length(at - u_puff[j].xy) / 110.0); }\n"
"    }\n"
"    if (!sky) {\n"
"      vec3 l = u_burst[i].xyz - w; if (u_level <= 0.0) l.y -= 2600.0; else k *= 1.9 / (1.0 + dot(l, l) / 1.4e7); l = normalize(l);\n"
"      if (u_level > 0.0 && abs(w.y - u_level) < 26.0) {\n"        /* the sea: a broad glimmer towards it */
"        vec3 eye = -u_back * u_t, ray = normalize(w - eye), m = normalize(l - ray); vec2 g = w.xz + 40.0 * vec2(mist(w.zx / 170.0 + u_time * 0.21), mist(w.xz / 170.0 - u_time * 0.17)); float a = (mist(g / vec2(74.0, 46.0) + u_time * vec2(0.50, 0.23)) - 0.48) * 5.5, b = (mist(g.yx / vec2(38.0, 60.0) - u_time * vec2(0.37, 0.61) + 9.0) - 0.48) * 5.5;\n"
"        vec2 q = m.xz + 0.035 * vec2(a, b) + 0.02 * vec2(b, -a); mir += tone * min(k, 0.9) * (0.40 * exp(-dot(q, q) * 42.0) + 0.13 * exp(-dot(q, q) * 7.0)); light += tone * k * 0.22;\n"
"      } else light += tone * k * mix(max(dot(n, l), 0.0) * 1.25 + 0.05, 0.62, rough);\n"
"    }\n"
"  }\n"
"  vec3 add = was * (1.0 - exp(-light * 1.15)) * (sky ? 0.55 : 1.0) + air + mir; add += (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0; o = vec4(clamp(add, 0.0, 1.0), 0.0);\n"
"}\n";
static const char *GS = "#version 450 core\nuniform vec3 u_take; out vec4 o; void main() { o = vec4(u_take, 0.0); }\n";

static GLuint sheet(GLuint old, GLenum form, GLenum where, GLuint fbo, int w, int h) {
    GLuint t; if (old) gl.DeleteTextures(1, &old);
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, form, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, where, GL_TEXTURE_2D, t, 0); return t;
}
static int init(void) {
    static int done; if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "fireworks"); lprog = glr_program(FULL, LS, "light of the fireworks"); gprog = glr_program(FULL, GS, "the night"); if (!prog || !lprog || !gprog) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &dfbo); gl.GenFramebuffers(1, &cfbo); done = 1; return 1;
}
void fireworks_scene(const view_t *v, GLuint fbo, int w, int h) {
    static u32 last; u32 d = vblank_count - last; int i, any = 0; last = vblank_count; due = 0;
    for (i = 0; i < SHELLS; i++) any |= shell[i].on;
    if (!any) return;
    if (d > 90) { memset(shell, 0, sizeof shell); return; }         /* somewhere else by now */
    if (!init()) return;
    sea = RD16(AREA_PLACE) == SEA_PLACE; live(v, d / 60.0f);
    if (w != W || h != H) { t_dep = sheet(t_dep, GL_DEPTH_COMPONENT32F, GL_DEPTH_ATTACHMENT, dfbo, w, h); t_day = sheet(t_day, GL_RGBA8, GL_COLOR_ATTACHMENT0, cfbo, w, h); W = w; H = h; }
    seen = *v; gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); due = 1;
}

int fireworks_tint(u32 packet, int r, int g, int b, int dimmed) {
    const view_t *v = &seen; int x = v->x1 * v->s, y = v->y1 * v->s, i, m, n = 0; float near_[SHELLS], where[SHELLS][4], tone[SHELLS][4], puff[SHELLS][4]; const shell_t *who[SHELLS];
    if (due == 2) return lights_is_tint(packet, r, g, b);
    if (!due || !lights_is_tint(packet, r, g, b)) return 0;
    due = 2; glr_flush();
    { static int asked = -1; if (asked < 0) asked = getenv("HMBTN_FIREWORKLOG") != 0; if (asked && vblank_count % 50 < 3) { float z[4]; int j; static const float at[4][2] = { { .5f, .02f }, { .5f, .15f }, { .5f, .30f }, { .5f, .70f } }; gl.BindFramebuffer(GL_READ_FRAMEBUFFER, dfbo); for (j = 0; j < 4; j++) { float d = 0; gl.ReadPixels((int)(at[j][0] * W), (int)(at[j][1] * H), 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &d); z[j] = d > 0 ? 4 / d : -1; } rt_log("fireworks: h %.0f, away: sky %.0f, hills %.0f, peak %.0f, ground %.0f\n", v->h, z[0], z[1], z[2], z[3]); } }
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindFramebuffer(GL_FRAMEBUFFER, glr_shown_fbo()); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(x, y, W, H); gl.BindVertexArray(vao);
    if (!dimmed) {
        gl.Viewport(x, y, W, H); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        gl.UseProgram(gprog); gl.Uniform3f(gl.GetUniformLocation(gprog, "u_take"), r / 255.0f, g / 255.0f, b / 255.0f); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    for (i = 0; i < SHELLS; i++) {
        const shell_t *s = &shell[i]; float t = s->since, life = KIND[s->kind].life, p[3], k; int j; if (!s->on || !s->placed) continue;
        for (j = 0; j < 3; j++) p[j] = v->m[j * 3] * s->to[0] + v->m[j * 3 + 1] * s->to[1] + v->m[j * 3 + 2] * s->to[2] + v->t[j];
        if (p[2] < v->h) continue;
        k = t > 0 ? (0.95f * expf(-t * 7.0f) + 0.62f * expf(-t * 1.5f)) * (1 - fminf(t / life, 1) * fminf(t / life, 1)) * s->size : 0; who[n] = s;
        memcpy(where[n], s->to, 12); near_[n] = p[2]; where[n][3] = k; for (j = 0; j < 3; j++) tone[n][j] = s->col[j] + (1 - s->col[j]) * 0.55f * expf(-t * 7.0f);
        tone[n][3] = 58 * s->size; puff[n][0] = v->ox + p[0] * v->h / p[2] + wind_dir[0] * t * 3.0f; puff[n][1] = v->oy + p[1] * v->h / p[2] + t * 1.2f; puff[n][2] = 58 * s->size * (0.55f + 0.16f * t); puff[n][3] = (sea ? 0.6f : 1) * (t > 0 ? fminf(t * 1.4f, 1) * (1 - fminf(t / (life + 2.2f), 1)) : 0); n++;
    }
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D, t_day); gl.ActiveTexture(GL_TEXTURE0);
    gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.Viewport(x, y, W, H);
#define U(name) gl.GetUniformLocation(p_, name)
#define VIEW gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.UniformMatrix3fv(U("u_back"), 1, 0, v->back); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform3f(U("u_org"), (float)x, (float)y, (float)v->s)
    if (n) {
        GLuint p_ = lprog; gl.UseProgram(p_); VIEW; gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ZERO, GL_ONE);
        gl.Uniform4fv(U("u_burst"), n, where[0]); gl.Uniform4fv(U("u_tone"), n, tone[0]); gl.Uniform4fv(U("u_puff"), n, puff[0]); gl.Uniform1fv(U("u_near"), n, near_); gl.Uniform1f(U("u_level"), sea ? SEA : 0); gl.Uniform1i(U("u_n"), n); gl.Uniform1f(U("u_time"), clock_);
        gl.DrawArrays(GL_TRIANGLES, 0, 3);
        p_ = prog; gl.UseProgram(p_); VIEW; gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE); gl.Viewport(0, 0, 1024 * v->s, 512 * v->s);
        gl.Uniform3f(U("u_wind"), wind_dir[0] * 60, 0, wind_dir[1] * 60);
        for (m = 0; m <= sea; m++) for (i = 0; i < n; i++) {
            const shell_t *s = who[i]; float unit = s->z / v->h; int k = s->kind; gl.Uniform1f(U("u_k"), s->z / 7000); gl.Uniform1f(U("u_mirror"), m ? SEA : 0); gl.Uniform1f(U("u_clock"), clock_);
            gl.Uniform3fv(U("u_from"), 1, s->from); gl.Uniform3fv(U("u_to"), 1, s->to); gl.Uniform3fv(U("u_col"), 1, s->col); gl.Uniform3fv(U("u_col2"), 1, s->col2); gl.Uniform1i(U("u_kind"), k);
            gl.Uniform4f(U("u_time"), s->since, s->age, KIND[k].life, KIND[k].trail);
            if (s->age > 0 && s->age < UP + 0.8f) { gl.Uniform4f(U("u_shape"), 60 * unit, s->own, clock_, -1); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 30, 60, 0); }
            if (s->since > 0) { int stars = (int)(KIND[k].stars * (s->lead ? 1 : 0.6f)); gl.Uniform4f(U("u_shape"), 60 * unit * s->size * KIND[k].size, s->own, clock_, (float)stars); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 30, stars, 0); }
        }
    }
#undef U
    gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
    return 1;
}
