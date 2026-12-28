/* Two games play one farm. The first player's game is the host: the farm, the clock and the animals are his; the
 * second player's game gets a copy of all of it, starts on the same day and then both send each other whatever
 * changes. What belongs to one player only (his place, his bag, his tools, his strength, whom he has made friends
 * with) stays with him.
 * HMBTN_LINK=host or guest, HMBTN_LINKPORT=number. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#include "diff.h"
#include "mirror.h"
#include "net.h"
#include "guard.h"
#include "online.h"
int shed_dry(void); u32 shed_dawn(void); void shed_same(int dry, u32 dawn); void weather_past(s16 *p); void weather_same(const s16 *p, int whole);
void second_hear(const u8 *p, u32 n);

#define STATE 0x8006C838u           /* the game's whole state (FarmState) */
#define STATE_LEN 59320
#define GLOBAL 0x8006C844u
#define FLAGS 0x8006C870u           /* the story's flags, a bit each */
#define ENTRY 0x80070CC0u
#define CLOCK 0x80070CF0u           /* year, season, day, weekday, hour, minute, ... */
#define ESTATE 0x80070D04u
#define PLAYER 0x80071A00u
#define FIELD 0x80071DFCu
#define ANIMALS 0x800742ECu
#define PEOPLE 0x80076220u
#define RUNS 0x8007A5C4u            /* 19 lists of things that lie about: where they are, how many */
#define EVENT_MODE 0x800A0490u
#define SCENE RD32(GP + 296)
#define PAUSED 0x8000000u
enum { PEND = 0x80128B50, STEPPING = 0x80128B54, FORWARD = 0x80128B58, END_FLAG = 0x80128B5C };
enum { T_HELLO = 1, T_BLANK, T_JOIN, T_FULL, T_PERSON, T_BYE, T_DIFF };
enum { LOAD_ = 8, TITLE = 13, LOADED = 14, MENU_BACK = 19 };        /* the parts of the game */
void share_forget(void);
#define VERSION 21
#define PORT 27011
#define THINGS 197

int link_role; person_t mine, other;
static int tuned;                   /* the two clocks went together once: after that no great leaps */
static SOCKET lis = INVALID_SOCKET, con = INVALID_SOCKET;
static int far_; static u32 ses;     /* far_: the other game is on another computer (net.c); ses: the session with it */
static int conn(void) { return far_ ? ses != 0 : con != INVALID_SOCKET; }
static int up, joined, entered, playing, arrived, port, say; static u32 my_blank, his_blank, last_try, since;
typedef struct { u8 *p; u32 n, room; } buf_t; static buf_t out, in, todo;
static u8 *full;                    /* the farm as the first player sent it */

static void add(buf_t *b, const void *p, u32 n) { if (b->n + n > b->room) { b->room = (b->n + n) * 2; b->p = realloc(b->p, b->room); } if (n) memcpy(b->p + b->n, p, n); b->n += n; }
static void cut(buf_t *b, u32 n) { memmove(b->p, b->p + n, b->n - n); b->n -= n; }
static u8 *mem(u32 a) { return psx_ram + (a & 0x3FFFFF); }
static int flag(int n) { return RD32(FLAGS + (u32)n / 32 * 4) >> (n % 32) & 1; }

static int leaving;                 /* he goes back to his own game: at the title screen */
static int home;                    /* the second player: back to the title screen, there is no farm for him now */
static void go_home(void) { free(full); full = 0; entered = 0; home = 1; }

/* ------------------------------------------------------------ the wire */
static void lost(void) {
    if (far_) { if (net_session() == ses) net_drop(); ses = 0; }
    if (con != INVALID_SOCKET) closesocket(con);
    if (up) rt_log("link: the other game is gone\n");
    if (playing && link_role == 1) { share_alone(); if (far_) online_left(other.name); }
    if (link_role == 2 && (joined || full)) go_home();
    own_gone(); share_forget(); cat_alone();
    con = INVALID_SOCKET; up = joined = playing = tuned = 0; out.n = in.n = todo.n = 0; memset(&other, 0, sizeof other);
}
static void flush_(void) {
    if (far_) { if (ses && out.n) net_send(out.p, out.n); out.n = 0; net_flush(); return; }
    while (con != INVALID_SOCKET && out.n) {
        int k = send(con, (char *)out.p, (int)(out.n > 65536 ? 65536 : out.n), 0);
        if (k > 0) cut(&out, (u32)k); else { if (WSAGetLastError() != WSAEWOULDBLOCK) lost(); return; }
    }
}
static u32 kinds[64], kinds_n[64];
static void post(int type, const void *a, u32 la, const void *b, u32 lb) {
    u32 h[2] = { (u32)type, la + lb }; if (!conn()) return;
    { static int lie = -1; static u32 r; if (lie < 0) { lie = getenv("HMBTN_LIE") ? atoi(getenv("HMBTN_LIE")) : 0; r = (u32)lie * 7919u + 1; }        /* tests: what if he sends nonsense */
      if (lie && far_ && type >= L_SHARE && joined && !timers_turbo && !lb && la) { static u8 w[70000]; u32 k; r = r * 1103515245u + 12345; if (la <= sizeof w && r >> 16 & 3) { memcpy(w, a, la); for (k = 1 + (r >> 20 & 7); k; k--) { r = r * 1103515245u + 12345; w[(r >> 8) % la] = (u8)(r >> 5 & 1 ? 255 : r >> 24); } a = w; if ((r >> 12 & 15) == 0) h[1] = la = la > 5 ? (r >> 16) % la + 1 : la; } } }
    if (far_ && type >= L_SHARE) {
        static u8 *w; static u32 room; const u8 *d; u32 n; if (lb) { if (la + lb > room) { w = realloc(w, la + lb); room = la + lb; } memcpy(w, a, la); memcpy(w + la, b, lb); a = w; la += lb; lb = 0; }
        if ((d = diff_make(type, a, la, &n))) { h[0] = T_DIFF; h[1] = la = n; a = d; }
    }
    kinds[type & 63] += la + lb + 8; kinds_n[type & 63]++; add(&out, h, 8); add(&out, a, la); add(&out, b, lb); }
void link_post(int type, const void *p, u32 n) { post(type, p, n, 0, 0); if (type == L_GAME) flush_(); }        /* in a race the other one waits for it: off at once */
void link_later(int type, const void *p, u32 n) { post(type, p, n, 0, 0); }       /* while the messages are being read: it goes off after that */
static void greet(void);
static void ready(SOCKET s) { u_long one = 1; int d = 1; ioctlsocket(s, FIONBIO, &one); setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&d, sizeof d); con = s; greet(); }
static void greet(void) { u32 v[2] = { VERSION, (u32)link_role }; post(T_HELLO, v, 8, 0, 0); }
static void meet(void) {            /* the host waits for him, he looks for the host */
    if (far_) { u32 n = net_session(); if (n) { ses = n; out.n = in.n = todo.n = 0; diff_new(); greet(); } return; }
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (link_role == 1) {
        SOCKET s; u_long one = 1;
        if (lis == INVALID_SOCKET) {
            if ((lis = socket(AF_INET, SOCK_STREAM, 0)) == INVALID_SOCKET) return;
            if (bind(lis, (struct sockaddr *)&a, sizeof a) || listen(lis, 1)) { static int once; if (!once++) rt_log("link: port %d is taken (%d)\n", port, WSAGetLastError()); closesocket(lis); lis = INVALID_SOCKET; return; }
            ioctlsocket(lis, FIONBIO, &one);
        }
        if ((s = accept(lis, 0, 0)) != INVALID_SOCKET) ready(s);
    } else {
        static SOCKET s = INVALID_SOCKET; u_long one = 1; fd_set ok, no; struct timeval none = { 0, 0 };       /* his game goes on while he looks: a try takes two seconds when nobody is there */
        if (s == INVALID_SOCKET) {
            if ((s = socket(AF_INET, SOCK_STREAM, 0)) == INVALID_SOCKET) return;
            ioctlsocket(s, FIONBIO, &one);
            if (!connect(s, (struct sockaddr *)&a, sizeof a)) { SOCKET k = s; s = INVALID_SOCKET; ready(k); return; }
            if (WSAGetLastError() != WSAEWOULDBLOCK) { closesocket(s); s = INVALID_SOCKET; return; }
        }
        FD_ZERO(&ok); FD_ZERO(&no); FD_SET(s, &ok); FD_SET(s, &no); if (select(0, 0, &ok, &no, &none) <= 0) return;
        if (FD_ISSET(s, &ok) && !FD_ISSET(s, &no)) { SOCKET k = s; s = INVALID_SOCKET; ready(k); } else { closesocket(s); s = INVALID_SOCKET; }
    }
}
static void person_hear(const u8 *p, u32 n) { if (n != sizeof other) return; memcpy(&other, p, n); guard_person(&other); since = 0; if (joined && (s32)(other.clock - vblank_count) > 1 && (!far_ || !tuned || other.clock - vblank_count < 1200)) vblank_count = other.clock; if (joined) tuned = 1; }        /* one clock for both: whoever is behind catches up */
static void hear(void) {
    static char part[65536]; u32 at = 0; int k = -1;
    flush_();
    if (far_) { u32 n; if (!ses) return; if (net_session() != ses) { lost(); return; } while ((n = net_read(part, sizeof part))) add(&in, part, n); }
    else while (con != INVALID_SOCKET && (k = recv(con, part, sizeof part, 0)) != 0) { if (k > 0) { add(&in, part, (u32)k); continue; } if (WSAGetLastError() != WSAEWOULDBLOCK) k = 0; break; }
    if (!far_ && con != INVALID_SOCKET && !k) { lost(); return; }
    while (in.n - at >= 8) {
        u32 h[2], whole; const u8 *p; memcpy(h, in.p + at, 8); if (h[1] > 4000000) { lost(); return; }
        if (in.n - at < 8 + h[1]) break;
        p = in.p + at + 8; whole = 8 + h[1];
        if (far_ && h[0] == T_DIFF && up) { int type; u32 full; if (!(p = diff_read(p, h[1], &type, &full))) { lost(); return; } h[0] = (u32)type; h[1] = full; p += 8; }
        else if (far_ && h[0] >= L_SHARE) diff_seen((int)h[0], p, h[1]);
        if (h[0] == T_HELLO) { u32 v[2] = { 0, 0 }; if (h[1] == 8) memcpy(v, p, 8); if (v[0] != VERSION || v[1] + (u32)link_role != 3) { rt_log("link: another version or the same player\n"); lost(); return; } up = 1; my_blank = his_blank = 0; rt_log("link: the two games have met, blank %u\n", vblank_count); }
        else if (!up) { lost(); return; }        /* first he says who he is */
        else if (h[0] == T_BLANK) { if (h[1] == 4) memcpy(&his_blank, p, 4); }
        else if (h[0] == T_PERSON) person_hear(p, h[1]);
        else if (h[0] == L_GAME) games_hear(p, h[1]);
        else { if (todo.n > 8000000) { lost(); return; } if (p == in.p + at + 8) add(&todo, in.p + at, whole); else add(&todo, p - 8, 8 + h[1]); }      /* at the beginning of a picture */
        at += whole;
    }
    if (at) cut(&in, at);
    if (far_ && up) { u32 n; float ago; person_t q; while ((n = net_fast_look(part, sizeof part, &ago))) if (n == sizeof q) { memcpy(&q, part, n); guard_person(&q); online_seen(&q, ago); } }        /* to be drawn: at once, even when something before it got lost */
    if (far_ && up && !in.n) { u32 n; while ((n = net_fast_read(part, sizeof part))) if (n != sizeof(person_t) || !((person_t *)part)->soon) person_hear((u8 *)part, n); }
}
static int on_farm(void);
static u32 pic_at; static int told_;
static void early(void) {           /* the step of this picture is done: he need not wait for the next one to hear where I am now */
    static int no = -1; person_t p; int i; if (no < 0) no = getenv("HMBTN_NOEARLY") != 0; if (no || told_ || !ses || !mine.shown || vblank_count == pic_at || !link_live() || !on_farm()) return;
    told_ = 1; p = mine; for (i = 0; i < 3; i++) p.at[i] = (s32)RD32(PLAYER + 0x100 + (u32)i * 4); p.facing = (s16)RD16(PLAYER + 0x38); p.mode = (s16)RD16(PLAYER + 0x3C); p.clock = pic_at + 1; p.soon = 1; net_fast(&p, sizeof p);
}
void link_pump(void) {
    if (!link_role) return; if (far_) early();
    if (!conn()) { if (vblank_count - last_try >= 20 || timers_turbo || far_) { last_try = vblank_count; meet(); } if (!conn()) return; }
    hear();
    if (timers_turbo && up && (!far_ || getenv("HMBTN_ONLINEWAIT"))) { my_blank++; post(T_BLANK, &my_blank, 4, 0, 0); flush_(); while (up && !games_racing() && my_blank > his_blank + 4) { Sleep(0); hear(); } }      /* tests: neither runs ahead */
}
int link_listen(void) { hear(); flush_(); return up; }      /* in the middle of a race */
static void settle(void) {
    if (timers_turbo && !far_) { int i; for (i = 0; i < 3000 && !conn(); i++) { meet(); if (!conn()) Sleep(10); } for (i = 0; i < 3000 && !up && conn(); i++) { hear(); Sleep(1); } }        /* tests */
}
void link_settle(void) { if (timers_turbo) { int i; for (i = 0; i < 6000 && !conn(); i++) { meet(); if (!conn()) Sleep(10); } for (i = 0; i < 6000 && !up && conn(); i++) { hear(); flush_(); Sleep(1); } } }        /* tests */
int link_open(int role, int at) {   /* from the settings: the first player's game waits at the first free number */
    WSADATA w; int i; if (link_role || WSAStartup(MAKEWORD(2, 2), &w)) return 0;
    link_role = role; say = getenv("HMBTN_LINKLOG") != 0;
    for (i = 0; i < 20 && lis == INVALID_SOCKET; i++) { port = at ? at : PORT + i; meet(); }
    if (lis == INVALID_SOCKET) { link_role = 0; return 0; }
    return port;
}
/* with another computer: online.c has begun with it */
int link_far(int role) {
    if (link_role) return 0;
    link_role = role; far_ = 1; ses = 0; leaving = 0; if (role == 2) { own_gone(); share_forget(); cat_alone(); } say = getenv("HMBTN_LINKLOG") != 0;
    if (role == 2) { joined = playing = 0; free(full); full = 0; entered = 0; if (SCENE != TITLE) home = 1; }        /* his own farm closes */
    settle(); return 1;
}
int link_is_far(void) { return far_; }
int link_joined(void) { return up && joined && playing; }
void link_close(void) { int was = link_role; if (!link_role) return; if (conn()) lost(); if (far_) { if (was == 2) { leaving = 1; if (SCENE != TITLE) home = 1; } else far_ = link_role = 0; return; } if (lis != INVALID_SOCKET) closesocket(lis); lis = INVALID_SOCKET; link_role = 0; WSACleanup(); }
int link_up(void) { return up; }
void link_init(void) {
    const char *t = getenv("HMBTN_LINK"); WSADATA w;
    if (t) link_role = !strcmp(t, "host") ? 1 : !strcmp(t, "guest") ? 2 : 0;
    if (!link_role) return;
    port = getenv("HMBTN_LINKPORT") ? atoi(getenv("HMBTN_LINKPORT")) : PORT; say = getenv("HMBTN_LINKLOG") != 0;
    if (WSAStartup(MAKEWORD(2, 2), &w)) { link_role = 0; return; }
    settle();
}

/* ------------------------------------------------------------ where each of us stands */
static int on_farm(void) { u32 s = SCENE; return (s == 2 || s == 6 || s == 14 || s == 15 || s == 19 || s == 20) && RD32(0x800B7E20u) == 6 && RD16(ENTRY) == 2; }
static int at_rest(void) { if (!on_farm() || RD32(EVENT_MODE) || (RD32(GLOBAL) & 0x18800000u) || flag(2) || flag(3)) return 0; f_80013394(); return V0 == 1; }
int link_live(void) { return up && joined && other.farm && mine.farm; }
int link_him(float *p, int *facing) { int i; if (!link_live() || other.place != share_place()) return 0; for (i = 0; i < 3; i++) p[i] = (float)other.at[i]; *facing = other.facing; return 1; }
int link_both(void) { return up && joined && playing && link_role; }
void link_cat(const void *p, u32 n) { link_post(L_CAT, p, n); }
int link_away(void) { return up && joined && playing && arrived && mine.farm && !other.farm; }

/* the farm for the second player, all in one piece */
static u32 full_len(void) { u32 i, n = STATE_LEN + sizeof house_two + 2; for (i = 0; i < 19; i++) n += RD16(RUNS + 76 + i * 2) * 24u; return n; }
static void send_full(void) {
    u32 i; buf_t b = { 0 }; if (getenv("HMBTN_HOUSE2")) house_two.level = atoi(getenv("HMBTN_HOUSE2"));        /* tests: his house of that size */ add(&b, mem(STATE), STATE_LEN);
    for (i = 0; i < 19; i++) add(&b, mem(RD32(RUNS + i * 4)), RD16(RUNS + 76 + i * 2) * 24u);
    add(&b, &house_two, sizeof house_two); add(&b, &house_order, 2);
    own_give(); post(T_FULL, b.p, b.n, 0, 0); rt_log("link: the farm goes to the second player, %u bytes, blank %u\n", b.n, vblank_count); free(b.p); joined = playing = 1; share_begin();
}
#define TAKE(a, n) memcpy(mem(a), full + ((a) - STATE), n)
static void name_(u32 a, const char *t) { int i; for (i = 0; i < 8 && t[i]; i++) WR16(a + (u32)i * 2, t[i] >= 'a' ? t[i] - 'a' + 0x20 : t[i] >= 'A' ? t[i] - 'A' : t[i] >= '0' ? t[i] - '0' + 0x40 : 0xFFD); WR16(a + (u32)i * 2, 0xFFFF); }
static const u8 OWN_FLAGS[] = { 0x02,0x03,0x04,0x05,0x08,0x09,0x0A,0x37,0x3F,0x40,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x4C,0x70,0x71,0x76,0x9B,0x9C,0x9D,0x9E,0x9F,0xAD,0xAF,0xB0 };
static int naming(void) { return !getenv("HMBTN_NONAMING") && (!timers_turbo || getenv("HMBTN_NAMING")); }        /* tests: he is called Player2 */
static void enter(void) {           /* like a saved game that has been read; he himself is new */
    static const u16 tool[5] = { 1, 6, 0xB, 0x10, 0x15 }; u32 i, k; const u8 *p;
    house_start(0); TAKE(STATE, 8); TAKE(FLAGS, 148); for (i = 0; i < sizeof OWN_FLAGS; i++) mem(FLAGS)[OWN_FLAGS[i] / 8] &= (u8)~(1 << OWN_FLAGS[i] % 8);
    TAKE(CLOCK, 20); TAKE(ESTATE, 3324); TAKE(FIELD, 9000); TAKE(0x80074124u, 392); TAKE(0x8007A638u, 1736); TAKE(0x8007AD00u, 76); TAKE(0x8007AE78u, 264); TAKE(0x8007AFA4u, 76);
    TAKE(ANIMALS, 0x1F34); for (i = 0; i < 30; i++) WR32(i < 10 ? ANIMALS + i * 180 + 140 : ANIMALS + 1800 + (i - 10) * 184 + 140, 0);
    for (i = 0; i < 37; i++) { u32 a = PEOPLE + i * 468; const u8 *q = full + (a - STATE); memcpy(mem(a + 0x1E), q + 0x1E, 6); }
    for (p = full + STATE_LEN, i = 0; i < 19; i++) { k = RD16(RUNS + 76 + i * 2) * 24u; memcpy(mem(RD32(RUNS + i * 4)), p, k); p += k; }
    memcpy(&house_two, p, sizeof house_two); memcpy(&house_order, p + sizeof house_two, 2);
    if (RD16(PLAYER) >= 0xFFD || !naming()) name_(PLAYER, "Player2");
    TAKE(PLAYER + 0x5C, 4); TAKE(PLAYER + 0x7C, 8); TAKE(PLAYER + 0x2C0, 12);
    WR16(PLAYER + 30, 2); WR16(PLAYER + 32, 8); for (i = 0; i < 5; i++) { WR16(PLAYER + 0x90 + i * 6, tool[i]); WR16(PLAYER + 0x92 + i * 6, 0); WR16(PLAYER + 0x94 + i * 6, 0); }
    own_take(); share_take(); if (getenv("HMBTN_HOUSE2")) house_two.level = atoi(getenv("HMBTN_HOUSE2")); house_go(1); WR32(GLOBAL, 0); WR32(GLOBAL + 4, RD32(GLOBAL + 4) | 1u << 27);        /* the camera stops at the edges of an area: a save brings that along */
    entered = 1; joined = 1; free(full); full = 0; { extern int card_by_env; card_by_env = getenv("HMBTN_FARMMAP") != 0; }
    rt_log("link: the second player begins, blank %u\n", vblank_count);
}

/* the second player's title screen: as soon as the farm is here it goes on by itself */
enum { TITLE_PAGE = 0x800C4A1A, TITLE_IDLE = 0x800C4A20, TITLE_STEP = 0x800C4A24 };
void o27_800b845c_orig(void); void o27_800b8d28_orig(void);
OVL_HOOK(27, 800b845c, title_sequence_step) {
    static int asked, named; int step = (s16)RD16(TITLE_STEP); u32 pad = RD32(0x8005E3A8u);
    if (link_role == 2 && step < 8) { if (!timers_turbo || step >= 2) { WR32(pad, 0); WR32(pad + 4, 0); } named = 0; }       /* nothing for him to choose */
    if (link_role == 2 && !full && step >= 8 && step < 28) { WR16(TITLE_STEP, 0); step = 0; }        /* the first player has gone meanwhile */
    if (link_role == 2 && step == 16 && !named) { u32 sp = SP; named = 1; SP -= 32; A0 = 15; A1 = 0; A2 = 2; f_800132f0(); A0 = 15; f_8001fe34(); SP = sp; WR16(TITLE_STEP, 27); }        /* he has a name: on he goes */
    if (link_role == 2 && step == 28) WR16(TITLE_STEP, 10);
    if (link_role == 2 && (step == 2 || step == 6 || step == 7)) {
        WR32(TITLE_IDLE, 0); if (RD32(TITLE_IDLE - 4) > 1500) WR32(TITLE_IDLE - 4, 1500);
        if (!up) asked = 0; else if (!asked) { asked = 1; post(T_JOIN, 0, 0, 0, 0); }
        if (full && !own_have() && naming()) { asked = 0; WR32(PLAYER, 0xFFFFFFFFu); WR16(TITLE_STEP, 13); }        /* somebody new: what is his name */
        else if (full) { u32 sp = SP; SP -= 32; A0 = 15; A1 = 0; A2 = 2; f_800132f0(); A0 = 15; f_8001fe34(); SP = sp; WR16(TITLE_PAGE, 1); WR16(TITLE_STEP, 9); asked = 0; }
    }
    o27_800b845c_orig();
    if (link_role == 2 && !full && ((s16)RD16(TITLE_STEP) == 2 || (s16)RD16(TITLE_STEP) == 6 || (s16)RD16(TITLE_STEP) == 7)) coop_wait();
}
OVL_HOOK(27, 800b8d28, title_exit_finish) {
    if (link_role != 2 || !full) { o27_800b8d28_orig(); return; }
    WR16(ENTRY, 0); enter(); A0 = 14; f_80011ef0();
}
void f_80011ef0_orig(void); void f_8002bbb4_orig(void);
HOOK_FN(8002bbb4, SsSeqSetVol) { extern int port_first; static int no = -1; if (no < 0) no = getenv("HMBTN_NOMUSIC") != 0; if (!port_first || no) A1 = A2 = 0; f_8002bbb4_orig(); }        /* on one computer the music would play twice */
HOOK_FN(80011ef0, main_request_scene) {         /* the farm is the first player's: only he opens another one */
    if (link_role == 2 && A0 == LOAD_) A0 = MENU_BACK;
    f_80011ef0_orig();
}

/* ------------------------------------------------------------ every picture */
/* what he has on him, and what lies in the stores: a thing that is new on him and does not come out of a box he has got just now */
static int known;
static int stashed;               /* a scene has put away what he holds and carries; it comes back afterwards and is nothing new */
void o11_800e8250_orig(void);
OVL_HOOK(11, 800e8250, event_cmd_stash_items) { stashed = !(s16)A0; o11_800e8250_orig(); }
static void gather(void) {
    static u32 seen; int wed_on(void);
    if (stashed) { if (mine.busy || wed_on()) seen = vblank_count; if (vblank_count - seen < 600) return; stashed = 0; }
    static s16 had[1024], stock[1024]; s16 now[1024], box[1024]; u32 i; int id, n;
    memset(now, 0, sizeof now); memset(box, 0, sizeof box);
    { static int eats; int in_hand = (s16)RD16(PLAYER + 0x8A); if (RD16(PLAYER + 0x3C) == 48) eats = in_hand; else if (in_hand != eats) eats = 0;        /* what he eats is nothing he has got: every morning his breakfast */
    for (i = 0; i < 18; i++) { u32 a = PLAYER + 0x84 + i * 6; if (i == 1 && eats > 0) continue; id = RD16(a); n = (s16)RD16(a + 4); if (i == 0 || (i >= 2 && i < 10)) n = 1; if (id > 0 && id < 1024) now[id] += (s16)(n > 0 ? n : 1); } }
    for (i = 0; i < 384; i++) { u32 a = 0x80070D42u + i * 6; if (i < 192) { id = RD16(a); n = (s16)RD16(a + 4); } else { s16 h[3]; memcpy(h, house_two.box + (i - 192) * 6, 6); id = h[0]; n = h[2]; } if (id > 0 && id < 1024) box[id] += (s16)(n > 0 ? n : 1); }
    if (known) for (id = 1; id < 1024; id++) if (id != 0x108 && now[id] > had[id] && box[id] >= stock[id]) { s32 g[2] = { id, now[id] - had[id] }; post(L_GOT, g, 8, 0, 0); if (say) rt_log("link: I have got %d of thing %d, blank %u\n", g[1], g[0], vblank_count); }
    memcpy(had, now, sizeof had); memcpy(stock, box, sizeof stock); known = 1;
}
static void do_todo(void) {
    u32 at = 0;
    while (todo.n - at >= 8) {
        u32 h[2]; const u8 *p = todo.p + at + 8; memcpy(h, todo.p + at, 8);
        if (h[0] == T_JOIN) { if (link_role == 1) { if (!at_rest()) break; send_full(); if (far_) online_came(); } }
        else if (h[0] == T_BYE) { if (link_role == 2) { go_home(); joined = playing = 0; own_gone(); share_forget(); cat_alone(); rt_log("link: the first player has left his farm, blank %u\n", vblank_count); at += 8 + h[1]; break; } }
        else if (h[0] == L_OWN) own_hear(p, h[1]);
        else if (h[0] == L_SETUP) second_hear(p, h[1]);
        else if (h[0] == T_FULL) { if (link_role == 2 && !joined && h[1] == full_len()) { full = realloc(full, h[1]); memcpy(full, p, h[1]); share_from(full, STATE, STATE_LEN); } }
        else if (h[0] == L_RULES) online_rules(p, h[1]);
        else if (h[0] == L_SHARE) share_hear(p, h[1], playing);
        else if (h[0] == L_ACTOR) { if (playing) share_actor(p, h[1]); }
        else if (h[0] == L_SOUND) { if (playing) hear_take(p, h[1]); }
        else if (h[0] == L_GIVE) { if (playing) near_hear(p, h[1]); }
        else if (h[0] == L_NOT) { if (playing) share_not(p, h[1]); }
        else if (h[0] == L_MINE) { if (playing) share_dug(p, h[1]); }
        else if (h[0] == L_NIGHT) share_night();
        else if (h[0] == L_CAT) { if (playing) cat_hear(p, h[1]); }
        else if (h[0] == L_MIRROR) { if (playing) mirror_hear(p, h[1]); }
        else if (h[0] == L_FEST) { if (playing) fest_hear(p, h[1]); }
        else if (h[0] == L_SCENE) { if (playing) scene_hear(p, h[1]); }
        else if (h[0] == L_SAVE) share_wish();
        else if (h[0] == L_GOT && h[1] == 8) { s32 g[2]; memcpy(g, p, 8); if (say) rt_log("link: he has got %d of thing %d, blank %u\n", g[1], g[0], vblank_count); if (other.place != share_place()) coop_news(g[0], g[1]); }
        at += 8 + h[1];
    }
    if (at) cut(&todo, at);
}
static void frame_(void);
void link_frame(void) { void coop_notes(void); if (!link_role) { frame_(); return; } house_out(); frame_(); house_wives(); house_in(); house_frame(); hear_frame(); if (on_farm()) near_frame(); if (far_ && on_farm()) coop_notes(); }
static void frame_(void) {
    u32 f; int i;
    static u32 was_in; u32 in_ = SCENE;
    if (!link_role) { static int t = -1; if (t < 0) t = getenv("HMBTN_SLEEPAT") != 0; if (t) { extern void share_test(void); mine.farm = (s16)on_farm(); share_test(); } return; }        /* tests: a night alone */
    if (link_role == 1 && joined && in_ != was_in && (in_ == TITLE || (in_ == LOADED && was_in == LOAD_))) { joined = playing = 0; share_alone(); share_forget(); cat_alone(); post(T_BYE, 0, 0, 0, 0); rt_log("link: another farm, the second player has to wait, blank %u\n", vblank_count); }
    was_in = in_; if (!up || !joined || !playing) arrived = 0; else if (other.farm && since < 3) arrived = 1;        /* he has been on the farm */
    if (home && in_ == TITLE) home = 0;
    if (leaving && in_ == TITLE) { leaving = far_ = link_role = 0; house_start(0); rt_log("link: his own game again, blank %u\n", vblank_count); return; }
    else if (home && on_farm()) { if (!RD32(EVENT_MODE)) { home = 0; WR32(EVENT_MODE, 26); } }        /* the picture fades and the title comes */
    else if (home && in_ != 2 && in_ != LOADED && in_ != 6 && in_ != 15 && in_ != MENU_BACK && in_ != 20) { home = 0; A0 = TITLE; f_80011ef0(); }
    { static u32 at_; static int to; if (!at_ && (!getenv("HMBTN_GOTO") || sscanf(getenv("HMBTN_GOTO"), "%u:%d", &at_, &to) != 2)) at_ = ~0u; if (vblank_count > at_ && on_farm()) { at_ = ~0u; WR32(EVENT_MODE, (u32)to); } }        /* tests */
    games_frame(); since++; mine.farm = (s16)on_farm();
    if (mine.farm && entered) { entered = 0; playing = 1; share_take(); WR32(FLAGS + 20, RD32(FLAGS + 20) & ~(1u << 13));        /* 0xAD: he has not overslept, he has just come */
        WR32(PEND, 1); WR32(STEPPING, 0); WR32(FORWARD, 0); WR32(END_FLAG, 0); share_joined = 1;
        { void share_people(void); share_people(); } }        /* everybody goes to where he is at this hour */
    if (!joined || !playing) known = 0;
    { static int out; if (!joined || (mine.farm && !RD32(EVENT_MODE))) out = 0; else if (RD32(EVENT_MODE) == 26 || in_ == TITLE) out = 1;        /* on the way to the title: what the title clears is not for the other one's farm */
    if (joined && playing && !out) { share_send(); share_after(); own_tell(); } }
    do_todo(); share_look(); { extern void coop_doors(void); coop_doors(); { extern void wed_tick(void); wed_tick(); } scene_tick(); }
    if (!up) return;
    { static int aw; if (say && aw != link_away()) { aw = !aw; rt_log("link: he is %s, blank %u\n", aw ? "at a door" : "back", vblank_count); } }
    if (link_live()) { cat_tell(); share_actors(); gather(); coop_windows(share_waits()); } else if (share_waits()) coop_windows(1);
    if (joined && playing) fest_tell(); else { fest_alone(); scene_alone(); }
    { extern void share_test(void); share_test(); } share_state(); mine.count++; mine.place = share_place(); if (mine.area != RD32(0x800A046Cu) || !mine.farm) mine.came = vblank_count; mine.area = RD32(0x800A046Cu); mine.clock = vblank_count; mirror_frame(); if (link_live()) shed_same(other.dry, other.dawn); if (link_live()) weather_same(other.past, link_role == 2); weather_past(mine.past); mine.dry = shed_dry(); mine.dawn = shed_dawn(); mine.flags = f = RD32(PLAYER + 0x6C); mine.facing = (s16)RD16(PLAYER + 0x38); mine.mode = (s16)RD16(PLAYER + 0x3C);
    for (i = 0; i < 3; i++) mine.at[i] = (s32)RD32(PLAYER + 0x100 + (u32)i * 4);
    mine.goes = (s16)(on_farm() && RD32(EVENT_MODE) == 5 ? RD16(0x8009F794u) & 0x9000 ? 3 : 1 : 0);
    mine.item = -1; mine.group = 0;
    if ((f & 0x8000) && !(f & 0x4000)) { mine.item = (s16)RD16(f & 0x18000000 ? PLAYER + 0x8A : PLAYER + 0xF0); mine.group = f & 0x10000000 ? 8 : 0; if (mine.mode == 4) mine.group = 16; if (mine.mode == 3 || mine.mode == 0x31) mine.group = 24; mine.group += mine.mode == 0x15 || mine.mode == 0x32 ? 0 : mine.facing * 2; }
    if (getenv("HMBTN_BATHLOG") && vblank_count % 10 < 2) rt_log("bath: tired %d, %u at %d,%d,%d mode %x flags %x anim %d frame %d shown %d dest %d,%d,%d speed %d,%d,%d event %x busy %d\n", RD16(PLAYER + 0x16), vblank_count, mine.at[0], mine.at[1], mine.at[2], mine.mode, f, mine.s.anim, mine.s.frame, mine.shown, (s32)RD32(PLAYER + 0x110), (s32)RD32(PLAYER + 0x114), (s32)RD32(PLAYER + 0x118), (s32)RD32(PLAYER + 0x120), (s32)RD32(PLAYER + 0x124), (s32)RD32(PLAYER + 0x128), RD32(EVENT_MODE), mine.busy);
    mine.hand[0] = 0x7FFF; mine.hand[1] = 0; { extern int hand_foot(int, s16 *); if (mine.item > 0) hand_foot(mine.item, mine.hand); }
    { extern s16 wed_say(void); mine.wed = wed_say(); for (i = 0; i < 5; i++) mine.love[i] = RD16(0x80076220u + GIRL[i] * 468u + 4); }
    mine.cue = RD32(PLAYER + 716); memcpy(mine.date, mem(CLOCK), 20); mine.frames = RD32(0x8006C90Cu); memcpy(mine.name, mem(PLAYER), 18);
    { extern void coop_thrown(void); coop_thrown(); }
    if (far_) { flush_(); pic_at = vblank_count; told_ = 0; if (ses) { static int lie = -1; if (lie < 0) lie = getenv("HMBTN_LIE") != 0; if (lie && !timers_turbo && rand() % 4 == 0) { person_t p = mine; int k; for (k = 0; k < 4; k++) ((u8 *)&p)[rand() % sizeof p] = (u8)rand(); net_fast(&p, sizeof p); } else net_fast(&mine, sizeof mine); } } else { post(T_PERSON, &mine, sizeof mine, 0, 0); flush_(); }
    { static int pl = -1; if (pl < 0) pl = getenv("HMBTN_PINGLOG") != 0; if (pl && !timers_turbo) { LARGE_INTEGER c, q; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&q);        /* tests: the same clock in both games, in ms */
      rt_log("ping %.1f b %u me %d,%d,%d %d %08x he %d,%d,%d %d %08x since %u\n", c.QuadPart * 1000.0 / q.QuadPart, vblank_count, mine.at[0], mine.at[2], mine.facing, mine.mode, mine.place, other.at[0], other.at[2], other.facing, other.mode, other.place, since); } }
    { static int nl = -1; if (nl < 0) nl = getenv("HMBTN_NETLOG") != 0; if (nl && mine.count % 60 == 0) { char z[900] = ""; for (i = 0; i < 64; i++) if (kinds[i]) sprintf(z + strlen(z), " %d:%u/%u", i, kinds[i], kinds_n[i]); rt_log("link: sent, kind:bytes/times%s, blank %u\n", z, vblank_count); memset(kinds, 0, sizeof kinds); memset(kinds_n, 0, sizeof kinds_n); } }        /* tests */
    { static int gl_ = -1; if (gl_ < 0) gl_ = getenv("HMBTN_GOLOG") != 0; if (gl_ && vblank_count > 2700) rt_log("go: b %u at %d,%d,%d f %d mode %x anim %d.%d ev %x st %x want %x,%x,%x fade %x/%x glob %08x fl %08x busy %d pend %d place %08x area %u shown %d none %d\n", vblank_count, mine.at[0], mine.at[1], mine.at[2], mine.facing, mine.mode, mine.s.anim, mine.s.frame, RD32(EVENT_MODE), RD32(0x800A047Cu), RD32(0x800A0480u), RD32(0x800A0484u), RD32(0x800A0488u), RD32(0x8005E294u), RD32(0x8005E3CCu), RD32(GLOBAL), mine.flags, mine.busy, RD32(PEND), mine.place, mine.area, mine.shown, mine.none); }        /* tests */
    if (say && mine.count % 30 == 0) rt_log("link: blank %u, I am at %d,%d,%d place %08x area %u, he %d,%d,%d place %08x area %u, %u behind\n", vblank_count, mine.at[0], mine.at[1], mine.at[2], mine.place, mine.area, other.at[0], other.at[1], other.at[2], other.place, other.area, since);
    mine.shown = 0; mine.line = 0;
}
