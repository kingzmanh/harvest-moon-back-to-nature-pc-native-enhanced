/* sand.c: see sand.h. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "sand.h"
#include "water.h"
#include "wind.h"
#include "snow.h"
#include "rope.h"

int port_sand = 1;
#define FINE 4.0f                   /* a dot of the footprints' picture */
#define SEASON 0x80070CF2u

static GLuint prog, tprog, cprog, vao, t_map, t_track, track_fbo, cfbo, t_col, t_dep; static int cw, ch;
static float *map; static int W, H, TW, TH, have; static float lox, loz, STEP, box[4];

/* ------------------------------------------------------------ the shaders */
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
#define NOISE_GLSL \
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n" \
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n" \
"vec4 cell(ivec2 n, uint s) { return rnd(uint(n.x + 20000) * 7919u + uint(n.y + 20000) * 104729u + s * 15485863u); }\n" \
"float bump(vec2 p) { ivec2 i = ivec2(floor(p)); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(cell(i, 9u).x, cell(i + ivec2(1, 0), 9u).x, f.x), mix(cell(i + ivec2(0, 1), 9u).x, cell(i + ivec2(1, 1), 9u).x, f.x), f.y); }\n"
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; layout(binding=5) uniform sampler2D u_table; layout(binding=6) uniform sampler2D u_ground; layout(binding=7) uniform sampler2D u_track;\n"
"uniform mat3 u_back; uniform vec3 u_t, u_p, u_org, u_sunny; uniform vec4 u_map, u_tmap, u_pool, u_day; uniform vec2 u_blow; out vec4 o; layout(binding=8) uniform sampler2D u_high; uniform vec4 u_rope[4]; uniform int u_ropes;\n"     /* u_day: sunlight, clouds, seconds, size of a dot */
NOISE_GLSL
"float fine(float size) { return 1.0 - smoothstep(0.25, 0.6, u_day.w / size); }\n"       /* what is smaller than a dot of the picture goes away */
/* how high the sand lies: soft heaps, the wind's ripples, footprints */
"float ripple(vec2 p) {\n"
"  vec2 q = vec2(dot(p, u_blow), dot(p, vec2(-u_blow.y, u_blow.x))); float bend = 150.0 * (bump(p / vec2(430.0, 380.0)) - 0.5) + 44.0 * (bump(p / 118.0 + 9.0) - 0.5) + 9.0 * (bump(p / 37.0) - 0.5), x = (q.x + bend) / 52.0, s = fract(x);\n"
"  return s < 0.66 ? smoothstep(0.0, 0.66, s) : 1.0 - smoothstep(0.66, 1.0, s);\n"          /* a long slope and a short one */
"}\n"
"vec2 track(vec2 p) { return textureLod(u_track, (p - u_tmap.xy) * u_tmap.zw, 0.0).rg; }\n"
"float high(vec2 p, float calm) { vec2 t = track(p); return 26.0 * bump(p / 420.0 + 3.0) + 9.0 * bump(p / 130.0) + 2.7 * ripple(p) * calm * (0.45 + 0.75 * bump(p / 150.0 + 13.0)) * (1.0 - min(1.0, 1.5 * (t.r + t.g))) - 11.0 * t.r + 5.0 * t.g; }\n"
"vec3 seen(ivec2 q, float d) { return u_back * (vec3(((vec2(q) + 0.5 + u_org.xy) / u_org.z - u_p.xy) / u_p.z, 1.0) * (4.0 / max(d, 1e-9)) - u_t); }\n"
"bool wall(ivec2 px, float d) {\n"          /* the side of a crate or a house, down where it meets the sand, is no sand */
"  vec4 a = vec4(texelFetch(u_depth, px - ivec2(1, 0), 0).r, texelFetch(u_depth, px + ivec2(1, 0), 0).r, texelFetch(u_depth, px - ivec2(0, 1), 0).r, texelFetch(u_depth, px + ivec2(0, 1), 0).r), b = vec4(texelFetch(u_depth, px - ivec2(2, 0), 0).r, texelFetch(u_depth, px + ivec2(2, 0), 0).r, texelFetch(u_depth, px - ivec2(0, 2), 0).r, texelFetch(u_depth, px + ivec2(0, 2), 0).r), off = abs(2.0 * a - b - d);\n"
"  vec3 c = seen(px, d), x = off.y < off.x ? seen(px + ivec2(1, 0), a.y) - c : c - seen(px - ivec2(1, 0), a.x), y = off.w < off.z ? seen(px + ivec2(0, 1), a.w) - c : c - seen(px - ivec2(0, 1), a.z), n = cross(x, y); return abs(n.y) < 0.35 * length(n);\n"
"}\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float d = texelFetch(u_depth, px, 0).r; if (d <= 0.0 || wall(px, d)) discard;\n"
"  vec2 s = (vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy; float z = 4.0 / d; vec3 view = vec3(s / u_p.z, 1.0), w = u_back * (view * z - u_t); vec2 p = w.xz;\n"
"  vec2 uv = (p - u_map.xy) * u_map.zw; if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) discard;\n"
"  vec4 g = textureLod(u_ground, uv, 0.0); float ragged = 0.35 * (bump(p / 38.0) - 0.5), much = smoothstep(0.35, 0.80, g.y + ragged); if (abs(g.x - w.y) > 26.0) discard;\n"
"  if (g.w > 0.5) { vec3 was = texelFetch(u_color, px, 0).rgb / max(g.z, 0.05), off = was / max(dot(was, vec3(0.3333)), 0.05) - vec3(1.156, 1.066, 0.778); float lum = dot(was, vec3(0.3333)); much = max(much, (1.0 - smoothstep(0.10, 0.17, length(off))) * smoothstep(0.34, 0.42, lum) * (1.0 - smoothstep(0.60, 0.68, lum))); }\n"
"  float under = 0.0, near_ = 0.0;\n"        /* a rope: the sand goes on below it, and it throws its shadow there */
"  for (int i = 0; i < u_ropes; i++) { vec2 e = p - u_rope[i].xy, cs = u_rope[i].zw, l = vec2(dot(e, cs), dot(e, vec2(-cs.y, cs.x))); if (max(abs(l.x), abs(l.y)) > 470.0) continue; if (g.y + g.w > 0.55) much = 1.0;\n"
"    vec3 S = normalize(u_sunny); float flat_ = max(length(S.xz), 0.05), rise = max(-S.y, 0.15) / flat_; vec2 to = S.xz / flat_; to = vec2(dot(to, cs), dot(to, vec2(-cs.y, cs.x))); near_ = max(near_, textureLod(u_high, l / 800.0 + 0.5, 0.0).g * step(max(abs(l.x), abs(l.y)), 398.0));\n"
"    for (int k = 1; k < 15; k++) { float far_ = float(k) * 5.0; vec2 q = l + to * far_; if (max(abs(q.x), abs(q.y)) > 398.0) break; float h_ = textureLod(u_high, q / 800.0 + 0.5, 0.0).r * 127.5; under = max(under, smoothstep(0.0, 6.0, h_ - far_ * rise)); } }\n"
"  if (much <= 0.0) discard;\n"
"  float sea = u_pool.z > 0.0 ? textureLod(u_table, (p - u_pool.xy) / u_pool.zw, 0.0).g : -400.0; if (u_pool.z > 0.0 && (any(lessThan(p, u_pool.xy)) || any(greaterThan(p, u_pool.xy + u_pool.zw)))) sea = -400.0;\n"
"  float wet = smoothstep(-330.0, -150.0, sea + 60.0 * (bump(p / 170.0) - 0.5)), calm = (0.12 + 0.88 * smoothstep(0.34, 0.66, bump(p / 560.0 + 21.0))) * (1.0 - wet) * fine(46.0);\n"      /* the sea washes the ripples away */
"  float e = max(2.0, u_day.w * 0.8), h0 = high(p, calm); vec2 slope = vec2(high(p + vec2(e, 0.0), calm) - h0, high(p + vec2(0.0, e), calm) - h0) / e;\n"
"  vec2 t = track(p); vec3 L = normalize(u_sunny); float low = max(-L.y, 0.35); vec3 n = normalize(vec3(-slope.x, -1.0, -slope.y)); n = normalize(vec3(slope.x, -1.0, slope.y));\n"
"  float lit = dot(n, L) / low, sun = u_day.x * (1.0 - 0.75 * u_day.y);\n"
/* the edge of a print throws its own small shadow into it */
"  float dim = 0.0; if (t.r > 0.02) { vec2 way = normalize(L.xz + 1e-4); for (int i = 1; i < 6; i++) { float l = float(i) * 5.0; dim = max(dim, (t.r - track(p + way * l).r) * 1.0 - 0.10 * float(i)); } }\n"
/* colour: pale and warm, darker grains, lighter grains, a little shell */
"  float tone = bump(p / 900.0 + 5.0) * 0.6 + bump(p / 260.0 + 2.0) * 0.4; vec3 c = mix(vec3(0.690, 0.610, 0.450), vec3(0.785, 0.715, 0.550), smoothstep(0.25, 0.75, tone));\n"
"  vec4 a = cell(ivec2(floor(p / 3.1)), 1u), b = cell(ivec2(floor(p / 6.3)), 2u); float f1 = 0.35 + 0.65 * fine(5.0), f2 = 0.4 + 0.6 * fine(9.0);\n"
"  c *= 1.0 + 0.13 * f1 * (a.x - 0.5) + 0.07 * f2 * (b.x - 0.5); { vec2 q = p / 7.0; ivec2 k = ivec2(floor(q)); vec4 r = cell(k, 7u), r2 = cell(k, 8u); float l = length(q - vec2(k) - 0.3 - 0.4 * r.xy) * 7.0, grain = 1.0 - smoothstep(0.7, 2.6, l); c = mix(c, r2.x < 0.55 ? vec3(0.45, 0.37, 0.28) : vec3(0.94, 0.90, 0.80), 0.55 * grain * step(r.z, 0.085) * (0.35 + 0.65 * fine(12.0))); }\n"
"  { vec2 q = p / 300.0; ivec2 k = ivec2(floor(q)); vec4 r = cell(k, 3u), r2 = cell(k, 4u); vec2 m = (q - vec2(k) - 0.15 - 0.7 * r.xy) * 300.0; float an = r2.x * 6.283; m = vec2(m.x * cos(an) + m.y * sin(an), m.y * cos(an) - m.x * sin(an));\n"
"    float size = mix(6.0, 11.0, r2.y), l = length(m / vec2(1.0, 0.72)) / size; if (r.z < 0.30 && l < 1.5 && t.r < 0.3) { bool shell = r2.z < 0.55; vec3 col = shell ? mix(vec3(0.93, 0.87, 0.80), vec3(0.90, 0.70, 0.62), r2.w) : mix(vec3(0.50, 0.47, 0.44), vec3(0.66, 0.60, 0.52), r2.w);\n"
"      if (shell) col *= 0.86 + 0.20 * abs(sin(atan(m.y, m.x + size) * 9.0)); col *= 0.80 + 0.35 * dot(normalize(vec3(m.x, -size, m.y)), L); c = mix(c * mix(0.72, 1.0, smoothstep(0.9, 1.5, l)), col, 1.0 - smoothstep(0.85, 1.05, l)); } }\n"
"  float shade = mix(0.93 + 0.32 * clamp(lit - 1.0, -0.8, 0.6), 1.0 + 0.62 * clamp(lit - 1.0, -0.55, 0.40), sun); shade *= 1.0 - 0.16 * t.r - (0.12 + 0.30 * sun) * clamp(dim, 0.0, 1.0); shade *= (1.0 - 0.36 * near_) * (1.0 - (0.06 + 0.36 * sun) * under);\n"
"  c = mix(c, c * vec3(0.70, 0.67, 0.64), wet * 0.8); c = mix(c, c * vec3(0.84, 0.82, 0.80), 0.55 * t.r);\n"           /* damp sand comes up under a foot */
"  if (sun > 0.3) { ivec2 k = ivec2(floor(p / 9.0)); vec4 r = cell(k, 6u); vec3 v = view * z; c += 0.30 * sun * (1.0 - wet) * step(0.955, r.x) * fine(16.0) * (1.0 - smoothstep(0.10, 0.34, length(p / 9.0 - vec2(k) - 0.5))) * pow(max(sin(r.y * 6.283 + v.x * 0.0061 + v.y * 0.0047), 0.0), 10.0); }\n"
"  o = vec4(c * shade * g.z, much);\n"
"}\n";
static const char *TVS =
"#version 450 core\n"
"uniform vec4 u_tmap, u_print; uniform vec2 u_way; out vec2 f_p;\n"
"void main() { vec2 c = vec2(gl_VertexID == 1 || gl_VertexID == 3 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : -1.0) * (u_print.zw + 24.0);\n"
"  f_p = c; vec2 w = u_print.xy + u_way * c.x + vec2(-u_way.y, u_way.x) * c.y; gl_Position = vec4((w - u_tmap.xy) * u_tmap.zw * 2.0 - 1.0, 0.5, 1.0); }\n";
static const char *TFS =         /* the same feet as in the snow, but shallow, with crumbled edges */
"#version 450 core\n"
"in vec2 f_p; uniform vec4 u_print; uniform int u_kind; uniform float u_seed; out vec4 o;\n" NOISE_GLSL
"float egg(vec2 p, vec2 c, vec2 r) { vec2 q = (p - c) / r; return (length(q) - 1.0) * min(r.x, r.y); }\n"
"void main() {\n"
"  vec2 p = f_p, r = u_print.zw; float d; p += 5.0 * (vec2(bump(f_p / 9.0 + u_seed * 7.0), bump(f_p / 9.0 + u_seed * 7.0 + 40.0)) - 0.5);\n"
"  if (u_kind == 0) { d = min(egg(p, vec2(r.x * 0.30, 0.0), vec2(r.x * 0.70, r.y)), egg(p, vec2(-r.x * 0.62, 0.0), vec2(r.x * 0.38, r.y * 0.80))); d = min(d, egg(p, vec2(-r.x * 0.2, 0.0), vec2(r.x * 0.5, r.y * 0.62))); }\n"
"  else if (u_kind == 1) { d = egg(p, vec2(-r.x * 0.25, 0.0), vec2(r.x * 0.55, r.y * 0.62)); for (int i = 0; i < 4; i++) { float a = (float(i) - 1.5) * 0.52; d = min(d, egg(p, vec2(cos(a), sin(a)) * vec2(r.x * 0.72, r.y * 0.95), vec2(r.x * 0.24, r.y * 0.22))); } }\n"
"  else d = min(egg(p, vec2(0.0, r.y * 0.45), vec2(r.x, r.y * 0.44)), egg(p, vec2(0.0, -r.y * 0.45), vec2(r.x, r.y * 0.44)));\n"
"  float down = (1.0 - smoothstep(-13.0, 2.0, d)) * (u_kind == 0 ? 0.80 + 0.20 * smoothstep(0.1, 0.5, abs(f_p.x + r.x * 0.28) / r.x) : 0.8), rim = smoothstep(0.0, 6.0, d) * (1.0 - smoothstep(5.0, 19.0, d)) * (0.45 + 0.55 * bump(f_p / 13.0 + u_seed * 3.0)) * (0.7 - 0.3 * f_p.x / r.x);\n"
"  o = vec4(down, clamp(rim, 0.0, 1.0), 0.0, 0.0);\n"
"}\n";
/* what takes them away again: the waves at once, rain soon, the wind slowly */
static const char *CFS =
"#version 450 core\n"
"layout(binding=5) uniform sampler2D u_table; uniform vec4 u_pool, u_tmap; uniform float u_much; out vec4 o;\n"
"void main() { vec2 p = u_tmap.xy + gl_FragCoord.xy * u_tmap.zw; float sea = -400.0; vec2 q = (p - u_pool.xy) / u_pool.zw; if (u_pool.z > 0.0 && all(greaterThan(q, vec2(0.0))) && all(lessThan(q, vec2(1.0)))) sea = textureLod(u_table, q, 0.0).g;\n"
"  o = vec4(vec2(u_much + 0.30 * smoothstep(-175.0, -90.0, sea)), 0.0, 0.0); }\n";

/* ------------------------------------------------------------ getting ready */
static GLuint picture(GLenum store, GLenum fmt, int w, int h, const void *p) {
    GLuint t;
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, store, w, h); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (p) gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, GL_FLOAT, p);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
static int init(void) {
    static int done;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "sand"); tprog = glr_program(TVS, TFS, "footprint in the sand"); cprog = glr_program(VS, CFS, "washed away");
    if (!prog || !tprog || !cprog) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &track_fbo); gl.GenFramebuffers(1, &cfbo); done = 1;
    return 1;
}
/* The game keeps him off a whole square around the boxes on the beach, down to the sea: sand that lies there open and free. Only the boxes themselves
 * stand in his way now. In summer they are put away, and the parasols have their own places. */
int beach_free(float x, float z) {
    static const float box[2][4] = { { -5500, -1960, -4600, -900 }, { -4700, -1680, -3660, -900 } }; int i, m = (int)RD32(AREA_MAP);     /* the planks, the crates, and room to pass */
    if (m != 56 && m != 58 && m != 59) return 0;
    if (x < -5620 || x > -3470 || z < -4390 || z > -600) return 0;
    if (x < -3620 && (z < -2020 || z > -780)) return 0;         /* there he can walk anyway */
    for (i = 0; i < 2; i++) if (x > box[i][0] && z > box[i][1] && x < box[i][2] && z < box[i][3]) return 0;
    return 1;
}
/* The game's wall stands high up on the dry sand. The beach goes on, wet, to where the waves come to: he can walk there too, up to
 * the line at which they turn back. y: where he comes from, then the ground; 0 the game's wall stands. */
int beach_shore(float x, float z, float *y) {
    extern float water_out(float, float), water_beach(float, float); static int far_ = 1; float d, g; static float most = -60; if (far_) { far_ = 0; if (getenv("HMBTN_SHORE")) most = (float)atof(getenv("HMBTN_SHORE")); }
    if (RD16(AREA_PLACE) != 44 || x < -3660 || x > 450 || z < -4380 || z > 3180 || (z > 100 && x < -1200)) return 0;        /* the hut and its benches */
    d = water_out(x, z); if (d <= -398 || d > most) return 0;
    g = water_beach(x, z); if (fabsf(g - *y) > 150) return 0;        /* not from the pier */
    *y = g; return 1;
}
int sand_ready(void) { return gpu_gl && port_sand && have && RD16(AREA_PLACE) == 44 && outdoors() && (RD16(SEASON) & 3) != 3 && init(); }

void sand_ground(int w, int h, float x, float z, float step, const float *m) {
    int i, j, a, b, k_, x0 = w, x1 = -1, z0 = h, z1 = -1; float *soft; static u32 day; static float was[4]; u32 now = RD32(SEASON - 2) ^ (u32)RD16(SEASON + 2) << 8;
    have = 0;
    if (!m || !gpu_gl) return;
    soft = (float *)malloc(sizeof(float) * 4 * w * h);
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) {          /* the edge and the painted light change softly from spot to spot */
        const float *q = m + 4 * (j * w + i); float *o = soft + 4 * (j * w + i), s = 0, l = 0, n = 0, k = 0;
        for (b = -2; b <= 2; b++) for (a = -2; a <= 2; a++) if (i + a >= 0 && i + a < w && j + b >= 0 && j + b < h) { const float *e = m + 4 * ((j + b) * w + i + a); if (abs(a) < 2 && abs(b) < 2) { s += e[1]; k++; } if (e[1] > 0 || e[3] > 1.5f) { l += e[2]; n++; } }
        o[0] = q[0]; o[1] = s / k; o[2] = n ? l / n : 1; o[3] = 0; for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) if (i + a >= 0 && i + a < w && j + b >= 0 && j + b < h) { const float *e = m + 4 * ((j + b) * w + i + a); if (e[1] > 0 || e[3] > 0) o[3] += 1 / k; } if (q[3] <= 0 && q[1] > 0) o[3] = 0;
        if (q[1] > 0) { if (i < x0) x0 = i; if (i > x1) x1 = i; if (j < z0) z0 = j; if (j > z1) z1 = j; }
    }
    if (x1 < 0) { free(soft); return; }
    for (k_ = 0; k_ < 4; k_++) {         /* beyond the last sand it goes on in the map, so that its border is not lost */
        float *was_ = (float *)malloc(sizeof(float) * 4 * w * h); memcpy(was_, soft, sizeof(float) * 4 * w * h);
        for (j = 1; j < h - 1; j++) for (i = 1; i < w - 1; i++) if (was_[4 * (j * w + i)] > 1e5f) { float s = 0, l = 0; int n = 0; for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) { const float *e = was_ + 4 * ((j + b) * w + i + a); if (e[0] < 1e5f && (e[1] > 0.5f || (k_ == 0 && m[4 * ((j + b) * w + i + a) + 1] > 0))) { s += e[0]; l += e[2]; n++; } } if (n) { float *o = soft + 4 * (j * w + i); o[0] = s / n; o[1] = 1; o[2] = l / n; o[3] = 0; } }
        free(was_);
    }
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) if (m[4 * (j * w + i)] < 1e5f && m[4 * (j * w + i) + 1] > 0) {       /* only empty places around it: it stays full up to its border */
        int empty = 0, other = 0; for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) if (i + a >= 0 && i + a < w && j + b >= 0 && j + b < h) { const float *e = m + 4 * ((j + b) * w + i + a); if (e[0] > 1e5f) empty = 1; else if (e[1] <= 0) other = 1; }
        if (empty && !other) soft[4 * (j * w + i) + 1] = 1;
    }
    free(map); map = soft; W = w; H = h; lox = x; loz = z; STEP = step; have = 1;
    if (t_map) gl.DeleteTextures(1, &t_map);
    t_map = picture(GL_RGBA32F, GL_RGBA, W, H, map);
    if (!init()) return;
    box[0] = x + (x0 - 2) * step; box[1] = z + (z0 - 2) * step; box[2] = (x1 - x0 + 5) * step; box[3] = (z1 - z0 + 5) * step;
    if (!t_track || memcmp(was, box, sizeof box) || day != now) {
        static const float zero[4]; memcpy(was, box, sizeof box); day = now; TW = (int)(box[2] / FINE); TH = (int)(box[3] / FINE); if (TW > 8192) TW = 8192; if (TH > 8192) TH = 8192;
        if (t_track) gl.DeleteTextures(1, &t_track);
        t_track = picture(GL_RG8, GL_RG, TW, TH, 0); gl.BindFramebuffer(GL_FRAMEBUFFER, track_fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_track, 0); gl.Disable(GL_SCISSOR_TEST); gl.ClearBufferfv(GL_COLOR, 0, zero);
    }
    rt_log("sand: %.0f %.0f, %.0f x %.0f, prints %d x %d\n", box[0], box[1], box[2], box[3], TW, TH);
}
int sand_at(float x, float z) { int r_ = rope_under(x, z); if (r_) return r_ == 1; int i = (int)floorf((x - lox) / STEP), j = (int)floorf((z - loz) / STEP); return have && i >= 0 && i < W && j >= 0 && j < H && map[4 * (j * W + i) + 1] > 0.6f; }

/* ------------------------------------------------------------ footprints */
typedef struct { float x, z, dx, dz, len, wide; int kind; } print_t;
static print_t todo[256]; static int ntodo;
void sand_press(float x, float z, float dx, float dz, float len, float wide, int kind) { if (ntodo < 256 && sand_at(x, z)) todo[ntodo++] = (print_t){ x, z, dx, dz, len, wide, kind }; }

static void prints(void) {
    static int strip; static u32 last; int i, rows = TH / 64 + 1, turns = (int)(vblank_count - last), rain = RD16(0x8007AD00u) == 1 || RD16(0x8007AD00u) == 3;
    gl.BindFramebuffer(GL_FRAMEBUFFER, track_fbo); gl.Viewport(0, 0, TW, TH); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindVertexArray(vao);
    if (turns < 0 || turns > 80000) turns = 80000;
    if (turns) {
        float a = (rain ? 8.01f : 1.01f) / 255;
        gl.Enable(GL_SCISSOR_TEST); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE); gl.UseProgram(cprog); water_bay(cprog);
        gl.Uniform4f(gl.GetUniformLocation(cprog, "u_tmap"), box[0], box[1], box[2] / TW, box[3] / TH);
        if (turns > 128) { gl.Uniform1f(gl.GetUniformLocation(cprog, "u_much"), fminf(a * (turns / 128), 1)); gl.Scissor(0, 0, TW, TH); gl.DrawArrays(GL_TRIANGLES, 0, 3); turns %= 128; }
        gl.Uniform1f(gl.GetUniformLocation(cprog, "u_much"), a);
        for (i = 0; i < (turns + 1) / 2; i++) { gl.Scissor(0, strip * rows, TW, rows); gl.DrawArrays(GL_TRIANGLES, 0, 3); strip = (strip + 1) % 64; }
        gl.Disable(GL_SCISSOR_TEST);
    }
    last = vblank_count;
    if (ntodo) {
        gl.BlendEquationSeparate(GL_MAX, GL_MAX); gl.UseProgram(tprog); gl.Uniform4f(gl.GetUniformLocation(tprog, "u_tmap"), box[0], box[1], 1 / box[2], 1 / box[3]);
        for (i = 0; i < ntodo; i++) {
            const print_t *p = &todo[i]; float l = hypotf(p->dx, p->dz); if (l < 1e-4f) continue;
            gl.Uniform4f(gl.GetUniformLocation(tprog, "u_print"), p->x, p->z, p->len, p->wide); gl.Uniform2f(gl.GetUniformLocation(tprog, "u_way"), p->dx / l, p->dz / l);
            gl.Uniform1i(gl.GetUniformLocation(tprog, "u_kind"), p->kind); gl.Uniform1f(gl.GetUniformLocation(tprog, "u_seed"), fmodf(fabsf(p->x * 0.37f + p->z * 0.21f), 6.28f));
            gl.DrawArrays(GL_TRIANGLES, 0, 6);
        }
        ntodo = 0; gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    }
    gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.Disable(GL_BLEND); gl.DepthMask(1);
}

void sand_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int wt = RD16(0x8007AD00u);
    if (!t_track) return;
    walkers(v); prints();
    if (w != cw || h != ch) {
        if (t_dep) { gl.DeleteTextures(1, &t_dep); gl.DeleteTextures(1, &t_col); }
        t_dep = picture(GL_DEPTH_COMPONENT32F, GL_RED, w, h, 0); t_col = picture(GL_RGBA8, GL_RGBA, w, h, 0); gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0);
        cw = w; ch = h;
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.Disable(GL_SCISSOR_TEST); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); gl.UseProgram(prog); water_bay(prog); rope_sand(prog);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_back"), 1, 0, v->back); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_day"), sunny ? sun_power : 1, wt ? 1.0f : 0.0f, (vblank_count % 1000000) / 60.0f, 11.6f / v->s); gl.Uniform2f(gl.GetUniformLocation(prog, "u_blow"), 0.86f, 0.51f);
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_map"), lox, loz, 1 / (W * STEP), 1 / (H * STEP)); gl.Uniform4f(gl.GetUniformLocation(prog, "u_tmap"), box[0], box[1], 1 / box[2], 1 / box[3]);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE6); gl.BindTexture(GL_TEXTURE_2D, t_map); gl.ActiveTexture(GL_TEXTURE7); gl.BindTexture(GL_TEXTURE_2D, t_track); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_BLEND); gl.DepthMask(1);
}
void sand_shape(GLuint p) {
    int on = sand_ready();
    gl.Uniform4f(gl.GetUniformLocation(p, "u_sand"), lox, loz, on ? 1 / (W * STEP) : 0, on ? 1 / (H * STEP) : 0);
    if (on) { gl.ActiveTexture(GL_TEXTURE6); gl.BindTexture(GL_TEXTURE_2D, t_map); gl.ActiveTexture(GL_TEXTURE0); }
}
