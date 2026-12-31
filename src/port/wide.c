/* Widescreen: the game leaves out what is beside its 320 pixels. Here the
 * same tests know about the room on both sides of the wide picture. */
#include <math.h>
#include "glr.h"
void f_80022528(void); void f_800224f0(void);

/* the four planes of the view: left and right open up to the wide picture's edges */
#define ANGLES 0x800491E0u
void f_8001d348_orig(void);
HOOK_FN(8001d348, camera_frustum_setup) {
    s32 keep[2]; int i, m = glr_margin;
    float more = (atanf((160 + m) / 1000.0f) - atanf(160 / 1000.0f)) * 4096 / 6.2831853f + 40;       /* a little more: things at the very edge vanished before they were out of the picture */
    for (i = 0; i < 2; i++) {
        keep[i] = (s32)RD32(ANGLES + i * 4);
        WR32(ANGLES + i * 4, keep[i] + (keep[i] > 0 ? (s32)ceilf(more) : -(s32)ceilf(more)));
    }
    f_8001d348_orig();
    for (i = 0; i < 2; i++) WR32(ANGLES + i * 4, keep[i]);
}

/* corners x (low half), y: at least one within the picture's columns */
static int column(u32 xy) { int x = (s16)xy; return x >= -19 - glr_margin && x < 320 + glr_margin; }
HOOK_FN(8001d21c, model_clip_test3) { V0 = column(A0) || column(A1) || column(A2); }
HOOK_FN(8001d2d8, model_clip_test4) { V0 = column(A0) || column(A1) || column(A2) || column(A3); }

/* HMBTN_WEATHER=0..4 (tests): the game gets that weather */
void o11_800c044c_orig(void);
OVL_HOOK(11, 800c044c, weather_fx_set_mode) {
    const char *t = getenv("HMBTN_WEATHER");
    static int first = -1; int day = (s16)RD16(0x80070CF4u), w; if (first < 0) first = day;
    if (t) { w = atoi(t); if (day != first && strchr(t, ',')) w = atoi(strchr(t, ',') + 1); WR16(0x8007AD00u, (u16)w); A0 = (u32)w; }       /* "1,0": rain, and clear from the next day on */
    o11_800c044c_orig();
}

/* things that are flat pictures standing in the scene */
OVL_HOOK(11, 800f5868, estate_point_on_screen) {
    extern int rain_hides;
    s32 x = (s32)A0, y = (s32)A1;
    if (rain_hides) { V0 = 0; return; }
    V0 = x >= -49 - glr_margin && x < 370 + glr_margin && y >= -49 && y < 290;
}

/* where the next packets of this picture go: the scene's, and those of small pictures, windows and text */
#define FRAME RD32(0x8005E3C0u)
static u32 packets(void) { return RD32(FRAME + 0x118); }
static u32 packets2(void) { return RD32(0x800A4060u); }
static void mark_new(u32 from, u32 from2, int kind) { glr_mark(from, packets(), kind); glr_mark(from2, packets2(), kind); }
void wide_sides(int begin) { static u32 a, b; if (begin) { a = packets(); b = packets2(); } else mark_new(a, b, 1); }        /* what is drawn between may lie on the sides */

/* The console kept 96000 and 12000 bytes for them. A wide picture shows more
 * plants and stones, so they get half a megabyte each, above the console's RAM. */
void f_800120c8_orig(void);
HOOK_FN(800120c8, main_frame_begin) {
    extern void after_tick(void); u32 room = 0x80200000u + (RD32(0x8005E3A4u) & 1) * 0x100000u, fr = FRAME;
    if (RD32(fr + 0x124)) WR32(fr + 0x124, room);
    if (RD32(fr + 0x12C)) { WR32(fr + 0x12C, room + 0x80000); WR32(fr + 0x128, 0x80000); }
    f_800120c8_orig(); { extern void smooth_begin(void); smooth_begin(); } after_tick();
}

/* HMBTN_TOUR=first blank,blanks for each (tests): stands at one place of tour.txt (x z) after the other */
static void tour(void) {
    static int on = -1, n, from, each, last = -1; static float at[400][2]; int i;
    if (on < 0) { const char *t = getenv("HMBTN_TOUR"); FILE *f; on = t && sscanf(t, "%d,%d", &from, &each) == 2 && each > 0; if (on && (f = fopen("tour.txt", "r")) != 0) { while (n < 400 && fscanf(f, "%f %f", &at[n][0], &at[n][1]) == 2) n++; fclose(f); } }
    if (!on || (int)vblank_count < from || !n) return;
    i = ((int)vblank_count - from) / each; if (i >= n) { if (last < n) rt_log("tour: done\n"); last = n; if ((int)vblank_count > from + each * (n + 1)) exit(0); return; }
    if (i != last) { float y; for (y = -3600; y < 1300 && land_height(at[i][0], at[i][1], y) == y; y += 100) {} y = land_height(at[i][0], at[i][1], y);
        WR32(0x80071B00, (u32)(s32)at[i][0]); WR32(0x80071B04, (u32)(s32)(y > 1200 ? 0 : y)); WR32(0x80071B08, (u32)(s32)at[i][1]); last = i; rt_log("tour: %d at %.0f %.0f %.0f, blank %u\n", i, at[i][0], y, at[i][1], vblank_count); }
}
/* the camera stays this much farther from the edges of a large area, so that
 * the wide picture does not show more of the emptiness behind them */
#define LIMITS 0x80128DE8u      /* least x, -, greatest z, -, greatest x, -, least z */
void o11_800db054_orig(void);
OVL_HOOK(11, 800db054, scene_clamp_result) {
    static const int at[4] = { 0, 8, 12, 4 };
    s32 v[4], d = (s32)(glr_margin * 10.06f * 0.707f), i; tour();       /* the camera is 10060 units away and looks across the axes */
    for (i = 0; i < 4; i++) v[i] = (s16)RD16(LIMITS + at[i]);
    for (i = 0; i < 4 && d; i++) {
        s32 room = v[i | 1] - v[i & 2], s = room > 4 * d ? d : 0;
        WR16(LIMITS + at[i], (u16)(i & 1 ? v[i] - s : v[i] + s));
    }
    o11_800db054_orig();
    for (i = 0; i < 4 && d; i++) WR16(LIMITS + at[i], (u16)v[i]);
}

/* the date and the clock sit in the corner of the wide picture */
void o11_800fb674_orig(void);
OVL_HOOK(11, 800fb674, status_draw_clock) {
    u32 from = packets(), from2 = packets2();
    o11_800fb674_orig();
    mark_new(from, from2, 2);
}

/* the pattern behind the menus goes on at the sides */
void f_800223d4_orig(void);
HOOK_FN(800223d4, bg_tile_screen) {
    u32 ot = A0, draw = A1, from = packets(), from2 = packets2(), n;
    int row, col, phase, more = (glr_margin + 23) / 24;
    f_800223d4_orig();
    if (!glr_margin) return;
    n = RD32(GP + 188); phase = (int)((n >> 2) - n / 96 * 24);
    SP -= 32;
    for (row = 0; row < 11; row++) for (col = -more; col < 15 + more; col++) {
        if (col == 0) col = 15;
        A0 = ot; A1 = 0x800A0728u; A2 = (u32)(s16)RD16(0x80055974u + ((row * 15 + col + 1) & 3) * 2);
        A3 = (u32)(col * 24 - 12 - phase); WR32(SP + 16, (u32)(row * 24 - phase));
        if (draw == 0x80022528u) f_80022528(); else f_800224f0();
    }
    SP += 32;
    mark_new(from, from2, 1); glr_scene_seen = 1;
}
