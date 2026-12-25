/* frost.c: clear, cold mornings in late autumn and winter: white frost that the sun takes away */
#pragma once
#include "sun.h"
extern int port_frost;                      /* hmbtn.ini: 0 no frost */
void frost_step(void);                      /* once for every picture: how warm it is by now */
int  frost_ready(void);                     /* is there frost in this scene? */
float frost_ice(void);                      /* the thin ice on the puddles: 0 none .. 1 */
void frost_uniforms(GLuint prog, int sunny);        /* for shaders with FROST_GLSL */
void frost_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);      /* on all that looks up, but the grass and the trees */
#define FROST_GLSL \
"uniform vec4 u_frost;\n"       /* warmth, how much fell, sunlight, seconds */ \
"float frost_h(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }\n" \
"float frost_b(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(frost_h(i), frost_h(i + vec2(1, 0)), f.x), mix(frost_h(i + vec2(0, 1)), frost_h(i + 1.0), f.x), f.y); }\n" \
"float frost_left(vec2 p, float hid) { float hold = 0.10 + 0.42 * frost_b(p / 610.0) + 0.30 * frost_b(p / 170.0 + 7.0) + 0.18 * frost_b(p / 47.0 + 3.0), heat = u_frost.x * (1.0 - 0.60 * hid); return u_frost.y * smoothstep(-0.05, 0.13, hold - heat); }\n" \
"vec3 frost_light(float hid) { return mix(vec3(0.95, 0.955, 0.96), vec3(0.66, 0.75, 0.90), hid) * mix(0.62, 1.0, u_frost.z); }\n"
