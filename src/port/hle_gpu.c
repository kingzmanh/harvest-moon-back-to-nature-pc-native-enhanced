/* libgpu calls that talk to the graphics chip, on the software GPU.
 * Packets stay in the console's format in RAM: an ordering table entry is
 * one word, length in the top byte and the next packet's address below. */
#include <stdlib.h>
#include "port.h"
#include "glr.h"
#include "grass.h"
#include "smooth.h"

static u32 drawsync_cb;
static u32 cur_dispenv[5];
static int ode;

typedef struct { s16 x, y, w, h; } rect16;
static rect16 get_rect(u32 a) {
    rect16 r;
    r.x = (s16)RD16(a); r.y = (s16)RD16(a + 2); r.w = (s16)RD16(a + 4); r.h = (s16)RD16(a + 6);
    return r;
}

HLE_FN(8003b064, ResetGraph) {
    if (A0 == 0 || A0 == 3) {
        if (A0 == 0) gpu_reset();
        drawsync_cb = 0;
    }
    rt_log("ResetGraph(%d)\n", A0);
    WR16(0x8005DD18u, 1024); WR16(0x8005DD1Au, 512);   /* video memory size: SetDrawArea and others clamp to it */
    V0 = 0;
}
HLE_FN(8003b1d8, SetGraphDebug) { V0 = 0; }
HLE_FN(8003b234, SetGraphQueue) { V0 = 0; }
HLE_FN(8003b2d8, GetGraphDebug) { V0 = 0; }
HLE_FN(8003b2e8, DrawSyncCallback) { u32 old = drawsync_cb; drawsync_cb = A0; V0 = old; }
HLE_FN(8003b348, SetDispMask) { gpu.disp_on = A0 & 1; V0 = 0; }
HLE_FN(8003b3e0, DrawSync) { V0 = 0; }

HLE_FN(8003b564, ClearImage) {
    rect16 r = get_rect(A0);
    u16 c = (u16)(((A1 & 0xFF) >> 3) | (((A2 & 0xFF) >> 3) << 5) | (((A3 & 0xFF) >> 3) << 10));
    gpu_fill_vram(r.x, r.y, r.w, r.h, c);
    V0 = 0;
}
HLE_FN(8003b5f4, ClearImage2) { f_8003b564(); }

HLE_FN(8003b68c, LoadImage) {
    rect16 r = get_rect(A0);
    u32 src = A1, i, n = (u32)r.w * (u16)r.h;
    static u16 tmp[1024 * 512];
    static int log_loads = -1;
    if (log_loads < 0) log_loads = getenv("HMBTN_LOADLOG") != 0;
    if (log_loads && !gpu.disp_rgb24) rt_log("LoadImage %d,%d %dx%d from %08x (ra %08x) vb %u\n", r.x, r.y, r.w, r.h, A1, RA, vblank_count);
    if (r.w <= 0 || r.h <= 0) { V0 = 0; return; }
    if (n > 1024 * 512) n = 1024 * 512;
    for (i = 0; i < n; i++) tmp[i] = (u16)RD16(src + i * 2);
    if (r.w == 256 && r.h == 1) { extern void wed_colours(u16 *c); wed_colours(tmp); }
    { extern int link_role; extern int coop_scene_picture(u16 *data, int w, int h); extern void coop_scene_list(int x, int y); if (link_role && r.h == 1 && coop_scene_picture(tmp, r.w, r.h)) coop_scene_list(r.x, r.y); }
    gpu_write_vram(r.x, r.y, r.w, r.h, tmp);
    V0 = 0;
}
HLE_FN(8003dafc, LoadImage2) { f_8003b68c(); }

HLE_FN(8003b6ec, StoreImage) {
    rect16 r = get_rect(A0);
    u32 dst = A1, i, n = (u32)r.w * (u16)r.h;
    static u16 tmp[1024 * 512];
    if (r.w <= 0 || r.h <= 0) { V0 = 0; return; }
    gpu_read_vram(r.x, r.y, r.w, r.h, tmp);
    for (i = 0; i < n; i++) WR16(dst + i * 2, tmp[i]);
    V0 = 0;
}
HLE_FN(8003dbe8, StoreImage2) { f_8003b6ec(); }

HLE_FN(8003b74c, MoveImage) {
    rect16 r = get_rect(A0);
    if (r.w > 0 && r.h > 0) gpu_copy_vram(r.x, r.y, A1, A2, r.w, r.h);
    V0 = 0;
}
HLE_FN(8003dcd4, MoveImage2) { f_8003b74c(); }

/* ClearOTag: each entry points at the next, the last one ends the list;
 * ClearOTagR: each entry points at the one before (drawn last to first) */
HLE_FN(8003b804, ClearOTag) {
    u32 ot = A0, n = A1, i;
    for (i = 0; i + 1 < n; i++) WR32(ot + i * 4, (ot + (i + 1) * 4) & 0xFFFFFF);
    if (n) WR32(ot + (n - 1) * 4, 0x00FFFFFF);
    V0 = ot;
}
HLE_FN(8003b8cc, ClearOTagR) {
    u32 ot = A0, n = A1, i;
    if (n) WR32(ot, 0x00FFFFFF);
    for (i = 1; i < n; i++) WR32(ot + i * 4, (ot + (i - 1) * 4) & 0xFFFFFF);
    V0 = ot;
}

/* the frame record's main list has 2048 entries by distance; the other lists lie before or behind the scene */
#define MAIN_LIST 2048
static u32 main_list(void) {
    u32 fr = RD32(0x8005E3C0u);
    return (fr >> 24) == 0x80 ? RD32(fr + 288) : 0;
}

static void send_packets(u32 p) {
    int guard = 0;
    u32 ot = main_list();
    int scene = gpu_gl && ot && p == ot + (MAIN_LIST - 1) * 4;
    if (scene) {
        static u32 most, most2; static int on = -1; u32 fr = RD32(0x8005E3C0u), used = RD32(fr + 0x118) - RD32(fr + 0x124), used2 = RD32(0x800A4060u) - RD32(fr + 0x12C);
        if (on < 0) on = getenv("HMBTN_PACKETLOG") != 0;
        if (on && (used > most || used2 > most2)) { most = used > most ? used : most; most2 = used2 > most2 ? used2 : most2; rt_log("packets: %u and %u bytes, place %d.%d\n", most, most2, RD16(0x8009F78Cu), RD16(0x8009F78Eu)); }
        glr_scene_begin();
    }
    while (guard++ < 200000) {
        u32 tag = RD32(p), len = tag >> 24, i;
        if (scene && p - ot < MAIN_LIST * 4) glr_list_index = (int)(p - ot) / 4;
        for (i = 0; i < len; i++) { gpu_src = p + 4 + i * 4; gpu_gp0(RD32(gpu_src)); }
        if ((tag & 0xFFFFFF) == 0xFFFFFF) break;
        p = 0x80000000 | (tag & 0xFFFFFF);
    }
    gpu_src = 0; glr_list_index = -1;
    if (scene) grass_draw();
}

HLE_FN(8003b978, DrawPrim) {
    u32 tag = RD32(A0), len = tag >> 24, i;
    for (i = 0; i < len; i++) gpu_gp0(RD32(A0 + 4 + i * 4));
    gpu_hd_flush();
    V0 = 0;
}
u64 perf_draw_us; u32 perf_draws;
HLE_FN(8003b9d4, DrawOTag) {
    u64 t0 = time_us();
    send_packets(A0);
    gpu_hd_flush();
    perf_draw_us += time_us() - t0; perf_draws++;
    if (drawsync_cb) guest_call(drawsync_cb, 0, 0);
    V0 = 0;
}
HLE_FN(8003de18, DrawOTag2) { f_8003b9d4(); }

/* DRAWENV: clip RECT, ofs[2], tw RECT, tpage, dtd, dfe, isbg, r0 g0 b0 */
static void put_drawenv(u32 e) {
    rect16 clip = get_rect(e), tw = get_rect(e + 12);
    s16 ox = (s16)RD16(e + 8), oy = (s16)RD16(e + 10);
    u32 tpage = RD16(e + 20), dtd = RD8(e + 22), dfe = RD8(e + 23), isbg = RD8(e + 24);
    u32 r0 = RD8(e + 25), g0 = RD8(e + 26), b0 = RD8(e + 27);
    int x2 = clip.x + clip.w - 1, y2 = clip.y + clip.h - 1;
    gpu_gp0(0xE1000000 | (tpage & 0x9FF) | (dtd ? 0x200 : 0) | (dfe ? 0x400 : 0));
    gpu_gp0(0xE2000000 | ((tw.w ? (~(tw.w - 1) & 0xFF) >> 3 : 0) & 31) | ((((tw.h ? (~(tw.h - 1) & 0xFF) >> 3 : 0)) & 31) << 5)
            | (((tw.x >> 3) & 31) << 10) | (((tw.y >> 3) & 31) << 15));
    gpu_gp0(0xE3000000 | (clip.x & 0x3FF) | ((clip.y & 0x3FF) << 10));
    gpu_gp0(0xE4000000 | (x2 & 0x3FF) | ((y2 & 0x3FF) << 10));
    gpu_gp0(0xE5000000 | (ox & 0x7FF) | ((oy & 0x7FF) << 11));
    if (gpu_gl) glr_frame_begin();
    if (isbg) {
        u16 c = (u16)((r0 >> 3) | ((g0 >> 3) << 5) | ((b0 >> 3) << 10));
        gpu_fill_vram(clip.x, clip.y, clip.w, clip.h, c);
    }
}
HLE_FN(8003ba44, PutDrawEnv) { put_drawenv(A0); V0 = A0; }
HLE_FN(8003bb04, DrawOTagEnv) { put_drawenv(A1); send_packets(A0); V0 = 0; }
HLE_FN(8003bbdc, GetDrawEnv) {
    /* hand back what was last set, as the clip area */
    WR16(A0 + 0, gpu.clip_x1); WR16(A0 + 2, gpu.clip_y1);
    WR16(A0 + 4, gpu.clip_x2 - gpu.clip_x1 + 1); WR16(A0 + 6, gpu.clip_y2 - gpu.clip_y1 + 1);
    WR16(A0 + 8, gpu.ofs_x); WR16(A0 + 10, gpu.ofs_y);
    V0 = A0;
}

/* DISPENV: disp RECT, screen RECT, isinter, isrgb24 */
HLE_FN(8003bc10, PutDispEnv) {
    rect16 d = get_rect(A0);
    int i;
    for (i = 0; i < 5; i++) cur_dispenv[i] = RD32(A0 + i * 4);
    gpu.disp_x = d.x; gpu.disp_y = d.y;
    gpu.disp_w = d.w > 0 ? d.w : 320; gpu.disp_h = d.h > 0 ? d.h : 240;
    gpu.disp_interlace = RD8(A0 + 16);
    gpu.disp_rgb24 = RD8(A0 + 17);
    if (gpu.disp_h > 480) gpu.disp_h = 480;
    smooth_env();
    V0 = A0;
}
HLE_FN(8003c108, GetDispEnv) { int i; for (i = 0; i < 5; i++) WR32(A0 + i * 4, cur_dispenv[i]); V0 = A0; }
HLE_FN(8003c13c, GetODE) { ode ^= 1; V0 = ode; }
HLE_FN(8003df14, _GPU_ResetCallback) { V0 = 0; }
HLE_FN(800425c4, GPU_cw) { gpu_gp0(A0); V0 = 0; }
