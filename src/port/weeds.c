/* The weeds on the field. The game shows each as the same small picture; here it is a
 * plant with the shape and the size of that picture (its leaves were traced, see
 * tools/weed_shape.py), but new to look at: toothed leaves with a pale rib, veins and a
 * shine, fresh green in spring and summer, dry in autumn. It sways in the wind of the
 * grass and throws its own shadow. Which squares have one is read from the game's field,
 * so one that is pulled out or cut is gone at once. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "dew.h"
#include "wet.h"
#include "weeds.h"
#include "items.h"
#include "wind.h"
#include "sun.h"
#include "weed_shape.h"
#include "stones.h"
#include "crops.h"

int port_weeds = 1;
#define PLACE_ID 0x8009F78Eu        /* 1 = the outdoor farm */
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */
#define FIELD    0x80071DFCu        /* 25 rows of 45 squares, 8 bytes each: first what is on it */
#define WEEDS 0x40
#define ROWS 25
#define COLS 45
#define SQUARE 400
#define DOT 11.6f                   /* the shape is made for dots of this size */
#define FOOT_X 15.7f                /* where in the picture it grows out of the ground */
#define FOOT_Y 18.0f
#define PIN_X 14.5f                 /* the game puts this dot of the picture on a point 100 over the ground */
#define PIN_Y 13.5f

/* ------------------------------------------------------------ the game leaves its pictures out */
#define LOOK(addr) void o11_##addr##_orig(void)
LOOK(800d95ec); LOOK(800d981c); LOOK(800d9b14);
OVL_HOOK(11, 800d95ec, field_cell_look_spring) { if ((A0 == WEEDS && weeds_ready()) || stones_take(A0) || crops_take(A0, A1)) { V0 = 0; return; } o11_800d95ec_orig(); }
OVL_HOOK(11, 800d981c, field_cell_look_summer) { if ((A0 == WEEDS && weeds_ready()) || stones_take(A0) || crops_take(A0, A1)) { V0 = 0; return; } o11_800d981c_orig(); }
OVL_HOOK(11, 800d9b14, field_cell_look_fall)   { if ((A0 == WEEDS && weeds_ready()) || stones_take(A0) || crops_take(A0, A1)) { V0 = 0; return; } o11_800d9b14_orig(); }

/* ------------------------------------------------------------ the model */
typedef struct { float p[3], n[3], at[4]; } corner_t;       /* at: along 0 foot .. 1 tip, across -1 .. 1, the leaf 0..1, light that comes there */
#define NCORNER (int)(sizeof weed_corner / sizeof *weed_corner)
static corner_t *make(void) {
    int i, k, n = (int)(sizeof weed_at / sizeof *weed_at); float (*nrm)[3] = calloc((size_t)n, sizeof *nrm); corner_t *mesh = calloc(NCORNER, sizeof *mesh);
    for (i = 0; i < NCORNER; i += 3) {
        const u16 *c = &weed_corner[i]; float u[3], v[3], q[3];
        for (k = 0; k < 3; k++) { u[k] = (weed_at[c[1]][k] - weed_at[c[0]][k]) * 0.1f; v[k] = (weed_at[c[2]][k] - weed_at[c[0]][k]) * 0.1f; }
        q[0] = u[1] * v[2] - u[2] * v[1]; q[1] = u[2] * v[0] - u[0] * v[2]; q[2] = u[0] * v[1] - u[1] * v[0];
        if (q[1] * 0.45f - q[2] * 0.90f < 0) for (k = 0; k < 3; k++) q[k] = -q[k];       /* towards the camera */
        for (k = 0; k < 9; k++) nrm[c[k / 3]][k % 3] += q[k % 3];
    }
    for (i = 0; i < NCORNER; i++) {
        int c = weed_corner[i]; corner_t *o = &mesh[i]; float l = sqrtf(nrm[c][0] * nrm[c][0] + nrm[c][1] * nrm[c][1] + nrm[c][2] * nrm[c][2]) + 1e-6f;
        for (k = 0; k < 3; k++) { o->p[k] = weed_at[c][k] * 0.1f; o->n[k] = nrm[c][k] / l; }
        o->at[0] = weed_at[c][3] * 0.001f; o->at[1] = weed_at[c][4] * 0.001f; o->at[2] = weed_at[c][5] / (float)WEED_LEAVES; o->at[3] = weed_at[c][6] * 0.001f;
    }
    free(nrm); return mesh;
}

/* ------------------------------------------------------------ which ones */
typedef struct { float x, y, z, size, yaw, own, cut, bare; } plant_t;     /* own: a number of its own; cut: so many seconds ago; bare: held up, this far away */
#define HANDS 4
#define CUTS 32
static plant_t plant[ROWS * COLS + HANDS + CUTS]; static int nseen;
static struct { float x, y, z, t; } cut[CUTS]; static int ncut;
static GLuint prog, dprog, sprog, vao, vbo, ibo;
static int init(void);

static int here(void) { return gpu_gl && port_weeds && in_play() && init(); }        /* in his hands also indoors */
int weeds_ready(void) { int s = RD16(SEASON) & 3; return gpu_gl && port_weeds && outdoors() && s != 3 && init(); }
static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x3C6EF372u) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
static int square(int c, int r) { return on_farm() && c >= 0 && r >= 0 && c < COLS && r < ROWS && RD16(FIELD + (u32)(r * COLS + c) * 8) == WEEDS; }
static void place(int c, int r, plant_t *p) {       /* about where it grows; the camera decides the rest */
    memset(p, 0, sizeof *p); p->x = (float)(c * SQUARE - 4050); p->z = (float)(1250 - r * SQUARE); p->own = (dice((u32)c, (u32)r) & 255) / 255.0f;
}
/* pulled out, he holds it up as a picture that is loaded for whatever he carries: only what it shows tells that it is a weed */
static struct { float x, y, h, away; } hand[HANDS]; static int nhand;
void weeds_begin(void) { nhand = 0; }
static int known_picture(const glr_vtx_t *v, const glr_prim_t *p) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    float x0, x1, y0, y1, u0, u1, v0, v1; int i, j, page, clut; u32 h = 2166136261u;
    if (!port_weeds || !p->textured || p->semi || p->depth || v[0].z > 0) return 0;
#define LOW(q) fminf(fminf(v[0].q, v[1].q), v[2].q)
#define HIGH(q) fmaxf(fmaxf(v[0].q, v[1].q), v[2].q)
    u0 = LOW(u); u1 = HIGH(u); v0 = LOW(v); v1 = HIGH(v);
    if (u1 - u0 != 32 || v1 - v0 != 26 || !here()) return 0;
    page = p->tpx / 64 | p->tpy / 256 << 4; clut = p->clutx / 16 | p->cluty << 6;
    for (j = 0; j < 26; j++) for (i = 0; i < 32; i++) h = (h ^ texel_at(page, clut, (int)u0 + i, (int)v0 + j, 0)) * 16777619u;
    if (h != 0x21734F75u && h != 0x89790F84u) return 0;     /* the green one, the dry one */
    x0 = LOW(x); x1 = HIGH(x); y0 = LOW(y); y1 = HIGH(y);
    for (i = 0; i < nhand; i++) if (hand[i].x == (x0 + x1) / 2 && hand[i].y == y1) return 1;
    if (nhand == HANDS) return 0;
    hand[nhand].x = (x0 + x1) / 2; hand[nhand].y = y1; hand[nhand].h = y1 - y0; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}
int weeds_held(const glr_vtx_t *v, const glr_prim_t *p) {       /* the pictures of the field, or any other of a weed */
    float f[2]; int i, broke;
    if (known_picture(v, p)) return 1;
    if (!port_weeds || hand_code(v, p, &broke, f) != WEEDS || broke || !here()) return 0;
    f[0] += 16 - FOOT_X; f[1] -= 26 - FOOT_Y;
    for (i = 0; i < nhand; i++) if (hand[i].x == f[0] && hand[i].y == f[1]) return 1;
    if (nhand == HANDS) return 0;
    hand[nhand].x = f[0]; hand[nhand].y = f[1]; hand[nhand].h = FOOT_Y; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}
int weeds_break(float x, float y, float z) {
    if (!here()) return 0;
    if (ncut == CUTS) memmove(cut, cut + 1, sizeof *cut * (size_t)--ncut);
    cut[ncut].x = x; cut[ncut].y = y; cut[ncut].z = z; cut[ncut++].t = 0; return 1;
}
void weeds_clock(int clear) { int i, n = 0; for (i = 0; i < ncut; i++) if (!clear && (cut[i].t += 1 / 30.0f) < 0.75f) cut[n++] = cut[i]; ncut = n; }
int weeds_at(float x, float z, float r) {
    int c = (int)floorf((x + 4400) / SQUARE), q = (int)floorf((1600 - z) / SQUARE), i; plant_t p;
    if (!weeds_ready()) return 0;
    if (!on_farm()) { const item_t *it; for (i = items_here(&it) - 1; i >= 0; i--) if (it[i].code == WEEDS && hypotf(it[i].x - 78 - x, it[i].z + 78 - z) < r) return 1; return 0; }
    for (i = 0; i < 9; i++) if (square(c + i % 3 - 1, q + i / 3 - 1)) { place(c + i % 3 - 1, q + i / 3 - 1, &p); if (hypotf(p.x - 78 - x, p.z + 78 - z) < r) return 1; }
    return 0;
}
/* p->x, z: the point of the field that the game shows it at; from there to the ground under it */
static int lie(const view_t *v, plant_t *p, const float *eye) {
    float z, x, y, s[3], d[3], q; int j;
    z = v->m[6] * p->x - v->m[7] * 100 + v->m[8] * p->z + v->t[2]; if (z < v->h * 0.5f) return 0;
    x = v->ox + (v->m[0] * p->x - v->m[1] * 100 + v->m[2] * p->z + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p->x - v->m[4] * 100 + v->m[5] * p->z + v->t[1]) * v->h / z;
    if (x < v->x1 - 90 || x > v->x2 + 90 || y < v->y1 - 70 || y > v->y2 + 70) return 0;          /* a little beside the picture too: their shadows */
    s[0] = x + FOOT_X - PIN_X - v->ox; s[1] = y + FOOT_Y - PIN_Y - v->oy; s[2] = v->h;       /* the dot where its foot is seen; down to the ground there */
    for (j = 0; j < 3; j++) d[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
    if (d[1] < 1e-3f) return 0;
    q = -eye[1] / d[1]; p->x = eye[0] + d[0] * q; p->z = eye[2] + d[2] * q; p->size = q / DOT; return 1;       /* the picture is as many dots near and far */
}
static int wild(const view_t *v, plant_t *p, float x, float y, float z, const float *eye) {      /* one that does not grow on the field */
    static const float pin[2] = { PIN_X, PIN_Y }, foot[2] = { FOOT_X, FOOT_Y }; item_t it = { WEEDS, x, y, z }; float at[3], dot;
    memset(p, 0, sizeof *p); if (!item_lie(v, &it, pin, foot, eye, at, &dot)) return 0;
    p->x = at[0]; p->y = at[1]; p->z = at[2]; p->size = dot / DOT; p->own = (dice((u32)(int)x, (u32)(int)z) & 255) / 255.0f; return 1;
}
int weeds_step(const view_t *v) {
    int c, r, i, n = 0; float rl = hypotf(v->m[0], v->m[2]), rx = v->m[0] / rl, rz = v->m[2] / rl, yaw = atan2f(rz, rx), eye[3];       /* right on the picture */
    nseen = 0; for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    if (getenv("HMBTN_VIEWLOG")) { static int k; if (k++ % 60 == 0) rt_log("view: %f %f %f %f %f %f %f %f %f t %f %f %f o %f %f h %f x %d %d y %d %d margin %d\n", v->m[0], v->m[1], v->m[2], v->m[3], v->m[4], v->m[5], v->m[6], v->m[7], v->m[8], v->t[0], v->t[1], v->t[2], (double)v->ox, (double)v->oy, (double)v->h, (int)v->x1, (int)v->x2, (int)v->y1, (int)v->y2, (int)glr_margin); }
    if (!here() || (outdoors() && (RD16(SEASON) & 3) == 3)) return 0;       /* in winter none stand there: no shadows either */
    for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) if (square(c, r)) {
        place(c, r, &plant[n]); plant[n].yaw = yaw; n += lie(v, &plant[n], eye);
    }
    if (!on_farm()) { const item_t *it; for (i = items_here(&it) - 1; i >= 0; i--) if (it[i].code == WEEDS) { plant_t *p = &plant[n]; if (wild(v, p, it[i].x, it[i].y, it[i].z, eye)) { p->yaw = yaw; n++; } } }
    for (i = 0; i < ncut; i++) if (!on_farm()) { plant_t *p = &plant[n]; if (wild(v, p, cut[i].x, cut[i].y, cut[i].z, eye)) { p->yaw = yaw; p->cut = cut[i].t + 0.001f; n++; } }
    else {
        plant_t *p = &plant[n]; place((int)lrintf((cut[i].x + 4050) / SQUARE), (int)lrintf((1250 - cut[i].z) / SQUARE), p); p->x = cut[i].x; p->z = cut[i].z; p->yaw = yaw; p->cut = cut[i].t + 0.001f;
        if (lie(v, p, eye)) { p->y = fminf(cut[i].y, 0); n++; }
    }
    for (i = 0; i < nhand; i++) {       /* there where the picture was */
        plant_t *p = &plant[n++]; float q = fmaxf(hand[i].away, 200) / v->h, s[3], w[3]; int k;
        s[0] = (hand[i].x - 16 + FOOT_X + glr_margin - v->ox) * q - v->t[0]; s[1] = (hand[i].y - hand[i].h + FOOT_Y - v->oy) * q - v->t[1]; s[2] = v->h * q - v->t[2];
        for (k = 0; k < 3; k++) w[k] = v->back[k] * s[0] + v->back[3 + k] * s[1] + v->back[6 + k] * s[2];
        memset(p, 0, sizeof *p); p->x = w[0]; p->y = w[1]; p->z = w[2]; p->size = q / DOT; p->yaw = yaw; p->own = 0.4f; p->bare = hand[i].away - 6;
    }
    nseen = n;
    if (n) { gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *plant * n, plant, GL_STREAM_DRAW); }
    return n;
}

/* ------------------------------------------------------------ drawing */
#define BODY \
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec4 at; layout(location=3) in vec4 root; layout(location=4) in vec4 own;\n"      /* at: along, across, the leaf's number; own: turn, number, cut, held */ \
WIND_GLSL \
"vec3 plant(out vec3 n) {\n"         /* the wind lifts the leaves on one side, presses those on the other, and the tips flutter */ \
"  float c = cos(own.x), s = sin(own.x), g = wind_at(root.xz), t = u_wind.w, ph = own.y * 6.283 + at.z * 9.0, k = at.x * at.x; vec3 q = vec3(pos.x * c - pos.z * s, pos.y, pos.x * s + pos.z * c) * root.w; n = vec3(nrm.x * c - nrm.z * s, nrm.y, nrm.x * s + nrm.z * c);\n" \
"  float push = g * (22.0 + 11.0 * sin(t * 2.3 + ph) + 5.0 * sin(t * 5.1 + ph * 1.7)) * k * (0.35 + q.y / 110.0); q.xz += u_wind.xy * push; q.y -= push * 0.30 * sign(dot(q.xz, u_wind.xy)); q.y += g * k * 5.0 * sin(t * 7.0 + ph * 2.0 + at.y * 1.4);\n" \
"  if (own.z > 0.0) { float a = at.z * 47.0 + own.y * 6.0, u = 0.5 + 0.5 * sin(at.z * 91.0), f = min(own.z, 0.5); q *= 1.0 - smoothstep(0.45, 0.72, own.z); q += vec3(cos(a) * f * (240.0 + 260.0 * u), (430.0 + 330.0 * u) * f - 1450.0 * f * f, sin(a) * f * (240.0 + 260.0 * u)); }\n"      /* cut: the leaves fly apart */ \
"  return root.xyz + vec3(q.x, -max(q.y, 1.0), q.z);\n" \
"}\n"
static const char *VS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_shadow[24]; uniform int u_shadows;\n"
BODY SUN_GLSL TREE_SHADOW_GLSL
"out vec4 f_at; out vec3 f_n, f_w; out vec2 f_dark; flat out float f_own;\n"
"void main() {\n"
"  vec3 n, p = plant(n), v = u_r * p + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); if (own.w > 0.5) gl_Position.z = 4.0 * v.z / (own.w + 0.02 * (v.z - (u_r * root.xyz + u_t).z));\n"        /* in his hands: as far away as the picture was */
"  f_at = at; f_n = vec3(n.x, -n.y, n.z); f_w = p; f_own = own.y;\n"
"  vec3 g = u_r * root.xyz + u_t; vec2 fs = u_p.xy + g.xy * u_p.z / g.z; float dark = 0.0; for (int i = 0; i < u_shadows; i++) dark = max(dark, 1.0 - smoothstep(0.55, 1.0, length((fs - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  f_dark = vec2(dark, u_sunk.x > 0.5 ? sun_shadow(root.xyz + vec3(pos.x * 0.3, -60.0, pos.z * 0.3), vec3(0.0), own.y * 6.28, 5) : tree_shadow(root.xyz));\n"
"}\n";
static const char *FS =
"#version 450 core\n"
SUN_GLSL
"in vec4 f_at; in vec3 f_n, f_w; in vec2 f_dark; flat in float f_own; out vec4 o; uniform vec3 u_sunny, u_eye; uniform vec4 u_day;\n"        /* u_day: dry, rain, size of a dot */
"float veins(float t, float x) { return abs(fract(t * 6.0 - x * 0.80 - 0.35 * x * x + 0.5) - 0.5) * 2.0; }\n"       /* 0 on a vein, 1 between two; they run to the teeth */
"void main() {\n"
"  float t = f_at.x, x = abs(f_at.y), own = fract(f_at.z * 7.3 + f_own * 0.7), dry = u_day.x, fine = 1.0 - smoothstep(4.5, 10.0, u_day.z), clear = fine * (1.0 - smoothstep(0.22, 0.60, fwidth(t * 6.0 - x * 0.80 - 0.35 * x * x))); /* veins closer than the dots are left out */\n"
"  float free = smoothstep(0.20, 0.62, t); vec3 n = normalize(mix(vec3(0.0, -0.93, 0.0) + 0.45 * normalize(u_eye - f_w), normalize(f_n), 0.15 + 0.85 * free)), L = u_sunny, light, E = normalize(u_eye - f_w);\n"
"  vec3 deep = mix(vec3(0.11, 0.33, 0.10), vec3(0.38, 0.25, 0.11), dry), fresh = mix(vec3(0.35, 0.58, 0.17), vec3(0.67, 0.52, 0.26), dry), pale = mix(vec3(0.43, 0.63, 0.24), vec3(0.70, 0.56, 0.32), dry);\n"
"  vec3 c = mix(deep, fresh, clamp(0.16 + 0.58 * t + 0.26 * (own - 0.5) * free + 0.12 * (1.0 - x) * free, 0.0, 1.0));\n"
"  float v = veins(t, x), rib = 1.0 - smoothstep(0.02 + 0.05 * (1.0 - t), 0.09 + 0.09 * (1.0 - t), x);\n"
"  c = mix(c, pale, clear * 0.30 * (1.0 - smoothstep(0.04, 0.22, v)) * smoothstep(0.06, 0.16, x) * (1.0 - smoothstep(0.55, 0.90, x)));\n"
"  c = mix(c, pale, 0.50 * rib * (1.0 - 0.75 * t));\n"
"  c = mix(c, mix(vec3(0.50, 0.66, 0.21), vec3(0.36, 0.21, 0.10), dry), (0.34 + 0.2 * dry) * free * smoothstep(0.72, 1.0, x) + (0.10 + 0.35 * dry) * smoothstep(0.75, 1.0, t));\n"
"  float d = dot(n, L), form = 0.66 + 0.50 * max(d, 0.0) + 0.14 * max(-d, 0.0) * (1.0 - dry), hid = 0.0;\n"       /* light also comes through the leaves */
"  float shut = mix(0.50, 1.0, mix(1.0, f_at.w, 0.25 + 0.75 * free)) * mix(0.72, 1.0, smoothstep(0.0, 0.45, t));\n"
"  if (u_sunk.x > 0.5) { float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832; hid = max(f_dark.y, 0.85 * sun_cards(f_w + L * 40.0, noise, 7)); light = mix(u_lit, u_dark, hid); form = mix(form, 0.86, hid * 0.7); }\n"
"  else light = mix(vec3(1.0), vec3(0.58, 0.61, 0.70), f_dark.y) * (1.0 - 0.4 * f_dark.x);\n"
"  float shine = pow(max(dot(n, normalize(L + E)), 0.0), 26.0) * mix(0.13, 0.04, dry) * (1.0 - hid) + u_day.y * 0.20 * pow(max(-n.y, 0.0), 10.0);\n"
"  c = c * light * form * shut * 1.06 + shine * shut * light * mix(vec3(0.95, 1.0, 0.75), vec3(0.7, 0.8, 0.9), u_day.y);\n"
"  if (u_day.y > 0.0) c += u_day.y * vec3(0.16, 0.19, 0.21) * smoothstep(0.86, 1.0, fract(sin(floor(t * 14.0) * 12.9 + floor(f_at.y * 4.0) * 78.2 + f_at.z * 431.0) * 437.5)) * max(-n.y, 0.0);\n"       /* drops */
"  o = vec4(clamp(c, 0.0, 1.0), 0.0);\n"
"}\n";
static const char *DVS = "#version 450 core\nuniform vec4 u_sunm[3];\n" BODY "void main() { vec3 n; vec4 p = vec4(plant(n), 1.0); gl_Position = vec4(dot(u_sunm[0], p), dot(u_sunm[1], p), dot(u_sunm[2], p), 1.0); }\n";
static const char *DFS = "#version 450 core\nvoid main() { }\n";
/* the ground under a plant: less light gets there */
static const char *SVS =
"#version 450 core\n"
"layout(location=3) in vec4 root; layout(location=4) in vec4 own; uniform mat3 u_r; uniform vec3 u_t, u_p; out vec2 f_q;\n"
"void main() { f_q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; vec3 v = u_r * (root.xyz + vec3(f_q.x * 175.0 * root.w, -3.0, f_q.y * 175.0 * root.w)) + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); if (own.w > 0.5 || own.z > 0.0) gl_Position = vec4(0.0); }\n";
static const char *SFS = "#version 450 core\nin vec2 f_q; out vec4 o; void main() { float r = length(f_q); o = vec4(vec3(1.0) - vec3(0.50, 0.46, 0.38) * pow(max(1.0 - r, 0.0), 1.2), 1.0); }\n";

static int init(void) {
    static int done; int i; corner_t *mesh;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "weeds"); dprog = glr_program(DVS, DFS, "weeds and sun"); sprog = glr_program(SVS, SFS, "under weeds"); if (!prog || !dprog || !sprog) return 0;
    mesh = make(); gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *mesh * NCORNER, mesh, GL_STATIC_DRAW); free(mesh);
    for (i = 0; i < 3; i++) gl.VertexAttribPointer(i, i < 2 ? 3 : 4, GL_FLOAT, 0, sizeof *mesh, (void *)(size_t)(i * 12));
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(3 + i, 4, GL_FLOAT, 0, sizeof *plant, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(3 + i, 1); }
    for (i = 0; i < 5; i++) gl.EnableVertexAttribArray(i);
    rt_log("weeds: %d triangles each\n", NCORNER / 3);
    done = 1; return 1;
}
static void all(void) { gl.BindVertexArray(vao); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, NCORNER, nseen, 0); }
void weeds_sunpass(const float *m) {
    if (!nseen) return;
    gl.UseProgram(dprog); wind_uniforms(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); all();
}
void weeds_draw(const view_t *v, int sunny, int trees, int rain) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int i; GLuint p[2]; float eye[3];
    if (!nseen) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    p[0] = sprog; p[1] = prog;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
    for (i = 0; i < 2; i++) { gl.UseProgram(p[i]); gl.UniformMatrix3fv(gl.GetUniformLocation(p[i], "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p[i], "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p[i], "u_p"), v->ox, v->oy, v->h); }
    gl.UseProgram(sprog); gl.BindVertexArray(vao); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE); gl.DepthMask(0); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, nseen, 0); gl.Disable(GL_BLEND); gl.DepthMask(1);
    gl.UseProgram(prog); wind_uniforms(prog); gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), eye[0], eye[1], eye[2]);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(gl.GetUniformLocation(prog, "u_trees"), 0);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_day"), (RD16(SEASON) & 3) == 2 ? 1.0f : 0.0f, rain ? 1.0f : fmaxf(wet_plants(), dew_plants()), 11.6f / v->s, 0);
    gl.Uniform1i(gl.GetUniformLocation(prog, "u_shadows"), sunny ? 0 : glr_nshadow); if (!sunny && glr_nshadow) gl.Uniform4fv(gl.GetUniformLocation(prog, "u_shadow"), glr_nshadow, glr_shadow[0]);
    all();
}
