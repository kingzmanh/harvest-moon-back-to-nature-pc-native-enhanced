/* rainbow.c: a rainbow on some mornings after rain */
#pragma once
#include "tree.h"
extern int port_rainbow;                    /* hmbtn.ini: 1 now and then, on a clear morning after a day of rain, 0 never */
int  rainbow_ready(void);                   /* outdoors, and not switched off? */
void rainbow_step(void);                    /* once a picture, after fog_step */
void rainbow_draw(const view_t *v, GLuint fbo, int w, int h);      /* over the land, before smoke and fog */
void rainbow_uniforms(GLuint prog);         /* for shaders with RAINBOW_GLSL */
/* It stands upright in the land, turned to the camera (which never turns), and is as round as it looks from there.
 * u_bow: its foot in the middle, how bright; u_bowr: how wide, how far its middle lies below the ground, seconds, 0.
 * bow_at: what one sees of it from a place in a direction: the light, how much it covers. */
#define RAINBOW_GLSL \
"uniform vec4 u_bow, u_bowr;\n" \
"vec3 bow_hue(float t) {\n"          /* violet inside .. red outside */ \
"  vec3 c = mix(vec3(0.56, 0.34, 0.92), vec3(0.28, 0.46, 1.00), smoothstep(0.00, 0.20, t)); c = mix(c, vec3(0.22, 0.86, 0.72), smoothstep(0.18, 0.38, t)); c = mix(c, vec3(0.50, 0.94, 0.30), smoothstep(0.36, 0.52, t));\n" \
"  c = mix(c, vec3(1.00, 0.93, 0.30), smoothstep(0.50, 0.66, t)); c = mix(c, vec3(1.00, 0.62, 0.22), smoothstep(0.66, 0.82, t)); return mix(c, vec3(0.98, 0.30, 0.28), smoothstep(0.80, 1.00, t));\n" \
"}\n" \
"vec4 bow_at(vec3 from, vec3 dir) {\n" \
"  if (u_bow.w <= 0.0) return vec4(0.0);\n" \
"  float into = dot(dir.xz, vec2(-0.70711, 0.70711)), far = dot(u_bow.xz - from.xz, vec2(-0.70711, 0.70711)); if (into < 0.05 || far <= 0.0) return vec4(0.0);\n" \
"  vec3 p = from + dir * (far / into) - u_bow.xyz; float up = -p.y * 0.894; if (up <= 0.0) return vec4(0.0);\n" \
"  vec2 q = vec2(dot(p.xz, vec2(0.70711)), up + u_bowr.y); float r = length(q) / u_bowr.x, t = (r - 0.90) / 0.105, s = (1.27 - r) / 0.135;\n" \
"  vec3 c = bow_hue(t) * smoothstep(-0.20, 0.20, t) * (1.0 - smoothstep(0.80, 1.22, t)); float a = smoothstep(-0.12, 0.16, t) * (1.0 - smoothstep(0.84, 1.12, t));\n" \
"  c += 0.13 * bow_hue(s) * smoothstep(-0.1, 0.2, s) * (1.0 - smoothstep(0.8, 1.1, s)); a += 0.12 * smoothstep(-0.1, 0.2, s) * (1.0 - smoothstep(0.8, 1.1, s));\n"        /* the second one, the other way round */ \
"  c += vec3(0.055, 0.060, 0.066) * smoothstep(0.50, 0.92, r) * (1.0 - smoothstep(0.90, 0.95, r));\n"      /* it is brighter inside */ \
"  float veil = 0.80 + 0.20 * sin(q.x / u_bowr.x * 3.1 + u_bowr.z * 0.05 + 1.7 * sin(up / u_bowr.x * 2.3 - u_bowr.z * 0.03));\n"         /* the drops drift */ \
"  float k = u_bow.w * veil * smoothstep(-0.02, 0.24, up / u_bowr.x); return vec4(c * k, 0.55 * a * k);\n" \
"}\n"
