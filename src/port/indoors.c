/* The weather from inside. The game plays its rain softly in the rooms and that is all: no
 * thunder, no lightning, and a blizzard sounds like rain. Here the rain drums on the roof - many
 * small knocks on wood, dull because the ceiling lies between, glassy in the greenhouse -, the
 * wind of a storm pushes against the walls, a blizzard howls round the corners and in the chimney.
 * Lightning and thunder are storm.c's own, only that the bang comes through the wall. What is seen of
 * it - the flash in the windows, drops that run down the panes - rooms.c draws. */
#include <math.h>
#include <stdlib.h>
#include "indoors.h"
#include "rooms.h"
#include "storm.h"
#include "blizzard.h"

int port_indoors = 1;
#define WEATHER 0x8007AD00u
#define RATE 44100.0f
extern int rooms_buried(void); extern float spu_master(void);
static u32 seen;

int indoors_ready(void) { return port_indoors && gpu_gl && in_play() && !outdoors() && !cave_here() && !rooms_buried(); }
static int greenhouse(void) { return RD16(AREA_PLACE) == 6; }
int indoors_glass(void) { int w = RD16(WEATHER); return indoors_ready() ? w == 1 ? 1 : w == 3 ? 2 : 0 : 0; }
void indoors_step(void) {
    if (!indoors_ready()) return;
    seen = vblank_count; if (RD16(WEATHER) == 3 && port_storm) storm_inside();
}

/* ------------------------------------------------------------ sound */
typedef struct { float lo, bp; } filt_t;
static float band(filt_t *f, float x, float hz, float q) { float k = 2 * sinf(3.14159f * hz / RATE), hi; f->lo += k * f->bp; hi = x - f->lo - q * f->bp; f->bp += k * hi; return f->bp; }
static u32 dice = 0x7F4A7C15u;
static float rnd(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return (dice & 0xFFFFFF) / 16777216.0f; }
#define KNOCKS 40
static struct { float a, fall, y1, y2, c, r2, l, r; } knock[KNOCKS]; static int turn;
static void tap(float hz, float ring, float loud) {        /* one drop: a small hard knock that sets a board ringing for some milliseconds */
    float r = expf(-1 / (ring * RATE)), w = 6.2832f * hz / RATE, p = rnd(); turn = (turn + 1) % KNOCKS;
    knock[turn].c = 2 * r * cosf(w); knock[turn].r2 = r * r; knock[turn].y1 = loud * sinf(w); knock[turn].y2 = 0; knock[turn].l = sqrtf(1 - 0.75f * p); knock[turn].r = sqrtf(0.25f + 0.75f * p); knock[turn].a = 1;
}
void indoors_sound(s16 *pcm, int frames) {
    static filt_t drum[2][2], push[2], pipe[3][2], hiss[2]; static float rain_, wind_, blow, ph[4], swell, out_[2]; int i, c, k, w = RD16(WEATHER), here = indoors_ready() && vblank_count - seen < 30, glass = greenhouse();
    float to = here ? spu_master() : 0, rain = to * (w == 1 ? 0.75f : w == 3 ? 1.25f : 0), wind = to * (w == 4 ? 1.7f + 1.1f * (port_blizzard ? blizzard_fury() : 0) : w == 3 ? 0.55f : 0), dr = (rain - rain_) / frames, dw = (wind - wind_) / frames;
    if (rain <= 0 && wind <= 0 && rain_ < 0.0005f && wind_ < 0.0005f) { rain_ = wind_ = 0; return; }
    for (i = 0; i < frames; i++, rain_ += dr, wind_ += dw) {
        float mix[2] = { 0, 0 }, gust, x, hz[3], amp[3];
        for (k = 0; k < 4; k++) { static const float rate[4] = { 0.11f, 0.067f, 0.19f, 0.31f }; ph[k] += rate[k] / RATE; if (ph[k] > 1) ph[k] -= 1; }
        if (i % 32 == 0) { swell = 0.5f + 0.25f * sinf(6.2832f * ph[0]) + 0.25f * sinf(6.2832f * ph[1] + 1.7f); }
        blow += (swell - blow) * 0.0002f; gust = blow;
        if (rain_ > 0.0005f) {
            float much = rain_ * (0.78f + 0.44f * gust);
            if (rnd() < much * 210 / RATE) { float big = rnd(); big *= big; if (glass) tap(1500 + 2300 * rnd(), 0.0045f + 0.006f * rnd(), 260 + 900 * big); else tap(230 + 520 * rnd() * rnd() + 90 * rnd(), 0.008f + 0.016f * rnd(), 420 + 1500 * big * big); }
            for (c = 0; c < 2; c++) { x = rnd() * 2 - 1; mix[c] += much * (glass ? 950 * band(&drum[0][c], x, 2300, 1.4f) + 500 * band(&drum[1][c], x, 520, 1.2f) : 1500 * band(&drum[0][c], x, 340, 1.1f) + 520 * band(&drum[1][c], x, 900, 1.3f)); }
        }
        for (k = 0; k < KNOCKS; k++) if (knock[k].a > 0) { float y = knock[k].c * knock[k].y1 - knock[k].r2 * knock[k].y2; knock[k].y2 = knock[k].y1; knock[k].y1 = y; mix[0] += y * knock[k].l * 1.4f * fminf(rain_ * 1.4f, 1); mix[1] += y * knock[k].r * 1.4f * fminf(rain_ * 1.4f, 1); if (fabsf(y) + fabsf(knock[k].y2) < 0.5f) knock[k].a = 0; }
        if (wind_ > 0.0005f) {      /* deep pushes against the wall, and the tones of gaps and of the chimney, which climb with the gust */
            for (k = 0; k < 3; k++) { static const float base[3] = { 235, 352, 545 }; float s = 0.5f + 0.5f * sinf(6.2832f * ph[k + 1] + k * 2.1f); hz[k] = base[k] * (0.76f + 0.46f * gust + 0.14f * s); amp[k] = gust * gust * (0.2f + 0.8f * s); }
            for (c = 0; c < 2; c++) { x = rnd() * 2 - 1; float y = 3600 * (0.25f + gust) * band(&push[c], x, 70 + 80 * gust, 0.8f) + 90 * gust * band(&hiss[c], x, 1500, 1.2f); for (k = 0; k < 3; k++) y += (k == 2 ? 70 : k ? 165 : 235) * amp[k] * band(&pipe[k][c], x, hz[k], 0.028f); mix[c] += y * 2.5f * wind_; }
        }
        for (c = 0; c < 2; c++) { float s; out_[c] += (glass ? 0.7f : 0.34f) * (mix[c] - out_[c]); s = pcm[i * 2 + c] + out_[c]; pcm[i * 2 + c] = (s16)(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
    }
    rain_ = rain; wind_ = wind;
}
