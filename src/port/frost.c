/* Frost. When a night in late autumn or winter is clear, the ground gives its warmth away to the sky, and
 * the damp of the air settles on everything that looks up as white crystals: blades of grass, roofs, fences,
 * stones, the ridges of the soil. Not every clear morning has it: a date has it always or never, and the later
 * in the year the more often. From seven on the sun takes it away; what lies in the shade of a house or
 * a tree stays white the longest, so its shadow is seen on the ground after the light has moved on. */
#include <math.h>
#include "amount.h"
#include <stdlib.h>
#include "frost.h"
#include "rain.h"
#include "snow.h"

int port_frost = 1;
#define WEATHER 0x8007AD00u
#define YEAR    0x80070CF0u
#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
static float warm, much; static GLuint prog, vao, cfbo, t_col, t_dep; static int cw, ch;
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

static float frost_of(int year, int season, int day) {      /* 0: none; else how thick */
    u32 h = (u32)(year * 120 + season * 30 + day) * 0x9E3779B1u + 0x2F6E2B1u; int chance = season == 3 ? 65 : season == 2 && day >= 14 ? 25 + (day - 14) * 3 : 0;
    h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return (int)(h % 100) < chance ? 0.70f + 0.30f * ((h >> 8) % 256) / 255.0f : 0;
}
void frost_step(void) {
    static int test = -2; static float minute = -1; static u32 last; float t; u32 b = vblank_count - last; last = vblank_count; much = 0;
    if (test == -2) { int d, a = 0, w = 0; test = getenv("HMBTN_FROSTDAY") ? atoi(getenv("HMBTN_FROSTDAY")) : -1; for (d = 0; d < 30; d++) { a += frost_of(0, 2, d) > 0; w += frost_of(0, 3, d) > 0; } rt_log("frost: %d days of the first autumn and %d of the winter could have it\n", a, w); }        /* tests: frost of that many percent every morning */
    if (!gpu_gl || !port_frost || !outdoors() || RD16(WEATHER)) { minute = -1; return; }
    t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)); if (t < 240 || t > 690) { minute = -1; return; }
    much = test >= 0 ? test / 100.0f : frost_of((s16)RD16(YEAR), RD16(SEASON) & 3, (s16)RD16(DAY)); if (much <= 0) return;
    if (minute < 0 || fabsf(t - minute) > 15) minute = t; else minute += (t - minute) * (1 - powf(0.985f, b > 600 ? 600 : (float)b));
    warm = minute < 425 ? 0 : (minute - 425) / 130 * (1.35f - 0.35f * much); if (warm > 2.62f) much = 0;
}
int frost_ready(void) { return much > 0; }
float frost_ice(void) { return much > 0 ? fminf(much * AMT(FROST), 1) * (1 - smooth(0.55f, 1.25f, warm)) : 0; }
void frost_uniforms(GLuint p, int sunny) { gl.Uniform4f(gl.GetUniformLocation(p, "u_frost"), warm, much > 0 ? (0.25f + 0.75f * much) * AMT(FROST) : 0, sunny ? sun_power : 1, (vblank_count % 1000000) / 60.0f); }

static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; layout(binding=5) uniform sampler2D u_height; layout(binding=6) uniform sampler2D u_kind; uniform vec4 u_map;\n"
"uniform mat3 u_r, u_back; uniform vec3 u_t, u_p, u_org; uniform float u_grass, u_snowy; out vec4 o;\n"
SUN_GLSL FROST_GLSL
"vec3 place(ivec2 px) { float d = texelFetch(u_depth, px, 0).r, z = 4.0 / max(d, 1e-6); return u_back * (vec3(((vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy) / u_p.z, 1.0) * z - u_t); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); if (texelFetch(u_depth, px, 0).r <= 0.0) discard; vec3 w = place(px); vec2 uv = (w.xz - u_map.xy) * u_map.zw; if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) discard;\n"
"  vec4 k = textureLod(u_kind, uv, 0.0); float up_ = textureLod(u_height, uv, 0.0).r - w.y; if (k.g > 0.45 && up_ < 40.0) discard; if (u_grass > 0.5 && k.b > 0.35 && up_ < 95.0 && up_ > 1.5) discard;\n"        /* the blades have their own */
"  vec3 ax = place(px + ivec2(1, 0)) - w, bx = w - place(px - ivec2(1, 0)), ay = place(px + ivec2(0, 1)) - w, by = w - place(px - ivec2(0, 1)); vec3 n = normalize(cross(dot(ax, ax) < dot(bx, bx) ? ax : bx, dot(ay, ay) < dot(by, by) ? ay : by)); if (n.y > 0.0) n = -n;\n"
"  float level = -n.y; if (level < 0.16 || abs(dot(n, u_back[2])) > 0.9925) discard;\n"        /* what faces the camera is a flat picture: people and animals */
"  vec3 c = texelFetch(u_color, px, 0).rgb; float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832, hid = u_sunk.x > 0.5 ? max(sun_shadow(w + n * 6.0, n, turn, 10), sun_cards(w + n * 5.0, turn, 6)) : 0.45;\n"
"  float left_ = frost_left(w.xz, hid); if (u_snowy > 0.5) left_ *= smoothstep(16.0, 30.0, up_) * (1.0 - smoothstep(0.42, 0.62, dot(c, vec3(0.3, 0.59, 0.11)))); if (left_ <= 0.004) { o = vec4(c, 1.0); return; }\n"
"  float g = dot(c, vec3(0.3, 0.59, 0.11)), soil = max(k.r, k.b) * (1.0 - smoothstep(20.0, 60.0, up_)), grain = 0.55 * frost_b(w.xz / 9.0) + 0.45 * frost_b(w.xz / 23.0 + 5.0), stain = frost_b(w.xz / 260.0 + 11.0);\n"
"  float k_ = left_ * smoothstep(0.16, 0.62, level) * mix(0.80, 0.50, soil) * mix(0.62, 1.12, smoothstep(0.18, 0.74, grain)) * mix(0.78, 1.10, stain) * (1.0 - 0.75 * smoothstep(0.72, 0.95, g));\n"        /* what is white already hardly changes */
"  vec3 ice = frost_light(hid) * mix(0.86, 1.04, smoothstep(0.05, 0.60, g)); c = mix(mix(c, vec3(g), 0.35 * left_), ice, clamp(k_, 0.0, 0.92));\n"
/* single crystals catch the light */
"  vec2 q = w.xz / 24.0, i = floor(q); float a = frost_h(i + 91.0), b = frost_h(i + 17.0), e = length(q - i - 0.2 - 0.6 * vec2(b, fract(b * 57.0))); vec3 v = u_r * w + u_t; float on = pow(max(sin(a * 40.0 + v.x * 0.0068 + v.y * 0.005 + u_frost.w * (0.5 + b)), 0.0), 18.0);\n"
"  c += vec3(0.95, 0.97, 1.0) * on * (1.0 - smoothstep(0.03, max(0.10, 1.4 * (abs(v.z) / u_p.z) / u_org.z / 24.0), e)) * step(a, 0.55) * left_ * (1.0 - 0.85 * hid) * smoothstep(0.3, 0.7, level) * u_frost.z * 0.75;\n"
"  o = vec4(min(c, 1.0), 1.0);\n"
"}\n";

static int init(void) {
    static int done; if (done) return done > 0; done = -1;
    prog = glr_program(VS, FS, "frost"); if (!prog) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &cfbo); done = 1; return 1;
}
void frost_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    extern int port_grass; if (much <= 0 || !init()) return;
    if (w != cw || h != ch) {
        if (t_col) { gl.DeleteTextures(1, &t_col); gl.DeleteTextures(1, &t_dep); }
        gl.GenTextures(1, &t_col); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); cw = w; ch = h;
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); gl.UseProgram(prog); rain_kind(prog); rain_height();
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    frost_uniforms(prog, sunny); gl.Uniform1f(gl.GetUniformLocation(prog, "u_grass"), port_grass ? 1.0f : 0.0f); gl.Uniform1f(gl.GetUniformLocation(prog, "u_snowy"), snow_ready() ? 1.0f : 0.0f);        /* on snow there is nothing to see of it */
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_back"), 1, 0, v->back); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Disable(GL_BLEND); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.DepthMask(1);
}
