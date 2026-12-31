/* The stones, branches, logs and stumps on the field. The game shows each as a small
 * picture; here they are models with the size, the shape and the place of those pictures
 * (made by tools/rock_shape.py), but new to look at: chipped rock with speckles, cracks
 * and a little moss, bark with furrows, cut faces with rings. In winter snow lies on them.
 * Which square has what is read from the game's field, so what is broken, chopped or
 * picked up is gone at once. */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "thaw.h"
#include "wet.h"
#include "stones.h"
#include "items.h"
#include "lumber.h"
#include "rope.h"
static const lumber_t *made; static int nmade;
static void lumber_up(void);
#include "snow.h"
#include "weeds.h"
#include "apples.h"
#include "wild.h"
#include "soil.h"
#include "rock_shape.h"
extern float snow_top(float x, float z);     /* snow.c: how high the snow lies */

int port_stones = 1, port_wood = 1;
#define PLACE_ID 0x8009F78Eu        /* 1 = the outdoor farm */
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */
#define FIELD    0x80071DFCu        /* 25 rows of 45 squares, 8 bytes each: first what is on it */
#define ROWS 25
#define COLS 45
#define SQUARE 400
enum { STONE, BIG, ROCK, BRANCH, LOG, POST, STUMP };
/* the code on the field; the dot of the picture that the game puts on a point 100 over the ground; how far it reaches */
static const struct { int code; float pin[2], round; } what[ROCK_KINDS] = {
    { 0x3A, { 15.9f, 24.0f }, 13 }, { 0x16D, { 32.6f, 42.0f }, 27 }, { 0x170, { 29.8f, 39.5f }, 24 },
    { 0x3E, { 10.0f, 15.3f }, 12 }, { 0x3F, { 12.0f, 17.3f }, 11 }, { 0x175, { 12.9f, 10.8f }, 11 }, { 0x173, { 27.3f, 41.8f }, 27 },
};
/* what he can carry is a picture loaded for his hands; only what it shows tells what it is */
static const struct { int w, h; u32 sum; int kind; float x, y; } carried[] = {
    { 32, 32, 0xFF3D3DBBu, STONE, 0, 0 }, { 32, 24, 0xC0ADFBBBu, STONE, 0, -7 }, { 32, 24, 0xB4BBA655u, STONE, 0, -7 },
    { 24, 23, 0x7B8473CBu, BRANCH, 0, 0 }, { 28, 24, 0x819D3225u, BRANCH, 4, 0 }, { 24, 24, 0x8A713EEDu, LOG, 0, 0 }, { 24, 24, 0x914D9BF4u, LOG, 0, 0 },
};

static int ours(int kind) { return kind < BRANCH ? port_stones : port_wood; }
static int kind_of(u32 code) { int i; if (!on_farm()) switch (code) { case 0x3B: return BIG; case 0x3C: return ROCK; case 0x3D: return STUMP; } for (i = 0; i < ROCK_KINDS; i++) if ((u32)what[i].code == code) return i; return -1; }
static int init(void);
static int here(void) { return gpu_gl && (port_stones || port_wood || port_ropes) && in_play() && init(); }        /* in his hands also indoors */
int stones_ready(void) { return gpu_gl && (port_stones || port_wood || port_ropes) && outdoors() && init(); }
int stones_take(u32 code) { int k = kind_of(code & 0xFFFF); return k >= 0 && ours(k) && stones_ready(); }
void o11_800d9e10_orig(void);       /* spring, summer and autumn: weeds.c */
OVL_HOOK(11, 800d9e10, field_cell_look_winter) { if (stones_take(A0)) { V0 = 0; return; } o11_800d9e10_orig(); }

/* ------------------------------------------------------------ broken ones */
/* When one is hit hard enough the game asks for its breaking: a few pictures of the old
 * one falling apart. Here the model itself breaks into pieces that fly and fall. */
#define BREAKS 64
#define GONE 0.80f                  /* so many seconds until the last piece is gone */
static struct { float x, y, z, t; int kind; } broken[BREAKS]; static int nbroken;
void o11_8012135c_orig(void); void o11_801212c4_orig(void); void o11_80121318_orig(void);
OVL_HOOK(11, 8012135c, item_request_submit) {       /* the item, then the place: x, y, z */
    static const int base[] = { 0x3B, 0x16C, 0x16D, 0x16E, 0x3C, 0x16F, 0x170, 0x171, 0x3D, 0x172, 0x173, 0x174 }; int id = (s16)A0, i, k = kind_of((u32)id);
    float x = (float)(s32)A1 + 150, y = (float)(s32)A2, z = (float)(s32)A3 - 150;
    for (i = 0; i < 12; i++) if (id == base[i]) k = i < 4 ? BIG : i < 8 ? ROCK : STUMP;         /* any corner of a big one */
    if (k >= 0 && ours(k) && here()) {
        if (nbroken == BREAKS) memmove(broken, broken + 1, sizeof *broken * (size_t)--nbroken);
        broken[nbroken].x = x; broken[nbroken].y = y; broken[nbroken].z = z; broken[nbroken].t = 0; broken[nbroken++].kind = k; V0 = 1; return;
    }
    if (id == 0x40 && weeds_break(x, y, z)) { V0 = 1; return; }
    if (id == 0x57 && apples_break(x, y, z)) { V0 = 1; return; }
    if (wild_break(id, x, y, z)) { V0 = 1; return; }
    o11_8012135c_orig();
}
void o11_800d6a94(void); void o11_800d666c(void); void o11_800ccf58(void);
static void test_hold(void) {       /* tests: HMBTN_HOLD=5a,57,.. in his hands, the next one every HMBTN_HOLDFOR ticks */
    static const char *t; static int on = -1, wait, had; static u32 since; int code;
    if (on < 0) { t = getenv("HMBTN_HOLD"); on = t != 0; }
    { extern int court_hold; if (court_hold && in_play()) { code = court_hold; court_hold = 0; A0 = (u32)code; o11_800d6a94(); WR16(0x80071A8A, code); WR16(0x80071A8C, 0); WR16(0x80071A8E, 1); A0 = 0x80071A00u; o11_800ccf58(); return; } }
    if (!on || vblank_count < (getenv("HMBTN_HOLDAT") ? (u32)atoi(getenv("HMBTN_HOLDAT")) : 2300) || !in_play() || wait-- > 0 || !t || sscanf(t, "%x", (unsigned *)&code) != 1) return;
    if (had) { if (glr_held_last <= since + 4) rt_log("tests: %x keeps its old picture\n", (unsigned)had); A0 = (u32)had; o11_800d666c(); }
    A0 = (u32)code; o11_800d6a94(); WR16(0x80071A8A, code); WR16(0x80071A8C, getenv("HMBTN_HOLDSCORE") ? atoi(getenv("HMBTN_HOLDSCORE")) : 0); WR16(0x80071A8E, 1); A0 = 0x80071A00u; o11_800ccf58(); rt_log("tests: holds %x\n", (unsigned)code); { int r, c, q; for (r = 0; r < 2; r++) for (c = 0; c < 9; c++) if (RD16(0x800A0494u + (u32)(r * 9 + c) * 2)) { char b[200]; int n = 0; for (q = 0; q < 15; q++) n += sprintf(b + n, " %d", (s16)RD16(0x800A04B8u + (u32)(r * 9 + c) * 30 + (u32)q * 2)); rt_log("tests: cell %d %d item %x:%s\n", r, c, RD16(0x800A0494u + (u32)(r * 9 + c) * 2), b); } }
    since = vblank_count; had = code; wait = getenv("HMBTN_HOLDFOR") ? atoi(getenv("HMBTN_HOLDFOR")) : 1 << 30; t = strchr(t, ','); if (t) t++;
}
void o11_800dbd78(void);
OVL_HOOK(11, 801212c4, item_requests_tick_all) {
    o11_801212c4_orig(); test_hold(); soil_tick();
    { static int w = -2; if (w == -2) w = getenv("HMBTN_EVENTWHO") ? atoi(getenv("HMBTN_EVENTWHO")) : -1; if (w >= 0 && vblank_count > 2760 && vblank_count < 2790) { WR16(0x80071A22, w); } }        /* tests: whom he talks to in that event */
    { static int ev = -1; if (ev < 0) ev = getenv("HMBTN_EVENT") ? atoi(getenv("HMBTN_EVENT")) : 0; if (ev && vblank_count > (getenv("HMBTN_EVENTAT") ? (u32)atoi(getenv("HMBTN_EVENTAT")) : 2760u)) { cpu_t was = cpu; u32 q; A0 = A1 = A2 = 0; o11_800dbd78(); q = V0; if (q) { WR16(q + 2, ev); WR16(q + 4, RD16(AREA_PLACE)); WR16(q + 6, 1); rt_log("tests: event %d asked for\n", ev); } ev = 0; cpu = was; } }        /* tests: that event of the game, here and now */
    if (getenv("HMBTN_EVENTLOG") && vblank_count % 60 < 2) rt_log("event: base %x at %x step %d state %d\n", RD32(0x801291B0u), RD32(0x801291B4u), RD32(0x80129224u), RD32(0x800742ACu));
    { static int to = -1; if (to < 0) to = getenv("HMBTN_EVENTSTEP") ? atoi(getenv("HMBTN_EVENTSTEP")) : 0; if (to && vblank_count > 2800 && RD32(0x801291B0u) && RD32(0x800742ACu) == 1) { WR32(0x801291B4u, RD32(0x801291B0u) + (u32)to * 16); WR32(0x80129224u, to); rt_log("tests: on to step %d of it\n", to); to = 0; } }
    { static int on = -1; if (on < 0) on = getenv("HMBTN_MINEHOLE") != 0; if (on) WR16(0x8012D112, 100); }        /* tests: every dig finds the hole down */
    { static int on = -1; static u16 was[66]; int i; if (on < 0) on = getenv("HMBTN_MODELOG") != 0; if (on && vblank_count > 2600) { char b[600]; int n = 0; for (i = 0; i < 66 && n < 500; i++) { u16 q = RD16(0x80071A00u + (u32)i * 2); if (q != was[i]) { n += sprintf(b + n, " %x:%d>%d", i * 2, (s16)was[i], (s16)q); was[i] = q; } } if (n) rt_log("mode %u:%s\n", vblank_count, b); } }       /* tests */
    if (!(RD32(0x8006C844) & 0x8000000)) { int i, n = 0; for (i = 0; i < nbroken; i++) if ((broken[i].t += 1 / 30.0f) < GONE) broken[n++] = broken[i]; nbroken = n; weeds_clock(0); apples_clock(0); wild_clock(0); }        /* not while the game is paused */
}
OVL_HOOK(11, 80121318, item_requests_clear_all) { o11_80121318_orig(); nbroken = 0; weeds_clock(1); apples_clock(1); wild_clock(1); }

/* ------------------------------------------------------------ which ones */
typedef struct { float x, y, z, size, yaw, own, kind, bare; } thing_t;     /* own: a number of its own; bare: held up, this far away; below 0: breaking for so many seconds */
#define HANDS 4
static thing_t thing[ROWS * COLS + HANDS + BREAKS], sorted[ROWS * COLS + HANDS + BREAKS]; static int nseen, first[ROCK_KINDS + 1], bits[ROCK_KINDS + 1];     /* where the whole ones and the breaking ones of a kind begin */
static GLuint prog[2], dprog, sprog, vao, vbo, ibo, ebo, vao2, vbo2; static int piece_first[ROCK_KINDS + 1];

static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x3C6EF372u) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
static int square(int c, int r) { int k = on_farm() && c >= 0 && r >= 0 && c < COLS && r < ROWS ? kind_of(RD16(FIELD + (u32)(r * COLS + c) * 8)) : -1; return k >= 0 && ours(k) ? k : -1; }
static struct { float x, y, away; int kind; } hand[HANDS]; static int nhand;
void stones_test_field(void) {      /* tests, when the save is loaded, before he can walk: HMBTN_FIELD=code/column/row,.. put there; "clear" first empties the squares around */
    const char *t = getenv("HMBTN_FIELD"); int c, r; unsigned code;
    if (!t) return;
    if (getenv("HMBTN_TOOL")) { WR16(0x80071A84, atoi(getenv("HMBTN_TOOL"))); WR16(0x80071A86, getenv("HMBTN_TOOLPOWER") ? atoi(getenv("HMBTN_TOOLPOWER")) : 3); WR16(0x80071A88, 1); }       /* tests: that tool in his hand */
    if (getenv("HMBTN_VIEWLOG")) for (c = 0x20; c < 0x17A; c++) { u32 q = RD32(0x8006C838u + 32) + (u32)c * 40; int k = (signed char)RD8(q + 3); if (k >= 0 && k < 40) { u32 e = RD32(0x8006C838u + 44) + (u32)k * 16; rt_log("crop %x is %d: %d %d %d %d %d %d %d %d\n", (unsigned)c, k, (s16)RD16(e), (s16)RD16(e + 2), (s16)RD16(e + 4), (s16)RD16(e + 6), (s16)RD16(e + 8), (s16)RD16(e + 10), (s16)RD16(e + 12), (s16)RD16(e + 14)); } }
    if (!strncmp(t, "clear", 5)) { for (r = 0; r < 16; r++) for (c = 0; c < 24; c++) WR16(FIELD + (u32)(r * COLS + c) * 8, 0x167); t = strchr(t, ','); t = t ? t + 1 : ""; }
    while (sscanf(t, "%x/%d/%d", &code, &c, &r) == 3) { const char *g = strchr(t, '@'), *e = strchr(t, ','); u32 a = FIELD + (u32)(r * COLS + c) * 8; WR16(a, code); WR16(a + 2, code >= 0x167 && code <= 0x16B ? code : getenv("HMBTN_FIELDGROUND") ? strtol(getenv("HMBTN_FIELDGROUND"), 0, 16) : RD16(a + 2)); if (g && (!e || g < e)) WR8(a + 4, atoi(g + 1)); t = e; if (!t) break; t++; }      /* code/column/row@how far it has grown */
}
void stones_begin(void) { nhand = 0; }
static int known_picture(const glr_vtx_t *v, const glr_prim_t *p) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    float x0, y0, u0, u1, v0, v1; int i, j, n, w, h, page, clut; u32 sum = 2166136261u;
    if ((!port_stones && !port_wood) || !p->textured || p->semi || p->depth || v[0].z > 0) return 0;
#define LOW(q) fminf(fminf(v[0].q, v[1].q), v[2].q)
#define HIGH(q) fmaxf(fmaxf(v[0].q, v[1].q), v[2].q)
    u0 = LOW(u); u1 = HIGH(u); v0 = LOW(v); v1 = HIGH(v); w = (int)(u1 - u0); h = (int)(v1 - v0);
    for (n = 0; n < (int)(sizeof carried / sizeof *carried) && (carried[n].w != w || carried[n].h != h); n++) {}
    if (n == (int)(sizeof carried / sizeof *carried) || !here()) return 0;
    page = p->tpx / 64 | p->tpy / 256 << 4; clut = p->clutx / 16 | p->cluty << 6;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) sum = (sum ^ texel_at(page, clut, (int)u0 + i, (int)v0 + j, 0)) * 16777619u;
    for (n = 0; n < (int)(sizeof carried / sizeof *carried) && carried[n].sum != sum; n++) {}
    if (n == (int)(sizeof carried / sizeof *carried) || !ours(carried[n].kind)) return 0;
    x0 = LOW(x) + carried[n].x + rock_model[carried[n].kind].foot[0]; y0 = LOW(y) + carried[n].y + rock_model[carried[n].kind].foot[1];
    hand_known(carried[n].kind == STONE ? 0x3A : carried[n].kind == BRANCH ? 0x3E : carried[n].kind == LOG ? 0x3F : 0, w, h, x0 - LOW(x), y0 - LOW(y));
    for (i = 0; i < nhand; i++) if (hand[i].x == x0 && hand[i].y == y0) return 1;
    if (nhand == HANDS) return 0;
    hand[nhand].x = x0; hand[nhand].y = y0; hand[nhand].kind = carried[n].kind; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}
int stones_held(const glr_vtx_t *v, const glr_prim_t *p) {      /* the pictures of the field, or any other of the same thing */
    float f[2]; int i, k, broke, id;
    if (known_picture(v, p)) return 1;
    if ((!port_stones && !port_wood) || ((id = hand_code(v, p, &broke, f)) != 0x3A && id != 0x3E && id != 0x3F) || broke || !here()) return 0;
    k = id == 0x3A ? STONE : id == 0x3E ? BRANCH : LOG; if (!ours(k)) return 0;
    for (i = 0; i < nhand; i++) if (hand[i].x == f[0] && hand[i].y == f[1]) return 1;
    if (nhand == HANDS) return 0;
    hand[nhand].x = f[0]; hand[nhand].y = f[1]; hand[nhand].kind = k; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}
int stones_at(float x, float z, float r) {
    int c = (int)floorf((x + 4400) / SQUARE), q = (int)floorf((1600 - z) / SQUARE), i, k;
    if (!stones_ready()) return 0;
    if (!on_farm()) { const item_t *it; for (i = items_here(&it) - 1; i >= 0; i--) if ((k = kind_of((u32)it[i].code)) >= 0 && hypotf(it[i].x - 60 - x, it[i].z + 60 - z) < r - 150 + what[k].round * 11.6f) return 1; return 0; }
    for (i = 0; i < 9; i++) if ((k = square(c + i % 3 - 1, q + i / 3 - 1)) >= 0 && hypotf((c + i % 3 - 1) * SQUARE - 4050 - 60 - x, 1250 - (q + i / 3 - 1) * SQUARE + 60 - z) < r - 150 + what[k].round * 11.6f) return 1;
    return 0;
}
/* p->x, z: the point of the field that the game shows it at; from there to the ground under it */
static int lie(const view_t *v, thing_t *p, int k, const float *eye) {
    float z, x, y, s[3], d[3], q; int j; const float h = 100;
    z = v->m[6] * p->x - v->m[7] * h + v->m[8] * p->z + v->t[2]; if (z < v->h * 0.5f) return 0;
    x = v->ox + (v->m[0] * p->x - v->m[1] * h + v->m[2] * p->z + v->t[0]) * v->h / z; y = v->oy + (v->m[3] * p->x - v->m[4] * h + v->m[5] * p->z + v->t[1]) * v->h / z;
    if (x < v->x1 - 110 || x > v->x2 + 110 || y < v->y1 - 80 || y > v->y2 + 80) return 0;        /* a little beside the picture too: their shadows */
    s[0] = x + rock_model[k].foot[0] - what[k].pin[0] - v->ox; s[1] = y + rock_model[k].foot[1] - what[k].pin[1] - v->oy; s[2] = v->h;      /* the dot where it stands; down to the ground there */
    for (j = 0; j < 3; j++) d[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
    if (d[1] < 1e-3f) return 0;
    q = -eye[1] / d[1]; p->x = eye[0] + d[0] * q; p->z = eye[2] + d[2] * q; p->size = q; p->kind = (float)k; if (snow_ready()) p->y = -fminf(snow_top(p->x, p->z), 60) * 0.75f;       /* the picture is as many dots near and far */
    return 1;
}
int stones_step(const view_t *v) {
    int c, r, i, k, n = 0, whole; float rl = hypotf(v->m[0], v->m[2]), rx = v->m[0] / rl, rz = v->m[2] / rl, yaw = atan2f(rz, rx), eye[3];       /* right on the picture */
    nseen = 0; for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    if (!here()) return 0;
    for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) if ((k = square(c, r)) >= 0) {
        thing_t *p = &thing[n];
        memset(p, 0, sizeof *p); p->x = (float)(c * SQUARE - 4050); p->z = (float)(1250 - r * SQUARE); p->own = (dice((u32)c, (u32)r) & 255) / 255.0f; p->yaw = yaw;
        if (lie(v, p, k, eye)) n++;
    }
    if (!on_farm()) { const item_t *it; for (i = items_here(&it) - 1; i >= 0; i--) if ((k = kind_of((u32)it[i].code)) >= 0) {
        thing_t *p = &thing[n]; float at[3], dot; if (!item_lie(v, &it[i], what[k].pin, rock_model[k].foot, eye, at, &dot)) continue;
        memset(p, 0, sizeof *p); p->own = (dice((u32)(int)it[i].x, (u32)(int)it[i].z) & 255) / 255.0f; p->yaw = yaw; p->x = at[0]; p->y = at[1]; p->z = at[2]; p->size = dot; p->kind = (float)k; if (snow_ready()) p->y -= fminf(snow_top(p->x, p->z), 60) * 0.75f; n++;
    } }
    for (i = 0; i < nhand; i++) {       /* there where the picture was */
        thing_t *p = &thing[n++]; float q = fmaxf(hand[i].away, 200) / v->h, s[3], w[3]; int j;
        s[0] = (hand[i].x + glr_margin - v->ox) * q - v->t[0]; s[1] = (hand[i].y - v->oy) * q - v->t[1]; s[2] = v->h * q - v->t[2];
        for (j = 0; j < 3; j++) w[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
        memset(p, 0, sizeof *p); p->x = w[0]; p->y = w[1]; p->z = w[2]; p->size = q; p->yaw = yaw; p->own = 0.4f; p->kind = (float)hand[i].kind; p->bare = hand[i].away - 6;
    }
    whole = n;
    for (i = 0; i < nbroken; i++) {
        thing_t *p = &thing[n]; int bc = (int)lrintf((broken[i].x + 4050) / SQUARE), br = (int)lrintf((1250 - broken[i].z) / SQUARE);
        memset(p, 0, sizeof *p); p->x = broken[i].x; p->z = broken[i].z; p->own = (dice((u32)bc, (u32)br) & 255) / 255.0f; p->yaw = yaw; p->bare = -broken[i].t - 0.001f;        /* the same look as before */
        if (!on_farm()) { item_t it = { 0, broken[i].x, broken[i].y, broken[i].z }; float at[3], dot; int b = broken[i].kind; p->own = (dice((u32)(int)it.x, (u32)(int)it.z) & 255) / 255.0f; if (item_lie(v, &it, what[b].pin, rock_model[b].foot, eye, at, &dot)) { p->x = at[0]; p->y = at[1]; p->z = at[2]; p->size = dot; p->kind = (float)b; n++; } }
        else if (lie(v, p, broken[i].kind, eye)) { p->y += fminf(broken[i].y, 0); n++; }
    }
    for (k = 0; k < ROCK_KINDS; k++) { first[k] = nseen; for (i = 0; i < whole; i++) if ((int)thing[i].kind == k) sorted[nseen++] = thing[i]; }
    first[ROCK_KINDS] = nseen;
    for (k = 0; k < ROCK_KINDS; k++) { bits[k] = nseen; for (i = whole; i < n; i++) if ((int)thing[i].kind == k) sorted[nseen++] = thing[i]; }
    bits[ROCK_KINDS] = nseen;
    if (n) { gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *sorted * n, sorted, GL_STREAM_DRAW); }
    lumber_up(); return n + nmade;
}

/* ------------------------------------------------------------ drawing */
#define BODY \
"layout(location=0) in vec3 pos; layout(location=1) in vec3 nrm; layout(location=2) in vec4 at; layout(location=3) in float open; layout(location=4) in vec4 root; layout(location=5) in vec4 own; layout(location=6) in vec4 piece; uniform float u_snowy;\n"      /* at: across the wood, along it, a cut face; own: turn, number, kind, held */ \
"vec3 flying(out vec3 n) {\n"       /* piece: its middle, its number + 2. It is thrown up and away, turns, falls, stays where it lands and is gone */ \
"  float t = -own.w, id = piece.w * 1.7 + own.y * 40.0; vec4 q = fract(sin(vec4(id, id + 3.1, id + 7.7, id + 11.3)) * vec4(437.5, 291.7, 513.1, 367.9)); float big = own.z == 1.0 || own.z == 2.0 || own.z == 6.0 ? 1.0 : 0.62;\n" \
"  vec2 way = normalize(piece.xz + (q.xy - 0.5) * 3.0 + 0.001); float up = (30.0 + 52.0 * q.z) * big, g = 270.0, low = 1.6 * big, land = (up + sqrt(up * up + 2.0 * g * max(piece.y - low, 0.0))) / g, a = min(t, land), f = min(t, land + 0.10);\n" \
"  vec3 at_ = vec3(piece.x + way.x * f * (24.0 + 46.0 * q.w) * big, max(piece.y + up * a - 0.5 * g * a * a, min(piece.y, low)), piece.z + way.y * f * (24.0 + 46.0 * q.w) * big);\n" \
"  vec3 e = normalize(q.xyz - 0.5 + 0.01); float w = f * (5.0 + 9.0 * q.y), c = cos(w), s = sin(w), z = 1.0 - smoothstep(0.50, 0.78, t); vec3 p = (pos - piece.xyz) * z; p = p * c + cross(e, p) * s + e * dot(e, p) * (1.0 - c) + at_; n = nrm * c + cross(e, nrm) * s + e * dot(e, nrm) * (1.0 - c);\n" \
"  c = cos(own.x); s = sin(own.x); n = vec3(n.x * c - n.z * s, -n.y, n.x * s + n.z * c); return root.xyz + vec3(p.x * c - p.z * s, -max(p.y, 0.05), p.x * s + p.z * c) * root.w;\n" \
"}\n" \
"vec3 thing(out vec3 n) {\n" \
"  if (piece.w > 1.5) return flying(n); float c = cos(own.x), s = sin(own.x), big = own.z == 1.0 || own.z == 2.0 || own.z == 6.0 ? 1.0 : 0.55; vec3 q = pos; if (own.w < 0.5) q.y += u_snowy * big * (2.0 * smoothstep(0.30, 0.95, nrm.y) + (own.z == 4.0 || own.z == 6.0 ? 2.2 * at.w * max(1.0 - dot(at.xy, at.xy) / (own.z == 6.0 ? 361.0 : 81.0), 0.0) : 0.0));\n"      /* snow is thick */ \
"  n = vec3(nrm.x * c - nrm.z * s, -nrm.y, nrm.x * s + nrm.z * c); return root.xyz + vec3(q.x * c - q.z * s, -max(q.y, 0.05), q.x * s + q.z * c) * root.w;\n" \
"}\n"
#define TOP "#version 450 core\n"
static const char *VS = TOP
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_shadow[24]; uniform int u_shadows;\n"
BODY TREE_SHADOW_GLSL
"out vec4 f_at; out vec3 f_n, f_w, f_q; out float f_open, f_oval, f_tree; flat out vec4 f_own; flat out vec2 f_turn;\n"
"void main() {\n"
"  vec3 n, p = thing(n), v = u_r * p + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); if (own.w > 0.5) gl_Position.z = 4.0 * v.z / (own.w + 0.02 * (v.z - (u_r * root.xyz + u_t).z));\n"        /* in his hands: as far away as the picture was */
"  f_at = at; f_n = n; f_w = p; f_q = pos; f_open = open; f_own = own; f_turn = vec2(cos(own.x), sin(own.x));\n"
"  vec3 g = u_r * root.xyz + u_t; vec2 fs = u_p.xy + g.xy * u_p.z / g.z; f_oval = 0.0; for (int i = 0; i < u_shadows; i++) f_oval = max(f_oval, 1.0 - smoothstep(0.55, 1.0, length((fs - u_shadow[i].xy) / u_shadow[i].zw)));\n"
"  f_tree = tree_shadow(root.xyz);\n"
"}\n";
#define LOOK \
"in vec4 f_at; in vec3 f_n, f_w, f_q; in float f_open, f_oval, f_tree; flat in vec4 f_own; flat in vec2 f_turn; out vec4 o; uniform vec3 u_from, u_eye; uniform vec4 u_kind; uniform float u_tone;\n"        /* u_from: the sun; u_kind: autumn, rain, size of a dot, moss */ \
"float r3(ivec3 p) { uint x = uint(p.x + 4000) * 73856093u ^ uint(p.y + 4000) * 19349663u ^ uint(p.z + 4000) * 83492791u; x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15; return float(x & 0xFFFFu) / 65535.0; }\n" \
"float noise(vec3 p) { ivec3 i = ivec3(floor(p)); vec3 f = fract(p); f = f * f * (3.0 - 2.0 * f);\n" \
"  return mix(mix(mix(r3(i), r3(i + ivec3(1,0,0)), f.x), mix(r3(i + ivec3(0,1,0)), r3(i + ivec3(1,1,0)), f.x), f.y), mix(mix(r3(i + ivec3(0,0,1)), r3(i + ivec3(1,0,1)), f.x), mix(r3(i + ivec3(0,1,1)), r3(i + ivec3(1,1,1)), f.x), f.y), f.z) * 2.0 - 1.0; }\n" \
"float fade(float period) { return 1.0 - smoothstep(0.30, 0.65, u_kind.z / period); }\n"       /* details closer than the dots are left out; period: in dots of the old picture */ \
/* the surface: height for the relief, colour */ \
"float crack(vec3 p) { return abs(noise(p * 0.115 + 0.35 * vec3(noise(p * 0.31), noise(p * 0.29 + 7.0), noise(p * 0.33 + 3.0)))); }\n" \
"float split(vec3 p) { return (1.0 - smoothstep(0.0, 0.07, crack(p))) * smoothstep(0.12, 0.42, noise(p * 0.075 + 25.0)) * fade(1.2); }\n"        /* only here and there */ \
"float rough(vec3 p) { return 0.55 * noise(p * 0.30) + 0.30 * noise(p * 0.72 + 5.0) * fade(1.4) + 0.17 * noise(p * 1.7) * fade(0.6) - 0.16 * split(p); }\n" \
"vec3 along(vec4 a) { float t = length(a.xy); return vec3(a.xy / max(t, 0.01), a.z); }\n" \
"float furrow(vec3 d, float n) { vec3 q = vec3(d.xy * n, d.z * 0.16); float a = noise(q + 0.5 * noise(q * 2.1 + 9.0)), b = noise(vec3(d.xy * n * 2.3, d.z * 0.34) + 20.0); return 1.0 - smoothstep(0.0, 0.42, abs(a)) * (0.70 + 0.30 * smoothstep(0.0, 0.45, abs(b))); }\n"       /* 1 in a furrow, 0 on a plate of bark */
static const char *FS =
LOOK
"void main() {\n"
"  float kind = f_own.z, own = f_own.y, own_ = f_own.w; vec3 p = f_q + vec3(own * 53.0, own * 31.0, own * 17.0), n = normalize(f_n), E = normalize(u_eye - f_w), L = u_from, c; float cut = 0.0, relief = 0.0, gloss = 0.05;\n"
"  float lay = kind > 6.5 ? kind : 0.0; if (lay > 0.0) kind = 4.0;\n"        /* 7: it lies, 8: split wood that leans */
"  vec3 ln = vec3(n.x * f_turn.x + n.z * f_turn.y, -n.y, n.z * f_turn.x - n.x * f_turn.y);\n"       /* in the model's own directions, y up */
"  if (lay > 8.5) {\n"              /* rope: three strands, twisted; at: around it, along it */
"    vec3 dx = dFdx(f_w), dy = dFdy(f_w), px_ = cross(dy, n), py_ = cross(n, dx), A = px_ * dFdx(f_at.y) + py_ * dFdy(f_at.y); A = normalize(A + 1e-6); vec3 T = cross(n, A); if (dot(T, px_ * dFdx(f_at.x) + py_ * dFdy(f_at.x)) < 0.0) T = -T;\n"
"    float s = f_at.x * 3.0 + f_at.y / 62.0, q = fract(s) * 2.0 - 1.0, clear = fade(1.7), id = floor(s), fibre = noise(vec3(s * 9.0, f_at.y * 0.03, own * 70.0)) * fade(0.7), old = noise(vec3(f_at.y * 0.012, own * 40.0, 3.0)); cut = f_at.w;\n"
"    c = mix(vec3(0.60, 0.46, 0.27), vec3(0.79, 0.65, 0.42), clamp(0.55 + 0.40 * old + 0.22 * fibre, 0.0, 1.0)); c *= mix(1.0, 1.06 - 0.50 * pow(abs(q), 3.0), clear); c = mix(c, vec3(0.66, 0.54, 0.35), 0.5 * cut); gloss = 0.04;\n"
"    n = normalize(n + (T * 0.85 + A * 0.53) * q * abs(q) * 0.85 * clear * (1.0 - cut)); ln = vec3(n.x * f_turn.x + n.z * f_turn.y, -n.y, n.z * f_turn.x - n.x * f_turn.y);\n"
"    c = mix(c, vec3(0.70, 0.62, 0.46), 0.45 * (1.0 - smoothstep(0.1, 0.9, f_q.y)));\n"        /* sand sticks to it */
"  } else if (kind < 2.5) {\n"             /* rock */
"    float hard = kind == 2.0 ? 1.0 : 0.0; const float e = 0.12; float h = rough(p); vec3 g = vec3(rough(p + vec3(e, 0, 0)) - h, rough(p + vec3(0, e, 0)) - h, rough(p + vec3(0, 0, e)) - h) / e; g -= ln * dot(g, ln); ln = normalize(ln - g * mix(0.62, 0.95, hard));\n"
"    float patch_ = noise(p * 0.085 + 11.0), grain = noise(p * 2.3) * fade(0.45), spot = smoothstep(0.42, 0.62, noise(p * 1.15 + 40.0)) * fade(0.9), dark = smoothstep(0.40, 0.62, noise(p * 1.35 + 70.0)) * fade(0.8);\n"
"    c = mix(vec3(0.46, 0.465, 0.47), vec3(0.585, 0.56, 0.505), smoothstep(-0.5, 0.6, patch_)); c = mix(c, vec3(0.40, 0.405, 0.41), 0.75 * hard); c *= 1.0 + 0.13 * h + 0.09 * grain;\n"
"    c = mix(c, vec3(0.74, 0.73, 0.69), spot * mix(0.25, 0.55, hard)); c = mix(c, vec3(0.25, 0.25, 0.26), dark * mix(0.22, 0.50, hard));\n"
"    c *= 1.0 + 0.12 * f_at.w; c *= 1.0 - 0.26 * split(p);\n"
"    float moss = smoothstep(0.10, 0.45, noise(p * 0.15 + 90.0) + 0.35 * noise(p * 0.55 + 3.0) + 0.55 * ln.y - 0.42) * (1.0 - 0.6 * hard) * (1.0 - 0.45 * u_kind.x) * u_kind.w * (1.0 - f_at.w), tuft = noise(p * 1.9 + 8.0) * fade(0.6);\n"
"    c = mix(c, mix(vec3(0.30, 0.40, 0.13), vec3(0.50, 0.58, 0.24), 0.5 + 0.5 * tuft), 0.80 * moss); c = mix(c, vec3(0.47, 0.38, 0.24), 0.45 * (1.0 - smoothstep(0.0, 3.2 + 1.4 * noise(p * 0.5), f_q.y)));\n"        /* earth at its foot */
"  } else {\n"                      /* wood */
"    float limb = kind == 3.0 ? 1.0 : 0.0, stump = kind == 6.0 ? 1.0 : 0.0, broken = kind == 5.0 || own_ < 0.0 && f_at.w > 0.99 && f_at.z < -90.0 ? 1.0 : 0.0, r = length(f_at.xy), size = kind == 3.0 ? 4.1 : kind == 6.0 ? 19.0 : 9.0; vec4 a = f_at; a.z += own * 40.0; vec3 d = along(a); float turns = mix(mix(3.4, 6.2, stump), 2.2, limb);\n"
"    cut = smoothstep(0.35, 0.65, f_at.w); float f = furrow(d, turns), chip_ = noise(p * vec3(1.3, 0.7, 1.3)) * fade(0.8);\n"
"    vec3 bark = mix(mix(vec3(0.46, 0.33, 0.21), vec3(0.50, 0.31, 0.20), limb), vec3(0.62, 0.47, 0.31), 0.5 + 0.5 * noise(vec3(d.xy * turns * 1.2, d.z * 0.12) + 33.0)); bark *= 1.0 + 0.12 * chip_; bark = mix(bark, vec3(0.20, 0.13, 0.085), 0.72 * f);\n"
"    bark = mix(bark, vec3(0.38, 0.46, 0.17), 0.55 * smoothstep(0.15, 0.5, noise(p * 0.17 + 60.0) + 0.3 * ln.y - 0.15 * f) * (1.0 - limb) * (1.0 - 0.45 * u_kind.x) * (1.0 - smoothstep(4.0, 12.0, f_q.y)));\n"
"    float wob = r + 0.55 * noise(vec3(f_at.xy * 0.22, 3.0 + own * 9.0)) + 0.10 * noise(vec3(f_at.xy * 0.9, own)) + (lay > 7.5 ? 1.1 * noise(vec3(f_at.x * 0.28, f_at.z * 0.075, own * 31.0)) : 0.0), wide = mix(1.45, 1.75, stump) * mix(1.0, 0.62, limb), ring = wob / wide, year = 0.5 + 0.5 * cos(6.2832 * ring), age = r3(ivec3(int(floor(ring + 0.5)), int(own * 200.0), 5));\n"
"    vec3 inner = mix(vec3(0.72, 0.55, 0.34), vec3(0.60, 0.41, 0.23), smoothstep(0.75, 0.10, r / size)); inner = mix(inner, vec3(0.44, 0.28, 0.15), (0.32 + 0.36 * age) * pow(year, 2.5) * fade(wide)); inner *= 1.0 + 0.05 * noise(vec3(f_at.xy * 2.4, 1.0)) * fade(0.5);\n"
"    float way = atan(f_at.y, f_at.x), split = 1.0; for (int i = 0; i < 3; i++) { float t0 = 6.2832 * r3(ivec3(i, int(own * 97.0), 3)), off = abs(sin(0.5 * (way - t0 - 0.05 * sin(r * 0.9)))) * 2.0 * r; split = min(split, smoothstep(0.0, 0.16 + 0.018 * r, off) + smoothstep(0.55, 0.95, r / size - 0.12 * float(i))); }\n"
"    inner *= mix(1.0, 0.52 + 0.48 * split, (1.0 - limb) * (1.0 - broken) * fade(0.7)); inner = mix(inner, vec3(0.40, 0.25, 0.14), smoothstep(0.90, 0.985, r / size) * 0.8 * (1.0 - broken));\n"
"    if (broken > 0.5) { float fibre = noise(vec3(f_at.xy * 2.0, f_q.y * 0.18) + own * 9.0) * fade(0.6); inner = mix(vec3(0.50, 0.34, 0.19), vec3(0.78, 0.60, 0.37), clamp(0.25 + 0.09 * f_q.y - 0.10 + 0.35 * fibre, 0.0, 1.0)); }\n"
"    bark *= u_tone; c = mix(bark, inner, cut); gloss = 0.03;\n"
"    const float e = 0.10; vec3 g = vec3(0.0); if (cut < 0.9) { float R = max(r, 1.0); vec2 u = f_at.xy / R, s = vec2(-u.y, u.x); float g1 = furrow(along(vec4(f_at.xy + s * e * R * 0.25, a.zw)), turns) - f; g = vec3(s.x, 0.0, s.y) * g1 / (e * R * 0.25); if (limb > 0.5) g = vec3(s.x * 0.94, 0.3 * s.y, s.x * -0.3) * g1 / (e * R * 0.25); if (lay == 7.0) g = vec3(0.0, s.y, s.x) * g1 / (e * R * 0.25); if (lay > 7.5) g = vec3(0.0); g -= ln * dot(g, ln); }\n"
"    ln = normalize(ln + g * 0.42 * (1.0 - cut) * fade(1.4)); c *= mix(1.0, 0.92 + 0.08 * year, cut);\n"
"    c = mix(c, vec3(0.42, 0.33, 0.20), 0.40 * (1.0 - smoothstep(0.0, 2.0 + noise(p * 0.5), f_q.y)) * (1.0 - limb));\n"
"  }\n"
"  n = normalize(vec3(ln.x * f_turn.x - ln.z * f_turn.y, -ln.y, ln.z * f_turn.x + ln.x * f_turn.y)); vec3 flat_ = normalize(f_n);\n"
"  float d = dot(n, L), hid = 0.0, open = mix(0.42, 1.0, clamp(f_open * 1.15, 0.0, 1.0)), sky = 0.5 - 0.5 * n.y, turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832; vec3 light;\n"
"  float form = 0.50 + 0.20 * sky + 0.62 * max(d, 0.0);\n"
"  if (u_sunk.x > 0.5) { vec3 at = f_w + flat_ * 16.0 + L * 14.0; hid = f_own.w > 0.5 ? 0.0 : max(sun_shadow(f_w + flat_ * 12.0, flat_, turn, 6), sun_cards(at, turn, 9)) * smoothstep(-0.05, 0.20, dot(flat_, L)); light = mix(u_lit, u_dark, hid); form = mix(form, 0.62 + 0.20 * sky, hid * 0.8); }\n"
"  else light = mix(vec3(1.0), vec3(0.58, 0.61, 0.70), f_tree) * (1.0 - 0.4 * f_oval);\n"
"  float wet = u_kind.y; c *= 1.0 - 0.30 * wet; float shine = pow(max(dot(n, normalize(L + E)), 0.0), mix(18.0, 40.0, wet)) * mix(gloss, 0.30, wet) * (1.0 - hid) + wet * 0.13 * pow(clamp(1.0 + dot(n, -E), 0.0, 1.0), 2.0) + wet * 0.10 * pow(max(-n.y, 0.0), 6.0);\n"
"  c = (c * form * 1.10 + shine * vec3(0.95, 0.97, 1.0)) * light * open;\n"
"#ifdef SNOWY\n"
"  { float up = -flat_.y + 0.16 * noise(p * 0.42) + 0.07 * noise(p * 1.3), s = smoothstep(0.42 + 0.95 * (1.0 - u_snowy), 0.56 + 0.95 * (1.0 - u_snowy), up) * step(abs(f_own.w), 0.0), low = u_snowy * (1.0 - smoothstep(0.7, 1.5, f_q.y - 1.5 - 1.3 * noise(p * 0.33 + 5.0))) * step(abs(f_own.w), 0.0); s = max(s, low);\n"
"    if (s > 0.002) { vec3 w = normalize(mix(flat_, vec3(0.0, -1.0, 0.0), 0.35)); if ((kind == 4.0 && lay < 1.0) || kind == 6.0) { vec2 b = f_at.xy / (kind == 6.0 ? 19.0 : 9.0) * dot(f_at.xy, f_at.xy) / (kind == 6.0 ? 361.0 : 81.0) * 0.8 * f_at.w; w = normalize(w + vec3(b.x * f_turn.x - b.y * f_turn.y, 0.0, b.y * f_turn.x + b.x * f_turn.y)); } c = mix(c * mix(vec3(1.0), vec3(1.0, 1.03, 1.10), 0.5), snow_look(f_w, w, 0.0, mix(0.80, 1.0, f_open), turn), s); } }\n"
"#endif\n"
"  o = vec4(clamp(c, 0.0, 1.0), 0.0);\n"
"}\n";
static const char *DVS = TOP "uniform vec4 u_sunm[3];\n" BODY "void main() { vec3 n; vec4 p = vec4(thing(n), 1.0); gl_Position = vec4(dot(u_sunm[0], p), dot(u_sunm[1], p), dot(u_sunm[2], p), 1.0); }\n";
static const char *DFS = TOP "void main() { }\n";
/* the ground around one: less light gets there */
static const char *SVS = TOP
"layout(location=4) in vec4 root; layout(location=5) in vec4 own; uniform mat3 u_r; uniform vec3 u_t, u_p; uniform float u_round[7]; out vec2 f_q;\n"
"void main() { f_q = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; float r = u_round[int(own.z)] * 1.22 * root.w; vec3 v = u_r * (root.xyz + vec3(f_q.x * r, -3.0, f_q.y * r)) + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); if (own.w != 0.0) gl_Position = vec4(0.0); }\n";
static const char *SFS = TOP "in vec2 f_q; out vec4 o; void main() { float r = length(f_q); o = vec4(vec3(1.0) - vec3(0.42, 0.40, 0.34) * (1.0 - smoothstep(0.55, 1.0, r)), 1.0); }\n";

typedef wood_t corner_t;
static int edge_order(const void *a, const void *b) { u64 x = *(const u64 *)a, y = *(const u64 *)b; return x < y ? -1 : x > y; }
/* cuts a model into pieces: every triangle goes to the nearest of a few points, and where a piece was joined to others it is closed with broken faces that meet inside */
static int cut_up(int k, corner_t *o) {
    static const int many[ROCK_KINDS] = { 9, 17, 15, 6, 8, 9, 15 }; const int np = many[k], tris = rock_model[k].count / 3, nv = rock_model[k].corners; const u16 *t = &rock_index[rock_model[k].index]; const s16 (*a)[11] = &rock_at[rock_model[k].first];
    const float grain = k >= BRANCH ? 0.35f : 1; int seed[20], i, j, q, n = 0, e = 0; float mid[20][3] = { { 0 } }, all_[3] = { 0 }; int num[20] = { 0 }; u8 *own = malloc((size_t)tris); u64 *edge = malloc(sizeof *edge * (size_t)tris * 3);
#define ALONG(v) (k == BRANCH ? a[v][8] * 0.01f : a[v][1] * 0.01f)      /* wood splits along its grain */
    seed[0] = 0;
    for (i = 1; i < np; i++) { float best = -1; for (j = 0; j < nv; j += 3) { float near_ = 1e9f; for (q = 0; q < i; q++) { float dx = (a[j][0] - a[seed[q]][0]) * 0.01f, dy = (a[j][1] - a[seed[q]][1]) * 0.01f, dz = (a[j][2] - a[seed[q]][2]) * 0.01f, l = (ALONG(j) - ALONG(seed[q])) * grain, d = k == BRANCH ? 0.25f * (dx * dx + dy * dy + dz * dz) + l * l : dx * dx + dy * dy * grain * grain + dz * dz; if (d < near_) near_ = d; } if (near_ > best) { best = near_; seed[i] = j; } } }
    for (i = 0; i < tris; i++) {
        float c[3], l = 0, best = 1e9f; for (j = 0; j < 3; j++) { c[j] = (a[t[i * 3]][j] + a[t[i * 3 + 1]][j] + a[t[i * 3 + 2]][j]) * 0.01f / 3; l += ALONG(t[i * 3 + j]) / 3; }
        for (q = 0; q < np; q++) { float dx = c[0] - a[seed[q]][0] * 0.01f, dy = c[1] - a[seed[q]][1] * 0.01f, dz = c[2] - a[seed[q]][2] * 0.01f, m = (l - ALONG(seed[q])) * grain, d = k == BRANCH ? 0.25f * (dx * dx + dy * dy + dz * dz) + m * m : dx * dx + dy * dy * grain * grain + dz * dz; if (d < best) { best = d; own[i] = (u8)q; } }
        q = own[i]; num[q]++; for (j = 0; j < 3; j++) { mid[q][j] += c[j]; all_[j] += c[j] / tris; }
        for (j = 0; j < 3; j++) { u32 x = t[i * 3 + j], y = t[i * 3 + (j + 1) % 3]; edge[e++] = (u64)q << 40 | (u64)(x < y ? x : y) << 20 | (x < y ? y : x); }
    }
    for (q = 0; q < np; q++) for (j = 0; j < 3; j++) if (num[q]) mid[q][j] /= num[q];
#define CORNER(v, piece_) { corner_t *z = &o[n++]; int m; for (m = 0; m < 3; m++) { z->p[m] = a[v][m] * 0.01f; z->n[m] = a[v][3 + m] * 0.001f; z->at[m] = a[v][6 + m] * 0.01f; } z->at[3] = a[v][9] * 0.001f; z->open = a[v][10] * 0.001f; for (m = 0; m < 3; m++) z->piece[m] = mid[piece_][m] * 0.75f + all_[m] * 0.25f; z->piece[3] = piece_ + 2.0f; }
    for (i = 0; i < tris; i++) for (j = 0; j < 3; j++) CORNER(t[i * 3 + j], own[i])
    qsort(edge, (size_t)e, sizeof *edge, edge_order);
    for (i = 0; i < e; i++) {
        if (i + 1 < e && edge[i] == edge[i + 1]) { i++; continue; }          /* both sides of this edge are in the piece */
        { int q_ = (int)(edge[i] >> 40), x = (int)(edge[i] >> 20 & 0xFFFFF), y = (int)(edge[i] & 0xFFFFF); float u[3], w[3], c[3], nn[3], l, s = 0; corner_t *z = &o[n];
          for (j = 0; j < 3; j++) { c[j] = mid[q_][j] * 0.35f + all_[j] * 0.65f; u[j] = a[y][j] * 0.01f - a[x][j] * 0.01f; w[j] = c[j] - a[x][j] * 0.01f; }
          nn[0] = u[1] * w[2] - u[2] * w[1]; nn[1] = u[2] * w[0] - u[0] * w[2]; nn[2] = u[0] * w[1] - u[1] * w[0]; l = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]) + 1e-9f;
          for (j = 0; j < 3; j++) s += nn[j] * ((a[x][j] + a[y][j]) * 0.005f - mid[q_][j]);
          if (s < 0) l = -l;
          CORNER(x, q_) CORNER(y, q_) CORNER(x, q_)
          for (j = 0; j < 3; j++) { z[2].p[j] = c[j]; }
          for (l = 1 / l, s = 0, j = 0; j < 3; j++) { w[j] = all_[j] - mid[q_][j]; s += w[j] * w[j]; }        /* broken faces: mostly even, not every little edge */
          for (s = 1 / (sqrtf(s) + 1e-6f), j = 0; j < 3; j++) nn[j] = nn[j] * l * 0.35f + w[j] * s * 0.65f;
          for (l = 1 / (sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]) + 1e-6f), q = 0; q < 3; q++) { for (j = 0; j < 3; j++) z[q].n[j] = nn[j] * l; z[q].at[0] = z[q].p[0]; z[q].at[1] = z[q].p[2]; z[q].at[2] = -100; z[q].at[3] = 1; z[q].open = 0.8f; } }
    }
    free(own); free(edge); return n;
}
static char *join(const char *a, const char *b, const char *c) { char *s = malloc(strlen(a) + strlen(b) + strlen(c) + 1); strcpy(s, a); strcat(s, b); strcat(s, c); return s; }
static int init(void) {
    static int done; int i, k, n = (int)(sizeof rock_at / sizeof *rock_at); u32 *index; char *fs[2]; corner_t *mesh, *q = 0, *parts; int np = 0, most = 0;
    if (done) return done > 0;
    done = -1; fs[0] = join(TOP, SUN_GLSL, FS); fs[1] = join(TOP "#define SNOWY\nuniform float u_snowy;\n", SNOW_GLSL, FS);
    prog[0] = glr_program(VS, fs[0], "stones and wood"); prog[1] = glr_program(VS, fs[1], "stones and wood in the snow"); dprog = glr_program(DVS, DFS, "stones and sun"); sprog = glr_program(SVS, SFS, "under stones"); free(fs[0]); free(fs[1]);
    if (!prog[0] || !prog[1] || !dprog || !sprog) return 0;
    mesh = calloc((size_t)n, sizeof *mesh);
    for (i = 0; i < n; i++) { const s16 *a = rock_at[i]; q = &mesh[i]; for (k = 0; k < 3; k++) { q->p[k] = a[k] * 0.01f; q->n[k] = a[3 + k] * 0.001f; q->at[k] = a[6 + k] * 0.01f; } q->at[3] = a[9] * 0.001f; q->open = a[10] * 0.001f; }
    index = malloc(sizeof rock_index * 2); for (k = 0; k < ROCK_KINDS; k++) for (i = 0; i < rock_model[k].count; i++) index[rock_model[k].index + i] = (u32)(rock_index[rock_model[k].index + i] + rock_model[k].first);
    gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo); gl.GenBuffers(1, &ebo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof rock_index * 2, index, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *mesh * n, mesh, GL_STATIC_DRAW); free(mesh); free(index);
    for (i = 0; i < 4; i++) gl.VertexAttribPointer(i, i < 2 ? 3 : i == 2 ? 4 : 1, GL_FLOAT, 0, sizeof *mesh, (void *)(size_t)(i < 3 ? i * 12 : 40));
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(4 + i, 4, GL_FLOAT, 0, sizeof *thing, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(4 + i, 1); }
    for (i = 0; i < 6; i++) gl.EnableVertexAttribArray(i);
    for (k = 0; k < ROCK_KINDS; k++) most += rock_model[k].count * 4;
    parts = calloc((size_t)most, sizeof *parts); for (k = 0; k < ROCK_KINDS; k++) { piece_first[k] = np; np += cut_up(k, parts + np); } piece_first[ROCK_KINDS] = np;
    gl.GenVertexArrays(1, &vao2); gl.GenBuffers(1, &vbo2); gl.BindVertexArray(vao2); gl.BindBuffer(GL_ARRAY_BUFFER, vbo2); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *parts * np, parts, GL_STATIC_DRAW); free(parts);
    for (i = 0; i < 4; i++) gl.VertexAttribPointer(i, i < 2 ? 3 : i == 2 ? 4 : 1, GL_FLOAT, 0, sizeof *parts, (void *)(size_t)(i < 3 ? i * 12 : 40));
    gl.VertexAttribPointer(6, 4, GL_FLOAT, 0, sizeof *parts, (void *)offsetof(corner_t, piece));
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(4 + i, 4, GL_FLOAT, 0, sizeof *thing, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(4 + i, 1); }
    for (i = 0; i < 7; i++) gl.EnableVertexAttribArray(i);
    rt_log("stones: %d corners, %d of pieces\n", n, np);
    done = 1; return 1;
}
static GLuint vao3, vbo3, ibo3; static int made_up;
static void lumber_all(void) {       /* the forest's wood */
    int k; if (!nmade) return;
    gl.BindVertexArray(vao3); for (k = 0; k < nmade; k++) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, made[k].first, made[k].count, 1, (GLuint)k);
}
static void lumber_up(void) {
    const wood_t *w; int n, i; float (*in)[8]; nmade = lumber_things(&made, &w, &n); if (!nmade || made_up == n) return;
    if (!vao3) { gl.GenVertexArrays(1, &vao3); gl.GenBuffers(1, &vbo3); gl.GenBuffers(1, &ibo3); }
    gl.BindVertexArray(vao3); gl.BindBuffer(GL_ARRAY_BUFFER, vbo3); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *w * n, w, GL_STATIC_DRAW); made_up = n;
    for (i = 0; i < 4; i++) gl.VertexAttribPointer(i, i < 2 ? 3 : i == 2 ? 4 : 1, GL_FLOAT, 0, sizeof *w, (void *)(size_t)(i < 3 ? i * 12 : 40));
    gl.VertexAttribPointer(6, 4, GL_FLOAT, 0, sizeof *w, (void *)offsetof(wood_t, piece));
    in = malloc(sizeof *in * (size_t)nmade); for (i = 0; i < nmade; i++) { memcpy(in[i], made[i].root, 16); memcpy(in[i] + 4, made[i].own, 16); }
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo3); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *in * nmade, in, GL_STATIC_DRAW); free(in);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(4 + i, 4, GL_FLOAT, 0, 32, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(4 + i, 1); }
    for (i = 0; i < 7; i++) gl.EnableVertexAttribArray(i);
}
static void all(void) {
    int k; if (!nseen) return;
    gl.BindVertexArray(vao);
    for (k = 0; k < ROCK_KINDS; k++) if (first[k + 1] > first[k]) gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, rock_model[k].count, GL_UNSIGNED_INT, (void *)(size_t)(rock_model[k].index * 4), first[k + 1] - first[k], first[k]);
    gl.BindVertexArray(vao2);
    for (k = 0; k < ROCK_KINDS; k++) if (bits[k + 1] > bits[k]) gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, piece_first[k], piece_first[k + 1] - piece_first[k], bits[k + 1] - bits[k], bits[k]);
}
void stones_sunpass(const float *m) {
    if (!nseen && !nmade) return;
    gl.UseProgram(dprog); gl.Uniform1f(gl.GetUniformLocation(dprog, "u_snowy"), snow_ready() ? thaw_small() : 0.0f); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); all(); lumber_all();
}
void stones_draw(const view_t *v, int sunny, int trees, int rain) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int i, snowy = snow_ready() != 0; GLuint p; float eye[3], round_[ROCK_KINDS];
    if (!nseen && !nmade) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    for (i = 0; i < ROCK_KINDS; i++) round_[i] = what[i].round;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
    for (i = 0; i < 2; i++) {
        p = i ? prog[snowy] : sprog; if (i && snowy) snow_uniforms(p, v, sunny, trees); else gl.UseProgram(p);
        gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h);
        if (!i && !snowy && nseen) { gl.Uniform1fv(gl.GetUniformLocation(p, "u_round"), ROCK_KINDS, round_); gl.BindVertexArray(vao); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE); gl.DepthMask(0); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, nseen, 0); gl.Disable(GL_BLEND); gl.DepthMask(1); }
    }
    gl.Uniform3f(gl.GetUniformLocation(p, "u_eye"), eye[0], eye[1], eye[2]);
    if (sunny) sun_uniforms(p); else gl.Uniform4f(gl.GetUniformLocation(p, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(p); else gl.Uniform1i(gl.GetUniformLocation(p, "u_trees"), 0);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_from"), s[0], s[1], s[2]); gl.Uniform4f(gl.GetUniformLocation(p, "u_kind"), (RD16(SEASON) & 3) == 2 ? 1.0f : 0.0f, rain ? 1.0f : wet_plants(), 1.0f / v->s, snowy ? 0.35f : 1.0f); gl.Uniform1f(gl.GetUniformLocation(p, "u_snowy"), snowy ? thaw_small() : 0.0f);
    gl.Uniform1i(gl.GetUniformLocation(p, "u_shadows"), sunny ? 0 : glr_nshadow); if (!sunny && glr_nshadow) gl.Uniform4fv(gl.GetUniformLocation(p, "u_shadow"), glr_nshadow, glr_shadow[0]);
    gl.Uniform1f(gl.GetUniformLocation(p, "u_tone"), 1); all();
    if (nmade) { gl.Uniform1f(gl.GetUniformLocation(p, "u_tone"), 0.66f); lumber_all(); }
}
