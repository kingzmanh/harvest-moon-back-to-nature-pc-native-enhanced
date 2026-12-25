/* The apples under the farm's tree in autumn. The game shows each as a small picture, on
 * the ground and in his hands; here it is a model with the size, the shape and the place of
 * that picture, but new to look at: a shining red skin, yellow around the dimple, with fine
 * streaks and dots, like those that hang on our tree. Which ones lie there is read from the
 * game's own list (items.c), so one that he picks up is gone at once. One that he throws
 * down breaks into pieces, as in the game. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wet.h"
#include "apples.h"
#include "items.h"
#include "sun.h"

int port_apples = 1;
#define WIDE 24                     /* the picture */
#define TALL 20
#define SUM  0x73708A0Fu            /* what it shows */
#define TALL_BROKEN 21              /* the picture of one that falls apart */
#define SUM_BROKEN  0x5B90E674u
#define ROUND 8.6f                  /* half as wide as the apple, in dots of it */
static const float pin[2] = { 11.7f, 14.65f }, foot[2] = { 11.5f, 17.7f };       /* the dot that the game puts on a point 100 over the ground; the dot where it stands */
#define MOST 32
#define HANDS 4
#define AROUND 48
#define DOWN 36
#define STALK 10
#define SIDES 8
#define PIECES 5
#define GONE 0.80f                  /* so many seconds until the last piece is gone */
typedef struct { float p[3], n[3], at[3], piece[4]; } corner_t;       /* at: around, from the dimple 0 to the foot 1, 1 the stalk 2 the flesh; piece: its middle, its number + 2 */
typedef struct { float x, y, z, size, turn, own, held, lean; } apple_t;
static apple_t apple[MOST + HANDS + HANDS]; static int napple, nwhole;       /* the whole ones, then the breaking ones: held is less than 0, so many seconds */
static struct { float x, y, z, t, size; } broken[HANDS]; static int nbroken;
static struct { float x, y, z; } lies[MOST]; static int nlies, place = -1;
static struct { float x, y, away; } hand[HANDS], burst; static int nhand;       /* burst: he threw one and the game shows it broken; away 0: no */
static GLuint prog, dprog, sprog, vao, vbo, ibo; static int ncorner, nparts;

static int init(void);
static int here(void) { return gpu_gl && port_apples && in_play() && init(); }        /* in his hands also indoors */
int  apples_ready(void) { return gpu_gl && port_apples && outdoors() && init(); }
void apples_begin(void) { nhand = 0; burst.away = 0; }
void apples_list(int more, float x, float y, float z) { if (!more) { nlies = 0; place = RD16(AREA_PLACE); return; } if (nlies < MOST) { lies[nlies].x = x; lies[nlies].y = y; lies[nlies++].z = z; } }
int  apples_break(float x, float y, float z) {
    if (!here()) return 0;
    if (nbroken == HANDS) memmove(broken, broken + 1, sizeof *broken * (size_t)--nbroken);
    broken[nbroken].x = x; broken[nbroken].y = y; broken[nbroken].z = z; broken[nbroken].size = 0; broken[nbroken++].t = 0; return 1;
}
void apples_clock(int clear) { int i, n = 0; if (clear) { nbroken = 0; return; } for (i = 0; i < nbroken; i++) if ((broken[i].t += 1 / 30.0f) < GONE) broken[n++] = broken[i]; nbroken = n; }
int  apples_at(float x, float z, float r) { int i; if (apples_ready() && place == RD16(AREA_PLACE)) for (i = 0; i < nlies; i++) if (hypotf(lies[i].x - 60 - x, lies[i].z + 60 - z) < r - 150 + ROUND * 11.6f) return 1; return 0; }

static int known_picture(const glr_vtx_t *v, const glr_prim_t *p) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    float x0, y0, u0, v0; int i, j, page, clut, tall; u32 sum = 2166136261u;
    if (!port_apples || !p->textured || p->semi || p->depth || v[0].z > 0) return 0;
#define LOW(q) fminf(fminf(v[0].q, v[1].q), v[2].q)
#define HIGH(q) fmaxf(fmaxf(v[0].q, v[1].q), v[2].q)
    u0 = LOW(u); v0 = LOW(v);
    if ((int)(HIGH(u) - u0) != WIDE || ((tall = (int)(HIGH(v) - v0)) != TALL && tall != TALL_BROKEN) || !here()) return 0;
    page = p->tpx / 64 | p->tpy / 256 << 4; clut = p->clutx / 16 | p->cluty << 6;
    for (j = 0; j < tall; j++) for (i = 0; i < WIDE; i++) sum = (sum ^ texel_at(page, clut, (int)u0 + i, (int)v0 + j, 0)) * 16777619u;
    if (sum == SUM_BROKEN) { burst.x = LOW(x) + 13; burst.y = LOW(y) + 18; burst.away = glr_list_index * 16.0f + 8.0f; return 1; }
    if (sum != SUM) return 0;
    x0 = LOW(x) + foot[0]; y0 = LOW(y) + foot[1];
    for (i = 0; i < nhand; i++) if (hand[i].x == x0 && hand[i].y == y0) return 1;         /* the other half of the same picture */
    if (nhand == HANDS) return 0;
    hand[nhand].x = x0; hand[nhand].y = y0; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}
int apples_held(const glr_vtx_t *v, const glr_prim_t *p) {      /* the pictures of the field, or any other of an apple */
    float f[2]; int i, broke;
    if (known_picture(v, p)) return 1;
    if (!port_apples || hand_code(v, p, &broke, f) != 0x57 || !here()) return 0;
    if (broke) { burst.x = f[0]; burst.y = f[1] - 1; burst.away = glr_list_index * 16.0f + 8.0f; return 1; }
    for (i = 0; i < nhand; i++) if (hand[i].x == f[0] && hand[i].y == f[1]) return 1;
    if (nhand == HANDS) return 0;
    hand[nhand].x = f[0]; hand[nhand].y = f[1]; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}

static float part(int a, int b) { u32 h = (u32)a * 0x9E3779B1u ^ ((u32)b + 0x3C6EF372u) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; return (h & 0xFFFF) / 65535.0f; }
int apples_step(const view_t *v) {
    float eye[3]; int i, j;
    napple = 0; if (!here()) return 0;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    if (outdoors() && place == RD16(AREA_PLACE)) for (i = 0; i < nlies; i++) {
        item_t it = { 0x57, lies[i].x, lies[i].y, lies[i].z }; float at[3], dot, a = part((int)it.x, (int)it.z), b = part((int)it.z, (int)it.x); apple_t *p = &apple[napple];
        if (!item_lie(v, &it, pin, foot, eye, at, &dot)) continue;
        *p = (apple_t){ at[0], at[1], at[2], dot, a * 6.2832f, b, 0, 0.10f + 0.14f * a }; napple++;
    }
    for (i = 0; i < nhand; i++) {       /* there where the picture was */
        apple_t *p = &apple[napple++]; float q = fmaxf(hand[i].away, 200) / v->h, s[3], w[3];
        s[0] = (hand[i].x + glr_margin - v->ox) * q - v->t[0]; s[1] = (hand[i].y - v->oy) * q - v->t[1]; s[2] = v->h * q - v->t[2];
        for (j = 0; j < 3; j++) w[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
        *p = (apple_t){ w[0], w[1], w[2], q, 0.8f, 0.4f, hand[i].away - 6, 0.06f };
    }
    nwhole = napple;
    if (burst.away > 0 && !(nbroken && broken[nbroken - 1].size > 0 && broken[nbroken - 1].t < 0.4f)) {      /* it is shown for a moment only: ours begin there and go on by themselves */
        float q = fmaxf(burst.away, 200) / v->h, s[3], w[3];
        s[0] = (burst.x + glr_margin - v->ox) * q - v->t[0]; s[1] = (burst.y - v->oy) * q - v->t[1]; s[2] = v->h * q - v->t[2];
        for (j = 0; j < 3; j++) w[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
        if (apples_break(w[0], land_height(w[0], w[2], w[1]), w[2])) broken[nbroken - 1].size = q;
    }
    for (i = 0; i < nbroken; i++) {
        if (broken[i].size > 0) { apple[napple++] = (apple_t){ broken[i].x, broken[i].y, broken[i].z, broken[i].size, 0.8f, part((int)broken[i].x, (int)broken[i].z), -broken[i].t - 0.001f, 0.06f }; continue; }
        item_t it = { 0x57, broken[i].x, broken[i].y, broken[i].z }; float at[3], dot;
        if (item_lie(v, &it, pin, foot, eye, at, &dot)) apple[napple++] = (apple_t){ at[0], at[1], at[2], dot, 0.8f, part((int)it.x, (int)it.z), -broken[i].t - 0.001f, 0.06f };
    }
    if (napple) { gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *apple * napple, apple, GL_STREAM_DRAW); }
    return napple;
}

/* ------------------------------------------------------------ drawing */
#define TOP "#version 450 core\n"
#define BODY \
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec3 at; layout(location=3) in vec4 root; layout(location=4) in vec4 own; layout(location=5) in vec4 piece;\n"      /* own: turn, a number, held: this far away, how much it leans */ \
"vec3 turned(vec3 p) { float c = cos(own.x), s = sin(own.x), a = cos(own.w), b = sin(own.w), w = own.y * 40.0; p = vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c); vec2 e = vec2(cos(w), sin(w)); float l = dot(p.xz, e); return vec3(p.xz + e * (l * a + p.y * b - l), p.y * a - l * b).xzy; }\n" \
"vec3 flying(out vec3 n) {\n"       /* it hops away, turns, falls, stays where it lands and is gone */ \
"  float t = -own.z, id = piece.w * 1.7 + own.y * 40.0; vec4 q = fract(sin(vec4(id, id + 3.1, id + 7.7, id + 11.3)) * vec4(437.5, 291.7, 513.1, 367.9)); vec3 m = turned(piece.xyz);\n" \
"  vec2 way = normalize(m.xz + (q.xy - 0.5) * 2.0 + 0.001); float up = 26.0 + 34.0 * q.z, g = 270.0, low = 2.6, land = (up + sqrt(up * up + 2.0 * g * max(m.y - low, 0.0))) / g, a = min(t, land), f = min(t, land + 0.12);\n" \
"  vec3 at_ = vec3(m.x + way.x * f * (26.0 + 30.0 * q.w), max(m.y + up * a - 0.5 * g * a * a, low), m.z + way.y * f * (26.0 + 30.0 * q.w)), e = normalize(q.xyz - 0.5 + 0.01);\n" \
"  float w = f * (3.0 + 6.0 * q.y), c = cos(w), s = sin(w), z = 1.0 - smoothstep(0.50, 0.78, t); vec3 p = turned(pos - piece.xyz) * z; n = turned(nrm);\n" \
"  p = p * c + cross(e, p) * s + e * dot(e, p) * (1.0 - c) + at_; n = n * c + cross(e, n) * s + e * dot(e, n) * (1.0 - c); n.y = -n.y; return root.xyz + vec3(p.x, -max(p.y, 0.05), p.z) * root.w;\n" \
"}\n" \
"vec3 thing(out vec3 n) { if (piece.w > 1.5) return flying(n); vec3 q = turned(pos - vec3(0.0, 8.0, 0.0)) + vec3(0.0, 8.0, 0.0); n = turned(nrm); n.y = -n.y; return root.xyz + vec3(q.x, -q.y, q.z) * root.w; }\n"
static const char *VS = TOP
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_shadow[24]; uniform int u_shadows;\n"
BODY TREE_SHADOW_GLSL
"out vec3 f_at, f_n, f_w, f_q; out float f_oval, f_tree; flat out vec4 f_own;\n"
"void main() {\n"
"  vec3 n, p = thing(n), v = u_r * p + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); if (own.z > 0.5) gl_Position.z = 4.0 * v.z / (own.z + 0.02 * (v.z - (u_r * root.xyz + u_t).z));\n"        /* in his hands: as far away as the picture was */
"  f_at = at; f_n = n; f_w = p; f_q = pos; f_own = own;\n"
"  vec3 g = u_r * root.xyz + u_t; vec2 fs = u_p.xy + g.xy * u_p.z / g.z; f_oval = 0.0; for (int i = 0; i < u_shadows; i++) f_oval = max(f_oval, 1.0 - smoothstep(0.55, 1.0, length((fs - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  f_tree = tree_shadow(root.xyz);\n"
"}\n";
static const char *FS =
"in vec3 f_at, f_n, f_w, f_q; in float f_oval, f_tree; flat in vec4 f_own; out vec4 o; uniform vec3 u_from, u_eye; uniform vec2 u_kind;\n"      /* u_kind: rain, size of a dot */
"float r3(ivec3 p) { uint x = uint(p.x + 4000) * 73856093u ^ uint(p.y + 4000) * 19349663u ^ uint(p.z + 4000) * 83492791u; x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15; return float(x & 0xFFFFu) / 65535.0; }\n"
"float noise(vec3 p) { ivec3 i = ivec3(floor(p)); vec3 f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"
"  return mix(mix(mix(r3(i), r3(i + ivec3(1,0,0)), f.x), mix(r3(i + ivec3(0,1,0)), r3(i + ivec3(1,1,0)), f.x), f.y), mix(mix(r3(i + ivec3(0,0,1)), r3(i + ivec3(1,0,1)), f.x), mix(r3(i + ivec3(0,1,1)), r3(i + ivec3(1,1,1)), f.x), f.y), f.z) * 2.0 - 1.0; }\n"
"void main() {\n"
"  float own = f_own.y, h = f_at.y; vec3 n = normalize(f_n), E = normalize(u_eye - f_w), L = u_from, c; float gloss = 1.0, open = 1.0; vec2 e = vec2(cos(f_at.x), sin(f_at.x));\n"
"  if (f_at.z > 1.5) {\n"          /* the flesh: pale, greener under the skin, the core with its pips; at: how far out, how far down */
"    float r = f_at.x, y = f_at.y, g = noise(f_q * 0.9 + own * 9.0); c = mix(vec3(0.88, 0.80, 0.52), vec3(0.91, 0.85, 0.63), smoothstep(0.1, 0.5, r)) * (1.0 + 0.05 * g); c = mix(c, vec3(0.86, 0.84, 0.44), smoothstep(0.82, 0.95, r)); c = mix(c, vec3(0.80, 0.12, 0.06), smoothstep(0.955, 0.975, r));\n"
"    vec2 k = vec2(r - 0.20, (y - 0.50) * 1.6); c = mix(c, vec3(0.80, 0.72, 0.42), 0.6 * smoothstep(0.05, 0.0, abs(length(k * vec2(1.3, 1.0)) - 0.20))); c = mix(c, vec3(0.24, 0.12, 0.06), smoothstep(1.15, 0.85, length(k / vec2(0.075, 0.13)))); gloss = 0.25;\n"
"  } else if (f_at.z > 0.5) { c = mix(vec3(0.36, 0.24, 0.13), vec3(0.56, 0.43, 0.24), h); gloss = 0.1; open = mix(0.55, 1.0, h); }\n"
"  else {\n"
/* streaks run from the dimple to the foot; the skin is yellow in the dimple and where a leaf lay on it */
"    float streak = 0.6 * noise(vec3(e * 5.0, h * 1.6 + own * 30.0)) + 0.4 * noise(vec3(e * 12.0, h * 2.4 + own * 50.0)), blush = noise(vec3(e * 1.1, h * 1.3) + own * 20.0);\n"
"    float ripe = clamp(1.02 + 0.30 * streak + 0.24 * blush - 1.10 * exp(-pow((h - 0.05) / 0.165, 2.0)) - 0.55 * smoothstep(0.80, 1.0, h), 0.0, 1.0);\n"
"    c = mix(vec3(0.93, 0.70, 0.24), vec3(0.86, 0.135, 0.055) * (1.0 + 0.13 * streak), smoothstep(0.10, 0.85, ripe)); c = mix(c, vec3(0.66, 0.055, 0.045), 0.40 * smoothstep(0.1, 0.7, -blush + 0.3 * streak) * ripe);\n"
"    vec3 q = f_q * 0.95; ivec3 i = ivec3(floor(q)); vec3 m = fract(q) - 0.5 - 0.5 * (vec3(r3(i), r3(i + 7), r3(i + 13)) - 0.5); float dot_ = smoothstep(0.16, 0.08, length(m)) * step(0.55, r3(i + 29)) * (1.0 - smoothstep(0.10, 0.30, u_kind.y)); c = mix(c, vec3(0.96, 0.72, 0.42), 0.55 * dot_);\n"
"    c = mix(c, vec3(0.50, 0.42, 0.20), 0.5 * smoothstep(0.045, 0.0, h)); open = mix(0.50, 1.0, smoothstep(0.0, 0.17, h)) * mix(0.52, 1.0, smoothstep(1.0, 0.62, h));\n"
"  }\n"
"  float d = dot(n, L), hid = 0.0, sky = 0.5 - 0.5 * n.y, turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832; vec3 light;\n"
"  float form = 0.46 + 0.22 * sky + 0.66 * max(d, 0.0);\n"
"  if (u_sunk.x > 0.5) { vec3 a = f_w + n * 16.0 + L * 14.0; hid = f_own.z > 0.5 ? 0.0 : max(sun_shadow(f_w + n * 12.0, n, turn, 6), sun_cards(a, turn, 9)) * smoothstep(-0.05, 0.20, d); light = mix(u_lit, u_dark, hid); form = mix(form, 0.62 + 0.20 * sky, hid * 0.8); }\n"
"  else light = mix(vec3(1.0), vec3(0.58, 0.61, 0.70), f_tree) * (1.0 - 0.4 * f_oval);\n"
"  c += vec3(0.055, 0.075, 0.015) * max(n.y, 0.0) * step(f_at.z, 0.5);\n"       /* the grass shines up at it */
"  vec3 H = normalize(L + E); float wet = u_kind.x, s = max(dot(n, H), 0.0), rim = pow(clamp(1.0 - dot(n, E), 0.0, 1.0), 3.0);\n"
"  vec3 shine = gloss * ((0.55 * pow(s, 90.0) + 0.16 * pow(s, 14.0)) * (1.0 - hid) * vec3(1.0, 0.97, 0.90) + (0.05 + 0.12 * wet) * rim * sky * vec3(0.80, 0.90, 1.0) + 0.05 * pow(sky, 6.0) * vec3(0.9, 0.95, 1.0)); c *= 1.0 - 0.12 * wet;\n"
"  c = (c * form * 1.10 * open + shine * open) * light;\n"
"  o = vec4(clamp(c, 0.0, 1.0), 0.0);\n"
"}\n";
static const char *DVS = TOP "uniform vec4 u_sunm[3];\n" BODY "void main() { vec3 n; vec4 p = vec4(thing(n), 1.0); gl_Position = vec4(dot(u_sunm[0], p), dot(u_sunm[1], p), dot(u_sunm[2], p), 1.0); }\n";
static const char *DFS = TOP "void main() { }\n";
/* the ground around one: less light gets there */
static const char *SVS = TOP
"layout(location=3) in vec4 root; layout(location=4) in vec4 own; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform float u_round; out vec2 f_q;\n"
"void main() { f_q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; float r = u_round * 1.15 * root.w; vec3 v = u_r * (root.xyz + vec3(f_q.x * r, -3.0, f_q.y * r)) + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); if (own.z != 0.0) gl_Position = vec4(0.0); }\n";
static const char *SFS = TOP "in vec2 f_q; out vec4 o; void main() { float r = length(f_q); o = vec4(vec3(1.0) - vec3(0.50, 0.48, 0.42) * (1.0 - smoothstep(0.35, 1.0, r)), 1.0); }\n";

/* its outline: widest a little above the middle, narrower to the foot, a dimple on top and a small one below, five soft ribs */
static void skin(float a, float t, float *p) {
    float th = t * 3.14159f, s = sinf(th), c = cosf(th), rib = 0.030f * cosf(5 * a) * (0.35f + 0.65f * t * t), r = s * (1 + 0.115f * c) * (1 + rib), y = c * 0.985f;
    y -= 0.36f * expf(-(r / 0.30f) * (r / 0.30f)) * (c > 0); y += (0.22f + 0.05f * cosf(5 * a)) * expf(-(r / 0.26f) * (r / 0.26f)) * (c < 0);
    p[0] = cosf(a) * r * ROUND * 0.985f; p[2] = sinf(a) * r * ROUND * 0.985f; p[1] = 8.35f + y * 8.35f;
}
static void stalk(float a, float t, float *p) { float r = 0.55f + 0.35f * t * t * t + 0.25f * (1 - t); p[0] = 1.5f * t * t + cosf(a) * r; p[1] = 10.6f + 7.6f * t + sinf(a) * r * 0.25f * t; p[2] = 0.5f * t + sinf(a) * r; }
static void corner(corner_t *q, void (*f)(float, float, float *), int i, int j, int around, int down, float kind) {
    float a = i * 6.28319f / around, t = (float)j / down, u[3], w[3], l, s = 0, x[3], y[3]; int k; const float e = 0.004f;
    f(a, t, q->p); f(a + e, fminf(fmaxf(t, 0.004f), 0.996f), u); f(a - e, fminf(fmaxf(t, 0.004f), 0.996f), w); for (k = 0; k < 3; k++) x[k] = u[k] - w[k];
    f(a, fminf(t + e, 1), u); f(a, fmaxf(t - e, 0), w); for (k = 0; k < 3; k++) y[k] = u[k] - w[k];
    q->n[0] = x[1] * y[2] - x[2] * y[1]; q->n[1] = x[2] * y[0] - x[0] * y[2]; q->n[2] = x[0] * y[1] - x[1] * y[0]; l = sqrtf(q->n[0] * q->n[0] + q->n[1] * q->n[1] + q->n[2] * q->n[2]) + 1e-9f;
    s = kind > 0 ? q->n[0] * cosf(a) + q->n[2] * sinf(a) : (t < 0.5f) == (q->n[1] > 0) || fabsf(q->n[1]) < 0.3f * l ? 1.0f : -1.0f;
    if (kind == 0) { float o[3]; f(a, 0.5f, o); s = fabsf(t - 0.5f) < 0.2f ? q->n[0] * o[0] + q->n[2] * o[2] : t < 0.5f ? q->n[1] : -q->n[1]; }
    if (s < 0) l = -l;
    for (k = 0; k < 3; k++) q->n[k] /= l;
    q->at[0] = a; q->at[1] = t; q->at[2] = kind; q->piece[3] = 1;
}
static int sheet(corner_t *o, void (*f)(float, float, float *), int around, int down, float kind) {
    static const int di[6] = { 0, 0, 1, 1, 0, 1 }, dj[6] = { 0, 1, 0, 0, 1, 1 }; int i, j, k, n = 0;
    for (j = 0; j < down; j++) for (i = 0; i < around; i++) for (k = 0; k < 6; k++) corner(&o[n++], f, i + di[k], j + dj[k], around, down, kind);
    return n;
}
/* the apple in five wedges, each closed with two faces of flesh that meet in the core */
static int cut_up(corner_t *o) {
    static const int from[PIECES + 1] = { 0, 13, 20, 31, 37, AROUND }; int k, i, j, m, side, n = 0, begin; float mid[3];
    static const int di[6] = { 0, 0, 1, 1, 0, 1 }, dj[6] = { 0, 1, 0, 0, 1, 1 };
    for (k = 0; k < PIECES; k++) {
        float a = (from[k] + from[k + 1]) * 3.14159f / AROUND, half = (from[k + 1] - from[k]) * 3.14159f / AROUND; begin = n; skin(a, 0.5f, mid); for (m = 0; m < 3; m += 2) mid[m] *= 0.62f * sinf(half) / half;
        for (j = 0; j < DOWN; j++) for (i = from[k]; i < from[k + 1]; i++) for (m = 0; m < 6; m++) corner(&o[n++], skin, i + di[m], j + dj[m], AROUND, DOWN, 0);
        for (side = 0; side < 2; side++) {
            float w = from[k + side] * 6.28319f / AROUND, top[3], low[3]; skin(w, 0, top); skin(w, 1, low);
            for (j = 0; j < DOWN; j++) for (m = 0; m < 6; m++) {
                corner_t *q = &o[n++]; float t = (float)(j + dj[m]) / DOWN, e[3]; int out = di[m], x; memset(q, 0, sizeof *q); skin(w, t, e);
                for (x = 0; x < 3; x++) q->p[x] = out ? e[x] : x == 1 ? fminf(fmaxf(e[1], low[1]), top[1]) : 0;
                q->n[0] = side ? -sinf(w) : sinf(w); q->n[2] = side ? cosf(w) : -cosf(w); q->at[0] = (float)out; q->at[1] = 0.5f - (q->p[1] - 8.35f) / 16.7f; q->at[2] = 2;
            }
        }
        if (k == 0) n += sheet(o + n, stalk, SIDES, STALK, 1);
        for (i = begin; i < n; i++) { for (m = 0; m < 3; m++) o[i].piece[m] = mid[m]; o[i].piece[3] = k + 2.0f; }
    }
    return n;
}
static int init(void) {
    static int done; int i; corner_t *m; char *fs;
    if (done) return done > 0;
    done = -1; fs = malloc(strlen(TOP) + strlen(SUN_GLSL) + strlen(FS) + 1); strcpy(fs, TOP); strcat(fs, SUN_GLSL); strcat(fs, FS);
    prog = glr_program(VS, fs, "apples"); dprog = glr_program(DVS, DFS, "apples and sun"); sprog = glr_program(SVS, SFS, "under apples"); free(fs);
    if (!prog || !dprog || !sprog) return 0;
    m = calloc((AROUND * DOWN * 2 + STALK * SIDES * 2 + PIECES * 2 * DOWN) * 6, sizeof *m); ncorner = sheet(m, skin, AROUND, DOWN, 0); ncorner += sheet(m + ncorner, stalk, SIDES, STALK, 1); nparts = cut_up(m + ncorner);
    gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *m * (ncorner + nparts), m, GL_STATIC_DRAW); free(m);
    for (i = 0; i < 3; i++) gl.VertexAttribPointer(i, 3, GL_FLOAT, 0, sizeof *m, (void *)(size_t)(i * 12));
    gl.VertexAttribPointer(5, 4, GL_FLOAT, 0, sizeof *m, (void *)(size_t)36);
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(3 + i, 4, GL_FLOAT, 0, sizeof *apple, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(3 + i, 1); }
    for (i = 0; i < 6; i++) gl.EnableVertexAttribArray(i);
    rt_log("apples: %d corners, %d of pieces\n", ncorner, nparts);
    done = 1; return 1;
}
static void all(void) {
    if (nwhole) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, ncorner, nwhole, 0);
    if (napple > nwhole) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, ncorner, nparts, napple - nwhole, (GLuint)nwhole);
}
void apples_sunpass(const float *m) {
    if (!napple) return;
    gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); gl.BindVertexArray(vao); all();
}
void apples_draw(const view_t *v, int sunny, int trees, int rain) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int i; float eye[3]; GLuint p;
    if (!napple) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.BindVertexArray(vao);
    for (i = 0; i < 2; i++) {
        p = i ? prog : sprog; gl.UseProgram(p);
        gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h);
        if (!i) { gl.Uniform1f(gl.GetUniformLocation(p, "u_round"), ROUND); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE); gl.DepthMask(0); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, napple, 0); gl.Disable(GL_BLEND); gl.DepthMask(1); }
    }
    gl.Uniform3f(gl.GetUniformLocation(p, "u_eye"), eye[0], eye[1], eye[2]);
    if (sunny) sun_uniforms(p); else gl.Uniform4f(gl.GetUniformLocation(p, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(p); else gl.Uniform1i(gl.GetUniformLocation(p, "u_trees"), 0);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_from"), s[0], s[1], s[2]); gl.Uniform2f(gl.GetUniformLocation(p, "u_kind"), rain ? 1.0f : wet_plants(), 1.0f / v->s);
    gl.Uniform1i(gl.GetUniformLocation(p, "u_shadows"), sunny ? 0 : glr_nshadow); if (!sunny && glr_nshadow) gl.Uniform4fv(gl.GetUniformLocation(p, "u_shadow"), glr_nshadow, glr_shadow[0]);
    all();
}
