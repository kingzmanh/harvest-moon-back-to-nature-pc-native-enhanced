/* What lies about on the mountain. The game keeps it in lists, one for every place, and
 * shows each thing as a small picture; those that we have as models (stones, branches,
 * logs, stumps, weeds) are noted here instead, for stones.c and weeds.c to draw. The apples
 * under the farm's tree are in such a list too (apples.c). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "items.h"
#include "stones.h"
#include "weeds.h"
#include "apples.h"
#include "wild.h"
#define SEASON 0x80070CF2u        /* 0 spring .. 3 winter */
#define KNOWN  0x800F5D04u        /* what the game asks on the mountain which picture a thing has */
#define KNOWN_FARM 0x800F6118u    /* and on the farm */
#define APPLE 0x57
#define MOST 128
static item_t next[MOST], shown[MOST]; static int nnext, nshown, place = -1;

int items_here(const item_t **list) { *list = shown; return place == RD16(AREA_PLACE) && outdoors() && !on_farm() ? nshown : 0; }
void o11_800f5944_orig(void); void o11_800f5bc0_orig(void);
OVL_HOOK(11, 800f5944, estate_search_run) { nnext = 0; apples_list(0, 0, 0, 0); wild_list(0, 0, 0, 0); o11_800f5944_orig(); memcpy(shown, next, sizeof *next * (size_t)nnext); if (nnext != nshown || place != RD16(AREA_PLACE)) { int i; rt_log("items: %d of ours at place %d:", nnext, RD16(AREA_PLACE)); for (i = 0; i < nnext; i++) rt_log(" %02X %.0f,%.0f,%.0f", next[i].code, next[i].x - 150, next[i].y, next[i].z + 150); rt_log("\n"); } nshown = nnext; place = RD16(AREA_PLACE); }
OVL_HOOK(11, 800f5bc0, estate_search_records) {     /* how many, the list, which picture; 24 bytes each: place, thing, when it is there, -, x, y, z */
    int n = (s32)A0, i, k = 0, bit = 2 << (RD16(SEASON) & 3) | 1; u32 list = A1, off[MOST];
    if (getenv("HMBTN_WILD") && outdoors()) { u16 want[8]; int m = 0, w = 0; const char *e = getenv("HMBTN_WILD"); while (m < 8 && *e) { want[m++] = (u16)strtol(e, (char **)&e, 16); if (*e == ',') e++; }       /* tests: other wild things in their places */
        for (i = 0; i < n && i < 400; i++) { u32 r = list + (u32)i * 24; int c = RD16(r + 2); if (c >= 0x51 && c <= 0x5F && RD16(r) == RD16(AREA_PLACE)) { WR16(r + 2, want[w++ % m]); WR16(r + 4, RD16(r + 4) | 31); } } }
    if (A2 == KNOWN && outdoors() && !on_farm()) for (i = 0; i < n && i < 400; i++) {
        u32 r = list + (u32)i * 24; int code = RD16(r + 2);
        if ((RD16(r + 4) & bit) != bit || RD16(r) != RD16(AREA_PLACE) || nnext == MOST || !(stones_take((u32)code) || (code == 0x40 && weeds_ready()))) continue;
        next[nnext].code = code; next[nnext].x = (float)(s32)RD32(r + 8) + 150; next[nnext].y = (float)(s32)RD32(r + 12); next[nnext++].z = (float)(s32)RD32(r + 16) - 150;
        WR16(r + 4, RD16(r + 4) & ~1); off[k++] = r + 4;
    }
    if ((A2 == KNOWN || A2 == KNOWN_FARM) && apples_ready()) for (i = 0; i < n && i < 400 && k < MOST; i++) {
        u32 r = list + (u32)i * 24; if (RD16(r + 2) != APPLE || (RD16(r + 4) & bit) != bit || RD16(r) != RD16(AREA_PLACE)) continue;
        apples_list(1, (float)(s32)RD32(r + 8) + 150, (float)(s32)RD32(r + 12), (float)(s32)RD32(r + 16) - 150); WR16(r + 4, RD16(r + 4) & ~1); off[k++] = r + 4;
    }
    if (outdoors()) for (i = 0; i < n && i < 400 && k < MOST; i++) {        /* wild flowers and mushrooms, in the town's flower beds too */
        u32 r = list + (u32)i * 24; int code = RD16(r + 2); if ((RD16(r + 4) & bit) != bit || RD16(r) != RD16(AREA_PLACE) || !wild_known(code)) continue;
        wild_list(code, (float)(s32)RD32(r + 8) + 150, (float)(s32)RD32(r + 12), (float)(s32)RD32(r + 16) - 150); WR16(r + 4, RD16(r + 4) & ~1); off[k++] = r + 4;
    }
    o11_800f5bc0_orig();
    while (k--) WR16(off[k], RD16(off[k]) | 1);
}
int item_lie(const view_t *v, const item_t *it, const float *pin, const float *foot, const float *eye, float *at, float *dot) {
    float p[3] = { it->x, it->y - 100, it->z }, c[3], s[3], d[3], q = 0, y = it->y; int j, k;
    for (j = 0; j < 3; j++) c[j] = v->m[j * 3] * p[0] + v->m[j * 3 + 1] * p[1] + v->m[j * 3 + 2] * p[2] + v->t[j];
    if (c[2] < v->h * 0.5f) return 0;
    s[0] = c[0] * v->h / c[2]; s[1] = c[1] * v->h / c[2]; s[2] = v->h;
    if (v->ox + s[0] < v->x1 - 110 || v->ox + s[0] > v->x2 + 110 || v->oy + s[1] < v->y1 - 80 || v->oy + s[1] > v->y2 + 80) return 0;        /* a little beside the picture too: their shadows */
    s[0] += foot[0] - pin[0]; s[1] += foot[1] - pin[1];
    for (j = 0; j < 3; j++) d[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
    if (d[1] < 1e-3f) return 0;
    for (k = 0; k < 4; k++) { q = (y - eye[1]) / d[1]; y = land_height(eye[0] + d[0] * q, eye[2] + d[2] * q, it->y); }     /* the ground may slope */
    q = (y - eye[1]) / d[1]; at[0] = eye[0] + d[0] * q; at[1] = y; at[2] = eye[2] + d[2] * q; *dot = q; return 1;
}

/* The game keeps two rows of nine pictures of things in the video memory: which thing, where, how large. */
#define CELL_ID 0x800A0494u
#define CELL    0x800A04B8u         /* 30 bytes each: x / 4 and y in the page, the same of the broken one, width, height, the same of the broken one, four offsets, the place of the colours */
static struct { int id, w, h; float x, y; } known_[8]; static int nknown;      /* pictures of stone and wood that have a foot of their own */
void hand_known(int id, int w, int h, float x, float y) { int i; if (!id) return; for (i = 0; i < nknown; i++) if (known_[i].id == id && known_[i].w == w && known_[i].h == h) return; if (nknown < 8) { known_[nknown].id = id; known_[nknown].w = w; known_[nknown].h = h; known_[nknown].x = x; known_[nknown++].y = y; } }
int hand_foot(int id, s16 *foot) {           /* from the hands to where the picture of this thing ends below: across in half dots, down in dots */
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at); u32 k, c; int i, j, x0, x1 = 0, y1 = 0;
    for (k = 0; k < 18; k++) if (RD16(CELL_ID + k * 2) == (u16)id) {
        int w, h, page, clut; c = CELL + k * 30; w = RD16(c + 8); h = RD16(c + 10); page = RD16(c + 24) >= 1008 ? 15 : 13; clut = RD16(c + 24) / 16 | RD16(c + 26) << 6; if (w > 64 || h > 64) return 0;
        for (i = 0; i < nknown; i++) if (known_[i].id == id && known_[i].w == w && known_[i].h == h) { foot[0] = (s16)((s16)RD16(c + 16) * 2 + (int)floorf(known_[i].x * 2 + 0.5f)); foot[1] = (s16)((s16)RD16(c + 18) + (int)floorf(known_[i].y + 0.5f) + 0); return 1; }
        for (x0 = w, j = 0; j < h; j++) for (i = 0; i < w; i++) if (texel_at(page, clut, RD16(c) * 4 + i, RD16(c + 2) + j, 0)) { if (i < x0) x0 = i; if (i >= x1) x1 = i + 1; y1 = j + 1; }
        if (x1 <= x0) return 0;
        foot[0] = (s16)((s16)RD16(c + 16) * 2 + x0 + x1); foot[1] = (s16)((s16)RD16(c + 18) + y1); return 1;
    }
    return 0;
}
int hand_code(const glr_vtx_t *v, const glr_prim_t *p, int *broken, float *foot) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    int k, q, i, j, u0, v0, w, h, page, clut;
    { extern int coop_hand(const glr_vtx_t *, const glr_prim_t *, float *); if (p->tpy >= 512) { *broken = 0; return coop_hand(v, p, foot); } }      /* in the other player's hands */
    if (!p->textured || p->semi || p->depth || v[0].z > 0 || p->cluty < 251 || p->cluty > 255 || p->clutx < 832) return 0;
#define LOW(q) fminf(fminf(v[0].q, v[1].q), v[2].q)
#define HIGH(q) fmaxf(fmaxf(v[0].q, v[1].q), v[2].q)
    u0 = (int)LOW(u); v0 = (int)LOW(v); w = (int)HIGH(u) - u0; h = (int)HIGH(v) - v0;
    for (k = 0; k < 18; k++) {
        u32 c = CELL + (u32)k * 30; int id = RD16(CELL_ID + (u32)k * 2);
        if (!id || RD16(c + 24) != p->clutx || RD16(c + 26) != p->cluty) continue;
        for (q = 0; q < 2; q++) if (RD16(c + (u32)q * 4) * 4 == u0 && RD16(c + (u32)q * 4 + 2) == v0 && RD16(c + 8 + (u32)q * 4) == w && RD16(c + 10 + (u32)q * 4) == h) {
            int x0 = w, x1 = 0, y1 = 0;
            page = p->tpx / 64 | p->tpy / 256 << 4; clut = p->clutx / 16 | p->cluty << 6;
            for (j = 0; j < h; j++) for (i = 0; i < w; i++) if (texel_at(page, clut, u0 + i, v0 + j, 0)) { if (i < x0) x0 = i; if (i >= x1) x1 = i + 1; y1 = j + 1; }
            if (x1 <= x0) return 0;
            *broken = q; foot[0] = LOW(x) + (x0 + x1) * 0.5f; foot[1] = LOW(y) + (float)y1 - 0.5f; return id;
        }
    }
    return 0;
}
