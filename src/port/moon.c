/* Moonlight. Not every night has a moon: which ones do, and how bright it is, is
 * thrown like a dice for each day of the calendar, so a day keeps its night when it
 * is played again. It comes up in the east at dusk, stands high at midnight and goes
 * down in the west before morning; sun.c lets it throw shadows. Clouds, rain and snow
 * hide it. Eyes see little colour by moonlight: what it shines on turns silver blue. */
#include <math.h>
#include "amount.h"
#include <stdlib.h>
#include "moon.h"
#include "sun.h"

int port_moon = 1;
#define PI_      3.14159265f
#define WEATHER  0x8007AD00u        /* 0 clear */
#define YEAR     0x80070CF0u
#define SEASON   0x80070CF2u
#define DAY      0x80070CF4u        /* 0 .. 29; a new one starts at 6:00, so the hours after midnight belong to the evening before */

static float now_, tonight;
float moon_full(void) { return tonight; }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float night_of(int year, int season, int day) {         /* 0: no moon; else how bright */
    u32 h = (u32)(year * 120 + season * 30 + day) * 0x9E3779B1u + 0x51ED270Bu; h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h % 100 < 45 ? 0.40f + 0.60f * ((h >> 8) % 256) / 255.0f : 0;
}
float moon_shines(float t, float dir[3]) {
    static int test = -2, shown = -1; int key = (s16)RD16(YEAR) * 120 + (RD16(SEASON) & 3) * 30 + (s16)RD16(DAY); float much, f, a, e;
    if (test == -2) { int d, n = 0; test = getenv("HMBTN_MOON") && atoi(getenv("HMBTN_MOON")) > 1 ? atoi(getenv("HMBTN_MOON")) : -1; for (d = 0; d < 120; d++) n += night_of(0, d / 30, d % 30) > 0; rt_log("moon: shines on %d of the 120 nights of the first year\n", n); }    /* tests: 2 .. 100 percent, every night */
    now_ = 0; if (!port_moon || !gpu_gl) return 0;
    much = night_of((s16)RD16(YEAR), RD16(SEASON) & 3, (s16)RD16(DAY)); if (test > 0) much = test / 100.0f;
    tonight = much;
    if (key != shown) { shown = key; rt_log("moon: day %d, %.2f\n", key, much); }
    if (RD16(WEATHER)) much = 0;
    if (t < 720) t += 1440;
    f = (t - 1080) / 660;                       /* up from 18:00 to 5:00 */
    if (f < 0 || f > 1 || much <= 0) return 0;
    a = PI_ * (0.14f + 0.70f * f); e = (30 + 26 * sinf(PI_ * f)) * PI_ / 180;
    if (dir) { dir[0] = cosf(a) * cosf(e); dir[1] = -sinf(e); dir[2] = -sinf(a) * cosf(e); }
    return now_ = (port_amount[AM_MOON] == 100 ? much : fminf(much * AMT(MOON), 1.15f)) * smooth(1100, 1190, t) * (1 - smooth(1665, 1725, t));
}

static const char *VS = "#version 450 core\nout vec2 f_uv; void main() { f_uv = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; gl_Position = vec4(f_uv * 2.0 - 1.0, 0.0, 1.0); }\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=0) uniform sampler2D u_pic; uniform float u_moon; uniform vec4 u_fire; in vec2 f_uv; out vec4 o;\n"
"void main() {\n"
"  vec4 p = texture(u_pic, f_uv); vec3 c = p.rgb; float l = dot(c, vec3(0.28, 0.58, 0.14));\n"
"  l = l / (1.0 + 0.45 * l) * 1.06; vec3 cool = l * vec3(0.72, 0.87, 1.14) + vec3(0.000, 0.006, 0.020); cool += 0.10 * smoothstep(0.25, 0.70, l) * l;\n"      /* bright things are not as bright as by day */
"  float k = u_moon; if (u_fire.z > 0.0) k *= smoothstep(0.30, 1.15, length((f_uv - u_fire.xy) / u_fire.zw));\n"        /* firelight stays warm */
"  o = vec4(mix(c, mix(c * vec3(0.86, 0.95, 1.06), cool, 0.66), k), p.a);\n"
"}\n";
void moon_light(const view_t *v, GLuint fbo) {
    static GLuint prog, tex, own, vao; static int tw, th, failed; int w = (v->x2 - v->x1) * v->s, h = (v->y2 - v->y1) * v->s, x = v->x1 * v->s, y = v->y1 * v->s;
    if (now_ <= 0.004f || failed || w <= 0 || h <= 0) return;
    if (!prog) { prog = glr_program(VS, FS, "moonlight"); if (!prog) { failed = 1; return; } gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &own); }
    if (w != tw || h != th) {
        if (tex) gl.DeleteTextures(1, &tex);
        gl.GenTextures(1, &tex); gl.BindTexture(GL_TEXTURE_2D, tex); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, own); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0); tw = w; th = h;
    }
    gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, own); gl.BlitFramebuffer(x, y, x + w, y + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(x, y, w, h); gl.UseProgram(prog); gl.Uniform1f(gl.GetUniformLocation(prog, "u_moon"), now_);
    { float f[4] = { 0, 0, 0, 0 }; if (BONFIRE_MAP(RD32(AREA_MAP)) && v->t[2] > 100) { float k = v->h / v->t[2], a = (float)(v->x2 - v->x1), b = (float)(v->y2 - v->y1); f[0] = (v->ox + v->t[0] * k - v->x1) / a; f[1] = (v->oy + (v->t[1] - 200) * k - v->y1) / b; f[2] = 2100 * k / a; f[3] = 1500 * k / b; }        /* the bonfire on Rose Square */
      gl.Uniform4fv(gl.GetUniformLocation(prog, "u_fire"), 1, f); }
    gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, tex); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.DepthMask(1);
}
