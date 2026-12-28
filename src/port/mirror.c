/* mirror.c: see mirror.h */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "mirror.h"
#include "link.h"
#define AREA_MAP 0x800A046Cu
static const u32 every_[MR_STATES] = { [MR_WIND] = 30, [MR_LEAVES] = 60, [MR_SEEDS] = 30, [MR_FIREFLIES] = 30 };       /* blanks from one telling to the next; 0: 10 */
#define EVERY (every_[kind] ? every_[kind] : 10u)
static u8 *mem(u32 a) { return psx_ram + (a & 0x3FFFFF); }
typedef struct { u32 kind, map, at; } head_t;
static struct { u8 *p; u32 n; } box[MR_STATES]; static u32 said[MR_STATES];
static man_t him; static int him_here; static int log_on(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_MIRRORLOG") != 0; return on; }

int mirror_tracing(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_MOVELOG") != 0; return on; }
int mirror_together(void) { return link_live() && mine.area == other.area && mine.area == RD32(AREA_MAP) && mine.place == other.place; }
int mirror_led(void) { return mirror_together() && (other.came < mine.came || (other.came == mine.came && link_role == 2)); }
int mirror_man(man_t *m) { *m = him; return him_here; }

int mirror_new;
int mirror(int kind, const mirrored_t *p, int n, u32 since) {
    mirror_new = 0;
    u32 size = 0, at = sizeof(head_t); int i; head_t h;
    if (!mirror_together()) { box[kind].n = 0; return 0; }
    for (i = 0; i < n; i++) size += p[i].n;
    if (!mirror_led()) {
        static u8 *b; static u32 room; box[kind].n = 0; if (vblank_count - said[kind] < EVERY) return 0; said[kind] = vblank_count;
        if (at + size > room) b = realloc(b, room = at + size);
        h.kind = (u32)kind; h.map = mine.area; h.at = since; memcpy(b, &h, sizeof h); for (i = 0; i < n; i++) { memcpy(b + at, p[i].p, p[i].n); at += p[i].n; }
        link_post(L_MIRROR, b, at); return 0;
    }
    if (!box[kind].n) return 0;
    memcpy(&h, box[kind].p, sizeof h); if (h.map != mine.area || box[kind].n != at + size) { box[kind].n = 0; return 0; }
    if ((s32)(vblank_count - h.at) < 0) return 0;       /* he is a blank ahead: soon */
    for (i = 0; i < n; i++) { memcpy(p[i].p, box[kind].p + at, p[i].n); at += p[i].n; } box[kind].n = 0; mirror_new = 1;
    if (log_on() && vblank_count % 60 < EVERY) rt_log("mirror: kind %d as it was %u blanks ago, blank %u\n", kind, vblank_count - h.at, vblank_count);
    return 1;
}
void mirror_tell(int kind, const void *p, u32 n) {
    head_t h; u8 *b; if (!mirror_together()) return; h.kind = (u32)kind; h.map = mine.area; h.at = vblank_count;
    b = malloc(sizeof h + n); memcpy(b, &h, sizeof h); memcpy(b + sizeof h, p, n); link_post(L_MIRROR, b, (u32)sizeof h + n); free(b);
    if (log_on()) rt_log("mirror: I tell of kind %d, %u bytes, blank %u\n", kind, n, vblank_count);
}
void mirror_hear(const u8 *p, u32 n) {
    head_t h; if (n < sizeof h) return; memcpy(&h, p, sizeof h); if (h.kind >= MR_KINDS || h.map != RD32(AREA_MAP)) return;
    if (h.kind < MR_STATES) { box[h.kind].p = realloc(box[h.kind].p, n); memcpy(box[h.kind].p, p, n); box[h.kind].n = n; return; }
    p += sizeof h; n -= (u32)sizeof h; if (log_on()) rt_log("mirror: he tells of kind %d, %u bytes, blank %u\n", (int)h.kind, n, vblank_count);
    if (h.kind == MR_STRIKE) storm_hear(p, n); else if (h.kind == MR_LEAP) jump_hear(p, n); else if (h.kind == MR_SLIDE) shed_hear(p, n); else shed_hear_all(p, n);
}
void mirror_frame(void) {           /* where he is and how fast he goes */
    static u32 last; float p[3]; int f, k, was = him_here; u32 d = vblank_count - last; if (!d) return; last = vblank_count; him_here = link_him(p, &f); if (!him_here) return;
    if (!was || hypotf(p[0] - him.p[0], p[2] - him.p[2]) > 1500 || d > 120) him.speed = 0; else him.speed += (hypotf(p[0] - him.p[0], p[2] - him.p[2]) / d * 60 - him.speed) * .2f;
    for (k = 0; k < 3; k++) him.p[k] = p[k];
}
/* what the game itself turns, the mill's wheel: it stands still while nobody looks, and would be another way round in each game */
void o11_800dcc5c_orig(void);
#define ENTRIES 0x80128E08u         /* 15 models of 48 bytes: +16 how it stands, +24 how far it turns in a picture, +40 marks */
OVL_HOOK(11, 800dcc5c, scene_spin_entries) {
    int i, k;
    if (link_live()) for (i = 0; i < 15; i++) {
        u32 a = ENTRIES + (u32)i * 48;
        if (RD16(a + 40) & 0x2000) for (k = 0; k < 3; k++) { int by = (s16)RD16(a + 24 + (u32)k * 2); if (by) WR16(a + 16 + (u32)k * 2, (u16)(by * (int)(vblank_count / 2 % 4096))); }
    }
    if (log_on() && vblank_count % 40 < 3) for (i = 0; i < 15; i++) { u32 a = ENTRIES + (u32)i * 48; if (RD32(a + 24) || RD16(a + 28) || RD32(a + 16)) rt_log("model: %d marks %04x angle %d %d %d spin %d %d %d blank %u\n", i, RD16(a + 40), (s16)RD16(a + 16), (s16)RD16(a + 18), (s16)RD16(a + 20), (s16)RD16(a + 24), (s16)RD16(a + 26), (s16)RD16(a + 28), vblank_count); }
    o11_800dcc5c_orig();
}

/* pictures that scroll within themselves (the clouds behind the summit): 8 slots of 22 bytes, the offset from the clock both games share */
#define SLOTS 0x800A03B0u
OVL_HOOK(11, 800db5cc, slots_step) {
    if (link_live()) for (int i = 0; i < 8; i++) {
        u32 a = SLOTS + (u32)i * 22, id = RD16(a), each = RD16(a + 8) + 1u, round = (RD16(a + 20) + 1u) / 2, t = vblank_count / 2;
        if (id == 0xFFFF || id & 0x8000 || !round) continue;
        WR16(a + 10, t / each % round * 2); WR16(a + 12, t % each);
    }
    o11_800db5cc_orig();
}

/* the game's own visiting animals: the cats in the shops, the dog at the ranch, rabbits, foxes, monkeys, stray dogs: six of 176 bytes. Each game rolls its own dice for them */
#define WILD 0x80075BC4u
#define BODY 0x78u                  /* then its picture (48), then the cue over its head (8) */
void o11_800d2240_orig(void);
OVL_HOOK(11, 800d2240, farm_actions_tick) {
    static u8 all[6][BODY + 8]; mirrored_t p[] = { PIECE(all) }; int i;
    if (mirror_together()) {
        for (i = 0; i < 6; i++) { u32 a = WILD + (u32)i * 176; memcpy(all[i], mem(a), BODY); memcpy(all[i] + BODY, mem(a + 0xA8), 8); }
        if (mirror(MR_WILD, p, 1, vblank_count)) for (i = 0; i < 6; i++) {
            u32 a = WILD + (u32)i * 176, k = RD16(a), task = RD16(a + 0x26); u16 now; memcpy(&now, all[i], 2);
            if (k && (RD32(a + 0x34) >> 17 & 1 || task == 5 || task == 6)) continue;        /* I carry it, or it answers me */
            if (k != now) { memset(mem(a), 0, 176); if (!now) continue; }                    /* another one: the game looks for its picture */
            memcpy(mem(a), all[i], BODY); memcpy(mem(a + 0xA8), all[i] + BODY, 8);
            { u32 f = RD32(a + 0x34); WR32(a + 0x34, f & ~(1u << 17)); }
        }
    }
    o11_800d2240_orig();
}
