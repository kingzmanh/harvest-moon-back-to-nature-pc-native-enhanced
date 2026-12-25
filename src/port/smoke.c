/* Chimney smoke. Every house with a chimney has a fire: it is lit when its people get
 * up, dies down after breakfast, and burns again from the late afternoon until they go to
 * bed; each house keeps its own hours, a little different from day to day. In winter it
 * never quite goes out, in summer there is only some cooking. The smoke climbs, slows
 * down as it cools, spreads and goes with the same wind as the grass and the trees; rain
 * presses it down and washes it out, a storm tears it off at the chimney. The hut in the
 * forest is the one place where the game had smoke of its own, a stiff black column, day
 * and night: there the new one burns all day too, and the column stays out. */
#include <math.h>
#include "amount.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "smoke.h"
#include "hide.h"
#include "sun.h"
#include "wind.h"

int port_smoke = 1;
#define WEATHER 0x8007AD00u         /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard */
#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define FOREST  52
#define DT (1 / 60.0f)
#define MOST 400

static u32 seed = 0x1B873593;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static u32 mix32(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }

/* ------------------------------------------------------------ the chimneys */
/* where the flue ends, how wide it is, and the minutes of the day: lit, out, lit again, out */
static const struct { s16 place, x, y, z, wide, lit, out, dusk, bed; float always; } FIRE[] = {
    {  1, -6000, -1560,  4910, 62, 335, 500, 1035, 1290, 0 },             /* his own house, */
    {  1, -7500, -1852,  4910, 62, 365, 465, 1065, 1200, 0 },             /* and the kitchen, once it is built */
    { 48,  1240, -2000,  2660, 56, 330, 515, 1010, 1235, 0 },             /* the poultry farm */
    { 34,  -994, -1616, -3244, 34, 375, 540, 1025, 1265, 0 },             /* the vineyard */
    { 20,   873, -1340,  1860, 34, 345, 520, 1000, 1245, 0 },             /* the house by the library */
    { 29,  3600, -1980,  2000, 50, 390, 550, 1050, 1320, 0 },             /* the hospital */
    { FOREST, -6496, -1480, 5185, 50, 330, 560, 990, 1310, 0.62f },       /* the hut in the forest */
};
#define FIRES ((int)(sizeof FIRE / sizeof *FIRE))
typedef struct { float p[3], v[3], age, life, size, spin, turn, own, thick; } puff_t;
static struct { int fire, n; float amount, wait; } hearth[4]; static puff_t puff[MOST]; static int nhearth, npuff, fresh; static hides_t hides; static float clock_;

void smoke_area(u32 tmd) {
    static const u8 F[8][4] = { { 3, 0, 8, 16 }, { 3, 4, 20, 28 }, { 4, 0, 8, 16 }, { 4, 4, 24, 32 }, { 3, 0, 16, 24 }, { 3, 4, 28, 36 }, { 4, 0, 20, 28 }, { 4, 4, 36, 44 } };
    u32 base = tmd + 12, seen = 0; int nobj = (int)RD32(tmd + 8), o, i, k, place = RD16(AREA_PLACE);
    hides.n = nhearth = npuff = 0; fresh = 1;
    if (!gpu_gl || !outdoors() || nobj <= 0 || nobj > 2000) return;
    for (i = k = 0; i < FIRES; i++) k |= FIRE[i].place == place;
    if (!k) return;
    for (o = 0; o < nobj; o++) {
        u32 ob = base + (u32)o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), n = (int)RD32(ob + 4);
        for (i = 0; i < np && i < 20000; i++) {
            u32 mode = RD8(p + 3); const u8 *q = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
            if ((mode & 0xE0) != 0x20) break;
            for (k = 0; k < q[0]; k++) { int vi = RD16(p + q[2] + k * 2), e; u32 a = vt + (u32)(vi < n ? vi : 0) * 8; for (e = 0; e < 3; e++) { float c = (s16)RD16(a + (u32)e * 2); lo[e] = fminf(lo[e], c); hi[e] = fmaxf(hi[e], c); } }
            for (k = 0; k < FIRES; k++) if (FIRE[k].place == place) {        /* is there a wall of it? The house may not be built yet */
                float x = FIRE[k].x, y = FIRE[k].y, z = FIRE[k].z; if (lo[0] <= x + 60 && hi[0] >= x - 60 && lo[2] <= z + 60 && hi[2] >= z - 60 && lo[1] > y - 40 && lo[1] < y + 60) seen |= 1u << k;
            }
            if (place == FOREST && lo[0] > -6720 && hi[0] < -6270 && lo[2] > 4980 && hi[2] < 5400 && hi[1] < -1485 && (mode & 2)) hides_add(&hides, ob, p, q[2], q[0]);
            p += q[3];
        }
    }
    for (k = 0; k < FIRES && nhearth < 4; k++) if (seen >> k & 1) { memset(&hearth[nhearth], 0, sizeof *hearth); hearth[nhearth++].fire = k; }
    rt_log("smoke: %d chimneys in place %d, map %u, %d old faces out\n", nhearth, place, RD32(AREA_MAP), hides.n);
}
int  smoke_ready(void) { return gpu_gl && port_smoke && nhearth && outdoors() && FIRE[hearth[0].fire].place == RD16(AREA_PLACE); }
void smoke_object(u32 ob, int back) { hides_object(&hides, ob, back, port_smoke && hides.n && RD16(AREA_PLACE) == FOREST); }
int  smoke_hides(u32 prim) { return port_smoke && hides_has(&hides, prim); }

int  smoke_flue(float x, float y, float z) {
    int k; for (k = 0; k < nhearth; k++) { const int f = hearth[k].fire; float r = FIRE[f].wide * 4.5f; if (fabsf(x - FIRE[f].x) < r && fabsf(z - FIRE[f].z) < r && fabsf(y - FIRE[f].y) < 130) return 1; }
    return 0;
}
int  smoke_warm(u32 prim, const float *a, const float *b, const float *c) {
    int k; if (hides_has(&hides, prim)) return 1;
    for (k = 0; k < nhearth; k++) { const int f = hearth[k].fire; float r = FIRE[f].wide * 5.0f, x = (a[0] + b[0] + c[0]) / 3 - FIRE[f].x, z = (a[2] + b[2] + c[2]) / 3 - FIRE[f].z, top = fmaxf(a[1], fmaxf(b[1], c[1])), end = FIRE[f].y; if (x * x + z * z < r * r && top < end + 60 && fminf(a[1], fminf(b[1], c[1])) > end - 70) return 1; }
    return 0;
}

/* ------------------------------------------------------------ the fire and its smoke */
static int season_now(void) { static int test = -2; if (test == -2) test = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1; return test >= 0 ? test : RD16(SEASON) & 3; }
static float burns(int k) {      /* how much smoke this fire makes now: 0 none .. 1 */
    static const float morning[4] = { 0.9f, 0.65f, 0.95f, 1 }, evening[4] = { 0.9f, 0.65f, 1, 1 }, rest[4] = { 0, 0, 0.0f, 0.42f }, longer[4] = { 0, -45, 20, 60 };
    int s = season_now(); u32 r = mix32((u32)(RD16(SEASON) * 30 + RD16(DAY)) * 2654435761u + (u32)k * 7919u); float t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), late = (float)(r & 31) - 16, a, b;
    if (t < 240) t += 1440;          /* the night still belongs to the evening */
    a = smooth(FIRE[k].lit + late, FIRE[k].lit + late + 14, t) * (1 - smooth(FIRE[k].out + late + longer[s] - 50, FIRE[k].out + late + longer[s], t));
    b = smooth(FIRE[k].dusk + late - longer[s], FIRE[k].dusk + late - longer[s] + 22, t) * (1 - smooth(FIRE[k].bed + late - 60, FIRE[k].bed + late, t));
    return fmaxf(fmaxf(a * morning[s], b * evening[s]), fmaxf(rest[s] * (t > 1400 ? 0.6f : 1), FIRE[k].always));
}
static void step(int warm) {
    int i, k, sky = RD16(WEATHER), wet = sky == 1 || sky == 3, snow = sky == 2 || sky == 4;
    clock_ += DT; if (clock_ > 7200) clock_ -= 7200;
    for (k = 0; k < nhearth; k++) {
        const int f = hearth[k].fire; float want = burns(f); hearth[k].amount += (want - hearth[k].amount) * (warm ? 1 : DT * 0.35f);
        if ((hearth[k].wait -= DT) > 0 || hearth[k].amount < 0.02f || npuff >= MOST) continue;
        { puff_t *q = &puff[npuff++]; float w = FIRE[f].wide, breath = 0.78f + 0.22f * sinf(clock_ * 1.3f + f * 2) * sinf(clock_ * 0.47f + f);      /* a fire breathes */
          hearth[k].wait = among(0.20f, 0.30f); memset(q, 0, sizeof *q);
          q->p[0] = FIRE[f].x + among(-0.4f, 0.4f) * w; q->p[1] = FIRE[f].y + 14; q->p[2] = FIRE[f].z + among(-0.4f, 0.4f) * w;
          q->v[1] = -among(185, 230) * (0.75f + 0.25f * hearth[k].amount); q->size = w * among(0.85f, 1.15f); q->own = rnd(); q->turn = among(0, 6.2832f); q->spin = among(-0.28f, 0.28f);
          q->life = among(6.6f, 9.4f) * (0.62f + 0.38f * hearth[k].amount) * (wet ? 0.62f : snow ? 0.8f : 1); q->thick = hearth[k].amount * breath * (wet ? 0.95f : 1); }
    }
    for (i = 0; i < npuff; i++) {
        puff_t *q = &puff[i]; float gust = wind_at(q->p[0], q->p[2]), up, t = q->age, hold; if ((q->age += DT) > q->life) { puff[i--] = puff[--npuff]; continue; }
        up = -(52 + 135 * expf(-t * 0.42f)) * (wet ? 0.72f : 1); if (wet && t > 1.5f) up = -20; hold = smooth(0, 1.1f, t);         /* it cools and slows down; the chimney still guides the start */
        q->v[1] += (up - q->v[1]) * 1.4f * DT;
        for (k = 0; k < 2; k++) {
            float wave = sinf(clock_ * (0.9f + 0.23f * k) + q->p[1] * 0.0052f + k * 2.1f) * 20 + sinf(clock_ * 1.7f + q->own * 40 + k * 1.3f) * 13;
            q->v[k * 2] += (wind_dir[k] * gust * 215 + wave * hold - q->v[k * 2]) * (0.35f + 1.3f * hold) * DT;
        }
        for (k = 0; k < 3; k++) q->p[k] += q->v[k] * DT;
        q->turn += q->spin * DT * (1 + gust);
        q->size += (21 + 16 * gust) * DT * (1 + 0.6f * hold);
        q->age += DT * smooth(0.6f, 1.5f, gust) * 0.9f;         /* strong wind tears it apart */
    }
}

/* ------------------------------------------------------------ drawing */
static GLuint prog, vao, vbo, t_noise, t_dep, dfbo; static int W, H; static float inst[MOST][8]; static struct { float z; int i; } order[MOST];
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec4 how; uniform mat3 u_r; uniform vec3 u_t, u_p; out vec2 f_c; flat out vec4 f_how; flat out float f_size, f_z; flat out vec2 f_turn; out float f_up;\n"
"void main() {\n"
"  vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; vec3 v = u_r * at.xyz + u_t;\n"
"  f_c = c; f_how = how; f_size = at.w; f_z = v.z; f_turn = vec2(cos(how.x), sin(how.x)); f_up = 0.0;\n"
"  if (v.z < u_p.z * 0.5) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }\n"
"  v.xy += c * at.w; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_c; flat in vec4 f_how; flat in float f_size, f_z; flat in vec2 f_turn; uniform vec3 u_sun, u_light, u_shade; uniform float u_soft; layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_noise; out vec4 o;\n"
/* how: turn, own number, age 0..1, how thick */
"float lumps(vec2 p) { return texture(u_noise, p).r; }\n"
"void main() {\n"
"  float r2 = dot(f_c, f_c); if (r2 >= 1.0) discard;\n"
"  vec2 q = vec2(f_c.x * f_turn.x - f_c.y * f_turn.y, f_c.x * f_turn.y + f_c.y * f_turn.x), s = q * 0.17 + vec2(f_how.y * 7.13, f_how.y * 3.71 + f_how.z * 0.10);\n"
"  float n = lumps(s), m = lumps(s * 2.3 + 0.37), age = f_how.z, ball = 1.0 - r2;\n"
"  float d = ball * ball * mix(smoothstep(0.10 + 0.34 * age, 0.72 + 0.16 * age, n * 0.68 + m * 0.32 + 0.34 * ball), smoothstep(0.02 + 0.25 * age, 0.95, n * 0.85 + m * 0.15 + 0.34 * ball), u_soft); if (d < 0.004) discard;\n"
"  float z = texelFetch(u_depth, clamp(ivec2(gl_FragCoord.xy), ivec2(0), textureSize(u_depth, 0) - 1), 0).r; z = z > 0.0 ? 4.0 / z : 1e6;\n"
"  d *= smoothstep(-0.25, 0.55, (z - f_z) / f_size + 0.25 * ball);\n"
/* round and lumpy in the light */
"  float e = 0.035; vec2 g = vec2(lumps(s + vec2(e, 0.0)) - n, lumps(s + vec2(0.0, e)) - n); g = vec2(g.x * f_turn.x + g.y * f_turn.y, -g.x * f_turn.y + g.y * f_turn.x);\n"
"  vec3 normal = normalize(vec3(f_c - g * 3.2 * (1.0 - 0.75 * u_soft), -sqrt(ball) - 0.25)); float lit = clamp(0.5 + 0.62 * dot(normal, u_sun), 0.0, 1.0);\n"
"  vec3 c = mix(u_shade, u_light, lit * lit * (0.80 + 0.20 * n)); float a = clamp(d * f_how.w, 0.0, 1.0);\n"
"  o = vec4(c * a, a);\n"
"}\n";

static int init(void) {
    static int done; int i, x, y, oct; float *n; u8 *b; if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "smoke"); if (!prog) return 0;
    gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao); gl.GenBuffers(1, &vbo); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(i, 4, GL_FLOAT, 0, 32, (void *)(size_t)(i * 16)); gl.EnableVertexAttribArray(i); gl.VertexAttribDivisor(i, 1); }
    n = calloc(256 * 256, sizeof *n); b = malloc(256 * 256); if (!n || !b) { free(n); free(b); return 0; }
    for (oct = 0; oct < 5; oct++) {          /* lumps on lumps; it repeats without a seam */
        int c = 8 << oct; float w = 0.52f / (float)(1 << oct) * (oct ? 1.15f : 1);
        for (y = 0; y < 256; y++) for (x = 0; x < 256; x++) {
            float fx = x * c / 256.0f, fy = y * c / 256.0f, q[4]; int ix = (int)fx, iy = (int)fy, k; fx -= ix; fy -= iy; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
            for (k = 0; k < 4; k++) q[k] = (mix32((u32)((ix + (k & 1)) % c) * 73856093u ^ (u32)((iy + (k >> 1)) % c) * 19349663u ^ (u32)oct * 83492791u) & 0xFFFF) / 65535.0f;
            n[y * 256 + x] += w * ((q[0] * (1 - fx) + q[1] * fx) * (1 - fy) + (q[2] * (1 - fx) + q[3] * fx) * fy);
        }
    }
    for (i = 0; i < 256 * 256; i++) { float v = (n[i] - 0.18f) / 0.72f; b[i] = (u8)(255 * (v < 0 ? 0 : v > 1 ? 1 : v)); }
    gl.GenTextures(1, &t_noise); gl.BindTexture(GL_TEXTURE_2D, t_noise); gl.TexStorage2D(GL_TEXTURE_2D, 6, GL_R8, 256, 256); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 256, GL_RED, GL_UNSIGNED_BYTE, b); gl.GenerateMipmap(GL_TEXTURE_2D);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); free(n); free(b);
    gl.GenFramebuffers(1, &dfbo); done = 1; return 1;
}
static int nearer(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? 1 : x > y ? -1 : 0; }

void smoke_draw(const view_t *v, GLuint fbo, int w, int h, int sunny) {
    static u32 last; static int was_time; u32 d = vblank_count - last; int i, k, n = 0, winter = season_now() == 3, now = (s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE), leap = abs(now - was_time) > 40 && was_time;
    last = vblank_count; was_time = now; if (!init()) return;
    if (fresh || d > 600 || leap) { npuff = 0; for (i = 0; i < 660; i++) step(1); fresh = 0; }         /* it has been burning for a while */
    else for (; d; d--) step(0);
    for (i = 0; i < npuff; i++) {
        const puff_t *q = &puff[i]; const float *p = q->p; float t = q->age / q->life, z, x, y, r, a; if (t >= 1) continue;
        z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2]; if (z < v->h * 0.5f) continue;
        x = v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z; r = q->size * v->h / z;
        if (x < v->x1 - r || x > v->x2 + r || y < v->y1 - r || y > v->y2 + r) continue;
        a = fminf(q->thick * AMT(SMOKE), 1.25f) * smooth(0, 0.05f, t) * powf(1 - t, 1.35f); if (a < 0.004f) continue;
        inst[n][0] = p[0]; inst[n][1] = p[1]; inst[n][2] = p[2]; inst[n][3] = q->size; inst[n][4] = q->turn; inst[n][5] = q->own; inst[n][6] = t; inst[n][7] = a * (winter ? 0.74f : 0.62f); n++;
    }
    if (getenv("HMBTN_SMOKELOG") && vblank_count % 60 < 2) for (k = 0; k < nhearth; k++) { const int f = hearth[k].fire; float p[3] = { FIRE[f].x, FIRE[f].y, FIRE[f].z }, z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2];
        rt_log("smoke: %d puffs, %d in sight, fire %d %.2f, at %d:%02d, chimney at %.0f %.0f of %d x %d, he at %d %d %d\n", npuff, n, f, hearth[k].amount, now / 60, now % 60, v->ox + (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z, v->oy + (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z, v->x2, v->y2, (s32)RD32(0x80071B00u), (s32)RD32(0x80071B04u), (s32)RD32(0x80071B08u)); }
    { static int once; if (!once++ && getenv("HMBTN_SMOKELOG")) rt_log("smoke: view %g %g %g %g %g %g %g %g %g t %g %g %g o %g %g h %g box %d %d %d %d he %d %d %d\n", v->m[0], v->m[1], v->m[2], v->m[3], v->m[4], v->m[5], v->m[6], v->m[7], v->m[8], v->t[0], v->t[1], v->t[2], v->ox, v->oy, v->h, v->x1, v->y1, v->x2, v->y2, (s32)RD32(0x80071B00u), (s32)RD32(0x80071B04u), (s32)RD32(0x80071B08u)); }
    puffs_draw(v, fbo, w, h, inst, n, 0, sunny);
}
/* round, soft clouds: place and size, turn, own number, age 0..1, how thick. steam 1: breath, white with a blue shade; 2: from the kitchen, white */
void puffs_draw(const view_t *v, GLuint fbo, int w, int h, float (*inst)[8], int n, int steam, int sunny) {
    static const float ash[2][3] = { { 0.60f, 0.62f, 0.66f }, { 0.47f, 0.49f, 0.54f } }, white[2][3] = { { 0.93f, 0.92f, 0.90f }, { 0.72f, 0.72f, 0.74f } };
    int i, k, sky = RD16(WEATHER), winter = season_now() == 3; float light[3], shade[3], sd[3], hour = RD16(HOUR) + RD16(HOUR + 2) / 60.0f, dim = 1 - smooth(6.5f, 8.0f, hour) * (1 - smooth(15.5f, 17.5f, hour));       /* breath: over bright snow a blue tone, in the dark white */
    if (n > MOST) n = MOST;
    if (n <= 0 || !init()) return;
    for (i = 0; i < n; i++) { const float *p = inst[i]; order[i].z = v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2]; order[i].i = i; }
    { static float sorted[MOST][8]; qsort(order, (size_t)n, sizeof *order, nearer); for (i = 0; i < n; i++) memcpy(sorted[i], inst[order[i].i], 32);
      gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, 32 * n, sorted, GL_STREAM_DRAW); }
    if (w != W || h != H) {
        if (t_dep) gl.DeleteTextures(1, &t_dep);
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, dfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); W = w; H = h;
    }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    for (k = 0; k < 3; k++) {       /* the game darkens the night by itself. Over snow it must be darker than the snow */
        static const float cold[3] = { 0.76f, 0.83f, 0.95f }, mist[3] = { 0.92f, 0.95f, 1.0f }; shade[k] = steam ? steam == 1 ? cold[k] + (0.86f + 0.04f * k - cold[k]) * dim : 0.80f + 0.03f * k : ash[winter][k]; light[k] = steam ? steam == 1 ? mist[k] + (1 - mist[k]) * dim : 1 : white[winter][k];
        if (sunny && steam == 1) { float f = 1 - (1 - sun_dark[k]) * 0.35f; shade[k] *= f; light[k] *= f; } else if (sunny) { shade[k] *= 0.45f + 0.55f * sun_dark[k]; light[k] *= sun_lit[k]; } else if (sky == 1 || sky >= 3) light[k] *= 0.80f; else light[k] *= 0.92f;
        sd[k] = v->m[k * 3] * sun_dir[0] + v->m[k * 3 + 1] * sun_dir[1] + v->m[k * 3 + 2] * sun_dir[2];
    }
    if (!sunny) { sd[0] = v->m[1] * -1; sd[1] = v->m[4] * -1; sd[2] = v->m[7] * -1; }       /* from the sky */
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.UseProgram(prog); gl.BindVertexArray(vao);
#define U(name) gl.GetUniformLocation(prog, name)
    gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h);
    gl.Uniform1f(U("u_soft"), steam ? 0.55f : 0.0f); gl.Uniform3f(U("u_sun"), sd[0], sd[1], sd[2]); gl.Uniform3f(U("u_light"), light[0], light[1], light[2]); gl.Uniform3f(U("u_shade"), shade[0], shade[1], shade[2]);
#undef U
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_noise); gl.ActiveTexture(GL_TEXTURE0);
    gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, n, 0);
    gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
}
