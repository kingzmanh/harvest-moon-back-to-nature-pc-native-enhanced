/* Snow that falls off the trees. The branches carry it until a gust moves them or the sun makes it heavy.
 * Then a whole slab comes loose, slides down over the branches and tips over their edge; on its way it breaks
 * on the branches below, takes more along from them, and lands with a dull thump in a cloud of powder that the
 * wind carries off. Where it lay the tree is bare, and under it lies a heap, until new snow covers both: every
 * tree has its own snow, for the whole winter. What has come down does not come back by itself, a branch without
 * snow has nothing to drop, and in a dry spell the trees get barer from day to day. It is kept with every save
 * (memcards/tree_snow.dat, known by the save's contents). Every tree of the area does this in its own time, wherever he is: more often in wind, more often
 * around noon on a sunny day. Who walks right up against a trunk may get it on his head. */
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include "amount.h"
#include <stdlib.h>
#include <string.h>
#include "shed.h"
#include "mirror.h"
#include "link.h"
#include "snow.h"
#include "wind.h"
#include "sun.h"
#include "wings.h"

int port_shed = 1;
#define WEATHER 0x8007AD00u
#define SEASON  0x80070CF2u
#define HOUR    0x80070CF8u
#define MINUTE  0x80070CFAu
#define HERO    0x80071B00u
#define MOST 3600
#define SLABS 10
#define LUMPS 44
#define TREES 128
#define SPOTS TREE_BARE                     /* places on one tree where its snow can come off; then it has lost enough */
#define PULL 2700.0f
extern float land_height(float x, float z, float y); extern float spu_master(void);
typedef struct { float x, y, z, vx, vy, vz, size, age, life, soft, seed, floor, hit; int tree, hits; float f[3], e[3], ang, spin; } bit_t;      /* soft: 0 a lump .. 1 powder; tree: whose branches it can hit; hit: how high it was then; f, e: the way a lump lies, spin: how it tumbles */
static bit_t bits[MOST]; static int nbit;
typedef struct { float a[3], b[3], r, bare, grown, speed; } spot_t;          /* in tree heights from its foot; bare: 1 all snow gone .. 0 white again; grown: how much of the way from a to b is uncovered */
#define PLACES 20
typedef struct { u32 map, seen; int dry; spot_t spot[TREES][SPOTS]; int nspot[TREES]; float heap[2000][5]; int nheap; } place_t;     /* what has come down in an area since it last snowed; dry: the days without snow that are already in it */
static void all_white(void); static place_t places[PLACES], *here; static int dry; static u32 dawn;        /* dry: days since the last snowfall; dawn: when this day began */
static struct { int on, tree, n, gone, spot, more; float a[3], b[3], dir[3], side[2], out[2], len, s, v, low; float off[LUMPS][3], size[LUMPS], seed[LUMPS]; u8 left[LUMPS]; } slab[SLABS];
static void lay(bit_t *b, const float *f, float sx, float sz, float spin) { if (!b) return; memcpy(b->f, f, 12); b->e[0] = sx; b->e[1] = 0; b->e[2] = sz; b->ang = 0; b->spin = spin; }
static struct { float vol, l, r, t; } thump[4]; static int turn;
static float facing = -1.57f;               /* the side of the trees that is seen: the camera never turns */
static u32 dice = 0x2F6E2B1u;
static float rnd(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return (dice & 0xFFFFFF) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

static bit_t *put(float x, float y, float z, float vx, float vy, float vz, float size, float life, float soft, float floor_) {
    if (nbit == MOST) return 0; bits[nbit] = (bit_t){ x, y, z, vx, vy, vz, size, 0, life, soft, rnd(), floor_, 0, -1, 0, { 1, 0, 0 }, { 0, 0, 1 }, 0, 0 }; return &bits[nbit++];
}
static void puff(float x, float y, float z, float size, int n, float up) {      /* powder that is thrown to the sides */
    while (n-- > 0) { float a = among(0, 6.2832f), s = size * among(0.5f, 2.6f); put(x + cosf(a) * size * 0.4f, y - among(0, 14), z + sinf(a) * size * 0.4f, cosf(a) * s, -up * among(0.3f, 1), sinf(a) * s, size * among(0.5f, 1.25f), among(0.8f, 2.1f), 1, y); }
}
static void heard(float x, float z, float loud) {
    float dx = x - (float)(s32)RD32(HERO), dz = z - (float)(s32)RD32(HERO + 8), d = hypotf(dx, dz), p = 0.7f * dx / (d + 500); if (d > 6500) return;
    turn = (turn + 1) & 3; thump[turn].vol = loud / (1 + d * d / (1500.0f * 1500.0f)); thump[turn].l = sqrtf(1 - p); thump[turn].r = sqrtf(1 + p); thump[turn].t = 0;
}
/* ------------------------------------------------------------ the trees: how far their branches reach at a height, both in tree heights */
static int pointed(int kind) { return kind == 1 || kind == 3 || kind == 6; }
static float reach(int tree, int kind, const float *q, float h, float ang) {
    (void)q; if (!pointed(kind)) return h < 0.40f ? 0 : tree_reach(tree, h, ang);         /* every crown is another shape: as its leaves are */
    return h < 0.14f || h > 0.97f ? 0 : tree_reach(tree, h, ang) * 1.04f;
}
static float top_of(int tree, int kind) { float h = 1.12f; if (pointed(kind)) return 1; while (h > 0.7f && tree_reach(tree, h, 0) + tree_reach(tree, h, 3.14f) + tree_reach(tree, h, facing) + tree_reach(tree, h, -facing) < 0.4f) h -= 0.02f; return h; }
static int nosnow(int tree, nosnow_t *q) {
    int i, k, n = 0; if (!here || tree >= TREES || !port_shed) return 0;
    for (i = 0; i < here->nspot[tree] && n < TREE_BARE; i++) { const spot_t *s = &here->spot[tree][i]; float g = s->grown; if (s->bare < 0.02f || g <= 0) continue; for (k = 0; k < 3; k++) { q[n].a[k] = s->a[k]; q[n].b[k] = s->a[k] + (s->b[k] - s->a[k]) * g; } q[n].a[3] = s->r * fminf(0.4f + 1.5f * g, 1); q[n++].b[3] = s->bare; }
    return n;
}
/* is that place on the tree bare already? 0 no .. 1 yes; p in tree heights from its foot */
static float covered(int tree, const float *p, int not) {
    float most = 0; int i, k; for (i = 0; i < here->nspot[tree]; i++) if (i != not) { const spot_t *s = &here->spot[tree][i]; float l[3], g[3], ll = 1e-6f, t = 0, d = 0; for (k = 0; k < 3; k++) { l[k] = s->b[k] - s->a[k]; g[k] = p[k] - s->a[k]; ll += l[k] * l[k]; t += l[k] * g[k]; } t /= ll; t = t < 0 ? 0 : t > 1 ? 1 : t; for (k = 0; k < 3; k++) { float e = g[k] - t * l[k]; d += e * e; } if (d < 0.8f * s->r * s->r) most = fmaxf(most, s->bare); }
    return most;
}
static float left_on(int tree, const float *q, int kind) {      /* how much of its snow a tree still has, on the side that is seen */
    int i, n = 0; float top = top_of(tree, kind); for (i = 0; i < 30; i++) { float h = (pointed(kind) ? 0.22f : 0.52f) + (pointed(kind) ? 0.55f : top - 0.08f - 0.52f) * ((i % 5) + 0.5f) / 5, a = facing + (i % 5 > 2 && !pointed(kind) ? 3.0f : 1.3f) * (((i / 5) + 0.5f) / 3 - 1), r = reach(tree, kind, q, h, a) * (pointed(kind) ? 0.8f : 0.96f), p[3] = { cosf(a) * r, h, sinf(a) * r }; n += covered(tree, p, -1) < 0.5f; }
    return n / 30.0f;
}
static spot_t *spot(int tree) { spot_t *s; if (here->nspot[tree] == SPOTS) return 0; s = &here->spot[tree][here->nspot[tree]++]; memset(s, 0, sizeof *s); s->bare = 1; return s; }
static spot_t *choose(int tree, const float *q, int kind, float much, float towards) {      /* towards: the side it comes down on; above 9: any that is seen */
    int j, k; float a, up, ra, rb, h0, h1, r, top = top_of(tree, kind); spot_t *p; if (here->nspot[tree] >= SPOTS - 2) return 0;
    for (k = 0; k < 24; k++) {          /* where there still is some; first a clean place, then what is left between the bare ones */
        a = towards < 9 ? towards + among(-0.30f, 0.30f) * (1 + 0.25f * k) : facing + among(-1.45f, 1.45f) * (1 + 0.02f * k); h1 = among(pointed(kind) ? k < 6 ? 0.30f : 0.20f : 0.55f, (k < 6 ? 0.72f : 0.86f) * (pointed(kind) ? 1 : top + 0.04f)); up = among(0.10f, 0.16f); if (towards > 9 && !pointed(kind) && h1 > 0.72f * top) a = among(-3.14f, 3.14f);         /* the top is seen from all sides */ h0 = h1 + (pointed(kind) ? 0.75f * up : up); if (h0 > top - 0.03f && !pointed(kind)) h0 = top - 0.03f; r = (0.075f + 0.060f * much) * fminf(pointed(kind) ? 1 : 1.35f, (pointed(kind) ? 1.9f : 1.25f) * reach(tree, kind, q, h1, a) / 0.40f);
        rb = reach(tree, kind, q, h1, a); ra = pointed(kind) ? rb * 0.35f : reach(tree, kind, q, h0, a) * 0.82f; if (rb < 0.02f) continue;
        if (k < 12) { for (j = 0; j < here->nspot[tree]; j++) { const spot_t *o = &here->spot[tree][j]; if (hypotf(hypotf((o->a[0] + o->b[0]) / 2 - cosf(a) * (ra + rb) / 2, (o->a[2] + o->b[2]) / 2 - sinf(a) * (ra + rb) / 2), (o->a[1] + o->b[1]) / 2 - (h0 + h1) / 2) < (o->r + r) * 0.95f) break; } if (j < here->nspot[tree]) continue; }
        else { int white = 0; for (j = 0; j < 9; j++) { float t = (j / 3) * 0.5f, c = (j % 3 - 1) * 0.6f * r, m[3]; m[0] = cosf(a) * (ra + (rb - ra) * t) - sinf(a) * c; m[1] = h0 + (h1 - h0) * t; m[2] = sinf(a) * (ra + (rb - ra) * t) + cosf(a) * c; white += covered(tree, m, -1) < 0.5f; } if (white < (k < 18 ? 6 : 3)) continue; }
        break;
    }
    if (k == 24 || !(p = spot(tree))) return 0;
    p->a[0] = cosf(a) * ra; p->a[1] = h0; p->a[2] = sinf(a) * ra; p->b[0] = cosf(a) * rb; p->b[1] = h1; p->b[2] = sinf(a) * rb; p->r = r; p->speed = 0; return p;
}
static int begin(int tree, const float *q, int kind, float much, float towards) {
    int i, k, n; float a, s = q[3], sl[3], r; spot_t *p; for (i = 0; i < SLABS && slab[i].on; i++) {} if (i == SLABS || !(p = choose(tree, q, kind, much, towards))) return 0;
    a = atan2f(p->b[2], p->b[0]); r = p->r;
    memset(&slab[i], 0, sizeof slab[i]); slab[i].on = 1; slab[i].tree = tree; slab[i].spot = here->nspot[tree] - 1; slab[i].out[0] = cosf(a); slab[i].out[1] = sinf(a); slab[i].side[0] = -sinf(a); slab[i].side[1] = cosf(a); slab[i].more = 1 + (rnd() < 0.6f);
    for (k = 0; k < 3; k++) { slab[i].a[k] = k == 1 ? q[1] - p->a[1] * s : q[k] + p->a[k] * s; slab[i].b[k] = k == 1 ? q[1] - p->b[1] * s : q[k] + p->b[k] * s; sl[k] = slab[i].b[k] - slab[i].a[k]; }
    slab[i].len = sqrtf(sl[0] * sl[0] + sl[1] * sl[1] + sl[2] * sl[2]) + 1; for (k = 0; k < 3; k++) slab[i].dir[k] = sl[k] / slab[i].len;
    slab[i].low = land_height(slab[i].b[0], slab[i].b[2], q[1]); {   float c = 30 + 14 * much, R = r * s; int u, w;         /* a plate of pieces that lie side by side, and crumbs between them */
        for (n = 0, w = -5; w <= 5; w++) for (u = -5; u <= 5; u++) { float x = (u + (w & 1) * 0.5f + among(-0.22f, 0.22f)) * c * 1.75f, z = (w + among(-0.22f, 0.22f)) * c * 1.45f, d = hypotf(x / 0.85f, z) / R; if (d > among(0.82f, 1.05f) || n >= LUMPS - 10) continue; slab[i].off[n][0] = x; slab[i].off[n][1] = z; slab[i].off[n][2] = 30 + 10 * (1 - d * d) + among(-4, 4); slab[i].size[n] = c * among(0.85f, 1.18f); slab[i].seed[n++] = rnd(); }
        for (k = 0; k < 10; k++) { float e = rnd() * 6.2832f, d = sqrtf(rnd()) * R; slab[i].off[n][0] = cosf(e) * d * 0.9f; slab[i].off[n][1] = sinf(e) * d; slab[i].off[n][2] = among(26, 46); slab[i].size[n] = c * among(0.25f, 0.5f); slab[i].seed[n++] = rnd(); }
        for (u = k = 0; k < n; k++) { float m[3], x = slab[i].off[k][0], z = slab[i].off[k][1]; m[0] = p->a[0] + (slab[i].dir[0] * x + slab[i].side[0] * z) / s; m[1] = p->a[1] - slab[i].dir[1] * x / s; m[2] = p->a[2] + (slab[i].dir[2] * x + slab[i].side[1] * z) / s;      /* only what is there can fall */
            if (covered(tree, m, slab[i].spot) > 0.5f) continue; memcpy(slab[i].off[u], slab[i].off[k], sizeof slab[i].off[0]); slab[i].size[u] = slab[i].size[k]; slab[i].seed[u++] = slab[i].seed[k]; }
        slab[i].n = n = u; }
    if (!n) { slab[i].on = 0; here->nspot[tree]--; return 0; }
    { float at[3] = { slab[i].a[0], slab[i].a[1], slab[i].a[2] }; tree_rustle(at, 0.35f + 0.3f * much); }
    return 1;
}
/* two games: a slide is told with all that it depends on, so it is the same one there */
typedef struct { u32 dice; int tree, push, nspot; float much, towards; spot_t spot[SPOTS]; } slide_t; static int push;
static void push_on(int tree) { int j; for (j = 0; j < SLABS; j++) if (slab[j].on && slab[j].tree == tree && slab[j].s <= 0) slab[j].v = 90; }
static int begin_told(int tree, const float *q, int kind, float much, float towards) {
    slide_t t; int fell; if (!mirror_together()) return begin(tree, q, kind, much, towards);
    memset(&t, 0, sizeof t); t.dice = dice; t.tree = tree; t.push = push; t.nspot = here->nspot[tree]; t.much = much; t.towards = towards; memcpy(t.spot, here->spot[tree], sizeof t.spot);
    if ((fell = begin(tree, q, kind, much, towards))) mirror_tell(MR_SLIDE, &t, sizeof t); return fell;
}
void shed_hear(const void *p, u32 n) {
    slide_t t; float q[5]; int k; if (n != sizeof t || !here || !port_shed) return; memcpy(&t, p, n); guard_floats(&t.much, 8, 100); guard_floats(t.spot, sizeof t.spot, 1e4f); if (t.tree < 0 || t.tree >= TREES || t.nspot < 0 || t.nspot > SPOTS || (k = tree_info(t.tree, q)) < 0) return;
    dice = t.dice; here->nspot[t.tree] = t.nspot; memcpy(here->spot[t.tree], t.spot, sizeof t.spot); if (begin(t.tree, q, k, t.much, t.towards) && t.push) push_on(t.tree);
}
/* what has come down in the area before he came: {dry, trees, heaps}, each tree {which, how many places} and its places, the heaps */
static void tell_all(void) {
    static u8 b[12 + TREES * (8 + SPOTS * sizeof(spot_t)) + sizeof places[0].heap]; u32 at = 12; int i, h[3] = { here->dry, 0, here->nheap };
    for (i = 0; i < TREES; i++) if (here->nspot[i]) { int w[2] = { i, here->nspot[i] }; memcpy(b + at, w, 8); at += 8; memcpy(b + at, here->spot[i], sizeof(spot_t) * (u32)w[1]); at += (u32)sizeof(spot_t) * (u32)w[1]; h[1]++; }
    memcpy(b, h, 12); memcpy(b + at, here->heap, sizeof here->heap[0] * (u32)here->nheap); at += (u32)sizeof here->heap[0] * (u32)here->nheap; mirror_tell(MR_SNOW, b, at);
}
void shed_hear_all(const void *p_, u32 n) {
    const u8 *p = p_; int h[3], i, k; u32 at = 12; if (n < 12 || !here || !port_shed || !mirror_led()) return; memcpy(h, p, 12); memset(here->nspot, 0, sizeof here->nspot);
    for (i = 0; i < h[1]; i++) { int w[2]; if (at + 8 > n) return; memcpy(w, p + at, 8); at += 8; if (w[0] < 0 || w[0] >= TREES || w[1] < 0 || w[1] > SPOTS || at + sizeof(spot_t) * (u32)w[1] > n) return; here->nspot[w[0]] = w[1]; memcpy(here->spot[w[0]], p + at, sizeof(spot_t) * (u32)w[1]); guard_floats(here->spot[w[0]], (u32)sizeof(spot_t) * (u32)w[1], 1e4f); at += (u32)sizeof(spot_t) * (u32)w[1]; }
    for (i = 0; i < h[2] && at + 20 <= n; i++, at += 20) { float f[5]; memcpy(f, p + at, 20); guard_floats(f, 20, 1e5f); for (k = 0; k < here->nheap && (fabsf(here->heap[k][0] - f[0]) > 2 || fabsf(here->heap[k][1] - f[1]) > 2); k++) {} if (k < here->nheap || k >= 2000) continue; memcpy(here->heap[here->nheap++], f, 20); snow_heap(f[0], f[1], f[2], f[3], f[4]); }
    here->dry = h[0];
}
static void slide(int i, float dt) {
    int k; spot_t *p = &here->spot[slab[i].tree][slab[i].spot]; float hurry = slab[i].s < 24 ? 130 : 900;         /* first it only creeps */
    slab[i].v += hurry * dt; slab[i].s += slab[i].v * dt; p->grown = fmaxf(p->grown, fminf(slab[i].s / slab[i].len, 1));
    for (k = 0; k < slab[i].n; k++) if (!slab[i].left[k]) {
        float along = slab[i].s + slab[i].off[k][0], x, y, z; x = slab[i].a[0] + slab[i].dir[0] * along + slab[i].side[0] * slab[i].off[k][1]; z = slab[i].a[2] + slab[i].dir[2] * along + slab[i].side[1] * slab[i].off[k][1]; y = slab[i].a[1] + slab[i].dir[1] * along - slab[i].off[k][2];
        if (rnd() < dt * 1.6f * fminf(slab[i].v / 200, 1)) put(x, y, z, slab[i].dir[0] * slab[i].v * 0.5f + among(-30, 30), among(-40, 40), slab[i].dir[2] * slab[i].v * 0.5f + among(-30, 30), slab[i].size[k] * among(0.5f, 0.9f), among(0.8f, 1.9f), 1, slab[i].low);
        if (along < slab[i].len) continue;
        {   bit_t *b; float v = slab[i].v; slab[i].left[k] = 1; slab[i].gone++;      /* over the edge */
            if (slab[i].gone == 1) { float at[3] = { slab[i].b[0], slab[i].b[1], slab[i].b[2] }; tree_rustle(at, 0.9f); }       /* the branch springs up */
            b = put(x, y, z, slab[i].dir[0] * v * among(0.55f, 0.95f) + among(-34, 34), slab[i].dir[1] * v + among(-40, 60), slab[i].dir[2] * v * among(0.55f, 0.95f) + among(-34, 34), slab[i].size[k], 6, 0, slab[i].low); if (b) { b->seed = 0.02f + 0.96f * slab[i].seed[k]; b->tree = slab[i].tree; b->hit = b->y; lay(b, slab[i].dir, slab[i].side[0], slab[i].side[1], among(-3.2f, 3.2f)); } }
    }
    if (slab[i].gone == slab[i].n) { p->grown = 1; if (slab[i].s > slab[i].len * 1.5f + 400) slab[i].on = 0; }
}
static void branch(bit_t *b, const float *q, int kind) {       /* does it fall on the branches below? */
    float h = (q[1] - b->y) / q[3], dx = b->x - q[0], dz = b->z - q[2], d = hypotf(dx, dz), r = reach(b->tree, kind, q, h, atan2f(dz, dx)) * q[3]; int i, k;
    if (b->vy < 260 || b->hits > 2 || b->y - b->hit < 130 || d > r * 0.94f || d < 1) return;
    dx /= d; dz /= d; b->hit = b->y; b->hits++; tree_rustle(&b->x, 0.30f + 0.004f * b->size); b->vy *= among(0.25f, 0.5f); { float o = among(90, 230); b->vx = b->vx * 0.4f + dx * o + among(-60, 60); b->vz = b->vz * 0.4f + dz * o + among(-60, 60); }
    puff(b->x, b->y - 6, b->z, b->size * 0.8f, 2, 90); b->spin = among(-7, 7);
    if (b->size > 26) { bit_t c = *b; b->size *= 0.78f; if (nbit < MOST) { c.size *= among(0.45f, 0.62f); c.vx += among(-90, 90); c.vz += among(-90, 90); c.vy *= among(0.5f, 1.1f); c.seed = 0.02f + 0.96f * rnd(); c.spin = among(-9, 9); bits[nbit++] = c; for (k = 0; k < 2 && nbit < MOST; k++) { c.size = among(5, 12); c.vx += among(-80, 80); c.vz += among(-80, 80); c.vy *= among(0.4f, 1); c.seed = 0.02f + 0.96f * rnd(); c.hits = 3; bits[nbit++] = c; } } }        /* it breaks */
    for (i = 0; i < SLABS; i++) if (slab[i].on && slab[i].tree == b->tree && slab[i].more > 0) {       /* and what lies there comes along */
        spot_t *p; float w = among(0.045f, 0.075f), up = 0.055f, m[3] = { dx * (r / q[3] - 0.04f), h, dz * (r / q[3] - 0.04f) }; slab[i].more--; if (covered(b->tree, m, -1) > 0.4f || !(p = spot(b->tree))) break;
        p->b[0] = dx * r / q[3]; p->b[1] = h - 0.02f; p->b[2] = dz * r / q[3]; p->a[0] = dx * (r / q[3] - 0.09f); p->a[1] = h + up; p->a[2] = dz * (r / q[3] - 0.09f); p->r = w; p->speed = 3.2f; p->grown = 0.05f;
        for (k = 0; k < 6; k++) { float e = among(-1, 1) * w * q[3]; bit_t *c = put(b->x - dz * e, b->y - among(0, 30), b->z + dx * e, dx * among(60, 190), among(0, 160), dz * among(60, 190), among(18, 38), 6, 0, b->floor); if (c) { c->seed = 0.02f + 0.96f * rnd(); c->tree = b->tree; c->hit = c->y; c->hits = 1; c->ang = rnd() * 6; c->spin = among(-6, 6); } }
        break;
    }
}
/* a jolt also shakes some down between the branches, right on him */
static void shower(int tree, const float *q, int kind, float hx, float hz, int n) {
    float d = hypotf(hx - q[0], hz - q[2]) + 1, r = reach(tree, kind, q, pointed(kind) ? 0.2f : 0.5f, atan2f(hz - q[2], hx - q[0])) * q[3]; if (d > r + 90) return; if (d > r) { hx = q[0] + (hx - q[0]) * r / d; hz = q[2] + (hz - q[2]) * r / d; }
    while (n-- > 0) { float a = among(0, 6.2832f), e = 150 * sqrtf(rnd()), h = pointed(kind) ? among(0.22f, 0.40f) : among(0.42f, 0.66f); bit_t *b = put(hx + cosf(a) * e, q[1] - h * q[3], hz + sinf(a) * e, among(-30, 30), among(0, 60), among(-30, 30), among(13, 32), 6, 0, q[1]); if (b) { b->seed = 0.02f + 0.96f * rnd(); b->tree = tree; b->hit = b->y; b->hits = 3; b->ang = rnd() * 6; b->spin = among(-5, 5); } }
}
/* he shakes a tree: walks against it for a moment, once until he has gone away again, or strikes it with the axe or the hammer. Which tree, or -1 */
static int him_at(int *hit) {
    static float ox, oz, dx = -1, dz, done_x = 1e9f, done_z; static int still, swing; static u32 last; float x = (float)(s32)RD32(HERO), z = (float)(s32)RD32(HERO + 8), d = hypotf(x - ox, z - oz), q[5], best = 1e9f; int i, k, does = (int)RD32(0x80071A00u + 108), face = RD8(HERO + 356), tool = RD16(0x80071A84), found = -1, now = 0; int turns = (int)(vblank_count - last); last = vblank_count;
    static const float way[4][2] = { { 1, 0 }, { 0, -1 }, { -1, 0 }, { 0, 1 } };
    if (d > 0.5f && d < 400) { dx = (x - ox) / d; dz = (z - oz) / d; } else if (does == 0 && face < 4) { dx = way[face][0]; dz = way[face][1]; }
    still = does == 0 && d < 0.5f ? still + (turns > 0 && turns < 30 ? turns : 0) : 0; ox = x; oz = z; if (hypotf(x - done_x, z - done_z) > 500) done_x = 1e9f;
    k = (does & 0x20000000) && tool >= 11 && tool <= 20; if (k) { swing += turns > 0 && turns < 30 ? turns : 0; if (RD8(HERO + 357) < 3) k = 0; } else swing = 0;
    { static int struck; if (!swing) struck = 0; else if (k && !struck) { struck = 1; now = *hit = 1; } }        /* the blow falls in the fourth picture of the swing */
    if (!now && still >= 14 && done_x > 1e8f) now = 1; if (!now) return -1;
    for (i = 0; i < TREES && (k = tree_info(i, q)) >= 0; i++) { float ax = q[0] - x, az = q[2] - z, l = hypotf(ax, az) + 1; if (l < (*hit ? 560 : 660) && (ax * dx + az * dz) / l > 0.72f && l < best) { best = l; found = i; } }
    if (found >= 0 && !*hit) { done_x = x; done_z = z; } return found;
}
static void lie(float x, float z, float r, float high, float seed) {
    if (getenv("HMBTN_SHEDLOG") && r > 45) rt_log("shed: a heap at %.0f %.0f, blank %u\n", x, z, vblank_count);
    snow_heap(x, z, r, high, seed); if (here) { float *h = here->heap[here->nheap < 2000 ? here->nheap++ : (int)(rnd() * 1999)]; h[0] = x; h[1] = z; h[2] = r; h[3] = high; h[4] = seed; }
}
/* a day without snow has gone by, and nobody was there: some of it lies under the trees now */
static void quietly(int days) {
    int i, k, n, d; float q[5]; for (d = 0; d < days && d < 8; d++) {
        for (n = i = 0; i < here->nheap; i++) { here->heap[i][3] *= 0.55f; if (here->heap[i][3] > 3) memcpy(here->heap[n++], here->heap[i], sizeof here->heap[0]); } here->nheap = n;       /* it settles */
        for (i = 0; i < TREES && (k = tree_info(i, q)) >= 0; i++) { static const float still[4] = { 0.66f, 0.36f, 0.12f, 0.04f }; int day = here->dry + d, much; float want = 1 - (1 - still[day > 3 ? 3 : day]) * fminf(AMT(SHED), 1.5f) + among(-0.09f, 0.09f);        /* what is left after so many such days: hardly any after three */ if (k == 9 || k == 10 || q[3] < 700) continue;
            if (AMT(SHED) > 0) for (much = 0; much < 16 && left_on(i, q, k) > want; much++) { spot_t *p; float l; int j; if (!(p = choose(i, q, k, among(0.3f, 0.8f), 10))) continue; p->grown = 1; l = hypotf(p->b[0], p->b[2]) + 1e-3f;
                for (j = 0; j < (i < 24 ? 5 : 3); j++) { float o = p->b[0] / l, w = p->b[2] / l, f = among(10, 170), e = among(-0.8f, 0.8f) * p->r * q[3], r = among(38, 78); lie(q[0] + p->b[0] * q[3] + o * f - w * e, q[2] + p->b[2] * q[3] + w * f + o * e, r, r * among(0.22f, 0.36f), rnd() * 6.28f); } } }
    }
}
static void arrive(u32 map) {          /* what came down here before is still so, until it snows */
    int i, old = -1; if (map < 24) map = 3;     /* the farm, whatever has been built */
    for (i = 0; i < PLACES; i++) if (places[i].map == map + 1) old = i;
    if (old < 0) { for (old = i = 0; i < PLACES; i++) if (!places[i].map || (places[old].map && places[i].seen < places[old].seen)) old = i; memset(&places[old], 0, sizeof places[old]); places[old].map = map + 1; places[old].seen = dawn ? dawn : vblank_count; }
    here = &places[old]; for (i = 0; i < TREES * SPOTS; i++) here->spot[i / SPOTS][i % SPOTS].grown = 1;
    if (dry > here->dry) { u64 t0 = SDL_GetPerformanceCounter(); quietly(dry - here->dry); if (getenv("HMBTN_SHEDLOG")) rt_log("shed: %d days in %.1f ms\n", dry - here->dry, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency()); } here->dry = dry;
    if (snow_falls()) {        /* it has snowed on it while he was away */
        float gone = (vblank_count - here->seen) / 60.0f, half = snow_falls() == 2 ? 60.0f : 180.0f; int t, k, n; for (t = 0; t < TREES; t++) for (k = 0; k < here->nspot[t]; k++) if ((here->spot[t][k].bare -= gone / (snow_falls() == 2 ? 90 : 210)) <= 0) { here->spot[t][k] = here->spot[t][--here->nspot[t]]; k--; }
        for (n = i = 0; i < here->nheap; i++) { here->heap[i][3] *= powf(0.5f, gone / half); if (here->heap[i][3] > 0.4f) memcpy(here->heap[n++], here->heap[i], sizeof here->heap[0]); } here->nheap = n; }
}
int shed_dry(void) { return dry; }
u32 shed_dawn(void) { return dawn; }
void shed_same(int dry_, u32 dawn_) { static int n; if (link_role != 2 || (dry_ == dry && dawn_ == dawn)) { n = 0; return; } if (++n < 90) return; n = 0; if (dry_ != dry) { all_white(); dry = dry_; } dawn = dawn_; if (getenv("HMBTN_SHEDLOG")) rt_log("shed: as at the first player's: %d days without snow\n", dry); }
static void all_white(void) { int i; for (i = 0; i < PLACES; i++) places[i].map = 0; here = 0; dry = 0; }
void shed_day(int sky) {       /* a new day; sky: the weather of the one that is over */
    int i; dawn = vblank_count; if (RD16(SEASON) != 3 || RD16(SEASON + 2) == 0 || sky == 2 || sky == 4) all_white(); else { dry++; here = 0; for (i = 0; i < PLACES; i++) places[i].seen = dawn; }
    if (getenv("HMBTN_SHEDLOG")) rt_log("shed: a new day after weather %d, %d dry\n", sky, dry);
}
/* ------------------------------------------------------------ kept with the saves: for each one its mark, the length and the places */
#define KEPT 12
#define FILE_ "memcards/tree_snow.dat"
typedef struct { u8 *p; u32 n, room, at; } buf_t; static buf_t waits; static int waiting;
static void out16(buf_t *b, int v) { if (b->n + 2 > b->room) { b->room = b->room * 2 + 4096; b->p = realloc(b->p, b->room); } b->p[b->n++] = (u8)v; b->p[b->n++] = (u8)(v >> 8); }
static int in16(buf_t *b) { int v; if (b->at + 2 > b->n) { b->at = b->n + 1; return 0; } v = (s16)(b->p[b->at] | b->p[b->at + 1] << 8); b->at += 2; return v; }
static u32 mark_of(const u8 *d, u32 n) { u32 h = 2166136261u; while (n--) h = (h ^ *d++) * 16777619u; return h; }
static void say(const char *what) { int i, t, s = 0, h = 0, n = 0; float sum = 0; for (i = 0; i < PLACES; i++) if (places[i].map) { n++; h += places[i].nheap; for (t = 0; t < TREES; t++) { int k; s += places[i].nspot[t]; for (k = 0; k < places[i].nspot[t]; k++) sum += places[i].spot[t][k].a[1] + places[i].spot[t][k].r; } } rt_log("shed: %s %d dry days, %d areas, %d bare places (%.2f), %d heaps\n", what, dry, n, s, sum, h); }
static u8 *whole(u32 *n) { FILE *f = fopen(FILE_, "rb"); u8 *d; long l; *n = 0; if (!f) return 0; fseek(f, 0, SEEK_END); l = ftell(f); fseek(f, 0, SEEK_SET); d = malloc(l + 1); if (l < 4 || fread(d, 1, l, f) != (size_t)l || memcmp(d, "TSN1", 4)) { free(d); d = 0; } else *n = (u32)l; fclose(f); return d; }
void shed_saved(const u8 *data, u32 n) {
    buf_t b = { 0 }; u32 mark = mark_of(data, n), len, at, k; int i, t, s, c = 0; u8 *old; FILE *f; if (RD16(SEASON) != 3) return;
    for (i = 0; i < PLACES; i++) c += places[i].map != 0; out16(&b, dry); out16(&b, c);
    for (i = 0; i < PLACES; i++) if (places[i].map) { const place_t *p = &places[i]; out16(&b, p->map); out16(&b, p->dry); for (c = t = 0; t < TREES; t++) c += p->nspot[t] > 0; out16(&b, c);
        for (t = 0; t < TREES; t++) if (p->nspot[t]) { out16(&b, t); out16(&b, p->nspot[t]); for (s = 0; s < p->nspot[t]; s++) { const spot_t *o = &p->spot[t][s]; for (k = 0; k < 3; k++) { out16(&b, (int)(o->a[k] * 8192)); out16(&b, (int)(o->b[k] * 8192)); } out16(&b, (int)(o->r * 8192)); out16(&b, (int)(o->bare * 8192)); } }
        out16(&b, p->nheap); for (s = 0; s < p->nheap; s++) { const float *h = p->heap[s]; out16(&b, (int)h[0]); out16(&b, (int)h[1]); out16(&b, (int)(h[2] * 64)); out16(&b, (int)(h[3] * 64)); out16(&b, (int)(h[4] * 1024)); } }
    old = whole(&len); if (!(f = fopen(FILE_ ".new", "wb"))) { rt_log("shed: cannot write " FILE_ "\n"); free(old); free(b.p); return; }
    fwrite("TSN1", 4, 1, f); fwrite(&mark, 4, 1, f); fwrite(&b.n, 4, 1, f); fwrite(b.p, 1, b.n, f);
    if (old) { for (at = 4, i = 1; at + 8 <= len && i < KEPT; ) { u32 m, l; memcpy(&m, old + at, 4); memcpy(&l, old + at + 4, 4); if (l > len - at - 8) break; if (m != mark) { fwrite(old + at, 1, l + 8, f); i++; } at += l + 8; } }
    say("kept:"); t = ferror(f); if (fclose(f) || t) { remove(FILE_ ".new"); rt_log("shed: cannot write " FILE_ "\n"); } else { remove(FILE_); rename(FILE_ ".new", FILE_); } rt_log("shed: the snow of save %08x is kept, %u bytes\n", mark, b.n); free(old); free(b.p);
}
void shed_read(const u8 *data, u32 n) {       /* a save was read; it counts when the farm starts with it */
    u32 mark = mark_of(data, n), len, at; u8 *old = whole(&len); waiting = 1; waits.n = waits.at = 0;
    if (old) for (at = 4; at + 8 <= len; ) { u32 m, l; memcpy(&m, old + at, 4); memcpy(&l, old + at + 4, 4); if (l > len - at - 8) break; if (m == mark) { waits.p = realloc(waits.p, l + 1); waits.room = l + 1; memcpy(waits.p, old + at + 8, l); waits.n = l; break; } at += l + 8; }
    rt_log("shed: save %08x, %u bytes of snow\n", mark, waits.n); free(old);
}
void shed_start(void) {
    buf_t *b = &waits; int i, n, t, s, k, c, trees; if (!waiting) return; waiting = 0; all_white(); snow_anew(); dawn = vblank_count; if (!b->n) { if (getenv("HMBTN_SHEDDRY")) dry = atoi(getenv("HMBTN_SHEDDRY")); return; }       /* tests: so many days without snow */
    dry = in16(b); n = in16(b); for (i = 0; i < n && i < PLACES; i++) { place_t *p = &places[i]; memset(p, 0, sizeof *p); p->map = (u16)in16(b); p->dry = in16(b); p->seen = dawn; trees = in16(b);
        for (c = 0; c < trees; c++) { t = in16(b); s = in16(b); if (t < 0 || t >= TREES || s < 0 || s > SPOTS || b->at > b->n) { all_white(); return; } p->nspot[t] = s; for (s = 0; s < p->nspot[t]; s++) { spot_t *o = &p->spot[t][s]; for (k = 0; k < 3; k++) { o->a[k] = in16(b) / 8192.0f; o->b[k] = in16(b) / 8192.0f; } o->r = in16(b) / 8192.0f; o->bare = in16(b) / 8192.0f; o->grown = 1; } }
        s = in16(b); if (s < 0 || s > 2000 || b->at > b->n) { all_white(); return; } p->nheap = s; for (s = 0; s < p->nheap; s++) { float *h = p->heap[s]; h[0] = in16(b); h[1] = in16(b); h[2] = in16(b) / 64.0f; h[3] = in16(b) / 64.0f; h[4] = in16(b) / 1024.0f; } }
    if (b->at > b->n) all_white();
    say("back:");
}

void shed_step(void) {
    static u32 last, day, stop; static int test = -2, map = -1, heaps = -1; static float wait[TREES]; float dt = (vblank_count - last) / 60.0f, t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)), sun, q[5]; int i, k, n = 0; u32 was = last, now = RD32(SEASON - 2) ^ (u32)RD16(SEASON + 2) << 8; last = vblank_count; tree_nosnow = nosnow;
    if (test == -2) stop = getenv("HMBTN_SHEDSTOP") ? (u32)atoi(getenv("HMBTN_SHEDSTOP")) : ~0u;
    if (test == -2) test = getenv("HMBTN_SHED") ? atoi(getenv("HMBTN_SHED")) : -1;         /* tests: every tree at that blank, and then every four seconds */
    if (!gpu_gl || !port_shed || !snow_ready() || !tree_ready()) { nbit = 0; map = -1; memset(slab, 0, sizeof slab); if (!snow_ready()) here = 0; return; }
    if (dt > 1 || map != (int)RD32(AREA_MAP) || now != day || !here) { nbit = 0; memset(slab, 0, sizeof slab); if (map != (int)RD32(AREA_MAP) || now != day || !here) { map = (int)RD32(AREA_MAP); day = now; dice ^= vblank_count * 2654435761u; if (link_both()) dice = ((u32)(map < 24 ? 3 : map) * 7919u ^ now * 2654435761u) | 1; if (!dice) dice = 1; arrive((u32)map);        /* two games: both find the same */ for (i = 0; i < TREES; i++) wait[i] = among(0.05f, 1.15f); } dt = 0; }
    here->seen = vblank_count;
    { static u32 at_; static int was_; int on = mirror_together(); if (on && !was_) at_ = vblank_count; was_ = on; if (on && !mirror_led() && ((was - at_ < 30 && last - at_ >= 30) || (was - at_ < 150 && last - at_ >= 150))) tell_all(); }
    if (getenv("HMBTN_SHEDKEEP") && was < (u32)atoi(getenv("HMBTN_SHEDKEEP")) && last >= (u32)atoi(getenv("HMBTN_SHEDKEEP"))) { shed_saved((const u8 *)"test", 4); shed_read((const u8 *)"test", 4); shed_start(); return; }      /* tests: kept and read back at that blank */
    if (heaps != snow_heaps) { heaps = snow_heaps; for (i = 0; i < here->nheap; i++) snow_heap(here->heap[i][0], here->heap[i][1], here->heap[i][2], here->heap[i][3], here->heap[i][4]); }
    {   float m = snow_melt(), full = snow_falls() == 2 ? 90 : 210; if (m < 1) for (i = k = 0; i < here->nheap; i++) { here->heap[i][3] *= m; if (here->heap[i][3] > 0.4f) memcpy(here->heap[k++], here->heap[i], sizeof here->heap[0]); if (i == here->nheap - 1) { here->nheap = k; break; } }
        for (i = 0; i < TREES; i++) for (k = 0; k < here->nspot[i]; k++) { spot_t *s = &here->spot[i][k]; if (s->speed > 0 && s->grown < 1) s->grown = fminf(1, s->grown + s->speed * dt); if (snow_falls()) { s->bare -= dt / full; if (s->bare <= 0) { int j, busy = 0; for (j = 0; j < SLABS; j++) busy |= slab[j].on && slab[j].tree == i; if (busy) s->bare = 0; else { *s = here->spot[i][--here->nspot[i]]; k--; } } } } }
    sun = RD16(WEATHER) == 0 ? smooth(540, 700, t) * (1 - smooth(860, 990, t)) : 0;
    {   int hit = 0, ahead = him_at(&hit); float hx = (float)(s32)RD32(HERO), hz = (float)(s32)RD32(HERO + 8);
        if (ahead >= 0) { k = tree_info(ahead, q); if (getenv("HMBTN_SHEDLOG")) rt_log("shed: he %s tree %d, blank %u, %.0f away\n", hit ? "hits" : "pushes", ahead, vblank_count, hypotf(q[0] - hx, q[2] - hz));
            if (k >= 0 && k != 9 && k != 10 && q[3] >= 700 && (getenv("HMBTN_SHEDBUMP") || rnd() < (hit ? 0.80f : 0.40f)) ) {
                float at[3] = { q[0] + (hx - q[0]) * 0.6f, q[1] - 0.55f * q[3], q[2] + (hz - q[2]) * 0.6f }; float some = left_on(ahead, q, k); int fell; push = 1; if ((fell = begin_told(ahead, q, k, hit ? among(0.4f, 0.8f) : among(0.15f, 0.5f), atan2f(hz - q[2], hx - q[0])))) { int j; for (j = 0; j < SLABS; j++) if (slab[j].on && slab[j].tree == ahead && slab[j].s <= 0) slab[j].v = 90; } push = 0; tree_rustle(at, hit ? 1.0f : 0.5f); if (fell) shower(ahead, q, k, hx, hz, (int)((hit ? 26 : 15) * fminf(1, 0.2f + some))); if (getenv("HMBTN_SHEDLOG")) rt_log("shed: %.0f %% of its snow was left, %s\n", some * 100, fell ? "some falls" : "nothing falls"); } }
        for (i = 0; i < TREES && (k = tree_info(i, q)) >= 0; i++) {
            float gust = wind_at(q[0], q[2]); if (k == 9 || k == 10 || q[3] < 700) continue; n++; if (mirror_led()) continue;       /* hedges and vines are too low; led: they lose it when they do over there */
            if (test >= 0 && getenv("HMBTN_SHEDSIDE")) { if (hypotf(q[0] - (float)(s32)RD32(HERO), q[2] - (float)(s32)RD32(HERO + 8)) > 1900) continue; }        /* tests: only near him */
            wait[i] -= dt / 110 * AMT(SHED) * (0.55f + 1.9f * smooth(0.6f, 1.7f, gust) + 1.1f * sun);
            if (test >= 0 ? (int)(was + 90 * i) % 240 > (int)(vblank_count + 90 * i) % 240 && vblank_count > (u32)test && vblank_count < stop : wait[i] <= 0) { wait[i] = among(0.5f, 1.5f); begin_told(i, q, k, among(0.25f, 1) * (0.7f + 0.3f * smooth(0.6f, 1.5f, gust)), test >= 0 && getenv("HMBTN_SHEDSIDE") ? (float)atof(getenv("HMBTN_SHEDSIDE")) : 10); }        /* tests: on that side */
        } }
    for (i = 0; i < SLABS; i++) if (slab[i].on) slide(i, dt);
    {   float hx = (float)(s32)RD32(HERO), hy = (float)(s32)RD32(HERO + 4), hz = (float)(s32)RD32(HERO + 8), wx = wind_dir[0] * wind_strength * 260, wz = wind_dir[1] * wind_strength * 260; int m = nbit;
        for (i = 0; i < m; i++) { bit_t *b = &bits[i]; float drag = b->soft > 0.5f ? 2.6f : 0.15f, k_ = 1 - expf(-drag * dt); b->age += dt;
            if (b->soft < 0.5f) { b->vy += PULL * dt; b->ang += b->spin * dt; if (rnd() < dt * (b->size > 20 ? 8 : 2)) put(b->x, b->y - b->size * 0.5f, b->z, b->vx * 0.4f + among(-50, 50), b->vy * 0.30f, b->vz * 0.4f + among(-50, 50), b->size * among(0.55f, 1.15f), among(0.7f, 1.7f), 1, b->floor); }        /* it loses powder on the way */
            else { b->vx += (wx - b->vx) * k_; b->vz += (wz - b->vz) * k_; b->vy += (95 - b->vy) * k_; }
            b->x += b->vx * dt; b->y += b->vy * dt; b->z += b->vz * dt; if (b->soft > 0.5f) { if (b->y > b->floor - 4) b->y = b->floor - 4, b->vy = 0; continue; }
            if (b->tree >= 0 && (k = tree_info(b->tree, q)) >= 0) { branch(b, q, k); b = &bits[i]; }
            {   int him = hypotf(b->x - hx, b->z - hz) < 100 && b->y > hy - 500 && b->y - b->vy * dt <= hy - 470; float ground = fminf(land_height(b->x, b->z, b->floor), snow_ground(b->x, b->z)), at = him ? hy - 500 : ground - snow_top(b->x, b->z);
                if (b->y < at - 6) continue;
                if (!him) lie(b->x, b->z, b->size * among(1.05f, 1.5f), b->size * among(0.30f, 0.50f), b->seed * 6.28f);
                if (b->size > 16) { puff(b->x, at - 6, b->z, b->size * 1.7f, 2 + (int)(b->size / 16), 260); heard(b->x, b->z, 900 + 60 * b->size); } b->age = b->life + 1; }
        }
        for (i = k = 0; i < nbit; i++) if (bits[i].age < bits[i].life) bits[k++] = bits[i]; nbit = k;
    }
    { static int said; if (getenv("HMBTN_SHEDLOG") && ++said % 120 == 1) { float some = 0; int c = 0; for (i = 0; i < TREES && (k = tree_info(i, q)) >= 0; i++) if (k != 9 && k != 10 && q[3] >= 700) { some += left_on(i, q, k); c++; } rt_log("shed: %.0f %% of the snow left on the trees\n", 100 * some / (c + 1e-3f)); for (i = k = 0; i < TREES; i++) k += here->nspot[i]; rt_log("shed: map %d, laid %d, %d trees, %d bits, %d bare places, %d heaps, wind %.2f, sun %.2f\n", map, heaps, n, nbit, k, here->nheap, wind_strength, sun); } }
}

/* a piece of snow: a flat, broken lump, every one with other edges */
static const char *LVS =
"#version 450 core\n"
"layout(location=0) in vec3 pos; layout(location=1) in vec4 at; layout(location=2) in vec4 lie; layout(location=3) in vec4 side; uniform mat3 u_r; uniform vec3 u_t, u_p; out vec3 f_p; flat out float f_seed; flat out mat3 f_m; out vec3 f_w; flat out float f_open;\n"        /* lie: the way it points, dice; side: across it, how far it has tumbled */
SUN_GLSL
"mat3 spin(vec3 a, float t) { float c = cos(t), s = sin(t), k = 1.0 - c; return mat3(a.x * a.x * k + c, a.x * a.y * k + a.z * s, a.x * a.z * k - a.y * s, a.x * a.y * k - a.z * s, a.y * a.y * k + c, a.y * a.z * k + a.x * s, a.x * a.z * k + a.y * s, a.y * a.z * k - a.x * s, a.z * a.z * k + c); }\n"
"float shape(vec3 p, float s) { vec3 q = abs(p); float box = 1.0 / pow(pow(q.x, 5.0) + pow(q.y, 5.0) + pow(q.z, 5.0), 0.2); return box * (1.0 + 0.16 * sin(p.x * 3.1 + s * 40.0) * sin(p.z * 3.7 + s * 71.0) + 0.09 * sin(p.x * 7.0 + p.y * 5.0 + s * 90.0) * sin(p.z * 8.0 + s * 33.0) + 0.05 * sin(p.y * 9.0 + s * 50.0)); }\n"
"vec3 body(vec3 p) { float s = lie.w; return p * shape(p, s) * vec3(1.0 + 0.35 * fract(s * 17.0), 0.46 + 0.22 * fract(s * 31.0), 0.80 + 0.35 * fract(s * 53.0)); }\n"
"void main() {\n"
"  vec3 f = normalize(lie.xyz), e = normalize(side.xyz - f * dot(side.xyz, f)), a = normalize(vec3(fract(lie.w * 7.0) - 0.5, 0.35 * (fract(lie.w * 13.0) - 0.5), fract(lie.w * 23.0) - 0.5) + 1e-3); f_m = spin(a, side.w) * mat3(f, cross(e, f), e);\n"
"  vec3 u = normalize(abs(pos.y) < 0.9 ? cross(pos, vec3(0.0, 1.0, 0.0)) : cross(pos, vec3(1.0, 0.0, 0.0))), v = cross(pos, u), b = body(pos); f_p = normalize(cross(body(normalize(pos + 0.06 * u)) - body(normalize(pos - 0.06 * u)), body(normalize(pos + 0.06 * v)) - body(normalize(pos - 0.06 * v)))); if (dot(f_p, pos) < 0.0) f_p = -f_p;\n"
"  f_w = b * at.w; f_seed = lie.w; f_open = u_sunk.x > 0.5 ? 1.0 - sun_shadow(at.xyz + vec3(0.0, -22.0, 0.0), vec3(0.0), lie.w * 6.283, 8) : 0.6; vec3 g = at.xyz + f_m * f_w, q = u_r * g + u_t; gl_Position = vec4((u_p.xy * q.z + q.xy * u_p.z) / vec2(512.0, 256.0) - q.z, 4.0, q.z);\n"
"}\n";
static const char *LFS =
"#version 450 core\n"
"in vec3 f_p, f_w; flat in float f_seed, f_open; flat in mat3 f_m; uniform vec3 u_sunny; uniform float u_beam; out vec4 o;\n"
SUN_GLSL
"void main() { vec3 w = f_w / 7.0 + f_seed * 50.0, n = normalize(f_m * normalize(normalize(f_p) + 0.16 * vec3(sin(w.y * 2.1 + 2.0 * sin(w.z)), sin(w.z * 1.9 + 2.0 * sin(w.x)), sin(w.x * 2.3 + 2.0 * sin(w.y))))); float l = max(dot(n, u_sunny), 0.0), up = 0.5 - 0.5 * n.y;\n"
"  vec3 sky = vec3(0.62, 0.72, 0.90) * (0.80 + 0.24 * up), beam = vec3(0.44, 0.35, 0.18) * mix(vec3(1.0), u_lit * u_lit, u_sunk.x) * u_beam; vec3 c = sky + beam * f_open * (0.25 + 0.95 * l) + vec3(0.02, 0.04, 0.07) * f_open; o = vec4(min(c, vec3(1.0)), 1.0); }\n";
/* their shadow on the ground: soft while they are high up */
static const char *GVS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec4 how; uniform mat3 u_r; uniform vec3 u_t, u_p; out vec2 f_c; flat out float f_a;\n"         /* place, size; how dark */
SUN_GLSL
"void main() { vec2 c = vec2(gl_VertexID == 1 || gl_VertexID == 3 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : -1.0); f_c = c; f_a = how.x * (u_sunk.x > 0.5 ? 1.0 - sun_shadow(at.xyz, vec3(0.0), how.y, 8) : 1.0);\n"
"  vec3 q = u_r * (at.xyz + vec3(c.x, 0.0, c.y) * at.w) + u_t; gl_Position = vec4((u_p.xy * q.z + q.xy * u_p.z) / vec2(512.0, 256.0) - q.z, 4.0, q.z); }\n";
static const char *GFS = "#version 450 core\nin vec2 f_c; flat in float f_a; out vec4 o; void main() { float d = 1.0 - smoothstep(0.1, 1.0, length(f_c)); o = vec4(0.40, 0.52, 0.80, f_a * d); }\n";
static GLuint gprog, lprog, lvao, linst; static int lcorners;
static void one_face(float (*o)[3], int *n, const float *a, const float *b, const float *c, int deep) {
    float m[3][3]; const float *p[4] = { a, b, c, a }; int i, k;
    if (!deep) { memcpy(o[(*n)++], a, 12); memcpy(o[(*n)++], b, 12); memcpy(o[(*n)++], c, 12); return; }
    for (i = 0; i < 3; i++) { float l = 0; for (k = 0; k < 3; k++) { m[i][k] = p[i][k] + p[i + 1][k]; l += m[i][k] * m[i][k]; } for (l = sqrtf(l), k = 0; k < 3; k++) m[i][k] /= l; }
    one_face(o, n, a, m[0], m[2], deep - 1); one_face(o, n, m[0], b, m[1], deep - 1); one_face(o, n, m[2], m[1], c, deep - 1); one_face(o, n, m[0], m[1], m[2], deep - 1);
}
static int lumps_init(void) {
    static const float v[6][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { -1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } }; static float o[8 * 64 * 3][3]; int i; GLuint b;
    lprog = glr_program(LVS, LFS, "pieces of snow"); gprog = glr_program(GVS, GFS, "shadow of falling snow"); if (!lprog || !gprog) return 0;
    for (i = 0; i < 8; i++) one_face(o, &lcorners, v[i & 1 ? 3 : 0], v[i & 2 ? 4 : 1], v[i & 4 ? 5 : 2], 3);
    gl.GenVertexArrays(1, &lvao); gl.BindVertexArray(lvao); gl.GenBuffers(1, &b); gl.BindBuffer(GL_ARRAY_BUFFER, b); gl.BufferData(GL_ARRAY_BUFFER, sizeof o, o, GL_STATIC_DRAW); gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, 12, (void *)0); gl.EnableVertexAttribArray(0);
    gl.GenBuffers(1, &linst); gl.BindBuffer(GL_ARRAY_BUFFER, linst); for (i = 0; i < 3; i++) { gl.EnableVertexAttribArray(1 + i); gl.VertexAttribPointer(1 + i, 4, GL_FLOAT, 0, 48, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(1 + i, 1); }
    return 1;
}
static void camera(GLuint p, const view_t *v, int sunny) {
    gl.UseProgram(p); if (sunny) sun_uniforms(p); else gl.Uniform4f(gl.GetUniformLocation(p, "u_sunk"), 0, 1, 1, 1);
    gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h); gl.Uniform1f(gl.GetUniformLocation(p, "u_dot"), 1.0f / v->s);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
}
static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 at; layout(location=1) in vec4 own; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform float u_dot; out vec2 f_c; flat out vec4 f_own; flat out vec3 f_col;\n"      /* own: soft, how old 0..1, dice */
SUN_GLSL
"void main() {\n"
"  const vec2 corner[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1)); f_c = corner[gl_VertexID]; f_own = own; float turn = own.z * 6.283, hid = u_sunk.x > 0.5 ? sun_shadow(at.xyz, vec3(0.0), turn, 6) : 0.4;\n"
"  f_col = mix(vec3(1.0, 0.99, 0.965), vec3(0.70, 0.79, 0.94), hid); vec3 v = u_r * at.xyz + u_t; float size = at.w * (own.x > 0.5 ? 0.8 + 2.2 * sqrt(own.y) : 1.0); gl_Position = vec4(0.0, 0.0, -1.0, 1.0); if (v.z < 900.0) return;\n"
"  vec2 q = u_p.xy + v.xy * u_p.z / v.z + f_c * max(size * u_p.z / v.z, 0.9 * u_dot); float z = v.z - size * 0.5; gl_Position = vec4((q / vec2(512.0, 256.0) - 1.0) * z, 4.0, z);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_c; flat in vec4 f_own; flat in vec3 f_col; out vec4 o;\n"
"float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"float b(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + 1.0), f.x), f.y); }\n"
"void main() {\n"
"  float d = length(f_c), n = b(f_c * 2.2 + f_own.z * 90.0) * 0.65 + b(f_c * 5.0 + f_own.z * 50.0) * 0.35, a; vec3 c = f_col;\n"
"  if (f_own.x < 0.5) { a = 1.0 - smoothstep(0.50, 0.62, d - 0.42 * (n - 0.4)); c *= mix(vec3(1.06), vec3(0.60, 0.69, 0.84), smoothstep(-0.55, 0.75, f_c.y - 0.35 * f_c.x + 0.7 * (n - 0.5))); }\n"
"  else { c *= mix(vec3(1.02), vec3(0.80, 0.87, 0.97), smoothstep(-0.4, 0.7, f_c.y + 0.9 * (n - 0.5))); a = pow(max(1.0 - d, 0.0), 1.1) * (0.30 + 1.1 * n) * 0.62 * (1.0 - f_own.y) * (1.0 - 0.4 * f_own.y); }\n"
"  if (a < 0.006) discard; o = vec4(min(c, 1.0), min(a, 1.0));\n"
"}\n";
void shed_draw(const view_t *v, int sunny) {
    static GLuint prog, vao, vbo; static int bad; static float g[MOST][8], l[MOST][12]; static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *sd = sunny ? sun_dir : still; int i, k, n = 0, m = 0;
    facing = atan2f(-v->m[8], -v->m[6]); if (bad) return;
    for (i = 0; i < SLABS; i++) if (slab[i].on) for (k = 0; k < slab[i].n && m < MOST; k++) if (!slab[i].left[k]) {       /* what still lies on the branches and moves */
        float along = slab[i].s + slab[i].off[k][0], *o = l[m++]; o[0] = slab[i].a[0] + slab[i].dir[0] * along + slab[i].side[0] * slab[i].off[k][1]; o[1] = slab[i].a[1] + slab[i].dir[1] * along - slab[i].off[k][2]; o[2] = slab[i].a[2] + slab[i].dir[2] * along + slab[i].side[1] * slab[i].off[k][1];
        o[3] = slab[i].size[k] * smooth(0, 12, slab[i].s); memcpy(o + 4, slab[i].dir, 12); o[7] = 0.02f + 0.96f * slab[i].seed[k]; o[8] = slab[i].side[0]; o[9] = 0; o[10] = slab[i].side[1]; o[11] = 0; }
    for (i = 0; i < nbit; i++) { const bit_t *b = &bits[i]; if (b->soft < 0.5f) { float *o = l[m]; if (m == MOST) continue; m++; memcpy(o, &b->x, 12); o[3] = b->size; memcpy(o + 4, b->f, 12); o[7] = b->seed; memcpy(o + 8, b->e, 12); o[11] = b->ang; }
        else { float *o = g[n++]; o[0] = b->x; o[1] = b->y; o[2] = b->z; o[3] = b->size; o[4] = b->soft; o[5] = b->age / b->life; o[6] = b->seed; o[7] = 0; } }
    if (!n && !m) return;
    if (!prog) { prog = glr_program(VS, FS, "snow from the trees"); if (!prog || !lumps_init()) { bad = 1; return; } gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); for (i = 0; i < 2; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribPointer(i, 4, GL_FLOAT, 0, 32, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(i, 1); } }
    if (m) {
        static float d[MOST][8]; int c = 0; float low = fmaxf(-sd[1], 0.35f);
        for (i = 0; i < nbit; i++) { const bit_t *b = &bits[i]; float y, h, x, z; if (b->soft > 0.5f || b->size < 9) continue; y = land_height(b->x, b->z, b->floor); h = fmaxf(y - b->y, 0); x = b->x - (sunny ? sd[0] * h / low : 0); z = b->z - (sunny ? sd[2] * h / low : 0);
            y = land_height(x, z, b->floor) - snow_top(x, z) - 7; d[c][0] = x; d[c][1] = y; d[c][2] = z; d[c][3] = b->size * 1.5f + h * 0.05f; d[c][4] = (RD16(WEATHER) ? 0.16f : 0.34f) / (1 + h / 420); d[c][5] = b->seed * 6.283f; d[c][6] = d[c][7] = 0; c++; }
        if (c) { camera(gprog, v, sunny); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof d[0] * c, d, GL_STREAM_DRAW); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, c, 0); }
        camera(lprog, v, sunny); gl.Uniform3f(gl.GetUniformLocation(lprog, "u_sunny"), sd[0], sd[1], sd[2]); gl.Uniform1f(gl.GetUniformLocation(lprog, "u_beam"), RD16(WEATHER) ? 0.35f : sunny ? 0.55f + 0.45f * sun_power : 1);
        gl.DepthMask(1); gl.Disable(GL_BLEND); gl.BindVertexArray(lvao); gl.BindBuffer(GL_ARRAY_BUFFER, linst); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof l[0] * m, l, GL_STREAM_DRAW); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, lcorners, m, 0);
    }
    if (n) {
        camera(prog, v, sunny); gl.DepthMask(0);
        gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof g[0] * n, g, GL_STREAM_DRAW); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, n, 0);
        gl.Disable(GL_BLEND); gl.DepthMask(1);
    }
}
void shed_sound(s16 *pcm, int frames) {        /* a dull thump and the hiss of the powder */
    static float lo[2], lo2[2], hi[2]; static u32 s = 0x1234567u; int i, k, c; float m = spu_master() * port_shed;
    for (k = 0; k < 4; k++) if (thump[k].vol > 0) break; if (k == 4) return;
    for (i = 0; i < frames; i++) {
        float a[2] = { 0, 0 }, h[2] = { 0, 0 };
        for (k = 0; k < 4; k++) if (thump[k].vol > 0) { float t = thump[k].t, e = thump[k].vol * (1 - expf(-t * 320)) * expf(-t * 17), f = thump[k].vol * 0.30f * (1 - expf(-t * 40)) * expf(-t * 5.5f); a[0] += e * thump[k].l; a[1] += e * thump[k].r; h[0] += f * thump[k].l; h[1] += f * thump[k].r; thump[k].t += 1 / 44100.0f; if (t > 1.2f) thump[k].vol = 0; }
        for (c = 0; c < 2; c++) { float x, y; s ^= s << 13; s ^= s >> 17; s ^= s << 5; x = (float)(s32)s / 2147483648.0f; lo[c] += 0.045f * (x - lo[c]); lo2[c] += 0.045f * (lo[c] - lo2[c]); hi[c] += 0.32f * (x - hi[c]); y = pcm[i * 2 + c] + (lo2[c] * 7.5f * a[c] + (hi[c] - lo[c]) * 0.55f * h[c]) * m; pcm[i * 2 + c] = (s16)(y > 32767 ? 32767 : y < -32768 ? -32768 : y); }
    }
}
