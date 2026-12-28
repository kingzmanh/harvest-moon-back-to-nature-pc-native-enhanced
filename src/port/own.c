/* What belongs to the second player alone: his name, his strength, his bag and his tools and how good he is with
 * them, his medals, the power berries he has eaten and what everybody thinks of him. His game tells the first
 * player's game, which keeps it beside each saved farm (memcards/player2.dat) and gives it back when he comes again. */
#include <stdlib.h>
#include <string.h>
#include "link.h"
#define PLAYER 0x80071A00u
#define PEOPLE 0x80076220u
#define FILE_ "memcards/player2.dat"
#define KEPT 40
static const struct { u32 a, n; } OWN[] = { { PLAYER, 18 }, { PLAYER + 0x12, 6 }, { PLAYER + 0x1E, 4 }, { PLAYER + 0x40, 10 }, { PLAYER + 0x58, 4 }, { PLAYER + 0x60, 4 }, { PLAYER + 0x84, 0x6C }, { 0x800712BCu, 2 }, { 0x800719FCu, 4 } };        /* the last: the bag that is being made, and what the smith makes for him */
#define PARTS (sizeof OWN / sizeof *OWN)
typedef struct { u8 b[160 + 37 * 4]; } own_t;       /* 160 of his own and four bytes for each of the 37 */
typedef struct { u32 mark; own_t o; } old_t; typedef struct { u32 mark; own_t o; house_t h; u16 order; } kept_t;       /* PL21: from the time when both lived in one house */
static own_t his, last; static int have, last_on; static struct { int on, have; own_t o; } waits; static house_t waits_h; static u16 waits_order;

static u8 *mem(u32 a) { return psx_ram + (a & 0x3FFFFF); }
static void look(own_t *o) { u32 i, at = 0; memset(o, 0, sizeof *o); for (i = 0; i < PARTS; i++) { memcpy(o->b + at, mem(OWN[i].a), OWN[i].n); at += OWN[i].n; } for (i = 0; i < 37; i++) memcpy(o->b + 160 + i * 4, mem(PEOPLE + i * 468 + 2), 4); }

/* ------------------------------------------------------------ the second player's game */
void own_tell(void) {               /* a picture of his: has anything changed */
    own_t o; static u32 n; static int done;
    if (getenv("HMBTN_OWNTEST") && !done && vblank_count > (u32)atoi(getenv("HMBTN_OWNTEST")) && link_live()) { done = 1; WR16(PLAYER + 0x12, 77); WR16(PLAYER + 0x40, 33); WR16(PLAYER + 0xC0, 0xAA); WR16(PLAYER + 0xC4, 5); WR16(PEOPLE + 24 * 468 + 2, 123); WR16(PLAYER + 0x94, 0); WR16(PLAYER + 0x90, 3); }        /* tests */
    if (getenv("HMBTN_OWNTEST") && n % 60 == 0 && link_live()) rt_log("own: %d %d, item %x x%d, tool %x, gotz %d, blank %u\n", RD16(PLAYER + 0x12), RD16(PLAYER + 0x40), RD16(PLAYER + 0xC0), RD16(PLAYER + 0xC4), RD16(PLAYER + 0x90), RD16(PEOPLE + 24 * 468 + 2), vblank_count);
    if (link_role != 2 || !link_live() || n++ % 15) return;
    look(&o); if (last_on && !memcmp(&o, &last, sizeof o)) return;
    last = o; last_on = 1; link_post(L_OWN, &o, sizeof o);
}
void own_take(void) {               /* he begins: as he was; 0 he is new */
    u32 i, at = 0; if (!have) return;
    for (i = 0; i < PARTS; i++) { memcpy(mem(OWN[i].a), his.b + at, OWN[i].n); at += OWN[i].n; }
    for (i = 0; i < 37; i++) memcpy(mem(PEOPLE + i * 468 + 2), his.b + 160 + i * 4, 4);
    if ((s16)RD16(PLAYER + 0x8A) > 0) {        /* what he carried goes into the bag */
        for (i = 0; i < RD16(PLAYER + 0x20) && i < 8; i++) if ((s16)RD16(PLAYER + 0xC0 + i * 6) <= 0) { memcpy(mem(PLAYER + 0xC0 + i * 6), mem(PLAYER + 0x8A), 6); break; }
        memset(mem(PLAYER + 0x8A), 0, 6);
    }
    rt_log("link: the second player is back with his own things\n");
}
int own_have(void) { return have; }
int own_order(void) { u16 v = 0; if (have) memcpy(&v, his.b + 158, 2); return v; }
void own_gone(void) { last_on = 0; if (link_role == 2) have = 0; }

/* ------------------------------------------------------------ the first player's game keeps it */
void own_hear(const u8 *p, u32 n) { if (n != sizeof his) return; memcpy(&his, p, n); have = 1; }
void own_give(void) { if (have) link_post(L_OWN, &his, sizeof his); }
static u32 mark_of(const u8 *d, u32 n) { u32 h = 2166136261u; while (n--) h = (h ^ *d++) * 16777619u; return h; }
static int all_kept(kept_t *k) { char head[4]; int n = 0; FILE *f = fopen(FILE_, "rb"); if (!f) return 0; if (fread(head, 1, 4, f) == 4) { if (!memcmp(head, "PL22", 4)) n = (int)fread(k, sizeof *k, KEPT, f); else if (!memcmp(head, "PL21", 4)) { old_t o; memset(k, 0, sizeof *k * KEPT); for (; n < KEPT && fread(&o, sizeof o, 1, f) == 1; n++) { k[n].mark = o.mark; k[n].o = o.o; house_new(&k[n].h); } } } fclose(f); return n; }
void own_saved(const u8 *data, u32 len) {
    static kept_t k[KEPT + 1]; FILE *f; int i, n, bad; if (!have || link_role == 2) return;
    n = all_kept(k + 1); k[0].mark = mark_of(data, len); k[0].o = his; k[0].h = house_two; k[0].order = house_order;
    if (!(f = fopen(FILE_ ".new", "wb"))) { rt_log("link: cannot write " FILE_ "\n"); return; }
    fwrite("PL22", 4, 1, f); fwrite(&k[0], sizeof k[0], 1, f); for (i = 1; i <= n && i < KEPT; i++) if (k[i].mark != k[0].mark) fwrite(&k[i], sizeof k[i], 1, f);
    bad = ferror(f); if (fclose(f) || bad) { remove(FILE_ ".new"); rt_log("link: cannot write " FILE_ "\n"); } else { remove(FILE_); rename(FILE_ ".new", FILE_); rt_log("link: the second player's things are kept with this save\n"); }
}
static u8 *test_save; static u32 test_len;      /* tests: HMBTN_OWNKEEP=blank, then as if he had saved */
void own_test(void) { if (test_save && vblank_count > (u32)atoi(getenv("HMBTN_OWNKEEP"))) { own_saved(test_save, test_len); free(test_save); test_save = 0; } }
void own_read(const u8 *data, u32 len) {        /* a save was read; it counts when the farm starts with it */
    if (getenv("HMBTN_OWNKEEP") && (test_save = malloc(len))) { memcpy(test_save, data, len); test_len = len; }
    static kept_t k[KEPT]; int i, n = all_kept(k); u32 mark = mark_of(data, len); memset(&waits, 0, sizeof waits); waits.on = 1;
    for (i = 0; i < n; i++) if (k[i].mark == mark) { waits.have = 1; waits.o = k[i].o; waits_h = k[i].h; waits_order = k[i].order; break; }
}
void own_start(void) { if (link_role == 2) return; have = waits.on && waits.have; if (have) his = waits.o; waits.on = 0; house_start(have ? &waits_h : 0); if (have) house_order = waits_order; if (have) rt_log("link: this save knows a second player\n"); }
