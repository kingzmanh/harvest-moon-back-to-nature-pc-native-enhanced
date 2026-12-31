/* Sixty pictures a second. The game thinks and draws thirty times a second, and a finished picture used to
 * lie there for two blanks before anybody saw it. In that time a second one is made of the same lists: the
 * way everything stood half way between the last picture and this one. First that one is shown, a blank later
 * the game's own. Nothing of the game runs faster, and its own picture is seen one blank sooner than before.
 *
 * Half way: the camera stands between its two places. A corner whose exact place is known (gte.c) goes back
 * into the scene and through that camera. People, animals and things are flat pictures in whole dots; each
 * was put where a point of the scene lies on the screen, so those points are kept, found again in the last
 * picture, and the flat picture goes half of its way back. Windows and letters stay.
 *
 * The horse race and the dog race have no scene at all, only flat pictures that are put side by side: there
 * every picture is known with the place it was given, and goes half of the way back to where it was before. */
#include <math.h>
#include "glr.h"
#include "smooth.h"
int games_racing(void); void sun_between_end(void);

int port_sixty = 1;         /* hmbtn.ini: 1 sixty pictures a second, 0 thirty as on the console */
int smooth_mid;             /* the picture between is being drawn */
float smooth_dx, smooth_dy; /* so far the flat picture that is drawn now lies from its place */

#define FRAME   RD32(0x8005E3C0u)
#define PUT_ENV RD32(GP + 4)        /* the game lets every picture have its own half of the screen memory */
#define HERO    0x80071B00u
#define POINTS  6000
#define PUTS    600
#define FLAT    2               /* side_t.model: a scene of flat pictures only */

typedef struct { s16 w[3], x, y; u16 used; u32 ra, who, from, from2; } point_t;       /* a point of the scene, where it lies on the screen, who asked, and the packets from there on belong to it */
typedef struct { u32 who, ra, from, to, from2, to2; s16 x, y; } put_t;       /* a flat picture (whose, who asked), the packets that it became, and its place */
typedef struct { put_t put[PUTS]; int nput; point_t p[POINTS]; int n; gte_camera_t cam; int has_cam, model; u32 area, number, idx; } side_t;
static side_t side[2]; static int cur; static u32 number;
static gte_camera_t mid_cam; static float turn_[9], move_[3];       /* from this picture's view into the one between */
static struct { s16 dx, dy; u8 done, found; } way[POINTS]; static struct { s16 dx; s16 dy; u8 done; } back[PUTS]; int smooth_race;             /* the picture between of a race of flat pictures: they lie in another list */
#define flat smooth_race
static u32 owed_at, drawn_at, drawn_number; static int owed, second; static u32 begun;
static s32 hero_was[3]; static u32 hero_number;
static int log_on = -1; static u32 n_mid, n_plain, why[10];

/* ------------------------------------------------------------ while the game puts a picture together */
void smooth_begin(void) {           /* a new one: main_frame_begin (wide.c) */
    cur ^= 1; side[cur].n = side[cur].nput = 0; side[cur].has_cam = side[cur].model = 0; side[cur].area = 0; side[cur].number = ++number; side[cur].idx = RD32(0x8005E3A4u) & 1;
}
void smooth_area(u32 tmd) {         /* the area's own model is drawn, the camera is set (grass.c) */
    side_t *s = &side[cur]; if (s->model) return; gte_camera(&s->cam); s->has_cam = s->model = 1; s->area = tmd;
}
static u32 asks, asks_ra;
void f_8001dfd4_orig(void); void o11_800f5888_orig(void);
OVL_HOOK(11, 800f5888, estate_point_project) { asks = S0; asks_ra = RA; o11_800f5888_orig(); asks_ra = 0; }
HOOK_FN(8001dfd4, gte_project_vertex) {
    side_t *s = &side[cur]; point_t *p; u32 v = A1, ra = asks_ra ? asks_ra : RA, who = asks_ra ? asks : S0, xy; s16 w[3];
    w[0] = (s16)RD16(v); w[1] = (s16)RD16(v + 2); w[2] = (s16)RD16(v + 4);
    f_8001dfd4_orig(); if (!V0 || !gpu_gl || s->n >= POINTS) return;
    if (!s->has_cam) { gte_camera(&s->cam); s->has_cam = 1; }
    xy = gte_read(14); p = &s->p[s->n++]; memcpy(p->w, w, sizeof w); p->x = (s16)xy; p->y = (s16)(xy >> 16); p->used = 0; p->ra = ra; p->who = who;
    p->from = RD32(FRAME + 0x118) & 0xFFFFFF; p->from2 = RD32(0x800A4060u) & 0xFFFFFF;
}

/* the races of flat pictures: the horses (17) and the dogs (23). Their backdrop is drawn: such a scene it is */
void o17_800ba808_orig(void); void o23_800babd8_orig(void);
static void flat_scene(u32 which) { if (!side[cur].model) { side[cur].model = FLAT; side[cur].area = which; } }
OVL_HOOK(17, 800ba808, mg1_draw_background) { flat_scene(17); o17_800ba808_orig(); }
OVL_HOOK(23, 800babd8, mg4_draw_backdrop) { flat_scene(23); o23_800babd8_orig(); }
static int in_race(void) { return gpu_gl && port_sixty && (side[cur].model == FLAT || side[cur ^ 1].model == FLAT); }
static void put(void (*draw)(void), u32 who, u32 x, u32 y) {
    side_t *s = &side[cur]; put_t *p; u32 ra = RA; if (!in_race() || s->nput >= PUTS) { draw(); return; }
    p = &s->put[s->nput++]; p->who = who; p->ra = ra; p->x = (s16)x; p->y = (s16)y; p->from = RD32(FRAME + 0x118) & 0xFFFFFF; p->from2 = RD32(0x800A4060u) & 0xFFFFFF;
    draw(); p->to = RD32(FRAME + 0x118) & 0xFFFFFF; p->to2 = RD32(0x800A4060u) & 0xFFFFFF;
}
void f_80015ee8_orig(void); void f_80015f80_orig(void); void f_800248e8_orig(void);
HOOK_FN(80015ee8, anim_draw_sprt_cursor) { put(f_80015ee8_orig, A1, RD32(SP + 16), RD32(SP + 20)); }
HOOK_FN(80015f80, anim_draw_ft4_cursor) { put(f_80015f80_orig, A1, RD32(SP + 16), RD32(SP + 20)); }
HOOK_FN(800248e8, shadow_draw_at) { put(f_800248e8_orig, 0, A1, A2); }

/* ------------------------------------------------------------ the picture between */
static void eye_of(const gte_camera_t *c, float back[9], float eye[3]) {
    const float *a = c->r[0]; float det; int i, k;
    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) { int p = (i + 1) % 3, q = (i + 2) % 3, r = (k + 1) % 3, w = (k + 2) % 3; back[k * 3 + i] = a[p * 3 + r] * a[q * 3 + w] - a[p * 3 + w] * a[q * 3 + r]; }
    det = a[0] * back[0] + a[1] * back[3] + a[2] * back[6]; if (fabsf(det) < 1e-6f) det = 1; for (i = 0; i < 9; i++) back[i] /= det;
    for (i = 0; i < 3; i++) eye[i] = -(back[i * 3] * c->t[0] + back[i * 3 + 1] * c->t[1] + back[i * 3 + 2] * c->t[2]);
}
static int on(void) { static int t = -1; if (t < 0) t = getenv("HMBTN_SIXTY") != 0; return port_sixty && gpu_gl && (!timers_turbo || t); }        /* fast tests: a step's time is made up there, and leaves no room for a second picture */
/* 0: there is one; else why not */
static int between(void) {
    side_t *a = &side[cur ^ 1], *b = &side[cur]; float ba[9], bb[9], ea[3], eb[3], e[3]; int i, k, j;
    { extern int gpu_skip; if (!on() || gpu_skip) return 1; }
    if (PUT_ENV != 1 || gpu.disp_rgb24 || !RD8(FRAME + 24)) return 2;     /* one picture melts into the next, or a film */
    if (!a->model || !b->model) return 3;         /* a menu, a page */
    if (b->number != a->number + 1 || drawn_number != a->number || vblank_count - drawn_at > 8) return 4;
    if (a->area != b->area) return 5;
    if (!timers_turbo && (s32)(vblank_count - begun) >= 2) return 6;         /* it needed longer than there is time: this once only the game's own */
    if ((flat = b->model == FLAT)) return 0;
    eye_of(&a->cam, ba, ea); eye_of(&b->cam, bb, eb);
    for (i = 0; i < 9; i++) if (fabsf(a->cam.r[i / 3][i % 3] - b->cam.r[i / 3][i % 3]) > 0.06f) return 7;
    if (fabsf(ea[0] - eb[0]) + fabsf(ea[1] - eb[1]) + fabsf(ea[2] - eb[2]) > 700 || fabsf(a->cam.h - b->cam.h) > 60) return 7;       /* a cut */
    mid_cam = b->cam;
    for (i = 0; i < 9; i++) mid_cam.r[i / 3][i % 3] = (a->cam.r[i / 3][i % 3] + b->cam.r[i / 3][i % 3]) / 2;
    mid_cam.h = (a->cam.h + b->cam.h) / 2; mid_cam.ofx = (a->cam.ofx + b->cam.ofx) / 2; mid_cam.ofy = (a->cam.ofy + b->cam.ofy) / 2;
    for (i = 0; i < 3; i++) e[i] = (ea[i] + eb[i]) / 2;
    for (i = 0; i < 3; i++) { mid_cam.t[i] = 0; for (k = 0; k < 3; k++) mid_cam.t[i] -= mid_cam.r[i][k] * e[k]; }
    { static int still = -1; if (still < 0) still = getenv("HMBTN_MIDSTILL") != 0; if (still) mid_cam = b->cam; }       /* tests: it must be the very same picture */
    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) { turn_[i * 3 + k] = 0; for (j = 0; j < 3; j++) turn_[i * 3 + k] += mid_cam.r[i][j] * bb[j * 3 + k]; }
    for (i = 0; i < 3; i++) { move_[i] = mid_cam.t[i]; for (k = 0; k < 3; k++) move_[i] -= turn_[i * 3 + k] * b->cam.t[k]; }
    return 0;
}
void smooth_camera(gte_camera_t *c) {       /* what somebody saw this picture through (the area, or a thing with a place of its own): how it is half way */
    gte_camera_t o = *c; int i, j, k; if (flat) return;
    for (i = 0; i < 3; i++) { c->t[i] = move_[i]; for (k = 0; k < 3; k++) { c->t[i] += turn_[i * 3 + k] * o.t[k]; c->r[i][k] = 0; for (j = 0; j < 3; j++) c->r[i][k] += turn_[i * 3 + j] * o.r[j][k]; } }
    c->h = mid_cam.h; c->ofx = mid_cam.ofx; c->ofy = mid_cam.ofy;
}
static int in_env; void smooth_env(void) { if (!in_env) glr_shows(0, 0); }        /* somebody else says what is to be seen: a film, a loading picture */
/* a corner whose exact place is known: x, y in the console's dots, z the distance */
void smooth_corner(float *x, float *y, float *z) {
    const gte_camera_t *c = &side[cur].cam; float v[3] = { (*x - c->ofx) * *z / c->h, (*y - c->ofy) * *z / c->h, *z }, q[3]; int i; if (flat) return;
    for (i = 0; i < 3; i++) q[i] = turn_[i * 3] * v[0] + turn_[i * 3 + 1] * v[1] + turn_[i * 3 + 2] * v[2] + move_[i];
    if (q[2] < mid_cam.h * 0.3f) return;
    *x = mid_cam.ofx + q[0] * mid_cam.h / q[2]; *y = mid_cam.ofy + q[1] * mid_cam.h / q[2]; *z = q[2];
}
static void find(int i) {           /* the same point in the last picture */
    const side_t *a = &side[cur ^ 1]; const point_t *p = &side[cur].p[i]; int k, best = -1, pass; float d, least;
    way[i].done = 1; way[i].found = 0;
    for (pass = 0; pass < 2 && best < 0; pass++) {
        int mine = 0, was = 0; const side_t *b = &side[cur];
        if (pass) { for (k = 0; k < b->n && mine < 2; k++) mine += b->p[k].ra == p->ra; for (k = 0; k < a->n && was < 2; k++) was += a->p[k].ra == p->ra; }
        least = !pass || (mine == 1 && was == 1) ? 220 : 90;
        for (k = 0; k < a->n; k++) {
            const point_t *o = &a->p[k]; if (o->ra != p->ra || (!pass && o->who != p->who)) continue;
            d = fabsf((float)(o->w[0] - p->w[0])) + fabsf((float)(o->w[1] - p->w[1])) + fabsf((float)(o->w[2] - p->w[2]));
            if (d < least) { least = d; best = k; if (d == 0) break; }
        }
    }
    if (best >= 0) { way[i].found = 1; way[i].dx = (s16)(a->p[best].x - p->x); way[i].dy = (s16)(a->p[best].y - p->y); if (abs(way[i].dx) > 60 || abs(way[i].dy) > 60) way[i].found = 0; }
}
/* in a race: the picture that this packet belongs to, and where the same one was before. The ground and the
 * fence are one piece laid side by side, the prints one picture for all: the nearest one in the same row it is */
static void race_flat(u32 at) {
    const side_t *a = &side[cur ^ 1], *b = &side[cur]; int i, k;
    for (i = 0; i < b->nput; i++) {
        const put_t *p = &b->put[i]; int least = 48, d; if (!((at >= p->from && at < p->to) || (at >= p->from2 && at < p->to2))) continue;
        if (!back[i].done) {
            back[i].done = 1; back[i].dx = back[i].dy = 0;
            for (k = 0; k < a->nput; k++) { const put_t *o = &a->put[k]; if (o->who != p->who || o->ra != p->ra) continue; d = abs(o->x - p->x) + 4 * abs(o->y - p->y); if (d < least) { least = d; back[i].dx = (s16)(o->x - p->x); back[i].dy = (s16)(o->y - p->y); } }
        }
        smooth_dx = back[i].dx * 0.5f; smooth_dy = back[i].dy * 0.5f; { static int still = -1; if (still < 0) still = getenv("HMBTN_MIDSTILL") != 0; if (still) smooth_dx = smooth_dy = 0; } return;
    }
}
/* a flat picture of the scene's list, its middle at x, y: so far it goes back */
void smooth_flat(u32 src, float x, float y, float distance) {
    const side_t *b = &side[cur]; u32 at = src & 0xFFFFFF, base = 0x200000 + b->idx * 0x100000; int lo = 0, hi = b->n, second_ = at >= base + 0x80000, i, k; float z = distance;
    smooth_dx = smooth_dy = 0; if (flat) { race_flat(at); return; }
    if (at >= base && at < base + 0x100000 && b->n) {
        while (lo < hi) { int m = (lo + hi) / 2; if ((second_ ? b->p[m].from2 : b->p[m].from) <= at) lo = m + 1; else hi = m; }
        for (i = lo - 1, k = 0; i >= 0 && k < 6; i--, k++) {
            const point_t *p = &b->p[i]; if (fabsf(p->x - x) > 90 || fabsf(p->y - y) > 110) continue;
            if (!way[i].done) find(i);
            if (way[i].found) { smooth_dx = way[i].dx * 0.5f; smooth_dy = way[i].dy * 0.5f; { static int still = -1; if (still < 0) still = getenv("HMBTN_MIDSTILL") != 0; if (still) smooth_dx = smooth_dy = 0; } return; }
            x = p->x; y = p->y; break;
        }
    }
    { float a = x, c = y; if (z <= 0) return; smooth_corner(&a, &c, &z); smooth_dx = a - x; smooth_dy = c - y; if (fabsf(smooth_dx) > 60 || fabsf(smooth_dy) > 60) smooth_dx = smooth_dy = 0; }       /* new, or nobody's: as if it stood still */
}

/* ------------------------------------------------------------ when which one is drawn */
static void drawn(void) { int i; if (log_on > 0 && !timers_turbo) { static u64 t; u64 now = time_us(); if (t && now - t > 60000) rt_log("sixty: %d ms since the last picture, blank %u, last step begun at %u\n", (int)((now - t) / 1000), vblank_count, begun); t = now; } drawn_at = vblank_count; drawn_number = side[cur].number; for (i = 0; i < 3; i++) hero_was[i] = (s32)RD32(HERO + (u32)i * 4); hero_number = number; }
void f_80011db0_orig(void);
HOOK_FN(80011db0, main_draw_ots) {
    s32 hero[3]; int i, r;
    if (second) { in_env = 1; f_80011db0_orig(); in_env = 0; drawn(); return; }
    if (log_on < 0) log_on = getenv("HMBTN_SIXTYLOG") != 0;
    owed = 0; r = between(); why[r]++;
    if (log_on && ++n_plain % 300 == 0) rt_log("sixty: blank %u: %u between; off %u, melting %u, no scene %u, not in a row %u, another area %u, late %u, a cut %u; %d points\n", vblank_count, why[0], why[1], why[2], why[3], why[4], why[5], why[6], why[7], side[cur].n);
    if (r) { if (r == 1 || r == 2) glr_shows(0, 0); f_80011db0_orig(); if (r > 2) glr_shows(2, gpu.clip_y1); drawn(); return; }
    for (i = 0; i < side[cur].n; i++) way[i].done = 0;
    for (i = 0; i < side[cur].nput; i++) back[i].done = 0;
    if (log_on && flat && n_mid % 200 == 0) rt_log("sixty: a race of flat pictures, %d of them, blank %u\n", side[cur].nput, vblank_count);
    for (i = 0; i < 3; i++) hero[i] = (s32)RD32(HERO + (u32)i * 4);
    if (!getenv("HMBTN_MIDSTILL") && hero_number + 1 == number && abs(hero[0] - hero_was[0]) + abs(hero[1] - hero_was[1]) + abs(hero[2] - hero_was[2]) < 300) for (i = 0; i < 3; i++) WR32(HERO + (u32)i * 4, (u32)((hero[i] + hero_was[i]) / 2));
    in_env = smooth_mid = 1; f_80011db0_orig(); in_env = smooth_mid = 0; smooth_dx = smooth_dy = 0; n_mid++; sun_between_end();
    for (i = 0; i < 3; i++) WR32(HERO + (u32)i * 4, (u32)hero[i]);
    glr_keep(gpu.clip_y1); owed = 1; owed_at = vblank_count;
    if (getenv("HMBTN_MIDSTILL")) {      /* tests: the camera and everybody stand still between the two, so both must be the same picture */
        int k; in_env = 1; f_80011db0_orig(); in_env = 0; k = glr_same(gpu.clip_y1); drawn(); owed = 0; glr_shows(2, gpu.clip_y1); if (k) rt_log("sixty: blank %u: %d dots differ\n", vblank_count, k); else { static int ok; if (++ok % 100 == 0) rt_log("sixty: %d pictures the same\n", ok); }
    }
}
/* the game waits for the blank n after its last one (hle_etc.c): 1 when that is all done here */
int smooth_wait(u32 *last, u32 n) {
    u32 target = *last + n, until;
    if (!on()) return 0;
    if (log_on < 0) log_on = getenv("HMBTN_SIXTYLOG") != 0;
    until = target;
    if ((s32)(vblank_count - target) >= 0) {        /* later than it should be: the picture comes with the next blank, and the step after it is due when it would have been. A long stop is not made up for */
        until = vblank_count + 1; if (timers_turbo || vblank_count - target > 1 || games_racing()) target = until;        /* in a race for two the other game says when: going after the old beat would mean to be late every time */
    }
    while ((s32)(vblank_count - until) < 0) wait_idle();
    if (owed) {
        while ((s32)(vblank_count - owed_at) < 1) wait_idle();
        second = 1; guest_call(0x80011db0u, 0, 0); second = 0; owed = 0; glr_shows(2, gpu.clip_y1);
        if ((s32)(owed_at - target) > 0) target = owed_at;
    }
    *last = begun = target; return 1;
}
