/* diff.c: what is told again and again goes over the internet only as what has become different since the last time.
 * Both sides keep the last message of every kind; the way between them loses nothing and changes no order (net.c). */
#include <stdlib.h>
#include <string.h>
#include "diff.h"
#define KEYS 128
typedef struct { u8 *p; u32 n; } kept_t;
static kept_t sent[KEYS], seen[KEYS]; static u8 *enc, *dec; static u32 enc_room, dec_room;

static int key_of(int type, const u8 *p, u32 n) { u32 k; if (type < 0 || type >= 64) return -1; if (type != L_MIRROR) return type; if (n < 4) return -1; memcpy(&k, p, 4); return k < 64 ? 64 + (int)k : -1; }
static int counts(u32 n) { return n >= 48 && n <= 65536; }
static int keep(kept_t *k, const u8 *p, u32 n) { if (k->n != n || !k->p) { u8 *q = realloc(k->p, n); if (!q) return 0; k->p = q; k->n = n; } memcpy(k->p, p, n); return 1; }
static u32 put(u8 *o, u32 v) { u32 n = 0; while (v > 127) { o[n++] = (u8)(v | 128); v >>= 7; } o[n++] = (u8)v; return n; }
static int get(const u8 *p, u32 n, u32 *at, u32 *v) { int s = 0; *v = 0; while (*at < n && s < 28) { u8 b = p[(*at)++]; *v |= (u32)(b & 127) << s; if (b < 128) return 1; s += 7; } return 0; }

void diff_new(void) { int i; for (i = 0; i < KEYS; i++) sent[i].n = seen[i].n = 0; }       /* a new connection */
const u8 *diff_make(int type, const u8 *p, u32 n, u32 *to) {       /* 0: it goes as it is */
    int k = key_of(type, p, n); u32 i = 0, last = 0, o = 1; const u8 *b; if (k < 0 || !counts(n)) return 0;
    if (sent[k].n != n) { keep(&sent[k], p, n); return 0; }
    if (enc_room < n + 64) { u8 *q = realloc(enc, n + 64); if (!q) return 0; enc = q; enc_room = n + 64; }
    b = sent[k].p; enc[0] = (u8)k;
    while (i < n) {
        u32 e, z; if (p[i] == b[i]) { i++; continue; }
        for (e = i + 1, z = e; z < n && z - e < 3; z++) if (p[z] != b[z]) e = z + 1;        /* a few that are alike in between cost less than a new beginning */
        if (o + 10 + e - i > n) { memcpy(sent[k].p, p, n); return 0; }
        o += put(enc + o, i - last); o += put(enc + o, e - i); memcpy(enc + o, p + i, e - i); o += e - i; i = last = e;
    }
    memcpy(sent[k].p, p, n); *to = o; return enc;
}
void diff_seen(int type, const u8 *p, u32 n) { int k = key_of(type, p, n); if (k >= 0 && counts(n)) if (!keep(&seen[k], p, n)) seen[k].n = 0; }
const u8 *diff_read(const u8 *p, u32 n, int *type, u32 *full) {        /* the whole message with 8 bytes in front; 0: that cannot be */
    u32 at = 1, pos = 0, s, l; int k; kept_t *b; if (n < 1 || (k = p[0]) >= KEYS || !seen[k].n) return 0; b = &seen[k];
    while (at < n) { if (!get(p, n, &at, &s) || !get(p, n, &at, &l) || s > b->n - pos || l > b->n - pos - s || l > n - at) return 0; pos += s; memcpy(b->p + pos, p + at, l); pos += l; at += l; }
    if (dec_room < b->n + 8) { u8 *q = realloc(dec, b->n + 8); if (!q) return 0; dec = q; dec_room = b->n + 8; }
    *type = k < 64 ? k : L_MIRROR; *full = b->n; memcpy(dec, type, 4); memcpy(dec + 4, full, 4); memcpy(dec + 8, b->p, b->n); return dec;
}
