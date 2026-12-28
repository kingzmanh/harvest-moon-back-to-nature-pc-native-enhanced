/* The festivals for two. Each game plays the festival's own scene: both walk about and talk as they like. The show,
 * the contest or the race begins for both at the same moment: whoever asks for it waits at a gate in the scene, the
 * other one is brought beside him, and then both see the same thing with the same end.
 * A scene is a list of steps of 16 bytes (see event_script.c): what to do, where to go on when it is done and when
 * it is not, whether the picture ends here, and four numbers. */
#include <stdlib.h>
#include <string.h>
#include "link.h"
#define GLOBAL 0x8006C844u
#define PLAYER 0x80071A00u
#define PEOPLE 0x80076220u
#define ASKED RD32(0x8006C868u)      /* what has been asked for: its kind, the scene */
#define BASE 0x801291B0u
#define CURSOR 0x801291B4u
#define STEP 0x80129224u
#define VARS 0x80129560u
#define NVARS 20
#define GAMES 0x8007AE54u           /* what the races and games have to know and how they ended */
#define DAYS 0x8007AE78u
#define DICE (GP + 28)
#define PADS 0x8005E3A8u
#define GATE 0x7ABC
enum { TEAM = 1, OWN = 2, DISH = 4, HEN = 8, RACE = 16, POT = 32 };        /* the leader's team; each with a partner of his own; each with a dish; a hen in his hands; the races of the day are counted; he stands at the foot of the ladder */
enum { NOT, HOLD, PROLOGUE, LOOP, TALK, GATED, COMING, READY, SHOW, ALONE };
static const struct { s16 scene, loop, go, how, x, z, go2; } FEST[] = {
    { 401,  39,   0, 0,    330, 0 },          /* New Year, at the inn */
    { 402,  31, 117, OWN,  330, 0 },          /* New Year, the dance in the square */
    { 404,  50,  95, 0,    330, 0 },          /* the Spring Goddess */
    { 411,  63, 170, RACE, 330, 0 }, { 443, 59, 0, 0, 330, 0 },                                             /* the horse race, and after it */
    { 413,  41, 184, DISH, 330, 0 }, { 444, 41, 184, DISH, 330, 0 }, { 445, 41, 184, DISH, 330, 0 }, { 446, 41, 184, DISH, 330, 0 }, { 447, 41, 184, DISH, 330, 0 },      /* the cooking */
    { 414,  44,  95, 0,    0, 330 }, { 448, 102, 0, 0, 330, 0 },                                            /* the swimming */
    { 416,  70, 119, HEN | TEAM, 330, 0, 127 },    /* the hens */
    { 417,  33, 102, TEAM, 330, 0, 95 }, { 449, 123, 0, 0, 330, 0 },                                            /* the tomatoes */
    { 419,  42, 117, 0,    330, 0 }, { 427, 42, 117, 0, 330, 0 },                                           /* the cows, the sheep */
    { 420,  30,  95, 0,    0, 330 },          /* the fireworks */
    { 422,  33,  79, 0,    330, 0 },          /* the music */
    { 424,  21,  93, POT,  330, 0 },          /* the harvest */
    { 425,  41,  47, 0,    330, 0 },          /* the moon */
    { 429,  74, 134, TEAM, 330, 0 },          /* the dogs */
    { 438,  15,  43, 0,    330, 0 },          /* New Year's Eve */
};
#define NFEST (int)(sizeof FEST / sizeof FEST[0])
typedef struct { s16 scene, stage, race, talk, go, done, dish, score, at, pad; s32 vars[NVARS], bride[2]; u32 anim; u8 games[36]; } fest_t;
static fest_t me, him, told;
static int f = -1, fresh, hold, gate, joiner, coming, seen_loop, bursts; static u32 since, step_was[8], count;
void fest_words(int kind);
static u8 *mem(u32 a) { return psx_ram + (a & 0x3FFFFF); }
static int at(void) { return (int)(RD32(CURSOR) - RD32(BASE)) / 16; }
static void to(int step) { WR32(CURSOR, RD32(BASE) + (u32)step * 16); WR32(STEP, step); }
static int say(void) { static int s = -1; if (s < 0) s = getenv("HMBTN_LINKLOG") != 0; return s; }
static int with_me(void) { return link_live() && f >= 0 && him.scene == me.scene && him.stage > HOLD && him.stage != ALONE; }
static int pair_; int fest_pair(void) { return pair_; }        /* both have gone to the race together */
static int i_won;                  /* the game is over and I have won, not he: my place is the winner's (won together: he stands beside me) */
static int today(void) { return me.scene * 32 + (RD16(0x80070CF4u) & 31); }
static void stage(int s) { if (me.stage != s && say()) rt_log("fest: scene %d, stage %d -> %d, he %d in %d, step %d, blank %u\n", me.scene, me.stage, s, him.stage, him.scene, at(), vblank_count); me.stage = (s16)s; }
static void never(u32 a, u32 g) { WR32(a, 38u | 0xFFu << 8 | g << 16 | 1u << 24); WR16(a + 4, GATE); WR16(a + 6, 0xFFFF); WR32(a + 8, 4); WR32(a + 12, 1); }     /* a step that is never done */
static void shut(void) {            /* the gate */
    int i, j;
    for (j = 0; j < 2; j++) {
        u32 g = (u32)(j ? FEST[f].go2 : FEST[f].go), a = RD32(BASE) + g * 16; if (!g) continue;
        for (i = 0; i < 4; i++) step_was[j * 4 + i] = RD32(a + (u32)i * 4);
        never(a, g);
    }
    gate = 1;
}
static void open_(int s) {
    int i, j; if (gate) for (j = 0; j < 2; j++) { u32 g = (u32)(j ? FEST[f].go2 : FEST[f].go); if (g) for (i = 0; i < 4; i++) WR32(RD32(BASE) + g * 16 + (u32)i * 4, step_was[j * 4 + i]); }
    gate = 0; bursts = 0; stage(s);
}
static int mine_yields(void) { return me.go != him.go ? me.go == FEST[f].go2 : link_role == 2; }       /* both have asked: whose show it is */
static void begin(void) {
    int i, id = (s16)RD16(ASKED + 2), was = me.done; memset(&me, 0, sizeof me); me.done = (s16)was; f = -1; gate = hold = joiner = coming = seen_loop = 0; me.talk = -1; me.bride[0] = -1;
    for (i = 0; i < NFEST; i++) if (FEST[i].scene == id) f = i;
    { extern int wed_skip(int); int s = wed_skip(id); if (s) to(s); }
    if (f < 0) { scene_begin(id); return; }
    me.scene = (s16)id; if (id == 411 && getenv("HMBTN_RACE") && vblank_count < 3400) WR8(DAYS + 46, atoi(getenv("HMBTN_RACE")));        /* tests: which race is next */
    if (id == 429 && getenv("HMBTN_DOG")) WR8(DAYS + 43, 1);        /* tests: the dog has been entered */
    me.pad = RD8(DAYS + 43); me.race = RD8(DAYS + 46); if (FEST[f].go) shut();
    if (link_role == 2 && (link_live() || link_away())) hold = 8;        /* when both come at once the first player's game is the first */
    stage(hold ? HOLD : PROLOGUE); joiner = !hold && with_me();
}
static int lost(void); static int won(void);
static int fade(int in, int frames) { cpu_t keep = cpu; int v; void o11_800e6d2c(void); SP -= 32; A0 = (u32)in; A1 = (u32)frames; A2 = frames != 0; A3 = 0; o11_800e6d2c(); v = V0 == 1; cpu = keep; return v; }
static void lock(void) { cpu_t keep = cpu; void o11_800e63c8(void); SP -= 32; A0 = A1 = A2 = A3 = 0; o11_800e63c8(); cpu = keep; }
static void better(void) {          /* the better dish of both stands for the farm */
    s32 *h = him.vars; if (!(FEST[f].how & DISH) || !h[11]) return;
    if (!RD32(VARS + 44) || h[12] > (s32)RD32(VARS + 48) || (h[12] == (s32)RD32(VARS + 48) && link_role == 2)) { WR32(VARS + 44, h[11]); WR32(VARS + 48, h[12]); { cpu_t keep = cpu; void o11_800f0a58(void); SP -= 32; A0 = (u32)h[11]; o11_800f0a58(); cpu = keep; } }
}
static int taken(s32 x, s32 z) {    /* somebody stands there */
    int i; for (i = 0; i < 37; i++) { u32 a = PEOPLE + (u32)i * 468; s32 dx, dz; if ((s16)RD16(a) < 0 || (RD16(a + 0x1E) & 0x300) != 0x300) continue; dx = (s32)RD32(a + 0x60) - x; dz = (s32)RD32(a + 0x68) - z; if (dx * dx + dz * dz < 260 * 260) return 1; } return 0;
}
static void beside(void) {          /* to his side, where nobody stands */
    static const s16 way[6][2] = { { 330, 0 }, { -330, 0 }, { 0, 330 }, { 0, -330 }, { 330, 330 }, { -330, -330 } }; int i, k = 0; cpu_t keep;
    for (i = 5; i >= 0; i--) if (!taken(other.at[0] + way[i][0], other.at[2] + way[i][1])) k = i;
    WR32(PLAYER + 0x100, other.at[0] + way[k][0]); WR32(PLAYER + 0x104, other.at[1]); WR32(PLAYER + 0x108, other.at[2] + way[k][1]); WR16(PLAYER + 0x38, other.facing);
    keep = cpu; { void o11_800cb4e0(void); SP -= 32; o11_800cb4e0(); } cpu = keep;
}
static void come(void) {            /* he has asked for the show: I am brought to him */
    s32 mine_[2] = { (s32)RD32(VARS + 44), (s32)RD32(VARS + 48) }; int i;
    if (coming == 1) {
        for (i = 0; i < NVARS; i++) WR32(VARS + (u32)i * 4, him.vars[i]);
        if (FEST[f].how & DISH) { s32 a = him.vars[11], b = him.vars[12]; if (mine_[0] && (!a || mine_[1] > b || (mine_[1] == b && link_role == 1))) { WR32(VARS + 44, mine_[0]); WR32(VARS + 48, mine_[1]); } else if (a) { cpu_t keep = cpu; void o11_800f0a58(void); SP -= 32; A0 = (u32)a; o11_800f0a58(); cpu = keep; } }
        if (FEST[f].how & TEAM) memcpy(mem(GAMES), him.games, 36);
        me.go = him.go; to(him.go); lock(); fade(0, 48); stage(COMING); coming = 2; since = vblank_count;
    } else if (coming == 2 && vblank_count - since > 8 && fade(0, 0)) { beside(); lock(); fade(1, 48); coming = 3; since = vblank_count; }
    else if (coming == 3 && vblank_count - since > 8 && fade(1, 0)) { coming = 4; stage(READY); }
    else if (coming == 4 && (him.stage == SHOW || !with_me())) { coming = 0; open_(with_me() ? SHOW : ALONE); }
}
static int may_go(int near_) { return vblank_count - since > (near_ ? 180u : 90u); }        /* not by the last press of the talk */
static void wait_(void) {           /* I have asked for it */
    int near_ = with_me(); u32 pad = RD32(PADS);
    if ((!link_live() && !link_away()) || (link_live() && !him.scene && (him.done == today() || other.bed))) { open_(ALONE); return; }        /* he has been already */
    if (near_ && (FEST[f].how & OWN)) { if (him.stage == GATED || him.stage == SHOW) open_(SHOW); }
    else if (near_ && him.stage == GATED) { if (mine_yields()) coming = 1; }
    else if (near_ && him.stage == READY) { better(); open_(SHOW); }
    else if (near_ && him.stage == SHOW) open_(SHOW);
    if (me.stage == GATED && !coming && may_go(near_) && !(near_ && (him.stage == COMING || him.stage == READY)) && (RD32(pad + 4) & 0x40)) open_(ALONE);        /* cross: without him */
}
void o11_800e40cc_orig(void); void o11_800e3dc8_orig(void); void o11_800e4280_orig(void); void o11_800e78e4_orig(void); void o11_800ed7e0_orig(void);
void o11_800e9d28_orig(void);
/* after a game: he has won, and I see him honoured: the scene is the winner's for both, the prize is only his */
OVL_HOOK(11, 800e9d28, event_cmd_dispatch) {
    int op = (s16)A0, arg = (s16)A1, x = (s32)A2; extern int wed_not_mine(int, int, int);
    if (wed_not_mine(op, arg, x)) { V0 = 1; return; }
    o11_800e9d28_orig();
    if (op == 12 && arg == 5 && getenv("HMBTN_WON")) V0 = 1;        /* tests */
    if (op == 12 && arg == 5) { i_won = V0 == 1 && games_theirs < 0 && x != 1 && x != 2 && !games_both; if (x == games_theirs && link_up()) { V0 = 1; if (x == 4) never(RD32(BASE) + 46 * 16, 46); } if (say()) rt_log("fest: the end of game %d: he %d, I %d, result %d, blank %u\n", x, games_theirs == x, i_won, (int)V0, vblank_count); }
}
void o11_800ec52c_orig(void); void o11_800e8f78_orig(void); void o11_800e8e78_orig(void); void o11_800e46a8_orig(void);
OVL_HOOK(11, 800e3dc8, event_script_start) { o11_800e3dc8_orig(); fresh = link_role != 0; }
int fest_same(void) { return f >= 0 && me.stage == SHOW && with_me() && him.stage == SHOW; }        /* both see the same scene, word for word */
OVL_HOOK(11, 800e4280, event_script_finish) { scene_end(); if (f >= 0) { pair_ = me.stage == SHOW && (with_me() || link_away()); stage(NOT); games_theirs = -1; games_both = i_won = 0; me.done = today(); me.scene = 0; f = -1; } o11_800e4280_orig(); }
OVL_HOOK(11, 800e40cc, event_script_run) {
    int i, now = 0, k; u32 gold; if (fresh) { fresh = 0; begin(); }
    if (f < 0) { if (!scene_run()) o11_800e40cc_orig(); return; }
    if (hold) { if (--hold) { V0 = 0; return; } stage(PROLOGUE); joiner = with_me(); if (joiner && say()) rt_log("fest: he is here already, blank %u\n", vblank_count); }
    if (games_theirs == 4 && me.scene == 448 && at() == 46 && (!link_live() || him.scene != 448 || him.at >= 55)) to(55);        /* the prize was his: I have looked on */
    k = joiner && me.stage == PROLOGUE && (FEST[f].how & RACE);        /* the race that is on is counted once, not once for each of us */
    if (k) { now = RD8(DAYS + 46); WR8(DAYS + 46, him.race); }
    gold = RD32(PLAYER + 0x5C); o11_800e40cc_orig(); if (f < 0) return;
    if (link_role == 2 && me.stage == SHOW && with_me() && him.stage == SHOW && !(FEST[f].how & OWN)) WR32(PLAYER + 0x5C, gold);        /* the prize is for the farm: once */
    if (k && RD8(DAYS + 46) == him.race) WR8(DAYS + 46, now);
    i = at();
    if (me.stage > READY && !gate && i == FEST[f].loop) { if (lost() && won()) WR32(VARS + 52, 99);        /* they do not congratulate me */
        stage(LOOP); }      /* the show is over, they stand about again */
    if (me.stage < GATED) {
        me.dish = (FEST[f].how & DISH) ? (s16)RD32(VARS + 44) : 0; me.score = me.dish ? (s16)RD32(VARS + 48) : 0;
        if (i == FEST[f].loop) { seen_loop = 1; stage(LOOP); } else if (gate && (i == FEST[f].go || (FEST[f].go2 && i == FEST[f].go2))) { me.go = (s16)i; stage(GATED); since = vblank_count; } else if (seen_loop) stage(TALK);
        me.talk = (s16)(me.stage == TALK && (s32)RD32(VARS) > 0 && (s32)RD32(VARS) < 37 ? (s32)RD32(VARS) : -1); me.anim = me.talk > 0 ? RD32(PEOPLE + (u32)me.talk * 468 + 0xB4) : 0;
        if (me.stage == LOOP && gate && with_me() && him.stage == GATED && !(FEST[f].how & OWN) && !(RD32(GLOBAL) & 0x18000000u)) coming = 1;
    }
    { static u32 t_ = 1; static int to_; const char *e = getenv("HMBTN_FESTGO"); if (t_ == 1) { t_ = e ? (u32)atoi(e) : 0; to_ = e && strchr(e, ':') ? atoi(strchr(e, ':') + 1) : 0; } if (t_ && vblank_count > t_ && me.stage == LOOP && gate) { to(to_ ? to_ : FEST[f].go); t_ = 0; } }        /* tests */
    if (coming) come(); else if (me.stage == GATED) wait_();
    if ((FEST[f].how & HEN) && me.stage == SHOW && him.scene == me.scene && RD16(GAMES) == 0 && (him.games[0] | him.games[1])) memcpy(mem(GAMES), him.games, 8);        /* the hen is in his hands, not in mine */
    if (me.scene == 429 && me.stage == SHOW && him.scene == me.scene && him.pad == 1) WR8(DAYS + 43, 1);        /* he has entered the dog of the farm */
    V0 = 0;
}
/* chance: in the show the dice fall alike in both games */
static int alike(u32 *keep, u32 more) { u32 h; if (f < 0 || me.stage != SHOW) return 0; *keep = RD32(DICE); h = (u32)me.scene * 2654435761u ^ (u32)at() * 40503u ^ more * 97u ^ (u32)RD16(0x80070CF4u) * 7919u ^ (u32)RD16(0x80070CF0u) * 104729u; h ^= h >> 13; h *= 1274126177u; WR32(DICE, h ^ h >> 16); return 1; }
OVL_HOOK(11, 800e78e4, event_cmd_random) { u32 k; if ((A0 & 0xFFFF) == GATE) { V0 = 0; return; } if (alike(&k, 1)) { o11_800e78e4_orig(); WR32(DICE, k); } else o11_800e78e4_orig(); }
OVL_HOOK(11, 800ed7e0, event_cmd_pick_bride) {       /* the girl of the evening is the one of him who was there first */
    int out = (s16)A1; o11_800ed7e0_orig(); if (f < 0) return;
    if (joiner && him.bride[0] >= 0) { V0 = (u32)him.bride[0]; if (V0 && out != -1) WR32(VARS + (u32)out * 4, him.bride[1]); }
    me.bride[0] = (s32)V0; me.bride[1] = out != -1 ? (s32)RD32(VARS + (u32)out * 4) : 0;
}
/* the horses are the same ones for both, and so is the race */
static u32 day_dice(u32 more) { u32 h = (u32)RD16(0x80070CF0u) * 104729u + (u32)RD16(0x80070CF4u) * 7919u + (u32)RD16(0x80070CF2u) * 611953u + more * 40503u + 77; h ^= h >> 13; h *= 1274126177u; return h ^ h >> 16; }
void f_8002206c_orig(void);
HOOK_FN(8002206c, shop_restock) { u32 k = RD32(DICE); if (link_role && f >= 0) WR32(DICE, day_dice(1)); f_8002206c_orig(); if (link_role && f >= 0) WR32(DICE, k); }
void o17_800b8790_orig(void);
OVL_HOOK(17, 800b8790, mg1_start_race) { extern int horses_wait(void); if (horses_wait()) return; if (link_role) WR32(DICE, day_dice(100u + RD8(DAYS + 46))); o17_800b8790_orig(); }
int fest_dice(u32 *k, u32 timer) { return alike(k, 1000 + timer + (u32)bursts * 5000); }        /* for the fireworks */
void fest_burst(void) { bursts++; }
/* where the scene puts him or walks him to: the second player beside that */
static int second(void) { if (games_theirs >= 0) return link_up(); return !i_won && f >= 0 && link_role == 2 && me.stage != ALONE; }
/* The cooking is a contest between the two as well: each dish has its own points, the better one stands against the
 * villagers' and only he who has made it is the winner. He gets the winner's place in the middle of the front row and
 * goes up to the judge; the other one stands at the right end of the row, 656 after the girl. Who has brought nothing looks on. */
static int best, both;              /* whose dish is the better one: 1, 2 (0: there is none); each has brought one */
static int contest(void) { return f >= 0 && link_role && (FEST[f].how & DISH) && me.stage == SHOW; }
static int won(void) { return (int)RD32(VARS + 52) == 41; }        /* one of us, not a villager */
static int lost(void) { return contest() && best && best != link_role; }
static void compare(void) {
    int a = me.dish != 0, b = him.dish != 0, more = me.score - him.score; both = a && b; best = 0;
    if (both) best = more ? (more > 0 ? link_role : 3 - link_role) : 1 + (int)(((u32)RD16(0x80070CF0u) * 40503u ^ (u32)me.scene * 97u) * 2654435761u >> 31);        /* as good as each other: the coin, the same one in both games */
    else if (a || RD32(VARS + 44)) best = a ? link_role : 3 - link_role;
    if (say()) rt_log("fest: contest, mine %x %d, his %x %d, the better one is player %d's, blank %u\n", me.dish, me.score, him.dish, him.score, best, vblank_count);
}
static int call4(void (*fn)(void), int a, int b, int c, int d) { cpu_t keep = cpu; int v; SP -= 32; A0 = (u32)a; A1 = (u32)b; A2 = (u32)c; A3 = (u32)d; fn(); v = (int)V0; cpu = keep; return v; }
static void taste(int st) {         /* two dishes on our table: the judge goes to the first, then to the second */
    void o11_800e5b84(void); void o11_800e5870(void); void o11_800e58dc(void); static int part; int i, text;
    if (st == 15) { part = 0; if (call4(o11_800e5870, 30, 3, 745, 4) == 1) WR32(VARS + 40, 16); return; }
    if (part == 1) { if (call4(o11_800e5870, 30, 3, 1191, 4) == 1) part = 2; return; }
    i = part / 2; text = won() && best == i + 1 ? 1121 : i && !won() ? 1116 : 1122;
    call4(o11_800e5b84, 30, 7, 0, 0);
    if (call4(o11_800e58dc, 1, text, -1, 0) == 1) { if (part++) { part = 0; WR32(VARS + 40, 17); } }
}
OVL_HOOK(11, 800ec52c, event_cmd_contest_stage) {
    u32 k; int st = (s16)A0 == 10 ? (int)RD32(VARS + 40) : -1;
    if (contest()) { if (st == 1) compare(); if (both && (st == 15 || st == 16)) { taste(st); V0 = 0; return; } }
    if (alike(&k, 2)) { o11_800ec52c_orig(); WR32(DICE, k); } else o11_800ec52c_orig();
}
void o11_800ed4a8_orig(void); void f_8001a284_orig(void);
OVL_HOOK(11, 800ed4a8, event_cmd_adjust_present_villagers) { if (lost() && (int)RD32(VARS + 40) == 1) { V0 = 1; return; } o11_800ed4a8_orig(); }        /* they like the winner more, not the other one */
HOOK_FN(8001a284, text_insert_source) {        /* "the winner is ...": his name, not mine */
    if ((A0 & 0xFFF) == 10 && lost() && won() && (int)RD32(VARS + 40) == 24) { int i; for (i = 0; i < 9; i++) WR16(0x803FFFE0u + (u32)i * 2, i < 8 ? other.name[i] : 0xFFFF); V0 = 0x803FFFE0u; return; }
    if ((A0 & 0xFFF) == 10 && scene_on()) { int i; for (i = 0; i < 9; i++) WR16(0x803FFFE0u + (u32)i * 2, i < 8 ? other.name[i] : 0xFFFF); V0 = 0x803FFFE0u; return; }        /* it is his scene */
    f_8001a284_orig();
}
static int waits_for_winner(void) {        /* he walks up to the judge; I stay in the row until he is there */
    static u32 from, seen; if (vblank_count - seen > 8) from = vblank_count; seen = vblank_count;
    return !with_me() || him.stage != SHOW || (other.at[2] >= 1440 && other.at[2] < 1470 && other.at[0] > -160 && other.at[0] < -90) || vblank_count - from > 3600;
}
OVL_HOOK(11, 800e8e78, event_cmd_set_player_position) {
    int m = (s16)A0, y = (s16)A1, x, z, i; s32 old[3]; for (i = 0; i < 3; i++) old[i] = (s32)RD32(PLAYER + 0x100 + (u32)i * 4);
    { extern void wed_place(void); wed_place(); }
    o11_800e8e78_orig(); x = (int)RD32(PLAYER + 0x100); z = (int)RD32(PLAYER + 0x108);
    if (contest() && m == 0) {
        if (x == 1001 && z == 1790) { if (!me.dish) for (i = 0; i < 3; i++) WR32(PLAYER + 0x100 + (u32)i * 4, old[i]); else if (both) WR32(PLAYER + 0x100, link_role == 2 ? 1191 : 741); }       /* behind his dish */
        else if (x == -127 && (z == 738 || z == 205)) {
            if (!me.dish) { WR32(PLAYER + 0x100, link_role == 2 ? 488 - 656 : 488); WR32(PLAYER + 0x108, (u32)-861); }
            else if (won() ? lost() : both && link_role == 2) WR32(PLAYER + 0x100, 1185);
        } else if (x == 488 && z == -861 && link_role == 2) WR32(PLAYER + 0x100, 488 - 656);        /* nobody has a dish; a table is on the other side */
    } else if (second() && m != 1 && y < 900) { WR32(PLAYER + 0x100, RD32(PLAYER + 0x100) + (u32)FEST[f].x); WR32(PLAYER + 0x108, RD32(PLAYER + 0x108) + (u32)FEST[f].z); if ((FEST[f].how & POT) && y == -733) { static int p[3] = { 430, 0, -1230 }; if (getenv("HMBTN_POT")) sscanf(getenv("HMBTN_POT"), "%d,%d", p, p + 2); WR32(PLAYER + 0x100, p[0]); WR32(PLAYER + 0x104, 0); WR32(PLAYER + 0x108, p[2]); } }
    if (getenv("HMBTN_EVENTLOG")) rt_log("fest: placed %d at %d %d, f %d, stage %d, live %d, away %d\n", m, (int)RD32(PLAYER + 0x100), (int)RD32(PLAYER + 0x108), f, me.stage, link_live(), link_away());
}
OVL_HOOK(11, 800e8f78, event_cmd_player_step) {
    if (contest() && (s16)A1 == 2 && A2 == 1444) { if (lost()) V0 = (u32)waits_for_winner(); else o11_800e8f78_orig(); return; }
    if (second() && !(A3 & 3)) A2 += (u32)((A1 & 1) ? FEST[f].x : FEST[f].z); o11_800e8f78_orig(); }
/* whoever talks to the other one looks at him */
OVL_HOOK(11, 800e46a8, event_villager_tick) {
    u32 v = A0, was; int i = (int)((A0 - PEOPLE) / 468); if (!with_me() || him.talk != i || me.talk == i) { o11_800e46a8_orig(); return; }
    was = RD32(v + 0xB4); WR32(v + 0xB4, him.anim); o11_800e46a8_orig(); WR32(v + 0xB4, was);
}
/* the cooks' table for the farm: the game has one picture on it, the dish of him who plays. Here the first player's lies on the left cloth and the second one's on the right, on both screens */
static int plate[2];
void o11_800e4608_orig(void);
OVL_HOOK(11, 800e4608, event_image_draw) {
    int i, x = (s16)RD16(0x80070CB0u), y = (s16)RD16(0x80070CB4u), z = (s16)RD16(0x80070CB8u);
    if (f < 0 || !(FEST[f].how & DISH) || me.stage < COMING || me.stage == ALONE) { if (f < 0 || me.stage < LOOP || me.stage == ALONE) plate[0] = plate[1] = 0; }
    else if (me.stage == SHOW && with_me()) { int a = link_role == 2; if (me.dish) plate[a] = me.dish; if (him.dish) plate[!a] = him.dish; }
    if (!plate[0] && !plate[1]) { o11_800e4608_orig(); return; }
    if (y != -400 || (RD32(GLOBAL) & 0x800000u)) return;        /* not on the table yet */
    for (i = 0; i < 2; i++) if (plate[i]) coop_dish(plate[i], x + (plate[0] && plate[1] ? (i ? 190 : -260) : 0), y, z);
}
/* ------------------------------------------------------------ what the other one has to know */
void fest_tell(void) {              /* every picture */
    int i; count++; if (f >= 0) { me.at = (s16)at(); for (i = 0; i < NVARS; i++) me.vars[i] = (s32)RD32(VARS + (u32)i * 4); memcpy(me.games, mem(GAMES), 36); }
    if (memcmp(&me, &told, sizeof me) || count % 60 == 0) { if (me.stage != told.stage || me.scene != told.scene || me.talk != told.talk || count % 6 == 0) { told = me; link_post(L_FEST, &me, sizeof me); } }
    if (me.stage == GATED) { if (vblank_count - since > 30) fest_words(may_go(with_me()) ? 1 : 0); } else if (link_live() && him.stage == GATED && me.stage < GATED && (him.scene != me.scene || (FEST[f].how & OWN))) fest_words(2);
}
void fest_hear(const u8 *p, u32 n) { if (n != sizeof him) return; memcpy(&him, p, n); if (him.bride[0] > 40) him.bride[0] = -1; }
void fest_alone(void) { memset(&him, 0, sizeof him); memset(&told, 0, sizeof told); }
