/* Grass on the ground of the outdoor areas. The area's own model says where:
 * every spot whose ground texture is green gets blades, in the ground's
 * colour, so soil, paths, water and floors stay free. No models: the vertex
 * shader makes each blade, a curved strip that ends in a point. They are
 * drawn into the finished scene (glr.c) with the camera the game used, and
 * the scene's depth decides what stands in front of what. */
#include <math.h>
#include <stddef.h>
#include <SDL.h>
#include "thaw.h"
#include "dish.h"
#include "wet.h"
#include "lumber.h"
#include "rope.h"
#include "glr.h"
#include "grass.h"
#include "tree.h"
#include "wind.h"
#include "rain.h"
#include "sand.h"
#include "sun.h"
#include "storm.h"
#include "indoors.h"
#include "frost.h"
#include "dew.h"
#include "shed.h"
#include "mill.h"
#include "ship.h"
#include "fog.h"
#include "flowers.h"
#include "snow.h"
#include "water.h"
#include "jump.h"
#include "weeds.h"
#include "lilies.h"
#include "crops.h"
#include "lights.h"
#include "fireflies.h"
#include "fireworks.h"
#include "nature.h"
#include "leaves.h"
#include "after.h"
#include "seeds.h"
#include "moon.h"
#include "gulls.h"
#include "soil.h"
#include "breath.h"
#include "steam.h"
#include "hotspring.h"
#include "blizzard.h"
#include "steps.h"
#include "shooting.h"
#include "mud.h"
#include "swallows.h"
#include "critters.h"
#include "cat.h"
#include "stones.h"
#include "apples.h"
#include "wild.h"
#include "catch.h"
#include "smoke.h"
#include "wings.h"
#include "rainbow.h"
#include "rooms.h"
#include "smooth.h"

int port_grass = 1;         /* hmbtn.ini: 0 none, 1 the farm, 2 every outdoor area */
#define PLACE_ID 0x8009F78Eu       /* the area's header: the place, 1 = the outdoor farm */

/* ------------------------------------------- what the game is about to show */
typedef struct { u32 tmd; gte_camera_t cam; int have_cam; } shown_t;
static shown_t shown[4];
static int nshown, in_visible, in_area; static u32 area_tmd;

void f_8001c0d4_orig(void);
HOOK_FN(8001c0d4, model_draw_visible) {
    u32 tmd = RD32(A0);
    glr_scene_seen = 1;
    in_visible = 0;
    tree_area(tmd); ship_area(tmd);
    if (gpu_gl && (port_soil || port_hotspring || port_blizzard || port_breath || port_rooms || port_fireworks || port_rainbow || port_grass || port_trees || port_rain || port_sun || port_flowers || port_snow || port_water || port_butterflies || port_birds || port_weeds || port_stones || port_wood || port_apples || port_wild || port_fog || port_sand || port_crops || port_lights || port_fireflies || port_nature || port_smoke || port_catch || port_cast) && nshown < 4) { shown[nshown].tmd = tmd; shown[nshown].have_cam = 0; nshown++; in_visible = 1; }
    in_area = 1; area_tmd = tmd;
    f_8001c0d4_orig();
    in_visible = in_area = 0;
}
int area_drawn(void) { return in_area; }
void tree_model_object(void); u32 tree_out(void);
HOOK_FN(8001c37c, model_draw_tmd_object) {      /* the first object of an area: the camera is set by now */
    if (area_tmd) { smooth_area(area_tmd); area_tmd = 0; }
    if (in_visible) { gte_camera(&shown[nshown - 1].cam); shown[nshown - 1].have_cam = 1; in_visible = 0; }
    if (!in_area) sun_model(A0, A1);
    tree_model_object();
}

/* ------------------------------------------------------- where grass grows */
#define STEP 32.0f          /* a tuft of blades every so many units */
#define CELL 512            /* tufts are drawn by squares of this size */
typedef struct { float x, y, z, size, dx, dz; u8 col[4]; } clump_t;      /* place, 0..1 length, the ground's slope, its colour */
typedef struct { int first, count; float x, y, z, r; } cell_t;
typedef struct { u32 tmd, sum; int probes; u32 probe_at[64]; u16 probe[64]; int nclump, ncell; cell_t *cell; } field_t;
static field_t cur;
static float look[4] = { 9, 62, 9.5f, 0.68f };      /* blades in a tuft, length, width, lean; HMBTN_GRASSTEST=a,b,c,d tries others */

u16 texel_at(int tpage, int clut, int u, int v, u32 *at) {
    int x = (tpage & 15) * 64, y = (tpage >> 4 & 1) * 256, dep = tpage >> 7 & 3, i;
    if (dep == 0) { i = (vram[(y + v) * 1024 + ((x + (u >> 2)) & 1023)] >> ((u & 3) * 4)) & 15; }
    else if (dep == 1) { i = (vram[(y + v) * 1024 + ((x + (u >> 1)) & 1023)] >> ((u & 1) * 8)) & 255; }
    else { i = (y + v) * 1024 + ((x + u) & 1023); if (at) *at = i; return vram[i]; }
    i = ((clut >> 6) & 511) * 1024 + (((clut & 63) * 16 + i) & 1023);
    if (at) *at = i;
    return vram[i];
}

static u32 rnd(u32 a, u32 b) {     /* the same spot always gets the same clump */
    u32 h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16;
}
static float frac(u32 r, int k) { return ((r >> (k * 8)) & 255) / 255.0f; }
/* slow waves over the ground: thick and thin places */
static float patch(float x, float z) {
    return 0.5f + 0.25f * (sinf(x * 0.0061f + 1.3f * sinf(z * 0.0043f)) + sinf(z * 0.0077f + 1.7f * sinf(x * 0.0037f)));
}

/* one spot of the area seen from above: the highest ground there */
typedef struct { float y, dx, dz; u8 r, g, b, green; } spot_t;

typedef struct { int n, tex, gour, to, co, vo, size; } fmt_t;
static const fmt_t *packet_format(u32 mode) {
    static const fmt_t f[8] = { { 3, 0, 0, 0, 4, 8, 16 }, { 3, 1, 0, 4, 16, 20, 28 }, { 4, 0, 0, 0, 4, 8, 16 }, { 4, 1, 0, 4, 20, 24, 32 },
                                { 3, 0, 1, 0, 4, 16, 24 }, { 3, 1, 1, 4, 16, 28, 36 }, { 4, 0, 1, 0, 4, 20, 28 }, { 4, 1, 1, 4, 20, 36, 44 } };
    if ((mode & 0xE0) != 0x20) return 0;
    return &f[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2];
}

static GLuint prog, vao, nbo, ms_fbo, ms_col, ms_dep;
static GLint u_r, u_t, u_p, u_look, u_shadow, u_shadows;
static clump_t *clumps;

/* where walls stand on the ground, seen from above */
static void wall_line(u8 *wall, int W, int H, float lox, float loz, const float *X, const float *Z, int a, int b, int c) {
    int v[4] = { a, b, c, a }, e, i;
    for (e = 0; e < 3; e++) {
        float dx = X[v[e + 1]] - X[v[e]], dz = Z[v[e + 1]] - Z[v[e]]; int n = (int)(sqrtf(dx * dx + dz * dz) / (STEP / 4)) + 1;
        for (i = 0; i <= n; i++) {
            int x = (int)floorf((X[v[e]] + dx * i / n - lox) / STEP), z = (int)floorf((Z[v[e]] + dz * i / n - loz) / STEP);
            if (x >= 0 && x < W && z >= 0 && z < H) wall[(size_t)z * W + x] = 1;
        }
    }
}
/* Small green things well above the ground around them are no lawn: window shutters, flower boxes, the roofs of lamps.
 * On top, or (layer 2) hidden below the edge of a roof. */
static void islands(spot_t *spot, spot_t *layer, int W, int H, float lox, float loz) {
    int *list = (int *)malloc(sizeof(int) * W * H), i, k, d, gone = 0, log_ = getenv("HMBTN_ISLANDS") != 0; u8 *seen = (u8 *)calloc((size_t)W * H, 1);
    if (list && seen) for (i = 0; i < W * H; i++) if (layer[i].green && !seen[i]) {
        int head = 0, tail = 0, a, b, x0 = i % W, z0 = i / W; float ground = -1e9f, top = layer[i].y;
        list[tail++] = i; seen[i] = 1;
        while (head < tail) {
            int c = list[head++], x = c % W, z = c / W; top = fmaxf(top, layer[c].y);
            for (d = 0; d < 4; d++) {
                int u = x + (d == 0) - (d == 1), v = z + (d == 2) - (d == 3), e = v * W + u;
                if (u >= 0 && v >= 0 && u < W && v < H && !seen[e] && layer[e].green && fabsf(layer[e].y - layer[c].y) < 45) { seen[e] = 1; list[tail++] = e; }
            }
        }
        if (tail > 40) continue;
        for (b = z0 - 7; b <= z0 + 7; b++) for (a = x0 - 7; a <= x0 + 7; a++) if (a >= 0 && b >= 0 && a < W && b < H && spot[b * W + a].r) ground = fmaxf(ground, spot[b * W + a].y);
        if (ground < top + 150) continue;
        if (log_) rt_log("island: %d spots %.0f above the ground, at %.0f %.0f %.0f\n", tail, ground - top, lox + (x0 + 0.5f) * STEP, layer[i].y, loz + (z0 + 0.5f) * STEP);
        for (k = 0; k < tail; k++) layer[list[k]].green = 0;
        gone += tail;
    }
    if (gone) rt_log("grass: %d spots on small things left bare\n", gone);
    free(list); free(seen);
}
/* Below a tree the game has no ground: its own trunk, wide at the foot, covered the hole. Ours is slimmer, so the ground goes on there. */
int tree_near(float x, float z, float r);
static void mend(spot_t *spot, int W, int H, float lox, float loz) {
    int *list = (int *)malloc(sizeof(int) * W * H), i, k, d, pass, holes = 0, log_ = getenv("HMBTN_ISLANDS") != 0; u8 *seen = (u8 *)calloc((size_t)W * H, 1);
    if (list && seen) for (i = 0; i < W * H; i++) if (!spot[i].r && !seen[i]) {
        int head = 0, tail = 0, open = 0, left;
        list[tail++] = i; seen[i] = 1;
        while (head < tail) {
            int c = list[head++], x = c % W, z = c / W; if (!x || !z || x == W - 1 || z == H - 1) { open = 1; continue; }
            for (d = 0; d < 4; d++) { int e = c + (d == 0) - (d == 1) + ((d == 2) - (d == 3)) * W; if (!spot[e].r && !seen[e]) { seen[e] = 1; list[tail++] = e; } }
        }
        if (open || tail > 200 || !tree_near(lox + (i % W + 0.5f) * STEP, loz + (i / W + 0.5f) * STEP, 260)) continue;
        if (log_) rt_log("hole: %d spots at a tree, %.0f %.0f\n", tail, lox + (i % W + 0.5f) * STEP, loz + (i / W + 0.5f) * STEP);
        holes++;
        for (left = tail, pass = 0; left > 0 && pass < 20; pass++) {         /* from the rim inwards */
            for (k = 0; k < tail; k++) { int c = list[k], n = 0; float y = 0, r = 0, g = 0, b = 0, dx = 0, dz = 0, green = 0; if (seen[c] == 2) continue;
                for (d = 0; d < 4; d++) { const spot_t *q = &spot[c + (d == 0) - (d == 1) + ((d == 2) - (d == 3)) * W]; if (!q->r) continue; y += q->y; r += q->r; g += q->g; b += q->b; dx += q->dx; dz += q->dz; green += q->green; n++; }
                if (n) { seen[c] = 2; left--; spot[c].y = y / n; spot[c].g = (u8)(g / n); spot[c].b = (u8)(b / n); spot[c].dx = dx / n; spot[c].dz = dz / n; spot[c].green = (u8)(green / n); spot[c].r = (u8)fmaxf(r / n, 1); }
            }
        }
    }
    if (holes) rt_log("grass: ground under %d trees\n", holes);
    free(list); free(seen);
}
/* grass under the edge of a roof: from the open ground inwards as far as the walls */
static void grow_under(spot_t *spot, const spot_t *under, const u8 *wall, int W, int H) {
    int *todo = (int *)malloc(sizeof(int) * (size_t)W * H), n = 0, i, k, grown = 0; u8 *seen = (u8 *)calloc((size_t)W * H, 1);
#define ROOFED(i) (!spot[i].green && under[i].green && under[i].y > spot[i].y + 150)
    for (i = 0; i < W * H; i++) if (!ROOFED(i) && spot[i].r && !wall[i] && fabsf(spot[i].y) < 150) { seen[i] = 1; todo[n++] = i; }
    for (k = 0; k < n; k++) {
        int x = todo[k] % W, z = todo[k] / W, d;
        for (d = 0; d < 4; d++) {
            int nx = x + (d == 0) - (d == 1), nz = z + (d == 2) - (d == 3), j = nz * W + nx;
            if (nx < 0 || nx >= W || nz < 0 || nz >= H || seen[j] || wall[j] || !ROOFED(j)) continue;
            seen[j] = 2; todo[n++] = j;
        }
    }
    for (i = 0; i < W * H; i++) if (seen[i] == 2) { spot[i] = under[i]; grown++; }
    rt_log("grass: %d spots under roof edges\n", grown);
#undef ROOFED
    free(todo); free(seen);
}

/* the highest thing at each spot, kept for land_range */
static struct { float *y; int w, h; float x, z; u32 map; } seen_land;
float land_height(float x, float z, float near_) {
    int i = (int)floorf((x - seen_land.x) / STEP), j = (int)floorf((z - seen_land.z) / STEP); float a, b, c, d, u = (x - seen_land.x) / STEP - i, w = (z - seen_land.z) / STEP - j;
    if ((!outdoors() && seen_land.map != RD32(AREA_MAP)) || !seen_land.y || i < 0 || j < 0 || i + 1 >= seen_land.w || j + 1 >= seen_land.h) return near_;
#define L(p, q) (fabsf(seen_land.y[(size_t)(j + (q)) * seen_land.w + i + (p)] - near_) < 220 ? seen_land.y[(size_t)(j + (q)) * seen_land.w + i + (p)] : near_)
    a = L(0, 0); b = L(1, 0); c = L(0, 1); d = L(1, 1); a += (b - a) * u; c += (d - c) * u; return a + (c - a) * w;
#undef L
}
void land_range(float *top, float *low) {
    int i, j, x, z; float a = 1e9f, b = -1e9f;
    *top = -1100; *low = 60;
    if (!on_mountain() || !seen_land.y) return;
    x = (int)(((float)(s32)RD32(0x80071B00) - seen_land.x) / STEP); z = (int)(((float)(s32)RD32(0x80071B08) - seen_land.z) / STEP);
    for (j = z - 130; j <= z + 130; j += 5) for (i = x - 130; i <= x + 130; i += 5) if (i >= 0 && j >= 0 && i < seen_land.w && j < seen_land.h) { float y = seen_land.y[(size_t)j * seen_land.w + i]; if (y < 1e8f) { a = fminf(a, y); b = fmaxf(b, y); } }
    if (a < b) { *top = a - 500; *low = b + 60; }
}

static void build(u32 tmd) {
    int nobj = (int)RD32(tmd + 8), o, i, j, k, W, H, pass;
    u32 base = tmd + 12;
    float lox = 1e9f, hix = -1e9f, loz = 1e9f, hiz = -1e9f;
    float *sandy = 0; spot_t *spot, *under; u8 *wall;     /* under: the highest green there, also below a roof */
    clump_t *list; int *cell_of, nlist = 0, cw, ch;
    free(cur.cell); free(clumps);
    memset(&cur, 0, sizeof cur); clumps = 0;
    cur.tmd = tmd;
    if (!on_farm()) { water_area(tmd); lumber_area(tmd); }
    rope_begin();
    smoke_area(tmd);
    snow_area(tmd); if (on_farm()) water_area(tmd);
    if (nobj <= 0 || nobj > 2000) return;
    for (o = 0; o < nobj; o++) {
        u32 ob = base + o * 28, vt = base + RD32(ob); int nv = (int)RD32(ob + 4);
        for (i = 0; i < nv && nv < 5000; i++) {
            float x = (s16)RD16(vt + i * 8), z = (s16)RD16(vt + i * 8 + 4);
            if (x < lox) lox = x;
            if (x > hix) hix = x;
            if (z < loz) loz = z;
            if (z > hiz) hiz = z;
        }
    }
    if (hix <= lox) return;
    lox = floorf(lox / STEP) * STEP; loz = floorf(loz / STEP) * STEP;
    W = (int)((hix - lox) / STEP) + 2; H = (int)((hiz - loz) / STEP) + 2;
    if (gpu_gl && outdoors() && RD16(AREA_PLACE) == 44) sandy = (float *)calloc((size_t)W * H, 16);
    spot = (spot_t *)calloc((size_t)W * H, sizeof *spot); under = (spot_t *)calloc((size_t)W * H, sizeof *under); wall = (u8 *)calloc((size_t)W * H, 1);
    for (o = 0; o < nobj; o++) {
        u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), nv = (int)RD32(ob + 4);
        for (i = 0; i < np; i++) {
            u32 h = RD32(p); const fmt_t *f = packet_format(h >> 24);
            float X[4], Y[4], Z[4], U[4], V[4], C[4][3]; int t, moss = 0, gone, is_sand, on_sand = 0; float lean = 0.6f;
            if (!f) break;
            gone = !on_farm() && tree_hides(p);         /* an old hedge or tree: ours stands there */
            for (k = 0; k < f->n; k++) {
                int vi = RD16(p + f->vo + k * 2); u32 a = vt + (vi < nv ? vi : 0) * 8, c = p + f->co + (f->gour ? k * 4 : 0);
                X[k] = (s16)RD16(a); Y[k] = (s16)RD16(a + 2); Z[k] = (s16)RD16(a + 4);
                C[k][0] = RD8(c); C[k][1] = RD8(c + 1); C[k][2] = RD8(c + 2);
                U[k] = f->tex ? RD8(p + f->to + k * 4) : 0; V[k] = f->tex ? RD8(p + f->to + k * 4 + 1) : 0;
            }
            if (outdoors() && RD16(AREA_PLACE) == 15) { for (k = 0; k < f->n && Z[k] - X[k] > 15400; k++) {} if (k == f->n) { p += f->size; continue; } }        /* behind the summit: a painted backdrop */
            if (f->tex) {       /* leaves are pictures with holes; the ground has none */
                int tp = RD16(p + f->to + 6), cl = RD16(p + f->to + 2), a, b, hole = 0;
                float u0 = 255, u1 = 0, v0 = 255, v1 = 0;
                for (k = 0; k < f->n; k++) { u0 = fminf(u0, U[k]); u1 = fmaxf(u1, U[k]); v0 = fminf(v0, V[k]); v1 = fmaxf(v1, V[k]); }
                for (b = 0; b < 8; b++) for (a = 0; a < 8; a++) hole += texel_at(tp, cl, (int)(u0 + (u1 - u0) * (a + 0.5f) / 8), (int)(v0 + (v1 - v0) * (b + 0.5f) / 8), 0) == 0;
                if (hole > 6 && (on_farm() || gone || hole > 60)) { p += f->size; continue; }
                if (hole <= 6 && RD16(AREA_PLACE) >= 12 && RD16(AREA_PLACE) <= 14) {        /* up on the mountain the steep green slopes are grass too */
                    float r = 0, g = 0, l = 0;
                    for (b = 0; b < 8; b++) for (a = 0; a < 8; a++) { u16 q = texel_at(tp, cl, (int)(u0 + (u1 - u0) * (a + 0.5f) / 8), (int)(v0 + (v1 - v0) * (b + 0.5f) / 8), 0); r += q & 31; g += q >> 5 & 31; l += q >> 10 & 31; }
                    if (g > r * 1.12f && g > l * 1.12f) lean = 0.33f;
                }
                moss = hole > 6;        /* outside the farm: moss and ragged edges of the grass, lying on the ground */
            }
            on_sand = sandy && f->tex && fminf(Y[0], fminf(Y[1], Y[2])) > 50 && ((RD16(p + f->to + 6) & 31) == 8 || ((RD16(p + f->to + 6) & 31) == 6 && U[0] >= 160 && V[0] >= 128));       /* ropes and picnic cloths, painted together with the sand around them */
            if (on_sand && X[0] > 1400 && Z[0] > 3950 && Y[0] < 620) on_sand = 0;       /* the deck of the ship */
            is_sand = sandy && f->tex && (((RD16(p + f->to + 6) & 31) == 5 && U[0] >= 128 && U[0] < 160 && V[0] >= 96 && V[0] < 128 && U[1] >= 128 && U[1] < 160) || water_sand(p + f->to));
            if (on_sand && rope_piece(p + f->to, X, Z, U, V, f->n)) on_sand = 2;
            for (t = 0; t < f->n - 2; t++) {
                int a = t, b = t + 1, c = t + 2, gx, gz, gx0, gx1, gz0, gz1;
                float ux = X[b] - X[a], uy = Y[b] - Y[a], uz = Z[b] - Z[a], vx = X[c] - X[a], vy = Y[c] - Y[a], vz = Z[c] - Z[a];
                float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, len = sqrtf(nx * nx + ny * ny + nz * nz);
                if (len >= 1 && !moss && fabsf(ny) < 0.3f * len && fmaxf(Y[a], fmaxf(Y[b], Y[c])) > -150) wall_line(wall, W, H, lox, loz, X, Z, a, b, c);
                if (len < 1 || gone || fabsf(ny) < lean * len) continue;        /* walls and steep banks */
                gx0 = (int)floorf((fminf(X[a], fminf(X[b], X[c])) - lox) / STEP) - 1; gx1 = (int)((fmaxf(X[a], fmaxf(X[b], X[c])) - lox) / STEP) + 1;
                gz0 = (int)floorf((fminf(Z[a], fminf(Z[b], Z[c])) - loz) / STEP) - 1; gz1 = (int)((fmaxf(Z[a], fmaxf(Z[b], Z[c])) - loz) / STEP) + 1;
                for (gz = gz0 < 0 ? 0 : gz0; gz <= gz1 && gz < H; gz++) for (gx = gx0 < 0 ? 0 : gx0; gx <= gx1 && gx < W; gx++) {
                    u32 r = rnd(gx + (int)(lox / STEP), gz + (int)(loz / STEP));
                    float x = lox + (gx + frac(r, 0)) * STEP, z = loz + (gz + frac(r, 1)) * STEP, l0, l1, l2, y;
                    spot_t *s = &spot[(size_t)gz * W + gx], *low = &under[(size_t)gz * W + gx], below; int hidden;
                    l1 = ((x - X[a]) * vz - vx * (z - Z[a])) / -ny; l2 = (ux * (z - Z[a]) - (x - X[a]) * uz) / -ny; l0 = 1 - l1 - l2;
                    if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                    y = l0 * Y[a] + l1 * Y[b] + l2 * Y[c];
                    if (moss) {
                        u16 q = texel_at(RD16(p + f->to + 6), RD16(p + f->to + 2), (int)(l0 * U[a] + l1 * U[b] + l2 * U[c]), (int)(l0 * V[a] + l1 * V[b] + l2 * V[c]), 0); int g = q >> 5 & 31;
                        if (!q || g < 4 || g * 20 < (q & 31) * 19 || g * 8 < (q >> 10 & 31) * 9) continue; y -= 3;
                    }
                    hidden = (s->green || s->r || s->g || s->b) && y > s->y;     /* y grows downwards: keep the highest */
                    if (hidden) { if (low->green && y > low->y) continue; s = &below; }
                    s->y = y; s->dx = -nx / ny; s->dz = -nz / ny; s->green = 0; s->r = s->g = s->b = 1;
                    if (sandy && s == &spot[(size_t)gz * W + gx]) { float *q = sandy + 4 * ((size_t)gz * W + gx); q[1] = is_sand && !(x > 1400 && z > 3950 && y < 600); q[3] = on_sand; q[2] = h >> 24 & 1 ? 1 : (l0 * C[a][0] + l1 * C[b][0] + l2 * C[c][0]) / 128.0f; }
                    if (f->tex) {       /* the ground's colour around here, as it is drawn */
                        int tp = RD16(p + f->to + 6), cl = RD16(p + f->to + 2), u = (int)(l0 * U[a] + l1 * U[b] + l2 * U[c]), v = (int)(l0 * V[a] + l1 * V[b] + l2 * V[c]), du, dv, n = 0;
                        float cr = 0, cg = 0, cb = 0, m[3];
                        for (dv = -2; dv <= 2; dv += 2) for (du = -2; du <= 2; du += 2) {
                            int uu = u + du, vv = v + dv; u16 q;
                            uu = uu < 0 ? 0 : uu > 255 ? 255 : uu; vv = vv < 0 ? 0 : vv > 255 ? 255 : vv;
                            q = texel_at(tp, cl, uu, vv, 0);
                            if (!q) continue;
                            cr += (q & 31) << 3; cg += (q >> 5 & 31) << 3; cb += (q >> 10 & 31) << 3; n++;
                        }
                        if (n < 6) continue;
                        for (k = 0; k < 3; k++) m[k] = (l0 * C[a][k] + l1 * C[b][k] + l2 * C[c][k]) / 128.0f / n;
                        if (h >> 24 & 1) m[0] = m[1] = m[2] = 1.0f / n;
                        cr = fminf(cr * m[0], 255); cg = fminf(cg * m[1], 255); cb = fminf(cb * m[2], 255);
                        s->r = (u8)fmaxf(cr, 1); s->g = (u8)cg; s->b = (u8)cb;
                        if (!on_sand && !(RD16(AREA_PLACE) == 44 && ((x > 100 && z > 3000) || y > 410 || y < -500)) && !(y < -480 && (RD16(AREA_PLACE) == 48 || RD16(AREA_PLACE) == 8)) && (moss || (cg > 24 && cg > cr * 1.12f && cg > cb * 1.12f))) {
                            float e = moss ? 200 : (cg / fmaxf(cr, 1) - 1.12f) * 700;
                            s->green = (u8)(RD32(AREA_MAP) == 223 && y < -190 && y > -210 ? 0 : e > 255 ? 255 : e < 1 ? 1 : e);        /* 223: a green tablecloth. The two animal farms have green roofs, the pier has green planks; the beach's benches, its wet edge and two roofs are a little green too */
                            if (cur.probes < 64 && (r >> 24) < 24) {      /* remembered, to notice when the textures change */
                                u32 at; cur.probe[cur.probes] = texel_at(tp, cl, u, v, &at); cur.probe_at[cur.probes++] = at;
                            }
                        }
                        if (s->green && (!low->green || s->y <= low->y)) *low = *s;
                    }
                }
            }
            p += f->size;
        }
    }
    if (sandy) for (j = 0; j < H; j++) for (i = 0; i < W; i++) {        /* the sand that fills the corners of the bay */
        spot_t *s = &spot[(size_t)j * W + i]; float *q = sandy + 4 * ((size_t)j * W + i), x = lox + (i + 0.5f) * STEP, z = loz + (j + 0.5f) * STEP, y = water_floor(x, z), a = water_floor(x + STEP, z), b = water_floor(x, z + STEP); if (y > 1e8f || (s->r && s->y < y - 1)) continue;
        s->y = y; s->dx = a < 1e8f ? (a - y) / STEP : 0; s->dz = b < 1e8f ? (b - y) / STEP : 0; s->green = 0; s->r = 153; s->g = 141; s->b = 103; q[1] = 1; if (q[2] <= 0) q[2] = 1; q[3] = 0;
    }
    if (outdoors() && !on_farm() && tree_ready()) mend(spot, W, H, lox, loz);
    if (outdoors() && !on_mountain()) { islands(spot, spot, W, H, lox, loz); islands(spot, under, W, H, lox, loz); }
    if (gpu_gl) {      /* the same view from above, for the rain */
        free(seen_land.y); seen_land.y = malloc(sizeof(float) * W * H); seen_land.w = W; seen_land.h = H; seen_land.x = lox; seen_land.z = loz;
        for (i = 0; i < W * H; i++) seen_land.y[i] = spot[i].r ? spot[i].y : 1e9f;
        float *hi = malloc(sizeof(float) * W * H); u8 *kind = calloc((size_t)W * H, 4);
        static int level[512]; int all = 0;         /* outside the farm the ground may lie at other heights: those that much of the map has */
        memset(level, 0, sizeof level);
        for (i = 0; i < W * H; i++) if (spot[i].r && fabsf(spot[i].dx) + fabsf(spot[i].dz) < 0.12f) { int e = (int)floorf((spot[i].y + 5120) / 20); if (e >= 0 && e < 512) { level[e]++; all++; } }
#define GROUND(y) (on_farm() || on_mountain() ? on_mountain() || fabsf(y) < 40 : (e = (int)floorf(((y) + 5120) / 20)) >= 0 && e < 512 && level[e] * 40 > all)
        for (i = 0; i < W * H; i++) {
            int e; const spot_t *s = &spot[i]; u8 *q = kind + i * 4; int any = s->r != 0, water = s->b > 60 && s->b > s->r * 1.35f;
            hi[i] = any ? s->y : 0;
            q[0] = any && !s->green && !water && fabsf(s->dx) + fabsf(s->dz) < 0.12f && GROUND(s->y) ? 255 : 0; q[1] = water ? 255 : 0; q[2] = s->green ? 255 : 0; q[3] = any ? 255 : 0;
        }
        rain_ground(W, H, lox, loz, STEP, hi, kind); storm_ground(W, H, lox, loz, STEP, hi, kind); fog_ground(W, H, lox, loz, STEP, seen_land.y, kind); wings_ground(W, H, lox, loz, STEP, hi, kind, wall); fireflies_ground(W, H, lox, loz, STEP, hi, kind, wall); nature_ground(W, H, lox, loz, STEP, hi, kind); leaves_ground(W, H, lox, loz, STEP, hi, kind, wall); after_ground(W, H, lox, loz, STEP, hi, kind, wall); seeds_ground(W, H, lox, loz, STEP, hi);
        free(hi); free(kind);
        if (sandy) for (i = 0; i < W * H; i++) sandy[4 * i] = spot[i].r ? spot[i].y : 1e6f;
        sand_ground(W, H, lox, loz, STEP, sandy); free(sandy);
    }
    if (gpu_gl && outdoors()) {        /* flowers: green all around, away from walls, on even ground */
        bed_t *bed = (bed_t *)malloc(sizeof *bed * (size_t)W * H); int n = 0, winter = (RD16(0x80070CF2u) & 3) == 3, sea = RD16(AREA_PLACE) == 44;       /* in winter all is white: flowers.c asks the snow */
        u8 *wide = 0;           /* winter: only ground that goes on for a good way, not a roof, a table or a well */
        if (winter && (wide = (u8 *)calloc((size_t)W * H, 1)) != 0) {
            int *list = (int *)malloc(sizeof *list * (size_t)W * H), k; const float enough = 9e6f / (STEP * STEP);
            for (k = 0; list && k < W * H; k++) if (!wide[k] && spot[k].r) {
                int head = 0, tail = 0; list[tail++] = k; wide[k] = 1;
                while (head < tail) {
                    int c = list[head++], x = c % W, z = c / W, d;
                    for (d = 0; d < 4; d++) { int u = x + (d == 0) - (d == 1), v = z + (d == 2) - (d == 3), e = v * W + u; if (u < 0 || v < 0 || u >= W || v >= H || wide[e] || !spot[e].r || fabsf(spot[e].y - spot[c].y) > 45) continue; wide[e] = 1; list[tail++] = e; }
                }
                if (tail < enough) for (head = 0; head < tail; head++) wide[list[head]] = 2;
            }
            free(list);
        }
#define GROWS(q) (winter ? wide && wide[(q) - spot] == 1 && !(sea && (q)->y > 60) : (q)->green)
        for (j = 3; j < H - 3; j++) for (i = 3; i < W - 3; i++) {
            const spot_t *s = &spot[(size_t)j * W + i]; int a, b, bare = 0, ok = GROWS(s) && fabsf(s->dx) + fabsf(s->dz) < 0.35f; u32 r;
            for (b = -3; ok && b <= 3; b++) for (a = -3; ok && a <= 3; a++) { size_t at = (size_t)(j + b) * W + i + a; if (abs(a) + abs(b) < 5 && (wall[at] || fabsf(spot[at].y - s->y) > 90 || (!GROWS(&spot[at]) && ++bare > 12))) ok = 0; }
            if (!ok) continue;
            r = rnd(i + (int)(lox / STEP), j + (int)(loz / STEP));
            bed[n].x = lox + (i + frac(r, 0)) * STEP; bed[n].z = loz + (j + frac(r, 1)) * STEP; bed[n].y = s->y; bed[n].dx = s->dx; bed[n].dz = s->dz; n++;
        }
        flowers_ground(bed, n); free(bed); free(wide);
    }
    grow_under(spot, under, wall, W, H);
    if (gpu_gl && outdoors()) {
        float *roof = malloc(sizeof(float) * W * H);
        for (i = 0; i < W * H; i++) roof[i] = spot[i].r ? spot[i].y : 0;
        for (j = 1; j < H - 1; j++) for (i = 0; i < W; i++) {       /* half roofs: where there is nothing at all, right behind a wall */
            const spot_t *row = &spot[(size_t)j * W]; const u8 *wl = &wall[(size_t)j * W]; int e = i;
            if (row[i].r) continue;
            while (e < W && !row[e].r) e++;
            if (i > 1 && e < W - 1 && e - i > 6 && (wl[i] || wl[i - 1] || wl[i - 2] || wl[e] || wl[e - 1] || wl[e + 1])) for (k = i; k < e; k++) roof[(size_t)j * W + k] = -500;
            i = e;
        }
        sun_solid(W, H, lox, loz, STEP, roof); free(roof);
    }
    for (i = k = 0; i < W * H; i++) k += spot[i].green != 0;
    if (k < (outdoors() && !on_farm() ? 40 : 400)) { free(spot); free(under); free(wall); rt_log("grass: none on model %08x (%d green spots)\n", tmd, k); return; }      /* a room with a green rug */
    /* clumps, sorted into squares so that only what is near the picture is drawn */
    list = (clump_t *)malloc(sizeof *list * (size_t)W * H); cell_of = (int *)malloc(sizeof(int) * (size_t)W * H);
    cw = (int)((hix - lox) / CELL) + 2; ch = (int)((hiz - loz) / CELL) + 2;
    for (j = 0; j < H; j++) for (i = 0; i < W; i++) {
        const spot_t *s = &spot[(size_t)j * W + i];
        u32 r = rnd(i + (int)(lox / STEP), j + (int)(loz / STEP));
        float x = lox + (i + frac(r, 0)) * STEP, z = loz + (j + frac(r, 1)) * STEP, d = patch(x, z), sum[3] = { 0, 0, 0 }, lum, e = 0;
        clump_t *c = &list[nlist];
        int a, b, n = 0, all = 0;
        if (!s->green) continue;
        for (b = -2; b <= 2; b++) for (a = -2; a <= 2; a++) {       /* a calm colour: the green around here, without the texture's grain */
            const spot_t *q;
            if (i + a < 0 || i + a >= W || j + b < 0 || j + b >= H) continue;
            q = &spot[(size_t)(j + b) * W + i + a];
            all++;
            if (!q->green) continue;
            sum[0] += q->r; sum[1] += q->g; sum[2] += q->b; e += q->green / 255.0f; n++;
        }
        e /= all;       /* 1 inside the green, less towards its border: the blades get shorter there */
        c->x = x; c->y = s->y + 1; c->z = z; c->dx = s->dx; c->dz = s->dz;
        c->size = (0.35f + 0.65f * fminf(e * 1.25f, 1)) * (0.78f + 0.44f * d);
        lum = (0.90f + 0.20f * d) / n;
        c->col[0] = (u8)fminf(sum[0] * lum, 255); c->col[1] = (u8)fminf(sum[1] * lum, 255); c->col[2] = (u8)fminf(sum[2] * lum, 255); c->col[3] = 255;
        cell_of[nlist] = (int)((x - lox) / CELL) + (int)((z - loz) / CELL) * cw;
        nlist++;
    }
    {
        int n = cw * ch, *count = (int *)calloc(n + 1, sizeof(int)), at = 0;
        clumps = (clump_t *)malloc(sizeof *clumps * (nlist ? nlist : 1));
        for (i = 0; i < nlist; i++) count[cell_of[i]]++;
        cur.cell = (cell_t *)calloc(n, sizeof(cell_t));
        for (i = 0; i < n; i++) if (count[i]) {
            cell_t *c = &cur.cell[cur.ncell];
            c->first = at; at += count[i]; count[i] = cur.ncell++;
        } else count[i] = -1;
        for (pass = 0; pass < 2; pass++) for (i = 0; i < nlist; i++) {
            cell_t *c = &cur.cell[count[cell_of[i]]];
            if (!pass) { c->x += list[i].x; c->y += list[i].y; c->z += list[i].z; clumps[c->first + c->count++] = list[i]; }
            else { float dx = list[i].x - c->x / c->count, dy = list[i].y - c->y / c->count, dz = list[i].z - c->z / c->count, r = dx * dx + dy * dy + dz * dz; if (r > c->r) c->r = r; }
        }
        for (i = 0; i < cur.ncell; i++) { cell_t *c = &cur.cell[i]; c->x /= c->count; c->y /= c->count; c->z /= c->count; c->r = sqrtf(c->r) + 60; }
        free(count);
    }
    cur.nclump = nlist;
    free(spot); free(under); free(wall); free(list); free(cell_of);
    rt_log("grass: %d tufts in %d squares, model %08x, %d objects\n", cur.nclump, cur.ncell, tmd, nobj);
}

static u32 checksum(u32 tmd) {      /* another area at the same address? */
    u32 s = RD32(tmd + 8), i, ob = tmd + 12, n = s;
    if (n > 2000) return 0;
    for (i = 0; i < n; i += 1 + n / 16) s = s * 31 + RD32(ob + i * 28) + RD32(ob + i * 28 + 20) * 7 + RD32(ob + RD32(ob + i * 28)) * 13;
    return s ? s : 1;
}

/* ----------------------------------------------------------------- drawing */
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 root; layout(location=1) in vec2 slope; layout(location=2) in vec4 ground;\n"
"uniform mat3 u_r; uniform vec3 u_t; uniform vec3 u_p;\n"           /* u_p: centre x, y in VRAM pixels and the projection distance */
TREE_SHADOW_GLSL WIND_GLSL SUN_GLSL FROST_GLSL
"uniform vec3 u_bowl; uniform vec4 u_look; uniform vec4 u_shadow[24]; uniform int u_shadows; uniform float u_wet;\n"
DEW_HEAD "out vec3 f_col;\n"
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n"
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n"
"void main() {\n"
"  const int corner[15] = int[15](0,1,2, 1,3,2, 2,3,4, 3,5,4, 4,5,6);\n"
"#ifdef DEW\n  int c = 6; uint blade = 0u;\n#else\n"
"  int c = corner[gl_VertexID % 15]; uint blade = uint(gl_VertexID / 15);\n#endif\n"
"  float t = float(c / 2) / 3.0, side = c == 6 ? 0.0 : float(c & 1) * 2.0 - 1.0;\n"
"  uint seed = floatBitsToUint(root.x) * 31u + floatBitsToUint(root.z) * 17u + blade * 0x9E3779B9u;\n"
"  vec4 a = rnd(seed), b = rnd(seed + 77u);\n"
"  vec2 off = (a.xy - 0.5) * 60.0;\n"
"  vec3 p = root.xyz + vec3(off.x, dot(off, slope), off.y);\n"
"  float len = u_look.y * root.w * (0.70 + 0.60 * a.z), spot = u_bowl.z > 0.5 ? smoothstep(70.0, 170.0, distance(p.xz, u_bowl.xy) + 26.0 * (a.w - 0.5)) : 1.0; len *= spot;\n"
/* the way the blades lie turns slowly over the meadow; a gust bends them over, its way */
"  float ang = 0.7 + 0.8 * sin(p.x * 0.0017 + 1.1 * sin(p.z * 0.0013)) + (a.w - 0.5) * 1.6;\n"
"  vec2 dir = vec2(cos(ang), sin(ang));\n"
"  float gust = wind_at(p.xz), rest = u_look.w * (0.55 + 0.9 * b.x), beat = u_wind.w * (3.6 + 1.6 * b.w) + b.y * 6.28;\n"
"  vec2 l = dir * rest / (1.0 + 0.6 * gust) + (u_wind.xy + 0.35 * dir) * gust * (0.90 + 0.55 * b.z);\n"
"  l += (u_wind.xy * sin(beat) + vec2(-u_wind.y, u_wind.x) * 0.6 * sin(beat * 1.37 + 1.0)) * 0.16 * gust;\n"
"  float lean = length(l) + 1e-4; dir = l / lean;\n"
/* blades that would point at the eye stand straighter: end on they are only dots */
"  vec2 eye = normalize(-vec2(u_r[0][2], u_r[2][2])); lean *= 1.0 - 0.75 * smoothstep(-0.1, 0.8, dot(dir, eye));\n"
/* a blade keeps its length: it bends into an arc */
"  float arc = 2.1 * tanh(lean * 0.95) + 1e-3;\n"
"  p.xz += dir * (len * (1.0 - cos(arc * t)) / arc); p.y -= len * sin(arc * t) / arc;\n"
/* the flat side is turned to the eye, more or less */
"  vec3 right = vec3(u_r[0][0], 0.0, u_r[2][0]); right = normalize(right + vec3(right.z, 0.0, -right.x) * (b.z - 0.5) * 1.4);\n"
"  float wide = u_look.z * (0.75 + 0.5 * b.w) * mix(0.6, 1.0, root.w) * (c >= 4 ? 0.62 : c >= 2 ? 1.0 : 0.85) * 0.5 * min(spot * 3.0, 1.0);\n"
"  p += right * side * wide;\n"
"  vec3 v = u_r * p + u_t;\n"
"  vec2 s = u_p.xy * v.z + v.xy * u_p.z;\n"
"  gl_Position = vec4(s / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  vec3 g = ground.rgb;\n"
"  vec3 q = u_r * (root.xyz + vec3(off.x, dot(off, slope), off.y)) + u_t; vec2 foot = u_p.xy + q.xy * u_p.z / q.z; float dark = 0.0;\n"
"  for (int i = 0; i < u_shadows; i++) dark = max(dark, 1.0 - smoothstep(0.55, 1.0, length((foot - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  float hid = u_sunk.x > 0.5 ? max(sun_shadow(root.xyz + vec3(off.x, -14.0, off.y), vec3(0.0), a.w * 6.283, 5), sun_cards(root.xyz + vec3(off.x, -6.0, off.y), a.w * 6.283, 5)) : 0.45;\n"
"  g *= (1.0 - 0.5 * dark) * (u_sunk.x > 0.5 ? mix(u_lit, u_dark, hid) : mix(vec3(1.0), vec3(0.58, 0.61, 0.70), tree_shadow(root.xyz)));\n"
"  vec3 low = g * mix(vec3(0.95), vec3(0.62, 0.70, 0.60), smoothstep(0.35, 0.9, root.w)), tip = g * vec3(1.42, 1.26, 1.05) + vec3(0.07, 0.06, 0.0);\n"
"  f_col = mix(low, tip, smoothstep(0.0, 1.0, t * 0.92 + 0.04)) * (0.95 + 0.10 * b.y) * (0.93 + 0.50 * smoothstep(0.05, 1.3, gust) * (0.25 + 0.75 * t));\n"
/* wet: deeper green, and the light catches some of the bent tips */
"  f_col = f_col * mix(vec3(1.0), vec3(0.80, 0.90, 0.86), u_wet) + u_wet * vec3(0.20, 0.23, 0.24) * t * t * smoothstep(0.62, 1.0, b.z) * (0.5 + 0.5 * sin(beat * 0.9 + b.x * 6.28));\n"
/* frost: the tips are the whitest */
"  if (u_frost.y > 0.0) { float ice = frost_left(root.xz + off, hid) * (0.30 + 0.62 * t) * (0.72 + 0.28 * b.w); f_col = mix(f_col, frost_light(hid) * (0.90 + 0.14 * b.y) + 0.30 * step(0.965, a.z) * t * (1.0 - hid) * (0.5 + 0.5 * sin(u_frost.w * 1.7 + b.x * 40.0)), min(ice, 0.95)); }\n"
/* dew: a silver sheen, where nobody has walked yet */
"  if (u_dew.y > 0.0 && texture(u_knock, (root.xz - u_area.xy) * u_area.zw).r <= 0.0) { float there_ = u_dew.y * smoothstep(0.0, 0.35, 0.25 + 0.75 * b.y - u_dew.x * (1.0 - 0.5 * hid)); f_col = mix(f_col, vec3(dot(f_col, vec3(0.333))) * vec3(1.02, 1.16, 1.14) + 0.10, 0.28 * there_ * t); }\n"
DEW_VS
"}\n";
static const char *FS = "#version 450 core\nin vec3 f_col; out vec4 o; void main() { o = vec4(min(f_col, vec3(1.0)), 0.0); }\n";

static GLuint dew;
static int init(void) {
    static int done;
    if (done) return done > 0;
    done = -1;
    prog = glr_program(VS, FS, "grass");
    if (!prog) return 0;
    { static const char head[] = "#version 450 core\n#define DEW\n"; size_t n = strlen(VS); char *own = malloc(n + sizeof head); if (own) { strcpy(own, head); strcat(own, strchr(VS, '\n') + 1); dew = glr_program(own, DEW_FS, "dew"); free(own); } }
    u_r = gl.GetUniformLocation(prog, "u_r"); u_t = gl.GetUniformLocation(prog, "u_t"); u_p = gl.GetUniformLocation(prog, "u_p");
    gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao);
    u_look = gl.GetUniformLocation(prog, "u_look"); u_shadow = gl.GetUniformLocation(prog, "u_shadow"); u_shadows = gl.GetUniformLocation(prog, "u_shadows");
    gl.GenBuffers(1, &nbo); gl.BindBuffer(GL_ARRAY_BUFFER, nbo);
    gl.VertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(clump_t), (void *)offsetof(clump_t, x));
    gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(clump_t), (void *)offsetof(clump_t, dx));
    gl.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(clump_t), (void *)offsetof(clump_t, col));
    { int i; for (i = 0; i < 3; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribDivisor(i, 1); } }
    done = 1;
    return 1;
}

u32 grass_drawn, grass_tris;
/* the scene's camera for our shaders */
static void see(const gte_camera_t *c, view_t *vw) {
    const float *a = vw->m; float det; int i, k;
    for (i = 0; i < 9; i++) vw->m[i] = c->r[i / 3][i % 3];
    for (i = 0; i < 3; i++) vw->t[i] = c->t[i];
    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) { int p = (i + 1) % 3, q = (i + 2) % 3, r_ = (k + 1) % 3, w_ = (k + 2) % 3; vw->back[i * 3 + k] = a[p * 3 + r_] * a[q * 3 + w_] - a[p * 3 + w_] * a[q * 3 + r_]; }
    det = a[0] * vw->back[0] + a[1] * vw->back[1] + a[2] * vw->back[2]; if (fabsf(det) < 1e-6f) det = 1;
    for (i = 0; i < 9; i++) vw->back[i] /= det;
    vw->ox = c->ofx + gpu.ofs_x + glr_margin; vw->oy = c->ofy + gpu.ofs_y; vw->h = c->h; vw->x1 = 0; vw->y1 = gpu.clip_y1; vw->x2 = 320 + 2 * glr_margin; vw->y2 = gpu.clip_y2 + 1; vw->s = gpu_scale;
}
/* thin blades need smooth edges: four samples in each pixel */
static void samples(int w, int h) {
    static int msw, msh; if (w == msw && h == msh) return;
    if (!ms_fbo) gl.GenFramebuffers(1, &ms_fbo);
    if (ms_col) { gl.DeleteTextures(1, &ms_col); gl.DeleteTextures(1, &ms_dep); }
    gl.GenTextures(1, &ms_col); gl.BindTexture(GL_TEXTURE_2D_MULTISAMPLE, ms_col); gl.TexStorage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, 4, GL_RGBA8, w, h, 1);
    gl.GenTextures(1, &ms_dep); gl.BindTexture(GL_TEXTURE_2D_MULTISAMPLE, ms_dep); gl.TexStorage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, 4, GL_DEPTH_COMPONENT32F, w, h, 1);
    gl.BindFramebuffer(GL_FRAMEBUFFER, ms_fbo);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, ms_col, 0);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE, ms_dep, 0);
    msw = w; msh = h;
}
/* what he carries indoors, and what is left of it when he drops it: drawn before the light of the room falls on it */
static void in_hands(const view_t *v) {
    GLuint f = glr_shown_fbo(); int S = v->s, w = (v->x2 - v->x1) * S, h = (v->y2 - v->y1) * S, x = v->x1 * S, y = v->y1 * S, steams = steam_ready(), dish = dish_ready(), n = weeds_step(v) + stones_step(v) + apples_step(v) + wild_step(v) + catch_step(v) + steams + dish + (cat_inside() ? cat_step(v) : 0);
    if (!n || w <= 0 || h <= 0) return;
    samples(w, h); wind_step(); gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.DepthMask(1);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, f); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, ms_fbo); gl.BlitFramebuffer(x, y, x + w, y + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, ms_fbo); weeds_draw(v, 0, 0, 0); stones_draw(v, 0, 0, 0); apples_draw(v, 0, 0, 0); wild_draw(v, 0, 0, 0); catch_draw(v, 0, 0, 0); if (cat_inside()) cat_draw(v, 0); if (steams) steam_draw(v, ms_fbo, w, h); if (dish) dish_draw(v, ms_fbo, w, h, 0);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, ms_fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, f); gl.BlitFramebuffer(0, 0, w, h, x, y, x + w, y + h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, f); gl.DepthFunc(GL_ALWAYS);
}
static void lamp_inside(const view_t *v) { catch_lamp(v, glr_shown_fbo(), v->x1 * v->s, v->y1 * v->s, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s); }
static void draw_field(const gte_camera_t *c, int grass, int trees, int rain) {
    view_t vw; int sunny = sun_ready(), snow = snow_ready();
    float m[9]; int i, x1 = 0, y1 = gpu.clip_y1, x2 = 320 + 2 * glr_margin, y2 = gpu.clip_y2 + 1, S = gpu_scale;     /* the whole wide picture */
    float ox = c->ofx + gpu.ofs_x + glr_margin, oy = c->ofy + gpu.ofs_y;
    int w = (x2 - x1) * S, h = (y2 - y1) * S;
    if (w <= 0 || h <= 0) return;
    samples(w, h);
    gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_BLEND); gl.DepthMask(1);
    { GLuint f = glr_shown_fbo();
      for (i = 0; i < 9; i++) vw.m[i] = m[i] = c->r[i / 3][i % 3];
      for (i = 0; i < 3; i++) vw.t[i] = c->t[i];
      {   const float *a = vw.m; float det; int k;
          for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) { int p = (i + 1) % 3, q = (i + 2) % 3, r_ = (k + 1) % 3, w_ = (k + 2) % 3; vw.back[i * 3 + k] = a[p * 3 + r_] * a[q * 3 + w_] - a[p * 3 + w_] * a[q * 3 + r_]; }
          det = a[0] * vw.back[0] + a[1] * vw.back[1] + a[2] * vw.back[2]; if (fabsf(det) < 1e-6f) det = 1;
          for (i = 0; i < 9; i++) vw.back[i] /= det; }
      vw.ox = ox; vw.oy = oy; vw.h = c->h; vw.x1 = x1; vw.y1 = y1; vw.x2 = x2; vw.y2 = y2; vw.s = S;
      if (nature_ready()) nature_scene(&vw);
      if (water_sea()) water_heap(&vw, f);
      gl.BindFramebuffer(GL_READ_FRAMEBUFFER, f); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, ms_fbo);
      gl.BlitFramebuffer(x1 * S, y1 * S, x2 * S, y2 * S, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
      gl.BindFramebuffer(GL_FRAMEBUFFER, ms_fbo);
      if (sand_ready()) sand_draw(&vw, ms_fbo, w, h, sunny);
      if (soil_ready()) soil_draw(&vw, ms_fbo, w, h, sunny);
      if (mud_here()) mud_draw(&vw, ms_fbo, 0, 0, w, h, sunny);
      if (storm_ready()) storm_step(&vw);
      if (snow) { if (!sunny) { const float (*box)[4]; sun_things(&vw, &box); } snow_step(&vw); gl.BindFramebuffer(GL_FRAMEBUFFER, ms_fbo); }
      if (sunny) { if (trees) tree_swing(); sun_map(&vw, trees); gl.BindFramebuffer(GL_FRAMEBUFFER, ms_fbo); sun_shadows(&vw); }
      else if (trees) tree_shadows(&vw);
      if (rain) rain_wet(&vw);
      if (snow) snow_draw(&vw, sunny, trees);
      if (grass && dew_ready() && !rain) dew_walk();
      for (int pass = 0; grass && pass < 2; pass++) {     /* the blades, then the drops on them */
      GLuint prog_ = prog, u_r_ = u_r, u_t_ = u_t, u_p_ = u_p, u_look_ = u_look, u_shadows_ = u_shadows, u_shadow_ = u_shadow;
      if (pass) { if (!dew || !dew_ready() || rain) break; prog_ = dew; u_r_ = gl.GetUniformLocation(dew, "u_r"); u_t_ = gl.GetUniformLocation(dew, "u_t"); u_p_ = gl.GetUniformLocation(dew, "u_p"); u_look_ = gl.GetUniformLocation(dew, "u_look"); u_shadow_ = gl.GetUniformLocation(dew, "u_shadow"); u_shadows_ = gl.GetUniformLocation(dew, "u_shadows"); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); gl.DepthMask(0); }
      gl.Viewport(-x1 * S, -y1 * S, 1024 * S, 512 * S);
      gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
      gl.UseProgram(prog_); gl.BindVertexArray(vao); dew_uniforms(prog_, &vw, sunny);
      if (sunny) sun_uniforms(prog_); else gl.Uniform4f(gl.GetUniformLocation(prog_, "u_sunk"), 0, 1, 1, 1);
      if (trees && !sunny) tree_shadow_uniforms(prog_); else gl.Uniform1i(gl.GetUniformLocation(prog_, "u_trees"), 0);
      gl.UniformMatrix3fv(u_r_, 1, 1, m); gl.Uniform3f(u_t_, c->t[0], c->t[1], c->t[2]); gl.Uniform3f(u_p_, ox, oy, c->h);
      gl.Uniform4f(u_look_, look[0], look[1], look[2], look[3]); gl.Uniform1i(u_shadows_, glr_nshadow); if (glr_nshadow) gl.Uniform4fv(u_shadow_, glr_nshadow, glr_shadow[0]);
      { float at[2]; int is = cat_bowl(at); gl.Uniform3f(gl.GetUniformLocation(prog_, "u_bowl"), at[0], at[1], is ? 1.0f : 0); }        /* the cat's bowl stands free */
      wind_uniforms(prog_); gl.Uniform1f(gl.GetUniformLocation(prog_, "u_wet"), rain ? 1.0f : fmaxf(wet_plants(), 0.6f * dew_plants())); frost_uniforms(prog_, sunny);
      for (i = 0; i < cur.ncell; i++) {
          const cell_t *q = &cur.cell[i];
          float v[3], pad; int k;
          for (k = 0; k < 3; k++) v[k] = c->r[k][0] * q->x + c->r[k][1] * q->y + c->r[k][2] * q->z + c->t[k];
          if (v[2] + q->r < c->h * 0.5f) continue;
          if (v[2] > q->r + 1) {       /* a square that is beside the picture is left out */
              float sx = ox + v[0] * c->h / v[2], sy = oy + v[1] * c->h / v[2];
              pad = q->r * c->h / (v[2] - q->r) * 1.2f + 4;
              if (sx + pad < x1 || sx - pad > x2 || sy + pad < y1 || sy - pad > y2) continue;
          }
          gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, pass ? 6 : 15 * (int)look[0], q->count, q->first); if (pass) continue;
          grass_drawn += q->count * (int)look[0]; grass_tris += q->count * (int)look[0] * 5;
      }
      if (pass) { gl.Disable(GL_BLEND); gl.DepthMask(1); }
      }
      int house = RD16(AREA_PLACE) == 6;        /* the greenhouse: there he can harvest */
      {   /* those who walk and fly: first only their shadows, on the ground and the blades; what stands on the ground comes over them */
          int w_ = wings_ready(), g_ = gulls_ready(), s_ = swallows_ready(), c_ = critters_ready(), k_ = cat_ready();
          if (w_) { if (trees && !sunny) tree_swing(); wings_step(&vw); } if (g_) gulls_step(&vw); if (s_) swallows_step(&vw); if (c_) critters_step(&vw); if (k_) cat_step(&vw);
          wings_shade = 1; if (w_) wings_draw(&vw, sunny, trees); if (g_) gulls_draw(&vw, sunny); if (s_) swallows_draw(&vw, sunny); if (c_) critters_draw(&vw, sunny); if (k_) cat_draw(&vw, sunny); wings_shade = 2;
          gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
      }
      if (weeds_ready() || house) { if (!sunny) weeds_step(&vw); weeds_draw(&vw, sunny, trees, rain); }
      if (crops_ready()) { if (!sunny) crops_step(&vw); crops_draw(&vw, sunny, trees, rain); }
      if (stones_ready() || house) { if (!sunny) stones_step(&vw); stones_draw(&vw, sunny, trees, rain); }
      if (apples_ready() || house) { if (!sunny) apples_step(&vw); apples_draw(&vw, sunny, trees, rain); }
      if ((port_wild || port_crops) && (outdoors() || house)) { if (!sunny) wild_step(&vw); wild_draw(&vw, sunny, trees, rain); }
      if (port_catch && (outdoors() || house)) { if (!sunny) catch_step(&vw); catch_draw(&vw, sunny, trees, rain); }
      if (flowers_ready()) flowers_draw(&vw, sunny, trees, rain);
      if (after_ready()) { if (!sunny) after_step(&vw); after_draw(&vw, sunny, trees, rain); }
      if (leaves_ready()) leaves_draw(&vw, sunny, trees, rain);
      if (frost_ready()) frost_draw(&vw, ms_fbo, w, h, sunny);
      if (wings_ready()) wings_draw(&vw, sunny, trees);
      if (gulls_ready()) gulls_draw(&vw, sunny);
      if (swallows_ready()) swallows_draw(&vw, sunny);
      if (lilies_ready()) { if (!sunny) lilies_step(&vw); lilies_draw(&vw, sunny, rain); }
      if (critters_ready()) critters_draw(&vw, sunny);
      if (cat_ready()) cat_draw(&vw, sunny);
      wings_shade = 0;
      if (trees) tree_draw(&vw);
      if (snow) { shed_step(); shed_draw(&vw, sunny); }
      if (jump_ready()) { jump_step(&vw); jump_draw(&vw, sunny); }
      if (water_ready()) water_draw(&vw, ms_fbo, w, h, sunny, trees);
      if (jump_ready()) jump_over(&vw, sunny);
      if (port_mill && on_farm()) { mill_step(); mill_draw(&vw, ms_fbo, w, h, sunny); }
      if (critters_ready()) critters_over(&vw, sunny);
      if (wet_ready()) wet_draw(&vw, ms_fbo, w, h, sunny);
      if (rain || wet_ready()) pools_draw(&vw, ms_fbo, w, h);
      if (storm_ready() && rain) storm_draw(&vw, ms_fbo);
      if (rainbow_ready()) rainbow_draw(&vw, ms_fbo, w, h);
      if (seeds_ready()) seeds_draw(&vw, sunny, trees, rain);
      if (smoke_ready()) smoke_draw(&vw, ms_fbo, w, h, sunny);
      if (hotspring_ready()) hotspring_draw(&vw, ms_fbo, w, h, sunny);
      if (breath_ready()) breath_draw(&vw, ms_fbo, w, h, sunny);
      if (dish_ready()) dish_draw(&vw, ms_fbo, w, h, sunny);
      if (fog_ready()) fog_draw(&vw, ms_fbo);
      if (rain) rain_draw(&vw);
      if (wet_ready() || thaw_drip() > 0) wet_drips(&vw);
      if (blizzard_ready()) blizzard_draw(&vw, ms_fbo); else if (snow) snow_fall(&vw);
      gl.BindFramebuffer(GL_READ_FRAMEBUFFER, ms_fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, f);
      gl.BlitFramebuffer(0, 0, w, h, x1 * S, y1 * S, x2 * S, y2 * S, GL_COLOR_BUFFER_BIT, GL_NEAREST);
      if (lights_ready()) lights_scene(&vw, ms_fbo, f, w, h);
      if (fireflies_ready()) fireflies_scene(&vw, ms_fbo, w, h);
      if (fireworks_ready()) fireworks_scene(&vw, ms_fbo, w, h);
      if (nightsky_ready()) nightsky_scene(&vw, ms_fbo, w, h);
      if (shooting_ready()) shooting_scene(&vw, ms_fbo, w, h);
      if (sunny) moon_light(&vw, f);
      if (glass_ready()) glass_dim(&vw, f);
      catch_lamp(&vw, ms_fbo, 0, 0, w, h);
    }
    gl.DepthFunc(GL_ALWAYS);
}

void grass_draw(void) {
    extern int gpu_skip;
    static int log_on = -1;
    int i, n = nshown, grass, trees, rain, sunny, flowers, snow, water, wings, weeds, fog = fog_ready(), lights = lights_ready(), flies = fireflies_ready(), nature = nature_ready(), smokes = port_smoke && outdoors(), bows = rainbow_ready() || fireworks_on(), room = rooms_ready(), inside, hot = dish_ready();
    inside = in_play() && !outdoors() && RD16(AREA_PLACE) != 6 && (vblank_count - glr_held_last < 90 || steam_ready() || hot || cat_inside());
    shown_t mid[4]; const shown_t *seen_ = shown; if (smooth_mid) { for (i = 0; i < n; i++) { mid[i] = shown[i]; if (mid[i].have_cam) smooth_camera(&mid[i].cam); } seen_ = mid; } else nshown = 0;       /* the picture between: the game's own still needs them */
    lights_begin(); fireflies_begin(); fireworks_begin(); nightsky_begin(); shooting_begin(); catch_lamp_begin();
    steps_begin(); if (gpu_gl) for (i = 0; i < n; i++) if (shown[i].have_cam) steps_area(shown[i].tmd);
    if (!gpu_gl) return;
    if (n && !outdoors()) indoors_step();
    grass = port_grass && (port_grass > 1 || outdoors()); trees = tree_ready(); rain = rain_ready(); sunny = sun_ready(); flowers = port_flowers && outdoors(); snow = snow_ready(); water = port_water && outdoors(); wings = (port_butterflies || port_birds) && outdoors() || gulls_ready() || critters_ready() || swallows_ready() || after_ready(); weeds = soil_ready() || breath_ready() || hot || (port_weeds || port_stones || port_wood || port_crops || port_apples) && on_farm(); if (port_water && cave_here() && (RD32(AREA_MAP) == 220 || RD32(AREA_MAP) == 244)) water = 1;
    if (n && !gpu_skip && outdoors() && shown[0].have_cam) { glr_flush(); glr_close_gaps(gpu.clip_y1, gpu.clip_y2 + 1); }
    if (!grass && !trees && !rain && !sunny && !flowers && !snow && !water && !wings && !weeds && !fog && !crops_ready() && !lights && !flies && !nature && !bows && !room && !inside && !mud_here() && !port_frost && !port_dew) return;
    fog_step(); wind_step(); rainbow_step(); dew_step(); frost_step(); wet_step();
    if (log_on < 0 && getenv("HMBTN_GRASSTEST")) sscanf(getenv("HMBTN_GRASSTEST"), "%f,%f,%f,%f", &look[0], &look[1], &look[2], &look[3]);
    if (log_on < 0) log_on = getenv("HMBTN_GRASSLOG") != 0;
    for (i = 0; i < n; i++) {
        const shown_t *s = &seen_[i]; u32 sum; int k, same;
        if (!s->have_cam || gpu_skip) continue;
        if (!outdoors() && RD16(AREA_PLACE) != 6 && mud_here()) { view_t vw; see(&s->cam, &vw); glr_flush(); mud_draw(&vw, glr_shown_fbo(), vw.x1 * vw.s, vw.y1 * vw.s, (vw.x2 - vw.x1) * vw.s, (vw.y2 - vw.y1) * vw.s, 0); gl.DepthFunc(GL_ALWAYS); if (!room && !inside && !water) continue; }
        if (inside) { view_t vw; see(&s->cam, &vw); glr_flush(); in_hands(&vw); if (!room) lamp_inside(&vw); if (!room && !water) continue; }
        if (room) { view_t vw; see(&s->cam, &vw); glr_flush(); rooms_draw(s->tmd, checksum(s->tmd), &vw); if (inside) lamp_inside(&vw); if (!water) continue; }
        tree_area(s->tmd);        /* the place is only known since the model was drawn: before snow is laid on it, the old trees must be out */
        if (sunny || lights) sun_area(s->tmd, checksum(s->tmd) + tree_out());
        if (lights) lights_area(s->tmd, checksum(s->tmd));
        if (!grass && !rain && !sunny && !flowers && !snow && !water && !wings && !weeds && !fog && !lights && !flies && !nature && !smokes && !bows) { glr_flush(); draw_field(&s->cam, 0, trees, 0); continue; }
        sum = checksum(s->tmd) + tree_out();
        same = cur.tmd == s->tmd && cur.sum == sum;
        for (k = 0; same && k < cur.probes; k++) same = vram[cur.probe_at[k]] == cur.probe[k];
        if (!same) {
            Uint64 t0 = SDL_GetPerformanceCounter();
            build(s->tmd); cur.sum = sum; seen_land.map = RD32(AREA_MAP);
            { static int put; int x, z, y; const char *at = getenv("HMBTN_AT");     /* tests: no height given, so he stands on what is there */
              if (at && !put && sscanf(at, "%d,%d,%d", &x, &z, &y) == 2) { put = 1; for (y = -3600; y < 1300 && land_height((float)x, (float)z, (float)y) == (float)y; y += 100) {} WR32(0x80071B04, (u32)(s32)land_height((float)x, (float)z, (float)y)); rt_log("tests: he stands at height %d\n", (s32)RD32(0x80071B04)); } }
            rt_log("grass: place %d.%d, planted in %.1f ms\n", RD16(PLACE_ID - 2), RD16(PLACE_ID), (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
            if (cur.nclump && init()) { gl.BindBuffer(GL_ARRAY_BUFFER, nbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(clump_t) * cur.nclump, clumps, GL_STATIC_DRAW); }
        }
        if (swallows_ready()) swallows_area(s->tmd, sum);
        if (wet_ready() || thaw_drip() > 0) wet_area(s->tmd, sum);
        int blades = cur.nclump && init();
        if (!blades && !trees && !rain && !sunny && !flowers && !snow && !water && !wings && !weeds && !fog && !lights && !flies && !nature && !smokes && !bows) continue;
        grass_drawn = grass_tris = 0;
        glr_flush();
        {       /* HMBTN_GRASSLOG: how long the card needs */
            static GLuint tq; static int c; GLuint64 ns = 0;
            if (log_on && !tq) gl.GenQueries(1, &tq);
            if (log_on) gl.BeginQuery(GL_TIME_ELAPSED, tq);
            draw_field(&s->cam, blades ? grass : 0, trees, rain);
            if (log_on) { gl.EndQuery(GL_TIME_ELAPSED); if (c++ % 50 == 0) { gl.GetQueryObjectui64v(tq, GL_QUERY_RESULT, &ns); rt_log("grass: %u blades, %u triangles, %.2f ms on the card, %d shadows\n", grass_drawn, grass_tris, ns / 1e6, glr_nshadow); } }
        }
    }
}
