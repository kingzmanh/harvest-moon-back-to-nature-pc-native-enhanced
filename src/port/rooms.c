/* Light in his house. The game paints its rooms once and for all: morning and midnight look
 * the same, and nobody throws a shadow. Here the finished room is lit. The two walls that are
 * cut away towards who looks have the same windows as the house has outside; the one with
 * the door looks east, so the sun comes in in the morning and its patch wanders over the floor. By
 * day light comes softly from the windows and from everywhere, in the evening lamps burn under the
 * ceiling. Furniture, walls and people stand in the way of each of these lights. */
#include <math.h>
#include "amount.h"
#include <stddef.h>
#include <string.h>
#include "rooms.h"
#include "sun.h"
#include "flats.h"
#include "storm.h"
#include "indoors.h"
#include "hide.h"
#include "cat.h"

int port_rooms = 1;
#define WEATHER 0x8007AD00u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define TILE    1024
#define LIGHTS  12                  /* three rows of four in the picture of what they see */
#define PANES   12
#define WIDE    2.75f               /* a lamp sees 70 degrees to each side */
#define DEEP    16000.0f            /* how far the sun sees */

enum { LAMP, PANE, FIRE, SUN, TABLE, CANDLE, STOVE, HOLE, STAINED };    /* what the shader does not know is one of the first four to it. HOLE: a window for the sun alone, STAINED: the same with coloured glass */
typedef struct { int map, kind; float c[3], side[2], half[2]; } fixture_t;       /* map: the first of its four seasons; panes, fires: side = along the wall, the room is to the left of it; half their size (a fire: half its width, its height) */
#define EAST  { 0, 1 }              /* windows that look there */
#define WEST  { 0, -1 }
#define SOUTH { 1, 0 }
#define NORTH { -1, 0 }
#define COOP(m)  { m, LAMP, { 0, -950, -1100 } }, { m, LAMP, { 100, -950, 1300 } }, { m, PANE, { 1800, -330, -97 }, EAST, { 125, 125 } }, { m, PANE, { 1800, -330, 418 }, EAST, { 125, 125 } }
#define BARN(m)  { m, LAMP, { -1700, -950, 100 } }, { m, LAMP, { 1500, -950, 100 } }, { m, PANE, { -405, -390, -2800 }, SOUTH, { 130, 170 } }, { m, PANE, { 334, -390, -2800 }, SOUTH, { 130, 170 } }
static const fixture_t FIXTURE[] = {
    /* his house */
    { 80, LAMP, { 60, -1090, 60 } }, { 80, PANE, { 1600, -540, 560 }, EAST, { 330, 235 } },
    { 84, LAMP, { 760, -1090, -330 } }, { 84, LAMP, { -1750, -1090, 850 } }, { 84, PANE, { 3200, -540, 450 }, EAST, { 330, 235 } },
    { 88, LAMP, { 1000, -1090, 1250 } }, { 88, LAMP, { -1750, -1090, 2450 } }, { 88, LAMP, { -1500, -1090, -1650 } }, { 88, FIRE, { -1100, -30, -284 }, NORTH, { 180, 200 } },
    { 88, PANE, { 3200, -540, 2050 }, EAST, { 330, 235 } }, { 88, PANE, { 0, -540, -850 }, EAST, { 300, 235 } }, { 88, PANE, { 0, -540, -2100 }, EAST, { 300, 235 } },
    /* stable, barn, coop */
    { 92, LAMP, { -100, -950, -200 } },
    { 96, LAMP, { 1100, -950, 900 } }, { 96, LAMP, { 2200, -950, -1300 } }, BARN(100), BARN(104), BARN(108),
    { 112, LAMP, { -700, -950, -1100 } }, { 112, LAMP, { 900, -950, -1200 } }, COOP(116), COOP(120),
    /* the poultry farm; upstairs */
    { 128, LAMP, { 650, -1290, 50 } }, { 128, LAMP, { -500, -1290, 700 } }, { 128, FIRE, { -1080, -30, -1060 }, WEST, { 320, 420 } },
    { 132, LAMP, { 500, -950, -100 } }, { 132, LAMP, { -900, -950, 200 } },
    /* the dairy farm; upstairs */
    { 136, LAMP, { -200, -1290, 0 } }, { 136, LAMP, { 1400, -1290, 300 } }, { 136, LAMP, { -500, -1290, -2300 } }, { 136, FIRE, { -1060, -30, 690 }, NORTH, { 320, 420 } }, { 136, PANE, { 800, -441, -2150 }, EAST, { 200, 150 } },
    { 140, LAMP, { 0, -1290, -300 } }, { 140, LAMP, { 1100, -1290, 500 } }, { 140, TABLE, { -790, -400, -1450 } },
    /* the vineyard: ground floor, upstairs, cellar, the smith's round house next to it */
    { 144, LAMP, { -900, -950, -600 } }, { 144, LAMP, { -1100, -950, 1300 } }, { 144, LAMP, { 1700, -950, -100 } }, { 144, PANE, { -1210, -590, 2080 }, NORTH, { 330, 120 } }, { 144, PANE, { 2400, -330, -923 }, EAST, { 170, 150 } }, { 144, PANE, { 2400, -330, 716 }, EAST, { 170, 150 } },
    { 148, LAMP, { -1100, -950, -700 } }, { 148, LAMP, { 500, -950, -700 } }, { 148, LAMP, { -1500, -950, 1300 } }, { 148, LAMP, { 500, -950, 1300 } }, { 148, PANE, { 775, -380, 2100 }, NORTH, { 300, 150 } },
    { 152, LAMP, { 300, -1290, 100 } },
    { 156, LAMP, { 100, -950, 100 } }, { 156, LAMP, { 300, -950, 2700 } }, { 156, STOVE, { -1080, -30, 140 }, WEST, { 130, 230 } }, { 156, PANE, { 1600, -330, 900 }, EAST, { 170, 150 } }, { 156, PANE, { 1600, -330, 2700 }, EAST, { 170, 150 } },
    /* the library, two storeys */
    { 160, LAMP, { 100, -2500, -200 } }, { 160, LAMP, { -1300, -1420, -1000 } }, { 160, PANE, { 2150, -400, -1200 }, EAST, { 170, 190 } }, { 160, PANE, { 2150, -1700, 900 }, EAST, { 230, 230 } }, { 160, PANE, { 2150, -1700, -900 }, EAST, { 230, 230 } },
    { 164, LAMP, { 200, -1200, -300 } }, { 164, LAMP, { 1000, -1200, 900 } }, { 164, PANE, { 1600, -360, 376 }, EAST, { 150, 170 } }, { 164, PANE, { 1600, -360, 1036 }, EAST, { 150, 170 } },
    { 168, LAMP, { 0, -950, -100 } }, { 168, TABLE, { 1390, -620, -590 } }, { 168, STOVE, { -960, -10, -100 }, WEST, { 180, 190 } }, { 168, PANE, { 1400, -430, 484 }, EAST, { 200, 180 } }, { 168, PANE, { 1400, -430, -355 }, EAST, { 200, 180 } },
    { 172, LAMP, { 100, -950, 0 } }, { 172, TABLE, { 1430, -380, 830 } }, { 172, PANE, { 0, -480, 1590 }, NORTH, { 330, 160 } }, { 172, PANE, { -609, -330, -1600 }, SOUTH, { 160, 150 } }, { 172, PANE, { 470, -330, -1600 }, SOUTH, { 160, 150 } },
    { 176, LAMP, { 100, -950, 200 } }, { 176, TABLE, { 1420, -400, -760 } }, { 176, PANE, { -1190, -480, -10 }, WEST, { 330, 160 } }, { 176, PANE, { 494, -330, -1600 }, SOUTH, { 160, 150 } }, { 176, PANE, { -585, -330, -1600 }, SOUTH, { 160, 150 } },
    /* the shop, the rooms behind it; the hospital, upstairs */
    { 180, LAMP, { -500, -950, -700 } }, { 180, LAMP, { 100, -950, 1100 } }, { 180, PANE, { 745, -360, -2000 }, SOUTH, { 180, 160 } }, { 180, PANE, { -837, -360, -2000 }, SOUTH, { 180, 160 } }, { 180, PANE, { -1500, -360, -2000 }, SOUTH, { 180, 160 } },
    { 184, LAMP, { 400, -950, 300 } }, { 184, LAMP, { -900, -950, -700 } }, { 184, TABLE, { 710, -560, -1770 } }, { 184, PANE, { 1600, -480, -850 }, EAST, { 200, 170 } }, { 184, PANE, { 1600, -480, -250 }, EAST, { 200, 170 } },
    { 188, LAMP, { 900, -950, -600 } }, { 188, LAMP, { -1200, -950, -900 } }, { 188, LAMP, { -900, -950, 900 } }, { 188, PANE, { -434, -380, -2000 }, SOUTH, { 200, 170 } }, { 188, PANE, { 1105, -380, -2000 }, SOUTH, { 200, 170 } },
    { 192, LAMP, { -900, -950, -1000 } }, { 192, LAMP, { 900, -950, -900 } }, { 192, LAMP, { 1100, -950, 1100 } }, { 192, LAMP, { -1300, -950, 1200 } }, { 192, FIRE, { -1744, -10, -1300 }, WEST, { 170, 195 } },
    /* the church: coloured windows to the west; the round house behind it */
    { 196, LAMP, { -200, -1500, -1000 } }, { 196, LAMP, { 0, -1500, 1200 } }, { 196, CANDLE, { -1890, -420, 1700 } }, { 196, CANDLE, { 1790, -420, 1700 } }, { 196, PANE, { -806, -400, -2400 }, SOUTH, { 170, 180 } }, { 196, PANE, { 813, -400, -2400 }, SOUTH, { 170, 180 } }, { 196, PANE, { 4, -560, 2200 }, NORTH, { 190, 420 } },
    { 196, STAINED, { -1990, -420, -1985 }, WEST, { 150, 230 } }, { 196, STAINED, { -1990, -420, -1190 }, WEST, { 150, 230 } }, { 196, STAINED, { -1990, -420, -390 }, WEST, { 150, 230 } }, { 196, STAINED, { -1990, -420, 410 }, WEST, { 150, 230 } }, { 196, STAINED, { -1990, -420, 1210 }, WEST, { 150, 230 } }, { 196, STAINED, { -1990, -420, 1980 }, WEST, { 150, 230 } },
    { 200, LAMP, { 100, -950, -350 } }, { 200, LAMP, { 100, -950, 700 } },
    /* the inn, its rooms and kitchen; the hut in the forest */
    { 204, LAMP, { 1100, -1690, -900 } }, { 204, LAMP, { 3100, -1690, -900 } }, { 204, LAMP, { 2600, -1690, 1900 } }, { 204, LAMP, { -3200, -1690, -2300 } }, { 204, LAMP, { -2900, -1690, 2300 } }, { 204, LAMP, { -1700, -1690, -300 } }, { 204, PANE, { 4400, -360, 1147 }, EAST, { 200, 170 } }, { 204, PANE, { 4400, -992, 207 }, EAST, { 200, 170 } }, { 204, PANE, { 4400, -992, -1092 }, EAST, { 200, 170 } },
    { 208, LAMP, { 300, -950, 2300 } }, { 208, LAMP, { -900, -950, 100 } }, { 208, LAMP, { -900, -950, -2500 } }, { 208, LAMP, { 1500, -950, -1800 } }, { 208, TABLE, { -1830, -390, -540 } },
    { 212, LAMP, { 0, -1090, -100 } }, { 212, STOVE, { 540, -20, 1320 }, NORTH, { 130, 170 } }, { 212, PANE, { -1610, -500, 820 }, WEST, { 300, 150 } },
};
#define NFIX ((int)(sizeof FIXTURE / sizeof FIXTURE[0]))
enum { COLD = 1, CELLAR = 2, SMITH = 4, MINE = 8 };           /* white lamps; no daylight, the lamp always burns; the fire burns all day */
static const struct { int map, look; float day, night; int up; } ROOM[] = {         /* how bright on the whole by day and at night; the height of the upper floor */
    { 80 }, { 84 }, { 88 }, { 92, 0, 0.92f, 0.72f }, { 96, 0, 0.95f, 0.72f }, { 100, 0, 0.95f, 0.72f }, { 104, 0, 0.95f, 0.72f }, { 108, 0, 0.95f, 0.72f }, { 112, 0, 0.95f, 0.74f }, { 116, 0, 0.95f, 0.74f }, { 120, 0, 0.95f, 0.74f },
    { 128, 0, 0.98f, 0.83f }, { 132, 0, 0.98f, 0.80f }, { 136, 0, 0.98f, 0.83f }, { 140, 0, 0.98f, 0.80f }, { 144, 0, 1.06f, 0.83f }, { 148, 0, 1.06f, 0.83f }, { 152, CELLAR, 0.98f, 0.98f }, { 156, SMITH, 0.95f, 0.78f },
    { 160, 0, 1.06f, 0.82f, -1440 }, { 164, 0, 0.98f, 0.83f }, { 168, 0, 0.98f, 0.80f }, { 172, 0, 0.98f, 0.83f }, { 176, 0, 0.98f, 0.83f }, { 180, 0, 0.98f, 0.83f }, { 184, 0, 0.98f, 0.83f }, { 188, COLD, 0.95f, 0.80f }, { 192, 0, 0.98f, 0.80f },
    { 196, 0, 0.95f, 0.74f }, { 200, 0, 0.98f, 0.83f }, { 204, 0, 0.98f, 0.86f, -800 }, { 208, 0, 0.98f, 0.83f }, { 212, 0, 1.28f, 0.88f }, { 216, MINE }, { 220, MINE },
};
typedef struct { int kind; float at[3], tone[3], size, fall, clip, cut[4], row[4][4]; } light_t;     /* row: from a place to what the light sees; fall: the square of the way after which half is left; clip: what is nearer is the lamp itself; cut: what lies behind this is not in the way: the wall with the windows */

static GLuint prog, mprog, vao, svao, svbo, dvao, dvbo, atlas[2], afbo[2], cfbo, t_col; static int W, H; static float burning;
static struct { u32 tmd, sum; int n; float lo[3], hi[3]; } cur;

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static int room(void) { int m = (int)RD32(AREA_MAP), i; m = (m >= 216 && m <= 219) || (m >= 234 && m <= 254 && m != 244) ? 216 : m == 244 ? 220 : m & ~3;       /* the floors of the mines are all alike */ if (!(RD16(AREA_FLAGS) & 0x9000)) return -1; for (i = 0; i < (int)(sizeof ROOM / sizeof ROOM[0]); i++) if (ROOM[i].map == m) return i; return -1; }
static int house(void) { int i = room(); return i < 0 ? 0 : ROOM[i].map; }
/* the floors here: he stands on the one that is nearest to where the game sorts him; on the stairs on none */
float rooms_ground(const float *eye, const float *d, float q) {
    int i = room(), up = i < 0 ? 0 : ROOM[i].up; float a = -eye[1] / d[1], b = (up - eye[1]) / d[1], reach = 420 / fmaxf(hypotf(hypotf(d[0], d[1]), d[2]), 1e-3f);
    if (i < 0 || ROOM[i].map < 92) return a; if (up && fabsf(b - q) < fabsf(a - q)) a = b; return fabsf(a - q) < reach ? a : q;
}

static const char *MVS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec2 uv; layout(location=2) in uint page; uniform vec4 u_row[4]; uniform float u_clip; uniform vec4 u_cut; out vec2 f_uv; flat out uint f_page;\n"
"void main() { vec4 p = vec4(pos, 1.0); f_uv = uv; f_page = page; gl_Position = vec4(dot(u_row[0], p), dot(u_row[1], p), dot(u_row[2], p), dot(u_row[3], p)); gl_ClipDistance[0] = gl_Position.w - u_clip; gl_ClipDistance[1] = dot(u_cut, p); }\n";
static const char *MFS =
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
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_walls; layout(binding=3) uniform sampler2D u_cards; layout(binding=4) uniform sampler2D u_color; out vec4 o;\n"
"uniform mat3 u_r, u_back; uniform vec3 u_t, u_p, u_amb, u_sun; uniform float u_s, u_time; uniform int u_n, u_panes, u_feet, u_hascards, u_own, u_nheld; uniform vec4 u_held[8]; uniform float u_heldz[8];\n"
"uniform vec4 u_row[48], u_at[12], u_tone[12], u_pc[12], u_ps[12], u_foot[24], u_hearth, u_grate; uniform vec2 u_org; uniform float u_fire, u_rainy, u_flash, u_fall[12];\n"       /* at: place, kind; tone: colour, size; pane: middle, which light is the sun; along the wall, half sizes */
"uniform vec2 u_far; float away(ivec2 px) { ivec2 q = clamp(px, ivec2(u_org), ivec2(u_far) - 1), k = px - q; float d = texelFetch(u_depth, q, 0).r;\n"        /* past the edge of the picture lies the other frame: there the surface goes on as it came */
"  if (k != ivec2(0) && d > 0.0) { float e = texelFetch(u_depth, q - sign(k), 0).r; if (e > 0.0) d = max(d + (d - e) * float(abs(k.x) + abs(k.y)), 1e-5); } return d > 0.0 ? 4.0 / d : 1e6; }\n"
"vec3 seen(ivec2 px, float z) { vec2 s = (vec2(px) + 0.5) / u_s - u_p.xy; return vec3(s * z / u_p.z, z); }\n"
/* how much of light i arrives at w: soft where what stands in between is far away */
"float arrives(int i, sampler2D m, vec3 w, vec3 n, float turn) {\n"
"  vec4 p = vec4(w, 1.0); float persp = u_at[i].w < 2.5 ? 1.0 : 0.0, far = dot(u_row[i * 4 + 3], p); if (persp > 0.5 && far < 60.0) return 1.0;\n"
"  vec2 q = vec2(dot(u_row[i * 4], p), dot(u_row[i * 4 + 1], p)) / far; float rim = max(abs(q.x), abs(q.y)); if (rim > 0.975) return 1.0;\n"
"  float here = persp > 0.5 ? far : dot(u_row[i * 4 + 2], p) * 16000.0, texel = persp > 0.5 ? far * 2.75 / 512.0 : 1.0 / (length(u_row[i * 4].xyz) * 512.0), there = here - 7.0 - texel * 2.2;\n"
"  vec2 at = q * 0.5 + 0.5, cell = vec2(i & 3, i >> 2); const vec2 s = vec2(0.25, 1.0 / 3.0); float size = u_tone[i].w, near = 0.0, hit = 0.0, r0 = persp > 0.5 ? clamp(size * 0.35 / texel, 3.0, 26.0) : 6.0;\n"
"  for (int k = 0; k < 14; k++) { float a = float(k) * 2.399963 + turn, r = sqrt((float(k) + 0.5) / 14.0) * r0 / 1024.0; float d = textureLod(m, (clamp(at + vec2(cos(a), sin(a)) * r, 0.001, 0.999) + cell) * s, 0.0).r; if (d >= 1.0) continue; d = persp > 0.5 ? 20.0 / (1.0 - d) : d * 16000.0; if (d < there) { near += d; hit += 1.0; } }\n"
"  if (hit < 0.5) return 1.0; near /= hit;\n"
"  float blur = clamp((persp > 0.5 ? size * (here - near) / near : (here - near) * (u_own > 0 ? 0.085 : 0.03)) / texel, 1.3, 30.0), lit = 0.0;\n"
"  for (int k = 0; k < 28; k++) { float a = float(k) * 2.399963 + turn, r = sqrt((float(k) + 0.5) / 28.0) * blur / 1024.0; float d = textureLod(m, (clamp(at + vec2(cos(a), sin(a)) * r, 0.001, 0.999) + cell) * s, 0.0).r; d = d >= 1.0 ? 1e9 : persp > 0.5 ? 20.0 / (1.0 - d) : d * 16000.0; lit += d < there ? 0.0 : 1.0; }\n"
"  return mix(lit / 28.0, 1.0, smoothstep(0.88, 0.975, rim));\n"
"}\n"
"float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1, 0), vec2(127.1, 311.7)), dot(i + vec2(0, 1), vec2(127.1, 311.7)), dot(i + 1.0, vec2(127.1, 311.7)))) * 43758.5453); return mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y); }\n"
/* what is left of the sun behind coloured glass: pink, yellow and pale pieces with lead between them */
"vec3 glass(vec2 p, float e) { vec2 c = p / 74.0, i = floor(c), best = vec2(9.0); float id = 0.0;\n"
"  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = i + vec2(x, y); vec2 h = fract(sin(vec2(dot(g, vec2(127.1, 311.7)), dot(g, vec2(269.5, 183.3)))) * 43758.5453); float d = length(g + 0.2 + 0.6 * h - c); if (d < best.x) { best.y = best.x; best.x = d; id = h.x; } else best.y = min(best.y, d); }\n"
"  vec3 a = id < 0.42 ? vec3(1.30, 0.42, 2.10) : id < 0.72 ? vec3(1.30, 1.35, 0.62) : id < 0.88 ? vec3(1.10, 1.20, 1.60) : vec3(0.65, 0.60, 2.30); float w = e / 74.0; return mix(a * mix(0.35, 1.0, smoothstep(0.03, 0.10 + w, best.y - best.x)), vec3(1.20, 0.75, 1.50), clamp(w * 0.9 - 0.1, 0.0, 0.8)); }\n"
"float runs(vec2 g) {\n"        /* water on the glass: drops that find their way down and leave a trail, and small ones that stay */
"  float r = 0.0;\n"
"  for (int k = 0; k < 2; k++) { float w = k == 0 ? 47.0 : 29.0, c = g.x / w + float(k) * 0.37, i = floor(c); vec3 a = fract(sin(vec3(i * 12.9 + float(k) * 7.7, i * 78.2 + 3.1, i * 37.7 + 9.4)) * 43758.5453); if (u_rainy < 1.5 && a.z > 0.62) continue;\n"
"    float len = 420.0 + 380.0 * a.x, t = u_time * (70.0 + 130.0 * a.y) * (0.7 + 0.3 * u_rainy); t += 26.0 * sin(t * 0.021 + a.x * 9.0); float d = mod(t + a.z * len, len) - (g.y + 260.0), x = (fract(c) - 0.5 - 0.20 * sin(g.y * 0.031 + a.x * 30.0) - 0.07 * sin(g.y * 0.087 + a.y * 20.0)) * w;\n"
"    r = max(r, 1.0 - smoothstep(4.0, 11.0, length(vec2(x, d * (d > 0.0 ? 0.55 : 1.0))))); if (d > 0.0) r = max(r, 0.75 * (1.0 - smoothstep(1.5, 6.5, abs(x))) * exp(-d / 150.0)); }\n"
"  for (int k = 0; k < 3; k++) { float cs = k == 0 ? 37.0 : k == 1 ? 25.0 : 17.0; vec2 c = mat2(0.87, 0.49, -0.49, 0.87) * g / cs + float(k) * 4.3; if (k == 1) c = c.yx; vec2 i = floor(c); vec3 a = fract(sin(vec3(dot(i, vec2(127.1, 311.7)), dot(i, vec2(269.5, 183.3)), dot(i, vec2(419.2, 371.9))) + float(k) * 5.3) * 43758.5453); if (fract(a.x * 17.3 + a.y * 9.1) > 0.42) continue; float age = fract(u_time * (0.03 + 0.07 * a.z) + a.x), size = (0.11 + 0.17 * a.y * a.y) * smoothstep(0.0, 0.03, age) * (1.0 - smoothstep(0.9, 1.0, age)); r = max(r, 0.8 * (1.0 - smoothstep(size * 0.45, size + 0.03, length(c - i - 0.28 - 0.44 * a.xy)))); }\n"
"  return r;\n"
"}\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float z = away(px); if (z > 9e5) discard;\n"
"  vec3 at = seen(px, z), w = u_back * (at - u_t); float zl = away(px - ivec2(1, 0)), zr = away(px + ivec2(1, 0)), zu = away(px - ivec2(0, 1)), zd = away(px + ivec2(0, 1)), zl2 = away(px - ivec2(2, 0)), zr2 = away(px + ivec2(2, 0)), zu2 = away(px - ivec2(0, 2)), zd2 = away(px + ivec2(0, 2));\n"
"  vec4 off = abs(2.0 / vec4(zl, zr, zu, zd) - 1.0 / vec4(zl2, zr2, zu2, zd2) - 1.0 / z);\n"
"  vec3 dx = off.y < off.x ? seen(px + ivec2(1, 0), zr) - at : at - seen(px - ivec2(1, 0), zl), dy = off.w < off.z ? seen(px + ivec2(0, 1), zd) - at : at - seen(px - ivec2(0, 1), zu);\n"
"  vec3 n = cross(dy, dx); n = dot(n, n) > 0.0 ? normalize(n) : vec3(0.0, 0.0, -1.0); if (dot(n, at) > 0.0) n = -n; n = normalize(transpose(u_r) * n);\n"
"  bool card = (zl == z || zr == z) && (zu == z || zd == z); { vec2 e = (vec2(px) + 0.5) / u_s; for (int i = 0; i < u_nheld; i++) if (all(greaterThan(e, u_held[i].xy)) && all(lessThan(e, u_held[i].zw)) && abs(z - u_heldz[i]) < 40.0) card = true; } float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;\n"
"  vec3 m = u_amb;\n"
"  for (int i = 0; i < u_n; i++) {\n"
"    int kind = int(u_at[i].w + 0.5); vec3 l = kind == 3 ? u_sun : u_at[i].xyz - w; float d = length(l), k, f = u_fall[i]; vec3 tint = vec3(1.0); l /= d;\n"
"    float face = card ? 0.80 : max(dot(n, l), 0.0);\n"
"    if (kind == 0) k = (0.30 + 0.70 * face) / (1.0 + d * d / f);\n"
"    else if (kind == 1) { float s = dot(-l, normalize(vec3(u_row[i * 4 + 3].x, 0.0, u_row[i * 4 + 3].z))); k = (0.35 + 0.65 * face) * (0.35 + 0.65 * max(s, 0.0)) / (1.0 + d * d / f); }\n"
"    else if (kind == 2) k = (0.25 + 0.75 * face) / (1.0 + d * d / f);\n"
"    else {\n"          /* where the way to the sun leads through a window */
"      k = 0.0; for (int j = 0; j < u_panes; j++) {\n"
"        vec3 side = vec3(u_ps[j].x, 0.0, u_ps[j].y), out_ = vec3(u_ps[j].y, 0.0, -u_ps[j].x); float c = dot(u_sun, out_); if (c < 0.02) continue; float t = dot(u_pc[j].xyz - w, out_) / c; if (t < 0.0) continue;\n"
"        vec3 q = w + u_sun * t - u_pc[j].xyz; vec2 a = abs(vec2(dot(q, side), q.y)), h = u_ps[j].zw; float e = 4.0 + t * 0.013;\n"
"        vec2 b = (1.0 - smoothstep(h - e, h + e, a)) * smoothstep(20.0 - e, 20.0 + e, a); float in_ = b.x * b.y * smoothstep(0.02, 0.25, c);\n"
"        if (u_pc[j].w > 0.5) { vec2 g = vec2(dot(q, side), q.y); float r = length(vec2(g.x, min(g.y + h.y - h.x, 0.0))); in_ = (1.0 - smoothstep(h.x - e, h.x + e, r)) * (1.0 - smoothstep(h.y - e, h.y + e, g.y)) * smoothstep(0.02, 0.25, c); if (in_ > k) tint = glass(g + u_pc[j].z, e); }\n"
"        if (u_rainy > 0.5 && in_ > 0.0) in_ *= 0.92 - 0.45 * runs(vec2(dot(q, side), q.y));\n"
"        k = max(k, in_); }\n"
"      k *= card ? 0.8 : smoothstep(0.0, 0.35, face) * (0.55 + 0.45 * face);\n"
"    }\n"
"    if (k < 0.003) continue;\n"
"    k *= arrives(i, u_walls, w + (card ? l * 60.0 : n * 5.0), n, turn); if (u_hascards > 0 && !card) k *= u_own > 0 ? mix(1.0, arrives(u_own, u_cards, w + n * 3.0, n, turn), 0.80) : arrives(i, u_cards, w + n * 3.0, n, turn);\n"
"    m += u_tone[i].rgb * k * tint;\n"
"  }\n"
/* under his feet it is always a little darker */
"  if (!card) for (int i = 0; i < u_feet; i++) { vec3 q = w - u_foot[i].xyz; if (abs(q.y) < 30.0) m *= 1.0 - 0.34 * exp(-dot(q.xz, q.xz) / (u_foot[i].w * u_foot[i].w)); }\n"
"  vec4 was = texelFetch(u_color, px - ivec2(u_org), 0); vec3 c = was.rgb * m;\n"
/* the windows that are in sight: rain runs down them, and lightning lights them up */
"  if (u_rainy > 0.5 && !card) for (int j = 0; j < u_panes; j++) {\n"
"    vec3 side = vec3(u_ps[j].x, 0.0, u_ps[j].y), out_ = vec3(u_ps[j].y, 0.0, -u_ps[j].x), q = w - u_pc[j].xyz; vec2 g = vec2(dot(q, side), q.y); if (abs(dot(q, out_)) > 45.0 || dot(n, out_) > -0.8 || any(greaterThan(abs(g), u_ps[j].zw * vec2(1.12, 1.40)))) continue;\n"
"    float high = max(was.r, max(was.g, was.b)), pane = (u_pc[j].w > 0.1 ? 1.0 - smoothstep(0.34, 0.46, (high - min(was.r, min(was.g, was.b))) / max(high, 0.01)) : smoothstep(-0.03, 0.03, was.b - was.r)) * smoothstep(0.16, 0.30, dot(was.rgb, vec3(0.3, 0.59, 0.11))); if (pane <= 0.0) continue;\n"
"    float r = runs(g); vec2 d = vec2(runs(g + vec2(4.0, 0.0)) - r, runs(g + vec2(0.0, 4.0)) - r); float shine = clamp(d.x * 0.5 + d.y, -0.8, 1.0), lum = dot(m, vec3(0.333));\n"
"    vec3 wet = c * (0.90 - 0.26 * r) + lum * vec3(0.52, 0.58, 0.64) * max(shine, 0.0) - lum * 0.14 * max(-shine, 0.0); wet += u_flash * vec3(0.62, 0.68, 0.86) * (0.85 - 0.35 * r); c = mix(c, max(wet, vec3(0.0)), pane);\n"
"  }\n"
"  if (u_fire > 0.0 && !card) { vec3 side = vec3(u_grate.x, 0.0, u_grate.y), in_ = vec3(-u_grate.y, 0.0, u_grate.x);\n"
/* a closed stove glows through its slits */
"    if (u_grate.w > 0.5) { vec3 p = w - u_hearth.xyz; vec2 f = vec2(dot(p, side) / u_hearth.w, -p.y / u_grate.z); if (abs(dot(p, in_)) < 30.0 && dot(n, in_) > 0.8 && abs(f.x) < 1.0 && f.y > 0.0 && f.y < 1.0) {\n"
"      float gap = 1.0 - smoothstep(0.12, 0.42, dot(was.rgb, vec3(0.3, 0.59, 0.11))), g = noise(vec2(f.x * 4.0, f.y * 3.0 - u_time * 1.3)); c += mix(vec3(0.85, 0.22, 0.03), vec3(1.0, 0.62, 0.20), g) * (0.35 + 0.65 * g) * gap * u_fire * (1.0 - smoothstep(0.7, 1.0, abs(f.x))) * (1.0 - f.y * 0.5); } }\n"
"  }\n"
"  vec3 over = max(c - 0.80, 0.0); c = min(c, 0.80) + 0.20 * (1.0 - exp(-over / 0.30)); \n"       /* nothing is blown out */
"  o = vec4(c, was.a);\n"
"}\n";

static int init(void) {
    static int done; int i, k; if (done) return done > 0; done = -1;
    prog = glr_program(VS, FS, "light in the house"); mprog = glr_program(MVS, MFS, "what a light in the house sees"); if (!prog || !mprog) return 0;
    gl.GenVertexArrays(1, &vao);
    for (i = 0; i < 2; i++) {
        GLuint *a = i ? &dvao : &svao, *b = i ? &dvbo : &svbo;
        gl.GenVertexArrays(1, a); gl.BindVertexArray(*a); gl.GenBuffers(1, b); gl.BindBuffer(GL_ARRAY_BUFFER, *b);
        gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(wall_t), (void *)0); gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(wall_t), (void *)offsetof(wall_t, u)); gl.VertexAttribIPointer(2, 1, GL_UNSIGNED_INT, sizeof(wall_t), (void *)offsetof(wall_t, page));
        for (k = 0; k < 3; k++) gl.EnableVertexAttribArray((GLuint)k);
        gl.GenTextures(1, &atlas[i]); gl.BindTexture(GL_TEXTURE_2D, atlas[i]); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, TILE * 4, TILE * 3);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.GenFramebuffers(1, &afbo[i]); gl.BindFramebuffer(GL_FRAMEBUFFER, afbo[i]); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, atlas[i], 0);
    }
    gl.GenFramebuffers(1, &cfbo); done = 1; return 1;
}
/* ------------------------------------------------------------ the greenhouse */
/* It is all glass, so the farm's own sun shines in there (sun.c); here are the bars that hold the glass, a gable roof the game never shows, and the night. */
int glass_ready(void) { return gpu_gl && port_rooms && FARM_LOADED && RD16(AREA_PLACE) == 6 && (RD32(AREA_MAP) & ~3u) == 124; }
static int bar(wall_t *w, int n, float x0, float y0, float z0, float x1, float y1, float z1, float r) {        /* two crossed strips: from every side about as wide */
    float d[3] = { x1 - x0, y1 - y0, z1 - z0 }, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), a[3], b[3], h; static const u8 six[6] = { 0, 1, 2, 2, 1, 3 }; int i, k, s; for (i = 0; i < 3; i++) d[i] /= l;
    h = hypotf(d[0], d[2]); if (h < 0.1f) { a[0] = a[2] = 0.7071f; a[1] = 0; } else { a[0] = d[2] / h; a[1] = 0; a[2] = -d[0] / h; } b[0] = d[1] * a[2] - d[2] * a[1]; b[1] = d[2] * a[0] - d[0] * a[2]; b[2] = d[0] * a[1] - d[1] * a[0];
    for (s = 0; s < 2; s++) for (k = 0; k < 6; k++) { const float *q = s ? b : a; float e = six[k] & 1 ? r : -r; int far_ = six[k] >> 1; w[n++] = (wall_t){ (far_ ? x1 : x0) + q[0] * e, (far_ ? y1 : y0) + q[1] * e, (far_ ? z1 : z0) + q[2] * e, 0, 0, 0xFFFFFFFFu }; }
    return n;
}
int glass_frame(wall_t **out) {
    static wall_t w[1200]; static int n; static const float X[] = { -2160, -1025, 95, 1216, 2400 }, Z[] = { -2000, -1025, -100, 825, 1760 }; const float top = -1200, ridge = -1980, mid = -120; int i, k;
    if (!n) {
        for (i = 0; i < 5; i++) { for (k = 0; k < 2; k++) n = bar(w, n, X[i], 0, k ? 1760.0f : -2000.0f, X[i], top, k ? 1760.0f : -2000.0f, 42); n = bar(w, n, k ? X[0] : X[4], 0, Z[i], k ? X[0] : X[4], top, Z[i], 42); n = bar(w, n, X[4], 0, Z[i], X[4], top - (ridge - top) * -(1 - fabsf(Z[i] - mid) / 1880), Z[i], 42); n = bar(w, n, X[0], top, Z[i], X[0], top + (ridge - top) * (1 - fabsf(Z[i] - mid) / 1880), Z[i], 30); }
        for (i = 0; i < 9; i++) { float x = i & 1 ? (X[i / 2] + X[i / 2 + 1]) / 2 : X[i / 2], r = i & 1 ? 17.0f : 36.0f; n = bar(w, n, x, top, -2000, x, ridge, mid, r); n = bar(w, n, x, top, 1760, x, ridge, mid, r); }        /* rafters */
        n = bar(w, n, X[0], ridge, mid, X[4], ridge, mid, 46); for (k = 0; k < 2; k++) { float z = k ? 1760.0f : -2000.0f; n = bar(w, n, X[0], top, z, X[4], top, z, 42); n = bar(w, n, X[0], (top + ridge) / 2, (z + mid) / 2, X[4], (top + ridge) / 2, (z + mid) / 2, 20); n = bar(w, n, X[0], -50, z, X[4], -50, z, 50); n = bar(w, n, X[k * 4], top, -2000, X[k * 4], top, 1760, 42); n = bar(w, n, X[k * 4], -50, -2000, X[k * 4], -50, 1760, 50); }
    }
    *out = w; return n;
}
void glass_dim(const view_t *v, GLuint fbo) {
    static const char *DF = "#version 450 core\nuniform vec3 u_take; out vec4 o; void main() { o = vec4(u_take, 1.0); }\n"; static GLuint p, va; static int bad, fixed = -2; int i, w = RD16(WEATHER); float t, day, late, c[3];
    static const float night[3] = { 0.34f, 0.41f, 0.62f }, gold[3] = { 1.0f, 0.88f, 0.74f }, gray[3] = { 0.80f, 0.83f, 0.87f };
    if (bad) return; if (!p) { if (!(p = glr_program(VS, DF, "night in the greenhouse"))) { bad = 1; return; } gl.GenVertexArrays(1, &va); }
    if (fixed == -2) fixed = getenv("HMBTN_ROOMTIME") ? atoi(getenv("HMBTN_ROOMTIME")) : -1;
    t = fixed >= 0 ? (float)fixed : (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)); day = smooth(290, 400, t) * (1 - smooth(1040, 1150, t)); late = fmaxf(smooth(930, 1060, t), 1 - smooth(340, 460, t));
    for (i = 0; i < 3; i++) { float d = (w ? gray[i] : 1) * (1 + (gold[i] - 1) * late * (w ? 0.3f : 1)); c[i] = night[i] + (d - night[i]) * day; if (indoors_glass() == 2 && port_storm) c[i] += ((i == 2 ? 1.0f : 0.92f) - c[i]) * fminf(storm_flash, 1); }
    if (c[0] > 0.995f && c[2] > 0.995f) return;
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(v->x1 * v->s, v->y1 * v->s, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s); gl.UseProgram(p); gl.Uniform3f(gl.GetUniformLocation(p, "u_take"), c[0], c[1], c[2]);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE); gl.BindVertexArray(va); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_BLEND); gl.DepthMask(1);
}
int rooms_ready(void) { return gpu_gl && port_rooms && FARM_LOADED && room() >= 0 && init(); }

/* a light looks along f; a and b lie across */
static void look(light_t *l, const float *f, const float *a, const float *b) {
    int i; const float *row[4] = { a, b, f, f }; float at;
    for (i = 0; i < 4; i++) { float k = i < 2 ? 1 / WIDE : 1; at = row[i][0] * l->at[0] + row[i][1] * l->at[1] + row[i][2] * l->at[2]; l->row[i][0] = row[i][0] * k; l->row[i][1] = row[i][1] * k; l->row[i][2] = row[i][2] * k; l->row[i][3] = -at * k - (i == 2 ? 20 : 0); }
}
static void look_sun(light_t *l, const float *c, float reach) {
    float u[3], v[3], h = hypotf(sun_dir[0], sun_dir[2]); int i; const float *d = sun_dir; memset(l->row, 0, sizeof l->row);
    u[0] = d[2] / h; u[1] = 0; u[2] = -d[0] / h; v[0] = d[1] * u[2] - d[2] * u[1]; v[1] = d[2] * u[0] - d[0] * u[2]; v[2] = d[0] * u[1] - d[1] * u[0];
    for (i = 0; i < 3; i++) { l->row[0][i] = u[i] / reach; l->row[1][i] = v[i] / reach; l->row[2][i] = -d[i] / DEEP; l->row[0][3] -= u[i] * c[i] / reach; l->row[1][3] -= v[i] * c[i] / reach; l->row[2][3] += d[i] * c[i] / DEEP; }
    l->row[2][3] += 0.5f; l->row[3][3] = 1;
}

/* how bright the floor is on the whole by these lights, without what stands in the way */
static float floor_light(const light_t *l, int n) {
    int i, j, k; float sum = 0; if (!cur.n) return 1;
    for (j = 0; j < 36; j++) {
        float x = cur.lo[0] + (cur.hi[0] - cur.lo[0]) * (0.14f + 0.144f * (j % 6)), z = cur.lo[2] + (cur.hi[2] - cur.lo[2]) * (0.14f + 0.144f * (j / 6));
        for (i = 0; i < n; i++) {
            float a[3] = { l[i].at[0] - x, l[i].at[1], l[i].at[2] - z }, d = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), face = -a[1] / d, q, tone = 0; for (k = 0; k < 3; k++) tone += l[i].tone[k] / 3;
            if (l[i].kind == LAMP) q = 0.30f + 0.70f * face;
            else if (l[i].kind == PANE) { const float *r = l[i].row[3]; float h = hypotf(r[0], r[2]); q = (0.35f + 0.65f * face) * (0.35f + 0.65f * fmaxf(-(a[0] * r[0] + a[2] * r[2]) / (h * d), 0)); }
            else continue;
            sum += tone * q / (1 + d * d / l[i].fall);
        }
    }
    return sum / 36;
}
/* He carries a lantern in the mines: it hangs a little before and above him and comes along softly.
 * There is no day down there; what it does not reach is nearly dark. */
#define HERO 0x80071B00u
static struct { float at[3], sway; u32 last; int map; } lantern;
int cave_here(void) { int p = RD16(AREA_PLACE); return FARM_LOADED && (p == 17 || p == 18 || (p >= 56 && p <= 66) || (p >= 68 && p <= 77)); }
static void lantern_step(void) {
    float x = (float)(s32)RD32(HERO), y = (float)(s32)RD32(HERO + 4), z = (float)(s32)RD32(HERO + 8), to[3], d = 0, k; int i, m = (int)RD32(AREA_MAP); u32 dt = vblank_count - lantern.last; if (!dt && lantern.map == m) return;
    lantern.last = vblank_count; if (dt > 30) dt = 30; to[0] = x + 145; to[1] = y - 580; to[2] = z + 30; for (i = 0; i < 3; i++) d += fabsf(to[i] - lantern.at[i]);
    if (lantern.map != m || d > 900) memcpy(lantern.at, to, sizeof to); lantern.map = m; k = 1 - powf(0.72f, (float)dt); lantern.sway += ((d > 40 ? 1.0f : 0) - lantern.sway) * (1 - powf(0.95f, (float)dt)); for (i = 0; i < 3; i++) lantern.at[i] += (to[i] - lantern.at[i]) * k;
}
/* His shadow does not come from that point: so near above his head it would throw a blob that swings about. Like the sun's it comes from one side always, and he throws his own outline. */
static const float LANTERN[3] = { 0.660f, -0.732f, 0.165f };
int rooms_lantern(float at[3], float *reach, float tone[3]) {
    static const float warm[3] = { 1.42f, 1.10f, 0.70f }; int i, me; float t = (vblank_count % 1000000) / 60.0f, f; if (!rooms_ready() || (me = room()) < 0 || !(ROOM[me].look & MINE)) return 0;
    lantern_step(); f = 1 + 0.018f * sinf(t * 7.3f) * sinf(t * 2.9f) + 0.012f * sinf(t * 15.1f); memcpy(at, lantern.at, 12); at[0] += 16 * lantern.sway * sinf(t * 5.2f); at[2] += 16 * lantern.sway * sinf(t * 4.7f + 1); *reach = 1.25e6f; for (i = 0; i < 3; i++) tone[i] = warm[i] * f; return 1;
}
static float flash;                         /* the lightning outside */
int rooms_buried(void) { int i = room(); return i >= 0 && (ROOM[i].look & (CELLAR | MINE)); }
float rooms_window(float pick) {            /* which way one of its windows looks */
    float at = 0.6f, r = pick; int i, n = 0, h = house(); for (i = 0; i < NFIX; i++) if (FIXTURE[i].map == h && FIXTURE[i].kind != LAMP && (FIXTURE[i].kind == PANE || FIXTURE[i].kind == HOLE)) { n++; r = r * 7.31f + 0.37f; r -= floorf(r); if (r * n < 1) at = atan2f(-FIXTURE[i].side[0], FIXTURE[i].side[1]); }
    return at;
}
static int lights(light_t *l, float *amb) {
    if (ROOM[room()].look & MINE) { static const float dark[3] = { 0.255f, 0.275f, 0.35f }, down[3] = { 0, 1, 0 }, ax[3] = { 1, 0, 0 }, az[3] = { 0, 0, 1 }; memset(l, 0, sizeof *l); l->kind = LAMP; burning = 0; memcpy(amb, dark, sizeof dark); rooms_lantern(l->at, &l->fall, l->tone); l->size = 26; l->clip = 25; l->cut[3] = 1; look(l, down, ax, az); return 1; }
    static int fixed = -2, said; int i, k, n = 0, me = room(), h = house(), w = RD16(WEATHER), look_ = ROOM[me].look, mine = h < 92, sunny = 0; float t, day, lamp, fire, clear = w == 0 ? 1.0f : w == 1 || w == 2 ? 0.55f : 0.35f, now = (vblank_count % 1000000) / 60.0f, gain, dusk, cut[4] = { 0, 0, 0, 1 };
    if (fixed == -2) fixed = getenv("HMBTN_ROOMTIME") ? atoi(getenv("HMBTN_ROOMTIME")) : -1;       /* tests */
    t = fixed >= 0 ? (float)fixed : (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE));
    burning = 0; day = smooth(285, 390, t) * (1 - smooth(1000, 1110, t)); dusk = lamp = fmaxf(1 - smooth(300, 350, t), smooth(960, 1060, t)); lamp = fmaxf(lamp, 0.75f * (1 - clear) * day); fire = dusk;
    if ((RD16(0x80070CF2u) & 3) == 1) fire = 0;       /* not in summer */
    if (look_ & CELLAR) { day = 0; lamp = 1; } if (look_ & SMITH) fire = fmaxf(smooth(420, 480, t) * (1 - smooth(1200, 1290, t)), 0.35f);
    { static const float dark[3] = { 0.48f, 0.48f, 0.57f }, light[3] = { 0.55f, 0.57f, 0.63f }; for (i = 0; i < 3; i++) amb[i] = dark[i] + (light[i] - dark[i]) * day * (0.55f + 0.45f * clear); }
    for (i = 0; i < NFIX && n < LIGHTS; i++) {
        const fixture_t *f = &FIXTURE[i]; light_t *q = &l[n]; static const float down[3] = { 0, 1, 0 }, ax[3] = { 1, 0, 0 }, az[3] = { 0, 0, 1 }; if (f->map != h) continue;
        if (f->kind == PANE || f->kind == HOLE || f->kind == STAINED) if (sun_dir[0] * f->side[1] - sun_dir[2] * f->side[0] > 0.02f) { sunny = 1; if (f->side[1] < 0) { cut[0] = 1; cut[3] = -f->c[0] - 90; } }
        memset(q, 0, sizeof *q); q->kind = f->kind; memcpy(q->at, f->c, sizeof q->at); q->clip = 1; q->cut[3] = 1;
        if (f->kind == LAMP) {
            static const float warm[3] = { 0.98f, 0.78f, 0.50f }, white[3] = { 0.86f, 0.86f, 0.82f }, sky[3] = { 0.27f, 0.27f, 0.27f }; const float *burn = look_ & COLD ? white : warm;
            for (k = 0; k < 3; k++) q->tone[k] = burn[k] * (f->map == 88 && f->c[2] < 0 ? 0.80f : 1) * lamp + sky[k] * day * (1 - lamp) * (0.6f + 0.4f * clear);
            q->size = 45 + 90 * day * (1 - lamp); q->fall = f->c[1] < -1600 ? 7.0e6f : 3.4e6f; look(q, down, ax, az);
        } else if (f->kind == TABLE || f->kind == CANDLE) {
            float b = f->kind == TABLE ? 0.62f * dusk : 0.50f * (0.45f + 0.55f * dusk) * (0.92f + 0.05f * sinf(now * 6.1f + f->c[0]) + 0.04f * sinf(now * 13.7f)); if (b <= 0) continue;
            q->tone[0] = b; q->tone[1] = 0.76f * b; q->tone[2] = 0.46f * b; q->size = 30; q->fall = 3.0e5f; q->clip = 190; look(q, down, ax, az); q->kind = FIRE;
        } else if (f->kind == PANE) {
            float in[3] = { -f->side[1], 0, f->side[0] }, a[3] = { f->side[0], 0, f->side[1] }, dn[3], b[3]; const float c = 0.94f, s = 0.34f; if (day <= 0 && flash <= 0) continue;
            for (k = 0; k < 3; k++) { dn[k] = in[k] * c + (k == 1 ? s : 0); b[k] = -in[k] * s + (k == 1 ? c : 0); q->at[k] += in[k] * -60; }
            for (k = 0; k < 3; k++) q->tone[k] = (f->map == 88 && f->c[2] < 0 ? 0.62f : 1.30f) * (1 + 0.02f * k) * day * (0.5f + 0.5f * clear); q->size = 50; q->fall = 5.0e6f; look(q, dn, a, b);
        } else if (f->kind == FIRE || f->kind == STOVE) {
            float in[3] = { -f->side[1], 0, f->side[0] }, a[3] = { f->side[0], 0, f->side[1] }, k_ = fire * (0.86f + 0.10f * sinf(now * 9.1f) * sinf(now * 5.3f) + 0.07f * sinf(now * 17.0f)); if (fire <= 0) continue; burning = fire;
            if (f->kind == STOVE) k_ *= look_ & SMITH ? 0.75f : 0.5f;
            q->tone[0] = 1.45f * k_; q->tone[1] = 0.62f * k_; q->tone[2] = 0.16f * k_; q->size = 60; q->fall = 3.0e5f; q->at[1] = f->map == 88 ? -130 : -0.45f * f->half[1] - 30; for (k = 0; k < 3; k++) q->at[k] += in[k] * (f->map == 88 ? 46 : 60); look(q, in, a, down); q->kind = FIRE;
        } else continue;
        n++;
    }
    if (!mine) {            /* rooms are large and small, with many windows and with none: as bright on the whole as they should be */
        float want = ROOM[me].night + (ROOM[me].day * (0.90f + 0.10f * clear) - ROOM[me].night) * day, have = floor_light(l, n), a = (amb[0] + amb[1] + amb[2]) / 3; gain = have > 0.01f ? (want - a) / have : 1; gain = gain < 0.3f ? 0.3f : gain > 3 ? 3 : gain;
        for (i = 0; i < n; i++) if (l[i].kind != FIRE) for (k = 0; k < 3; k++) l[i].tone[k] *= gain;
    } else gain = 1;
    if (flash > 0) {        /* for a moment the windows are brighter than any lamp */
        static const float blue[3] = { 0.74f, 0.92f, 1.38f }; float each; int np = 0; for (i = 0; i < n; i++) np += l[i].kind == PANE; each = np ? 0.95f / powf((float)np, 0.8f) : 0; for (k = 0; k < 3; k++) amb[k] += 0.16f * blue[k] * flash; for (i = 0; i < n; i++) if (l[i].kind == PANE) for (k = 0; k < 3; k++) l[i].tone[k] += each * blue[k] * flash;
        if (sunny && n < LIGHTS) { light_t *q = &l[n++]; float mid[3] = { (cur.lo[0] + cur.hi[0]) / 2, -300, (cur.lo[2] + cur.hi[2]) / 2 }; memset(q, 0, sizeof *q); q->kind = SUN; q->fall = 1; q->clip = -1e9f; memcpy(q->cut, cut, sizeof cut); for (k = 0; k < 3; k++) q->tone[k] = 1.55f * blue[k] * flash; q->size = 20; look_sun(q, mid, hypotf(cur.hi[0] - cur.lo[0], cur.hi[2] - cur.lo[2]) / 2 + 300); }
    }
    if (getenv("HMBTN_ROOMLOG") && ++said % 150 == 1) rt_log("rooms: %d has %d lights, floor %.2f, gain %.2f, sun %d, first lamp %.2f, day %.2f lamp %.2f, box %.0f..%.0f %.0f..%.0f %.0f..%.0f\n", h, n, floor_light(l, n), gain, sunny, l[0].tone[0], day, lamp, cur.lo[0], cur.hi[0], cur.lo[1], cur.hi[1], cur.lo[2], cur.hi[2]);
    if (n < LIGHTS && day > 0 && w == 0 && sunny) {
        float mid[3] = { 0, -300, 0 }, reach = h == 80 ? 2700.0f : h == 84 ? 4000.0f : 5000.0f, low = fmaxf(1 - smooth(390, 560, t), smooth(870, 1010, t)); light_t *q = &l[n++]; memset(q, 0, sizeof *q); q->kind = SUN; q->fall = 1; q->clip = -1e9f; memcpy(q->cut, cut, sizeof cut);
        if (!mine) { mid[0] = (cur.lo[0] + cur.hi[0]) / 2; mid[2] = (cur.lo[2] + cur.hi[2]) / 2; reach = hypotf(cur.hi[0] - cur.lo[0], cur.hi[2] - cur.lo[2]) / 2 + 300; }
        q->tone[0] = 0.92f * day; q->tone[1] = (0.80f - 0.12f * low) * day; q->tone[2] = (0.58f - 0.26f * low) * day; q->size = 20; look_sun(q, mid, reach);
    }
    return n;
}

static void look_through(GLuint va, int count, const light_t *l, int n, int which) {
    int i; float far_[1] = { 1 };
    gl.BindFramebuffer(GL_FRAMEBUFFER, afbo[which]); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.ClearBufferfv(GL_DEPTH, 0, far_); if (!count) return;
    gl.Enable(GL_SCISSOR_TEST); gl.BindVertexArray(va);
    for (i = 0; i < n; i++) { gl.Viewport((i & 3) * TILE, (i >> 2) * TILE, TILE, TILE); gl.Scissor((i & 3) * TILE, (i >> 2) * TILE, TILE, TILE); gl.Uniform1f(gl.GetUniformLocation(mprog, "u_clip"), l[i].clip); gl.Uniform4fv(gl.GetUniformLocation(mprog, "u_cut"), 1, l[i].cut); gl.Uniform4fv(gl.GetUniformLocation(mprog, "u_row"), 4, l[i].row[0]); gl.DrawArrays(GL_TRIANGLES, 0, count); }
    gl.Disable(GL_SCISSOR_TEST);
}

#include "hearth.h"

void rooms_draw(u32 tmd, u32 sum, const view_t *v) {
    light_t l[LIGHTS]; float amb[3], a[LIGHTS * 4][4], fall[LIGHTS], foot[24][4]; const wall_t *c; float sun_was[3]; int own, i, k, n, extra, cards = 0, panes = 0, feet, x = v->x1 * v->s, y = v->y1 * v->s, w = (v->x2 - v->x1) * v->s, h = (v->y2 - v->y1) * v->s; GLuint f = glr_shown_fbo();
    static wall_t *all; static int cap; int log_on = getenv("HMBTN_ROOMLOG") && vblank_count % 200 < 2;
    if (painted_tmd != tmd || painted_map != (int)RD32(AREA_MAP)) hearth_area(tmd);
    if (cur.tmd != tmd || cur.sum != sum) { wall_t *p; cur.tmd = tmd; cur.sum = sum; cur.n = sun_faces(tmd, &p); gl.BindBuffer(GL_ARRAY_BUFFER, svbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *p * cur.n, p, GL_STATIC_DRAW);
        for (k = 0; k < 3; k++) { cur.lo[k] = 1e9f; cur.hi[k] = -1e9f; } for (i = 0; i < cur.n; i++) { const float *q = &p[i].x; for (k = 0; k < 3; k++) { cur.lo[k] = fminf(cur.lo[k], q[k]); cur.hi[k] = fmaxf(cur.hi[k], q[k]); } } free(p); rt_log("rooms: house %d, %d triangles\n", house(), cur.n / 3); }
    sun_clock(); memcpy(sun_was, sun_dir, sizeof sun_was); flash = indoors_glass() == 2 && port_storm ? storm_flash : 0; if (flash > 0) memcpy(sun_dir, storm_dir, sizeof sun_was); n = lights(l, amb); own = ROOM[room()].look & MINE ? n : 0;
    if (own) { memcpy(sun_dir, LANTERN, sizeof LANTERN); l[own] = l[0]; l[own].kind = SUN; l[own].clip = 0; look_sun(&l[own], (float[3]){ l[0].at[0] - 145, -100, l[0].at[2] - 30 }, 1100); }
    gl.Enable(0x3000); gl.Enable(0x3001); /* clip distance 0 */ gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_LESS); gl.Disable(GL_BLEND); gl.UseProgram(mprog); gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, glr_vram());
    look_through(svao, cur.n, l, n, 0);
    extra = sun_extra(v, &c); gl.BindVertexArray(dvao); gl.BindBuffer(GL_ARRAY_BUFFER, dvbo);
    if (extra) {        /* what is a model of its own: the bed, a door; into the same picture as the walls */
        gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *c * extra, c, GL_STREAM_DRAW); gl.BindFramebuffer(GL_FRAMEBUFFER, afbo[0]); gl.Enable(GL_SCISSOR_TEST);
        for (i = 0; i < n; i++) { gl.Viewport((i & 3) * TILE, (i >> 2) * TILE, TILE, TILE); gl.Scissor((i & 3) * TILE, (i >> 2) * TILE, TILE, TILE); gl.Uniform1f(gl.GetUniformLocation(mprog, "u_clip"), l[i].clip); gl.Uniform4fv(gl.GetUniformLocation(mprog, "u_cut"), 1, l[i].cut); gl.Uniform4fv(gl.GetUniformLocation(mprog, "u_row"), 4, l[i].row[0]); gl.DrawArrays(GL_TRIANGLES, 0, extra); }
        gl.Disable(GL_SCISSOR_TEST);
    }
    look_through(dvao, 0, l, n, 1); gl.Enable(GL_SCISSOR_TEST);
    for (i = own; i < n + (own > 0); i++) {        /* people: each light sees them from its own side */
        k = l[i].kind == SUN ? flats_cards(v, &c) : flats_cards_at(v, l[i].at, 6000, &c); if (k < 0) k = 0;
        if (k + 800 > cap) { cap = k + 1600; all = (wall_t *)realloc(all, sizeof *all * cap); } if (k) memcpy(all, c, sizeof *c * k); k += cat_cards(v, l[i].kind == SUN ? 0 : l[i].at, all + k, 600); k += cat_things(all + k, 200); if (k <= 0) continue; cards += k;
        gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *c * k, all, GL_STREAM_DRAW); gl.Viewport((i & 3) * TILE, (i >> 2) * TILE, TILE, TILE); gl.Scissor((i & 3) * TILE, (i >> 2) * TILE, TILE, TILE);
        gl.Uniform1f(gl.GetUniformLocation(mprog, "u_clip"), l[i].clip); gl.Uniform4fv(gl.GetUniformLocation(mprog, "u_cut"), 1, l[i].cut); gl.Uniform4fv(gl.GetUniformLocation(mprog, "u_row"), 4, l[i].row[0]); gl.DrawArrays(GL_TRIANGLES, 0, k);
    }
    gl.Disable(GL_SCISSOR_TEST); gl.Disable(0x3000); gl.Disable(0x3001); feet = flats_feet(foot, 24); feet += cat_foot(foot + feet, 24 - feet);
    if (w != W || h != H) { if (t_col) gl.DeleteTextures(1, &t_col); gl.GenTextures(1, &t_col); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); W = w; H = h; }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, f); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.BlitFramebuffer(x, y, x + w, y + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (log_on) rt_log("rooms: %d lights, %d corners of things, %d of cards, %d feet, first at %.0f %.0f %.0f\n", n, extra, cards, feet, feet ? foot[0][0] : 0, feet ? foot[0][1] : 0, feet ? foot[0][2] : 0);
    gl.BindFramebuffer(GL_FRAMEBUFFER, f); gl.Viewport(x, y, w, h); gl.UseProgram(prog);
#define U(name) gl.GetUniformLocation(prog, name)
    gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.UniformMatrix3fv(U("u_back"), 1, 0, v->back); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform1f(U("u_s"), (float)v->s);
    gl.Uniform3f(U("u_amb"), amb[0], amb[1], amb[2]); gl.Uniform3f(U("u_sun"), sun_dir[0], sun_dir[1], sun_dir[2]); gl.Uniform1i(U("u_n"), n); gl.Uniform1i(U("u_own"), own); gl.Uniform1i(U("u_nheld"), glr_nheld); if (glr_nheld) { float r[GLR_HELD][4], z[GLR_HELD]; for (i = 0; i < glr_nheld; i++) { for (k = 0; k < 4; k++) r[i][k] = glr_held[i][k] + (k & 1 ? 0 : glr_margin) + (k < 2 ? -8 : 8); z[i] = glr_held[i][4]; } gl.Uniform4fv(U("u_held"), glr_nheld, r[0]); gl.Uniform1fv(U("u_heldz"), glr_nheld, z); } n += own > 0; gl.Uniform1i(U("u_hascards"), cards); gl.Uniform1i(U("u_feet"), feet); if (feet) gl.Uniform4fv(U("u_foot"), feet, foot[0]);
    for (i = 0; i < n; i++) for (k = 0; k < 4; k++) memcpy(a[i * 4 + k], l[i].row[k], sizeof a[0]); if (n) gl.Uniform4fv(U("u_row"), n * 4, a[0]);
    for (i = 0; i < n; i++) { memcpy(a[i], l[i].at, 12); a[i][3] = (float)l[i].kind; } if (n) gl.Uniform4fv(U("u_at"), n, a[0]);
    for (i = 0; i < n; i++) { for (k = 0; k < 3; k++) a[i][k] = l[i].tone[k] * AMT(ROOMS); a[i][3] = l[i].size; } if (n) gl.Uniform4fv(U("u_tone"), n, a[0]); for (i = 0; i < n; i++) fall[i] = l[i].fall; if (n) gl.Uniform1fv(U("u_fall"), n, fall);
    { float pc[PANES][4], ps[PANES][4], hearth[4] = { 0 }, grate[4] = { 1, 0, 1, 0 };
      for (i = 0; i < NFIX; i++) { const fixture_t *q = &FIXTURE[i]; if (q->map != house()) continue;
          if (q->kind == FIRE || q->kind == STOVE) { memcpy(hearth, q->c, 12); hearth[1] += 30; if (q->kind == STOVE) hearth[1] = q->c[1]; hearth[3] = q->half[0]; grate[0] = q->side[0]; grate[1] = q->side[1]; grate[2] = q->half[1]; grate[3] = q->kind == STOVE; }
          if ((q->kind == PANE || q->kind == HOLE || q->kind == STAINED) && panes < PANES) { memcpy(pc[panes], q->c, 12); pc[panes][3] = q->kind == STAINED ? 1.0f : q->map == 172 ? 0.25f : 0;        /* 0.25: its glass is painted cream, not blue */ memcpy(ps[panes], q->side, 8); memcpy(&ps[panes][2], q->half, 8); panes++; } }
      gl.Uniform1i(U("u_panes"), panes); if (panes) { gl.Uniform4fv(U("u_pc"), panes, pc[0]); gl.Uniform4fv(U("u_ps"), panes, ps[0]); } gl.Uniform4fv(U("u_hearth"), 1, hearth); gl.Uniform4fv(U("u_grate"), 1, grate); }
    gl.Uniform2f(U("u_org"), (float)x, (float)y); gl.Uniform2f(U("u_far"), (float)(v->x2 * v->s), (float)(v->y2 * v->s)); gl.Uniform1f(U("u_time"), (vblank_count % 60000) / 60.0f); gl.Uniform1f(U("u_fire"), burning); gl.Uniform1f(U("u_rainy"), (float)indoors_glass()); gl.Uniform1f(U("u_flash"), flash);
    gl.ActiveTexture(GL_TEXTURE4); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, atlas[0]); gl.ActiveTexture(GL_TEXTURE3); gl.BindTexture(GL_TEXTURE_2D, atlas[1]); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Disable(GL_BLEND);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); hearth_draw(v, x, y, w, h); gl.DepthMask(1); gl.DepthFunc(GL_ALWAYS); memcpy(sun_dir, sun_was, sizeof sun_was);
}
