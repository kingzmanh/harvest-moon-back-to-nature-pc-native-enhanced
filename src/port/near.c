/* near.c: the two when they stand side by side. They bump into each other instead of walking through, and what one
 * holds in his hands he gives to the other one with cross: into his hands, or into his bag when they are full.
 * In a bump each game stops its own player only. He slips past along the other one; who keeps pushing gets through
 * after a second, so that nobody can lock his friend in. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#define PLAYER 0x80071A00u
#define HERO   0x80071B00u
#define SPEED  (PLAYER + 272)       /* what he is about to walk in this step: x, y, z */
#define GLOBAL 0x8006C844u
#define EVENT_MODE 0x800A0490u
#define PRESSED 0x801231F8u
#define ITEMS 0x8006C858u
#define HANDS (PLAYER + 0x8A)       /* thing, its age or quality, how many */
#define BAG   (PLAYER + 0xC0)
int port_coopbump = 1, port_coopgive = 1;
void coop_say(const char *text, int id);
void o11_800ca708_orig(void); void o11_800c9424_orig(void); void o11_800bdb88(void); void o11_800cb114(void); void o11_800d6a94(void); void o11_800ccf14(void); void o11_800ccf58(void); void o11_800d5810(void); void o11_800c9d98(void);
static int say(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_LINKLOG") != 0; return on; }
static void sound(int id) { cpu_t keep = cpu; SP -= 32; A0 = (u32)id; RA = 0x800C8F94u; f_8001fabc(); cpu = keep; }       /* as if the bag had asked: the other one hears it too */

/* ------------------------------------------------------------ bumping */
enum { APART = 300 };
static int free_there(s32 x, s32 z) {           /* what the game asks itself before it lets him slide along a wall */
    cpu_t keep = cpu; int ok; u32 p;
    SP -= 80; p = SP + 32; WR32(p, (u32)x); WR32(p + 4, RD32(HERO + 4)); WR32(p + 8, (u32)z); WR32(p + 12, RD32(HERO + 12));
    A0 = p; A1 = 0xE080; o11_800bdb88(); ok = V0 == 0; if (ok) { A0 = PLAYER; A1 = p; A2 = 0; o11_800cb114(); ok = V0 != 4; }
    cpu = keep; return ok;
}
static void bump(void) {
    static u32 since, last; float p[3], x, z, vx, vz, nx, nz, d, d1, in; int f; u32 own = RD32(PLAYER + 0x6C);
    if (!port_coopbump || !link_him(p, &f) || mine.busy || (own & 0x4000000A) || (other.flags & 0x4000000A) || other.bed || other.wed || other.goes || other.mode == 0x3B || other.mode == 0x4B) return;
    vx = (float)(s32)RD32(SPEED); vz = (float)(s32)RD32(SPEED + 8); if (!vx && !vz) return;
    x = (s32)RD32(HERO) - p[0]; z = (s32)RD32(HERO + 8) - p[2]; if (fabsf((s32)RD32(HERO + 4) - p[1]) > 200) return;
    d = hypotf(x, z); d1 = hypotf(x + vx, z + vz); if (d1 >= APART || d1 >= d || d < 1) return;
    if (vblank_count - last > 20) since = vblank_count;
    last = vblank_count; if (vblank_count - since > 60) return;         /* he has pushed long enough */
    nx = x / d; nz = z / d; in = vx * nx + vz * nz; vx -= in * nx; vz -= in * nz;
    if (hypotf(vx, vz) < 5 || !free_there((s32)RD32(HERO) + (s32)vx, (s32)RD32(HERO + 8) + (s32)vz)) vx = vz = 0;
    WR32(SPEED, (u32)(s32)vx); WR32(SPEED + 8, (u32)(s32)vz);
    { static u32 told; if (say() && vblank_count - told > 30) { told = vblank_count; rt_log("near: he stands in my way, %.0f away, blank %u\n", d, vblank_count); } }
}
OVL_HOOK(11, 800ca708, player_slide_on_bump) { o11_800ca708_orig(); bump(); }

/* ------------------------------------------------------------ giving */
enum { GIVE, TAKEN, BACK };
typedef struct { s32 what, id, age; } give_t;
static give_t out, in_; static u32 out_at, in_at; static int sent_, came, back;        /* on its way to him; from him, and still to be put somewhere; back: it is my own again */
static int fits(int id) { cpu_t keep = cpu; int ok; if (id <= 0 || id >= 431 || id == 100) return 0; SP -= 32; A0 = (u32)id; o11_800d5810(); ok = V0 == 1; cpu = keep; return ok; }       /* what may go into a bag: no animals, not the basket */
static int stands(void) {           /* he has nothing else to do */
    u32 f = RD32(PLAYER + 0x6C); int m = RD16(PLAYER + 0x3C);
    return mine.farm && !mine.busy && !RD32(EVENT_MODE) && !(RD32(GLOBAL) & 0x18800000u) && !(f & 0x4000014Au) && !RD16(PLAYER + 0x36) && m <= 2;
}
int near_stands(void) { return stands(); } int near_free(s32 x, s32 z) { int ok = free_there(x, z); static int l = -1; if (l < 0) l = getenv("HMBTN_SCENELOG") != 0;
    if (l && !ok) { cpu_t keep = cpu; u32 p, r; SP -= 80; p = SP + 32; WR32(p, (u32)x); WR32(p + 4, RD32(HERO + 4)); WR32(p + 8, (u32)z); WR32(p + 12, 0); A0 = p; A1 = 0xE080; o11_800bdb88(); r = V0; rt_log("near: not free %d,%d,%d: ground %x, y %d\n", x, (s32)RD32(HERO + 4), z, r, (s32)RD32(p + 4)); cpu = keep; } return ok; }
static u32 slot(void) { int i, n = (s16)RD16(PLAYER + 32); if (n > 8) n = 8; for (i = 0; i < n; i++) if (!RD16(BAG + (u32)i * 6)) return BAG + (u32)i * 6; return 0; }
static int room(void) { if (!port_coopgive || came || !stands()) return 0; return !RD16(HANDS) && !(RD32(PLAYER + 0x6C) & 0x18008000u) ? 1 : slot() ? 2 : 0; }
static int put(const give_t *g) {
    int r; u32 b; came = 0; r = room(); if (!r) { came = 1; return 0; }
    if (r == 1) { cpu_t keep = cpu; SP -= 64; A0 = (u32)g->id; o11_800d6a94(); WR16(HANDS, (u16)g->id); WR16(HANDS + 2, (u16)g->age); WR16(HANDS + 4, 1); A0 = PLAYER; o11_800ccf58(); cpu = keep; sound(7); }
    else { cpu_t keep = cpu; b = slot(); WR16(b, (u16)g->id); WR16(b + 2, (u16)g->age); WR16(b + 4, 1); SP -= 32; o11_800c9d98(); cpu = keep; sound(7); if (!back) coop_say("In your bag", g->id); }
    if (say()) rt_log("near: %s thing %d (%d), %s, blank %u\n", back ? "I have again" : "he has given me", g->id, g->age, r == 1 ? "in my hands" : "in my bag", vblank_count);
    return 1;
}
static int give(void) {
    float p[3], x, z, d, a; int f, face = RD16(PLAYER + 0x38) & 3, id = (s16)RD16(HANDS); cpu_t keep;
    static const s8 WAY[4][2] = { { 0, -1 }, { -1, 0 }, { 0, 1 }, { 1, 0 } };
    if (!port_coopgive || other.goes || !(RD16(PRESSED) & 0x40) || !link_him(p, &f) || sent_ || came || !stands() || !(RD32(PLAYER + 0x6C) & 0x18000000u) || !fits(id)) return 0;
    x = p[0] - (s32)RD32(HERO); z = p[2] - (s32)RD32(HERO + 8); d = hypotf(x, z); a = x * WAY[face][0] + z * WAY[face][1];
    if (d > 480 || fabsf(p[1] - (s32)RD32(HERO + 4)) > 200 || (d > 60 && a < 0.6f * d)) return 0;
    if (!other.room) { sound(2); coop_say("Not now", id); if (say()) rt_log("near: he cannot take thing %d, blank %u\n", id, vblank_count); return 1; }
    out = (give_t){ GIVE, id, (s16)RD16(HANDS + 2) }; link_post(L_GIVE, &out, sizeof out); sent_ = 1; out_at = vblank_count;
    keep = cpu; SP -= 32; A0 = HANDS; o11_800ccf14(); A0 = PLAYER; o11_800ccf58(); cpu = keep; sound(8);
    if (say()) rt_log("near: I give him thing %d (%d), blank %u\n", id, out.age, vblank_count);
    return 1;
}
OVL_HOOK(11, 800c9424, player_input_step) { if (link_role && give()) { V0 = 1; return; } o11_800c9424_orig(); }
void near_hear(const u8 *p, u32 n) {
    give_t g; if (n != sizeof g) return; memcpy(&g, p, n);
    if (g.what == GIVE) { if (came || !fits(g.id)) { g.what = BACK; link_post(L_GIVE, &g, sizeof g); return; } in_ = g; came = 1; back = 0; in_at = vblank_count; }
    else if (sent_ && g.id == out.id) { sent_ = 0; if (g.what == BACK) { in_ = out; came = back = 1; in_at = vblank_count; } }
}
void near_frame(void) {             /* every picture on the farm */
    if (sent_ && !link_both() && !came) { sent_ = 0; in_ = out; came = back = 1; }       /* he has gone while it was on its way */
    if (came) {
        if (put(&in_)) { if (!back) { in_.what = TAKEN; link_post(L_GIVE, &in_, sizeof in_); } came = back = 0; }
        else if (!back && vblank_count - in_at > 90) { in_.what = BACK; link_post(L_GIVE, &in_, sizeof in_); came = 0; }
    }
    if (getenv("HMBTN_NEARLOG") && vblank_count - in_at < 200) rt_log("near: flags %08x mode %x hands %d %d coming %d, blank %u\n", RD32(PLAYER + 0x6C), RD16(PLAYER + 0x3C), (s16)RD16(HANDS), RD16(HANDS + 4), (s16)RD16(PLAYER + 0xF0), vblank_count);        /* tests */
    { extern int coop_field(void); extern void coop_spot(void); if (link_live()) coop_spot(); mine.none = (s16)(!coop_field() || (RD32(GLOBAL) & 0x8000000)); }
    mine.room = (s16)room(); mine.where = (s16)RD16(0x8009F78Eu);
}
