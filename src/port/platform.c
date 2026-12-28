/* The PC side: an SDL window showing the console's display, the sound
 * device and the keyboard / game controller. */
#include <windows.h>
#include <time.h>
#include <SDL.h>
#include "port.h"
#include "glr.h"
#include "menu.h"
#include "second.h"
#include <SDL_syswm.h>
int port_graphics_card = 1;      /* hmbtn.ini graphics_card = 0: the processor draws, as before */

int platform_quit;
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int tex_w, tex_h;
static SDL_AudioDeviceID audio_dev;
#define PADS 8
static SDL_GameController *pads[PADS];      /* every one that is connected; they all play */
static int used;                            /* the one touched last: it shakes */
int port_hidden, port_fullscreen;
static u32 *frame; static size_t frame_n;            /* the picture, up to 640 x 480 times the scale */
#define FRAME_W (640 * gpu_scale)
#define FRAME_H (512 * gpu_scale)
static void capture_frame(void);
static void frame_room(void) { size_t n = (size_t)FRAME_W * FRAME_H; if (n > frame_n) { free(frame); frame = (u32 *)malloc(n * 4); frame_n = n; } }

/* HMBTN_WAV=file.wav: also record what goes to the speakers */
static FILE *wav;
static u32 wav_bytes;
static void wav_header(void) {
    u32 v; u16 h;
    fseek(wav, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, wav); v = 36 + wav_bytes; fwrite(&v, 4, 1, wav); fwrite("WAVEfmt ", 1, 8, wav);
    v = 16; fwrite(&v, 4, 1, wav); h = 1; fwrite(&h, 2, 1, wav); h = 2; fwrite(&h, 2, 1, wav);
    v = 44100; fwrite(&v, 4, 1, wav); v = 44100 * 4; fwrite(&v, 4, 1, wav);
    h = 4; fwrite(&h, 2, 1, wav); h = 16; fwrite(&h, 2, 1, wav);
    fwrite("data", 1, 4, wav); fwrite(&wav_bytes, 4, 1, wav);
    fseek(wav, 0, SEEK_END);
}

/* sound: spu.c mixes a vertical blank at a time into this ring; the device
 * plays from it, about 50 ms behind. When the two clocks drift apart a sample
 * is dropped or repeated now and then. */
#define RING 16384
static s16 ring[RING * 2];
static SDL_atomic_t ring_w, ring_r;
void platform_audio(const s16 *pcm, int frames) {
    int w = SDL_AtomicGet(&ring_w), fill = w - SDL_AtomicGet(&ring_r), i;
    if (wav) {
        fwrite(pcm, 4, frames, wav);
        wav_bytes += frames * 4;
        if ((wav_bytes & 0x3FFFF) < (u32)frames * 4) { wav_header(); fflush(wav); }
    }
    if (!audio_dev || fill > RING - 2 * frames) return;
    if (fill > 4096 && frames > 1) frames--;          /* too far ahead: one less */
    for (i = 0; i < frames; i++, w++) { ring[(w & (RING - 1)) * 2] = pcm[i * 2]; ring[(w & (RING - 1)) * 2 + 1] = pcm[i * 2 + 1]; }
    if (fill < 1024) { ring[(w & (RING - 1)) * 2] = pcm[frames * 2 - 2]; ring[(w & (RING - 1)) * 2 + 1] = pcm[frames * 2 - 1]; w++; }
    SDL_AtomicSet(&ring_w, w);
}
static void audio_cb(void *ud, Uint8 *stream, int len) {
    s16 *o = (s16 *)stream;
    int n = len / 4, r = SDL_AtomicGet(&ring_r), fill = SDL_AtomicGet(&ring_w) - r, i;
    static int started;
    (void)ud;
    if (!started) { if (fill < 2048) { memset(stream, 0, len); return; } started = 1; }
    if (fill < n) { memset(stream, 0, len); n = fill; started = 0; }
    for (i = 0; i < n; i++, r++) { o[i * 2] = ring[(r & (RING - 1)) * 2]; o[i * 2 + 1] = ring[(r & (RING - 1)) * 2 + 1]; }
    SDL_AtomicSet(&ring_r, r);
    if (!port_first && !port_coopsound) memset(stream, 0, len);
}

int platform_init(void) {
    SDL_AudioSpec want, have;
    if (port_hidden) { if (!port_graphics_card) SDL_setenv("SDL_VIDEODRIVER", "dummy", 1); SDL_setenv("SDL_AUDIODRIVER", "dummy", 1); }
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");       /* else a window that came up without the focus has no controller; pads_on() decides */
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1"); SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");       /* hmbtn.rc */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        rt_log("SDL_Init: %s\n", SDL_GetError());
        return 0;
    }
    if (port_graphics_card) glr_attributes();
again:
    win = SDL_CreateWindow("Harvest Moon: Back to Nature", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           1280, port_graphics_card && port_widescreen ? 720 : 960, (port_graphics_card ? SDL_WINDOW_OPENGL : 0) | (port_hidden ? SDL_WINDOW_HIDDEN : 0) | SDL_WINDOW_RESIZABLE | (port_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!win && port_graphics_card) { rt_log("window: %s\n", SDL_GetError()); port_graphics_card = 0; goto again; }
    if (!win) { rt_log("window: %s\n", SDL_GetError()); return 0; }
    { int w, h; if (getenv("HMBTN_WINDOW") && sscanf(getenv("HMBTN_WINDOW"), "%dx%d", &w, &h) == 2) SDL_SetWindowSize(win, w, h); }     /* tests: another window size */
    if (port_graphics_card) {
        if (glr_init(win)) { gpu_hd = 1; goto audio; }
        rt_log("no OpenGL 4.5: the processor draws\n");
        SDL_DestroyWindow(win); port_graphics_card = 0; goto again;
    }
    if (port_hidden && port_hidden != 2) goto audio;     /* 2: tests the display code too, on SDL's dummy screen */
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_RenderSetLogicalSize(ren, 640, 480);   /* 4:3, whatever the display mode */
audio:
    menu_init(win);
    memset(&want, 0, sizeof want);
    want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512;
    want.callback = audio_cb;
    if (getenv("HMBTN_WAV") && (wav = fopen(getenv("HMBTN_WAV"), "wb"))) wav_header();
    audio_dev = port_hidden ? 0 : SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (audio_dev) SDL_PauseAudioDevice(audio_dev, 0);
    else if (!port_hidden) rt_log("audio: %s\n", SDL_GetError());
    return 1;
}

/* HMBTN_SHOTS=n: a screenshot every n vertical blanks (shot_NNNNN.bmp) */
static void write_bmp(const char *path, const u32 *px, int w, int h) {
    FILE *f = fopen(path, "wb");
    u32 sz = 54 + w * h * 4, v;
    int y;
    if (!f) return;
    fwrite("BM", 1, 2, f); fwrite(&sz, 4, 1, f); v = 0; fwrite(&v, 4, 1, f); v = 54; fwrite(&v, 4, 1, f);
    v = 40; fwrite(&v, 4, 1, f); fwrite(&w, 4, 1, f); fwrite(&h, 4, 1, f);
    v = 1 | (32 << 16); fwrite(&v, 4, 1, f); v = 0; fwrite(&v, 4, 1, f);
    v = w * h * 4; fwrite(&v, 4, 1, f); v = 2835; fwrite(&v, 4, 1, f); fwrite(&v, 4, 1, f);
    v = 0; fwrite(&v, 4, 1, f); fwrite(&v, 4, 1, f);
    for (y = h - 1; y >= 0; y--) fwrite(px + (size_t)y * w, 4, w, f);
    fclose(f);
}

void platform_present(void) {
    int w, h;
    static int shots = -1;
    static u32 last_shot;
    if (shots < 0) shots = getenv("HMBTN_SHOTS") ? atoi(getenv("HMBTN_SHOTS")) : 0;
    { extern int gpu_skip; u32 to = shots > 0 ? shots - vblank_count % shots : 99; gpu_skip = timers_turbo && !getenv("HMBTN_DRAWALL") && to > 8 && to != (u32)shots && shots > 0; }
    { static int to = -1; if (to < 0) to = getenv("HMBTN_SHOTTO") ? atoi(getenv("HMBTN_SHOTTO")) : 0; if (to && vblank_count > (u32)to) { fflush(NULL); _Exit(0); } }        /* tests end by themselves */
    { static int from = -1; if (from < 0) from = getenv("HMBTN_SHOTFROM") ? atoi(getenv("HMBTN_SHOTFROM")) : 0; if (vblank_count < (u32)from) { extern int gpu_skip; gpu_skip = timers_turbo && vblank_count + 100 < (u32)from; last_shot = vblank_count; if (port_hidden) return; } }
    if (port_hidden && !(shots > 0 && vblank_count / shots != last_shot / shots)) return;
    if (gpu_hd) gpu_hd_flush();
    if (gpu_gl && !gpu.disp_rgb24 && !(shots > 0 && vblank_count / shots != last_shot / shots)) { if (port_hidden != 1) glr_present(0, 0, 0); return; }
    frame_room();
    if (!gpu_hd || !gpu_render_display_hd(frame, FRAME_W, FRAME_H, &w, &h)) gpu_render_display(frame, FRAME_W, FRAME_H, &w, &h);
    if (w <= 0 || h <= 0) return;
    if (shots > 0 && vblank_count / shots != last_shot / shots) {
        char name[64];
        last_shot = vblank_count;
        snprintf(name, sizeof name, "shot_%05u.bmp", vblank_count);
        write_bmp(name, frame, w, h);
        rt_log("shot %s: %dx%d rgb24=%d disp %d,%d on=%d\n", name, w, h, gpu.disp_rgb24, gpu.disp_x, gpu.disp_y, gpu.disp_on);
    }
    if (gpu_gl) { if (port_hidden != 1) glr_present(gpu.disp_rgb24 ? frame : 0, w, h); return; }
    if (port_hidden && !ren) return;
    if (!tex || w != tex_w || h != tex_h) {
        if (tex) SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, w, h);
        tex_w = w; tex_h = h;
    }
    SDL_UpdateTexture(tex, NULL, frame, w * 4);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
}

/* ---------------------------------------------------------------- controllers */
static int virtual_pad = -1;                /* tests: the number of a controller that only SDL knows */
static void pad_added(int index) {
    int i, id = SDL_JoystickGetDeviceInstanceID(index);
    if (port_hidden && !SDL_JoystickIsVirtual(index)) return;       /* a test leaves the player's own alone */
    for (i = 0; i < PADS; i++) if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) return;
    for (i = 0; i < PADS && pads[i]; i++) ;
    if (i == PADS) return;
    pads[i] = SDL_GameControllerOpen(index);
    if (pads[i]) { rt_log("controller %d: %s\n", i, SDL_GameControllerName(pads[i])); used = i; } else rt_log("controller: %s\n", SDL_GetError());
}
static void pad_removed(int id) {
    int i;
    for (i = 0; i < PADS; i++) if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) { SDL_GameControllerClose(pads[i]); pads[i] = 0; rt_log("controller %d is gone\n", i); }
}
/* not while he is in another program; but a window that has not been clicked yet counts */
static int pads_on(void) {
    static int been; int now = (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
    been |= now;
    return now || !been;
}
/* two players: which of all controllers is the nth pads[]; both games count them in the same order */
static int pads_all(void) { int i, n = 0; for (i = 0; i < PADS; i++) n += pads[i] != 0; return n; }
static int two[2] = { -1, -1 };              /* tests: two controllers that only SDL knows */
static const char *pad_path(int i) { const char *p = SDL_GameControllerPath(pads[i]); int id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])); return p ? p : id == two[0] && id >= 0 ? "a" : id == two[1] && id >= 0 ? "b" : ""; }
static int pad_place(int i) {
    int j, at = 0; const char *a = pad_path(i), *b;
    for (j = 0; j < PADS; j++) if (j != i && pads[j]) { int d; b = pad_path(j); d = strcmp(b, a); if (d < 0 || (!d && j < i)) at++; }
    return at;
}
/* one of the two has gone out: the other one stays with the player who has had it (0 or 1: which of the two it was; -1: there have never been two) */
static int pad_left(void) {
    static char was[2][300]; int i, k, n = pads_all();
    if (n == 2) { for (i = 0; i < PADS; i++) if (pads[i] && !*pad_path(i)) return -1;
        for (i = 0; i < PADS; i++) if (pads[i]) snprintf(was[pad_place(i) & 1], sizeof was[0], "%s", pad_path(i)); return -1; }
    if (n == 1) for (i = 0; i < PADS; i++) if (pads[i]) for (k = 0; k < 2; k++) if (was[k][0] && !strcmp(was[k], pad_path(i)) && strcmp(was[0], was[1])) return k;
    return -1;
}
static int pad_mine(int i) { int k; if (!pads[i]) return 0; k = pad_left(); return k >= 0 ? second_plays(k, 2) : second_plays(pad_place(i), pads_all()); }
static int pads_heard(void) { static int t = -1; if (t < 0) t = port_hidden && getenv("HMBTN_PADS"); return t ? 1 : second_on() || !port_first ? second_front() : pads_on(); }
/* the keyboard while the other one's window is in front */
static const Uint8 *keys_(void) {
    static Uint8 k[SDL_NUM_SCANCODES]; static const struct { short sc, scan, vk; } K[] = { { SDL_SCANCODE_BACKSPACE, 0, VK_BACK }, { SDL_SCANCODE_SPACE, 0, VK_SPACE }, { SDL_SCANCODE_RETURN, 0, VK_RETURN }, { SDL_SCANCODE_ESCAPE, 0, VK_ESCAPE },
        { SDL_SCANCODE_UP, 0, VK_UP }, { SDL_SCANCODE_RIGHT, 0, VK_RIGHT }, { SDL_SCANCODE_DOWN, 0, VK_DOWN }, { SDL_SCANCODE_LEFT, 0, VK_LEFT }, { SDL_SCANCODE_Q, 0x10, 0 }, { SDL_SCANCODE_E, 0x12, 0 }, { SDL_SCANCODE_A, 0x1E, 0 }, { SDL_SCANCODE_D, 0x20, 0 },
        { SDL_SCANCODE_Z, 0x2C, 0 }, { SDL_SCANCODE_W, 0x11, 0 }, { SDL_SCANCODE_V, 0x2F, 0 }, { SDL_SCANCODE_S, 0x1F, 0 }, { SDL_SCANCODE_C, 0x2E, 0 }, { SDL_SCANCODE_X, 0x2D, 0 } };
    int left = pad_left(), how = second_keys(pads_all()), i, on; if (left >= 0 && (second_on() || !port_first)) how = second_plays(left, 2) ? 0 : 2;        /* his has gone out: the keys are for him */
    on = how == 2 && !port_hidden && second_front(); if (how == 1) return SDL_GetKeyboardState(NULL);
    for (i = 0; i < (int)(sizeof K / sizeof *K); i++) k[K[i].sc] = on && (GetAsyncKeyState(K[i].vk ? K[i].vk : (int)MapVirtualKeyA((UINT)K[i].scan, MAPVK_VSC_TO_VK)) & 0x8000) != 0;
    return k;
}
/* tests: HMBTN_PAD=1 plays HMBTN_INPUT on a controller of SDL's own; HMBTN_PADGONE="1200:1260" unplugs it for that time */
static u16 scripted_buttons(void); static u16 scripted(const char *s);
static const signed char to_sdl[16] = { 4, 7, 8, 6, -1, -1, -1, -1, -1, -1, 9, 10, 3, 1, 0, 2 };       /* the directions go by the left stick */
static void press(int id, u16 b) {
    SDL_Joystick *j = SDL_JoystickFromInstanceID(id); int i; if (!j) return;
    for (i = 0; i < 16; i++) if (to_sdl[i] >= 0) SDL_JoystickSetVirtualButton(j, to_sdl[i], b >> i & 1);
    SDL_JoystickSetVirtualAxis(j, 0, b >> 5 & 1 ? 32767 : b >> 7 & 1 ? -32768 : 0); SDL_JoystickSetVirtualAxis(j, 1, b >> 6 & 1 ? 32767 : b >> 4 & 1 ? -32768 : 0);
}
/* tests: HMBTN_PADS="a|b": two controllers that both games see, a script for each; the second player's game finds them the other way round; HMBTN_PADSGONE="b:3000:3200" */
static int plug(void) { SDL_VirtualJoystickDesc d; int v; memset(&d, 0, sizeof d); d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION; d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER; d.naxes = 6; d.nbuttons = 15; d.button_mask = 0x7FFF; d.axis_mask = 0x3F; d.name = "test"; v = SDL_JoystickAttachVirtualEx(&d); return v < 0 ? -1 : SDL_JoystickGetDeviceInstanceID(v); }
static void unplug(int id) { int i; for (i = 0; i < SDL_NumJoysticks(); i++) if (SDL_JoystickGetDeviceInstanceID(i) == id) { SDL_JoystickDetachVirtual(i); return; } }
static void two_pads(void) {
    static char s[2][4000]; static unsigned from, to; static int n = -1, which = -1; int k, i;
    if (n < 0) { const char *e = getenv("HMBTN_PADS"), *g = getenv("HMBTN_PADSGONE"), *m; n = 0; if (e) { m = strchr(e, '|'); n = m ? 2 : 1; snprintf(s[0], sizeof s[0], "%.*s", (int)(m ? m - e : (int)strlen(e)), e); if (m) snprintf(s[1], sizeof s[1], "%s", m + 1); } if (g) { which = *g == 'b'; sscanf(g + 1, ":%u:%u", &from, &to); } }
    for (i = 0; i < n; i++) { int want; k = port_first ? i : n - 1 - i; want = !(k == which && vblank_count >= from && vblank_count < to); if (want && two[k] < 0) two[k] = plug(); else if (!want && two[k] >= 0) { unplug(two[k]); two[k] = -1; } if (two[k] >= 0) press(two[k], scripted(s[k])); }
    if (n) for (i = 0; i < PADS; i++) if (pads[i]) { static u16 seen[PADS]; u16 b = 0; if (pad_mine(i) && pads_heard()) b = SDL_GameControllerGetButton(pads[i], SDL_CONTROLLER_BUTTON_A) | (SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTX) > 9000) << 1 | (SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTX) < -9000) << 2; if (b != seen[i]) rt_log("pads: %s plays with %s: %x, blank %u\n", port_first ? "the first" : "the second", pad_path(i), b, vblank_count); seen[i] = b; }
    if (n) { static int was = -1; int left = pad_left(), how = left >= 0 ? (second_plays(left, 2) ? 0 : 2) : second_keys(pads_all()), now = how * 10 + second_front(); if (now != was) rt_log("pads: %s: keys %s, a window of ours in front %d, blank %u\n", port_first ? "the first" : "the second", how == 2 ? "are his" : how ? "while his window is in front" : "are not his", now % 10, vblank_count); was = now; }
}
static int pad_test(void) {
    static int on = -1; static unsigned from, to; int want;
    if (on < 0) { on = getenv("HMBTN_PAD") != 0; if (getenv("HMBTN_PADGONE")) sscanf(getenv("HMBTN_PADGONE"), "%u:%u", &from, &to); }
    if (!on) return 0;
    want = vblank_count < from || vblank_count >= to;
    if (want && virtual_pad < 0) {
        SDL_VirtualJoystickDesc d; memset(&d, 0, sizeof d);
        d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION; d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER; d.naxes = 6; d.nbuttons = 15; d.button_mask = 0x7FFF; d.axis_mask = 0x3F; d.name = "test";
        virtual_pad = SDL_JoystickAttachVirtualEx(&d); if (virtual_pad >= 0) virtual_pad = SDL_JoystickGetDeviceInstanceID(virtual_pad);
    } else if (!want && virtual_pad >= 0) {
        int i; for (i = 0; i < SDL_NumJoysticks(); i++) if (SDL_JoystickGetDeviceInstanceID(i) == virtual_pad) { SDL_JoystickDetachVirtual(i); break; }
        virtual_pad = -1;
    }
    if (virtual_pad >= 0) {
        static const signed char to_sdl[16] = { 4, 7, 8, 6, -1, -1, -1, -1, -1, -1, 9, 10, 3, 1, 0, 2 };       /* the directions go by the left stick */
        SDL_Joystick *j = SDL_JoystickFromInstanceID(virtual_pad); u16 b = scripted_buttons(); int i;
        if (j) {
            for (i = 0; i < 16; i++) if (to_sdl[i] >= 0) SDL_JoystickSetVirtualButton(j, to_sdl[i], b >> i & 1);
            SDL_JoystickSetVirtualAxis(j, 0, b >> 5 & 1 ? 32767 : b >> 7 & 1 ? -32768 : 0); SDL_JoystickSetVirtualAxis(j, 1, b >> 6 & 1 ? 32767 : b >> 4 & 1 ? -32768 : 0);
        }
    }
    return 1;
}

HWND platform_hwnd(void) { SDL_SysWMinfo i; SDL_VERSION(&i.version); return win && SDL_GetWindowWMInfo(win, &i) && i.subsystem == SDL_SYSWM_WINDOWS ? i.info.win.window : 0; }
/* two players: this window's part of the screen; bare: without a frame */
void platform_place(int bare, int x, int y, int w, int h) {
    HWND o = platform_hwnd(); menu_show(!bare); SDL_SetWindowBordered(win, bare ? SDL_FALSE : SDL_TRUE);
    if (o) SetWindowPos(o, 0, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    if (!port_first) SDL_SetWindowTitle(win, "Harvest Moon: Back to Nature - Player 2");
}
void platform_unplace(const RECT *r, int full) {
    HWND o = platform_hwnd(); SDL_SetWindowBordered(win, SDL_TRUE); menu_show(1); if (o) SetWindowPos(o, HWND_NOTOPMOST, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOACTIVATE | SWP_FRAMECHANGED);
    if (full) platform_full(1);
}
int platform_full(int change) {       /* full screen or not */
    u32 f = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (second_on() || !port_first) return port_coopview < 2;        /* the two have shared the screen */
    if (!change) return f != 0;
    if (!f) menu_show(0);
    SDL_SetWindowFullscreen(win, f ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (f) menu_show(1);
    return !f;
}

void platform_pump(void) {
    SDL_Event e;
    pad_test(); two_pads(); second_tick(); { extern void online_tick(void); online_tick(); } { extern void link_pump(void); link_pump(); }
    {   /* HMBTN_KEYS="2400:F3,2600:grass": those keys and menu lines at those vertical blanks, for tests */
        static const char *k; static int on = -1;
        if (on < 0) { k = getenv("HMBTN_KEYS"); on = k != 0; }
        while (k && *k && vblank_count >= (u32)atoi(k)) {
            const char *f = strchr(k, ':'); int n = f ? (int)strcspn(f + 1, ",") : 0;
            if (n == 2 && f[1] == 'F') { if (f[2] == '3') menu_next_scale(); else menu_widescreen(); n = 0; }
            if (f) menu_test(f + 1, n);
            rt_log("key %.*s\n", (int)strcspn(k, ","), k);
            k = strchr(k, ','); if (k) k++;
        }
    }
    while (SDL_PollEvent(&e)) {
        menu_event(&e);
        if (e.type == SDL_QUIT) platform_quit = 1;
        else if (e.type == SDL_CONTROLLERDEVICEADDED) pad_added(e.cdevice.which);
        else if (e.type == SDL_CONTROLLERDEVICEREMOVED) pad_removed(e.cdevice.which);
        else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)) {
            platform_full(1);
        } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F12 && !e.key.repeat) {
            capture_frame();
        } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F1 && !e.key.repeat) {
            menu_settings();
        } else if (e.type == SDL_KEYDOWN && !e.key.repeat && (e.key.keysym.sym == SDLK_F2 || e.key.keysym.sym == SDLK_F3)) {
            if (e.key.keysym.sym == SDLK_F3) menu_next_scale(); else menu_widescreen();
        }
    }
    if (platform_quit) { extern void online_end(void); online_end(); exit(0); }
}

void platform_message(const char *title, const char *text) {
    rt_log("%s: %s\n", title, text);
    if (!port_hidden) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, win);
}

/* PSX pad bits (1 = pressed): 0 Select 3 Start 4 Up 5 Right 6 Down 7 Left
 * 8 L2 9 R2 10 L1 11 R1 12 Triangle 13 Circle 14 Cross 15 Square */
/* HMBTN_INPUT="4000:start,4200:cross,...": buttons pressed for 6 blanks at
 * those vertical blank counts (testing without hands) */
int test_letgo;        /* films: HMBTN_AUTOCATCH=<blank>: from then on he lets go of the button when a fish bites */
static u16 scripted_buttons(void) { extern u16 share_test_keys(void); u16 k = share_test_keys(); if (!k) k = scripted(getenv("HMBTN_INPUT")); return test_letgo ? k & ~0x80 & ~0x8000 : k; }
static u16 scripted(const char *s) {
    static const char *names[16] = { "select", "l3", "r3", "start", "up", "right", "down", "left",
                                     "l2", "r2", "l1", "r1", "triangle", "circle", "cross", "square" };
    u16 b = 0;
    while (s && *s) {
        unsigned at = (unsigned)strtoul(s, (char **)&s, 10);
        char nm[16]; int n = 0, i;
        if (*s == ':') s++;
        unsigned len = 6;   /* "name*N" holds for N blanks */
        while (*s && *s != ',' && *s != '*' && n < 15) nm[n++] = *s++;
        nm[n] = 0;
        if (*s == '*') { s++; len = (unsigned)strtoul(s, (char **)&s, 10); }
        while (*s && *s != ',') s++;
        if (*s == ',') s++;
        if (vblank_count >= at && vblank_count < at + len)
            for (i = 0; i < 16; i++) if (!strcmp(nm, names[i])) b |= 1 << i;
    }
    return b;
}

/* HMBTN_RECORD=1: every press is written to input_record.txt in the HMBTN_INPUT format
 * ("vblank:button*blanks,..."), so a session can be replayed */
static void record_input(u16 b) {
    static const char *names[16] = { "select", "l3", "r3", "start", "up", "right", "down", "left",
                                     "l2", "r2", "l1", "r1", "triangle", "circle", "cross", "square" };
    static FILE *rec;
    static u16 prev;
    static u32 since[16], last_vb = 0xFFFFFFFF;
    int i;
    if (vblank_count == last_vb) return;
    last_vb = vblank_count;
    if (!getenv("HMBTN_RECORD") || getenv("HMBTN_INPUT")) return;   /* HMBTN_RECORD=1, not during a replay */
    if (!rec) {
        /* keep earlier sessions: input_record.txt becomes input_record_<time>.txt */
        char old[64];
        snprintf(old, sizeof old, "input_record_%lu.txt", (unsigned long)time(0));
        rename("input_record.txt", old);
        if (!(rec = fopen("input_record.txt", "w"))) return;
    }
    for (i = 0; i < 16; i++) {
        u16 m = (u16)(1 << i);
        if ((b & m) && !(prev & m)) since[i] = vblank_count;
        if (!(b & m) && (prev & m)) { fprintf(rec, "%u:%s*%u,", since[i], names[i], vblank_count - since[i]); fflush(rec); }
    }
    prev = b;
}

/* F12: a screenshot of the console's picture, into screenshots\ */
static void capture_frame(void) {
    static int n;
    char name[96];
    int w, h;
    CreateDirectoryA("screenshots", 0);
    frame_room();
    if (!gpu_hd || !gpu_render_display_hd(frame, FRAME_W, FRAME_H, &w, &h)) gpu_render_display(frame, FRAME_W, FRAME_H, &w, &h);
    snprintf(name, sizeof name, "screenshots\\shot_%05u_%d.bmp", vblank_count, n++);
    write_bmp(name, frame, w, h);
    rt_log("capture %s (%dx%d)\n", name, w, h);
    SDL_SetWindowTitle(win, "Harvest Moon: Back to Nature  [screenshot saved]");
}

u16 platform_pad_buttons(int port) {
    const Uint8 *k = keys_();
    u16 b = virtual_pad >= 0 || getenv("HMBTN_PAD") ? 0 : scripted_buttons(); int n;
    if (port != 0) return 0;
    if (k[SDL_SCANCODE_BACKSPACE] || k[SDL_SCANCODE_SPACE]) b |= 1 << 0;
    if (k[SDL_SCANCODE_RETURN] && !(SDL_GetModState() & KMOD_ALT)) b |= 1 << 3;
    if (k[SDL_SCANCODE_ESCAPE]) b |= 1 << 3;
    if (k[SDL_SCANCODE_UP]) b |= 1 << 4;
    if (k[SDL_SCANCODE_RIGHT]) b |= 1 << 5;
    if (k[SDL_SCANCODE_DOWN]) b |= 1 << 6;
    if (k[SDL_SCANCODE_LEFT]) b |= 1 << 7;
    if (k[SDL_SCANCODE_Q]) b |= 1 << 8;
    if (k[SDL_SCANCODE_E]) b |= 1 << 9;
    if (k[SDL_SCANCODE_A]) b |= 1 << 10;
    if (k[SDL_SCANCODE_D]) b |= 1 << 11;
    if (k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_W]) b |= 1 << 12;
    if (k[SDL_SCANCODE_V] || k[SDL_SCANCODE_S]) b |= 1 << 13;
    if (k[SDL_SCANCODE_C] || k[SDL_SCANCODE_KP_ENTER]) b |= 1 << 14;
    if (k[SDL_SCANCODE_X]) b |= 1 << 15;
    if (pads_heard()) for (n = 0; n < PADS; n++) if (pad_mine(n)) {
        SDL_GameController *pad = pads[n]; u16 was = b;
        static const struct { SDL_GameControllerButton sb; int bit; } map[] = {
            { SDL_CONTROLLER_BUTTON_BACK, 0 }, { SDL_CONTROLLER_BUTTON_START, 3 },
            { SDL_CONTROLLER_BUTTON_DPAD_UP, 4 }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 5 },
            { SDL_CONTROLLER_BUTTON_DPAD_DOWN, 6 }, { SDL_CONTROLLER_BUTTON_DPAD_LEFT, 7 },
            { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 10 }, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 11 },
            { SDL_CONTROLLER_BUTTON_Y, 12 }, { SDL_CONTROLLER_BUTTON_B, 13 },
            { SDL_CONTROLLER_BUTTON_A, 14 }, { SDL_CONTROLLER_BUTTON_X, 15 },
        };
        int i;
        for (i = 0; i < (int)(sizeof map / sizeof map[0]); i++)
            if (SDL_GameControllerGetButton(pad, map[i].sb)) b |= 1 << map[i].bit;
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) b |= 1 << 8;
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) b |= 1 << 9;
        if (b != was) used = n;
    }
    record_input(b);
    return b;
}

/* right stick x, y, left stick x, y: 0..255, 128 in the middle. The game
 * turns the left stick into directions itself. */
int platform_sticks(u8 *o) {
    static const SDL_GameControllerAxis ax[4] = { SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY };
    int i, k, n, any = 0, best[2] = { 0, 0 };
    for (i = 0; i < 4; i++) o[i] = 128;
    for (n = 0; n < PADS; n++) if (pad_mine(n)) {
        any = 1;
        if (pads_heard()) for (k = 0; k < 2; k++) {            /* the stick that is pushed furthest */
            int x = SDL_GameControllerGetAxis(pads[n], ax[k * 2]), y = SDL_GameControllerGetAxis(pads[n], ax[k * 2 + 1]), far_ = abs(x) + abs(y);
            if (far_ > best[k]) { best[k] = far_; o[k * 2] = (u8)((x >> 8) + 128); o[k * 2 + 1] = (u8)((y >> 8) + 128); if (far_ > 12000) used = n; }
        }
    }
    return any;
}
void platform_rumble(int small, int large) {
    static int ps, pl; static u32 since;
    SDL_GameController *pad = pads[used];
    if (!pad || port_hidden || !pad_mine(used)) return;
    if (small == ps && large == pl && (!(small || large) || vblank_count - since < 30)) return;
    ps = small; pl = large; since = vblank_count;
    SDL_GameControllerRumble(pad, (Uint16)(large * 257), small ? 0x8000 : 0, 1000);
}
