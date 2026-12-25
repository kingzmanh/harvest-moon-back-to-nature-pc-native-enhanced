/* lake.h: a part of water.c. The water of all the other places: streams and pools of the
 * neighbours, the lake, the goddess' pond, the hot spring, the sea. Its old sheets are found in the
 * area's model by themselves (level, and blue as nothing else is), left out, and over a
 * picture from above - how far the bank is, how deep, which way it runs - lies the
 * farm's water. Falls and steam get their own look in the place of the old cards. */
#define LEAF_FACES 1400
typedef struct { float p[4][3]; int n, group; } sheet_t;
static struct {
    int on, place, sea, nface, nedge, nhide, w, h, nquad, nfall, fresh, nfallv; sheet_t face[LEAF_FACES]; float edge[1024][5]; float x0, z0, cell, *map, *high, *corner, *fall;      /* map: bank, depth, way x, z */
    int nsand; u32 sand_from; struct { u32 obj, at; int corners; u32 keep[4]; } sand[120]; float level; sheet_t land[400]; int nland, sandkey; float sandy[3], *floor, *sink; int nfloor; struct { u32 obj, prim; int vo, n; u16 keep[4]; } hide[LEAF_FACES + 300]; float foot[2][4];
} lake;
static const char *VS, *FS;       /* the farm's water, below */
static GLuint lprog[2], fprog, t_lake, lvao, lvbo, fvao, fvbo; static int lnv;

static void lake_hide(u32 ob, u32 p, int vo, int n) { if (lake.nhide < LEAF_FACES + 300) { lake.hide[lake.nhide].obj = ob; lake.hide[lake.nhide].prim = p; lake.hide[lake.nhide].vo = vo; lake.hide[lake.nhide++].n = n; } }
static int in_tri(const float *a, const float *b, const float *c, float x, float z, float *y) {
    float d = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]), u, v; if (fabsf(d) < 1) return 0;
    u = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / d; v = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / d;
    if (u < -0.001f || v < -0.001f || u + v > 1.001f) return 0;
    if (y) *y = a[1] + (b[1] - a[1]) * u + (c[1] - a[1]) * v;
    return 1;
}
static int in_face(const sheet_t *f, float x, float z, float *y) { return in_tri(f->p[0], f->p[1], f->p[2], x, z, y) || (f->n == 4 && in_tri(f->p[2], f->p[1], f->p[3], x, z, y)); }
static int in_lake(float x, float z, float *y) { int i; for (i = 0; i < lake.nface; i++) if (in_face(&lake.face[i], x, z, y)) return 1; return 0; }

typedef struct { u32 page, clut; int see; float c[3], area, beach; u32 tile; int kind; } look_key_t;      /* kind: 1 water, 2 a fall, 3 steam */
static int key_of(look_key_t *key, int *nkey, u32 page, u32 clut, int see, u32 uv, int corners) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at); int i, a, b, k, n = 0, u0 = 255, u1 = 0, v0 = 255, v1 = 0; float s[3] = { 0, 0, 0 };
    for (i = 0; i < *nkey; i++) if (key[i].page == page && key[i].clut == clut && key[i].see == see) return i;
    if (*nkey == 200) return -1;
    for (k = 0; k < corners; k++) { int u = RD8(uv + k * 4), v = RD8(uv + k * 4 + 1); if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v; }
    for (b = 0; b < 12; b++) for (a = 0; a < 12; a++) { u16 x = texel_at((int)page, (int)clut, u0 + (u1 - u0) * a / 11, v0 + (v1 - v0) * b / 11, 0); if (x) { s[0] += (x & 31) / 31.0f; s[1] += (x >> 5 & 31) / 31.0f; s[2] += (x >> 10 & 31) / 31.0f; n++; } }
    i = (*nkey)++; key[i].page = page; key[i].clut = clut; key[i].see = see; key[i].area = key[i].beach = 0; key[i].kind = 0; for (k = 0; k < 3; k++) key[i].c[k] = n ? s[k] / n : 0;
    return i;
}

static void falls_area(int place);
static struct { float x, y, z, half, wide, top; int pool; } drop;        /* a waterfall's foot: a line along z */
#define FALL_FLOATS (12 * 30000)
static void lake_map(u32 tmd);
/* between four corners, in the same two triangles that are drawn */
static float in_two(float a, float b, float c, float d, float u, float v) { return u + v < 1 ? a + (b - a) * u + (c - a) * v : d + (c - d) * (1 - u) + (b - d) * (1 - v); }
/* how much deeper it is drawn in winter, under the snow */
static float sunk(float x, float z) { if (!lake.sink) return 0; float u = (x - lake.x0) / lake.cell, v = (z - lake.z0) / lake.cell; int i = (int)u, j = (int)v; const float *p = lake.sink + j * lake.w + i; if (i < 0 || j < 0 || i + 1 >= lake.w || j + 1 >= lake.h) return 0; return in_two(p[0], p[1], p[lake.w], p[lake.w + 1], u - i, v - j); }
/* how high the ground lies there, with the sand that was heaped up */
static int sea_floor(float x, float z, float *y) {
    float u = (x - lake.x0) / lake.cell, v = (z - lake.z0) / lake.cell, a[4]; int i = (int)floorf(u), j = (int)floorf(v), k; if (i < 0 || j < 0 || i + 1 >= lake.w || j + 1 >= lake.h) return 0;
    for (k = 0; k < 4; k++) { a[k] = lake.map[4 * ((j + (k >> 1)) * lake.w + i + (k & 1)) + 1]; if (a[k] <= -399) return 0; }
    *y = lake.level + in_two(a[0], a[1], a[2], a[3], u - i, v - j); return 1;
}
static void lake_area(u32 tmd) {
    static const u8 F[8][5] = { { 3, 0, 8, 16, 0 }, { 3, 4, 20, 28, 1 }, { 4, 0, 8, 16, 0 }, { 4, 4, 24, 32, 1 }, { 3, 0, 16, 24, 0 }, { 3, 4, 28, 36, 1 }, { 4, 0, 20, 28, 0 }, { 4, 4, 36, 44, 1 } };
    static look_key_t key[200]; int nkey = 0, nobj = (int)RD32(tmd + 8), o, i, k, pass, place = RD16(AREA_PLACE); u32 base = tmd + 12;
    lake.on = lake.nface = lake.nedge = lake.nhide = lake.nfall = 0; lake.place = place; lake.sea = place == 44; lake.nfallv = lake.nsand = lake.nland = lake.nfloor = 0; lake.sand_from = 0; lake.sandkey = -1;
    if (!gpu_gl || !(outdoors() || cave_here()) || on_farm() || nobj <= 0 || nobj > 2000) return;
    if (!lake.fall) lake.fall = (float *)malloc(sizeof(float) * FALL_FLOATS);
    for (pass = 0; pass < 2; pass++) {
        for (o = 0; o < nobj; o++) {
            u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), n = (int)RD32(ob + 4);
            for (i = 0; i < np && i < 20000; i++) {
                u32 mode = RD8(p + 3); const u8 *q = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; float P[4][3], e[3], f[3], m[3], l, ny; int id;
                if ((mode & 0xE0) != 0x20) break;
                if (q[4]) {
                    for (k = 0; k < q[0]; k++) { int vi = RD16(p + q[2] + k * 2); u32 a = vt + (vi < n ? vi : 0) * 8; P[k][0] = (s16)RD16(a); P[k][1] = (s16)RD16(a + 2); P[k][2] = (s16)RD16(a + 4); }
                    if (place == 13 && (RD16(SEASON) & 3) == 3) { for (k = 0; k < q[0] && fabsf(P[k][1] + 1536) < 24 && P[k][0] < -5590; k++) {} if (k == q[0]) { p += q[3]; continue; } }        /* the frozen lake: the game's ice, thinning out into its open water */
                    for (k = 0; k < 3; k++) { e[k] = P[1][k] - P[0][k]; f[k] = P[2][k] - P[0][k]; }
                    m[0] = e[1] * f[2] - e[2] * f[1]; m[1] = e[2] * f[0] - e[0] * f[2]; m[2] = e[0] * f[1] - e[1] * f[0]; l = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]); ny = l > 0 ? fabsf(m[1]) / l : 0;
                    id = key_of(key, &nkey, RD16(p + q[1] + 6) & 0x1FF, RD16(p + q[1] + 2), mode >> 1 & 1, p + q[1], q[0]);
                    if (id < 0) { p += q[3]; continue; }
                    if (!pass) { if (ny > 0.90f) key[id].area += l * (q[0] == 4 ? 1.0f : 0.5f); if (lake.sea && q[0] == 4 && !(mode & 2) && ny > 0.99f && fabsf(P[0][1] - 560) < 4) { key[id].beach += l; key[id].tile = p + q[1]; } }
                    else if (key[id].kind == 1 && (ny > 0.90f || lake.sea || place == 12) && lake.nface < LEAF_FACES - 1) {
                        sheet_t *s = &lake.face[lake.nface++]; if (place == 12) for (k = 0; k < q[0]; k++) P[k][1] = fmaxf(P[k][1], -1892);        /* the heap of water under the fall: we have foam */
                        memcpy(s->p, P, sizeof(float) * 3 * q[0]); s->n = q[0];
                        if (lake.sea && (RD16(SEASON) & 3) != 3 && lake.sand_from && lake.nsand < 120 && !(mode & 2) && fminf(P[0][1], fminf(P[1][1], P[2][1])) < 950) { lake.sand[lake.nsand].obj = ob; lake.sand[lake.nsand].at = p + q[1]; lake.sand[lake.nsand++].corners = q[0]; }        /* the strip where it runs up the sand: stays, in the beach's own sand */
                        else lake_hide(ob, p, q[2], q[0]);
                    } else if ((id == lake.sandkey || (lake.sea && (RD16(SEASON) & 3) == 3 && key[id].kind == 0 && ny > 0.5f && fminf(P[0][1], fminf(P[1][1], P[2][1])) > 555 && !(P[0][0] + P[1][0] + P[2][0] > 1200 && fmaxf(P[0][1], fmaxf(P[1][1], P[2][1])) < 570) && !(P[0][0] + P[1][0] + P[2][0] > 4200 && P[0][2] + P[1][2] + P[2][2] > 11850))) && lake.nland < 400 && ((RD16(SEASON) & 3) == 3 || fmaxf(P[0][1], fmaxf(P[1][1], P[2][1])) > 570)) { if ((RD16(SEASON) & 3) == 3 && fmaxf(P[0][1], fmaxf(P[1][1], fmaxf(P[2][1], P[q[0] - 1][1]))) > 690) lake_hide(ob, p, q[2], q[0]);        /* in winter one slope of our own takes its place: many colours, many edges */ memcpy(lake.land[lake.nland].p, P, sizeof(float) * 3 * q[0]); lake.land[lake.nland++].n = q[0]; }
                    else if (key[id].kind > 1) lake_hide(ob, p, q[2], q[0]);        /* falls.h has its own */
                }
                p += q[3];
            }
        }
        if (!pass) {
            int any = 0;
            for (k = 0; k < nkey; k++) {
                const float *c = key[k].c; float gray = fmaxf(c[0], fmaxf(c[1], c[2])) - fminf(c[0], fminf(c[1], c[2]));
                if (key[k].area > 1.5e6f && c[2] > 0.95f * c[1] && c[2] > 1.4f * c[0]) key[k].kind = 1;
                if (place == 12 && key[k].see && key[k].area > 1.5e6f && gray < 0.1f) key[k].kind = 1;        /* the hot spring */
                if ((place == 12 || place == 13) && key[k].see && key[k].area <= 1.5e6f && gray < 0.05f && c[0] < 0.6f && (key[k].page & 31) != 8) key[k].kind = 2;
                any |= key[k].kind == 1;
            }
            for (i = 0; i < nkey; i++) if (key[i].kind == 2) for (k = 0; k < nkey; k++) if (key[k].page == key[i].page && key[k].clut == key[i].clut) key[k].kind = 2;
            if (lake.sea) for (i = 0; i < nkey; i++) if (key[i].kind == 1) for (k = 0; k < nkey; k++) if ((key[k].page & 31) == (key[i].page & 31) && key[k].clut == key[i].clut) key[k].kind = 1;       /* the strip where it runs up the sand */
            if (lake.sea) { float most = 0; for (k = 0; k < nkey; k++) if (key[k].kind != 1 && key[k].beach > most) { most = key[k].beach; lake.sand_from = key[k].tile; lake.sandkey = k; memcpy(lake.sandy, key[k].c, 12); if ((RD16(SEASON) & 3) == 3) { lake.sandy[0] = 0.60f; lake.sandy[1] = 0.54f; lake.sandy[2] = 0.41f; } }        /* the sea melts the snow: bare sand there */ }
            if (!any) return;
        }
    }
    falls_area(place);
    for (k = 0; k < 3; k++) bank[k] = cave_here() ? (float[3]){ 0.40f, 0.36f, 0.30f }[k] : lake.sea ? (float[3]){ 0.72f, 0.64f, 0.42f }[k] : (float[3]){ 0.50f, 0.47f, 0.40f }[k];
    lake_map(tmd);
}

/* from above: how far the bank is, how deep the water, which way it runs */
static void lake_map(u32 tmd) {
    int i, j, k, e, n, W_, H_, c; float x1 = -1e9f, z1 = -1e9f, *lev; u8 *in; Uint64 t0 = SDL_GetPerformanceCounter(); u32 base = tmd + 12; int nobj = (int)RD32(tmd + 8);
    lake.x0 = lake.z0 = 1e9f;
    for (i = 0; i < lake.nface; i++) for (k = 0; k < lake.face[i].n; k++) { const float *p = lake.face[i].p[k]; lake.x0 = fminf(lake.x0, p[0]); x1 = fmaxf(x1, p[0]); lake.z0 = fminf(lake.z0, p[2]); z1 = fmaxf(z1, p[2]); }
    lake.cell = fmaxf(24, fmaxf(x1 - lake.x0, z1 - lake.z0) / 250); lake.x0 -= 3 * lake.cell; lake.z0 -= 3 * lake.cell; W_ = lake.w = (int)((x1 - lake.x0) / lake.cell) + 5; H_ = lake.h = (int)((z1 - lake.z0) / lake.cell) + 5;
    /* its rim: edges with water on one side only; a[4]: is there ground behind it, or does the world end */
    for (i = 0; i < lake.nface; i++) { static const u8 r3[4] = { 0, 1, 2, 0 }, r4[5] = { 0, 1, 3, 2, 0 }; const sheet_t *f = &lake.face[i];
        for (e = 0; e < f->n; e++) {
            const float *a = f->p[f->n == 4 ? r4[e] : r3[e]], *b = f->p[f->n == 4 ? r4[e + 1] : r3[e + 1]]; float dx = b[0] - a[0], dz = b[2] - a[2], l = hypotf(dx, dz), mx = (a[0] + b[0]) / 2, mz = (a[2] + b[2]) / 2; int s1, s2;
            if (l < 1 || (RD16(AREA_PLACE) == 13 && mx > -2700)) continue;        /* over the edge it goes on as the fall */
            dx /= l; dz /= l; s1 = in_lake(mx - dz * 5, mz + dx * 5, 0); s2 = in_lake(mx + dz * 5, mz - dx * 5, 0);
            if (s1 == s2 || lake.nedge == 1024) continue;
            { float *q = lake.edge[lake.nedge++], s = s1 ? 1.0f : -1.0f; q[0] = a[0]; q[1] = a[2]; q[2] = b[0]; q[3] = b[2]; q[4] = 0;
              { float gx = mx + dz * 40 * s, gz = mz - dx * 40 * s, y0 = (a[1] + b[1]) / 2; int o;
                for (o = 0; o < nobj && !q[4]; o++) {
                    static const u8 F[8][3] = { { 3, 8, 16 }, { 3, 20, 28 }, { 4, 8, 16 }, { 4, 24, 32 }, { 3, 16, 24 }, { 3, 28, 36 }, { 4, 20, 28 }, { 4, 36, 44 } };
                    u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), nv = (int)RD32(ob + 4), t;
                    for (t = 0; t < np && t < 20000 && !q[4]; t++) {
                        u32 mode = RD8(p + 3); const u8 *r = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; float P[4][3], y = 0;
                        if ((mode & 0xE0) != 0x20) break;
                        for (k = 0; k < r[0]; k++) { int vi = RD16(p + r[1] + k * 2); u32 v = vt + (vi < nv ? vi : 0) * 8; P[k][0] = (s16)RD16(v); P[k][1] = (s16)RD16(v + 2); P[k][2] = (s16)RD16(v + 4); }
                        if ((in_tri(P[0], P[1], P[2], gx, gz, &y) || (r[0] == 4 && in_tri(P[2], P[1], P[3], gx, gz, &y))) && y < y0 + 120) q[4] = 1;
                        p += r[2];
                    }
                } } }
        } }
    n = W_ * H_; free(lake.map); lake.map = (float *)calloc((size_t)n, sizeof(float) * 4); lev = (float *)malloc(sizeof(float) * n); in = (u8 *)calloc((size_t)n, 1);
    for (i = 0; i < n; i++) lev[i] = 1e9f;
    for (i = 0; i < lake.nface; i++) {          /* which squares are water, and how high it stands there */
        const sheet_t *f = &lake.face[i]; float a = 1e9f, b = -1e9f, c0 = 1e9f, d = -1e9f, y; for (k = 0; k < f->n; k++) { a = fminf(a, f->p[k][0]); b = fmaxf(b, f->p[k][0]); c0 = fminf(c0, f->p[k][2]); d = fmaxf(d, f->p[k][2]); }
        for (j = (int)((c0 - lake.z0) / lake.cell); j <= (int)((d - lake.z0) / lake.cell) + 1 && j < H_; j++) for (c = (int)((a - lake.x0) / lake.cell); c <= (int)((b - lake.x0) / lake.cell) + 1 && c < W_; c++) if (in_face(f, lake.x0 + c * lake.cell, lake.z0 + j * lake.cell, &y)) { int q = j * W_ + c; if (!in[q] || y < lev[q]) lev[q] = y; in[q] = 1; }
    }
    lake.level = 0; for (i = k = 0; i < n; i++) if (in[i]) { lake.level += lev[i]; k++; } if (k) lake.level /= k;
    if (lake.sea) lake.level = 945;
    for (j = 0; j < H_; j++) for (i = 0; i < W_; i++) {
        float x = lake.x0 + i * lake.cell, z = lake.z0 + j * lake.cell, best = 1e9f, soft = 0, open_ = 1e9f, *m = lake.map + 4 * (j * W_ + i), d;
        for (e = 0; e < lake.nedge; e++) {
            const float *q = lake.edge[e]; float dx = q[2] - q[0], dz = q[3] - q[1], t = ((x - q[0]) * dx + (z - q[1]) * dz) / (dx * dx + dz * dz); t = t < 0 ? 0 : t > 1 ? 1 : t; d = hypotf(q[0] + dx * t - x, q[1] + dz * t - z);
            if (q[4]) { best = fminf(best, d); if (d < 900) soft += expf(-d / 90); } else open_ = fminf(open_, d);
        }
        if (best > 4000) best = 4000;
        soft = soft > 1e-9f ? fmaxf(-90 * logf(soft), 0) : 1900; d = in[j * W_ + i] ? best : open_ < best ? -9999 : -best; m[0] = d;
        m[1] = d > 0 ? 60 * (1 - expf(-d / 30)) + 150 * (1 - expf(-soft / 170)) + (d > 700 ? 90 * (1 - expf(-(d - 700) / 1500)) : 0) : 0.5f * fmaxf(d, -200);
        if (lake.sea) m[1] = in[j * W_ + i] ? lev[j * W_ + i] - lake.level + 260 * (1 - expf(-fmaxf(d - 900, 0) / 1300)) : -400;
    }
    for (e = 0; e < 6; e++) {        /* its height goes on a little under the banks */
        float *nl = (float *)malloc(sizeof(float) * n); memcpy(nl, lev, sizeof(float) * n);
        for (j = 1; j < H_ - 1; j++) for (i = 1; i < W_ - 1; i++) if (lev[j * W_ + i] > 1e8f) { float s = 0; k = 0; for (c = 0; c < 9; c++) { float q = lev[(j + c / 3 - 1) * W_ + i + c % 3 - 1]; if (q < 1e7f) { s += q; k++; } } if (k) nl[j * W_ + i] = s / k; }
        free(lev); lev = nl;
    }
    if (lake.sea) {        /* the beach is cut from large faces with sharp corners: sand is heaped up in those, and the waves run up one soft slope */
        float *h = (float *)malloc(sizeof(float) * n), *f = (float *)malloc(sizeof(float) * n), *t = (float *)malloc(sizeof(float) * n), y;
        for (i = 0; i < n; i++) h[i] = in[i] ? lake.map[4 * i + 1] : 1e9f;
        for (e = 0; e < lake.nland; e++) { const sheet_t *g = &lake.land[e]; float a = 1e9f, b = -1e9f, c0 = 1e9f, d = -1e9f; for (k = 0; k < g->n; k++) { a = fminf(a, g->p[k][0]); b = fmaxf(b, g->p[k][0]); c0 = fminf(c0, g->p[k][2]); d = fmaxf(d, g->p[k][2]); }
            for (j = (int)((c0 - lake.z0) / lake.cell); j <= (int)((d - lake.z0) / lake.cell) + 1 && j < H_; j++) for (c = (int)((a - lake.x0) / lake.cell); c <= (int)((b - lake.x0) / lake.cell) + 1 && c < W_; c++) if (j >= 0 && c >= 0 && h[j * W_ + c] > 1e8f && in_face(g, lake.x0 + c * lake.cell, lake.z0 + j * lake.cell, &y)) h[j * W_ + c] = y - lake.level; }
#define SOFTER(times) for (e = 0; e < (times); e++) { memcpy(t, f, sizeof(float) * n); for (j = 1; j < H_ - 1; j++) for (i = 1; i < W_ - 1; i++) if (h[j * W_ + i] < 1e8f) { float s = 0; k = 0; for (c = 0; c < 9; c++) { int q = (j + c / 3 - 1) * W_ + i + c % 3 - 1; if (h[q] < 1e8f) { s += t[q]; k++; } } f[j * W_ + i] = s / k; } }
        u8 *grown = (u8 *)calloc(n, 1);
        for (e = 0; e < 14; e++) {        /* the game leaves a hole under the pier's landward end: the shore goes on there */
            memcpy(t, h, sizeof(float) * n);
            for (j = 1; j < H_ - 1; j++) for (i = 1; i < W_ - 1; i++) { float x = lake.x0 + i * lake.cell, z = lake.z0 + j * lake.cell, s = 0; if (h[j * W_ + i] < 1e8f || x < 100 || x > 1500 || z < 2700 || z > 4300) continue; k = 0;
                for (c = 0; c < 9; c++) { int q = (j + c / 3 - 1) * W_ + i + c % 3 - 1; if (t[q] < 1e8f) { s += t[q]; k++; } } if (k) h[j * W_ + i] = fmaxf(s / k, -345), grown[j * W_ + i] = 1; }
        }
        memcpy(f, h, sizeof(float) * n); SOFTER(45)
        for (i = 0; i < n; i++) if (h[i] < 1e8f) { float u = (h[i] + 300) / 100; u = u < 0 ? 0 : u > 1 ? 1 : u; f[i] = h[i] + u * u * (3 - 2 * u) * (fminf(f[i], h[i]) - h[i]); }
        SOFTER(5)
        if ((RD16(SEASON) & 3) == 3) for (i = 0; i < n; i++) if (h[i] < 1e8f) { float u = (h[i] + 265) / 30; u = u < 0 ? 0 : u > 1 ? 1 : u; f[i] = h[i] + u * u * (3 - 2 * u) * (f[i] - h[i]); }        /* the terrace above stays as it is */
        free(lake.floor); lake.floor = (float *)malloc(sizeof(float) * n);
        for (i = 0; i < n; i++) { int cold = (RD16(SEASON) & 3) == 3 && h[i] > -384.5f;
            lake.floor[i] = h[i] < 1e8f && (cold || grown[i] || f[i] < h[i] - 2) && f[i] < (cold ? 400 : 120) ? lake.level + f[i] : 1e9f; lake.map[4 * i + 1] = h[i] < 1e8f ? f[i] : -400; }
        for (e = 0; e < 3; e++) { for (i = 0; i < n; i++) t[i] = lake.map[4 * i + 1]; for (j = 1; j < H_ - 1; j++) for (i = 1; i < W_ - 1; i++) if (t[j * W_ + i] < -399) { float s = 0; k = 0; for (c = 0; c < 9; c++) { int q = (j + c / 3 - 1) * W_ + i + c % 3 - 1; if (t[q] > -399) { s += t[q]; k++; } } if (k && s / k < -70) lake.map[4 * (j * W_ + i) + 1] = fmaxf(s / k - 45, -398); } }
        free(lake.sink); lake.sink = (float *)calloc(n, sizeof(float));
        if ((RD16(SEASON) & 3) == 3) {      /* where the game's own ground is kept, ours stays well below it */
            for (i = 0; i < n; i++) t[i] = 60;
            for (e = 0; e < lake.nland; e++) { const sheet_t *g = &lake.land[e]; float a = 1e9f, b = -1e9f, c0 = 1e9f, d = -1e9f, low = -1e9f; for (k = 0; k < g->n; k++) { a = fminf(a, g->p[k][0]); b = fmaxf(b, g->p[k][0]); c0 = fminf(c0, g->p[k][2]); d = fmaxf(d, g->p[k][2]); low = fmaxf(low, g->p[k][1]); }
                if (low > 690) for (j = (int)((c0 - lake.z0) / lake.cell); j <= (int)((d - lake.z0) / lake.cell) + 1 && j < H_; j++) for (c = (int)((a - lake.x0) / lake.cell); c <= (int)((b - lake.x0) / lake.cell) + 1 && c < W_; c++) if (j >= 0 && c >= 0 && in_face(g, lake.x0 + c * lake.cell, lake.z0 + j * lake.cell, &y)) t[j * W_ + c] = 8; }
            for (i = 0; i < n; i++) if (in[i] || grown[i]) t[i] = 8;
            for (j = 1; j < H_ - 1; j++) for (i = 1; i < W_ - 1; i++) { float s = 60; for (c = 0; c < 9; c++) s = fminf(s, t[(j + c / 3 - 1) * W_ + i + c % 3 - 1]); lake.sink[j * W_ + i] = s; }
        }
        free(h); free(f); free(t); free(grown);
    }
    /* the way it runs: like water between where it comes in and where it leaves */
    if (lake.sea) { for (j = 2; j < H_ - 2; j++) for (i = 2; i < W_ - 2; i++) { float *m = lake.map + 4 * (j * W_ + i), a = m[8] - m[-8], b = m[8 * W_] - m[-8 * W_], l = hypotf(a, b) + 1e-3f; if (fabsf(a) + fabsf(b) < 4000) { m[2] = -a / l; m[3] = -b / l; } } }
    else {
        static const float run[][5] = { { 13, -13000, 8600, -2250, 9200 }, { 12, -10450, 9200, -7200, 11950 }, { 48, -1e9f, 0, 1e9f, 0 }, { 8, -1e9f, 0, 1e9f, 0 } }; const float *r = 0; float *phi = (float *)calloc((size_t)n, sizeof(float)), most = 1e-6f; u8 *fix = (u8 *)calloc((size_t)n, 1);
        for (k = 0; k < 4; k++) if (run[k][0] == RD16(AREA_PLACE)) r = run[k];
        if (r) {
            float xa = 1e9f, xb = -1e9f; for (j = 0; j < H_; j++) for (i = 0; i < W_; i++) if (in[j * W_ + i]) { float x = lake.x0 + i * lake.cell; xa = fminf(xa, x); xb = fmaxf(xb, x); }
            for (j = 0; j < H_; j++) for (i = 0; i < W_; i++) if (in[j * W_ + i]) { float x = lake.x0 + i * lake.cell, z = lake.z0 + j * lake.cell, a, b; if (r[1] < -1e8f) { a = x - xa; b = xb - x; } else { a = hypotf(x - r[1], z - r[2]) - 260; b = hypotf(x - r[3], z - r[4]) - 330; }
                phi[j * W_ + i] = r[1] < -1e8f ? 1 - (x - xa) / (xb - xa) : 0.5f; if (a < lake.cell) { fix[j * W_ + i] = 1; phi[j * W_ + i] = 1; } else if (b < lake.cell) { fix[j * W_ + i] = 1; phi[j * W_ + i] = 0; } }
            for (e = 0; e < 500; e++) for (j = 1; j < H_ - 1; j++) for (i = 1 + ((j + e) & 1); i < W_ - 1; i += 2) { int q = j * W_ + i; if (in[q] && !fix[q]) { float s = 0; k = 0; if (in[q - 1]) { s += phi[q - 1]; k++; } if (in[q + 1]) { s += phi[q + 1]; k++; } if (in[q - W_]) { s += phi[q - W_]; k++; } if (in[q + W_]) { s += phi[q + W_]; k++; } if (k) phi[q] += (s / k - phi[q]) * 1.92f; } }
            for (j = 1; j < H_ - 1; j++) for (i = 1; i < W_ - 1; i++) { int q = j * W_ + i; float *m = lake.map + 4 * q; if (!in[q]) continue; m[2] = -((in[q + 1] ? phi[q + 1] : phi[q]) - (in[q - 1] ? phi[q - 1] : phi[q])); m[3] = -((in[q + W_] ? phi[q + W_] : phi[q]) - (in[q - W_] ? phi[q - W_] : phi[q])); }
            { float s = 0; k = 0; for (i = 0; i < n; i++) if (in[i]) most = fmaxf(most, hypotf(lake.map[4 * i + 2], lake.map[4 * i + 3])); for (i = 0; i < n; i++) { float l = hypotf(lake.map[4 * i + 2], lake.map[4 * i + 3]); if (l > most * 0.12f) { s += l; k++; } } most = k ? s / k : most; }
            for (i = 0; i < n; i++) { float *m = lake.map + 4 * i, l = hypotf(m[2], m[3]) / most, f = l > 1 ? 1 / l : 1; m[2] *= f / most; m[3] *= f / most; }
            for (e = 0; e < 4; e++) for (j = 1; j < H_ - 1; j++) for (i = 1; i < W_ - 1; i++) { float *m = lake.map + 4 * (j * W_ + i); for (k = 2; k < 4; k++) m[k] = in[j * W_ + i] ? 0.5f * m[k] + 0.125f * (m[k - 4] + m[k + 4] + m[k - 4 * W_] + m[k + 4 * W_]) : 0.25f * (m[k - 4] + m[k + 4] + m[k - 4 * W_] + m[k + 4 * W_]); }
        }
        free(phi); free(fix);
    }
    /* the surface: squares of the map that are water, and a little under the banks */
    free(lake.corner); lake.corner = (float *)malloc(sizeof(float) * 3 * 6 * (size_t)n); lnv = 0;
    for (j = 0; j < H_ - 1; j++) for (i = 0; i < W_ - 1; i++) {
        static const u8 six[6] = { 0, 1, 2, 2, 1, 3 }; int q[4] = { j * W_ + i, j * W_ + i + 1, (j + 1) * W_ + i, (j + 1) * W_ + i + 1 }, good = 0, bad = 0;
        for (k = 0; k < 4; k++) { float d = lake.map[4 * q[k]]; good |= in[q[k]] || d > -70; bad |= lev[q[k]] > 1e7f; if (!in[q[k]] && d < -9000) bad |= !(in[q[0]] + in[q[1]] + in[q[2]] + in[q[3]] >= 2); }
        if (!good || bad || (RD16(AREA_PLACE) == 13 && lake.x0 + (i + 1) * lake.cell > -2680)) continue;        /* from there on it is the fall */
        for (k = 0; k < 6; k++) { int c_ = six[k], g = q[c_]; float *v = lake.corner + 3 * lnv++, y = lev[g] - LIFT; if (lake.sea) y = in[g] ? fminf(lev[g] - 4, lake.level - LIFT) : lev[g] + 30; v[0] = lake.x0 + (i + (c_ & 1)) * lake.cell; v[1] = y; v[2] = lake.z0 + (j + (c_ >> 1)) * lake.cell; }
    }
    if (lake.sea) {        /* the sea: the old sheets' own shape, cut finer where the sand comes out of the water */
        int need = (lake.nface + lake.nland) * 624;
        free(lake.corner); lake.corner = (float *)malloc(sizeof(float) * 3 * (size_t)need); lnv = 0;
        for (i = 0; i < lake.nface + lake.nland; i++) {
            const sheet_t *f = i < lake.nface ? &lake.face[i] : &lake.land[i - lake.nface]; int m = 1, a, b, t; if (i >= lake.nface && fmaxf(f->p[0][1], fmaxf(f->p[1][1], f->p[2][1])) < 570) continue;
            float x0_ = 1e9f, x1_ = -1e9f, z0_ = 1e9f, z1_ = -1e9f, fl; for (k = 0; k < f->n; k++) { if (f->p[k][1] < 950) m = 10; x0_ = fminf(x0_, f->p[k][0]); x1_ = fmaxf(x1_, f->p[k][0]); z0_ = fminf(z0_, f->p[k][2]); z1_ = fmaxf(z1_, f->p[k][2]); }
            for (a = 0; a < 9 && m == 1; a++) for (b = 0; b < 9; b++) if (sea_floor(x0_ + (x1_ - x0_) * a / 8, z0_ + (z1_ - z0_) * b / 8, &fl) && fl < lake.level + 40) { m = 10; break; }
            for (t = 0; t < f->n - 2; t++) { const float *A = f->p[t ? 3 : 0], *B = f->p[t ? 2 : 1], *C = f->p[t ? 1 : 2];
                for (a = 0; a < m; a++) for (b = 0; b < m - a; b++) for (c = 0; c < (a + b < m - 1 ? 6 : 3); c++) {
                    static const u8 ca[6] = { 0, 1, 0, 1, 1, 0 }, cb[6] = { 0, 0, 1, 0, 1, 1 }; float u = (float)(a + ca[c]) / m, v = (float)(b + cb[c]) / m, *q = lake.corner + 3 * lnv++; for (k = 0; k < 3; k++) q[k] = A[k] + (B[k] - A[k]) * u + (C[k] - A[k]) * v; if (sea_floor(q[0], q[2], &fl)) q[1] = fminf(q[1], fl); q[1] = fminf(q[1] - 5, lake.level - LIFT); } }
            if (i < lake.nface) for (t = 0; t < f->n; t++) {      /* our waves stand higher than the old sheet, so its end behind a rock came into sight, and black below it: it goes on straight down there */
                static const u8 round_[2][4] = { { 0, 1, 2, 0 }, { 0, 1, 3, 2 } }; const float *A = f->p[round_[f->n == 4][t]], *B = f->p[round_[f->n == 4][(t + 1) % f->n]];
                float mx = (x0_ + x1_) / 2, mz = (z0_ + z1_) / 2, ex = B[2] - A[2], ez = A[0] - B[0], l = hypotf(ex, ez), hx = (A[0] + B[0]) / 2, hz = (A[2] + B[2]) / 2; int gi, gj, bare = 1, s;
                if (l < 1) continue; if ((hx - mx) * ex + (hz - mz) * ez < 0) { ex = -ex; ez = -ez; } ex *= 110 / l; ez *= 110 / l;
                for (s = 1; s < 4 && bare; s++) { float px = A[0] + (B[0] - A[0]) * s / 4 + ex, pz = A[2] + (B[2] - A[2]) * s / 4 + ez; gi = (int)((px - lake.x0) / lake.cell + 0.5f); gj = (int)((pz - lake.z0) / lake.cell + 0.5f); if ((gi >= 0 && gj >= 0 && gi < W_ && gj < H_ && in[gj * W_ + gi])) bare = 0; }
                if (!bare) continue;
                for (c = 0; c < 6; c++) { static const u8 far_[6] = { 0, 0, 1, 1, 0, 1 }, end[6] = { 0, 1, 0, 0, 1, 1 }; const float *P = end[c] ? B : A; float *q = lake.corner + 3 * lnv++; q[0] = P[0] - ex * 0.1f; q[1] = fminf(P[1] - 5, lake.level - LIFT) + 100 * far_[c]; q[2] = P[2] - ez * 0.1f; }
            }
        }
    }
    lake.nquad = 0; { float *pack = lake.map; for (i = 0; i < n; i++) if (pack[4 * i] < -9000) pack[4 * i] = 60; }
    lake.nfall = lake.nfallv > 0; lake.foot[0][2] = lake.foot[1][2] = 0; lake.foot[0][3] = 0;
    if (RD16(AREA_PLACE) == 12) { lake.foot[0][0] = drop.x; lake.foot[0][1] = drop.z; lake.foot[0][2] = drop.wide; lake.foot[0][3] = drop.half; }
    lake.fresh = 1; lake.on = 1; free(lake.high); lake.high = lev; free(in);         /* how high it stands at each of them */
    rt_log("water: %d sheets of it at %.0f, %d x %d squares of %.0f, %d edges, %d corners of falls and steam, %.1f ms\n", lake.nface, lake.level, W_, H_, lake.cell, lake.nedge, lake.nfallv, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
}
int water_takes(u32 prim) { static int at; int i; if (!lake.on) return 0; for (i = 0; i < lake.nhide; i++, at++) { if (at >= lake.nhide) at = 0; if (lake.hide[at].prim == prim) return 1; } return 0; }
int water_sea(void) { return lake.on && lake.sea && water_ready(); }
int water_open_sea(float x, float z, float *y) { int i, j; if (!lake.on || !lake.sea) return 0; i = (int)((x - lake.x0) / lake.cell + 0.5f); j = (int)((z - lake.z0) / lake.cell + 0.5f); if (i < 0 || j < 0 || i >= lake.w || j >= lake.h || lake.map[4 * (j * lake.w + i)] < 700 || !in_lake(x, z, 0)) return 0; *y = lake.level; return 1; }
int water_covers(float x, float z) { int i, j; if (!lake.on) return 0; i = (int)((x - lake.x0) / lake.cell + 0.5f); j = (int)((z - lake.z0) / lake.cell + 0.5f); return i >= 0 && j >= 0 && i < lake.w && j < lake.h && lake.map[4 * (j * lake.w + i)] > 0 && in_lake(x, z, 0); }
static void lake_object(u32 ob, int back) {
    static int out; int lo = 0, hi = lake.nhide, i, k;
    if (!back) out = lake.nhide && water_ready();
    if (!out) return;
    for (i = 0; i < lake.nsand; i++) if (lake.sand[i].obj == ob) for (k = 0; k < lake.sand[i].corners; k++) { u32 a = lake.sand[i].at + k * 4; if (!back) { lake.sand[i].keep[k] = RD32(a); WR32(a, RD32(lake.sand_from + k * 4)); } else WR32(a, lake.sand[i].keep[k]); }
    while (lo < hi) { int m = (lo + hi) / 2; if (lake.hide[m].obj < ob) lo = m + 1; else hi = m; }
    for (i = lo; i < lake.nhide && lake.hide[i].obj == ob; i++) for (k = 0; k < lake.hide[i].n; k++) { u32 a = lake.hide[i].prim + lake.hide[i].vo + k * 2; if (!back) { lake.hide[i].keep[k] = RD16(a); WR16(a, lake.hide[i].keep[0]); } else WR16(a, lake.hide[i].keep[k]); }
}

static int points_in_sight(const view_t *v, const float *p, int n, int size, int step);
#include "falls.h"
static int lake_ready(void) {        /* its shaders, when they are first needed */
    int i = lake.sea; static const char *top[2] = { "#version 450 core\n#define POND\n#define LAKE\n", "#version 450 core\n#define POND\n#define LAKE\n#define SEA\n" }; static int bad;
    if (bad) return 0;
    if (!lprog[i]) {
        char *a = (char *)malloc(strlen(VS) + 128), *b = (char *)malloc(strlen(FS) + 128); strcat(strcpy(a, top[i]), VS); strcat(strcpy(b, top[i]), FS);
        lprog[i] = glr_program(a, b, i ? "sea" : "lake"); free(a); free(b); if (!lprog[i]) { bad = 1; return 0; }
    }
    if (!fprog) {
        fprog = glr_program(FVS, FFS, "falls"); pprog = glr_program(PVS, PFS, "spray"); if (!fprog || !pprog) { bad = 1; return 0; }
        gl.GenVertexArrays(1, &lvao); gl.GenBuffers(1, &lvbo); gl.BindVertexArray(lvao); gl.BindBuffer(GL_ARRAY_BUFFER, lvbo); gl.VertexAttribPointer(0, 3, GL_FLOAT, 0, 12, (void *)0); gl.EnableVertexAttribArray(0);
        gl.GenVertexArrays(1, &fvao); gl.GenBuffers(1, &fvbo); gl.BindVertexArray(fvao); gl.BindBuffer(GL_ARRAY_BUFFER, fvbo); for (i = 0; i < 3; i++) { gl.VertexAttribPointer(i, 4, GL_FLOAT, 0, FV * 4, (void *)(size_t)(i * 16)); gl.EnableVertexAttribArray(i); }
    }
    return 1;
}
static void lake_upload(void) {
    if (!lake.fresh) return;
    lake.fresh = 0; if (t_lake) gl.DeleteTextures(1, &t_lake);
    gl.GenTextures(1, &t_lake); gl.BindTexture(GL_TEXTURE_2D, t_lake); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, lake.w, lake.h); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, lake.w, lake.h, GL_RGBA, GL_FLOAT, lake.map);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.BindBuffer(GL_ARRAY_BUFFER, lvbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(float) * 3 * lnv, lake.corner, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ARRAY_BUFFER, fvbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(float) * FV * lake.nfallv, lake.fall, GL_STATIC_DRAW);
}
static int points_in_sight(const view_t *v, const float *p, int n, int size, int step) {
    int i, k; for (i = 0; i < n; i += step) { const float *q = p + i * size; float c[3], sx, sy; for (k = 0; k < 3; k++) c[k] = v->m[k * 3] * q[0] + v->m[k * 3 + 1] * q[1] + v->m[k * 3 + 2] * q[2] + v->t[k];
        if (c[2] < v->h * 0.5f) continue;
        sx = v->ox + c[0] * v->h / c[2]; sy = v->oy + c[1] * v->h / c[2]; if (sx > v->x1 - 30 && sx < v->x2 + 30 && sy > v->y1 - 40 && sy < v->y2 + 40) return 1; }
    return 0;
}
