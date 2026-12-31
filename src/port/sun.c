/* The sun over the farm. It rises in the east, stands high in the south at noon
 * and sets in the west, by the game's own clock; at night there is a faint moon.
 * The area's model (walls, roofs, fences) and our trees are drawn as the sun sees
 * them, only their distance; a place that is further away than what the sun sees
 * there lies in the shadow. The ground, the grass, the walls and whoever walks
 * by get darker there. The game's own light, its painted shadows and the round
 * ones under people stay. */
#include <math.h>
#include "amount.h"
#include <stddef.h>
#include <string.h>
#include "lumber.h"
#include "smoke.h"
#include "sun.h"
#include "mill.h"
#include "ship.h"
#include "sand.h"
#include "water.h"
#include "nature.h"
#include "flats.h"
#include "weeds.h"
#include "lilies.h"
#include "after.h"
#include "crops.h"
#include "stones.h"
#include "apples.h"
#include "wild.h"
#include "catch.h"
#include "storm.h"
#include "flowers.h"
#include "snow.h"
#include "wind.h"
#include "moon.h"
#include "fog.h"
#include "rooms.h"
#include "smooth.h"

int port_sun = 1;           /* hmbtn.ini: 0 the light stands still and only new trees throw a shadow */
int port_clouds = 1;        /* hmbtn.ini: 1 on clear days the shadows of a few clouds drift over the farm, 0 none */
#define WEATHER  0x8007AD00u        /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard */
#define SEASON   0x80070CF2u        /* 3 winter */
#define HOUR     0x80070CF8u
#define MINUTE   0x80070CFAu
#define MAP      4096
#define DEEP     15000.0f           /* the map reaches this far towards the sun and away from it */
#define PI       3.14159265f

float sun_dir[3] = { -0.60f, -0.75f, -0.28f }, sun_lit[3] = { 1, 1, 1 }, sun_dark[3] = { 0.58f, 0.61f, 0.70f };
float sun_power = 1;
static float at_min = -1;           /* the time the light has reached: it glides from minute to minute */
static float mat[3][4], half;
static GLuint prog, dprog, fbo[3], tex[3], vao, vbo, mvao, mvbo;        /* maps: walls, trees, flat pictures */
static int nvert, ncard;
static struct { u32 tmd, sum; int trees; } cur;

/* what the sun sees of the area; pictures with holes (fences, leaves) let light through */
static const char *DVS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec2 uv; layout(location=2) in uint page; uniform vec4 u_sunm[3]; out vec2 f_uv; flat out uint f_page;\n"
"void main() { f_uv = uv; f_page = page; gl_Position = vec4(dot(u_sunm[0], vec4(pos, 1.0)), dot(u_sunm[1], vec4(pos, 1.0)), dot(u_sunm[2], vec4(pos, 1.0)), 1.0); }\n";
static const char *DFS =
"#version 450 core\n"
"in vec2 f_uv; flat in uint f_page; layout(binding=0) uniform usampler2D vram;\n"
"uint word(uint x, uint y) { return texelFetch(vram, ivec2(x & 1023u, y & 1023u), 0).r; }\n"
"void main() {\n"
"  if (f_page == 0xFFFFFFFFu) return;\n"
"  if ((f_page >> 12 & 15u) > uint[16](0u, 8u, 2u, 10u, 12u, 4u, 14u, 6u, 3u, 11u, 1u, 9u, 15u, 7u, 13u, 5u)[(uint(gl_FragCoord.x) & 3u) + (uint(gl_FragCoord.y) & 3u) * 4u]) discard;\n"
"  uvec2 t = uvec2(clamp(f_uv, 0.0, 255.0)); uint x = (f_page & 15u) * 64u, y = (f_page >> 4 & 1u) * 256u + (f_page >> 11 & 1u) * 512u + t.y, dep = f_page >> 7 & 3u, cx = (f_page >> 16 & 63u) * 16u, cy = f_page >> 22, c;\n"
"  if (dep == 0u) c = word(cx + (word(x + (t.x >> 2), y) >> ((t.x & 3u) * 4u) & 15u), cy);\n"
"  else if (dep == 1u) c = word(cx + (word(x + (t.x >> 1), y) >> ((t.x & 1u) * 8u) & 255u), cy);\n"
"  else c = word(x + t.x, y);\n"
"  if (c == 0u) discard;\n"
"}\n";

/* the light on what the game has drawn: from the depth back to the place */
static const char *GVS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *GFS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; uniform mat3 u_r; uniform vec3 u_t, u_p, u_org, u_sun; uniform vec4 u_person[24]; uniform float u_away[24]; uniform int u_people; uniform vec4 u_sand; uniform float u_fire, u_end, u_rock, u_glass; layout(binding=6) uniform sampler2D u_ground; out vec4 o;\n"
SUN_GLSL
"uniform vec2 u_far; float away(ivec2 px) { ivec2 q = clamp(px, ivec2(u_org.xy), ivec2(u_far) - 1), k = px - q; float d = texelFetch(u_depth, q, 0).r;\n"        /* past the edge of the picture lies the other frame: there the surface goes on as it came (4 / distance changes evenly) */
"  if (k != ivec2(0) && d > 0.0) { float e = texelFetch(u_depth, q - sign(k), 0).r; if (e > 0.0) d = max(d + (d - e) * float(abs(k.x) + abs(k.y)), 1e-5); } return d > 0.0 ? 4.0 / d : 1e6; }\n"
"vec3 seen(ivec2 px, float z) { vec2 s = (vec2(px) + 0.5) / u_org.z - u_p.xy; return vec3(s * z / u_p.z, z); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy) + ivec2(u_org.xy); float z = away(px); if (z > 9e5) discard;\n"
/* which way the surface faces: from the side where the next two dots lie on it too (4 / distance changes evenly there) */
"  vec3 c = seen(px, z); float zl = away(px - ivec2(1, 0)), zr = away(px + ivec2(1, 0)), zu = away(px - ivec2(0, 1)), zd = away(px + ivec2(0, 1));\n"
"  float zl2 = away(px - ivec2(2, 0)), zr2 = away(px + ivec2(2, 0)), zu2 = away(px - ivec2(0, 2)), zd2 = away(px + ivec2(0, 2));\n"
"  vec4 off = abs(2.0 / vec4(zl, zr, zu, zd) - 1.0 / vec4(zl2, zr2, zu2, zd2) - 1.0 / z);\n"
"  vec3 dx = off.y < off.x ? seen(px + ivec2(1, 0), zr) - c : c - seen(px - ivec2(1, 0), zl), dy = off.w < off.z ? seen(px + ivec2(0, 1), zd) - c : c - seen(px - ivec2(0, 1), zu);\n"
"  vec3 n = cross(dy, dx); n = dot(n, n) > 0.0 ? normalize(n) : vec3(0.0, 0.0, -1.0); if (dot(n, c) > 0.0) n = -n;\n"
"  vec3 w = inverse(u_r) * (c - u_t); n = transpose(u_r) * n; if (w.z - w.x > u_end || (u_glass > 0.5 && w.y < -5.0 && (w.x < -2050.0 || w.z > 1730.0))) discard;\n"
"  if (u_sand.z > 0.0) { vec2 q = (w.xz - u_sand.xy) * u_sand.zw, e = 2.0 / vec2(textureSize(u_ground, 0)); if (all(greaterThan(q, e)) && all(lessThan(q, 1.0 - e))) { vec2 g = textureLod(u_ground, q, 0.0).rg; if (g.y > 0.5 && abs(g.x - w.y) < 26.0) {\n"          /* the beach is one soft slope, not a heap of triangles */
"    float a = textureLod(u_ground, q + vec2(e.x, 0.0), 0.0).r - textureLod(u_ground, q - vec2(e.x, 0.0), 0.0).r, b = textureLod(u_ground, q + vec2(0.0, e.y), 0.0).r - textureLod(u_ground, q - vec2(0.0, e.y), 0.0).r; vec2 s = vec2(a, b) * u_sand.zw / (2.0 * e); if (dot(s, s) < 1.0) n = normalize(vec3(s.x, -1.0, s.y)); } } }\n"
"  float person = 0.0;\n"             /* people and animals are painted with their own light: only a shadow that falls on them counts */
"  for (int i = 0; i < u_people; i++) if (abs(z - u_away[i]) < 220.0) person = max(person, 1.0 - smoothstep(0.9, 1.1, length(((vec2(px) + 0.5) / u_org.z - u_person[i].xy + vec2(0.0, 18.0)) / vec2(22.0, 30.0))));\n"
"  if (zl == z && zr == z && zu == z && zd == z) person = 1.0;\n"      /* a flat picture that stands there: a stone, a weed */
"  float turned = (1.0 - smoothstep(-0.05, 0.55, dot(n, u_sun) / max(-u_sun.y, 0.2))) * (1.0 - person) * u_rock;\n"
"  float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;\n"
"  float k = max(sun_shadow(w + n * mix(9.0, 0.0, person) + u_sun * mix(2.0, 40.0, person), n * (1.0 - person), noise, 20), 0.85 * turned);\n"
"  bool card = (zl == z || zr == z) && (zu == z || zd == z);\n"       /* a flat picture does not shade itself, only what stands further away does */
"  k = max(k, sun_cards(w + (card ? u_sun * 320.0 : n * 4.0 + u_sun * 2.0), noise, 20));\n"
"  vec3 m = mix(u_lit, u_dark, k); if (u_fire > 0.0) m = mix(vec3(1.0), m, smoothstep(250.0, 1500.0, length(w.xz)));\n"        /* the bonfire on Rose Square: around it neither sun nor moon matters */
"  if (all(lessThan(abs(m - 1.0), vec3(0.004)))) discard;\n"
"  o = vec4(m * 0.5, 1.0);\n"         /* the blending doubles it: light can also be brighter */
"}\n";

/* A few soft clouds, on a picture that fits together at its edges. */
#define SKY 256
#define SKY_WIDE 26000.0f           /* so far apart is the same cloud again */
#define CLOUD 0.35f                 /* how much of the sun one hides in its middle */
static GLuint sky; static double drift[2]; static float cloudy;
static float lump(int x, int y) { u32 h = (u32)x * 374761393u + (u32)y * 668265263u; h = (h ^ h >> 13) * 1274126177u; return ((h ^ h >> 16) & 0xFFFF) / 65535.0f; }
static int by_size(const void *a, const void *b) { float d = *(const float *)a - *(const float *)b; return d < 0 ? -1 : d > 0; }
static void make_clouds(void) {
    static float n[SKY * SKY], sorted[SKY * SKY]; int x, y, o; float lo, hi;
    for (y = 0; y < SKY; y++) for (x = 0; x < SKY; x++) {
        float sum = 0, much = 1; int cells = 5;
        for (o = 0; o < 4; o++, cells *= 2, much *= 0.42f) {
            float u = (float)x * cells / SKY, v = (float)y * cells / SKY, f = u - floorf(u), g = v - floorf(v); int i = (int)u, j = (int)v, p = (i + 1) % cells, q = (j + 1) % cells, s = o * 1000 + 7;
            f = f * f * f * (f * (f * 6 - 15) + 10); g = g * g * g * (g * (g * 6 - 15) + 10);
            sum += much * ((lump(i + s, j) * (1 - f) + lump(p + s, j) * f) * (1 - g) + (lump(i + s, q) * (1 - f) + lump(p + s, q) * f) * g);
        }
        n[y * SKY + x] = sorted[y * SKY + x] = sum;
    }
    qsort(sorted, SKY * SKY, sizeof *sorted, by_size); lo = sorted[SKY * SKY * 62 / 100]; hi = sorted[SKY * SKY * 86 / 100];
    for (x = 0; x < SKY * SKY; x++) { float k = (n[x] - lo) / (hi - lo); k = k < 0 ? 0 : k > 1 ? 1 : k; n[x] = k * k * (3 - 2 * k); }
    gl.GenTextures(1, &sky); gl.BindTexture(GL_TEXTURE_2D, sky); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_R16F, SKY, SKY); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SKY, SKY, GL_RED, GL_FLOAT, n);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}
/* they go with the wind, but slowly; only the sun of a clear day throws their shadow, and fog swallows it */
static void clouds_step(float dt, float day) {
    static int start; float speed = 260 + 420 * wind_strength; int i;
    if (!start) { start = 1; drift[0] = getenv("HMBTN_CLOUDS_AT") ? atof(getenv("HMBTN_CLOUDS_AT")) : 0; }      /* tests: how far they have come */
    drift[0] += WIND_AX * speed * dt; drift[1] += WIND_AZ * speed * dt;
    for (i = 0; i < 2; i++) drift[i] = fmod(drift[i], SKY_WIDE);
    cloudy = port_clouds && RD16(WEATHER) == 0 ? CLOUD * AMT(CLOUDS) * day * (1 - 0.8f * fog_now) : 0;
}

static int init(void) {
    static int done; int i; float far_[1] = { 1 };
    if (done) return done > 0;
    done = -1;
    make_clouds();
    prog = glr_program(GVS, GFS, "sunlight"); dprog = glr_program(DVS, DFS, "what the sun sees");
    if (!prog || !dprog) return 0;
    gl.GenFramebuffers(3, fbo);
    for (i = 0; i < 3; i++) {
        gl.GenTextures(1, &tex[i]); gl.BindTexture(GL_TEXTURE_2D, tex[i]); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, MAP, MAP);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.BindFramebuffer(GL_FRAMEBUFFER, fbo[i]); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex[i], 0);
        if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { rt_log("sun: no shadow map\n"); return 0; }
        gl.DepthMask(1); gl.Disable(GL_SCISSOR_TEST); gl.ClearBufferfv(GL_DEPTH, 0, far_);
    }
    for (i = 0; i < 2; i++) {
        GLuint *o = i ? &mvao : &vao, *bf = i ? &mvbo : &vbo; int k;
        gl.GenVertexArrays(1, o); gl.BindVertexArray(*o); gl.GenBuffers(1, bf); gl.BindBuffer(GL_ARRAY_BUFFER, *bf);
        gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(wall_t), (void *)0); gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(wall_t), (void *)offsetof(wall_t, u));
        gl.VertexAttribIPointer(2, 1, GL_UNSIGNED_INT, sizeof(wall_t), (void *)offsetof(wall_t, page));
        for (k = 0; k < 3; k++) gl.EnableVertexAttribArray(k);
    }
    done = 1;
    return 1;
}
int sun_ready(void) { return gpu_gl && ((port_sun && outdoors()) || glass_ready()) && init(); }

/* ------------------------------------------------------------ the time */
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static void step(void) {
    static const float noon[2][3] = { { 1.05f, 1.04f, 1.00f }, { 0.58f, 0.61f, 0.70f } }, early[2][3] = { { 1.14f, 1.04f, 0.88f }, { 0.58f, 0.62f, 0.74f } }, late[2][3] = { { 1.22f, 1.02f, 0.80f }, { 0.62f, 0.58f, 0.68f } };
    static u32 last; float t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), d, f, e, a, k, m, dawn, dusk, w; int i; u32 dt = vblank_count - last;
    static int fixed = -2; float shine, up[3];
    if (fixed == -2) fixed = getenv("HMBTN_SUNTIME") ? atoi(getenv("HMBTN_SUNTIME")) : -1;       /* tests: the sun of that minute of the day */
    if (fixed >= 0) t = (float)fixed;
    last = vblank_count; d = t - at_min;
    if (at_min < 0 || fabsf(d) > 15) at_min = t;
    else at_min += d * (1 - powf(0.985f, dt > 600 ? 600 : (float)dt));
    t = at_min; f = (t - 300) / 780;                     /* up from 5:00 to 18:00 */
    k = smooth(280, 385, t) * (1 - smooth(1020, 1075, t)); m = t > 720 ? smooth(1080, 1150, t) : 1 - smooth(240, 280, t);
    shine = moon_shines(t, up);
    if (k > 0 || (t > 270 && t < 1080)) { e = (10 + 48 * sinf(PI * (f < 0 ? 0 : f > 1 ? 1 : f))) * PI / 180; a = PI * f; sun_dir[0] = cosf(a) * cosf(e); sun_dir[1] = -sinf(e); sun_dir[2] = -sinf(a) * cosf(e); }
    else if (shine > 0) { for (i = 0; i < 3; i++) sun_dir[i] = up[i]; }
    else { sun_dir[0] = -0.48f; sun_dir[1] = -0.80f; sun_dir[2] = -0.36f; }
    sun_power = fmaxf(k, 0.15f * m) + 0.12f * (1 - fmaxf(k, m));
    if (port_moon) { m *= fmaxf(0.30f, shine * 1.7f); sun_power += 0.24f * shine; }        /* a night without a moon has hardly a shadow */
    dawn = 1 - smooth(390, 540, t); dusk = smooth(870, 1010, t); w = RD16(WEATHER) == 0 ? 1.0f : 0.25f;
    for (i = 0; i < 3; i++) {
        float lit = noon[0][i] + (early[0][i] - noon[0][i]) * dawn + (late[0][i] - noon[0][i]) * dusk, dark = noon[1][i] + (early[1][i] - noon[1][i]) * dawn + (late[1][i] - noon[1][i]) * dusk;
        static const float moon[3] = { 0.80f, 0.82f, 0.88f };
        if (RD16(SEASON) == 3) { lit /= fmaxf(noon[0][0] + (early[0][0] - noon[0][0]) * dawn + (late[0][0] - noon[0][0]) * dusk, 1), lit = (1 + lit) / 2; }      /* snow is as bright as it gets */
        sun_lit[i] = 1 + (lit - 1) * k * (w < 1 ? 0 : 1); sun_dark[i] = 1 + (dark - 1) * k * w + (moon[i] - 1) * m * w; { static const float silver[3] = { 0.10f, 0.15f, 0.24f }; sun_lit[i] += silver[i] * shine; }
    }
    clouds_step((dt > 30 ? 30 : dt) / 60.0f, k);
    if (storm_ready() && storm_flash > 0) {         /* for as long as it lasts the lightning is the sun */
        static const float flash[3] = { 1.52f, 1.42f, 1.82f }; float g = fminf(storm_flash * 1.5f, 1);
        for (i = 0; i < 3; i++) { sun_dir[i] = storm_dir[i]; sun_lit[i] += (flash[i] - sun_lit[i]) * g; sun_dark[i] += (0.80f - sun_dark[i]) * g; }
        sun_power += (1 - sun_power) * g;
    }
    if (port_amount[AM_SHADOWS] != 100) for (i = 0; i < 3; i++) sun_dark[i] = fmaxf(sun_lit[i] + (sun_dark[i] - sun_lit[i]) * AMT(SHADOWS), 0.12f);
}

/* ------------------------------------------------------------ what stands there */
/* Buildings are only fronts, open where the camera never looks. Inside each one,
 * a little behind its walls, stands a closed box as high as the roof. */
static wall_t *solid; static int nsolid, solidcap;
#define INSET 4
void sun_solid(int W, int H, float x, float z, float step, const float *roof) {
    u8 *in = (u8 *)calloc((size_t)W * H, 1); int i, j, a, b;
    nsolid = 0; cur.tmd = 0;
    for (j = INSET; j < H - INSET; j++) for (i = INSET; i < W - INSET; i++) {
        int ok = 1;
        for (b = -INSET; ok && b <= INSET; b++) for (a = -INSET; ok && a <= INSET; a++) ok = roof[(size_t)(j + b) * W + i + a] < -200;
        in[(size_t)j * W + i] = (u8)ok;
    }
    for (j = 1; j < H - 1; j++) for (i = 1; i < W - 1; i++) if (in[(size_t)j * W + i]) {
        static const signed char D[4][6] = { { -1, 0, 0, 0, 0, 1 }, { 1, 0, 1, 0, 1, 1 }, { 0, -1, 0, 0, 1, 0 }, { 0, 1, 0, 1, 1, 1 } };      /* neighbour, and the edge to it */
        float top = roof[(size_t)j * W + i] + 60;
        for (a = 0; a < 4; a++) if (!in[(size_t)(j + D[a][1]) * W + i + D[a][0]]) {
            float x0 = x + (i + D[a][2]) * step, z0 = z + (j + D[a][3]) * step, x1 = x + (i + D[a][4]) * step, z1 = z + (j + D[a][5]) * step;
            wall_t q[4] = { { x0, 0, z0, 0, 0, 0xFFFFFFFFu }, { x1, 0, z1, 0, 0, 0xFFFFFFFFu }, { x0, top, z0, 0, 0, 0xFFFFFFFFu }, { x1, top, z1, 0, 0, 0xFFFFFFFFu } };
            if (nsolid + 6 > solidcap) { solidcap = solidcap ? solidcap * 2 : 4096; solid = (wall_t *)realloc(solid, sizeof *solid * solidcap); }
            for (b = 0; b < 3; b++) solid[nsolid++] = q[b];
            for (b = 1; b < 4; b++) solid[nsolid++] = q[b];
        }
    }
    free(in);
}
typedef struct { wall_t *w; int n, cap; } pile_t;
static wall_t *walls;          /* what the card has of them */
static void ship_shadow(void) { if (nvert && walls && ship_walls(walls, nvert)) { gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *walls * nvert, walls, GL_STREAM_DRAW); } }
int sun_walls(GLuint *va) { *va = vao; if (!init()) return 0; ship_shadow(); return nvert; }
/* the faces of one object of a model; all: also what lies flat on the ground */
static void faces(pile_t *l, u32 base, u32 ob, int trees, int all) {
    static const u8 F[8][6] = { { 3, 0, 8, 16, 0, 0 }, { 3, 4, 20, 28, 1, 0 }, { 4, 0, 8, 16, 0, 0 }, { 4, 4, 24, 32, 1, 0 }, { 3, 0, 16, 24, 0, 0 }, { 3, 4, 28, 36, 1, 0 }, { 4, 0, 20, 28, 0, 0 }, { 4, 4, 36, 44, 1, 0 } };
    int beach = RD16(0x8009F78Eu) == 44, fall; float at[3]; u32 vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), nv = (int)RD32(ob + 4), i, k;
    fall = water_ready() && water_falls(at);        /* the game's own curtain is not there */
    for (i = 0; i < np && i < 20000; i++) {
        u32 h = RD32(p), mode = h >> 24; const u8 *f; wall_t q[4]; float top = 1e9f, low = -1e9f; u32 page = 0xFFFFFFFFu;
        if ((mode & 0xE0) != 0x20) break;
        f = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2];
        if (f[4]) page = (RD16(p + f[1] + 6) & 0xFFFu) | (u32)RD16(p + f[1] + 2) << 16;
        for (k = 0; k < f[0]; k++) {
            int vi = RD16(p + f[2] + k * 2); u32 a = vt + (vi < nv ? vi : 0) * 8;
            q[k] = (wall_t){ (s16)RD16(a), (s16)RD16(a + 2), (s16)RD16(a + 4), f[4] ? RD8(p + f[1] + k * 4) + 0.5f : 0, f[4] ? RD8(p + f[1] + k * 4 + 1) + 0.5f : 0, page };
            top = fminf(top, q[k].y); low = fmaxf(low, q[k].y);
        }
        if (!all && beach && top > 555) {       /* the slope into the sea is ground too */
            float a[3] = { q[1].x - q[0].x, q[1].y - q[0].y, q[1].z - q[0].z }, b[3] = { q[2].x - q[0].x, q[2].y - q[0].y, q[2].z - q[0].z }, n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
            if (n[1] * n[1] > 0.3f * (n[0] * n[0] + n[1] * n[1] + n[2] * n[2])) { p += f[3]; continue; }
        }
        if (all || ((top < -25 || low - top > 6) && !(trees && tree_hides(p)) && !lumber_hides(p) && !smoke_hides(p) && !(fall && water_takes(p)))) {       /* the ground itself throws none */
            if (l->n + 6 > l->cap) { l->cap = l->cap ? l->cap * 2 : 8192; l->w = (wall_t *)realloc(l->w, sizeof *l->w * l->cap); }
            for (k = 0; k < 3; k++) l->w[l->n++] = q[k];
            if (f[0] == 4) for (k = 1; k < 4; k++) l->w[l->n++] = q[k];
        }
        p += f[3];
    }
}
void sun_area(u32 tmd, u32 sum) {
    u32 base = tmd + 12; int nobj = (int)RD32(tmd + 8), o, trees = tree_ready() | water_ready() << 1, glass = glass_ready(); pile_t l = { 0 };
    if (cur.tmd == tmd && cur.sum == sum && cur.trees == trees) return;
    cur.tmd = tmd; cur.sum = sum; cur.trees = trees; nvert = 0;
    if (nobj <= 0 || nobj > 2000) return;
    for (o = 0; o < nobj; o++) faces(&l, base, base + o * 28, trees & 1, 0);
    if (glass) { wall_t *b; int k = 0; for (o = 0; o < l.n; o += 3) { const wall_t *w = &l.w[o]; if (fmaxf(w[0].x, fmaxf(w[1].x, w[2].x)) < -2120 || fminf(w[0].z, fminf(w[1].z, w[2].z)) > 1730) continue; memmove(&l.w[k], w, sizeof *w * 3); k += 3; } o = glass_frame(&b); l.w = (wall_t *)realloc(l.w, sizeof *l.w * (k + o)); memcpy(l.w + k, b, sizeof *b * o); l.n = k + o; }        /* the panes let it in, their bars do not */
    else if (l.n && nsolid) { l.w = (wall_t *)realloc(l.w, sizeof *l.w * (l.n + nsolid)); memcpy(l.w + l.n, solid, sizeof *l.w * nsolid); l.n += nsolid; }
    nvert = l.n;
    if (init() && nvert) { gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *l.w * nvert, l.w, GL_STATIC_DRAW); }
    ship_walls(0, 0); free(walls); walls = l.w;
    rt_log("sun: %d triangles throw shadows, model %08x\n", nvert / 3, tmd);
}

/* Models that are not part of the area: the crate for what is sold, doors. The game draws
 * them one by one, each with its own place; they are kept until the scene is shown. */
static struct { u32 base, object; gte_camera_t c; } model[64]; static int nmodel, kept;
void sun_between_end(void) { if (kept) nmodel = kept; kept = 0; }        /* the picture between is done: the game's own needs the same things again (smooth.c) */
void sun_model(u32 base, u32 object) {
    if (nmodel < 64 && gpu_gl && (((port_sun || port_flowers || port_snow) && outdoors()) || rooms_ready() || glass_ready())) { model[nmodel].base = base; model[nmodel].object = object; gte_camera(&model[nmodel].c); nmodel++; }
}
static gte_camera_t half_way(gte_camera_t c) { if (smooth_mid) smooth_camera(&c); return c; }       /* seen like everything else in this picture */
static pile_t moving; static float things[64][4]; static int nthing;
/* The water wheel is the only thing of four models that turns about an axle along z */
static int first_[65];
static u32 bare_wheel;        /* the wheel on the poultry farm turns too: no snow stays on it */
static void wheel(const view_t *v) {
    int i, j, k; wheel_t *q = &mill_wheel;
    bare_wheel = 0; if (RD16(AREA_PLACE) == 48) for (i = 0; i + 3 < nmodel; i++) if (model[i + 1].base == model[i].base && model[i + 3].base == model[i].base && model[i].object != model[i + 1].object && first_[i + 4] - first_[i] >= 300) { bare_wheel = model[i].base; if (getenv("HMBTN_WHEELLOG")) rt_log("wheel: base %x faces %d\n", bare_wheel, first_[i + 4] - first_[i]); break; }
    for (i = 0; on_farm() && i + 3 < nmodel; i++) {
        const gte_camera_t c_ = half_way(model[i].c), *c = &c_; float p[3], a[2], far_ = 0, off = 0; if (model[i + 1].base != model[i].base || model[i + 3].base != model[i].base || model[i].object == model[i + 1].object || first_[i + 4] - first_[i] < 300) continue;
        for (k = 0; k < 3; k++) p[k] = v->back[k] * (c->t[0] - v->t[0]) + v->back[3 + k] * (c->t[1] - v->t[1]) + v->back[6 + k] * (c->t[2] - v->t[2]);
        for (k = 0; k < 2; k++) a[k] = v->back[k] * c->r[0][0] + v->back[3 + k] * c->r[1][0] + v->back[6 + k] * c->r[2][0];
        q->x = p[0]; q->y = p[1]; q->z = p[2]; q->angle = atan2f(a[1], a[0]); q->z0 = 1e9f; q->z1 = -1e9f;
        for (j = first_[i]; j < first_[i + 4]; j++) { const wall_t *w = &moving.w[j]; float r = hypotf(w->x - p[0], w->y - p[1]); if (r > far_ + 0.5f) { far_ = r; off = atan2f(w->y - p[1], w->x - p[0]) - q->angle; } }
        for (j = first_[i]; j < first_[i + 4]; j++) { const wall_t *w = &moving.w[j]; if (hypotf(w->x - p[0], w->y - p[1]) < far_ * 0.7f) continue; q->z0 = fminf(q->z0, w->z); q->z1 = fmaxf(q->z1, w->z); }
        q->r = far_; if (!q->at || q->at + 60 < vblank_count) q->off = off; q->at = vblank_count; q->base = model[i].base; return;
    }
}
static int models(const view_t *v) {
    int i, j, k; moving.n = nthing = 0;
    for (i = 0; i < nmodel; i++) {
        const gte_camera_t c_ = half_way(model[i].c), *c = &c_; int from = first_[i] = moving.n; first_[i + 1] = from; float b[4] = { 1e9f, 1e9f, -1e9f, -1e9f }, low = -1e9f;
        faces(&moving, model[i].base, model[i].object, 0, 1);
        for (j = from; j < moving.n; j++) {     /* its place before the camera, and from there back to the area's */
            wall_t *w = &moving.w[j]; float p[3], q[3];
            for (k = 0; k < 3; k++) p[k] = c->r[k][0] * w->x + c->r[k][1] * w->y + c->r[k][2] * w->z + c->t[k] - v->t[k];
            for (k = 0; k < 3; k++) q[k] = v->back[k] * p[0] + v->back[3 + k] * p[1] + v->back[6 + k] * p[2];
            w->x = q[0]; w->y = q[1]; w->z = q[2];
            b[0] = fminf(b[0], q[0]); b[1] = fminf(b[1], q[2]); b[2] = fmaxf(b[2], q[0]); b[3] = fmaxf(b[3], q[2]); low = fmaxf(low, q[1]);
        }
        if (moving.n > from && low > -60) memcpy(things[nthing++], b, sizeof b);
        first_[i + 1] = moving.n;
        if (snow_ready()) caps_thing(i, moving.w + from, (port_mill && mill_wheel.at && model[i].base == mill_wheel.base) || model[i].base == bare_wheel ? 0 : moving.n - from);        /* none on the wheel, nor what this place in the list had before */
    }
    wheel(v); if (smooth_mid) kept = nmodel; nmodel = 0;
    return moving.n;
}
int sun_extra(const view_t *v, const wall_t **out) { int n = nmodel ? models(v) : 0; *out = moving.w; return n; }
int sun_faces(u32 tmd, wall_t **out) {
    u32 base = tmd + 12; int nobj = (int)RD32(tmd + 8), o, i, k = 0; pile_t l = { 0 };
    if (nobj > 0 && nobj <= 2000) for (o = 0; o < nobj; o++) faces(&l, base, base + o * 28, 0, 1);
    for (i = 0; i < l.n; i += 3) { const wall_t *w = &l.w[i]; float top = fminf(fminf(w[0].y, w[1].y), w[2].y), low = fmaxf(fmaxf(w[0].y, w[1].y), w[2].y); if (low - top > 6 || top < -25) { memmove(&l.w[k], w, sizeof *w * 3); k += 3; } }
    *out = l.w; return k;
}
void sun_clock(void) { step(); }
int sun_things(const view_t *v, const float (**box)[4]) { if (nmodel) models(v); *box = (const float (*)[4])things; return nthing; }

/* the map lies over what the camera sees */
#include "cat.h"
static void place_map(const view_t *v) {
    float U[3], V[3], eye[3], lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, l, texel, c[2]; const float *L = sun_dir; int i, j; float top_, low_; land_range(&top_, &low_);
    l = hypotf(L[0], L[2]); U[0] = L[2] / l; U[1] = 0; U[2] = -L[0] / l;
    V[0] = L[1] * U[2] - L[2] * U[1]; V[1] = L[2] * U[0] - L[0] * U[2]; V[2] = L[0] * U[1] - L[1] * U[0];
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    for (j = 0; j < 8; j++) {
        float s[3] = { (j & 1 ? v->x2 : v->x1) - v->ox, (j & 2 ? v->y2 : v->y1) - v->oy, v->h }, d[3], g, w[3], a, b;
        for (i = 0; i < 3; i++) d[i] = v->back[i] * s[0] + v->back[3 + i] * s[1] + v->back[6 + i] * s[2];
        g = d[1] > 1e-3f ? ((j & 4 ? top_ : low_) - eye[1]) / d[1] : 1e9f;
        if (g < 0 || g * v->h > 16000) g = 16000 / v->h;
        for (i = 0; i < 3; i++) w[i] = eye[i] + d[i] * g;
        a = w[0] * U[0] + w[1] * U[1] + w[2] * U[2]; b = w[0] * V[0] + w[1] * V[1] + w[2] * V[2];
        lo[0] = fminf(lo[0], a); hi[0] = fmaxf(hi[0], a); lo[1] = fminf(lo[1], b); hi[1] = fmaxf(hi[1], b);
        lo[2] = fminf(lo[2], w[0] * L[0] + w[1] * L[1] + w[2] * L[2]); hi[2] = fmaxf(hi[2], w[0] * L[0] + w[1] * L[1] + w[2] * L[2]);
    }
    half = ceilf((fmaxf(hi[0] - lo[0], hi[1] - lo[1]) / 2 + 80) / 300) * 300; texel = 2 * half / MAP;
    for (i = 0; i < 2; i++) c[i] = floorf((lo[i] + hi[i]) / 2 / texel) * texel;
    l = (lo[2] + hi[2]) / 2;
    for (i = 0; i < 3; i++) { mat[0][i] = U[i] / half; mat[1][i] = V[i] / half; mat[2][i] = -L[i] / (2 * DEEP); }
    mat[0][3] = -c[0] / half; mat[1][3] = -c[1] / half; mat[2][3] = 0.5f + l / (2 * DEEP);
}

void sun_uniforms(GLuint p) {
    gl.Uniform4fv(gl.GetUniformLocation(p, "u_sunm"), 3, mat[0]); gl.Uniform4f(gl.GetUniformLocation(p, "u_sunk"), 1, MAP, half, 2 * DEEP);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_lit"), sun_lit[0], sun_lit[1], sun_lit[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_dark"), sun_dark[0], sun_dark[1], sun_dark[2]);
    gl.ActiveTexture(GL_TEXTURE7); gl.BindTexture(GL_TEXTURE_2D, tex[0]); gl.ActiveTexture(GL_TEXTURE8); gl.BindTexture(GL_TEXTURE_2D, tex[1]); gl.ActiveTexture(GL_TEXTURE9); gl.BindTexture(GL_TEXTURE_2D, tex[2]); gl.ActiveTexture(GL_TEXTURE0);
    gl.Uniform1f(gl.GetUniformLocation(p, "u_cards"), ncard > 0);
    gl.ActiveTexture(GL_TEXTURE15); gl.BindTexture(GL_TEXTURE_2D, sky); gl.ActiveTexture(GL_TEXTURE0); gl.Uniform4f(gl.GetUniformLocation(p, "u_sky4"), (float)drift[0], (float)drift[1], cloudy, 1 / SKY_WIDE);
}

void sun_map(const view_t *v, int trees) {
    static int had_trees; float far_[1] = { 1 }; const wall_t *c; int i, k, n, fallen, picks, fishes, cats, afloat, litter;
    step(); place_map(v);
    gl.Viewport(0, 0, MAP, MAP); gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_LESS); gl.DepthMask(1);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo[0]); gl.ClearBufferfv(GL_DEPTH, 0, far_);
    gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, mat[0]);
    gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, glr_vram());
    ship_shadow(); if (nvert) { gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, nvert); }
    gl.BindVertexArray(mvao); gl.BindBuffer(GL_ARRAY_BUFFER, mvbo);
    if ((i = models(v)) > 0) { gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(wall_t) * i, moving.w, GL_STREAM_DRAW); gl.DrawArrays(GL_TRIANGLES, 0, i); }
    ncard = flats_cards(v, &c); i = weeds_step(v); k = stones_step(v); n = crops_step(v); fallen = apples_step(v); picks = wild_step(v); fishes = catch_step(v); cats = cat_step(v); afloat = lilies_step(v); litter = after_step(v); ncard = flats_cards(v, &c);
    if (ncard > 0 || i || k || n || fallen || picks || fishes || cats || afloat || litter) { gl.BindFramebuffer(GL_FRAMEBUFFER, fbo[2]); gl.ClearBufferfv(GL_DEPTH, 0, far_); }
    if (ncard > 0) {
        gl.BindVertexArray(mvao); gl.BindBuffer(GL_ARRAY_BUFFER, mvbo);
        gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(wall_t) * ncard, c, GL_STREAM_DRAW); gl.DrawArrays(GL_TRIANGLES, 0, ncard);
    }
    if (i) { weeds_sunpass(mat[0]); ncard += i; }
    if (k) { stones_sunpass(mat[0]); ncard += k; }
    if (n) { crops_sunpass(mat[0]); ncard += n; }
    if (fallen) { apples_sunpass(mat[0]); ncard += fallen; }
    if (picks) { wild_sunpass(mat[0]); ncard += picks; }
    if (fishes) { catch_sunpass(mat[0]); ncard += fishes; }
    if (cats) { cat_sunpass(mat[0]); ncard += cats; }
    if (afloat) { lilies_sunpass(mat[0]); ncard += afloat; }
    if (litter) { after_sunpass(mat[0]); ncard += litter; }
    if (trees || had_trees) { gl.BindFramebuffer(GL_FRAMEBUFFER, fbo[1]); gl.ClearBufferfv(GL_DEPTH, 0, far_); }
    if (trees) tree_sunpass(mat[0]);
    had_trees = trees;
}

void sun_shadows(const view_t *v) {
    gl.Viewport(0, 0, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s);
    gl.UseProgram(prog); sun_uniforms(prog);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s); gl.Uniform2f(gl.GetUniformLocation(prog, "u_far"), (float)(v->x2 * v->s), (float)(v->y2 * v->s));
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sun"), sun_dir[0], sun_dir[1], sun_dir[2]); gl.Uniform1i(gl.GetUniformLocation(prog, "u_people"), glr_nshadow);
    sand_shape(prog); gl.Uniform1f(gl.GetUniformLocation(prog, "u_rock"), RD16(AREA_PLACE) == 15 ? 0.3f : 1.0f); gl.Uniform1f(gl.GetUniformLocation(prog, "u_glass"), glass_ready() ? 1.0f : 0);        /* the summit is made of few large faces: they would stand out as squares */
    gl.Uniform1f(gl.GetUniformLocation(prog, "u_end"), RD16(AREA_PLACE) == 15 ? 15400.0f : 9e5f); gl.Uniform1f(gl.GetUniformLocation(prog, "u_fire"), BONFIRE_MAP(RD32(AREA_MAP)) ? 1.0f : 0);
    if (glr_nshadow) { gl.Uniform4fv(gl.GetUniformLocation(prog, "u_person"), glr_nshadow, glr_shadow[0]); gl.Uniform1fv(gl.GetUniformLocation(prog, "u_away"), glr_nshadow, glr_shadow_away); }
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_DST_COLOR, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
