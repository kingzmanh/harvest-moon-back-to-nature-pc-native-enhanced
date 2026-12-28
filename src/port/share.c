/* One farm in two games: what belongs to the farm (fields, stores, money, animals, things that lie about, the
 * story) is compared with what it was a picture ago, and what has changed goes to the other game. Money and stocks
 * go as differences, so nothing is lost when both spend at once; of anything else the first player's change counts.
 * The clock, the animals and the night are the first player's game's; the second player's game follows. */
#include <stdlib.h>
#include <string.h>
#include "link.h"
#define GLOBAL 0x8006C844u
#define FLAGS 0x8006C870u
#define SYSTEM_STEP 0x8006C908u
#define FRAMES 0x8006C90Cu
#define CLOCK 0x80070CF0u
#define ESTATE 0x80070D04u
#define PLAYER 0x80071A00u
#define FIELD 0x80071DFCu
#define ANIMALS 0x800742ECu
#define PEOPLE 0x80076220u
#define RUNS 0x8007A5C4u
#define HELPERS 0x8007A638u
#define EVENT_MODE 0x800A0490u
#define AREA 0x800A046Cu
enum { PEND = 0x80128B50, STEPPING = 0x80128B54, FORWARD = 0x80128B58, END_FLAG = 0x80128B5C, QUEUE = 0x80128A88 };
enum { SET, ADD, BITS, HOST, ORDER, GUEST };      /* the new value; the difference; single bits; only the first player's game changes it; what the smith makes; only the second player's game changes it */
#define MAKER(v) ((v) >= 319 && (v) <= 321)        /* a machine is for the farm; a tool or a present is for the one who has ordered it */
typedef struct { u32 a, len, off, first; u16 unit; u8 op; const u8 *mask; u8 *p; } region_t;       /* p: it is not in the game's memory but there */
static region_t reg[1200]; static int nreg; static u32 total, units;
static u8 *was, *keep_; static u32 *when;       /* a picture ago; before a dry run; the first player's last change of each unit */
static u32 count, seen, field_new; static int say = -1;
static u8 flag_mask[148]; static const u32 estate_mask = ~(1u << 14 | 1u << 15 | 1u << 16 | 1u << 17 | 1u << 18 | 1u << 19 | 1u << 21 | 1u << 25 | 1u << 27), actor_mask = 0x28C877Bu & ~(1u << 9), one_mask = ~0u;
static u8 *mem(u32 a) { return psx_ram + (a & 0x3FFFFF); }
static int flag(int n) { return RD32(FLAGS + (u32)n / 32 * 4) >> (n % 32) & 1; }

static void region(u32 a, u32 len, int unit, int op, const void *mask) { region_t *r = reg + nreg++; r->a = a; r->len = len; r->unit = (u16)unit; r->op = (u8)op; r->mask = mask; r->off = total; r->first = units; total += len; units += len / (u32)unit; }
static void region_(u8 *p, u32 len, int unit, int op) { region((u32)nreg, len, unit, op, 0); reg[nreg - 1].p = p; }
static void actor(u32 a, u32 extra, int n) { region(a, 2, 2, SET, 0); region(a + 4, 18, 18, SET, 0); region(a + 0x16, 2, 2, ADD, 0); region(a + 0x1A, 8, 8, SET, 0); region(a + 0x34, 4, 4, BITS, &actor_mask); if (n) region(a + extra, (u32)n * 2, 2, SET, 0); }
static void build(void) {
    static const u8 own[] = { 0x02,0x03,0x04,0x05,0x08,0x09,0x0A,0x37,0x3F,0x40,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x4C,0x70,0x71,0x76,0x9B,0x9C,0x9D,0x9E,0x9F,0xAD,0xAF,0xB0,
                              0x2B,0x2C,0x3F,0x40,0x96,0x97,0x98,0x99,0x9A,0xA0 }; u32 i, a;
    if (nreg) return;
    memset(flag_mask, 255, sizeof flag_mask); for (i = 0; i < sizeof own; i++) flag_mask[own[i] / 8] &= (u8)~(1 << own[i] % 8);
    for (i = 0x0B; i < 0x12; i++) flag_mask[i / 8] &= (u8)~(1 << i % 8);
    for (i = 0x17; i < 0x1B; i++) flag_mask[i / 8] &= (u8)~(1 << i % 8);
    for (i = 0x78; i < 0x96; i++) flag_mask[i / 8] &= (u8)~(1 << i % 8);                             /* the weekday, the season and the day: every clock sets its own */
    region(FLAGS, 148, 4, BITS, flag_mask); region(FIELD, 9000, 8, SET, 0); region(0x80074124u, 392, 8, SET, 0);
    region(ESTATE, 20, 2, SET, 0); region(0x80070D18u, 18, 18, SET, 0); region(0x80070D30u, 4, 4, BITS, &estate_mask);
    region(0x80070D38u, 4, 2, ADD, 0); region(0x80070D3Cu, 2, 2, SET, 0); region(0x80070D3Eu, 4, 2, ADD, 0); region(0x80070D42u, 1152, 6, SET, 0);
    region(0x800711C4u, 52, 2, ADD, 0); region(0x800711F8u, 36, 4, ADD, 0); region(0x8007121Cu, 160, 4, SET, 0); region(0x800712BEu, 2, 2, SET, 0);
    region(0x800712C0u, 52, 2, ADD, 0); region(0x800712F4u, 4, 4, ADD, 0); region(0x800712F8u, 32, 1, SET, 0); region(0x80071318u, 1760, 22, SET, 0); region(0x800719FEu, 2, 2, ORDER, 0);
    region(PLAYER + 0x5C, 4, 4, ADD, 0); region(PLAYER + 0x2C0, 12, 12, SET, 0);
    region(0x8007AD00u, 4, 2, SET, 0); region(0x8007AD10u, 60, 4, SET, 0); region(0x8007AE78u, 264, 1, SET, 0); region(0x8007AFA4u, 52, 2, SET, 0); region(0x8007AFD8u, 24, 1, SET, 0);
    for (i = 0; i < 13; i++) { a = i < 10 ? ANIMALS + i * 180 : 0x80075FE4u + (i - 10) * 180; actor(a, 0xAE, 3); region(a + 0xAC, 2, 2, HOST, 0); }
    for (i = 0; i < 20; i++) { a = 0x800749F4u + i * 184; actor(a, 0xAE, 5); region(a + 0xAC, 2, 2, HOST, 0); }
    actor(0x800759E4u, 0xAC, 1); actor(0x80075AD4u, 0xAC, 1); region(0x80075854u, 398, 2, SET, 0); region(0x80076200u, 16, 4, SET, 0); region(0x8007621Cu, 2, 2, SET, 0);
    for (i = 0; i < 7; i++) { a = HELPERS + i * 248; region(a + 0x16, 2, 2, ADD, 0); region(a + 0xAE, 8, 2, SET, 0); region(a + 0xB8, 2, 2, SET, 0); }
    for (i = 0; i < 37; i++) region(PEOPLE + i * 468 + 0x0A, 2, 2, SET, 0);        /* a talk makes him late: for both */
    region_((u8 *)&house_two.level, 2, 2, SET); region_(house_two.box, 1152, 6, SET); region_((u8 *)&house_order, 2, 2, SET);        /* the second player's house */
    { family_t *q = &house_two.fam; region_(q->wed, 12, 12, GUEST); region_(q->rec, 52, 2, GUEST); region_((u8 *)&q->flags, 4, 4, GUEST); region_(q->child + 2, 4, 2, GUEST); region_(q->child + 0x24, 8, 4, GUEST); region_(q->child + 0xE4, 240, 8, GUEST); region_((u8 *)&q->plan_from, 4, 4, GUEST); region_(q->plan, 240, 8, GUEST); }        /* and his family */
    for (i = 0; i < 19; i++) if (i != 10 && i != 1) region(RD32(RUNS + i * 4), RD16(RUNS + 76 + i * 2) * 24u, 24, SET, 0);
    was = malloc(total); keep_ = malloc(total); when = calloc(units, 4); say = getenv("HMBTN_LINKLOG") != 0;
    rt_log("link: %d kinds of things are shared, %u bytes in %u pieces\n", nreg, total, units);
}
static u32 mask_of(const region_t *r, u32 at) { u32 m = ~0u; if (r->mask) memcpy(&m, r->mask + (r->len > 4 ? at : 0), 4); return m; }
static u8 *of(const region_t *r) { return r->p ? r->p : mem(r->a); }
static void save(u8 *to) { int i; for (i = 0; i < nreg; i++) memcpy(to + reg[i].off, of(reg + i), reg[i].len); }
static int drying;
static void load(const u8 *from) {
    int i; u32 k, m;
    for (i = 0; i < nreg; i++) {
        const region_t *r = reg + i; if (drying && r->op == GUEST) continue;
        if (r->op != BITS) { memcpy(of(r), from + r->off, r->len); continue; }
        for (k = 0; k < r->len; k += 4) { u32 v; memcpy(&v, from + r->off + k, 4); m = mask_of(r, k); WR32(r->a + k, (RD32(r->a + k) & ~m) | (v & m)); }
    }
}
/* the farm as it is now is what both know (full: the first player's whole state came like this, runs at its end) */
void share_begin(void) { build(); save(was); memset(when, 0, units * 4); count = seen = 0; }
void share_from(const u8 *full, u32 state, u32 len) {
    int i; u32 at = len; build(); memset(when, 0, units * 4); count = seen = 0;
    for (i = 0; i < nreg; i++) if (reg[i].a - state < len) memcpy(was + reg[i].off, full + (reg[i].a - state), reg[i].len);
    for (i = 0; i < 19; i++) { u32 k = RD16(RUNS + 76 + (u32)i * 2) * 24u, a = RD32(RUNS + (u32)i * 4); int j; if (i != 10) for (j = 0; j < nreg; j++) if (reg[j].a == a) memcpy(was + reg[j].off, full + at, k); at += k; }
    { house_t h; memcpy(&h, full + at, sizeof h); at += sizeof h; for (i = 0; i < nreg; i++) if (reg[i].p) memcpy(was + reg[i].off, reg[i].p == (u8 *)&house_order ? full + at : (u8 *)&h + (reg[i].p - (u8 *)&house_two), reg[i].len); }
}
int own_order(void);
void share_take(void) {
    int i; load(was); if (link_role != 2) return;
    for (i = 0; i < nreg; i++) if (reg[i].op == ORDER) { int h = RD16(reg[i].a), v = own_order(); WR16(reg[i].a, v && !MAKER(v) ? v : MAKER(h) ? h : 0); memcpy(was + reg[i].off, mem(reg[i].a), 2); }
}

static u8 born[42];                 /* an animal that has come to the farm in this game: the other one hears at once where it is */
static int whose_kind(u32 a) { u32 k = a - ANIMALS; if (k < 1800 && k % 180 == 0) return (int)(k / 180); k = a - 0x80075FE4u; if (k < 540 && k % 180 == 0) return 10 + (int)(k / 180); k = a - 0x800749F4u; if (k < 3680 && k % 184 == 0) return 13 + (int)(k / 184); return a == 0x80075AD4u ? 34 : -1; }
static u8 *box; static u32 nbox, room;
static void put(const void *p, u32 n) { if (nbox + n > room) box = realloc(box, room = (nbox + n) * 2 + 4096); memcpy(box + nbox, p, n); nbox += n; }
void share_send(void) {             /* what have I changed */
    int i; u32 k, n = 0; u32 head[2]; nbox = 0; count++; head[0] = count; head[1] = seen; put(head, 8);
    for (i = 0; i < nreg; i++) {
        const region_t *r = reg + i; u8 *now = of(r), *old = was + r->off; u32 u = r->unit;
        if (!memcmp(now, old, r->len) || (r->op == HOST && link_role == 2) || (r->op == GUEST && link_role == 1)) continue;
        for (k = 0; k < r->len; k += u) {
            u16 id[2] = { (u16)i, (u16)(k / u) };
            if (!memcmp(now + k, old + k, u)) continue;
            if (r->op == ORDER) { u16 x, y; memcpy(&x, old, 2); memcpy(&y, now, 2); if (!MAKER(x) && !MAKER(y)) { memcpy(old, now, 2); continue; } if (!MAKER(y)) y = 0; put(id, 4); put(&y, 2); memcpy(old, now, 2); }
            else            if (r->op == BITS) { u32 a, b, m = mask_of(r, k); memcpy(&a, now + k, 4); memcpy(&b, old + k, 4); m &= a ^ b; memcpy(old + k, &a, 4); if (!m) continue; put(id, 4); put(&m, 4); put(&a, 4); }
            else if (r->op == ADD) { s32 d; if (u == 2) { u16 a, b; memcpy(&a, now + k, 2); memcpy(&b, old + k, 2); d = (s32)a - b; } else { s32 a, b; memcpy(&a, now + k, 4); memcpy(&b, old + k, 4); d = a - b; } put(id, 4); put(&d, 4); memcpy(old + k, now + k, u); }
            else { if (r->len == 2) { int w = whose_kind(r->a); u16 x, y; memcpy(&x, old, 2); memcpy(&y, now, 2); if (w >= 0 && !x && y) born[w] = 1; } put(id, 4); put(now + k, u); memcpy(old + k, now + k, u); when[r->first + k / u] = count; }
            n++; if (say) rt_log("link: I changed %08x, %u bytes: %02x%02x%02x%02x, blank %u\n", r->a + k, u, now[k], u > 1 ? now[k + 1] : 0, u > 3 ? now[k + 2] : 0, u > 3 ? now[k + 3] : 0, vblank_count);
        }
    }
    if (n || count % 30 == 0) link_post(L_SHARE, box, nbox);
}
static void refuse(int i, u32 k);
static int left_(u32 at, u32 len, u32 n) { return at <= len && len - at >= n; }
void share_hear(const u8 *p, u32 len, int into) {       /* what has the other one changed; into: 0 only what I know, 1 also the farm itself */
    u32 at = 8, head[2]; if (len < 8 || !nreg) return; memcpy(head, p, 8); seen = head[0];
    while (at + 4 <= len) {
        u16 id[2]; const region_t *r; u32 k, u; u8 *now, *old; memcpy(id, p + at, 4); at += 4; if (id[0] >= nreg) return;
        r = reg + id[0]; u = r->unit; k = id[1] * u; if (k + u > r->len) return; now = of(r) + k; old = was + r->off + k;
        if (!left_(at, len, r->op == BITS ? 8 : r->op == ADD ? 4 : r->op == ORDER ? 2 : u)) return;
        if (r->op == BITS) { u32 m, v, x; memcpy(&m, p + at, 4); memcpy(&v, p + at + 4, 4); at += 8; m &= mask_of(r, k); memcpy(&x, old, 4); x = (x & ~m) | (v & m); memcpy(old, &x, 4); if (into) { memcpy(&x, now, 4); x = (x & ~m) | (v & m); memcpy(now, &x, 4); } }
        else if (r->op == ADD) {
            s32 d, v; int w; memcpy(&d, p + at, 4); at += 4;
            for (w = 0; w <= into; w++) { u8 *q = w ? now : old; if (u == 2) { u16 x; memcpy(&x, q, 2); v = x + d; x = (u16)(v < 0 ? 0 : v > 65535 ? 65535 : v); memcpy(q, &x, 2); } else { memcpy(&v, q, 4); v += d; if (v < 0) v = 0; memcpy(q, &v, 4); } }
        } else if (r->op == ORDER) { u16 x; memcpy(&x, now, 2); if (!x || MAKER(x)) { memcpy(old, p + at, 2); if (into) memcpy(now, p + at, 2); } at += 2; }
        else {
            int mine_counts = link_role == 1 && when[r->first + id[1]] > head[1];
            if (mine_counts) refuse((int)id[0], k);
            else { memcpy(old, p + at, u); if (into) memcpy(now, p + at, u); if (r->a == FIELD || r->a == 0x80074124u) field_new = 1; }
            at += u;
        }
        if (say) rt_log("link: he changed %08x, blank %u\n", r->a + k, vblank_count);
    }
}
/* both have taken the same thing in the same moment: the first player's game decides, and the second player's hands are empty again */
static struct { u32 a, at; int id; } picks[8]; static u32 npick, pick_a;
void o11_800c7878_orig(void); void o11_800f413c_orig(void); void o11_800d85f8_orig(void); void o11_800ccf14(void); void o11_800ccf58(void);
OVL_HOOK(11, 800f413c, estate_field_pickup) { u32 a = A0; o11_800f413c_orig(); if ((s32)V0 == 1) pick_a = a; }
OVL_HOOK(11, 800d85f8, field_tile_item_stage) { u32 a = A0; o11_800d85f8_orig(); if (V0) pick_a = a; }
OVL_HOOK(11, 800c7878, player_collect_target) {
    u32 to = A1; pick_a = 0; o11_800c7878_orig(); if (!pick_a || link_role != 2 || !RD16(to)) return;
    picks[npick % 8].a = pick_a; picks[npick % 8].at = vblank_count; picks[npick++ % 8].id = RD16(to);
}
static void refuse(int i, u32 k) { u32 v[2] = { (u32)i, k }; link_post(L_NOT, v, 8); if (say) rt_log("link: that was mine already: %08x, blank %u\n", reg[i].a + k, vblank_count); }
void share_not(const u8 *p, u32 n) {        /* the first player had it before me */
    u32 v[2], a, u, s, k; int i, id; cpu_t keep; if (n < 8 || !nreg) return; memcpy(v, p, 8); if (v[0] >= (u32)nreg || v[1] >= reg[v[0]].len) return; a = reg[v[0]].a + v[1]; u = reg[v[0]].unit;
    for (i = 0; i < 8; i++) if (picks[i].id && (picks[i].a & 0x3FFFFF) - (a & 0x3FFFFF) < u && vblank_count - picks[i].at < 300) break;
    if (i == 8) { if (say) rt_log("link: his: %08x, I have picked %u things, the last %d at %08x blank %u, now %u\n", a, npick, picks[(npick - 1) % 8].id, picks[(npick - 1) % 8].a, picks[(npick - 1) % 8].at, vblank_count); return; }
    id = picks[i].id; picks[i].id = 0;
    if ((s16)RD16(PLAYER + 0x8A) == id) { keep = cpu; SP -= 32; A0 = PLAYER + 0x8A; o11_800ccf14(); A0 = PLAYER; o11_800ccf58(); cpu = keep; s = 1; }
    else if ((s16)RD16(PLAYER + 0xF0) == id && !RD16(PLAYER + 0x8A) && RD32(PLAYER + 0x6C) & 0x8000) { keep = cpu; SP -= 32; A0 = PLAYER + 0xF0; o11_800ccf14(); WR32(PLAYER + 0x6C, RD32(PLAYER + 0x6C) & ~4u); A0 = PLAYER; o11_800ccf58(); cpu = keep; s = 1; }        /* he is just picking it up */
    else for (s = 0, k = 2; k < 18 && !s; k++) { u32 b = PLAYER + 0x84 + k * 6; int c = (s16)RD16(b + 4); if ((s16)RD16(b) != id) continue; if (c > 1) WR16(b + 4, c - 1); else { WR16(b, 0); WR16(b + 2, 0); WR16(b + 4, 0); } s = 2; }        /* already in his bag */
    if (say) rt_log("link: thing %d was the first player's, %s, blank %u\n", id, s == 1 ? "out of my hands" : s ? "out of my bag" : "but I have it no more", vblank_count);
}
void share_look(void) {             /* the squares of the field wear what they are */
    extern void soil_again(void); if (field_new) { field_new = 0; soil_again(); }
}

/* ------------------------------------------------------------ animals, helpers and people: whoever is with them moves them */
#define NACT 79
typedef struct { u16 who, held; u8 body[122]; u32 anim, cue; } act_t;
static act_t sent[NACT]; static u8 talks[NACT];        /* the other one talks to him: he stands where the other one sees him */
static u32 where(int i, u32 *from, u32 *to, u32 *sprite, u32 *cue, u32 *place) {
    u32 a;
    if (i < 42) {
        a = i < 10 ? ANIMALS + (u32)i * 180 : i < 13 ? 0x80075FE4u + (u32)(i - 10) * 180 : i < 33 ? 0x800749F4u + (u32)(i - 13) * 184 : i == 33 ? 0x800759E4u : i == 34 ? 0x80075AD4u : HELPERS + (u32)(i - 35) * 248;
        *from = a + 0x22; *to = a + 0x78; *sprite = a + 0x78; *cue = a + 0xA8; *place = a + 0x2E; return RD16(a) ? a : 0;
    }
    a = PEOPLE + (u32)(i - 42) * 468; *from = a + 6; *to = a + 0x80; *sprite = a + 0xB0; *cue = a + 0xDC; *place = a + 0x2C;
    return RD16(a) != 0xFFFF && (RD16(a + 0x1E) & 0x100) ? a : 0;
}
static u32 spot(u32 a) { u32 v; memcpy(&v, mem(a), 4); return v; }        /* a place may stand on an odd half-word */
#define NOWHERE 0x003F0000u         /* no place at all: an animal that the other one carries or rides is put away here meanwhile */
static int same(int i, u32 p, u32 q) { return i < 42 ? p >> 16 == q >> 16 : p == q; }        /* an animal has its step count in the lower half */
static int holds(int i, u32 a) {
    u32 f = RD32(PLAYER + 0x6C);
    if (i == 34) return (f & 0x180) == 0x100;
    if (i >= 13 && i < 33 && (f & 0x180) == 0x180 && RD32(0x80128CF4u) == a) return 1;
    if (i >= 42) return mine.busy && flag(3) && (s16)RD16(PLAYER + 0x22) == i - 42;        /* he talks to that one */
    return i < 34 ? RD32(a + 0x34) >> 17 & 1 : 0;
}
u32 share_place(void);
static void share_mine(void);
#define IN_SCENE (scene_people() ? 0x1000 : 0)      /* that villager plays a part in a scene here: the scene moves him, nobody else. (A talk sets the same mark) */
int scene_people(void);
static void stand(u32 a, const u8 *body, u32 n, int talk) {        /* a villager as the other one sees him; the marks of a talk stay with the one who talks: they hide him here */
    u32 late = RD16(a + 0x0A); u16 k[3]; int j;
    for (j = 0; j < 3; j++) k[j] = (u16)RD16(a + 0x1A + (u32)j * 2);
    memcpy(mem(a + 6), body, n); WR16(a + 0x0A, late); if (talk) for (j = 0; j < 3; j++) WR16(a + 0x1A + (u32)j * 2, k[j]);
}
/* the first player's game moves the animals when both are there. One that the second player calls, strokes or hits is his until it is done */
static u32 mine_since[42], his_since[42], task_was[42], told[42]; static u16 mine_task[42]; static int calls_dog;
static int touched(int i, u32 a) {
    u32 age; if (i >= 42 || !mine_since[i]) return 0; age = vblank_count - mine_since[i];
    if (age < 60 || (age < 1200 && mine_task[i] && RD16(a + 0x26) == mine_task[i])) return 1; mine_since[i] = 0; return 0;
}
static void touch(int i, u32 a) { if (i == 33) cat_call(); if (link_role != 2) return; mine_since[i] = vblank_count | 1; mine_task[i] = RD16(a + 0x26); if (getenv("HMBTN_DOGLOG")) rt_log("link: animal %d is mine, task %d, blank %u\n", i, mine_task[i], vblank_count); }
int share_led(int i) { return link_live() && told[i] && vblank_count - told[i] < 12; }        /* the other game moves that animal */
void share_touch(int end) {         /* round what a player does */
    int i; u32 f, t, s, c, pl, a; if (!link_live()) return; if (!end) calls_dog = 0;
    for (i = 0; i < 35; i++) { if ((a = where(i, &f, &t, &s, &c, &pl)) == 0) continue; if (!end) task_was[i] = RD16(a + 0x26); else if (RD16(a + 0x26) != task_was[i] || (i == 33 && calls_dog)) touch(i, a); }
}
void o11_800d2764_orig(void); void o11_80109188_orig(void);
OVL_HOOK(11, 800d2764, farm_mode_check) { share_touch(0); o11_800d2764_orig(); share_touch(1); }        /* the whistle */
OVL_HOOK(11, 80109188, dog_set_phase) { u32 k = A1, a = A0; o11_80109188_orig(); if (k && k < 8 && getenv("HMBTN_DOGLOG")) rt_log("link: dog task %d, answer %d, blank %u\n", k, (s32)V0, vblank_count); if ((s32)V0 != -1 && a == 0x800759E4u && (k == 3 || k == 4 || k == 5 || k == 7) && link_live()) { calls_dog = 1; touch(33, a); } }
void o11_800c36d0_orig(void);
OVL_HOOK(11, 800c36d0, villager_draw) {        /* the one who talks to the other player looks at him, and does not walk on the spot */
    int i = (int)((A0 - PEOPLE) / 468) + 42; u32 v = A0, was_; if (i < 42 || i >= NACT || !talks[i] || !link_live()) { o11_800c36d0_orig(); return; }
    was_ = RD32(v + 0x84); WR32(v + 0x84, sent[i].anim); o11_800c36d0_orig(); WR32(v + 0x84, was_);        /* a talk has a picture of its own, 0xB0; here he is drawn with the one that he walks with */
}
void share_actors(void) {           /* mine to tell */
    static u8 had[NACT]; int i; u32 f, t, s, c, pl, me = share_place(); share_mine();
    for (i = 42; i < NACT; i++) if (talks[i]) { u32 a = where(i, &f, &t, &s, &c, &pl); if (a && other.busy && !holds(i, a) && !(RD16(a + 0x1E) & IN_SCENE)) stand(a, sent[i].body, t - f, 1); else talks[i] = 0; }
    for (i = 0; i < NACT; i++) {
        act_t m; u32 a = where(i, &f, &t, &s, &c, &pl), p; int held, both, let; if (!a) { had[i] = 0; continue; }
        p = spot(pl); held = holds(i, a); both = same(i, p, me) && same(i, p, other.place); let = (had[i] && !held) || (i < 42 && born[i]); if (i < 42) born[i] = 0; had[i] = (u8)held; if (same(i, p, NOWHERE)) continue;        /* let: just put down or got off: the other one has to hear where */
        if (i == 33 && cat_dog() < 0) continue;       /* the cat plays with it over there */
        if (i == 33 && getenv("HMBTN_DOGLOG") && vblank_count % 20 < 2) rt_log("dog33: p %08x me %08x his %08x both %d busy %d other busy %d, cat_dog %d blank %u\n", p, me, other.place, both, mine.busy, other.busy, cat_dog(), vblank_count);
        if (mine.busy && !held) { had[i] |= (u8)(let ? 1 : 0); continue; }
        if (!held && !let && !(i == 33 && cat_dog() > 0) && !touched(i, a) && (other.holds == i + 1 || !(same(i, p, me) ? link_role == 1 || other.busy || !both : link_role == 1 && !same(i, p, other.place)))) continue;
        if (i < 42 && both && link_role == 1 && !held && !let && his_since[i] && vblank_count - his_since[i] < 20) continue;
        if (i >= 42 && (!both || talks[i] || (RD16(a + 0x1E) & IN_SCENE))) continue;
        memset(&m, 0, sizeof m); m.who = (u16)i; m.held = (u16)held; memcpy(m.body, mem(f), t - f); m.anim = RD32(s + 4); m.cue = RD32(c);
        if (!both && !held && !let && !memcmp(m.body + (pl - f) + (i < 42) * 2, sent[i].body + (pl - f) + (i < 42) * 2, i < 42 ? 2 : 4) && (count + (u32)i) % 40) continue;
        if (!(i < 42 && both) && !memcmp(&m, &sent[i], sizeof m)) continue;
        sent[i] = m; link_post(L_ACTOR, &m, sizeof m);
    }
}
void o11_800e2a30(void); void o11_8010b67c(void); void o11_800df228(void); void o11_800e0e38(void);
#define CALF 0x160
void share_actor(const u8 *p, u32 n) {
    act_t m; u32 f, t, s, c, pl, a; if (n != sizeof m || (mine.busy && !mine.farm)) return; memcpy(&m, p, n); if (m.who >= NACT || (m.who == 33 && cat_dog() > 0)) return;
    a = where(m.who, &f, &t, &s, &c, &pl); if (!a || holds(m.who, a)) return;
    if (m.who < 42 && link_role == 2 && touched(m.who, a)) { if (!m.held) return; mine_since[m.who] = 0; }
    if (m.who < 42 && link_role == 1 && !m.held && share_place() == other.place) his_since[m.who] = vblank_count | 1;
    if (m.who >= 42 && (memcmp(m.body + (pl - f), mem(pl), 4) || (RD16(a + 0x1E) & IN_SCENE) || (m.body[0x19] & (IN_SCENE >> 8)))) return;       /* he is somewhere else here, or in a scene */
    if (m.who < 42) told[m.who] = share_place() == other.place && !m.held ? vblank_count | 1 : 0;
    if (m.who >= 42) talks[m.who] = (u8)m.held;
    if (m.who < 42) { u32 fl = RD32(a + 0x34); memcpy(mem(f), m.body, t - f); WR32(a + 0x34, fl); } else stand(a, m.body, t - f, m.held);
    if (m.who < 35 && m.who != 33 && !RD32(s + 20) && same(0, spot(pl), RD32(PLAYER + 0xFC))) {        /* new to this game: it needs its picture */
        cpu_t keep = cpu; int k = RD16(a); SP -= 32; A0 = a;
        if (m.who < 13) o11_800e2a30(); else if (m.who == 34) o11_8010b67c(); else if (k >= CALF && k < CALF + 3) o11_800df228(); else o11_800e0e38();
        cpu = keep; rt_log("link: animal %d is new here, blank %u\n", m.who, vblank_count);
    }
    if (RD32(s + 20)) WR32(s + 4, m.anim);
    if (m.held && m.who < 42) { u32 no = NOWHERE; memcpy(mem(pl), &no, 4); }
    WR32(c, m.cue); sent[m.who] = m;
}
void o11_800cfe40(void);
void share_mount(void) {            /* he rides: the animal under him */
    u32 f, t, s, c, pl, a, keep_, p = other.place, at[3]; int i;
    if (other.holds < 14 || !(other.flags & 0x100)) return;
    a = where(other.holds - 1, &f, &t, &s, &c, &pl); if (!a) return;
    keep_ = spot(pl); memcpy(at, mem(a + 0x38), 12); memcpy(mem(pl), &p, 4);
    for (i = 0; i < 3; i++) WR32(a + 0x38 + (u32)i * 4, (u32)other.at[i]);
    { cpu_t keep = cpu; A0 = a; o11_800cfe40(); cpu = keep; }
    memcpy(mem(pl), &keep_, 4); memcpy(mem(a + 0x38), at, 12);
}
void share_alone(void) {            /* he has gone: what he had with him is back on the farm */
    u32 f, t, s, c, pl, a, home = 0x00010000u; int i;
    for (i = 0; i < 35; i++) { a = where(i, &f, &t, &s, &c, &pl); if (a && same(i, spot(pl), NOWHERE)) memcpy(mem(pl), &home, 4); }
}

/* ------------------------------------------------------------ the mines: ten floors of ten by ten squares, kept by the game only while he is inside. Two in the same mine dig the same floors */
#define DIG 0x8012D110u
typedef struct { u32 which; u8 cell[1000]; } dig_t;
static dig_t dug; static int with_him;
void o11_80113208(void);
static u32 in_mine(u32 place) { u32 v = place & 0xFF; return v == 0x37 || v == 0x43 ? v : 0; }
u32 share_place(void) { u32 p = RD32(PLAYER + 0xFC), v = p & 0xFFFF; if (house_away() && p >> 16 == 2) p = 0x00450000u | v; return in_mine(v) && v < 256 ? 0x00370000u | (u32)(RD16(DIG) & 15) << 8 | v : p; }        /* where he is; in a mine with the floor */
static void share_mine(void) {
    static u8 painted[100]; static int floor_ = -1; dig_t d; u32 a, i; int both, k, fl;
    if ((d.which = in_mine(share_place())) == 0 || RD32(PLAYER + 0xFC) >> 16 == 0x42) { floor_ = -1; with_him = 0; return; }
    memcpy(d.cell, mem(DIG + 22), 1000); both = in_mine(other.place) == d.which;
    if (both && (!with_him || memcmp(d.cell, dug.cell, 1000))) link_post(L_MINE, &d, sizeof d);
    with_him = both; dug = d; fl = RD16(DIG) & 15; if ((RD32(DIG + 1024) & 0x2000) || flag(0x44) || fl > 9) { floor_ = -1; return; }
    if (floor_ != fl || !(vblank_count & 31)) memset(painted, 0, sizeof painted);
    floor_ = fl; a = DIG + 22 + (u32)fl * 100;
    for (i = 0; i < 100; i++) {
        if ((k = RD8(a + i)) == 2) { WR16(DIG + 8, i / 10); WR16(DIG + 10, i % 10); }
        if (k != painted[i] && k < 3) { cpu_t keep = cpu; SP -= 32; A0 = i / 10; A1 = i % 10; A2 = (u32)k; o11_80113208(); cpu = keep; painted[i] = (u8)k; }
    }
}
void share_dug(const u8 *p, u32 n) {
    dig_t d; u32 f, i; if (n != sizeof d) return; memcpy(&d, p, n); if (!mine.farm || in_mine(share_place()) != d.which) return;
    for (f = 0; f < 10; f++) {
        u8 *c = mem(DIG + 22 + f * 100), *h = d.cell + f * 100; int down = 0;
        for (i = 0; i < 100; i++) down |= c[i] == 2;
        for (i = 0; i < 100; i++) if (h[i] && h[i] != c[i] && (link_role == 2 || !c[i])) {
            if (h[i] == 2 && down) { u32 j; if (link_role == 1) { c[i] = 1; continue; } for (j = 0; j < 100; j++) if (c[j] == 2) c[j] = 1; }        /* one way down on each floor: player one's */
            c[i] = h[i];
        }
        for (i = down = 0; i < 100; i++) down |= c[i] == 2;
        if (down) WR8(DIG + 12 + f, 1);
    }
}

/* ------------------------------------------------------------ the clock */
void o11_800c0688_orig(void); void o11_800c06b0_orig(void); void o11_800c0a4c(void); void o11_800c0efc(void); void o11_800c0f84(void); void o11_800ca6c4(void);
void o11_800dddfc_orig(void); void o11_800f3d88_orig(void); void o11_800de334_orig(void); void o11_800dddbc_orig(void); void o11_800de2ec_orig(void); void o11_800c087c_orig(void);
static s32 minutes(const s16 *d) { s32 h = d[4] - 6, day = d[2]; if (h < 0) h += 24; return ((d[0] * 4 + d[1]) * 30 + day) * 1440 + h * 60 + d[5]; }       /* the game's day begins at six */
static s32 my_time(void) { s16 d[10]; memcpy(d, mem(CLOCK), 20); return minutes(d); }
static int bed; static s32 wake; static int night_ok, grown, wish, sky;
void share_state(void) {            /* what the other one's clock has to know */
    int f3 = flag(3), i; u32 g = RD32(GLOBAL), a, x; f_80013394();
    mine.busy = (s16)(!mine.farm || (!bed && (V0 != 1 || f3 || (g & 0x18000000u) || RD32(PEND))) || (bed && f3));
    o11_800c0f84(); mine.wants = (s16)(!mine.busy && V0 != 1 && !bed); mine.bed = (s16)bed; mine.wake = wake; mine.holds = 0;
    for (i = 0; i < 35; i++) { u32 t, u, v, w; a = where(i, &t, &u, &v, &w, &x); if (a && holds(i, a)) mine.holds = (s16)(i + 1); }
}
static void roll(int whole) { u32 p = RD32(PEND), s = RD32(STEPPING); WR32(PEND, 1); WR32(STEPPING, 1); if (whole >= 0) WR32(FRAMES, whole ? 1000u : 0u); o11_800c0a4c(); WR32(PEND, p); WR32(STEPPING, s); }
OVL_HOOK(11, 800c0688, clock_tick_minute) {
    s32 t0, his; int asleep;
    if (link_away() && (!RD32(PEND) || bed)) return;        /* time waits until he is back on the farm */
    if (!link_live()) { o11_800c0688_orig(); return; }
    asleep = bed && RD32(PEND) && !RD32(STEPPING);
    if (RD32(PEND) && !asleep) { o11_800c0688_orig(); return; }     /* it runs through the hours */
    t0 = my_time(); his = minutes(other.date);
    if (link_role == 2 && other.count && (his - t0 >= 1500 || t0 - his >= 1500)) { memcpy(mem(CLOCK), other.date, 20); t0 = his; }       /* far apart: on the same day again */
    if (RD32(QUEUE) == 0xFFFFFFFFu) {
        int busy = mine.busy || flag(3);
        if (his > t0 && his - t0 < 1500) { if (!busy) roll(1); else roll(-2); }             /* he is ahead: after him */
        else if (link_role == 1 && !mine.busy && !flag(3) && !other.busy && (mine.wants || other.wants) && his + 2 > t0) roll(-1);
        else if (link_role == 2 && !busy && other.runs) roll(0);
        else { u32 p = RD32(PEND), s = RD32(STEPPING); WR32(PEND, 1); WR32(STEPPING, 0); o11_800c0a4c(); WR32(PEND, p); WR32(STEPPING, s); }
        if (asleep && my_time() != t0) WR32(FORWARD, RD32(FORWARD) - 1);
        else if (!asleep && my_time() != t0 && !mine.busy) { u32 sp = SP; SP -= 32; A0 = PLAYER; o11_800ca6c4(); SP = sp; }
    }
    mine.runs = (s16)((RD32(GLOBAL) >> 30) & 1);
    o11_800c0efc();
}
static int both(void) { return link_live() || link_away(); }        /* also while he walks through a door: a moment in which his game shows no farm */
/* to bed: the hours only fly when both of them sleep */
OVL_HOOK(11, 800c087c, clock_sleep_until_5am) {
    o11_800c087c_orig();
    if (both()) { bed = 1; wake = my_time() + (s32)RD32(FORWARD); WR16(GP + 840, 0);        /* the text box puts the "a scene runs" mark back to what it was when it last opened: that was in the church, if he fell down without a question at his bed */
        if (link_role == 2 && flag(0x48)) { WR32(FLAGS + 8, RD32(FLAGS + 8) & ~(1u << 8)); link_post(L_SAVE, 0, 0); } rt_log("link: to bed, minute %d until %d, blank %u%s\n", my_time(), wake, vblank_count, link_live() ? "" : ", he is at a door"); }
}
OVL_HOOK(11, 800c06b0, clock_frame_update) {
    if (bed && !RD32(PEND)) { bed = 0; rt_log("link: awake, minute %d, blank %u\n", my_time(), vblank_count); }
    if (bed == 1 && link_away()) { WR32(STEPPING, 0); return; }
    if (bed == 1 && link_live()) {
        s32 now = my_time();
        if (!other.bed && RD32(QUEUE) == 0xFFFFFFFFu && now < wake && RD32(FORWARD)) { WR32(STEPPING, 0); return; }      /* he waits in the dark */
        if (other.bed) { bed = 2; if (other.wake > wake) wake = other.wake; if (wake > now) WR32(FORWARD, (u32)(wake - now)); rt_log("link: both sleep, blank %u\n", vblank_count); }
    }
    o11_800c06b0_orig();
}
/* he has come in the middle of a day: everybody is at the step of his day that this hour belongs to, as in the first player's game.
 * The game's own choice after a leap of the clock is the step that comes next: half the village would be an hour ahead on his screen */
int share_joined; void o11_800f227c_orig(void);
OVL_HOOK(11, 800f227c, item_select_schedule_step) {
    int i, now = (s16)A0; if (!share_joined) { o11_800f227c_orig(); return; } share_joined = 0; if (now == 360) return;
    for (i = 0; i < 37; i++) {
        u32 a = PEOPLE + (u32)i * 468, e; int s = 0; if ((s16)RD16(a) < 0) continue;
        while (s < 29) { int t = (s16)RD16(a + 228 + (u32)(s + 1) * 8) + (s16)RD16(a + 10); if ((t < 360 ? now - 1440 : now) < t) break; s++; }
        e = a + 228 + (u32)s * 8; WR16(a + 34, s); WR16(a + 12, 0); WR16(a + 14, RD8(e + 2)); WR16(a + 44, RD16(e + 4)); WR16(a + 46, RD16(e + 6));
    }
}
int share_waits(void) { return (bed && link_away()) || (bed == 1 && link_live() && !other.bed); }
void share_forget(void) { bed = night_ok = grown = wish = 0; memset(talks, 0, sizeof talks); }

/* ------------------------------------------------------------ the night: the farm grows in the first player's game */
static void dry(void (*f)(void)) { if (both() && link_role == 2) { u32 v; house_out(); save(keep_); house_in(); f(); v = V0; house_out(); drying = 1; load(keep_); drying = 0; house_in(); V0 = v; } else f(); }
static void quiet(void) { WR32(GLOBAL, RD32(GLOBAL) | 0x8000000u); { u32 p = RD32(0x8005E3A8u); WR32(p, 0); WR32(p + 4, 0); } }
OVL_HOOK(11, 800dddfc, scene_overnight_step) {
    u32 step = RD16(SYSTEM_STEP); if (link_role && house_view != house_own()) { cpu_t k = cpu; house_go(house_own()); cpu = k; }        /* whoever falls down over there wakes at home */
    if (step != 4 && step != 5) mine.night = (s16)(step + 1);
    if (step == 2) { void wed_night(void); wed_night(); }
    if (step == 1) sky = (s16)RD16(0x8007AD00u);
    if (bed && link_away() && step == 2) { quiet(); V0 = 0; return; }
    if (!link_live()) { dry(o11_800dddfc_orig); return; }
    if (step == 3 && wish) { wish = 0; WR32(FLAGS + 8, RD32(FLAGS + 8) | 1u << 8); }
    if (step == 2) {
        if (link_role == 1) { if (other.night != 3) { quiet(); V0 = 0; return; } o11_800dddfc_orig(); grown = 1; rt_log("link: the farm has grown, blank %u\n", vblank_count); return; }
        if (!night_ok) { quiet(); V0 = 0; return; }
        night_ok = 0; { extern void weather_new_day(int); weather_new_day(sky); } WR16(SYSTEM_STEP, 3); V0 = 0; rt_log("link: the farm has grown over there, blank %u\n", vblank_count); return;
    }
    dry(o11_800dddfc_orig); if (step >= 6) mine.night = 0;
}
void share_after(void) { if (grown) { grown = 0; link_post(L_NIGHT, 0, 0); } }          /* behind the changes of the night */
void share_night(void) { night_ok = 1; }
void share_wish(void) { wish = 1; }          /* the second player wants it saved */
void o11_800ec064_orig(void);
OVL_HOOK(11, 800ec064, event_cmd_object_show) {       /* one cow or one sheep goes to the festival: when both have named one, the one named last */
    int i; if (link_live() && (A0 == 1 || A0 == 2) && A2 == 1) for (i = 0; i < 20; i++) WR32(0x800749F4u + i * 184 + 0x34, RD32(0x800749F4u + i * 184 + 0x34) & ~(1u << 10));
    o11_800ec064_orig();
}
OVL_HOOK(11, 800f3d88, estate_shipment_settle) { if (both() && link_role == 2) { WR32(FLAGS + 20, RD32(FLAGS + 20) | 1); V0 = 1; } else o11_800f3d88_orig(); }
OVL_HOOK(11, 800de334, farm_hourly_refresh) { dry(o11_800de334_orig); }
OVL_HOOK(11, 800dddbc, estate_ledger_roll) { if (both() && link_role == 2) V0 = 1; else o11_800dddbc_orig(); }
OVL_HOOK(11, 800de2ec, estate_season_refresh) { dry(o11_800de2ec_orig); }

static void come(void) {            /* tests: HMBTN_COME=blank:which,... = that animal stands in front of the other one, to his right, for a second */
    const char *e = getenv("HMBTN_COME"); unsigned b, w; int n; u32 f, t, s, c, pl, a;
    while (e && sscanf(e, "%u:%u%n", &b, &w, &n) == 2) {
        if (w == 99) for (w = 42; w < 78 && !((a = where((int)w, &f, &t, &s, &c, &pl)) != 0 && spot(pl) == RD32(PLAYER + 0xFC)); w++) {}        /* 99: the first of the villagers who are here */
        if (w < 78 && vblank_count >= b && vblank_count < b + 60 && (a = where((int)w, &f, &t, &s, &c, &pl)) != 0 && spot(pl) != NOWHERE) {
            u32 me = getenv("HMBTN_COMEME") != 0, x = (me ? RD32(PLAYER + 0x100) : (u32)other.at[0]) + (u32)(getenv("HMBTN_COMEBY") ? atoi(getenv("HMBTN_COMEBY")) : 330), z = me ? RD32(PLAYER + 0x108) : (u32)other.at[2];
            if (w < 35 && link_role == 2) touch((int)w, a);
            if (w < 42) { WR32(a + 0x38, x); WR32(a + 0x40, z); memcpy(mem(pl), mem(PLAYER + 0xFC), 4); } else { WR32(a + 0x30, x); WR32(a + 0x38, z); WR32(a + 0x40, x << 16); WR32(a + 0x48, z << 16); }
        }
        e += n; if (*e == ',') e++;
    }
}
static void who(void) {             /* tests: everybody who is where I am */
    int i; u32 f, t, s, c, pl, a; if (!say || !mine.farm || vblank_count % 60 > 1) return;
    if (getenv("HMBTN_STEPS")) for (i = 0; i < 37; i++) { a = PEOPLE + (u32)i * 468; if ((s16)RD16(a) < 0) continue; rt_log("plan: %d step %d (at %d, next %d) place %08x flags %x/%x at %d,%d,%d me %d,%d face %d delay %d now %d blank %u\n", i, RD16(a + 0x22), (s16)RD16(a + 0xE4 + RD16(a + 0x22) * 8u), (s16)RD16(a + 0xEC + RD16(a + 0x22) * 8u), spot(a + 0x2C), RD16(a + 0x1E), RD16(a + 0x20), (s32)RD32(a + 0x30), (s32)RD32(a + 0x34), (s32)RD32(a + 0x38), (s32)RD32(PLAYER + 0x100), (s32)RD32(PLAYER + 0x108), (s16)RD16(PLAYER + 0x38), (s16)RD16(a + 0x0A), RD16(0x80070D02u), vblank_count); }
    for (i = 0; i < NACT; i++) if ((a = where(i, &f, &t, &s, &c, &pl)) != 0 && same(i, spot(pl), RD32(PLAYER + 0xFC))) { u32 at = a + (i < 42 ? 0x38 : 0x30); rt_log("here: %d (thing %d) does %d at %d,%d, talk %d, busy %d, blank %u\n", i, RD16(a), RD16(a + 0x1A), (s32)RD32(at), (s32)RD32(at + 8), (s16)RD16(PLAYER + 0x22), mine.busy, vblank_count); }
}
/* tests: HMBTN_SUMAT=n: every n blanks all that is shared goes to a file, to be laid beside the other game's (build/sums.py) */
static void sums(void) {
    static int n = -1; static u32 last; char name[40]; FILE *f; int i; if (n < 0) n = getenv("HMBTN_SUMAT") ? atoi(getenv("HMBTN_SUMAT")) : 0;
    if (!n || !nreg || !mine.farm || vblank_count / n == last / n) return; last = vblank_count; save(keep_);
    sprintf(name, "sum_%06u.bin", vblank_count / n * n); if (!(f = fopen(name, "wb"))) return; fwrite(&nreg, 4, 1, f);
    for (i = 0; i < nreg; i++) { u32 h[5] = { reg[i].a, reg[i].len, reg[i].unit, reg[i].op, reg[i].mask ? mask_of(reg + i, 0) : ~0u }; fwrite(h, 20, 1, f); }
    fwrite(keep_, 1, total, f); fwrite(mem(CLOCK), 1, 20, f); fwrite(flag_mask, 1, 148, f); fclose(f);
}
/* tests: HMBTN_HOUR=h: the day begins at that hour, half a second after he has got up. HMBTN_COURT=girl:thing,thing..:map:x,z: every morning he goes to that room
 * (its map in spring), she stands beside him, he gives her the thing (one after the other, then always the one she liked best) and presses his way through the talk */
int court_hold;
static u16 court(void) {
    static int on = -1, girl, map, x, z, n, best, gain, thing[16], tried, now_, love, day = -1, state; static u32 since, out_z; u32 a, q, t, p = RD32(PLAYER + 0xFC) >> 16, home = p == 2 || p == 0x45;
    if (on < 0) { const char *e = getenv("HMBTN_COURT"); char s[120], *k; on = e && sscanf(e, "%d:%119[^:]:%d:%d,%d", &girl, s, &map, &x, &z) == 5; if (on) for (k = strtok(s, ","); k && n < 16; k = strtok(0, ",")) thing[n++] = (int)strtol(k, 0, 16); }
    { static int hour = -2, was_ = -1; static u32 up; int d = (s16)RD16(CLOCK + 4); if (hour == -2) hour = getenv("HMBTN_HOUR") ? atoi(getenv("HMBTN_HOUR")) : -1;
      if (hour >= 0 && link_role != 2 && mine.farm) { if (bed || mine.busy || RD32(EVENT_MODE)) up = vblank_count; else if (d != was_ && RD16(CLOCK + 8) == 6 && vblank_count - up > 30 && vblank_count > 2700) { was_ = d; WR16(CLOCK + 8, hour); rt_log("court: day %d begins at %d, blank %u\n", d, hour, vblank_count); } } }
    if (!on || !mine.farm || vblank_count < 2700) return 0;
    a = PEOPLE + (u32)girl * 468;
    if (day != (s16)RD16(CLOCK + 4)) {
        int more = (int)RD16(a + 4) - love; if (day >= 0) rt_log("court: day %d, season %d: gave %x, love %u (%+d), state %d, blank %u\n", RD16(CLOCK + 4), RD16(CLOCK + 2), now_, RD16(a + 4), more, state, vblank_count);
        if (day >= 0 && tried <= n && more > gain) { gain = more; best = now_; }
        day = (s16)RD16(CLOCK + 4); love = RD16(a + 4); state = 0; now_ = 0; out_z = 0; since = vblank_count;
    }
    if (getenv("HMBTN_COURTLOG") && vblank_count % 30 < 2) rt_log("court: state %d busy %d bed %d mode %d hour %d home %d since %u at %d,%d, blank %u\n", state, mine.busy, bed, RD32(EVENT_MODE), RD16(CLOCK + 8), home, vblank_count - since, (s32)RD32(PLAYER + 0x100), (s32)RD32(PLAYER + 0x108), vblank_count);
    if (bed || RD32(EVENT_MODE)) { since = vblank_count; return 0; }
    if (state == 0) {               /* out of the house */
        if (!home) { state = girl ? 1 : 3; since = vblank_count; return 0; }
        if (mine.busy) { since = vblank_count; return vblank_count % 40 < 4 ? 1 << 14 : 0; }
        if (!out_z && vblank_count - since < 60) return 0; if (!out_z) since = vblank_count - 40; t = vblank_count - since;
        if (!out_z) { for (q = RD32(0x800A0378u) + 16; RD16(q + 2); q += 44) {} out_z = q; }
        q = out_z; WR16(q + 2, map + (int)RD16(CLOCK + 2)); WR16(q + 38, x); WR16(q + 40, 0); WR16(q + 42, z);
        if (t < 44) { WR32(PLAYER + 0x100, (u32)((s16)RD16(q + 14) - 150)); WR32(PLAYER + 0x108, (u32)(((s16)RD16(q + 18) + (s16)RD16(q + 24)) / 2)); }
        if (t > 500) { rt_log("court: no way out of the house, blank %u\n", vblank_count); state = 3; }
        return 1 << 5;
    }
    if (state == 1) {               /* she comes, he gives it to her */
        t = vblank_count - since; if (t < 30) return 0;
        if (t == 30 || t == 31) { if (!now_) { now_ = tried < n ? thing[tried] : best; tried++; court_hold = now_; } }
        if (!mine.busy && t < 90 && spot(a + 0x2C) == RD32(PLAYER + 0xFC)) { u32 gx = RD32(PLAYER + 0x100) + 200, gz = RD32(PLAYER + 0x108); WR32(a + 0x30, gx); WR32(a + 0x38, gz); WR32(a + 0x40, gx << 16); WR32(a + 0x48, gz << 16); }
        if (t >= 50 && t < 56) return 1 << 5;
        if (t > 200 && !mine.busy) { state = 2; return 0; }
        if (t >= 70 && vblank_count % 40 < 4 && (mine.busy || t < 120)) return 1 << 14;
        return 0;
    }
    return state == 2 && mine.busy && vblank_count % 40 < 4 ? 1 << 14 : 0;        /* girl 0: he only goes there */
}
/* tests: HMBTN_OUTDOORS=1: out of the house every morning; player 1's game also lets the day begin at another hour each time */
#define REQ_ 12
static u32 saves_at; static int save_key;        /* tests: HMBTN_SAVENIGHT=n:down presses,n:..: in his n-th night he saves, so far down the list; an old save there is written over */
u16 share_test_keys(void) {
    if (saves_at) { static int page; u32 t; int k = 620; if (!page && mine.farm) return 0; if (!page) { page = 1; saves_at = vblank_count - 250; } if (mine.farm && vblank_count - saves_at > 600) { page = 0; saves_at = 0; return 0; } t = vblank_count - saves_at; k = 620 + 50 * (save_key + 1); if (t >= 500 && t < 504) return 1 << 14; if (t >= 620 && t < (u32)(620 + 50 * save_key)) return (t - 620) % 50 < 4 ? 1 << 6 : 0; if (t >= (u32)k && t < (u32)k + 4) return 1 << 14; if (t >= (u32)k + 80 && t < (u32)k + 84) return 1 << 4; if (t >= (u32)k + 130 && t < 3000) return (t - (u32)k - 130) % 150 < 4 ? 1 << 14 : 0; return 0; }
    if (getenv("HMBTN_AWAKELOG") && RD32(0x8006C868u) >> 28 == 8 && vblank_count % 100 == 0) rt_log("awake: love %d %d %d %d %d, house %d, gold %d; busy %d farm %d bed %d mode %d pend %d flag3 %d, open %d, asked %d %d %d %d | %d %d | %d %d, saves %u, blank %u\n", RD16(0x80076220u + 20 * 468 + 4), RD16(0x80076220u + 7 * 468 + 4), RD16(0x80076220u + 3 * 468 + 4), RD16(0x80076220u + 9 * 468 + 4), RD16(0x80076220u + 14 * 468 + 4), RD16(0x80070D06u), RD32(0x80071A5Cu), mine.busy, mine.farm, bed, RD32(EVENT_MODE), RD32(PEND), flag(3), flag(2), (s16)RD16(RD32(0x8006C868u)), (s16)RD16(RD32(0x8006C868u) + 2), (s16)RD16(RD32(0x8006C868u) + 4), (s16)RD16(RD32(0x8006C868u) + 6), (s16)RD16(RD32(0x8006C868u) + REQ_), (s16)RD16(RD32(0x8006C868u) + REQ_ + 2), (s16)RD16(RD32(0x8006C868u) + 2 * REQ_), (s16)RD16(RD32(0x8006C868u) + 2 * REQ_ + 2), saves_at, vblank_count);
    { static int on = -1; if (on < 0) on = getenv("HMBTN_TALK") != 0; if (on && mine.busy && vblank_count > 2600 && vblank_count % 40 < 4) return 1 << 14; }        /* tests: he presses his way through whatever is said */
    { u16 k = court(); if (k) return k; }
    static int on = -1, out; static u32 since; if (on < 0) on = getenv("HMBTN_OUTDOORS") != 0; if (!on || !mine.farm || vblank_count < 3300) return 0;
    if (RD32(PLAYER + 0xFC) >> 16 != 2 && RD32(PLAYER + 0xFC) >> 16 != 0x45 || bed || mine.busy || RD32(EVENT_MODE)) { since = vblank_count; if (RD32(PLAYER + 0xFC) >> 16 == 1 && out) { out = 0; if (link_role == 1 && RD16(CLOCK + 8) == 6) { WR16(CLOCK + 8, 6 + vblank_count / 64 % 12); rt_log("tests: out of the house, day %u, hour %u\n", RD16(CLOCK + 4), RD16(CLOCK + 8)); } } return 0; }
    if (vblank_count - since < 40) return 0; if (vblank_count - since < 44) { u32 q = RD32(0x800A0378u) + 16; while (RD16(q + 2)) q += 44; WR32(PLAYER + 0x100, (u32)((s16)RD16(q + 14) - 150)); WR32(PLAYER + 0x108, (u32)(((s16)RD16(q + 18) + (s16)RD16(q + 24)) / 2)); } out = 1; return 1 << 5;
}
static int saving(void) { static int night; int n, k, m, on = 0; const char *e = getenv("HMBTN_SAVENIGHT"); night++; while (e && sscanf(e, "%d:%d%n", &n, &k, &m) == 2) { if (n == night) { on = 1; saves_at = vblank_count; save_key = k; rt_log("tests: he saves tonight, night %d, blank %u\n", night, vblank_count); } e += m; if (*e == ',') e++; } return on; }
void share_test(void) {
    sums();
    { static u32 at_; static int id, x, z; void o11_800ce744(void); if (!at_ && (!getenv("HMBTN_BUY") || sscanf(getenv("HMBTN_BUY"), "%u:%d:%d,%d", &at_, &id, &x, &z) != 4)) at_ = ~0u;        /* tests: a new animal */
      if (vblank_count > at_ && mine.farm) { cpu_t keep = cpu; at_ = ~0u; A0 = (u32)id; A1 = 0; o11_800ce744(); if (V0) { u32 r = V0; WR16(r, id); WR16(r + 48, 1); WR32(r + 56, (u32)x); WR32(r + 60, 0); WR32(r + 64, (u32)z); rt_log("bought %d: record %08x, sprite %08x\n", id, r, RD32(r + 140)); } cpu = keep; } }
    { static u32 area = ~0u; if (getenv("HMBTN_ZONELOG") && mine.farm && RD32(AREA) != area && vblank_count > 2600) { u32 q = RD32(0x800A0378u) + 16, i; area = RD32(AREA);        /* tests: everything that can be used here */
        for (i = 0; i < 50; i++, q += 44) if (RD16(q + 2) < 0xFFFE && (RD16(q + 2) || (s16)RD16(q + 14))) rt_log("zone: map %u kind %u param %x story %x facing %d event %d flags %x from %d,%d,%d to %d,%d,%d; entry %d %d %d\n", area, RD16(q + 2), RD16(q + 4), RD16(q + 6), (s16)RD16(q + 8), (s16)RD16(q + 10), RD16(q), (s16)RD16(q + 14), (s16)RD16(q + 16), (s16)RD16(q + 18), (s16)RD16(q + 20), (s16)RD16(q + 22), (s16)RD16(q + 24), (s16)RD16(q + 38), (s16)RD16(q + 40), (s16)RD16(q + 42)); } }
    { static int k; const char *e = getenv("HMBTN_POKE"); unsigned b, a, v; int n, j; for (j = 0; e && sscanf(e, "%u:%x:%u%n", &b, &a, &v, &n) == 3; j++) { if (j == k && vblank_count >= b && mine.farm) { WR16(a, v); k++; } e += n; if (*e == ',') e++; } }        /* tests: HMBTN_POKE=blank:address:half-word,... in that order */
    come(); who(); { void own_test(void); own_test(); }             /* tests: to bed at that blank */
    static int at = -1; if (at < 0) at = getenv("HMBTN_SLEEPAT") ? atoi(getenv("HMBTN_SLEEPAT")) : 0;
    { static int every = -1; static u32 awake; if (every < 0) every = getenv("HMBTN_SLEEPAGAIN") ? atoi(getenv("HMBTN_SLEEPAGAIN")) : 0;        /* tests: and again, each time so long after waking */
      if (every && !at) { if (bed || !mine.farm || mine.busy || RD32(EVENT_MODE) || RD32(PEND) || flag(3)) { if (bed || !awake) awake = vblank_count; } else if (vblank_count - awake > (u32)every + (vblank_count / 512 & 3) * 40) { at = 1; awake = vblank_count; } } }
    if (!at || vblank_count < (u32)at || !mine.farm) return;
    at = 0; WR32(EVENT_MODE, 12); { cpu_t keep = cpu; SP -= 32; A0 = 30; A1 = 0; A2 = 2; f_800132f0(); cpu = keep; } WR32(PLAYER + 0x6C, RD32(PLAYER + 0x6C) | 0x400); WR32(FLAGS + 8, RD32(FLAGS + 8) | 1u << 7 | (getenv("HMBTN_SLEEPSAVE") || saving() ? 1u << 8 : 0));
}
void o11_800c19b0(void);
/* the game reads the villagers of the morning, the afternoon or the evening at 12 and at 18 o'clock; he who comes in between has not had that moment */
void o11_800bd6a8(void);
void share_people(void) { cpu_t keep = cpu; SP -= 32; A0 = 14; A1 = 1; o11_800bd6a8(); o11_800c19b0(); cpu = keep; }
/* tests, HMBTN_STEPS: who is set down in an area, and who has no picture there */
void o11_800c19b0_orig(void); void o11_800c28cc_orig(void);
static int log_steps(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_STEPS") != 0; return on; }
OVL_HOOK(11, 800c19b0, farm_item_history_resume) {
    static int put; int k, n; if (!put && getenv("HMBTN_TIME") && link_role != 2) { cpu_t keep = cpu; SP -= 32; A0 = 14; A1 = 1; o11_800bd6a8(); cpu = keep; }
    if (!put && getenv("HMBTN_TIME")) for (put = 1, k = 0; k < 37; k++) {        /* tests: the day began at that minute: everybody is already where he belongs then */
        u32 v = PEOPLE + (u32)k * 468, e; n = RD16(v + 0x22); while (n < 28 && (s16)RD16(v + 0xEC + (u32)n * 8) >= 360 && (s16)RD16(v + 0xEC + (u32)n * 8) <= RD16(0x80070D02u)) n++;
        if (n != RD16(v + 0x22)) { e = v + 0xE4 + (u32)n * 8; WR16(v + 0x22, n); memcpy(mem(v + 0x2C), mem(e + 4), 4); }
    }
    int i; if (log_steps()) rt_log("steps: all set down, area %d, now %d, noon %d evening %d, blank %u\n", (int)(RD32(PLAYER + 0xFC) >> 16), RD16(0x80070D02u), flag(0x3F), flag(0x40), vblank_count);
    if (log_steps()) for (i = 0; i < 37; i++) { u32 a = PEOPLE + (u32)i * 468; rt_log("steps:   %d at step %d (%d) place %08x\n", (s16)RD16(a), RD16(a + 0x22), (s16)RD16(a + 0xE4 + RD16(a + 0x22) * 8u), spot(a + 0x2C)); }
    o11_800c19b0_orig();
}
OVL_HOOK(11, 800c28cc, villager_load_request) { int id = (s16)A0; o11_800c28cc_orig(); if (log_steps()) rt_log("steps: picture of %d: %d, blank %u\n", id, (s32)V0, vblank_count); }
