/* The recompiled program's machine: registers, RAM, calls through registers,
 * the BIOS services the libraries reach through the A0/B0/C0 tables, and the
 * event clock that stands in for the console's interrupts. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "port.h"

cpu_t cpu;
u8 psx_ram[0x400000];
u8 psx_scratch[0x400];
volatile int rt_poll_count;
#ifdef REC_TRACE
u32 rt_cur_fn;
static u32 calls[0x200000 / 4], calls_order;
static u32 first_call[0x200000 / 4];
void rt_trace_fn(u32 a) {
    static u32 from = 1, to;
    u32 i = (a & 0x1FFFFF) / 4;
    rt_cur_fn = a;
    if (from == 1) { const char *s = getenv("HMBTN_CALLS"); from = 0; if (s) sscanf(s, "%u-%u", &from, &to); }
    if (!to || vblank_count < from) return;
    if (vblank_count >= to) {
        u32 k;
        for (k = 0; k < 0x200000 / 4; k++) if (calls[k]) rt_log("call %u %08x x%u %s\n", first_call[k], 0x80000000 + k * 4, calls[k], rt_func_name(0x80000000 + k * 4));
        exit(0);
    }
    if (!calls[i]++) first_call[i] = ++calls_order;
}
#endif

/* ---------------------------------------------------------------- logging */
static FILE *g_log;
void rt_log(const char *fmt, ...) {
    va_list ap;
    if (!g_log) { g_log = fopen("hmbtn.log", "w"); if (!g_log) g_log = stderr; }
    va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
    fflush(g_log);
}
void rt_fatal(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    rt_log("FATAL: %s\n", buf);
#ifdef REC_TRACE
    rt_log("  in function %08x\n", rt_cur_fn);
#endif
    rt_log("  pc-ra=%08x sp=%08x a0=%08x a1=%08x v0=%08x\n", RA, SP, A0, A1, V0);
    platform_message("Harvest Moon: Back to Nature - fatal error", buf);
    exit(1);
}

/* ---------------------------------------------------------- hardware access */
static int io_logged;
u32 mem_io_read(u32 a, int size) {
    if (io_logged < 200) { io_logged++; rt_log("io read%d %08x (ra %08x)\n", size * 8, a, RA); }
    return 0;
}
void mem_io_write(u32 a, u32 v, int size) {
    if (io_logged < 200) { io_logged++; rt_log("io write%d %08x = %08x (ra %08x)\n", size * 8, a, v, RA); }
}

static u32 cop0_sr = 0x40000000;
u32 cop0_read(int r) { return r == 12 ? cop0_sr : 0; }
void cop0_write(int r, u32 v) { if (r == 12) cop0_sr = v; }
void op_rfe(void) {}
void op_syscall(u32 pc) {
    /* the kernel's two system calls the libraries use */
    if (A0 == 1) { V0 = irq_enabled; irq_enabled = 0; }       /* EnterCriticalSection */
    else if (A0 == 2) { irq_enabled = 1; }                    /* ExitCriticalSection */
}
void op_break(u32 pc, u32 code) {
    static int n;   /* the kit's host calls: nothing listens, as on a console */
    if (n++ < 20) rt_log("break %u at %08x\n", code, pc);
}
void op_illegal(u32 pc, u32 word) { rt_fatal("illegal instruction %08x at %08x", word, pc); }
void fall_off(u32 pc) { rt_fatal("execution ran off the end of the code at %08x", pc); }

/* ------------------------------------------------------- indirect transfers */
static const rec_entry *find_in(const rec_image *im, u32 addr) {
    int lo = 0, hi = im->count - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (im->table[m].addr == addr) return &im->table[m];
        if (im->table[m].addr < addr) lo = m + 1; else hi = m - 1;
    }
    return 0;
}
/* the overlays share two load addresses: the one in RAM is recognised by its
 * first word, its own number */
static const rec_entry *find_entry(u32 addr) {
    int i;
    addr = (addr & 0x1FFFFFFF) | 0x80000000;
    if (addr < rec_images[0].text_hi) return find_in(&rec_images[0], addr);
    for (i = 1; i < rec_image_count; i++) {
        const rec_image *im = &rec_images[i];
        if (addr >= im->text_lo && addr < im->text_hi && RD32(im->base) == im->first_word) {
            const rec_entry *e = find_in(im, addr);
            if (e) return e;
        }
    }
    return 0;
}
const char *rt_func_name(u32 addr) {
    const rec_entry *e = find_entry(addr);
    return e && e->name[0] ? e->name : "?";
}

void call_indirect(u32 addr) {
    const rec_entry *e;
    if (addr == 0xA0 || addr == 0xB0 || addr == 0xC0) { bios_call(addr, T1); return; }
    e = find_entry(addr);
    if (!e) {
        extern int link_is_far(void); static int told;      /* the game that he plays over the internet told nonsense: that step is left out */
        if (!link_is_far()) rt_fatal("call to unknown address %08x", addr);
        if (told++ < 20) rt_log("a step that is none, %08x: left out\n", addr);
        V0 = 0; return;
    }
    e->fn();
}

void jump_indirect(u32 addr, u32 ra_in) {
    if (addr == ra_in) return;            /* jr through a copy of the return address */
    call_indirect(addr);                  /* a tail jump: the callee returns for us */
}

/* run a function of the program from the port (callbacks): its registers are
 * the interrupted code's, so they are saved around it as the kernel does */
int irq_enabled = 1;
static int in_guest_callback;
void guest_call(u32 fn, u32 a0, u32 a1) {
    cpu_t save = cpu;
    if (!fn) return;
    in_guest_callback++;
    /* on its own stack in the kernel's RAM, as the console's handler does: the
     * interrupted code may have its stack in the scratchpad */
    SP = in_guest_callback == 1 ? 0x8000F000u : (SP - 0x200) & ~7u;
    A0 = a0; A1 = a1;
    RA = 0;
    call_indirect(fn);
    cpu = save;
    in_guest_callback--;
}
int guest_in_callback(void) { return in_guest_callback; }

/* ------------------------------------------------------------- event clock */
void rt_poll(void) {
    rt_poll_count = 0;
    timers_step();
    if (in_guest_callback || !irq_enabled) return;
    timers_service();
}

/* -------------------------------------------------------------------- BIOS */
/* kernel heap (A0:39 InitHeap, A0:33 malloc ...): a simple first-fit list in RAM */
static u32 heap_base, heap_end;
static void heap_init(u32 base, u32 size) {
    heap_base = (base + 7) & ~7u; heap_end = base + size;
    WR32(heap_base, heap_end - heap_base);  /* free block: size | 0 */
    WR32(heap_base + 4, 0);
}
static u32 heap_alloc(u32 n) {
    u32 p = heap_base;
    n = ((n + 7) & ~7u) + 8;
    while (p && p < heap_end) {
        u32 sz = RD32(p), used = RD32(p + 4);
        if (!used && sz >= n) {
            if (sz - n >= 16) { WR32(p + n, sz - n); WR32(p + n + 4, 0); WR32(p, n); }
            WR32(p + 4, 1);
            return p + 8;
        }
        p += sz;
    }
    return 0;
}
static void heap_free(u32 a) { if (a) WR32(a - 8 + 4, 0); }

static void copy_str(char *dst, u32 src, int max) {
    int i;
    for (i = 0; i < max - 1; i++) { dst[i] = (char)RD8(src + i); if (!dst[i]) break; }
    dst[i] = 0;
}

/* printf with the console's arguments (a0 format, then a1.. and the stack) */
static void guest_printf(void) {
    char fmt[512], out[1024];
    u32 args[16]; int na = 0, i, o = 0;
    copy_str(fmt, A0, sizeof fmt);
    args[0] = A1; args[1] = A2; args[2] = A3;
    for (i = 3; i < 16; i++) args[i] = RD32(SP + 4 * (i + 1));   /* argument i+1 */
    for (i = 0; fmt[i] && o < (int)sizeof out - 64; i++) {
        char spec[32]; int s = 0;
        if (fmt[i] != '%') { out[o++] = fmt[i]; continue; }
        spec[s++] = fmt[i++];
        while (fmt[i] && strchr("-+ #0123456789.lh", fmt[i]) && s < 30) spec[s++] = fmt[i++];
        if (!fmt[i]) break;
        spec[s++] = fmt[i]; spec[s] = 0;
        if (fmt[i] == '%') { out[o++] = '%'; continue; }
        if (fmt[i] == 's') { char str[256]; copy_str(str, args[na++ & 15], sizeof str); o += snprintf(out + o, sizeof out - o, spec, str); }
        else { char sp2[32]; int k = 0, j; for (j = 0; spec[j]; j++) if (spec[j] != 'l' && spec[j] != 'h') sp2[k++] = spec[j]; sp2[k] = 0;
               o += snprintf(out + o, sizeof out - o, sp2, (int)args[na++ & 15]); }
    }
    out[o] = 0;
    rt_log("[game] %s", out);
    V0 = o;
}

void bios_call(u32 table, u32 fn) {
    if (table == 0xA0) {
        switch (fn) {
        case 0x13: /* setjmp: not supported */ V0 = 0; return;
        case 0x15: { u32 d = A0, s = A1; while (RD8(d)) d++; do { WR8(d++, RD8(s)); } while (RD8(s++)); V0 = A0; return; } /* strcat */
        case 0x17: { u32 a = A0, b = A1; for (;;) { int x = RD8(a++), y = RD8(b++); if (x != y || !x) { V0 = x - y; return; } } } /* strcmp */
        case 0x18: { u32 a = A0, b = A1, n = A2; V0 = 0; while (n--) { int x = RD8(a++), y = RD8(b++); if (x != y || !x) { V0 = x - y; break; } } return; } /* strncmp */
        case 0x19: { u32 d = A0, s = A1; do { WR8(d++, RD8(s)); } while (RD8(s++)); V0 = A0; return; } /* strcpy */
        case 0x1A: { u32 d = A0, s = A1, n = A2; while (n && RD8(s)) { WR8(d++, RD8(s++)); n--; } while (n--) WR8(d++, 0); V0 = A0; return; } /* strncpy */
        case 0x1B: { u32 s = A0, n = 0; while (RD8(s + n)) n++; V0 = n; return; } /* strlen */
        case 0x25: { u32 c = A0 & 0xFF; V0 = (c >= 'a' && c <= 'z') ? c - 32 : c; return; } /* toupper */
        case 0x26: { u32 c = A0 & 0xFF; V0 = (c >= 'A' && c <= 'Z') ? c + 32 : c; return; } /* tolower */
        case 0x2A: { u32 i; for (i = 0; i < A2; i++) WR8(A0 + i, RD8(A1 + i)); V0 = A0; return; } /* memcpy */
        case 0x2B: { u32 i; for (i = 0; i < A2; i++) WR8(A0 + i, A1); V0 = A0; return; } /* memset */
        case 0x2E: { u32 i; V0 = 0; for (i = 0; i < A2; i++) if (RD8(A0 + i) == (A1 & 0xFF)) { V0 = A0 + i; break; } return; } /* memchr */
        case 0x28: { u32 i; for (i = 0; i < A1; i++) WR8(A0 + i, 0); return; } /* bzero */
        case 0x33: V0 = heap_alloc(A0); return;   /* malloc */
        case 0x34: heap_free(A0); return;          /* free */
        case 0x37: { u32 n = A0 * A1, p = heap_alloc(n), i; for (i = 0; p && i < n; i++) WR8(p + i, 0); V0 = p; return; } /* calloc */
        case 0x39: heap_init(A0, A1); return;      /* InitHeap */
        case 0x3E: { char s[512]; copy_str(s, A0, sizeof s); rt_log("[game] %s\n", s); return; } /* puts */
        case 0x3F: guest_printf(); return;         /* printf */
        case 0x44: return;                          /* FlushCache */
        case 0x70: case 0x71: return;               /* _bu_init, _96_init */
        case 0xAB: card_info(A0); V0 = 1; return;  /* _card_info */
        case 0xAC: card_load(A0); V0 = 1; return;  /* _card_load */
        case 0x72: return;                          /* _96_remove */
        case 0x9F: return;                          /* SetMem */
        case 0xA0: case 0xA1: return;               /* _boot, SystemErrorBootOrDiskFailure */
        case 0x49: case 0x4A: return;               /* GPU_cw / gpu_send_dma etc */
        case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: V0 = (u32)-1; return; /* file io on A0 */
        case 0x3A: case 0x3B: case 0x3C: case 0x3D: return;
        case 0x56: case 0x57: return;
        case 0x5B: return;
        case 0x06: rt_fatal("game called exit");   /* exit */
        }
    } else if (table == 0xB0) {
        switch (fn) {
        case 0x07: event_deliver(A0, A1); return;           /* DeliverEvent */
        case 0x08: V0 = event_open(A0, A1, A2, A3); return; /* OpenEvent */
        case 0x09: event_close(A0); V0 = 1; return;         /* CloseEvent */
        case 0x0A: V0 = event_wait(A0); return;             /* WaitEvent */
        case 0x0B: V0 = event_test(A0); return;             /* TestEvent */
        case 0x0C: event_enable(A0, 1); V0 = 1; return;     /* EnableEvent */
        case 0x0D: event_enable(A0, 0); V0 = 1; return;     /* DisableEvent */
        case 0x12: case 0x13: case 0x14: V0 = 1; return;    /* InitPAD/StartPAD/StopPAD */
        case 0x15: case 0x16: V0 = 1; return;               /* PAD_init, PAD_dr */
        case 0x17: return;                                   /* ReturnFromException */
        case 0x18: return;                                   /* ResetEntryInt */
        case 0x19: return;                                   /* HookEntryInt */
        case 0x20: return;                                   /* UnDeliverEvent */
        case 0x32: V0 = card_open(A0, A1); return;          /* open */
        case 0x33: V0 = card_lseek(A0, A1, A2); return;     /* lseek */
        case 0x34: V0 = card_read(A0, A1, A2); return;      /* read */
        case 0x35: V0 = card_write(A0, A1, A2); return;     /* write */
        case 0x36: V0 = card_close(A0); return;             /* close */
        case 0x41: V0 = card_format(A0); return;            /* format */
        case 0x42: V0 = card_firstfile(A0, A1); return;     /* firstfile */
        case 0x43: V0 = card_nextfile(A0); return;          /* nextfile */
        case 0x45: V0 = card_erase(A0); return;             /* erase */
        case 0x4A: case 0x4B: case 0x4C: return;            /* InitCARD StartCARD StopCARD */
        case 0x4D: V0 = 1; return;                           /* _card_info_subfunc */
        case 0x4E: V0 = card_write_sector(A0, A1, A2); return; /* _card_write */
        case 0x4F: V0 = card_read_sector(A0, A1, A2); return;  /* _card_read */
        case 0x50: return;                                   /* _new_card */
        case 0x56: V0 = 0x200; return;                      /* GetC0Table */
        case 0x57: V0 = 0x874; return;                      /* GetB0Table */
        case 0x58: V0 = card_last_status(); return;         /* _card_chan */
        case 0x5B: return;                                   /* ChangeClearPad */
        case 0x5C: V0 = card_last_status(); return;         /* _card_status */
        case 0x5D: return;                                   /* _card_wait */
        case 0x3F: case 0x3D: { char s[256]; copy_str(s, A0, sizeof s); rt_log("[game] %s", s); return; }
        }
    } else if (table == 0xC0) {
        switch (fn) {
        case 0x02: case 0x03: return;   /* SysEnqIntRP, SysDeqIntRP */
        case 0x0A: return;               /* ChangeClearRCnt */
        }
    }
    rt_log("bios %02X:%02X not implemented (ra %08x)\n", table, fn, RA);
    V0 = 0;
}

/* --------------------------------------------------------------- start-up */
void rt_boot(const u8 *exe, u32 size) {
    u32 taddr, tsize, pc;
    memcpy(&pc, exe + 0x10, 4); memcpy(&taddr, exe + 0x18, 4); memcpy(&tsize, exe + 0x1C, 4);
    if (tsize > size - 0x800) tsize = size - 0x800;
    memcpy(PTR(taddr), exe + 0x800, tsize);
    memset(&cpu, 0, sizeof cpu);
    SP = 0x801FFF00;   /* SYSTEM.CNF: STACK=801FFF00 */
    rt_log("boot: exe %08x..%08x entry %08x\n", taddr, taddr + tsize, pc);
    call_indirect(pc);
    rt_fatal("the game's main returned");
}
