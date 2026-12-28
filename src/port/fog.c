#include <math.h>
#include "shed.h"
#include "amount.h"
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "wind.h"
#include "sun.h"
#include "flats.h"
#include "water.h"
#include "fog.h"
#include "after.h"

int port_fog = 1;
float fog_now;
#define WEATHER  0x8007AD00u        /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard; tomorrow's is right behind it */
#define YEAR     0x80070CF0u
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */
#define DAY      0x80070CF4u        /* 0 .. 29; a new one starts at 6:00 */
#define HOUR     0x80070CF8u
#define MINUTE   0x80070CFAu

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static u32 mix32(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }

/* ------------------------------------------------------------ when */
/* The game forgets yesterday's weather when a day begins. */
static int before = -1, before_day = -1, turned;
void o11_800bfb28_orig(void);
void weather_new_day(int sky) { before = sky; turned = 1; shed_day(before); after_day(before); }       /* the farm grew in the other game */
OVL_HOOK(11, 800bfb28, weather_step_today) { before = (s16)RD16(WEATHER); turned = 1; o11_800bfb28_orig(); shed_day(before); after_day(before); if (getenv("HMBTN_FOGLOG")) rt_log("fog: a new day, the sky was %d and is %d\n", before, (s16)RD16(WEATHER)); }

/* Ground fog needs a clear sky and still air, so that the ground cools at night, and damp: the long
 * nights of autumn and the morning after rain are best, the short nights of summer worst.
 * The same day always has the same fog. thick: 0 none .. 1; till: the minute it is gone */
typedef struct { float thick, till; int chance; } fogday_t;
static fogday_t fog_of(int year, int season, int day, int sky, int sky_before) {
    static const struct { int dry, wet; float till; } often[4] = { { 25, 65, 540 }, { 8, 35, 465 }, { 45, 80, 600 }, { 25, 45, 630 } };
    fogday_t f = { 0, 0, 0 }; u32 r = mix32((u32)(year * 120 + season * 30 + day) * 2654435761u + 77);
    if (sky != 0) return f;                 /* rain and snow wash the air, a storm blows it away */
    f.chance = sky_before == 1 || sky_before == 3 ? often[season].wet : often[season].dry;
    if ((int)(r % 100) >= f.chance) return f;
    f.thick = 0.55f + 0.45f * ((r >> 8) % 256) / 255.0f;
    f.till = often[season].till + (f.thick - 0.75f) * 160;       /* the thicker, the longer */
    return f;
}
int fog_wet_yesterday(void) {
    int now_ = (s16)RD16(YEAR) * 120 + (RD16(SEASON) & 3) * 30 + (s16)RD16(DAY);
    if (turned) { turned = 0; before_day = now_; }
    return before_day == now_ && (before == 1 || before == 3);
}
int fog_sky_before(void) { return before; }
/* two players: the second one may not have seen the day before */
void after_past(s16 *p); void after_same(const s16 *p, int whole);
void weather_past(s16 *p) {
    { static int test = -2; if (test == -2) test = getenv("HMBTN_PAST") ? atoi(getenv("HMBTN_PAST")) : -1; if (test >= 0 && RD32(0x800A046Cu) >= 20) { s16 a[4] = { (s16)(test == 3 ? 0 : 99), 0, 45, 0 }; before = test; turned = 1; after_same(a, 1); test = -1; } }      /* tests: the day before had that sky */
    fog_wet_yesterday(); p[0] = (s16)((s16)RD16(YEAR) * 120 + (RD16(SEASON) & 3) * 30 + (s16)RD16(DAY)); p[1] = (s16)(before_day == p[0] ? before : -1); after_past(p + 2); }
void weather_same(const s16 *p, int whole) {      /* whole: his is what counts */
    s16 q[6]; weather_past(q); if (p[0] != q[0]) return;
    if (whole && p[1] != q[1]) { before = p[1]; before_day = p[0]; turned = 0; rt_log("fog: over there the day before had sky %d, blank %u\n", before, vblank_count); }
    after_same(p + 2, whole);
}
static float steam;                         /* the thin mist on water that is warmer than the air, on every still, clear dawn */
static float minute = -1;
void fog_step(void) {
    static u32 last; static int test = -2, shown = -1; static float tt = -1; int w, s, d, y, late, now_; float t, want, dt; u32 b = vblank_count - last; fogday_t f;
    if (test == -2) { test = getenv("HMBTN_FOGDAY") ? atoi(getenv("HMBTN_FOGDAY")) : -1; tt = getenv("HMBTN_FOGTIME") ? (float)atoi(getenv("HMBTN_FOGTIME")) : -1; }     /* tests: every morning has fog of that many percent; the fog of that minute */
    if (!fog_ready()) { fog_now = 0; last = vblank_count - 1000; return; }
    last = vblank_count; dt = (b > 60 ? 60 : b) / 60.0f;
    y = (s16)RD16(YEAR); s = RD16(SEASON) & 3; d = (s16)RD16(DAY); w = (s16)RD16(WEATHER); now_ = y * 120 + s * 30 + d;
    if (turned) { turned = 0; before_day = now_; }
    t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)); if (tt >= 0) t = tt;
    if (minute < 0 || fabsf(t - minute) > 15) minute = t; else minute += (t - minute) * (1 - powf(0.985f, b > 600 ? 600 : (float)b));       /* the clock goes in steps */
    t = minute; late = t >= 1080 || t < 360;
    if (late) { int s2 = s, d2 = d + 1, y2 = y; if (d2 > 29) { d2 = 0; if (++s2 > 3) { s2 = 0; y2++; } } f = fog_of(y2, s2, d2, w == 3 || w == 4 ? 3 : (s16)RD16(WEATHER + 2), w); }      /* it gathers in the night before */
    else f = fog_of(y, s, d, w, before_day == now_ ? before : 0);
    if (test >= 0) { f.thick = w ? 0 : test / 100.0f; f.till = 570; }
    if (late) want = f.thick * smooth(0, 1, t >= 1080 ? (t - 1290) / 540 : (t + 150) / 540);        /* from 21:30 on, all there at 6:30 at the latest */
    else want = f.thick * (1 - smooth(f.till - 140, f.till, t));
    if (late && t < 360) want = f.thick * smooth(-150, 300, t); else if (late) want = f.thick * smooth(1290, 1740, t);
    if (w == 1) want = 0.30f;                                               /* mist hangs in steady rain */
    steam = w ? 0 : (late ? smooth(150, 330, t < 360 ? t : 0) : 1 - smooth(390, 480, t)) * (s == 1 ? 0.45f : s == 3 ? 0.35f : 0.75f);
    fog_now = b > 60 ? want : fog_now + (want - fog_now) * (1 - expf(-dt / 1.5f));
    if (shown != now_ * 2 + late) { shown = now_ * 2 + late; if (getenv("HMBTN_FOGLOG")) rt_log("fog: year %d season %d day %d, sky %d after %d, minute %.0f: %d in 100, %.2f thick, gone at %.0f, now %.2f, steam %.2f\n", y, s, d + 1, w, before_day == now_ ? before : -1, t, f.chance, f.thick, f.till, fog_now, steam); }
    if (getenv("HMBTN_FOGLIST")) {          /* tests: how often it comes */
        static int done; int k, n[4][2] = { { 0 } }; if (done++) return;
        for (k = 0; k < 120 * 50; k++) { n[k / 30 % 4][0] += fog_of(k / 120, k / 30 % 4, k % 30, 0, 0).thick > 0; n[k / 30 % 4][1] += fog_of(k / 120, k / 30 % 4, k % 30, 0, 1).thick > 0; }
        for (k = 0; k < 4; k++) rt_log("fog: season %d: %.0f of 100 mornings after a dry day, %.0f after rain\n", k, n[k][0] / 15.0, n[k][1] / 15.0);
    }
}
int fog_ready(void) { return gpu_gl && port_fog && outdoors(); }

/* ------------------------------------------------------------ what it looks like */
static GLuint t_water, t_puff, t_near, t_fog, nfbo, ffbo, vao, prog, join; static float map[4], land_top; static int nw, nh;
void fog_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind) {      /* the water with soft edges, as wide as its mist spreads */
    float *a = (float *)malloc(sizeof(float) * w * h), *b = (float *)malloc(sizeof(float) * w * h); int i, j, k, pass, R = (int)(230 / step);
    for (i = 0; i < w * h; i++) a[i] = kind[i * 4 + 1] / 255.0f;
    for (pass = 0; pass < 4; pass++) {
        int across = pass & 1, n = across ? w : h, m = across ? h : w, sx = across ? 1 : w, sy = across ? w : 1;
        for (j = 0; j < m; j++) { float sum = 0; for (k = 0; k <= R && k < n; k++) sum += a[j * sy + k * sx]; for (i = 0; i < n; i++) { b[j * sy + i * sx] = sum / (2 * R + 1); if (i + R + 1 < n) sum += a[j * sy + (i + R + 1) * sx]; if (i - R >= 0) sum -= a[j * sy + (i - R) * sx]; } }
        { float *t = a; a = b; b = t; }
    }
    /* on a mountain the fog follows the ground, smoothly; elsewhere it lies level */
    { float *g = (float *)calloc((size_t)w * h, sizeof(float)), *rg = (float *)malloc(sizeof(float) * 2 * w * h); land_top = 0;
      if (on_mountain()) {
          enum { C = 16 }; int cw = w / C + 1, ch = h / C + 1, n, x_, y_; float *c = (float *)calloc((size_t)cw * ch, sizeof(float)), *m = (float *)calloc((size_t)cw * ch, sizeof(float)), *d = (float *)malloc(sizeof(float) * cw * ch), *e = (float *)malloc(sizeof(float) * cw * ch);
          for (j = 0; j < h; j++) for (i = 0; i < w; i++) if (height[j * w + i] < 1e8f) { c[j / C * cw + i / C] += height[j * w + i]; m[j / C * cw + i / C] += 1; }
          for (i = 0; i < cw * ch; i++) if (m[i] > 0) { c[i] /= m[i]; m[i] = 1; }
          for (n = 0; n < 40; n++) {        /* spread over the places without ground */
              for (j = 0; j < ch; j++) for (i = 0; i < cw; i++) { float sum = 0, much = 0; for (y_ = -1; y_ <= 1; y_++) for (x_ = -1; x_ <= 1; x_++) { int q = (j + y_) * cw + i + x_; if (i + x_ < 0 || j + y_ < 0 || i + x_ >= cw || j + y_ >= ch || m[q] <= 0) continue; sum += c[q]; much += 1; } k = j * cw + i; d[k] = much > 0 && (n < 2 || m[k] <= 0) ? sum / much : c[k]; e[k] = much > 0; }
              memcpy(c, d, sizeof(float) * cw * ch); memcpy(m, e, sizeof(float) * cw * ch);
          }
          for (j = 0; j < h; j++) for (i = 0; i < w; i++) {
              float u = fmaxf((float)i / C - 0.5f, 0), v = fmaxf((float)j / C - 0.5f, 0); int p = (int)u, q = (int)v, p1 = p + 1 < cw ? p + 1 : p, q1 = q + 1 < ch ? q + 1 : q; u -= p; v -= q;
              g[j * w + i] = (c[q * cw + p] * (1 - u) + c[q * cw + p1] * u) * (1 - v) + (c[q1 * cw + p] * (1 - u) + c[q1 * cw + p1] * u) * v; land_top = fminf(land_top, g[j * w + i]);
          }
          free(c); free(m); free(d); free(e);
      }
      for (i = 0; i < w * h; i++) { rg[i * 2] = a[i]; rg[i * 2 + 1] = g[i]; }
      free(a); a = rg; free(g); }
    if (t_water) gl.DeleteTextures(1, &t_water);
    gl.GenTextures(1, &t_water); gl.BindTexture(GL_TEXTURE_2D, t_water); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG16F, w, h); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RG, GL_FLOAT, a);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    map[0] = x; map[1] = z; map[2] = 1 / (w * step); map[3] = 1 / (h * step); free(a); free(b);
}

#define PUFF 256
/* billows that fit together at their edges: slopes at the corners of a grid, five sizes on top of each other */
static float slope(int cells, int i, int j, float fx, float fy, u32 seed) { float a = mix32((u32)((i % cells) * 131 + (j % cells) * 7907) + seed) % 6283 / 1000.0f; return cosf(a) * fx + sinf(a) * fy; }
static void make_puffs(void) {
    float *t = (float *)malloc(sizeof(float) * PUFF * PUFF * 2); int x, y, c, o;
    for (c = 0; c < 2; c++) for (y = 0; y < PUFF; y++) for (x = 0; x < PUFF; x++) {
        float sum = 0, much = 1; int cells = c ? 6 : 4;
        for (o = 0; o < 5; o++, cells *= 2, much *= 0.52f) {
            float fx = (float)x * cells / PUFF, fy = (float)y * cells / PUFF, u, v; int i = (int)fx, j = (int)fy; u32 seed = (u32)(o * 7919 + c * 104729 + 5); fx -= i; fy -= j; u = fx * fx * fx * (fx * (fx * 6 - 15) + 10); v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
            sum += much * ((slope(cells, i, j, fx, fy, seed) * (1 - u) + slope(cells, i + 1, j, fx - 1, fy, seed) * u) * (1 - v) + (slope(cells, i, j + 1, fx, fy - 1, seed) * (1 - u) + slope(cells, i + 1, j + 1, fx - 1, fy - 1, seed) * u) * v);
        }
        sum = 0.5f + sum * 0.62f; t[(y * PUFF + x) * 2 + c] = sum < 0 ? 0 : sum > 1 ? 1 : sum;
    }
    gl.GenTextures(1, &t_puff); gl.BindTexture(GL_TEXTURE_2D, t_puff); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG16F, PUFF, PUFF); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, PUFF, PUFF, GL_RG, GL_FLOAT, t);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    free(t);
}

static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
/* half as sharp as the picture: along the line of sight through the layer, how much fog there is and how much light it catches */
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_near; layout(binding=2) uniform sampler2D u_puff; layout(binding=3) uniform sampler2D u_water;\n"
"uniform mat3 u_back; uniform vec3 u_t, u_p; uniform float u_top, u_far; uniform vec4 u_map, u_much, u_run, u_airat, u_river; layout(binding=5) uniform sampler2D u_air; uniform vec3 u_org, u_sky, u_sunny, u_sun; out vec4 o;\n"      /* u_much: fog, mist on water, seconds, rain; u_run: how far it has drifted */
SUN_GLSL
"float open(vec3 w) {\n"      /* does the sun reach this bit of fog? */
"  if (u_sunk.x < 0.5) return 1.0; vec3 q = sun_place(w); if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 1.0;\n"
"  float a = textureLod(u_sunwalls, q.xy, 0.0).r, b = textureLod(u_suntrees, q.xy, 0.0).r; return (a < q.z - 0.002 ? 0.0 : b < q.z - 0.002 ? 0.25 : 1.0) * (1.0 - sun_cloud(w));\n"
"}\n"
"float fog(vec3 w) {\n"
"  vec2 here = textureLod(u_water, (w.xz - u_map.xy) * u_map.zw, 0.0).rg; float h = max(here.g - w.y, -90.0), a = u_much.x; vec4 stir = vec4(1.0, 0.0, 0.0, 0.0); vec2 g = (w.xz - u_airat.xy) * u_airat.z; if (u_airat.w > 0.5 && all(greaterThan(g, vec2(0.0))) && all(lessThan(g, vec2(1.0)))) { vec2 rim = min(g, 1.0 - g); stir = mix(stir, textureLod(u_air, g, 0.0), smoothstep(0.0, 0.08, min(rim.x, rim.y)) * exp(-max(h - 120.0, 0.0) / 260.0)); }\n"
"  vec2 p = w.xz + vec2(0.45, 0.30) * h - u_run.xy - stir.gb, r = vec2(dot(p, vec2(0.80, 0.60)), dot(p, vec2(-0.60, 0.80)));\n"
"  vec2 bend = (textureLod(u_puff, p / 4300.0 + 0.4, 0.0).rg - 0.5) * 700.0;\n"
"  float n = textureLod(u_puff, (p + bend) / 6100.0, 0.0).r * 0.60 + textureLod(u_puff, (r + bend * 0.6 - u_run.zw) / 2700.0, 0.0).g * 0.40;\n"
"  float lo = mix(0.60, 0.26, a) + 0.00055 * max(h, 0.0), puff = smoothstep(lo, lo + 0.34, n);\n"      /* thin fog falls apart into banks */
"  float d = a * (0.00008 * exp(-h / 900.0) + exp(-h / 165.0) * ((0.00022 + 0.0024 * puff) * stir.r + 0.0018 * clamp(stir.r - 1.0, 0.0, 1.6) * exp(-max(h, 0.0) / 150.0)));\n"
"  if (u_much.w > 0.5) d = a * (0.0005 * exp(-h / 700.0) + 0.0009 * exp(-h / 260.0) * (0.5 + puff) * stir.r);\n"
"  float wet = here.r; if (wet > 0.01) d += u_much.y * smoothstep(0.0, 0.7, wet) * exp(-h / 95.0) * stir.r * (0.0003 + 0.0020 * smoothstep(0.38, 0.72, textureLod(u_puff, (r + bend * 0.4 - u_run.zw * 1.6) / 1500.0, 0.0).r));\n"
"  if (u_much.w < 0.5 && all(greaterThan(w.xz, u_river.xy)) && all(lessThan(w.xz, u_river.zw))) d *= mix(1.0, 0.20, smoothstep(0.04, 0.28, wet));\n"      /* over the river it looks half as thick */
"  if (u_far > 0.0) d *= 1.0 - smoothstep(14600.0, 15400.0, w.z - w.x);\n"        /* the summit ends in the air: behind it hangs a painted view */
"  return d;\n"
"}\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float d = texelFetch(u_near, min(px * 2 + 1, textureSize(u_near, 0) - 1), 0).r;\n"
"  vec2 s = (vec2(px) * 2.0 + 1.0 + u_org.xy) / u_org.z - u_p.xy; vec3 eye = -u_back * u_t, ray = u_back * vec3(s / u_p.z, 1.0); float len = length(ray), down = max(ray.y, 0.05);\n"
"  float z1 = d > 0.0 ? 4.0 / d : -eye.y / down, z0 = max((u_top - 900.0 - eye.y) / down, 0.0); o = vec4(0.0); if (z1 <= z0) return;\n"
"  int b = (px.x & 1) * 2 + ((px.x ^ px.y) & 1) * 3; b = ((px.x ^ px.y) & 1) * 8 + (px.y & 1) * 4 + (((px.x ^ px.y) >> 1) & 1) * 2 + ((px.y >> 1) & 1); float shift = (float(b) + 0.5) / 16.0;\n"        /* 16 neighbours look at 16 depths */
"  float face = max(dot(ray / len, u_sun), 0.0), glow = 0.72 + 0.9 * face * face, left = 1.0; vec3 sum = vec3(0.0); const int N = 14; float from = 0.0;\n"
"  for (int i = 0; i < N; i++) {\n"
"    float e = (float(i) + 1.0) / float(N), to = 1.0 - (1.0 - e) * (1.0 - e), at = mix(from, to, shift), step = (to - from) * (z1 - z0) * len; from = to; vec3 w = eye + ray * mix(z0, z1, at);\n"
"    float k = 1.0 - exp(-fog(w) * step); if (k < 0.0004) continue;\n"
"    vec3 light = u_sky * mix(0.86, 1.06, clamp((u_top < 0.0 ? textureLod(u_water, (w.xz - u_map.xy) * u_map.zw, 0.0).g - w.y : -w.y) / 420.0, 0.0, 1.0)); if (u_sunny.r > 0.01) light += u_sunny * glow * open(w);\n"
"    sum += left * k * light; left *= 1.0 - k;\n"
"  }\n"
"  vec3 end = eye + ray * z1; if (u_far > 0.0 && (d <= 0.0 || end.z - end.x > 15400.0)) { float k = 1.0 - exp(-u_far * u_much.x); sum += left * k * u_sky; left *= 1.0 - k; }\n"        /* all of the view lies in the same haze */
"  o = vec4(sum, 1.0 - left);\n"
"}\n";
/* onto the picture: 16 neighbours make one smooth value, but only those that look as far */
static const char *JFS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_near; layout(binding=2) uniform sampler2D u_fog; out vec4 o;\n"
"float away(ivec2 p) { float d = texelFetch(u_near, clamp(p, ivec2(0), textureSize(u_near, 0) - 1), 0).r; return d > 0.0 ? 4.0 / d : 30000.0; }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy), at = (px + 1) / 2 - 2, most = textureSize(u_fog, 0) - 1; float z = away(px), much = 0.0; vec4 c = vec4(0.0);\n"
"  for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { ivec2 q = clamp(at + ivec2(i, j), ivec2(0), most); float k = 1.0 / (1.0 + pow(abs(away(q * 2 + 1) - z) / 45.0, 2.0)); c += texelFetch(u_fog, q, 0) * k; much += k; }\n"
"  c /= max(much, 1e-4); float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5; o = vec4(c.rgb + grain / 255.0 * step(0.002, c.a), c.a);\n"
"}\n";

static void sizes(int w, int h) {
    GLuint *t[2] = { &t_near, &t_fog }; int i;
    if (w == nw && h == nh) return;
    if (!nfbo) { gl.GenFramebuffers(1, &nfbo); gl.GenFramebuffers(1, &ffbo); }
    for (i = 0; i < 2; i++) {
        if (*t[i]) gl.DeleteTextures(1, t[i]);
        gl.GenTextures(1, t[i]); gl.BindTexture(GL_TEXTURE_2D, *t[i]); gl.TexStorage2D(GL_TEXTURE_2D, 1, i ? GL_RGBA16F : GL_DEPTH_COMPONENT32F, i ? (w + 1) / 2 : w, i ? (h + 1) / 2 : h);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, i ? ffbo : nfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, i ? GL_COLOR_ATTACHMENT0 : GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, *t[i], 0);
    }
    nw = w; nh = h;
}

/* ------------------------------------------------------------ who walks through it */
/* The air around the player, seen from above: whoever moves pushes it aside and drags it along, it
 * turns in eddies behind him, and what fog he drove away comes back in some seconds. */
#define AIR 256                     /* reaches past the edges of the picture, or the trail ends in a line behind him */
#define PART 8                      /* worked on in parts of 8 x 8, only where the air moves */
#define PARTS (AIR / PART)
#define WIDE 36.0f                  /* a square of it */
#define HERO 0x80071B00u            /* where the player stands: x, y, z */
typedef float air_t[AIR][AIR];
static air_t au, av, aq, ax, ay, prs, curl, div_, a0, a1, a2, a3, a4; static u8 live[PARTS][PARTS], work[PARTS][PARTS], fresh[PARTS][PARTS]; static float airx, airz; static int air_on, air_fresh; static GLuint t_air;      /* the way it blows, how much fog is left, how far the billows were carried */
static void body_push(float x, float z, float vx, float vz, float r, float walked, float dt) {
    float speed = hypotf(vx, vz), cx = (x - airx) / WIDE - 0.5f, cz = (z - airz) / WIDE - 0.5f, R = r * 3.0f / WIDE, go = fminf(speed / 260, 1), gone = 0, room = 0, ux = speed > 1 ? vx / speed : 0, uz = speed > 1 ? vz / speed : 0, sway = 0.55f * speed * sinf(walked * 6.2832f / 620); int i, j, turn;
    for (j = 0; j < PARTS; j++) for (i = 0; i < PARTS; i++) if ((i + 1) * PART > cx - R && i * PART < cx + R + 2 && (j + 1) * PART > cz - R && j * PART < cz + R + 2) { live[j][i] = 1; }
    for (turn = 0; turn < 3; turn++) for (j = (int)(cz - R); j <= (int)(cz + R) + 1; j++) for (i = (int)(cx - R); i <= (int)(cx + R) + 1; i++) {
        float dx, dz, d, k, w, m; if (i < 1 || j < 1 || i >= AIR - 1 || j >= AIR - 1) continue;
        dx = (i - cx) * WIDE; dz = (j - cz) * WIDE; d = hypotf(dx, dz); k = expf(-d * d / (r * r));
        w = expf(-(d - 1.75f * r) * (d - 1.75f * r) / (0.25f * r * r)) * (d > 1 ? 1 - 0.85f * fmaxf((dx * ux + dz * uz) / d, 0) : 0);       /* what he pushed away lies beside and behind him */
        if (turn == 0) {
            float side = speed * 0.75f / r, left = (1 - go) * 0.55f;
            if (speed > 20) { m = fminf(k * dt * 22, 1); au[j][i] += (vx * 0.75f + dx * side - uz * sway - au[j][i]) * m; av[j][i] += (vz * 0.75f + dz * side + ux * sway - av[j][i]) * m; }
            if (aq[j][i] > left) { m = (aq[j][i] - left) * fminf(k * dt * (1.0f + 13 * go), 1); aq[j][i] -= m; gone += m; }
        } else if (turn == 1) room += w;
        else if (room > 0) aq[j][i] = fminf(aq[j][i] + gone * 0.9f * w / room, 3.2f);
    }
}
static float air_at(const air_t f, float x, float z) { int i, j; x = x < 0 ? 0 : x > AIR - 1.001f ? AIR - 1.001f : x; z = z < 0 ? 0 : z > AIR - 1.001f ? AIR - 1.001f : z; i = (int)x; j = (int)z; x -= i; z -= j; return (f[j][i] * (1 - x) + f[j][i + 1] * x) * (1 - z) + (f[j + 1][i] * (1 - x) + f[j + 1][i + 1] * x) * z; }
static void part_calm(int pi, int pj) { int j, i; for (j = pj * PART; j < (pj + 1) * PART; j++) for (i = pi * PART; i < (pi + 1) * PART; i++) { au[j][i] = av[j][i] = ax[j][i] = ay[j][i] = prs[j][i] = curl[j][i] = div_[j][i] = 0; aq[j][i] = 1; } fresh[pj][pi] = 1; }
/* every square of the parts with moving air, "edge" squares away from the rim of the map */
#define EACH(edge) for (s = 0; s < nspan; s++) for (j = span[s][0] < (edge) ? (edge) : span[s][0], je = span[s][1] < AIR - (edge) ? span[s][1] : AIR - (edge); j < je; j++) for (i = span[s][2] < (edge) ? (edge) : span[s][2], ie = span[s][3] < AIR - (edge) ? span[s][3] : AIR - (edge); i < ie; i++)
__attribute__((optimize("O3"))) static void air_flow(float dt, float wx, float wz) {
    int span[PARTS * PARTS][4], nspan = 0, i, j, n, s, ie, je; float calm = expf(-dt / 2.8f), back = 1 - expf(-dt / 5.5f), home = expf(-dt / 5.0f);
    for (j = 0; j < PARTS; j++) for (i = 0; i < PARTS; i++) {       /* where it moves, and one part around that */
        int a, b, on = 0; for (b = j ? j - 1 : 0; b <= j + 1 && b < PARTS; b++) for (a = i ? i - 1 : 0; a <= i + 1 && a < PARTS; a++) on |= live[b][a];
        if (work[j][i] && !on) part_calm(i, j);
        work[j][i] = (u8)on;
    }
    for (j = 0; j < PARTS; j++) for (i = 0; i < PARTS; i++) if (work[j][i]) { int a = i; while (i < PARTS && work[j][i]) fresh[j][i++] = 1; span[nspan][0] = j * PART; span[nspan][1] = (j + 1) * PART; span[nspan][2] = a * PART; span[nspan++][3] = i * PART; }
    EACH(1) curl[j][i] = (av[j][i + 1] - av[j][i - 1] - au[j + 1][i] + au[j - 1][i]) / (2 * WIDE);
    EACH(2) {       /* small eddies stay alive, until they are weak: or they feed each other for ever */
        float gx = fabsf(curl[j][i + 1]) - fabsf(curl[j][i - 1]), gz = fabsf(curl[j + 1][i]) - fabsf(curl[j - 1][i]), l = hypotf(gx, gz) + 1e-4f, e = 9.0f * curl[j][i] * WIDE * dt * fmaxf(0, fminf(1, (fabsf(curl[j][i]) - 0.8f) * 0.7f));
        au[j][i] += gz / l * e; av[j][i] -= gx / l * e;
    }
    EACH(1) { float d = (au[j][i + 1] - au[j][i - 1] + av[j + 1][i] - av[j - 1][i]) / (2 * WIDE), q = aq[j][i] * (1 - fmaxf(-6, fminf(6, d)) * dt * 0.8f); div_[j][i] = d * WIDE * WIDE; aq[j][i] = q < 0 ? 0 : q > 3.2f ? 3.2f : q; }      /* pushed together it is thicker */
    for (n = 0; n < 10; n++) EACH(1) { float q = (prs[j][i - 1] + prs[j][i + 1] + prs[j - 1][i] + prs[j + 1][i] - div_[j][i]) * 0.25f; prs[j][i] += (q - prs[j][i]) * 1.6f; }
    EACH(1) { au[j][i] -= (prs[j][i + 1] - prs[j][i - 1]) / (2 * WIDE); av[j][i] -= (prs[j + 1][i] - prs[j - 1][i]) / (2 * WIDE); }
    EACH(0) {
        float x = i - (au[j][i] + wx) * dt / WIDE, z = j - (av[j][i] + wz) * dt / WIDE; prs[j][i] *= 0.6f;
        if (x < 0 || z < 0 || x > AIR - 1 || z > AIR - 1) { a0[j][i] = a1[j][i] = a3[j][i] = a4[j][i] = 0; a2[j][i] = 1; continue; }
        a0[j][i] = air_at(au, x, z) * calm; a1[j][i] = air_at(av, x, z) * calm; a2[j][i] = air_at(aq, x, z); a2[j][i] += (1 - a2[j][i]) * back;
        a3[j][i] = (air_at(ax, x, z) + au[j][i] * dt) * home; a4[j][i] = (air_at(ay, x, z) + av[j][i] * dt) * home;
    }
    memset(live, 0, sizeof live);
    EACH(0) {
        au[j][i] = a0[j][i]; av[j][i] = a1[j][i]; aq[j][i] = a2[j][i]; ax[j][i] = a3[j][i]; ay[j][i] = a4[j][i];
        if (fabsf(a0[j][i]) + fabsf(a1[j][i]) > 40 || fabsf(a2[j][i] - 1) > 0.03f || fabsf(a3[j][i]) + fabsf(a4[j][i]) > 15) live[j / PART][i / PART] = 1;
    }
}
/* the map goes along with him by whole parts */
static void air_move(air_t f, int dx, int dz, float empty) { int i, j; for (j = 0; j < AIR; j++) for (i = 0; i < AIR; i++) { int x = i + dx * PART, z = j + dz * PART; a0[j][i] = x < 0 || z < 0 || x >= AIR || z >= AIR ? empty : f[z][x]; } memcpy(f, a0, sizeof(air_t)); }
static void parts_move(u8 f[PARTS][PARTS], int dx, int dz) { u8 t[PARTS][PARTS]; int i, j; for (j = 0; j < PARTS; j++) for (i = 0; i < PARTS; i++) { int x = i + dx, z = j + dz; t[j][i] = x < 0 || z < 0 || x >= PARTS || z >= PARTS ? 0 : f[z][x]; } memcpy(f, t, sizeof t); }
static struct { float x, z, vx, vz, r, walked; u32 seen; } body[25];           /* 0 the player, then everybody with a round dot under him */
static void body_at(int k, float x, float z, float r, float dt) {
    float vx = 0, vz = 0; if (body[k].seen && vblank_count - body[k].seen < 30) { vx = (x - body[k].x) / dt; vz = (z - body[k].z) / dt; if (hypotf(vx, vz) > 3500) vx = vz = 0; }
    body[k].vx += (vx - body[k].vx) * 0.5f; body[k].vz += (vz - body[k].vz) * 0.5f; body[k].walked = fmodf(body[k].walked + hypotf(vx, vz) * dt, 620); body[k].x = x; body[k].z = z; body[k].r = r; body[k].seen = vblank_count;
}
static void air_step(const view_t *v, float dt, float wx, float wz) {
    float hx = (float)(s32)RD32(HERO), hz = (float)(s32)RD32(HERO + 8), eye[3], nx = floorf(hx / WIDE / PART + 0.5f) * WIDE * PART - AIR / 2 * WIDE, nz = floorf(hz / WIDE / PART + 0.5f) * WIDE * PART - AIR / 2 * WIDE; int i, k, n; static int off = -1; Uint64 t0 = SDL_GetPerformanceCounter();
    if (off < 0) off = getenv("HMBTN_FOGSTIR") && !atoi(getenv("HMBTN_FOGSTIR"));       /* tests: nobody moves it */
    if (off) return;
    if (!air_on || fabsf(nx - airx) > AIR * WIDE / 2 || fabsf(nz - airz) > AIR * WIDE / 2) { for (k = 0; k < PARTS * PARTS; k++) part_calm(k % PARTS, k / PARTS); memset(live, 0, sizeof live); memset(work, 0, sizeof work); memset(body, 0, sizeof body); air_on = air_fresh = 1; airx = nx; airz = nz; }
    if (nx != airx || nz != airz) { int dx = (int)lroundf((nx - airx) / WIDE / PART), dz = (int)lroundf((nz - airz) / WIDE / PART); air_move(au, dx, dz, 0); air_move(av, dx, dz, 0); air_move(aq, dx, dz, 1); air_move(ax, dx, dz, 0); air_move(ay, dx, dz, 0); air_move(prs, dx, dz, 0); memset(curl, 0, sizeof curl); memset(div_, 0, sizeof div_); parts_move(live, dx, dz); parts_move(work, dx, dz); memset(fresh, 1, sizeof fresh); airx = nx; airz = nz; }
    if (dt <= 0) return;
    body_at(0, hx, hz, 130, dt);
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    for (i = 0; i < glr_nshadow; i++) {
        float s[3] = { glr_shadow[i][0] - v->ox, glr_shadow[i][1] - v->oy, v->h }, d[3], g, x, z, r, best = 260; int w = -1, old = 1;
        for (k = 0; k < 3; k++) d[k] = v->back[k] * s[0] + v->back[3 + k] * s[1] + v->back[6 + k] * s[2];
        if (d[1] < 1e-3f) continue;
        g = flats_ground(eye, d, glr_shadow_away[i] / v->h); x = eye[0] + d[0] * g; z = eye[2] + d[2] * g; r = glr_shadow_size[i] * g; if (hypotf(x - hx, z - hz) < 130) continue;       /* that is the player */
        for (k = 1; k < 25; k++) { float q = hypotf(body[k].x - x, body[k].z - z); if (body[k].seen == vblank_count) continue; if (body[k].seen && vblank_count - body[k].seen < 30 && q < best) { best = q; w = k; } if (body[k].seen < body[old].seen) old = k; }
        body_at(w < 0 ? old : w, x, z, fmaxf(50, fminf(r * 1.1f, 150)), dt);
    }
    n = dt > 0.034f ? 2 : 1; for (i = 0; i < n; i++) { for (k = 0; k < 25; k++) if (body[k].seen == vblank_count) body_push(body[k].x, body[k].z, body[k].vx, body[k].vz, body[k].r, body[k].walked, dt / n); air_flow(dt / n, wx, wz); }
    air_fresh = 1;
    { static int log_on = -1, c; int moving = 0; for (k = 0; k < PARTS * PARTS; k++) moving += work[k / PARTS][k % PARTS]; static double sum; if (log_on < 0) log_on = getenv("HMBTN_FOGLOG") != 0; sum += (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency(); if (log_on && ++c % 100 == 0) { rt_log("fog: the air takes %.2f ms, he goes %.0f a second, %d with him, %d parts move\n", sum / 100, hypotf(body[0].vx, body[0].vz), glr_nshadow, moving); sum = 0; } }
}
static void air_uniforms(void) {
    static float t[PART][AIR][4]; int i, j;
    if (!t_air) { gl.GenTextures(1, &t_air); gl.BindTexture(GL_TEXTURE_2D, t_air); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, AIR, AIR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
    if (air_fresh) {        /* only the rows of parts that changed */
        int pj; gl.BindTexture(GL_TEXTURE_2D, t_air); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (pj = 0; pj < PARTS; pj++) { int a = 0, b = PARTS, w; while (a < PARTS && !fresh[pj][a]) a++; if (a == PARTS) continue; while (!fresh[pj][b - 1]) b--; a *= PART; b *= PART; w = b - a;
            for (j = 0; j < PART; j++) for (i = 0; i < w; i++) { float *o = &t[0][0][0] + (j * w + i) * 4; int z = pj * PART + j, x = a + i; o[0] = aq[z][x]; o[1] = ax[z][x]; o[2] = ay[z][x]; o[3] = 0; }
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, a, pj * PART, w, PART, GL_RGBA, GL_FLOAT, t); }
        memset(fresh, 0, sizeof fresh); air_fresh = 0;
    }
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_airat"), airx, airz, 1 / (AIR * WIDE), air_on); gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_air);
}

void fog_draw(const view_t *v, GLuint fbo) {
    static double run[4]; static u32 last; static int bad; int w = (v->x2 - v->x1) * v->s, h = (v->y2 - v->y1) * v->s, sunny = sun_ready(), rain = RD16(WEATHER) == 1, i; float dt = (vblank_count - last > 30 ? 30 : vblank_count - last) / 60.0f, day, dawn, sky[3], beam[3], speed;
    /* the game darkens the whole picture at night by itself, the fog too */
    static const float dark[3] = { 0.52f, 0.57f, 0.60f }, gray[2][3] = { { 0.685f, 0.75f, 0.825f }, { 0.58f, 0.63f, 0.71f } }, wet[3] = { 0.60f, 0.645f, 0.69f }, gold[3] = { 0.34f, 0.255f, 0.15f }, white[3] = { 0.27f, 0.245f, 0.20f };
    last = vblank_count; if (bad) return;
    speed = 55 + 210 * wind_strength; run[0] += dt * speed * wind_dir[0]; run[1] += dt * speed * wind_dir[1]; run[2] += dt * 21; run[3] -= dt * 33;      /* with the wind, and slowly rolling over */
    if (fog_now < 0.004f && steam < 0.01f) { air_on = 0; return; }
    if (!prog) { prog = glr_program(VS, FS, "fog"); join = glr_program(VS, JFS, "fog on the picture"); if (!prog || !join) { bad = 1; return; } gl.GenVertexArrays(1, &vao); make_puffs(); }
    if (!t_water) return;
    air_step(v, dt, speed * wind_dir[0], speed * wind_dir[1]);
    day = smooth(290, 390, minute) * (1 - smooth(1010, 1110, minute)); dawn = 1 - smooth(400, 560, minute);
    for (i = 0; i < 3; i++) { float g = rain ? wet[i] : gray[(RD16(SEASON) & 3) == 3][i];       /* darker than snow, or nobody sees it */
        sky[i] = dark[i] + (g - dark[i]) * day; beam[i] = rain || !sunny ? 0 : (white[i] + (gold[i] - white[i]) * dawn) * day * fminf(sun_power * 1.4f, 1); if (!sunny && !rain) sky[i] += white[i] * 0.6f * day; }
    sky[0] *= 1 + 0.17f * (1 - smooth(415, 470, minute)) * day * (minute < 720);        /* the game takes a little red out of the early morning */
    sizes(w, h);
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, nfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Disable(GL_BLEND); gl.BindVertexArray(vao);
    gl.BindFramebuffer(GL_FRAMEBUFFER, ffbo); gl.Viewport(0, 0, (w + 1) / 2, (h + 1) / 2); gl.UseProgram(prog);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_back"), 1, 0, v->back); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s); gl.Uniform4f(gl.GetUniformLocation(prog, "u_map"), map[0], map[1], map[2], map[3]);
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_much"), fog_now * ((RD16(SEASON) & 3) == 3 && !rain ? 1.6f : 1) * AMT(FOG), steam * AMT(FOG), 0, rain); gl.Uniform4f(gl.GetUniformLocation(prog, "u_run"), (float)fmod(run[0], 26230 * 27.0), (float)fmod(run[1], 26230 * 27.0), (float)fmod(run[2], 2700 * 5), (float)fmod(run[3], 2700 * 5));
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sky"), sky[0], sky[1], sky[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), beam[0], beam[1], beam[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_sun"), sun_dir[0], sun_dir[1], sun_dir[2]);
    { float box[4] = { 0, 0, 0, 0 }; if (water_body(0)) { water_box(0, box); box[0] -= 500; box[1] -= 500; box[2] += 500; box[3] += 500; } gl.Uniform4f(gl.GetUniformLocation(prog, "u_river"), box[0], box[1], box[2], box[3]); }
    air_uniforms(); gl.Uniform1f(gl.GetUniformLocation(prog, "u_far"), RD16(0x8009F78Eu) == 15 ? 1.8f : 0); gl.Uniform1f(gl.GetUniformLocation(prog, "u_top"), land_top);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_near); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_puff); gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D, t_water);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); gl.UseProgram(join); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_fog); gl.ActiveTexture(GL_TEXTURE0);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
