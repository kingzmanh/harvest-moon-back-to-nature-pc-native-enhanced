/* rain.c: rain on the farm. Drops fall through the scene, slanted by the wind
 * (wind.c), and end where the ground, a roof or the pond is; there they
 * splash. The ground is wet, with puddles on the bare soil. */
#pragma once
#include "tree.h"
extern int port_rain;                       /* hmbtn.ini: 0 the game's own drops, 1 this rain on the farm */
void rain_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind);     /* the area from above: height, and bare soil / water / green / anything (4 bytes) */
int  rain_ready(void);                      /* does it rain in this scene? */
void rain_wet(const view_t *v);             /* the ground, before the grass stands on it */
void rain_kind(GLuint prog);                 /* u_kind (unit 6) and u_map: what lies where */
void rain_draw(const view_t *v);            /* the drops, when all else is drawn */
void rain_height(void);                     /* how high the ground lies, on unit 5 */
/* pools.c */
void pools_draw(const view_t *v, GLuint fbo, int w, int h);      /* puddles, when all that stands around them is drawn */
/* where the puddles lie: full(place) is higher the deeper the hollow. Loose, hoed earth drinks the water:
 * they draw back from the hoed squares of the field (soil_where: u_hoed, the corner of the first square and how many; u_squares) */
#define POOL_GLSL \
"layout(binding=13) uniform sampler2D u_squares; uniform vec4 u_hoed;\n" \
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n" \
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n" \
"vec4 cell(ivec2 n, uint s) { return rnd(uint(n.x + 20000) * 7919u + uint(n.y + 20000) * 104729u + s * 15485863u); }\n" \
"float bump(vec2 p) { ivec2 i = ivec2(floor(p)); vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(cell(i, 9u).x, cell(i + ivec2(1, 0), 9u).x, f.x), mix(cell(i + ivec2(0, 1), 9u).x, cell(i + ivec2(1, 1), 9u).x, f.x), f.y); }\n" \
/* how full the ground stands at a place: hollows of three sizes, thrown out at random */ \
"float hollows(vec2 p, float size, float often, uint s) {\n" \
"  float a = 0.0; ivec2 c = ivec2(floor(p / size));\n" \
"  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {\n" \
"    ivec2 n = c + ivec2(i, j); vec4 r = cell(n, s), e = cell(n, s + 7u); if (r.z > often) continue;\n" \
"    vec2 q = p - (vec2(n) + 0.12 + 0.76 * r.xy) * size; float t = e.x * 6.283; q = vec2(q.x * cos(t) + q.y * sin(t), q.y * cos(t) - q.x * sin(t)) / (size * vec2(mix(0.20, 0.44, e.y * e.y), mix(0.13, 0.27, e.z)));\n" \
"    a += exp(-dot(q, q) * 1.5);\n" \
"  }\n" \
"  return a;\n" \
"}\n" \
"float full(vec2 p) {\n" \
"  vec2 q = p + 70.0 * (vec2(bump(p / 260.0), bump(p / 260.0 + 31.7)) - 0.5) + 26.0 * (vec2(bump(p / 88.0 + 5.0), bump(p / 88.0 + 77.0)) - 0.5);\n" \
"  float most = 9.0; if (u_hoed.z > 0.0) { vec2 c = vec2(p.x - u_hoed.x, u_hoed.y - p.y) / 400.0; ivec2 n = ivec2(floor(c)); float near_ = 300.0;\n" \
"    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { ivec2 k = n + ivec2(i, j); if (k.x < 0 || k.y < 0 || k.x >= int(u_hoed.z) || k.y >= int(u_hoed.w) || texelFetch(u_squares, k, 0).r < 0.5) continue; near_ = min(near_, length(max(abs((c - vec2(k) - 0.5) * 400.0) - 185.0, 0.0))); }\n" \
"    if (near_ < 300.0) most = 0.05 + (near_ + 26.0 * (bump(p / 47.0) - 0.5)) / 105.0; }\n" \
"  return min(most, hollows(q, 1250.0, 0.66, 1u) + 0.95 * hollows(q, 640.0, 0.50, 2u) + 0.62 * hollows(q, 330.0, 0.22, 3u) + 0.16 * (bump(p / 47.0) - 0.5) + 0.07 * (bump(p / 17.0) - 0.5));\n" \
"}\n"
