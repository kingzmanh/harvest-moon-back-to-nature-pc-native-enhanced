/* The disc: the player's .bin image (MODE2/2352), libcd's commands and the
 * drive's pace. Data sectors arrive at 75 or 150 a second after a seek, as on
 * the console; XA audio sectors go to the sound mixer while real-time ADPCM
 * is on. */
#include <stdlib.h>
#include "port.h"

/* ----------------------------------------------------------- disc image */
static FILE *disc;
static u32 disc_sectors;

int disc_open(const char *path) {
    disc = fopen(path, "rb");
    if (!disc) return 0;
    fseek(disc, 0, SEEK_END);
    disc_sectors = (u32)(ftell(disc) / 2352);
    return disc_sectors > 16;
}
void disc_close(void) { if (disc) fclose(disc); disc = 0; disc_sectors = 0; }
u32 disc_sector_count(void) { return disc_sectors; }

int disc_read_sector(u32 lba, u8 *out) {
    if (!disc || lba >= disc_sectors) { memset(out, 0, 2352); return 0; }
    fseek(disc, (long)lba * 2352, SEEK_SET);
    return fread(out, 1, 2352, disc) == 2352;
}

/* ISO9660 lookup of "\\DIR\\NAME.EXT;1" (case-insensitive, version optional) */
int disc_find_file(const char *name, u32 *lba, u32 *size) {
    u8 sec[2352], dir[2048 * 16];
    u32 dlba, dsize;
    char part[64];
    const char *p = name;
    disc_read_sector(16, sec);
    if (memcmp(sec + 24 + 1, "CD001", 5)) return 0;
    dlba = sec[24 + 156 + 2] | sec[24 + 156 + 3] << 8 | sec[24 + 156 + 4] << 16 | (u32)sec[24 + 156 + 5] << 24;
    dsize = sec[24 + 156 + 10] | sec[24 + 156 + 11] << 8 | sec[24 + 156 + 12] << 16 | (u32)sec[24 + 156 + 13] << 24;
    while (*p == '\\' || *p == '/') p++;
    for (;;) {
        int n = 0, last, found = 0;
        u32 off, i, nsec;
        while (*p && *p != '\\' && *p != '/' && n < 63) part[n++] = *p++;
        part[n] = 0;
        last = !*p;
        while (*p == '\\' || *p == '/') p++;
        { char *semi = strchr(part, ';'); if (semi) *semi = 0; }
        nsec = (dsize + 2047) / 2048;
        if (nsec > 16) nsec = 16;
        for (i = 0; i < nsec; i++) { disc_read_sector(dlba + i, sec); memcpy(dir + i * 2048, sec + 24, 2048); }
        for (off = 0; off < nsec * 2048;) {
            u8 *r = dir + off;
            char fn[64]; int l, k;
            if (r[0] == 0) { off = (off / 2048 + 1) * 2048; continue; }
            l = r[32]; if (l > 63) l = 63;
            for (k = 0; k < l; k++) fn[k] = (char)r[33 + k];
            fn[l] = 0;
            { char *semi = strchr(fn, ';'); if (semi) *semi = 0; }
            if (!_stricmp(fn, part)) {
                dlba = r[2] | r[3] << 8 | r[4] << 16 | (u32)r[5] << 24;
                dsize = r[10] | r[11] << 8 | r[12] << 16 | (u32)r[13] << 24;
                found = 1;
                break;
            }
            off += r[0];
        }
        if (!found) return 0;
        if (last) { *lba = dlba; *size = dsize; return 1; }
    }
}

static inline u32 bcd(u32 v) { return (v / 10) * 16 + v % 10; }
static inline u32 unbcd(u32 v) { return (v >> 4) * 10 + (v & 15); }
static u32 loc_to_lba(u32 a) { return (unbcd(RD8(a)) * 60 + unbcd(RD8(a + 1))) * 75 + unbcd(RD8(a + 2)) - 150; }
static void lba_to_loc(u32 lba, u32 a) {
    lba += 150;
    WR8(a, bcd(lba / 4500)); WR8(a + 1, bcd((lba / 75) % 60)); WR8(a + 2, bcd(lba % 75)); WR8(a + 3, 0);
}

/* ------------------------------------------------------------ the drive */
#define RESULT_BUF 0x8000FF00u   /* the kernel's corner of RAM: results for callbacks */

static struct {
    u8 mode, status, last_com;
    u8 result[8];           /* of the last command, for CdSync */
    int error;              /* read past the end of the disc */
    u32 setloc;             /* target of Setloc */
    int reading;            /* ReadN / ReadS in progress */
    u32 lba;                /* next sector to read */
    u64 next_us;            /* when it arrives */
    u8 sector[2352];        /* the last data sector (CdGetSector) */
    u8 last_hdr[8];         /* GetlocL */
    u32 last_lba;
    int data_ready;         /* a data sector waits (no ready callback) */
    u8 filter_file, filter_chan;
    int muted;
    u32 ready_cb, sync_cb, data_cb;
} cd;

void cd_init(void) {
    memset(&cd, 0, sizeof cd);
    cd.status = 0x02;   /* motor on */
    cd.result[0] = cd.status;
}

static void put_result(u32 res) {
    int i;
    if (!res) return;
    cd.result[0] = cd.last_com == 0x10 || cd.last_com == 0x11 ? cd.result[0] : cd.status;
    for (i = 0; i < 8; i++) WR8(res + i, cd.result[i]);
}

static u32 sector_us(void) { return (cd.mode & 0x80) ? 1000000 / 150 : 1000000 / 75; }
static int load_log(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_LOADLOG") != 0; return on; }

static void start_read(void) {
    s32 dist = (s32)cd.setloc - (s32)cd.last_lba;
    u32 seek = 20000 + (u32)(abs(dist) / 30);   /* 20 ms, more for long seeks */
    if (seek > 250000) seek = 250000;
    cd.lba = cd.setloc;
    cd.reading = 1; cd.error = 0;
    if (load_log()) rt_log("CdReadN/S lba %u mode %02x (ra %08x) vb %u\n", cd.setloc, cd.mode, RA, vblank_count);
    cd.status = 0x02 | 0x20;
    cd.next_us = time_us() + seek;
    xa_reset();
}
static void stop_read(void) { cd.reading = 0; cd.status = 0x02; }

/* -------------------------------------------------------- sector arrival */
u32 cd_stat_xa, cd_stat_data;
static void deliver(void) {
    u8 s[2352];
    u8 submode;
    disc_read_sector(cd.lba, s);
    memcpy(cd.last_hdr, s + 12, 4);
    memcpy(cd.last_hdr + 4, s + 16, 4);
    cd.last_lba = cd.lba;
    cd.lba++;
    submode = s[18];
    /* XA audio while real-time ADPCM is on */
    if ((cd.mode & 0x40) && (submode & 0x04) && (s[15] == 2)) {
        if (!(cd.mode & 0x08) || (s[16] == cd.filter_file && s[17] == cd.filter_chan)) {
            if (!cd.muted) xa_push(s);
            cd_stat_xa++;
        }
        return;
    }
    memcpy(cd.sector, s, 2352);
    cd_stat_data++;
    if (cd.ready_cb && !guest_in_callback() && irq_enabled) {
        WR8(RESULT_BUF, cd.status);
        guest_call(cd.ready_cb, 1, RESULT_BUF);   /* CdlDataReady */
    } else {
        cd.data_ready = 1;
    }
}

void cd_service(void) {
    u64 now;
    int n = 0;
    if (!cd.reading) return;
    now = time_us();
    while (cd.reading && now >= cd.next_us && n++ < 16) {
        cd.next_us += sector_us();
        if (cd.lba >= disc_sectors) { stop_read(); cd.error = 1; break; }
        deliver();
    }
    if (now > cd.next_us + 500000) cd.next_us = now;
}

/* ---------------------------------------------------------------- libcd */
static int do_command(u32 com, u32 param, u32 res) {
    u8 *r = cd.result;
    cd.last_com = (u8)com;
    if (com != 0x11 && com != 0x10) cd.error = 0;
    switch (com) {
    case 0x01: break;                                           /* Nop */
    case 0x02: if (param) cd.setloc = loc_to_lba(param); break; /* Setloc */
    case 0x03: break;                                           /* Play (no audio tracks) */
    case 0x06: case 0x1B:                                       /* ReadN, ReadS */
        if (param) cd.setloc = loc_to_lba(param);
        start_read();
        break;
    case 0x07: case 0x08: case 0x09:                            /* Standby, Stop, Pause */
        stop_read(); xa_reset(); break;
    case 0x0A: stop_read(); cd.mode = 0; break;                 /* Init */
    case 0x0B: cd.muted = 1; break;                             /* Mute */
    case 0x0C: cd.muted = 0; break;                             /* Demute */
    case 0x0D: if (param) { cd.filter_file = (u8)RD8(param); cd.filter_chan = (u8)RD8(param + 1); } break;
    case 0x0E: if (param) cd.mode = (u8)RD8(param); break;      /* Setmode */
    case 0x0F: r[1] = cd.mode; r[2] = 0; r[3] = cd.filter_file; r[4] = cd.filter_chan; break;
    case 0x10: memcpy(r, cd.last_hdr, 8); break;                /* GetlocL */
    case 0x11: {                                                /* GetlocP */
        u32 l = cd.last_lba + 150, rel = cd.last_lba;
        r[0] = 1; r[1] = 1;
        r[2] = (u8)bcd(rel / 4500); r[3] = (u8)bcd((rel / 75) % 60); r[4] = (u8)bcd(rel % 75);
        r[5] = (u8)bcd(l / 4500); r[6] = (u8)bcd((l / 75) % 60); r[7] = (u8)bcd(l % 75);
        break;
    }
    case 0x15: case 0x16: if (param) cd.setloc = loc_to_lba(param); cd.last_lba = cd.setloc; break; /* SeekL/P */
    default: rt_log("cd: command %02x\n", com); break;
    }
    put_result(res);
    return 1;
}

HLE_FN(80033844, CdInit) { cd_init(); spu_cd_initvol(); rt_log("CdInit\n"); V0 = 1; }
HLE_FN(800367c4, CdStatus) { V0 = cd.status; }
HLE_FN(800367d4, CdMode) { V0 = cd.mode; }
HLE_FN(80035a14, CdLastCom) { V0 = cd.last_com; }
HLE_FN(800367e4, CdLastPos) { V0 = RESULT_BUF + 16; lba_to_loc(cd.last_lba, V0); }
HLE_FN(80035a24, CdFlush) { V0 = 0; }
HLE_FN(80035a44, CdSync) { put_result(A1); V0 = cd.error ? 5 : 2; }   /* CdlDiskError, CdlComplete */
HLE_FN(800367f4, CdReady) {
    if (A0 == 0) {   /* wait for a sector */
        int n = 0;
        while (!cd.data_ready && cd.reading && n++ < 3000) wait_us(1000);
    } else if (!cd.data_ready) {
        timers_service();
    }
    put_result(A1);
    if (cd.data_ready) { cd.data_ready = 0; V0 = 1; } else V0 = 0;
}
HLE_FN(80036814, CdSyncCallback) { u32 o = cd.sync_cb; cd.sync_cb = A0; V0 = o; }
HLE_FN(80036834, CdReadyCallback) { u32 o = cd.ready_cb; cd.ready_cb = A0; V0 = o; }
HLE_FN(80035a64, CdControl) { V0 = do_command(A0 & 0xFF, A1, A2); }
HLE_FN(80035ba0, CdControlF) { V0 = do_command(A0 & 0xFF, A1, 0); }
HLE_FN(80035cd4, CdControlB) { V0 = do_command(A0 & 0xFF, A1, A2); }
HLE_FN(80036854, CdGetSector) {
    u32 off = (cd.mode & 0x20) ? 12 : 24, n = A1 * 4, i;
    if (n > 2352 - off) n = 2352 - off;
    for (i = 0; i < n; i++) WR8(A0 + i, cd.sector[off + i]);
    if (cd.data_cb) guest_call(cd.data_cb, 0, 0);
    V0 = 1;
}
HLE_FN(80036974, CdGetSector2) { f_80036854(); }
HLE_FN(80036a84, CdDataCallback) { u32 o = cd.data_cb; cd.data_cb = A0; V0 = o; }
HLE_FN(80036ab4, CdDataSync) { V0 = 0; }

HLE_FN(80033a14, CdSearchFile) {
    char name[64]; int i;
    u32 lba, size;
    for (i = 0; i < 63; i++) { name[i] = (char)RD8(A1 + i); if (!name[i]) break; }
    name[63] = 0;
    if (!disc_find_file(name, &lba, &size)) { rt_log("CdSearchFile %s: not found\n", name); V0 = 0; return; }
    lba_to_loc(lba, A0);
    WR32(A0 + 4, size);
    {   /* the name without the path, as libcd keeps it */
        const char *b = strrchr(name, '\\'); b = b ? b + 1 : name;
        for (i = 0; i < 15 && b[i]; i++) WR8(A0 + 8 + i, b[i]);
        WR8(A0 + 8 + i, 0);
    }
    rt_log("CdSearchFile %s: lba %u size %u\n", name, lba, size);
    V0 = A0;
}

/* CdRead: the sectors are copied at once, so CdReadSync always finds the
 * read finished */
HLE_FN(80036524, CdRead) {
    u32 n = A0, buf = A1, i;
    u8 s[2352];
    cd.mode = (u8)A2;
    stop_read(); cd.last_com = 0x06; cd.error = 0;
    if (load_log()) rt_log("CdRead lba %u x%u -> %08x (ra %08x) vb %u\n", cd.setloc, n, buf, RA, vblank_count);
    for (i = 0; i < n; i++) {
        u32 off = (cd.mode & 0x20) ? 12 : 24, sz = (cd.mode & 0x20) ? 2340 : 2048, k;
        disc_read_sector(cd.setloc + i, s);
        for (k = 0; k < sz; k++) WR8(buf + i * sz + k, s[off + k]);
    }
    if (n) cd.last_lba = cd.setloc + n - 1;
    V0 = 1;
}
HLE_FN(800366c0, CdReadSync) { put_result(A1); V0 = 0; }
HLE_FN(80036384, CdReadBreak) { V0 = 0; }
