/* Snow on everything that has a top: roofs, silos, stairs, signs, the crate. The
 * faces that look up are taken from the area's own model, so the snow follows
 * every roof exactly; it is as thick as the thing is wide, up to a limit, and
 * bulges over the edge, more here and less there. Under the edges of roofs hang
 * icicles, in groups, as they grow where the melting water runs together. */
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "snow.h"
#include "thaw.h"

typedef struct { float p[3], n[3], open, down[3]; } knot_t;        /* down: from there to the roof it lies on */
typedef struct { float x, y, z, len, r, seed; } ice_t;
typedef struct { knot_t *k; int n, cap; } pile_t;
static pile_t roofs; static ice_t *ice; static int nice, icecap;
static GLuint prog, iprog, vao, vbo, ivao, ivbo, tvao, tvbo;
#define PI_ 3.14159265f
static struct { u32 sum; pile_t p; } thing[64]; static int nthing_seen;

static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x51ED270Bu) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
static float frac(u32 r, int k) { return ((r >> (k * 8)) & 255) / 255.0f; }
static float thick(const float *p, float T) { return T * (0.92f + 0.42f * snow_noise(p[0] * 1.6f + p[1], p[2] * 1.6f - p[1] * 0.7f)); }
static void knot(pile_t *l, const float *p, const float *n, float open, const float *on) {
    knot_t *k; float s = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); int i;
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 4096; l->k = (knot_t *)realloc(l->k, sizeof *l->k * l->cap); }
    k = &l->k[l->n++]; if (s < 1e-6f) s = 1;
    for (i = 0; i < 3; i++) { k->p[i] = p[i]; k->n[i] = n[i] / s; }
    k->open = open; for (i = 0; i < 3; i++) k->down[i] = on[i] - p[i];
}

/* one thing's faces; hang: icicles may hang from its edges */
static void cover(pile_t *out, const float (*t)[3], int n, int hang) {
    int *id = (int *)malloc(sizeof(int) * n), nv = 0, i, j, k, e; float (*at)[3] = malloc(sizeof *at * n), (*nor)[3] = calloc(n, sizeof *nor), (*side)[2] = calloc(n, sizeof *side), lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, T;
    for (i = 0; i < n; i++) {
        for (j = 0; j < nv; j++) if (fabsf(at[j][0] - t[i][0]) + fabsf(at[j][1] - t[i][1]) + fabsf(at[j][2] - t[i][2]) < 3) break;
        if (j == nv) memcpy(at[nv++], t[i], 12);
        id[i] = j; for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], t[i][k]); hi[k] = fmaxf(hi[k], t[i][k]); }
    }
    { float area = 0, wide;         /* how wide it is: a ring of stones is narrow, however far it goes round */
      for (i = 0; i < n; i += 3) area += fabsf((t[i + 1][0] - t[i][0]) * (t[i + 2][2] - t[i][2]) - (t[i + 2][0] - t[i][0]) * (t[i + 1][2] - t[i][2])) / 2;
      wide = fminf(fminf(hi[0] - lo[0], hi[2] - lo[2]), 2.6f * area / fmaxf(hi[0] - lo[0] + hi[2] - lo[2], 1)); T = 0.30f * wide; T = T > 46 ? 46 : T < 6 ? 6 : T; }
    for (i = 0; i < n; i += 3) {
        const float *a = t[i], *b = t[i + 1], *c = t[i + 2]; float q[3] = { (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]), (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]), (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) };
        for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) nor[id[i + j]][k] += q[1] > 0 ? -q[k] : q[k];       /* y points down: up is negative */
    }
#define EDGE(i, e) const float *a = t[(i) + (e)], *b = t[(i) + ((e) + 1) % 3], *c = t[(i) + ((e) + 2) % 3]; float ex = b[0] - a[0], ez = b[2] - a[2], el = hypotf(ex, ez), ox = -ez / fmaxf(el, 1e-3f), oz = ex / fmaxf(el, 1e-3f); if ((c[0] - a[0]) * ox + (c[2] - a[2]) * oz > 0) ox = -ox, oz = -oz
    for (e = 0; e < 2; e++) for (i = 0; i < n; i += 3) for (j = 0; j < 3; j++) {
        int ia = id[i + j], ib = id[i + (j + 1) % 3], shared = 0, q, m; EDGE(i, j);
        for (q = 0; q < n && !shared; q += 3) if (q != i) for (m = 0; m < 3; m++) { int x = id[q + m], y = id[q + (m + 1) % 3]; if ((x == ia && y == ib) || (x == ib && y == ia)) { shared = 1; break; } }
        if (shared || el < 2) continue;
        if (!e) { side[ia][0] += ox; side[ia][1] += oz; side[ib][0] += ox; side[ib][1] += oz; continue; }
        {       /* the bulge along this edge */
            int parts = (int)(el / 34) + 1, s; float len = 0, next = 14 + 40 * frac(dice((u32)(int)a[0], (u32)(int)a[2]), 0), sa[2] = { side[ia][0], side[ia][1] }, sb[2] = { side[ib][0], side[ib][1] }, la = hypotf(sa[0], sa[1]), lb = hypotf(sb[0], sb[1]);
            if (la > 1e-3f) { sa[0] /= la; sa[1] /= la; } if (lb > 1e-3f) { sb[0] /= lb; sb[1] /= lb; }
            { float ca = fmaxf(sa[0] * ox + sa[1] * oz, 0.5f), cb = fmaxf(sb[0] * ox + sb[1] * oz, 0.5f); sa[0] /= ca; sa[1] /= ca; sb[0] /= cb; sb[1] /= cb; }
            for (s = 0; s < parts; s++) {
                float P[2][3], O[2][2], R[2], B[2], N2[2][3]; int inside = 0, h, r;
                for (h = 0; h < 2; h++) {
                    float g = (float)(s + h) / parts; for (k = 0; k < 3; k++) { P[h][k] = a[k] + (b[k] - a[k]) * g; N2[h][k] = nor[ia][k] + (nor[ib][k] - nor[ia][k]) * g; }
                    O[h][0] = s + h == 0 ? sa[0] : s + h == parts ? sb[0] : ox; O[h][1] = s + h == 0 ? sa[1] : s + h == parts ? sb[1] : oz;
                    R[h] = thick(P[h], T) / 2; B[h] = 0.75f + 0.85f * snow_noise(P[h][0] * 4.1f + 300, P[h][2] * 4.1f + P[h][1]); B[h] = R[h] * (B[h] < 0.25f ? 0.25f : B[h]);
                }
                {       /* the next piece of the same roof goes on here without sharing the corner */
                    float mx = (P[0][0] + P[1][0]) / 2 + ox * 8, mz = (P[0][2] + P[1][2]) / 2 + oz * 8, my = (P[0][1] + P[1][1]) / 2; int f;
                    for (f = 0; f < n && !inside; f += 3) if (f != i) {
                        const float *A = t[f], *Bq = t[f + 1], *Cq = t[f + 2]; float det = (Bq[0] - A[0]) * (Cq[2] - A[2]) - (Cq[0] - A[0]) * (Bq[2] - A[2]), l1, l2, y; if (fabsf(det) < 1) continue;
                        l1 = ((mx - A[0]) * (Cq[2] - A[2]) - (Cq[0] - A[0]) * (mz - A[2])) / det; l2 = ((Bq[0] - A[0]) * (mz - A[2]) - (mx - A[0]) * (Bq[2] - A[2])) / det; if (l1 < 0 || l2 < 0 || l1 + l2 > 1) continue;
                        y = A[1] + (Bq[1] - A[1]) * l1 + (Cq[1] - A[1]) * l2; if (fabsf(y - my) < 40) inside = 1;
                    }
                }
                if (inside) continue;
                for (r = 0; r < 6; r++) {
                    float q0[2][3], q1[2][3], n0[2][3], n1[2][3]; int w;
                    for (w = 0; w < 2; w++) for (h = 0; h < 2; h++) {
                        float an = PI_ * (r + w) / 6 * 1.06f, si = sinf(an), co = cosf(an), *q = w ? q1[h] : q0[h], *m = w ? n1[h] : n0[h], lean = fmaxf(co, 0), l = sqrtf(N2[h][0] * N2[h][0] + N2[h][1] * N2[h][1] + N2[h][2] * N2[h][2]) + 1e-6f;
                        q[0] = P[h][0] + O[h][0] * B[h] * si; q[2] = P[h][2] + O[h][1] * B[h] * si; q[1] = P[h][1] - R[h] - R[h] * co + (co < 0 ? -co * R[h] * 0.25f * B[h] / R[h] : 0);
                        m[0] = O[h][0] * si + lean * N2[h][0] / l; m[1] = -co * (co < 0 ? 1 : 0.15f) + lean * N2[h][1] / l; m[2] = O[h][1] * si + lean * N2[h][2] / l;
                    }
                    { float o0 = 1 - 0.07f * r, o1 = 1 - 0.07f * (r + 1); knot(out, q0[0], n0[0], o0, P[0]); knot(out, q0[1], n0[1], o0, P[1]); knot(out, q1[0], n1[0], o1, P[0]); knot(out, q0[1], n0[1], o0, P[1]); knot(out, q1[1], n1[1], o1, P[1]); knot(out, q1[0], n1[0], o1, P[0]); }
                }
                {       /* icicles: only where the edge is level and high enough */
                    float dl = el / parts;
                    while (next < len + dl) {
                        float g = (next - len) / dl, x = P[0][0] + (P[1][0] - P[0][0]) * g, y = P[0][1] + (P[1][1] - P[0][1]) * g, z = P[0][2] + (P[1][2] - P[0][2]) * g; u32 d = dice((u32)(int)(x * 3), (u32)(int)(z * 3) + (u32)(int)y * 7u);
                        float many = 0.5f + 0.9f * snow_noise(x * 2.3f + 900, z * 2.3f + 100), L;
                        next += 17 + 34 * frac(d, 0) + (many < 0.3f ? 60 : 0);
                        if (!hang || T < 14 || y > -330 || fabsf(b[1] - a[1]) > 0.25f * el || many < 0.12f) continue;
                        L = 26 + 215 * many * many * (0.25f + 0.75f * frac(d, 1) * frac(d, 2)) + 24 * frac(d, 3); if (L > -y * 0.42f) L = -y * 0.42f;
                        if (nice == icecap) { icecap = icecap ? icecap * 2 : 1024; ice = (ice_t *)realloc(ice, sizeof *ice * icecap); }
                        ice[nice++] = (ice_t){ x + ox * (B[0] * 0.55f + 3 * frac(d, 1)), y - R[0] * 0.3f, z + oz * (B[0] * 0.55f + 3 * frac(d, 1)), L + R[0] * 0.3f, 5.5f + L * 0.050f + 2 * frac(d, 2), (float)(d & 1023) / 1024 };
                    }
                    len += dl;
                }
            }
        }
    }
    for (i = 0; i < n; i += 3) {        /* the top */
        const float *a = t[i], *b = t[i + 1], *c = t[i + 2]; float l = fmaxf(hypotf(a[0] - b[0], a[2] - b[2]), fmaxf(hypotf(b[0] - c[0], b[2] - c[2]), hypotf(c[0] - a[0], c[2] - a[2]))); int m = (int)(l / 60) + 1, x, y, w;
        for (y = 0; y < m; y++) for (x = 0; x < m - y; x++) for (w = 0; w < (x < m - y - 1 ? 2 : 1); w++) {
            static const int C[2][3][2] = { { { 0, 0 }, { 1, 0 }, { 0, 1 } }, { { 1, 0 }, { 1, 1 }, { 0, 1 } } };
            for (j = 0; j < 3; j++) {
                float u = (float)(x + C[w][j][0]) / m, v = (float)(y + C[w][j][1]) / m, p[3], q[3];
                for (k = 0; k < 3; k++) { p[k] = a[k] + (b[k] - a[k]) * u + (c[k] - a[k]) * v; q[k] = nor[id[i]][k] + (nor[id[i + 1]][k] - nor[id[i]][k]) * u + (nor[id[i + 2]][k] - nor[id[i]][k]) * v; }
                { float on[3] = { p[0], p[1], p[2] }; p[1] -= thick(p, T); knot(out, p, q, 1, on); }
            }
        }
    }
    free(id); free(at); free(nor); free(side);
}

/* ------------------------------------------------------------ drawing */
static const char *VS =
"#version 450 core\n" SNOW_GLSL THAW_GLSL
"layout(location=3) in vec3 down; layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in float open; out vec3 f_w, f_n; out float f_open;\n"
"void main() { f_w = pos; f_n = nrm; f_open = open; if (u_thaw.z > 0.5) { float k = thaw_keep(pos.xz + down.xz); f_w = pos + down * (1.0 - max(k, 0.06)); f_n = normalize(nrm + vec3(0.0, -2.0 * (1.0 - k), 0.0)); f_open = mix(1.0, open, k); } vec3 v = u_r * f_w + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, u_thaw.w > 1.5 && u_thaw.z > 0.5 ? 4.008 : 4.0, v.z); }\n";
static const char *FS =
"#version 450 core\n" SNOW_GLSL THAW_GLSL
"in vec3 f_w, f_n; in float f_open; out vec4 o;\n"
"float rough(vec2 p) { return 9.0 * texture(u_grain, p / 1300.0).r + 3.2 * texture(u_grain, p.yx / 420.0).r + 0.8 * texture(u_grain, p / 150.0).r; }\n"
"void main() {\n"
"  const float e = 4.0; vec2 p = f_w.xz + f_w.y * vec2(0.6, -0.4); vec3 n = normalize(f_n); float a = rough(p + vec2(e, 0.0)) - rough(p - vec2(e, 0.0)), b = rough(p + vec2(0.0, e)) - rough(p - vec2(0.0, e));\n"
"  n = normalize(n + vec3(-a, 0.0, -b) / (2.0 * e) * (0.35 + 0.65 * max(-n.y, 0.0)));\n"
"  float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;\n"
"  vec3 look = min(snow_look(f_w, n, 0.0, f_open, noise), vec3(1.0));\n"
"  if (u_thaw.z > 0.5) { float k = thaw_keep(f_w.xz), cover = smoothstep(0.02, 0.10, k + 0.025 * texture(u_grain, p / 80.0).r); if (u_thaw.w > 1.5 && cover < 0.5) discard; if (u_thaw.w < 1.5 && cover < 1.0) { vec3 m = normalize(f_n); float dark = u_sunk.x > 0.5 ? sun_shadow(f_w + m * 9.0, m, noise, 14) : 0.0; look = mix(thaw_ground(f_w.xz) * (u_sunk.x > 0.5 ? mix(u_lit, u_dark, dark) : vec3(1.0)) * (1.0 - 0.25 * smoothstep(0.0, 0.04, k)), look, cover); } }\n"
"  o = vec4(look, 0.0);\n"
"}\n";
/* an icicle: seven sides, eight rings, thinner towards the point, with the swellings that freezing drops leave */
static const char *IVS =
"#version 450 core\n" SNOW_GLSL
"layout(location=0) in vec4 at_; layout(location=1) in vec2 kind_; uniform float u_left; out vec3 f_w, f_n; out vec3 f_k;\n"
"void main() {\n"
"  vec4 at = at_; vec2 kind = kind_; float left_ = clamp(u_left * 1.35 - 0.35 * fract(kind_.y * 7.7), 0.0, 1.0); at.w *= left_; kind.x *= mix(0.45, 1.0, left_); if (left_ <= 0.02) { gl_Position = vec4(0.0, 0.0, -1.0, 1.0); return; }\n"
"  const ivec2 c[6] = ivec2[6](ivec2(0,0), ivec2(1,0), ivec2(0,1), ivec2(1,0), ivec2(1,1), ivec2(0,1)); int q = gl_VertexID / 6; ivec2 k = ivec2(q % 7, q / 7) + c[gl_VertexID % 6];\n"
"  float t = float(k.y) / 8.0, a = float(k.x) / 7.0 * 6.28319 + kind.y * 40.0, ring = t * at.w / 17.0 + kind.y * 50.0; t = min(t, 0.999);\n"
"  float r = kind.x * (0.10 + 0.90 * pow(1.0 - t, 0.85)) * (1.0 + 0.5 * smoothstep(0.12, 0.0, t)) * (1.0 + 0.11 * sin(ring)) * (k.y == 8 ? 0.0 : 1.0); vec2 d = vec2(cos(a), sin(a));\n"
"  f_n = vec3(d.x, 0.10 + 0.22 * cos(ring), d.y); f_w = at.xyz + vec3(d.x * r + at.w * 0.035 * (kind.y - 0.5) * t * t, t * at.w, d.y * r); f_k = vec3(t, kind.y, at.w);\n"
"  vec3 v = u_r * f_w + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"}\n";
static const char *IFS =
"#version 450 core\n" SNOW_GLSL
"in vec3 f_w, f_n, f_k; out vec4 o;\n"
"void main() {\n"
"  vec3 n = normalize(f_n), eye = -vec3(u_r[0][2], u_r[1][2], u_r[2][2]); float face = max(dot(n, eye), 0.0), rim = pow(1.0 - face, 1.8), dark = u_sunk.x > 0.5 ? sun_shadow(f_w + u_sunny * 30.0, vec3(0.0), f_k.y * 6.283, 5) : 0.0, sun = (1.0 - dark) * (1.0 - u_day.y) * u_day.x;\n"
"  vec3 half_ = normalize(eye + u_sunny), low = vec3(half_.x, 0.0, half_.z); float shine = pow(max(dot(n, normalize(low)), 0.0), 26.0) + pow(max(dot(n, normalize(vec3(-low.z, 0.0, low.x) + eye * 0.6)), 0.0), 40.0) * 0.5;\n"
"  vec3 c = mix(vec3(0.46, 0.64, 0.82), vec3(0.86, 0.94, 1.0), rim * 0.8 + 0.22 * sin(f_w.y * 0.21 + f_k.y * 30.0) * face) * (0.88 + 0.16 * sun); c += vec3(0.10, 0.13, 0.14) * sun * smoothstep(0.2, 1.0, f_k.x); c += shine * vec3(1.0, 0.98, 0.94) * (0.35 + 0.65 * sun);\n"
"  float top = smoothstep(0.16, 0.02, f_k.x); c = mix(c, vec3(0.86, 0.91, 0.98), top * 0.7);\n"
"  o = vec4(min(c, vec3(1.0)), clamp(0.50 + 0.42 * rim + shine + 0.4 * top, 0.0, 0.97));\n"
"}\n";

static void layout_(GLuint *va, GLuint *vb) {
    int i; gl.GenVertexArrays(1, va); gl.BindVertexArray(*va); gl.GenBuffers(1, vb); gl.BindBuffer(GL_ARRAY_BUFFER, *vb);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(knot_t), (void *)offsetof(knot_t, p)); gl.VertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(knot_t), (void *)offsetof(knot_t, n)); gl.VertexAttribPointer(2, 1, GL_FLOAT, 0, sizeof(knot_t), (void *)offsetof(knot_t, open)); gl.VertexAttribPointer(3, 3, GL_FLOAT, 0, sizeof(knot_t), (void *)offsetof(knot_t, down));
    for (i = 0; i < 4; i++) gl.EnableVertexAttribArray(i);
}
static int init(void) {
    static int done; int i;
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "snow on roofs"); iprog = glr_program(IVS, IFS, "icicles"); if (!prog || !iprog) return 0;
    layout_(&vao, &vbo); layout_(&tvao, &tvbo);
    gl.GenVertexArrays(1, &ivao); gl.BindVertexArray(ivao); gl.GenBuffers(1, &ivbo); gl.BindBuffer(GL_ARRAY_BUFFER, ivbo);
    gl.VertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(ice_t), (void *)0); gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(ice_t), (void *)offsetof(ice_t, r));
    for (i = 0; i < 2; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribDivisor(i, 1); }
    done = 1; return 1;
}

void caps_clear(void) { roofs.n = 0; nice = 0; }
void caps_add(const float (*tri)[3], int n) { cover(&roofs, tri, n, 1); }
void caps_done(void) {
    if (!init()) return;
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *roofs.k * roofs.n, roofs.k, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ARRAY_BUFFER, ivbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *ice * nice, ice, GL_STATIC_DRAW);
    rt_log("snow: %d triangles on roofs, %d icicles\n", roofs.n / 3, nice);
}
/* a crate, a door: made again only when it has moved */
void caps_thing(int which, const wall_t *w, int n) {
    static float up[3000][3]; int i, k, m = 0; u32 sum = 1;
    if (which >= 64) return;
    if (which == 0) nthing_seen = 0;
    nthing_seen = which + 1;
    for (i = 0; i + 2 < n && m < 2990; i += 3) {
        float a[3][3], ny, nx, nz; for (k = 0; k < 3; k++) { a[k][0] = roundf(w[i + k].x); a[k][1] = roundf(w[i + k].y); a[k][2] = roundf(w[i + k].z); }
        nx = (a[1][1] - a[0][1]) * (a[2][2] - a[0][2]) - (a[1][2] - a[0][2]) * (a[2][1] - a[0][1]); ny = (a[1][2] - a[0][2]) * (a[2][0] - a[0][0]) - (a[1][0] - a[0][0]) * (a[2][2] - a[0][2]); nz = (a[1][0] - a[0][0]) * (a[2][1] - a[0][1]) - (a[1][1] - a[0][1]) * (a[2][0] - a[0][0]);
        if (fabsf(ny) < 0.30f * sqrtf(nx * nx + ny * ny + nz * nz) || fabsf(ny) < 200 || fmaxf(a[0][1], fmaxf(a[1][1], a[2][1])) > -60) continue;
        memcpy(up[m], a, 36); m += 3; thaw_face(&w[i]);
    }
    for (i = 0; i < m; i++) for (k = 0; k < 3; k++) sum = sum * 31 + (u32)(int)up[i][k];
    if (thing[which].sum == sum) return;
    thing[which].sum = sum; thing[which].p.n = 0;
    if (m) cover(&thing[which].p, (const float (*)[3])up, m, 0);
}

void caps_draw(const view_t *v, int sunny, int trees) {
    int i;
    if (!init()) return;
    thaw_faces(v, sunny, trees);
    snow_uniforms(prog, v, sunny, trees); thaw_uniforms(prog, 1);
    if (roofs.n) { gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, roofs.n); }
    thaw_uniforms(prog, 2);
    gl.BindVertexArray(tvao); gl.BindBuffer(GL_ARRAY_BUFFER, tvbo);
    for (i = 0; i < nthing_seen; i++) if (thing[i].p.n) { gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(knot_t) * thing[i].p.n, thing[i].p.k, GL_STREAM_DRAW); gl.DrawArrays(GL_TRIANGLES, 0, thing[i].p.n); }
    nthing_seen = 0;
}
void icicles_draw(const view_t *v, int sunny) {
    if (!nice || !init()) return;
    snow_uniforms(iprog, v, sunny, 0); gl.Uniform1f(gl.GetUniformLocation(iprog, "u_left"), thaw_small());
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(ivao); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 7 * 8 * 6, nice, 0);
    gl.Disable(GL_BLEND);
}
