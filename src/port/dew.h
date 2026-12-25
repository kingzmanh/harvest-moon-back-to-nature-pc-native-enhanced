/* dew.c: small drops on the grass on clear mornings in spring and summer; who walks through knocks them off */
#pragma once
#include "sun.h"
extern int port_dew;                        /* hmbtn.ini: 0 no dew */
void dew_step(void);                        /* once for every picture */
int  dew_ready(void);
float dew_plants(void);                     /* the drops on leaves: 0 none .. 1 as after rain */
void dew_walk(void);                        /* where he and the others are now */
void dew_uniforms(GLuint prog, const view_t *v, int sunny);
/* the end of the grass's own shader, when it is built with DEW: one drop at the tip of a blade. p: the tip, a, b: its dice, hid: how much of the sun is hidden */
#define DEW_VS \
"#ifdef DEW\n" \
"  const vec2 q6[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1)); f_q = q6[gl_VertexID % 6]; gl_Position = vec4(0.0, 0.0, -1.0, 1.0); f_a = 0.0; f_g = 0.0; f_col = vec3(1.0);\n" \
"  if (b.x > 0.62) return; float hold = 0.25 + 0.75 * a.x, heat = u_dew.x * (1.0 - 0.5 * hid), there = u_dew.y * smoothstep(0.0, 0.08, hold - heat); if (there <= 0.01) return;\n" \
"  float at = texture(u_knock, (root.xz - u_area.xy) * u_area.zw).r, age = at > 0.0 ? u_dew.z - at - 0.16 * b.w : -1.0; if (age > 0.42) return;\n" \
"  if (age > 0.0) { p.y += -150.0 * b.y * age + 1500.0 * age * age; p.xz += (a.zw - 0.5) * 260.0 * age; there *= 1.0 - smoothstep(0.28, 0.42, age); }\n" \
"  v = u_r * p + u_t; if (v.z < 1000.0) return; vec2 c2 = u_p.xy + v.xy * u_p.z / v.z; float px = u_p.z / v.z, turn = v.x * 0.0115 + v.y * 0.0082 + a.y * 40.0 + l.x * 7.0 + u_dew.z * 0.35;\n" \
/* now and then a drop stands just so that it throws the sun into the eye */ \
"  f_g = pow(max(sin(turn), 0.0), 26.0) * (1.0 - hid) * u_dew.w; float r = (3.2 + 3.0 * b.z) * px, big = max(r, 0.62 * u_dot) * (1.0 + 2.6 * f_g); f_a = there * min(1.0, r / (0.62 * u_dot)); f_s = max(r, 0.62 * u_dot) / big;\n" \
"  float hue = turn * 3.0; f_col = mix(mix(g * 1.25 + vec3(0.16, 0.20, 0.22), vec3(0.62, 0.72, 0.80), 0.35) * mix(1.0, 0.80, hid), vec3(1.0, 0.98, 0.92) + 0.16 * vec3(sin(hue), sin(hue + 2.1), sin(hue + 4.2)), min(f_g * 1.6, 1.0));\n" \
"  vec2 s2 = c2 + f_q * big; gl_Position = vec4((s2 / vec2(512.0, 256.0) - 1.0) * v.z, 4.0, v.z - 14.0); gl_Position.xy = (s2 / vec2(512.0, 256.0) - 1.0) * gl_Position.w;\n" \
"#endif\n"
#define DEW_HEAD \
"layout(binding=16) uniform sampler2D u_knock; uniform vec4 u_dew, u_area; uniform float u_dot;\n" \
"#ifdef DEW\n" \
"out vec2 f_q; out float f_a, f_g, f_s;\n"        /* u_dew: warmth, how much, seconds, sunlight; u_area: the knocked places */ \
"#endif\n"
#define DEW_FS "#version 450 core\nin vec3 f_col; in vec2 f_q; in float f_a, f_g, f_s; out vec4 o;\n" \
"void main() { float d = length(f_q), core = 1.0 - smoothstep(0.55, 1.0, d / f_s), star = f_g * (exp(-d * 5.0) + 0.75 * exp(-abs(f_q.x) * 16.0) * (1.0 - d) + 0.75 * exp(-abs(f_q.y) * 16.0) * (1.0 - d)); float a = clamp(f_a * (core * 0.80 + max(star, 0.0)), 0.0, 1.0); if (a < 0.01) discard;\n" \
"  vec3 c = f_col * (0.82 + 0.36 * smoothstep(0.6, -0.6, f_q.y / f_s)); o = vec4(min(c, 1.0), a); }\n"
