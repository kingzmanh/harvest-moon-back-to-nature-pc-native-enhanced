/* What a storm leaves behind. It tears twigs off the trees and carries them a good way downwind,
 * and the sea throws up seaweed, shells and driftwood in a line where the highest waves ended.
 * It all lies there on the morning after. Twelve hours later half of it goes, but only when he has
 * been in a house or is on his farm - and never while it can be seen; the rest goes while he sleeps.
 * Everything keeps its place; only his feet push the light things aside. */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "after.h"
#include "amount.h"
#include "water.h"
#include "sand.h"
#include "sun.h"
#include "wet.h"
#include "dew.h"
#include "weeds.h"
#include "crops.h"
#include "stones.h"
#include "ship.h"
#include "rooms.h"
extern int rooms_buried(void);

int port_after = 1;
#define SEASON  0x80070CF2u
#define HERO    0x80071B00u
#define PI 3.14159265f
#define DT (1 / 60.0f)

static u32 seed = 1;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x51ED270Bu) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }

/* ------------------------------------------------------------ when: the days since the storm, kept with each save */
#define KEPT 24
#define PLACED 80            /* maps from here on are inside something */
#define FILE_ "memcards/after_storm.dat"
typedef struct { u32 mark; s16 half, number; } kept_t;
static int since = 99, half, leaving, number, waits = 99, waits_no;        /* since: days; half: half of it is gone; leaving: that half goes piece by piece, out of his sight; waits: a save's: 0 all, 1 half, 99 nothing; number: which storm it was; each leaves its things at other places */
static u32 mark_of(const u8 *d, u32 n) { u32 h = 2166136261u; while (n--) h = (h ^ *d++) * 16777619u; return h; }
static int all_kept(kept_t *k) { char head[4]; int n = 0; FILE *f = fopen(FILE_, "rb"); if (!f) return 0; if (fread(head, 1, 4, f) == 4 && !memcmp(head, "AST2", 4)) n = (int)fread(k, sizeof *k, KEPT, f); fclose(f); return n; }
void after_day(int sky) { half = leaving = 0; if (sky == 3) { since = 0; number = RD16(SEASON + 2) + 31 * RD16(SEASON - 2); } else if (since < 99) since++; }
void after_saved(const u8 *data, u32 len) {
    kept_t k[KEPT + 1]; FILE *f; int i, n, bad; if (since > 0) return;
    n = all_kept(k + 1); k[0] = (kept_t){ mark_of(data, len), (s16)half, (s16)number };
    if (!(f = fopen(FILE_ ".new", "wb"))) { rt_log("after: cannot write " FILE_ "\n"); return; }
    fwrite("AST2", 4, 1, f); fwrite(&k[0], sizeof k[0], 1, f); for (i = 1; i <= n && i < KEPT; i++) if (k[i].mark != k[0].mark) fwrite(&k[i], sizeof k[i], 1, f);
    bad = ferror(f); if (fclose(f) || bad) { remove(FILE_ ".new"); rt_log("after: cannot write " FILE_ "\n"); } else { remove(FILE_); rename(FILE_ ".new", FILE_); }
}
void after_read(const u8 *data, u32 len) { kept_t k[KEPT]; int i, n = all_kept(k); u32 m = mark_of(data, len); waits = 99; waits_no = 0; for (i = 0; i < n; i++) if (k[i].mark == m) { waits = k[i].half; waits_no = k[i].number; break; } }
/* two players: the same storm, and what is gone is gone for both */
static u32 leaves_map;
void after_past(s16 *p) { p[0] = (s16)since; p[1] = (s16)half; p[2] = (s16)number; p[3] = 0; }
void after_same(const s16 *p, int whole) {
    if (whole && (p[0] != since || p[2] != number)) { since = p[0]; number = p[2]; half = p[1]; leaving = 0; }
    if (since == 0 && p[0] == 0 && p[1] && !half) { half = 1; leaving = in_play() && outdoors(); leaves_map = RD32(AREA_MAP); }
}
void after_start(void) {
    if (getenv("HMBTN_AFTERKEEP")) { static const u8 a[4] = "one", b[4] = "two"; int i; since = 0; half = atoi(getenv("HMBTN_AFTERKEEP")) == 1; number = 45; after_saved(a, 4); since = 99; after_saved(b, 4); for (i = 0; i < 2; i++) { after_read(i ? b : a, 4); rt_log("after: save %d has %d, number %d\n", i, waits, waits_no); } after_read(a, 4); }      /* tests: a save with a storm and one without */
    since = waits < 2 ? 0 : 99; half = waits == 1; leaving = 0; number = waits_no; waits = 99;
}
int after_age(void) {
    static int test = -2; int s = RD16(SEASON) & 3; if (test == -2) test = getenv("HMBTN_AFTERDAY") ? atoi(getenv("HMBTN_AFTERDAY")) : -1;      /* tests: so many days after a storm, always */
    if (!gpu_gl || !port_after || s == 3 || !outdoors()) return -1;
    return (test >= 0 ? test : since) == 0 ? 0 : -1;
}
static int minutes(void) { int t = RD16(SEASON + 6) * 60 + RD16(SEASON + 8); return t < 360 ? t + 1080 : t - 360; }       /* since six in the morning */
float after_share(void) { return after_age() < 0 ? 0 : (half && !leaving ? 0.5f : 1) * AMT(AFTER); }
int after_leaving(void) { return leaving; }
void after_tick(void) {         /* every picture, wherever he is */
    { extern void link_frame(void); link_frame(); }
    static int farm; int here = in_play(), house = here && RD32(AREA_MAP) >= PLACED && !cave_here() && !rooms_buried(), home = here && on_farm() && outdoors();
    if (!half && (house || home) && minutes() >= 720) { half = 1; leaving = home && farm; if (getenv("HMBTN_AFTERLOG")) rt_log("after: half of it goes at minute %d, blank %u, map %u, %s\n", minutes() + 360, vblank_count, RD32(AREA_MAP), leaving ? "piece by piece" : "at once"); }
    if (here && !home && !(leaving && leaves_map == RD32(AREA_MAP) && outdoors())) leaving = 0;
    farm = home;
}

/* ------------------------------------------------------------ the shapes; about 1 long, they lie on y 0, y goes up */
typedef struct { float p[3], n[3], at[4], c[4]; } corner_t;     /* at: along, across, its own number, open to the sky; c: colour and which part it is */
enum { BARK, TORN, LEAF, NEEDLE, OLD, WEED, SHEET, SHELL };
enum { TWIG, BARE = 3, SPRIG = 4, DRIFT = 6, KELP = 8, GREENS = 11, FAN = 13, MUSSEL, WHELK, SHAPES };
static corner_t *mesh; static int ncorner, room; static struct { int first, count; } shape[SHAPES];
static void put(const float *p, const float *n, float a, float b, float c, float d, const float *col, int part) {
    corner_t *q; if (ncorner == room) { room = room ? room * 2 : 16384; mesh = realloc(mesh, sizeof *mesh * (size_t)room); }
    q = &mesh[ncorner++]; memcpy(q->p, p, 12); memcpy(q->n, n, 12); q->at[0] = a; q->at[1] = b; q->at[2] = c; q->at[3] = d; memcpy(q->c, col, 12); q->c[3] = (float)part;
}
static const int QUAD[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
static void norm(float *a) { float l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) + 1e-9f; a[0] /= l; a[1] /= l; a[2] /= l; }
/* a round piece of wood along a line of points */
static void tube(const float (*P)[3], const float *r, int n, int sides, const float *lo, const float *hi, int part, float rough) {
    float C[14][9][3], N[14][9][3], id = rnd(); int i, j, k;
    for (i = 0; i < n; i++) {
        const float *a = P[i ? i - 1 : 0], *b = P[i < n - 1 ? i + 1 : n - 1]; float t[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, s[3], u[3]; norm(t);
        s[0] = -t[2]; s[1] = 0; s[2] = t[0]; norm(s); u[0] = t[1] * s[2] - t[2] * s[1]; u[1] = t[2] * s[0] - t[0] * s[2]; u[2] = t[0] * s[1] - t[1] * s[0]; if (u[1] < 0) for (k = 0; k < 3; k++) u[k] = -u[k];
        for (j = 0; j <= sides; j++) { float w = (j % sides) * 2 * PI / sides, c = cosf(w), d = sinf(w), q = r[i] * (1 + rough * sinf(i * 2.3f + j % sides * 1.9f + id * 9)); for (k = 0; k < 3; k++) { N[i][j][k] = s[k] * c + u[k] * d; C[i][j][k] = P[i][k] + N[i][j][k] * q; } }
    }
    for (i = 0; i < n - 1; i++) for (j = 0; j < sides; j++) for (k = 0; k < 6; k++) {
        int a = i + QUAD[k][0], b = j + QUAD[k][1], m; float t = (float)a / (n - 1), col[3]; for (m = 0; m < 3; m++) col[m] = lo[m] + (hi[m] - lo[m]) * t; put(C[a][b], N[a][b], t, (float)b / sides, id, 0.70f + 0.30f * smooth(-0.8f, 0.5f, N[a][b][1]), col, part);
    }
}
static void end_of(const float *p, const float *way, float r, const float *col) {       /* where it broke: pale splinters */
    int i, k; float w[3] = { way[0], way[1], way[2] }, s[3], u[3] = { 0, 1, 0 }; norm(w); s[0] = -w[2]; s[1] = 0; s[2] = w[0]; norm(s);
    for (i = 0; i < 6; i++) { float q[3][3], n[3]; for (k = 0; k < 2; k++) { float a = (i + k) * PI / 3; int m; for (m = 0; m < 3; m++) q[k][m] = p[m] + (s[m] * cosf(a) + u[m] * sinf(a)) * r; } { float a = (i + 0.5f) * PI / 3, l = r * among(0.4f, 2.4f); int m; for (m = 0; m < 3; m++) { q[2][m] = p[m] + w[m] * l + (s[m] * cosf(a) + u[m] * sinf(a)) * r * 0.35f; n[m] = s[m] * cosf(a) + u[m] * sinf(a) + w[m] * 0.6f; } } norm(n); for (k = 0; k < 3; k++) put(q[k], n, 0, 0, 0, 1, col, TORN); }
}
/* a leaf from its stalk outwards: folded along the rib, the tip hangs down */
static void leaf(const float *from, float a, float len, float wide, float rise, const float *col) {
    enum { N = 6 }; float C[N + 1][3][3], nl[2][3], id = rnd(), roll = among(-0.5f, 0.5f), c = cosf(a), s = sinf(a); int i, k;
    for (i = 0; i <= N; i++) { float t = (float)i / N, w = wide * powf(sinf(PI * powf(fminf(t, 0.999f), 0.75f)), 0.8f) + 0.002f, y = from[1] + rise * t * len * (1.6f - 1.5f * t); for (k = 0; k < 3; k++) { float x = (float)(k - 1); C[i][k][0] = from[0] + c * t * len - s * x * w; C[i][k][1] = fmaxf(y + fabsf(x) * w * 0.45f + x * w * roll, 0.004f + 0.006f * (k != 1)); C[i][k][2] = from[2] + s * t * len + c * x * w; } }
    for (k = 0; k < 2; k++) { float x = k ? -1.0f : 1.0f; nl[k][0] = -s * x * (0.45f - x * roll) * 1.0f; nl[k][1] = 1; nl[k][2] = c * x * (0.45f - x * roll); norm(nl[k]); }
    for (i = 0; i < N; i++) for (k = 0; k < 2; k++) { int j; for (j = 0; j < 6; j++) { int q = i + QUAD[j][0], x = k + QUAD[j][1]; put(C[q][x], nl[k], (float)q / N, (float)(x - 1), id, 0.85f + 0.15f * (float)q / N, col, LEAF); } }
}
static void shoot(const float *from, float a, float len, float r, int leaves, int needles, int deep, const float *wood, const float *green) {
    enum { N = 7 }; float P[N][3], R[N], b = a, bend = among(-0.5f, 0.5f), tip[3], up = among(0.02f, 0.09f); int i, k; static const float torn[3] = { 0.80f, 0.68f, 0.46f };
    memcpy(P[0], from, 12); R[0] = r; if (deep) b = a - bend * 0.5f;
    for (i = 1; i < N; i++) { float t = (float)i / (N - 1); b += bend / N + among(-0.13f, 0.13f); P[i][0] = P[i - 1][0] + cosf(b) * len / (N - 1); P[i][2] = P[i - 1][2] + sinf(b) * len / (N - 1); R[i] = r * (1 - 0.62f * t); P[i][1] = R[i] + (deep ? from[1] - r : 0) * (1 - t) + up * sinf(PI * t) * (deep ? 1.4f : 0.6f); }
    tube(P, R, N, 6, wood, wood, BARK, 0.10f); if (!deep) { float w[3] = { P[0][0] - P[1][0], 0, P[0][2] - P[1][2] }; end_of(P[0], w, R[0], torn); }
    memcpy(tip, P[N - 1], 12);
    if (needles) for (i = 0; i < needles; i++) for (k = 0; k < 2; k++) {        /* flat rows to both sides, a few upwards */
        float t = 0.10f + 0.90f * (i + rnd() * 0.6f) / needles, x = t * (N - 1); int j = (int)x < N - 1 ? (int)x : N - 2; float f = x - j, p[3], d = b * 0 + atan2f(P[j + 1][2] - P[j][2], P[j + 1][0] - P[j][0]) + (k ? 1 : -1) * among(0.65f, 1.05f), l = 0.125f * (1 - 0.55f * t * t) * among(0.8f, 1.15f), w = 0.0085f, q[4][3], n[3] = { among(-0.35f, 0.35f), 1, among(-0.35f, 0.35f) }, id = rnd(), high = among(0.0f, 0.55f); int m;
        for (m = 0; m < 3; m++) p[m] = P[j][m] + (P[j + 1][m] - P[j][m]) * f; norm(n);
        for (m = 0; m < 4; m++) { float s = m & 1 ? 1.0f : -1.0f, e = m > 1 ? 1.0f : 0, g = e ? 0.35f : 1; q[m][0] = p[0] + cosf(d) * l * e - sinf(d) * w * s * g; q[m][2] = p[2] + sinf(d) * l * e + cosf(d) * w * s * g; q[m][1] = fmaxf(p[1] + high * l * e, 0.004f); }
        { static const int o[6] = { 0, 1, 2, 2, 1, 3 }; for (m = 0; m < 6; m++) put(q[o[m]], n, o[m] > 1 ? 1.0f : 0, 0, id, o[m] > 1 ? 1.0f : 0.6f, green, NEEDLE); }
    }
    for (i = 0; i < leaves; i++) { float t = i ? 1 - 0.80f * i / leaves : 1, x = t * (N - 1); int j = (int)x < N - 1 ? (int)x : N - 2; float f = x - j, p[3], w = i ? (i & 1 ? 1 : -1) * among(0.6f, 1.2f) : among(-0.3f, 0.3f); int m; for (m = 0; m < 3; m++) p[m] = P[j][m] + (P[j + 1][m] - P[j][m]) * f; leaf(p, b + w, among(0.15f, 0.21f), among(0.040f, 0.056f), among(0.1f, 0.6f), green); }
    if (deep < 2) for (i = 0; i < (deep ? 1 : 4); i++) {         /* the side shoots */
        float t = deep ? 0.45f : 0.24f + 0.18f * i + among(-0.05f, 0.05f), x = t * (N - 1); int j = (int)x; float f = x - j, p[3]; int m; for (m = 0; m < 3; m++) p[m] = P[j][m] + (P[j + 1][m] - P[j][m]) * f;
        if (deep && rnd() < 0.5f) continue; shoot(p, atan2f(P[j + 1][2] - P[j][2], P[j + 1][0] - P[j][0]) + ((i & 1) ? 1 : -1) * among(0.55f, 0.95f), len * among(0.36f, 0.56f) * (1.1f - 0.4f * t), r * 0.60f, leaves ? 3 + (int)(rnd() * 2) : 0, needles ? needles * 5 / 9 : 0, deep + 1, wood, green);
    }
}
static void twig(int which) {
    static const float wood[3] = { 0.40f, 0.29f, 0.20f }, dark[3] = { 0.34f, 0.24f, 0.17f }, green[3] = { 0.27f, 0.50f, 0.13f }, fir[3] = { 0.17f, 0.37f, 0.19f }; float from[3] = { -0.5f, 0.024f, among(-0.05f, 0.05f) };
    if (which < BARE) shoot(from, 0, 1, 0.026f, 3 + which % 2, 0, 0, wood, green); else if (which == BARE) shoot(from, 0, 1, 0.028f, 0, 0, 0, wood, green); else shoot(from, 0, 1, 0.024f, 0, 30, 0, dark, fir);
}
static void driftwood(int which) {
    static const float pale[3] = { 0.68f, 0.63f, 0.56f }, grey[3] = { 0.60f, 0.56f, 0.51f }; float P[11][3], R[11], b = among(-0.2f, 0.2f), bend = which ? 0.75f : -0.45f; int i;
    for (i = 0; i < 11; i++) { float t = i / 10.0f; P[i][0] = i ? P[i - 1][0] + 0.1f * cosf(b) : -0.5f; P[i][2] = i ? P[i - 1][2] + 0.1f * sinf(b) : 0; b += bend / 10 + among(-0.09f, 0.09f); R[i] = (which ? 0.040f : 0.055f) * (1 - 0.45f * t) * (i == 0 || i == 10 ? 0.35f : i == 1 || i == 9 ? 0.85f : 1) * among(0.92f, 1.10f); P[i][1] = R[i] * 0.8f + (which ? 0.05f * sinf(PI * t) : 0); }
    tube(P, R, 11, 8, pale, grey, OLD, 0.10f);
    for (i = 0; i < 2; i++) { float Q[4][3], S[4], a = (i ? 1 : -1) * among(0.6f, 1.0f), l = among(0.10f, 0.22f); int j, m = i ? 7 : 4; for (j = 0; j < 4; j++) { float t = j / 3.0f; Q[j][0] = P[m][0] + cosf(a) * l * t; Q[j][2] = P[m][2] + sinf(a) * l * t; Q[j][1] = P[m][1] + 0.05f * t; S[j] = R[m] * 0.55f * (1 - 0.6f * t); } tube(Q, S, 4, 6, pale, pale, OLD, 0.12f); }
}
/* a strap of seaweed: it winds over the others, its edges in folds */
static void bead(float x, float y, float z, float r, const float *col);
static void strap(float a, float len, float wide, float high, const float *lo, const float *hi) {
    static const float sac[3] = { 0.46f, 0.36f, 0.13f }; const float mid = 0.30f * sqrtf(rnd());
    enum { N = 16 }; float C[N + 1][5][3], nn[N + 1][5][3], b = among(0, 2 * PI), x = cosf(a) * mid - cosf(b) * len * 0.45f, z = sinf(a) * mid - sinf(b) * len * 0.45f, turn = among(-2.6f, 2.6f), ph = among(0, 6), fold = among(6, 10), id = rnd(); int i, k, j;
    for (i = 0; i <= N; i++) {
        float t = (float)i / N, w = wide * (0.35f + 0.65f * smooth(0, 0.25f, t)) * (1 - 0.75f * smooth(0.72f, 1, t)), y; b += (turn + 2.4f * sinf(t * 7 + ph)) / N; x += cosf(b) * len / N; z += sinf(b) * len / N; y = 0.006f + (high + 0.022f) * expf(-(x * x + z * z) * 9) + 0.010f * (1 + sinf(t * 11 + ph));
        for (k = 0; k < 5; k++) { float s = (k - 2) * 0.5f, e = fabsf(s) * sinf(t * fold * 2.2f + ph + (s > 0 ? 1.7f : 0)); C[i][k][0] = x - sinf(b) * w * s; C[i][k][2] = z + cosf(b) * w * s; C[i][k][1] = y + 0.016f * e * fabsf(s) + 0.012f * (1 - s * s); nn[i][k][0] = sinf(b) * -s * 0.7f - cosf(b) * e * 0.6f; nn[i][k][1] = 1; nn[i][k][2] = cosf(b) * s * 0.7f - sinf(b) * e * 0.6f; norm(nn[i][k]); }
    }
    if (id < 0.55f) for (i = 4; i < N - 2; i += 3) { k = i % 2 ? 1 : 3; bead(C[i][k][0], C[i][k][1] + 0.006f, C[i][k][2], among(0.011f, 0.017f), sac); }
    for (i = 0; i < N; i++) for (k = 0; k < 4; k++) for (j = 0; j < 6; j++) { int q = i + QUAD[j][0], s = k + QUAD[j][1], m; float t = (float)q / N, col[3]; for (m = 0; m < 3; m++) col[m] = lo[m] + (hi[m] - lo[m]) * t; put(C[q][s], nn[q][s], t, (s - 2) * 0.5f, id, clampf(0.55f + C[q][s][1] * 9, 0, 1), col, WEED); }
}
static void bead(float x, float y, float z, float r, const float *col) {       /* the little bladders that carried it */
    int i, j, k; float id = rnd(); for (i = 0; i < 5; i++) for (j = 0; j < 8; j++) for (k = 0; k < 6; k++) { float a = (i + QUAD[k][0]) * PI / 5, b = (j + QUAD[k][1]) * 2 * PI / 8, n[3] = { sinf(a) * cosf(b), cosf(a), sinf(a) * sinf(b) }, p[3] = { x + n[0] * r, y + n[1] * r, z + n[2] * r }; put(p, n, 0.5f, 0, id, 0.6f + 0.4f * smooth(-0.5f, 0.5f, n[1]), col, WEED); }
}
static void kelp(int which) {
    static const float lo[3] = { 0.24f, 0.17f, 0.07f }, hi[3] = { 0.42f, 0.33f, 0.11f }, olive[3] = { 0.36f, 0.36f, 0.12f }; int i, n = 13 + which * 4;
    for (i = 0; i < n; i++) strap(i * 2.4f + among(-0.4f, 0.4f), among(0.45f, 0.95f), among(0.026f, 0.050f), 0.085f * i / n, lo, i % 3 == 1 ? olive : hi);
}
static void greens(int which) {         /* sea lettuce: thin crumpled sheets */
    static const float col[3] = { 0.27f, 0.42f, 0.14f }; int s, i, j, k, n = 3 + which;
    for (s = 0; s < n; s++) {
        enum { R = 5, N = 26 }; float C[R + 1][N + 1][3], Q[R + 1][N + 1][3], a0 = s * 2.4f, cx = 0.24f * cosf(a0) * (s > 0), cz = 0.24f * sinf(a0) * (s > 0), big = among(0.24f, 0.34f), ph = among(0, 6), id = rnd();
        for (i = 0; i <= R; i++) for (j = 0; j <= N; j++) { float t = (float)i / R, a = (j % N) * 2 * PI / N, r = big * t * (1 + 0.30f * sinf(a * 3 + ph) + 0.16f * sinf(a * 5 + ph * 2) + 0.10f * sinf(a * 11 + ph * 3)), f = sinf(a * 8 + ph * 3 + t * 2) * t * t; C[i][j][0] = cx + cosf(a) * r; C[i][j][2] = cz + sinf(a) * r; C[i][j][1] = 0.010f + 0.012f * s + 0.024f * (1 + f) * t + 0.018f * (1 + sinf(C[i][j][0] * 21 + ph) * sinf(C[i][j][2] * 17)); Q[i][j][0] = sinf(a) * cosf(a * 8 + ph * 3 + t * 2) * t * 0.7f; Q[i][j][1] = 1; Q[i][j][2] = -cosf(a) * cosf(a * 8 + ph * 3 + t * 2) * t * 0.7f; norm(Q[i][j]); }
        for (i = 0; i < R; i++) for (j = 0; j < N; j++) for (k = 0; k < 6; k++) { int p = i + QUAD[k][0], q = j + QUAD[k][1]; put(C[p][q], Q[p][q], (float)p / R, 0, id, clampf(0.60f + C[p][q][1] * 8, 0, 1), col, SHEET); }
    }
}
/* shells, about 1 wide: at[0] from the hinge outwards, at[1] across; c: 0 fan, 1 mussel, 2 whelk */
static void domed(int mussel) {
    enum { R = 8, N = 30 }; float C[R + 1][N + 1][3], Q[R + 1][N + 1][3]; const float col[3] = { mussel ? 1.0f : 0, 0, 0 }; int i, j, k;
    for (i = 0; i <= R; i++) for (j = 0; j <= N; j++) {
        float t = (float)i / R, s = 2.0f * j / N - 1, a = s * (mussel ? 1.05f : 1.22f), r = mussel ? t * (1.15f - 0.28f * s * s) : t * (1 - 0.10f * s * s), rib = mussel ? 0 : cosf(s * 1.0f * PI * 9), x = r * cosf(a) - 0.5f, z = r * sinf(a) * (mussel ? 0.52f : 0.92f);
        C[i][j][0] = x; C[i][j][2] = z; C[i][j][1] = (mussel ? 0.24f : 0.27f) * powf(fmaxf(1 - powf(fabsf(2 * t - 0.92f) / 1.08f, 2.4f), 0), 0.75f) * powf(fmaxf(1 - powf(fabsf(s), 2.6f), 0), 0.8f) + 0.016f * rib * t * (1 - s * s) + 0.006f;
    }
    for (i = 0; i <= R; i++) for (j = 0; j <= N; j++) { int i0 = i ? i - 1 : 0, i1 = i < R ? i + 1 : R, j0 = j ? j - 1 : 0, j1 = j < N ? j + 1 : N; float u[3], v[3]; for (k = 0; k < 3; k++) { u[k] = C[i1][j][k] - C[i0][j][k]; v[k] = C[i][j1][k] - C[i][j0][k]; } Q[i][j][0] = v[1] * u[2] - v[2] * u[1]; Q[i][j][1] = v[2] * u[0] - v[0] * u[2]; Q[i][j][2] = v[0] * u[1] - v[1] * u[0]; if (Q[i][j][1] < 0) for (k = 0; k < 3; k++) Q[i][j][k] = -Q[i][j][k]; if (!i) { Q[i][j][0] = -0.6f; Q[i][j][1] = 1; Q[i][j][2] = 0; } norm(Q[i][j]); }
    for (i = 0; i < R; i++) for (j = 0; j < N; j++) for (k = 0; k < 6; k++) { int p = i + QUAD[k][0], q = j + QUAD[k][1]; put(C[p][q], Q[p][q], (float)p / R, 2.0f * q / N - 1, 0, clampf(0.55f + C[p][q][1] * 4, 0, 1), col, SHELL); }
}
static void whelk(void) {       /* a winding tube that gets narrower, lying on its side */
    enum { N = 84, M = 10 }; static float C[N + 1][M + 1][3], Q[N + 1][M + 1][3]; static const float col[3] = { 2, 0, 0 }; int i, j, k;
    for (i = 0; i <= N; i++) { float t = (float)i / N, a = t * 2 * PI * 4.6f, g = powf(1 - t, 1.25f), R = 0.19f * g + 0.004f, r = 0.155f * g + 0.006f, ax = -0.24f + 0.74f * (1 - g);
        for (j = 0; j <= M; j++) { float w = (j % M) * 2 * PI / M, o = R + r * cosf(w), y = cosf(a) * o, z = sinf(a) * o; C[i][j][0] = ax + r * 1.25f * sinf(w) - (i == 0 ? 0.05f : 0); C[i][j][1] = y + 0.30f; C[i][j][2] = z; Q[i][j][0] = sinf(w); Q[i][j][1] = cosf(a) * cosf(w); Q[i][j][2] = sinf(a) * cosf(w); norm(Q[i][j]); } }
    for (i = 0; i < N; i++) for (j = 0; j < M; j++) for (k = 0; k < 6; k++) { int p = i + QUAD[k][0], q = j + QUAD[k][1]; put(C[p][q], Q[p][q], (float)p / N, (float)q / M, 0, 0.50f + 0.50f * smooth(-0.6f, 0.5f, Q[p][q][1]), col, SHELL); }
}
static void make(void) {
    int i; for (i = 0; i < SHAPES; i++) { seed = 0x57A1u + (u32)i * 7717u; rnd(); rnd(); shape[i].first = ncorner; if (i < DRIFT) twig(i); else if (i < KELP) driftwood(i - DRIFT); else if (i < GREENS) kelp(i - KELP); else if (i < FAN) greens(i - GREENS); else if (i < WHELK) domed(i == MUSSEL); else whelk(); shape[i].count = ncorner - shape[i].first; }
}

/* ------------------------------------------------------------ the land */
static int cell(float x, float z);
static struct { int w, h, fresh; float x, z, step, *y; u8 *raw, *ok; float *sea; } land;      /* raw: 0 nothing or a wall, 1 bare, 2 grass; ok: he can walk there; sea: how far the water is */
void after_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall) {
    int i; free(land.y); free(land.raw); free(land.ok); free(land.sea); land.w = w; land.h = h; land.x = x; land.z = z; land.step = step; land.fresh = 1;
    land.y = malloc(sizeof(float) * w * h); land.raw = malloc((size_t)w * h); land.ok = calloc((size_t)w * h, 1); land.sea = 0; if (!land.y || !land.raw || !land.ok) { land.w = land.h = 0; return; }
    memcpy(land.y, height, sizeof(float) * w * h); for (i = 0; i < w * h; i++) land.raw[i] = !kind[i * 4 + 3] || wall[i] ? 0 : kind[i * 4 + 2] ? 2 : 1;
}
static int cell(float x, float z) { int i = (int)floorf((x - land.x) / land.step), j = (int)floorf((z - land.z) / land.step); return land.w && i >= 0 && j >= 0 && i < land.w && j < land.h ? j * land.w + i : -1; }
int after_open(float x, float z) {
    int c = (int)floorf((x + 4500) / 400), q = (int)floorf((1700 - z) / 400);
    if (on_farm() && c >= 0 && q >= 0 && c < 46 && q < 26) return 0;
    c = cell(x, z); if (c >= 0) { int i = c % land.w, j = c / land.w; if (i > 1 && j > 1 && i < land.w - 2 && j < land.h - 2 && hypotf(land.y[c + 2] - land.y[c - 2], land.y[c + 2 * land.w] - land.y[c - 2 * land.w]) > 0.62f * 4 * land.step) return 0; }        /* it slid down from there */
    return !stones_at(x, z, 120);
}
/* what can be walked to from where he is: no roofs, no ledges */
static int survey(void) {
    int n = land.w * land.h, k, a, b, i, head = 0, tail = 0, *line, c; float level, q_[6]; static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
    if (n <= 0 || !(line = malloc(sizeof(int) * n))) return 0;
    for (k = 0; k < n; k++) { float x = land.x + (k % land.w + 0.5f) * land.step, z = land.z + (k / land.w + 0.5f) * land.step; if (water_wet(x, z, &level) || water_covers(x, z)) land.raw[k] = 0; }
    for (i = -1; i < 0 || (port_trees && tree_info(i, q_) >= 0); i++) {        /* from him, and from the foot of every tree */
        int best = -1, near_ = 1 << 20; float y = i < 0 ? (float)(s32)RD32(HERO + 4) : q_[1]; c = i < 0 ? cell((float)(s32)RD32(HERO), (float)(s32)RD32(HERO + 8)) : cell(q_[0], q_[2]); if (c < 0) continue;
        for (b = -12; b <= 12; b++) for (a = -12; a <= 12; a++) { int x = c % land.w + a, z = c / land.w + b, q = z * land.w + x; if (x < 0 || z < 0 || x >= land.w || z >= land.h || !land.raw[q] || fabsf(land.y[q] - y) > 70 || a * a + b * b >= near_) continue; near_ = a * a + b * b; best = q; }
        if (best >= 0 && !land.ok[best]) { land.ok[best] = 1; line[tail++] = best; }
    }
    if (!tail) { free(line); return 0; }
    while (head < tail) {
        c = line[head++];
        for (k = 0; k < 4; k++) { int x = c % land.w + DX[k], z = c / land.w + DZ[k], q = z * land.w + x; if (x < 0 || z < 0 || x >= land.w || z >= land.h || land.ok[q] || !land.raw[q] || fabsf(land.y[q] - land.y[c]) > 45) continue; land.ok[q] = 1; line[tail++] = q; }
    }
    if (water_sea() && (land.sea = malloc(sizeof(float) * n)) != 0) {       /* from the water's edge inland, square by square */
        int g; for (k = 0; k < n; k++) land.sea[k] = water_covers(land.x + (k % land.w + 0.5f) * land.step, land.z + (k / land.w + 0.5f) * land.step) ? 0 : 1e9f;
        for (g = 0; g < 2; g++) for (k = 0; k < n; k++) { int q = g ? n - 1 - k : k, x = q % land.w, z = q / land.w, e; for (e = 0; e < 4; e++) { static const int U[4] = { -1, -1, 0, 1 }, V[4] = { 0, -1, -1, -1 }; int s = g ? -1 : 1, u = x + U[e] * s, v = z + V[e] * s; if (u < 0 || v < 0 || u >= land.w || v >= land.h) continue; land.sea[q] = fminf(land.sea[q], land.sea[v * land.w + u] + land.step * (U[e] && V[e] ? 1.414f : 1)); } }
    }
    free(line); return 1;
}
static int even(float x, float z, int r, float lean[2]) {       /* open, even ground for something that wide? */
    int c = cell(x, z), i, j, a, b; if (c < 0 || !land.ok[c] || !after_open(x, z)) return -1; i = c % land.w; j = c / land.w; if (i < r + 1 || j < r + 1 || i >= land.w - r - 1 || j >= land.h - r - 1) return -1;
    for (b = -r; b <= r; b++) for (a = -r; a <= r; a++) { int q = c + b * land.w + a; if (!land.ok[q] || fabsf(land.y[q] - land.y[c]) > 14 + 14 * (abs(a) + abs(b))) return -1; }
    lean[0] = clampf((land.y[c + r] - land.y[c - r]) / (2 * r * land.step), -0.7f, 0.7f); lean[1] = clampf((land.y[c + r * land.w] - land.y[c - r * land.w]) / (2 * r * land.step), -0.7f, 0.7f);
    return c;
}

/* ------------------------------------------------------------ what lies where */
typedef struct { float x, y, z, size, yaw, own, lean[2]; } inst_t;
typedef struct { inst_t p; int shape, gone; float rank, vx, vz, spin, light, high; } thing_t;     /* rank: it is there while this is below the share; light: how easily a foot moves it */
#define MOST 2400
static thing_t thing[MOST]; static int nthing, was_map = -1, was_no = -1; static inst_t inst[MOST]; static struct { int from, n; } batch[SHAPES]; static int nseen; static float hero[3], walk[3];

static int lay(int kind, float x, float z, float size, float rank, float light, int r) {
    thing_t *t; float lean[2]; int c; if (nthing == MOST || (c = even(x, z, r, lean)) < 0) return 0;
    t = &thing[nthing++]; memset(t, 0, sizeof *t); t->shape = kind; t->rank = rank; t->light = light; t->high = land.raw[c] == 2 ? 30 : sand_at(x, z) ? 0.5f : 1.5f;
    t->p = (inst_t){ x, 0, z, size, among(0, 2 * PI), rnd(), { lean[0], lean[1] } };
    { float cx = land.x + (c % land.w + 0.5f) * land.step, cz = land.z + (c / land.w + 0.5f) * land.step; t->p.y = land.y[c] + lean[0] * (x - cx) + lean[1] * (z - cz) - t->high; }
    return 1;
}
static float wave(float x) { return sinf(x * 0.0021f) + 0.55f * sinf(x * 0.0053f + 2.1f) + 0.30f * sinf(x * 0.0117f + 4.0f); }        /* how far the waves reached: in long bows */
static void scatter(void) {
    int i, k, t, no = getenv("HMBTN_AFTERDAY") ? 7 : number, trees = 0, blown = 0, wrack = 0; float q[6], blow[2] = { 0.8f, -0.6f }, area = 0; nthing = 0;
    for (i = 0; port_trees && (k = tree_info(i, q)) >= 0; i++) {        /* under the trees, further out on the side the storm blew to */
        int fir = k == 1 || k == 3, n = 4 + (int)(dice(i, no) % 3); trees++;
        for (t = 0; t < n * 3; t++) {        /* three times as many places as there are things: the slider goes up to 300 */
            int go; seed = dice((u32)(i * 64 + t), (u32)no * 977u + RD16(AREA_PLACE)) | 1; rnd();
            for (go = 0; go < 6; go++) { float a = among(0, 2 * PI), r = q[4] * 0.5f * among(0.45f, 1.9f), x = q[0] + cosf(a) * r + blow[0] * r * 0.5f, z = q[2] + sinf(a) * r + blow[1] * r * 0.5f; if (lay(fir ? SPRIG + (int)(rnd() * 2) : rnd() < 0.22f ? BARE : TWIG + (int)(rnd() * 3), x, z, among(190, 330) * (t == 0 ? 1.25f : 1), (t + 0.2f + 0.6f * rnd()) / n, 0.9f, 2)) break; }
        }
    }
    for (i = 0; i < land.w * land.h; i++) area += land.ok[i];
    area *= land.step * land.step;
    if (trees) for (i = 0, k = (int)clampf(area / 1.5e6f, 4, fminf(110, 30 + 6.0f * trees)); i < k * 3; i++) {       /* carried into the open */
        int go, fir = 0; seed = dice((u32)i + 90001u, (u32)no * 977u + RD16(AREA_PLACE)) | 1; rnd(); { float a[6]; int kind = tree_info((int)(rnd() * trees), a); fir = kind == 1 || kind == 3; }
        for (go = 0; go < 10; go++) if (lay(fir ? SPRIG + (int)(rnd() * 2) : rnd() < 0.45f ? BARE : TWIG + (int)(rnd() * 3), land.x + rnd() * land.w * land.step, land.z + rnd() * land.h * land.step, among(150, 280), (i + rnd()) / k, 1, 2)) { blown++; break; }
    }
    if (land.sea) {         /* the beach: along the edge, the line lies some way up the sand */
        static const struct { int first, kinds; float many, lo, hi, light, spread; int r; } WHAT[] = { { KELP, 3, 0.050f, 100, 330, 0, 55, 2 }, { GREENS, 2, 0.030f, 70, 140, 0, 85, 1 }, { FAN, 1, 0.065f, 36, 54, 0.7f, 120, 1 }, { MUSSEL, 1, 0.055f, 34, 52, 0.7f, 120, 1 }, { WHELK, 1, 0.030f, 44, 62, 0.7f, 130, 1 }, { DRIFT, 2, 0.016f, 210, 380, 0.15f, 90, 2 }, { BARE, 1, 0.018f, 110, 180, 0.8f, 110, 1 } };
        int *edge = malloc(sizeof(int) * land.w * land.h), n = 0, w; for (i = 0; edge && i < land.w * land.h; i++) { float x = land.x + (i % land.w + 0.5f) * land.step, z = land.z + (i / land.w + 0.5f) * land.step, d = land.sea[i]; if (land.ok[i] && d > 60 && d < 560 && sand_at(x, z)) edge[n++] = i; }
        for (w = 0; edge && n && w < (int)(sizeof WHAT / sizeof *WHAT); w++) {
            int many = (int)(n * land.step / 500 * WHAT[w].many * 1.9f) + 1;
            for (i = 0; i < many * 3; i++) {
                int go; seed = dice((u32)(i + w * 5000) + 170003u, (u32)no * 977u) | 1; rnd();
                for (go = 0; go < 60; go++) { int c = edge[(int)(rnd() * n)], j, close_ = 0; float x = land.x + (c % land.w + rnd()) * land.step, z = land.z + (c / land.w + rnd()) * land.step, line = 265 + 58 * wave(x + z * 0.7f), size = among(WHAT[w].lo, WHAT[w].hi) * (w ? 1 : among(0.8f, 1.0f)), lump = sinf(x * 0.0093f - z * 0.0071f + 1.3f) + 0.6f * sinf(x * 0.0041f + z * 0.0057f);
                    if (fabsf(land.sea[c] - line) > WHAT[w].spread * (0.3f + rnd()) || (w < 4 && lump < among(-1.2f, 0.7f))) continue;
                    for (j = 0; j < nthing && !close_; j++) close_ = hypotf(thing[j].p.x - x, thing[j].p.z - z) < (thing[j].p.size + size) * (thing[j].shape >= FAN || w == 2 ? 0.55f : 0.40f); if (close_) continue;
                    if (lay(WHAT[w].first + (int)(rnd() * WHAT[w].kinds), x, z, size, (i + rnd()) / many, WHAT[w].light, WHAT[w].r)) { wrack++; break; } }
            }
        }
        free(edge);
    }
    rt_log("after: storm %d, %s: %d trees, %d things on map %u, %d of them blown into the open, %d thrown up by the sea\n", no, half ? "half gone" : "all there", trees, nthing, RD32(AREA_MAP), blown, wrack);
    if (getenv("HMBTN_AFTERLOG")) for (i = 0; i < nthing; i++) rt_log("after: %d at %.0f,%.0f,%.0f rank %.2f\n", thing[i].shape, thing[i].p.x, thing[i].p.z, thing[i].p.y, thing[i].rank);
}

/* his feet push the light things along a little */
static void live(int d) {
    int i, k; float at[3], pace; for (k = 0; k < 3; k++) at[k] = (float)(s32)RD32(HERO + k * 4);
    for (k = 0; k < 3; k++) { float s = (at[k] - hero[k]) / (d * DT); hero[k] = at[k]; walk[k] = fabsf(s) > 1500 ? 0 : walk[k] * 0.5f + s * 0.5f; }
    pace = hypotf(walk[0], walk[2]);
    for (; d; d--) for (i = 0; i < nthing; i++) {
        thing_t *t = &thing[i]; float ax = t->p.x - hero[0], az = t->p.z - hero[2], away, reach = 34 + t->p.size * 0.22f; if (fabsf(ax) > 400 || fabsf(az) > 400) continue; away = hypotf(ax, az) + 0.1f;
        if (t->light > 0.1f && pace > 60 && away < reach && fabsf(t->p.y - hero[1]) < 110 && hypotf(t->vx, t->vz) < 20 && t->rank < after_share()) { float hard = t->light * clampf(pace / 420, 0.3f, 1.2f), side = (ax * walk[2] - az * walk[0]) > 0 ? 1.0f : -1.0f; t->vx = (walk[0] * 0.50f + ax / away * 70) * hard; t->vz = (walk[2] * 0.50f + az / away * 70) * hard; t->spin = side * 3.6f * hard; }
        if (t->vx == 0 && t->vz == 0) continue;
        { float x = t->p.x + t->vx * DT, z = t->p.z + t->vz * DT, lean[2]; int c = even(x, z, 1, lean); if (c < 0) t->vx = t->vz = 0; else { float cx = land.x + (c % land.w + 0.5f) * land.step, cz = land.z + (c / land.w + 0.5f) * land.step, y = land.y[c] + lean[0] * (x - cx) + lean[1] * (z - cz) - (land.raw[c] == 2 ? 30 : sand_at(x, z) ? 0.5f : 1.5f); t->p.x = x; t->p.z = z; t->p.y += (y - t->p.y) * 0.25f; for (k = 0; k < 2; k++) t->p.lean[k] += (lean[k] - t->p.lean[k]) * 0.2f; } }
        t->p.yaw += t->spin * DT; t->vx *= 0.90f; t->vz *= 0.90f; t->spin *= 0.90f; if (hypotf(t->vx, t->vz) < 4) t->vx = t->vz = t->spin = 0;
    }
}

static int init(void);
int after_ready(void) { return after_age() >= 0 && port_amount[AM_AFTER] > 0 && init(); }
int after_step(const view_t *v) {
    static inst_t all[MOST]; static u8 which[MOST]; static u32 last; static int trees = -1; int i, j, n = 0, map = (int)RD32(AREA_MAP), nt = 0; float q[6], share; u32 d = vblank_count - last;
    nseen = 0; if (!after_ready() || !land.w) return 0;
    while (port_trees && tree_info(nt, q) >= 0) nt++;
    if (land.fresh || map != was_map || was_no != number || nt != trees) { if (land.fresh) { if (!survey()) return 0; land.fresh = 0; } else if (map != was_map) return 0; { u32 was = seed; scatter(); seed = was; } was_map = map; was_no = number; trees = nt; }
    last = vblank_count; if (d > 120) d = 1; if (d) live((int)d);
    share = after_share();
    for (i = 0; i < nthing; i++) {
        const thing_t *t = &thing[i]; float x, y, z; if (t->rank >= share || t->gone) continue;
        if (leaving && t->rank >= share * 0.5f) thing[i].gone = 1;       /* unless he can see it */
        z = v->m[6] * t->p.x + v->m[7] * t->p.y + v->m[8] * t->p.z + v->t[2]; if (z < v->h * 0.5f) continue;
        x = v->ox + (v->m[0] * t->p.x + v->m[1] * t->p.y + v->m[2] * t->p.z + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * t->p.x + v->m[4] * t->p.y + v->m[5] * t->p.z + v->t[1]) * v->h / z;
        if (x < v->x1 - 30 || x > v->x2 + 30 || y < v->y1 - 30 || y > v->y2 + 30) continue;
        thing[i].gone = 0; all[n] = t->p; which[n++] = (u8)t->shape;
    }
    memset(batch, 0, sizeof batch); for (i = 0; i < n; i++) batch[which[i]].n++;
    for (i = j = 0; i < SHAPES; i++) { batch[i].from = j; j += batch[i].n; batch[i].n = 0; }
    for (i = 0; i < n; i++) inst[batch[which[i]].from + batch[which[i]].n++] = all[i];
    if (getenv("HMBTN_AFTERLOG")) { static int said = -1; int there = 0; for (i = 0; i < nthing; i++) there += thing[i].rank < share && !thing[i].gone; if (there != said) rt_log("after: blank %u: %d lie on the map, %d in the picture\n", vblank_count, there, n); said = there; }
    nseen = n; if (n) { extern GLuint after_ibo; gl.BindBuffer(GL_ARRAY_BUFFER, after_ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *inst * n, inst, GL_STREAM_DRAW); }
    return n;
}

/* ------------------------------------------------------------ drawing */
#define BODY \
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec4 at; layout(location=3) in vec4 col; layout(location=4) in vec4 root; layout(location=5) in vec4 own;\n" \
"vec3 place(out vec3 n) {\n" \
"  float c = cos(own.x), s = sin(own.x); vec3 q = vec3(pos.x * c - pos.z * s, pos.y, pos.x * s + pos.z * c) * root.w; n = vec3(nrm.x * c - nrm.z * s, nrm.y, nrm.x * s + nrm.z * c);\n" \
"  n = normalize(vec3(n.x + own.z * n.y, -n.y, n.z + own.w * n.y)); return root.xyz + vec3(q.x, dot(own.zw, q.xz) - q.y, q.z);\n"        /* y points down */ \
"}\n"
static const char *VS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_shadow[24]; uniform int u_shadows;\n"
BODY SUN_GLSL TREE_SHADOW_GLSL
"out vec4 f_at; out vec3 f_col, f_n, f_w; out vec2 f_dark; flat out float f_own, f_part, f_kind;\n"
"void main() {\n"
"  vec3 n, p = place(n), v = u_r * p + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  f_at = at; f_col = col.rgb; f_part = col.a; f_kind = col.r; f_n = n; f_w = p; f_own = own.y;\n"
"  vec3 g = u_r * root.xyz + u_t; vec2 fs = u_p.xy + g.xy * u_p.z / g.z; float dark = 0.0; for (int i = 0; i < u_shadows; i++) dark = max(dark, 1.0 - smoothstep(0.55, 1.0, length((fs - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  f_dark = vec2(dark, u_sunk.x > 0.5 ? sun_shadow(p + vec3(0.0, -16.0, 0.0), vec3(0.0), own.y * 6.28, 5) : tree_shadow(root.xyz));\n"
"}\n";
static const char *FS =
"#version 450 core\n"
SUN_GLSL
"in vec4 f_at; in vec3 f_col, f_n, f_w; in vec2 f_dark; flat in float f_own, f_part, f_kind; out vec4 o; uniform vec3 u_sunny, u_eye; uniform vec4 u_day;\n"        /* u_day: wet, how withered: 0 in the morning, 1 at two at night */
"float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }\n"
"float noise(vec2 p) { vec2 i = floor(p), f = p - i; f *= f * (3.0 - 2.0 * f); return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + 1.0), f.x), f.y); }\n"
"void main() {\n"
"  int part = int(f_part + 0.5); vec3 E = normalize(u_eye - f_w), n = normalize(f_n), L = u_sunny, c = f_col, light; float wet = u_day.x, old = u_day.y, id = f_at.z, t = f_at.x, x = f_at.y, through = 0.0, gloss = 0.08, sharp = 20.0, hid = 0.0;\n"
"  if (dot(n, E) < 0.0) n = -n;\n"
"  if (part == 0) { float g = noise(vec2(t * 22.0 + id * 40.0, x * 7.0)), k = noise(vec2(t * 60.0, x * 5.0 + id * 9.0)); c *= 0.80 + 0.30 * g + 0.14 * k; c = mix(c, vec3(0.46, 0.45, 0.36), 0.35 * smoothstep(0.62, 0.85, noise(vec2(t * 9.0 + id * 17.0, x * 3.0)))); c *= 1.0 - 0.22 * wet; }\n"
"  else if (part == 1) c *= 0.92;\n"
"  else if (part == 2) {\n"         /* leaves: torn off, they wither through the day */
"    float a = abs(x), q = t * 7.0 - a * 0.9, v = abs(fract(q) - 0.5) * 2.0, clear = 1.0 - smoothstep(0.25, 0.6, fwidth(q)); vec3 pale = c * 1.25 + vec3(0.05, 0.06, 0.02); c *= 0.86 + 0.26 * fract(id * 7.0 + f_own); c = mix(c, vec3(0.58, 0.56, 0.20), 0.55 * step(0.86, fract(id * 3.3 + f_own * 5.0)));\n"
"    c = mix(c, pale, 0.45 * clear * (1.0 - smoothstep(0.05, 0.3, v)) * (1.0 - smoothstep(0.6, 0.95, a))); c = mix(c, pale, (1.0 - smoothstep(0.04, 0.14 + fwidth(a), a)) * 0.7);\n"
"    c = mix(c, vec3(0.50, 0.40, 0.18) * (0.8 + 0.4 * fract(id * 5.0)), clamp(old * 0.42 + 0.35 * (t - 0.6) * old, 0.0, 0.85)); through = 0.30; gloss = 0.22 - 0.07 * old; sharp = 26.0;\n"
"  } else if (part == 3) { c *= 0.75 + 0.45 * fract(id * 7.0 + f_own) + 0.20 * t; c = mix(c, vec3(0.46, 0.33, 0.16), 0.20 * old * step(0.5, fract(id * 3.1))); through = 0.15; gloss = 0.12; }\n"
"  else if (part == 4) { float g = noise(vec2(t * 7.0 + id * 30.0, x * 34.0)), k = noise(vec2(t * 3.0, x * 12.0 + id * 11.0)); c *= 0.78 + 0.34 * g; c = mix(c, c * 0.62, 0.6 * smoothstep(0.66, 0.80, k)); c *= 1.0 - 0.25 * wet; gloss = 0.05; }\n"
"  else if (part == 5) {\n"         /* brown weed: wet and shining, then dry and dark */
"    c *= 0.80 + 0.40 * fract(id * 7.0 + f_own * 3.0); c = mix(c, c * 1.30 + vec3(0.03, 0.03, 0.0), 0.45 * (1.0 - smoothstep(0.0, 0.30, abs(x)))); c *= 0.88 + 0.24 * noise(vec2(t * 26.0 + id * 9.0, x * 4.0)); c = mix(c, c * 0.72 + vec3(0.03, 0.025, 0.02), 0.45 * old); through = 0.18; gloss = 0.50 - 0.20 * old; sharp = 34.0;\n"
"  } else if (part == 6) { c *= 0.70 + 0.34 * noise(vec2(f_w.x, f_w.z) * 0.07 + id * 9.0) + 0.26 * noise(vec2(f_w.x, f_w.z) * 0.22 + id * 5.0); c *= 0.80 + 0.40 * fract(id * 7.0); c = mix(c, vec3(0.62, 0.66, 0.30), 0.35 * smoothstep(0.75, 1.0, t)); c = mix(c, vec3(0.44, 0.46, 0.20), 0.35 * old); through = 0.35; gloss = 0.34 - 0.12 * old; sharp = 30.0; }\n"
"  else {\n"         /* shells, each a little different */
"    float r = fract(f_own * 13.7), r2 = fract(f_own * 5.3); gloss = 0.32; sharp = 40.0;\n"
"    if (f_kind < 0.5) { vec3 a = r < 0.34 ? vec3(0.95, 0.86, 0.74) : r < 0.67 ? vec3(0.93, 0.66, 0.56) : vec3(0.92, 0.74, 0.46), b = r < 0.34 ? vec3(0.82, 0.62, 0.50) : r < 0.67 ? vec3(0.76, 0.40, 0.36) : vec3(0.78, 0.50, 0.26); float ring = noise(vec2(t * 9.0 + r2 * 20.0, 1.0)), rib = cos(x * 3.14159 * 9.0), clear = 1.0 - smoothstep(0.5, 1.4, fwidth(x) * 9.0); c = mix(a, b, 0.65 * ring); c *= 1.0 + 0.10 * clear * rib; c = mix(c, vec3(0.97, 0.94, 0.88), 0.5 * (1.0 - smoothstep(0.0, 0.30, t))); }\n"
"    else if (f_kind < 1.5) { float ring = 0.5 + 0.5 * sin(t * 26.0 + r2 * 6.0); c = mix(vec3(0.13, 0.16, 0.27), vec3(0.27, 0.30, 0.44), 0.45 * ring * smoothstep(0.3, 0.9, t)); c = mix(c, vec3(0.62, 0.60, 0.62), 0.6 * (1.0 - smoothstep(0.06, 0.26, t)) + 0.20 * smoothstep(0.88, 1.0, t)); gloss = 0.55; }\n"
"    else { c = mix(vec3(0.90, 0.82, 0.70), vec3(0.70, 0.48, 0.33), 0.75 * smoothstep(0.42, 0.62, noise(vec2(t * 60.0 + r2 * 9.0, x * 3.0))) * (0.5 + 0.5 * r)); c *= 0.90 + 0.14 * sin(x * 6.2832); }\n"
"  }\n"
"  float d = dot(n, L), form = 0.74 + 0.44 * max(d, 0.0) - 0.10 * max(-d, 0.0) * (1.0 - 2.0 * through) + 0.08 * max(-n.y, 0.0);\n"
"  if (u_sunk.x > 0.5) { float g = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832; hid = max(f_dark.y, 0.80 * sun_cards(f_w + L * 30.0 + n * 6.0, g, 7)); light = mix(u_lit, u_dark, hid); form = mix(form, 0.86, hid * 0.7); }\n"
"  else light = mix(vec3(1.0), vec3(0.58, 0.61, 0.70), f_dark.y) * (1.0 - 0.4 * f_dark.x);\n"
"  gloss += 0.20 * wet; float shine = pow(max(dot(n, normalize(L + E)), 0.0), sharp) * gloss * (1.0 - hid) + (part == 5 || part == 6 || part == 7 ? 0.05 + 0.10 * pow(1.0 - max(dot(n, E), 0.0), 3.0) : 0.0);\n"
"  c = c * light * form * mix(0.55, 1.05, f_at.w) + shine * light;\n"
"  o = vec4(clamp(c, 0.0, 1.0), 0.0);\n"
"}\n";
static const char *DVS = "#version 450 core\nuniform vec4 u_sunm[3];\n" BODY "void main() { vec3 n; vec4 p = vec4(place(n), 1.0); gl_Position = vec4(dot(u_sunm[0], p), dot(u_sunm[1], p), dot(u_sunm[2], p), 1.0); }\n";
static const char *DFS = "#version 450 core\nvoid main() { }\n";
/* less light gets under it */
static const char *SVS =
"#version 450 core\n"
"layout(location=4) in vec4 root; layout(location=5) in vec4 own; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec2 u_size; out vec2 f_q;\n"
"void main() { f_q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; vec2 q = f_q * u_size * root.w, e = vec2(q.x * cos(own.x) - q.y * sin(own.x), q.x * sin(own.x) + q.y * cos(own.x)); vec3 v = u_r * (root.xyz + vec3(e.x, dot(own.zw, e) - 1.0, e.y)) + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); }\n";
static const char *SFS = "#version 450 core\nin vec2 f_q; out vec4 o; void main() { float r = length(f_q); o = vec4(vec3(1.0) - vec3(0.40, 0.37, 0.30) * pow(max(1.0 - r, 0.0), 1.1), 1.0); }\n";

GLuint after_ibo; static GLuint prog, dprog, sprog, vao, vbo;
static int init(void) {
    static int done; int i; static const int off[4] = { 0, 12, 24, 40 };
    if (done) return done > 0;
    done = -1; prog = glr_program(VS, FS, "after a storm"); dprog = glr_program(DVS, DFS, "after a storm and sun"); sprog = glr_program(SVS, SFS, "under what the storm left"); if (!prog || !dprog || !sprog) return 0;
    { u32 was = seed; make(); seed = was; }
    gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &after_ibo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *mesh * ncorner, mesh, GL_STATIC_DRAW); free(mesh); mesh = 0;
    for (i = 0; i < 4; i++) gl.VertexAttribPointer(i, i < 2 ? 3 : 4, GL_FLOAT, 0, sizeof(corner_t), (void *)(size_t)off[i]);
    gl.BindBuffer(GL_ARRAY_BUFFER, after_ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(4 + i, 4, GL_FLOAT, 0, sizeof *inst, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(4 + i, 1); }
    for (i = 0; i < 6; i++) gl.EnableVertexAttribArray(i);
    for (i = 0; i < SHAPES; i++) rt_log("after: shape %d, %d triangles\n", i, shape[i].count / 3);
    done = 1; return 1;
}
static void all_of_them(void) { int i; gl.BindVertexArray(vao); for (i = 0; i < SHAPES; i++) if (batch[i].n) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, shape[i].first, shape[i].count, batch[i].n, (GLuint)batch[i].from); }
void after_sunpass(const float *m) { if (nseen) { gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); all_of_them(); } }
void after_draw(const view_t *v, int sunny, int trees, int rain) {
    static const float still_[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still_; float eye[3]; int i;
    if (!nseen) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
#define U(name) gl.GetUniformLocation(p, name)
    { GLuint p = sprog; gl.UseProgram(p); gl.BindVertexArray(vao); gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h);
      gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
      for (i = 0; i < SHAPES; i++) if (batch[i].n) { int long_ = i < DRIFT, log_ = i >= DRIFT && i < KELP, heap = i >= KELP && i < FAN; gl.Uniform2f(U("u_size"), heap ? 0.70f : log_ ? 0.56f : long_ ? 0.45f : 0.62f, heap ? 0.70f : log_ ? 0.15f : long_ ? 0.20f : 0.62f); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, batch[i].n, (GLuint)batch[i].from); }
      gl.Disable(GL_BLEND); gl.DepthMask(1); }
    { GLuint p = prog; gl.UseProgram(p); gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform3f(U("u_eye"), eye[0], eye[1], eye[2]);
      if (sunny) sun_uniforms(p); else gl.Uniform4f(U("u_sunk"), 0, 1, 1, 1);
      if (trees && !sunny) tree_shadow_uniforms(p); else gl.Uniform1i(U("u_trees"), 0);
      gl.Uniform1i(U("u_shadows"), glr_nshadow); if (glr_nshadow) gl.Uniform4fv(U("u_shadow"), glr_nshadow, glr_shadow[0]);
      gl.Uniform3f(U("u_sunny"), s[0], s[1], s[2]); gl.Uniform4f(U("u_day"), rain ? 1.0f : fmaxf(wet_plants(), dew_plants()), minutes() / 1200.0f, 0, 0); all_of_them(); }
#undef U
}
