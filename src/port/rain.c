#include <math.h>
#include "amount.h"
#include "soil.h"
#include "rain.h"
#include "wind.h"
#include "storm.h"
#include "snow.h"
#include "smoke.h"
#include "wet.h"
#include "ship.h"

int port_rain = 1;
#define WEATHER 0x8007AD00u         /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard */
#define HIGH 1900.0f                /* drops start this far above the ground */
#define BOX 7600.0f                 /* they fall within this square around what the camera looks at */

static GLuint prog, wprog, vao, t_height, t_kind;
static float map[4];                /* the ground's pictures: corner x, z and 1 / size */
static int have_map;

/* ------------------------------------------------------------ the game's own drops */
/* They keep being counted, for the game's dice are thrown for them too, but none is on the screen. */
int rain_hides;
void o11_800c02b0_orig(void);
OVL_HOOK(11, 800c02b0, particles_step) {
    rain_hides = rain_ready() || snow_falls();
    o11_800c02b0_orig();
    rain_hides = 0;
}

/* ------------------------------------------------------------ shaders */
#define COMMON \
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n" \
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n" \
"layout(binding=5) uniform sampler2D u_height; layout(binding=6) uniform sampler2D u_kind; uniform vec4 u_map;\n" \
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_rain;\n" SHIP_GLSL           /* u_rain: slant x, z, seconds, force */

/* one drop: it falls, splashes, and starts again somewhere else. Vertices 0..5 the
 * streak, 6..11 the ring where it lands, 12..29 three droplets that jump up. */
static const char *VS =
"#version 450 core\n" COMMON
"uniform vec3 u_box; uniform float u_px, u_long; uniform vec4 u_tree[16]; uniform int u_trees;\n"
"out vec2 f_c; flat out int f_kind; out float f_a;\n"
"vec3 see(vec3 w) { vec3 v = u_r * w + u_t; return vec3(u_p.xy + v.xy * u_p.z / v.z, v.z); }\n"
"void put(vec2 q, float z) { gl_Position = vec4((q / vec2(512.0, 256.0) - 1.0) * z, 4.0, z); }\n"
"void main() {\n"
"  const vec2 corner[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1));\n"
"  uint id = uint(gl_InstanceID); vec4 a = rnd(id * 3u + 11u);\n"
"  float speed = mix(5000.0, 6800.0, a.x) * (0.9 + 0.2 * u_rain.w), fall = 1900.0 / speed, T = fall + 0.32, tt = u_rain.z / T + a.y * 91.0;\n"
"  float turn = floor(tt), at = (tt - turn) * T; vec4 b = rnd(id * 7919u + uint(turn) * 104729u);\n"
"  vec2 g = u_box.xy + (fract(b.xy - u_box.xy / u_box.z) - 0.5) * u_box.z, uv = (g - u_map.xy) * u_map.zw;\n"
"  bool on = all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)));\n"
"  float y = on ? textureLod(u_height, uv, 0.0).r : 0.0; vec4 kind = on ? textureLod(u_kind, uv, 0.0) : vec4(0.0); y += ship_way(vec3(g.x, y, g.y)).y;\n"
"  vec2 c = corner[gl_VertexID % 6]; f_c = c; f_kind = 0; f_a = 0.0; gl_Position = vec4(0.0, 0.0, -1.0, 1.0);\n"
"  if (gl_VertexID < 6) {\n"
"    if (at >= fall) return;\n"
"    vec3 dir = vec3(u_rain.x, 1.0, u_rain.y), head = vec3(g.x, y, g.y) - dir * (fall - at) * speed;\n"
"    vec3 p = see(head), q = see(head - dir * mix(150.0, 270.0, a.z) * (0.8 + 0.45 * u_rain.w) * u_long); if (min(p.z, q.z) < 1500.0) return;\n"
"    vec2 along = normalize(p.xy - q.xy), side = vec2(-along.y, along.x) * max(0.36, 0.55 * u_px) * mix(0.8, 1.25, a.w) * 9000.0 / p.z;\n"
"    put((c.y > 0.0 ? p.xy : q.xy) + side * c.x, c.y > 0.0 ? p.z : q.z); f_a = mix(u_long > 1.1 ? 0.10 : 0.20, 0.46, u_long > 1.1 ? b.z * b.z : b.z) * min(1.0, 0.62 / (0.55 * u_px + 0.2));\n"
"    return;\n"
"  }\n"
"  float s = (at - fall) / 0.32; if (s < 0.0 || !on || kind.a < 0.5 || kind.g > 0.4) return;\n"         /* the pond has its own rings */
"  for (int i = 0; i < u_trees; i++) if (distance(g, u_tree[i].xz) < u_tree[i].w * 0.40 && b.w < 0.75) return;\n"   /* dry under the tree */
"  float lift = mix(7.0, 30.0, kind.b), size = mix(0.75, 1.25, b.z);\n"
"  if (gl_VertexID < 12) {\n"
"    vec2 r = c * size * (9.0 + 27.0 * sqrt(s)); vec3 p = see(vec3(g.x + r.x, y - lift, g.y + r.y)); put(p.xy, p.z);\n"
"    f_kind = 1; f_a = (1.0 - s) * (1.0 - s) * mix(0.62, 0.34, kind.b);\n"
"  } else {\n"
"    int k = (gl_VertexID - 12) / 6; vec4 e = rnd(id * 31u + uint(turn) * 17u + uint(k) * 1013u); if (s > 0.85) return;\n"
"    float way = (float(k) + e.x) * 2.094, up = (50.0 + 70.0 * e.y) * size * 4.0 * s * (0.95 - s);\n"
"    vec3 p = see(vec3(g.x + cos(way) * (8.0 + 34.0 * s) * size, y - lift - up, g.y + sin(way) * (8.0 + 34.0 * s) * size));\n"
"    put(p.xy + c * max(0.42, 0.6 * u_px) * 9000.0 / p.z, p.z); f_kind = 2; f_a = 0.62 * (1.0 - s) * min(1.0, 0.75 / (0.6 * u_px + 0.3));\n"
"  }\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_c; flat in int f_kind; in float f_a; uniform float u_flash; out vec4 o;\n"
"void main() {\n"
"  float a = f_a;\n"
"  if (f_kind == 0) a *= (0.12 + 0.88 * pow(f_c.y * 0.5 + 0.5, 1.6)) * (1.0 - 0.6 * f_c.x * f_c.x);\n"
"  else { float d = length(f_c); a *= f_kind == 1 ? smoothstep(0.52, 0.80, d) * (1.0 - smoothstep(0.84, 1.0, d)) : 1.0 - smoothstep(0.5, 1.0, d); }\n"
"  if (a < 0.004) discard;\n"
"  o = vec4(mix(vec3(0.86, 0.93, 1.0), vec3(1.0), u_flash), min(a * (1.0 + 1.1 * u_flash), 0.9));\n"
"}\n";

/* the wet ground: from the depth back to the place, and what lies there. The result is
 * added to the picture (rgb) after the picture was made darker (a). */
static const char *WVS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *WFS =
"#version 450 core\n" COMMON
"layout(binding=1) uniform sampler2D u_depth; uniform vec3 u_org; out vec4 o;\n"
/* rings that spread from where drops fall: up to two in each square, seen from the squares around */
"float rings(vec2 p, float size, float rate) {\n"
"  float r = 0.0; vec2 q = p / size; ivec2 at = ivec2(floor(q));\n"
"  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {\n"
"    ivec2 n = at + ivec2(i, j); uint id = uint(n.x + 5000) * 7919u + uint(n.y + 5000) * 104729u; vec4 a = rnd(id);\n"
"    float t = u_rain.z * rate * (0.8 + 0.4 * a.x) + a.y * 50.0, turn = floor(t); t -= turn; vec4 b = rnd(id + uint(turn) * 31337u);\n"
"    float d = length(q - vec2(n) - b.xy) - t * 0.95;\n"
"    if (b.z < 0.5) r += sin(clamp(d * 22.0, -6.283, 3.1416)) * smoothstep(-0.29, -0.05, d) * (1.0 - smoothstep(0.02, 0.15, d)) * (1.0 - t) * (1.0 - t);\n"
"  }\n"
"  return r;\n"
"}\n"
"float bump(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); uint x = uint(int(i.x) + 9000), y = uint(int(i.y) + 9000);\n"
"  return mix(mix(rnd(x + y * 9176u).x, rnd(x + 1u + y * 9176u).x, f.x), mix(rnd(x + (y + 1u) * 9176u).x, rnd(x + 1u + (y + 1u) * 9176u).x, f.x), f.y); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy) + ivec2(u_org.xy); float d = texelFetch(u_depth, px, 0).r, z = d > 0.0 ? 4.0 / d : 1e6;\n"
"  vec2 s = (vec2(px) + 0.5) / u_org.z - u_p.xy; vec3 eye = -inverse(u_r) * u_t, ray = inverse(u_r) * vec3(s / u_p.z, 1.0), w = eye + ray * z, e = cross(dFdx(w), dFdy(w)); float steep = aboard(w) ? 1.0 - smoothstep(0.55, 0.75, abs(e.y) / max(length(e), 1e-6)) : 0.0; bool deck = aboard(w); w = ship_still(w);\n"       /* the walls of the ship are not ground */
/* water leaves no depth: look where this ray meets the level the water has there */
"  float y = 60.0, zw = 0.0, pond = 0.0; vec2 q = vec2(0.0);\n"
"  if (ray.y > 0.05) { for (int i = 0; i < 4; i++) { zw = (y - eye.y) / ray.y; q = ((eye + ray * zw).xz - u_map.xy) * u_map.zw; y = textureLod(u_height, q, 0.0).r; }\n"
"    if (all(greaterThan(q, vec2(0.0))) && all(lessThan(q, vec2(1.0))) && zw < z + 25.0) pond = smoothstep(0.55, 0.95, textureLod(u_kind, q, 0.0).g); }\n"
"  if (deck) pond = 0.0;\n  if (pond > 0.0) w = eye + ray * zw; else if (d <= 0.0) discard;\n"
"  vec2 uv = (w.xz - u_map.xy) * u_map.zw; if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) discard;\n"
"  vec4 k = textureLod(u_kind, uv, 0.0); float flat_ = pond > 0.0 ? 1.0 : 1.0 - smoothstep(14.0, 40.0, abs(textureLod(u_height, uv, 0.0).r - w.y)); flat_ *= 1.0 - steep;\n"
"  float dark = 0.93; vec3 add = vec3(0.018, 0.021, 0.026); const vec3 sky = vec3(0.62, 0.72, 0.82);\n"
"  if (flat_ > 0.0) {\n"
"    float soil = smoothstep(0.55, 0.95, k.r) * flat_, water = pond;\n"
"    dark = mix(dark, 0.76, flat_ * step(0.5, k.a) * (1.0 - water));\n"
"    if (soil > 0.0) {\n"
"      float n = bump(w.xz / 330.0) * 0.62 + bump(w.xz / 120.0 + 40.0) * 0.28 + bump(w.xz / 41.0) * 0.10;\n"
"      float wet = smoothstep(0.50, 0.62, n) * soil;\n"           /* the puddles themselves: pools.c */
"      dark *= mix(1.0, 0.86, wet); add += sky * 0.035 * wet;\n"
"    }\n"
"    if (water > 0.0) { float r = rings(w.xz, 135.0, 1.35) + 0.8 * rings(w.xz + 61.0, 84.0, 1.8);\n"
"      dark = mix(dark, 0.90 - 0.30 * clamp(-r, 0.0, 1.0), water); add += sky * (0.04 + 0.60 * clamp(r, 0.0, 1.0)) * water; }\n"
"  }\n"
"  o = vec4(add, dark);\n"
"}\n";

static int init(void) {
    static int done;
    if (done) return done > 0;
    done = -1;
    prog = glr_program(VS, FS, "rain"); wprog = glr_program(WVS, WFS, "wet ground");
    if (!prog || !wprog) return 0;
    gl.GenVertexArrays(1, &vao);
    done = 1;
    return 1;
}

/* ------------------------------------------------------------ the ground */
static GLuint picture(GLenum store, GLenum fmt, GLenum type, int w, int h, const void *p) {
    GLuint t;
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, store, w, h);
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, type, p);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
void rain_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind) {
    static u8 *own; int i; free(own); own = malloc((size_t)w * h * 4); if (!own) return;
    memcpy(own, kind, (size_t)w * h * 4); for (i = 0; i < w * h; i++) if (smoke_flue(x + (i % w + 0.5f) * step, height[i], z + (i / w + 0.5f) * step)) own[i * 4] = own[i * 4 + 3] = 0;
    if (t_height) { gl.DeleteTextures(1, &t_height); gl.DeleteTextures(1, &t_kind); }
    t_height = picture(GL_R32F, GL_RED, GL_FLOAT, w, h, height); t_kind = picture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w, h, own);
    map[0] = x; map[1] = z; map[2] = 1 / (w * step); map[3] = 1 / (h * step); have_map = 1; wet_ground(w, h, x, z, step, height); { extern void blizzard_ground(int, int, float, float, float, const float *, const u8 *); blizzard_ground(w, h, x, z, step, height, own); }
}

/* ------------------------------------------------------------ drawing */
int rain_ready(void) {
    int w = RD16(WEATHER);
    return gpu_gl && port_rain && outdoors() && (w == 1 || w == 3) && init();
}

static void uniforms(GLuint p, const view_t *v) {
    float lean = 0.10f + (storm_ready() ? 0.34f : 0.26f) * wind_strength;
    gl.UseProgram(p);
    gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h); ship_uniforms(p);
    gl.Uniform4f(gl.GetUniformLocation(p, "u_map"), map[0], map[1], map[2], map[3]);
    gl.Uniform4f(gl.GetUniformLocation(p, "u_rain"), wind_dir[0] * lean, wind_dir[1] * lean, (vblank_count % 1000000) / 60.0f, RD16(WEATHER) == 3 ? 1.0f : 0.0f);
    gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_height); gl.ActiveTexture(GL_TEXTURE6); gl.BindTexture(GL_TEXTURE_2D, t_kind); gl.ActiveTexture(GL_TEXTURE0);
}

void rain_kind(GLuint p) {
    gl.Uniform4f(gl.GetUniformLocation(p, "u_map"), map[0], map[1], map[2], map[3]);
    gl.ActiveTexture(GL_TEXTURE6); gl.BindTexture(GL_TEXTURE_2D, t_kind); gl.ActiveTexture(GL_TEXTURE0); soil_where(p);
}

void rain_height(void) { gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_height); gl.ActiveTexture(GL_TEXTURE0); }

void rain_wet(const view_t *v) {
    if (!have_map) return;
    gl.Viewport(0, 0, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s);
    uniforms(wprog, v); gl.Uniform3f(gl.GetUniformLocation(wprog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}

void rain_draw(const view_t *v) {
    float eye[3], ahead; int i, storm = RD16(WEATHER) == 3; const float *m = v->m;
    if (!have_map) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    { float level = on_mountain() ? (float)(s32)RD32(0x80071B04) : 0; ahead = m[7] > 0.05f ? (level - eye[1]) / m[7] : 9000; }     /* where the middle of the picture meets the ground (y points down) */
    uniforms(prog, v);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_box"), eye[0] + m[6] * ahead - m[6] * 900, eye[2] + m[8] * ahead - m[8] * 900, BOX);
    gl.Uniform1f(gl.GetUniformLocation(prog, "u_px"), 1.0f / v->s); gl.Uniform1f(gl.GetUniformLocation(prog, "u_flash"), storm_ready() ? storm_flash : 0); gl.Uniform1f(gl.GetUniformLocation(prog, "u_long"), storm_ready() ? 1.25f : 1.0f);
    tree_places(prog);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s);
    gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(0);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 30, (storm ? storm_ready() ? 13000 : 7000 : 4200) * port_amount[AM_RAIN] / 100, 0);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
