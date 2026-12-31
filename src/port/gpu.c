/* A software model of the console's graphics chip: 1 MB of VRAM, the GP0
 * drawing commands the game's packets contain, and the display output (15-bit
 * and the 24-bit mode the movies use). Pixel rules follow the hardware:
 * top-left fill, right and bottom edges excluded, texel 0 transparent,
 * the four semi-transparency equations and the mask bit. */
#include <stdlib.h>
#include <math.h>
#include "port.h"
#include "glr.h"
#include "smooth.h"

u16 vram[1024 * 1024];         /* the console's 512 lines, and as many of our own below them (coop.c): only a picture with bit 11 in its page and bit 15 in its palette looks there */
gpu_state_t gpu;

#define VR(x, y) vram[(((y) & 511) << 10) | ((x) & 1023)]

static u32 fifo[16], fifo_src[16];
u32 gpu_src;
static int fifo_n, fifo_want;
/* CPU -> VRAM transfer in progress */
static int xfer_x, xfer_y, xfer_w, xfer_h, xfer_i, xfer_n;

void gpu_reset(void) {
    memset(&gpu, 0, sizeof gpu);
    gpu.clip_x2 = 1023; gpu.clip_y2 = 511;
    gpu.disp_w = 320; gpu.disp_h = 240;
    fifo_n = 0; fifo_want = 0; xfer_n = 0;
}

static inline int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

/* ------------------------------------------------------------ pixel output */
static inline void plot(int x, int y, u16 c, int semi_on, int semi_mode) {
    u16 *d;
    if (x < gpu.clip_x1 || x > gpu.clip_x2 || y < gpu.clip_y1 || y > gpu.clip_y2) return;
    d = &VR(x, y);
    if (gpu.mask_check && (*d & 0x8000)) return;
    if (semi_on) {
        int br = *d & 31, bg = (*d >> 5) & 31, bb = (*d >> 10) & 31;
        int fr = c & 31, fg = (c >> 5) & 31, fb = (c >> 10) & 31;
        switch (semi_mode) {
        case 0: fr = (br + fr) >> 1; fg = (bg + fg) >> 1; fb = (bb + fb) >> 1; break;
        case 1: fr += br; fg += bg; fb += bb; break;
        case 2: fr = br - fr; fg = bg - fg; fb = bb - fb; break;
        default: fr = br + (fr >> 2); fg = bg + (fg >> 2); fb = bb + (fb >> 2); break;
        }
        fr = fr < 0 ? 0 : fr > 31 ? 31 : fr;
        fg = fg < 0 ? 0 : fg > 31 ? 31 : fg;
        fb = fb < 0 ? 0 : fb > 31 ? 31 : fb;
        c = (u16)((c & 0x8000) | fr | (fg << 5) | (fb << 10));
    }
    *d = c | (gpu.mask_set ? 0x8000 : 0);
}

/* texel fetch: returns the raw 16-bit texel (0 = transparent) */
static inline u16 texel(int u, int v, int tpx, int tpy, int depth, int clutx, int cluty) {
    u &= 255; v &= 255;
    u = (u & ~(gpu.tw_mask_x * 8)) | ((gpu.tw_off_x & gpu.tw_mask_x) * 8);
    v = (v & ~(gpu.tw_mask_y * 8)) | ((gpu.tw_off_y & gpu.tw_mask_y) * 8);
    if (depth == 0) {
        u16 w = VR(tpx + (u >> 2), tpy + v);
        int idx = (w >> ((u & 3) * 4)) & 15;
        return VR(clutx + idx, cluty);
    } else if (depth == 1) {
        u16 w = VR(tpx + (u >> 1), tpy + v);
        int idx = (w >> ((u & 1) * 8)) & 255;
        return VR(clutx + idx, cluty);
    }
    return VR(tpx + u, tpy + v);
}

static inline u16 shade(u16 t, int r, int g, int b) {
    int tr = (t & 31) * r >> 7, tg = ((t >> 5) & 31) * g >> 7, tb = ((t >> 10) & 31) * b >> 7;
    if (tr > 31) tr = 31;
    if (tg > 31) tg = 31;
    if (tb > 31) tb = 31;
    return (u16)((t & 0x8000) | tr | (tg << 5) | (tb << 10));
}

static inline u16 rgb15(int r, int g, int b) { return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)); }

typedef struct { int x, y, r, g, b, u, v; float ex, ey, ez; } vtx_t;     /* e: the exact place and distance, ez 0 if not known */

typedef struct {
    int textured, raw, gouraud, semi, semi_mode;
    int tpx, tpy, depth, clutx, cluty;
    int area;   /* of the area itself */
    int umin, umax, vmin, vmax;   /* the polygon's texture area (filtering stays inside) */
} prim_t;

/* Enhanced picture: a texture drawn larger than it is (the panoramas are
 * strips stretched about 2.8 times) is sampled bilinearly between texels
 * instead of repeating each one; textures drawn at their own size stay
 * exact. Set by the F2 switch (platform.c). */
int gpu_filter;

static inline u16 texel_filtered(int u8f, int v8f, const prim_t *p) {
    /* u8f, v8f: texture coordinates in 1/256 texel */
    int fu = u8f - 128, fv = v8f - 128;              /* texel centres */
    int u0 = fu >> 8, v0 = fv >> 8, au = fu & 255, av = fv & 255, k;
    int us[2], vs[2], r = 0, g = 0, b = 0, wsum = 0;
    u16 t[4], nearest;
    us[0] = u0; us[1] = u0 + 1; vs[0] = v0; vs[1] = v0 + 1;
    for (k = 0; k < 2; k++) {
        if (us[k] < p->umin) us[k] = p->umin;
        if (us[k] > p->umax) us[k] = p->umax;
        if (vs[k] < p->vmin) vs[k] = p->vmin;
        if (vs[k] > p->vmax) vs[k] = p->vmax;
    }
    for (k = 0; k < 4; k++) t[k] = texel(us[k & 1], vs[k >> 1], p->tpx, p->tpy, p->depth, p->clutx, p->cluty);
    nearest = t[(au >= 128 ? 1 : 0) + (av >= 128 ? 2 : 0)];
    if (!t[0] || !t[1] || !t[2] || !t[3]) return nearest;   /* at transparent edges: exact */
    {
        int wts[4] = { (256 - au) * (256 - av), au * (256 - av), (256 - au) * av, au * av };
        for (k = 0; k < 4; k++) {
            r += (t[k] & 31) * wts[k]; g += ((t[k] >> 5) & 31) * wts[k]; b += ((t[k] >> 10) & 31) * wts[k];
            wsum += wts[k];
        }
    }
    r = (r + wsum / 2) / wsum; g = (g + wsum / 2) / wsum; b = (b + wsum / 2) / wsum;
    return (u16)((nearest & 0x8000) | r | (g << 5) | (b << 10));
}

static inline s64 edge(const vtx_t *a, const vtx_t *b, int x, int y) {
    return (s64)(b->x - a->x) * (y - a->y) - (s64)(b->y - a->y) * (x - a->x);
}

/* ------------------------------------------------------------ 3x picture
 * With the enhanced picture on (F2), everything drawn into VRAM is drawn a
 * second time into a VRAM three times larger (8 bits per colour, bit 31 the
 * mask bit): polygons, sprites, lines, fills, uploads and copies. The
 * display shows this VRAM. */
int gpu_scale = 1;           /* 1..8, set once before the game starts */
int gpu_smooth;              /* textures sampled between texels where stretched */
#define HDS gpu_scale
#define HDW (1024 * HDS)
#define HDH (512 * HDS)
int gpu_hd, gpu_hd_dirty;
int gpu_log_cmds;
int gpu_skip;                /* turbo tests: nothing is drawn in frames no picture is taken of */
static u32 *hdv;
static int hdq_n;            /* primitives waiting in the queue (below) */
#define HV(x, y) hdv[(size_t)((y) % HDH) * HDW + ((x) % HDW)]

static inline u32 c15to32(u16 c) {
    u32 r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
    return ((u32)(c & 0x8000) << 16) | (r | r >> 5) << 16 | (g | g >> 5) << 8 | (b | b >> 5);
}

static void hd_ensure(void) {
    if (!hdv && !gpu_gl) hdv = (u32 *)calloc((size_t)HDW * HDH, 4);
}

/* the 3x VRAM made again from VRAM (when the enhanced picture is switched on) */
void gpu_hd_rebuild(void) {
    int x, y, i, j;
    if (gpu_gl) { glr_upload(0, 0, 1024, 512); return; }
    hd_ensure();
    hdq_n = 0;
    for (y = 0; y < 512; y++)
        for (x = 0; x < 1024; x++) {
            u32 c = c15to32(VR(x, y));
            for (j = 0; j < HDS; j++) for (i = 0; i < HDS; i++) hdv[(size_t)(y * HDS + j) * HDW + x * HDS + i] = c;
        }
}

/* drawing area and mask bits a 3x primitive was drawn with (kept with it in
 * the queue: the console's state may change before the queue is drawn) */
typedef struct { int x1, y1, x2, y2, mset, mcheck; } hdclip_t;

static hdclip_t hd_clip_now(void) {
    hdclip_t c;
    c.x1 = gpu.clip_x1 * HDS; c.y1 = gpu.clip_y1 * HDS;
    c.x2 = (gpu.clip_x2 + 1) * HDS; c.y2 = (gpu.clip_y2 + 1) * HDS;
    c.mset = gpu.mask_set; c.mcheck = gpu.mask_check;
    return c;
}

static inline void hd_plot(const hdclip_t *c, int X, int Y, int r, int g, int b, int stp, int semi_on, int semi_mode) {
    u32 *d;
    if (X < c->x1 || X >= c->x2 || Y < c->y1 || Y >= c->y2) return;
    d = &hdv[(size_t)Y * HDW + X];      /* the clip area lies inside the VRAM */
    if (c->mcheck && (*d & 0x80000000u)) return;
    if (semi_on) {
        int br = (*d >> 16) & 255, bg = (*d >> 8) & 255, bb = *d & 255;
        switch (semi_mode) {
        case 0: r = (br + r) >> 1; g = (bg + g) >> 1; b = (bb + b) >> 1; break;
        case 1: r += br; g += bg; b += bb; break;
        case 2: r = br - r; g = bg - g; b = bb - b; break;
        default: r = br + (r >> 2); g = bg + (g >> 2); b = bb + (b >> 2); break;
        }
    }
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    *d = ((stp || c->mset) ? 0x80000000u : 0) | (u32)r << 16 | (u32)g << 8 | (u32)b;
}

/* a texel of the console's texture, 8 bits per colour; 0 if transparent */
static inline int hd_texel(int u, int v, const prim_t *p, int *r, int *g, int *b, int *stp) {
    u16 t = texel(u, v, p->tpx, p->tpy, p->depth, p->clutx, p->cluty);
    u32 c;
    if (!t) return 0;
    c = c15to32(t);
    *r = (c >> 16) & 255; *g = (c >> 8) & 255; *b = c & 255; *stp = (t >> 15) & 1;
    return 1;
}

/* bilinear between texels (texel centres), clamped to the polygon's texture area */
static inline int hd_texel_bilinear(float uf, float vf, const prim_t *p, int *r, int *g, int *b, int *stp) {
    float fu = uf - 0.5f, fv = vf - 0.5f;
    int u0 = (int)floorf(fu), v0 = (int)floorf(fv), k, n = 0;
    float au = fu - u0, av = fv - v0, wsum = 0, R = 0, G = 0, B = 0;
    int us[2] = { u0, u0 + 1 }, vs[2] = { v0, v0 + 1 };
    /* one texel past the polygon's own area: a panorama strip continues into
     * the next one, and stopping at its edge would show the seam */
    int ulo = p->umin > 0 ? p->umin - 1 : 0, uhi = p->umax < 255 ? p->umax + 1 : 255;
    int vlo = p->vmin > 0 ? p->vmin - 1 : 0, vhi = p->vmax < 255 ? p->vmax + 1 : 255;
    for (k = 0; k < 2; k++) {
        us[k] = us[k] < ulo ? ulo : us[k] > uhi ? uhi : us[k];
        vs[k] = vs[k] < vlo ? vlo : vs[k] > vhi ? vhi : vs[k];
    }
    for (k = 0; k < 4; k++) {
        int tr, tg, tb, ts;
        float w = (k & 1 ? au : 1 - au) * (k & 2 ? av : 1 - av);
        if (!hd_texel(us[k & 1], vs[k >> 1], p, &tr, &tg, &tb, &ts)) continue;
        R += tr * w; G += tg * w; B += tb * w; wsum += w; n++;
        if (w >= 0.25f) *stp = ts;
    }
    if (n < 4) {   /* at a transparent edge: the nearest texel decides */
        return hd_texel((int)floorf(uf), (int)floorf(vf), p, r, g, b, stp);
    }
    *r = (int)(R / wsum + 0.5f); *g = (int)(G / wsum + 0.5f); *b = (int)(B / wsum + 0.5f);
    return 1;
}

static inline void hd_shade(int *r, int *g, int *b, int cr, int cg, int cb) {
    *r = *r * cr >> 7; *g = *g * cg >> 7; *b = *b * cb >> 7;
}

typedef struct {
    vtx_t s[3];
    prim_t prim;
    int filt, minx, maxx, miny, maxy, bias[3];
    s64 dx[3];          /* change of each edge function per pixel to the right */
    float inv;
    hdclip_t clip;
} hdtri_t;

typedef struct {
    prim_t prim;
    int x0, y0, w, h, u0, v0, r, g, b, flipx, flipy;
    hdclip_t clip;
} hdrect_t;

static void hd_tri_rows(const hdtri_t *t, int y0, int y1) {
    const vtx_t *s = t->s;
    const prim_t *p = &t->prim;
    int X, Y;
    if (y0 < t->miny) y0 = t->miny;
    if (y1 > t->maxy) y1 = t->maxy;
    for (Y = y0; Y < y1; Y++) {
        s64 w0 = edge(&s[1], &s[2], t->minx, Y), w1 = edge(&s[2], &s[0], t->minx, Y), w2 = edge(&s[0], &s[1], t->minx, Y);
        int xa = t->minx, xb = t->maxx, k;
        s64 w[3];
        w[0] = w0 + t->bias[0]; w[1] = w1 + t->bias[1]; w[2] = w2 + t->bias[2];
        for (k = 0; k < 3; k++) {       /* the part of the row inside all three edges */
            s64 d = t->dx[k];
            if (d == 0) { if (w[k] < 0) xb = xa; }
            else if (d > 0) { if (w[k] < 0) { s64 n = t->minx + (-w[k] + d - 1) / d; if (n > xa) xa = n > xb ? xb : (int)n; } }
            else { if (w[k] < 0) xb = xa; else { s64 n = t->minx + w[k] / -d + 1; if (n < xb) xb = (int)n; } }
        }
        w0 += t->dx[0] * (xa - t->minx); w1 += t->dx[1] * (xa - t->minx); w2 += t->dx[2] * (xa - t->minx);
        for (X = xa; X < xb; X++, w0 += t->dx[0], w1 += t->dx[1], w2 += t->dx[2]) {
            float l0, l1, l2;
            int r, g, b, stp = 0;
            if (((w0 + t->bias[0]) | (w1 + t->bias[1]) | (w2 + t->bias[2])) < 0) continue;
            l0 = w0 * t->inv; l1 = w1 * t->inv; l2 = w2 * t->inv;
            if (p->gouraud) {
                r = (int)(l0 * s[0].r + l1 * s[1].r + l2 * s[2].r);
                g = (int)(l0 * s[0].g + l1 * s[1].g + l2 * s[2].g);
                b = (int)(l0 * s[0].b + l1 * s[1].b + l2 * s[2].b);
            } else { r = s[0].r; g = s[0].g; b = s[0].b; }
            if (p->textured) {
                float uf = l0 * s[0].u + l1 * s[1].u + l2 * s[2].u;
                float vf = l0 * s[0].v + l1 * s[1].v + l2 * s[2].v;
                int tr, tg, tb, ok;
                if (t->filt) ok = hd_texel_bilinear(uf, vf, p, &tr, &tg, &tb, &stp);
                else ok = hd_texel((int)floorf(uf), (int)floorf(vf), p, &tr, &tg, &tb, &stp);
                if (!ok) continue;
                if (!p->raw) hd_shade(&tr, &tg, &tb, r, g, b);
                hd_plot(&t->clip, X, Y, tr, tg, tb, stp, p->semi && stp, p->semi_mode);
            } else {
                hd_plot(&t->clip, X, Y, r, g, b, 0, p->semi, p->semi_mode);
            }
        }
    }
}

static void hd_rect_rows(const hdrect_t *q, int y0, int y1) {
    const prim_t *p = &q->prim;
    int X, Y, top = q->y0 * HDS, bot = (q->y0 + q->h) * HDS;
    if (y0 < top) y0 = top;
    if (y1 > bot) y1 = bot;
    int xa = q->x0 * HDS, xb = (q->x0 + q->w) * HDS;
    if (xa < q->clip.x1) xa = q->clip.x1;
    if (xb > q->clip.x2) xb = q->clip.x2;
    if (y0 < q->clip.y1) y0 = q->clip.y1;
    if (y1 > q->clip.y2) y1 = q->clip.y2;
    for (Y = y0; Y < y1; Y++) {
        for (X = xa; X < xb; X++) {
            int tr, tg, tb, stp = 0, ok;
            if (!p->textured) { hd_plot(&q->clip, X, Y, q->r, q->g, q->b, 0, p->semi, p->semi_mode); continue; }
            {
                float du = (X - q->x0 * HDS + 0.5f) / HDS, dv = (Y - top + 0.5f) / HDS;
                float uf = q->flipx ? q->u0 - du + 1 : q->u0 + du, vf = q->flipy ? q->v0 - dv + 1 : q->v0 + dv;
                ok = hd_texel((int)floorf(uf), (int)floorf(vf), p, &tr, &tg, &tb, &stp);
            }
            if (!ok) continue;
            if (!p->raw) hd_shade(&tr, &tg, &tb, q->r, q->g, q->b);
            hd_plot(&q->clip, X, Y, tr, tg, tb, stp, p->semi && stp, p->semi_mode);
        }
    }
}

/* The queue: polygons and sprites wait here, in order, until the game's list
 * is done (or anything else touches the 3x VRAM); then every core draws all
 * of them into its own band of rows, so the order within each pixel holds. */
typedef struct { int type; int y0, y1; union { hdtri_t t; hdrect_t r; } u; } hdcmd_t;
static hdcmd_t *hdq;
static int hdq_cap, hdq_y0, hdq_y1;

static hdcmd_t *hdq_add(int type, int y0, int y1) {
    hdcmd_t *c;
    if (hdq_n == hdq_cap) { hdq_cap = hdq_cap ? hdq_cap * 2 : 1024; hdq = (hdcmd_t *)realloc(hdq, sizeof(hdcmd_t) * hdq_cap); }
    c = &hdq[hdq_n++];
    c->type = type; c->y0 = y0; c->y1 = y1;
    if (hdq_n == 1 || y0 < hdq_y0) hdq_y0 = y0;
    if (hdq_n == 1 || y1 > hdq_y1) hdq_y1 = y1;
    return c;
}

static void hdq_band(void *ctx, int y0, int y1) {
    int i;
    (void)ctx;
    for (i = 0; i < hdq_n; i++) {
        const hdcmd_t *c = &hdq[i];
        if (c->y1 <= y0 || c->y0 >= y1) continue;
        if (c->type == 0) hd_tri_rows(&c->u.t, y0, y1);
        else hd_rect_rows(&c->u.r, y0, y1);
    }
}

u64 perf_px, perf_flush_us; u32 perf_flush_cmds, perf_flushes;
void gpu_hd_flush(void) {
    u64 t0;
    if (gpu_gl) { glr_flush(); return; }
    if (!hdq_n) return;
    t0 = time_us();
    { int i; for (i = 0; i < hdq_n; i++) perf_px += hdq[i].type ? (u64)hdq[i].u.r.w * HDS * hdq[i].u.r.h * HDS : (u64)(0.5f / hdq[i].u.t.inv); }
    par_rows(hdq_band, 0, hdq_y0, hdq_y1);
    perf_flush_us += time_us() - t0; perf_flush_cmds += hdq_n; perf_flushes++;
    hdq_n = 0;
}

static void gl_prim(glr_prim_t *g, const prim_t *p) {
    g->textured = p->textured; g->raw = p->raw; g->semi = p->semi; g->semi_mode = p->semi_mode; g->area = p->area;
    g->tpx = p->tpx; g->tpy = p->tpy; g->depth = p->depth; g->clutx = p->clutx; g->cluty = p->cluty;
    g->umin = p->umin; g->umax = p->umax; g->vmin = p->vmin; g->vmax = p->vmax;
}
static void gl_quad(float x1, float y1, float x2, float y2, float u1, float v1, float u2, float v2, const vtx_t *a, const vtx_t *b, glr_prim_t *g) {
    static const u8 k[6] = { 0, 1, 2, 1, 2, 3 };
    glr_vtx_t v[6]; int i;
    for (i = 0; i < 6; i++) {
        const vtx_t *c = (k[i] & 1) ? b : a;
        v[i].x = (k[i] & 1) ? x2 : x1; v[i].y = (k[i] & 2) ? y2 : y1; v[i].z = 0;
        v[i].u = (k[i] & 1) ? u2 : u1; v[i].v = (k[i] & 2) ? v2 : v1;
        v[i].r = c->r; v[i].g = c->g; v[i].b = c->b;
    }
    glr_triangle(v, g, 0); glr_triangle(v + 3, g, 0);
}

static float mid_x, mid_y;       /* sixty pictures a second: so far a flat picture goes back in the one between (smooth.c) */
static void hd_triangle(const vtx_t *v0, const vtx_t *v1, const vtx_t *v2, const prim_t *p, int filt) {
    if (gpu_gl) {
        const vtx_t *s3[3] = { v0, v1, v2 };
        glr_vtx_t v[3]; glr_prim_t g; int i, e = v0->ez > 0 && v1->ez > 0 && v2->ez > 0;
        gl_prim(&g, p);
        for (i = 0; i < 3; i++) {
            v[i].x = e ? s3[i]->ex : (float)s3[i]->x + mid_x; v[i].y = e ? s3[i]->ey : (float)s3[i]->y + mid_y; v[i].z = e ? s3[i]->ez : 0;
            v[i].u = (float)s3[i]->u; v[i].v = (float)s3[i]->v; v[i].r = s3[i]->r; v[i].g = s3[i]->g; v[i].b = s3[i]->b;
        }
        glr_triangle(v, &g, filt);
        return;
    }
    hdtri_t *t;
    vtx_t s[3];
    int miny, maxy, minx, maxx, k;
    s64 area;
    hdclip_t clip = hd_clip_now();
    s[0] = *v0; s[1] = *v1; s[2] = *v2;
    for (k = 0; k < 3; k++) { s[k].x *= HDS; s[k].y *= HDS; }
    area = edge(&s[0], &s[1], s[2].x, s[2].y);
    if (area <= 0) return;
    minx = s[0].x; if (s[1].x < minx) minx = s[1].x; if (s[2].x < minx) minx = s[2].x;
    maxx = s[0].x; if (s[1].x > maxx) maxx = s[1].x; if (s[2].x > maxx) maxx = s[2].x;
    miny = s[0].y; if (s[1].y < miny) miny = s[1].y; if (s[2].y < miny) miny = s[2].y;
    maxy = s[0].y; if (s[1].y > maxy) maxy = s[1].y; if (s[2].y > maxy) maxy = s[2].y;
    if (minx < clip.x1) minx = clip.x1;
    if (miny < clip.y1) miny = clip.y1;
    if (maxx > clip.x2) maxx = clip.x2;
    if (maxy > clip.y2) maxy = clip.y2;
    if (maxx <= minx || maxy <= miny) return;
    gpu_hd_dirty = 1;
    t = &hdq_add(0, miny, maxy)->u.t;
    memcpy(t->s, s, sizeof s);
    t->prim = *p; t->filt = filt; t->clip = clip;
    t->inv = 1.0f / (float)area;
    t->minx = minx; t->maxx = maxx; t->miny = miny; t->maxy = maxy;
    {
        const vtx_t *e[3][2] = { { &t->s[1], &t->s[2] }, { &t->s[2], &t->s[0] }, { &t->s[0], &t->s[1] } };
        for (k = 0; k < 3; k++) {
            int dy = e[k][1]->y - e[k][0]->y, dx = e[k][1]->x - e[k][0]->x;
            t->bias[k] = ((dy < 0) || (dy == 0 && dx > 0)) ? 0 : -1;
            t->dx[k] = -(s64)dy;
        }
    }
}

static void hd_rect(int x0, int y0, int w, int h, int u0, int v0, int r, int g, int b, const prim_t *p) {
    hdrect_t *q;
    if (w <= 0 || h <= 0) return;
    if (gpu_gl) {
        glr_prim_t gp; vtx_t c;
        gl_prim(&gp, p); gp.umin = gp.vmin = 0; gp.umax = gp.vmax = 255;
        c.r = r; c.g = g; c.b = b;
        gl_quad((float)x0 + mid_x, (float)y0 + mid_y, (float)(x0 + w) + mid_x, (float)(y0 + h) + mid_y, (float)(gpu.rect_flip_x ? u0 + 1 : u0), (float)(gpu.rect_flip_y ? v0 + 1 : v0),
                (float)(gpu.rect_flip_x ? u0 + 1 - w : u0 + w), (float)(gpu.rect_flip_y ? v0 + 1 - h : v0 + h), &c, &c, &gp);
        return;
    }
    gpu_hd_dirty = 1;
    q = &hdq_add(1, y0 * HDS, (y0 + h) * HDS)->u.r;
    q->prim = *p; q->clip = hd_clip_now();
    q->x0 = x0; q->y0 = y0; q->w = w; q->h = h; q->u0 = u0; q->v0 = v0; q->r = r; q->g = g; q->b = b;
    q->flipx = gpu.rect_flip_x; q->flipy = gpu.rect_flip_y;
}

static void hd_line(const vtx_t *a, const vtx_t *b, const prim_t *p) {
    int dx = abs(b->x - a->x) * HDS, dy = abs(b->y - a->y) * HDS;
    int n = dx > dy ? dx : dy, i, j, k;
    hdclip_t clip = hd_clip_now();
    if (gpu_gl) {       /* a band one of the console's pixels thick, along the longer way */
        glr_prim_t g; glr_vtx_t v[4], t[3]; int flat = dx >= dy, m;
        gl_prim(&g, p); g.textured = 0;
        if (flat ? a->x > b->x : a->y > b->y) { const vtx_t *s = a; a = b; b = s; }
        for (m = 0; m < 4; m++) {
            const vtx_t *e = (m & 1) ? b : a;
            v[m].x = (float)(e->x + (flat ? (m & 1) : (m >> 1))) + mid_x; v[m].y = (float)(e->y + (flat ? (m >> 1) : (m & 1))) + mid_y;
            v[m].z = 0; v[m].u = v[m].v = 0; v[m].r = e->r; v[m].g = e->g; v[m].b = e->b;
        }
        t[0] = v[0]; t[1] = v[1]; t[2] = v[2]; glr_triangle(t, &g, 0);
        t[0] = v[1]; t[1] = v[2]; t[2] = v[3]; glr_triangle(t, &g, 0);
        return;
    }
    gpu_hd_flush();
    gpu_hd_dirty = 1;
    for (i = 0; i <= n; i++) {
        float t = n ? (float)i / n : 0;
        int x = (int)(a->x * HDS + (b->x - a->x) * HDS * t), y = (int)(a->y * HDS + (b->y - a->y) * HDS * t);
        int r = a->r, g = a->g, bb = a->b;
        if (p->gouraud) { r = (int)(a->r + (b->r - a->r) * t); g = (int)(a->g + (b->g - a->g) * t); bb = (int)(a->b + (b->b - a->b) * t); }
        for (j = 0; j < HDS; j++) for (k = 0; k < HDS; k++) hd_plot(&clip, x + k, y + j, r, g, bb, 0, p->semi, p->semi_mode);
    }
}

static void hd_fill(int x, int y, int w, int h, u16 c) {
    int X, Y;
    u32 v = c15to32(c);
    if (gpu_gl) { glr_fill(x, y, w, h, (v >> 16) & 255, (v >> 8) & 255, v & 255, v >> 31); return; }
    gpu_hd_flush();
    gpu_hd_dirty = 1;
    for (Y = y * HDS; Y < (y + h) * HDS; Y++) for (X = x * HDS; X < (x + w) * HDS; X++) HV(X, Y) = v;
}

static void draw_triangle(vtx_t *v0, vtx_t *v1, vtx_t *v2, const prim_t *p) {
    int minx, maxx, miny, maxy, x, y, filt = 0;
    s64 area;
    vtx_t *t;
    if (gpu_skip) return;
    area = edge(v0, v1, v2->x, v2->y);
    if (area == 0) {        /* nothing on the console's dots, but a thin strip in the sharp picture: the edge of a sign */
        if (gpu_hd && gpu_gl && v0->ez > 0 && v1->ez > 0 && v2->ez > 0 && abs(v0->x - v1->x) <= 1023 && abs(v0->x - v2->x) <= 1023 && abs(v0->y - v1->y) <= 511 && abs(v0->y - v2->y) <= 511) hd_triangle(v0, v1, v2, p, 0);
        return;
    }
    if (area < 0) { t = v1; v1 = v2; v2 = t; area = -area; }
    if (p->textured) {   /* magnified more than 1.2 times? (used by the 3x copy, and when not 3x) */
        s64 uva = (s64)(v1->u - v0->u) * (v2->v - v0->v) - (s64)(v1->v - v0->v) * (v2->u - v0->u);
        if (uva < 0) uva = -uva;
        filt = gpu_smooth && area * 100 > uva * 150;
    }
    if (gpu_hd) {
        int mx0 = v0->x < v1->x ? v0->x : v1->x, mx1 = v0->x > v1->x ? v0->x : v1->x;
        int my0 = v0->y < v1->y ? v0->y : v1->y, my1 = v0->y > v1->y ? v0->y : v1->y;
        if (v2->x < mx0) mx0 = v2->x; if (v2->x > mx1) mx1 = v2->x;
        if (v2->y < my0) my0 = v2->y; if (v2->y > my1) my1 = v2->y;
        if (mx1 - mx0 <= 1023 && my1 - my0 <= 511) { hd_ensure(); hd_triangle(v0, v1, v2, p, filt); }
    }
    if (smooth_mid) return;         /* the processor's own copy is made with the game's picture */
    /* the hardware refuses polygons wider than 1023 or taller than 511 */
    minx = v0->x; if (v1->x < minx) minx = v1->x; if (v2->x < minx) minx = v2->x;
    maxx = v0->x; if (v1->x > maxx) maxx = v1->x; if (v2->x > maxx) maxx = v2->x;
    miny = v0->y; if (v1->y < miny) miny = v1->y; if (v2->y < miny) miny = v2->y;
    maxy = v0->y; if (v1->y > maxy) maxy = v1->y; if (v2->y > maxy) maxy = v2->y;
    if (maxx - minx > 1023 || maxy - miny > 511) return;
    if (minx < gpu.clip_x1) minx = gpu.clip_x1;
    if (miny < gpu.clip_y1) miny = gpu.clip_y1;
    if (maxx > gpu.clip_x2 + 1) maxx = gpu.clip_x2 + 1;
    if (maxy > gpu.clip_y2 + 1) maxy = gpu.clip_y2 + 1;
    /* top-left rule bias for each edge (edges that are not top or left lose
     * the pixels exactly on them) */
    {
        const vtx_t *e[3][2] = { { v1, v2 }, { v2, v0 }, { v0, v1 } };
        int bias[3], k;
        for (k = 0; k < 3; k++) {
            int dy = e[k][1]->y - e[k][0]->y, dx = e[k][1]->x - e[k][0]->x;
            /* with this winding (area > 0 with y down), a left edge goes up
             * (dy < 0), a top edge is horizontal going right (dy == 0, dx > 0) */
            int topleft = (dy < 0) || (dy == 0 && dx > 0);
            bias[k] = topleft ? 0 : -1;
        }
        /* edge functions stepped across each row; the colour and texture
         * coordinates from the barycentric weights in floating point (a tiny
         * bias keeps exact texel boundaries where integer division puts them) */
        double inva = 1.0 / (double)area;
        s64 dx0 = -(s64)(v2->y - v1->y), dx1 = -(s64)(v0->y - v2->y), dx2 = -(s64)(v1->y - v0->y);
        for (y = miny; y < maxy; y++) {
            s64 e0 = edge(v1, v2, minx, y), e1 = edge(v2, v0, minx, y), e2 = edge(v0, v1, minx, y);
            for (x = minx; x < maxx; x++, e0 += dx0, e1 += dx1, e2 += dx2) {
                s64 w0 = e0, w1 = e1, w2 = e2;
                double l0, l1, l2;
                int r, g, b;
                u16 c;
                if (((w0 + bias[0]) | (w1 + bias[1]) | (w2 + bias[2])) < 0) continue;
                l0 = w0 * inva; l1 = w1 * inva; l2 = w2 * inva;
                if (p->gouraud) {
                    r = (int)(l0 * v0->r + l1 * v1->r + l2 * v2->r + 1e-6);
                    g = (int)(l0 * v0->g + l1 * v1->g + l2 * v2->g + 1e-6);
                    b = (int)(l0 * v0->b + l1 * v1->b + l2 * v2->b + 1e-6);
                } else { r = v0->r; g = v0->g; b = v0->b; }
                if (p->textured) {
                    u16 tx;
                    double uf = l0 * v0->u + l1 * v1->u + l2 * v2->u, vf = l0 * v0->v + l1 * v1->v + l2 * v2->v;
                    if (filt && gpu_filter && !gpu_hd) {
                        tx = texel_filtered((int)(uf * 256 + 1e-6), (int)(vf * 256 + 1e-6), p);
                    } else {
                        tx = texel((int)(uf + 1e-6), (int)(vf + 1e-6), p->tpx, p->tpy, p->depth, p->clutx, p->cluty);
                    }
                    if (!tx) continue;
                    c = p->raw ? tx : shade(tx, r, g, b);
                    plot(x, y, c, p->semi && (tx & 0x8000), p->semi_mode);
                } else {
                    c = rgb15(r, g, b);
                    plot(x, y, c, p->semi, p->semi_mode);
                }
            }
        }
    }
}

static void draw_rect(int x0, int y0, int w, int h, int u0, int v0, int r, int g, int b, const prim_t *p) {
    int x, y;
    if (gpu_skip) return;
    if (gpu_hd) { hd_ensure(); hd_rect(x0, y0, w, h, u0, v0, r, g, b, p); }
    if (smooth_mid) return;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            u16 c;
            if (p->textured) {
                int u = gpu.rect_flip_x ? u0 - x : u0 + x;
                int v = gpu.rect_flip_y ? v0 - y : v0 + y;
                u16 tx = texel(u, v, p->tpx, p->tpy, p->depth, p->clutx, p->cluty);
                if (!tx) continue;
                c = p->raw ? tx : shade(tx, r, g, b);
                plot(x0 + x, y0 + y, c, p->semi && (tx & 0x8000), p->semi_mode);
            } else {
                plot(x0 + x, y0 + y, rgb15(r, g, b), p->semi, p->semi_mode);
            }
        }
    }
}

static void draw_line(vtx_t *a, vtx_t *b, const prim_t *p) {
    int dx = abs(b->x - a->x), dy = abs(b->y - a->y);
    int n = dx > dy ? dx : dy, i;
    if (dx > 1023 || dy > 511) return;
    if (gpu_hd) { hd_ensure(); hd_line(a, b, p); }
    for (i = 0; i <= n; i++) {
        int x = n ? a->x + (b->x - a->x) * i / n : a->x;
        int y = n ? a->y + (b->y - a->y) * i / n : a->y;
        int r = a->r, g = a->g, bb = a->b;
        if (p->gouraud && n) {
            r = a->r + (b->r - a->r) * i / n;
            g = a->g + (b->g - a->g) * i / n;
            bb = a->b + (b->b - a->b) * i / n;
        }
        plot(x, y, rgb15(r, g, bb), p->semi, p->semi_mode);
    }
}

static inline int sext11(int v) { return (v << 21) >> 21; }

static void set_tpage(prim_t *p, u32 tp) {
    p->tpx = (tp & 15) * 64;
    p->tpy = ((tp >> 4) & 1) * 256;
    p->semi_mode = (tp >> 5) & 3;
    p->depth = (tp >> 7) & 3;
    if (p->depth == 3) p->depth = 2;
}

static void set_clut(prim_t *p, u32 c) {
    p->clutx = (c & 63) * 16;
    p->cluty = (c >> 6) & 1023;
}

static void vtx_xy(vtx_t *v, u32 w) {
    v->x = sext11(w & 0x7FF) + gpu.ofs_x;
    v->y = sext11((w >> 16) & 0x7FF) + gpu.ofs_y;
}
static void vtx_col(vtx_t *v, u32 w) { v->r = w & 255; v->g = (w >> 8) & 255; v->b = (w >> 16) & 255; }

/* number of words of a command, from its first word */
static int cmd_len(u32 w) {
    u32 c = w >> 24;
    if (c >= 0x20 && c < 0x40) {
        int verts = (c & 8) ? 4 : 3;
        int per = 1 + ((c & 4) ? 1 : 0) + ((c & 0x10) ? 1 : 0);
        return 1 + verts * per - ((c & 0x10) ? 1 : 0);
    }
    if (c >= 0x40 && c < 0x60) {
        if (c & 8) return -1;   /* polyline: until the terminator */
        return (c & 0x10) ? 4 : 3;
    }
    if (c >= 0x60 && c < 0x80) {
        int n = 2 + ((c & 4) ? 1 : 0);
        if ((c & 0x18) == 0) n++;   /* variable size */
        return n;
    }
    if (c == 0x02) return 3;
    if (c >= 0x80 && c < 0xA0) return 4;
    if (c >= 0xA0 && c < 0xC0) return 3;
    if (c >= 0xC0 && c < 0xE0) return 3;
    return 1;
}

static u32 poly_buf[256]; static int poly_n;


/* corners x1..x2, y1..y2 of something without exact places */
static void mid_flat(u32 src, int x1, int y1, int x2, int y2) {
    mid_x = mid_y = 0; if (!smooth_race && (glr_list_index < 1 || x2 - x1 >= 300 || y2 - y1 >= 230)) return;
    smooth_flat(src, (x1 + x2) * 0.5f - gpu.ofs_x, (y1 + y2) * 0.5f - gpu.ofs_y, glr_list_index * 16.0f + 8.0f); mid_x = smooth_dx; mid_y = smooth_dy;
}
static void mid_corners(vtx_t *v, int n, u32 src) {
    int i, all = 0, x1 = 9999, y1 = 9999, x2 = -9999, y2 = -9999; float dx = 0, dy = 0;
    for (i = 0; i < n; i++) {
        if (v[i].x < x1) x1 = v[i].x; if (v[i].x > x2) x2 = v[i].x; if (v[i].y < y1) y1 = v[i].y; if (v[i].y > y2) y2 = v[i].y;
        if (v[i].ez > 0) { float x = v[i].ex - gpu.ofs_x, y = v[i].ey - gpu.ofs_y, a = x, b = y; smooth_corner(&a, &b, &v[i].ez); dx += a - x; dy += b - y; v[i].ex = a + gpu.ofs_x; v[i].ey = b + gpu.ofs_y; all++; }
    }
    mid_x = mid_y = 0; if (all == n) return;
    if (all) { mid_x = dx / all; mid_y = dy / all; return; }
    mid_flat(src, x1, y1, x2, y2);
}

static void exec(const u32 *f) {
    u32 c = f[0] >> 24;
    if (gpu_log_cmds) { int k, n = cmd_len(f[0]); rt_log("gp0"); for (k = 0; k < (n > 0 ? n : 1); k++) rt_log(" %08x", f[k]); rt_log("\n"); }
    prim_t p;
    memset(&p, 0, sizeof p);
    if (c >= 0x20 && c < 0x40) {
        vtx_t v[4];
        int verts = (c & 8) ? 4 : 3, k = 1, i;
        p.gouraud = (c & 0x10) != 0; p.textured = (c & 4) != 0;
        p.semi = (c & 2) != 0; p.raw = (c & 1) != 0;
        set_tpage(&p, gpu.tpage);
        for (i = 0; i < verts; i++) {
            if (i == 0 || p.gouraud) vtx_col(&v[i], i == 0 ? f[0] : f[k++]);
            else vtx_col(&v[i], f[0]);
            v[i].ez = 0;
            if (gpu_gl && fifo_src[k]) {
                const xy_shadow_t *s = &xy_shadow[(fifo_src[k] & 0x3FFFFF) >> 2];
                if (s->xy == f[k] && s->z > 0) { v[i].ex = s->x + gpu.ofs_x; v[i].ey = s->y + gpu.ofs_y; v[i].ez = s->z; if (!i) p.area = s->area; }
            }
            vtx_xy(&v[i], f[k++]);
            if (p.textured) {
                u32 t = f[k++];
                v[i].u = t & 255; v[i].v = (t >> 8) & 255;
                if (i == 0) set_clut(&p, t >> 16);
                if (i == 1) { set_tpage(&p, t >> 16); if ((t >> 16 & 0x800) && !p.gouraud && f[2] >> 31) p.tpy += 512; gpu.tpage = (gpu.tpage & ~0x9FF) | ((t >> 16) & 0x9FF); }
            }
        }
        if (smooth_mid) mid_corners(v, verts, gpu_src);
        if (!p.gouraud) for (i = 1; i < verts; i++) { v[i].r = v[0].r; v[i].g = v[0].g; v[i].b = v[0].b; }
        if (p.textured && p.raw) for (i = 0; i < verts; i++) { v[i].r = v[i].g = v[i].b = 128; }
        if (p.textured) {
            p.umin = p.umax = v[0].u; p.vmin = p.vmax = v[0].v;
            for (i = 1; i < verts; i++) {
                if (v[i].u < p.umin) p.umin = v[i].u;
                if (v[i].u > p.umax) p.umax = v[i].u;
                if (v[i].v < p.vmin) p.vmin = v[i].v;
                if (v[i].v > p.vmax) p.vmax = v[i].v;
            }
        }
        if (verts == 4 && gpu_gl && v[0].ez > 0 && v[1].ez > 0 && v[2].ez > 0 && v[3].ez > 0) {     /* a bent face: only the half that looks this way (facing() in gte.c) */
#define SIDE(a, b, c) ((v[b].ex - v[a].ex) * (v[c].ey - v[a].ey) - (v[c].ex - v[a].ex) * (v[b].ey - v[a].ey))
            if (SIDE(0, 1, 2) <= 0 && SIDE(1, 3, 2) > 0) { glr_inner = 0; draw_triangle(&v[1], &v[2], &v[3], &p); glr_inner = -1; mid_x = mid_y = smooth_dx = smooth_dy = 0; return; }
        }
        glr_inner = verts == 4 ? 1 : -1; draw_triangle(&v[0], &v[1], &v[2], &p);
        glr_inner = 0; if (verts == 4) draw_triangle(&v[1], &v[2], &v[3], &p);
        glr_inner = -1; mid_x = mid_y = smooth_dx = smooth_dy = 0;
        return;
    }
    if (c >= 0x40 && c < 0x60) {
        vtx_t a, b;
        p.gouraud = (c & 0x10) != 0; p.semi = (c & 2) != 0;
        set_tpage(&p, gpu.tpage);
        vtx_col(&a, f[0]); vtx_xy(&a, f[1]);
        if (p.gouraud) { vtx_col(&b, f[2]); vtx_xy(&b, f[3]); }
        else { vtx_col(&b, f[0]); vtx_xy(&b, f[2]); }
        if (smooth_mid) mid_flat(gpu_src, a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y);
        draw_line(&a, &b, &p); mid_x = mid_y = smooth_dx = smooth_dy = 0;
        return;
    }
    if (c >= 0x60 && c < 0x80) {
        int k = 1, x, y, w, h, u = 0, vv = 0;
        p.textured = (c & 4) != 0; p.semi = (c & 2) != 0; p.raw = (c & 1) != 0;
        set_tpage(&p, gpu.tpage);
        x = sext11(f[k] & 0x7FF) + gpu.ofs_x; y = sext11((f[k] >> 16) & 0x7FF) + gpu.ofs_y; k++;
        if (p.textured) { u = f[k] & 255; vv = (f[k] >> 8) & 255; set_clut(&p, f[k] >> 16); k++; }
        switch ((c >> 3) & 3) {
        case 0: w = f[k] & 0x3FF; h = (f[k] >> 16) & 0x1FF; break;
        case 1: w = h = 1; break;
        case 2: w = h = 8; break;
        default: w = h = 16; break;
        }
        {
            int r = f[0] & 255, g = (f[0] >> 8) & 255, b = (f[0] >> 16) & 255;
            if (p.textured && p.raw) r = g = b = 128;
            if (smooth_mid) mid_flat(gpu_src, x, y, x + w, y + h);
            draw_rect(x, y, w, h, u, vv, r, g, b, &p); mid_x = mid_y = smooth_dx = smooth_dy = 0;
        }
        return;
    }
    switch (c) {
    case 0x02: {   /* fill: no offset, no clip, 16-pixel steps */
        int x = f[1] & 0x3F0, y = (f[1] >> 16) & 0x1FF;
        int w = ((f[2] & 0x3FF) + 15) & ~15, h = (f[2] >> 16) & 0x1FF, i, j;
        u16 col = rgb15(f[0] & 255, (f[0] >> 8) & 255, (f[0] >> 16) & 255);
        for (j = 0; j < h; j++) for (i = 0; i < w; i++) VR(x + i, y + j) = col;
        if (gpu_hd) { hd_ensure(); hd_fill(x, y, w, h, col); }
        return;
    }
    case 0x80: {
        int sx = f[1] & 0x3FF, sy = (f[1] >> 16) & 0x1FF, dx = f[2] & 0x3FF, dy = (f[2] >> 16) & 0x1FF;
        int w = ((f[3] - 1) & 0x3FF) + 1, h = (((f[3] >> 16) - 1) & 0x1FF) + 1;
        gpu_copy_vram(sx, sy, dx, dy, w, h);
        return;
    }
    case 0xA0:
        xfer_x = f[1] & 0x3FF; xfer_y = (f[1] >> 16) & 0x1FF;
        xfer_w = ((f[2] - 1) & 0x3FF) + 1; xfer_h = (((f[2] >> 16) - 1) & 0x1FF) + 1;
        xfer_i = 0; xfer_n = xfer_w * xfer_h;
        return;
    case 0xC0: return;
    case 0xE1:
        gpu.tpage = f[0] & 0x3FFF;
        gpu.rect_flip_x = (f[0] >> 12) & 1; gpu.rect_flip_y = (f[0] >> 13) & 1;
        return;
    case 0xE2:
        gpu.tw_mask_x = f[0] & 31; gpu.tw_mask_y = (f[0] >> 5) & 31;
        gpu.tw_off_x = (f[0] >> 10) & 31; gpu.tw_off_y = (f[0] >> 15) & 31;
        return;
    case 0xE3: gpu.clip_x1 = f[0] & 0x3FF; gpu.clip_y1 = (f[0] >> 10) & 0x1FF; return;
    case 0xE4: gpu.clip_x2 = f[0] & 0x3FF; gpu.clip_y2 = (f[0] >> 10) & 0x1FF; return;
    case 0xE5: gpu.ofs_x = sext11(f[0] & 0x7FF); gpu.ofs_y = sext11((f[0] >> 11) & 0x7FF); return;
    case 0xE6: gpu.mask_set = f[0] & 1; gpu.mask_check = (f[0] >> 1) & 1; return;
    default: return;
    }
}

void gpu_gp0(u32 w) {
    if (xfer_n > 0) {   /* pixels of a CPU -> VRAM transfer, two per word */
        int k;
        for (k = 0; k < 2 && xfer_n > 0; k++) {
            int px = xfer_x + xfer_i % xfer_w, py = xfer_y + xfer_i / xfer_w;
            VR(px, py) = (u16)(k ? w >> 16 : w);
            if (gpu_hd && !gpu_gl) { int i, j; u32 c = c15to32(VR(px, py)); gpu_hd_flush(); gpu_hd_dirty = 1; hd_ensure(); for (j = 0; j < HDS; j++) for (i = 0; i < HDS; i++) HV(px * HDS + i, py * HDS + j) = c; }
            xfer_i++; xfer_n--;
        }
        if (gpu_gl && xfer_n == 0) glr_upload(xfer_x, xfer_y, xfer_w, xfer_h);
        return;
    }
    if (poly_n > 0) {   /* polyline in progress */
        if ((w & 0xF000F000) == 0x50005000) {
            u32 c = poly_buf[0] >> 24; int gour = (c & 0x10) != 0, i, step = gour ? 2 : 1;
            prim_t p; memset(&p, 0, sizeof p);
            p.gouraud = gour; p.semi = (c & 2) != 0; set_tpage(&p, gpu.tpage);
            for (i = 1; i + step < poly_n; i += step) {
                vtx_t a, b;
                if (gour) { vtx_col(&a, i == 1 ? poly_buf[0] : poly_buf[i - 1]); vtx_xy(&a, poly_buf[i]); vtx_col(&b, poly_buf[i + 1]); vtx_xy(&b, poly_buf[i + 2]); }
                else { vtx_col(&a, poly_buf[0]); vtx_xy(&a, poly_buf[i]); vtx_col(&b, poly_buf[0]); vtx_xy(&b, poly_buf[i + 1]); }
                draw_line(&a, &b, &p);
            }
            poly_n = 0;
        } else if (poly_n < 255) poly_buf[poly_n++] = w;
        return;
    }
    if (fifo_n == 0) {
        fifo_want = cmd_len(w);
        if (fifo_want < 0) { poly_buf[0] = w; poly_n = 1; return; }
    }
    fifo_src[fifo_n] = gpu_src; fifo[fifo_n++] = w;
    if (fifo_n >= fifo_want) { exec(fifo); fifo_n = 0; }
}

/* ------------------------------------------------------------- VRAM blocks */
void gpu_write_vram(int x, int y, int w, int h, const u16 *src) {
    int i, j, a, b;
    if (gpu_gl) glr_flush();        /* what waits was made of the old texture */
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) {
        u16 *d = &VR(x + i, y + j);
        if (gpu.mask_check && (*d & 0x8000)) { src++; continue; }
        *d = *src++ | (gpu.mask_set ? 0x8000 : 0);
        if (gpu_hd && !gpu_gl) {
            u32 c = c15to32(*d);
            if (hdq_n) gpu_hd_flush();
            gpu_hd_dirty = 1;
            hd_ensure();
            for (b = 0; b < HDS; b++) for (a = 0; a < HDS; a++) HV((x + i) * HDS + a, (y + j) * HDS + b) = c;
        }
    }
    if (gpu_gl && gpu_hd) glr_upload(x & 1023, y & 511, w, h);
}
void gpu_read_vram(int x, int y, int w, int h, u16 *dst) {
    int i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) *dst++ = VR(x + i, y + j);
}
void gpu_copy_vram(int sx, int sy, int dx, int dy, int w, int h) {
    u16 *tmp = (u16 *)malloc((size_t)w * h * 2);
    int hd = gpu_hd;
    gpu_read_vram(sx, sy, w, h, tmp);
    gpu_hd = 0;                     /* the 3x copy is copied as it is, not remade */
    gpu_write_vram(dx, dy, w, h, tmp);
    gpu_hd = hd;
    free(tmp);
    if (gpu_gl) { glr_copy(sx & 1023, sy & 511, dx & 1023, dy & 511, w, h); return; }
    if (gpu_hd) {
        int X, Y;
        u32 *t2 = (u32 *)malloc((size_t)w * h * HDS * HDS * 4);
        hd_ensure();
        gpu_hd_flush();
        for (Y = 0; Y < h * HDS; Y++) for (X = 0; X < w * HDS; X++) t2[(size_t)Y * w * HDS + X] = HV(sx * HDS + X, sy * HDS + Y);
        for (Y = 0; Y < h * HDS; Y++) for (X = 0; X < w * HDS; X++) HV(dx * HDS + X, dy * HDS + Y) = t2[(size_t)Y * w * HDS + X];
        free(t2);
        gpu_hd_dirty = 1;
    }
}
void gpu_fill_vram(int x, int y, int w, int h, u16 c) {
    int i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) VR(x + i, y + j) = c;
    if (gpu_hd) { hd_ensure(); hd_fill(x, y, w, h, c); }
}

/* the displayed area of the 3x VRAM, in place: rows of *pitch bytes */
const u32 *gpu_hd_display(int *w, int *h, int *pitch) {
    gpu_hd_flush();
    int x = gpu.disp_x * HDS, y = gpu.disp_y * HDS;
    if (!hdv || gpu.disp_rgb24 || !gpu.disp_on) return 0;
    *w = gpu.disp_w * HDS; *h = gpu.disp_h * HDS;
    if (x + *w > HDW) *w = HDW - x;
    if (y + *h > HDH) *h = HDH - y;
    *pitch = HDW * 4;
    return hdv + (size_t)y * HDW + x;
}

/* the displayed area of the 3x VRAM (15-bit display modes only) */
int gpu_render_display_hd(u32 *out, int maxw, int maxh, int *ow, int *oh) {
    int w = gpu.disp_w * HDS, h = gpu.disp_h * HDS, X, Y;
    if ((!hdv && !gpu_gl) || gpu.disp_rgb24) return 0;
    if (gpu_gl) glr_display_size(&w, &h);
    if (w > maxw) w = maxw;
    if (h > maxh) h = maxh;
    *ow = w; *oh = h;
    if (!gpu.disp_on) { memset(out, 0, (size_t)w * h * 4); return 1; }
    if (gpu_gl) return glr_read(out, w, h);
    for (Y = 0; Y < h; Y++) {
        u32 *o = out + (size_t)Y * w;
        const u32 *s = &hdv[(size_t)((gpu.disp_y * HDS + Y) % HDH) * HDW + gpu.disp_x * HDS];
        for (X = 0; X < w; X++) o[X] = s[X] & 0xFFFFFF;
    }
    return 1;
}

/* --------------------------------------------------------------- display */
/* the displayed area as 32-bit pixels (0x00RRGGBB) */
int gpu_render_display(u32 *out, int maxw, int maxh, int *ow, int *oh) {
    int w = gpu.disp_w, h = gpu.disp_h, x, y;
    if (w > maxw) w = maxw;
    if (h > maxh) h = maxh;
    *ow = w; *oh = h;
    if (!gpu.disp_on) { memset(out, 0, (size_t)w * h * 4); return 0; }
    for (y = 0; y < h; y++) {
        u32 *o = out + (size_t)y * w;
        int vy = (gpu.disp_y + y) & 511;
        if (gpu.disp_rgb24) {
            const u8 *row = (const u8 *)&vram[vy << 10];
            int bx = gpu.disp_x * 2;
            for (x = 0; x < w; x++) {
                int b = (bx + x * 3) & 2047;
                o[x] = ((u32)row[b] << 16) | ((u32)row[(b + 1) & 2047] << 8) | row[(b + 2) & 2047];
            }
        } else {
            for (x = 0; x < w; x++) {
                u16 c = VR(gpu.disp_x + x, vy);
                u32 r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
                o[x] = (r | (r >> 5)) << 16 | (g | (g >> 5)) << 8 | (b | (b >> 5));
            }
        }
    }
    return 1;
}
