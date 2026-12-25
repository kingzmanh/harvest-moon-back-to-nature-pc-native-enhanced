/* shooting.c: shooting stars on clear nights, mirrored in the water, and in the sky over the summit */
#pragma once
#include "sun.h"
extern int port_shooting;                   /* hmbtn.ini: 1 now and then one falls, 0 none */
#define FALLS 6
/* u_fall: where its head is, where its tail ends; u_blaze: how bright, how wide, its tone, how much of a head it has */
#define SHOOT_GLSL \
"uniform vec4 u_fall[6], u_blaze[6];\n" \
"vec3 falling(vec2 p, float dot_) {\n" \
"  vec3 c = vec3(0.0);\n" \
"  for (int i = 0; i < 6; i++) { vec4 a = u_fall[i], g = u_blaze[i]; if (g.x <= 0.0) continue;\n" \
"    vec2 d = a.zw - a.xy; float L = max(length(d), 0.001), u = clamp(dot(p - a.xy, d) / (L * L), 0.0, 1.0), wide = max(g.y * mix(1.0, 0.35, u), dot_ * 0.75), r = length(p - a.xy - d * u), h = length(p - a.xy) / max(g.y * 0.95, dot_);\n" \
"    float body = exp(-r * r / (wide * wide)) * mix(1.0, pow(1.0 - u, 1.7), g.w), haze = 0.10 * exp(-r / (wide * 4.0)) * pow(1.0 - u, 2.0) * g.w, head = g.w * (1.05 * exp(-h * h) + 0.10 * exp(-h * 0.50));\n" \
"    vec3 tail = mix(vec3(0.62, 0.78, 1.0), vec3(0.55, 1.0, 0.78), g.z); c += g.x * (tail * (body + haze) + mix(vec3(1.0, 0.97, 0.90), vec3(0.88, 1.0, 0.90), g.z) * head); }\n" \
"  return c;\n" \
"}\n"
int  shooting_ready(void);
/* one may begin now. flat: the picture's own measure (water: the world's units, sky: dots); try_: finds a place, how much of the view is good for it */
void shooting_step(float unit, float (*try_)(void *me, float at[2]), void *me, int where);
void shooting_uniforms(GLuint p, int where, float mx, float my);
void shooting_scene(const view_t *v, GLuint fbo, int w, int h);        /* the summit: what stands before the sky */
int  shooting_tint(u32 packet, int r, int g, int b, int dimmed);        /* as fireflies_tint */
void shooting_begin(void);
