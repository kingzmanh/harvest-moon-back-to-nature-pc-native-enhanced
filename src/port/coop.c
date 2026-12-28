/* The other player as this game shows him: what he does and where he stands arrives with every picture (link.c), his
 * pictures are the farmer's own out of the game's memory. Player 2 wears other clothes: assets/player2.hml says of
 * every dot whether it is cap, brim, overalls, bag or scarf. The pictures lie below the console's picture memory
 * (gpu.c), so shadows, lights and the filters see him like everybody else. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "glr.h"
#include "jump.h"
#include "link.h"
#include "online.h"

#define PLAYER 0x80071A00u
#define POSE   (PLAYER + 656)       /* the same for what a scene has him do */
#define SPRITE (PLAYER + 608)       /* his animation: +4 number, +5 picture, +6 clock, +20 file, +24 pictures */
#define HERO   0x80071B00u
#define FRAME  RD32(0x8005E3C0u)
#define PAUSED (RD32(0x8006C844u) & 0x8000000)
#define FILE_LEN 0x49000
#define NCELL 28        /* the place of the last two is for games.c, the two before for the 256 colours of his face on the map */
void f_80015f80(void); void f_80015ee8(void); float catch_big(int code); void o11_80107e2c(void); void f_800158e4(void); void o11_800ca24c_orig(void);

typedef struct { int image, pal, body, w, h, spark; u32 used; } cell_t;
typedef struct { u16 image, pal, w, h; u32 off, n; } dress_t;
static u8 *mine_, *file; static u32 pack_ = 0xBE08; static int nimage = 277;       /* the file that is read: the farmer's, or a thing's for a moment */
static dress_t *dr; static u8 *dots; static u32 ndr;
static cell_t cell[NCELL]; static u32 drawn; static int on = -1;

/* for everything out of the ordinary (hot spring, fishing, milking, shearing, drinking, falling asleep ...) he has a small file of
 * his own, 27 in a row on the disc; an animation out of file n is counted from 256 * (n + 1). Here is where each one's pictures lie */
enum { BOOKS = 27, BOOK_LEN = 7 * 2048 };
#define BOOK_AT 0x3CB8800u
#define BOOK_IN 0x8007BFF8u         /* the game reads the one that it needs to here, its number is at 0x80128800 */
static const u16 PACK_AT[BOOKS] = { 424, 424, 496, 380, 508, 484, 148, 260, 460, 424, 776, 420, 352, 480, 360, 312, 424, 360, 1788, 700, 804, 540, 3012, 1960, 780, 380, 3012 };
static u8 *book_[BOOKS]; static int set_; static u8 *was_; static u32 was_pack;
#define F16(o) ((u16)(file[o] | file[(o) + 1] << 8))
#define F32(o) (F16(o) | (u32)F16((o) + 2) << 16)
#define SECTION(i) F32(16 + (i) * 4)       /* pictures, part lists, parts, ranges, frames */

static int ready(void) {
    char path[600], *base; FILE *f; u8 *b; long n;
    if (on >= 0) return on;
    if (!link_role) return 0; on = 0;
    base = SDL_GetBasePath(); snprintf(path, sizeof path, "%sassets/player2.hml", base ? base : ""); SDL_free(base);
    if (!(f = fopen(path, "rb"))) { rt_log("player 2: no %s\n", path); return 0; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc((size_t)n + 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n || memcmp(b, "HMP2", 4)) { fclose(f); free(b); return 0; }
    fclose(f); memcpy(&ndr, b + 4, 4); dr = (dress_t *)(b + 8); dots = b + 8 + ndr * sizeof *dr;
    return on = 1;
}

/* the farmer's file as the game has it in memory; other scenes put another one there, so he keeps his own copy */
static int keep_file(void) {
    u32 at = RD32(SPRITE + 20), bank = RD32(SPRITE + 24);
    if (mine_) return 1;
    if (bank - at != 0xBE08 || RD8(bank) != 13 || RD16(bank + 2) != 277) return 0;
    file = mine_ = malloc(FILE_LEN); memcpy(file, psx_ram + (at & 0x3FFFFF), FILE_LEN); return 1;
}

static const u8 *book(int b) {
    static u8 bad[BOOKS]; u32 lba, size, k; u8 sec[2352], *p; if (b < 0 || b >= BOOKS || bad[b]) return 0;
    if (book_[b]) return book_[b];
    if (!disc_find_file("\\A_FILE.BIN;1", &lba, &size) || !(p = malloc(BOOK_LEN + 16))) return 0;
    memset(p + BOOK_LEN, 0, 16); for (k = 0; k < 7; k++) { disc_read_sector(lba + (BOOK_AT + (u32)b * BOOK_LEN) / 2048 + k, sec); memcpy(p + k * 2048, sec + 24, 2048); }
    if (p[16] != 0x24 || p[PACK_AT[b]] != 13) { free(p); bad[b] = 1; rt_log("player 2: no pictures in file %d\n", b); return 0; }
    return book_[b] = p;
}
#define B16(o) (p[o] | p[(o) + 1] << 8)
static int in_book(int a, int k) {       /* while he changes the numbers are still the other file's */
    int b = (a >> 8) - 1, r, f; const u8 *p = book(b); if (!p) return 0;
    r = B16(28); f = B16(32); a = r + (a & 255) * 4; return a < f && k >= 0 && f + B16(a + 2) + k * 10 + 10 <= PACK_AT[b];
}
static int in_file(int a, int k) { u32 r, f; if (!file || set_) return 1; r = SECTION(3) + (u32)a * 4; f = SECTION(4); return k >= 0 && r < f && f + F16(r + 2) + (u32)k * 10 + 10 <= pack_; }        /* the same for the large file */
static int open_book(const state_t *s) { int b = (s->anim >> 8) - 1; if (b < 0) return in_file(s->anim, s->frame); if (!in_book(s->anim, s->frame)) return 0; was_ = file; was_pack = pack_; file = book_[b]; pack_ = PACK_AT[b]; nimage = F16(pack_ + 2); set_ = (512 + b) << 12; return 1; }
static void close_book(void) { if (set_) { file = was_; pack_ = was_pack; nimage = 277; set_ = 0; } }

#define THING 8192u                 /* so much is read of a thing's file: most take 2048, a few run on */
/* a picture or a palette, unpacked */
static int unpack(int image, u16 *out, int most) {
    const int thing_ = file != mine_ && pack_ == 0x100; const u32 end = thing_ ? THING : ~0u; u32 r = SECTION(0) + (u32)image * 8, b = pack_ + 4, e; int k, n = F16(r + 4) * F16(r + 6) * 2, i = 0; u8 *o = (u8 *)out;
    if (thing_ && r + 8 > end) return 0;
    for (k = 0; k < nimage && b + 12 < end && memcmp(file + b + 4, file + r, 8); k++) b += ((F32(b) & 0xFFFFFF) + 3) / 4 * 4 + 12;
    if (thing_ && (k == nimage || b + 12 >= end)) for (b = pack_ + 4, k = 0; k < nimage && b + 12 < end && memcmp(file + b + 8, file + r + 4, 4); k++) b += ((F32(b) & 0xFFFFFF) + 3) / 4 * 4 + 12;       /* a thing whose list names another place in the memory than the picture itself: the size tells */
    if (k == nimage || n > most || b + 12 >= end) return 0;
    e = F32(b) >> 24; b += 12;
    if (e & 12) { if (thing_ && b + (u32)n > end) return 0; memcpy(o, file + b, (size_t)n); return n / 2; }
    while (i < n) { if (thing_ && b + 130 > end) return 0; int c = (s8)file[b++]; if (c < 0) for (; c && i < n; c++) o[i++] = file[b++]; else { for (; c && i < n; c--) o[i++] = file[b]; b++; } }
    return n / 2;
}

/* his clothes, from dark to light; 1 cap, 2 brim, 4 overalls, 5 bag, 6 scarf */
static const u8 CLOTH[7][4][3] = { {{0}},
    {{20,4,6},{110,16,20},{206,38,34},{255,96,74}}, {{40,30,20},{140,112,72},{226,200,146},{255,244,208}}, {{0}},
    {{8,20,10},{22,66,34},{48,120,58},{120,186,96}}, {{20,10,6},{80,44,24},{140,84,48},{190,130,84}}, {{50,34,4},{160,110,10},{238,186,34},{255,236,110}} };
static const float TOP[7] = { 1, 0.95f, 1, 1, 0.85f, 1, 1 };
static u16 dyed(u16 c, int k) {
    int m = c & 31, g = c >> 5 & 31, b = c >> 10 & 31, i, j; float t; u16 o = c & 0x8000;
    if (g > m) m = g;
    if (b > m) m = b;
    t = fminf(m / 31.0f / TOP[k], 1) * 3; i = t >= 3 ? 2 : (int)t; t -= i;
    for (j = 0; j < 3; j++) o |= (u16)((int)((CLOTH[k][i][j] * (1 - t) + CLOTH[k][i + 1][j] * t) * 31 / 255 + 0.5f) << j * 5);
    return o ? o : 0x0421;
}

/* the groom has pictures of his own, cap, brim and scarf in the same colours as ever and nothing else in them: his colours are enough */
void coop_groom(u16 *c) {
    int i, r, g, b, hi, lo, h, s; for (i = 0; i < 256; i++) if (c[i] & 0x7FFF) {
        r = c[i] & 31; g = c[i] >> 5 & 31; b = c[i] >> 10 & 31; hi = r > g ? r : g; if (b > hi) hi = b; lo = r < g ? r : g; if (b < lo) lo = b; if (hi == lo) continue;
        h = 60 * (hi == r ? g - b : hi == g ? b - r : r - g) / (hi - lo) + (hi == r ? 0 : hi == g ? 120 : 240); if (h < 0) h += 360; s = 100 * (hi - lo) / hi; if (hi < 4) continue;
        if (h > 185 && h < 235 && s > 45) c[i] = dyed(c[i], 1); else if (s > 62 && h >= 17 && h < 48) c[i] = dyed(c[i], 2); else if (s > 62 && (h < 17 || h > 345) && hi > 7) c[i] = dyed(c[i], 6);
    }
}

/* the clinic, a talk about the child, the dance ...: these scenes bring pictures of the farmer along, 8 bits a dot. In the second player's
 * game that is himself: assets/player2_scenes.hml knows them by their sum; his clothes get colours of their own at free places of the list */
static struct { int x, y; u16 was[256]; } list_[8]; static int nlist;      /* the lists of the set that is on its way */
void coop_scene_list(int x, int y) { if (nlist < 8) { list_[nlist].x = x; list_[nlist++].y = y; } }
static int a_set;       /* a whole set is being unpacked */
int coop_scene_picture(u16 *data, int w, int h) {
    static u8 *b; static int state; static u32 np, ng; u32 i, k, sum = 2166136261u, off, n; u8 *d = (u8 *)data, *q, *t, *e; const u32 len = (u32)w * (u32)h * 2;
    { extern int scene_looks_on(void); if (link_role != (scene_looks_on() ? 1 : 2) || state < 0 || (link_role == 1 && h == 1 && !a_set)) return 0; }        /* I look on: it is the other one who acts there */
    if (!state) {
        char path[600], *base = SDL_GetBasePath(); FILE *f; long size; state = -1; snprintf(path, sizeof path, "%sassets/player2_scenes.hml", base ? base : ""); SDL_free(base);
        if (!(f = fopen(path, "rb"))) { rt_log("player 2: no %s\n", path); return 0; }
        fseek(f, 0, SEEK_END); size = ftell(f); rewind(f); b = malloc((size_t)size); if (!b || fread(b, 1, (size_t)size, f) != (size_t)size || memcmp(b, "HMS1", 4)) { fclose(f); return 0; }
        fclose(f); memcpy(&np, b + 4, 4); memcpy(&ng, b + 8, 4); state = 1;
    }
    if (h != 1 || w != 256) { for (i = 0; i < ng && (*(u16 *)(b + 12 + np * 12 + i * 16 + 4) != w || *(u16 *)(b + 12 + np * 12 + i * 16 + 6) != h); i++); if (i == ng) return 0; }
    { const u8 top = h == 1 && w == 256 ? 0x7F : 0xFF; for (k = 0; k < len; k++) sum = (sum ^ (k & 1 ? d[k] & top : d[k])) * 16777619u; }
    if (h == 1 && w == 256) {
        for (i = 0; i < np; i++) { u16 was[256]; q = b + 12 + i * 12; if (memcmp(q, &sum, 4)) continue; memcpy(&n, q + 4, 4); memcpy(&off, q + 8, 4); memcpy(was, data, 512); if (nlist < 8) memcpy(list_[nlist].was, data, 512); t = b + 12 + np * 12 + ng * 16 + off;
            for (k = 0; k < n; k++, t += 4) data[t[0]] = dyed(was[t[1]], t[2]);
            if (getenv("HMBTN_LINKLOG")) rt_log("player 2: his clothes in list %u, blank %u\n", i, vblank_count);
            return 1; }
        return 0;
    }
    for (i = 0; i < ng; i++) { q = b + 12 + np * 12 + i * 16; if (memcmp(q, &sum, 4)) continue; memcpy(&off, q + 8, 4); memcpy(&n, q + 12, 4); t = b + 12 + np * 12 + ng * 16 + off; e = d + len;
        for (; n--; t += 2) for (k = t[0]; k-- && d < e; d++) if (t[1]) *d = t[1];
        if (getenv("HMBTN_LINKLOG")) rt_log("player 2: his clothes on picture %u, %dx%d, blank %u\n", i, w, h, vblank_count);
        return 1; }
    return 0;
}

/* a set of pictures on its way to the picture memory: the game sends them line by line, so they are looked at when they are all there */
HOOK_FN(80017300, DecodeContainer0D) {
    u32 p = A0, i, n; const int x = (s16)A1, y = (s16)A2, ax = (s16)A3, ay = (s16)RD32(SP + 16), mode = (int)RD32(SP + 20); static u16 t[128 * 128]; int dressed = 0;
    nlist = 0; a_set++; f_80017300_orig(); a_set--; if (!link_role || RD8(p) != 13) return;
    for (n = RD16(p + 2), p += 4, i = 0; i < n; i++, p += ((RD32(p) & 0xFFFFFF) + 3) / 4 * 4 + 12) {
        const int kind = (int)(RD32(p) >> 24), w = RD16(p + 8), h = RD16(p + 10), far_ = (kind & 3) == 2, still = far_ && w >= 256 && mode == 2, l = (s16)RD16(p + 4) + (still ? 0 : far_ ? ax : x), o = (s16)RD16(p + 6) + (still ? 0 : far_ ? ay : y);
        if (h < 2 || w < 1 || w * h > 128 * 128) continue;
        gpu_read_vram(l, o, w, h, t); if (coop_scene_picture(t, w, h)) { gpu_write_vram(l, o, w, h, t); dressed++; }
    }
    if (!dressed) for (i = 0; i < (u32)nlist; i++) gpu_write_vram(list_[i].x, list_[i].y, 256, 1, list_[i].was);        /* the chicken contest and the dog race: the same colours, pictures of their own */
}

/* the picture in these colours: where it lies below the console's memory */
static cell_t *picture(int key, int pal, int eight, int body) {
    const int image = key & 0xFFF;
    static u16 pix[32768], col[256]; int i, old = 0, x, y, n; cell_t *c; u16 *to; u32 k, a, b; const dress_t *d = 0;
    for (i = 0; i < NCELL; i++) { if (cell[i].used && cell[i].image == key && cell[i].pal == pal && cell[i].body == body) { cell[i].used = drawn; return &cell[i]; } if (cell[i].used < cell[old].used) old = i; }
    c = &cell[old]; memset(c, 0, sizeof *c); memset(col, 0, sizeof col);
    if (!unpack(image, pix, sizeof pix) || !unpack(pal, col, sizeof col)) return 0;
    c->image = key; c->pal = pal; c->body = body; c->used = drawn;
    c->w = F16(SECTION(0) + (u32)image * 8 + 4) * (eight ? 2 : 4); c->h = F16(SECTION(0) + (u32)image * 8 + 6);
    if (c->w > 128 || c->h > 128) { c->used = 0; return 0; }
    to = vram + (512 + old / 8 * 128) * 1024 + old % 8 * 128;
    for (y = 0; y < 128; y++) memset(to + y * 1024, 0, 256);
    for (y = 0; y < c->h; y++) for (x = 0; x < c->w; x++) { int q = y * c->w + x; const u8 *p = (const u8 *)pix; to[y * 1024 + x] = col[eight ? p[q] : p[q / 2] >> (q & 1) * 4 & 15]; }
    if (!eight) for (c->spark = 1, i = 1; i < 16; i++) if ((col[i] & 31) < 26 || (col[i] >> 10 & 31) > 9) c->spark = 0;
    if (body) {
        int p = pal == 89 || pal == 90 || pal == 91 || pal == 99 || pal == 112 ? 163 : pal;      /* the same picture with another metal */
        for (k = 0; k < ndr; k++) if (dr[k].image == image + (key >> 12 >= 512 ? (key >> 12) - 511 : 0) * 2048 && dr[k].pal == p) d = &dr[k];
        if (!d || d->w != c->w || d->h != c->h) rt_log("player 2: no clothes for picture %d, palette %d\n", image, pal);
        else for (n = 0, k = 0; k < d->n; k++) { a = dots[d->off + k * 2] | (u32)dots[d->off + k * 2 + 1] << 8; for (b = (a & 0xFFF) + 1; b--; n++) if (a >> 12) { u16 *t = &to[n / c->w * 1024 + n % c->w]; if (*t) *t = dyed(*t, (int)(a >> 12)); } }
    }
    glr_own(old % 8 * 128, 512 + old / 8 * 128, 128, 128);
    return c;
}
int coop_sparks(const glr_prim_t *p) { return p->tpy >= 512 && cell[(p->tpy - 512 + p->vmin) / 128 * 8 + (p->tpx + p->umin) / 128].spark; }

static u32 frame_of(const state_t *s) { u32 r = SECTION(3) + (u32)(s->anim & 255) * 4; return SECTION(4) + F16(r + 2) + (u32)s->frame * 10; }
static int image_of(const state_t *s) { u32 f = frame_of(s), l; if (F16(f) > 0xFFFD) return -1; l = SECTION(1) + F16(f) * 4u; return F16(SECTION(2) + F16(l + 2)); }

/* the game's own rule (anim_tick) */
static void tick(state_t *s) {
    u32 f; int stays, c, n; if (!open_book(s)) return; f = frame_of(s); stays = (file[f + 6] + 1) >> 1; c = file[f + 7]; n = (s16)F16(SECTION(3) + (u32)(s->anim & 255) * 4); close_book();
    if (++s->ticks < stays) return;
    s->ticks = 0; s->frame++;
    if (s->frame >= n && !(c & 0x80)) s->frame = c & 0x7F;
    if (c == 0xFF) { s->ticks = stays; s->frame--; } else if (c & 0x80) s->frame = c & 0x7F;
}

/* the game's own drawing (text_sprite_draw), from his pictures */
static void draw(u32 list, int x, int y, const state_t *s, const int *tint, int two) {
    u32 f, l, p; int n, k;
    if (!open_book(s)) return; f = frame_of(s); if (F16(f) > 0xFFFD) { close_book(); return; }
    l = SECTION(1) + F16(f) * 4u; n = (s16)F16(l); p = SECTION(2) + F16(l + 2);
    for (k = n - 1; k >= 0; k--) {
        u32 q = p + (u32)k * 12, at = RD32(FRAME + 280), uv[4]; int image = F16(q), pal = F16(q + 2), attr = file[q + 8], body = file[q + 9] == 0x80, i, u, v, L, T; cell_t *c;
        if (tint[0] != -1) { int own = pal; if (body) pal = tint[0]; if (own == tint[1]) pal = tint[2]; }
        if (!(c = picture(image | set_, pal, attr >> 7, two && body && attr >> 7))) continue;
        i = (int)(c - cell); u = i % 8 * 128; v = 512 + i / 8 * 128; L = x + (s16)F16(f + 2) + (s16)F16(q + 4); T = y + (s16)F16(f + 4) + (s16)F16(q + 6);
        int high = c->h;
        for (i = 0; i < 4; i++) { int a = (i & 1) ^ (attr & 1), b = (i >> 1) ^ (attr >> 1 & 1); uv[i] = (u32)((u & 63) + a * (c->w - 1)) | (u32)((v & 255) + b * (high - 1)) << 8; }
        uv[0] |= 0x80000000u; uv[1] |= ((u32)(u / 64) | (u32)(v >> 8 & 1) << 4 | 2 << 7 | 0x800) << 16;
        WR32(at + 4, attr & 16 ? 0x2E808080u : 0x2C808080u);
        for (i = 0; i < 4; i++) { WR32(at + 8 + (u32)i * 8, (u32)((L + (i & 1) * c->w) & 0xFFFF) | (u32)(T + (i >> 1) * high) << 16); WR32(at + 12 + (u32)i * 8, uv[i]); }
        WR32(at, 9u << 24 | (RD32(list) & 0xFFFFFF)); WR32(list, (RD32(list) & 0xFF000000u) | (at & 0xFFFFFF));
        WR32(FRAME + 280, at + 40);
    }
    close_book();
}

/* the ground at his feet and a step nearer: how far away it is, line by line of the picture */
static int seen_at(int x, int y, int z, float *line, float *away) {
    u32 sp = SP, d; SP -= 64; WR16(SP + 32, (u16)x); WR16(SP + 34, (u16)y); WR16(SP + 36, (u16)z); WR16(SP + 38, 0);
    A0 = SP + 40; A1 = SP + 32; f_8001dfd4(); d = V0; *line = (s16)RD16(SP + 44); *away = d * 4.0f; SP = sp; return d != 0;
}
void person_forward(u32 from, u32 to, const s32 *at) {
    float y0, z0, y1, z1, b;
    if (to <= from || !seen_at(at[0], at[1], at[2], &y0, &z0) || !seen_at(at[0] + 600, at[1], at[2] - 600, &y1, &z1) || y1 - y0 < 8 || z1 >= z0) return;
    b = (1 / z1 - 1 / z0) / (y1 - y0); glr_forward(from, to, 1 / z0 - b * y0, b, y0);
    { static int log_ = -1; if (log_ < 0) log_ = getenv("HMBTN_FWDLOG") != 0; if (log_ && vblank_count % 100 < 2) rt_log("forward: feet at line %.0f, %.0f away; a step nearer %.0f, %.0f\n", y0, z0, y1, z1); }
}

static state_t his(void) { state_t s = { RD8(SPRITE + 4), RD8(SPRITE + 5), RD16(SPRITE + 6) }; return s; }

/* right before the game draws its own player: what he looks like at this moment */
void coop_look(void) {
    if (!ready() || !gpu_gl || !keep_file()) return; mine.pose = 0;
    if (RD32(PLAYER + 108) & 0x100000) {          /* the scene moves him: he nods, shakes his head ... with pictures that the scene has brought along; the other game has them too when it looks on */
        if (RD32(SPRITE + 24) - RD32(SPRITE + 20) != 0xBE08) return;
        mine.s = his(); mine.tint[0] = mine.tint[1] = mine.tint[2] = -1; mine.mode = (s16)RD16(PLAYER + 60); mine.pose = 1 + RD8(POSE + 5) + (RD8(POSE + 4) << 8); mine.shown = 1; return;
    }
    if (RD32(SPRITE + 20) == BOOK_IN) {
        int b = (s16)RD16(0x80128800u); const u8 *p = book(b); if (!p || memcmp(p, psx_ram + (BOOK_IN & 0x3FFFFF), 256) || RD32(SPRITE + 24) != BOOK_IN + PACK_AT[b]) return;
        mine.s = his(); mine.s.anim += (b + 1) * 256; if (!in_book(mine.s.anim, mine.s.frame)) return;
        mine.tint[0] = mine.tint[1] = mine.tint[2] = -1; mine.mode = (s16)RD16(PLAYER + 60); mine.shown = 1; return;
    }
    if (RD32(SPRITE + 24) - RD32(SPRITE + 20) != 0xBE08) return;
    mine.s = his(); mine.tint[0] = mine.tint[1] = mine.tint[2] = -1; mine.mode = (s16)RD16(PLAYER + 60);
    if (mine.mode >= 0x17 && mine.mode <= 0x1F && (mine.mode & 1) && (u32)(mine.s.anim - 0x48) < 0x64) {
        u32 level = (u32)(s16)RD16(PLAYER + 134) * 2;
        if (mine.mode == 0x1F) mine.tint[0] = (s16)RD16(0x801230A4u + level);
        else { mine.tint[0] = (s16)RD16(0x8012308Cu + level); mine.tint[2] = (s16)RD16(0x80123098u + level); mine.tint[1] = (s16)RD16(0x80123098u + (u32)((s16)RD16(PLAYER + 24) / 20) * 2); }
    }
    mine.shown = 1;
}
int coop_self(void) {               /* in player_draw_body: A1 how far away, A2 where on the screen */
    if (link_role != 2 || !mine.shown || mine.pose) return 0;
    drawn++; draw(RD32(FRAME + 288) + (A1 >> 2) * 4, (s16)RD16(A2), (s16)RD16(A2 + 4), &mine.s, mine.tint, 1);
    if (!PAUSED) { A0 = SPRITE; f_800158e4(); }
    return 1;
}
/* what one of us watches on the television is on it in the other's game too */
#define TV_AT 0x3D5A800u        /* on the disc: three pictures a programme; number 18 is the dark screen */
void o11_80107f58_orig(void); void o11_80108864(void); void f_80017200(void);
static void tv_show(int programme, int k) {
    static u8 pic[3 * 2048]; static int have = -1; u8 keep_[2048], *in = psx_ram + (BOOK_IN & 0x3FFFFF); u32 lba, size, i; cpu_t keep = cpu;
    if (have != programme) { u8 sec[2352]; if (!disc_find_file("\\A_FILE.BIN;1", &lba, &size)) return; for (i = 0; i < 3; i++) { disc_read_sector(lba + TV_AT / 2048 + (u32)programme * 3 + i, sec); memcpy(pic + i * 2048, sec + 24, 2048); } have = programme; }
    memcpy(keep_, in, 2048); memcpy(in, pic + k * 2048, 2048); SP -= 40; o11_80108864();        /* where this house has its television */
    A0 = BOOK_IN; A1 = (u32)(s16)RD16(0x8012D060u); A2 = (u32)(s16)RD16(0x8012D062u); A3 = (u32)(s16)RD16(0x8012D064u); WR32(SP + 16, (u32)(s16)RD16(0x8012D066u)); f_80017200();
    cpu = keep; memcpy(in, keep_, 2048);
}
OVL_HOOK(11, 80107f58, message_machine_step) {
    static int on, turn, last; static u32 place; int phase, his, k; o11_80107f58_orig();
    phase = (int)RD32(0x8012D044u); mine.tv = (s16)(phase == 4 && RD16(AREA_PLACE) == 2 ? 1 + (s16)RD16(0x8012D052u + RD32(0x8012D040u) * 4) : 0);
    if (place != share_place()) { place = share_place(); on = 0; }
    if (phase || RD16(AREA_PLACE) != 2) { on = 0; return; }        /* his own set is on: that one goes dark by itself */
    his = link_live() && other.place == place && other.tv > 0 && other.tv < 256 ? other.tv : 0;
    if (!his) { if (on) { on = 0; tv_show(18, 0); } return; }
    if (on != his) { on = his; turn = 0; last = -1; }
    k = turn++ / 16 % 3; if (k != last) { last = k; tv_show(his - 1, k); }
}
/* the hot spring: the game puts everybody on the same spot. The second player has his own, beside the first one's; he gets there on his way through the air */
void coop_bath(void) {
    static int to, tired_; if (!tired_ && getenv("HMBTN_TIRED") && vblank_count > 2700) { tired_ = 1; WR16(PLAYER + 0x16, (u16)atoi(getenv("HMBTN_TIRED"))); }       /* tests */
    { static int idle; if (!idle && getenv("HMBTN_IDLE") && vblank_count > 2760) { idle = 1; WR16(PLAYER + 0x1A, (u16)atoi(getenv("HMBTN_IDLE"))); } }       /* tests: he has stood still for so long */
    if (tired_ && vblank_count % 60 < 2) rt_log("tired %d, stamina %d, mode %x, blank %u\n", RD16(PLAYER + 0x16), RD16(PLAYER + 0x12), RD16(PLAYER + 0x3C), vblank_count);
    int mode = RD16(PLAYER + 0x3C), z = (s32)RD32(HERO + 8); float k;
    if (!to) { const char *e = getenv("HMBTN_BATHSPOT"); to = e ? atoi(e) : -9350; }
    if (link_role != 2 || !link_live() || RD16(AREA_PLACE) != 12 || (mode != 0x3B && mode != 0x4B) || !(RD32(PLAYER + 0x6C) & 0x40000000)) return;
    k = (z - 5200) / 1200.0f; k = k < 0 ? 0 : k > 1 ? 1 : k; WR32(HERO, (u32)(s32)(-8838 + (to + 8838) * k));
}
/* a door that one of us opens swings in the other's game too; bits 0-9: the doors, 12-13: which way */
#define DOORS 0x8012CF48u       /* ten: +0 1 shut 2 opens 3 stays open 4 shuts, +2 way, +4 how long, +8 speed */
void coop_doors(void) {
    static u16 was[10], own, his_; static u32 place; u32 f = RD32(PLAYER + 0x6C), i, his_open; int same_place = link_live() && other.place == share_place(), way = 0;
    if (place != share_place()) { place = share_place(); own = his_ = 0; for (i = 0; i < 10; i++) was[i] = RD16(DOORS + i * 24); }
    if (PAUSED) return;
    his_open = same_place ? (u16)other.pad : 0;
    for (i = 0; i < 10; i++) {
        u32 d = DOORS + i * 24; u16 id = RD16(d);
        if (id == 2 && (was[i] == 1 || was[i] == 4) && (f & 8)) own |= (u16)(1 << i);        /* he walks through by himself: it is his door */
        if (id < 2 || id == 4) own &= (u16)~(1 << i);
        if (!(his_open >> i & 1)) his_ &= (u16)~(1 << i);
        if (his_open >> i & 1 && !(own >> i & 1)) {
            if ((id == 1 || id == 4) && !(his_ >> i & 1)) { his_ |= (u16)(1 << i); WR16(d + 2, (u16)(other.pad >> 12 & 3)); WR16(d, id = 2); }
            else if (id == 3 && (s16)RD16(d + 4) < 2) WR16(d + 4, 2);
        }
        if (own >> i & 1) way = RD16(d + 2) & 3;
        if (id != was[i] && getenv("HMBTN_DOORLOG")) rt_log("door %u: %u -> %u, way %u, flags %x, own %x his %x, blank %u\n", i, was[i], id, RD16(d + 2), f, own, his_open, vblank_count);
        if (id == 1 && was[i] == 0 && getenv("HMBTN_DOORLOG")) { u32 z = RD32(d + 20), k; char t[200]; int n = 0; for (k = 0; k < 22; k++) n += snprintf(t + n, sizeof t - (size_t)n, " %d", (s16)RD16(z + k * 2)); rt_log("door %u:%s\n", i, t); }
        was[i] = id;
    }
    mine.pad = (s16)(own | way << 12);
}
/* the other one, when he is where I am */
/* what he holds up: its picture out of the disc's list of things (picture_load_to_vram) */
#define ITEM_OFFSETS 0x8012315Cu
static struct { int id, u, v, tpx, tpy, w, h, x0, x1, y1; float half; u32 when; } his_hand;       /* what he holds now, for our own things in place of the picture */
int coop_hand(const glr_vtx_t *v, const glr_prim_t *p, float *foot) {
    float u0, v0, x, y;
    if (!his_hand.id || vblank_count - his_hand.when > 8 || p->tpy < 512 || p->tpx != his_hand.tpx || p->tpy != his_hand.tpy || !p->textured || p->semi || v[0].z > 0) return 0;
#define LEAST(q) fminf(fminf(v[0].q, v[1].q), v[2].q)
    u0 = LEAST(u); v0 = LEAST(v); x = LEAST(x); y = LEAST(y);
    if ((int)u0 != his_hand.u || (int)v0 != his_hand.v || (int)(fmaxf(fmaxf(v[0].u, v[1].u), v[2].u) - u0) != his_hand.w - 1 || (int)(fmaxf(fmaxf(v[0].v, v[1].v), v[2].v) - v0) != his_hand.h - 1) return 0;
    foot[0] = x + his_hand.half + (his_hand.x0 + his_hand.x1) * 0.5f; foot[1] = y + (float)his_hand.y1 - 0.5f; return his_hand.id;
}
static void hold(u32 list, int x, int y, int id, int group) {
    static u8 *thing[512]; static u32 lba; u8 sec[2352]; u32 f, l, p, size, at, uv[4]; cell_t *c; int i, u, v, L, T;
    if (id <= 0 || id >= 512) return;
    if (!thing[id]) {
        if (!lba && !disc_find_file("\\A_FILE.BIN;1", &lba, &size)) return;
        thing[id] = calloc(1, THING); for (i = 0; i < (int)THING / 2048; i++) { disc_read_sector(lba + 0x3C19000 / 2048 + (u32)id + (u32)i, sec); memcpy(thing[id] + i * 2048, sec + 24, 2048); }
    }
    file = thing[id]; pack_ = 0x100; nimage = F16(0x102);
    if (file[0x100] != 13 || nimage > 8 || SECTION(4) > 0x100) { rt_log("the other player: no picture of thing %d\n", id); goto done; }
    f = SECTION(4) + F16(SECTION(3) + 2); if (F16(f) >= 0xFFFE) goto done;
    l = SECTION(1) + F16(f) * 4u; p = SECTION(2) + F16(l + 2) + (u32)(F16(l) - 1) * 12;
    if (!(c = picture(F16(p) | id << 12, F16(p + 2), file[p + 8] >> 7, 0))) goto done;
    i = (int)(c - cell); u = i % 8 * 128; v = 512 + i / 8 * 128; at = RD32(FRAME + 280);
    if (group != -3) his_hand.id = 0;
    if (group != -1 && group != -3) {
        int a, b; his_hand.x0 = c->w; his_hand.x1 = his_hand.y1 = 0;
        for (b = 0; b < c->h; b++) for (a = 0; a < c->w; a++) if (vram[(v + b) * 1024 + u + a]) { if (a < his_hand.x0) his_hand.x0 = a; if (a >= his_hand.x1) his_hand.x1 = a + 1; his_hand.y1 = b + 1; }
        if (his_hand.x1 > his_hand.x0) { his_hand.id = id; his_hand.u = u & 63; his_hand.v = v & 255; his_hand.tpx = u / 64 * 64; his_hand.tpy = v & ~255; his_hand.w = c->w; his_hand.h = c->h; his_hand.when = vblank_count; }
    }
    if (group == -3) L = x, T = y;       /* its corner there */
    else if (group == -2) L = x + (s16)F16(p + 4), T = y + (s16)F16(p + 6);       /* it flies */
    else if (group < 0) L = x - c->w / 2, T = y - c->h / 2;       /* its middle there */
    else {
        int bx = x + (s16)RD16(ITEM_OFFSETS + (u32)group * 2), by = y + (s16)RD16(ITEM_OFFSETS + (u32)group * 2 + 2); his_hand.half = 0;
        if (other.hand[0] != 0x7FFF && his_hand.x1 > his_hand.x0) { int a = other.hand[0] - his_hand.x0 - his_hand.x1; his_hand.half = (a & 1) * 0.5f; L = bx + (a >> 1); T = by + other.hand[1] - his_hand.y1; }
        else { L = bx + (s16)F16(p + 4); T = by + (s16)F16(p + 6); }
    }
    { static int l = -1; if (l < 0) l = getenv("HMBTN_HANDLOG") != 0; if (l && vblank_count % 60 < 2) rt_log("hand: thing %d group %d at %d,%d size %dx%d (%d..%d foot %d) hand %d,%d me %d,%d cell %d\n", id, group, L, T, c->w, c->h, his_hand.x0, his_hand.x1, his_hand.y1, other.hand[0], other.hand[1], x, y, i); }
    for (i = 0; i < 4; i++) uv[i] = (u32)((u & 63) + (i & 1) * (c->w - 1)) | (u32)((v & 255) + (i >> 1) * (c->h - 1)) << 8;
    uv[0] |= 0x80000000u; uv[1] |= ((u32)(u / 64) | (u32)(v >> 8 & 1) << 4 | 2 << 7 | 0x800) << 16; WR32(at + 4, 0x2C808080u);
    for (i = 0; i < 4; i++) { WR32(at + 8 + (u32)i * 8, (u32)((L + (i & 1) * c->w) & 0xFFFF) | (u32)(T + (i >> 1) * c->h) << 16); WR32(at + 12 + (u32)i * 8, uv[i]); }
    WR32(at, 9u << 24 | (RD32(list) & 0xFFFFFF)); WR32(list, (RD32(list) & 0xFF000000u) | (at & 0xFFFFFF)); WR32(FRAME + 280, at + 40);
done:
    file = mine_; pack_ = 0xBE08; nimage = 277;
}
/* what the other one has thrown, and his float on the water */
static u32 where(s32 x, s32 y, s32 z, int *sx, int *sy) {
    SP -= 64; WR16(SP + 32, (u16)(x + 150)); WR16(SP + 34, (u16)(y - 100)); WR16(SP + 36, (u16)(z - 150)); WR16(SP + 38, 0);
    A0 = SP + 40; A1 = SP + 32; f_8001dfd4(); *sx = (s16)RD16(SP + 40); *sy = (s16)RD16(SP + 44); SP += 64; return V0 ? RD32(FRAME + 288) + (V0 >> 2) * 4 : 0;
}
void coop_dish(int id, int x, int y, int z) { cpu_t keep = cpu; int sx, sy; u32 list; if (file && gpu_gl && (list = where(x, y, z, &sx, &sy))) hold(list, sx, sy, id, -3); cpu = keep; }       /* on the cooks' table */
static void bobber(u32 list, int x, int y) { cpu_t keep = cpu; SP -= 64; A0 = list; A1 = 0x800A0728u; A2 = (u32)other.rod; A3 = 0; WR32(SP + 16, (u32)x); WR32(SP + 20, (u32)y); f_80015ee8(); cpu = keep; }
static int his_line;             /* his float as it was last seen here */
static void his_things(void) {
    static s16 kinds[3], phases[3]; static int n; int line; int i, x, y; u32 list; const s16 *p = other.line_at; cpu_t keep = cpu;
    for (i = 0; i < 3; i++) {
        const fly_t *f = &other.fly[i];
        if (f->kind > 0 && (f->phase == 3 || f->phase == 4) && !(kinds[i] == f->kind && phases[i] == f->phase) && jump_ready()) jump_hit(f->at[0], f->at[1], f->at[2], catch_big(f->kind), 1);
        kinds[i] = f->kind; phases[i] = f->phase; if (f->kind <= 0 || f->phase > 2 || (f->phase == 2 && other.count & 2)) continue;
        if ((list = where(f->at[0], f->at[1], f->at[2], &x, &y))) { if (f->kind == 0x186) bobber(list, x, y); else hold(list, x, y, f->kind, -2); }
        if (f->kind != 0x186 && (list = where(f->at[0], f->ground, f->at[2], &x, &y))) { A0 = list; A1 = (u32)x; A2 = (u32)y; A3 = 0; o11_800c9e90(); }
    }
    line = other.line; if (!line && (other.flags & 0x20) && (other.mode == 0 || other.mode == 1)) line = his_line;      /* his game only did not draw it this time */
    if (his_line && !line && jump_ready()) jump_hit(p[0], p[1], p[2], other.mode == 3 ? 0.85f : 0.35f, 0);        /* out it comes */
    his_line = line;
    if (line) {
        n++; if ((list = where(p[0], p[1], p[2], &x, &y))) bobber(list, x, y + (line == 2 ? n & 3 : (int)(4 * sinf(n * 22 * 6.2832f / 4096))));
        if (jump_ready()) jump_float(p[0], p[1], p[2], line == 2, n);
    }
    cpu = keep;
}
/* what I have thrown myself: three records of the game, and the float while the game draws it (catch.c) */
void coop_line(int how) { mine.line = (s16)how; }
void coop_thrown(void) {
    int i, k; for (i = 0; i < 3; i++) { u32 t = 0x80128BB0u + (u32)i * 52; fly_t *f = &mine.fly[i]; f->kind = (s16)RD16(t + 2); f->phase = (s16)RD16(t + 6); f->ground = (s16)RD32(t + 16); for (k = 0; k < 3; k++) f->at[k] = (s16)RD32(t + 36 + (u32)k * 4); }
    mine.rod = (s16)RD8(0x8012DB84u); for (i = 0; i < 3 && mine.line; i++) mine.line_at[i] = (s16)RD16(0x8012DB78u + (u32)i * 2);
}
static state_t his_state; static u32 his_count;
static void him_drawn(void);
int coop_field(void);
/* ------------------------------------------------------------ from one area to the next */
/* In his own game the picture goes dark as soon as he steps over the edge, and he stands there until the next area is ready. Here he
 * walks on as he went, out of sight or until he has faded away, and that is how he comes in again. */
typedef struct { int on, still; float way[2], gone, len, y; s32 at[3]; person_t p; } walk_t;
static u32 drawn_at; static walk_t off_, in_; static person_t gait; static float pace = 20.5f; static u32 gait_at;       /* gait: how he looked when he walked last */
static const s8 AHEAD[4][2] = { { 0, -1 }, { -1, 0 }, { 0, 1 }, { 1, 0 } };
#define ROOM (RD16(AREA_FLAGS) & 0x9000)
static float part(float a) { return a < 0 ? 0 : a > 1 ? 1 : a; }
static void put_at(person_t *o, walk_t *w, float along) {     /* so far along his way, on the ground there */
    float x = w->at[0] + w->way[0] * along, z = w->at[2] + w->way[1] * along, y;
    if (!ROOM && !on_farm()) { y = land_height(x, z, w->y); y -= w->y; w->y += y < -30 ? -30 : y > 30 ? 30 : y; }
    o->at[0] = (s32)lroundf(x); o->at[1] = (s32)lroundf(w->y); o->at[2] = (s32)lroundf(z);
}
static float walk_on(person_t *o) {                /* how much of him is to be seen; o changes to where and how he is drawn */
    static u32 last, my_place; static int was_here, went; static s32 was[3]; static u32 was_at, ran_from; static float v_, ran;
    u32 now = vblank_count, place = share_place(); int here = link_live() && o->place == place, i, carries = o->item > 0; float dt = (float)(now - last), a = 1; walk_t *w;
    if (o->goes) went = o->goes;
    if (place != my_place || now - last > 40 || !link_both()) { off_.on = in_.on = 0; was_here = here; gait_at = was_at = 0; if (here && o->goes) { off_.on = 1; off_.gone = off_.len = 1; } }
    my_place = place; last = now; if (PAUSED) dt = 0;
    if (here && !o->goes) {
        float d = hypotf((float)(o->at[0] - was[0]), (float)(o->at[2] - was[2])); u32 n = now - was_at;
        if (off_.on) { was_here = abs(o->at[0] - off_.at[0]) + abs(o->at[2] - off_.at[2]) < 200; off_.on = 0; }        /* he is back, or he never left */
        v_ = was_here && n && n < 8 && d < 60.0f * n ? d / n : 0;
        if (v_ > 6 && o->mode > 1 && !(o->flags & 0x40000000)) {
            gait = *o; gait_at = now; if (!ran) ran_from = was_at; ran += d; if (now - ran_from >= 16) { float q = ran / (now - ran_from); if (q > 10 && q < 60) pace = q; ran = 0; }
        } else ran = 0;
        if (!was_here && went) {
            memset(&in_, 0, sizeof in_); in_.on = 1; i = o->facing & 3; in_.way[0] = -AHEAD[i][0]; in_.way[1] = -AHEAD[i][1]; in_.len = ROOM || went & 2 ? 300 : 1100; in_.y = (float)o->at[1];
            in_.p = gait; in_.p.s.ticks = in_.p.s.frame = 0; if (gait.shown && gait.facing < 4 && gait.s.anim < 256 && (gait.item > 0) == carries && gait.holds == o->holds && !((gait.flags ^ o->flags) & 0x18000100)) in_.p.s.anim += (o->facing & 3) - gait.facing;
            else if (!carries && !o->holds && !(o->flags & 0x18000100)) { in_.p.s.anim = 1 + (o->facing & 3); in_.p.tint[0] = in_.p.tint[1] = in_.p.tint[2] = -1; }
            else in_.still = 1;
        }
        went = 0; memcpy(was, o->at, sizeof was); was_at = now;
    }
    if (here && o->goes && !off_.on) {
        w = &off_; memset(w, 0, sizeof *w); w->on = 1; in_.on = 0; w->still = now - gait_at > 12 || gait.facing > 3; w->p = w->still ? *o : gait; memcpy(w->at, o->at, sizeof w->at); w->y = (float)o->at[1];
        w->way[0] = AHEAD[w->p.facing & 3][0]; w->way[1] = AHEAD[w->p.facing & 3][1]; w->len = o->goes & 2 || w->p.flags & 8 ? 360 : 900;
        for (i = 0; i < 3; i++) w->p.fly[i].kind = -1; w->p.line = 0; w->p.shown = 1; w->p.none = 1; w->p.flags &= ~0x100000u; w->p.goes = 0;
        { static int say = -1; if (say < 0) say = getenv("HMBTN_LINKLOG") != 0; if (say) rt_log("walk: he goes, %s, way %.0f,%.0f at %.1f, %.0f far, picture %d, blank %u\n", w->still ? "standing" : "walking", w->way[0], w->way[1], pace, w->len, w->p.s.anim, now); }
    }
    was_here = here;
    if (off_.on) {
        w = &off_; if (w->still) { w->gone += dt / 24 * w->len; a = part(1 - w->gone / w->len); }
        else { w->gone += dt * pace; a = part((w->len - w->gone) / (w->len < 500 ? w->len : w->len / 2)); if (dt > 0) tick(&w->p.s); }
        if (!here && a <= 0) { w->on = 0; return 1; }
        *o = w->p; o->place = place; put_at(o, w, w->still ? 0 : w->gone); if (a < 0.5f) o->item = -1;
        return a;
    }
    if (in_.on && here) {
        w = &in_; w->gone += w->still ? dt / 24 * w->len : v_ > 6 ? dt * ((o->facing & 3) < 4 && AHEAD[o->facing & 3][0] == -w->way[0] && AHEAD[o->facing & 3][1] == -w->way[1] ? pace * 0.6f : pace * 2) : dt * pace * (o->mode > 2 ? 2 : 1.15f);
        if (w->gone >= w->len) { w->on = 0; return 1; }
        a = part(w->gone / (w->len < 500 ? w->len : w->len / 4)); memcpy(w->at, o->at, sizeof w->at); o->shown = 1; if (a < 0.5f) o->item = -1;
        if (w->still) return a;
        if (dt > 0) tick(&w->p.s);
        if (v_ <= 6 && o->mode <= 2) { o->s = w->p.s; memcpy(o->tint, w->p.tint, sizeof o->tint); o->none = 1; o->flags &= ~0x100000u; }
        put_at(o, w, w->len - w->gone);
        return a;
    }
    in_.on = 0; return 1;
}
/* he has gone home, or his game is lost: he does not vanish from one picture to the next, he fades */
static struct { person_t p; float a; u32 seen, last, place; int on; } ghost;
static void ghost_look(void) {
    u32 now = vblank_count;
    if (link_live()) { ghost.on = 0; if (other.place == share_place() && other.shown && !other.goes && !off_.on && !in_.on && now - drawn_at < 4) { ghost.p = other; ghost.seen = now; ghost.place = other.place; } return; }
    if (!ghost.on) { if (!ghost.seen || now - ghost.seen > 20 || ghost.place != share_place()) { ghost.seen = 0; return; } ghost.on = 1; ghost.a = 1; ghost.last = now; ghost.seen = 0; ghost.p.item = -1; ghost.p.line = 0; if (getenv("HMBTN_LINKLOG")) rt_log("walk: he fades away, blank %u\n", now); }
    if (ghost.place != share_place()) { ghost.on = 0; return; }
    if (!PAUSED) ghost.a -= (now - ghost.last) / 40.0f; ghost.last = now; if (ghost.a <= 0) ghost.on = 0;
}
static u32 field_at;          /* when the field was drawn last: in the map, the bag and the like there is no room for our windows */
OVL_HOOK(11, 800ca24c, player_draw) {
    person_t as_told; u32 from; float a;
    o11_800ca24c_orig(); if (!link_role) { him_drawn(); return; }
    ghost_look(); if (ghost.on) { as_told = other; other = ghost.p; from = RD32(FRAME + 280); him_drawn(); glr_fade(from, RD32(FRAME + 280), (int)lroundf(63 * (1 - ghost.a))); other = as_told; return; }
    as_told = other; if (link_is_far()) other = *online_smooth(&as_told);
    a = walk_on(&other); from = RD32(FRAME + 280); if (a > 0) him_drawn(); else field_at = vblank_count;
    if (a < 1) glr_fade(from, RD32(FRAME + 280), (int)lroundf(63 * (1 - a)));
    other = as_told;
}
void f_80016054(void);
static int pose(u32 list, int x, int y) {       /* in a scene that I look on at: out of the scene's own pictures */
    extern int scene_looks_on(void); u32 a = (u32)(other.pose - 1) >> 8, k = (u32)(other.pose - 1) & 255, file_, r, f; cpu_t keep = cpu;
    if (other.pose <= 0 || !(other.flags & 0x100000) || !scene_looks_on() || !(file_ = RD32(POSE + 20)) || file_ < 0x80100000u || file_ >= 0x801F0000u) return 0;
    r = file_ + RD32(file_ + 28); f = file_ + RD32(file_ + 32); if (r + a * 4 >= f || r < file_ || f > file_ + 0x10000 || (int)k >= (s16)RD16(r + a * 4)) return 0;
    SP -= 64; WR32(SP + 16, k); WR32(SP + 20, (u32)x); WR32(SP + 24, (u32)y); WR32(SP + 28, 0x1000); WR32(SP + 32, 0); WR32(SP + 36, 64);
    A0 = list; A1 = RD32(FRAME + 280); A2 = POSE; A3 = a; f_80016054(); cpu = keep; return 1;
}
static void him_drawn(void) {
    u32 sp = SP, away, list, from; int x, y; field_at = vblank_count;
    if (link_live() && file && gpu_gl && other.place == share_place()) his_things(); else his_line = 0;
    if ((!link_live() && !ghost.on) || !file || !gpu_gl || (!other.shown && !(other.none && !(other.flags & 0x100000))) || other.place != share_place()) return;       /* none: he looks into his bag or at the map, his game draws no field: there he still stands */
    if (his_count != other.count || other.none) his_state = other.s; else if (!PAUSED) tick(&his_state);      /* no word from him: he goes on */
    his_count = other.count; drawn++; drawn_at = vblank_count;
    SP -= 64; WR16(SP + 32, (u16)(other.at[0] + 150)); WR16(SP + 34, (u16)(other.at[1] - 100)); WR16(SP + 36, (u16)(other.at[2] - 150)); WR16(SP + 38, 0);
    A0 = SP + 40; A1 = SP + 32; f_8001dfd4(); away = V0; x = (s16)RD16(SP + 40); y = (s16)RD16(SP + 44);
    if (away) {
        int first = other.facing == 0 || other.facing == 3 || (other.flags & 0x10000000) || other.mode == 0x15 || other.mode == 4 || other.mode == 0x32 || his_state.anim == 5, k;
        list = RD32(FRAME + 288) + (away >> 2) * 4;
        for (k = 0; k < 2; k++) if (k == !first) { if (other.item > 0) hold(list, x, y, other.item, other.group); }
            else { from = RD32(FRAME + 280); if (!pose(list, x, y)) draw(list, x, y, &his_state, other.tint, link_role == 1); person_forward(from, RD32(FRAME + 280), other.at); }
        if (other.cue >> 16) { cpu_t keep = cpu; SP -= 32; WR32(0x8000C100u, other.cue); A0 = 0x8000C100u; A1 = list; A2 = (u32)x; A3 = (u32)(y - 40); o11_80107e2c(); cpu = keep; }       /* the heart, when he strokes an animal */
        if (other.flags & 0x40000000) { WR16(SP + 34, (u16)-100); A0 = SP + 40; A1 = SP + 32; f_8001dfd4(); if (V0) { list = RD32(FRAME + 288) + (V0 >> 2) * 4; x = (s16)RD16(SP + 40); y = (s16)RD16(SP + 44); } }
        if (!(other.flags & 0x100)) { A0 = list; A1 = (u32)x; A2 = (u32)y; A3 = 0; o11_800c9e90(); } else share_mount();        /* the round dot under him: it brings the real shadow */
    }
    SP = sp;
}

/* ------------------------------------------------------------ a small window in the corner: what the other one has just got, wherever he is */
int port_coopnews = 1;
void f_80017a48(void); void f_80017a64(void); void f_80017b3c(void); void f_80022580(void); void f_80019e14(void);
#define NEWS 4
static struct { int id, n; u32 until; char say[24]; } news[NEWS];      /* say: other words than his name */
void coop_news(int id, int n) {
    int i, k = -1; if (id <= 0) return;
    for (i = 0; i < NEWS; i++) if (news[i].until > vblank_count && news[i].id == id && !news[i].say[0]) { news[i].n += n; news[i].until = vblank_count + 240; return; }
    for (i = 0; i < NEWS; i++) if (news[i].until <= vblank_count) { k = i; break; }
    if (k < 0) { memmove(news, news + 1, sizeof news - sizeof *news); k = NEWS - 1; }
    news[k].id = id; news[k].n = n; news[k].until = vblank_count + 240; news[k].say[0] = 0;
}
void coop_say(const char *text, int id) {
    int i; for (i = 0; i < NEWS; i++) if (news[i].until > vblank_count && !strcmp(news[i].say, text)) { news[i].id = id; news[i].until = vblank_count + 180; return; }
    coop_news(id, 1); for (i = 0; i < NEWS; i++) if (news[i].until == vblank_count + 240 && news[i].id == id) { snprintf(news[i].say, sizeof news[i].say, "%s", text); news[i].n = 1; news[i].until = vblank_count + 180; }
}
static int letters(u16 *to, const char *t) { int i; for (i = 0; t[i]; i++) to[i] = t[i] >= 'a' && t[i] <= 'z' ? t[i] - 'a' + 0x20 : t[i] >= 'A' && t[i] <= 'Z' ? t[i] - 'A' : t[i] >= '0' && t[i] <= '9' ? t[i] - '0' + 0x40 : 0xFFD; to[i] = 0xFFFF; return i; }
static void window(int x, int y, int w, int h, const u16 *text, u32 front, u32 back) {      /* the game's own window and letters */
    u32 sp = SP, i, old;
    SP -= 160; for (i = 0; i < 40; i++) { WR16(SP + 64 + i * 2, text[i]); if (text[i] == 0xFFFF) break; }
    f_80017a64(); old = V0; A0 = 3; f_80017a48();
    A0 = front; A1 = SP + 64; A2 = (u32)(x + 6); A3 = (u32)(y + 4); f_80017b3c();
    A0 = back; A1 = 0; A2 = (u32)x; A3 = (u32)y; WR32(SP + 16, (u32)w); WR32(SP + 20, (u32)h); f_80022580();
    A0 = old; f_80017a48(); SP = sp;
}
void fest_words(int kind) {         /* at a festival */
    u16 t[48]; int n, i; cpu_t keep = cpu; u32 ot = RD32(GP + 320);
    if (kind < 2) { letters(t, "Waiting for "); n = 12; } else n = 0;
    for (i = 0; i < 8 && other.name[i] < 0xFFE; i++) t[n++] = other.name[i];
    if (kind == 2) { letters(t + n, " waits at the festival"); n += 22; } t[n] = 0xFFFF;
    window(160 - (n * 8 + 14) / 2, kind < 2 ? 84 : 14, n * 8 + 14, 24, t, ot, ot); cpu = keep;
    if (kind == 1) { letters(t, "Press cross to begin alone"); window(49, 112, 222, 24, t, ot, ot); cpu = keep; }
}
void coop_house(int whose, int at) {
    u16 t[2][40]; int k, n, w = 0; u32 ot = RD32(FRAME + 0xD8), sp = SP, i, old; cpu_t keep = cpu;
    for (k = 0; k < 2; k++) {
        int me = (link_role == 2) == k; n = at < 0 ? letters(t[k], "This is ") : 0;
        for (i = 0; i < 8; i++) { u32 c = me ? RD16(0x80071A00u + i * 2) : other.name[i]; if (c >= 0xFFE) break; t[k][n++] = (u16)c; }
        t[k][n++] = 0x51; n += letters(t[k] + n, at < 0 ? " bed" : " house"); if (n > w) w = n;
    }
    if (at < 0) { for (n = 0; t[whose][n] != 0xFFFF; n++) ; window(160 - (n * 8 + 14) / 2, 140, n * 8 + 14, 24, t[whose], ot, ot); cpu = keep; return; }
    w = w * 8 + 24; SP -= 240; for (k = 0; k < 2; k++) for (i = 0; i < 40; i++) WR16(SP + 64 + (u32)k * 80 + i * 2, t[k][i]);
    f_80017a64(); old = V0; A0 = 3; f_80017a48();
    A0 = ot; A1 = (u32)(160 - w / 2 + 4); A2 = (u32)(136 + 4 + at * 14); f_80019e14();
    for (k = 0; k < 2; k++) { A0 = ot; A1 = SP + 64 + (u32)k * 80; A2 = (u32)(160 - w / 2 + 14); A3 = (u32)(136 + 4 + k * 14); f_80017b3c(); }
    A0 = ot; A1 = 0; A2 = (u32)(160 - w / 2); A3 = 136; WR32(SP + 16, (u32)w); WR32(SP + 20, 36); f_80022580();
    A0 = old; f_80017a48(); SP = sp; cpu = keep;
}
void coop_notes(void) {              /* playing over the internet: what there is to know, small at the bottom */
    extern void wide_sides(int); char c[80]; u16 t[88]; int k, y = 208; u32 ot = RD32(FRAME + 0xD8); cpu_t keep = cpu; if (!gpu_gl) return;
    wide_sides(1); for (k = 0; k < 4 && online_note(k, c); k++, y -= 26) { int n; c[38] = 0; n = letters(t, c); window(10 - glr_margin, y, n * 8 + 14, 24, t, ot + 40, ot + 60); } wide_sides(0); cpu = keep;
}
void coop_wait(void) { u16 t[48]; cpu_t keep = cpu; u32 ot = RD32(FRAME + 0xD8); letters(t, "Waiting for player 1"); window(76, 149, 168, 22, t, ot, ot + 4); cpu = keep; }
/* ------------------------------------------------------------ where he is: both of us on the game's own map */
int port_coopfind = 1; void o11_8011ecc4_orig(void);
static int spot_of(int place) { static const u8 *t; int i; t = psx_ram + 0x128424; for (i = 0; i < 80 && t[i * 2] != 0xFF; i++) if (t[i * 2] == place) return t[i * 2 + 1]; return -1; }       /* the map's own list */
/* the face that the map has for the farmer; in the second player's colours when it is he */
static void map_face(int x, int y, int red, u32 at) {
    enum { SPOT_X = 4 * 128, SPOT_Y = 512 + 3 * 128 }; const u32 a = 0x8012DA80u + 48; u32 p, end; static u16 col[256];
    SP -= 64; A0 = RD32(FRAME + 216) + at; A1 = a; A2 = RD8(a + 4); A3 = RD8(a + 5); WR32(SP + 16, (u32)x); WR32(SP + 20, (u32)y); WR32(SP + 24, RD32(a + 8)); WR32(SP + 28, 0); WR32(SP + 32, 0);
    p = RD32(0x800A4060u); f_80015f80(); end = RD32(0x800A4060u); SP += 64; if (!red || end - p > 4096) return;
    for (; p < end; p += ((RD32(p) >> 24) + 1) * 4) {
        u32 c = RD32(p + 12) >> 16; int n = RD32(p + 20) >> 23 & 3 ? 256 : 16; u16 t[256]; if ((RD32(p + 4) >> 26) != 0x0B) continue;
        memset(t, 0, sizeof t); gpu_read_vram((int)(c & 63) * 16, (int)(c >> 6 & 511), n, 1, t); coop_groom(t);
        if (memcmp(t, col, sizeof t)) { memcpy(col, t, sizeof t); memcpy(vram + SPOT_Y * 1024 + SPOT_X, t, sizeof t); glr_own(SPOT_X, SPOT_Y, 256, 1); }
        WR32(p + 12, (RD32(p + 12) & 0xFFFF) | (0x8000u | (u32)(SPOT_Y - 512) << 6 | SPOT_X / 16) << 16);
    }
}
static int his_spot = -1;     /* the last place of his that the map knows: indoors that is where he went in */
void coop_spot(void) { int s = (other.place >> 16) == 0x45 ? 0 : spot_of(other.where); if (s >= 0) his_spot = s; }        /* 0x45: the second house, on the farm */
OVL_HOOK(11, 8011ecc4, photo_map_draw) {
    cpu_t keep; int s; const u8 *t; o11_8011ecc4_orig(); if (!link_live() || !gpu_gl || !ready() || !keep_file()) return;
    keep = cpu; s = port_coopfind ? his_spot : -1;
    if (getenv("HMBTN_NEARLOG")) { static int once; if (!once++) { char b[400]; int i, n = 0; for (i = 0; i < 80 && psx_ram[0x128424 + i * 2] != 0xFF; i++) n += snprintf(b + n, sizeof b - (size_t)n, " %x:%d", psx_ram[0x128424 + i * 2], psx_ram[0x128425 + i * 2]); rt_log("near: list%s\n", b); } }
    if (getenv("HMBTN_NEARLOG")) rt_log("near: map, he is at %x %d spot %d, I at %x %d, blank %u\n", other.place, other.where, s, RD32(0x8009F78Cu), spot_of(RD16(AREA_PLACE)), vblank_count);        /* tests */
    t = psx_ram + 0x1284AC + s * 8; { int together = s == spot_of(RD16(AREA_PLACE)); if (s >= 0) map_face((s16)(t[0] | t[1] << 8) - (together ? 0 : 16), (s16)(t[2] | t[3] << 8) - (together ? 18 : 0), link_role == 1, 88); }       /* on the spot where the map puts the farmer; above him when both are there */
    s = spot_of(RD16(AREA_PLACE)); t = psx_ram + 0x1284AC + s * 8; if (link_role == 2 && s >= 0) map_face((s16)(t[0] | t[1] << 8) - 16, (s16)(t[2] | t[3] << 8), 1, 84);       /* and he himself has a red cap there too */
    cpu = keep;
}
int coop_field(void) { return vblank_count - field_at <= 8; }
void coop_windows(int waits) {
    { extern int wed_on(void); int k; if (!waits && wed_on()) { for (k = 0; k < NEWS; k++) if (news[k].until > vblank_count) news[k].until = vblank_count + 240; return; } }        /* not in the church: afterwards */
    extern void wide_sides(int); int i, y = 14, x = 10 - glr_margin; u16 t[48]; char c[16]; u32 ot = RD32(FRAME + 0xD8); cpu_t keep = cpu;
    if (waits) { int n; for (n = 0; n < 8 && other.name[n] < 0xFFE; n++) ; letters(t, "Waiting for "); memcpy(t + 12, other.name, (size_t)n * 2); t[12 + n] = 0xFFFF; window(60, 100, 200, 24, t, RD32(GP + 320), RD32(GP + 320)); cpu = keep; return; }
    if (!ready() || !gpu_gl || !keep_file() || vblank_count - field_at > 8) return; cpu = keep;
    wide_sides(1);
    for (i = 0; i < NEWS; i++) if (news[i].until > vblank_count && (port_coopnews || news[i].say[0])) {
        int n, w; for (n = 0; n < 8 && other.name[n] < 0xFFE; n++) t[n] = other.name[n];
        if (news[i].say[0]) n = letters(t, news[i].say);
        if (news[i].n > 1) { sprintf(c, " x%d", news[i].n); n += letters(t + n, c); } t[n] = 0xFFFF;
        w = 50 + n * 8; hold(ot + 40, x + w - 20, y + 16, news[i].id, -1); window(x, y, w, 32, t, ot + 40, ot + 60); y += 36;
    }
    wide_sides(0);
    cpu = keep;
}
