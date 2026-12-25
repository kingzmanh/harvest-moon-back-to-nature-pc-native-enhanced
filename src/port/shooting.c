/* Shooting stars. On a clear night one falls now and then, seldom two in a minute; it takes
 * half a second, the bright ones a little longer and leave a trail that fades. Four times a
 * year the earth meets a swarm, on the days when it really does: Lyrids in spring, Perseids
 * in summer, Orionids in autumn, Geminids in winter. Then many come, all from one side.
 * The camera looks down, so they are seen in the water; only the summit shows the sky itself. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "glr.h"
#include "lights.h"
#include "shooting.h"

int port_shooting = 1;
#define WEATHER 0x8007AD00u
#define YEAR    0x80070CF0u
#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u         /* 0 .. 29 */

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float minute(void) { float t = (float)((s16)RD16(0x80070CF8u) * 60 + (s16)RD16(0x80070CFAu)); return t < 720 ? t + 1440 : t; }
static float dark(void) { float t = minute(); return smooth(1140, 1215, t) * (1 - smooth(1680, 1740, t)); }
int shooting_ready(void) { return gpu_gl && port_shooting && outdoors() && !RD16(WEATHER) && dark() > 0.02f; }
static u32 seed = 1234577; static float roll(void) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; }

/* how many seconds pass between two, on the average */
static float seldom(void) {
    static const u8 best[4] = { 21, 11, 20, 13 }; static const float swarm[4] = { 9, 4.5f, 8, 5 }; static float test = -1; int s = RD16(SEASON) & 3, d = (s16)RD16(DAY) - best[s];
    if (test < 0) test = getenv("HMBTN_SHOOT") ? (float)atof(getenv("HMBTN_SHOOT")) : 0;        /* tests: that many seconds */
    if (test > 0) return test;
    return d == 0 ? swarm[s] : d == 1 && s == 1 ? 6 : d == -1 || d == 1 ? 18 : 38;
}
static struct { int on, where; u32 born; float x, y, dx, dy, way, life, tail, wide, bright, tone, train; } star[3];
static float sway[2]; static int due, bad; static view_t view; static float under[4]; static int area;

void shooting_step(float unit, float (*try_)(void *me, float at[2]), void *me, int where) {
    static u32 last; float dt = (vblank_count - last) / 60.0f, at[2], good, turn, big, side; int i;
    if (last == vblank_count) return;
    if (!last && !getenv("HMBTN_SHOOTLOG")) seed ^= (u32)time(NULL) * 2654435761u;
    last = vblank_count; if (area != (int)RD32(AREA_MAP)) { area = (int)RD32(AREA_MAP); memset(star, 0, sizeof star); return; }
    for (i = 0; i < 3; i++) if (star[i].on && (vblank_count - star[i].born) / 60.0f > star[i].life + 1.6f) star[i].on = 0;
    if (dt > 0.5f || roll() > dt / seldom() * dark()) return;
    for (i = 0; i < 3 && star[i].on; i++) {} if (i == 3) return;
    good = try_(me, at); if (good <= 0 || roll() > 0.35f + 1.3f * good) return;            /* a small pond shows fewer than a lake */
    big = roll(); big = big * big * big; side = seldom() < 20 ? 0 : 1;                      /* a swarm comes from one side */
    { u32 h = (u32)((s16)RD16(YEAR) * 120 + (RD16(SEASON) & 3) * 30 + (s16)RD16(DAY)) * 2654435761u; turn = (h >> 16) % 2 ? 0.50f : 2.64f; turn += (roll() - 0.5f) * (side ? 0.9f : 0.42f); if (side && roll() < 0.5f) turn = 3.1416f - turn; }
    star[i].dx = cosf(turn); star[i].dy = sinf(turn); star[i].way = unit * (0.42f + 0.40f * roll() + 0.45f * big); star[i].life = 0.42f + 0.22f * roll() + 0.45f * big; star[i].tail = star[i].way * (0.62f + 0.22f * big);
    star[i].wide = 1 + 0.75f * big; star[i].bright = 0.62f + 0.30f * roll() + 0.55f * big; star[i].tone = roll() < 0.3f ? 0.5f + 0.5f * big : 0.15f; star[i].train = big > 0.25f ? 0.30f * big + 0.05f : 0;
    star[i].x = at[0] - star[i].dx * star[i].way * 0.5f; star[i].y = at[1] - star[i].dy * star[i].way * 0.5f; star[i].where = where; star[i].born = vblank_count; star[i].on = 1; sway[0] = sway[1] = 0;
    if (getenv("HMBTN_SHOOTLOG")) rt_log("shooting star: blank %u, water %d, middle %.0f %.0f, way %.0f in %.2f s, bright %.2f, good %.2f\n", vblank_count, where, at[0], at[1], star[i].way, star[i].life, star[i].bright, good);
}
/* wide: one of these units in the picture's measure */
void shooting_uniforms(GLuint p, int where, float mx, float my) {
    float a[FALLS][4], g[FALLS][4]; int i; static const float WIDE[4] = { 11, 11, 11, 0.72f }; memset(a, 0, sizeof a); memset(g, 0, sizeof g);
    if (shooting_ready()) for (i = 0; i < 3; i++) if (star[i].on && star[i].where == where) {
        float t = (vblank_count - star[i].born) / 60.0f, u = t / star[i].life, over = t - star[i].life, h, e, k = dark(), burn;
        h = (u > 1 ? 1 : u) * star[i].way; e = h - star[i].tail * (over > 0 ? fmaxf(0, 1 - over / 0.22f) : 1); if (e < 0) e = 0;
        burn = smooth(0, 0.25f, u) * (0.55f + 0.45f * smooth(0.3f, 0.8f, u)) * (over > 0 ? fmaxf(0, 1 - over / 0.22f) : 1) * (1 + star[i].train * 1.6f * expf(-powf((u - 0.90f) / 0.07f, 2)));       /* the big ones flare up at the end */
        a[i][0] = star[i].x + star[i].dx * h + mx; a[i][1] = star[i].y + star[i].dy * h + my; a[i][2] = star[i].x + star[i].dx * e + mx; a[i][3] = star[i].y + star[i].dy * e + my;
        g[i][0] = star[i].bright * burn * k; g[i][1] = WIDE[where] * star[i].wide; g[i][2] = star[i].tone; g[i][3] = 1;
        if (star[i].train > 0) { float from = star[i].way * 0.30f, to = fmaxf(from, h - star[i].tail * 0.3f); a[i + 3][0] = star[i].x + star[i].dx * to + mx; a[i + 3][1] = star[i].y + star[i].dy * to + my; a[i + 3][2] = star[i].x + star[i].dx * from + mx; a[i + 3][3] = star[i].y + star[i].dy * from + my;
            g[i + 3][0] = to > from ? star[i].train * k * (over > 0 ? expf(-over / 0.42f) * (1 - smooth(1.2f, 1.6f, over)) : 1) : 0; g[i + 3][1] = WIDE[where] * (0.9f + 0.5f * fmaxf(0, over)); g[i + 3][2] = 0.8f; }
    }
    gl.Uniform4fv(gl.GetUniformLocation(p, "u_fall"), FALLS, a[0]); gl.Uniform4fv(gl.GetUniformLocation(p, "u_blaze"), FALLS, g[0]);
}
static int any(int where) { int i, n = 0; for (i = 0; i < 3; i++) n += star[i].on && star[i].where == where; return n; }

/* ------------------------------------------------------------ the summit */
/* Its sky is painted on a wall far behind the hills: stars and clouds, and the ridge of the last
 * hills below. A star falls behind the clouds and the ridge, which are told by their colour. */
#define RIDGE (-5316.0f)
static GLuint prog, dprog, vao, fbo_, t_dep, t_col; static int tw, th;
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *FS = "#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_shown; uniform vec3 u_org; out vec4 o;\n" SHOOT_GLSL
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy - u_org.xy); float d = texelFetch(u_depth, px, 0).r; if (d > 4.0 / 12000.0) discard;\n"
"  vec3 b = texelFetch(u_shown, px, 0).rgb; float clear_ = 1.0 - smoothstep(0.34, 0.52, b.g / max(b.b, 0.02)); if (clear_ <= 0.0) discard;\n"
"  o = vec4(falling((gl_FragCoord.xy) / u_org.z, 1.0 / u_org.z) * clear_, 0.0);\n"
"}\n";
static const char *DS = "#version 450 core\nuniform vec3 u_take; out vec4 o; void main() { o = vec4(u_take, 0.0); }\n";
static GLuint picture(GLenum f, int w, int h) { GLuint t; gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, f, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); return t; }
static float ridge(const view_t *v) { return v->oy + (v->t[1] + RIDGE) * v->h / 17400; }       /* how far down the picture the sky reaches */
static float in_sky(void *me, float at[2]) { const view_t *v = me; float top = (float)v->y1, low = ridge(v), tall = low - top; if (tall < 9) return 0; at[0] = v->x1 + (v->x2 - v->x1) * (0.05f + 0.90f * roll()); at[1] = top + tall * (0.10f + 0.65f * roll()); return 0.3f + tall / 60; }
void shooting_begin(void) { due = 0; }
void shooting_scene(const view_t *v, GLuint fbo, int w, int h) {
    static float was[2]; due = 0; if (RD16(AREA_PLACE) != 15 || bad) return;
    shooting_step(130, in_sky, (void *)v, 3); sway[0] += (v->t[0] - was[0]) * v->h / 17400; sway[1] += (v->t[1] - was[1]) * v->h / 17400; was[0] = v->t[0]; was[1] = v->t[1];        /* he walks, the sky stays */
    if (getenv("HMBTN_SHOOTLOG") && vblank_count % 60 < 2) rt_log("summit: t %.0f %.0f %.0f, h %.0f, oy %.0f, picture %d..%d, sky down to %.0f\n", v->t[0], v->t[1], v->t[2], v->h, v->oy, v->y1, v->y2, ridge(v));
    if (!any(3)) return;
    if (!prog) { if (!(prog = glr_program(VS, FS, "shooting stars")) || !(dprog = glr_program(VS, DS, "nightfall"))) { bad = 1; return; } gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &fbo_); }
    if (w != tw || h != th) { if (t_dep) { gl.DeleteTextures(1, &t_dep); gl.DeleteTextures(1, &t_col); } t_dep = picture(GL_DEPTH_COMPONENT32F, w, h); t_col = picture(GL_RGBA8, w, h); gl.BindFramebuffer(GL_FRAMEBUFFER, fbo_); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); tw = w; th = h; }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo_); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); view = *v; due = 1;
}
int shooting_tint(u32 packet, int r, int g, int b, int dimmed) {
    const view_t *v = &view; int x = v->x1 * v->s, y = v->y1 * v->s; GLuint f = glr_shown_fbo();
    if (due == 2) return lights_is_tint(packet, r, g, b);
    if (!due || !lights_is_tint(packet, r, g, b)) return 0;
    due = 2; glr_flush();
    if (!dimmed) {
        gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindFramebuffer(GL_FRAMEBUFFER, f); gl.Viewport(x, y, tw, th); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        gl.UseProgram(dprog); gl.Uniform3f(gl.GetUniformLocation(dprog, "u_take"), r / 255.0f, g / 255.0f, b / 255.0f); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    gl.Disable(GL_SCISSOR_TEST); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, f); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo_); gl.BlitFramebuffer(x, y, x + tw, y + th, 0, 0, tw, th, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, f); gl.Viewport(x, y, tw, th); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    gl.UseProgram(prog); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), (float)x, (float)y, (float)v->s); shooting_uniforms(prog, 3, sway[0], sway[1]);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE0);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_BLEND); gl.DepthMask(1);
    return 1;
}
