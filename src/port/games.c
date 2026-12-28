/* The games of the festivals for two: the swimming, the tomatoes, the hens, the dogs and the horses. Each game runs the
 * whole race for itself, and every step of it is made from the buttons of both: at each step both tell each other what
 * they hold down and go on when they know. What one presses counts a few steps later, in both games: as many steps as
 * the word needs on its way, none on one computer. So nobody has to wait for the other one. The dice begin alike, so the same race with the same end runs in both games;
 * only the view differs, everybody looks at himself.
 * A race begins when both stand at its beginning. Whoever goes away or is gone leaves the other one to race alone. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include "glr.h"
#include "link.h"
#define DICE (GP + 28)
#define PADS 0x8005E3A8u
#define SCENE RD32(GP + 296)
#define FRAME RD32(0x8005E3C0u)
#define SUBSTEP 0x80070CC4u
#define MG5_WON 0x8007AE70u
#define MG5_SLOT 0x8007AE74u
#define DAYS 0x8007AE78u
#define VILLAGERS 0x80076220u
enum { START = 0x800, TRIANGLE = 0x10, CIRCLE = 0x20, CROSS = 0x40, RIGHT = 0x2000, LEFT = 0x8000 };
typedef struct { u32 key, n, held, pressed, sum, at, wait; s32 kind; } word_t;      /* for step n, said at step at; wait: by how many ms I held up his step just then */
enum { G_HERE = 1, G_STEP, G_GONE, G_BEGIN, G_PING, G_PONG };
enum { AHEAD_MOST = 8, STEP_MS = 33 };
int games_theirs = -1;              /* the race that he has won and I have not (as the scenes count them: 0 horses, 1 hens, 2 tomatoes, 3 dogs, 4 swimming) */
int games_both;                     /* a dead heat: both have won */
int games_quiet;                    /* what he does makes no sound here */
static int game, on, racing, round_, over_, log_ = -1; static u32 key, n, his_here, his_gone, told_, visit;
static word_t queue[64], mine_[64]; static u32 my_pad[2], his_pad[2], sum, sums[64], said, waited, pong[16], npong, late, late_at; static int more;      /* mine_: what I have said for each step, said: the next one without a word of mine */
static void ho_leave(void);
static u8 first_[4096]; static u32 first_len, first_key;       /* how the first player's race begins */
static u8 *mem(u32 a) { return psx_ram + (a & 0x3FFFFF); }
static int say(void) { if (log_ < 0) log_ = getenv("HMBTN_LINKLOG") != 0; return log_; }
static void tell(int kind, u32 k, u32 held, u32 pressed) { word_t w; memset(&w, 0, sizeof w); w.kind = kind; w.key = k; w.n = n; w.held = held; w.pressed = pressed; w.sum = sum; link_post(L_GAME, &w, sizeof w); }
void games_hear(const u8 *p, u32 len) {        /* at once, not only at the next picture */
    word_t w; if (len < sizeof w) return; memcpy(&w, p, sizeof w);
    if (w.kind == G_BEGIN && len - sizeof w <= sizeof first_) { memcpy(first_, p + sizeof w, len - sizeof w); first_len = len - (u32)sizeof w; first_key = w.key; return; }
    if (w.kind == G_PING) { w.kind = G_PONG; link_later(L_GAME, &w, sizeof w); return; }
    if (w.kind == G_PONG) { if (npong < 16 && w.key == key) pong[npong++] = (u32)(SDL_GetPerformanceCounter() * 1000000 / SDL_GetPerformanceFrequency()) - w.held; return; }
    if (w.kind == G_HERE) his_here = w.key; else if (w.kind == G_GONE) his_gone = w.key; else if (w.kind == G_STEP) {
        queue[w.n % 64] = w;
        if (racing && w.key == key && w.at > 25 && w.wait > 6) { if (w.at - late_at > 30) late = 0; late_at = w.at; if (++late >= 3) { late = 0; more = 1; } }        /* he waits for me again and again: from now on I say it a step earlier */
    }
}
int games_racing(void) { return racing || (on && his_here == key); }
static int solo(const char *why) { if (on && say()) rt_log("game %d: alone from here (%s), step %u, blank %u\n", game, why, n, vblank_count); if (on) tell(G_GONE, key, 0, 0); on = racing = 0; return 0; }
static u32 key_of(int r) { return ((u32)RD16(0x80070CF0u) & 63) << 26 | ((u32)RD16(0x80070CF2u) & 3) << 24 | ((u32)RD16(0x80070CF4u) & 31) << 19 | (u32)game << 16 | (visit & 255) << 8 | (u32)(r & 255); }
/* another part of the game begins: is it one of the five */
void games_frame(void) {
    static u32 was; u32 s = SCENE; int g = s == 3 ? 1 : s == 4 ? 2 : s == 5 ? 3 : s == 11 ? 4 : s == 12 ? 5 : 0; extern int fest_pair(void);
    if (s == was) return;
    was = s; if (game == 1 && g != 1) ho_leave();
    if (game && !g) { if (on) tell(G_GONE, key, 0, 0); on = racing = game = 0; }
    if (!g || g == game) return;
    if (g == 2 && getenv("HMBTN_HEN")) { WR16(0x8007AE54u, atoi(getenv("HMBTN_HEN"))); WR32(0x8007AE58u, VILLAGERS); }      /* tests: a hen */
    games_theirs = -1; games_both = 0; game = g; on = link_role && fest_pair(); racing = round_ = over_ = 0; told_ = 0; visit = RD8(DAYS + 46); key = key_of(0);
    if (say()) rt_log("game %d: begins, %s, blank %u, race %d\n", g, on ? "both" : "alone", vblank_count, (s16)RD16(0x8007AD4Cu));
}
int games_on(int g) { return on && game == g; }
/* the gate before a race: 1 as soon as both are there */
static int both(void) {
    static u32 since;
    if (!on) return 1;
    if (told_ != key) { told_ = key; since = vblank_count; tell(G_HERE, key, 0, 0); }
    if (his_here == key) return 1;
    if (!link_up()) { solo("the link"); return 1; }
    if (his_gone >> 8 == key >> 8) { solo("he has gone"); return 1; }
    if (vblank_count - since > 40) fest_words(0);
    return 0;
}
static void say_step(u32 held, u32 pressed) {      /* my word for the next step that has none */
    word_t w; memset(&w, 0, sizeof w); w.kind = G_STEP; w.key = key; w.n = said; w.held = held; w.pressed = pressed; w.sum = sum; w.at = n; w.wait = waited; mine_[said++ % 64] = w; link_post(L_GAME, &w, sizeof w);
}
static u32 now_us(void) { return (u32)(SDL_GetPerformanceCounter() * 1000000 / SDL_GetPerformanceFrequency()); }
static int by_size(const void *a, const void *b) { u32 x = *(const u32 *)a, y = *(const u32 *)b; return x < y ? -1 : x > y; }
static int ahead(void) {            /* how many steps a word of mine is on its way: a tenth of a second to find out, nobody has moved yet */
    static int force = -2; word_t w; u32 t0 = now_us(), k = 0, way; npong = 0; if (force == -2) force = getenv("HMBTN_AHEAD") ? atoi(getenv("HMBTN_AHEAD")) : -1; if (force >= 0) return force;
    while (npong < 12 && now_us() - t0 < 500000) {
        if (k < 12 && now_us() - t0 >= k * 6000) { memset(&w, 0, sizeof w); w.kind = G_PING; w.key = key; w.held = now_us(); link_post(L_GAME, &w, sizeof w); k++; }
        if (!link_listen()) return 0;
        SDL_Delay(1);
    }
    if (!npong) return 2;
    k = npong > 5 ? 5 : npong; memmove(pong, pong + npong - k, k * sizeof *pong); npong = k; qsort(pong, npong, sizeof *pong, by_size); way = pong[npong - 1] / 2000;        /* the last ones: at the first he was not there yet */
     k = way <= 4 ? 0 : (way + 8 + STEP_MS - 1) / STEP_MS; if (k > AHEAD_MOST) k = AHEAD_MOST;
    if (say()) rt_log("game %d: there and back %u.%u to %u.%u ms, buttons %u steps ahead\n", game, pong[0] / 1000, pong[0] / 100 % 10, pong[npong - 1] / 1000, pong[npong - 1] / 100 % 10, k);
    return (int)k;
}
static void begin(void) {
    int k;
    if (!on) return;
    n = 0; sum = 0; racing = 1; over_ = 0; said = waited = late = late_at = 0; more = 0; for (k = ahead(); k > 0; k--) say_step(0, 0); { u32 h = key * 2654435761u; h ^= h >> 13; h *= 1274126177u; WR32(DICE, h ^ h >> 16); }
    if (say()) rt_log("game %d: both race, round %d, blank %u\n", game, round_, vblank_count);
}
static void end(void) { if (on && racing && say()) rt_log("game %d: the race is over, step %u, sum %08x, blank %u\n", game, n, sum, vblank_count); racing = 0; round_++; key = key_of(round_); }
static int bot_(void);
/* one step of the race: what both hold down */
static int step(void) {
    u32 pad = RD32(PADS), t0 = SDL_GetTicks(), k = 0; const word_t *w = &queue[n % 64];
    if (!racing) return 0;
    { static int q = -1; if (q < 0) q = getenv("HMBTN_GAMEQUIT") ? atoi(getenv("HMBTN_GAMEQUIT")) : 0; if (q && n == (u32)q) { rt_log("game %d: test: gone at step %u\n", game, n); fflush(0); exit(0); } }        /* tests: he shuts the game in the middle of the race */
    my_pad[0] = RD32(pad + 4); my_pad[1] = RD32(pad + 8); bot_(); sums[n % 64] = sum; say_step(my_pad[0], my_pad[1]); if (more) { more = 0; if (said - n <= AHEAD_MOST) { say_step(my_pad[0], 0); if (say()) rt_log("game %d: he waits for me, buttons %u steps ahead from step %u\n", game, said - n - 1, n); } }
    my_pad[0] = mine_[n % 64].held; my_pad[1] = mine_[n % 64].pressed; u64 tq = SDL_GetPerformanceCounter();
    while (!(w->kind == G_STEP && w->key == key && w->n == n)) {
        if (!link_listen()) return solo("the link");
        if (his_gone == key) return solo("he has gone");
        if (SDL_GetTicks() - t0 > 15000) return solo("no word");
        if (k++ > 20) SDL_Delay(1);
        if (SDL_GetTicks() - t0 > 60) SDL_PumpEvents();
    }
    { static int pl = -1; static u64 from, waited; if (pl < 0) pl = getenv("HMBTN_PINGLOG") != 0; if (pl) { u64 c = SDL_GetPerformanceCounter(); if (!n) { from = c; waited = 0; } waited += c - tq; if (n && n % 30 == 0) { rt_log("game %d: step %u, %.1f ms a step, %.1f of it waiting for him, blank %u\n", game, n, (c - from) * 1000.0 / 30 / SDL_GetPerformanceFrequency(), waited * 1000.0 / 30 / SDL_GetPerformanceFrequency(), vblank_count); from = c; waited = 0; } } }        /* tests */
    { static u32 last; u32 t = now_us(), took = t - last; last = t; waited = SDL_GetTicks() - t0; if (!n || took < 38000) waited = 0; }        /* a wait that still leaves the step in time holds up nobody */
    his_pad[0] = w->held; his_pad[1] = w->pressed;
    if (say() && w->sum != sums[w->at % 64]) { static u32 last; if (last != key) { last = key; rt_log("game %d: NOT THE SAME at step %u: mine %08x, his %08x\n", game, w->at, sums[w->at % 64], w->sum); } }
    n++; return 1;
}
/* the race begins with the first player's numbers in both games: a list of places and lengths */
typedef struct { u32 a, len; } part_t;
static void alike(const part_t *p, int np) {
    static u8 b[4096 + sizeof(word_t)]; u32 at = sizeof(word_t), t0 = SDL_GetTicks(); int i; word_t w; if (!racing) return;
    if (link_role == 1) { memset(&w, 0, sizeof w); w.kind = G_BEGIN; w.key = key; memcpy(b, &w, sizeof w); for (i = 0; i < np; i++) { memcpy(b + at, mem(p[i].a), p[i].len); at += p[i].len; } link_post(L_GAME, b, at); return; }
    while (first_key != key) { if (!link_listen()) { solo("the link"); return; } if (his_gone == key || SDL_GetTicks() - t0 > 15000) { solo("no beginning"); return; } SDL_Delay(1); if (SDL_GetTicks() - t0 > 60) SDL_PumpEvents(); }
    for (at = 0, i = 0; i < np && at + p[i].len <= first_len; i++) { if (say() && memcmp(mem(p[i].a), first_ + at, p[i].len)) rt_log("game %d: part %d was not the same\n", game, i); memcpy(mem(p[i].a), first_ + at, p[i].len); at += p[i].len; }
}
static void mix(u32 v) { sum = (sum ^ v) * 16777619u + 0x9E3779B9u; }
static int call(void (*fn)(void), u32 a, u32 b, u32 c) { cpu_t keep = cpu; int v; SP -= 32; A0 = a; A1 = b; A2 = c; fn(); v = (int)V0; cpu = keep; return v; }
static void pads(const u32 *p) { u32 pad = RD32(PADS); WR32(pad + 4, p[0]); WR32(pad + 8, p[1]); }
static void swap_(u32 a, u8 *b, u32 len) { u8 t[256], *m = mem(a); memcpy(t, m, len); memcpy(m, b, len); memcpy(b, t, len); }

/* ------------------------------------------------------------ player 2's clothes in these games: the same pictures with palettes of our own, which lie below the console's memory */
#define PALX 768
#define PALY 896
static u16 dye(u16 c, int h0, int h1, const u8 (*to)[3]) {       /* every colour between the two hues (in degrees) takes this one's shades, from dark to light */
    int r = (c & 31) * 255 / 31, g = (c >> 5 & 31) * 255 / 31, b = (c >> 10 & 31) * 255 / 31, hi = r > g ? r : g, lo = r < g ? r : g, h, i, j; float t; u16 o = c & 0x8000;
    if (b > hi) hi = b;
    if (b < lo) lo = b;
    if (hi - lo < 40 || hi - lo < hi * 0.42f) return c;
    h = hi == r ? 60 * (g - b) / (hi - lo) : hi == g ? 120 + 60 * (b - r) / (hi - lo) : 240 + 60 * (r - g) / (hi - lo); if (h < 0) h += 360;
    if (h0 <= h1 ? h < h0 || h > h1 : h < h0 && h > h1) return c;
    t = hi / 255.0f * 3; i = t >= 3 ? 2 : (int)t; t -= i;
    for (j = 0; j < 3; j++) o |= (u16)((int)((to[i][j] * (1 - t) + to[i + 1][j] * t) * 31 / 255 + 0.5f) << j * 5);
    return o ? o : 0x0421;
}
static const u8 GREEN[4][3] = { {8,20,10},{22,66,34},{48,120,58},{120,186,96} }, RED[4][3] = { {20,4,6},{110,16,20},{206,38,34},{255,96,74} };
enum { SWIMMER, CAP, DRESS };       /* his trunks and cap at once; only the cap's blue; only the overalls' */
static u16 look(u16 c, int part) { u16 o = part == SWIMMER ? dye(c, 335, 14, GREEN) : c; if (o == c) o = dye(c, 190, 260, part == DRESS ? GREEN : RED); return o; }       /* he has a red cap, and green on where the first player has red trunks or blue overalls */
static int palette(int x, int y, int len, int part) {      /* the dyed copy of this one (16 or 256 colours): its line down there */
    static struct { int x, y, len, part; u16 was[256]; } have[128]; static int used; int i, k; const u16 *p = vram + y * 1024 + x; u16 *to;
    for (i = 0; i < used; i++) if (have[i].x == x && have[i].y == y && have[i].len == len && have[i].part == part) break;
    if (i == used) { if (used < 128) used++; else i = 0; have[i].x = x; have[i].y = y; have[i].len = len; have[i].part = part; have[i].was[0] = (u16)~p[0]; }
    if (memcmp(have[i].was, p, (size_t)len * 2)) { to = vram + (PALY + i) * 1024 + PALX; memcpy(have[i].was, p, (size_t)len * 2); for (k = 0; k < len; k++) to[k] = look(p[k], part); glr_own(PALX, PALY + i, len, 1); }
    return PALY + i;
}
static u32 paper(void) { return (u32)call(f_80011f5c, 0, 0, 0); }       /* where the next picture is written */
static void dye_at(u32 a, u32 depth, int part) { u32 q = RD16(a); if (depth < 2 && !(q & 0x8000)) WR16(a, (u16)(0x8000u | (u32)((palette((int)(q & 63) * 16, (int)(q >> 6) & 511, depth ? 256 : 16, part) - 512) << 6) | PALX / 16)); }
static int waist(u32 a) {           /* where the cap's blue is over and the overalls' has not begun: the line of the picture, 0: nowhere */
    int page = RD16(a + 22), tx = (page & 15) * 64, ty = (page >> 4 & 1) * 256, q = RD16(a + 14), u0 = RD8(a + 12), u1 = RD8(a + 20), v0 = RD8(a + 13), v1 = RD8(a + 29), u, v, n[256], top = -1, best = 0, bestn = 0, from = -1; const u16 *pal = vram + (q >> 6 & 511) * 1024 + (q & 63) * 16;
    if ((page >> 7 & 3) != 1 || v1 - v0 < 16) return 0;
    if (u0 > u1) { u = u0; u0 = u1; u1 = u; }
    for (v = v0; v < v1; v++) { n[v] = 0; for (u = u0; u < u1; u++) { u16 c = vram[(ty + v) * 1024 + tx + u / 2]; c = pal[c >> (u & 1) * 8 & 255]; if (dye(c, 190, 260, RED) != c) n[v]++; } if (n[v] > 2 && top < 0) top = v; }
    if (top < 0) return 0;
    for (v = top; v <= v1; v++) { if (v < v1 && n[v] <= 2) { if (from < 0) from = v; } else { if (from >= 0 && v < v1 && v - from > bestn) { bestn = v - from; best = from + bestn / 2; } from = -1; } }        /* the longest stretch without blue between two with it: his face */
    if (!bestn) { int m = 999; for (v = v0 + (v1 - v0) * 3 / 10; v < v0 + (v1 - v0) * 6 / 10; v++) if (n[v] < m) { m = n[v]; best = v; } }
    return best > v0 && best < v1 ? best : 0;
}
static void two_parts(u32 a) {      /* his picture becomes two, one above the other */
    int v = waist(a), v0 = RD8(a + 13), v1 = RD8(a + 29), k, y; u32 b, tag; if (!v) { dye_at(a + 14, RD16(a + 22) >> 7 & 3, CAP); return; }
    b = paper(); memcpy(mem(b), mem(a), 40); tag = RD32(a); WR32(b, tag); WR32(a, (tag & 0xFF000000u) | (b & 0xFFFFFFu)); call(f_80011fd8, b + 40, 0, 0);
    for (k = 0; k < 2; k++) { y = (s16)RD16(a + 10 + (u32)k * 8) + ((s16)RD16(a + 26 + (u32)k * 8) - (s16)RD16(a + 10 + (u32)k * 8)) * (v - v0) / (v1 - v0); WR16(a + 26 + (u32)k * 8, y); WR8(a + 29 + (u32)k * 8, v); WR16(b + 10 + (u32)k * 8, y); WR8(b + 13 + (u32)k * 8, v); }
    dye_at(a + 14, 1, CAP); dye_at(b + 14, 1, DRESS);
}
static void dress(u32 from, int whole) {       /* the pictures that have just been drawn */
    u32 a = from, end_ = paper();
    while (a < end_ && end_ - a < 0x4000) {
        u32 len = RD8(a + 3), c = RD8(a + 7);
        if ((c & 0xFC) == 0x2C && len == 9) { if (whole) two_parts(a); else dye_at(a + 14, RD16(a + 22) >> 7 & 3, SWIMMER); a += 40; }
        else if ((c & 0xFC) == 0x64 && len == 4) { if (!whole) dye_at(a + 14, RD16(a + 24) >> 7 & 3, SWIMMER); a += 20; }
        else if (c == 0xE1) a += 12; else break;
    }
}

/* ------------------------------------------------------------ the swimming: a seventh lane beside the other six */
#define SW 0x800BFE44u
#define SW_ME (SW + 16)
#define SW_X(i) ((s16)RD16(SW_ME + (u32)(i) * 120 + 16))
#define SW_ST(i) ((s16)RD16(SW_ME + (u32)(i) * 120 + 2))
enum { SW_LANE = -1756, SW_FIRST = 164, SW_GOAL = 3680, SW_DONE = 8 };
#define SW_VIEW 0x800A03A4u         /* what the camera looks at: x, y, z */
#define SPLASH 0x800BCD21u
#define SPLASH_AT 0x800BCD48u
void o25_800b82b4_orig(void); void o25_800b860c_orig(void); void o25_800b8728_orig(void); void o25_800b9208_orig(void); void o25_800b941c_orig(void); void o25_800b9b28_orig(void); void o25_800b8478_orig(void); void o25_800b83a0_orig(void); void o25_800b81f4_orig(void); void o25_800ba9f4_orig(void); void o25_800b9d4c_orig(void);
void o25_800b8848(void); void o25_800b8df4(void); void o25_800b9b28(void); void o25_800b9b00(void); void o25_800b93e4(void); void o25_800bb970(void);
static struct { u8 r[120]; s16 idle, hint, voice; } he;        /* the other swimmer */
static int he_draws;
static void sw_change(void) {       /* he takes the first place for a moment, or gives it back */
    s16 t; swap_(SW_ME, he.r, 120);
    t = (s16)RD16(SW + 14); WR16(SW + 14, he.idle); he.idle = t; t = (s16)RD16(SW + 1228); WR16(SW + 1228, he.hint); he.hint = t; t = (s16)RD16(SW + 1226); WR16(SW + 1226, he.voice); he.voice = t;
}
static void sw_place(int start) {   /* the first player where the game puts him, the second one beside */
    int i = link_role == 2; s16 z;
    memcpy(he.r, mem(SW_ME), 120); he.idle = 0; he.hint = 0; he.voice = -1;
    z = start ? SW_FIRST : SW_LANE; WR16(SW_ME + 20, i ? z : SW_FIRST); z = i ? SW_FIRST : z; memcpy(he.r + 20, &z, 2);
    if (start) { s16 x = -1850; if (i) WR16(SW_ME + 16, x); else memcpy(he.r + 16, &x, 2); }        /* on the sand: where there is room */
}
/* tests: somebody who swims well (1), badly (2), or never rests (3) */
static int bot(void) { static int b = -1; if (b < 0) b = getenv("HMBTN_BOT") ? atoi(getenv("HMBTN_BOT")) : 0; return b; }
static u32 to_bot(void), do_bot(void), ho_bot(void);
static int bot_(void) {
    static int rest; static u32 last; if (!bot()) return -1;
    my_pad[0] = 0; my_pad[1] &= START; last++;
    if (game == 5 && bot() == 3) { if (last & 1) my_pad[0] = CROSS, my_pad[1] |= CROSS; }        /* until he has no strength left */
    else if (game == 5) { s32 p = (s32)RD32(SW_ME + 12); if (p < (bot() == 1 ? 60000 : 90000)) rest = 1; else if (p > (bot() == 1 ? 90000 : 190000)) rest = 0; if (rest) my_pad[0] = TRIANGLE; else if (last & 1) my_pad[0] = CROSS, my_pad[1] |= CROSS; }
    if (game == 3) my_pad[1] |= to_bot();
    if (game == 4) { my_pad[0] = do_bot(); }
    if (game == 1) my_pad[1] |= ho_bot();
    if (game == 2 && (bot() == 2 ? last % 170 == 100 : last % 110 == 0)) my_pad[1] |= CROSS;
    return 0;
}
/* the view waits where the first player will be: the second one's waits at his own place and lane, else it jumps over to him when they start */
OVL_HOOK(25, 800b8478, mg5_racers_init_start) { o25_800b8478_orig(); if (games_on(5)) { sw_place(1); if (link_role == 2) WR16(SW_VIEW, SW_X(0)); } }
OVL_HOOK(25, 800b83a0, mg5_racers_init_race) { o25_800b83a0_orig(); if (games_on(5)) sw_place(0); }
OVL_HOOK(25, 800ba9f4, mg5_step_start_race) { o25_800ba9f4_orig(); if (games_on(5) && link_role == 2 && RD16(SW + 2) == 6) WR16(SW_VIEW + 4, RD16(SW_ME + 20)); }
OVL_HOOK(25, 800b860c, mg5_intro_timer) {
    if (games_on(5) && !(s16)RD16(SW + 1228) && !both()) { o25_800b93e4(); return; }
    o25_800b860c_orig();
    if (games_on(5) && RD16(SW) == 2) begin();
}
OVL_HOOK(25, 800b8728, mg5_race_frame) {
    if (!racing && bot()) { game = 5; bot_(); pads(my_pad); }
    if (games_on(5) && step()) {
        int stops = ((my_pad[1] | his_pad[1]) & START) != 0; u8 flag; u8 at_[8];
        if ((RD32(SW + 4) == 1) == stops && !over_) {        /* it runs: his part first, without a sound */
            flag = RD8(SPLASH); memcpy(at_, mem(SPLASH_AT), 8); sw_change(); pads(his_pad); games_quiet = 1;
            call(o25_800b8848, 0, 0, 0); { s16 t = (s16)RD16(SW_ME + 4); if (t > 0) WR16(SW_ME + 4, t - 1); } call(o25_800b8df4, SW_ME, 0, 0);
            games_quiet = 0; sw_change(); if (flag) { WR8(SPLASH, flag); memcpy(mem(SPLASH_AT), at_, 8); }        /* a fish jumps behind him who has no strength left: behind him too, when none is in the air */
        }
        pads(my_pad); { u32 p = RD32(PADS); WR32(p + 8, (my_pad[1] & ~(u32)START) | (stops ? START : 0)); }
    }
    o25_800b8728_orig();
    if (games_on(5) && racing) { s16 x; int i; memcpy(&x, he.r + 16, 2); sum = 0; if (over_) return; mix((u32)(link_role == 1 ? SW_X(0) : x)); mix((u32)(link_role == 1 ? x : SW_X(0))); for (i = 1; i < 6; i++) mix((u32)SW_X(i)); mix(RD32(DICE)); }
}
static void sw_arrive(void) {       /* he touches the buoys */
    s16 x, st; memcpy(&x, he.r + 16, 2); memcpy(&st, he.r + 2, 2); if (st == SW_DONE || x < SW_GOAL) return;
    sw_change(); call(o25_800b9b00, SW_ME, SW_DONE, 30); sw_change();
    if (RD32(SW + 8)) return;
    WR32(SW + 8, 1); WR16(SW + 1224, call(f_8001fabc, 0x39, 0, 0)); call(o25_800b9b00, SW + 736 + 120, 12, 30);
    WR32(MG5_WON, 0); WR16(MG5_SLOT, 6); games_theirs = 4; if (say()) rt_log("game 5: he has won, step %u, blank %u\n", n, vblank_count);
}
OVL_HOOK(25, 800b9208, mg5_check_finish) {
    int first; u32 was; s16 st;
    if (!games_on(5) || over_) { o25_800b9208_orig(); if (games_on(5) && RD32(SUBSTEP) != 2) end(); return; }
    first = link_role == 1 && SW_X(0) >= SW_GOAL && SW_ST(0) != SW_DONE;        /* both at once: the first player's hand is there first */
    was = RD32(SW + 8); if (!first) sw_arrive();
    o25_800b9208_orig(); if (first) sw_arrive();
    if (!was && RD32(SW + 8) && say()) rt_log("game 5: the first one is there: won %d, lane %d, step %u, blank %u\n", RD32(MG5_WON), (s16)RD16(MG5_SLOT), n, vblank_count);
    { s16 x; memcpy(&x, he.r + 16, 2); if (!was && x >= SW_GOAL && (s16)RD16(SW_ME + 16) >= SW_GOAL) { games_both = 1; games_theirs = -1; WR32(MG5_WON, 1); if (say()) rt_log("game 5: both at once, step %u\n", n); } }
    memcpy(&st, he.r + 2, 2);
    if (RD32(SUBSTEP) != 2) { if (st != SW_DONE) WR32(SUBSTEP, 2); else end(); }        /* all have to be there, he too */
}
OVL_HOOK(25, 800b941c, mg5_draw_racers) {
    o25_800b941c_orig();
    if (games_on(5) && !over_ && (he.r[44] | he.r[45] | he.r[46])) { swap_(SW_ME, he.r, 120); he_draws = 1; call(o25_800b9b28, SW_ME, 0, 0); he_draws = 0; swap_(SW_ME, he.r, 120); }
}
/* the face over a swimmer says how much strength he has left; the game draws it over the first place only */
OVL_HOOK(25, 800b9d4c, mg5_draw_rank) {
    o25_800b9d4c_orig();
    if (games_on(5) && !over_ && (he.r[44] | he.r[45] | he.r[46])) { swap_(SW_ME, he.r, 120); call(o25_800b9d4c_orig, 0, 0, 0); swap_(SW_ME, he.r, 120); }
}
OVL_HOOK(25, 800b9b28, mg5_racer_draw_anim) {
    u32 from = paper(); int second = A0 == SW_ME && link_role && (link_role == 2) != he_draws;
    o25_800b9b28_orig(); if (second) dress(from, 0);
}

/* ------------------------------------------------------------ the tomatoes: both are in the same team; the second player has the barrel of the one who is not the captain */
#define TO 0x800C0448u
#define TO_REC(i) (TO + 16 + (u32)(i) * 264)
#define TO_SPRITE(i) (TO + 1668 + (u32)(i) * 48)
#define TO_SAY RD32(TO + 12)
#define TO_SHOWN (TO + 2440)
enum { REC_IDLE = 2, REC_ENGAGED = 6 };
void o21_800b836c_orig(void); void o21_800b8a24_orig(void); void o21_800b8b3c_orig(void); void o21_800b990c_orig(void); void o21_800b9a20_orig(void); void o21_800b9ca4_orig(void); void o21_800ba670_orig(void); void o21_800bae20_orig(void); void o21_800b96b0_orig(void);
void o21_800bad18(void); void o21_800b98cc(void); void o21_800baeec(void); void o21_800ba4c0(void);
static int to_his = 1;              /* which barrel is the second player's */
static int to_mine(void) { return link_role == 2 ? to_his : 0; }
static int ended(u32 rec) { return (RD16(RD32(rec + 0x20) + 2) & 0x100) != 0; }
OVL_HOOK(21, 800b836c, mg3_records_setup) {
    u32 r, his, own = TO_SPRITE(3); o21_800b836c_orig(); if (!games_on(3)) return;
    to_his = RD16(TO_REC(1)) == RD16(0x8007AE60u) ? 2 : 1; r = TO_REC(to_his); his = RD32(r + 0x20);
    if (his != own && (RD32(his + 20) != RD32(own + 20) || RD16(his + 16) != RD16(own + 16) || RD16(his + 12) != RD16(own + 12))) memcpy(mem(his), mem(own), 48);        /* he looks like me; dress() does the rest */
    WR16(r + 0x14, RD16(TO_REC(0) + 0x14));
}
OVL_HOOK(21, 800b8a24, mg3_state_start_message) { if (games_on(3) && !both()) { call(o21_800ba4c0, 0, 0, 0); return; } o21_800b8a24_orig(); }
static void to_begin(void) {
    part_t p[32]; int i, j, k = 0; p[k].a = TO + 4; p[k++].len = 6; begin();
    for (i = 0; i < 6; i++) { p[k].a = TO_REC(i); p[k++].len = 0x20; for (j = 0; j < 2; j++) { p[k].a = TO_REC(i) + 0x24 + (u32)j * 76; p[k++].len = 28; } }
    for (i = 3; i < 16 && k < 32; i++) { p[k].a = TO_SPRITE(i); p[k++].len = 8; }
    alike(p, k);
}
static void to_act(u32 r, u32 pressed) {      /* the second player's buttons, as the game does it for the first one */
    int aim = (s16)RD16(r + 0x1C); if (RD32(r + 4) != 1) return;
    if (pressed == LEFT) aim--; else if (pressed == RIGHT) aim++;
    else if (pressed == TRIANGLE) { if (ended(r)) WR16(r + 8, REC_ENGAGED); }
    else if (pressed == CROSS && ended(r)) { if ((s16)RD16(r + 8) != REC_IDLE) WR16(r + 8, REC_IDLE); else call(o21_800b98cc, r, 0, 0); }
    WR16(r + 0x1C, aim < 3 ? 5 : aim > 5 ? 3 : aim);
}
static u32 to_bot(void) {            /* tests: ducks when one comes, else throws at somebody who is still there */
    static u32 c; u32 r = TO_REC(games_on(3) ? to_mine() : 0), g; int i, j, near_ = 0, st = (s16)RD16(r + 8), aim = (s16)RD16(r + 0x1C); c++;
    if (bot() == 2) return c % 40 ? 0 : CROSS;
    for (i = 3; i < 6; i++) for (j = 0; j < 2; j++) { g = TO_REC(i) + 0x24 + (u32)j * 76; if (RD32(g) == 1) { int dx = (s16)RD16(g + 12) - (s16)RD16(r + 10), dz = (s16)RD16(g + 16) - (s16)RD16(r + 14); if (dx * dx + dz * dz < 620 * 620) near_ = 1; } }
    if (near_) return st == REC_ENGAGED ? 0 : TRIANGLE;
    if (c & 1) return 0;
    if (st == REC_ENGAGED) return CROSS;
    return aim < 3 || aim > 5 || RD32(TO_REC(aim) + 4) != 1 ? RIGHT : CROSS;
}
OVL_HOOK(21, 800b8b3c, mg3_play_frame) {
    int i, was = games_on(3); if (!racing && bot()) { game = 3; bot_(); pads(my_pad); }
    if (was && !racing && (s16)RD16(TO + 8) == (s16)RD16(TO + 1612) * 30) to_begin();
    if (games_on(3) && racing && step()) {
        const u32 *a = link_role == 1 ? my_pad : his_pad, *b = link_role == 1 ? his_pad : my_pad; u32 p[2], pause = (a[1] | b[1]) & START, r = TO_REC(to_his); int stops = (RD32(TO + 4) == 1) != (pause != 0);
        p[0] = a[0]; p[1] = pause ? START : a[1];
        if (!stops && !pause) to_act(r, b[1]);
        if (!stops && RD32(TO_REC(to_mine()) + 4) != 1 && !RD16(TO_SHOWN) && (my_pad[1] & (TRIANGLE | CROSS | LEFT | RIGHT))) { call(f_8001fabc, 2, 0, 0); WR32(TO + 12, 0x800BCA78u); WR16(TO_SHOWN, 1); }
        if (RD32(TO_REC(0) + 4) != 1) p[1] &= START;
        pads(p);
    }
    o21_800b8b3c_orig();
    if (games_on(3) && racing) { sum = 0; mix(RD16(TO + 8)); mix(RD32(DICE)); for (i = 0; i < 6; i++) { mix(RD16(TO_REC(i) + 8)); mix(RD32(TO_REC(i) + 4)); mix(RD16(TO_REC(i) + 0x1C)); mix(RD16(TO_REC(i) + 0x24 + 12)); } if (RD16(TO) != 7) { if (say()) rt_log("game 3: in play %d%d%d %d%d%d\n", RD32(TO_REC(0) + 4), RD32(TO_REC(1) + 4), RD32(TO_REC(2) + 4), RD32(TO_REC(3) + 4), RD32(TO_REC(4) + 4), RD32(TO_REC(5) + 4)); end(); } }
}
OVL_HOOK(21, 800b990c, mg3_check_target_hits) {      /* "you're out of the game" is for him who is */
    u32 first = RD32(TO_REC(0) + 4), his = RD32(TO_REC(to_his) + 4), text = TO_SAY; int shown = (s16)RD16(TO_SHOWN);
    o21_800b990c_orig(); if (!games_on(3) || link_role != 2) return;
    if (first == 1 && RD32(TO_REC(0) + 4) != 1) { WR32(TO + 12, text); WR16(TO_SHOWN, shown); }
    if (his == 1 && RD32(TO_REC(to_his) + 4) != 1) { WR32(TO + 12, 0x800BCAD8u); WR16(TO_SHOWN, 1); }
}
OVL_HOOK(21, 800b9a20, mg3_pick_record_lanes) {
    u32 r = TO_REC(to_his); int aim = (s16)RD16(r + 0x1C), i, t = (s16)RD16(TO + 8) / 5; o21_800b9a20_orig(); if (!games_on(3)) return;
    WR16(r + 0x1C, aim); if (RD32(r + 4) == 1) for (i = 3; i < 6; i++) if (!RD16(TO_REC(i) + 0x1C) && ((t + i) & 1)) WR16(TO_REC(i) + 0x1C, to_his);        /* they throw at both of us */
}
OVL_HOOK(21, 800b9ca4, mg3_update_record_states) {
    u32 r = TO_REC(to_his); int st = (s16)RD16(r + 8); u32 rdy = RD32(r + 0x18); o21_800b9ca4_orig(); if (games_on(3)) { WR16(r + 8, st); WR32(r + 0x18, rdy); }
}
OVL_HOOK(21, 800ba670, mg3_draw_selection_marker) { if (games_on(3)) call(o21_800baeec, RD16(TO_REC(to_mine()) + 0x1C), 0, 0); else o21_800ba670_orig(); }
OVL_HOOK(21, 800bae20, mg3_record_update_sprite) { u32 from = paper(); int his = A0 == TO_REC(to_his) && link_role && RD32(RD32(A0 + 0x20) + 20) == RD32(TO_SPRITE(3) + 20); o21_800bae20_orig(); if (his) dress(from, 1); }
OVL_HOOK(21, 800b96b0, mg3_pick_next_course) { if (games_on(3)) { u32 h = key * 2654435761u; WR32(DICE, h ^ h >> 15); } o21_800b96b0_orig(); }

/* ------------------------------------------------------------ the hens: it is the hen of the farm, so both stand behind her and each of them may send her forward */
#define HE 0x800BF4C0u
#define HE_ME (HE + 160)            /* the first player, who calls */
enum { HE_WAITS = 2, HE_X = 330 };
void o19_800b82b8_orig(void); void o19_800b8908_orig(void); void o19_800b89c8_orig(void); void o19_800bab4c_orig(void); void o19_800ba25c(void);
static int he_called;               /* who has called: 1 the first, 2 the second player */
static int he_state0;               /* the state in which he may call */
OVL_HOOK(19, 800b82b8, mg2_reset_state) { if (games_on(2)) { u32 h = key * 2654435761u; WR32(DICE, h ^ h >> 15); } o19_800b82b8_orig(); }        /* the same hens on the board */
OVL_HOOK(19, 800b8908, mg2_state_wait_timer) { if (games_on(2) && !both()) { extern void o19_800ba770(void); call(o19_800ba770, 0, 0, 0); return; } o19_800b8908_orig(); he_state0 = RD16(HE_ME + 2); }
OVL_HOOK(19, 800b89c8, mg2_play_frame) {
    int before, i; if (!racing && bot() && !on) { game = 2; bot_(); pads(my_pad); }
    if (games_on(2) && !racing && his_here == key) { part_t p[4] = { { HE, 6 }, { HE + 10, 6 }, { HE + 16, 24 }, { HE + 88, 24 } }; begin(); alike(p, 4); if (racing) { WR16(HE + 10, 0); he_called = 0; } }
    before = RD16(HE_ME + 2);
    if (games_on(2) && racing && step()) {
        const u32 *a = link_role == 1 ? my_pad : his_pad, *b = link_role == 1 ? his_pad : my_pad; u32 p[2]; p[0] = a[0] | b[0]; p[1] = ((a[1] | b[1]) & (START | CROSS)); pads(p);
        if (before == he_state0 && !(p[1] & START) && RD32(HE) != 1 && p[1] & CROSS) he_called = (a[1] & CROSS ? 1 : 0) | (b[1] & CROSS ? 2 : 0);
    }
    o19_800b89c8_orig();
    if (games_on(2) && racing) {
        sum = 0; mix(RD32(DICE)); mix(RD16(HE + 10)); for (i = 0; i < 24; i += 4) { mix(RD32(HE + 16 + (u32)i)); mix(RD32(HE + 88 + (u32)i)); }
        if ((s32)call(o19_800ba25c, 0, 0, 0) != -1) end();
    }
}
OVL_HOOK(19, 800bab4c, mg2_draw_object) {     /* the second player beside the first one */
    static u8 his[64]; static u32 bank; u32 a = A0, from, at, st = RD16(a + 2); int mine; cpu_t keep;
    if (a != HE_ME || !games_on(2)) { o19_800bab4c_orig(); return; }
    mine = st != he_state0 && racing && RD32(RD32(PADS)) + 1 && he_called;
    if (mine && !(he_called & 1)) WR16(a + 2, he_state0);
    o19_800bab4c_orig(); WR16(a + 2, st);
    keep = cpu; SP -= 96; at = SP + 24; if (bank != visit + 1) { bank = visit + 1; memcpy(his, mem(a), 64); }
    memcpy(mem(at), mem(a), 16); memcpy(mem(at + 16), his + 16, 48); if (mine && !(he_called & 2)) WR16(at + 2, he_state0);
    WR16(at + 8, (s16)RD16(at + 8) + HE_X); from = paper(); A0 = at; o19_800bab4c_orig(); dress(from, 1); memcpy(his, mem(at), 64); cpu = keep;
}

/* ------------------------------------------------------------ the dogs: each runs with a dog like the farm's own; the second player has the lane beside the first one's */
#define DOGS 0x800BF87Cu
#define DO_DOG(i) (DOGS + 0x24 + (u32)(i) * 80)
#define DO_MAN(i) (DOGS + 0x204 + (u32)(i) * 68)
#define DO_TEXT 0x800BB860u
#define DO_TEXTS 0x800BBA14u
#define DO_WON 0x8007AE68u
#define DO_NAMES (DOGS + 0x16)
enum { DO_1 = 2, DO_2 = 3, DO_GOAL = 2048 * 4096, DO_END = (2048 + 55) * 4096 };
void o23_800b81ac_orig(void); void o23_800b8354_orig(void); void o23_800b8644_orig(void); void o23_800b8754_orig(void); void o23_800b87f8_orig(void); void o23_800b8b94_orig(void); void o23_800b8fa4_orig(void); void o23_800b9310_orig(void); void o23_800baa60_orig(void);
void o23_800b9310(void); void o23_800ba610(void);
static int do_lane(void) { return link_role == 2 && games_on(4) ? DO_2 : DO_1; }
static u32 do_bot(void) {           /* tests: he walks before the dog and waits for it */
    int m = do_lane(); int d = (s32)RD32(DO_DOG(m) + 20) / 4096, x = (s32)RD32(DO_MAN(m) + 12) / 4096, reach = (s16)RD16(DO_DOG(m) + 10); (void)reach;
    return x - d < (bot() == 2 ? 80 : 120) ? LEFT | CIRCLE : x - d > 60 ? RIGHT : 0;
}
OVL_HOOK(23, 800b81ac, mg4_init_state) { if (games_on(4)) { u32 h = key * 2654435761u; WR32(DICE, h ^ h >> 15); } o23_800b81ac_orig(); }        /* the same names */
OVL_HOOK(23, 800b8354, mg4_init_players) {
    o23_800b8354_orig(); if (!games_on(4)) return;
    if (getenv("HMBTN_HEN")) { WR16(DO_DOG(DO_1) + 10, 206); WR16(DO_DOG(DO_1) + 12, 255); WR16(DO_DOG(DO_1) + 14, 255); WR32(DO_DOG(DO_1) + 16, 4 * 383 * 16); }        /* tests: a good dog */
    memcpy(mem(DO_DOG(DO_2) + 10), mem(DO_DOG(DO_1) + 10), 10);       /* the same training */
}
OVL_HOOK(23, 800b8644, mg4_state_show_results) {      /* among the others he is called by his name */
    if (games_on(4)) {
        u32 i, id, at; const u16 *nm = link_role == 1 ? other.name : (const u16 *)mem(0x80071A00u); int used; for (id = 0; id < 10; id++) { for (used = 0, i = 0; i < 6; i++) if ((int)i != DO_2 && RD16(DO_NAMES + i * 2) == id) used = 1; if (!used) break; }
        WR16(DO_NAMES + DO_2 * 2, id); at = DO_TEXT + RD32(DO_TEXTS + id * 4); for (i = 0; i < 8 && nm[i] < 0xFFE; i++) WR16(at + i * 2, nm[i]); WR16(at + i * 2, 0xFFFF);
    }
    o23_800b8644_orig();
}
OVL_HOOK(23, 800b8754, mg4_state_result_wait) { if (games_on(4) && !both()) { call(o23_800b9310, 0, 0, 0); return; } o23_800b8754_orig(); }
static void do_swap(void) {         /* he has gone: I go on alone where I am, in the lane that the game takes for mine */
    u8 b[80]; u32 a = DO_DOG(DO_1), c = DO_DOG(DO_2); memcpy(b, mem(a + 2), 22); memcpy(mem(a + 2), mem(c + 2), 22); memcpy(mem(c + 2), b, 22);
    a = DO_MAN(DO_1); c = DO_MAN(DO_2); memcpy(b, mem(a + 2), 14); memcpy(mem(a + 2), mem(c + 2), 14); memcpy(mem(c + 2), b, 14);
}
static int do_two;                  /* the second player is in his lane */
OVL_HOOK(23, 800b87f8, mg4_play_frame) {
    int i, was = RD32(DOGS + 8); if (!on && bot()) { game = 4; bot_(); pads(my_pad); }
    if (games_on(4) && !racing && !RD16(DOGS + 0x14) && !RD32(DOGS + 12)) {
        part_t p[14]; int k = 0; for (i = 0; i < 6; i++) { p[k].a = DO_DOG(i); p[k++].len = 28; p[k].a = DO_MAN(i); p[k++].len = 16; } p[k].a = DO_NAMES; p[k++].len = 12; begin(); alike(p, k); do_two = racing;
    }
    if (games_on(4) && racing && step()) { const u32 *a = link_role == 1 ? my_pad : his_pad; u32 p[2]; p[0] = a[0]; p[1] = (my_pad[1] | his_pad[1]) & START; pads(p); }
    if (do_two && !games_on(4)) { do_two = 0; if (link_role == 2) do_swap(); i = (s32)RD32(DO_DOG(DO_2) + 20) >= DO_GOAL ? 3 : 1; WR16(DO_MAN(DO_2) + 2, i); }
    o23_800b87f8_orig();
    if (!games_on(4) || !racing) return;
    if (!was && RD32(DOGS + 8)) {      /* the first one is there */
        int a = (s32)RD32(DO_DOG(DO_1) + 20) >= DO_GOAL, b = (s32)RD32(DO_DOG(DO_2) + 20) >= DO_GOAL, r = 0; for (i = 0; i < DO_1; i++) if ((s32)RD32(DO_DOG(i) + 20) >= DO_GOAL) r = 1;
        if (!r && (a || b)) { int me = link_role == 1 ? a : b; WR32(DO_WON, me); if (!me) games_theirs = 3; games_both = a && b; }
        if (say()) rt_log("game 4: the first dog is there: %d %d other %d, won %d, step %u, blank %u\n", a, b, r, RD32(DO_WON), n, vblank_count);
    }
    sum = 0; mix(RD32(DICE)); mix(RD16(DOGS + 0x14)); for (i = 0; i < 6; i++) { mix(RD32(DO_DOG(i) + 20)); mix(RD32(DO_DOG(i) + 24)); mix(RD32(DO_MAN(i) + 12)); }
    if (RD32(DOGS + 12)) end();
}
OVL_HOOK(23, 800b8b94, mg4_read_input) {
    o23_800b8b94_orig(); if (!games_on(4) || !racing) return;
    { u32 b = link_role == 1 ? his_pad[0] : my_pad[0], m = DO_MAN(DO_2); int st = b & CIRCLE ? 3 : 2, d = 2; if (b & LEFT) d = 2; else if (b & RIGHT) d = 6; else { if (st == 2) st = 1; d = (s16)RD16(m + 6); }
      WR16(m, DO_1); WR16(m + 4, st); WR16(m + 6, d); WR16(m + 8, 0); call(o23_800ba610, m, 0, 0); WR16(m, DO_2); WR16(m + 2, 2); }       /* 2: nobody else leads him */
}
OVL_HOOK(23, 800b8fa4, mg4_players_think) { o23_800b8fa4_orig(); if (games_on(4) && racing && RD32(DO_DOG(DO_1) + 20) == DO_END && RD32(DO_DOG(DO_2) + 20) != DO_END) WR32(DO_DOG(DO_1) + 20, DO_END - 1); }        /* both have to be there */
OVL_HOOK(23, 800b9310, mg4_draw_frame) {
    if (do_lane() == DO_2) { s32 x = (s32)RD32(DO_MAN(DO_2) + 12); if (x < 0x40000) x = 0x40000; if (x > DO_GOAL) x = DO_GOAL; WR32(DOGS + 16, x); }
    o23_800b9310_orig();
}
OVL_HOOK(23, 800baa60, mg4_record_draw) {
    u32 m = A0, from, a = DO_MAN(DO_1) + 16, b = DO_MAN(DO_2) + 16; int c; if (m != DO_MAN(DO_2) || !games_on(4)) { o23_800baa60_orig(); return; }
    if (RD32(b + 20) != RD32(a + 20) || RD16(b + 16) != RD16(a + 16) || RD16(b + 12) != RD16(a + 12)) memcpy(mem(b), mem(a), 48);
    c = RD16(m + 64); WR16(m + 64, RD16(DO_MAN(DO_1) + 64)); from = paper(); o23_800baa60_orig(); dress(from, 1); WR16(m + 64, c);
}

/* ------------------------------------------------------------ the horses: in the race for one's own horse both ride one like the farm's, side by side. The other races are only watched */
#define HO 0x800BD848u
#define HO_E(i) (HO + 40 + (u32)(i) * 80)
#define HO_ORDER(i) (HO + 700 + (u32)(i) * 2)
#define HO_COUNT (HO + 724)
#define HO_RACE 0x8007AD4Cu
#define HO_WON 0x8007AE4Cu
#define HO_NAMES 0x800556A8u
enum { HO_1 = 2, HO_2 = 3, HO_AT_START = 0x40000, HO_GOAL = 0x800000 };
void o17_800b8294_orig(void); void o17_800ba704_orig(void); void o17_800b8898_orig(void); void o17_800b8f28_orig(void); void o17_800b9324_orig(void); void o17_800b9594_orig(void); void o17_800b9628_orig(void); void o17_800b9784_orig(void); void o17_800bac24_orig(void); void o17_800bad9c_orig(void); void o17_800baef0_orig(void);
void o17_800ba808(void); void o17_800bac24(void); void o17_800bafdc(void);
static int ho_hit[2], ho_tie, ho_ran, ho_two; static u32 ho_name; static u16 ho_was[9];
static int ho_on(void) { return games_on(1) && (s16)RD16(HO_RACE) == 3; }
static int ho_mine(void) { return link_role == 2 && (ho_on() || ho_ran) ? HO_2 : HO_1; }
static void ho_leave(void) { if (ho_name) memcpy(mem(ho_name), ho_was, sizeof ho_was); ho_name = 0; ho_ran = ho_two = ho_tie = 0; }
static u32 ho_bot(void) { static u32 c; c++; return (s16)RD16(HO_E(ho_mine()) + 2) > (bot() == 2 ? 190 : 120) && c % 7 == 0 ? CROSS : 0; }
static void ho_called(void) {       /* his name, written where no other name of this race is */
    const u16 *nm = link_role == 1 ? other.name : (const u16 *)mem(0x80071A00u); u32 p, i, j, u; int bad;
    if (!ho_name) for (p = 0; p < 2 * (253 - 9); p += 2) {
        for (bad = 0, i = 0; i < 6 && !bad; i++) { u = RD16(HO_E(i) + 24); for (j = u; j < 506 && RD16(HO_NAMES + j) != 0xFFFF; j += 2) ; if (p < j + 2 && u < p + 18) bad = 1; }
        if (!bad) { ho_name = HO_NAMES + p; memcpy(ho_was, mem(ho_name), sizeof ho_was); break; }
    }
    if (!ho_name) return;
    for (i = 0; i < 8 && nm[i] < 0xFFE; i++) WR16(ho_name + i * 2, nm[i]);
    WR16(ho_name + i * 2, 0xFFFF); WR16(HO_E(HO_2) + 24, ho_name - HO_NAMES);
}
OVL_HOOK(17, 800b8294, mg1_bind_entries) { o17_800b8294_orig(); if (ho_on()) ho_called(); }
OVL_HOOK(17, 800ba704, mg1_reset_entries) { o17_800ba704_orig(); if (getenv("HMBTN_HEN") && (s16)RD16(HO_RACE) == 3) WR32(HO_E(HO_1) + 12, 0x00C800C8u); if (ho_on()) WR32(HO_E(HO_2) + 12, RD32(HO_E(HO_1) + 12)); }        /* the same horse */
int horses_wait(void) {
    int i; if (!ho_on() || both()) return 0;
    call(o17_800bafdc, 0, 0, 0); for (i = 0; i < 6; i++) call(o17_800bac24, HO_E(i), HO_AT_START, 0); call(o17_800ba808, HO_AT_START, 0, 0); return 1;
}
OVL_HOOK(17, 800b8898, mg1_race_frame) {
    int i; if (!on && bot()) { game = 1; bot_(); pads(my_pad); }
    if (ho_on() && !racing && !RD32(HO + 28)) { part_t p[8]; int k = 0; for (i = 0; i < 6; i++) { p[k].a = HO_E(i); p[k++].len = 20; } begin(); alike(p, k); ho_hit[0] = ho_hit[1] = ho_tie = 0; ho_two = racing; }
    if (ho_on() && racing && step()) {
        const u32 *a = link_role == 1 ? my_pad : his_pad, *b = link_role == 1 ? his_pad : my_pad; u32 p[2]; p[0] = 0; p[1] = (a[1] | b[1]) & START;
        if ((RD32(HO) == 1) == (p[1] != 0)) { if (a[1] & CROSS) ho_hit[0] = 1; if (b[1] & CROSS) ho_hit[1] = 1; p[1] |= my_pad[1] & CROSS; }        /* only my own whip is heard and felt */
        pads(p);
    }
    if (ho_two && !ho_on()) {       /* he has gone: I ride on alone, as the one whom the game takes for me */
        ho_two = 0; if (link_role == 2) { u8 s[18]; memcpy(s, mem(HO_E(HO_1) + 2), 18); memcpy(mem(HO_E(HO_1) + 2), mem(HO_E(HO_2) + 2), 18); memcpy(mem(HO_E(HO_2) + 2), s, 18); for (i = 0; i < 6; i++) { int w = (s16)RD16(HO_ORDER(i)); if (w == HO_1 || w == HO_2) WR16(HO_ORDER(i), HO_1 + HO_2 - w); } }
    }
    o17_800b8898_orig();
    if (!ho_on() || !racing) return;
    sum = 0; mix(RD32(DICE)); mix(RD32(HO + 28)); for (i = 0; i < 6; i++) { mix(RD32(HO_E(i) + 16)); mix(RD16(HO_E(i) + 2)); mix(RD16(HO_E(i) + 6)); mix(RD16(HO_ORDER(i))); }
    if (RD8(HO + 4) == 8) { ho_ran = 1; if (say()) rt_log("game 1: first %d, tie %d\n", (s16)RD16(HO_ORDER(0)), ho_tie); end(); }
}
OVL_HOOK(17, 800b9324, mg1_score_entries) {
    if (!ho_on() || !racing) { o17_800b9324_orig(); return; }
    WR32(HO_E(HO_2) + 8, 1); o17_800b9324_orig(); WR32(HO_E(HO_1) + 8, ho_hit[0]); WR32(HO_E(HO_2) + 8, ho_hit[1]); ho_hit[0] = ho_hit[1] = 0;
}
OVL_HOOK(17, 800b9594, mg1_entries_decay_speed) { o17_800b9594_orig(); if (ho_on() && racing) WR32(HO_E(HO_2) + 8, 0); }
OVL_HOOK(17, 800b9628, mg1_update_finish_order) {        /* both in the same moment: the one who is farther, or both */
    int was = (s16)RD16(HO_COUNT), i; o17_800b9628_orig(); if (!ho_on() || !racing) return;
    for (i = was; i + 1 < (s16)RD16(HO_COUNT); i++) if ((s16)RD16(HO_ORDER(i)) == HO_1 && (s16)RD16(HO_ORDER(i + 1)) == HO_2) {
        s32 a = (s32)RD32(HO_E(HO_1) + 16), b = (s32)RD32(HO_E(HO_2) + 16); if (b > a) { WR16(HO_ORDER(i), HO_2); WR16(HO_ORDER(i + 1), HO_1); } else if (a == b && !i) ho_tie = 1;
    }
}
OVL_HOOK(17, 800b9784, mg1_pace_course) {     /* everybody looks at his own horse */
    u8 k[18]; int m = ho_mine(); if (m == HO_1) { o17_800b9784_orig(); return; }
    memcpy(k, mem(HO_E(HO_1) + 2), 18); memcpy(mem(HO_E(HO_1) + 2), mem(HO_E(m) + 2), 18); o17_800b9784_orig(); memcpy(mem(HO_E(HO_1) + 2), k, 18);
}
OVL_HOOK(17, 800baef0, mg1_update_anim_mode) { int m = ho_mine(); u32 k = RD16(HO_E(HO_1) + 2); if (m != HO_1) WR16(HO_E(HO_1) + 2, RD16(HO_E(m) + 2)); o17_800baef0_orig(); WR16(HO_E(HO_1) + 2, k); }        /* and at his own horse's strength */
/* the heart over a horse says how much strength it has left; the game draws it over one's own horse only: here over the other player's */
static void ho_face(u32 e, u32 view, int still) {
    static u8 his[48]; static u32 of; u32 obj = HO + 652, slot = RD32(e + 20); int k = (s16)RD16(e + 2), x = (s16)(160 - (s32)(RD32(e + 16) - view) / 4096), y = (s16)RD16(slot); cpu_t keep = cpu;
    if (of != visit + 1) { of = visit + 1; memcpy(his, mem(obj), 48); }
    k = k >= 170 ? 0 : k < 3 ? 2 : 1; swap_(obj, his, 48); if (RD8(obj + 4) != k) call(f_80015840, obj, (u32)k, 0);
    SP -= 40; A0 = RD32(RD32(0x8005E3C0u) + 216) + 16; A1 = obj; x = (s16)(x - 56); y = (s16)(y - 56);
    if (still) { A2 = RD8(obj + 4); A3 = RD8(obj + 5); WR32(SP + 16, (u32)x); WR32(SP + 20, (u32)y); f_80015ee8(); } else { A2 = (u32)x; A3 = (u32)y; f_80015bf0(); }
    cpu = keep; swap_(obj, his, 48);
}
static void ho_draw(void (*fn)(void)) {
    u32 e = A0, a = HO_E(HO_1), b = HO_E(HO_2), from, slot, kind; int i = e == a ? HO_1 : e == b ? HO_2 : -1, fl; if (i < 0 || !(ho_on() || ho_ran)) { fn(); return; }
    if (i == HO_2 && (RD32(b + 32 + 20) != RD32(a + 32 + 20) || RD16(b + 32 + 16) != RD16(a + 32 + 16) || RD16(b + 32 + 12) != RD16(a + 32 + 12))) memcpy(mem(b + 32), mem(a + 32), 48);
    fl = RD8(e); slot = RD32(e + 20); kind = RD16(slot + 2); WR16(slot + 2, 0); WR8(e, i == ho_mine());
    { u32 view = A1; from = paper(); fn(); if (i == HO_2) dress(from, 1); if (i != ho_mine()) ho_face(e, view, fn == o17_800bad9c_orig); } WR16(slot + 2, kind); WR8(e, fl);
}
OVL_HOOK(17, 800bac24, mg1_draw_entry) { ho_draw(o17_800bac24_orig); }
OVL_HOOK(17, 800bad9c, mg1_draw_entry_plain) { ho_draw(o17_800bad9c_orig); }
OVL_HOOK(17, 800b8f28, mg1_show_total) {
    int first; o17_800b8f28_orig(); if (!ho_ran || (s16)RD16(HO_RACE) != 3) return;
    first = (s16)RD16(HO_ORDER(0)); games_both = ho_tie && first == HO_1; if (games_both) first = ho_mine();
    WR32(HO_WON, first == ho_mine()); games_theirs = first != ho_mine() && (first == HO_1 || first == HO_2) ? 0 : -1;
}
