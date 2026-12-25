/* wind.c: the wind. One wind for everything: the grass and the trees ask it how
 * hard it blows at a place, so a gust that rolls through the grass is the same
 * one that then takes the tree. */
#pragma once
#include "glr.h"
extern int port_wind;                       /* hmbtn.ini: strength in percent, 0 none */
extern float wind_dir[2];                   /* the way it blows now, on the ground (x, z) */
extern float wind_strength;                 /* about 0.5 on a clear day, 1.3 in a storm */
void  wind_step(void);                      /* once a picture */
float wind_at(float x, float z);            /* how hard it blows at a place: 0 .. about 1.5 */
void  wind_uniforms(GLuint prog);           /* for shaders with WIND_GLSL */
/* gusts are a moving picture: broad fronts across the wind, with small ripples in them */
#define WIND_AX 0.902f
#define WIND_AZ 0.431f
#define WIND_GLSL \
"layout(binding=4) uniform sampler2D u_gusts; uniform vec4 u_wind; uniform vec2 u_windrun;\n"    /* u_wind: way x, z, strength, seconds */ \
"float wind_at(vec2 p) {\n" \
"  vec2 q = vec2(dot(p, vec2(0.902, 0.431)), dot(p, vec2(-0.431, 0.902)));\n" \
"  float big = textureLod(u_gusts, q / vec2(6400.0, 12800.0) - vec2(u_windrun.x, 0.0), 0.0).r, small = textureLod(u_gusts, q / vec2(2300.0, 3100.0) - vec2(u_windrun.y, 0.37), 0.0).g;\n" \
"  return u_wind.z * (0.12 + 1.05 * smoothstep(0.30, 0.80, big) * (0.70 + 0.60 * small) + 0.22 * small);\n" \
"}\n"
