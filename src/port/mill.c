/* The water wheel. The river pushes its boards; each one dips in with a splash, comes up on the other side
 * full of water and lets it run off, in a curtain at first and in single drops towards the top. So the
 * wood is dark and shines where it has just been in the river, and never gets quite dry. Under the wheel
 * the water foams and a little spray hangs in the air. The old axle creaks twice in every turn. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "mill.h"
#include "sun.h"
#include "water.h"
#include "wind.h"

int port_mill = 1;
wheel_t mill_wheel;
#define HERO 0x80071B00u
#define MOST 1000
#define BOARDS 8
#define PI 3.14159265f
extern float spu_master(void);
enum { DROP, MIST, FOAM, RING };
typedef struct { float x, y, z, vx, vy, vz, size, age, life, seed; int kind; } bit_t;
static bit_t bits[MOST]; static int nbit; static float speed, level, due[4]; static int map = -1, dips;       /* speed: radians in a second, > 0 the way the angle grows (y points down) */
static u32 dice = 0x6D2B79F5u;
static float rnd(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return (dice & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float turn_of(float a) { a = fmodf(a, 2 * PI); return a < -PI ? a + 2 * PI : a > PI ? a - 2 * PI : a; }

int mill_ready(void) { return port_mill && gpu_gl && outdoors() && mill_wheel.at && vblank_count - mill_wheel.at < 30 && map == (int)RD32(AREA_MAP); }
static void put(int kind, float x, float y, float z, float vx, float vy, float vz, float size, float life) { if (nbit < MOST) bits[nbit++] = (bit_t){ x, y, z, vx, vy, vz, size, 0, life, rnd(), kind }; }

/* ------------------------------------------------------------ sound: what the picture tells it */
static volatile float s_near, s_l = 1, s_r = 1, s_speed; static volatile u32 s_dip, s_creak;

void mill_step(void) {
    static u32 last; static float was; const wheel_t *q = &mill_wheel; float dt = (vblank_count - last) / 60.0f, half, side; int i, k, n;
    if (dt <= 0) return; last = vblank_count;
    if (map != (int)RD32(AREA_MAP)) { map = (int)RD32(AREA_MAP); nbit = 0; speed = 0; mill_wheel.at = 0; return; }
    if (!mill_ready() || dt > 1) { nbit = 0; s_near = 0; was = q->angle; return; }
    if (!water_wet(q->x, (q->z0 + q->z1) / 2, &level)) level = q->y + q->r * 0.80f;
    if (level > q->y + q->r * 0.97f) level = q->y + q->r * 0.97f;
    { float w = turn_of(q->angle - was) / dt; was = q->angle; if (fabsf(w) < 4) speed += (w - speed) * 0.10f; }
    { float dx = q->x - (float)(s32)RD32(HERO), dz = (q->z0 + q->z1) / 2 - (float)(s32)RD32(HERO + 8), d = hypotf(dx, dz), p = 0.7f * (dx + dz) * 0.7071f / (d + 500); s_near = port_mill / (1 + d * d / (1700.0f * 1700.0f)) * (d < 9000); s_l = sqrtf(1 - p); s_r = sqrtf(1 + p); s_speed = fabsf(speed); }
    half = acosf(fminf(fmaxf((level - q->y) / q->r, -0.99f), 0.99f)); side = speed > 0 ? -1.0f : 1.0f;       /* the way the lowest point moves along x; under the axle the angle is PI / 2 */
    for (k = 0; k < BOARDS; k++) {
        float a = q->angle + q->off + k * 2 * PI / BOARDS, from = turn_of(a - PI / 2) * (speed > 0 ? 1 : -1), up = from - half, c = cosf(a), s = sinf(a), before = from - fabsf(speed) * dt;      /* from: 0 at the lowest point, grows as it comes up */
        if (before < -half && from >= -half && fabsf(speed) > 0.02f) {      /* it goes in */
            s_dip++; if (++dips % 4 == 0) s_creak++;
            for (i = 0; i < 46; i++) { float z = among(q->z0, q->z1), x = q->x + c * q->r * among(0.88f, 1.0f); put(DROP, x, level - 4, z, side * among(-60, 210), -among(120, 520) * (0.4f + 0.6f * rnd()), among(-90, 90), among(3.5f, 8), 2); }
            for (i = 0; i < 8; i++) put(MIST, q->x + c * q->r, level - among(5, 40), among(q->z0, q->z1), side * among(20, 110), -among(30, 130), among(-30, 30), among(30, 62), among(0.7f, 1.5f));
            for (i = 0; i < 14; i++) put(FOAM, q->x + c * q->r + among(-60, 60), level, among(q->z0 - 20, q->z1 + 20), side * among(70, 160), 0, among(-16, 16), among(24, 64), among(1.2f, 2.8f));
        }
        if (up > 0 && up < PI - half) {     /* it carries water up and loses it */
            float full = expf(-up * 1.9f), rate = (0.10f + full) * 210 * dt * fminf(fabsf(speed) * 3, 1); n = (int)rate + (rnd() < rate - (int)rate);
            while (n-- > 0) { float r = q->r * among(0.80f, 0.985f), z = among(q->z0, q->z1), v = speed * r * 0.9f; put(DROP, q->x + c * r, q->y + s * r + 5, z, -s * v + among(-14, 14), c * v + among(0, 30), among(-10, 10), among(3.2f, 6.2f + 3 * full), 3); }
        }
    }
    if ((due[0] -= dt) < 0) { due[0] = 0.055f; put(FOAM, q->x - side * sinf(half) * q->r * among(-1.0f, 1.05f), level, among(q->z0 - 26, q->z1 + 26), side * among(60, 130), 0, among(-12, 12), among(18, 50), among(1.0f, 2.4f)); }
    if ((due[1] -= dt) < 0) { due[1] = 0.16f; put(MIST, q->x + side * among(0, sinf(half) * q->r), level - among(10, 60), among(q->z0, q->z1), side * among(10, 60), -among(15, 60), among(-15, 15), among(34, 70), among(0.9f, 1.9f)); }
    for (n = nbit, i = 0; i < n; i++) { bit_t *b = &bits[i]; b->age += dt;
        if (b->kind == DROP) b->vy += 2300 * dt; else if (b->kind == MIST) { float k_ = 1 - expf(-1.6f * dt); b->vx += (wind_dir[0] * wind_strength * 130 - b->vx) * k_; b->vz += (wind_dir[1] * wind_strength * 130 - b->vz) * k_; b->vy += (10 - b->vy) * k_; }
        b->x += b->vx * dt; b->y += b->vy * dt; b->z += b->vz * dt;
        if (b->kind == DROP && b->y > level - 1 && b->vy > 0) { b->age = b->life + 1; if (b->seed < 0.45f) put(RING, b->x, level, b->z, side * 60, 0, 0, among(16, 34), among(0.35f, 0.6f)); }
    }
    for (i = k = 0; i < nbit; i++) if (bits[i].age < bits[i].life) bits[k++] = bits[i]; nbit = k;
    { static int on = -1, said; if (on < 0) on = getenv("HMBTN_MILLLOG") != 0; if (on && ++said % 60 == 1) rt_log("mill: axle %.0f %.0f %.0f, radius %.0f, z %.0f..%.0f, water at %.0f, %.2f rad/s, %d bits, %d dips\n", q->x, q->y, q->z, q->r, q->z0, q->z1, level, speed, nbit, dips); }
}

/* ------------------------------------------------------------ drawing */
static const char *WVS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *WFS =        /* the wet wood */
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; uniform mat3 u_back; uniform vec3 u_t, u_p, u_org, u_sun; uniform vec4 u_axle, u_side, u_now; out vec4 o;\n"       /* u_axle: x, y, radius, water; u_side: z from, z to, half the angle under water, way; u_now: angle, seconds, sunlight, winter */
"float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"float b(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + 1.0), f.x), f.y); }\n"
SUN_GLSL
"vec3 place(ivec2 px) { float d = texelFetch(u_depth, px, 0).r, z = 4.0 / max(d, 1e-6); return u_back * (vec3(((vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy) / u_p.z, 1.0) * z - u_t); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); if (texelFetch(u_depth, px, 0).r <= 0.0) discard; vec3 w = place(px); vec2 q = w.xy - u_axle.xy; float r = length(q) / u_axle.z; if (r > 1.04 || w.y > u_axle.w - 1.0 || w.z < u_side.x - 6.0 || w.z > u_side.y + 6.0) discard;\n"
"  vec3 ax = place(px + ivec2(1, 0)) - w, bx = w - place(px - ivec2(1, 0)), ay = place(px + ivec2(0, 1)) - w, by = w - place(px - ivec2(0, 1)); vec3 n = normalize(cross(dot(ax, ax) < dot(bx, bx) ? ax : bx, dot(ay, ay) < dot(by, by) ? ay : by)); if (abs(dot(n, u_back[2])) > 0.9925) discard; vec3 V = normalize(w + u_back * u_t); if (dot(n, V) > 0.0) n = -n;\n"
"  vec3 c = texelFetch(u_color, px, 0).rgb; float a = atan(q.y, q.x) - 1.5707963, up = mod(a * u_side.w, 6.2831853) - u_side.z, wet = up < 0.0 ? 1.0 : 0.46 + 0.54 * exp(-up * 0.75); wet *= smoothstep(0.16, 0.62, r);\n"
/* seen from the wood: water that runs down it leaves lighter and darker streaks */
"  float ca = cos(-u_now.x), sa = sin(-u_now.x); vec2 own = mat2(ca, sa, -sa, ca) * q; float grain = b(vec2(own.x * 0.031 + w.z * 0.011, own.y * 0.031)) * 0.6 + b(vec2(own.x * 0.09, own.y * 0.09 + w.z * 0.05)) * 0.4; wet *= 0.66 + 0.55 * grain; wet = clamp(wet, 0.0, 1.0);\n"
"  float g = dot(c, vec3(0.3, 0.59, 0.11)); vec3 damp = max(mix(vec3(g), c, 1.18), 0.0) * vec3(0.60, 0.63, 0.66); damp = mix(damp, damp * vec3(0.80, 0.98, 0.78), 0.5 * smoothstep(0.80, 0.97, r) * smoothstep(0.35, 0.75, grain));\n"      /* a little green on the rim */
"  float run = b(vec2(w.z * 0.075 + w.x * 0.075, (w.y - u_now.y * 420.0) * 0.012)), turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832, shade = u_sunk.x > 0.5 ? sun_shadow(w + n * 8.0, n, turn, 8) : 0.4;\n"
"  vec3 m = normalize(n + 0.30 * vec3(b(w.xy / 17.0) - 0.5, b(w.yz / 17.0) - 0.5, b(w.zx / 17.0) - 0.5)), H = normalize(u_sun - V), R = reflect(V, m); float s = max(dot(m, H), 0.0), face = 1.0 - max(dot(-V, m), 0.0);\n"
"  float fresh = up < 0.0 ? 1.0 : exp(-up * 1.7); vec3 sky = vec3(0.60, 0.74, 0.92) * mix(0.5, 1.0, u_now.z); c = mix(c, damp, wet); c = mix(c, sky, wet * (0.05 + 0.32 * face * face * face + 0.22 * fresh * smoothstep(0.55, 0.85, run)) * smoothstep(0.3, 0.7, r) * (R.y < 0.1 ? 1.0 : 0.35));\n"
"  c += wet * (0.85 * pow(s, 60.0) + 0.16 * pow(s, 10.0)) * (1.0 - shade) * u_now.z * vec3(1.0, 0.94, 0.82); o = vec4(min(c, 1.0), 1.0);\n"
"}\n";
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec4 own; layout(location=2) in vec3 move; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform float u_dot; out vec2 f_c; flat out vec4 f_own; flat out vec3 f_col;\n"      /* own: kind, how old 0..1, dice */
SUN_GLSL
"vec3 see(vec3 w) { vec3 v = u_r * w + u_t; return vec3(u_p.xy + v.xy * u_p.z / v.z, v.z); }\n"
"void main() {\n"
"  const vec2 corner[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1)); vec2 c = corner[gl_VertexID]; f_c = c; f_own = own; int kind = int(own.x + 0.5); float hid = u_sunk.x > 0.5 ? sun_shadow(at.xyz, vec3(0.0), own.z * 6.283, 5) : 0.35;\n"
"  f_col = mix(vec3(1.0, 0.995, 0.97), vec3(0.66, 0.76, 0.88), hid); gl_Position = vec4(0.0, 0.0, -1.0, 1.0); vec3 a = see(at.xyz); if (a.z < 900.0) return; vec2 q; float z = a.z, px = u_p.z / a.z;\n"
"  if (kind == 0) { vec3 e = see(at.xyz - move * 0.022); vec2 l = a.xy - e.xy; float n = length(l), wide = max(at.w * px * 0.62, 0.55 * u_dot); l = n > 0.01 ? l / n : vec2(0.0, 1.0); q = mix(e.xy, a.xy, c.y * 0.5 + 0.5) + l * c.y * wide + vec2(-l.y, l.x) * c.x * wide; z -= 20.0; }\n"
"  else if (kind == 1) { q = a.xy + c * at.w * (0.7 + 1.5 * sqrt(own.y)) * px; z -= 40.0; }\n"
"  else { float s = kind == 3 ? at.w * (0.25 + 0.95 * sqrt(own.y)) : at.w * (0.7 + 0.8 * own.y); vec3 f = see(at.xyz + vec3(c.x * s * (kind == 2 ? 1.5 : 1.0), -9.0, c.y * s)); q = f.xy; z = f.z - 45.0; }\n"
"  gl_Position = vec4((q / vec2(512.0, 256.0) - 1.0) * z, 4.0, z);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_c; flat in vec4 f_own; flat in vec3 f_col; out vec4 o;\n"
"float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"float b(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + 1.0), f.x), f.y); }\n"
"void main() {\n"
"  int kind = int(f_own.x + 0.5); float d = length(f_c), a, t = f_own.y; vec3 c = f_col;\n"
"  if (kind == 0) { a = 0.72 * (1.0 - f_c.x * f_c.x) * (0.30 + 0.70 * smoothstep(-1.0, 0.7, f_c.y)) * (1.0 - smoothstep(0.86, 1.0, abs(f_c.y))); c = mix(c * vec3(0.80, 0.91, 1.0), c, smoothstep(0.0, 0.8, f_c.y)); }\n"
"  else if (kind == 1) a = pow(max(1.0 - d, 0.0), 1.4) * (0.35 + 0.9 * b(f_c * 2.0 + f_own.z * 70.0)) * 0.44 * smoothstep(0.0, 0.15, t) * (1.0 - t);\n"
"  else if (kind == 2) { float n = b(f_c * 3.1 + f_own.z * 70.0) * 0.6 + b(f_c * 7.5 + f_own.z * 40.0) * 0.4; a = smoothstep(0.34 + 0.34 * t, 0.60 + 0.26 * t, n + 0.46 * (1.0 - d)) * (1.0 - smoothstep(0.7, 1.0, d)) * 0.92 * smoothstep(0.0, 0.12, t) * (1.0 - t); }\n"
"  else a = 0.55 * smoothstep(0.55, 0.80, d) * (1.0 - smoothstep(0.84, 1.0, d)) * (1.0 - t);\n"
"  if (a < 0.005) discard; o = vec4(c, a);\n"
"}\n";
void mill_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static GLuint wprog, prog, vao, vbo, evao, cfbo, t_col, t_dep; static int bad, cw, ch; static float g[MOST][11]; static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; const wheel_t *q = &mill_wheel; int i, k;
    if (bad || !mill_ready()) return;
    if (!prog) { static const int at[3] = { 0, 4, 8 }, much[3] = { 4, 4, 3 }; prog = glr_program(VS, FS, "splashes of the mill"); wprog = glr_program(WVS, WFS, "wet mill wheel"); if (!prog || !wprog) { bad = 1; return; } gl.GenVertexArrays(1, &evao); gl.GenFramebuffers(1, &cfbo); gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); for (i = 0; i < 3; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribPointer(i, much[i], GL_FLOAT, 0, 44, (void *)(size_t)(at[i] * 4)); gl.VertexAttribDivisor(i, 1); } }
    if (w != cw || h != ch) {
        if (t_col) { gl.DeleteTextures(1, &t_col); gl.DeleteTextures(1, &t_dep); }
        gl.GenTextures(1, &t_col); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); cw = w; ch = h;
    }
    {   /* the part of the picture where the wheel can be */
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (i = 0; i < 8; i++) { float p[3] = { q->x + (i & 1 ? 1.05f : -1.05f) * q->r, i & 2 ? level : q->y - 1.05f * q->r, i & 4 ? q->z1 + 10 : q->z0 - 10 }, e[3]; for (k = 0; k < 3; k++) e[k] = v->m[k * 3] * p[0] + v->m[k * 3 + 1] * p[1] + v->m[k * 3 + 2] * p[2] + v->t[k]; if (e[2] < 900) return; e[0] = (v->ox + e[0] * v->h / e[2] - v->x1) * v->s; e[1] = (v->oy + e[1] * v->h / e[2] - v->y1) * v->s; x0 = fminf(x0, e[0]); x1 = fmaxf(x1, e[0]); y0 = fminf(y0, e[1]); y1 = fmaxf(y1, e[1]); }
        x0 = fmaxf(x0, 0); y0 = fmaxf(y0, 0); x1 = fminf(x1, (float)w); y1 = fminf(y1, (float)h); if (x1 <= x0 + 1 || y1 <= y0 + 1) goto drops;
        gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST); gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
        gl.Viewport(0, 0, w, h); gl.Enable(GL_SCISSOR_TEST); gl.Scissor((int)x0, (int)y0, (int)(x1 - x0) + 1, (int)(y1 - y0) + 1); gl.UseProgram(wprog); if (sunny) sun_uniforms(wprog); else gl.Uniform4f(gl.GetUniformLocation(wprog, "u_sunk"), 0, 1, 1, 1);
        gl.UniformMatrix3fv(gl.GetUniformLocation(wprog, "u_back"), 1, 0, v->back); gl.Uniform3f(gl.GetUniformLocation(wprog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(wprog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(wprog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s); gl.Uniform3f(gl.GetUniformLocation(wprog, "u_sun"), s[0], s[1], s[2]);
        gl.Uniform4f(gl.GetUniformLocation(wprog, "u_axle"), q->x, q->y, q->r, level); gl.Uniform4f(gl.GetUniformLocation(wprog, "u_side"), q->z0, q->z1, acosf(fminf(fmaxf((level - q->y) / q->r, -0.99f), 0.99f)), speed > 0 ? 1.0f : -1.0f); gl.Uniform4f(gl.GetUniformLocation(wprog, "u_now"), q->angle, (vblank_count % 100000) / 60.0f, sunny ? sun_power : 0.8f, 0);
        gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE0);
        gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Disable(GL_BLEND); gl.BindVertexArray(evao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
    }
drops:
    if (!nbit) return;
    for (i = 0; i < nbit; i++) { const bit_t *b = &bits[i]; float r[11] = { b->x, b->y, b->z, b->size, (float)b->kind, b->age / b->life, b->seed, 0, b->vx, b->vy, b->vz }; memcpy(g[i], r, sizeof r); }
    gl.UseProgram(prog); if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform1f(gl.GetUniformLocation(prog, "u_dot"), 1.0f / v->s);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(0);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof g[0] * nbit, g, GL_STREAM_DRAW); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, nbit, 0);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}

/* ------------------------------------------------------------ the splash of each board, and the creak: wood that sticks and slips many times a second, heard through the hollow wheel */
typedef struct { float lo, bp; } filt_t;
static float band(filt_t *f, float x, float hz, float q) { float k = 2 * sinf(PI * hz / 44100), hi; f->lo += k * f->bp; hi = x - f->lo - q * f->bp; f->bp += k * hi; return f->bp; }
void mill_sound(s16 *pcm, int frames) {
    static filt_t wet[2], wood[3]; static u32 s = 0x3C6EF35Fu, dip, creak; static float loud, since = 9, long_ = 1, cr = 9, clen = 0.6f, pitch = 70, ph, bend, big, slip; int i, k; float to = mill_ready() ? s_near * spu_master() * fminf(s_speed * 4, 1) : 0, dl = (to - loud) / frames;
    { static int only = -1; if (only < 0) only = getenv("HMBTN_MILLONLY") != 0; if (only) memset(pcm, 0, (size_t)frames * 4); }        /* tests: nothing but this */
    if (to <= 0 && loud < 0.0004f) { loud = 0; dip = s_dip; creak = s_creak; return; }
    if (dip != s_dip) { dip = s_dip; since = 0; long_ = 0.8f + 0.5f * ((s >> 9 & 255) / 255.0f); }
    if (creak != s_creak) { creak = s_creak; cr = 0; clen = 0.55f + 0.5f * ((s >> 5 & 255) / 255.0f); pitch = 46 + 30 * ((s >> 13 & 255) / 255.0f); bend = 0.5f + ((s >> 21 & 255) / 255.0f); big = 0.6f + 0.4f * ((s >> 3 & 255) / 255.0f); }
    for (i = 0; i < frames; i++, loud += dl) {
        float x, y, e, c = 0; s ^= s << 13; s ^= s >> 17; s ^= s << 5; x = (float)(s32)s / 2147483648.0f; since += 1 / 44100.0f; cr += 1 / 44100.0f;
        e = 0.13f + (1 - expf(-since * 26)) * expf(-since * 3.4f / long_); y = 3300 * e * band(&wet[0], x, 420 + 520 * expf(-since * 5), 0.9f) + 2100 * e * e * band(&wet[1], x, 1900, 1.1f);
        if (cr < clen) {
            float t = cr / clen, f = pitch * (1 + 0.55f * bend * sinf(t * 2.6f) + 0.10f * sinf(cr * 23)), env = sinf(PI * t); env = powf(env, 0.7f) * (0.55f + 0.45f * sinf(cr * 31 + bend * 5)); ph += f / 44100; if (ph >= 1) { ph -= 1; slip = (0.7f + 0.3f * x) * env; }
            c = slip; slip *= 0.93f;
        } else slip = 0;
        { static const float hz[3] = { 410, 745, 1290 }, q[3] = { 0.10f, 0.09f, 0.10f }, a[3] = { 1.0f, 0.75f, 0.35f }; float r = 0; for (k = 0; k < 3; k++) r += a[k] * band(&wood[k], c, hz[k] * (0.94f + 0.12f * bend), q[k]); y += 5200 * big * r; } y *= 2.2f;
        { float l = pcm[i * 2] + y * loud * s_l, r = pcm[i * 2 + 1] + y * loud * s_r; pcm[i * 2] = (s16)(l > 32767 ? 32767 : l < -32768 ? -32768 : l); pcm[i * 2 + 1] = (s16)(r > 32767 ? 32767 : r < -32768 ? -32768 : r); }
    }
    loud = to;
}
