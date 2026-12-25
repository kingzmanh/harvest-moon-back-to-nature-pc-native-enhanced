/* Runtime for the recompiled code: the console's registers and memory as the
 * generated C (src/gen) sees them, and the hooks it calls. */
#pragma once
#include <stdint.h>
#include <string.h>

typedef uint8_t u8;   typedef int8_t s8;
typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32;
typedef uint64_t u64; typedef int64_t s64;

typedef struct { u32 r[32]; u32 hi, lo; } cpu_t;
extern cpu_t cpu;

#define AT cpu.r[1]
#define V0 cpu.r[2]
#define V1 cpu.r[3]
#define A0 cpu.r[4]
#define A1 cpu.r[5]
#define A2 cpu.r[6]
#define A3 cpu.r[7]
#define T0 cpu.r[8]
#define T1 cpu.r[9]
#define T2 cpu.r[10]
#define T3 cpu.r[11]
#define T4 cpu.r[12]
#define T5 cpu.r[13]
#define T6 cpu.r[14]
#define T7 cpu.r[15]
#define S0 cpu.r[16]
#define S1 cpu.r[17]
#define S2 cpu.r[18]
#define S3 cpu.r[19]
#define S4 cpu.r[20]
#define S5 cpu.r[21]
#define S6 cpu.r[22]
#define S7 cpu.r[23]
#define T8 cpu.r[24]
#define T9 cpu.r[25]
#define K0 cpu.r[26]
#define K1 cpu.r[27]
#define GP cpu.r[28]
#define SP cpu.r[29]
#define FP cpu.r[30]
#define RA cpu.r[31]
#define HI cpu.hi
#define LO cpu.lo

/* ---- memory: 2 MB of RAM (mirrored over KUSEG/KSEG0/KSEG1) and the 1 KB
 * scratchpad. Anything else is the hardware, which the port does not emulate:
 * accesses there are logged (mem_io). */
extern u8 psx_ram[0x400000];      /* the console has 2 MB; the second half is room for the packets of a wide picture (wide.c) */
extern u8 psx_scratch[0x400];
u32 mem_io_read(u32 a, int size);
void mem_io_write(u32 a, u32 v, int size);

static inline u8 *MP(u32 a) {
    u32 p = a & 0x1FFFFFFF;
    if (p < 0x00800000) return psx_ram + (p & 0x3FFFFF);
    if ((p & 0xFFFFFC00) == 0x1F800000) return psx_scratch + (p & 0x3FF);
    return 0;
}
/* host pointer for a console address the port knows to be RAM (never NULL) */
static inline void *PTR(u32 a) { u8 *p = MP(a); return p ? p : psx_ram; }

static inline u32 RD8(u32 a)  { u8 *p = MP(a); return p ? *p : mem_io_read(a, 1); }
static inline u32 RD16(u32 a) { u8 *p = MP(a); u16 v; if (!p) return mem_io_read(a, 2); memcpy(&v, p, 2); return v; }
static inline u32 RD32(u32 a) { u8 *p = MP(a); u32 v; if (!p) return mem_io_read(a, 4); memcpy(&v, p, 4); return v; }
static inline void WR8(u32 a, u32 v)  { u8 *p = MP(a); if (p) *p = (u8)v; else mem_io_write(a, v, 1); }
static inline void WR16(u32 a, u32 v) { u8 *p = MP(a); u16 x = (u16)v; if (p) memcpy(p, &x, 2); else mem_io_write(a, v, 2); }
static inline void WR32(u32 a, u32 v) { u8 *p = MP(a); if (p) memcpy(p, &v, 4); else mem_io_write(a, v, 4); }

/* unaligned word loads and stores, little-endian R3000 semantics */
static inline u32 op_lwl(u32 rt, u32 a) {
    u32 w = RD32(a & ~3u);
    switch (a & 3) {
    case 0: return (rt & 0x00FFFFFF) | (w << 24);
    case 1: return (rt & 0x0000FFFF) | (w << 16);
    case 2: return (rt & 0x000000FF) | (w << 8);
    default: return w;
    }
}
static inline u32 op_lwr(u32 rt, u32 a) {
    u32 w = RD32(a & ~3u);
    switch (a & 3) {
    case 0: return w;
    case 1: return (rt & 0xFF000000) | (w >> 8);
    case 2: return (rt & 0xFFFF0000) | (w >> 16);
    default: return (rt & 0xFFFFFF00) | (w >> 24);
    }
}
static inline void op_swl(u32 a, u32 rt) {
    u32 m = RD32(a & ~3u);
    switch (a & 3) {
    case 0: m = (m & 0xFFFFFF00) | (rt >> 24); break;
    case 1: m = (m & 0xFFFF0000) | (rt >> 16); break;
    case 2: m = (m & 0xFF000000) | (rt >> 8); break;
    default: m = rt; break;
    }
    WR32(a & ~3u, m);
}
static inline void op_swr(u32 a, u32 rt) {
    u32 m = RD32(a & ~3u);
    switch (a & 3) {
    case 0: m = rt; break;
    case 1: m = (m & 0x000000FF) | (rt << 8); break;
    case 2: m = (m & 0x0000FFFF) | (rt << 16); break;
    default: m = (m & 0x00FFFFFF) | (rt << 24); break;
    }
    WR32(a & ~3u, m);
}

static inline void op_mult(u32 a, u32 b) { s64 m = (s64)(s32)a * (s32)b; LO = (u32)m; HI = (u32)((u64)m >> 32); }
static inline void op_multu(u32 a, u32 b) { u64 m = (u64)a * b; LO = (u32)m; HI = (u32)(m >> 32); }
/* division by zero and overflow give what the R3000 gives */
static inline void op_div(u32 a, u32 b) {
    s32 n = (s32)a, d = (s32)b;
    if (d == 0) { LO = n >= 0 ? 0xFFFFFFFF : 1; HI = a; }
    else if (a == 0x80000000u && d == -1) { LO = 0x80000000u; HI = 0; }
    else { LO = (u32)(n / d); HI = (u32)(n % d); }
}
static inline void op_divu(u32 a, u32 b) {
    if (b == 0) { LO = 0xFFFFFFFF; HI = a; }
    else { LO = a / b; HI = a % b; }
}

u32 cop0_read(int r);
void cop0_write(int r, u32 v);
void op_rfe(void);
void op_syscall(u32 pc);
void op_break(u32 pc, u32 code);
void op_illegal(u32 pc, u32 word);
void fall_off(u32 pc);

u32 gte_read(int r);            /* 0..31 data, 32..63 control */
void gte_write(int r, u32 v);
void gte_store_xy(u32 a, int n);      /* SXY0..2 to memory, remembering the exact place and depth (gte.c) */
void gte_op(u32 cmd);

/* calls and jumps through registers */
void call_indirect(u32 addr);
void jump_indirect(u32 addr, u32 ra_in);

/* events (vertical blank, disc, MDEC) are delivered at loop back-edges */
extern volatile int rt_poll_count;
void rt_poll(void);
#define POLL() do { if (++rt_poll_count >= 2048) rt_poll(); } while (0)

#ifdef REC_TRACE
extern u32 rt_cur_fn;
void rt_trace_fn(u32 a);        /* counts calls between HMBTN_CALLS=from-to blanks */
#define TRACE_FN(a) rt_trace_fn(a)
#else
#define TRACE_FN(a) ((void)0)
#endif

typedef struct { u32 addr; void (*fn)(void); const char *name; } rec_entry;
/* a code image: the executable (key 0) or an overlay (its member number in
 * A_FILE.BIN), with the address it is loaded at, the range of its code, its
 * first word (every overlay starts with its own number) and its functions */
typedef struct { int key; u32 base, text_lo, text_hi, first_word; const rec_entry *table; int count; } rec_image;
extern const rec_image rec_images[];
extern const int rec_image_count;

/* functions the port implements natively (tools/recomp.py looks for these at
 * the start of a line): FN replaces the recompiled body, HOOK also keeps the
 * original as f_ADDRESS_orig / oNN_ADDRESS_orig; OVL_ is for overlay NN */
#define HLE_FN(addr, name) void f_##addr(void)
#define HOOK_FN(addr, name) void f_##addr(void)
#define OVL_FN(nn, addr, name) void o##nn##_##addr(void)
#define OVL_HOOK(nn, addr, name) void o##nn##_##addr(void)
