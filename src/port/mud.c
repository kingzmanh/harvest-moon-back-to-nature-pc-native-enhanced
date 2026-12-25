/* Muddy footprints. When it rains, and on the morning after until it is dry, bare earth is soft:
 * whoever walks there leaves prints in it. Mud sticks to his shoes there, and where he has watered
 * the field, and comes off again on stone, boards and floors, less with every step; grass wipes the
 * shoes, puddles wash them. Rain takes the prints away, others dry and fade. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "glr.h"
#include "mud.h"
#include "wet.h"
#include "snow.h"
#include "sand.h"

int port_mud = 1;
#define WEATHER 0x8007AD00u
#define DAY     0x80070CF4u
#define MOST    288
typedef struct { float x, y, z, dx, dz, len, wide, much, wet; int kind, smear, map, open; u32 born; float worn; } print_t;
static print_t print[MOST]; static int next, today = -1; static float shoes, moist;        /* moist: how fresh the mud on them is */
static int log_on(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_MUDLOG") != 0; return on; }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static int raining(void) { int w = RD16(WEATHER); return w == 1 || w == 3; }
static float softness(void) { return !outdoors() || snow_ready() ? 0 : raining() ? 1 : wet_ready() ? smooth(0.05f, 0.45f, wet_soil()) : 0; }
int mud_soft(void) { return port_mud && gpu_gl && !sand_ready() && softness() > 0.15f; }

static void put(float x, float y, float z, float dx, float dz, float len, float wide, float much, int kind, int smear) {
    print_t *p = &print[next]; next = (next + 1) % MOST;
    *p = (print_t){ x, y, z, dx, dz, len, wide, much, smear ? moist : 1, kind, smear, (int)RD32(AREA_MAP), outdoors(), vblank_count, 0 };
}
void mud_foot(float x, float y, float z, float dx, float dz, int left) {
    float floor = y, soft = 0, side = left ? 1.0f : -1.0f, l = hypotf(dx, dz), was = shoes; int kind, hoed; if (!port_mud || !gpu_gl || l < 1e-4f) return;
    { static int left_ = -1; if (left_ < 0) left_ = getenv("HMBTN_MUDSHOES") ? atoi(getenv("HMBTN_MUDSHOES")) : 0; if (left_ > 0) { left_--; shoes = was = 1; moist = 1; } }        /* tests: he comes from a field */
    if (snow_ready() || (sand_ready() && sand_at(x, z))) { shoes *= 0.6f; return; }
    dx /= l; dz /= l; x += dx * 22 - dz * 32 * side; z += dz * 22 + dx * 32 * side; kind = steps_ground(x, y, z, &floor); hoed = steps_hoed(x, z);
    if (kind == EARTH || kind == SOIL) soft = hoed == 2 || hoed == 4 ? 1 : softness();
    if (soft > 0.15f) { if (!hoed) put(x, floor, z, dx - 0.14f * dz * side, dz + 0.14f * dx * side, 58, 29, 0.35f + 0.65f * soft, 0, 0); shoes = fmaxf(shoes, fminf(1, shoes + 0.50f * soft)); moist = 1; }
    else if (kind == GRASS || kind == STRAW || kind == NONE) shoes *= 0.74f;
    else if (kind == WATER) shoes *= 0.55f;
    else { if (shoes > 0.07f && !hoed) put(x, floor, z, dx - 0.14f * dz * side, dz + 0.14f * dx * side, 58, 29, shoes, 0, 1); shoes *= kind == RUG ? 0.72f : 0.88f; }
    if (shoes < 0.04f) shoes = 0;
    if (log_on()) rt_log("mud: step at %.0f %.0f %.0f, ground %d, hoed %d, soft %.2f, shoes %.2f -> %.2f\n", x, floor, z, kind, hoed, soft, was, shoes);
}
void mud_press(float x, float y, float z, float dx, float dz, float len, float wide, int kind) {
    float floor = y, l = hypotf(dx, dz); int k; if (l < 1e-4f) return;
    k = steps_ground(x, y, z, &floor); if ((k != EARTH && k != SOIL) || steps_hoed(x, z)) return;
    put(x, floor, z, dx / l, dz / l, len, wide, 0.30f + 0.55f * softness(), kind, 0);
}
/* every picture: rain washes them away, soon on stone, slowly in the earth; the others dry */
static void age(void) {
    static u32 last; float t = (vblank_count - last) / 60.0f; int i, rain = raining(), day = (s16)RD16(DAY) + 256 * (RD16(0x80070CF2u) & 3);
    if (last == vblank_count) return;
    last = vblank_count; if (day != today) { today = day; memset(print, 0, sizeof print); shoes = 0; return; }
    if (t > 600) t = 600;
    moist = fmaxf(0, moist - t / 70);
    for (i = 0; i < MOST; i++) { print_t *p = &print[i]; if (p->much <= 0) continue; p->worn += t / (p->open && rain ? p->smear ? 16 : 55 : p->smear ? 170 : 300); p->wet = fmaxf(0, p->wet - (p->open && rain ? 0 : t / (p->smear ? 40 : 150))); if (p->worn >= 1) p->much = 0; }
}
int mud_here(void) {
    int i, map = (int)RD32(AREA_MAP); if (!port_mud || !gpu_gl || !in_play()) return 0;
    age(); if (mud_soft()) return 1;
    for (i = 0; i < MOST; i++) if (print[i].much > 0 && print[i].map == map) return 1;
    return 0;
}

/* ------------------------------------------------------------ drawing */
static GLuint prog, vao, vbo, cfbo, t_col, t_dep; static int cw, ch;
typedef struct { float at[4], way[4], more[4]; } card_t;        /* place, half length; direction, half width, how much; whose foot, smeared, wet, seed */
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec4 way; layout(location=2) in vec4 more; uniform mat3 u_r; uniform vec3 u_t, u_p, u_org; uniform vec4 u_size; out vec2 f_p; flat out vec4 f_at, f_way, f_more;\n"
"void main() {\n"
"  vec2 c = vec2(gl_VertexID == 1 || gl_VertexID == 3 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : -1.0) * (vec2(at.w, way.z) + 34.0);\n"
"  vec3 w = vec3(at.x + way.x * c.x - way.y * c.y, at.y, at.z + way.y * c.x + way.x * c.y), v = u_r * w + u_t; f_at = at; f_way = way; f_more = more; f_p = c;\n"
"  vec2 q = ((u_p.xy + v.xy * u_p.z / v.z) * u_org.z - u_org.xy) / u_size.zw * 2.0 - 1.0; gl_Position = v.z < 500.0 ? vec4(0.0, 0.0, -2.0, 1.0) : vec4(q, 0.5, 1.0);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; uniform mat3 u_back; uniform vec3 u_t, u_p, u_org; uniform vec4 u_size, u_light;\n"        /* u_size: where the scene begins in the picture, how big it is; u_light: towards the light x, z, how bright the sky is, size of a dot */
"in vec2 f_p; flat in vec4 f_at, f_way, f_more; out vec4 o;\n"
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n"
"float cell(ivec2 n) { return float(h(uint(n.x + 20000) * 7919u + uint(n.y + 20000) * 104729u) & 0xFFFFu) / 65535.0; }\n"
"float bump(vec2 p) { ivec2 i = ivec2(floor(p)); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(cell(i), cell(i + ivec2(1, 0)), f.x), mix(cell(i + ivec2(0, 1)), cell(i + ivec2(1, 1)), f.x), f.y); }\n"
"vec3 there(ivec2 px) { px = clamp(px, ivec2(0), textureSize(u_depth, 0) - 1); float d = texelFetch(u_depth, px, 0).r, z = d > 0.0 ? 4.0 / d : 1e6; return u_back * (vec3(((vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy) * z / u_p.z, z) - u_t); }\n"
"float egg(vec2 p, vec2 c, vec2 r) { vec2 q = (p - c) / r; return (length(q) - 1.0) * min(r.x, r.y); }\n"
"float sole(vec2 p) {\n"        /* how far outside the foot */
"  vec2 r = vec2(f_at.w, f_way.z); float s = f_more.w, d; p += 4.0 * (vec2(bump(p / 9.0 + s), bump(p / 9.0 + s + 40.0)) - 0.5);\n"
"  if (f_more.x < 0.5) { d = min(egg(p, vec2(r.x * 0.30, 0.0), vec2(r.x * 0.70, r.y)), egg(p, vec2(-r.x * 0.62, 0.0), vec2(r.x * 0.38, r.y * 0.80))); return min(d, egg(p, vec2(-r.x * 0.2, 0.0), vec2(r.x * 0.5, r.y * 0.62))); }\n"
"  if (f_more.x < 1.5) { d = egg(p, vec2(-r.x * 0.25, 0.0), vec2(r.x * 0.55, r.y * 0.62)); for (int i = 0; i < 4; i++) { float a = (float(i) - 1.5) * 0.52; d = min(d, egg(p, vec2(cos(a), sin(a)) * vec2(r.x * 0.72, r.y * 0.95), vec2(r.x * 0.24, r.y * 0.22))); } return d; }\n"
"  return min(egg(p, vec2(0.0, r.y * 0.45), vec2(r.x, r.y * 0.44)), egg(p, vec2(0.0, -r.y * 0.45), vec2(r.x, r.y * 0.44)));\n"
"}\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy - u_size.xy); vec3 w = there(px); if (abs(w.y - f_at.y) > 42.0) discard;\n"
"  vec3 a = there(px + ivec2(1, 0)) - w, a2 = w - there(px - ivec2(1, 0)), b = there(px + ivec2(0, 1)) - w, b2 = w - there(px - ivec2(0, 1)); if (dot(a2, a2) < dot(a, a)) a = a2; if (dot(b2, b2) < dot(b, b)) b = b2;\n"
"  vec3 n = normalize(cross(a, b)); if (abs(n.y) < 0.45 || abs(dot(n, u_back[2])) > 0.9925) discard;\n"        /* people and animals are flat pictures that face the camera */
"  vec2 e = w.xz - f_at.xz, p = vec2(dot(e, f_way.xy), dot(e, vec2(-f_way.y, f_way.x))), L = vec2(dot(u_light.xy, f_way.xy), dot(u_light.xy, vec2(-f_way.y, f_way.x))); if (any(greaterThan(abs(p), vec2(f_at.w, f_way.z) + 26.0))) discard;\n"
"  float d = sole(p), soft = max(u_light.w, 1.5), much = f_way.w, wet = f_more.z, bars = f_more.x < 0.5 ? smoothstep(0.25, 0.75, 0.5 + 0.5 * sin(p.x * 0.46)) * smoothstep(0.0, 6.0, -d) * smoothstep(9.0, 4.0, u_light.w * 2.0) : 0.0;\n"
"  vec3 c = texelFetch(u_color, px, 0).rgb; float g = dot(c, vec3(0.3, 0.59, 0.11));\n"
"  if (f_more.y > 0.5) {\n"          /* mud from his shoe */
"    float thin = bump(p / 8.5 + f_more.w * 3.0) * 0.6 + bump(p / 3.4 + f_more.w) * 0.4, there_ = smoothstep(0.50 - much * 0.62, 0.92 - much * 0.66, thin + 0.14 * (1.0 - bars)), lie = (1.0 - smoothstep(-soft, soft, d)) * there_ * mix(0.72, 0.90, wet) * smoothstep(0.02, 0.30, much);\n"
"    vec3 mud = mix(vec3(0.285, 0.20, 0.12), vec3(0.21, 0.135, 0.072), wet) * (0.50 + 1.05 * g) * (0.90 + 0.25 * thin); if (lie < 0.004) discard; o = vec4(mud, lie); return;\n"
"  }\n"
"  float down = 1.0 - smoothstep(-9.0, soft, d), away_ = 1.0 - smoothstep(-9.0, soft, sole(p + L * 8.0)), to = 1.0 - smoothstep(-9.0, soft, sole(p - L * 8.0)), rim = smoothstep(0.0, 5.0, d) * (1.0 - smoothstep(5.0, 17.0, d)) * (0.35 + 0.65 * bump(p / 12.0 + f_more.w * 3.0));\n"
"  if (down + rim < 0.01) discard;\n"
"  float dim = clamp(down - away_, 0.0, 1.0), lit = clamp(down - to, 0.0, 1.0), pool = smoothstep(0.80, 1.0, down) * smoothstep(0.42, 0.62, bump(p / 17.0 + f_more.w)) * wet;\n"
"  vec3 q = mix(c, c * vec3(0.60, 0.545, 0.50), down * mix(0.45, 0.95, wet)); q *= 1.0 - 0.42 * dim; q *= 1.0 + 0.30 * lit; q *= 1.0 - 0.13 * bars * down; q *= 1.0 + 0.17 * rim; q = mix(q, vec3(0.62, 0.72, 0.82) * u_light.z, 0.20 * pool);\n"
"  o = vec4(min(q, 1.0), much);\n"
"}\n";
static GLuint picture(GLenum f, int w, int h) { GLuint t; gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, f, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); return t; }
static int init(void) {
    static int done; int i; if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "muddy footprints"); if (!prog) return 0;
    gl.GenFramebuffers(1, &cfbo); gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    for (i = 0; i < 3; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribPointer(i, 4, GL_FLOAT, 0, sizeof(card_t), (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(i, 1); }
    done = 1; return 1;
}
#define U(name) gl.GetUniformLocation(prog, name)
void mud_draw(const view_t *v, GLuint fbo, int x, int y, int w, int h, int sunny) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; card_t card[MOST]; int i, n = 0, map = (int)RD32(AREA_MAP); float l = fmaxf(hypotf(s[0], s[2]), 0.01f);
    if (mud_soft()) walkers(v);
    for (i = 0; i < MOST; i++) { const print_t *p = &print[(next + i) % MOST]; float left = p->much * (1 - smooth(0.35f, 1, p->worn));        /* the oldest first */
        if (p->much <= 0 || p->map != map || left < 0.02f) continue;
        card[n++] = (card_t){ { p->x, p->y, p->z, p->len }, { p->dx, p->dz, p->wide, left }, { (float)p->kind, (float)p->smear, p->wet, fmodf(fabsf(p->x * 0.37f + p->z * 0.21f), 31) } }; }
    if (log_on() && vblank_count % 100 < 2) rt_log("mud: %d prints in the picture, at %d %d, %d x %d\n", n, x, y, w, h);
    if (!n || !init()) return;
    if (w != cw || h != ch) { if (t_dep) { gl.DeleteTextures(1, &t_dep); gl.DeleteTextures(1, &t_col); } t_dep = picture(GL_DEPTH_COMPONENT32F, w, h); t_col = picture(GL_RGBA8, w, h); gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); cw = w; ch = h; }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.BlitFramebuffer(x, y, x + w, y + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(x, y, w, h); gl.UseProgram(prog);
    gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.UniformMatrix3fv(U("u_back"), 1, 0, v->back); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform3f(U("u_org"), (float)(v->x1 * v->s), (float)(v->y1 * v->s), (float)v->s);
    gl.Uniform4f(U("u_size"), (float)x, (float)y, (float)w, (float)h); gl.Uniform4f(U("u_light"), s[0] / l, s[2] / l, sunny ? 0.45f + 0.55f * sun_power : 0.75f, 11.6f / v->s);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *card * n, card, GL_STREAM_DRAW); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, n, 0);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
