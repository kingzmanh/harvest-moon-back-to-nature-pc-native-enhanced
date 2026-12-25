/* bonfire.h, part of lights.c: the fire of the bonfire festival. The game shows one flat picture; here the flames
 * have a body: they grow out of the logs, climb, twist and tear off at the top, are thin and red at the rim and
 * bright inside. The logs under them are charred and glow, and sparks fly up. Every point of the picture that looks
 * through that place walks through it. */
#include "tree.h"
#define PYRE_WIDE 520.0f
#define PYRE_HIGH 1750.0f
static GLuint pyre, t_mist;

static const char *PFS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=5) uniform sampler3D u_mist; out vec4 o;\n"
"uniform mat3 u_back; uniform vec3 u_t, u_p, u_org; uniform vec2 u_off; uniform float u_time, u_fire;\n"
"vec4 mist(vec3 p) { vec3 i = floor(p), f = p - i; return textureLod(u_mist, (i + f * f * (3.0 - 2.0 * f) + 0.5) / 32.0, 0.0); }\n"
/* p: across, up, across; the middle of the fire is 0. He is 517 high, so a metre is about 320: a fire two metres wide.
 * Such a fire pulses 1.5 / sqrt(its width in metres) times a second, and what rises in it gets faster with the root of
 * the height: UP is the height measured so that everything passes at the same pace, RISE of it in a second */
"const float RISE = 560.0; float up(float y) { return 300.0 * (sqrt(1.0 + max(y, -100.0) / 150.0) - 1.0); }\n"
"float flame(vec3 p, float t, out float h) {\n"
"  h = 0.0; float k = clamp(p.y / 520.0, 0.0, 1.5), u = up(p.y) - t * RISE; vec3 a = mist(vec3(p.x * 0.0016, u * 0.0014, p.z * 0.0016)).xyz - 0.5, b = mist(vec3(p.x * 0.0042, u * 0.0036, p.z * 0.0042) + 7.3).xyz - 0.5;\n"
"  vec3 q = p; q.xz += a.xz * 215.0 * k + b.xz * 165.0 * k; vec3 c = mist(vec3(q.x * 0.0100, u * 0.0078, q.z * 0.0100)).xyz - 0.5; q.xz += c.xz * 95.0 * k;\n"
"  float beat = sin(u * 0.0118 + 2.6 * a.y), wide = (335.0 - 95.0 * clamp(p.y / 700.0, 0.0, 1.0)) * (1.0 + 0.13 * beat * min(k * 2.0, 1.0)), r = length(q.xz) / wide; if (r > 1.0) return 0.0;\n"
"  float lick = mist(vec3(q.x * 0.0072, t * 1.45, q.z * 0.0072)).x * 0.66 + mist(vec3(q.x * 0.0165 + 3.0, t * 2.70, q.z * 0.0165)).y * 0.34;\n"        /* tongues: each place burns now higher, now lower */
"  float top = (190.0 + 860.0 * smoothstep(0.24, 0.80, lick)) * (1.0 - 0.72 * r * r) * (1.0 + 0.12 * sin(t * 6.6 + 1.0)); h = p.y / top; if (h > 1.25) return 0.0;\n"
"  float curl = mist(vec3(q.x * 0.0060, u * 0.0050, q.z * 0.0060) + 3.1).z * 0.50 + mist(vec3(q.x * 0.0150, u * 0.0098, q.z * 0.0150)).w * 0.34 + mist(vec3(q.x * 0.0300, u * 0.0170, q.z * 0.0300)).y * 0.16;\n"
"  return smoothstep(0.08, 0.80, min(1.0 - r * r, (1.0 - h) * 1.3) * 1.30 + (curl - 0.55) * (2.6 + 2.6 * h)) * smoothstep(-10.0, 40.0, p.y);\n"
"}\n"
"vec3 ramp(float a) { vec3 c = mix(vec3(0.62, 0.06, 0.008), vec3(1.0, 0.30, 0.03), smoothstep(0.0, 0.34, a)); c = mix(c, vec3(1.0, 0.62, 0.13), smoothstep(0.28, 0.62, a)); return mix(c, vec3(1.0, 0.92, 0.58), smoothstep(0.60, 1.0, a)); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy - u_off); float z = texelFetch(u_depth, px, 0).r; z = z > 0.0 ? 4.0 / z : 1e5;\n"
"  vec2 s = (vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy; vec3 eye = -(u_back * u_t), to = u_back * vec3(s * z / u_p.z, z); float len = length(to); vec3 r = to / len, w = eye + to; const float FOOT = 70.0, LAP = 340.0;\n"
"  vec3 e = vec3(eye.x, -eye.y - FOOT, eye.z), d = vec3(r.x, -r.y, r.z); float t = u_time, turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n"
"  vec3 lo = (vec3(-430.0, -10.0, -430.0) - e) / d, hi = (vec3(430.0, 1120.0, 430.0) - e) / d, n3 = min(lo, hi), f3 = max(lo, hi); float n0 = max(max(n3.x, n3.y), max(n3.z, 0.0)), n1 = min(min(f3.x, f3.y), min(f3.z, len + LAP));\n"
"  vec3 c = vec3(0.0); float veil = 0.0, see = 1.0;\n"
/* what lies under it: charred, with glowing cracks */
"  float far = length(w.xz), lie = (1.0 - smoothstep(170.0, 360.0, far + 90.0 * (mist(w * 0.016).x - 0.5))) * step(-w.y, 330.0) * step(-20.0, -w.y);\n"
"  if (lie > 0.0) { float a = mist(w * vec3(0.052, 0.060, 0.052)).x, b = mist(w * vec3(0.130, 0.140, 0.130)).y, slow = mist(vec3(w.x * 0.008, t * 0.16, w.z * 0.008)).z, heat = clamp(0.95 * a + 0.75 * b + 1.1 * (slow - 0.5) - 0.62, 0.0, 1.0) * lie; c = mix(vec3(0.50, 0.05, 0.008), vec3(1.0, 0.45, 0.09), heat) * smoothstep(0.03, 0.55, heat) * 0.90; veil = lie * 0.62; }\n"
"  if (n1 > n0) {\n"
"    const int N = 150; float part = (n1 - n0) / float(N); vec3 sum = vec3(0.0);\n"
"    for (int i = 0; i < N && see > 0.02; i++) { float h; float l = n0 + (float(i) + turn) * part; vec3 p = e + d * l; float g = flame(p, t, h) * (1.0 - smoothstep(20.0, LAP, l - len)); if (g <= 0.0) continue;\n"
"      float heat = clamp(g * (1.18 - 0.80 * h) * (0.34 + 0.85 * mist(vec3(p.x * 0.014, (up(p.y) - t * RISE) * 0.0085, p.z * 0.014)).x + 0.40 * mist(vec3(p.x * 0.032, (up(p.y) - t * RISE) * 0.0170, p.z * 0.032)).z), 0.0, 1.0), a = 1.0 - exp(-g * part / 80.0); sum += see * a * ramp(heat) * (0.92 + 0.30 * heat); see *= 1.0 - a; }\n"
"    c = c * see + sum; veil = 1.0 - (1.0 - veil) * (0.06 + 0.94 * see); if (sum == vec3(0.0) && lie <= 0.0) veil = 0.0;\n"
"  }\n"
/* sparks: each climbs, sways, slows down and goes out; none is seen inside the flames */
"  for (int i = 0; i < 30; i++) { float f = float(i), own = fract(f * 0.61803), life = t * (0.52 + 0.26 * own) + f * 0.37, n = floor(life), a = life - n; vec3 q = fract(sin(vec3(n * 12.9 + f * 78.2, n * 39.3 + f * 11.1, n * 73.1 + f * 27.7)) * 43758.5453); if (q.z > 0.72) continue;\n"
"    float up = 1.0 - (1.0 - a) * (1.0 - a), wind = 70.0 + 260.0 * a; vec3 m = vec3((q.x - 0.5) * 230.0, 150.0 + (520.0 + 850.0 * q.y) * up, (q.y - 0.5) * 230.0) + vec3(sin(a * 6.0 + f), 0.0, cos(a * 5.0 + f * 2.0)) * wind * (0.35 + 0.5 * q.x) - e;\n"
"    float l = dot(m, d); if (l > len || l < 0.0) continue; vec3 v = m - d * l; v.y *= 0.34; float g = length(v), big = mix(9.0, 4.0, a) * (0.7 + 0.6 * q.z); c += (vec3(1.0, 0.62, 0.20) * smoothstep(big, big * 0.35, g) * 1.5 + vec3(1.0, 0.30, 0.05) * 0.35 * exp(-g / (big * 1.6))) * (1.0 - a) * smoothstep(0.0, 0.08, a) * see * see; }\n"
"  if (c == vec3(0.0) && veil <= 0.0) discard; vec3 over = max(c - 0.84, 0.0); c = min(c, 0.84) + 0.16 * (1.0 - exp(-over / 0.26)); o = vec4(c, veil) * u_fire;\n"
"}\n";

static int pyre_init(void) {
    static int done; static u8 dots[32 * 32 * 32 * 4]; u32 s = 0x51F2A9B; int i; if (done) return done > 0; done = -1;
    if (!(pyre = glr_program(VS, PFS, "the bonfire"))) return 0;
    for (i = 0; i < (int)sizeof dots; i++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; dots[i] = (u8)(s >> 11); }
    gl.GenTextures(1, &t_mist); gl.BindTexture(GL_TEXTURE_3D, t_mist); gl.TexStorage3D(GL_TEXTURE_3D, 1, GL_RGBA8, 32, 32, 32); gl.TexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, 32, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, dots);
    gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
    done = 1; return 1;
}
void bonfire_object(u32 ob, int back) { hides_object(&flat_fire, ob, back, flat_fire.n && area.map == RD32(AREA_MAP) && BONFIRE_MAP(area.map) && lights_ready()); }

/* into the picture that begins at x, y; the depths are in t_dep */
static void bonfire_draw(const view_t *v, int x, int y) {
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }; int i, k, ox = v->x1 * v->s, oy = v->y1 * v->s, r[4];
    if (!blaze.here || !flat_fire.n || !pyre_init()) return;
    for (i = 0; i < 8; i++) {
        float p[3] = { i & 1 ? PYRE_WIDE : -PYRE_WIDE, i & 2 ? -PYRE_HIGH : 0, i & 4 ? PYRE_WIDE : -PYRE_WIDE }, c[3], a[2]; for (k = 0; k < 3; k++) c[k] = v->m[k * 3] * p[0] + v->m[k * 3 + 1] * p[1] + v->m[k * 3 + 2] * p[2] + v->t[k];
        if (c[2] < 50) return; a[0] = (v->ox + c[0] * v->h / c[2]) * v->s - ox; a[1] = (v->oy + c[1] * v->h / c[2]) * v->s - oy; for (k = 0; k < 2; k++) { lo[k] = fminf(lo[k], a[k]); hi[k] = fmaxf(hi[k], a[k]); }
    }
    r[0] = (int)fmaxf(lo[0], 0); r[1] = (int)fmaxf(lo[1], 0); r[2] = (int)fminf(hi[0] + 1, (float)W); r[3] = (int)fminf(hi[1] + 1, (float)H); if (r[2] <= r[0] || r[3] <= r[1]) return;
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Viewport(x, y, W, H); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(x + r[0], y + r[1], r[2] - r[0], r[3] - r[1]); gl.UseProgram(pyre);
#define V(name) gl.GetUniformLocation(pyre, name)
    gl.UniformMatrix3fv(V("u_back"), 1, 0, v->back); gl.Uniform3f(V("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(V("u_p"), v->ox, v->oy, v->h); gl.Uniform3f(V("u_org"), (float)ox, (float)oy, (float)v->s); gl.Uniform2f(V("u_off"), (float)x, (float)y);
    gl.Uniform1f(V("u_time"), (vblank_count % 216000) / 60.0f); gl.Uniform1f(V("u_fire"), 1);
#undef V
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_3D, t_mist); gl.ActiveTexture(GL_TEXTURE0);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
}
