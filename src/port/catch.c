/* What he fishes out of the water. The game shows a small picture of it over his head; here it is a round fish with
 * scales, fins and an eye, of the shape, the bend, the colours and the size of that picture (tools/catch.py makes
 * assets/catch.hmc). It lives still: every few seconds it beats with its tail, in between only its gills and the tail's
 * tip move; the bones do not. Thrown on the ground it bends the other way, as in the game's second picture. Without the
 * file the game keeps its own pictures.
 * And the line: where the float comes down, water is thrown up and rings run away; it makes small ones as it bobs,
 * more of them when a fish pulls at it, and drops fly when he pulls it out. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "catch.h"
#include "items.h"
#include "jump.h"
#include "lights.h"
#include "rooms.h"
#include "water.h"
#include "wind.h"
#include "sun.h"
#include "fish.h"
#define PLANT_BEND "b = 0.0; "
#define PLANT_DECL "uniform vec4 u_beat;\n"         /* how far the tail goes now, across the picture x, y, and away from the camera; how far the gills are open */
#define PLANT_MORE \
"  float far_ = at.x * at.x; vec3 to = vec3(u_beat.x, 0.898 * u_beat.y - 0.0, 0.449 * u_beat.y) + vec3(0.0, 0.449, -0.898) * u_beat.z; q += vec3(to.x * c - to.z * s, to.y, to.x * s + to.z * c) * far_ * root.w;\n" \
"  q += n * u_beat.w * root.w * smoothstep(0.10, 0.18, at.x) * (1.0 - smoothstep(0.20, 0.30, at.x));\n"
#define PLANT_DEPTH "  gl_Position.z = 4.0 * v.z / (own.z + 0.02 * (v.z - (u_r * root.xyz + u_t).z));\n"
#define PLANT_HID "hid = 0.0; "
#include "plantgl.h"

int port_catch = 1, port_cast = 1, port_lamp = 1;
#define KINDS 10
#define HANDS 4
#define CLOCK 0x8006C844u
typedef struct { u16 code; u8 stage, dry; u32 first, count, none; } model_t;
typedef struct { float x, y, z, size, yaw, own, near_, whole; } thing_t;
/* x, y: which way the tail beats, in dots of the picture; deep: towards the camera and away; quick: beats in a second; big: of the splash */
static const struct { u16 code; float x, y, deep, quick, big; } kind[KINDS] = {
    { 0xA1, -0.7f, 2.0f, 3.2f, 5.5f, 1.25f }, { 0xA2, 0.6f, 1.8f, 2.8f, 6.5f, 1.0f }, { 0xA3, 0.3f, 1.4f, 2.0f, 8.0f, 0.7f },       /* large, medium, small */
    { 0xEC, 0, 0, 0, 1, 0.6f },                                                                    /* only bones */
    { 0xED, 1.6f, 1.7f, 3.0f, 5.0f, 1.3f }, { 0xEE, 1.2f, 1.5f, 2.6f, 6.5f, 1.0f }, { 0xEF, 2.2f, 0.3f, 2.6f, 4.0f, 1.3f },         /* carp, char, catfish */
    { 0xF0, 0.4f, 0.8f, 1.0f, 2.2f, 0.9f }, { 0xF1, 0.2f, 1.3f, 2.6f, 3.6f, 1.3f }, { 0xF2, 1.5f, 1.2f, 2.8f, 5.0f, 1.3f } };      /* squid, angler, sea bream */
static model_t model[KINDS * 2]; static thing_t thing[HANDS]; static int what[HANDS], nseen;
static struct { int k; float x, y, away; } hand[HANDS]; static int nhand;
static GLuint prog, dprog, vao, vbo, ibo, ebo;

static int init(void) {
    static int done; char path[600], *base; FILE *f; u8 *b; long n; u32 i, k = 0, nv, ni; const u8 *p;
    if (done) return done > 0;
    done = -1; base = SDL_GetBasePath(); snprintf(path, sizeof path, "%sassets/catch.hmc", base ? base : ""); SDL_free(base);
    if (!(f = fopen(path, "rb"))) { rt_log("catch: no %s\n", path); return 0; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc((size_t)n + 1);
    if (b && n >= 8 + (long)sizeof model + 8 && fread(b, 1, (size_t)n, f) == (size_t)n && !memcmp(b, "HMC1", 4)) memcpy(&k, b + 4, 4);
    fclose(f); if (k != KINDS * 2) { free(b); return 0; }
    memcpy(model, b + 8, sizeof model); p = b + 8 + sizeof model; memcpy(&nv, p, 4); memcpy(&ni, p + 4, 4); p += 8;
    for (i = 0; i < KINDS * 2 && model[i].code == kind[i / 2].code; i++) {}         /* both pictures of one, then the next */
    if (i < KINDS * 2 || (long)(p - b) + (long)nv * 20 + (long)ni * 4 > n) { free(b); return 0; }
    prog = glr_program(VS, FS, "fish in his hands"); dprog = glr_program(DVS, DFS, "fish in his hands and sun");
    if (!prog || !dprog) { free(b); return 0; }
    gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo); gl.GenBuffers(1, &ebo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ni * 4, p + nv * 20, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)nv * 20, p, GL_STATIC_DRAW);
    gl.VertexAttribPointer(0, 3, GL_SHORT, 0, 20, (void *)0); gl.VertexAttribPointer(1, 1, GL_UNSIGNED_SHORT, 1, 20, (void *)6); gl.VertexAttribPointer(2, 4, GL_BYTE, 0, 20, (void *)8);
    gl.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)12); gl.VertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)16);
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(5 + i, 4, GL_FLOAT, 0, sizeof *thing, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(5 + i, 1); }
    for (i = 0; i < 7; i++) gl.EnableVertexAttribArray(i);
    rt_log("catch: %d fish, %u triangles\n", KINDS, ni / 3); free(b); done = 1; return 1;
}
void catch_begin(void) { nhand = 0; }
int catch_held(const glr_vtx_t *v, const glr_prim_t *p) {
    float f[2]; int i, k, second, id;
    if (!port_catch || !gpu_gl || !(id = hand_code(v, p, &second, f)) || id < 0xA1 || id > 0xF2 || !in_play()) return 0;
    for (k = 0; k < KINDS && kind[k].code != id; k++) {}
    if (k == KINDS || !init()) return 0;
    for (i = 0; i < nhand; i++) if (hand[i].x == f[0] && hand[i].y == f[1]) return 1;         /* the other half of the same picture */
    if (nhand == HANDS) return 0;
    hand[nhand].k = k * 2 + (second != 0); hand[nhand].x = f[0]; hand[nhand].y = f[1]; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}
int catch_step(const view_t *v) {
    float yaw = atan2f(v->m[2], v->m[0]); int i, j;
    nseen = 0; if (!nhand) return 0;
    for (i = 0; i < nhand; i++) {        /* there where the picture was */
        thing_t *o = &thing[nseen]; float q = fmaxf(hand[i].away, 200) / v->h, s[3], w[3]; s[0] = (hand[i].x + glr_margin - v->ox) * q - v->t[0]; s[1] = (hand[i].y - v->oy) * q - v->t[1]; s[2] = v->h * q - v->t[2];
        for (j = 0; j < 3; j++) w[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
        *o = (thing_t){ w[0], w[1], w[2], q, yaw, 0.4f, hand[i].away - 6, 0 }; what[nseen++] = hand[i].k;
    }
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *thing * nseen, thing, GL_STREAM_DRAW);
    return nseen;
}
/* it struggles for half a second or so, then rests; the longer he holds it the calmer it gets */
static void beat(int k, float b[4]) {
    static u32 since, seen; static int who = -1; static float next, ends; static u32 dice = 0x2545F491u; float t, much = 0, a;
    memset(b, 0, 4 * sizeof *b); if (kind[k / 2].deep == 0) return;
    if (who != k / 2 || vblank_count - seen > 30) { who = k / 2; since = vblank_count; next = 0.15f; ends = 1.1f; dice ^= vblank_count * 2654435761u; if (!dice) dice = 1; } seen = vblank_count;
    t = (vblank_count - since) / 60.0f;
    if (t > ends) { float calm = fminf(t / 40, 1); dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; next = t + 1.2f + 2.2f * (dice % 1000) / 1000.0f + 3 * calm; ends = next + 0.45f + 0.5f * (dice / 1000 % 1000) / 1000.0f; }
    if (t > next) { float x = (t - next) / (ends - next); much = sinf(3.14159f * x); much = sqrtf(fmaxf(much, 0)); }
    a = sinf(6.2832f * kind[k / 2].quick * t); much = 0.07f + 0.93f * much; if (much < 0.10f) a = sinf(6.2832f * 0.45f * t);
    b[0] = kind[k / 2].x * a * much; b[1] = kind[k / 2].y * a * much; b[2] = kind[k / 2].deep * sinf(6.2832f * (much < 0.10f ? 0.45f : kind[k / 2].quick) * t - 0.9f) * much; b[3] = 0.16f * (0.5f + 0.5f * sinf(t * 5.2f));
}
static void all_of_them(GLuint p) {
    int i; float b[4]; wind_uniforms(p); gl.Uniform4f(gl.GetUniformLocation(p, "u_man"), 1e6f, 0, 1e6f, 0); gl.BindVertexArray(vao);
    for (i = 0; i < nseen; i++) { beat(what[i], b); gl.Uniform4f(gl.GetUniformLocation(p, "u_beat"), b[0], b[1], b[2], b[3]); gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, (GLsizei)model[what[i]].count, GL_UNSIGNED_INT, (void *)((size_t)model[what[i]].first * 4), 1, (GLuint)i); }
}
void catch_sunpass(const float *m) { if (nseen) { gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); all_of_them(dprog); } }
void catch_draw(const view_t *v, int sunny, int trees, int rain) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int i; float eye[3];
    if (!nseen) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.Disable(GL_BLEND); gl.DepthMask(1);
    gl.UseProgram(prog); gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), eye[0], eye[1], eye[2]);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(gl.GetUniformLocation(prog, "u_trees"), 0);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_day"), rain ? 0.6f : 0.25f, 11.6f / v->s, 0, 0);         /* wet, always */
    gl.Uniform1i(gl.GetUniformLocation(prog, "u_shadows"), sunny ? 0 : glr_nshadow); if (!sunny && glr_nshadow) gl.Uniform4fv(gl.GetUniformLocation(prog, "u_shadow"), glr_nshadow, glr_shadow[0]);
    all_of_them(prog);
}

/* ------------------------------------------------------------ the angler's lamp
 * As the real one lures small fish in the dark, it shines a little: hardly to be seen by day, softly at night and in the mines. */
static GLuint gprog, gvao, g_dep, g_fbo; static struct { view_t v; float x, y, near_, dot_; int due, w, h, in_hand, in_pond; float px, py, pnear, pdot; } lamp;
static const char *GVS =
"#version 450 core\n"
"uniform vec4 u_at, u_org; layout(binding=1) uniform sampler2D u_depth; out vec2 f_c; flat out float f_open;\n"      /* at: x, y, how near, half its size in dots; org: the picture's corner, dots, size of its depth */
"void main() {\n"
"  f_c = (vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0) * u_at.w; vec2 s = u_at.xy * u_org.z - u_org.xy; f_open = 0.0; ivec2 m = textureSize(u_depth, 0) - 1;\n"
"  for (int i = 0; i < 9; i++) { float a = float(i) * 2.4, d = texelFetch(u_depth, clamp(ivec2(s + vec2(cos(a), sin(a)) * sqrt(float(i)) * 0.25 * u_org.z), ivec2(0), m), 0).r; if (d <= 0.0 || 4.0 / d > u_at.z - 60.0) f_open += 1.0 / 9.0; }\n"
"  gl_Position = vec4((u_at.xy + f_c) / vec2(512.0, 256.0) - 1.0, 0.5, 1.0);\n"
"}\n";
static const char *GFS =
"#version 450 core\n"
"in vec2 f_c; flat in float f_open; uniform float u_k, u_big; uniform int u_what; uniform vec3 u_take; out vec4 o;\n"
"void main() {\n"
"  if (u_what == 2) { o = vec4(u_take, 0.0); return; }\n"
"  float r = length(f_c) / max(u_big, 0.05), k = u_k * f_open, end = 1.0 - smoothstep(8.0, 13.0, r); vec3 c;\n"
"  if (u_what == 0) c = vec3(1.0, 0.86, 0.30) * k * 0.34 * exp(-r * r / 30.0) * end;\n"             /* what is next to it gets some of its light */
"  else c = k * (vec3(0.95, 0.88, 0.38) * 0.75 * smoothstep(1.0, 0.45, r) + vec3(1.0, 0.84, 0.26) * (0.34 * exp(-r * r / 5.0) + 0.13 * exp(-r / 3.2)) * end);\n"
"  o = vec4(c + (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0 * step(0.004, c.r), 0.0);\n"
"}\n";
static void shine(float k) {
    const view_t *v = &lamp.v; int i; float t = (vblank_count % 1000000) / 60.0f;
    int n; if (k <= 0.01f) return;
    k *= 0.90f + 0.10f * sinf(t * 1.7f) * sinf(t * 0.63f + 1);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindFramebuffer(GL_FRAMEBUFFER, glr_shown_fbo()); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(v->x1 * v->s, v->y1 * v->s, lamp.w, lamp.h);
    gl.Viewport(0, 0, 1024 * v->s, 512 * v->s); gl.UseProgram(gprog); gl.BindVertexArray(gvao); gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, g_dep); gl.ActiveTexture(GL_TEXTURE0);
    gl.Uniform4f(gl.GetUniformLocation(gprog, "u_org"), (float)(v->x1 * v->s), (float)(v->y1 * v->s), (float)v->s, 0); gl.Uniform1f(gl.GetUniformLocation(gprog, "u_k"), k);
    gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    for (n = 0; n < 2; n++) if (n ? lamp.in_pond : lamp.in_hand) for (i = 0; i < 2; i++) { if (n) gl.Uniform4f(gl.GetUniformLocation(gprog, "u_at"), lamp.px, lamp.py, lamp.pnear, 13 * lamp.pdot); else gl.Uniform4f(gl.GetUniformLocation(gprog, "u_at"), lamp.x, lamp.y, lamp.near_, 13 * lamp.dot_); gl.Uniform1f(gl.GetUniformLocation(gprog, "u_big"), n ? lamp.pdot : lamp.dot_); gl.BlendFuncSeparate(i ? GL_ONE_MINUS_DST_COLOR : GL_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE); gl.Uniform1i(gl.GetUniformLocation(gprog, "u_what"), i); gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
    gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
}
static void darken(float r, float g, float b) {      /* what the game was about to do, when nothing else here has done it */
    const view_t *v = &lamp.v; gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindFramebuffer(GL_FRAMEBUFFER, glr_shown_fbo()); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(v->x1 * v->s, v->y1 * v->s, lamp.w, lamp.h);
    gl.Viewport(0, 0, 1024 * v->s, 512 * v->s); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE); gl.UseProgram(gprog); gl.BindVertexArray(gvao);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, g_dep); gl.ActiveTexture(GL_TEXTURE0); gl.Uniform4f(gl.GetUniformLocation(gprog, "u_at"), 512, 256, 0, 512); gl.Uniform4f(gl.GetUniformLocation(gprog, "u_org"), 0, 0, 1, 0);
    gl.Uniform1i(gl.GetUniformLocation(gprog, "u_what"), 2); gl.Uniform3f(gl.GetUniformLocation(gprog, "u_take"), r, g, b); gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4); gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
}
void catch_lamp_begin(void) { lamp.due = 0; }
/* the scene is drawn, its depth is in fbo from x, y on: where the lamp is, and what stands before it */
void catch_lamp(const view_t *v, GLuint fbo, int x, int y, int w, int h) {
    static int W, H, bad; static const float at[3] = { -12.84f, 11.08f, 4.19f }; const thing_t *o = 0; float c, s, p[3], q[3], much; int i, X, Y, R, X2, Y2;
    lamp.in_hand = lamp.in_pond = 0; if (!port_lamp || bad || w <= 0 || h <= 0) return;
    if (port_catch) for (i = 0; i < nseen; i++) if (kind[what[i] / 2].code == 0xF1) o = &thing[i];
    { float e[4]; if (fish_lamp(v, e)) { lamp.in_pond = 1; lamp.px = e[0]; lamp.py = e[1]; lamp.pnear = e[2]; lamp.pdot = 1.6f * e[3]; } }
    if (!o && !lamp.in_pond) return;
    if (!gprog) { if (!(gprog = glr_program(GVS, GFS, "the angler's lamp"))) { bad = 1; return; } gl.GenVertexArrays(1, &gvao); gl.GenFramebuffers(1, &g_fbo); }
    lamp.v = *v; lamp.w = w; lamp.h = h; lamp.dot_ = 1;
    if (o) {
        c = cosf(o->yaw); s = sinf(o->yaw); p[0] = o->x + (at[0] * c - at[2] * s) * o->size; p[1] = o->y - at[1] * o->size; p[2] = o->z + (at[0] * s + at[2] * c) * o->size;
        for (i = 0; i < 3; i++) q[i] = v->m[i * 3] * p[0] + v->m[i * 3 + 1] * p[1] + v->m[i * 3 + 2] * p[2] + v->t[i];
        if (q[2] >= v->h * 0.5f) { lamp.in_hand = 1; lamp.x = v->ox + q[0] * v->h / q[2]; lamp.y = v->oy + q[1] * v->h / q[2]; lamp.near_ = o->near_; }
    }
    if (w != W || h != H) { if (g_dep) gl.DeleteTextures(1, &g_dep); gl.GenTextures(1, &g_dep); gl.BindTexture(GL_TEXTURE_2D, g_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, g_fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_dep, 0); W = w; H = h; }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, g_fbo);
    for (i = 0; i < 2; i++) {
        float lx = i ? lamp.px : lamp.x, ly = i ? lamp.py : lamp.y; if (!(i ? lamp.in_pond : lamp.in_hand)) continue;
        R = 4 * v->s; X = (int)(lx * v->s) - v->x1 * v->s - R; Y = (int)(ly * v->s) - v->y1 * v->s - R; X2 = X + 2 * R; Y2 = Y + 2 * R; if (X < 0) X = 0; if (Y < 0) Y = 0; if (X2 > w) X2 = w; if (Y2 > h) Y2 = h;
        if (X >= X2 || Y >= Y2) { if (i) lamp.in_pond = 0; else lamp.in_hand = 0; continue; }
        gl.BlitFramebuffer(x + X, y + Y, x + X2, y + Y2, X, Y, X2, Y2, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
    if (!lamp.in_hand && !lamp.in_pond) { gl.BindFramebuffer(GL_FRAMEBUFFER, glr_shown_fbo()); return; }
    { float t = (float)((s16)RD16(0x80070CF8u) * 60 + (s16)RD16(0x80070CFAu)), late; if (t < 720) t += 1440; late = fminf(fmaxf((t - 1080) / 100, 0), 1) * (1 - fminf(fmaxf((t - 1740) / 90, 0), 1));
      much = cave_here() ? 0.85f : outdoors() ? 0.16f : RD16(0x8009F78Eu) == 6 ? 0.16f + 0.70f * late : 0.16f + 0.40f * late; }
    lamp.due = outdoors(); shine(much); gl.BindFramebuffer(GL_FRAMEBUFFER, glr_shown_fbo());
}
/* the game has darkened the picture for the night: now it is seen to shine */
int catch_tint(u32 packet, int r, int g, int b, int dimmed) {
    float k = (r / 255.0f - 0.02f) / 0.25f; if (!lamp.due || !lights_is_tint(packet, r, g, b)) return 0;
    if (lamp.due == 1) { lamp.due = 2; glr_flush(); if (!dimmed) darken(r / 255.0f, g / 255.0f, b / 255.0f); k = k < 0 ? 0 : k > 1 ? 1 : k; shine(0.86f * k * k * (3 - 2 * k)); }
    return 1;
}

/* ------------------------------------------------------------ the line and the water */
#define FLOAT_AT 0x8012DB78u        /* where the float came down: x, y, z, 16 bits each */
#define SPLASHED 0x80128C80u        /* the game's own little splash, a moving picture */
float catch_big(int code) { int k; if (code == 0x186) return 0.8f; for (k = 0; k < KINDS; k++) if (kind[k].code == code) return kind[k].big; return 0.75f; }
static int ours;                     /* the last thing that came down on water: we drew it */
enum { WAITS, HOOKED, EMPTY, CAUGHT };
void o11_800cc4e0_orig(void); void o11_8011ffa8_orig(void); void o11_80120850_orig(void); void f_80015c50_orig(void);
OVL_HOOK(11, 800cc4e0, thrown_item_settle) {       /* the line, a fish or something else comes down on water */
    u32 it = A0; int code = (s16)RD16(it + 2), k; float big = 0.75f;
    o11_800cc4e0_orig();
    if (V0 && getenv("HMBTN_JUMPLOG")) rt_log("cast: %x comes down at %d %d %d, blank %u\n", code, (int)RD32(it + 36), (int)RD32(it + 40), (int)RD32(it + 44), vblank_count);
    if (!V0) return;
    ours = 0; if (!port_cast || !jump_ready()) return;
    for (k = 0; k < KINDS; k++) if (kind[k].code == code) big = kind[k].big;
    ours = jump_hit((float)(s32)RD32(it + 36), (float)(s32)RD32(it + 40), (float)(s32)RD32(it + 44), code == 0x186 ? 0.8f : big, 1);
}
OVL_HOOK(11, 8011ffa8, fishing_player_frame) {
    u32 him = A0; int was = RD16(him + 60), now;
    if (was == WAITS && getenv("HMBTN_BITE")) {        /* tests, "code": after a second and a half that very thing bites */
        static const u16 first[4] = { 0x86D0, 0x86F8, 0x8708, 0x872C }; static int n; int i; u32 wait = 0x8012DB48u + 4;
        if (vblank_count % 200 == 0) n = 0;
        if (++n > 45 && RD32(wait) > 1) WR32(wait, 1);
        for (i = 0; i < 4; i++) { WR16(0x80120000u + first[i] + 2, 100); WR16(0x80120000u + first[i] + 4, (u32)strtoul(getenv("HMBTN_BITE"), 0, 16)); }
    }
    o11_8011ffa8_orig(); now = RD16(him + 60); { extern int test_letgo; static int from = -1, t; if (from < 0) from = getenv("HMBTN_AUTOCATCH") ? atoi(getenv("HMBTN_AUTOCATCH")) : 0; t = now == 1 ? t + 1 : 0; if (from && t > 4 && (int)vblank_count >= from) test_letgo = 1; } if (was != now && getenv("HMBTN_JUMPLOG")) rt_log("cast: blank %u, state %d to %d\n", vblank_count, was, now);
    if (!port_cast || was == now || !jump_ready() || !((was == HOOKED && now == CAUGHT) || (was == WAITS && now == EMPTY))) return;
    jump_hit((float)(s16)RD16(FLOAT_AT), (float)(s16)RD16(FLOAT_AT + 2), (float)(s16)RD16(FLOAT_AT + 4), now == CAUGHT ? 0.85f : 0.35f, 0);
}
OVL_HOOK(11, 80120850, fishing_draw_marker) {      /* thirty times a second while it is in the water; A0: something pulls at it */
    int pulls = A0 != 0; static int n; { extern int link_role; extern void coop_line(int); if (link_role) coop_line(pulls ? 2 : 1); }
    o11_80120850_orig(); n++;
    if (port_cast && jump_ready()) jump_float((float)(s16)RD16(FLOAT_AT), (float)(s16)RD16(FLOAT_AT + 2), (float)(s16)RD16(FLOAT_AT + 4), pulls, n);
}
HOOK_FN(80015c50, anim_draw_sprt_advance) { if (A1 == SPLASHED && ours) A2 = A3 = (u32)-700; f_80015c50_orig(); }        /* its own splash goes on, but out of sight */
