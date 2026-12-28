#include <stdlib.h>
/* The console's clock as the program sees it: vertical blanks at the NTSC
 * rate (each one shows the display, reads the controllers and runs the
 * program's VSync callback), the disc drive moving on with time,
 * and the kernel's events. */
#include <SDL.h>
#include "port.h"

#define VBLANK_US 16683   /* 59.94 Hz */

volatile u32 vblank_count;
int timers_turbo;
static u64 next_vblank;
static u64 t0, vtime;

u64 time_us(void) {
    if (timers_turbo) return vtime;
    return (u64)(SDL_GetPerformanceCounter() * 1000000.0 / SDL_GetPerformanceFrequency()) - t0;
}

void timers_init(void) {
    t0 = 0; vtime = 0; t0 = time_us();
    next_vblank = VBLANK_US;
}

/* called at loop back-edges: in turbo the program's own work takes this much */
void timers_step(void) { if (timers_turbo) vtime += 30; }

void timers_service(void) {
    static int busy, pending;
    u64 now;
    int vb = 0;
    if (busy) return;
    busy = 1;
    { static int to = -1; if (to < 0) to = getenv("HMBTN_TURBOTO") ? atoi(getenv("HMBTN_TURBOTO")) : 0;      /* tests: fast up to this blank, then at the real speed */
      if (to && timers_turbo && vblank_count >= (u32)to) { u64 v = vtime; timers_turbo = 0; t0 = 0; t0 = time_us() - v; rt_log("real speed from blank %u\n", vblank_count); } }
    now = time_us();
    if (now > next_vblank + 200000) next_vblank = now;   /* stopped in a debugger */
    while (now >= next_vblank) { next_vblank += VBLANK_US; vblank_count++; vb++; pending++; }
    if (vb) {
        { static int on = -1; extern u64 perf_flush_us, perf_px; extern u32 perf_flush_cmds, perf_flushes; if (on < 0) on = getenv("HMBTN_PERF") != 0;      /* tests: drawing cost of each second */
          if (on && vblank_count % 60 == 0) { rt_log("perf: blank %u, %llu us, %u batches, %u shapes, %llu kpixels\n", vblank_count, perf_flush_us, perf_flushes, perf_flush_cmds, perf_px / 1000); perf_px = 0; perf_flush_us = 0; perf_flushes = perf_flush_cmds = 0; } }
        { static int at = -1; if (at < 0) at = getenv("HMBTN_RAM") ? atoi(getenv("HMBTN_RAM")) : 0;     /* tests: write the memory to a file */
          if (at && vblank_count == (u32)at) { FILE *f = fopen("ram.bin", "wb"); if (f) { fwrite(psx_ram, 1, 0x200000, f); fclose(f); } if ((f = fopen("vram.bin", "wb"))) { u16 *v = (u16 *)malloc(0x100000); gpu_read_vram(0, 0, 1024, 512, v); fwrite(v, 1, 0x100000, f); fclose(f); free(v); } } }
        { extern int gpu_log_cmds; static int at = -1; if (at < 0) at = getenv("HMBTN_GPULOG") ? atoi(getenv("HMBTN_GPULOG")) : 0;
          gpu_log_cmds = at && vblank_count >= (u32)at && vblank_count < (u32)at + 2; }
        platform_pump();
        pads_vblank();
        platform_present();
    }
    /* the program's own vertical blank work: held back while it has
     * interrupts off or is inside a callback, never lost for long */
    if (pending > 4) pending = 4;
    while (pending && !guest_in_callback() && irq_enabled) { pending--; vsync_callbacks(); }
    while (vb-- > 0) spu_frame();
    cd_service();
    busy = 0;
}

/* let time pass inside a library call that waits on the hardware */
void wait_us(u32 us) {
    u64 end = time_us() + us;
    for (;;) {
        u64 now;
        timers_service();
        now = time_us();
        if (now >= end) break;
        if (timers_turbo) vtime += end - now < 500 ? end - now : 500;
        else if (end - now > 1500) SDL_Delay(1);
    }
}

/* wait for something to happen: sleep while the next vertical blank is
 * more than a millisecond and a half away */
void wait_idle(void) {
    u64 now;
    timers_service();
    now = time_us();
    if (timers_turbo) { if (next_vblank > now) vtime = next_vblank; }
    else if (next_vblank > now + 1500) SDL_Delay(1);
}

/* ------------------------------------------------------------ BIOS events */
#define MAX_EVENTS 32
static struct { u32 cls, spec, mode, func; int used, enabled, fired; } ev[MAX_EVENTS];

u32 event_open(u32 cls, u32 spec, u32 mode, u32 func) {
    int i;
    for (i = 0; i < MAX_EVENTS; i++) if (!ev[i].used) break;
    if (i == MAX_EVENTS) return 0xFFFFFFFF;
    ev[i].cls = cls; ev[i].spec = spec; ev[i].mode = mode; ev[i].func = func;
    ev[i].used = 1; ev[i].enabled = 0; ev[i].fired = 0;
    return 0xF1000000 | i;
}
void event_close(u32 id) { ev[(id & 0xFFFF) % MAX_EVENTS].used = 0; }
u32 event_test(u32 id) {
    int i = (id & 0xFFFF) % MAX_EVENTS;
    timers_service();
    if (ev[i].fired) { ev[i].fired = 0; return 1; }
    return 0;
}
u32 event_wait(u32 id) {
    int i = (id & 0xFFFF) % MAX_EVENTS, n = 0;
    while (!ev[i].fired && n++ < 5000) wait_us(1000);
    ev[i].fired = 0;
    return 1;
}
void event_enable(u32 id, int on) {
    int i = (id & 0xFFFF) % MAX_EVENTS;
    ev[i].enabled = on;
    if (!on) ev[i].fired = 0;
}
void event_deliver(u32 cls, u32 spec) {
    int i;
    for (i = 0; i < MAX_EVENTS; i++) {
        if (!ev[i].used || !ev[i].enabled || ev[i].cls != cls || ev[i].spec != spec) continue;
        if (ev[i].mode == 0x1000 && ev[i].func) guest_call(ev[i].func, 0, 0);
        else ev[i].fired = 1;
    }
}

/* HMBTN_WATCH=1: a thread that reports where the program is, twice a second */
static int SDLCALL watchdog(void *arg) {
    (void)arg;
    for (;;) {
        SDL_Delay(500);
#ifdef REC_TRACE
        extern u32 cd_stat_xa, cd_stat_data;
        rt_log("watch: vblank %u irq %d fn %08x ra %08x sp %08x xa %u data %u\n", vblank_count, irq_enabled,
               rt_cur_fn, RA, SP, cd_stat_xa, cd_stat_data);
#else
        rt_log("watch: vblank %u irq %d ra %08x\n", vblank_count, irq_enabled, RA);
#endif
    }
    return 0;
}
void timers_watchdog(void) {
    if (getenv("HMBTN_WATCH")) SDL_CreateThread(watchdog, "watch", 0);
}
