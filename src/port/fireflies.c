/* Fireflies. On clear summer nights they come out along the river, the pond, the
 * lake and the spring, from half past seven on, most of them until about eleven. Each
 * has a place on the bank or over the water that is its own for the night; it drifts
 * about there, sinks into the grass for a while and climbs again. Like the real ones
 * at a clean stream they flash nearly together, and the flash runs along the bank like
 * a wave. A flash lights the grass and the ground around it and is mirrored in the
 * water. Whoever walks into them scatters them; those in the grass fly up. In a gust
 * they stay down, and under a bright moon there are fewer. */
#include <math.h>
#include "amount.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "fireflies.h"
#include "water.h"
#include "wind.h"
#include "sun.h"
#include "moon.h"
#include "lights.h"
#include "mirror.h"

int port_fireflies = 1;
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define PI 3.14159265f
#define DT (1 / 60.0f)
#define MOST 1500
#define BAND 760.0f                 /* so far from the water they go */
#define FEW  0.30f                  /* he found 1.0 far too many */
#define BEAT 3.6f                   /* seconds from flash to flash */

static u32 seed = 0x2545F491;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

/* ------------------------------------------------------------ the land along the water */
static struct { int w, h, fresh; float x, z, step, *y; u8 *ok; } land;       /* ok: 0 not here, 1 the bank, 2 grass, 3 water */
void fireflies_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall) {
    int i; free(land.y); free(land.ok); land.w = w; land.h = h; land.x = x; land.z = z; land.step = step; land.fresh = 1;
    land.y = malloc(sizeof(float) * w * h); land.ok = malloc((size_t)w * h); if (!land.y || !land.ok) { land.w = land.h = 0; return; }
    memcpy(land.y, height, sizeof(float) * w * h);
    for (i = 0; i < w * h; i++) land.ok[i] = !kind[i * 4 + 3] || wall[i] ? 0 : kind[i * 4 + 2] ? 2 : 1;
}
static int cell(float x, float z) { int i = (int)floorf((x - land.x) / land.step), j = (int)floorf((z - land.z) / land.step); return land.w && i >= 0 && j >= 0 && i < land.w && j < land.h ? j * land.w + i : -1; }

/* ------------------------------------------------------------ their life */
typedef struct { float home[2], p[3], v[3], base, own, wait, turn, fear, glow, phase; int sits; } fly_t;
static fly_t fly[MOST]; static int nfly, nout; static float out[MOST][4], clock_, many;
MIRROR_WALKERS
#define hero men__[who__]

static float lump(float x, float z) {        /* 0..1: where more of them like to be */
    int i = (int)floorf(x), j = (int)floorf(z), k; float f = x - i, g = z - j, q[4]; f = f * f * (3 - 2 * f); g = g * g * (3 - 2 * g);
    for (k = 0; k < 4; k++) { u32 h = (u32)(i + (k & 1)) * 374761393u + (u32)(j + (k >> 1)) * 668265263u; h = (h ^ h >> 13) * 1274126177u; q[k] = ((h ^ h >> 16) & 0xFFFF) / 65535.0f; }
    return (q[0] * (1 - f) + q[1] * f) * (1 - g) + (q[2] * (1 - f) + q[3] * f) * g;
}
static void settle(int night) {      /* the area came up, or another night: who lives where */
    int n = land.w * land.h, i, k, c, head = 0, tail = 0, wet = 0, *line; float *far_, level; static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
    nfly = 0; land.fresh = 0; if (n <= 0) return;
    line = malloc(sizeof(int) * n); far_ = malloc(sizeof(float) * n); if (!line || !far_) { free(line); free(far_); return; }
    seed = 0x2545F491u ^ (u32)night * 2654435761u ^ (u32)RD32(AREA_MAP) * 40503u; if (getenv("HMBTN_SEED")) seed ^= (u32)atoi(getenv("HMBTN_SEED")) * 7919u; if (!seed) seed = 1;
    for (i = 0; i < n; i++) {
        far_[i] = 1e9f; if (land.ok[i] == 3) land.ok[i] = 1;
        if (water_wet(land.x + (i % land.w + 0.5f) * land.step, land.z + (i / land.w + 0.5f) * land.step, &level)) { land.ok[i] = 3; land.y[i] = level; far_[i] = 0; line[tail++] = i; wet++; }
    }
    while (head < tail) {       /* from the water up the bank, not onto the roofs */
        c = line[head++]; if (far_[c] > BAND) continue;
        for (k = 0; k < 4; k++) {
            int a = c % land.w + DX[k], b = c / land.w + DZ[k], q = b * land.w + a; if (a < 0 || b < 0 || a >= land.w || b >= land.h || far_[q] < 1e8f || !land.ok[q]) continue;
            if (fabsf(land.y[q] - land.y[c]) > (land.ok[c] == 3 ? 330 : 45)) continue;
            far_[q] = far_[c] + land.step; line[tail++] = q;
        }
    }
    for (i = tail - 1; i > 0; i--) { k = (int)(rnd() * (i + 1)); c = line[i]; line[i] = line[k]; line[k] = c; }
    for (i = 0; i < tail && nfly < MOST; i++) {
        float x, z, d = far_[line[i]], like; fly_t *f = &fly[nfly]; c = line[i]; x = land.x + (c % land.w + rnd()) * land.step; z = land.z + (c / land.w + rnd()) * land.step;
        like = smooth(0.30f, 0.75f, lump(x / 900 + night * 3.7f, z / 900)); like = 0.16f + 0.62f * like;
        if (land.ok[c] == 3) { int near_ = 0; for (k = 0; k < 8; k++) { int q = cell(x + cosf(k * PI / 4) * 330, z + sinf(k * PI / 4) * 330); near_ |= q >= 0 && land.ok[q] && land.ok[q] != 3; } like *= near_ ? 0.34f : 0.03f; }        /* not far out on the lake */
        else like *= (1 - 0.75f * d / BAND) * (land.ok[c] == 2 ? 1 : 0.45f);
        if (rnd() > FEW * AMT(FIREFLIES) * like * land.step * land.step / (120.0f * 120.0f)) continue;
        memset(f, 0, sizeof *f); f->home[0] = f->p[0] = x; f->home[1] = f->p[2] = z; f->base = land.y[c]; f->own = rnd(); f->phase = among(-0.05f, 0.05f) + (rnd() < 0.22f ? among(-0.35f, 0.35f) : 0); f->turn = among(0, 2 * PI);
        f->sits = land.ok[c] != 3 && rnd() < 0.3f; f->wait = among(2, 14); f->p[1] = f->base - (f->sits ? 34 : among(60, 240)); nfly++;
    }
    /* the first ones to come out stand anywhere in the row, not all in one corner */
    for (i = 0; i < nfly; i++) fly[i].own = (i + rnd()) / nfly;
    if (getenv("HMBTN_FIREFLYLOG")) { int best = 0, at = 0, a; for (i = 0; i < nfly; i++) { c = cell(fly[i].home[0], fly[i].home[1]); if (c < 0 || land.ok[c] == 3) continue; for (a = k = 0; k < nfly; k++) a += hypotf(fly[k].home[0] - fly[i].home[0], fly[k].home[1] - fly[i].home[1]) < 1100; if (a > best) { best = a; at = i; } } if (nfly) rt_log("fireflies: most of them, %d, at %.0f,%.0f\n", best, fly[at].home[0], fly[at].home[1]); }
    rt_log("fireflies: %d in place %d, map %u, %d squares of water\n", nfly, RD16(AREA_PLACE), RD32(AREA_MAP), wet); free(line); free(far_);
}

static float flash(float at) { at -= floorf(at); return smooth(0, 0.13f, at) * (1 - smooth(0.24f, 0.52f, at)); }        /* it comes up quickly and dies slowly */
static void live(fly_t *f) {
    nearest_to(f->p[0], f->p[2]); int c = cell(f->p[0], f->p[2]); float dx = f->home[0] - f->p[0], dz = f->home[1] - f->p[2], l = hypotf(dx, dz) + 1, ax = f->p[0] - hero[0], az = f->p[2] - hero[2], away = hypotf(ax, az) + 1, gust = wind_at(f->p[0], f->p[2]), y = c >= 0 && land.ok[c] ? land.y[c] : f->base, up, want, near_ = 190 + 90 * f->own, on;
    f->base += (y - f->base) * (y < f->base ? 0.10f : 0.03f); up = f->base - f->p[1];
    f->fear = fmaxf(f->fear - DT * 0.45f, 0);
    if (away < near_ && fabsf(f->p[1] - hero[1]) < 420) { if (f->fear < 0.5f) f->turn = atan2f(az, ax) + among(-0.7f, 0.7f); f->fear = 1; f->sits = 0; f->wait = among(5, 12); }
    f->wait -= DT;
    if (f->sits) {
        f->v[0] = f->v[1] = f->v[2] = 0; f->p[1] += (f->base - 34 - f->p[1]) * 0.05f;
        if (f->wait < 0) { if (gust > 0.85f) f->wait = among(1, 4); else { f->sits = 0; f->wait = among(8, 26); } }
    } else {
        float speed = 46 + 30 * f->own + 300 * f->fear * f->fear, high = 70 + 170 * (0.5f + 0.5f * sinf(clock_ * (0.21f + 0.17f * f->own) + f->own * 40)) + 130 * f->fear;
        f->turn += (sinf(clock_ * (0.7f + 0.6f * f->own) + f->own * 91) * 1.5f + sinf(clock_ * 1.9f + f->own * 37) * 0.8f) * DT;
        if (f->fear < 0.3f && l > 240) { float d = fmodf(atan2f(dz, dx) - f->turn + 9 * PI, 2 * PI) - PI; f->turn += clampf(d, -1, 1) * DT * clampf((l - 240) / 160, 0, 2); }
        if (f->wait < 0 && c >= 0 && (land.ok[c] == 2 || land.ok[c] == 1)) { high = 30; speed *= 0.5f; if (up < 42) { f->sits = 1; f->wait = among(4, 16); } }
        if (gust > 0.95f) high *= 0.45f;
        f->v[0] += (cosf(f->turn) * speed + wind_dir[0] * gust * 34 - f->v[0]) * 2.2f * DT; f->v[2] += (sinf(f->turn) * speed + wind_dir[1] * gust * 34 - f->v[2]) * 2.2f * DT;
        f->v[1] += (clampf((up - high) * 0.9f, -75 - 200 * f->fear, 50) - f->v[1]) * 2.0f * DT;
        for (c = 0; c < 3; c++) f->p[c] += f->v[c] * DT;
        if (f->p[1] > f->base - 26) f->p[1] = f->base - 26;
    }
    want = flash(clock_ / BEAT + f->phase - (f->home[0] * 0.8f + f->home[1] * 0.45f) / 5200); if (f->sits) want *= 0.55f; want = 0.05f + 0.95f * want;
    if (f->fear > 0.6f) want *= 0.35f + 0.65f * (sinf(clock_ * 21 + f->own * 50) > 0);         /* startled */
    on = smooth(f->own - 0.02f, f->own + 0.02f, many * 1.04f); f->glow = want * on;
}

int fireflies_ready(void) {      /* is there a night for them in this scene? */
    static int test = -2; int s = RD16(SEASON) & 3, p = RD16(AREA_PLACE); if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;
    if (test >= 0) s = test;
    return gpu_gl && port_fireflies && s == 1 && RD16(WEATHER) == 0 && outdoors() && p != 44 && p != 52;
}
static float hour_of_them(void) {
    float t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), k; if (t < 720) t += 1440;
    k = smooth(1165, 1215, t) * (1 - 0.65f * smooth(1370, 1450, t)) * (1 - smooth(1590, 1650, t)); return k * (1 - 0.55f * moon_shines(t >= 1440 ? t - 1440 : t, 0));
}

/* ------------------------------------------------------------ drawing */
static GLuint prog, dprog, vao, vbo, evao, t_dep, t_day, dfbo, cfbo; static int W, H, due; static view_t seen; static float shine; static int has_mirror;
/* three pictures of each: what it lights up, its mirror in the water, itself */
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 fly; uniform mat3 u_r; uniform vec3 u_t, u_p, u_org; uniform int u_what; uniform float u_level; layout(binding=1) uniform sampler2D u_depth; out vec2 f_c; flat out vec4 f_fly; flat out float f_dot, f_far;\n"
"float away(ivec2 px) { float d = texelFetch(u_depth, clamp(px, ivec2(0), textureSize(u_depth, 0) - 1), 0).r; return d > 0.0 ? 4.0 / d : 1e6; }\n"
"void main() {\n"
"  vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; vec3 p = fly.xyz; if (u_what == 1) p.y = 2.0 * u_level - p.y;\n"
"  vec3 v = u_r * p + u_t; float dot_ = v.z / u_p.z / u_org.z, reach = u_what == 0 ? 330.0 : u_what == 1 ? 120.0 : 170.0, k = fly.w; f_c = c * reach; f_fly = vec4(fly.xyz, k); f_dot = dot_; f_far = v.z;\n"
"  if (u_what == 1) f_c.y *= 2.6;\n"
"  if (u_what == 2) { vec2 s = (u_p.xy + v.xy * u_p.z / v.z) * u_org.z - u_org.xy; float open = 0.0; for (int i = 0; i < 9; i++) { float a = float(i) * 2.4; if (away(ivec2(s + vec2(cos(a), sin(a)) * sqrt(float(i)) * 3.2 / dot_ / 3.0)) > v.z - 14.0) open += 1.0 / 9.0; } f_fly.w = k * open; }\n"
"  if (v.z < u_p.z * 0.5 || f_fly.w < 0.004) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }\n"
"  v.xy += f_c; vec2 o = u_p.xy * v.z + v.xy * u_p.z; gl_Position = vec4(o / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_c; flat in vec4 f_fly; flat in float f_dot, f_far; uniform mat3 u_r, u_back; uniform vec3 u_t, u_p, u_org; uniform int u_what; uniform float u_level, u_time; layout(binding=1) uniform sampler2D u_depth; layout(binding=3) uniform sampler2D u_day; out vec4 o;\n"
"const vec3 TONE = vec3(0.66, 1.0, 0.20);\n"
"vec3 seen(ivec2 px, float z) { vec2 s = (vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy; return vec3(s * z / u_p.z, z); }\n"
"float away(ivec2 px) { float d = texelFetch(u_depth, clamp(px, ivec2(0), textureSize(u_depth, 0) - 1), 0).r; return d > 0.0 ? 4.0 / d : 1e6; }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy - u_org.xy); float z = away(px); vec3 c = vec3(0.0);\n"
"  if (u_what == 2) { float r = length(f_c), body = 7.0 + f_dot; c = f_fly.w * (vec3(1.0, 1.0, 0.62) * smoothstep(body + f_dot, body - f_dot, r) + TONE * (0.80 * exp(-r * r / 420.0) + 0.30 * exp(-r / 38.0) * (1.0 - smoothstep(110.0, 170.0, r)))) * mix(1.0, smoothstep(-40.0, 20.0, z - f_far), smoothstep(4.0, 20.0, r)); }\n"
"  else {\n"
"    if (z > 5e4) discard; vec3 at = seen(px, z), w = u_back * (at - u_t);\n"
"    if (u_what == 1) {\n"
"      if (abs(w.y - u_level) > 13.0) discard; float t = u_time;\n"
"      float x = f_c.x + 7.0 * sin(w.z * 0.050 + t * 2.3 + w.x * 0.011) + 4.0 * sin(w.z * 0.121 - t * 3.1), y = f_c.y, cut = 0.60 + 0.40 * sin(w.z * 0.085 + 1.7 * sin(w.x * 0.03 + t) + t * 2.7);\n"
"      c = TONE * f_fly.w * 0.42 * (0.95 * exp(-x * x / 260.0 - y * y / 4200.0) * cut + 0.15 * exp(-abs(x) / 34.0 - y * y / 14000.0)) * (1.0 - smoothstep(80.0, 118.0, abs(f_c.x)));\n"
"    } else {\n"
"      vec3 l = f_fly.xyz - w; float d2 = dot(l, l); if (d2 > 1.0e5) discard; l *= inversesqrt(d2 + 1.0); vec3 n = cross(dFdy(w), dFdx(w)); n = dot(n, n) > 0.0 ? normalize(n) : vec3(0.0, -1.0, 0.0); if (dot(n, u_back * at) > 0.0) n = -n;\n"
"      float a = 5200.0 / (d2 + 4200.0) * (1.0 - smoothstep(2.0e4, 1.0e5, d2)) * mix(0.45, 1.0, clamp(dot(n, l), 0.0, 1.0));\n"
"      c = texelFetch(u_day, px, 0).rgb * TONE * a * f_fly.w * 0.72;\n"
"    }\n"
"  }\n"
"  if (dot(c, vec3(1.0)) < 0.003) discard;\n"
"  o = vec4(c + (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0, 0.0);\n"      /* no rings in the faint glow */
"}\n";
static const char *DVS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *DFS = "#version 450 core\nuniform vec3 u_take; out vec4 o; void main() { o = vec4(u_take, 0.0); }\n";

static int init(void) {
    static int done; if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "fireflies"); dprog = glr_program(DVS, DFS, "nightfall"); if (!prog || !dprog) return 0;
    gl.GenVertexArrays(1, &evao); gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.VertexAttribPointer(0, 4, GL_FLOAT, 0, 16, (void *)0); gl.EnableVertexAttribArray(0); gl.VertexAttribDivisor(0, 1);
    gl.GenFramebuffers(1, &dfbo); gl.GenFramebuffers(1, &cfbo); done = 1; return 1;
}
static GLuint sheet(GLuint old, GLenum form, GLenum where, GLuint fbo, int w, int h) {
    GLuint t; if (old) gl.DeleteTextures(1, &old);
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, form, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, where, GL_TEXTURE_2D, t, 0); return t;
}

void fireflies_begin(void) { due = 0; }
/* the scene is drawn: they live a little, and what stands where is kept */
void fireflies_scene(const view_t *v, GLuint fbo, int w, int h) {
    static u32 last; static int night = -1; int i, k, now = (RD16(SEASON - 2) * 4 + (RD16(SEASON) & 3)) * 31 + RD16(SEASON + 2); u32 d;
    if ((s16)RD16(HOUR) < 12) now--;         /* the same night until the morning */
    due = 0; who__ = 0; { float at[3]; for (k = 0; k < 3; k++) at[k] = (float)(s32)RD32(HERO + k * 4); walkers(at, 1); }
    many = hour_of_them(); if (many <= 0 || !init()) { last = vblank_count; return; }
    { static int many = 100; if (many != port_amount[AM_FIREFLIES]) { many = port_amount[AM_FIREFLIES]; night = -99; } }
    if (land.fresh || now != night) { settle(now); night = now; }
    MIRROR(MR_FIREFLIES, last, PIECE(fly), PIECE(nfly), PIECE(seed), PIECE(clock_), PIECE(last)); if (mirror_new) { guard_list(fly, sizeof *fly, MOST, 0, 0); nfly = guard_int(nfly, 0, MOST); guard_floats(&clock_, 4, 1e9f); } d = vblank_count - last; last = vblank_count;
    if (!nfly) return;
    if (d > 120) d = 1;
    for (; d; d--) { clock_ += DT; if (clock_ > 7200) clock_ -= 7200; for (i = 0; i < nfly; i++) if (near_any(fly[i].p[0], fly[i].p[2], 4200)) live(&fly[i]); else fly[i].glow = 0; }
    who__ = 0; TRACE('n', fly, nfly, glow > 0.01f);
    for (i = nout = 0; i < nfly; i++) {          /* only what is in the picture, or lights something there */
        const fly_t *f = &fly[i]; const float *p = f->p; float z, x, y, pad; if (f->glow < 0.01f) continue;
        z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2]; if (z < v->h * 0.5f) continue;
        x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z; pad = 340 * v->h / z;
        if (x < v->x1 - pad || x > v->x2 + pad || y < v->y1 - 2.2f * pad || y > v->y2 + pad) continue;
        out[nout][0] = p[0]; out[nout][1] = p[1]; out[nout][2] = p[2]; out[nout++][3] = f->glow;
    }
    if (getenv("HMBTN_FIREFLYLOG") && vblank_count % 30 < 2) { int near_ = 0, afraid = 0, sit = 0; float to = 1e9f; for (i = 0; i < nfly; i++) { float a = hypotf(fly[i].p[0] - hero[0], fly[i].p[2] - hero[2]); near_ += a < 700; afraid += fly[i].fear > 0.3f; if (a < 700) sit += fly[i].sits; to = fminf(to, a); }
        rt_log("fireflies: he is at %.0f %.0f, %d in sight, %.2f of them out, %d near him, %d sit, %d flee, the nearest %.0f away\n", hero[0], hero[2], nout, many, near_, sit, afraid, to); }
    if (!nout) return;
    if (w != W || h != H) { t_dep = sheet(t_dep, GL_DEPTH_COMPONENT32F, GL_DEPTH_ATTACHMENT, dfbo, w, h); t_day = sheet(t_day, GL_RGBA8, GL_COLOR_ATTACHMENT0, cfbo, w, h); W = w; H = h; }
    seen = *v; has_mirror = water_mirror(hero[0], hero[2], &shine); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); due = 1;
}

/* the game darkens the picture for the night. dimmed: the lamps have already done that. 1: done here */
int fireflies_tint(u32 packet, int r, int g, int b, int dimmed) {
    const view_t *v = &seen; int x = v->x1 * v->s, y = v->y1 * v->s, k; float level;
    if (due == 2) return lights_is_tint(packet, r, g, b);
    if (!due || !lights_is_tint(packet, r, g, b)) return 0;
    due = 2; glr_flush();
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindFramebuffer(GL_FRAMEBUFFER, glr_shown_fbo()); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(x, y, W, H);
    if (!dimmed) {
        gl.Viewport(x, y, W, H); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        gl.UseProgram(dprog); gl.Uniform3f(gl.GetUniformLocation(dprog, "u_take"), r / 255.0f, g / 255.0f, b / 255.0f); gl.BindVertexArray(evao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
#define U(name) gl.GetUniformLocation(prog, name)
    gl.Viewport(0, 0, 1024 * v->s, 512 * v->s); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE); gl.UseProgram(prog);
    gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.UniformMatrix3fv(U("u_back"), 1, 0, v->back); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(U("u_org"), (float)x, (float)y, (float)v->s); gl.Uniform1f(U("u_time"), (vblank_count % 1000000) / 60.0f);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D, t_day); gl.ActiveTexture(GL_TEXTURE0);
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, 16 * nout, out, GL_STREAM_DRAW);
    for (k = 0; k < 4; k++) {
        if (k == 1 ? !(has_mirror & 1) : k == 2 ? !(has_mirror & 2) : 0) continue;
        level = k == 1 ? shine : water_pond(); gl.Uniform1f(U("u_level"), level); gl.Uniform1i(U("u_what"), k == 0 ? 0 : k == 3 ? 2 : 1); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, nout, 0);
    }
#undef U
    gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
    return 1;
}
