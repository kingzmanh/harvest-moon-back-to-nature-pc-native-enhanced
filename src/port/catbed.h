/* her bed: a round basket, woven, with a cushion in it; the side towards us is low, so that one sees her. Part of cat.c. */
static GLuint kprog;
static const char *KVS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_floor; uniform vec2 u_front; const float R = 134.0;\n"
"const vec2 SIDE[16] = vec2[16](vec2(0.80, 0.00), vec2(0.90, 0.07), vec2(0.97, 0.20), vec2(1.00, 0.33), vec2(1.045, 0.37), vec2(1.05, 0.43), vec2(1.00, 0.475), vec2(0.94, 0.45), vec2(0.90, 0.37), vec2(0.865, 0.21), vec2(0.82, 0.24), vec2(0.72, 0.275), vec2(0.56, 0.255), vec2(0.36, 0.215), vec2(0.16, 0.20), vec2(0.0, 0.195));\n"
"out vec3 f_n, f_own; out float f_k;\n"
"vec3 at(int s, int k) { float an = float(s) * 6.2831853 / 40.0; vec2 q = SIDE[clamp(k, 0, 15)], c = vec2(cos(an), sin(an)); float dip = smoothstep(0.35, 0.92, dot(c, u_front)); if (k < 9 && q.y > 0.20) q.y = mix(q.y, 0.20 + (q.y - 0.20) * 0.30, dip); return vec3(c.x * q.x, -q.y, c.y * q.x) * R; }\n"
"void main() { int e = gl_VertexID / 6, c = gl_VertexID % 6, r = e / 15, k = e % 15; bool a = c == 1 || c == 2 || c == 4, b = c == 2 || c == 4 || c == 5; int s = r + (a ? 1 : 0), t = k + (b ? 1 : 0);\n"
"  vec3 p = at(s, t), u = at(s + 1, t == 15 ? 14 : t) - at(s - 1, t == 15 ? 14 : t), d = at(s, t + 1) - at(s, t - 1); f_n = t == 15 ? vec3(0.0, -1.0, 0.0) : normalize(cross(d, u)); f_own = vec3(length(p.xz) / R, -p.y / R, float(s) * 6.2831853 / 40.0); f_k = float(t);\n"
"  vec3 v = u_r * (u_floor + p) + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); }\n";
static const char *KFS =
"#version 450 core\n"
"in vec3 f_n, f_own; in float f_k; out vec4 o; uniform vec3 u_sunny, u_eye;\n"
"float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"void main() { vec3 n = normalize(f_n), c; if (dot(n, u_eye) > 0.0) n = -n; float an = f_own.z, gloss = 0.05;\n"
"  if (f_k > 9.35) {\n"         /* the cushion: cloth, a seam round it, a button in the middle */
"    vec2 p = vec2(cos(an), sin(an)) * f_own.x; c = mix(vec3(0.36, 0.52, 0.70), vec3(0.46, 0.62, 0.79), h2(floor(p * 26.0))); float seam = abs(f_own.x - 0.74); if (seam < 0.022) c = mix(vec3(0.93, 0.91, 0.84), c, fract(an * 40.0 / 6.2831853) < 0.55 ? 0.0 : 1.0); float fold = 0.5 + 0.5 * cos(an * 8.0); c *= 1.0 - 0.16 * fold * smoothstep(0.62, 0.15, f_own.x); if (f_own.x < 0.07) c = vec3(0.93, 0.91, 0.84); gloss = 0.0; }\n"
"  else if (f_k > 3.4 && f_k < 7.6) { float s = sin(an * 36.0 + f_k * 1.9); c = mix(vec3(0.46, 0.29, 0.14), vec3(0.93, 0.73, 0.45), smoothstep(-0.75, 0.55, s)); }\n"      /* the plait along the rim */
"  else { float y = f_own.y * 134.0 / 7.6, row = floor(y), x = an * 36.0 / 6.2831853 + 0.5 * mod(row, 2.0); float b = sin(3.14159 * fract(y)), w = abs(sin(3.14159 * fract(x))); c = mix(vec3(0.36, 0.22, 0.10), vec3(0.86, 0.65, 0.38), sqrt(max(b, 0.0)) * (0.30 + 0.70 * sqrt(w))) * (0.92 + 0.14 * h2(vec2(floor(x), row))); if (f_k > 7.6) c *= 0.80; }\n"
"  float d = dot(n, normalize(u_sunny)), form = 0.62 + 0.20 * (0.5 - 0.5 * n.y) + 0.36 * max(d, 0.0); if (f_k > 7.6 && f_k < 10.8) form *= 0.72 + 0.28 * smoothstep(10.8, 7.6, f_k) * step(f_k, 9.0) + 0.14 * step(9.0, f_k);\n"
"  o = vec4(min(c * form + gloss * pow(max(d, 0.0), 8.0), vec3(1.0)), 0.0); }\n";
