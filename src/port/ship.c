/* The ship at the pier. In the original it is part of the beach and as still as a house.
 * Here its corners, and only those, are moved while the game draws them: it lifts and
 * sinks with the swell, rolls from side to side and nods a little, more when it blows.
 * The keel stays where it is, deep in the water. Its shadow goes along. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "amount.h"
#include "ship.h"
#include "wind.h"

int port_ship = 1, ship_now;
#define BEACH 44
#define PI 3.14159265f
#define KEEL 930
static const float MID[3] = { 3400, 760, 4752 };       /* about this it turns; SHIP_GLSL has it too */

static struct { u32 tmd, sum; } cur; static u32 part[64]; static int npart;
#define SLOTS 1024
static struct { s16 p[3]; u8 used; } corner[SLOTS]; static int ncorner;
static int slot(int x, int y, int z) {
    u32 h = (u32)x * 73856093u ^ (u32)y * 19349663u ^ (u32)z * 83492791u; int i = (int)((h ^ h >> 15) & (SLOTS - 1));
    while (corner[i].used && (corner[i].p[0] != x || corner[i].p[1] != y || corner[i].p[2] != z)) i = (i + 1) & (SLOTS - 1);
    return i;
}
static int inside(const int p[3]) { return p[0] > 1990 && p[0] < 4810 && p[2] > 4140 && p[2] < 5360; }

static void swell(void);
void ship_area(u32 tmd) {
    static const u8 F[8][3] = { { 3, 8, 16 }, { 3, 20, 28 }, { 4, 8, 16 }, { 4, 24, 32 }, { 3, 16, 24 }, { 3, 28, 36 }, { 4, 20, 28 }, { 4, 36, 44 } };
    u32 base = tmd + 12, sum = RD32(tmd + 8), o, n = sum; int i, k, e, count = 0;
    if (!gpu_gl || RD16(AREA_PLACE) != BEACH || !outdoors() || !n || n > 2000) { npart = ncorner = 0; cur.tmd = 0; return; }
    for (o = 0; o < n; o++) sum = sum * 31 + RD32(base + o * 28 + 4) + RD32(base + o * 28 + 20) * 7 + RD32(base + o * 28);
    swell(); if (tmd == cur.tmd && sum == cur.sum) return;       /* one place for all of one picture */
    cur.tmd = tmd; cur.sum = sum; npart = ncorner = 0; memset(corner, 0, sizeof corner);
    for (o = 0; o < n; o++) {
        u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), nv = (int)RD32(ob + 4), mine = 0;
        for (i = 0; i < np && i < 20000; i++) {
            u32 mode = RD8(p + 3); const u8 *f = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; int q[4][3], in = 1, top = 9999;
            if ((mode & 0xE0) != 0x20) break;
            for (k = 0; k < f[0]; k++) { int vi = RD16(p + f[1] + k * 2); u32 a = vt + (u32)(vi < nv ? vi : 0) * 8; for (e = 0; e < 3; e++) q[k][e] = (s16)RD16(a + (u32)e * 2); in &= inside(q[k]); if (q[k][1] < top) top = q[k][1]; }
            if (in && top < KEEL) { mine = 1; count++; for (k = 0; k < f[0]; k++) if (q[k][1] < KEEL && ncorner < SLOTS / 2) { int s = slot(q[k][0], q[k][1], q[k][2]); if (!corner[s].used) { for (e = 0; e < 3; e++) corner[s].p[e] = (s16)q[k][e]; corner[s].used = 1; ncorner++; } } }
            p += f[2];
        }
        if (mine && npart < 64) part[npart++] = ob;
    }
    rt_log("ship: %d faces, %d corners, in %d parts of the beach\n", count, ncorner, npart);
}

/* ------------------------------------------------------------ how it lies on the water now */
static float heave, roll_, nod, drift;
static void swell(void) {
    static u32 at; static float much = 1; static int fixed = -2; double t = vblank_count / 60.0; float a; u32 d = vblank_count - at;
    if (!d) return; at = vblank_count; if (d > 600) d = 600;
    if (fixed == -2) fixed = getenv("HMBTN_SHIPLIE") ? atoi(getenv("HMBTN_SHIPLIE")) : -1;      /* tests: always so far to one side, percent */
    much += (0.55f + 0.90f * wind_strength - much) * (1 - powf(0.996f, (float)d));       /* 1 on a clear day, 1.7 in a storm; the sea takes a while */
    a = much * AMT(SHIP) * (float)(0.78 + 0.22 * sin(t * 2 * PI / 41));
#define WAVE(period, from) ((float)sin(t * 2 * PI / (period) + (from)))
    roll_ = 0.0270f * a * (0.68f * WAVE(4.6, 0) + 0.32f * WAVE(6.7, 1.1)); nod = 0.0075f * a * (0.6f * WAVE(5.7, 2.0) + 0.4f * WAVE(8.3, 0.4));
    heave = 14.0f * a * (0.6f * WAVE(5.2, 0.7) + 0.4f * WAVE(7.9, 2.6)); drift = 6.0f * a * (1 + WAVE(9.7, 1.9));       /* away from the pier, never into it */
    if (fixed >= 0) { roll_ = 0.0270f * (fixed - 50) / 50; nod = 0.0075f * (fixed - 50) / 50; heave = 14.0f * (fixed - 50) / 50; drift = 6; }
}
int ship_corner(int x, int y, int z, float d[3]) {
    float a, b, c; int s;
    if (!ncorner || !corner[s = slot(x, y, z)].used) return 0;
    a = x - MID[0]; b = y - MID[1]; c = z - MID[2];       /* the angles are tiny */
    d[0] = -nod * b; d[1] = nod * a + roll_ * c + heave; d[2] = -roll_ * b + drift; return 1;
}
static int rocks(void) { return port_ship && ncorner && port_amount[AM_SHIP] > 0; }
void ship_object(u32 ob, int back) {
    int i; ship_now = 0; if (back || !rocks()) return;
    for (i = 0; i < npart; i++) if (part[i] == ob) { ship_now = 1; return; }
}

void ship_uniforms(GLuint p) {
    int on = rocks();
    gl.Uniform4f(gl.GetUniformLocation(p, "u_ship"), on ? roll_ : 0, on ? nod : 0, on ? heave : 0, on ? drift : 0); gl.Uniform1f(gl.GetUniformLocation(p, "u_deck"), ncorner && RD16(AREA_PLACE) == BEACH ? 1.0f : 0.0f);
}

/* ------------------------------------------------------------ its shadow */
int ship_walls(wall_t *w, int n) {
    static wall_t *still; static int *which, nstill, had; static const wall_t *of; static int of_n; int i; float d[3];
    if (of != w || of_n != n) {       /* a new pile: which of it is the ship? */
        of = w; of_n = n; nstill = had = 0; if (!ncorner) return 0;
        for (i = 0; i < n; i++) if (ship_corner((int)w[i].x, (int)w[i].y, (int)w[i].z, d)) { if (nstill % 1024 == 0) { still = realloc(still, sizeof *still * (size_t)(nstill + 1024)); which = realloc(which, sizeof *which * (size_t)(nstill + 1024)); } still[nstill] = w[i]; which[nstill++] = i; }
    }
    if (!nstill || (!rocks() && !had)) return 0;
    had = rocks();
    for (i = 0; i < nstill; i++) { wall_t *q = &w[which[i]]; *q = still[i]; if (had && ship_corner((int)q->x, (int)q->y, (int)q->z, d)) { q->x += d[0]; q->y += d[1]; q->z += d[2]; } }
    return 1;
}
