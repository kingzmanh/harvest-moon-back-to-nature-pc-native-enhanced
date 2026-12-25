/* The picture made larger for a modern screen, without inventing detail:
 * Lanczos-3 interpolation (with an anti-ringing clamp: no output pixel goes
 * outside the range of the four source pixels around it, so edges get no
 * halos), then contrast-adaptive sharpening (CAS, as in AMD FidelityFX),
 * which sharpens flat-ish areas more than edges that are already strong.
 * Runs on several threads; only when the console's picture has changed. */
#include <math.h>
#include <stdlib.h>
#include <SDL.h>
#include "port.h"

typedef struct { int first, n; float w[8]; } taps_t;

static taps_t *hx, *vy;
static int hx_sw, hx_dw, vy_sh, vy_dh;
static float *tmp, *big;     /* horizontal pass, vertical pass (RGB floats) */
static size_t tmp_n, big_n;

static float lanczos3(float x) {
    if (x == 0) return 1;
    if (x <= -3 || x >= 3) return 0;
    x *= (float)M_PI;
    return 3 * sinf(x) * sinf(x / 3) / (x * x);
}

static taps_t *make_taps(int s, int d) {
    taps_t *t = (taps_t *)malloc(sizeof(taps_t) * d);
    int i, k;
    /* when shrinking, the kernel widens with the ratio (at most 8 taps) */
    float scale = s > d ? (float)s / d : 1.0f;
    int n = (int)ceilf(6 * scale);
    if (n > 8) n = 8;
    for (i = 0; i < d; i++) {
        float c = (i + 0.5f) * s / d - 0.5f, sum = 0;
        int f = (int)floorf(c) - n / 2 + 1;
        t[i].first = f; t[i].n = n;
        for (k = 0; k < n; k++) { t[i].w[k] = lanczos3((c - (f + k)) / scale); sum += t[i].w[k]; }
        for (k = 0; k < n; k++) t[i].w[k] /= sum;
    }
    return t;
}

typedef struct {
    const u32 *src; int sw, sh; u32 *dst; int dw, dh; float sharp;
    int y0, y1, pass;
} job_t;

static inline float ch(u32 p, int c) { return (float)((p >> (16 - 8 * c)) & 255); }

static int SDLCALL worker(void *arg) {
    job_t *j = (job_t *)arg;
    int x, y, c, k;
    if (j->pass == 0) {                     /* horizontal: source rows y0..y1 */
        for (y = j->y0; y < j->y1; y++) {
            const u32 *row = j->src + (size_t)y * j->sw;
            float *o = tmp + (size_t)y * j->dw * 3;
            for (x = 0; x < j->dw; x++) {
                const taps_t *t = &hx[x];
                float a[3] = { 0, 0, 0 };
                for (k = 0; k < t->n; k++) {
                    int sx = t->first + k;
                    u32 p;
                    sx = sx < 0 ? 0 : sx >= j->sw ? j->sw - 1 : sx;
                    p = row[sx];
                    for (c = 0; c < 3; c++) a[c] += ch(p, c) * t->w[k];
                }
                for (c = 0; c < 3; c++) o[x * 3 + c] = a[c];
            }
        }
    } else if (j->pass == 1) {              /* vertical + anti-ringing: output rows */
        for (y = j->y0; y < j->y1; y++) {
            const taps_t *t = &vy[y];
            float cy = (y + 0.5f) * j->sh / j->dh - 0.5f;
            int sy0 = (int)floorf(cy), sy1 = sy0 + 1;
            float *o = big + (size_t)y * j->dw * 3;
            sy0 = sy0 < 0 ? 0 : sy0 >= j->sh ? j->sh - 1 : sy0;
            sy1 = sy1 < 0 ? 0 : sy1 >= j->sh ? j->sh - 1 : sy1;
            for (x = 0; x < j->dw; x++) {
                float a[3] = { 0, 0, 0 };
                float cx = (x + 0.5f) * j->sw / j->dw - 0.5f;
                int sx0 = (int)floorf(cx), sx1 = sx0 + 1;
                sx0 = sx0 < 0 ? 0 : sx0 >= j->sw ? j->sw - 1 : sx0;
                sx1 = sx1 < 0 ? 0 : sx1 >= j->sw ? j->sw - 1 : sx1;
                for (k = 0; k < t->n; k++) {
                    int sy = t->first + k;
                    const float *r;
                    sy = sy < 0 ? 0 : sy >= j->sh ? j->sh - 1 : sy;
                    r = tmp + ((size_t)sy * j->dw + x) * 3;
                    for (c = 0; c < 3; c++) a[c] += r[c] * t->w[k];
                }
                for (c = 0; c < 3; c++) {
                    u32 p00 = j->src[(size_t)sy0 * j->sw + sx0], p01 = j->src[(size_t)sy0 * j->sw + sx1];
                    u32 p10 = j->src[(size_t)sy1 * j->sw + sx0], p11 = j->src[(size_t)sy1 * j->sw + sx1];
                    float mn = fminf(fminf(ch(p00, c), ch(p01, c)), fminf(ch(p10, c), ch(p11, c)));
                    float mx = fmaxf(fmaxf(ch(p00, c), ch(p01, c)), fmaxf(ch(p10, c), ch(p11, c)));
                    o[x * 3 + c] = a[c] < mn ? mn : a[c] > mx ? mx : a[c];
                }
            }
        }
    } else {                                /* CAS sharpening into the output */
        float peak = -1.0f / (8.0f - 3.0f * j->sharp);
        for (y = j->y0; y < j->y1; y++) {
            int yu = y > 0 ? y - 1 : y, yd = y + 1 < j->dh ? y + 1 : y;
            u32 *o = j->dst + (size_t)y * j->dw;
            for (x = 0; x < j->dw; x++) {
                int xl = x > 0 ? x - 1 : x, xr = x + 1 < j->dw ? x + 1 : x;
                int v[3];
                for (c = 0; c < 3; c++) {
                    float e = big[((size_t)y * j->dw + x) * 3 + c];
                    float b = big[((size_t)yu * j->dw + x) * 3 + c], h = big[((size_t)yd * j->dw + x) * 3 + c];
                    float d = big[((size_t)y * j->dw + xl) * 3 + c], f = big[((size_t)y * j->dw + xr) * 3 + c];
                    float mn = fminf(fminf(fminf(b, d), fminf(e, f)), h), mx = fmaxf(fmaxf(fmaxf(b, d), fmaxf(e, f)), h);
                    float amp, w, r;
                    if (j->sharp <= 0 || mx <= 0) { v[c] = (int)(e + 0.5f); continue; }
                    amp = fminf(mn, 255.0f - mx) / mx;
                    amp = amp < 0 ? 0 : amp > 1 ? 1 : sqrtf(amp);
                    w = amp * peak;
                    r = (e + w * (b + d + f + h)) / (1 + 4 * w);
                    v[c] = (int)(r < 0 ? 0 : r > 255 ? 255 : r + 0.5f);
                }
                o[x] = (u32)(v[0] << 16 | v[1] << 8 | v[2]);
            }
        }
    }
    return 0;
}

static void run_pass(job_t *proto, int rows, int pass) {
    enum { MAXT = 16 };
    SDL_Thread *th[MAXT];
    job_t jobs[MAXT];
    int n = SDL_GetCPUCount(), i;
    if (n > MAXT) n = MAXT;
    if (n < 1) n = 1;
    for (i = 0; i < n; i++) {
        jobs[i] = *proto;
        jobs[i].pass = pass;
        jobs[i].y0 = rows * i / n;
        jobs[i].y1 = rows * (i + 1) / n;
        th[i] = i ? SDL_CreateThread(worker, "enhance", &jobs[i]) : 0;
    }
    worker(&jobs[0]);
    for (i = 1; i < n; i++) SDL_WaitThread(th[i], 0);
}

void enhance_frame(const u32 *src, int sw, int sh, u32 *dst, int dw, int dh, float sharp) {
    job_t j;
    if (!hx || hx_sw != sw || hx_dw != dw) { free(hx); hx = make_taps(sw, dw); hx_sw = sw; hx_dw = dw; }
    if (!vy || vy_sh != sh || vy_dh != dh) { free(vy); vy = make_taps(sh, dh); vy_sh = sh; vy_dh = dh; }
    if (tmp_n < (size_t)sh * dw * 3) { free(tmp); tmp_n = (size_t)sh * dw * 3; tmp = (float *)malloc(tmp_n * sizeof(float)); }
    if (big_n < (size_t)dh * dw * 3) { free(big); big_n = (size_t)dh * dw * 3; big = (float *)malloc(big_n * sizeof(float)); }
    j.src = src; j.sw = sw; j.sh = sh; j.dst = dst; j.dw = dw; j.dh = dh; j.sharp = sharp;
    run_pass(&j, sh, 0);
    run_pass(&j, dh, 1);
    run_pass(&j, dh, 2);
}
