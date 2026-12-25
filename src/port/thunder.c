/* Thunder. The strike near by is a real one (assets/thunder.wav), a little faster or slower
 * each time, as no two are the same. From far away only its low part comes, softly, and the
 * hills throw it back until it is one long roll. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <SDL.h>
#include "port.h"
#include "thunder.h"

#define RATE 44100.0f
static float pole(float hz) { return 1 - expf(-6.2832f * hz / RATE); }

float *thunder_read(void) {
    char path[600], *base = SDL_GetBasePath(); SDL_AudioSpec is; Uint8 *b = 0; Uint32 n = 0, i; float *w = 0;
    snprintf(path, sizeof path, "%sassets/thunder.wav", base ? base : ""); SDL_free(base);
    if (!SDL_LoadWAV(path, &is, &b, &n)) { rt_log("storm: no %s\n", path); return 0; }
    if (is.format == AUDIO_S16LSB && is.channels == 2 && is.freq == 44100 && (w = (float *)calloc(THUNDER_LONG * 2, sizeof *w)))
        for (i = 0; i < n / 2 && i < THUNDER_LONG * 2; i++) w[i] = ((Sint16 *)b)[i] / 32000.0f;
    SDL_FreeWAV(b);
    return w;
}

/* hills and woods: eight ways of different length that feed each other, each time duller */
static void hills(float *w, int frames, float wet, float seconds, float dull) {
    static const int way[8] = { 1907, 2473, 3109, 3643, 4337, 5021, 5851, 6793 };
    float *line[8], low[8] = { 0 }, gain[8]; int i, k, at[8] = { 0 };
    for (k = 0; k < 8; k++) { line[k] = (float *)calloc(way[k], sizeof(float)); gain[k] = powf(10, -3 * way[k] / RATE / seconds); }
    if (!line[0] || !line[1] || !line[2] || !line[3] || !line[4] || !line[5] || !line[6] || !line[7]) { for (k = 0; k < 8; k++) free(line[k]); return; }
    for (i = 0; i < frames; i++) {
        float out[8], sum = 0, l = w[i * 2], r = w[i * 2 + 1], kd = pole(dull);
        for (k = 0; k < 8; k++) { low[k] += kd * (line[k][at[k]] - low[k]); out[k] = low[k] * gain[k]; sum += out[k]; }
        for (k = 0; k < 8; k++) { line[k][at[k]] = out[k] - sum * 0.25f + (k & 1 ? r : l) * 0.35f; if (++at[k] >= way[k]) at[k] = 0; }
        w[i * 2] = l + wet * (out[0] - out[2] + out[4] - out[6]); w[i * 2 + 1] = r + wet * (out[1] - out[3] + out[5] - out[7]);
    }
    for (k = 0; k < 8; k++) free(line[k]);
}

void thunder_make(int which, const float *from, float *w) {
    static const float speed[6] = { 1, 0.94f, 1.05f, 0.78f, 0.70f, 0.86f }; int i, c, far_ = which >= 3; float a[2][2] = { { 0 } }, k = pole(900), peak = 1e-6f;
    for (i = 0; i < THUNDER_LONG; i++) {
        double p = (double)i * speed[which]; int j = (int)p; float f = (float)(p - j);
        for (c = 0; c < 2; c++) {
            float x = j + 1 < THUNDER_LONG ? from[j * 2 + c] + (from[j * 2 + 2 + c] - from[j * 2 + c]) * f : 0;
            if (far_) { a[c][0] += k * (x - a[c][0]); a[c][1] += k * (a[c][0] - a[c][1]); x = a[c][1] * (i < 22050 ? 0.25f + 0.75f * i / 22050 : 1); }     /* the bang itself is lost on the way */
            w[i * 2 + c] = x;
        }
    }
    if (!far_) return;
    hills(w, THUNDER_LONG, 0.9f, 4.2f, 1400);
    for (i = 0; i < THUNDER_LONG; i++) for (c = 0; c < 2; c++) { float end = (THUNDER_LONG - i) / (2 * RATE); w[i * 2 + c] *= end < 1 ? end * end * (3 - 2 * end) : 1; if (fabsf(w[i * 2 + c]) > peak) peak = fabsf(w[i * 2 + c]); }
    for (i = 0; i < THUNDER_LONG * 2; i++) { float x = w[i] / peak * 1.5f; w[i] = x / powf(1 + fabsf(x * x * x), 1 / 3.0f) * 1.12f; }        /* only the very top is rounded */
}
