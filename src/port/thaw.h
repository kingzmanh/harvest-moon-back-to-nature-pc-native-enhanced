/* thaw.c: on clear days the snow gets thinner, and in the end the ground and the roofs show through. */
#pragma once
#include "sun.h"
extern int port_drops;                      /* hmbtn.ini: 0 no water drops while it melts */
extern int port_thaw;                       /* hmbtn.ini: 0 it lies equally deep all winter */
void thaw_step(int w, int h, float x, float z, float step, const float *ground, const float *deep, int area);       /* once for every picture; area: goes up when the ground was made anew */
float thaw_left(float x, float z);          /* how much of the snow still lies on that spot of ground: 1 all of it .. 0 bare */
float thaw_share(void);                     /* how much of the ground is bare */
float thaw_drip(void);                      /* how much water runs from the roofs: 0 .. 1 */
float thaw_lift(void);                      /* bare ground is drawn that much nearer: the white one of the game must not look out at the ridges */
float thaw_small(void);                     /* how much of it is left on stones, crates and as icicles */
int  thaw_floor(float x, float z, u8 q[6]); /* where the ground is bare: its picture there: page, u, v, colour; else 0 */
void thaw_uniforms(GLuint prog, int roofs);          /* 0 the ground, 1 roofs, 2 a thing of its own: what lies under its snow is in the picture already */
void thaw_face(const wall_t *corner);        /* three corners of a crate or the like that look up; every picture */
void thaw_faces(const view_t *v, int sunny, int trees);         /* what they look like without snow */
void thaw_draw(const view_t *v, int sunny, int trees);          /* the old grass that comes out */
#define THAW_GLSL \
"layout(binding=2) uniform sampler2D u_order; layout(binding=3) uniform sampler2D u_below; uniform vec4 u_thaw, u_where;\n"       /* u_thaw: what has melted, fresh snow on it, anything melted at all, roofs; u_where: corner x, z, 1 / size */ \
"float thaw_keep(vec2 p) {\n" \
"  if (u_thaw.z < 0.5) return 1.0; vec2 o = textureLod(u_order, (p - u_where.xy) * u_where.zw, 0.0).rg;\n" \
"  float k = smoothstep(0.0, 0.42, (u_thaw.w > 0.5 ? o.g : o.r) + 0.10 * texture(u_grain, p / 310.0 + 0.2).r + 0.05 * texture(u_grain, p.yx / 120.0).r - u_thaw.x); return mix(k, 1.0, u_thaw.y);\n" \
"}\n" \
/* the ground of late autumn, bleached and wet */ \
"vec3 thaw_ground(vec2 p) {\n" \
"  vec2 q = (p - u_where.xy) * u_where.zw; vec3 c = texture(u_below, q).rgb; float a = textureLod(u_below, q, 2.5).a, l = dot(c, vec3(0.30, 0.59, 0.11)), n = texture(u_grain, p / 900.0).r, m = texture(u_grain, p.yx / 260.0).r;\n" \
"  vec3 straw = l * mix(vec3(1.16, 1.00, 0.62), vec3(0.98, 0.84, 0.60), clamp(0.5 + 1.1 * n, 0.0, 1.0)), earth = l * vec3(0.86, 0.68, 0.48); c = mix(c, mix(straw, earth, smoothstep(0.0, 0.5, m + 0.5 * n)), 0.80 * a * (1.0 - 0.8 * u_thaw.w));\n" \
"  return c * mix(0.86, 0.76, clamp(0.5 + m, 0.0, 1.0));\n" \
"}\n"
