/* sun.c: a sun that moves with the game's clock, and what stands in its light */
#pragma once
#define BONFIRE_MAP(m) ((m) == 228 || (m) == 221)        /* Rose Square with the bonfire: the game has two of them */
#include "tree.h"
extern int port_sun, port_clouds;
extern float sun_dir[3];                    /* towards the sun, or the moon; y points down */
extern float sun_lit[3], sun_dark[3];       /* what a place in the light and one in the shadow is multiplied with */
extern float sun_power;                     /* 0 dark .. 1 full day; the moon is about 0.15 */
typedef struct { float x, y, z, u, v; u32 page; } wall_t;       /* a corner of what throws a shadow; page: texture page | clut << 16; 0xFFFFFFFF none */
int  sun_ready(void);
void sun_between_end(void);
void sun_model(u32 base, u32 object);       /* a model of its own that the game draws now: a crate, a door */
int  sun_things(const view_t *v, const float (**box)[4]);        /* what of those stands on the ground now: x, z from, x, z to */
void sun_area(u32 tmd, u32 sum);            /* the area whose walls and roofs throw shadows */
void sun_solid(int w, int h, float x, float z, float step, const float *roof);     /* roofs seen from above (0: none): nothing shines through a building */
int  sun_walls(GLuint *va);                 /* the corners of all that stands still, and their vertex array */
int  sun_faces(u32 tmd, wall_t **out);      /* the corners of a model but for what lies flat at height 0; free them */
int  sun_extra(const view_t *v, const wall_t **out);     /* those of the models that the game draws one by one in this scene */
void sun_clock(void);                       /* where the sun stands now, also when he is indoors */
void sun_map(const view_t *v, int trees);   /* what the sun sees */
void sun_shadows(const view_t *v);          /* on everything drawn so far */
void sun_uniforms(GLuint prog);             /* for shaders with SUN_GLSL */
/* u_sky4: how far the clouds have drifted x, z; how much of the sun they hide; 1 / size of their picture */
/* how much of the sun is hidden at a place: 0 nothing, 1 all of it. The further away what hides it, the softer. */
#define SUN_GLSL \
"layout(binding=7) uniform sampler2D u_sunwalls; layout(binding=8) uniform sampler2D u_suntrees; layout(binding=9) uniform sampler2D u_suncards; uniform float u_cards; uniform vec4 u_sunm[3]; uniform vec4 u_sunk; uniform vec3 u_lit, u_dark; layout(binding=15) uniform sampler2D u_clouds; uniform vec4 u_sky4;\n" /* u_sunk: on, texel, units in the map's half width, units in its depth */ \
"vec3 sun_place(vec3 w) { return vec3(dot(u_sunm[0], vec4(w, 1.0)) * 0.5 + 0.5, dot(u_sunm[1], vec4(w, 1.0)) * 0.5 + 0.5, dot(u_sunm[2], vec4(w, 1.0))); }\n" \
/* the shadow of a cloud: what stands higher is reached further along the beam */ \
"float sun_cloud(vec3 w) { if (u_sky4.z <= 0.0) return 0.0; vec2 l = u_sunm[2].xz / u_sunm[2].y; l *= min(1.0, 2.0 / max(length(l), 0.01)); return u_sky4.z * textureLod(u_clouds, (w.xz - l * w.y - u_sky4.xy) * u_sky4.w, 0.0).r; }\n" \
"float sun_hidden(sampler2D m, vec3 q, vec2 lean, float turn, int taps, float grow) {\n" \
"  float near = 0.0, n = 0.0, r0 = 60.0 / u_sunk.z * 0.5, sum = 0.0;\n" \
"  for (int i = 0; i < 12; i++) { float a = float(i) * 2.399963 + turn; vec2 e = vec2(cos(a), sin(a)) * (i < 8 ? sqrt((float(i) + 0.5) / 8.0) : i < 9 ? 0.0 : 0.08) * r0; float z = textureLod(m, q.xy + e, 0.0).r; if (z < q.z + dot(lean, e)) { near += z; n += 1.0; } }\n" \
"  if (n < 0.5) return 0.0;\n" \
"  float r = clamp(5.0 + (q.z - near / n) * u_sunk.w * 0.030, 5.0, 60.0) * grow / u_sunk.z * 0.5;\n" \
"  for (int i = 0; i < taps; i++) {\n" \
"    float a = float(i) * 2.399963 + turn; vec2 e = vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / float(taps)) * r, p = q.xy + e, f = fract(p * u_sunk.y - 0.5);\n" \
"    vec4 g = vec4(lessThan(textureGather(m, p), vec4(q.z + dot(lean, e)))); sum += mix(mix(g.w, g.z, f.x), mix(g.x, g.y, f.x), f.y);\n" \
"  }\n" \
"  return sum / float(taps);\n" \
"}\n" \
/* n: the way the surface faces; a wall that slopes away from the sun must not shade itself */ \
"float sun_blocked(vec3 w, vec3 n, float turn, int taps) {\n" \
"  if (u_sunk.x < 0.5) return 0.0;\n" \
"  vec3 q = sun_place(w); if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 0.0;\n" \
"  vec3 s = vec3(dot(n, u_sunm[0].xyz), dot(n, u_sunm[1].xyz), -dot(n, u_sunm[2].xyz) * u_sunk.w) * vec3(u_sunk.zz, 1.0); vec2 lean = s.xy / max(s.z, 0.06) * 2.0 * u_sunk.z / u_sunk.w;\n" \
"  return max(sun_hidden(u_sunwalls, q, lean, turn, taps, 1.0), 0.94 * sun_hidden(u_suntrees, q, lean, turn, taps, 1.0));\n" \
"}\n" \
"float sun_shadow(vec3 w, vec3 n, float turn, int taps) { return u_sunk.x < 0.5 ? 0.0 : 1.0 - (1.0 - sun_blocked(w, n, turn, taps)) * (1.0 - sun_cloud(w)); }\n" \
/* the same for people, animals and small things */ \
"float sun_cards(vec3 w, float turn, int taps) {\n" \
"  if (u_cards < 0.5) return 0.0;\n" \
"  vec3 q = sun_place(w); if (any(lessThan(q.xy, vec2(0.002))) || any(greaterThan(q.xy, vec2(0.998)))) return 0.0;\n" \
"  return 0.94 * sun_hidden(u_suncards, q, vec2(0.0), turn, taps, 1.0);\n" \
"}\n"
