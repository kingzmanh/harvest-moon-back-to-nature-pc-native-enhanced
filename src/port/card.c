/* Memory cards as the kernel's "bu00:" files, on raw 128 KB card images
 * (memcards\card1.mcd, the format emulators use). Card calls finish at once
 * and report through the card events, as the console's do when they end. */
#include <stdlib.h>
#include "port.h"
void own_saved(const u8 *data, u32 n); void own_read(const u8 *data, u32 n); void own_start(void); void shed_saved(const u8 *data, u32 n); void shed_read(const u8 *data, u32 n); void shed_start(void); void cat_saved(const u8 *data, u32 n); void cat_read(const u8 *data, u32 n); void cat_start(void); void after_saved(const u8 *data, u32 n); void after_read(const u8 *data, u32 n); void after_start(void);        /* shed.c: the snow on the trees belongs to each save */

#define CARD_SIZE (128 * 1024)
#define SwCARD 0xF4000001
#define HwCARD 0xF0000011
#define EvSpIOE 0x0004
#define EvSpERROR 0x8000
#define EvSpTIMOUT 0x0100
#define EvSpNEW 0x2000

static u8 card[2][CARD_SIZE];
static int present[2];
static char card_path[2][512];
static u32 last_status;

static struct { int used, chan, first; u32 pos, size; } fds[8];

static void save_card(int c) {
    { extern int online_guest(void); if (online_guest()) { rt_log("card: on a friend's farm my own card stays as it is\n"); return; } }
    FILE *f = fopen(card_path[c], "wb");
    if (!f) { rt_log("card: cannot write %s\n", card_path[c]); return; }
    fwrite(card[c], 1, CARD_SIZE, f);
    fclose(f);
}

static void frame_checksum(u8 *fr) {
    u8 x = 0; int i;
    for (i = 0; i < 127; i++) x ^= fr[i];
    fr[127] = x;
}

static void format_card(int c) {
    int i;
    memset(card[c], 0, CARD_SIZE);
    card[c][0] = 'M'; card[c][1] = 'C'; frame_checksum(card[c]);
    for (i = 1; i < 16; i++) {
        u8 *e = card[c] + i * 128;
        e[0] = 0xA0; e[8] = 0xFF; e[9] = 0xFF;
        frame_checksum(e);
    }
    for (i = 16; i < 36; i++) {   /* broken sector list: none */
        u8 *e = card[c] + i * 128;
        e[0] = 0xFF; e[1] = 0xFF; e[2] = 0xFF; e[3] = 0xFF; e[8] = 0xFF; e[9] = 0xFF;
        frame_checksum(e);
    }
    card[c][63 * 128] = 'M'; card[c][63 * 128 + 1] = 'C'; frame_checksum(card[c] + 63 * 128);
}

void card_init(const char *dir) {
    int c;
    for (c = 0; c < 1; c++) {
        FILE *f;
        snprintf(card_path[c], sizeof card_path[c], "%s\\card%d.mcd", dir, c + 1);
        f = fopen(card_path[c], "rb");
        if (f && fread(card[c], 1, CARD_SIZE, f) == CARD_SIZE && card[c][0] == 'M' && card[c][1] == 'C') {
            fclose(f);
        } else {
            if (f) fclose(f);
            format_card(c);
            save_card(c);
            rt_log("card: created %s\n", card_path[c]);
        }
        present[c] = 1;
    }
}

/* "bu00:NAME" -> card 0, "bu10:NAME" -> card 1 */
static int parse_name(u32 a, char *name) {
    char s[64]; int i, c;
    for (i = 0; i < 63; i++) { s[i] = (char)RD8(a + i); if (!s[i]) break; }
    s[63] = 0;
    if (_strnicmp(s, "bu", 2) || !s[2] || !s[3]) return -1;
    c = s[2] - '0';
    strncpy(name, strchr(s, ':') ? strchr(s, ':') + 1 : s + 5, 21);
    name[20] = 0;
    return (c == 0 || c == 1) && present[c] ? c : -1;
}

static u8 *entry(int c, int i) { return card[c] + i * 128; }

static int find_file(int c, const char *name) {
    int i;
    for (i = 1; i < 16; i++) {
        u8 *e = entry(c, i);
        if (e[0] == 0x51 && !strncmp((char *)e + 10, name, 20)) return i;
    }
    return -1;
}

static int match(const char *pat, const char *s) {
    for (; *pat; pat++, s++) {
        if (*pat == '*') return 1;
        if (*pat != '?' && *pat != *s) return 0;
        if (!*s) return 0;
    }
    return *s == 0;
}

/* byte offset on the card of position pos in the file starting at block b */
static long file_offset(int c, int b, u32 pos) {
    while (pos >= 8192) {
        u8 *e = entry(c, b);
        u16 next = e[8] | e[9] << 8;
        if (next == 0xFFFF) return -1;
        b = next + 1; pos -= 8192;
    }
    return (long)b * 8192 + pos;
}

u32 card_open(u32 namea, u32 mode) {
    char name[24];
    int c = parse_name(namea, name), b, fd;
    if (c < 0) { last_status = EvSpTIMOUT; return (u32)-1; }
    b = find_file(c, name);
    if (b < 0 && (mode & 0x200)) {   /* create: the block count is in the top half */
        int nblk = (int)(mode >> 16), i, k = 0, list[15];
        if (nblk < 1) nblk = 1;
        for (i = 1; i < 16 && k < nblk; i++) if ((entry(c, i)[0] & 0xF0) == 0xA0) list[k++] = i;
        if (k < nblk) return (u32)-1;
        for (i = 0; i < nblk; i++) {
            u8 *e = entry(c, list[i]);
            memset(e, 0, 128);
            e[0] = nblk == 1 ? 0x51 : i == 0 ? 0x51 : i == nblk - 1 ? 0x53 : 0x52;
            if (i == 0) { u32 sz = nblk * 8192; memcpy(e + 4, &sz, 4); strncpy((char *)e + 10, name, 20); }
            if (i + 1 < nblk) { e[8] = (u8)(list[i + 1] - 1); e[9] = 0; } else { e[8] = 0xFF; e[9] = 0xFF; }
            frame_checksum(e);
            memset(card[c] + list[i] * 8192, 0, 8192);
        }
        save_card(c);
        b = list[0];
        rt_log("card: created file %s (%d blocks)\n", name, nblk);
    }
    if (b < 0) return (u32)-1;
    for (fd = 2; fd < 8; fd++) if (!fds[fd].used) break;
    if (fd == 8) return (u32)-1;
    fds[fd].used = 1; fds[fd].chan = c; fds[fd].first = b; fds[fd].pos = 0;
    memcpy(&fds[fd].size, entry(c, b) + 4, 4);
    return (u32)fd;
}

u32 card_lseek(u32 fd, u32 off, u32 whence) {
    if (fd >= 8 || !fds[fd].used) return (u32)-1;
    if (whence == 0) fds[fd].pos = off; else if (whence == 1) fds[fd].pos += off;
    return fds[fd].pos;
}

u32 card_read(u32 fd, u32 buf, u32 n) {
    u32 i;
    if (fd >= 8 || !fds[fd].used) return (u32)-1;
    for (i = 0; i < n; i++) {
        long o = file_offset(fds[fd].chan, fds[fd].first, fds[fd].pos + i);
        WR8(buf + i, o < 0 ? 0 : card[fds[fd].chan][o]);
    }
    fds[fd].pos += n;
    event_deliver(SwCARD, EvSpIOE);
    return n;
}

u32 card_write(u32 fd, u32 buf, u32 n) {
    u32 i;
    if (fd >= 8 || !fds[fd].used) return (u32)-1;
    for (i = 0; i < n; i++) {
        long o = file_offset(fds[fd].chan, fds[fd].first, fds[fd].pos + i);
        if (o >= 0) card[fds[fd].chan][o] = (u8)RD8(buf + i);
    }
    fds[fd].pos += n;
    save_card(fds[fd].chan);
    event_deliver(SwCARD, EvSpIOE);
    return n;
}

u32 card_close(u32 fd) {
    if (fd >= 8 || !fds[fd].used) return (u32)-1;
    fds[fd].used = 0;
    return fd;
}

u32 card_format(u32 namea) {
    char name[24];
    int c = parse_name(namea, name);
    if (c < 0) return 0;
    format_card(c); save_card(c);
    return 1;
}

u32 card_erase(u32 namea) {
    char name[24];
    int c = parse_name(namea, name), b;
    if (c < 0 || (b = find_file(c, name)) < 0) return 0;
    for (;;) {
        u8 *e = entry(c, b);
        u16 next = e[8] | e[9] << 8;
        e[0] = (u8)(0xA0 | (e[0] & 0x0F));
        frame_checksum(e);
        if (next == 0xFFFF) break;
        b = next + 1;
    }
    save_card(c);
    return 1;
}

/* DIRENTRY: name[20], attr, size, next, head, system[4] */
static struct { int chan, idx; char pat[24]; } dir_iter;

static u32 dir_scan(u32 dirent) {
    for (; dir_iter.idx < 16; dir_iter.idx++) {
        u8 *e = entry(dir_iter.chan, dir_iter.idx);
        char nm[21];
        if (e[0] != 0x51) continue;
        memcpy(nm, e + 10, 20); nm[20] = 0;
        if (!match(dir_iter.pat, nm)) continue;
        {
            int k; u32 sz;
            for (k = 0; k < 20; k++) WR8(dirent + k, (u8)nm[k]);
            memcpy(&sz, e + 4, 4);
            WR32(dirent + 20, 0x51); WR32(dirent + 24, sz); WR32(dirent + 28, 0);
            WR32(dirent + 32, dir_iter.idx); WR32(dirent + 36, 0);
        }
        dir_iter.idx++;
        return dirent;
    }
    return 0;
}

u32 card_firstfile(u32 namea, u32 dirent) {
    char name[24];
    int c = parse_name(namea, name);
    if (c < 0) return 0;
    dir_iter.chan = c; dir_iter.idx = 1;
    strncpy(dir_iter.pat, name[0] ? name : "*", sizeof dir_iter.pat - 1);
    return dir_scan(dirent);
}
u32 card_nextfile(u32 dirent) { return dir_scan(dirent); }

/* low level: card present on port 1 only */
void card_info(u32 chan) {
    int c = (chan >> 4) & 1;
    last_status = present[c] ? EvSpIOE : EvSpTIMOUT;
    event_deliver(SwCARD, last_status);
}
void card_load(u32 chan) {
    int c = (chan >> 4) & 1;
    last_status = present[c] ? EvSpIOE : EvSpTIMOUT;
    event_deliver(SwCARD, last_status);
}
u32 card_last_status(void) { return 0; }
u32 card_write_sector(u32 chan, u32 sector, u32 buf) {
    int c = (chan >> 4) & 1; u32 i;
    if (!present[c] || sector >= 1024) { event_deliver(HwCARD, EvSpTIMOUT); return 0; }
    for (i = 0; i < 128; i++) card[c][sector * 128 + i] = (u8)RD8(buf + i);
    save_card(c);
    event_deliver(HwCARD, EvSpIOE);
    return 1;
}
u32 card_read_sector(u32 chan, u32 sector, u32 buf) {
    int c = (chan >> 4) & 1; u32 i;
    if (!present[c] || sector >= 1024) { event_deliver(HwCARD, EvSpTIMOUT); return 0; }
    for (i = 0; i < 128; i++) WR8(buf + i, card[c][sector * 128 + i]);
    event_deliver(HwCARD, EvSpIOE);
    return 1;
}

/* ---------------------------------------------------------------- libmcrd
 * Every operation finishes at once; MemCardSync hands out its result. */
enum { McErrNone, McErrCardNotExist, McErrCardInvalid, McErrNewCard, McErrNotFormat, McErrFileNotExist, McErrAlreadyExist, McErrBlockFull };
static int mc_done, mc_cmd, mc_result;

static int mc_chan(u32 chan) { int c = (chan >> 4) & 1; return present[c] ? c : -1; }
static void mc_finish(int cmd, int result) { mc_done = 1; mc_cmd = cmd; mc_result = result; V0 = 1; }
static void mc_name(u32 a, char *s) { int i; for (i = 0; i < 21; i++) { s[i] = (char)RD8(a + i); if (!s[i]) break; } s[21] = 0; }

HLE_FN(8003eae4, MemCardInit) { V0 = 0; }
HLE_FN(8003ef70, MemCardStart) { V0 = 1; }
HLE_FN(8003efe0, MemCardStop) { V0 = 1; }
HLE_FN(8003f020, MemCardExist) { mc_finish(1, mc_chan(A0) < 0 ? McErrCardNotExist : McErrNone); }
HLE_FN(8003f3a4, MemCardAccept) { mc_finish(2, mc_chan(A0) < 0 ? McErrCardNotExist : McErrNone); }
HLE_FN(800403e8, MemCardCallback) { V0 = 0; }
HLE_FN(800403fc, MemCardSync) {
    if (!mc_done) { V0 = (u32)-1; return; }
    if (A1) WR32(A1, mc_cmd);
    if (A2) WR32(A2, mc_result);
    mc_done = 0;
    V0 = 1;
}

/* The game always wakes the player in the house. A save whose directory entry carries the mark "TREE"
 * (tools/marksave.py, in bytes the console leaves empty) starts beside the farm's tree instead: a save
 * for looking at the farm. The mark is gone once the game saves over it. */
void stones_test_field(void);
static int start_by_tree; int card_by_env;       /* card_by_env: the second player, by the same settings */
void o11_800ce744(void);
void o11_80104a90_orig(void);
OVL_HOOK(11, 80104a90, farm_startup) {
    shed_start(); cat_start(); after_start(); own_start();
    o11_80104a90_orig();
    if (!start_by_tree && !card_by_env) return;
    start_by_tree = card_by_env = 0;
    if (getenv("HMBTN_FARMMAP")) WR16(0x80070CF2, atoi(getenv("HMBTN_FARMMAP")) & 3);        /* tests: one of the 24 farms, building stage x 4 + season */
    if (getenv("HMBTN_FARMMAP") && RD16(0x80070CF2) == 3) {     /* tests: winter begins as in the game (field_daily_tick): no weeds, no crops; it shows none of them, but they would be in his way */
        int i; for (i = 0; i < 25 * 45; i++) { u32 a = 0x80071DFCu + (u32)i * 8; int v = RD16(a); if (v == 0x40 || (v >= 0x22 && v <= 0x30)) { WR16(a, v == 0x40 ? 0x167 : 0x168); WR16(a + 2, RD16(a)); WR16(a + 4, 0); WR16(a + 6, 0); } }
    }
    { int m = getenv("HMBTN_FARMMAP") ? atoi(getenv("HMBTN_FARMMAP")) : 0; if (m >= 80 && m < 92) WR16(0x80070D06, (m - 80) / 4); }        /* tests: his house of that size */
    WR32(0x800A046C, getenv("HMBTN_FARMMAP") ? (u32)atoi(getenv("HMBTN_FARMMAP")) : RD16(0x80070CF2));             /* the farm of this season, not the house */
    if (getenv("HMBTN_FARMMAP")) WR32(0x800A0470, atoi(getenv("HMBTN_FARMMAP")));         /* tests: a hole in a mine leads from here to the next */
    if (getenv("HMBTN_DAY")) WR16(0x80070CF4, atoi(getenv("HMBTN_DAY")) - 1);        /* tests: that day of the month */
    if (getenv("HMBTN_TIME")) {                     /* tests: that minute of the day */
        int t = atoi(getenv("HMBTN_TIME"));
        WR16(0x80070CF8, t / 60); WR16(0x80070CFA, t % 60); WR16(0x80070CFC, (t - 360) / 60); WR16(0x80070CFE, t % 60); WR16(0x80070D02, t);
        o11_800bfe3c();
    }
    WR32(0x800A0490, 0);                            /* he is up already */
    if (getenv("HMBTN_FARMMAP")) WR16(0x80128D66, 0xFFFF);         /* tests: no rabbits and squirrels, the pictures in memory are those of the saved season */
    WR32(0x80071B00, (u32)-6640); WR32(0x80071B04, 0); WR32(0x80071B08, 60);
    if (getenv("HMBTN_AT")) { int x = 0, z = 0, y = 0; sscanf(getenv("HMBTN_AT"), "%d,%d,%d", &x, &z, &y); WR32(0x80071B00, (u32)x); WR32(0x80071B04, (u32)y); WR32(0x80071B08, (u32)z); }       /* tests: standing there */
    if (getenv("HMBTN_ANIMALS")) {                  /* tests: "353:-2900,4300;..." those animals on the farm */
        const char *t = getenv("HMBTN_ANIMALS"); int id, x, z, n;
        for (; sscanf(t, "%d:%d,%d%n", &id, &x, &z, &n) == 3; t += n + (t[n] == ';')) {
            A0 = (u32)id; A1 = 0; o11_800ce744();
            if (V0) { u32 r = V0; WR16(r, id); WR16(r + 48, 1); WR16(r + 176, 40); WR32(r + 56, (u32)x); WR32(r + 60, 0); WR32(r + 64, (u32)z); }
            rt_log("animal %d: record %08x\n", id, V0);
        }
    }
    stones_test_field();
}

/* copy between RAM and a file on the card */
static int mc_file(int write, u32 chan, u32 namea, u32 buf, u32 ofs, u32 n) {
    char name[24];
    int c = mc_chan(chan), b; u32 i;
    if (c < 0) return McErrCardNotExist;
    mc_name(namea, name);
    b = find_file(c, name);
    if (b < 0) return McErrFileNotExist;
    start_by_tree = !write && !memcmp(entry(c, b) + 64, "TREE", 4);
    if (write) { memset(entry(c, b) + 64, 0, 4); frame_checksum(entry(c, b)); }
    for (i = 0; i < n; i++) {
        long o = file_offset(c, b, ofs + i);
        if (o < 0) return McErrCardInvalid;
        if (write) card[c][o] = (u8)RD8(buf + i); else WR8(buf + i, card[c][o]);
    }
    if (write) save_card(c);
    if (!ofs && n == 0x8000) { u8 *all = malloc(n); if (all) { for (i = 0; i < n; i++) all[i] = (u8)RD8(buf + i); if (write) { shed_saved(all, n); cat_saved(all, n); after_saved(all, n); own_saved(all, n); } else { shed_read(all, n); cat_read(all, n); after_read(all, n); own_read(all, n); } free(all); } }
    rt_log("card: %s %s, %u bytes at %u\n", write ? "saved" : "loaded", name, n, ofs);
    return McErrNone;
}
HLE_FN(8003fd4c, MemCardReadFile) { mc_finish(3, mc_file(0, A0, A1, A2, A3, RD32(SP + 16))); }
HLE_FN(8003ff6c, MemCardWriteFile) { mc_finish(4, mc_file(1, A0, A1, A2, A3, RD32(SP + 16))); }

/* the open-file calls: MemCardOpen(chan, name, mode), then data at an offset */
static struct { u32 chan; char name[24]; int open; } mc_open;
static int mc_data(int write, u32 buf, u32 ofs, u32 n) {
    int c = mc_chan(mc_open.chan), b; u32 i;
    if (!mc_open.open) return McErrFileNotExist;
    if (c < 0) return McErrCardNotExist;
    if ((b = find_file(c, mc_open.name)) < 0) return McErrFileNotExist;
    for (i = 0; i < n; i++) {
        long o = file_offset(c, b, ofs + i);
        if (o < 0) return McErrCardInvalid;
        if (write) card[c][o] = (u8)RD8(buf + i); else WR8(buf + i, card[c][o]);
    }
    if (write) save_card(c);
    return McErrNone;
}
HLE_FN(8003f6b4, MemCardOpen) {
    int c = mc_chan(A0);
    if (c < 0) { V0 = McErrCardNotExist; return; }
    mc_open.chan = A0; mc_name(A1, mc_open.name);
    mc_open.open = find_file(c, mc_open.name) >= 0;
    V0 = mc_open.open ? McErrNone : McErrFileNotExist;
}
HLE_FN(8003f83c, MemCardClose) { mc_open.open = 0; V0 = 0; }
HLE_FN(8003f880, MemCardReadData) { mc_finish(5, mc_data(0, A0, A1, A2)); }
HLE_FN(8003fae8, MemCardWriteData) { mc_finish(6, mc_data(1, A0, A1, A2)); }

static void put_dirent(u32 d, const u8 *e, int block) {
    int k; u32 sz;
    memcpy(&sz, e + 4, 4);
    for (k = 0; k < 20; k++) WR8(d + k, e[10 + k]);
    WR32(d + 20, 0x50); WR32(d + 24, sz); WR32(d + 28, 0); WR32(d + 32, block * 64); WR32(d + 36, 0);
}
HLE_FN(8004018c, MemCardGetDirentry) {
    char pat[24];
    int c = mc_chan(A0), i, seen = 0, n = 0;
    int ofs = (int)RD32(SP + 16), max = (int)RD32(SP + 20);
    if (c < 0) { V0 = McErrCardNotExist; return; }
    mc_name(A1, pat);
    for (i = 1; i < 16 && seen < ofs + max; i++) {
        const u8 *e = entry(c, i);
        char nm[21];
        if (e[0] != 0x51) continue;
        memcpy(nm, e + 10, 20); nm[20] = 0;
        if (!match(pat, nm)) continue;
        if (seen++ < ofs) continue;
        if (A2) put_dirent(A2 + n * 40, e, i);
        n++;
    }
    if (A3) WR32(A3, n);
    V0 = McErrNone;
}

HLE_FN(80040518, MemCardCreateFile) {
    char name[24];
    int c = mc_chan(A0), n = (int)A2, i, k = 0, list[15];
    if (c < 0) { V0 = McErrCardNotExist; return; }
    mc_name(A1, name);
    if (find_file(c, name) >= 0) { V0 = McErrAlreadyExist; return; }
    if (n < 1) n = 1;
    for (i = 1; i < 16 && k < n; i++) if ((entry(c, i)[0] & 0xF0) == 0xA0) list[k++] = i;
    if (k < n) { V0 = McErrBlockFull; return; }
    for (i = 0; i < n; i++) {
        u8 *e = entry(c, list[i]);
        memset(e, 0, 128);
        e[0] = i == 0 ? 0x51 : i == n - 1 ? 0x53 : 0x52;
        if (i == 0) { u32 sz = (u32)n * 8192; memcpy(e + 4, &sz, 4); memcpy(e + 10, name, strlen(name) < 20 ? strlen(name) : 20); }
        if (i + 1 < n) { e[8] = (u8)(list[i + 1] - 1); e[9] = 0; } else { e[8] = 0xFF; e[9] = 0xFF; }
        frame_checksum(e);
        memset(card[c] + list[i] * 8192, 0, 8192);
    }
    save_card(c);
    rt_log("card: created file %s (%d blocks)\n", name, n);
    V0 = McErrNone;
}
HLE_FN(80040614, MemCardFormat) {
    int c = mc_chan(A0);
    if (c < 0) { V0 = McErrCardNotExist; return; }
    format_card(c); save_card(c);
    V0 = McErrNone;
}
HLE_FN(80041ac4, MemCardUnformat) { rt_log("card: unformat ignored\n"); V0 = mc_chan(A0) < 0 ? McErrCardNotExist : McErrNone; }

/* ----------------------------------------------------------------- libmcx
 * The PocketStation: every card here is a plain memory card, so each request
 * is accepted and ends with "not that kind of card". */
static int mcx_cmd, mcx_result;
static void mcx(int cmd) { mcx_cmd = cmd; mcx_result = mc_chan(A0) < 0 ? 1 : 2; V0 = 1; }
HLE_FN(80042f74, McxGetApl) { mcx(1); }
HLE_FN(800430d4, McxExecApl) { mcx(2); }
HLE_FN(80043264, McxGetTime) { mcx(3); }
HLE_FN(80043394, McxGetMem) { mcx(4); }
HLE_FN(80043604, McxSetMem) { mcx(5); }
HLE_FN(80043fc4, McxShowTrans) { mcx(6); }
HLE_FN(800440d4, McxHideTrans) { mcx(7); }
HLE_FN(80044154, McxCurrCtrl) { mcx(8); }
HLE_FN(800443d4, McxSetLED) { mcx(9); }
HLE_FN(80044344, McxGetSerial) { mcx(10); }
HLE_FN(800447c4, McxExecFlag) { mcx(11); }
HLE_FN(800445e4, McxAllInfo) { mcx(12); }
HLE_FN(80044284, McxFlashAcs) { mcx(13); }
HLE_FN(80043874, McxReadDev) { mcx(14); }
HLE_FN(80043c14, McxWriteDev) { mcx(15); }
HLE_FN(80044484, McxCardType) { mcx(19); }
HLE_FN(800444b0, McxGetMcxInfo) { mcx(19); }
HLE_FN(80045254, McxStartCom) { V0 = 1; }
HLE_FN(800452c4, McxStopCom) { V0 = 1; }
HLE_FN(80045888, McxSync) {
    int busy = mcx_cmd != 0;
    if (A1) WR32(A1, mcx_cmd);
    if (A2) WR32(A2, busy ? mcx_result : 0);
    mcx_cmd = 0;
    V0 = busy ? 1 : (u32)-1;
}
