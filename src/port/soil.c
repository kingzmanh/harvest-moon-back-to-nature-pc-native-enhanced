/* The hoed soil. The game paints a flat picture of furrows on a square that he has
 * hoed, a darker one when it is watered and one with four pale dots when it is sown.
 * Here the same squares, with the same three furrows and the same strip of bare
 * ground between them, are loose earth: ridges, clods and small stones that have a
 * height, hide each other and throw shadows. Watered earth is dark and shines, for a
 * moment water stands in the furrows, then it sinks in and the shine goes during the
 * day; it stays darker than dry earth as long as the game says it is wet. What stands
 * where is read from the game's own field. In winter the game shows none of it. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "soil.h"

int port_soil = 1;
#define SEASON 0x80070CF2u
#define HOUR   0x80070CF8u
#define FIELD  0x80071DFCu          /* 25 rows of 45 squares, 8 bytes each: what is on it, the ground under it, how far it has grown */
#define GLASS  0x80074124u          /* the greenhouse: 7 rows of 7 */
#define ROWS 25
#define COLS 45
#define SOIL 0x167                  /* bare; + 1 hoed, + 2 watered, + 3 sown, + 4 sown and watered */
#define WET_TIME 0.40f              /* seconds from the first spots to a square that is wet all over */
#define FINE 1024                   /* the clods: a picture of 800 x 800 of the world's units */
void o11_800d759c_orig(void); void o11_8011e1e8_orig(void); void o11_800d78d0(void); void o11_8011e45c(void);

typedef struct { u8 kind; float hoed, wet; int since; u32 day; } square_t;      /* since: the minute of the day when it was watered */
static square_t square[2][ROWS * COLS]; static int was_place = -1; static u32 before;
static GLuint prog, fprog, vao, cfbo, t_col, t_dep, t_cells, t_fine; static int cw, ch;

static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
#define NOISE_GLSL \
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n" \
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n" \
"vec4 cell(ivec2 n, uint s) { return rnd(uint(n.x + 20000) * 7919u + uint(n.y + 20000) * 104729u + s * 15485863u); }\n"
/* made once: r how high, g light or dark, b a stone; it goes on at its borders */
static const char *FFS =
"#version 450 core\nout vec4 o;\n" NOISE_GLSL
"vec4 at(ivec2 n, int k, uint s) { return cell(ivec2((n.x % k + k) % k, (n.y % k + k) % k), s); }\n"
"float soft(vec2 p, int k, uint s) { vec2 q = p * float(k); ivec2 i = ivec2(floor(q)); vec2 f = fract(q); f = f * f * (3.0 - 2.0 * f); return mix(mix(at(i, k, s).x, at(i + ivec2(1, 0), k, s).x, f.x), mix(at(i + ivec2(0, 1), k, s).x, at(i + ivec2(1, 1), k, s).x, f.x), f.y); }\n"
/* lumps of many sizes; each has its own tone and corners */
"vec3 lumps(vec2 p, int k, uint s, float much) { vec2 q = p * float(k); ivec2 i = ivec2(floor(q)); vec3 best = vec3(0.0, 0.5, 0.0); for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) { ivec2 n = i + ivec2(a, b); vec4 r = at(n, k, s), e = at(n, k, s + 50u); if (e.x > much) continue;\n"
"  vec2 m = q - vec2(n) - 0.15 - 0.7 * r.xy; float t = e.y * 6.283; m = vec2(m.x * cos(t) + m.y * sin(t), m.y * cos(t) - m.x * sin(t)); m.y *= 1.0 + 0.55 * e.z; float an = atan(m.y, m.x), l = length(m) / (mix(0.26, 0.62, r.z) * (1.0 + 0.13 * cos(an * 3.0 + e.w * 6.0) + 0.09 * cos(an * 5.0 + e.y * 9.0)));\n"
"  float up = l < 1.0 ? pow(1.0 - l * l, 0.62) * mix(0.55, 1.0, r.z) : 0.0; if (up > best.x) best = vec3(up, r.w, e.w); } return best; }\n"
"void main() {\n"
"  vec2 p = gl_FragCoord.xy / 1024.0; vec2 bend = 0.0061 * (vec2(soft(p, 40, 21u), soft(p, 40, 22u)) - 0.5); vec3 A = lumps(p + bend, 21, 1u, 0.62), B = lumps(p + bend, 47, 2u, 0.75), C = lumps(p + bend * 0.5, 103, 3u, 0.8);\n"
"  float s = 0.5 * soft(p, 26, 11u) + 0.3 * soft(p, 61, 12u) + 0.2 * soft(p, 140, 13u), g = soft(p, 300, 14u);\n"
"  float high = 0.20 * s + 0.05 * g, tone = 0.55 * soft(p, 13, 15u) + 0.45 * g; float a = 0.62 * A.x, b = 0.36 * B.x, c = 0.17 * C.x; if (a > 0.0) tone = mix(tone, A.y, 0.6); if (b > a) tone = mix(tone, B.y, 0.7); if (c > max(a, b)) tone = mix(tone, C.y, 0.6);\n"
"  float stone = (B.z > 0.972 && b > a && b > 0.0) || (C.z > 0.98 && c > max(a, b) && c > 0.0) ? 1.0 : 0.0;\n"
"  o = vec4(clamp(high + max(a, max(b, c)) + 0.25 * min(a, b), 0.0, 1.0), tone, stone, 1.0);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; layout(binding=5) uniform sampler2D u_cells; layout(binding=6) uniform sampler2D u_fine;\n"
"uniform mat3 u_back; uniform vec3 u_t, u_p, u_org, u_sunny, u_eye; uniform vec4 u_grid, u_day; uniform float u_side, u_light; out vec4 o;\n"     /* u_grid: the corner of the first square, how many; u_day: sunlight, clouds, size of a dot, indoors */
NOISE_GLSL
"const float TOP = 25.0, LOW = -9.0;\n"
"vec4 q_; vec2 off; ivec2 at_;\n"
/* the square at this place: how much hoed, wet, shine, seeds; off: which part of the picture of clods is its own */
"bool look(vec2 p) { ivec2 n = ivec2(floor(vec2(p.x - u_grid.x, u_grid.y - p.y) / u_side)); if (n.x < 0 || n.y < 0 || n.x >= int(u_grid.z) || n.y >= int(u_grid.w)) return false; at_ = n; q_ = texelFetch(u_cells, n, 0); off = cell(n, 5u).xy; return q_.x > 0.0; }\n"
"vec2 local(vec2 p) { return vec2(p.x - u_grid.x, u_grid.y - p.y) - (vec2(at_) + 0.5) * u_side; }\n"
"vec4 fine(vec2 p, float lod) { return textureLod(u_fine, p / 800.0 + off, lod); }\n"
"float lod_;\n"
"float edge(vec2 m, vec4 f, vec4 g) { vec2 b = abs(m) - vec2(181.0 - 26.0, 181.0 - 26.0); float d = length(max(b, 0.0)) + min(max(b.x, b.y), 0.0) - 26.0; return d + 34.0 * (g.x - 0.35) + 24.0 * (0.28 - f.x) + 200.0 * (1.0 - q_.x); }\n"       /* < 0: inside. It begins in the middle of the square when he hoes */
"float high(vec2 p) {\n"
"  if (!look(p)) return 0.0; vec2 m = local(p); vec4 f = fine(p, lod_), g = fine(p * 0.37 + 90.0, 4.0); float d = edge(m, f, g); if (d > 0.0) return 0.0;\n"
"  float x = m.x + 46.0 * (g.x - 0.35) + 9.2 * sin(m.y * 0.021 + off.x * 40.0), ridge = 0.5 - 0.5 * cos(x * 0.05478); ridge = ridge * ridge * (1.0 - ridge) + ridge * ridge; float side = smoothstep(0.0, -24.0, d);\n"
"  return side * (mix(-8.0, 9.0, ridge) * (0.85 + 0.45 * g.y) + (0.55 + 0.45 * ridge) * mix(17.0, 13.0, q_.y) * f.x * mix(1.0, 0.8, smoothstep(0.0, 1.0, abs(m.y) / 190.0)));\n"
"}\n"
/* the drops from the can: 25 dark spots, each comes at a moment of its own, grows into the earth around it and meets the others; t: 0 .. 1 */
"float drops(vec2 m, float t, float rough) { float w = 0.0; ivec2 i = ivec2(floor((m + 181.0) / 72.4)); for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) { ivec2 n = i + ivec2(a, b); if (n.x < 0 || n.y < 0 || n.x > 4 || n.y > 4) continue; vec4 r = cell(at_ * 5 + n, 41u); float s = 0.45 * r.z; if (t <= s) continue;\n"
"  float g = (t - s) / (1.0 - s), R = mix(17.0 + 12.0 * r.w, 92.0, g * g); w = max(w, smoothstep(R + 5.0, R - 5.0, length(m + 181.0 - (vec2(n) + 0.16 + 0.68 * r.xy) * 72.4) + rough)); } return w; }\n"
"float seeds(vec2 m, out float way, out float who) { float best = -9.0; way = 0.0; who = 0.0; for (int k = 0; k < 4; k++) { vec4 r = cell(at_ * 4 + ivec2(k, 0), 31u); vec2 c = vec2(k < 2 ? -64.0 : 50.0, (k & 1) == 0 ? -84.0 : 84.0) + 26.0 * (r.xy - 0.5); if (length(m - c) > 40.0) continue;\n"
"  for (int i = 0; i < 7; i++) { vec4 e = cell(at_ * 4 + ivec2(k, i), 32u); vec2 u = m - c - 40.0 * (e.xy - 0.5) - vec2(float(i % 2) * 7.0 - 3.5, float(i / 2) * 7.0 - 7.0); float t = e.z * 6.283; u = vec2(u.x * cos(t) + u.y * sin(t), u.y * cos(t) - u.x * sin(t)) / vec2(10.5, 7.4); float l = 1.0 - dot(u, u); if (l > best) { best = l; way = t; who = e.w; } } } return best; }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float d = texelFetch(u_depth, px, 0).r; if (d <= 0.0) discard;\n"
"  vec2 s = (vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy; float z = 4.0 / d; vec3 view = u_back * vec3(s / u_p.z, 1.0), w = view * z - u_back * u_t; if (abs(w.y) > 24.0 || view.y < 1e-3) discard;\n"
"  vec2 run = -view.xz / view.y; w.xz += view.xz / view.y * -w.y; if (!look(w.xz) && !look(w.xz + run * TOP) && !look(w.xz + run * TOP * 0.5)) discard;\n"
"  float dot_ = u_day.z; lod_ = max(0.0, log2(dot_ * 1.28)); \n"
"  float a = TOP, b = LOW, ha = 0.0, hb = 0.0; int i; float step_ = (TOP - LOW) / 18.0; for (i = 0; i < 18; i++) { b = a - step_; if (high(w.xz + run * b) >= b) break; a = b; }\n"
"  for (i = 0; i < 4; i++) { float c = 0.5 * (a + b); if (high(w.xz + run * c) >= c) b = c; else a = c; }\n"
"  vec2 p = w.xz + run * b; if (!look(p)) discard; vec2 m = local(p); vec4 f = fine(p, lod_), g = fine(p * 0.37 + 90.0, 4.0), wide = fine(p, 5.0); float in_ = edge(m, f, g), much = smoothstep(2.0, -9.0, in_); if (much <= 0.0) discard;\n"
"  float e = max(1.6, dot_ * 0.7), h0 = high(p); vec3 n = normalize(vec3(high(p + vec2(e, 0.0)) - h0, -e, high(p + vec2(0.0, e)) - h0)); look(p);\n"
"  float wet = q_.y >= 1.0 ? 1.0 : q_.y <= 0.0 ? 0.0 : drops(m, q_.y, 20.0 * (f.x - 0.30) + 26.0 * (wide.x - 0.35)), gloss = q_.z * wet;\n"      /* spots that grow and join */
"  vec3 L = normalize(u_sunny), E = normalize(-view); float flat_ = max(-L.y, 0.50), sun = u_day.x * (1.0 - 0.75 * u_day.y), mild = clamp(-L.y / 0.75, 0.30, 1.0);\n"
"  float dim = 0.0; { vec2 way = L.xz / max(-L.y, 0.30); for (i = 1; i <= 7; i++) { float t = float(i) * 3.4; dim = max(dim, (high(p + way * t) - h0 - t) / (2.0 + 0.9 * float(i))); } look(p); dim = clamp(dim, 0.0, 1.0); }\n"
/* colour: dry crumbs on top, damp earth in the furrows; wet earth is darker and redder */
"  float rim = smoothstep(-34.0, -4.0, in_), up = max(smoothstep(-7.0, 17.0, h0), 0.62 * rim), tone = 0.80 + 0.40 * f.y; vec3 dry = mix(vec3(0.510, 0.385, 0.190), vec3(0.795, 0.645, 0.350), up) * tone, damp = mix(vec3(0.445, 0.340, 0.195), vec3(0.700, 0.545, 0.330), up) * mix(1.0, tone, 0.8), c = mix(dry, damp, wet);\n"
"  if (f.z > 0.35) c = mix(c, mix(vec3(0.60, 0.545, 0.45), vec3(0.45, 0.42, 0.385), wet) * (0.85 + 0.3 * f.y), smoothstep(0.35, 0.6, f.z));\n"
"  c *= mix(0.90, 0.80, mild) + 0.22 * smoothstep(-0.10, 0.22, f.x - wide.x + 0.05);\n"                 /* less light between the clods */
"  if (q_.w > 0.0) { float way, who, l = seeds(m, way, who); if (l > 0.0) { float r = sqrt(clamp(l, 0.0, 1.0)); c = mix(c * 0.6, mix(vec3(0.90, 0.82, 0.55), vec3(0.78, 0.66, 0.38), who) * (0.68 + 0.36 * r) * mix(1.0, 0.78, wet), smoothstep(0.0, 0.22, l)); n = normalize(mix(vec3(0.0, -1.0, 0.0), n, 0.4)); dim *= 0.4; } else c *= 1.0 - 0.45 * smoothstep(-1.3, 0.0, l); }\n"
"  float film = smoothstep(0.62, 1.0, gloss) * smoothstep(-3.0, -6.0, h0) * smoothstep(-6.0, -30.0, in_);\n"                 /* water stands in the furrows for a while */
"  n = normalize(mix(n, vec3(0.0, -1.0, 0.0), film));\n"
"  float lit = dot(n, L) / flat_, shade = mix(0.94 + 0.34 * clamp(lit - 1.0, -0.9, 0.7), 1.0 + mild * 0.50 * clamp(lit - 1.0, -0.72, 0.60), sun); shade *= 1.0 - (0.10 + 0.24 * sun * mild) * dim;\n"
"  vec3 was = texelFetch(u_color, px, 0).rgb; float bright = mix(1.0, clamp(dot(was, vec3(0.3333)) / 0.60, 0.4, 1.3), u_day.w > 0.5 ? 0.0 : 0.35); c *= shade * bright;\n"
"  float fres = pow(1.0 - clamp(dot(n, E), 0.0, 1.0), 3.0), spec = pow(max(dot(n, normalize(L + E)), 0.0), mix(22.0, 90.0, film)) * (1.0 - dim);\n"
"  vec3 sky = mix(vec3(0.62, 0.74, 0.90), vec3(0.70, 0.73, 0.77), u_day.y) * (u_day.w > 0.5 ? 0.6 : 1.0); c *= 1.0 - 0.20 * gloss; c = mix(c, c * 0.74 + sky * 0.13 * u_light, film); c += u_light * gloss * (sky * (0.07 * fres + 0.02 * f.x) + (0.08 + 0.34 * sun) * spec * vec3(1.0, 0.96, 0.86));\n"
"  o = vec4(clamp(c, 0.0, 1.0), much);\n"
"}\n";

static GLuint picture(GLenum store, GLenum fmt, int w, int h, int near_) {
    GLuint t; GLenum f = near_ ? GL_NEAREST : GL_LINEAR; (void)fmt;
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, store, w, h);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
static int init(void) {
    static int done;
    if (done) return done > 0;
    done = -1; Uint32 t0 = SDL_GetTicks(); prog = glr_program(VS, FS, "soil"); Uint32 t1 = SDL_GetTicks(); fprog = glr_program(VS, FFS, "clods"); rt_log("soil: %u ms, %u ms\n", t1 - t0, SDL_GetTicks() - t1); if (!prog || !fprog) return 0;
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &cfbo); t_cells = picture(GL_RGBA32F, GL_RGBA, COLS, ROWS, 1); done = 1; return 1;
}
static void clods(void) {
    gl.GenTextures(1, &t_fine); gl.BindTexture(GL_TEXTURE_2D, t_fine); gl.TexStorage2D(GL_TEXTURE_2D, 11, GL_RGBA8, FINE, FINE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_fine, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0); gl.Viewport(0, 0, FINE, FINE); gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_DEPTH_TEST); gl.Disable(GL_BLEND);
    gl.UseProgram(fprog); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.GenerateMipmap(GL_TEXTURE_2D); cw = ch = 0;
}
static int glasshouse(void) { return RD16(AREA_PLACE) == 6; }
static int takes(void) { return gpu_gl && port_soil && (glasshouse() || (RD16(SEASON) & 3) != 3) && init(); }
int soil_ready(void) { return takes() && in_play() && (glasshouse() || on_farm()); }

/* the game goes on to think that the square is painted; only the ground is bare */
OVL_HOOK(11, 800d759c, field_cell_retexture)      { if ((s16)A2 >= 1 && (s16)A2 <= 4 && takes()) A2 = 0; o11_800d759c_orig(); }
OVL_HOOK(11, 8011e1e8, greenhouse_retexture_quad) { if ((s16)A2 >= 1 && (s16)A2 <= 4 && takes()) A2 = 0; o11_8011e1e8_orig(); }
void soil_again(void) { cpu_t keep = cpu; if (glasshouse()) o11_8011e45c(); else if (on_farm()) o11_800d78d0(); cpu = keep; }
void soil_tick(void) {              /* it was switched on or off: paint them all again */
    static int was = -1; int now = gpu_gl && port_soil; cpu_t keep;
    { static int flip = -1; if (flip < 0) flip = getenv("HMBTN_SOILFLIP") ? atoi(getenv("HMBTN_SOILFLIP")) : 0; if (flip && vblank_count / 200 % 2 == 1 != (port_soil == 0) && vblank_count > (u32)flip) { port_soil = !port_soil; now = gpu_gl && port_soil; } }      /* tests: off and on every 200 blanks */
    if (was < 0) was = now;
    if (was == now || !in_play()) return;
    keep = cpu; if (glasshouse()) o11_8011e45c(); else if (on_farm()) o11_800d78d0(); else { was = now; return; }
    cpu = keep; was = now;
}

void soil_where(GLuint p) {          /* also when the squares themselves are the game's own */
    static u8 was[ROWS * COLS], now[ROWS * COLS]; static GLuint t; int i, n = 0;
    if (on_farm() && (RD16(SEASON) & 3) != 3) for (i = 0; i < ROWS * COLS; i++) { int g = RD16(FIELD + (u32)i * 8 + 2) - SOIL; n += now[i] = g >= 1 && g <= 4 ? 255 : 0; }
    gl.Uniform4f(gl.GetUniformLocation(p, "u_hoed"), -4372, 1586, n ? COLS : 0, ROWS); if (!n) return;
    gl.ActiveTexture(GL_TEXTURE0 + 13); if (!t) { t = picture(GL_R8, GL_RED, COLS, ROWS, 1); memset(was, 1, sizeof was); }
    gl.BindTexture(GL_TEXTURE_2D, t); if (memcmp(was, now, sizeof was)) { memcpy(was, now, sizeof was); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, COLS, ROWS, GL_RED, GL_UNSIGNED_BYTE, now); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); }
    gl.ActiveTexture(GL_TEXTURE0);
}
static int step(float (*q)[4]) {        /* what the game says of every square; how many are hoed */
    int house = glasshouse(), rows = house ? 7 : ROWS, cols = house ? 7 : COLS, i, n = 0, minute = RD16(HOUR) * 60 + RD16(HOUR + 2), w = RD16(0x8007AD00u), rain = !house && (w == 1 || w == 3); u32 day = RD32(SEASON - 2) ^ (u32)RD16(SEASON + 2) << 8, d = vblank_count - before;
    int snap = was_place != house || d > 40; float t = (d > 4 ? 4 : d) / 60.0f; was_place = house; before = vblank_count;
    for (i = 0; i < rows * cols; i++) {
        u32 a = (house ? GLASS : FIELD) + (u32)i * 8; int code = RD16(a), g = RD16(a + 2) - SOIL, k = g >= 1 && g <= 4 && code != 0x177 ? g : 0; square_t *s = &square[house][i]; float hoed = k ? 1 : 0, wet = k == 2 || k == 4 ? 1 : 0, shine;
        if (wet > 0 && (s->kind != 2 && s->kind != 4)) { s->since = snap ? (s->day == day ? minute : 360) : minute; s->day = day; }
        if (wet > 0 && s->day != day) { s->day = day; s->since = minute < 360 ? minute : 360; }
        s->kind = (u8)k; if (snap) { s->hoed = hoed; s->wet = wet; }
        s->hoed = hoed > 0 ? fminf(1, s->hoed + t / 0.30f) : 0; s->wet = wet > 0 ? fminf(1, fmaxf(s->wet, 0.14f) + t / WET_TIME) : fmaxf(0, s->wet - t / 2);
        shine = rain ? 1 : expf(-(float)(minute >= s->since ? minute - s->since : minute + 1440 - s->since) / 110.0f);      /* two hours, and most of the shine is gone */
        q[i][0] = s->hoed; q[i][1] = s->wet < 1 ? s->wet : 0.80f + 0.20f * shine; q[i][2] = shine; q[i][3] = k >= 3 && (code >= SOIL || RD8(a + 4) < 2) ? 1.0f : 0.0f; if (s->wet >= 1) q[i][1] = 1; n += k != 0;
    }
    return n;
}
void soil_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; static float cells[ROWS * COLS][4]; int wt = RD16(0x8007AD00u), house = glasshouse();
    if (!step(cells)) return;
    if (!t_fine) clods();
    if (w != cw || h != ch) {
        if (t_dep) { gl.DeleteTextures(1, &t_dep); gl.DeleteTextures(1, &t_col); }
        t_dep = picture(GL_DEPTH_COMPONENT32F, GL_RED, w, h, 1); t_col = picture(GL_RGBA8, GL_RGBA, w, h, 1); gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); cw = w; ch = h;
    }
    gl.BindTexture(GL_TEXTURE_2D, t_cells); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, house ? 7 : COLS, house ? 7 : ROWS, GL_RGBA, GL_FLOAT, cells);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.Disable(GL_SCISSOR_TEST); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); gl.UseProgram(prog);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_back"), 1, 0, v->back); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_day"), house ? 0.55f : sunny ? sun_power : 1, wt && !house ? 1.0f : 0.0f, 11.6f / v->s, house ? 1.0f : 0.0f); { float hour = RD16(HOUR) + RD16(HOUR + 2) / 60.0f, lit = fminf(1, fmaxf(0.25f, fminf((hour - 4.5f) / 2, (20.0f - hour) / 2.5f))); gl.Uniform1f(gl.GetUniformLocation(prog, "u_light"), house ? 0.7f : lit); } gl.Uniform4f(gl.GetUniformLocation(prog, "u_grid"), house ? -1600.0f : -4372.0f, house ? 1200.0f : 1586.0f, house ? 7.0f : COLS, house ? 7.0f : ROWS); gl.Uniform1f(gl.GetUniformLocation(prog, "u_side"), 400.0f);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_cells); gl.ActiveTexture(GL_TEXTURE6); gl.BindTexture(GL_TEXTURE_2D, t_fine); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_BLEND); gl.DepthMask(1);
}
