/* online.c: see online.h. The way itself is net.c, what goes over it link.c. */
#include <windows.h>
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "online.h"
#include "net.h"
#include "second.h"
#include "guard.h"
#include "report.h"
#define PLAYER 0x80071A00u
#define VERSION_ 21                 /* as in link.c: other versions cannot play together */
int port_onlinerouter = 1, port_onlinenear = 1, port_onlineping, port_onlinesmooth = 1, port_onlinereport = 1;
static double held; static int mode, came, left_on, named; static u32 came_at, left_at, copied_at; static char left_name[24]; static const char *last_word;       /* mode: 1 I have invited, 2 I am joining or have joined */

int online_on(void) { return mode != 0; }
int online_guest(void) { return link_role == 2 && link_is_far(); }
static int going(void) { return !mode && online_guest(); }       /* on my way back to the title screen */
static char *plain(char *to, const u16 *n) {       /* the game's letters */
    int i, k = 0; for (i = 0; i < 8 && n[i] < 0xFFE; i++) { u32 c = n[i]; to[k++] = (char)(c < 26 ? 'A' + c : c >= 0x20 && c < 0x3A ? 'a' + c - 0x20 : c >= 0x40 && c < 0x4A ? '0' + c - 0x40 : c == 0xFFD ? ' ' : '-'); }
    while (k && to[k - 1] == ' ') k--; to[k] = 0; if (!k) strcpy(to, "Player"); return to;
}
static const char *way_name(int w) { return w == NET_WAY_HOME ? "Same home network" : w == NET_WAY_RADMIN ? "Radmin VPN" : w == NET_WAY_VPN ? "Private network (VPN)" : "Internet"; }

/* ------------------------------------------------------------ copy and paste. Tests never touch the real one: HMBTN_CLIP=file */
static void clip_set(const char *t) {
    const char *f = getenv("HMBTN_CLIP"); HGLOBAL g; char *p; if (f) { FILE *o = fopen(f, "wb"); if (o) { fputs(t, o); fclose(o); } return; }
    if (port_hidden || !OpenClipboard(platform_hwnd())) return; EmptyClipboard(); if ((g = GlobalAlloc(GMEM_MOVEABLE, strlen(t) + 1)) && (p = GlobalLock(g))) { strcpy(p, t); GlobalUnlock(g); if (!SetClipboardData(CF_TEXT, g)) GlobalFree(g); } CloseClipboard();
}
static int clip_get(char *to, size_t room) {
    const char *f = getenv("HMBTN_CLIP"); HGLOBAL g; char *p; to[0] = 0; if (f) { FILE *o = fopen(f, "rb"); if (o) { to[fread(to, 1, room - 1, o)] = 0; fclose(o); } return to[0] != 0; }
    if (port_hidden || !OpenClipboard(platform_hwnd())) return 0; if ((g = GetClipboardData(CF_TEXT)) && (p = GlobalLock(g))) { snprintf(to, room, "%s", p); GlobalUnlock(g); } CloseClipboard(); return to[0] != 0;
}

/* ------------------------------------------------------------ to begin and to end */
static void stop(void) { if (!mode) return; report_end(); mode = 0; net_stop(); link_close(); named = came = 0; rt_log("online: ended, blank %u\n", vblank_count); }
void online_end(void) { if (mode) { report_end(); mode = 0; net_stop(); } }
static int may(void) { return !mode && !link_role && !port_coop; }
static void why(int r) { last_word = r == NET_OK ? 0 : r == NET_BADCODE ? "That was no code. Copy the whole code first" : r == NET_NOTMINE ? "That reply code belongs to another invitation" : r == NET_NOSOCKET ? "Windows gives the game no network" : "Windows cannot encrypt here"; }
static void invite(void) {
    int r; if (!may()) return; r = net_invite(port_onlinerouter); why(r); if (r != NET_OK) return;
    if (!link_far(1)) { net_stop(); return; } mode = 1; report_begin("I invite a friend"); rt_log("online: invited, blank %u\n", vblank_count);
}
static void joining(int r, int near_) { why(r); if (r == NET_OK) { mode = 2; report_begin(near_ ? "I join a farm found nearby" : "I join with an invite code"); rt_log("online: joining, blank %u\n", vblank_count); } }

/* ------------------------------------------------------------ the page */
static void row_(online_row_t *r, int usable, const char *text, const char *hint, const char *button) { memset(r, 0, sizeof *r); r->usable = usable; snprintf(r->text, sizeof r->text, "%s", text); snprintf(r->hint, sizeof r->hint, "%s", hint ? hint : ""); snprintf(r->button, sizeof r->button, "%s", button); }
int online_asked(void) { u16 n[8]; int w; return mode == 1 && net_asks(n, &w); }
void online_row(int id, online_row_t *r) {
    char a[120], n[24], c[2048]; u16 w8[8]; int s = net_state(), way, how, i; const char *other_way = port_coop ? "Turn off the second player on this PC first" : going() ? "Wait for the title screen" : link_role ? "Not in this window" : 0;
    switch (id) {
    case ON_INVITE:
        if (mode == 1) {
            if (s == NET_ON) { if (link_joined()) snprintf(a, sizeof a, "%s is on your farm.  %s, %d ms", plain(n, other.name), way_name(net_way()), net_ping()); else snprintf(a, sizeof a, "Your friend is connected. Open your farm"); }
            else snprintf(a, sizeof a, "%s", s == NET_OPENING ? "Making your invite code ..." : "Waiting for your friend. If Windows asks, allow it");
            row_(r, 1, "Invite a friend to your farm", a, "Stop");
        } else row_(r, may(), "Invite a friend to your farm", other_way ? other_way : mode ? "You have joined a friend" : last_word && !strncmp(last_word, "Windows", 7) ? last_word : "The friend plays as player two", "Invite");
        return;
    case ON_CODE: { int ok = mode == 1 && net_code(c, sizeof c); row_(r, ok, "Your invite code", ok ? copied_at && vblank_count - copied_at < 240 ? "Copied. Now send it to your friend" : "Only for your friend: your internet address is in it" : "Comes when you invite", "Copy"); return; }
    case ON_REPLY: { int ok = mode == 1 && s != NET_ON; row_(r, ok, "Your friend cannot get in?", !ok ? "Then the friend sends you a reply code" : last_word ? last_word : net_door() == 1 ? "Copy the friend's reply code, then press. Router: open" : "Copy the friend's reply code, then press", "Paste"); return; }
    case ON_ASKS: if (mode == 1 && net_asks(w8, &way)) { char b[64]; plain(n, w8); snprintf(b, sizeof b, "%s wants to join you", n); row_(r, 1, b, way_name(way), "Let in|No"); } else row_(r, 0, "Nobody asks to join", "Friends nearby need no code, they ask you here", "Let in|No"); return;
    case ON_JOIN:
        if (mode == 2) {
            int no = net_refused(); if (s == NET_ON) { if (link_joined()) snprintf(a, sizeof a, "You are on the farm of %s.  %s, %d ms", plain(n, other.name), way_name(net_way()), net_ping()); else snprintf(a, sizeof a, "Connected. The farm opens when your friend plays"); }
            else snprintf(a, sizeof a, "%s", no == NET_NO_BUSY ? "Somebody else is on that farm. Trying again ..." : net_asking() ? "Asking your friend to let you in ..." : online_guest() ? "The connection is gone. Trying again ..." : net_code(c, sizeof c) ? "Looking ... Still nothing? Send the reply code below" : "Looking for your friend ...");
            row_(r, 1, "Join a friend", a, "Leave");
        } else row_(r, may(), "Join a friend", other_way ? other_way : mode ? "You have invited a friend" : last_word ? last_word : "Copy the invite code, then press. Save your own farm first", "Join");
        return;
    case ON_MINE: { int ok = mode == 2 && s != NET_ON && !net_asking() && net_code(c, sizeof c); row_(r, ok, "Your reply code", ok ? copied_at && vblank_count - copied_at < 240 ? "Copied. Now send it to your friend" : "Only needed when you cannot get in" : "Comes while you are joining", "Copy"); return; }
    default:
        i = id - ON_NEAR1; if (may() && port_onlinenear && net_found(i, w8, &way, &how)) { char b[64]; snprintf(b, sizeof b, "The farm of %s", plain(n, w8)); row_(r, how == 0, b, how == NET_NO_VERSION ? "Has another version of the game" : how == NET_NO_BUSY ? "Somebody is there already" : way_name(way), "Join"); }
        else row_(r, 0, i ? "-" : "No farm found nearby", i ? "" : !port_onlinenear ? "Turned off below" : mode ? "Not while you play online" : "Looks in your home network and Radmin VPN", "Join");
    }
}
void online_press(int id, int k) {
    char c[4096]; online_row_t r; online_row(id, &r); if (!r.usable) return; last_word = 0;
    if (id == ON_INVITE) { if (mode == 1) stop(); else invite(); }
    else if (id == ON_CODE || id == ON_MINE) { if (net_code(c, sizeof c)) { clip_set(c); copied_at = vblank_count | 1; } }
    else if (id == ON_REPLY) { k = clip_get(c, sizeof c) ? net_reply(c) : NET_BADCODE; why(k); report(k == NET_OK ? "reply code pasted, it is good" : k == NET_NOTMINE ? "reply code pasted, but it belongs to another invitation" : "reply code pasted, but that was no code"); }
    else if (id == ON_ASKS) { net_let(k == 0); report(k == 0 ? "somebody nearby asked, I let him in" : "somebody nearby asked, I said no"); }
    else if (id == ON_JOIN) { if (mode == 2) stop(); else joining(clip_get(c, sizeof c) ? net_join(c, 0) : NET_BADCODE, 0); }
    else joining(net_join_found(id - ON_NEAR1), 1);
}

/* ------------------------------------------------------------ while it goes on */
void online_came(void) { came = 1; came_at = vblank_count; }
void online_left(const u16 *name) { plain(left_name, name); left_on = 1; left_at = vblank_count; came = 0; }
void online_rules(const u8 *p, u32 n) { int v[256]; if (!online_guest() || n % 4 || n > sizeof v) return; memcpy(v, p, n); menu_rules_set(v, (int)n / 4); }
static void tests(void) {          /* HMBTN_ONLINE=blank:row[.button],...: that button is pressed, as with the mouse; row as in the list in online.h */
    static const char *e; static int on = -1; unsigned b; int id, k, n; if (on < 0) { e = getenv("HMBTN_ONLINE"); on = e != 0; } if (!on) return;
    while (*e && sscanf(e, "%u:%d%n", &b, &id, &n) == 2 && vblank_count >= b) { e += n; k = 0; if (*e == '.') { k = atoi(e + 1); while (*e && *e != ',') e++; } if (*e == ',') e++; { online_row_t r; online_row(id, &r); rt_log("online: test, button %d.%d, %s, blank %u\n", id, k, r.usable ? "pressed" : "not usable", vblank_count); } online_press(id, k);
        if (getenv("HMBTN_ONLINEWAIT") && mode) {        /* tests: nothing goes on before both are there */
            void link_settle(void); char c[2048]; int i; for (i = 0; i < 2000 && mode == 1 && !net_code(c, sizeof c); i++) Sleep(10); if (mode == 1) clip_set(c); for (i = 0; i < 6000 && mode == 2 && net_state() != NET_ON; i++) Sleep(10);
            if (mode == 2 && net_state() == NET_ON && !link_role) link_far(2); link_settle(); } }
}
void online_tick(void) {
    static int begun, seeking = -1; int s; if (!begun) { begun = 1; net_version(VERSION_); seeking = getenv("HMBTN_NETSEEK") != 0; } tests();
    if (vblank_count % 32 == 0) { u16 n[8]; int i; for (i = 0; i < 8; i++) n[i] = (u16)RD16(PLAYER + (u32)i * 2); if (n[0] == 0 && n[1] == 0) n[0] = 0xFFFF; if (link_role != 2) net_name(n); }
    net_local(port_onlinenear); net_seek(!mode && !link_role && port_onlinenear && (menu_online() || seeking));
    if (link_role != 2) menu_rules_back();
    if (mode) report_tick(mode, way_name(net_way()), held);
    if (mode == 2) {
        int no = net_refused(); s = net_state();
        if (s != NET_ON && (no == NET_NO_DECLINED || no == NET_NO_VERSION)) { stop(); last_word = no == NET_NO_DECLINED ? "Your friend has said no" : "The two games are of different versions"; }
        else if (s == NET_ON && !link_role) { link_far(2); rt_log("online: his farm is open, blank %u\n", vblank_count); }
    }
    if (mode == 1 && link_joined() && vblank_count % 30 == 0) { static int told[256], ntold; static u32 to; int v[256], n = menu_rules(v, 256); if (to != net_session() || n != ntold || memcmp(v, told, (size_t)n * 4)) { to = net_session(); ntold = n; memcpy(told, v, (size_t)n * 4); link_post(L_RULES, v, (u32)n * 4); } }
    if (vblank_count % 15 == 0 && menu_online()) { static u32 was; u32 h = 2166136261u; int i, k; online_row_t r; for (i = 0; i <= ON_NEAR3; i++) { online_row(i, &r); for (k = 0; k < (int)sizeof r; k++) h = (h ^ ((u8 *)&r)[k]) * 16777619u; } if (h != was) { was = h; menu_again(); } }
    { static int log_ = -1; if (log_ < 0) log_ = getenv("HMBTN_NETLOG") != 0; if (log_ > 0 && mode && vblank_count % 60 == 0) { extern void net_look(char *); char z[300]; net_look(z); rt_log("net: %s, blank %u\n", z, vblank_count); } if (log_ && mode && vblank_count % 120 == 0) rt_log("online: state %d, way %d, door %d, strict %d, refused %d, ping %d, lost %d, quiet %u, blank %u\n", net_state(), net_way(), net_door(), net_strict(), net_refused(), net_ping(), net_loss(), net_quiet(), vblank_count); }
}
int online_note(int k, char *t) {   /* only letters, numbers and blanks: the game's own */
    char n[24]; u16 w8[8]; int way; if (!mode) return 0;
    if (came && other.name[0] < 0xFFE && other.farm) { named = 1; came = 0; came_at = vblank_count; }
    if (mode == 1 && net_asks(w8, &way) && !k--) { sprintf(t, "%s wants to join you   Press F1", plain(n, w8)); return 1; }
    if (link_up() && net_quiet() > 3000 && !k--) { sprintf(t, "No word from %s", plain(n, other.name)); return 1; }
    if (named && vblank_count - came_at < 300 && link_joined() && !k--) { sprintf(t, link_role == 1 ? "%s is here" : "On the farm of %s", plain(n, other.name)); return 1; }
    if (left_on && vblank_count - left_at < 300 && !k--) { sprintf(t, "%s has left", left_name); return 1; }
    if (port_onlineping && link_joined() && !k--) { sprintf(t, "%d ms", net_ping()); return 1; }
    return 0;
}

/* ------------------------------------------------------------ the other player without hiccups: what comes over the internet comes now early, now late. He is drawn as late as the
 * later ones come, so that there is always a next place to walk to; how much that is follows the way of the last two seconds. Only the drawing: all that counts goes on at once */
#define RING 64
static struct { person_t p; double at, lag; } ring[RING]; static u32 nring;
static double blanks(void) { return (double)SDL_GetPerformanceCounter() * 60 / (double)SDL_GetPerformanceFrequency(); }
void online_seen(const person_t *p, float ago) {        /* ago: ms since it was here */
    static u32 soon_; if (p->soon) soon_ = p->clock; else if ((s32)(p->clock - soon_) < 8 && (s32)(p->clock - soon_) >= 0) return;        /* that picture was told of already */
    if (timers_turbo) nring = 0;       /* tests */
    double t = blanks() - ago * 0.06, lag = t - p->clock; if (nring && fabs(lag - ring[(nring - 1) % RING].lag) > 40) nring = 0;
    ring[nring % RING].p = *p; ring[nring % RING].at = t; ring[nring++ % RING].lag = lag;
}
const person_t *online_smooth(const person_t *now) {
    static person_t q; static double off; double t = blanks(), l[RING], low, want, play, ta = -1e18, tb = 1e18, tz = -1e18; int n = 0, i, k; const person_t *a = 0, *b = 0, *z = 0;
    { double d = t - vblank_count; if (fabs(d - off) > 3) off = d; else off += (d - off) * 0.05; t = vblank_count + off; }        /* the pictures come evenly, even when this is reached now sooner, now later */
    if (!port_onlinesmooth || nring < 8) return now;
    for (i = 0; i < RING && (u32)i < nring; i++) if (t - ring[i].at < 90) { double v = ring[i].lag; for (k = n++; k > 0 && l[k - 1] > v; k--) l[k] = l[k - 1]; l[k] = v; }
    if (n < 8) return now; low = l[0]; want = l[(n - 1) * 85 / 100] - low; if (want > 9) want = 9; held += (want - held) * (want > held ? 0.25 : 0.06); play = t - low - held;
    for (i = 0; i < RING && (u32)i < nring; i++) { double c = ring[i].p.clock; if (c <= play && c > ta) { ta = c; a = &ring[i].p; } if (c > play && c < tb) { tb = c; b = &ring[i].p; } }
    if (!a) return now; for (i = 0; i < RING && (u32)i < nring; i++) { double c = ring[i].p.clock; if (c < ta && c > tz) { tz = c; z = &ring[i].p; } }
    q = *a;
    if (b && b->place == a->place && tb - ta < 30) { double f = (play - ta) / (tb - ta); for (k = 0; k < 3; k++) if (abs(b->at[k] - a->at[k]) > 60 * (tb - ta)) return &q; for (k = 0; k < 3; k++) q.at[k] = a->at[k] + (s32)lround((b->at[k] - a->at[k]) * f); }
    else if (!b && z && z->place == a->place && a->facing == z->facing && ta - tz < 9) {       /* the next word is late: he goes on for a moment as he went */
        double f = (play - ta < 4 ? play - ta : 4) / (ta - tz); if (f < 0) f = 0; for (k = 0; k < 3; k++) if (abs(a->at[k] - z->at[k]) > 60 * (ta - tz)) return &q; for (k = 0; k < 3; k += 2) q.at[k] = a->at[k] + (s32)lround((a->at[k] - z->at[k]) * f);
    }
    { static int log_ = -1; if (log_ < 0) log_ = getenv("HMBTN_SMOOTHLOG") != 0; if (log_) rt_log("smooth: %d %d raw %d %d held %.1f blank %u at %.1f\n", q.at[0], q.at[2], now->at[0], now->at[2], held, vblank_count, t / 0.06); }
    return &q;
}
