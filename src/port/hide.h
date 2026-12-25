/* hide.h: polygons of the area that the game shall leave out, because something of ours stands there */
#pragma once
#include "glr.h"
#include <stdlib.h>
typedef struct { int n, cap, out; struct { u32 obj, prim; int vo, n; u16 keep[4]; } *e; } hides_t;     /* sorted by object */
static inline void hides_add(hides_t *h, u32 obj, u32 prim, int vo, int n) {
    if (h->n == h->cap) { h->cap = h->cap ? h->cap * 2 : 256; h->e = realloc(h->e, sizeof *h->e * (size_t)h->cap); }
    h->e[h->n].obj = obj; h->e[h->n].prim = prim; h->e[h->n].vo = vo; h->e[h->n++].n = n;
}
static inline int hides_has(const hides_t *h, u32 prim) { int i; for (i = 0; i < h->n; i++) if (h->e[i].prim == prim) return 1; return 0; }
static inline void hides_object(hides_t *h, u32 ob, int back, int on) {      /* before and after the game draws one object: its corners fall together, and it draws nothing */
    int lo = 0, hi = h->n, i, k;
    if (!back) h->out = on && h->n;
    if (!h->out) return;
    while (lo < hi) { int m = (lo + hi) / 2; if (h->e[m].obj < ob) lo = m + 1; else hi = m; }
    for (i = lo; i < h->n && h->e[i].obj == ob; i++) for (k = 0; k < h->e[i].n; k++) { u32 a = h->e[i].prim + (u32)h->e[i].vo + (u32)k * 2; if (!back) { h->e[i].keep[k] = RD16(a); WR16(a, h->e[i].keep[0]); } else WR16(a, h->e[i].keep[k]); }
}
