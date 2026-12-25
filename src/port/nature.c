/* The sounds of nature. The game has some of its own, which stay as they are: wind and
 * an owl at night, waves and gulls at the beach, the rain. What it lacks comes from here:
 *
 * Birds sing, most of all in the early morning, less at noon, and once more before
 * the evening. It is the birds one sees (wings.c) that sing, each kind its own song, and
 * others far off that answer. They are silent in rain and at night; whoever scares them
 * up hears them scold and their wings.
 *
 * Crickets sing on summer and autumn nights, each at its own place in the grass, over a
 * soft choir of all those further away. One that somebody comes close to falls silent, and
 * begins again when he has gone.
 *
 * The river and the waterfall are heard near them, from the side where they are, and the
 * lake laps at its shore.
 *
 * No recordings: every sound is worked out when the game starts, beside it. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "nature.h"
#include "water.h"
#include "wings.h"
#include "critters.h"

int port_nature = 1;
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define DAY     0x80070CF4u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define PI 3.14159265f
#define RATE 44100
#define LOOP (RATE * 14)

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float dice(u32 *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return (*s >> 8) / 16777216.0f; }
static u32 seed = 0x3C6EF372;       /* for what happens in the game */
static float rnd(void) { return dice(&seed); }
static float among(float a, float b) { return a + (b - a) * rnd(); }

/* ------------------------------------------------------------ making the sounds (a thread of its own, once) */
enum { BROOK, FALL, SHORE, SUMMER, AUTUMN, LOOPS };
enum { SPARROW, ROBIN, TIT, FINCH, SCOLD, FLUTTER, CROAK, PLOP, KINDS };
#define TAKES 5
typedef struct { float *w, *far_; int n; } take_t;      /* as it is close by, and from afar with the echo of the land */
static float *loop_[LOOPS]; static take_t take[KINDS][TAKES]; static SDL_atomic_t made;
static u32 mk = 0x9E3779B9;
static float mr(void) { return dice(&mk); }
static float mb(float a, float b) { return a + (b - a) * mr(); }

/* A bubble rings: the bigger, the lower and the longer. A brook is thousands of them. */
static void bubble(float *w, int c, float t, float f, float a, float dull) {
    int i, at = (int)(t * RATE), len; float tau = 1 / (PI * f * dull), ph = mr() * 6.28f, rise = mb(0, 0.10f) / tau; len = (int)(tau * 6 * RATE);
    if (len > LOOP / 2) len = LOOP / 2;
    {   /* a pointer that turns, shrinks, and turns a little quicker with every step */
        float x = a * cosf(ph), y = a * sinf(ph), k = expf(-1 / (tau * RATE)), cw = k * cosf(6.2832f * f / RATE), sw = k * sinf(6.2832f * f / RATE), up = 6.2832f * f * rise / RATE / RATE, q;
        for (i = 0; i < len; i++) { int o = at + i; if (o >= LOOP) o -= LOOP; w[o * 2 + c] += i < 18 ? y * i / 18 : y; q = x * cw - y * sw; y = x * sw + y * cw; x = q; q = cw - sw * up; sw += cw * up; cw = q; }
    }
}
/* noise between two pitches; it goes round without a seam, since the filters run over the same noise twice */
static void hiss(float *w, float lo, float hi, float a, float sway) {
    int c, i, pass; float *q = malloc(sizeof(float) * LOOP); if (!q) return;
    for (c = 0; c < 2; c++) {
        float l1 = 0, l2 = 0, h1 = 0, h2 = 0, kl = 1 - expf(-6.2832f * hi / RATE), kh = 1 - expf(-6.2832f * lo / RATE), p1 = mr() * 6.28f, p2 = mr() * 6.28f, p3 = mr() * 6.28f, e = 1;
        for (i = 0; i < LOOP; i++) q[i] = mr() * 2 - 1;
        for (pass = 0; pass < 2; pass++) for (i = 0; i < LOOP; i++) {
            if (i % 128 == 0) { float t = 6.2832f * i / LOOP; e = 1 + sway * (0.5f * sinf(3 * t + p1) + 0.3f * sinf(11 * t + p2) + 0.2f * sinf(29 * t + p3)); }
            l1 += kl * (q[i] - l1); l2 += kl * (l1 - l2); h1 += kh * (l2 - h1); h2 += kh * (l2 - h1 - h2);
            if (pass) w[i * 2 + c] += a * e * (l2 - h1 - h2);
        }
    }
    free(q);
}
static void level(float *w, int n, float to) { double s = 0; int i; for (i = 0; i < n; i++) s += (double)w[i] * w[i]; s = to / sqrt(s / n + 1e-12); for (i = 0; i < n; i++) w[i] *= (float)s; }

/* One chirp of a cricket: the wing is drawn a few times over the comb, each time a short pure tone. */
static float strokes(float t, float each, float on, int n) { int k = (int)(t / each); float s = t - k * each; if (t < 0 || k >= n || s > on) return 0; s = sinf(PI * s / on); return s * s * (0.55f + 0.45f * fminf((k + 1) / 2.0f, 1)); }
/* 0 field cricket: kri-kri-kri; 1 bell cricket: a long ringing riiiin that swells; 2 a tree cricket's even trill */
static float cricket(int kind, float t, float own) {
    if (kind == 0) { float every = 0.62f + 0.30f * own, s = fmodf(t, every); return strokes(s, 0.036f, 0.026f, own < 0.5f ? 3 : 4); }
    if (kind == 1) { float every = 1.15f + 0.35f * own, s = fmodf(t, every), rest_ = fmodf(t, every * 7); if (rest_ > every * 5) return 0; return strokes(s, 0.0295f, 0.0295f, 28) * smooth(0, 0.35f, s) * (1 - smooth(0.55f, 0.83f, s)); }
    { float every = 3.1f + 2.3f * own, s = fmodf(t, every) / every; return 0.7f * strokes(fmodf(t, 0.024f), 0.024f, 0.019f, 1) * smooth(0, 0.22f, s) * (1 - smooth(0.45f, 0.72f, s)); }
}
static float pitch_of(int kind, float own) { return kind == 0 ? 4150 + 650 * own : kind == 1 ? 3850 + 420 * own : 2750 + 350 * own; }
static void choir(float *w, int autumn) {       /* thirty of them, somewhere */
    int k, i; for (k = 0; k < 30; k++) {
        int kind = autumn ? (k % 5 < 3 ? 1 : k % 5 == 3 ? 0 : 2) : (k % 4 < 3 ? 0 : 2); float own = mr(), f = pitch_of(kind, own), a = mb(0.15f, 0.6f) * (kind == 2 ? 0.20f : 1), side = mr(), off = mr() * 9, l = sqrtf(side), r = sqrtf(1 - side), ph, fade = 0.4f * RATE, period = LOOP / (float)RATE;
        f = floorf(f * period) / period;        /* so that the tone meets itself where the loop closes */
        {   int o = (int)(mr() * LOOP);        /* each takes its breath at another time, so that the loop has no seam */
            float e = 0, d = 0, x = 0, y = a, cw = cosf(6.2832f * f / RATE), sw = sinf(6.2832f * f / RATE), q; (void)ph;
            for (i = 0; i < LOOP; i++) {
                if (i % 24 == 0) { float to = cricket(kind, (i + 24) / (float)RATE + off, own); if (i < fade) to *= i / fade; if (i > LOOP - fade) to *= fmaxf(LOOP - 24 - i, 0) / fade; d = (to - e) / 24; if (i % 4096 == 0) { q = a / sqrtf(x * x + y * y); x *= q; y *= q; } }
                if (o == LOOP) o = 0; e += d; w[o * 2] += x * e * l; w[o * 2 + 1] += x * e * r; o++; q = x * cw + y * sw; y = y * cw - x * sw; x = q;
            }
        }
    }
}

/* Birds whistle: a tone that glides. note() adds one: when, how long, from, over, to which pitch, how loud, trembling and hoarse */
typedef struct { float *w; int n; float len; } song_t;
static void note(song_t *s, float at, float len, float f0, float f1, float f2, float a, float shake, float rough) {
    int i, n = (int)(len * RATE), o = (int)(at * RATE); float ph = 0, q = 0, sh = mb(24, 34);
    for (i = 0; i < n && o + i < s->n; i++) {
        float u = i / (float)n, f = (1 - u) * (1 - u) * f0 + 2 * u * (1 - u) * f1 + u * u * f2, e = powf(sinf(PI * powf(u, 0.72f)), 0.8f), x;
        q += 0.25f * ((mr() * 2 - 1) - q); f *= 1 + shake * sinf(6.2832f * sh * u * len) + rough * q * 0.25f; ph += f / RATE; ph -= floorf(ph);
        x = sinf(6.2832f * ph) + 0.10f * sinf(12.566f * ph) + rough * (0.5f * sinf(12.566f * ph + 1) + 0.35f * sinf(18.85f * ph));
        s->w[o + i] += a * e * x;
    }
    if (at + len > s->len) s->len = at + len;
}
static void sing(song_t *s, int kind) {
    int k, n; float t = 0.02f, f;
    if (kind == SPARROW) for (n = 1 + (int)(mr() * 3.5f), k = 0; k < n; k++) {      /* cheep, chirrup */
        f = mb(3000, 3500); if (mr() < 0.35f) { note(s, t, 0.055f, f, f * 1.45f, f * 1.15f, 0.8f, 0, 0.35f); note(s, t + 0.065f, 0.07f, f * 1.1f, f * 1.5f, f * 0.95f, 1, 0, 0.35f); t += 0.14f; } else { note(s, t, mb(0.075f, 0.12f), f, f * mb(1.35f, 1.7f), f * 0.95f, 1, 0, 0.32f); t += 0.12f; }
        t += mb(0.16f, 0.45f);
    }
    if (kind == ROBIN) for (n = 7 + (int)(mr() * 6), k = 0; k < n; k++) {        /* a clear string of notes, no two phrases alike */
        float d = mb(0.06f, 0.20f), r = mr(), a = 0.55f + 0.45f * sinf(PI * (k + 1.0f) / (n + 1)); f = k == 0 ? mb(4200, 5400) : mb(2300, 4700);
        if (r < 0.40f) note(s, t, d, f, f * mb(0.75f, 1.3f), f * mb(0.8f, 1.15f), a, 0, 0);
        else if (r < 0.70f) { int j, m = 3 + (int)(mr() * 5); for (j = 0; j < m; j++) note(s, t + j * 0.042f, 0.036f, f * 1.12f, f, f * 0.86f, a * 0.8f, 0, 0); d = m * 0.042f; }        /* a quick trill */
        else note(s, t, d + 0.08f, f * 0.94f, f, f * mb(0.8f, 1), a, 0.035f, 0), d += 0.08f;
        t += d + mb(0.015f, 0.09f);
    }
    if (kind == TIT) {        /* two high ones, then it comes down in a trill */
        f = mb(6500, 7000); n = 2 + (mr() < 0.4f); for (k = 0; k < n; k++) { note(s, t, 0.10f, f, f * 1.05f, f * 0.96f, 0.55f, 0, 0); t += 0.15f; }
        n = 5 + (int)(mr() * 8); f = mb(4300, 4800); for (k = 0; k < n; k++) { note(s, t, 0.052f, f * 1.12f, f, f * 0.88f, 0.9f * (1 - 0.4f * k / n), 0, 0.05f); t += 0.071f; }
    }
    if (kind == FINCH) for (n = 1 + (int)(mr() * 2.6f), k = 0; k < n; k++) { f = mb(2350, 2500); note(s, t, 0.27f, f * 1.05f, f, f * 0.80f, 0.9f, 0, 0); t += mb(0.55f, 0.9f); }       /* a soft, sad pew */
    if (kind == SCOLD) for (n = 5 + (int)(mr() * 5), k = 0; k < n; k++) { f = mb(3700, 4500); note(s, t, 0.032f, f * 1.25f, f, f * 0.8f, 0.6f + 0.4f * mr(), 0, 0.8f); t += mb(0.055f, 0.11f); }
    if (kind == CROAK) {        /* a frog: a row of clicks that ring in its throat; two or three times over */
        int i, j, m = 2 + (int)(mr() * 2); float each = mb(0.030f, 0.036f), low = mb(560, 680), high = low * mb(2.1f, 2.5f); for (k = 0; k < m; k++) { int clicks = 6 + (int)(mr() * 4);
            for (j = 0; j < clicks; j++) { int at = (int)((t + j * each * (1 - 0.012f * j)) * RATE); float a = sinf(PI * (j + 1.0f) / (clicks + 1)); for (i = 0; i < RATE / 25 && at + i < s->n; i++) { float u = i / (float)RATE; s->w[at + i] += a * fminf(i / 30.0f, 1) * (expf(-u * 130) * sinf(6.2832f * low * u) + 0.55f * expf(-u * 170) * sinf(6.2832f * high * u)); } }
            t += clicks * each + mb(0.16f, 0.28f); } s->len = t + 0.1f;
    }
    if (kind == PLOP) {         /* something small falls into the water: a slap, and the hole closes with a rising tone */
        int i; float a = 0, f0 = mb(380, 520), ph = 0; s->len = 0.4f; for (i = 0; i < RATE * 2 / 5; i++) { float u = i / (float)RATE, v = u - 0.045f; a += 0.25f * ((mr() * 2 - 1) - a); s->w[i] += a * 0.9f * expf(-u * 45) * fminf(u * 900, 1); if (v > 0) { ph += 6.2832f * f0 * (1 + 9 * v) / RATE; s->w[i] += 0.8f * sinf(ph) * expf(-v * 26) * fminf(v * 300, 1); } }
    }
    if (kind == FLUTTER) {        /* wings: puffs of air, quicker at first */
        float a = 0, b = 0; int i; s->len = 1.0f; for (i = 0; i < RATE; i++) { float u = i / (float)RATE, beat = sinf(6.2832f * (17 * u - 3.0f * u * u)), e = powf(fmaxf(beat, 0), 1.6f) * expf(-u * 2.9f) * fminf(u * 40, 1); a += 0.21f * ((mr() * 2 - 1) - a); b += 0.05f * (a - b); s->w[i] += (a - b) * e * 2.6f; }
    }
}
static void make_take(take_t *t, int kind) {
    enum { MAXN = RATE * 5, TAIL = RATE * 9 / 10 }; song_t s; int i, k, n; float peak = 1e-6f, lo = 0, lo2 = 0; memset(&s, 0, sizeof s); s.w = calloc(MAXN + TAIL, sizeof(float)); s.n = MAXN; if (!s.w) return;
    sing(&s, kind); n = (int)(s.len * RATE) + 400; if (n > MAXN) n = MAXN;
    for (i = 0; i < n; i++) peak = fmaxf(peak, fabsf(s.w[i])); for (i = 0; i < n; i++) s.w[i] /= peak;
    t->far_ = calloc(n + TAIL, sizeof(float)); if (!t->far_) return;
    for (i = 0; i < n; i++) t->far_[i] = s.w[i] * 0.62f;
    for (k = 0; k < 46; k++) { int d = (int)(RATE * (0.018f + 0.86f * powf(mr(), 1.7f))); float a = 0.17f * expf(-d / (RATE * 0.24f)) * (mr() < 0.5f ? -1 : 1); { float *to = t->far_ + d; const float *from = s.w; for (i = 0; i < n; i++) to[i] += from[i] * a; } }     /* woods and hills send it back from all sides */
    for (i = 0; i < n + TAIL; i++) { lo += 0.52f * (t->far_[i] - lo); lo2 += 0.62f * (lo - lo2); t->far_[i] = lo2; }        /* the air swallows what is shrill */
    t->w = s.w; t->n = n + TAIL;
}
static int make_all(void *unused) {
    int i, k, c; Uint32 t0 = SDL_GetTicks(); (void)unused; SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (k = 0; k < KINDS; k++) for (i = 0; i < TAKES; i++) make_take(&take[k][i], k);
    if (getenv("HMBTN_NATURELOG")) rt_log("nature: birds made after %u ms\n", SDL_GetTicks() - t0);
    for (k = 0; k < LOOPS; k++) {
        float *w = calloc(LOOP * 2, sizeof(float)); if (!w) return 0;
        if (k == BROOK) { for (c = 0; c < 2; c++) for (i = 0; i < 900 * 14; i++) bubble(w, c, mr() * 14, 380 * powf(9.0f, powf(mr(), 1.25f)), 0.05f + mr() * mr() * mr() * mr(), mb(0.035f, 0.09f)); level(w, LOOP * 2, 0.72f); hiss(w, 260, 1500, 1.5f, 0.35f); }
        if (k == FALL) { hiss(w, 90, 900, 2.6f, 0.15f); hiss(w, 500, 4200, 1.25f, 0.2f); for (c = 0; c < 2; c++) for (i = 0; i < 500 * 14; i++) bubble(w, c, mr() * 14, 250 * powf(9.0f, mr()), 0.10f * mr() * mr(), 0.10f); }
        if (k == SHORE) { static const float lap[5] = { 0.6f, 3.3f, 6.4f, 8.7f, 11.6f }; int j; for (c = 0; c < 2; c++) for (j = 0; j < 5; j++) for (i = 0; i < 210; i++) { float d = (mr() + mr() + mr()) * 0.62f; bubble(w, c, lap[j] + (c ^ (j & 1)) * 0.05f + d * (0.8f + 0.25f * (j % 3)), 260 * powf(5.0f, mr() * mr()), (0.1f + mr() * mr() * mr()) * (1 - d / 2.2f), mb(0.05f, 0.11f)); } level(w, LOOP * 2, 0.8f); hiss(w, 200, 900, 0.9f, 0.7f); }
        if (k == SUMMER || k == AUTUMN) choir(w, k == AUTUMN);
        level(w, LOOP * 2, 1); loop_[k] = w; if (getenv("HMBTN_NATURELOG")) rt_log("nature: sound %d made after %u ms\n", k, SDL_GetTicks() - t0);
    }
    SDL_MemoryBarrierRelease(); SDL_AtomicSet(&made, 1); return 0;
}
static int have(void) {
    static int asked; if (!asked) { extern int timers_turbo; SDL_Thread *t = SDL_CreateThread(make_all, "nature", 0); asked = 1; if (timers_turbo) SDL_WaitThread(t, 0); else SDL_DetachThread(t); }
    if (!SDL_AtomicGet(&made)) return 0; SDL_MemoryBarrierAcquire(); return 1;
}

/* ------------------------------------------------------------ the land: where the water runs and the grass stands */
#define SINGERS 1500
static struct { int w, h, fresh; float x, z, step, *y; u8 *ok; } land;       /* ok: 0 nowhere, 1 ground, 2 grass */
static float (*wet)[2]; static int nwet, calm, falls; static float fall[3], wet_part;
static struct { float p[3], own, hush, sing; int kind; } insect[SINGERS]; static int ninsect;
void nature_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind) {
    int i; free(land.y); free(land.ok); land.w = w; land.h = h; land.x = x; land.z = z; land.step = step; land.fresh = 1;
    land.y = malloc(sizeof(float) * w * h); land.ok = malloc((size_t)w * h); if (!land.y || !land.ok) { land.w = land.h = 0; return; }
    memcpy(land.y, height, sizeof(float) * w * h); for (i = 0; i < w * h; i++) land.ok[i] = !kind[i * 4 + 3] ? 0 : kind[i * 4 + 2] ? 2 : 1;
}
static void settle(int season) {
    int i, n = land.w * land.h, grass = 0, skip = 0; float y, pond = water_body(1) ? water_level(1) : 1e9f; land.fresh = 0; nwet = ninsect = 0; free(wet); wet = 0; if (n <= 0) return;
    calm = RD16(AREA_PLACE) == 13; falls = water_falls(fall); wet = malloc(sizeof *wet * (n / 4 + 1)); if (!wet) return;
    for (i = 0; i < n; i++) {
        float x = land.x + (i % land.w + 0.5f) * land.step, z = land.z + (i / land.w + 0.5f) * land.step; if (land.ok[i] == 2) grass++;
        if (!water_wet(x, z, &y) || fabsf(y - pond) < 14) continue;        /* the pond lies still */
        if (++skip % 4 == 0) { wet[nwet][0] = x; wet[nwet++][1] = z; }
    }
    wet_part = land.step * land.step * 4;
    {   int gw = (int)(land.w * land.step / 620) + 1, gh = (int)(land.h * land.step / 620) + 1;        /* one to every so much grass */
        for (i = 0; i < gw * gh && ninsect < SINGERS; i++) {
            float x = land.x + (i % gw + rnd()) * 620, z = land.z + (i / gw + rnd()) * 620; int a = (int)((x - land.x) / land.step), b = (int)((z - land.z) / land.step), c = b * land.w + a;
            if (a >= land.w || b >= land.h || land.ok[c] != 2 || rnd() < 0.12f) continue;
            insect[ninsect].p[0] = x; insect[ninsect].p[1] = land.y[c]; insect[ninsect].p[2] = z; insect[ninsect].own = rnd(); insect[ninsect].hush = 0; insect[ninsect].sing = 1; insect[ninsect++].kind = season == 2 ? rnd() < 0.62f : 0;
        }
    }
    if (getenv("HMBTN_NATURELOG")) rt_log("nature: place %d, map %u: %d pieces of running water, waterfall %d, %d crickets in %d squares of grass\n", RD16(AREA_PLACE), RD32(AREA_MAP), nwet, falls, ninsect, grass);
}

/* ------------------------------------------------------------ who is heard */
typedef struct { const take_t *t; int at; float near_, far_, l, r; } play_t;
static play_t play[12];
static struct { int kind, bird, left; float p[3], wait; } bout[3];       /* a singer and how many phrases he still has in him */
static float music = 1;             /* how loud the game's own music is, 1: as on a sunny day */
static float hero[3], right_[3], want[LOOPS], side[LOOPS], amount[LOOPS], lean[LOOPS], open_, birds_, night_; static int alive; static float call_wait = 1;

int nature_ready(void) { return gpu_gl && port_nature && outdoors(); }
static void ears(const float *p, float *l, float *r) {       /* from which side of the picture; both ears hear everything */
    float d[3] = { p[0] - hero[0], p[1] - hero[1], p[2] - hero[2] }, s = d[0] * right_[0] + d[1] * right_[1] + d[2] * right_[2], away = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); s = 0.78f * s / (away + 420); *l = sqrtf(0.5f * (1 - s)); *r = sqrtf(0.5f * (1 + s));
}
static void call_(int kind, const float *p, float loud) {
    int i, best = 0; float d = sqrtf((p[0] - hero[0]) * (p[0] - hero[0]) + (p[1] - hero[1]) * (p[1] - hero[1]) + (p[2] - hero[2]) * (p[2] - hero[2])), g = loud / (1 + d / 1100), f = smooth(300, 3200, d); play_t *q;
    for (i = 0; i < 12; i++) { if (!play[i].t) { best = i; break; } if (play[i].at > play[best].at) best = i; }
    q = &play[best]; q->t = &take[kind][(int)(rnd() * (TAKES - 0.01f))]; q->at = 0; q->near_ = g * (1 - f) * 0.9f; q->far_ = g * (0.35f + 0.85f * f); ears(p, &q->l, &q->r);
}
void nature_frog(const float p[3], int plop) { if (port_nature && alive && SDL_AtomicGet(&made)) call_(plop ? PLOP : CROAK, p, plop ? 1500 * among(0.6f, 0.9f) : 1150 * among(0.7f, 1)); }
static float hour(void) { return (s16)RD16(HOUR) + (s16)RD16(MINUTE) / 60.0f; }
static const float VOICE[KINDS] = { 1500, 1500, 1050, 1350, 1500, 1500, 1150, 1500 };

static void birds(float dt, int season) {
    static const float LIKES[4] = { 1, 0.75f, 0.5f, 0.28f }; static int was[64]; float t = hour(), k, p[3]; int i, kind, st, w = RD16(WEATHER);
    k = (0.30f + 0.70f * (1 - smooth(8.5f, 11.0f, t)) + 0.28f * smooth(15.5f, 16.5f, t)) * smooth(4.6f, 5.6f, t) * (1 - smooth(17.6f, 18.4f, t)) * LIKES[season]; if (w) k *= w == 2 ? 0.25f : 0;
    birds_ = k;
    if (port_birds) for (i = 0; i < 64 && (st = wings_bird(i, p, &kind)) >= 0; i++) {     /* scared up by him? */
        if (st == 1 && was[i] > 1 && hypotf(p[0] - hero[0], p[2] - hero[2]) < 900) { call_(FLUTTER, p, VOICE[FLUTTER] * among(0.5f, 0.9f)); if (rnd() < 0.5f) { call_(SCOLD, p, VOICE[SCOLD] * 0.7f); for (kind = 0; kind < 3; kind++) if (hypotf(bout[kind].p[0] - hero[0], bout[kind].p[2] - hero[2]) < 1500) bout[kind].left = 0; call_wait = fmaxf(call_wait, among(3, 6)); } }
        was[i] = st;
    }
    for (i = 0; i < 3; i++) if (bout[i].left > 0 && (bout[i].wait -= dt) < 0) {
        if (bout[i].bird >= 0) { st = wings_bird(bout[i].bird, p, &kind); if (st < 2) { bout[i].left = 0; continue; } memcpy(bout[i].p, p, 12); }
        if (k <= 0) { bout[i].left = 0; continue; }
        call_(bout[i].kind, bout[i].p, VOICE[bout[i].kind] * among(0.75f, 1)); bout[i].left--; bout[i].wait = bout[i].kind == ROBIN ? among(3.6f, 6.5f) : bout[i].kind == TIT ? among(1.9f, 3.6f) : among(1.4f, 4.5f);
    }
    if (k <= 0.01f || (call_wait -= dt * k) > 0) return;
    call_wait = among(1.6f, 5.0f); for (i = 0; i < 3 && bout[i].left > 0; i++) {} if (i == 3) return;
    bout[i].bird = -1; bout[i].wait = 0;
    if (port_birds && rnd() < 0.6f) { int pick = -1, n = 0, j; for (j = 0; j < 64 && (st = wings_bird(j, p, &kind)) >= 0; j++) if (st >= 2 && hypotf(p[0] - hero[0], p[2] - hero[2]) < 3200 && rnd() * ++n < 1) pick = j; if (pick >= 0) { wings_bird(pick, bout[i].p, &kind); bout[i].bird = pick; bout[i].kind = kind == 0 ? SPARROW : kind == 1 ? ROBIN : kind == 2 ? TIT : FINCH; } }
    if (bout[i].bird < 0 && RD16(AREA_PLACE) == 44) return;        /* the beach belongs to the gulls */
    if (bout[i].bird < 0) {     /* one that is not in the picture */
        float a = among(0, 2 * PI), d = among(2300, 5200), r = rnd(); bout[i].p[0] = hero[0] + cosf(a) * d; bout[i].p[2] = hero[2] + sinf(a) * d; bout[i].p[1] = hero[1] - 500; bout[i].kind = season == 3 ? (r < 0.4f ? FINCH : r < 0.75f ? TIT : SPARROW) : r < 0.45f ? ROBIN : r < 0.8f ? TIT : SPARROW;
    }
    bout[i].left = bout[i].kind == ROBIN ? 2 + (int)(rnd() * 4) : 1 + (int)(rnd() * 4);
}

void nature_scene(const view_t *v) {
    static u32 last; static int seasons = -2, was; static float ran; float dt = (vblank_count - last) / 60.0f, p[3]; int k, i, season; double s = 0, sx = 0;
    if (!have()) return;
    if (seasons == -2) seasons = getenv("HMBTN_SEASON") ? atoi(getenv("HMBTN_SEASON")) & 3 : -1;
    season = seasons >= 0 ? seasons : RD16(SEASON) & 3; last = vblank_count; alive = 40; for (k = 0; k < 3; k++) { p[k] = (float)(s32)RD32(HERO + k * 4); right_[k] = v->m[k]; }
    if (dt > 2 || land.fresh || season != was || hypotf(p[0] - hero[0], p[2] - hero[2]) > 1500) { memset(bout, 0, sizeof bout); call_wait = among(0.3f, 1.5f); dt = 0; ran = 1; }
    was = season; memcpy(hero, p, 12); if (land.fresh) settle(season);
    birds(dt, season);
    if ((ran += dt) < 0.1f) return;
    ran = 0; for (k = 0; k < LOOPS; k++) want[k] = 0;
    for (i = 0; i < nwet; i++) { float dx = wet[i][0] - hero[0], dz = wet[i][1] - hero[2], d2 = dx * dx + dz * dz, e = 1 / (d2 + 9.0e4f); if (d2 > 2.5e7f) continue; e *= e; s += e; sx += e * (dx * right_[0] + dz * right_[2]) / (sqrtf(d2) + 300); }
    if (s > 0) { float a = (float)sqrt(s * wet_part * 9.0e4 / PI); k = calm ? SHORE : BROOK; want[k] = (calm ? 300 : 470) * fminf(a, 1) * smooth(0.02f, 0.12f, a); side[k] = 0.75f * (float)(sx / s); }
    if (falls) { float d = hypotf(fall[0] - hero[0], fall[2] - hero[2]); want[FALL] = 900 / (1 + d * d / (1500.0f * 1500.0f)); side[FALL] = 0.75f * ((fall[0] - hero[0]) * right_[0] + (fall[2] - hero[2]) * right_[2]) / (d + 300); }
    {   float t = hour(), w = RD16(WEATHER); if (t < 12) t += 24; night_ = ninsect && (season == 1 || season == 2) && w == 0 ? smooth(18.6f, 20.2f, t) * (1 - smooth(28.0f, 29.4f, t)) : 0;
        if (season == 2) night_ *= 1 - 0.55f * smooth(18, 28, RD16(DAY));      /* it gets cold for them */
        want[season == 2 ? AUTUMN : SUMMER] = 105 * night_ * fminf(ninsect / 30.0f, 1); }
}

/* ------------------------------------------------------------ all of it together */
#define NEAREST 5
static struct { int who; float amp, l, r, ph; double t; } voice[NEAREST];
static int quiet_; static float next_;
static void insects(float *mix, int frames) {
    int i, k, j; quiet_ = 0; next_ = 1e6f; float dt = frames / (float)RATE;
    for (i = 0; i < ninsect; i++) {
        float d = hypotf(insect[i].p[0] - hero[0], insect[i].p[2] - hero[2]);
        if (d < 580 - 130 * insect[i].own && fabsf(insect[i].p[1] - hero[1]) < 500) insect[i].hush = 2.5f + 5 * insect[i].own; else insect[i].hush = fmaxf(insect[i].hush - dt, 0);
        quiet_ += insect[i].hush > 0; if (d < next_) next_ = d; insect[i].sing += clampf((insect[i].hush > 0 ? 0 : 1) - insect[i].sing, -dt * 14, dt * 0.8f);
    }
    for (k = 0; k < NEAREST; k++) {     /* the nearest ones by themselves; a voice stays with its singer while it is heard */
        float best = 1e9f, d; int keep = voice[k].who >= 0 && voice[k].who < ninsect && hypotf(insect[voice[k].who].p[0] - hero[0], insect[voice[k].who].p[2] - hero[2]) < 2300, pick = -1;
        if (!keep && voice[k].amp < 1) { for (i = 0; i < ninsect; i++) { for (j = 0; j < NEAREST; j++) if (j != k && voice[j].who == i) break; if (j < NEAREST) continue; d = hypotf(insect[i].p[0] - hero[0], insect[i].p[2] - hero[2]); if (d < best && d < 1900) { best = d; pick = i; } } if (pick >= 0 || !keep) { voice[k].who = pick; voice[k].t = rnd() * 5; keep = pick >= 0; } }
        if (voice[k].who < 0 || voice[k].who >= ninsect) { voice[k].amp = 0; voice[k].who = -1; continue; }
        i = voice[k].who; d = hypotf(insect[i].p[0] - hero[0], insect[i].p[2] - hero[2]);
        {   float to = keep ? night_ * insect[i].sing * 1250 * (insect[i].kind ? 0.9f : 1) / (1 + (d / 520) * (d / 520)) : 0, a = voice[k].amp, da, f = pitch_of(insect[i].kind, insect[i].own) / RATE, l, r; to = a + (to - a) * 0.25f; da = (to - a) / frames; ears(insect[i].p, &l, &r);
            for (j = 0; j < frames; j++, a += da) { float e; voice[k].ph += f; if (voice[k].ph >= 1) voice[k].ph -= 1; if (a < 1) continue; e = cricket(insect[i].kind, (float)(voice[k].t + j / (double)RATE), insect[i].own); if (e > 0) { e *= a * sinf(6.2832f * voice[k].ph); mix[j * 2] += e * l; mix[j * 2 + 1] += e * r; } }
            voice[k].amp = to; voice[k].l = l; voice[k].r = r; voice[k].t += dt; if (voice[k].t > 3000) voice[k].t = 0; }
    }
}
void nature_sound(s16 *pcm, int frames) {
    static float mix[2048 * 2]; static int at, only = -1; static float loud; float to, da; int i, k, c;
    if (only < 0) { only = getenv("HMBTN_NATUREONLY") != 0; for (k = 0; k < NEAREST; k++) voice[k].who = -1; }        /* tests: nothing but this */
    if (only) memset(pcm, 0, sizeof(s16) * 2 * frames);
    if (alive > 0) alive--;
    open_ += clampf((alive && port_nature ? 1.0f : 0.0f) - open_, -0.05f, 0.03f); if (open_ <= 0.0001f && loud <= 0.0001f) { for (k = 0; k < 12; k++) play[k].t = 0; for (k = 0; k < LOOPS; k++) amount[k] = 0; return; }
    if (!have() || frames > 2048) return;
    memset(mix, 0, sizeof(float) * 2 * frames);
    { double s = 0; for (i = 0; i < frames * 2; i++) s += (double)pcm[i] * pcm[i]; if (!only) music += (clampf((float)sqrt(s / frames / 2) / 1800, 0, 1) - music) * 0.006f; }        /* under the music the water has to be louder to be heard */
    for (k = 0; k < LOOPS; k++) {
        float a = amount[k], b = a + (want[k] * (k < SUMMER ? 1 + 0.9f * music : 1) - a) * 0.06f; const float *w = loop_[k]; lean[k] += (side[k] - lean[k]) * 0.08f; amount[k] = b; if (a < 0.5f && b < 0.5f) continue;
        {   float l = sqrtf(1 - lean[k]), r = sqrtf(1 + lean[k]); da = (b - a) / frames; for (i = 0; i < frames; i++, a += da) { int q = (at + i + k * 9973) % LOOP; mix[i * 2] += w[q * 2] * a * l; mix[i * 2 + 1] += w[q * 2 + 1] * a * r; } }
    }
    at = (at + frames) % LOOP;
    for (k = 0; k < 12; k++) if (play[k].t && play[k].t->w) {
        play_t *q = &play[k]; int n = q->t->n - q->at; if (n > frames) n = frames;
        for (i = 0; i < n; i++, q->at++) { float s = q->t->w[q->at] * q->near_ + q->t->far_[q->at] * q->far_; mix[i * 2] += s * q->l * 1.41f; mix[i * 2 + 1] += s * q->r * 1.41f; }
        if (q->at >= q->t->n) q->t = 0;
    }
    if (night_ > 0) insects(mix, frames); else for (k = 0; k < NEAREST; k++) voice[k].amp = 0;
    to = open_ * spu_master(); da = (to - loud) / frames;
    for (i = 0; i < frames; i++, loud += da) for (c = 0; c < 2; c++) { float s = pcm[i * 2 + c] + mix[i * 2 + c] * loud; pcm[i * 2 + c] = (s16)(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
    loud = to;
    {   static int log_on = -1, n; if (log_on < 0) log_on = getenv("HMBTN_NATURELOG") != 0;
        if (log_on && n++ % 100 == 0) { double s = 0; for (i = 0; i < frames * 2; i++) s += (double)mix[i] * mix[i]; rt_log("nature: loud %.2f open %.2f, all %.0f, brook %.0f fall %.0f shore %.0f choir %.0f %.0f, birds %.2f night %.2f, singing %d %d %d, crickets silent %d, next one %.0f, heard alone %.0f %.0f %.0f, he is at %.0f %.0f\n", loud, open_, sqrt(s / frames / 2), amount[0], amount[1], amount[2], amount[3], amount[4], birds_, night_, bout[0].left, bout[1].left, bout[2].left, quiet_, next_, voice[0].amp, voice[1].amp, voice[2].amp, hero[0], hero[2]); }
    }
}
