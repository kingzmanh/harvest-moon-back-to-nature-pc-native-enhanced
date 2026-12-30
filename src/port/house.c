/* Each player has a house of his own. From outside there is one building; at its door one is asked into which
 * house. The game knows one house only: how far it is built and what lies in its boxes. Here are both. The one that
 * this game is in ("view") stands where the game looks for it, the other one waits in "away_". To the other game
 * everything is told as if the first player's house stood there (house_out ... house_in): place 2 is his house,
 * place 0x45, which the game does not have, is the second player's. */
#include <stdlib.h>
#include <string.h>
#include "link.h"
#define FLAGS 0x8006C870u
#define GLOBAL 0x8006C844u
#define CLOCK 0x80070CF0u
#define LEVEL 0x80070D06u
#define COUNTDOWN 0x80070D10u       /* so many nights until the woodcutter is done */
#define BOXES 0x80070D42u
#define BOXLEN 1152u
#define PLAYER 0x80071A00u
#define ANIMALS 0x800742ECu
#define PEOPLE 0x80076220u
#define RUNS 0x8007A5C4u
#define HELPERS 0x8007A638u
#define EVENT_MODE 0x800A0490u
#define AREA 0x800A046Cu
#define AREA_PLACE 0x8009F78Eu
#define PRESSED 0x801231F8u
#define HOUSE_MAP 0x50
enum { HERE = 2, THERE = 0x45, BUILDING = 0x38, FIRST = 0x3B, SECOND = 0x3D };
house_t house_two; u16 house_order;     /* the house that is not here now, as a rule the second player's; whose house the woodcutter builds at */
int house_view; static int out_, want = -1, asks, at_, swallow; static u32 says, held_;
static u16 first_flags;
static u8 *mem(u32 a) { return psx_ram + (a & 0x3FFFFF); }
static int flag(int n) { return RD32(FLAGS + (u32)n / 32 * 4) >> (n % 32) & 1; }
static void set_flag(int n, int on) { u32 a = FLAGS + (u32)n / 32 * 4, b = 1u << (n % 32); WR32(a, on ? RD32(a) | b : RD32(a) & ~b); }
int house_own(void) { return link_role == 2; }
static void place(u32 a) { u32 v = RD16(a); if (v == HERE) WR16(a, THERE); else if (v == THERE) WR16(a, HERE); }
/* ------------------------------------------------------------ his wife and his child */
#define WED 0x80071CC0u             /* the day, the groom, the bride */
#define FAMILY 0x8007AFA4u
#define CHILD (PEOPLE + 36 * 468u)
const u8 GIRL[5] = { 20, 7, 3, 9, 14 };
static const u8 FAM[] = { 0x1B, 0x41, 0x4B, 0x4D, 0x4E, 0x4F, 0x50, 0x51, 0x52, 0x72 };      /* single, married, she was talked to, is cross, expects a child; there is one, how big; she is in bed */
#define SINGLE 1u
#define ESTATE_MARKS 0x80070D30u
#define FEATHER (1u << 21)          /* the shop has sold him the feather: it offers it once, to each of the two */
void house_new(house_t *h) { family_t *f = &h->fam; u16 no = 0xFFFF, id = 36, nowhere = 0x3F; memset(h, 0, sizeof *h); memset(f->wed, 255, 12); memcpy(f->rec + 10, &no, 2); memcpy(f->rec + 12, &no, 2); f->flags = SINGLE; memcpy(f->child, &id, 2); memcpy(f->child + 0x2C, &nowhere, 2); memcpy(f->child + 0x2E, &nowhere, 2); }
static void swap_(u8 *a, u8 *b, u32 n) { while (n--) { u8 t = *a; *a++ = *b; *b++ = t; } }
static void family(void) {          /* the two families change places */
    family_t *f = &house_two.fam; u32 i, v = 0; for (i = 0; i < sizeof FAM; i++) { v |= (u32)flag(FAM[i]) << i; set_flag(FAM[i], f->flags >> i & 1); }
    if (RD32(ESTATE_MARKS) & FEATHER) v |= 1u << 31; WR32(ESTATE_MARKS, (RD32(ESTATE_MARKS) & ~FEATHER) | (f->flags >> 31 ? FEATHER : 0)); f->flags = v;        /* and whether he has been offered the blue feather */
    swap_(mem(WED), f->wed, 12); swap_(mem(FAMILY), f->rec, 52); swap_(mem(CHILD), f->child, 468);
}
static int here_(int v) { return v == (house_view && !out_); }
const s16 *family_date(int v) { static s16 d[2][6]; memcpy(d[v], here_(v) ? mem(WED) : house_two.fam.wed, 12); return d[v]; }
int family_bride(int v) { int b = family_date(v)[5]; return b > 0 && b < 37 ? b : -1; }
int family_single(int v) { return here_(v) ? flag(0x1B) : (int)(house_two.fam.flags & SINGLE); }
static void places(u32 a) { u32 k; place(a + 0x2E); for (k = 0; k < 30; k++) place(a + 228 + k * 8 + 6); }
static void again(u32 a) {          /* to where the plan of the day has her at this hour */
    int s = 0, h = (s16)RD16(CLOCK + 8), now = h * 60 + (s16)RD16(CLOCK + 10); u32 e; if (now < 360) now += 1440;
    while (s < 29) { int t = (s16)RD16(a + 228 + (u32)(s + 1) * 8) + (s16)RD16(a + 10); if (t < 360) t += 1440; if (now < t) break; s++; }
    e = a + 228 + (u32)s * 8; WR16(a + 34, s); WR16(a + 12, 0); WR16(a + 14, RD8(e + 2)); WR16(a + 44, RD16(e + 4)); WR16(a + 46, RD16(e + 6));
}
static void child_looks(void) {     /* the child that was not here has never been drawn: everything but what is its own from the one that is here */
    static const u16 own[][2] = { { 2, 4 }, { 0x24, 12 }, { 0xE4, 240 } }; u8 t[468], *c = house_two.fam.child; int i;
    memcpy(t, mem(CHILD), 468); for (i = 0; i < 3; i++) memcpy(t + own[i][0], c + own[i][0], own[i][1]); memcpy(c, t, 468);
}
/* every picture, all as told to others: the brides are known as brides, and she does what his game says that she does */
void house_wives(void) {
    int v, g; u32 a; for (v = 0; v < 2; v++) if ((g = family_bride(v)) > 0) { a = PEOPLE + (u32)g * 468 + 0x1E; WR16(a, RD16(a) | 8); }
    if (link_role == 2 && link_live() && !mine.busy && (g = family_bride(1)) > 0 && g == family_bride(0) && family_single(1)) {       /* both asked her in the same moment: she is the first player's */
        memset(here_(1) ? mem(WED) : house_two.fam.wed, 255, 12); rt_log("house: %d is the first player's already, blank %u\n", g, vblank_count);
    }
    if (link_role != 1 || !link_live() || mine.busy || mine.bed || other.bed || (g = family_bride(1)) < 0 || family_single(1) || other.date[2] != (s16)RD16(CLOCK + 4) || !house_two.fam.plan_from) return;
    a = PEOPLE + (u32)g * 468; if (!memcmp(mem(a + 228), house_two.fam.plan, 240)) return;
    memcpy(mem(a + 228), house_two.fam.plan, 240); WR32(a + 0x28, (u32)house_two.fam.plan_from); again(a); rt_log("house: his wife %d has another plan today, blank %u\n", g, vblank_count);
}
static void change(int into) {        /* the two houses change places; done twice nothing has happened */
    u8 t[BOXLEN]; u32 i, k, n; u16 l = (u16)RD16(LEVEL);
    if (into) family();
    if (into) first_flags = (u16)(flag(FIRST) | flag(SECOND) << 1);
    WR16(LEVEL, house_two.level); house_two.level = l;
    memcpy(t, mem(BOXES), BOXLEN); memcpy(mem(BOXES), house_two.box, BOXLEN); memcpy(house_two.box, t, BOXLEN);
    set_flag(FIRST, into ? RD16(LEVEL) >= 1 : first_flags & 1); set_flag(SECOND, into ? RD16(LEVEL) >= 2 : first_flags >> 1);
    place(PLAYER + 0xFE);
    for (i = 0; i < 13; i++) place((i < 10 ? ANIMALS + i * 180 : 0x80075FE4u + (i - 10) * 180) + 0x30);
    for (i = 0; i < 20; i++) place(0x800749F4u + i * 184 + 0x30);
    place(0x800759E4u + 0x30); place(0x80075AD4u + 0x30); for (i = 0; i < 7; i++) place(HELPERS + i * 248 + 0x30);
    for (i = 0; i < 37; i++) places(PEOPLE + i * 468);
    for (i = 16; i < 19; i++) for (k = 0, n = RD16(RUNS + 76 + i * 2); k < n; k++) place(RD32(RUNS + i * 4) + k * 24);
    if (!into) family();
}
void house_out(void) { if (house_view && !out_++) change(0); }
void house_in(void) { if (house_view && !--out_) change(1); }
int house_away(void) { return house_view && !out_; }
void o11_801125dc(void);
void house_go(int v) {
    cpu_t keep; if (v == house_view || out_) return; child_looks(); change(v); house_view = v; if (flag(0x4F)) again(CHILD); rt_log("house: now in the %s player's, built %u, blank %u\n", v ? "second" : "first", RD16(LEVEL), vblank_count);
    keep = cpu; SP -= 32; o11_801125dc(); cpu = keep;        /* what the woodcutter offers */
}
/* a farm begins or is read: everything in it is as told to others */
void house_start(const house_t *h) { house_view = out_ = asks = 0; want = -1; house_order = 0; if (h) house_two = *h; else house_new(&house_two);
    if (!link_role) { u32 i, a; for (i = 0; i < 34; i++) { a = (i < 10 ? ANIMALS + i * 180 : i < 13 ? 0x80075FE4u + (i - 10) * 180 : i < 33 ? 0x800749F4u + (i - 13) * 184 : 0x800759E4u) + 0x30; if (RD16(a) == THERE) WR16(a, HERE); } } }        /* he plays alone: the dog that is in the other house comes over */

/* ------------------------------------------------------------ the maps */
void house_his(void) { want = !house_own(); }        /* a scene goes home with the other one, and I with them: to his house */
static int inside_;                  /* he is on his way in: the game asks once more, and which one it is has been settled */
static int goes(void) { return inside_ ? house_view : want >= 0 ? want : RD16(AREA_PLACE) == HERE ? house_view : house_own(); }
static u32 level_of(int v) { return v == house_view ? RD16(LEVEL) : house_two.level; }
static void with_level(u32 l, void (*f)(void)) { u32 was = RD16(LEVEL); WR16(LEVEL, l); f(); WR16(LEVEL, was); }
void o11_800dc388_orig(void); void o11_800dd36c_orig(void); void o11_800dc560_orig(void); void o11_800f1f48_orig(void); void o11_80111f88_orig(void); void o11_80111ee0_orig(void); void o11_800cd9a0_orig(void);
static int is_house(int m) { return m >= HOUSE_MAP && m < HOUSE_MAP + 12; }
OVL_HOOK(11, 800dc388, scene_resolve_selection) { if (link_role && is_house((int)A0)) { A0 = HOUSE_MAP; with_level(level_of(goes()), o11_800dc388_orig); } else if (link_role && (int)A0 >= 0 && (int)A0 < 24) with_level(level_of(0), o11_800dc388_orig); else o11_800dc388_orig(); }        /* on the farm stands the first player's */
OVL_HOOK(11, 800dd36c, farm_layout_index) { with_level(level_of(0), o11_800dd36c_orig); }        /* outside stands the first player's */
OVL_HOOK(11, 800dc560, scene_enter) {
    static const s16 in[3][2] = { { 1377, -842 }, { 3035, -842 }, { 2855, 850 } }; int m = (int)RD32(AREA), v, enters = (int)A0; u32 door = RD32(0x800A0380u);
    if (!link_role) { o11_800dc560_orig(); return; }
    v = is_house(m) ? goes() : house_own(); { cpu_t keep = cpu; house_go(v); cpu = keep; } want = -1;
    inside_ = is_house(m); o11_800dc560_orig(); inside_ = 0;
    if (enters && is_house(m) && getenv("HMBTN_HOUSELOG")) rt_log("house: map %u, exit %08x, at %d,%d\n", RD32(AREA), door, (s32)RD32(PLAYER + 0x100), (s32)RD32(PLAYER + 0x108));
    if (enters && is_house(m) && door && RD16(LEVEL) < 3) { WR32(PLAYER + 0x100, (u32)(s32)in[RD16(LEVEL)][0]); WR32(PLAYER + 0x108, (u32)(s32)in[RD16(LEVEL)][1]); }
}
/* where he stands when he has joined and in the morning: the second player beside his bed, whichever size his house has; the original's place is in the middle of the room */
void o11_800cd0c0_orig(void);
OVL_HOOK(11, 800cd0c0, house_door_position) {
    static const s16 bed[3][2] = { { -1080, -500 }, { -2780, -550 }, { -2660, -2180 } }; u32 to = A0, from = RA, l = RD16(LEVEL); o11_800cd0c0_orig();
    if (link_role != 2 || l > 2 || (from != 0x800BC604u && from != 0x800DE0B0u)) return;        /* only there: story scenes and a finished house ask for it too */
    WR32(to, (u32)(s32)bed[l][0]); WR32(to + 8, (u32)(s32)bed[l][1]); if (getenv("HMBTN_HOUSELOG")) rt_log("house: he stands by his bed, built %u, blank %u\n", l, vblank_count);
}
/* where the people of the village go today: his wife is at home in the first player's house, the other one's wife in the other house */
OVL_HOOK(11, 800f1f48, cue_history_reset) {
    static u8 rec[468]; u32 base = A0, a; int g; house_out(); g = family_single(1) ? -1 : family_bride(1); a = PEOPLE + (u32)g * 468;
    if (link_role == 2) { family(); o11_800f1f48_orig(); if (g > 0) memcpy(rec, mem(a), 468); places(CHILD); family(); A0 = base; }        /* she and the child go by how things stand in that family */
    o11_800f1f48_orig();
    if (g > 0) { if (link_role == 2) memcpy(mem(a), rec, 468); places(a); if (link_role == 2) { memcpy(house_two.fam.plan, mem(a + 228), 240); house_two.fam.plan_from = (s32)RD32(a + 0x28); } }
    house_in();
}
void o11_800c32c8_orig(void);
OVL_HOOK(11, 800c32c8, villager_set_action) {       /* the other one's wife: with a child in her arms, or in bed */
    int o = !(house_view && !out_), swap; swap = link_role && !family_single(o) && family_bride(o) > 0 && A0 == PEOPLE + (u32)family_bride(o) * 468;
    if (!swap) { o11_800c32c8_orig(); return; }
    family(); with_level(house_two.level, o11_800c32c8_orig); family();
}

/* ------------------------------------------------------------ the woodcutter */
OVL_HOOK(11, 80111ee0, milestone_arm_countdown) { house_order = (u16)house_own(); o11_80111ee0_orig(); }
OVL_HOOK(11, 80111f88, milestone_tick) {
    int his = house_order && !house_view && !out_ && flag(BUILDING) && !RD16(COUNTDOWN); if (his) house_go(1);
    o11_80111f88_orig(); if (his) { cpu_t keep = cpu; house_go(0); cpu = keep; house_order = 0; }
}

/* ------------------------------------------------------------ at the door, and at the bed */
void o11_800bdce8(void); void o11_8011d264(void); void o11_80111ee0(void);
static int at_the_door(void) {
    cpu_t keep = cpu; u32 z, f = RD32(PLAYER + 0x6C); if (RD16(AREA_PLACE) != 1 || RD32(EVENT_MODE) || (f & 0x902)) return 0;
    SP -= 32; A0 = 0x800A0000u - 2164; A1 = PLAYER + 0x100; A2 = 1; o11_800bdce8(); z = V0; cpu = keep;
    return z && RD16(z + 2) == HOUSE_MAP && RD16(z + 8) == RD16(PLAYER + 0x38);
}
OVL_HOOK(11, 800cd9a0, player_zone_action) { { static int off = -1; if (off < 0) off = getenv("HMBTN_TOUR") != 0; if (off) { V0 = 2; return; } }        /* tests: nobody leaves while the places are gone round */
    if (asks) { V0 = 0; return; }
    if (want < 0 && link_both() && RD32(PRESSED) & 0x40 && at_the_door()) { asks = 1; at_ = house_own(); V0 = 0; return; }
    o11_800cd9a0_orig();
}
void o11_800c7ac0_orig(void);
OVL_HOOK(11, 800c7ac0, player_act_zone_front) {        /* each sleeps in his own bed */
    u32 g = RD32(GLOBAL); o11_800c7ac0_orig();
    if (V0 == 2 && link_role && house_view != house_own() && RD16(AREA_PLACE) == HERE) { WR32(GLOBAL, g); WR16(0x801273DAu, 0xFF); V0 = 0; says = vblank_count + 150; }
}
static void test(void) {            /* tests: HMBTN_BUILD=blank: I have ordered a building at the woodcutter's; HMBTN_HOUSELOG=1: what the two houses are */
    static u32 b; static int l = -1, last = -1; int now; if (l < 0) { l = getenv("HMBTN_HOUSELOG") != 0; b = getenv("HMBTN_BUILD") ? (u32)atoi(getenv("HMBTN_BUILD")) : 0; }
    if (b && vblank_count > b && link_live()) { cpu_t keep = cpu; b = 0; set_flag(BUILDING, 1); SP -= 32; o11_80111ee0(); cpu = keep; rt_log("house: ordered, for player %d, blank %u\n", house_order + 1, vblank_count); }
    { static int box = -1, id; if (box < 0 && (!getenv("HMBTN_BOX") || sscanf(getenv("HMBTN_BOX"), "%d:%d", &box, &id) != 2)) box = 0;        /* tests: HMBTN_BOX=blank:thing: it lies in the first box of the house where I am */
      if (box > 0 && vblank_count > (u32)box) { box = 0; WR16(BOXES, id); WR16(BOXES + 4, 1); rt_log("house: a thing %d in this box, blank %u\n", id, vblank_count); }
      if (l && vblank_count % 600 == 0) { u16 o; memcpy(&o, house_two.box, 2); rt_log("house: in the box here %d, over there %d, blank %u\n", RD16(BOXES), o, vblank_count); } }
    { static u32 w[2]; static int g, n; if (!w[1]) { w[1] = 1; if (!getenv("HMBTN_WED") || sscanf(getenv("HMBTN_WED"), "%u:%d:%d", w, &g, &n) != 3) w[0] = 0; }        /* tests: HMBTN_WED=blank:girl:days: I am engaged to her, the wedding is in so many days */
      if (w[0] && vblank_count > w[0]) { void o11_800ef6e4(void); cpu_t keep = cpu; int d; w[0] = 0; WR16(PEOPLE + (u32)g * 468 + 4, 65000); WR16(LEVEL, 2); set_flag(FIRST, 1); set_flag(SECOND, 1); SP -= 32; A0 = 2; A1 = (u32)g; o11_800ef6e4(); cpu = keep; d = RD16(CLOCK + 4) + n; WR16(WED, RD16(CLOCK)); WR16(WED + 2, RD16(CLOCK + 2)); WR16(WED + 4, d); if (n < 0) { int s_ = g == 20 ? 162 : g == 7 ? 163 : g == 3 ? 164 : g == 9 ? 165 : 166; set_flag(0xC8 + s_, 1); set_flag(0xFB + s_, 1); } if (n < 0) { void o11_800ef488(void); keep = cpu; SP -= 32; A0 = (u32)-1; o11_800ef488(); cpu = keep; } rt_log("house: engaged to %d, the wedding on day %d, blank %u\n", g, d, vblank_count); } }
    { static u32 w = 1, b = 1, n, l_; if (w == 1) { const char *e = getenv("HMBTN_BABY"), *f = getenv("HMBTN_LEVEL"); w = b = 0; if (e) sscanf(e, "%u:%u", &w, &n); if (f) sscanf(f, "%u:%u", &b, &l_); }      /* tests: HMBTN_BABY=blank:days: she has expected a child for so long; HMBTN_LEVEL=blank:level: my house */
      if (w && vblank_count > w && link_role && !here_(link_role != 2)) { w = 0; if (n >= 100) { set_flag(0x4F, 1); set_flag(0x50, 1); WR16(FAMILY + 2, n - 100); WR32(FAMILY + 0x14, 1); memcpy(mem(FAMILY + 0x18), mine.name, 12); WR32(CHILD + 0x24, RD32(0x80071A00u + 0x24)); } else WR16(FAMILY + 4, n); WR16(FAMILY + 8, 30); if (n < 100) set_flag(0x4E, 1); rt_log("house: a child in %d days, blank %u\n", 60 - (int)n, vblank_count); }
      if (b && vblank_count > b) { b = 0; WR16(LEVEL, l_); set_flag(FIRST, l_ > 0); set_flag(SECOND, l_ > 1); } }
    { static char was_[200]; char t[200]; int v, k = 0; if (l) { for (v = 0; v < 2; v++) { int b = family_bride(v); u32 a = PEOPLE + (u32)(b > 0 ? b : 0) * 468; const s16 *d = family_date(v); k += sprintf(t + k, " %d: bride %d, single %d, day %d/%d/%d, at %x, child %d;", v + 1, b, family_single(v), d[0], d[1], d[2], b > 0 ? RD16(a + 0x2E) : 0, here_(v) ? flag(0x4F) : (int)(house_two.fam.flags >> 5 & 1)); } if (strcmp(t, was_)) { strcpy(was_, t); rt_log("family:%s blank %u\n", t, vblank_count); } } }
    if (!l) return; now = (int)(level_of(0) | level_of(1) << 4 | (u32)house_order << 8 | (u32)RD16(COUNTDOWN) << 12 | RD16(0x80070D08u) << 16 | RD16(0x80070D0Au) << 20 | (u32)flag(BUILDING) << 24);
    if (now != last) { last = now; rt_log("house: built 1: %u 2: %u, order %u, %d nights, barn %u, coop %u, building %d, flags %d%d, blank %u\n", level_of(0), level_of(1), house_order, (s16)RD16(COUNTDOWN), RD16(0x80070D08u), RD16(0x80070D0Au), flag(BUILDING), flag(FIRST), flag(SECOND), vblank_count); }
}
void o11_80111ee0(void);
void house_frame(void) {            /* every picture, at its beginning: the question at the door */
    u32 pad = RD32(0x8005E3A8u), s, h, p; int yes = 0; cpu_t keep; test();
    if (says > vblank_count) coop_house(house_view, -1);
    if (!asks && !swallow) { held_ = ~0u; return; }
    h = RD32(pad + 4); p = h & ~held_; held_ = h; WR32(pad, 0); WR32(pad + 4, 0); WR32(pad + 8, 0); if (!asks) { if (!h) swallow = 0; return; }        /* they are not for the game */
    if (!link_both() || !at_the_door()) { asks = 0; return; }
    swallow = 1;
    keep = cpu; SP -= 48; s = SP + 32; WR16(s, at_); if (p & 0x20) { asks = 0; A0 = 1; f_8001fabc(); } else { WR32(pad + 8, p); A0 = s; o11_8011d264(); yes = V0 == 1; at_ = (s16)RD16(s); WR32(pad + 8, 0); }
    cpu = keep; if (asks) coop_house(0, at_);
    if (!yes) return;
    asks = 0; want = at_; WR32(PRESSED, RD32(PRESSED) | 0x40); keep = cpu; SP -= 32; A0 = PLAYER; o11_800cd9a0_orig(); cpu = keep; if (!RD32(EVENT_MODE)) want = -1;
    rt_log("house: he wants into the %s player's, blank %u\n", at_ ? "second" : "first", vblank_count);
}
