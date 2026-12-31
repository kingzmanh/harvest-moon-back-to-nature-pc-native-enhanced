/* Shadows of what is flat: people, animals, stones, weeds. The game shows them as
 * pictures that face the camera and puts a round dot under whoever walks. While the
 * sun shines (sun.c) the dots are left out, and each picture stands upright on its
 * place like a card turned towards the sun; what the sun sees of the cards is one more
 * shadow map, so everyone throws his own outline. */
#include <math.h>
#include <string.h>
#include "sun.h"
#include "flats.h"
#include "lights.h"
#include "rooms.h"
#include "smooth.h"

int port_flats = 1;                 /* hmbtn.ini: 0 the round dots, 1 real shadows */
#define MAX_FLATS 512
#define SOLE 4.0f                   /* the soles are so many dots below the middle of the round dot */
#define HELD 110.0f                 /* higher above the ground than this it is carried */
typedef struct { glr_vtx_t v[6]; int nv, dot; u32 page; float away, cx, cy, x0, x1, y0, y1; } flat_t;
static flat_t flat[MAX_FLATS]; static int nflat;
static struct { int wait; float cx, cy; } dot;
static float last_x, last_y; static int had_dot, missed;
static wall_t *cards; static int cap; static float feet[24][4]; static int nfeet;

void flats_begin(void) { nflat = 0; dot.wait = had_dot = missed = 0; }

/* a round dot in the console's picture: 1 leave it out, a real shadow takes its place */
int flats_dot(float cx, float cy) {
    if (!port_flats || !(sun_ready() || rooms_ready())) return 0;
    if (had_dot && last_x == cx && last_y == cy) return 1;          /* the second half of the same square */
    if (dot.wait) missed++;
    had_dot = 1; last_x = dot.cx = cx; last_y = dot.cy = cy; dot.wait = 8;
    return 1;
}

/* every other triangle of the scene: the flat pictures are kept. What comes right after a dot belongs to it. */
/* the sparks a hammer strikes shine themselves: all their colours lie between flame red and yellow */
static int sparks(const glr_prim_t *p) { int i; if (p->depth) return 0; for (i = 1; i < 16; i++) { u16 c = vram[(p->cluty & 511) * 1024 + ((p->clutx + i) & 1023)]; if ((c & 31) < 26 || (c >> 10 & 31) > 9) return 0; } return 1; }
void flats_part(const glr_vtx_t *v, const glr_prim_t *p) {
    float x0, x1, y0, y1, w; int k; flat_t *f = nflat ? &flat[nflat - 1] : 0; u32 page;
    if (!port_flats || !p->textured || p->semi || (v[0].z > 0 && v[1].z > 0 && v[2].z > 0) || !(sun_ready() || lights_ready() || rooms_ready())) return;
    x0 = fminf(fminf(v[0].x, v[1].x), v[2].x); x1 = fmaxf(fmaxf(v[0].x, v[1].x), v[2].x); y0 = fminf(fminf(v[0].y, v[1].y), v[2].y); y1 = fmaxf(fmaxf(v[0].y, v[1].y), v[2].y);
    for (k = 0; k < 3; k++) if ((v[k].x != x0 && v[k].x != x1) || (v[k].y != y0 && v[k].y != y1)) return;
    if (x1 - x0 < 4 || y1 - y0 < 4) return;
    page = (u32)(p->tpx / 64) | (u32)(p->tpy / 256 & 1) << 4 | (u32)(p->tpy >= 512) << 11 | (u32)p->depth << 7 | (u32)(p->clutx / 16) << 16 | (u32)p->cluty << 22 | (u32)(glr_faded() / 4) << 12;
    if (f && f->nv == 3 && f->page == page && f->x0 == x0 && f->x1 == x1 && f->y0 == y0 && f->y1 == y1) { for (k = 0; k < 3; k++) f->v[f->nv++] = v[k]; return; }
    if (nflat == MAX_FLATS || sparks(p) || coop_sparks(p)) return;
    f = &flat[nflat++];
    f->nv = 0; f->dot = 0; f->page = page; f->away = glr_list_index * 16.0f + 8.0f; f->x0 = x0; f->x1 = x1; f->y0 = y0; f->y1 = y1;
    for (k = 0; k < 3; k++) f->v[f->nv++] = v[k];
    if (dot.wait) {
        dot.wait--; w = fmaxf((x1 - x0) / 2, 14);
        if (fabsf((x0 + x1) / 2 - dot.cx) <= w && y1 > dot.cy - 8 && y0 < dot.cy) { f->dot = 1; f->cx = dot.cx; f->cy = dot.cy; dot.wait = 0; }
        else if (!dot.wait) missed++;
    }
}

/* the farm is flat; elsewhere the ground is as high as it is where the picture stands: near q, the distance the game sorts it by */
float flats_ground(const float *eye, const float *d, float q) {
    int i; float g = q, y; if (on_farm() || d[1] < 1e-3f) return -eye[1] / d[1];
    if (rooms_ready()) return rooms_ground(eye, d, q);
    for (i = 0; i < 4; i++) { y = land_height(eye[0] + d[0] * g, eye[2] + d[2] * g, eye[1] + d[1] * q); g += ((y - eye[1]) / d[1] - g) * (i ? 0.8f : 1.0f); if (fabsf(g - q) > 0.45f) return q; }
    return g;
}

/* the cards, in the world */
static int cards_to(const view_t *v, const float *at, float reach, const wall_t **out) {
    static int log_on = -1; float eye[3], side[2], l; int i, j, k, n = 0;
    if (log_on < 0) log_on = getenv("HMBTN_FLATLOG") != 0;
    if (log_on && (missed || dot.wait)) rt_log("flats: a dot without a picture at blank %u\n", vblank_count);
    *out = 0; nfeet = 0;
    if (!port_flats || !nflat) return 0;
    if (cap < nflat * 6) { cap = nflat * 6 + 600; cards = (wall_t *)realloc(cards, sizeof *cards * cap); }
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    l = fmaxf(hypotf(sun_dir[0], sun_dir[2]), 1e-3f); side[0] = sun_dir[2] / l; side[1] = -sun_dir[0] / l;
    if (side[0] * v->m[0] + side[1] * v->m[2] < 0) { side[0] = -side[0]; side[1] = -side[1]; }       /* its right is right in the picture */
    for (j = 0; j < nflat; j++) {
        flat_t *f = &flat[j]; float s[3], d[3], foot[3], g, h = f->y1 - f->y0, mx = (f->x0 + f->x1) / 2, low, tall, half; int rect;
        if (f->nv != 6) continue;
#define RAY(px, py) (s[0] = (px) + glr_margin - v->ox, s[1] = (py) - v->oy, s[2] = v->h)
#define TURN() for (i = 0; i < 3; i++) d[i] = v->back[i] * s[0] + v->back[3 + i] * s[1] + v->back[6 + i] * s[2]
        if (f->dot) { low = (f->y1 - f->cy - SOLE) / h; RAY(f->cx, f->cy); } else { low = 0.3f; RAY(mx, f->y1 - 0.3f * h); }
        TURN();
        if (d[1] < 1e-3f) continue;
        g = flats_ground(eye, d, f->away / v->h);          /* on the ground */
        if (!f->dot) {
            float q = f->away / v->h, up; RAY(mx, f->y1); TURN(); up = on_farm() ? -(eye[1] + d[1] * q) : rooms_ready() ? d[1] * (rooms_ground(eye, d, q) - q) : land_height(eye[0] + d[0] * q, eye[2] + d[2] * q, eye[1] + d[1] * q) - (eye[1] + d[1] * q);
            if (up > HELD) { g = q; low = 0; if (up > 700) continue; } else { RAY(mx, f->y1 - 0.3f * h); TURN(); }
        }
        for (i = 0; i < 3; i++) foot[i] = eye[i] + d[i] * g;
        if (f->dot && nfeet < 24) { memcpy(feet[nfeet], foot, sizeof foot); feet[nfeet++][3] = fmaxf((f->x1 - f->x0) * g * 0.42f, 60); }
        if (at) {           /* a lamp: each card is turned towards it */
            float a = foot[0] - at[0], b = foot[2] - at[2]; l = hypotf(a, b); if (l > reach || l < 1) continue;
            side[0] = b / l; side[1] = -a / l; if (side[0] * v->m[0] + side[1] * v->m[2] < 0) { side[0] = -side[0]; side[1] = -side[1]; }
        }
        { static int every = -1; if (every < 0) every = getenv("HMBTN_FLATLOG") && atoi(getenv("HMBTN_FLATLOG")) == 2; if (every && !at) rt_log("card %u %d %d %08x %.1f %.1f %.1f %.1f %.1f\n", vblank_count, smooth_mid, f->dot, f->page, foot[0], foot[1], foot[2], mx, f->y1); }       /* tests: where every shadow stands in every picture */
        tall = f->dot ? h * g / fmaxf(fabsf(v->m[4]), 0.3f) : h * g;        /* who walks stands upright and is seen from above; a stone is as high as it looks */
        half = 0.5f; for (rect = 1, k = 0; k < 6; k++) if (fabsf(fabsf(f->v[k].u - f->v[0].u) - fabsf(f->v[k].x - f->v[0].x)) > 0.1f) rect = 0;
        if (rect) half = 0;                             /* a plain copy goes from edge to edge, a square from the middle of its first dot */
        for (k = 0; k < 6; k++) {
            float a = (f->v[k].x - (f->dot ? f->cx : mx)) * g, b = ((f->y1 - f->v[k].y) / h - low) * tall;
            cards[n++] = (wall_t){ foot[0] + side[0] * a, foot[1] - b, foot[2] + side[1] * a, f->v[k].u + half, f->v[k].v + half, f->page };
        }
        if (log_on && vblank_count % 500 < 2) rt_log("flats: %.0f..%.0f %.0f..%.0f dot %d at %.0f %.0f %.0f tall %.0f rect %d page %08x uv %.0f %.0f %.0f %.0f\n", f->x0, f->x1, f->y0, f->y1, f->dot, foot[0], foot[1], foot[2], tall, rect, f->page, f->v[0].u, f->v[0].v, f->v[5].u, f->v[5].v);
    }
    *out = cards;
    return n;
}
int flats_feet(float (*out)[4], int most) { int n = nfeet < most ? nfeet : most; memcpy(out, feet, sizeof *feet * n); return n; }
int flats_cards(const view_t *v, const wall_t **out) { return cards_to(v, 0, 0, out); }
int flats_cards_at(const view_t *v, const float *at, float reach, const wall_t **out) { return cards_to(v, at, reach, out); }
