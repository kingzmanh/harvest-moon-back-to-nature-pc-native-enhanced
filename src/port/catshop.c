/* Gotz the woodcutter also weaves baskets: a third row in his menu, a bed for the cat. The game's own
 * menu, window, voice and yes-or-no are used; only the row, its price and what he says are new. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_rt.h"
#include "cat.h"

#define ITEM   0x7C01u          /* no thing of the game: only a price */
#define PRICE  1500
#define ASK    0x7001u          /* messages of ours; the game's are below 0x1000 */
#define THANKS 0x7002u
#define INFO   0x7003u
#define HIS    0x132u           /* his greeting and what he says of lumber: for his face and the window */
#define HINT   0x133u
#define ROW    0x8000C000u      /* the console's kernel had this memory; nobody uses it here */
#define MENU   0x8012D548u
#define STEP   0x8012D7CCu
#define NEXT   0x8012D7D0u
#define SAYS   0x8012828Cu
#define THEN   0x80128290u
#define DATA   (GP + 820)
#define TEXT   (GP + 828)
enum { CHOOSE = 2, ORDER = 5, ANSWER = 7, CLOSED = 8, SHOW = 9, LEAVE = 10, SETUP = 1 };
static int ours;

static u32 glyph(int c) {
    if (c >= 'A' && c <= 'Z') return (u32)(c - 'A'); if (c >= 'a' && c <= 'z') return (u32)(c - 'a' + 0x20); if (c >= '0' && c <= '9') return (u32)(c - '0' + 0x40);
    switch (c) { case '?': return 0x62; case '!': return 0x63; case ',': return 0x8C; case '.': return 0x6C; case '-': return 0x69; case '`': return 0x50; case '\'': return 0x51; case '\n': return 0xFFFE; } return 0x0FFD;      /* ` is 't, ' is 's */
}
static u32 write_(u32 to, const char *s) { for (; *s; s++, to += 2) WR16(to, glyph((u8)*s)); WR16(to, 0xFFFF); return to; }

void o11_80117f70_orig(void); void o11_801180f0_orig(void); void o11_800d6014_orig(void); void f_800229f4_orig(void); void f_8002261c_orig(void);
void o11_80118b84(void); void o11_80118a68(void); void o11_8011d06c(void); void o11_800f2354(void); void o11_8011d934(void); void f_80022738(void);

OVL_HOOK(11, 800d6014, item_buy_price) { if ((A0 & 0xFFFF) == ITEM) { V0 = PRICE; return; } o11_800d6014_orig(); }
OVL_HOOK(11, 80117f70, shop_lumber_menu_setup) {
    o11_80117f70_orig(); ours = 0; if (!cat_basket_sold()) return;
    { u32 v = V0; write_(ROW, "Cat basket"); WR32(MENU + 2 * 4, ROW); WR16(MENU + 40 + 2 * 2, ITEM); WR8(MENU + 60 + 2, 0); WR16(MENU + 70 + 2 * 2, INFO); WR8(MENU + 91, 0x18); V0 = v; }
}
OVL_HOOK(11, 801180f0, shop_lumber_deal_step) {
    int was = (int)RD32(STEP);
    if (was == ANSWER && ours) {        /* yes or no: his own question, our answer */
        A0 = RD32(RD32(0x8005E3C0u) + 216) + 44; A1 = 224; A2 = 128; o11_80118b84(); if (V0 == 1 || V0 == 2) {
            int yes = V0 == 1, rich = 0; if (yes) { A0 = PRICE; o11_8011d06c(); rich = V0 == 1; }
            if (rich) { A0 = (u32)-PRICE; A1 = 1; o11_800f2354(); cat_basket_buy(); }
            WR32(SAYS, rich ? THANKS : yes ? 0x4F : 0x141); WR32(THEN, rich ? LEAVE : SETUP); WR32(STEP, CLOSED); WR32(NEXT, SHOW); ours = 0; f_80022738(); }
        V0 = 0; return;
    }
    o11_801180f0_orig();
    if (was == CHOOSE && RD32(STEP) == CLOSED && RD32(NEXT) == SHOW) { ours = (s16)RD16(MENU + 92) == 2; if (ours) { WR32(SAYS, ASK); WR32(THEN, ORDER); } }
}
static u32 mine; static int real_(u32 id) { return id == INFO ? HINT : HIS; }
HOOK_FN(8002261c, menu_request_open) { u32 v; f_8002261c_orig(); v = V0; if (RD32(DATA) >= ASK && RD32(DATA) <= INFO) { mine = RD32(DATA); WR32(DATA, real_(mine)); } else if (v == 0 && mine && RD32(DATA) != (u32)real_(mine)) mine = 0; V0 = v; }       /* the game loads his line, and ours is written over it */
HOOK_FN(800229f4, menu_load_result) {
    u32 t, i; const char *s = mine == ASK ? "A bed for your cat?\nA basket and a food bowl\nfor 1500G." : mine == THANKS ? "Thank you. I will take\nthem to your house\nright away." : "A round basket with\na soft cushion, and a\nfood bowl for the house.";
    f_800229f4_orig(); t = RD32(TEXT);
    if (getenv("HMBTN_SHOP")) { char b[900]; int n = 0; if ((t >> 24) == 0x80) for (i = 0; i < 130 && n < 800; i++) { u32 c = RD16(t + i * 2); n += sprintf(b + n, "%x ", c); if (c == 0xFFFF) break; } b[n] = 0; rt_log("shop: message %x, ours %x, at %08x: %s\n", RD32(DATA), mine, t, b); }
    if (mine && RD32(DATA) == (u32)real_(mine) && (t >> 24) == 0x80) { for (i = 0; RD16(t + i * 2) >= 0xE00 && RD16(t + i * 2) < 0xFFD; i++) ; write_(t + i * 2, s); }
}
void catshop_test(void) { static int done, rich; const char *s = getenv("HMBTN_SHOP"); if (!rich++ && getenv("HMBTN_GOLD")) WR32(0x80071A5Cu, (u32)atoi(getenv("HMBTN_GOLD"))); if (s && !done && vblank_count > (u32)atoi(s)) { done = 1; A0 = getenv("HMBTN_SHOPNR") ? (u32)atoi(getenv("HMBTN_SHOPNR")) : 0x18; o11_80118a68(); } }      /* tests: he opens his shop at that blank */
