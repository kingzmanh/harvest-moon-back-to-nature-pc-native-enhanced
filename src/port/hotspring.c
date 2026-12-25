/* The hot spring. Warm air climbs from the water and what it carries turns into steam: a
 * thin layer lies on the water, and out of it wisps curl up, lean with the wind that also
 * bends the grass, and thin out some three metres up. The colder the air, the more of it:
 * most in winter, at night and in the morning, little on a summer's noon. A strong wind
 * tears it off low, rain beats it down. Whoever walks through it leaves a gap for a
 * while. It is no pile of round clouds but one body of steam, looked through step by
 * step, with the light of the sun and the shadows of the trees in it. */
#include <math.h>
#include "amount.h"
#include <stdlib.h>
#include <string.h>
#include "hotspring.h"
#include "water.h"
#include "sun.h"
#include "fog.h"
#include "wind.h"

int port_hotspring = 1;
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define PLACE   12                          /* the goddess' pond and the hot spring */
#define N 64                                /* squares of the picture of the pool */
#define MX (-9000.0f)
#define MZ 6460.0f
#define HALF 1500.0f
#define TRAIL 10
#define DT (1 / 60.0f)
static GLuint prog, lay, vao, t_noise, t_pool, t_dep, t_veil, dfbo, vfbo; static int W, H, made; static float level, blow[2], clock_, amount, tall;
static float trail[TRAIL][4]; static u32 last;      /* x, z, how much is gone there */

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static u32 mix32(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }
static int season_now(void) { static int test = -2; if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1; return test >= 0 ? test : RD16(SEASON) & 3; }
static int veil;                            /* is there any of it in this picture? */
int hotspring_in(float x, float z) { float y; return RD16(AREA_PLACE) == PLACE && fabsf(x - MX) < HALF && fabsf(z - MZ) < HALF && water_hot(x, z, &y); }
int hotspring_ready(void) { return gpu_gl && port_hotspring && outdoors() && RD16(AREA_PLACE) == PLACE; }

GLuint hotspring_veil(void) { return veil && hotspring_ready() ? t_veil : 0; }

/* ------------------------------------------------------------ shaders */
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler3D u_noise; layout(binding=3) uniform sampler2D u_pool; uniform mat3 u_back; uniform vec3 u_t, u_p, u_org, u_sun, u_light, u_shade; uniform vec4 u_box, u_how; uniform vec4 u_wind; uniform vec4 u_trail[10]; out vec4 o;\n"
/* u_box: middle x, z, half, level of the water; u_how: seconds, how much, how high, sun; u_wind: lean x, z at the top, how far the steps are shaken */
SUN_GLSL
"float steam(vec3 p) {\n"
"  float up = u_box.w - p.y, h = up / u_how.z; if (h <= 0.0 || h >= 1.0) return 0.0;\n"
"  float t = u_how.x; vec2 s = p.xz - u_wind.xy * h * (0.35 + 0.65 * h);\n"        /* where it left the water */
"  vec3 c = vec3(s.x, up * 0.55 - t * 44.0, s.y) / 1900.0; vec2 e = textureLod(u_noise, c, 0.0).gb - 0.5; s += e * 620.0 * smoothstep(0.0, 0.55, h);\n"        /* it curls */
"  float m = textureLod(u_pool, (s - u_box.xy) / (2.0 * u_box.z) + 0.5, 0.0).r; if (m <= 0.01) return 0.0;\n"
"  float big = textureLod(u_noise, vec3(s.x, up * 0.45 - t * 60.0, s.y) / 1500.0 + 0.31, 0.0).r, fine = textureLod(u_noise, vec3(s.x, up * 0.62 - t * 102.0, s.y) / 560.0, 0.0).r;\n"
"  float n = big * 0.62 + fine * 0.38, thr = mix(0.40, 0.60, h) + 0.10 * (1.0 - m);\n"
"  float d = smoothstep(thr, thr + 0.24, n) * pow(1.0 - h, 1.3) * smoothstep(0.0, 0.05, h) + 0.22 * exp(-up / 55.0) * smoothstep(0.30, 0.66, n);\n"
"  d *= smoothstep(0.02, 0.55, m);\n"
"  for (int i = 0; i < 10; i++) if (u_trail[i].z > 0.01) { vec2 g = p.xz - u_trail[i].xy; d *= 1.0 - u_trail[i].z * exp(-dot(g, g) / 36000.0) * (1.0 - smoothstep(560.0, 900.0, u_trail[i].w - p.y)); }\n"
"  return d;\n"
"}\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float q = texelFetch(u_depth, px, 0).r, far_ = q > 0.0 ? 4.0 / q : 1e6;\n"
"  vec3 eye = -(u_back * u_t), dir = u_back * vec3(((vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy) / u_p.z, 1.0);\n"        /* one step along it = one deeper */
"  float side = u_box.z; vec3 lo = vec3(u_box.x - side, u_box.w - u_how.z, u_box.y - side) + vec3(min(u_wind.x, 0.0), 0.0, min(u_wind.y, 0.0)), hi = vec3(u_box.x + side, u_box.w, u_box.y + side) + vec3(max(u_wind.x, 0.0), 0.0, max(u_wind.y, 0.0));\n"
"  vec3 a = (lo - eye) / dir, b = (hi - eye) / dir, n1 = min(a, b), n2 = max(a, b); float z0 = max(max(n1.x, n1.y), n1.z), z1 = min(min(n2.x, n2.y), min(n2.z, far_)); if (z1 <= z0) discard;\n"
"  float len = length(dir), step_ = 62.0 / len; int n = clamp(int(ceil((z1 - z0) / step_)), 1, 44); step_ = (z1 - z0) / float(n);\n"
"  float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), through = 1.0, dark = 0.0; vec3 sum = vec3(0.0);\n"
"  for (int i = 0; i < n; i++) {\n"
"    vec3 p = eye + dir * (z0 + (float(i) + 0.5 + u_wind.z * (turn - 0.5)) * step_); float d = steam(p); if (d < 0.004) continue;\n"
"    if (u_how.w > 0.0 && (i & 1) == 0) dark = sun_shadow(p, vec3(0.0, -1.0, 0.0), turn * 6.2832, 4);\n"
"    float lit = clamp(0.62 + 1.5 * (d - steam(p + u_sun * 95.0)), 0.0, 1.0) * (1.0 - 0.75 * dark), k = 1.0 - exp(-d * u_how.y * step_ * len * 0.0050);\n"
"    sum += through * k * mix(u_shade, u_light, lit); through *= 1.0 - k; if (through < 0.03) break;\n"
"  }\n"
"  if (through > 0.997) discard; o = vec4(sum, 1.0 - through);\n"
"}\n";

GLuint hotspring_noise(void) {
    int x, y, z, k, oct; float *f; u8 *b; if (t_noise) return t_noise;
    f = calloc(N * N * N, sizeof *f); b = malloc(N * N * N * 4); if (!f || !b) { free(f); free(b); return 0; }
    for (k = 0; k < 3; k++) {               /* lumps on lumps, without a seam; three of them */
        memset(f, 0, sizeof *f * N * N * N);
        for (oct = 0; oct < 4; oct++) {
            int c = 4 << oct; float w = 0.533f / (float)(1 << oct); static float g[32 * 32 * 32]; int i, j;
            for (i = 0; i < c * c * c; i++) g[i] = (mix32((u32)i * 73856093u ^ (u32)oct * 83492791u ^ (u32)k * 19349663u) & 0xFFFF) / 65535.0f;
            for (z = 0; z < N; z++) for (y = 0; y < N; y++) for (x = 0; x < N; x++) {
                float p[3] = { x * c / (float)N, y * c / (float)N, z * c / (float)N }, s = 0; int q[3];
                for (i = 0; i < 3; i++) { q[i] = (int)p[i]; p[i] -= q[i]; p[i] = p[i] * p[i] * (3 - 2 * p[i]); }
                for (j = 0; j < 8; j++) s += g[((q[2] + (j >> 2)) % c * c + (q[1] + (j >> 1 & 1)) % c) * c + (q[0] + (j & 1)) % c] * (j & 1 ? p[0] : 1 - p[0]) * (j & 2 ? p[1] : 1 - p[1]) * (j & 4 ? p[2] : 1 - p[2]);
                f[(z * N + y) * N + x] += w * s;
            }
        }
        for (x = 0; x < N * N * N; x++) { float v = (f[x] - 0.5f) * 1.7f + 0.5f; b[x * 4 + k] = (u8)(255 * (v < 0 ? 0 : v > 1 ? 1 : v)); b[x * 4 + 3] = 255; }
    }
    gl.GenTextures(1, &t_noise); gl.BindTexture(GL_TEXTURE_3D, t_noise); gl.TexStorage3D(GL_TEXTURE_3D, 1, GL_RGBA8, N, N, N); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1); gl.TexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, N, N, N, GL_RGBA, GL_UNSIGNED_BYTE, b);
    gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); free(f); free(b); return t_noise;
}
static int init(void) {
    static int done; if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "hot spring"); lay = glr_program(VS, 
        /* the shaken steps are smoothed out again, but not across the edge of something */
        "#version 450 core\nlayout(binding=1) uniform sampler2D u_veil; layout(binding=2) uniform sampler2D u_depth; uniform int u_wide; out vec4 o;\n"
        "void main() { ivec2 p = ivec2(gl_FragCoord.xy), end = textureSize(u_veil, 0) - 1; float z = 4.0 / max(texelFetch(u_depth, p, 0).r, 1e-6), n = 0.0; o = vec4(0.0);\n"
        "  for (int j = -u_wide; j <= u_wide; j++) for (int i = -u_wide; i <= u_wide; i++) { ivec2 q = clamp(p + ivec2(i, j), ivec2(0), end); float k = exp(-abs(4.0 / max(texelFetch(u_depth, q, 0).r, 1e-6) - z) / 60.0); o += k * texelFetch(u_veil, q, 0); n += k; }\n"
        "  o /= n; if (o.a <= 0.002) discard; }\n", "hot spring, laid on"); if (!prog || !lay) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &dfbo); gl.GenFramebuffers(1, &vfbo); done = hotspring_noise() ? 1 : -1; return done > 0;
}
/* which part of the box is hot water, with a soft rim */
static int look(void) {
    static float m[N * N], c[N * N]; static u8 b[N * N]; int i, j, k, n = 0; float y, sum = 0;
    for (j = 0; j < N; j++) for (i = 0; i < N; i++) { m[j * N + i] = 0; if (water_hot(MX + ((i + 0.5f) / N * 2 - 1) * HALF, MZ + ((j + 0.5f) / N * 2 - 1) * HALF, &y)) { m[j * N + i] = 1; sum += y; n++; } }
    rt_log("hot spring: %d squares of water at %.0f\n", n, n ? sum / n : 0); if (n < 40) return 0;
    level = sum / n;
    for (k = 0; k < 3; k++) { for (j = 1; j < N - 1; j++) for (i = 1; i < N - 1; i++) { const float *q = m + j * N + i; c[j * N + i] = (q[-N - 1] + q[-N] + q[-N + 1] + q[-1] + q[0] + q[1] + q[N - 1] + q[N] + q[N + 1]) / 9; } memcpy(m, c, sizeof m); }
    for (i = 0; i < N * N; i++) b[i] = (u8)(255 * m[i]);
    if (!t_pool) { gl.GenTextures(1, &t_pool); gl.BindTexture(GL_TEXTURE_2D, t_pool); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_R8, N, N); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
    gl.BindTexture(GL_TEXTURE_2D, t_pool); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, N, N, GL_RED, GL_UNSIGNED_BYTE, b); return 1;
}

static void step(int warm) {
    static const float much[4] = { 0.80f, 0.55f, 0.88f, 1.05f }; int i, k, sky = RD16(WEATHER), wet = sky == 1 || sky == 3; float t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), w = wind_at(MX, MZ), x = (float)(s32)RD32(HERO), y = (float)(s32)RD32(HERO + 4), z = (float)(s32)RD32(HERO + 8), want[4], slow = warm ? 1 : DT * 0.9f, d = 1e9f;
    clock_ += DT; if (clock_ > 86400) clock_ -= 86400;
    want[0] = wind_dir[0] * w * 620; want[1] = wind_dir[1] * w * 620;
    want[2] = much[season_now()] * (1.30f - 0.55f * smooth(420, 660, t) * (1 - smooth(990, 1170, t))) * (sky ? 1.12f : 1) / (1 + 0.35f * w) * (1 - 0.45f * fminf(fog_now, 1));        /* in fog there is enough to see */
    want[3] = 1180 * (0.80f + 0.20f * want[2]) * (wet ? 0.72f : 1) / (1 + 0.45f * w);
    blow[0] += (want[0] - blow[0]) * slow; blow[1] += (want[1] - blow[1]) * slow; amount += (want[2] - amount) * slow; tall += (want[3] - tall) * slow;
    for (i = 0; i < TRAIL; i++) { trail[i][2] *= 1 - DT * 0.42f; if (trail[i][2] > 0.05f) d = fminf(d, hypotf(trail[i][0] - x, trail[i][1] - z)); trail[i][0] += blow[0] * 0.10f * DT; trail[i][1] += blow[1] * 0.10f * DT; }
    if (warm) memset(trail, 0, sizeof trail);
    else if (d > 90) { for (k = 0, i = 1; i < TRAIL; i++) if (trail[i][2] < trail[k][2]) k = i; trail[k][0] = x; trail[k][1] = z; trail[k][2] = 0.06f; trail[k][3] = y; }
    for (i = 0; i < TRAIL; i++) if (hypotf(trail[i][0] - x, trail[i][1] - z) < 90) { trail[i][2] = fminf(0.75f, trail[i][2] + DT * 2.4f); trail[i][3] = y; }        /* he pushes it aside while he is there */
}

void hotspring_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; static u32 area; u32 b = vblank_count - last; float x1 = 1e9f, x2 = -1e9f, y1 = 1e9f, y2 = -1e9f, light[3], shade[3]; int i, k, sky = RD16(WEATHER); const int S = v->s;
    last = vblank_count; veil = 0; if (!init()) return;
    if (b > 90 || area != RD32(AREA_MAP) + 1) { area = RD32(AREA_MAP) + 1; made = look(); step(1); } else for (; b; b--) step(0);
    if (!made || amount <= 0.01f) return;
    for (i = 0; i < 8; i++) {               /* only that part of the picture */
        float p[3] = { MX + (i & 1 ? HALF : -HALF) + (i & 4 ? blow[0] : 0), i & 4 ? level - tall : level, MZ + (i & 2 ? HALF : -HALF) + (i & 4 ? blow[1] : 0) }, z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2], x, y; if (z < v->h * 0.5f) return;
        x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z; x1 = fminf(x1, x); x2 = fmaxf(x2, x); y1 = fminf(y1, y); y2 = fmaxf(y2, y);
    }
    x1 = fmaxf(x1, v->x1) - v->x1; x2 = fminf(x2, v->x2) - v->x1; y1 = fmaxf(y1, v->y1) - v->y1; y2 = fminf(y2, v->y2) - v->y1; if (x2 - x1 < 1 || y2 - y1 < 1) return;
    if (w != W || h != H) {
        if (t_dep) { gl.DeleteTextures(1, &t_dep); gl.DeleteTextures(1, &t_veil); }
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, dfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0);
        gl.GenTextures(1, &t_veil); gl.BindTexture(GL_TEXTURE_2D, t_veil); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, vfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_veil, 0); W = w; H = h;
    }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, vfbo); gl.ClearColor(0, 0, 0, 0); gl.Clear(GL_COLOR_BUFFER_BIT); gl.Viewport(0, 0, w, h); gl.UseProgram(prog); veil = 1; if (sunny) sun_uniforms(prog);
#define U(name) gl.GetUniformLocation(prog, name)
    if (!sunny) gl.Uniform4f(U("u_sunk"), 0, 1, 1, 1);
    for (k = 0; k < 3; k++) {               /* the game darkens the night by itself */
        light[k] = (float[3]){ 0.97f, 0.98f, 1.0f }[k] * (sunny ? 0.35f + 0.65f * sun_lit[k] : sky ? 0.86f : 0.94f); shade[k] = (float[3]){ 0.70f, 0.77f, 0.86f }[k] * (sunny ? 0.55f + 0.45f * sun_dark[k] : sky ? 0.88f : 0.96f); if (light[k] > 1) light[k] = 1;
    }
    gl.UniformMatrix3fv(U("u_back"), 1, 0, v->back); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform3f(U("u_org"), v->x1 * S, v->y1 * S, S); gl.Uniform3f(U("u_sun"), s[0], s[1], s[2]);
    gl.Uniform3f(U("u_light"), light[0], light[1], light[2]); gl.Uniform3f(U("u_shade"), shade[0], shade[1], shade[2]); gl.Uniform4f(U("u_box"), MX, MZ, HALF, level); gl.Uniform4f(U("u_how"), clock_, amount * AMT(HOTSPRING), tall, sunny ? 1.0f : 0.0f); gl.Uniform4f(U("u_wind"), blow[0], blow[1], S > 1 ? 1.0f : 0.35f, 0); gl.Uniform4fv(U("u_trail"), TRAIL, trail[0]);
#undef U
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_3D, t_noise); gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D, t_pool); gl.ActiveTexture(GL_TEXTURE0);
    gl.Enable(GL_SCISSOR_TEST); gl.Scissor((int)(x1 * S), (int)(y1 * S), (int)((x2 - x1) * S) + 1, (int)((y2 - y1) * S) + 1);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Disable(GL_BLEND); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.UseProgram(lay); gl.Uniform1i(gl.GetUniformLocation(lay, "u_wide"), S > 2 ? 2 : S > 1 ? 1 : 0); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_veil); gl.ActiveTexture(GL_TEXTURE0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
}
