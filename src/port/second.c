/* The second player's game on the same computer: this program once more, in the folder player2,
 * joined to this one (link.c). Both share the screen, and each has a controller of his own. */
#include <winsock2.h>
#include <windows.h>
#include <direct.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#include "second.h"

int port_coop, port_coopview, port_cooppads, port_coopsound = 1, port_first = 1;
typedef struct { int pads, sound, view, x, y, w, h; } setup_t;
static setup_t now_; static int on, told, placed, front = -1; static DWORD his_pid; static HANDLE job, his; static u32 since;
static char disc[1024]; static RECT before; static int full_before;
int ini_int(const char *name, int def);

void second_disc(const char *path) { if (!GetFullPathNameA(path, sizeof disc, disc, 0)) disc[0] = 0; }
int second_on(void) { return on; }

/* ------------------------------------------------------------ the windows */
static int hidden(void) { return port_hidden && !getenv("HMBTN_PLACETEST"); }        /* tests: a hidden window gets its place too */
static HWND me(void) { return platform_hwnd(); }
static HWND fore(void) {      /* the window in front; tests: on a desktop nobody sees Windows has none, there build/desk/deskrun.c says which one it is */
    static volatile HWND *m; static int t = -1; if (t < 0) { t = getenv("HMBTN_FRONTMAP") != 0; if (t) { HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, getenv("HMBTN_FRONTMAP")); m = h ? MapViewOfFile(h, FILE_MAP_READ, 0, 0, 8) : 0; } }
    return m ? *m : GetForegroundWindow();
}
static DWORD in_front(void) { DWORD p = 0; HWND f = fore(); if (f) GetWindowThreadProcessId(f, &p); return p; }
static void place(const setup_t *s) { if (!hidden()) platform_place(s->view < 2, s->x, s->y, s->w, s->h); if (getenv("HMBTN_PLACETEST")) { RECT r, c; GetWindowRect(me(), &r); GetClientRect(me(), &c); rt_log("second: placed at %ld,%ld to %ld,%ld, picture %ldx%ld\n", r.left, r.top, r.right, r.bottom, c.right, c.bottom); } placed = 1; front = -1; }
static void share_screen(void) {    /* who gets which half */
    MONITORINFO mi = { sizeof mi }; RECT r; HWND h = me(); int half; setup_t s = { port_cooppads, port_coopsound, port_coopview };
    if (h) { GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi); } else SetRect(&mi.rcMonitor, 0, 0, 1920, 1080), mi.rcWork = mi.rcMonitor;
    r = s.view < 2 ? mi.rcMonitor : mi.rcWork; s.x = r.left; s.y = r.top; s.w = r.right - r.left; s.h = r.bottom - r.top;
    if (s.view == 1) { half = s.h / 2; s.h = half; now_ = s; now_.y += half; } else { half = s.w / 2; s.w = half; if (s.view == 2 && s.h > half * 3 / 4 + 80) { s.y += (s.h - half * 3 / 4 - 80) / 2; s.h = half * 3 / 4 + 80; } now_ = s; now_.x += half; }
    place(&s);
}

/* ------------------------------------------------------------ his program */
static void end_(void) {
    if (!on) return;
    on = told = 0; if (his) { TerminateProcess(his, 0); WaitForSingleObject(his, 2000); CloseHandle(his); his = 0; } if (job) { CloseHandle(job); job = 0; }
    link_close(); his_pid = 0; if (placed && !hidden()) platform_unplace(&before, full_before); if (getenv("HMBTN_PLACETEST")) { RECT r; GetWindowRect(me(), &r); rt_log("second: back at %ld,%ld to %ld,%ld\n", r.left, r.top, r.right, r.bottom); } placed = 0; rt_log("second: his game is closed\n");
}
static void set_(const char *n, const char *v) { SetEnvironmentVariableA(n, v); }
static int begin(void) {
    char exe[1024], line[1100], t[32]; STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi; JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; int ok, port; const char *in2 = getenv("HMBTN_INPUT2"), *shots = getenv("HMBTN_SHOTS2");
    if (link_role) return 0;
    if (!(port = link_open(1, 0))) { rt_log("second: no room for a second player\n"); return 0; }
    _mkdir("player2"); _mkdir("player2/memcards"); CopyFileA("hmbtn.ini", "player2/hmbtn.ini", FALSE);        /* it looks as his does */
    GetModuleFileNameA(0, exe, sizeof exe); snprintf(line, sizeof line, "\"%s\"", exe);
    if (placed == 0 && !hidden()) { full_before = platform_full(0); if (full_before) platform_full(1); GetWindowRect(me(), &before); }
    sprintf(t, "%d", port); set_("HMBTN_LINKPORT", t); set_("HMBTN_LINK", "guest"); sprintf(t, "%lu", GetCurrentProcessId()); set_("HMBTN_SECOND", t); set_("HMBTN_DISC", disc);
    set_("HMBTN_FULLSCREEN", "0"); set_("HMBTN_COOP", "0"); set_("HMBTN_NATURE", "0"); set_("HMBTN_INPUT", in2); if (shots) set_("HMBTN_SHOTS", shots); set_("HMBTN_KEYS", 0); set_("HMBTN_WAV", getenv("HMBTN_WAV2"));
    job = CreateJobObjectA(0, 0); memset(&li, 0, sizeof li); li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE; if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    ok = CreateProcessA(exe, line, 0, 0, FALSE, CREATE_SUSPENDED, 0, "player2", &si, &pi);
    set_("HMBTN_LINK", getenv("HMBTN_LINK")); set_("HMBTN_SECOND", 0); set_("HMBTN_INPUT", getenv("HMBTN_INPUT")); set_("HMBTN_KEYS", getenv("HMBTN_KEYS")); set_("HMBTN_NATURE", getenv("HMBTN_NATURE")); set_("HMBTN_COOP", getenv("HMBTN_COOP")); set_("HMBTN_FULLSCREEN", getenv("HMBTN_FULLSCREEN")); set_("HMBTN_WAV", getenv("HMBTN_WAV"));
    if (!ok) { rt_log("second: his game does not start (%lu)\n", GetLastError()); if (job) CloseHandle(job); job = 0; link_close(); return 0; }
    if (job) AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(pi.hThread); his = pi.hProcess; his_pid = pi.dwProcessId; on = 1; told = 0;
    rt_log("second: his game starts, port %d\n", port); share_screen(); return 1;
}

/* every vertical blank */
void second_tick(void) {
    static int view = -1, pads = -1, sound = -1; int f;
    if (his_pid && !port_first) {                    /* this is his game */
        if (link_up()) since = 0; else if (++since > 600) { rt_log("second: the first player's game is gone\n"); exit(0); }
    } else {
        if (port_coop && !on) { extern int online_on(void); if (online_on() || link_role || !begin()) { port_coop = 0; menu_again(); } }
        else if (!port_coop && on) end_();
        if (on && WaitForSingleObject(his, 0) == WAIT_OBJECT_0) { port_coop = 0; end_(); ini_save("coop", 0); menu_again(); }        /* he has closed his window */
        if (on && (view != port_coopview || pads != port_cooppads || sound != port_coopsound)) { if (view != port_coopview && view >= 0) share_screen(); view = port_coopview; pads = port_cooppads; sound = port_coopsound; now_.pads = pads; now_.sound = sound; told = 0; }
        if (on && !told && link_up()) { told = 1; link_post(L_SETUP, &now_, sizeof now_); if (!port_hidden) SetForegroundWindow(me()); }
        if (!on || !link_up()) told = 0;
    }
    if (placed && !port_hidden && port_coopview < 2 && (on || !port_first)) {      /* above everything while one of the two is played, not otherwise */
        DWORD p = in_front(); f = p && (p == GetCurrentProcessId() || p == his_pid); if (f != front) { front = f; SetWindowPos(me(), f ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    } else if (!on && port_first && front == 1) { front = -1; if (!port_hidden) SetWindowPos(me(), HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
}
void second_hear(const u8 *p, u32 n) {        /* what the first player's window says */
    setup_t s; if (n != sizeof s || port_first) return; memcpy(&s, p, n); port_cooppads = s.pads; port_coopsound = s.sound; port_coopview = s.view; if (!placed || memcmp(&s.view, &now_.view, sizeof s - 8)) place(&s); now_ = s;
    rt_log("second: controllers %s, sound %s, window %d,%d %dx%d\n", s.pads ? "swapped" : "as they are", s.sound ? "on" : "off", s.x, s.y, s.w, s.h);
}
void second_init(void) { const char *t = getenv("HMBTN_SECOND"); if (t) { his_pid = strtoul(t, 0, 10); port_first = 0; } }

/* ------------------------------------------------------------ whose controller, whose keys */
int second_plays(int nth, int of) {        /* the nth of all controllers: mine? */
    int one = of > 1 ? port_cooppads : port_cooppads ? 0 : -1, two = of > 1 ? !port_cooppads : port_cooppads ? -1 : 0;
    if (!on && port_first) return 1;
    return nth == (port_first ? one : two);
}
int second_keys(int of) {           /* 0 not mine, 1 while this window is in front, 2 while one of the two is in front */
    if (!on && port_first) return 1;
    if (!of) return 1;
    return port_first == !(of == 1 && port_cooppads) ? 2 : 0;
}
int second_front(void) { DWORD p = in_front(); char c[32] = ""; HWND f = fore(); if (!p || (p != GetCurrentProcessId() && p != his_pid)) return 0; GetClassNameA(f, c, sizeof c); return strcmp(c, "hmbtn_settings") != 0; }
