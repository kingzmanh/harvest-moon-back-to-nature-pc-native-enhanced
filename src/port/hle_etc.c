/* libetc (VSync and the interrupt callbacks), libpad and the root counters,
 * done on the PC. */
#include "port.h"
#include "smooth.h"

/* ------------------------------------------------------------- callbacks */
static u32 vsync_cb;
static u32 last_vsync_vb;
static u32 intr_cb[16], dma_cb[8];

/* one vertical blank for the program: libsnd's sequencer hooks the interrupt
 * itself (source 0), the game's frame work uses VSyncCallback */
void vsync_callbacks(void) {
    if (intr_cb[0]) guest_call(intr_cb[0], 0, 0);
    if (vsync_cb) guest_call(vsync_cb, 0, 0);
}

HLE_FN(80032d94, ResetCallback) {
    static int done;   /* only the first call sets anything up */
    if (!done) { done = 1; vsync_cb = 0; memset(intr_cb, 0, sizeof intr_cb); memset(dma_cb, 0, sizeof dma_cb); }
    V0 = 0;
}
HLE_FN(80032dc4, InterruptCallback) { u32 old = intr_cb[A0 & 15]; intr_cb[A0 & 15] = A1; V0 = old; }
HLE_FN(80032df4, DMACallback) { u32 old = dma_cb[A0 & 7]; dma_cb[A0 & 7] = A1; V0 = old; }
HLE_FN(80032e24, VSyncCallback) { u32 old = vsync_cb; vsync_cb = A0; V0 = old; }
HLE_FN(80032e58, VSyncCallbacks) { u32 old = vsync_cb; vsync_cb = A1; V0 = old; }
HLE_FN(80032e88, StopCallback) { vsync_cb = 0; intr_cb[0] = 0; V0 = 0; }
HLE_FN(80032eb8, RestartCallback) { V0 = 0; }
HLE_FN(80032ee8, CheckCallback) { V0 = guest_in_callback() ? 1 : 0; }
HLE_FN(80032ef8, GetIntrMask) { V0 = 0xFFFF; }
HLE_FN(80032f10, SetIntrMask) { V0 = 0xFFFF; }

/* VSync(0): wait for the next vertical blank; VSync(n): until n blanks after
 * the previous call; VSync(1): no wait; VSync(-1): the blank counter. The
 * return value is horizontal lines (263 per blank) since the previous call. */
HLE_FN(80032b84, VSync) {
    s32 mode = (s32)A0;
    u32 before = last_vsync_vb;
    if (mode < 0) { timers_service(); V0 = vblank_count; return; }
    if (mode == 1) { timers_service(); V0 = (vblank_count - before) * 263; return; }
    if (mode == 2 && smooth_wait(&last_vsync_vb, 2)) { V0 = (vblank_count - before) * 263; return; }        /* sixty pictures a second: one more is shown on the way */
    {
        u32 target = mode == 0 ? vblank_count + 1 : before + (u32)mode;
        if (target <= vblank_count) target = vblank_count + 1;
        while ((s32)(vblank_count - target) < 0) wait_idle();
    }
    V0 = (vblank_count - before) * 263;
    last_vsync_vb = vblank_count;
}

/* ----------------------------------------------------------------- libpad
 * port 1 is a DualShock in analog mode, port 2 is empty */
static u32 pad_buf[2], pad_act[2], pad_act_len[2];
static u8 pad_align[2][6] = { { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF } };

void pads_vblank(void) {
    u32 b = pad_buf[0], i;
    if (pad_buf[1]) { WR8(pad_buf[1], 0xFF); WR8(pad_buf[1] + 1, 0); }
    if (!b) return;
    {
        u16 btn = platform_pad_buttons(0);
        u8 st[4];
        platform_sticks(st);
        WR8(b + 0, 0x00);
        WR8(b + 1, 0x73);
        WR8(b + 2, (u8)~btn);
        WR8(b + 3, (u8)(~btn >> 8));
        for (i = 0; i < 4; i++) WR8(b + 4 + i, st[i]);
    }
    if (pad_act[0]) {
        int small = 0, large = 0;
        for (i = 0; i < 6 && i < pad_act_len[0]; i++) {
            if (pad_align[0][i] == 0) small = RD8(pad_act[0] + i) & 1;
            if (pad_align[0][i] == 1) large = (int)RD8(pad_act[0] + i);
        }
        platform_rumble(small, large);
    }
}

HLE_FN(800461b4, PadInitDirect) { pad_buf[0] = A0; pad_buf[1] = A1; pads_vblank(); V0 = 1; }
HLE_FN(800460a4, PadStartCom) { V0 = 1; }
HLE_FN(80046170, PadStopCom) { platform_rumble(0, 0); V0 = 1; }
HLE_FN(80045ed4, PadGetState) { V0 = (A0 & 0xF0) ? 0 : 6; }           /* disconnected / stable */
HLE_FN(80045fa4, PadInfoMode) { V0 = (A0 & 0xF0) ? 0 : A1 == 1 ? 7 : A1 == 2 ? 7 : A1 == 3 ? 1 : A1 == 4 ? ((s32)A2 < 0 ? 2 : A2 == 0 ? 4 : 7) : 0; }
HLE_FN(80045d64, PadSetActAlign) { u32 p = (A0 >> 4) & 1, i; for (i = 0; i < 6; i++) pad_align[p][i] = (u8)RD8(A1 + i); V0 = 1; }
HLE_FN(80045d24, PadSetAct) { u32 p = (A0 >> 4) & 1; pad_act[p] = A1; pad_act_len[p] = A2; V0 = 1; }

/* ------------------------------------------------------- root counters */
static u32 rcnt_target[4];
HLE_FN(80042764, SetRCnt) { rcnt_target[A0 & 3] = A1 & 0xFFFF; V0 = 1; }
HLE_FN(80042800, GetRCnt) {
    u64 t = time_us();
    switch (A0 & 3) {
    case 0: V0 = (u32)(t * 33868800ull / 1000000ull) & 0xFFFF; break;   /* system clock */
    case 1: V0 = (u32)(t * 15734ull / 1000000ull) & 0xFFFF; break;      /* horizontal lines */
    case 2: V0 = (u32)(t * 33868800ull / 8000000ull) & 0xFFFF; break;   /* clock / 8 */
    default: V0 = vblank_count & 0xFFFF; break;
    }
    if ((A0 & 3) < 3 && rcnt_target[A0 & 3]) V0 %= rcnt_target[A0 & 3] + 1;
}
HLE_FN(80042838, StartRCnt) { V0 = 1; }
HLE_FN(80042868, StopRCnt) { V0 = 1; }
HLE_FN(8004289c, ResetRCnt) { V0 = 1; }
