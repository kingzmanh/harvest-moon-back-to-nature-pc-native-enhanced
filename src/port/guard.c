/* guard.c: see guard.h */
#include <string.h>
#include <math.h>
#include "guard.h"
#include "link.h"
int guard_int(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
void guard_floats(void *p, u32 bytes, float most) {
    u8 *b = p; u32 i; for (i = 0; i + 4 <= bytes; i += 4) { float f; memcpy(&f, b + i, 4); if (!(f >= -most && f <= most)) { f = 0; memcpy(b + i, &f, 4); } }
}
void guard_list(void *list, u32 each, int n, const span_t *first, int nfirst) {
    u8 *b = list; int i, k; for (i = 0; i < n; i++, b += each) { for (k = 0; k < nfirst; k++) { int v, w; memcpy(&v, b + k * 4, 4); if ((w = guard_int(v, first[k].lo, first[k].hi)) != v) memcpy(b + k * 4, &w, 4); } guard_floats(b + nfirst * 4, each - (u32)nfirst * 4, 1e7f); }
}
#define LIMIT(x, lo, hi) (x) = (__typeof__(x))guard_int((int)(x), lo, hi)
void guard_person(person_t *p) {
    int i, k; for (i = 0; i < 3; i++) LIMIT(p->at[i], -40000, 40000);
    LIMIT(p->s.anim, 0, 28 * 256 - 1); LIMIT(p->s.frame, 0, 4095); LIMIT(p->s.ticks, 0, 65535); for (i = 0; i < 3; i++) LIMIT(p->tint[i], -1, 276);
    LIMIT(p->facing, 0, 7); LIMIT(p->item, -1, 1023); LIMIT(p->group, -8, 255); LIMIT(p->holds, 0, 79); LIMIT(p->line, 0, 2); LIMIT(p->tv, 0, 18); LIMIT(p->rod, 0, 255); LIMIT(p->room, 0, 2); LIMIT(p->none, 0, 1); LIMIT(p->where, 0, 255); LIMIT(p->goes, 0, 3);
    LIMIT(p->date[0], 0, 999); LIMIT(p->date[1], 0, 3); LIMIT(p->date[2], 0, 30); LIMIT(p->date[3], 0, 6); LIMIT(p->date[4], 0, 23); LIMIT(p->date[5], 0, 59);
    for (i = 0; i < 3; i++) { LIMIT(p->fly[i].kind, -1, 1023); LIMIT(p->fly[i].phase, 0, 7); }
    for (i = k = 0; i < 9; i++) { if (i == 8) p->name[i] = 0xFFFF; if (p->name[i] >= 0xFFE) k = 1; if (k) p->name[i] = 0xFFFF; else if (p->name[i] > 0x400 && p->name[i] != 0xFFD) p->name[i] = 0xFFD; }
}
