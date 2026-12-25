/* plantgl.h: how a plant of the crops' kind is drawn (corners as tools/crops.py writes them). The crops use it as it is;
 * the wild flowers and mushrooms (wild.c) add what they need to these five places. */
#ifndef PLANT_BEND
#define PLANT_DECL ""
#define PLANT_BEND ""
#define PLANT_MORE ""
#define PLANT_DEPTH ""
#define PLANT_HID ""
#endif
#define BODY \
"layout(location=0) in vec3 pos; layout(location=1) in float bend; layout(location=2) in vec4 nrm; layout(location=3) in vec4 col; layout(location=4) in vec4 at; layout(location=5) in vec4 root; layout(location=6) in vec4 own; uniform vec4 u_man;\n"     /* own: turn, number */ \
WIND_GLSL PLANT_DECL \
"vec3 plant(out vec3 n) {\n" \
"  float c = cos(own.x), s = sin(own.x), g = wind_at(root.xz), t = u_wind.w, ph = own.y * 6.283, b = bend * 1.5; " PLANT_BEND "vec3 p = pos / 200.0, q = vec3(p.x * c - p.z * s, p.y, p.x * s + p.z * c) * root.w, m = nrm.xyz / 127.0; n = vec3(m.x * c - m.z * s, m.y, m.x * s + m.z * c);\n" \
"  float loose = nrm.w == 0.0 ? 1.0 : 0.35, push = 95.0 * tanh(g * (52.0 + 20.0 * sin(t * 2.1 + ph) + 8.0 * sin(t * 4.7 + ph * 1.7)) / 95.0) * b; q.xz += u_wind.xy * push; q.y -= push * push * 0.0032;\n" \
"  q += vec3(sin(t * 6.1 + at.z * 40.0 + ph), 0.8 * sin(t * 7.3 + at.z * 23.0 + ph), cos(t * 5.3 + at.z * 31.0)) * min(g, 1.6) * at.x * b * 11.0 * loose;\n"       /* the leaves flutter, each for itself */ \
"  vec2 d = root.xz + q.xz - u_man.xz; float l = length(d) + 1.0, near = 1.0 - smoothstep(60.0, 230.0, l); q.xz += d / l * near * b * 95.0; q.y -= near * b * 22.0;\n"      /* he walks past */ \
PLANT_MORE "  return root.xyz + vec3(q.x, -q.y, q.z);\n" \
"}\n"
static const char *VS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_shadow[24]; uniform int u_shadows;\n"
BODY SUN_GLSL TREE_SHADOW_GLSL
"out vec4 f_at, f_col; out vec3 f_n, f_w; out vec2 f_dark; flat out vec2 f_own;\n"
"void main() {\n"
"  vec3 n, p = plant(n), v = u_r * p + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n" PLANT_DEPTH
"  f_at = at; f_col = col; f_n = vec3(n.x, -n.y, n.z); f_w = p; f_own = vec2(own.y, nrm.w);\n"
"  vec3 g = u_r * root.xyz + u_t; vec2 fs = u_p.xy + g.xy * u_p.z / g.z; float dark = 0.0; for (int i = 0; i < u_shadows; i++) dark = max(dark, 1.0 - smoothstep(0.55, 1.0, length((fs - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  f_dark = vec2(dark, u_sunk.x > 0.5 ? sun_shadow(p + vec3(0.0, -20.0, 0.0), vec3(0.0), own.y * 6.28, 5) : tree_shadow(root.xyz));\n"
"}\n";
static const char *FS =
"#version 450 core\n"
SUN_GLSL
"in vec4 f_at, f_col; in vec3 f_n, f_w; in vec2 f_dark; flat in vec2 f_own; out vec4 o; uniform vec3 u_sunny, u_eye; uniform vec4 u_day;\n"        /* u_day: rain, size of a dot */
"void main() {\n"
"  float kind = f_own.y, t = f_at.x, x = abs(f_at.y * 2.0 - 1.0), leaf = kind < 0.5 ? 1.0 : 0.0, petal = kind > 1.5 && kind < 2.5 ? 1.0 : 0.0, skin = kind > 0.5 && kind < 1.5 ? 1.0 : 0.0; vec3 E = normalize(u_eye - f_w), n = normalize(f_n), L = u_sunny, c = f_col.rgb, light;\n"
"  if (dot(n, E) < 0.0) n = -n;\n"
"  c *= 0.93 + 0.14 * fract(f_own.x * 7.7);\n"
"  if (leaf > 0.5) {\n"       /* the rib, and veins that run from it to the edge; finer ones than a dot are left out */
"    float q = t * 7.0 - x * 0.9, v = abs(fract(q) - 0.5) * 2.0, clear = 1.0 - smoothstep(0.22, 0.60, fwidth(q)), wide = fwidth(x); vec3 pale = c * 1.18 + vec3(0.06, 0.07, 0.02);\n"
"    c = mix(c, pale, 0.55 * clear * (1.0 - smoothstep(0.05, 0.30, v)) * smoothstep(0.05, 0.15, x) * (1.0 - smoothstep(0.6, 0.95, x)));\n"
"    c = mix(c, pale * 1.05, (1.0 - smoothstep(0.03, 0.12 + wide, x)) * (1.0 - 0.7 * t) * 0.8);\n"
"    c *= 0.97 + 0.06 * v * clear; n = normalize(n + 0.18 * clear * (v - 0.5) * dFdx(f_w) / max(length(dFdx(f_w)), 1e-4));\n"
"  } else if (petal > 0.5) { float q = f_at.y * 9.0, clear = 1.0 - smoothstep(0.25, 0.6, fwidth(q)); c *= 1.0 - 0.10 * clear * (1.0 - smoothstep(0.0, 0.25, abs(fract(q) - 0.5))) * t; }\n"
"  float d = dot(n, L), hid = 0.0, through = leaf * 0.24 + petal * 0.34, form = 0.80 + 0.36 * max(d, 0.0) - 0.10 * max(-d, 0.0) * (1.0 - 2.0 * through) + 0.08 * max(-n.y, 0.0);\n"
"  if (u_sunk.x > 0.5) { float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832; hid = max(f_dark.y, 0.80 * sun_cards(f_w + L * 34.0 + n * 10.0, noise, 7)); " PLANT_HID "light = mix(u_lit, u_dark, hid); form = mix(form, 0.84, hid * 0.7); }\n"
"  else light = mix(vec3(1.0), vec3(0.58, 0.61, 0.70), f_dark.y) * (1.0 - 0.4 * f_dark.x);\n"
"  float open = mix(0.42, 1.06, f_col.a), gloss = f_at.w; vec3 H = normalize(L + E); float up = max(-n.y, 0.0);\n"
"  float shine = (pow(max(dot(n, H), 0.0), mix(22.0, 90.0, skin * gloss)) * mix(0.22, 0.75, skin) * gloss) * (1.0 - hid) + skin * gloss * 0.16 * pow(1.0 - max(dot(n, E), 0.0), 3.0) + u_day.x * 0.20 * pow(up, 8.0);\n"
"  c = c * light * form * open + shine * open * light;\n"
"  if (u_day.x > 0.0) c += u_day.x * vec3(0.16, 0.19, 0.21) * smoothstep(0.88, 1.0, fract(sin(floor(t * 14.0) * 12.9 + floor(f_at.y * 7.0) * 78.2 + f_at.z * 431.0) * 437.5)) * up;\n"       /* drops */
"  o = vec4(clamp(c, 0.0, 1.0), 0.0);\n"
"}\n";
static const char *DVS = "#version 450 core\nuniform vec4 u_sunm[3];\n" BODY "void main() { vec3 n; vec4 p = vec4(plant(n), 1.0); gl_Position = vec4(dot(u_sunm[0], p), dot(u_sunm[1], p), dot(u_sunm[2], p), 1.0); }\n";
static const char *DFS = "#version 450 core\nvoid main() { }\n";
/* the ground under a plant: less light gets there; near_: how wide */
static const char *SVS =
"#version 450 core\n"
"layout(location=5) in vec4 root; layout(location=6) in vec4 own; uniform mat3 u_r; uniform vec3 u_t, u_p; out vec2 f_q; flat out float f_much;\n"
"void main() { f_q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; f_much = own.w; vec3 v = u_r * (root.xyz + vec3(f_q.x * own.z, -3.0, f_q.y * own.z)) + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); }\n";
static const char *SFS = "#version 450 core\nin vec2 f_q; flat in float f_much; out vec4 o; void main() { float r = length(f_q); o = vec4(vec3(1.0) - vec3(0.52, 0.48, 0.40) * f_much * pow(max(1.0 - r, 0.0), 1.3), 1.0); }\n";

