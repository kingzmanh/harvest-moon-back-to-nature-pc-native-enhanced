/* snow.c, snowcaps.c: winter on the farm. Deep snow on the ground that keeps the
 * tracks of whoever walks through it, thick snow and icicles on the buildings,
 * real snowfall, and the crunch of every step. */
#pragma once
#include "sun.h"
extern int port_snow;                       /* hmbtn.ini: 0 the game's own white ground, 1 real snow on the farm */
int  snow_ready(void);                      /* is it winter in this scene? */
int  snow_falls(void);                      /* does it snow now: 0, 1 snow, 2 blizzard */
void snow_area(u32 tmd);
void snow_object(u32 ob, int back);         /* around the game's drawing of one object: old rims of snow that ours replaces */                    /* the area whose ground and roofs are covered */
void snow_step(const view_t *v);            /* once for every picture: new tracks */
void snow_draw(const view_t *v, int sunny, int trees);          /* ground, roofs, icicles */
void snow_fall(const view_t *v);            /* the flakes, when all else is drawn */
void snow_sound(s16 *pcm, int frames);      /* adds the steps */
/* snowcaps.c */
void caps_clear(void);
void caps_add(const float (*tri)[3], int n);        /* n corners of faces that look up: one building's */
void caps_done(void);
void caps_thing(int which, const wall_t *w, int n); /* a model of its own (a crate), in the world, every picture */
void caps_draw(const view_t *v, int sunny, int trees);
void icicles_draw(const view_t *v, int sunny);
/* snow.c, for both */
void snow_uniforms(GLuint prog, const view_t *v, int sunny, int trees);
void snow_anew(void);                       /* another save was loaded: no tracks, no heaps */
extern int snow_heaps;                      /* goes up when the ground was made anew, without heaps */
void snow_heap(float x, float z, float r, float high, float seed);      /* a lump lands: a little heap, and tracks under it are gone */
float snow_ground(float x, float z);         /* what the snow there lies on: a roof, if one is above */
float snow_melt(void);                      /* what is left of a heap's height since the last call: new snow evens it out */
float snow_untouched(float x, float z);      /* how deep it lay before any of it melted */
float snow_noise(float x, float z);         /* -1..1, slow waves */
/* the look of snow: the sun makes it warm and bright, what faces away or lies in the shadow takes the blue of the sky */
#define SNOW_GLSL \
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_sunny; uniform vec4 u_day; uniform vec4 u_oval[24]; uniform int u_ovals; layout(binding=10) uniform sampler2D u_grain;\n" /* u_day: sunlight, clouds, seconds, size of a dot */ \
SUN_GLSL TREE_SHADOW_GLSL \
"uint h1(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n" \
"vec4 h4(ivec2 p) { uint x = h1(uint(p.x + 40000) * 7919u + uint(p.y + 40000) * 104729u), y = h1(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n" \
"float glitter(vec3 w, float size, float rare) {\n" /* single crystals that catch the sun as the eye moves on */ \
"  rare *= min(1.0, 14.0 / (u_day.w * u_day.w)); vec2 p = w.xz / size; ivec2 c = ivec2(floor(p)); vec4 a = h4(c + int(size) * 977); if (a.w > rare) return 0.0;\n" \
"  float r = max(2.5, 0.72 * u_day.w) / size, d = length((p - vec2(c) - 0.25 - 0.5 * a.xy) * vec2(1.0, 0.8)); vec3 v = u_r * w + u_t;\n" \
"  float turn = a.z * 6.283 + v.x * 0.0061 + v.y * 0.0047 + u_day.z * (0.5 + a.x), on = pow(max(sin(turn), 0.0), 14.0);\n" \
"  return on * (1.0 - smoothstep(0.35 * r, r, d));\n" \
"}\n" \
/* w: the place, n: the way it faces (y points down), deep: 0..1 how far down in a track, open: how much sky it sees */ \
"vec3 snow_look(vec3 w, vec3 n, float deep, float open, float turn) {\n" \
"  float dark = 0.0;\n" \
"  if (u_sunk.x > 0.5) dark = max(sun_shadow(w + n * 7.0, n, turn, 24), sun_cards(w + n * 5.0, turn, 20));\n" \
"  else { vec3 e = u_r * w + u_t; vec2 s = u_p.xy + e.xy * u_p.z / e.z; dark = 0.85 * tree_shadow(w); for (int i = 0; i < u_ovals; i++) dark = max(dark, 0.95 * (1.0 - smoothstep(0.45, 1.0, length((s - u_oval[i].xy) / u_oval[i].zw)))); }\n" \
"  dark *= 1.0 - 0.75 * clamp(u_day.y - 1.0, 0.0, 1.0); float cloud = min(u_day.y, 1.0), level = max(-u_sunny.y, 0.30), d = dot(n, u_sunny) / level, up = -n.y;\n" \
"  float sun = clamp(1.0 + 1.9 * (d - 1.0), 0.0, 1.55) * (1.0 - dark), power = u_day.x;\n" \
"  vec3 sky = mix(vec3(0.55, 0.655, 0.86), vec3(0.93, 0.93, 0.94), cloud) * (0.90 + 0.10 * up) * mix(1.0, 0.97 + 0.55 * clamp(d - 1.0, -0.5, 0.35) * (1.0 - dark), cloud * 0.8);\n" \
"  vec3 beam = vec3(0.375, 0.285, 0.105) * mix(vec3(1.0), u_lit * u_lit, u_sunk.x) * sun * (1.0 - cloud) * mix(0.55, 1.0, power);\n" \
"  vec3 c = (sky * open + beam * mix(1.0, open, 0.5)); c += vec3(0.02, 0.05, 0.11) * deep * sun;\n"      /* light that came through the snow is blue */ \
"  float g = glitter(w, 26.0, 0.65) + glitter(w + 9.0, 47.0, 0.9); c += g * vec3(0.95, 0.97, 1.0) * (0.12 + 0.80 * sun * power * (1.0 - cloud));\n" \
"  return c;\n" \
"}\n"
