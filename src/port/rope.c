/* rope.c: the ropes on the beach. The game has a small picture of a tangled rope and the
 * sand around it. Here is a real rope, turn over turn, in the same tangle and in the same
 * places (tools/rope_shape.py traced it); the new sand goes on below it. stones.c draws
 * it, together with the forest's wood; sand.c lets it throw its shadow. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "rope.h"
#include "sand.h"
#include "rope_shape.h"
int port_ropes = 1;
#define POINTS ((int)(sizeof rope_at / sizeof *rope_at))
#define ROUND 8
#define FINE 256
#define SIZE 800.0f                 /* as wide as the old picture */
#define DOT 10.0f
static lumber_t things[ROPES]; static int n; static wood_t *w; static int nw; static float *high; static GLuint pic;

void rope_begin(void) { n = 0; }
/* the picture is 64 dots wide and lies turned this way or that: its corner (160,128) and the way to the right on it say how */
int rope_piece(u32 at, const float *x, const float *z, const float *u, const float *v, int k) {
    float a = 0, b = 0, d, cx, cz; int i;
    if ((RD16(at + 6) & 31) != 6 || RD16(at + 2) != 0x3298) return 0;
    for (i = 0; i < k; i++) if (u[i] < 160 || v[i] < 128 || v[i] > 191) return 0;
    d = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0]); if (fabsf(d) < 1) return 1;
    a = ((x[1] - x[0]) * (v[2] - v[0]) - (x[2] - x[0]) * (v[1] - v[0])) / d; b = ((z[1] - z[0]) * (v[2] - v[0]) - (z[2] - z[0]) * (v[1] - v[0])) / d;      /* one dot to the right */
    if (fabsf(a) > fabsf(b)) { a = a > 0 ? 1 : -1; b = 0; } else { b = b > 0 ? 1 : -1; a = 0; }
    /* down on the picture is (b, -a) on the ground */
    cx = x[0] - (a * (u[0] - 191.5f) + b * (v[0] - 159.5f)) * 12.7f; cz = z[0] - (b * (u[0] - 191.5f) - a * (v[0] - 159.5f)) * 12.7f; cx = roundf(cx / 100) * 100; cz = roundf(cz / 100) * 100;
    for (i = 0; i < n; i++) if (fabsf(things[i].root[0] - cx) + fabsf(things[i].root[2] - cz) < 300) return 1;
    if (n < ROPES) { lumber_t *t = &things[n]; t->root[0] = cx; t->root[2] = cz; t->root[3] = DOT; t->root[1] = 560; t->own[0] = atan2f(b, a); t->own[1] = 0.17f + 0.31f * n; t->own[2] = 9; t->own[3] = 0; n++; rt_log("rope: at %.0f,%.0f, turned %.0f\n", cx, cz, t->own[0] * 57.3f); }
    return 1;
}
static float top(float x, float z) { int i = (int)((x / SIZE + 0.5f) * FINE), j = (int)((z / SIZE + 0.5f) * FINE); return i < 0 || j < 0 || i >= FINE || j >= FINE ? 0 : high[j * FINE + i]; }
static void make(void) {
    const float R = ROPE_THICK, d = SIZE / FINE; int i, j, k, a, b; float len = 0, (*g)[ROUND + 1][3], (*m)[ROUND + 1][3], *l, *o; u8 *dots;
    high = calloc(FINE * FINE, sizeof *high); g = malloc(sizeof *g * POINTS); m = malloc(sizeof *m * POINTS); l = malloc(sizeof *l * POINTS); o = malloc(sizeof *o * POINTS * (ROUND + 1)); w = calloc((size_t)(POINTS - 1) * ROUND * 6 + ROUND * 6, sizeof *w);
#define AT(i, c) (rope_at[i][c] * 0.1f)
    for (i = 0; i < POINTS; i++) {          /* seen from above */
        int x = (int)((AT(i, 0) / SIZE + 0.5f) * FINE), z = (int)((AT(i, 2) / SIZE + 0.5f) * FINE), r = (int)(R / d) + 1;
        for (b = z - r; b <= z + r; b++) for (a = x - r; a <= x + r; a++) if (a >= 0 && b >= 0 && a < FINE && b < FINE) { float ex = ((a + 0.5f) / FINE - 0.5f) * SIZE - AT(i, 0), ez = ((b + 0.5f) / FINE - 0.5f) * SIZE - AT(i, 2), q = R * R - ex * ex - ez * ez; if (q > 0) high[b * FINE + a] = fmaxf(high[b * FINE + a], AT(i, 1) + sqrtf(q)); }
    }
    for (i = 0; i < POINTS; i++) {
        int p = i ? i - 1 : 0, q = i + 1 < POINTS ? i + 1 : i; float t[3], s[3], u[3], e, thin = i == 0 || i == POINTS - 1 ? 0.8f : 1; for (k = 0; k < 3; k++) t[k] = AT(q, k) - AT(p, k);
        e = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]); for (k = 0; k < 3; k++) t[k] /= e; if (i) { float f[3]; for (k = 0; k < 3; k++) f[k] = AT(i, k) - AT(i - 1, k); len += sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); } l[i] = len;
        e = hypotf(t[0], t[2]); s[0] = -t[2] / e; s[1] = 0; s[2] = t[0] / e; u[0] = s[1] * t[2] - s[2] * t[1]; u[1] = s[2] * t[0] - s[0] * t[2]; u[2] = s[0] * t[1] - s[1] * t[0]; if (u[1] < 0) for (k = 0; k < 3; k++) u[k] = -u[k];
        for (j = 0; j <= ROUND; j++) { float c = cosf(6.2832f * (j % ROUND) / ROUND), h = sinf(6.2832f * (j % ROUND) / ROUND), over; for (k = 0; k < 3; k++) { m[i][j][k] = s[k] * c + u[k] * h; g[i][j][k] = AT(i, k) + m[i][j][k] * R * thin; }
            over = top(g[i][j][0] + m[i][j][0] * 3, g[i][j][2] + m[i][j][2] * 3) - g[i][j][1]; o[i * (ROUND + 1) + j] = (0.50f + 0.50f * fminf(fmaxf(g[i][j][1], 0) / 16, 1)) * (1 - 0.45f * fminf(fmaxf(over - 5, 0) / 10, 1)); }
    }
#define PUT(i_, j_) { wood_t *q_ = &w[nw++]; for (k = 0; k < 3; k++) { q_->p[k] = g[i_][j_][k] / DOT; q_->n[k] = m[i_][j_][k]; } q_->at[0] = (float)(j_) / ROUND; q_->at[1] = l[i_]; q_->open = o[(i_) * (ROUND + 1) + (j_)]; }
    for (i = 0; i + 1 < POINTS; i++) for (j = 0; j < ROUND; j++) { PUT(i, j) PUT(i + 1, j) PUT(i, j + 1) PUT(i, j + 1) PUT(i + 1, j) PUT(i + 1, j + 1) }
    for (a = 0; a < 2; a++) { int e = a ? POINTS - 1 : 0, f = a ? e - 1 : 1; float t[3], q = 0; for (k = 0; k < 3; k++) { t[k] = AT(e, k) - AT(f, k); q += t[k] * t[k]; } q = 1 / sqrtf(q);       /* cut ends */
        for (j = 0; j < ROUND; j++) { wood_t *c = &w[nw]; PUT(e, j) PUT(e, j + 1) PUT(e, j) for (b = 0; b < 3; b++) { for (k = 0; k < 3; k++) { c[b].n[k] = t[k] * q; if (b == 2) c[b].p[k] = (AT(e, k) + t[k] * q * 2) / DOT; } c[b].at[3] = 1; } } }
    dots = malloc(FINE * FINE * 2);
    for (j = 0; j < FINE; j++) for (i = 0; i < FINE; i++) {         /* how high; how much of the ground around is covered */
        float s = 0, n_ = 0; for (b = -8; b <= 8; b += 2) for (a = -8; a <= 8; a += 2) if (a * a + b * b <= 72) { float q = 1.0f - (a * a + b * b) / 100.0f; n_ += q; if (i + a >= 0 && j + b >= 0 && i + a < FINE && j + b < FINE && high[(j + b) * FINE + i + a] > 0) s += q; }
        dots[(j * FINE + i) * 2] = (u8)fminf(high[j * FINE + i] * 2, 255); dots[(j * FINE + i) * 2 + 1] = (u8)(255 * s / n_);
    }
    gl.GenTextures(1, &pic); gl.BindTexture(GL_TEXTURE_2D, pic); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG8, FINE, FINE); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FINE, FINE, GL_RG, GL_UNSIGNED_BYTE, dots); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(dots); free(g); free(m); free(l); free(o); rt_log("rope: %d corners\n", nw);
}
int rope_ready(void) { return port_ropes && n && sand_ready(); }
int rope_things(const lumber_t **list, const wood_t **corners, int *ncorner) {
    int i; if (!rope_ready()) return 0;
    if (!w) make();
    for (i = 0; i < n; i++) { things[i].first = 0; things[i].count = nw; }
    *list = things; *corners = w; *ncorner = nw; return n;
}
void rope_sand(GLuint p) {
    float a[ROPES][4]; int i, on = rope_ready() ? n : 0; if (on && !w) make();
    for (i = 0; i < on; i++) { a[i][0] = things[i].root[0]; a[i][1] = things[i].root[2]; a[i][2] = cosf(things[i].own[0]); a[i][3] = sinf(things[i].own[0]); }
    gl.Uniform1i(gl.GetUniformLocation(p, "u_ropes"), on); if (!on) return;
    gl.Uniform4fv(gl.GetUniformLocation(p, "u_rope"), on, a[0]); gl.ActiveTexture(GL_TEXTURE8); gl.BindTexture(GL_TEXTURE_2D, pic); gl.ActiveTexture(GL_TEXTURE0);
}
int rope_under(float x, float z) {
    int i; if (!rope_ready()) return 0;
    for (i = 0; i < n; i++) { float c = cosf(things[i].own[0]), s = sinf(things[i].own[0]), ex = x - things[i].root[0], ez = z - things[i].root[2]; if (fabsf(ex) < SIZE / 2 && fabsf(ez) < SIZE / 2) return high && top(ex * c + ez * s, ez * c - ex * s) > 0 ? 2 : 1; }
    return 0;
}
