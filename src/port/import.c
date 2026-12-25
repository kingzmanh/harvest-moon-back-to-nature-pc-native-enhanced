/* The player's own disc: "hmbtn.exe --import FILE [FOLDER]" copies the disc image into the game folder's
 * disc\ (the installer runs that); at the first start without a disc the game asks for the image and does
 * the same. FILE is the .bin of Harvest Moon: Back to Nature (USA), or its .cue.
 * It is copied under another name first and gets its own when it is complete. */
#include <stdlib.h>
#include <direct.h>
#include "tracks.h"
#include "port.h"
#undef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>

void disc_close(void);      /* cdrom.c */
enum { GOOD = 0, UNREADABLE = 2, OTHER_GAME = 3, NOT_WRITTEN = 4, NO_BIN = 5 };
#define EXE_NAME "SLUS_011.15"
#define EXE_SIZE 323584u                /* the program this port was made from */
#define EXE_CRC  0xC00F26AAu
#define DISC_NAME "Harvest Moon - Back to Nature (USA).bin"

static u32 crc32_of(u32 c, const u8 *p, size_t n) {
    static u32 t[256]; u32 i; int k;
    if (!t[1]) for (i = 0; i < 256; i++) { u32 v = i; for (k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; t[i] = v; }
    c = ~c; while (n--) c = t[(c ^ *p++) & 255] ^ (c >> 8);
    return ~c;
}

/* the .bin that a .cue names; it lies beside it */
static int bin_of_cue(const char *cue, char *out, size_t n) {
    char line[1200]; FILE *f = fopen(cue, "r"); int found = 0;
    if (!f) return UNREADABLE;
    while (!found && fgets(line, sizeof line, f)) {
        char *a = strstr(line, "FILE"), *b, *s; size_t dir;
        if (!a) continue;
        if ((b = strchr(a, '"')) != 0) { a = b + 1; if (!(b = strchr(a, '"'))) continue; } else { a += 4; while (*a == ' ') a++; b = a + strcspn(a, " \t\r\n"); }
        *b = 0; s = strrchr(cue, '\\'); if (strrchr(cue, '/') > s) s = strrchr(cue, '/'); dir = s ? (size_t)(s - cue) + 1 : 0;
        snprintf(out, n, "%.*s%s", (int)dir, cue, a); found = 1;
    }
    fclose(f);
    if (!found) return UNREADABLE;
    if (!(f = fopen(out, "rb"))) { rt_log("import: %s is missing\n", out); return NO_BIN; }
    fclose(f); return GOOD;
}

static int right_disc(const char *bin) {
    u32 lba, size, i, crc = 0, left; u8 sec[2352];
    if (!disc_open(bin)) return UNREADABLE;
    disc_read_sector(16, sec); if (memcmp(sec + 25, "CD001", 5)) return UNREADABLE;
    if (!disc_find_file(EXE_NAME, &lba, &size)) return OTHER_GAME;
    for (left = size, i = 0; left; i++) { u32 k = left < 2048 ? left : 2048; if (!disc_read_sector(lba + i, sec)) return UNREADABLE; crc = crc32_of(crc, sec + 24, k); left -= k; }
    rt_log("import: %s has %u bytes, crc %08x\n", EXE_NAME, size, crc);
    return size == EXE_SIZE && crc == EXE_CRC ? GOOD : OTHER_GAME;
}

static int copy(const char *from, const char *folder) {
    static u8 b[1 << 20]; char to[1200], part[1210]; FILE *i, *o; size_t n; int ok;
    snprintf(to, sizeof to, "%s\\disc", folder); _mkdir(to);
    snprintf(to, sizeof to, "%s\\disc\\" DISC_NAME, folder); snprintf(part, sizeof part, "%s.part", to);
    if (!(i = fopen(from, "rb"))) return UNREADABLE;
    if (!(o = fopen(part, "wb"))) { fclose(i); rt_log("import: cannot write %s\n", part); return NOT_WRITTEN; }
    for (ok = 1; ok && (n = fread(b, 1, sizeof b, i)) > 0; ) ok = fwrite(b, 1, n, o) == n;
    if (ferror(i)) { fclose(i); fclose(o); remove(part); return UNREADABLE; }
    fclose(i); if (fclose(o)) ok = 0;
    if (ok) { remove(to); ok = rename(part, to) == 0; }
    if (!ok) { remove(part); rt_log("import: %s was not written\n", to); }
    return ok ? GOOD : NOT_WRITTEN;
}

int import_disc(const char *file, const char *folder) {
    char bin[1200]; const char *e = strrchr(file, '.'); int r = GOOD;
    snprintf(bin, sizeof bin, "%s", file);
    if (e && !_stricmp(e, ".cue")) r = bin_of_cue(file, bin, sizeof bin);
    if (r == GOOD) r = right_disc(bin);
    disc_close();
    if (r == GOOD) r = copy(bin, folder);
    rt_log("import: %s -> %s: %d\n", file, folder, r);
    return r;
}

/* the first start: 1 when the disc is there now */
int import_ask(void) {
    static const char *const why[] = { 0, 0, "That file could not be read as a PlayStation disc image.", "That is not the disc of Harvest Moon: Back to Nature (USA).",
        "The game folder could not be written (is the disk full?).", "The .bin that this .cue names is missing. Keep the two together." };
    for (;;) {
        char file[1100] = ""; OPENFILENAMEA of; int r; HCURSOR was;
        memset(&of, 0, sizeof of); of.lStructSize = sizeof of; of.lpstrTitle = "Pick your Harvest Moon: Back to Nature (USA) disc image";
        of.lpstrFilter = "PlayStation disc image (*.bin;*.cue)\0*.bin;*.cue\0All files\0*.*\0"; of.lpstrFile = file; of.nMaxFile = sizeof file;
        of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (!GetOpenFileNameA(&of)) return 0;
        was = SetCursor(LoadCursorA(0, (LPCSTR)IDC_WAIT)); r = import_disc(file, "."); SetCursor(was);
        if (r == GOOD) return 1;
        if (MessageBoxA(0, why[r], "Harvest Moon: Back to Nature", MB_RETRYCANCEL | MB_ICONERROR) != IDRETRY) return 0;
    }
}
