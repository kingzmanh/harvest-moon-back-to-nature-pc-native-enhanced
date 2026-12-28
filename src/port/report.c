/* The report about playing online, for finding out later what was wrong with a connection: what the computer found out
 * about its own way out, why the two do not find each other, and once a minute how good the line is. See report.h. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL.h>
#include "online.h"
#include "net.h"
#include "report.h"
#define FILE_ "online_report.txt"
#define MOST 200000                 /* bytes; the older half goes then */

static int on, was_on, told_side, told_line, wait_i, knocked; static u32 t0, on_at, lost_at, minute, session, blank0, slow_ms, last_tick; static double held_sum; static u32 held_n;
static net_told_t sum, all;         /* since the last line; the whole time together */

static void put(const char *fmt, ...) {
    FILE *f; time_t t = time(0); struct tm *m = localtime(&t); va_list a; if (!port_onlinereport || !(f = fopen(FILE_, "a"))) return;
    if (m) fprintf(f, "%02d:%02d:%02d  ", m->tm_hour, m->tm_min, m->tm_sec); va_start(a, fmt); vfprintf(f, fmt, a); va_end(a); fputc('\n', f); fclose(f);
}
static void shorten(void) {
    FILE *f = fopen(FILE_, "rb"); long n; char *b, *p; if (!f) return; fseek(f, 0, SEEK_END); n = ftell(f);
    if (n > MOST && (b = malloc(MOST / 2 + 1))) { fseek(f, n - MOST / 2, SEEK_SET); n = (long)fread(b, 1, MOST / 2, f); b[n] = 0; fclose(f); p = strchr(b, '\n'); if (p && (f = fopen(FILE_, "wb"))) { fwrite(p + 1, 1, (size_t)(b + n - p - 1), f); fclose(f); } free(b); return; }
    fclose(f);
}
static void add(net_told_t *a, const net_told_t *b) {
    if (b->pings) { if (!a->pings || b->ping_min < a->ping_min) a->ping_min = b->ping_min; if (b->ping_max > a->ping_max) a->ping_max = b->ping_max; } a->pings += b->pings; a->ping_sum += b->ping_sum; a->ping_step += b->ping_step;
    a->due += b->due; a->came += b->came; a->again += b->again; a->in += b->in; a->out += b->out; a->holes += b->holes; if (b->silent > a->silent) a->silent = b->silent;
    a->knocks += b->knocks; a->strange += b->strange; a->back += b->back; if (b->why) a->why = b->why; if (b->waits > a->waits) a->waits = b->waits;
}
static net_told_t ask(void) { net_told_t n; net_tell(&n); add(&sum, &n); return n; }
static double lost(const net_told_t *s) { return s->due > s->came ? 100.0 * (s->due - s->came) / s->due : 0; }
static void line(const char *what, const net_told_t *s, u32 ms) {
    if (!s->pings || ms < 500) return;
    put("%s: ping %.0f ms (%.0f to %.0f, uneven by %.0f), lost %.1f %%, longest silence %u ms, %u silences over 250 ms, sent again %u, %.0f KB/s in, %.0f KB/s out", what, s->ping_sum / s->pings / 10, s->ping_min / 10.0, s->ping_max / 10.0, s->pings > 1 ? s->ping_step / (s->pings - 1) / 10 : 0, lost(s), s->silent, s->holes, s->again, s->in / 1.024 / ms, s->out / 1.024 / ms);
}
static void minute_over(u32 t) {
    u32 ms = t - minute; if (ms >= 1000) { line("line", &sum, ms); put("game: %.1f pictures a second, longest hold-up %u ms, the friend is smoothed by %.0f ms%s", (vblank_count - blank0) * 1000.0 / ms, slow_ms, held_n ? held_sum / held_n * 1000 / 60 : 0, sum.waits > 100000 ? ", much is waiting to be sent" : ""); }
    add(&all, &sum); memset(&sum, 0, sizeof sum); minute = t; blank0 = vblank_count; slow_ms = 0; held_sum = held_n = 0;
}
static void apart(u32 t) {
    static const char *const WHY[] = { "unknown", "the friend has left", "no word from the friend for 20 seconds", "the friend's game began again", "too much was waiting to be sent", "this game let go" };
    u32 s; int why; minute_over(t); why = all.why; s = (t - on_at) / 1000; put("APART after %u min %02u s: %s", s / 60, s % 60, on ? WHY[why > 0 && why < 6 ? why : 0] : "I have stopped"); line("in all", &all, t - on_at); memset(&all, 0, sizeof all); was_on = 0; lost_at = t; wait_i = 0;
}
static void side(const net_told_t *n, int mode) {
    if (told_side) return; told_side = 1;
    if (!n->code) { put("my side: %s; home networks %d, Radmin %d, other VPN %d", n->air == 2 ? "Wi-Fi" : n->air ? "cable" : "cable or Wi-Fi unknown", n->home, n->radmin, n->vpn); return; }       /* together before my addresses were known */
    put("my side: %s; addresses on the internet: %d old (IPv4), %d new (IPv6); %d of %d helpers answered; home networks %d, Radmin %d, other VPN %d", n->air == 2 ? "Wi-Fi" : n->air ? "cable" : "cable or Wi-Fi unknown", n->old_, n->new_, n->answered, n->asked, n->home, n->radmin, n->vpn);
    put("my router: %s%s", n->door == 1 ? "has opened the way in" : n->door ? "has opened, but there is another router behind it" : mode == 1 ? "has not opened the way in" : "was not asked, only the inviting game asks", n->strict ? "; strict (another number for every way out)" : "");
}
void report(const char *l) { if (on) put("%s", l); }
void report_begin(const char *how) {
    time_t t = time(0); struct tm *m = localtime(&t); char d[32] = ""; if (m) strftime(d, sizeof d, "%Y-%m-%d", m);
    if (port_onlinereport) { FILE *f; shorten(); f = fopen(FILE_, "a"); if (f) { fputc('\n', f); fclose(f); } } put("===== %s, %s", d, how);
    on = 1; { static int once; if (!once) { once = 1; atexit(report_end); } }        /* however the game ends */
    was_on = told_side = wait_i = knocked = 0; session = 0; t0 = lost_at = last_tick = SDL_GetTicks(); memset(&sum, 0, sizeof sum); memset(&all, 0, sizeof all);
}
void report_end(void) { if (!on) return; ask(); on = 0; if (was_on) apart(SDL_GetTicks()); else put("I have stopped, nobody was there"); }
void report_tick(int mode, const char *way, double held) {
    static const u16 WAITS[] = { 10, 30, 60, 120, 300 }; u32 t = SDL_GetTicks(), after; int s, now; net_told_t n; if (!on) return;
    if (t - last_tick > slow_ms) slow_ms = t - last_tick; last_tick = t; s = net_state(); now = s == NET_ON; if (was_on) { held_sum += held; held_n++; }
    if (was_on && now && net_session() != session) { ask(); apart(t); }
    if (now && !was_on) {
        n = ask(); side(&n, mode); memset(&sum, 0, sizeof sum); was_on = 1; told_line = 0; session = net_session(); on_at = minute = t; blank0 = vblank_count; slow_ms = 0; held_sum = held_n = 0;
        put("TOGETHER after %.1f s, way: %s%s", (t - lost_at) / 1000.0, way, strcmp(way, "Internet") ? "" : n.six ? " (new addresses, IPv6)" : " (old addresses, IPv4)");
    } else if (!now && was_on) { ask(); apart(t); }
    if (was_on) { if (t - minute >= (told_line ? 60000u : 10000u)) { told_line = 1; ask(); minute_over(t); }        /* the first one soon */ }
    else if (vblank_count % 30 == 0 || t - lost_at >= 1000) {
        static u32 looked; if (t - looked < 500) return; looked = t; n = ask();
        if (n.code) side(&n, mode);
        if (!knocked && (sum.knocks || sum.back)) { knocked = 1; put(mode == 1 ? "somebody with the right code knocks" : "the friend's game is heard"); }
        after = (t - lost_at) / 1000; if (after >= (wait_i < 5 ? WAITS[wait_i] : 600u * (u32)(wait_i - 4))) {
            int no = net_refused(); wait_i++; if (mode == 1 && !n.at_out && !n.at_home && !n.at_vpn) put("nobody after %u s: knocks with the right code %d, with another code %d", after, sum.knocks, sum.strange);
            else put("not together after %u s: I knock at %d internet, %d home and %d VPN addresses; heard from the friend %d, with another code %d%s", after, n.at_out, n.at_home, n.at_vpn, mode == 1 ? sum.knocks : sum.back, sum.strange, no == NET_NO_BUSY ? "; somebody else is on that farm" : no == NET_NO_VERSION ? "; the two games are of different versions" : no == NET_NO_DECLINED ? "; the friend said no" : net_asking() ? "; waiting to be let in" : "");
        }
    }
}
