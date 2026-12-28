/* The port's modules and what they share. */
#pragma once
#include <stdio.h>
#include "recomp_rt.h"
#include "rec_funcs.h"   /* the recompiled functions, f_XXXXXXXX */

/* rt_core.c */
void rt_log(const char *fmt, ...);
void rt_fatal(const char *fmt, ...);
void rt_boot(const u8 *exe, u32 size);
void bios_call(u32 table, u32 fn);
void guest_call(u32 fn, u32 a0, u32 a1);
int guest_in_callback(void);
const char *rt_func_name(u32 addr);
extern int irq_enabled;

/* timers.c: the console's clock, vertical blank and periodic services */
void timers_init(void);
void timers_watchdog(void);
extern int timers_turbo;      /* tests: no waiting, time moves only as the game does */
void timers_service(void);
void timers_step(void);
u64 time_us(void);
extern volatile u32 vblank_count;
void wait_us(u32 us);         /* let time pass, delivering events */
void wait_idle(void);         /* sleep until about the next event */

/* events (BIOS) */
u32 event_open(u32 cls, u32 spec, u32 mode, u32 func);
void event_close(u32 id);
u32 event_test(u32 id);
u32 event_wait(u32 id);
void event_enable(u32 id, int on);
void event_deliver(u32 cls, u32 spec);

/* card.c: memory cards through the kernel's file calls */
void card_init(const char *dir);
void card_info(u32 chan);
void card_load(u32 chan);
u32 card_open(u32 name, u32 mode);
u32 card_lseek(u32 fd, u32 off, u32 whence);
u32 card_read(u32 fd, u32 buf, u32 n);
u32 card_write(u32 fd, u32 buf, u32 n);
u32 card_close(u32 fd);
u32 card_format(u32 name);
u32 card_firstfile(u32 name, u32 dirent);
u32 card_nextfile(u32 dirent);
u32 card_erase(u32 name);
u32 card_write_sector(u32 chan, u32 sector, u32 buf);
u32 card_read_sector(u32 chan, u32 sector, u32 buf);
u32 card_last_status(void);

/* gte.c: what the console rounds away, kept for the graphics card */
typedef struct { u32 xy; float x, y, z; int area; } xy_shadow_t;      /* z 0: not known; area: a corner of the area's own model */
extern xy_shadow_t xy_shadow[0x100000];                      /* one per word of RAM */
typedef struct { float r[3][3], t[3], h, ofx, ofy; } gte_camera_t;
void gte_camera(gte_camera_t *c);
extern int gte_model;                                       /* the game draws the faces of a model just now: 1 the area's own, 2 a door, 3 another thing in it */
void gte_move(int x, int y, int z);

/* gpu.c */
typedef struct {
    int clip_x1, clip_y1, clip_x2, clip_y2, ofs_x, ofs_y;
    u32 tpage; int rect_flip_x, rect_flip_y;
    int tw_mask_x, tw_mask_y, tw_off_x, tw_off_y;
    int mask_set, mask_check;
    int disp_x, disp_y, disp_w, disp_h, disp_rgb24, disp_on, disp_interlace;
} gpu_state_t;
extern gpu_state_t gpu;
extern u16 vram[1024 * 1024];
void gpu_reset(void);
void gpu_gp0(u32 w);
void gpu_write_vram(int x, int y, int w, int h, const u16 *src);
void gpu_read_vram(int x, int y, int w, int h, u16 *dst);
void gpu_copy_vram(int sx, int sy, int dx, int dy, int w, int h);
void gpu_fill_vram(int x, int y, int w, int h, u16 c);
int gpu_render_display(u32 *out, int maxw, int maxh, int *ow, int *oh);
int gpu_render_display_hd(u32 *out, int maxw, int maxh, int *ow, int *oh);
void gpu_hd_rebuild(void);
void gpu_hd_flush(void);       /* draw the queued 3x primitives */
const u32 *gpu_hd_display(int *w, int *h, int *pitch);
extern int gpu_gl;             /* the large picture is made by the graphics card (glr.c), not by pool.c's threads */
extern u32 gpu_src;            /* where in RAM the word given to gpu_gp0 comes from, 0 unknown */
void glr_flush(void);
void glr_present(const u32 *px, int w, int h);
extern int gpu_hd, gpu_hd_dirty, gpu_scale, gpu_smooth;

/* pool.c: work split by rows over every core */
typedef void (*rows_fn)(void *ctx, int y0, int y1);
void par_rows(rows_fn fn, void *ctx, int y0, int y1);

/* enhance.c: Lanczos-3 enlargement with anti-ringing, then CAS sharpening */
void enhance_frame(const u32 *src, int sw, int sh, u32 *dst, int dw, int dh, float sharp);

/* cdrom.c: the disc image */
int disc_open(const char *path);
int disc_read_sector(u32 lba, u8 *out2352);
int disc_find_file(const char *name, u32 *lba, u32 *size);
u32 disc_sector_count(void);
void cd_service(void);          /* the drive, as time passes */
void cd_init(void);

/* spu.c */
void spu_init(void);
void spu_mix(s16 *out, int frames);
void spu_frame(void);                   /* a vertical blank of sound, for the speakers */
void xa_push(const u8 *sector);         /* an XA audio sector from the drive */
void xa_reset(void);
void spu_cd_initvol(void);         /* CdInit's CD volume and enable */
extern u8 spu_ram[512 * 1024];

/* platform.c */
int platform_init(void);
void platform_present(void);
void platform_pump(void);
void platform_message(const char *title, const char *text);
u16 platform_pad_buttons(int port);     /* active-high PSX bit layout */
void platform_audio(const s16 *pcm, int frames);
void platform_rumble(int small, int large);
int platform_sticks(u8 *out4);          /* right x, y, left x, y (128 = centre) */
extern int port_hidden;                 /* HMBTN_HIDDEN: tests, no window and no sound */
extern int platform_quit;

/* hle_etc.c */
void pads_vblank(void);
void vsync_callbacks(void);
void sound_tick(void);
