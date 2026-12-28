/* scene.c: a scene of the story is seen by both. He for whom it begins plays it as he always did. His game writes down
 * which steps of the scene it takes in each picture; the other game, if its player stands in the same area, puts him
 * beside the first one and takes the very same steps. The first one turns the pages and chooses; whatever gives, takes
 * or writes something into the farm's books is done in his game alone.
 * A scene is a list of steps of 16 bytes (see fest.c). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#define PLAYER 0x80071A00u
#define HERO   0x80071B00u
#define PEOPLE 0x80076220u
#define GLOBAL 0x8006C844u
#define ASKED  RD32(0x8006C868u)
#define EVENT_MODE 0x800A0490u
#define PEND   0x8006C868u
#define AREA   0x800A046Cu
#define TARGET 0x800A047Cu
#define STATE  0x800742ACu          /* of the scene: 1 it runs, 2 it is over */
#define BASE   0x801291B0u
#define CURSOR 0x801291B4u
#define STEPNO 0x80129224u
#define VARS   0x80129560u
#define HANDLERS 0x800B975Cu
#define PADS   0x8005E3A8u
#define CHOICE (GP + 560)
#define NVARS 20
#define SPOKEN (PLAYER + 0x22)      /* whom he has just spoken to, -1 */
enum { BEGIN, PICTURE, END, TALKED }; enum { HEAD = 10 };       /* a picture: kind, how many steps, 2 which scene, 2 pages turned, choice, dark, 2 area; then each step: number, 128 done + how many values, those */
enum { NO, RUN, HIS, OWN };         /* a step in the game of him who looks on: left out; done; done as if the first player stood where mine does; see below */
enum { LOCK = 10, TALK_END = 11, ZONE = 56, MESSAGE = 2, WAIT = 3, SPRITE = 5, TARGETED = 8, GLIDE = 9, SETVAR = 19, SETVARS = 20, TRACK = 23, FADE = 27, QUEUE = 50, RECORD = 51, BANK = 59, PLACED = 61, FACING = 64, GLIDEV = 72, MIXED = 81, SETVARB = 88, DIRECTION = 103, NSTEPS = 113 };
static const u8 HOW[NSTEPS] = {
    [0] = RUN, [1] = RUN, [MESSAGE] = OWN, [4] = OWN, [SPRITE] = RUN, [6] = RUN, [7] = HIS, [TARGETED] = OWN, [GLIDE] = RUN, [LOCK] = OWN, [TALK_END] = OWN, [12] = HIS, [SETVAR] = OWN, [SETVARS] = OWN, [TRACK] = OWN,
    [24] = RUN, [25] = RUN, [26] = RUN, [FADE] = OWN, [28] = RUN, [35] = RUN, [37] = RUN, [40] = RUN, [41] = RUN, [42] = RUN, [43] = OWN, [47] = RUN, [QUEUE] = OWN, [RECORD] = RUN, [52] = RUN, [53] = RUN, [54] = HIS,
    [BANK] = RUN, [60] = RUN, [PLACED] = OWN, [FACING] = OWN, [68] = RUN, [70] = RUN, [71] = RUN, [GLIDEV] = RUN, [76] = RUN, [77] = RUN, [78] = RUN, [MIXED] = OWN, [82] = RUN, [83] = HIS, [84] = RUN, [85] = RUN, [86] = RUN,
    [SETVARB] = OWN, [89] = RUN, [90] = RUN, [92] = RUN, [93] = RUN, [DIRECTION] = OWN, [104] = RUN, [107] = RUN, [108] = RUN, [109] = RUN,
};
void o11_800e44d4(void); void o11_800e4568(void); void o11_800e4428(void); void o11_800e6d2c(void); void o11_800e63c8(void); void o11_800f1354(void); void o11_800cb4e0(void); void o11_800e7798(void); void o11_800e5e98(void);
int link_up(void); u32 share_place(void); int near_stands(void); int near_free(s32 x, s32 z);
static struct { int on, id, free, spoken; u16 serial; s32 vars[NVARS]; u8 pic[8000]; } own;        /* mine is the scene */
static struct { int live, over, id; u16 serial; u32 place, since; u8 *p; u32 n, room, *at, pics, proom; } his;      /* what the other one's game has told of his */
static struct { int on, stage, dark, held, over, steps, turned, cursor, pick, hold, walks, face, n, stuck, free, bring, tried, goes, void_; u32 pic, pos, left, since, area, hurry; s32 vars[NVARS], to[3], way[64][2], last[2]; } w;       /* I look on */
static int turned, was_wait; static u16 serial;
static struct { int id; u32 place; } seen;
static int say(void) { static int s = -1; if (s < 0) s = getenv("HMBTN_LINKLOG") != 0; return s; }
static int loud(void) { static int s = -1; if (s < 0) s = getenv("HMBTN_SCENELOG") != 0; return s; }
int scene_on(void) { return w.on; }

/* the scenes that both look at: all that begin by themselves by day; not the festivals and weddings (they have their own
 * ways), not what a wife and a child do at home, not the mornings, not what people say every day */
static int worth(int id) {
    static const s16 SOME[][2] = { { 1, 12 }, { 15, 35 }, { 38, 38 }, { 40, 44 }, { 46, 51 }, { 55, 59 }, { 61, 65 }, { 67, 73 }, { 75, 75 }, { 77, 79 }, { 95, 97 }, { 100, 107 }, { 110, 112 }, { 114, 115 }, { 123, 125 }, { 127, 128 },
        { 130, 133 }, { 136, 140 }, { 148, 149 }, { 153, 161 }, { 167, 171 }, { 177, 182 }, { 197, 201 }, { 203, 204 }, { 268, 268 }, { 277, 277 }, { 279, 279 }, { 282, 298 }, { 302, 302 }, { 304, 305 }, { 403, 403 }, { 410, 410 }, { 412, 412 }, { 415, 415 },
        { 418, 418 }, { 421, 421 }, { 423, 423 }, { 426, 426 }, { 428, 428 }, { 430, 430 }, { 432, 437 }, { 439, 442 }, { 450, 450 } }; u32 i;
    for (i = 0; i < sizeof SOME / sizeof SOME[0]; i++) if (id >= SOME[i][0] && id <= SOME[i][1]) return 1; return 0;
}
static int step(u32 s) { A0 = (u32)(s16)RD16(s + 4); A1 = (u32)(s16)RD16(s + 6); A2 = RD32(s + 8); A3 = RD32(s + 12); RA = 0x800E417Cu; call_indirect(RD32(HANDLERS + RD8(s) * 4u)); return (int)V0; }
static int call(void (*fn)(void), int a, int b, int c, int d) { cpu_t keep = cpu; int v; SP -= 32; A0 = (u32)a; A1 = (u32)b; A2 = (u32)c; A3 = (u32)d; fn(); v = (int)V0; cpu = keep; return v; }
static void fade(int in, int frames) { call(o11_800e6d2c, in, frames, 1, 0); }
static int settled(void) { return call(o11_800e6d2c, 0, 0, 0, 0) == 1; }
static void lock(int on) { call(o11_800e63c8, !on, 0, 0, 0); }
static int dark(void) { return RD16(GP + 32) == 2; }        /* the picture is fading out, or black */
static void behind_it(void) { o11_800e44d4(); o11_800e4568(); o11_800e4428(); }

/* ------------------------------------------------------------ he for whom it is */
static void tell(int kind) { u8 m[12] = { (u8)kind }; u32 p = share_place(); memcpy(m + 2, &own.serial, 2); m[4] = (u8)own.id; m[5] = (u8)(own.id >> 8); memcpy(m + 8, &p, 4); link_post(L_SCENE, m, sizeof m); }
static void mine_now(int id) { own.on = 1; own.id = id; own.serial = ++serial; own.free = 0; own.spoken = -1; turned = was_wait = 0; memset(own.vars, 0, sizeof own.vars); tell(BEGIN); if (say()) rt_log("scene: %d is mine, blank %u\n", id, vblank_count); }
static int lies(void) { int m = RD16(PLAYER + 0x3C); return mine.farm && !mine.busy && !RD32(EVENT_MODE) && (m == 0x54 || m == 0x2D); }       /* he was left alone for so long that he has lain down */
static int woken;
static int ready(void) {            /* he stands and has nothing else to do; if he lies he gets up first */
    if (lies()) { woken = 1; lock(1); return 0; }
    if (woken) { if (RD16(PLAYER + 0x3C) > 2 && !RD32(EVENT_MODE)) return 0; woken = 0; lock(0); }
    return near_stands();
}
static int tests, test_at;
static int testing(void) { static int t = -1; if (t < 0) t = getenv("HMBTN_SCENETALK") ? atoi(getenv("HMBTN_SCENETALK")) : 0; return t; }
static void test_talk(void) {       /* tests: he speaks to everybody he sees, so many times */
    int i, k = 0; if (tests >= testing() || vblank_count < 2900 || (s16)RD16(SPOKEN) != -1) { return; } if (!own.free) { test_at = 0; return; } if (++test_at < 60) return; test_at = 0;
    { u32 q; u8 had[37] = { 0 }; for (q = RD32(BASE); RD8(q) != 255; q += 16) { i = (s16)RD16(q + 4); if ((RD8(q) != 4 && RD8(q) != SPRITE) || i < 0 || i > 36 || had[i]) continue; had[i] = 1; if (k++ == tests % 3) { WR16(SPOKEN, i); rt_log("scene: test, he speaks to %d, blank %u\n", i, vblank_count); break; } } } tests++;
}
static int test_out(void) { static int n, m; return testing() && own.free && (++m > 500 || tests >= testing()) && ++n == 90; }        /* tests: then he goes */
static void first_own(void) {       /* as the game goes through a scene, and each step is written down */
    cpu_t keep = cpu; u32 s = RD32(CURSOR), i; u8 *q = own.pic, *how;
    if (RD32(EVENT_MODE) == 0x18) { V0 = 0; return; }
    SP -= 32;
    if (!(RD32(GLOBAL) & 0x10000000u)) {
        if (RD8(s) == 255) WR32(STATE, 2);
        else {
            u16 ar = (u16)RD32(AREA); q += HEAD; own.pic[0] = PICTURE; own.pic[1] = 0; memcpy(own.pic + 8, &ar, 2);
            for (;;) {
                u32 c, base = RD32(BASE); int v, k; s = RD32(CURSOR); how = 0;
                if (q - own.pic < (int)sizeof own.pic - 120 && own.pic[1] < 250) {
                    *q++ = (u8)((s - base) / 16); how = q++; *how = 0; own.pic[1]++;
                    for (i = 0; i < NVARS; i++) { s32 x = (s32)RD32(VARS + i * 4); if (x == own.vars[i]) continue; own.vars[i] = x; *q++ = (u8)i; memcpy(q, &x, 4); q += 4; ++*how; }
                }
                if (RD8(s) == TALK_END && own.spoken >= 0) { if ((s16)RD16(SPOKEN) == -1 && ready()) WR16(SPOKEN, own.spoken); if (!lies() || (s16)RD16(SPOKEN) != -1) own.spoken = -1; }
                if (RD8(s) == TALK_END) test_talk();
                v = step(s); if (how && RD8(s) == ZONE && test_out()) v = 1; if (how && v == 1) *how |= 128;
                if (RD8(s) == LOCK) own.free = (s16)RD16(s + 4) != 0; if (RD8(s) == TALK_END) own.free = v != 1;
                k = v == 1 ? 1 : 2; c = RD32(CURSOR); i = RD8(c + (u32)k);
                if (i == 255) { WR32(CURSOR, c + 16); WR32(STEPNO, RD32(STEPNO) + 1); } else { c = RD32(BASE) + i * 16; WR32(CURSOR, c); WR32(STEPNO, RD8(c + (u32)k)); }
                if (RD8(s + 3) & 1) break;
                if (RD8(RD32(CURSOR)) == 255) { WR32(STATE, 2); break; }
            }
            { u16 t = (u16)turned; memcpy(own.pic + 2, &own.serial, 2); memcpy(own.pic + 4, &t, 2); own.pic[6] = (u8)RD16(CHOICE); own.pic[7] = (u8)dark(); } link_post(L_SCENE, own.pic, (u32)(q - own.pic));
        }
    }
    behind_it(); cpu = keep; V0 = 0;
}

/* ------------------------------------------------------------ he who looks on */
static int taken(s32 x, s32 z) { int i; for (i = 0; i < 37; i++) { u32 a = PEOPLE + (u32)i * 468; s32 dx, dz; if ((s16)RD16(a) < 0 || ((RD16(a + 0x1E) & 0x300) != 0x300 && !(RD16(a + 0x1E) & 0x1000))) continue;        /* 1000: he plays a part and is only just coming */  dx = (s32)RD32(a + 0x60) - x; dz = (s32)RD32(a + 0x68) - z; if (dx * dx + dz * dz < 260 * 260) return 1; } return 0; }
static void stand(s32 x, s32 y, s32 z, int facing) {        /* beside that spot, where there is ground and nobody else */
    static const s16 SIDE[8][2] = { { 1, 0 }, { -1, 0 }, { 0, -1 }, { 0, 1 }, { 1, -1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } }; int r, i, best = -1; s32 bx = x, bz = z;
    WR32(HERO, x); WR32(HERO + 4, y); WR32(HERO + 8, z);
    for (r = 330; r > 200 && best < 0; r -= 60) for (i = 0; i < 8; i++) {
        s32 a = SIDE[i][0], b = SIDE[i][1], c; if (facing & 1) { c = a; a = b; b = c; if (facing == 3 && i < 4) a = -a, b = -b; }
        a = a * (i > 3 ? r * 3 / 4 : r); b = b * (i > 3 ? r * 3 / 4 : r);
        if (taken(x + a, z + b) || !near_free(x + a, z + b) || !near_free(x + a / 2, z + b / 2)) continue;
        best = i; bx = x + a; bz = z + b; break;
    }
    WR32(HERO, bx); WR32(HERO + 8, bz); WR16(PLAYER + 0x38, (u32)facing); call(o11_800cb4e0, 0, 0, 0, 0);
    w.to[0] = x; w.to[1] = y; w.to[2] = z; w.face = facing; w.n = 0; w.walks = 0; w.area = RD32(AREA);
    if (say()) rt_log("scene: I stand at %d,%d,%d beside %d,%d (%d), blank %u\n", bx, y, bz, x, z, best, vblank_count);
}
static void still(void) { WR32(PLAYER + 0x6C, RD32(PLAYER + 0x6C) & ~2u); WR32(PLAYER + 0x64, 0); WR32(PLAYER + 0x68, 0); if (w.walks) { w.walks = 0; WR16(PLAYER + 0x38, (u32)w.face); } }
static void follow(void) {          /* he walks in the scene: I go behind him, the way he went */
    s32 x = (s32)RD32(HERO), z = (s32)RD32(HERO + 8), px, pz, dx, dz; int i; float len = 0; u32 pad = 0;
    if (w.area != RD32(AREA)) { stand(other.area == RD32(AREA) ? other.at[0] : w.to[0], other.area == RD32(AREA) ? other.at[1] : w.to[1], other.area == RD32(AREA) ? other.at[2] : w.to[2], w.face); return; }
    if (other.place != share_place() || other.area != RD32(AREA)) { still(); w.n = 0; return; }
    if (!w.n) { w.way[0][0] = other.at[0]; w.way[0][1] = other.at[2]; w.n = 1; still(); return; }
    dx = other.at[0] - w.way[w.n - 1][0]; dz = other.at[2] - w.way[w.n - 1][1];
    if (dx * dx + dz * dz > 400 * 400 && hypotf((float)(other.at[0] - x), (float)(other.at[2] - z)) > 900) { stand(other.at[0], other.at[1], other.at[2], other.facing); return; }
    if (dx * dx + dz * dz > 400 * 400) { w.way[0][0] = other.at[0]; w.way[0][1] = other.at[2]; w.n = 1; still(); return; }        /* the scene has set him down elsewhere */
    if (dx * dx + dz * dz > 40 * 40 && w.n < 64) { w.way[w.n][0] = other.at[0]; w.way[w.n++][1] = other.at[2]; }
    if (w.n < 5 && !w.walks) return;                                    /* a step or two: I stay */
    for (px = x, pz = z, i = 0; i < w.n; i++) { len += hypotf((float)(w.way[i][0] - px), (float)(w.way[i][1] - pz)); px = w.way[i][0]; pz = w.way[i][1]; }
    if (len < (w.walks ? 340 : 480)) { still(); if (w.n > 4) { memmove(w.way, w.way + w.n - 1, 8); w.n = 1; } return; }
    while (w.n > 1 && abs(w.way[0][0] - x) < 60 && abs(w.way[0][1] - z) < 60) { memmove(w.way, w.way + 1, (size_t)--w.n * 8); w.stuck = 0; }
    if (x == w.last[0] && z == w.last[1]) { if (++w.stuck > 20) { if (w.n > 1) memmove(w.way, w.way + 1, (size_t)--w.n * 8); w.stuck = 0; } } else w.stuck = 0;
    w.last[0] = x; w.last[1] = z; dx = w.way[0][0] - x; dz = w.way[0][1] - z;
    if (abs(dx) > 30) pad |= dx > 0 ? 0x2000 : 0x8000; if (abs(dz) > 30) pad |= dz > 0 ? 0x1000 : 0x4000;
    if (len > 700) pad |= 0x40;
    w.walks = 1; WR32(PLAYER + 0x6C, RD32(PLAYER + 0x6C) | 2); WR32(PLAYER + 0x64, pad); WR32(PLAYER + 0x68, pad);
}
static void look_on(void) {         /* from its first step on */
    int i; w.on = 1; w.stage = 0; w.pic = w.pos = 0; w.held = 0; w.over = -1; w.hold = 0; w.turned = w.cursor = 0; turned = was_wait = 0; w.n = w.walks = w.stuck = 0; w.pick = 0; w.free = w.bring = w.tried = w.goes = w.void_ = 0; w.area = RD32(AREA); w.face = (s16)RD16(PLAYER + 0x38); w.since = vblank_count; w.hurry = his.pics > 90 ? his.pics - 15 : 0;
    memset(w.vars, 0, sizeof w.vars); for (i = 0; i < 3; i++) w.to[i] = other.at[i]; for (i = 0; i < 255 && RD8(RD32(BASE) + (u32)i * 16) != 255; i++) {} w.steps = i;
    if (say()) rt_log("scene: I look on at %d, %d steps, %u pictures behind, blank %u\n", his.id, w.steps, his.pics, vblank_count);
}
static void leave(const char *why) { still(); w.on = 0; seen.id = his.id; seen.place = share_place(); his.live = 0; if (say()) rt_log("scene: %d is over for me (%s), %u of %u pictures, dark %d, blank %u\n", his.id, why, w.pic, his.pics, dark(), vblank_count); if (dark()) { fade(1, 24); lock(0); } }
int scene_people(void) { return own.on || w.on || w.hold || (his.live && !his.over); }        /* a scene that both see moves its people itself */
int scene_looks_on(void) { return w.on || (his.live && !own.on && his.place == share_place()); }        /* or am just about to: its pictures come first */
static int seen_var(int v) { return (v >= 27 && v <= 30) || (v >= 33 && v <= 39) || (v >= 44 && v <= 46); }       /* how the people of the village stand and look, not what they think of him */
static int waits(int t, u32 s) { return t == MESSAGE || t == GLIDE || t == GLIDEV || t == RECORD || t == BANK || (t == FADE && !RD32(s + 8)) || (t == SPRITE && !RD32(s + 12)); }
static int moves(int t) { return t == 0 || t == 1 || t == 82 || t == 85 || t == 86 || t == 93; }       /* somebody walks: to the very spot */
static int as_him(u32 s) {          /* where he stands counts, not where I do */
    s32 at[3]; int i, v, f = (s16)RD16(PLAYER + 0x38); if (other.area != RD32(AREA)) return step(s);
    for (i = 0; i < 3; i++) { at[i] = (s32)RD32(HERO + (u32)i * 4); WR32(HERO + (u32)i * 4, other.at[i]); } WR16(PLAYER + 0x38, other.facing);
    v = step(s); for (i = 0; i < 3; i++) WR32(HERO + (u32)i * 4, at[i]); WR16(PLAYER + 0x38, f); return v;
}
static int perform(int t, u32 s, int done) {
    int a = (s16)RD16(s + 4), v;
    switch (HOW[t]) { case NO: return done; case RUN: return step(s); case HIS: return as_him(s); }
    switch (t) {
    case LOCK: if (a) { w.free = 1; still(); } return step(s);
    case TALK_END: if (!done && !w.free) { w.free = 1; still(); lock(0); } return done;
    case MESSAGE: { int i = (int)(s - RD32(BASE)) / 16; if (w.over == i) { if (done) w.over = -1; return 1; } if (w.pic < w.hurry) return done; v = step(s); if (v == 1 && !done) w.over = i; return v; }        /* read already, his window is still closing */
    case SETVAR: case SETVARS: case SETVARB: if (seen_var(a)) step(s); return done;
    case TRACK: if (RD32(s + 8)) step(s); return done;
    case FADE: if ((a & 1) && RD32(s + 8) && !w.free && !w.n && w.area == RD32(AREA) && other.area == w.area && taken((s32)RD32(HERO), (s32)RD32(HERO + 8))) stand(w.to[0], w.to[1], w.to[2], w.face);        /* somebody was put where I stand, before it grew light */
        if (w.pic < w.hurry || (w.free && !(a & 1))) return done; if (RD32(s + 8) && (a & 1)) w.dark = 0; return step(s);        /* he goes out of the door, I stay */
    case 43: if (a >= 0 && a < 37) step(s); return done;
    case QUEUE: call(o11_800e7798, 0, 0, 0, (s16)RD16(s + 6)); return done;       /* the next one begins: I hear of it from him */
    case MIXED: if (a == 24) step(s); return done;
    case FACING: if ((s16)RD16(s + 6) < 50) { w.face = a & 3; if (w.walks) return done; } step(s); return done;
    case DIRECTION: if (!(RD16(s + 6) & 1) && a == 41) { if (!w.walks) { step(s); w.face = (s16)RD16(PLAYER + 0x38); } } else as_him(s); return done;
    case 4: v = step(s); if (w.void_ && a == 33) { u32 q = PEOPLE + 33 * 468; w.void_ = 0; stand((s32)RD32(q + 0x60), (s32)RD32(q + 0x64), (s32)RD32(q + 0x68), 2); } return v;        /* somebody in his clothes acts in his place, he himself is out of the picture: beside that one */
    case PLACED: w.void_ = !a && (s16)RD16(s + 6) >= 1000; still(); step(s); stand((s32)RD32(HERO), (s32)RD32(HERO + 4), (s32)RD32(HERO + 8), (s16)RD16(PLAYER + 0x38)); return done;
    case TARGETED: if (a == -2) { extern void house_his(void); house_his(); return step(s); } step(s); v = (int)RD32(TARGET); if (v >= 80 && v < 92) { WR32(EVENT_MODE, 0); return -1; } return done;        /* into his house: there he is alone */
    }
    return done;
}
static const u8 *picture_(u32 i, u32 *n) { *n = his.at[i + 1] - his.at[i]; return his.p + his.at[i]; }
static int comes(const u8 *p, u32 n) {        /* does he begin to talk, after he was free to walk? */
    u32 q = HEAD; int c = p[1]; for (; c && q + 2 <= n; c--) { u32 s = RD32(BASE) + p[q] * 16u; int t = p[q] < w.steps ? RD8(s) : 0; if ((t == LOCK && !RD16(s + 4)) || (t == TALK_END && p[q + 1] & 128) || (t == FADE && RD32(s + 8) && RD16(s + 4) == 2)) return 1; q += 2 + (p[q + 1] & 127) * 5u; } return 0;
}
static int gather(void) {           /* I was free as well: back to him; 0: not yet there */
    float d;
    if (!w.bring) {
        if (!ready() && w.tried++ < 90) return 0;
        w.tried = 0; lock(1); still(); d = other.area == RD32(AREA) && other.place == share_place() ? hypotf((float)(other.at[0] - (s32)RD32(HERO)), (float)(other.at[2] - (s32)RD32(HERO + 8))) : 0;
        if (say()) rt_log("scene: he talks, I am %.0f away, blank %u\n", d, vblank_count);
        if (d <= 700 || dark()) { w.free = 0; w.n = 0; return 1; } fade(0, 10); w.bring = 1; return 0;
    }
    if (++w.bring < 4 || !settled()) return 0;
    if (other.area == RD32(AREA)) stand(other.at[0], other.at[1], other.at[2], other.facing); fade(1, 10); w.bring = w.free = 0; return 1;
}
static int one(void) {              /* his next picture; 0: I am not through with it */
    u32 n, base = RD32(BASE), s; const u8 *p = picture_(w.pic, &n); u16 t;
    if (!w.pos && w.free && w.pic >= w.hurry && comes(p, n) && !gather()) return 0;
    memcpy(&t, p + 8, 2);
    if (!w.pos && !w.free && t != RD32(AREA)) {     /* he has gone out of the door, and there it goes on: I go too */
        if (RD32(EVENT_MODE)) return 0; if (t >= 80 && t < 92) return -1;
        if (!w.goes) { w.goes = 1; still(); if (say()) rt_log("scene: he goes on to %u, I go with him, blank %u\n", t, vblank_count); if (!dark()) fade(0, 16); return 0; }
        if (++w.goes < 4 || !settled()) return 0;
        w.goes = 0; w.dark = 1; call(o11_800e5e98, t, 1, 0, 0); return 0;
    }
    if (!w.pos) { memcpy(&t, p + 4, 2); w.turned = t; w.cursor = p[6]; w.pos = HEAD; w.left = p[1]; w.held = 0; w.pick = 0; if (w.dark && !p[7] && w.pic >= w.hurry) { w.dark = 0; fade(1, 20); } }
    while (w.left && w.pos + 2 <= n) {
        int i = p[w.pos], k = p[w.pos + 1] & 127, done = p[w.pos + 1] >> 7, type, v; u32 q = w.pos + 2; if (k > NVARS || q + (u32)k * 5 > n) break;
        if (!w.pick) { for (; k; k--, q += 5) if (p[q] < NVARS) memcpy(&w.vars[p[q]], p + q + 1, 4); w.pick = 1; }
        s = base + (u32)i * 16; if (i >= w.steps || (type = RD8(s)) >= NSTEPS) { w.pos += 2 + (p[w.pos + 1] & 127) * 5u; w.left--; w.pick = 0; continue; }
        for (k = 0; k < NVARS; k++) WR32(VARS + (u32)k * 4, w.vars[k]);
        WR32(CURSOR, s); WR32(STEPNO, i); v = perform(type, s, done);
        if (loud() && (HOW[type] || done)) rt_log("scene: pic %u step %d type %d: %d (his %d), blank %u\n", w.pic, i, type, v, done, vblank_count);
        if (v == -1) return -1;
        if (done && v != 1 && (waits(type, s) || moves(type)) && (w.pic >= w.hurry || type == RECORD || type == BANK) && w.held++ < (type == MESSAGE ? 900 : moves(type) ? 20 : 120)) return 0;
        w.held = 0; w.pick = 0; w.pos += 2 + (p[w.pos + 1] & 127) * 5u; w.left--;
    }
    w.pos = 0; w.pic++; return 1;
}
static int quiet(u32 i) {           /* only waiting in that picture: 2, somebody talks: 1 */
    u32 n, q = HEAD; const u8 *p = picture_(i, &n); int c = p[1], v = 2; for (; c && q + 2 <= n; c--) { int t = p[q] < w.steps ? RD8(RD32(BASE) + p[q] * 16u) : 0; if (t == MESSAGE) v = v ? 1 : 0; else if (t == LOCK && RD16(RD32(BASE) + p[q] * 16u + 4)) {} else if (t == TALK_END && !(p[q + 1] & 128)) {} else if (t < NSTEPS && HOW[t] && !waits(t, RD32(BASE) + p[q] * 16u)) return 0; q += 2 + (p[q + 1] & 127) * 5u; } return v;
}
static void second_own(void) {
    cpu_t keep = cpu; int v = 1, q, more[3] = { 1, 1, 12 }; u32 back; if (RD32(EVENT_MODE) == 0x18) { V0 = 0; return; }
    SP -= 32; if (!w.free) follow();
    if (w.free && RD32(EVENT_MODE) == 3) { call(o11_800e7798, 0, 0, 0, 3); WR32(STATE, 2); leave("I go out"); behind_it(); cpu = keep; V0 = 0; return; }
    if (w.free && (s16)RD16(SPOKEN) != -1) { u8 m[12] = { TALKED }; memcpy(m + 2, &his.serial, 2); m[4] = (u8)RD16(SPOKEN); WR16(SPOKEN, 0xFFFF); link_post(L_SCENE, m, sizeof m); if (say()) rt_log("scene: I speak to %d, blank %u\n", m[4], vblank_count); }
    if (!(RD32(GLOBAL) & 0x10000000u)) {
        while (w.pic < his.pics) {
            if (w.pic < w.hurry) { v = one(); if (v <= 0 || RD32(STATE) == 2 || RD32(EVENT_MODE)) break; continue; }        /* I came late */
            back = his.pics - w.pic; q = w.pos ? 0 : quiet(w.pic); v = one();
            if (v <= 0 || RD32(STATE) == 2 || RD32(EVENT_MODE) || back < 6 || (!q && back < 20) || !more[q]--) break;        /* far behind: the waiting is shorter, the reading twice as fast */
        }
        if (v == -1) { WR32(STATE, 2); leave("he goes home"); }
        else if (RD32(STATE) == 2) leave("the end");
        else if (w.pic >= his.pics) { if (his.over) { WR32(STATE, 2); leave("he is through"); } else if (!link_up()) { w.on = 0; still(); if (say()) rt_log("scene: he is gone, I go on by myself at step %u, blank %u\n", RD32(STEPNO), vblank_count); } }
    }
    behind_it(); cpu = keep; V0 = 0;
}

/* ------------------------------------------------------------ how it begins and ends */
static int here(int id) { return his.live && his.id == id && his.place == share_place(); }
void scene_begin(int id) {          /* a scene that is no festival has been loaded */
    int asked = w.stage == 3; w.on = w.hold = 0; own.on = 0; if (!asked) w.stage = 0;
    if (asked && his.live && his.id == id) { look_on(); return; }
    w.stage = 0; if (!link_live() || !worth(id)) return;
    if (here(id)) { look_on(); return; }        /* it began for both: it is his who was first */
    if (link_role == 2 && other.farm) { w.hold = link_is_far() ? 24 : 8; own.id = id; return; }
    mine_now(id);
}
int scene_run(void) {               /* every picture of it; 0: the game's own way */
    if (w.hold) { if (here(own.id)) look_on(); else if (--w.hold) { V0 = 0; return 1; } else mine_now(own.id); }
    if (own.on && link_role == 2 && here(own.id) && !w.on) { own.on = 0; look_on(); }        /* both at once: the first player's */
    if (w.on) { second_own(); return 1; } if (own.on) { first_own(); return 1; } return 0;
}
void scene_end(void) { if (own.on) { own.on = 0; tell(END); if (say()) rt_log("scene: %d is over, blank %u\n", own.id, vblank_count); } if (w.on) leave("ended"); w.hold = 0; }
int scene_not_now(int id) { if (!link_role) return 0; if (link_live() && !own.on && here(id) && !w.on) return 1; if (seen.id == id && seen.place == share_place()) return 1; return 0; }        /* it is on already, and I am about to look at it; or I have just seen it */
void scene_alone(void) { own.on = 0; his.live = 0; if (!w.on) w.stage = 0; his.over = 1; }
void scene_hear(const u8 *p, u32 n) {
    u16 s; if (n < 8) return; memcpy(&s, p + 2, 2);
    if (p[0] == TALKED) { if (own.on && s == own.serial && own.free) own.spoken = p[4]; return; }
    if (p[0] == BEGIN && n == 12) { if (w.on) return; his.live = 1; his.over = 0; his.id = p[4] | p[5] << 8; his.serial = s; memcpy(&his.place, p + 8, 4); his.n = his.pics = 0; his.since = vblank_count; if (say()) rt_log("scene: he sees %d at %08x, I am at %08x, blank %u\n", his.id, his.place, share_place(), vblank_count); }
    else if (!his.live || s != his.serial) return;
    else if (p[0] == END) his.over = 1;
    else if (p[0] == PICTURE && his.pics < 200000) {
        if (his.n + n > his.room) his.p = realloc(his.p, his.room = (his.n + n) * 2 + 65536); if (his.pics + 2 > his.proom) his.at = realloc(his.at, (his.proom = his.proom * 2 + 4096) * 4);
        his.at[his.pics++] = his.n; memcpy(his.p + his.n, p, n); his.n += n; his.at[his.pics] = his.n;
    }
}
void scene_tick(void) {             /* every picture: he sees something here, and I have nothing else to do */
    if (seen.id && seen.place != share_place()) seen.id = 0;
    if (w.on) return;
    if (!w.stage) {
        if (!link_live() || !his.live || his.over || own.on || w.hold || !worth(his.id) || his.place != share_place() || !ready() || other.area != RD32(AREA)) return;
        { float d = hypotf((float)(other.at[0] - (s32)RD32(HERO)), (float)(other.at[2] - (s32)RD32(HERO + 8))); lock(1); still(); w.since = vblank_count; w.stage = 1; w.dark = d > 700 || d < 150; if (w.dark && !dark()) fade(0, 16); if (say()) rt_log("scene: I go to him, %.0f away, blank %u\n", d, vblank_count); }
    } else if (w.stage == 1) {
        if (vblank_count - w.since < 6 || !settled()) return;
        if (w.dark) stand(other.at[0], other.at[1], other.at[2], other.facing);
        w.stage = 2;
    }
    if (w.stage == 2) { if (!call(o11_800f1354, his.id, 1, 0, 0)) w.stage = 3; }
    if (w.stage && (!link_up() || his.over || vblank_count - w.since > 300)) { if (w.stage == 3 && link_up() && vblank_count - w.since < 300) return; if (say()) rt_log("scene: not this time, stage %d, blank %u\n", w.stage, vblank_count); w.stage = 0; if (w.dark && dark()) fade(1, 20); w.dark = 0; lock(0); }
}

/* the text: the first player turns the pages, for both */
void f_80017bc8_orig(void);
HOOK_FN(80017bc8, text_window_draw) {
    u32 pad = RD32(PADS), t = RD32(pad), h = RD32(pad + 4), p = RD32(pad + 8); int r;        /* once and again while held; held; new */
    if (!w.on && !own.on) { f_80017bc8_orig(); return; }
    if (w.on) { int list = was_wait >= 7, late = turned < w.turned || w.held; if (list) WR16(CHOICE, w.cursor); WR32(pad, 0); WR32(pad + 4, late || his.pics - w.pic > 30 ? 0x40 : 0); WR32(pad + 8, was_wait && late ? 0x40 : 0); }
    f_80017bc8_orig(); if (w.on) { WR32(pad, t); WR32(pad + 4, h); WR32(pad + 8, p); }
    r = (s16)V0; h = r == 1 || r == 3 || r == 5 || (r >= 7 && r <= 9) ? (u32)r : 0;
    if (was_wait && (int)h != was_wait) turned++;
    if (loud() && (int)h != was_wait) rt_log("scene: text %d -> %d, turned %d his %d, blank %u\n", was_wait, (int)h, turned, w.turned, vblank_count);
    was_wait = (int)h;
}
