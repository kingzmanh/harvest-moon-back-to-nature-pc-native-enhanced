/* Marriage: each player has a wife of his own, and never the same one. The game knows one family only; house.c keeps
 * the two, and in each game its own player's stands where the game looks for it. Here is what the other player has
 * to do with it: she says no to him when she is promised already, what only a husband sees is only his, to anybody
 * else she talks as she always did, and to a wedding both of them go. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#define ASKED RD32(0x8006C868u)     /* what has been asked for: its kind, the scene */
#define PLAYER 0x80071A00u
#define PEOPLE 0x80076220u
#define CLOCK 0x80070CF0u
#define WED 0x80071CC0u
#define RIVALS 0x8007AD10u
#define HIM 41                      /* the player among the people */
enum { POPURI = 20, ANN = 7, KAREN = 3, ELLI = 9, MARY = 14 };
void o11_800f12d0_orig(void); void o11_800e87a0_orig(void); void o11_800e6744_orig(void); void o11_800f1354(void);
static int guest(void) { return link_role == 2; }
int link_up(void);
static int two(void) { return link_role || family_bride(1) > 0; }       /* there is a second family, or may be */
static int own_(void) { return link_role == 2; }
static int at_home(void) { return house_view == own_(); }        /* not on a visit in the other's house */
static int taken(int girl) { return two() && girl > 0 && family_bride(!own_()) == girl; }
static int wed_scene(int id) { return id >= 162 && id <= 166; }
/* whose scene it is: the bride, 0 anybody's */
static int girl_of(int id) {
    static const u8 gifts[5] = { KAREN, ANN, POPURI, ELLI, MARY }, days[5] = { POPURI, ANN, ELLI, KAREN, MARY };
    if (wed_scene(id)) return GIRL[id - 162]; if (id >= 205 && id <= 209) return gifts[id - 205]; if (id >= 210 && id <= 259) return days[(id - 210) % 5];
    return id == 380 ? KAREN : id == 385 ? ANN : id == 388 ? ELLI : id == 396 ? MARY : id == 398 ? POPURI : 0;
}
static int mine_(int id) {
    int g = girl_of(id); if (!two()) return 1; if (id == 99) return at_home() && !family_single(own_());
    return !g || (at_home() && family_bride(own_()) == g);
}
static int in_the_morning(int id) { return wed_scene(id) || id == 39 || id == 45 || id == 53 || id == 54 || id == 60 || id == 66; }      /* a wedding today: his own, or one in the village that he is asked to */
static int today, day_of; static int day(void) { return RD16(CLOCK) * 128 + RD16(CLOCK + 2) * 32 + RD16(CLOCK + 4) + 1; }
static int log_(void) { static int s = -1; if (s < 0) s = getenv("HMBTN_LINKLOG") != 0; return s; }
static int scene(void) { u32 r = ASKED; return r && (u32)(r - 0x80000000u) < 0x400000u ? (s16)RD16(r + 2) : -1; }
int wed_on(void) { return in_the_morning(scene()); }        /* a wedding is to be seen */
static int attends(void) { int id = scene(); return link_up() && wed_scene(id) && !mine_(id); }        /* he marries, I sit in the church */
void coop_groom(u16 *c);
void wed_colours(u16 *c) {          /* a list of 256 colours on its way to the picture memory: the groom's? The second player marries in his own cap */
    int id, i, n = 0; if (!link_role || !wed_scene(id = scene()) || mine_(id) != (link_role == 2)) return;
    for (i = 0; i < 256; i++) if ((c[i] >> 10 & 31) > 12 && (c[i] >> 10 & 31) * 5 > (c[i] & 31) * 8) n++;
    if (n == 24) coop_groom(c);
}
/* both go to a wedding, and see the same: each game says which wedding of its own there is, the first player's also which one of the village */
s16 wed_say(void) {                 /* the scene; from bit 10 on: the men of the village who are good friends of mine, they ask us both */
    int i, v = (link_role == 1 || wed_scene(today)) && day_of == day() ? today : 0;
    for (i = 0; i < 4; i++) { int g = (s16)RD16(RIVALS + (u32)i * 12 + 8); if (g >= 0 && g < 37 && (s16)RD16(PEOPLE + (u32)g * 468 + 2) >= 200) v |= 0x400 << i; }
    return (s16)v;
}
static int his_day(void) { return (u16)other.date[0] * 128 + (u16)other.date[1] * 32 + (u16)other.date[2] + 1; }
static int his_wedding(void) { int id = other.wed & 1023; return link_role && link_up() && id && (guest() || wed_scene(id)) && his_day() == day() && !(day_of == day() && today == id) ? id : 0; }
static int stowed; void o11_800e8250(void);        /* what he had in his hands and on his back while he sits in the church */
static void stow(int on) { cpu_t keep = cpu; stowed = on; if (log_()) rt_log("wedding: hands %s, thing %d, scene %d, blank %u\n", on ? "emptied" : "filled again", RD16(PLAYER + 0x8A), scene(), vblank_count); SP -= 32; A0 = A1 = (u32)!on; A2 = A3 = 0; o11_800e8250(); cpu = keep; }
static void go(int id) { cpu_t keep = cpu; SP -= 32; A0 = (u32)id; A1 = 1; o11_800f1354(); if (!V0) { today = id; day_of = day(); if (!stowed && RD16(PLAYER + 0x8A)) { stow(1); } if (log_()) rt_log("wedding: with him to %d, blank %u\n", id, vblank_count); } cpu = keep; }
/* the wife's own talk; for him she has the one from before, which the list of the house does not know */
static int as_before(int id) { static const short s[5][2] = { { 380, 353 }, { 385, 357 }, { 388, 359 }, { 396, 364 }, { 398, 370 } }; int i; for (i = 0; i < 5; i++) if (s[i][0] == id) return s[i][1]; return 0; }
OVL_HOOK(11, 800f12d0, event_request_add) {     /* a scene that starts by itself: 1 it is not for him, the next in the list may have its turn */
    int id = (int)(A0 & 0xFFFF); if (log_() && girl_of(id)) rt_log("wedding: scene %d of %d, mine %d, at home %d, blank %u\n", id, girl_of(id), mine_(id), at_home(), vblank_count);
    if (scene_not_now(id)) { V0 = 1; return; }
    if (!mine_(id)) { if (!as_before(id)) { V0 = 1; return; } A0 = (u32)(id = as_before(id)); }
    if (guest() && link_up() && in_the_morning(id) && !wed_scene(id)) { V0 = 1; return; }
    o11_800f12d0_orig(); if (!V0 && in_the_morning(id)) { today = id; day_of = day(); if (log_()) rt_log("wedding: %d this morning, blank %u\n", id, vblank_count); }
}
void o11_800f1078_orig(void); void o11_800ef0e8_orig(void); void o11_800e7798_orig(void);
OVL_HOOK(11, 800f1078, event_triggers_fire) { int kind = (int)RD32(0x8012961Cu), id; o11_800f1078_orig(); if (kind == 8 && (id = his_wedding())) { u32 v = V0; go(id); V0 = v; } }
static int due(int v) { const s16 *d = family_date(v); int t = (u16)d[0] * 128 + (u16)d[1] * 32 + (u16)d[2] + 1; return family_bride(v) > 0 && (t == day() || (family_single(v) && t < day())); }
OVL_HOOK(11, 800ef0e8, wedding_offer_state) {
    int i = (s16)A0; o11_800ef0e8_orig();
    if (V0 == 1 && i >= 0 && i < 4 && link_role && link_up() && other.wed >> (10 + i) & 1) V0 = 2;
    if (V0 && i == -1 && guest() && link_up() && due(0)) V0 = 0;        /* the first player marries today: he has his own wedding tomorrow */
}
void wed_place(void) {              /* a scene puts the player somewhere: in the church the guest has the free seat behind, at the door the second player stands beside the first */
    int id = scene(); void o11_800cb4e0(void); if (!link_role || !link_up() || (s16)A0) return;
    if ((attends() || (guest() && id >= 85 && id <= 90)) && (s16)A1 == 1000) {
        static int p[2] = { 1235, -632 }; cpu_t keep = cpu; if (getenv("HMBTN_SEAT")) sscanf(getenv("HMBTN_SEAT"), "%d,%d", p, p + 1);
        WR16(PLAYER + 0x38, 2); SP -= 32; o11_800cb4e0(); cpu = keep; A1 = 0; A2 = (u32)(wed_scene(id) ? 1112 : p[0]); A3 = (u32)(wed_scene(id) ? -1411 : p[1]);        /* at a wedding in the village that seat is the first player's */
    } else if (guest() && in_the_morning(id) && A2 == (u32)-4464) A3 -= 242;
}
int wed_skip(int id) { return link_role && id == 54 && family_bride(own_()) != POPURI ? 16 : 0; }        /* the wife tells her husband of the wedding: not to the other one, he goes there */
OVL_HOOK(11, 800e7798, event_cmd_enter_mode) { int over = !(s16)A0 && wed_scene(scene()); if (!(s16)A0 && attends()) A0 = 1; if (stowed && over) stow(0); o11_800e7798_orig(); }      /* the day is over, for the husband it is after the talk with his wife */
OVL_HOOK(11, 800e87a0, event_cmd_queue_event) {     /* after the wedding she asks what to call him */
    int id = (s16)A0; if (!A2 && ((id >= 80 && id <= 84) ? attends() : girl_of(id) && !mine_(id))) { V0 = 1; return; }
    o11_800e87a0_orig();
}
OVL_HOOK(11, 800e6744, event_cmd_test_var) {        /* is she fond enough of him to say yes; not when she is the other one's */
    int no = (s16)A0 == 31 && RD16(ASKED + 2) == 300 && taken((s16)A1);
    o11_800e6744_orig(); if (no) V0 = 0;
}
int wed_not_mine(int op, int arg, int x) { return op == 2 && !arg && x == HIM && attends(); }      /* "they are married now": the groom's game says it */
void wed_night(void) { if (stowed) stow(0); }        /* to a wedding of the village they go as the day ends */
void wed_tick(void) { int id; if (stowed && link_role && !mine.busy && !RD32(0x800A0490u) && !in_the_morning(scene())) stow(0);
    if (link_live() && !mine.busy && !RD32(0x800A0490u) && (id = his_wedding())) go(id); }        /* he was up before me */

/* ------------------------------------------------------------ the days */
void o11_800c1280_orig(void); void o11_800c12dc_orig(void); void o11_800bf8b8_orig(void); void o11_80104ec8_orig(void);
OVL_HOOK(11, 800c1280, clock_find_date_entry) {     /* is there something on that day: also the wedding of the other one, or one in the village */
    int s = (s16)A0, d = (s16)A1, i; const s16 *w = family_date(!own_()); o11_800c1280_orig(); if (V0 || !two()) return;
    if (family_bride(!own_()) > 0 && family_single(!own_()) && w[1] == s && w[2] == d) V0 = 99;
    for (i = 0; i < 5; i++) { u32 r = RIVALS + (u32)i * 12; if ((s16)RD16(r + 8) > 0 && (s16)RD16(r) >= (s16)RD16(CLOCK) && (s16)RD16(r + 2) == s && (s16)RD16(r + 4) == d) V0 = 99; }
}
OVL_HOOK(11, 800c12dc, clock_update_event_dates) { const s16 *w = family_date(!own_()); o11_800c12dc_orig(); if (link_role && family_bride(!own_()) > 0 && w[0] == (s16)RD16(CLOCK) && w[1] == (s16)RD16(CLOCK + 2) && w[2] == (s16)RD16(CLOCK + 4)) WR32(0x8006C874u, RD32(0x8006C874u) | 1u << 12); }
OVL_HOOK(11, 800bf8b8, weather_roll_tomorrow) {     /* never a storm on a wedding */
    int s = (s16)RD16(CLOCK + 2), d = (s16)RD16(CLOCK + 4) + 1; const s16 *w = family_date(!own_()); u32 a = RD32(WED), b = RD32(WED + 4); if (d > 29) { d = 0; s = (s + 1) & 3; }
    if (two() && family_bride(!own_()) > 0 && family_single(!own_()) && w[1] == s && w[2] == d) { WR16(WED + 2, s); WR16(WED + 4, d); }
    o11_800bf8b8_orig(); WR32(WED, a); WR32(WED + 4, b);
}
/* may she and the other man of the village come closer: not when one of the two players has her or she loves him */
OVL_HOOK(11, 80104ec8, farm_event_available) {
    int id = (s16)A0, g = id >= 10 && id <= 13 ? POPURI : (id >= 14 && id <= 17) || id == 107 || id == 36 ? ANN : id >= 19 && id <= 23 ? KAREN : (id >= 24 && id <= 26) || id == 111 ? ELLI : (id >= 27 && id <= 30) || id == 109 ? MARY : 0, i; u32 bride, love, a; cpu_t keep = cpu;
    o11_80104ec8_orig(); if (!V0 || !g || !two()) return;
    if (id == 36) { if (taken(ANN) && !family_single(!own_())) V0 = 0; return; }
    if (taken(g)) { V0 = 0; return; }
    if (!link_role || !link_up()) return;
    for (i = 0; GIRL[i] != g; i++) {}
    a = PEOPLE + (u32)g * 468 + 4; bride = RD16(WED + 10); love = RD16(a); WR16(WED + 10, family_bride(!own_())); WR16(a, other.love[i]); cpu = keep; o11_80104ec8_orig(); WR16(WED + 10, bride); WR16(a, love);
}
