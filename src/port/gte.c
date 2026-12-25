/* The geometry coprocessor (COP2), instruction for instruction: registers,
 * saturation flags and the unsigned-Newton-Raphson divide of RTPS/RTPT. */
#include <math.h>
#include <stdlib.h>
#include "port.h"

static s32 D[32];   /* data registers */
static s32 C[32];   /* control registers */

#define VX(n) ((s16)(D[(n) * 2] & 0xFFFF))
#define VY(n) ((s16)(D[(n) * 2] >> 16))
#define VZ(n) ((s16)(D[(n) * 2 + 1] & 0xFFFF))
#define IR0 D[8]
#define IR1 D[9]
#define IR2 D[10]
#define IR3 D[11]
#define MAC0 D[24]
#define MAC1 D[25]
#define MAC2 D[26]
#define MAC3 D[27]
#define FLAG C[31]

static inline s16 M(int m, int i, int j) {  /* matrix element (m: 0 rot, 1 light, 2 color) */
    int idx = m * 8 + (i * 3 + j) / 2;
    return (s16)(((i * 3 + j) & 1) ? (C[idx] >> 16) : (C[idx] & 0xFFFF));
}
static inline s32 TR(int m, int i) { return C[m * 8 + 5 + i]; }  /* TR, BK, FC */

static int lzcr(s32 v) {
    u32 x = (u32)(v < 0 ? ~v : v);
    int n = 0;
    if (!x) return 32;
    while (!(x & 0x80000000u)) { x <<= 1; n++; }
    return n;
}

static s64 chk44(int i, s64 v) {   /* MAC1..3 overflow flags (44-bit) */
    if (v > 0x7FFFFFFFFFFLL) FLAG |= 1 << (30 - i);
    else if (v < -0x80000000000LL) FLAG |= 1 << (27 - i);
    return (v << 20) >> 20;
}
static s32 setmac(int i, s64 v, int sf) {
    chk44(i, v);
    v >>= sf ? 12 : 0;
    D[24 + i] = (s32)v;
    return (s32)v;
}
static s32 setmac0(s64 v) {
    if (v > 0x7FFFFFFFLL) FLAG |= 1 << 16;
    else if (v < -0x80000000LL) FLAG |= 1 << 15;
    MAC0 = (s32)v;
    return (s32)v;
}
static s32 setir(int i, s32 v, int lm) {
    s32 lo = lm ? 0 : -0x8000;
    if (v > 0x7FFF) { v = 0x7FFF; FLAG |= 1 << (25 - i); }
    else if (v < lo) { v = lo; FLAG |= 1 << (25 - i); }
    D[8 + i] = v;
    return v;
}
static void setir0(s32 v) {
    if (v > 0x1000) { v = 0x1000; FLAG |= 1 << 12; }
    else if (v < 0) { v = 0; FLAG |= 1 << 12; }
    IR0 = v;
}
static void push_sz(s32 v) {
    if (v > 0xFFFF) { v = 0xFFFF; FLAG |= 1 << 18; }
    else if (v < 0) { v = 0; FLAG |= 1 << 18; }
    D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = v;
}
/* what the console rounds away: each projected corner's exact place on the
 * screen and its distance, kept beside the packet word it was stored to */
static float FX[3], FY[3], FZ[3];
xy_shadow_t xy_shadow[0x100000];
static void push_exact(float x, float y, float z) {
    FX[0] = FX[1]; FX[1] = FX[2]; FX[2] = x;
    FY[0] = FY[1]; FY[1] = FY[2]; FY[2] = y;
    FZ[0] = FZ[1]; FZ[1] = FZ[2]; FZ[2] = z;
}
void gte_store_xy(u32 a, int n) {
    u32 v = gte_read(n);
    int k = n >= 14 ? 2 : n - 12;
    WR32(a, v);
    if ((a & 0x1FFFFFFF) < 0x800000) {
        xy_shadow_t *s = &xy_shadow[(a & 0x3FFFFF) >> 2];
        s->xy = v; s->x = FX[k]; s->y = FY[k]; s->z = FZ[k]; s->area = gte_model;
    }
}
/* the current rotation, translation and projection: screen = of + h * (R v + t).xy / (R v + t).z */
void gte_camera(gte_camera_t *c) {
    int i, j;
    for (i = 0; i < 3; i++) { for (j = 0; j < 3; j++) c->r[i][j] = M(0, i, j) / 4096.0f; c->t[i] = (float)TR(0, i); }
    c->h = (float)((u32)C[26] & 0xFFFF); c->ofx = C[24] / 65536.0f; c->ofy = C[25] / 65536.0f;
}
void gte_move(int x, int y, int z) { C[5] += x; C[6] += y; C[7] += z; }        /* everything drawn from now on stands somewhere else */
static void push_sxy(s32 x, s32 y) {
    if (x > 0x3FF) { x = 0x3FF; FLAG |= 1 << 14; } else if (x < -0x400) { x = -0x400; FLAG |= 1 << 14; }
    if (y > 0x3FF) { y = 0x3FF; FLAG |= 1 << 13; } else if (y < -0x400) { y = -0x400; FLAG |= 1 << 13; }
    D[12] = D[13]; D[13] = D[14]; D[14] = (x & 0xFFFF) | (y << 16);
}
static int col(int i, s32 v) {
    if (v > 255) { FLAG |= 1 << (21 - i); return 255; }
    if (v < 0) { FLAG |= 1 << (21 - i); return 0; }
    return v;
}
static void push_rgb(void) {
    u32 code = (u32)D[6] >> 24;
    D[20] = D[21]; D[21] = D[22];
    D[22] = col(0, MAC1 >> 4) | (col(1, MAC2 >> 4) << 8) | (col(2, MAC3 >> 4) << 16) | (code << 24);
}

static const u8 unr_table[257] = {
    0xFF,0xFD,0xFB,0xF9,0xF7,0xF5,0xF3,0xF1,0xEF,0xEE,0xEC,0xEA,0xE8,0xE6,0xE4,0xE3,
    0xE1,0xDF,0xDD,0xDC,0xDA,0xD8,0xD6,0xD5,0xD3,0xD1,0xD0,0xCE,0xCD,0xCB,0xC9,0xC8,
    0xC6,0xC5,0xC3,0xC1,0xC0,0xBE,0xBD,0xBB,0xBA,0xB8,0xB7,0xB5,0xB4,0xB2,0xB1,0xB0,
    0xAE,0xAD,0xAB,0xAA,0xA9,0xA7,0xA6,0xA4,0xA3,0xA2,0xA0,0x9F,0x9E,0x9C,0x9B,0x9A,
    0x99,0x97,0x96,0x95,0x94,0x92,0x91,0x90,0x8F,0x8D,0x8C,0x8B,0x8A,0x89,0x87,0x86,
    0x85,0x84,0x83,0x82,0x81,0x7F,0x7E,0x7D,0x7C,0x7B,0x7A,0x79,0x78,0x77,0x75,0x74,
    0x73,0x72,0x71,0x70,0x6F,0x6E,0x6D,0x6C,0x6B,0x6A,0x69,0x68,0x67,0x66,0x65,0x64,
    0x63,0x62,0x61,0x60,0x5F,0x5E,0x5D,0x5D,0x5C,0x5B,0x5A,0x59,0x58,0x57,0x56,0x55,
    0x54,0x53,0x53,0x52,0x51,0x50,0x4F,0x4E,0x4D,0x4D,0x4C,0x4B,0x4A,0x49,0x48,0x48,
    0x47,0x46,0x45,0x44,0x43,0x43,0x42,0x41,0x40,0x3F,0x3F,0x3E,0x3D,0x3C,0x3C,0x3B,
    0x3A,0x39,0x39,0x38,0x37,0x36,0x36,0x35,0x34,0x33,0x33,0x32,0x31,0x31,0x30,0x2F,
    0x2E,0x2E,0x2D,0x2C,0x2C,0x2B,0x2A,0x2A,0x29,0x28,0x28,0x27,0x26,0x26,0x25,0x24,
    0x24,0x23,0x22,0x22,0x21,0x20,0x20,0x1F,0x1E,0x1E,0x1D,0x1D,0x1C,0x1B,0x1B,0x1A,
    0x19,0x19,0x18,0x18,0x17,0x16,0x16,0x15,0x15,0x14,0x14,0x13,0x12,0x12,0x11,0x11,
    0x10,0x0F,0x0F,0x0E,0x0E,0x0D,0x0D,0x0C,0x0C,0x0B,0x0A,0x0A,0x09,0x09,0x08,0x08,
    0x07,0x07,0x06,0x06,0x05,0x05,0x04,0x04,0x03,0x03,0x02,0x02,0x01,0x01,0x00,0x00,
    0x00
};

static u32 gte_divide(u32 h, u32 sz3) {
    if (h < sz3 * 2) {
        int z = 0; u32 n, d, u; u32 t = sz3 & 0xFFFF;
        while (z < 16 && !(t & 0x8000)) { t <<= 1; z++; }
        n = h << z; d = (sz3 << z) & 0xFFFF;
        u = unr_table[(d - 0x7FC0) >> 7] + 0x101;
        d = (0x2000080 - d * u) >> 8;
        d = (0x0000080 + d * u) >> 8;
        n = (u32)(((u64)n * d + 0x8000) >> 16);
        return n > 0x1FFFF ? 0x1FFFF : n;
    }
    FLAG |= 1 << 17;
    return 0x1FFFF;
}

extern int ship_now; int ship_corner(int x, int y, int z, float d[3]);       /* ship.c */
static void rtp(int v, int sf, int lm, int last) {
    s64 x = (s64)TR(0, 0) * 0x1000 + M(0, 0, 0) * VX(v) + M(0, 0, 1) * VY(v) + M(0, 0, 2) * VZ(v);
    s64 y = (s64)TR(0, 1) * 0x1000 + M(0, 1, 0) * VX(v) + M(0, 1, 1) * VY(v) + M(0, 1, 2) * VZ(v);
    s64 z = (s64)TR(0, 2) * 0x1000 + M(0, 2, 0) * VX(v) + M(0, 2, 1) * VY(v) + M(0, 2, 2) * VZ(v);
    s32 mx, my, mz;
    u32 div; s64 sx, sy, dq; float d[3];
    if (ship_now && ship_corner(VX(v), VY(v), VZ(v), d)) { x += (s64)(M(0, 0, 0) * d[0] + M(0, 0, 1) * d[1] + M(0, 0, 2) * d[2]); y += (s64)(M(0, 1, 0) * d[0] + M(0, 1, 1) * d[1] + M(0, 1, 2) * d[2]); z += (s64)(M(0, 2, 0) * d[0] + M(0, 2, 1) * d[1] + M(0, 2, 2) * d[2]); }
    mx = setmac(1, x, sf); my = setmac(2, y, sf); mz = setmac(3, z, sf);
    setir(1, mx, lm); setir(2, my, lm);
    /* IR3 saturation flag uses the unshifted value when sf=0 */
    {
        s32 v3 = mz;
        s32 lo = lm ? 0 : -0x8000;
        s32 zz = (s32)(z >> 12);
        if (zz > 0x7FFF || zz < -0x8000) FLAG |= 1 << 22;
        IR3 = v3 > 0x7FFF ? 0x7FFF : v3 < lo ? lo : v3;
    }
    push_sz((s32)(z >> 12));
    div = gte_divide((u32)C[26] & 0xFFFF, (u32)D[19]);
    sx = (s64)div * IR1 + C[24];
    sy = (s64)div * IR2 + C[25];
    setmac0(sx); setmac0(sy);
    {
        s32 px = (s32)(sx >> 16), py = (s32)(sy >> 16);
        float h = (float)((u32)C[26] & 0xFFFF), fz = (float)z / 4096.0f;
        if (px > 0x3FF || px < -0x400 || py > 0x3FF || py < -0x400 || fz * 2 <= h || !sf) push_exact(0, 0, 0);     /* out of range: no exact place */
        else push_exact(C[24] / 65536.0f + (float)x / 4096.0f * h / fz, C[25] / 65536.0f + (float)y / 4096.0f * h / fz, fz);
    }
    push_sxy((s32)(sx >> 16), (s32)(sy >> 16));
    if (last) {
        dq = (s64)(s16)C[27] * div + C[28];
        setmac0(dq);
        setir0((s32)(dq >> 12));
    }
}

static void ncds_core(int v, int sf, int lm, int mode) {  /* mode: 0 NCS, 1 NCCS, 2 NCDS */
    s64 l1 = (s64)M(1, 0, 0) * VX(v) + (s64)M(1, 0, 1) * VY(v) + (s64)M(1, 0, 2) * VZ(v);
    s64 l2 = (s64)M(1, 1, 0) * VX(v) + (s64)M(1, 1, 1) * VY(v) + (s64)M(1, 1, 2) * VZ(v);
    s64 l3 = (s64)M(1, 2, 0) * VX(v) + (s64)M(1, 2, 1) * VY(v) + (s64)M(1, 2, 2) * VZ(v);
    s64 c1, c2, c3;
    setir(1, setmac(1, l1, sf), lm); setir(2, setmac(2, l2, sf), lm); setir(3, setmac(3, l3, sf), lm);
    c1 = (s64)TR(1, 0) * 0x1000 + (s64)M(2, 0, 0) * IR1 + (s64)M(2, 0, 1) * IR2 + (s64)M(2, 0, 2) * IR3;
    c2 = (s64)TR(1, 1) * 0x1000 + (s64)M(2, 1, 0) * IR1 + (s64)M(2, 1, 1) * IR2 + (s64)M(2, 1, 2) * IR3;
    c3 = (s64)TR(1, 2) * 0x1000 + (s64)M(2, 2, 0) * IR1 + (s64)M(2, 2, 1) * IR2 + (s64)M(2, 2, 2) * IR3;
    setir(1, setmac(1, c1, sf), lm); setir(2, setmac(2, c2, sf), lm); setir(3, setmac(3, c3, sf), lm);
    if (mode >= 1) {
        s32 r = D[6] & 255, g = (D[6] >> 8) & 255, b = (D[6] >> 16) & 255;
        s64 m1 = (s64)(r * IR1) << 4, m2 = (s64)(g * IR2) << 4, m3 = (s64)(b * IR3) << 4;
        if (mode == 2) {
            s32 i1 = setir(1, setmac(1, ((s64)TR(2, 0) << 12) - m1, sf), 0);
            s32 i2 = setir(2, setmac(2, ((s64)TR(2, 1) << 12) - m2, sf), 0);
            s32 i3 = setir(3, setmac(3, ((s64)TR(2, 2) << 12) - m3, sf), 0);
            m1 += (s64)IR0 * i1; m2 += (s64)IR0 * i2; m3 += (s64)IR0 * i3;
        }
        setir(1, setmac(1, m1, sf), lm); setir(2, setmac(2, m2, sf), lm); setir(3, setmac(3, m3, sf), lm);
    }
    push_rgb();
}

/* Which way does a face look? The console asks its rounded corners, and a thin one, the edge of a sign
 * or of a board, may come out as nothing or turned round: the game leaves it out. There that is less
 * than a dot, in a sharp picture it is a hole one looks through. The exact corners know better. */
int gte_model;
static int bent_on(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_BENT") == 0; return on; }      /* tests: as it was */
/* exact place of a corner that has not been projected yet */
static int exact(s32 xy, s32 z_, float *px, float *py) {
    float x = (s16)(xy & 0xFFFF), y = (float)(xy >> 16), z = (s16)(z_ & 0xFFFF), h = (float)((u32)C[26] & 0xFFFF), q[3], d[3]; int i;
    if (ship_now && ship_corner((int)x, (int)y, (int)z, d)) { x += d[0]; y += d[1]; z += d[2]; }
    for (i = 0; i < 3; i++) q[i] = TR(0, i) + (M(0, i, 0) * x + M(0, i, 1) * y + M(0, i, 2) * z) / 4096.0f;
    if (q[2] * 2 <= h) return 0;
    *px = C[24] / 65536.0f + q[0] * h / q[2]; *py = C[25] / 65536.0f + q[1] * h / q[2]; return 1;
}
static void facing(s32 x0, s32 y0, s32 x1, s32 y1, s32 x2, s32 y2) {
    static int off = -1; float a;
    if (off < 0) off = getenv("HMBTN_THIN") && atoi(getenv("HMBTN_THIN")) == 0;        /* tests: as the console does it */
    if (!gpu_gl || off || FZ[0] <= 0 || FZ[1] <= 0 || FZ[2] <= 0) return;
    if (fabsf(FX[0] - x0) > 2 || fabsf(FX[1] - x1) > 2 || fabsf(FX[2] - x2) > 2 || fabsf(FY[0] - y0) > 2 || fabsf(FY[1] - y1) > 2 || fabsf(FY[2] - y2) > 2) return;      /* not these corners */
    a = (FX[1] - FX[0]) * (FY[2] - FY[0]) - (FX[2] - FX[0]) * (FY[1] - FY[0]);
    if (a > 0.002f && MAC0 <= 0) MAC0 = 1;
    else if (a < -0.002f && MAC0 >= 0) MAC0 = -1;
    /* A bent face of four corners: the game asks the first three and leaves all of it out, though its other half may be
     * in plain sight; it came and went while he walked. (There S2 is past the face, its last word the fourth corner.) */
    if (MAC0 <= 0 && gte_model && bent_on() && (S3 >> 27 & 1)) {
        u32 v = RD16(S2 - 2), p = S5 + v * 8u; float x, y;
        if (v == RD16(S2 - 4) || v == RD16(S2 - 6) || v == RD16(S2 - 8)) return;       /* only three corners, one of them named twice: there is no other half */
        if (exact((s32)RD32(p), (s32)RD32(p + 4), &x, &y) && (x - FX[1]) * (FY[2] - FY[1]) - (FX[2] - FX[1]) * (y - FY[1]) > 0.002f) MAC0 = 1;
    }
}

void gte_op(u32 cmd) {
    int sf = (cmd >> 19) & 1, lm = (cmd >> 10) & 1;
    FLAG = 0;
    switch (cmd & 0x3F) {
    case 0x01: rtp(0, sf, lm, 1); break;                       /* RTPS */
    case 0x30: rtp(0, sf, lm, 0); rtp(1, sf, lm, 0); rtp(2, sf, lm, 1); break;  /* RTPT */
    case 0x06: {                                                /* NCLIP */
        s32 x0 = (s16)D[12], y0 = D[12] >> 16, x1 = (s16)D[13], y1 = D[13] >> 16, x2 = (s16)D[14], y2 = D[14] >> 16;
        setmac0((s64)x0 * y1 + (s64)x1 * y2 + (s64)x2 * y0 - (s64)x0 * y2 - (s64)x1 * y0 - (s64)x2 * y1);
        facing(x0, y0, x1, y1, x2, y2);
        break;
    }
    case 0x0C: {                                                /* OP */
        s32 d1 = M(0, 0, 0), d2 = M(0, 1, 1), d3 = M(0, 2, 2);
        s64 i1 = IR1, i2 = IR2, i3 = IR3;
        setir(1, setmac(1, i3 * d2 - i2 * d3, sf), lm);
        setir(2, setmac(2, i1 * d3 - i3 * d1, sf), lm);
        setir(3, setmac(3, i2 * d1 - i1 * d2, sf), lm);
        break;
    }
    case 0x10: case 0x2A: {                                     /* DPCS, DPCT */
        int n = (cmd & 0x3F) == 0x2A ? 3 : 1, k;
        for (k = 0; k < n; k++) {
            u32 c = (cmd & 0x3F) == 0x2A ? (u32)D[20] : (u32)D[6];
            s64 r = (s64)(c & 255) << 16, g = (s64)((c >> 8) & 255) << 16, b = (s64)((c >> 16) & 255) << 16;
            s32 i1 = setir(1, setmac(1, ((s64)TR(2, 0) << 12) - r, sf), 0);
            s32 i2 = setir(2, setmac(2, ((s64)TR(2, 1) << 12) - g, sf), 0);
            s32 i3 = setir(3, setmac(3, ((s64)TR(2, 2) << 12) - b, sf), 0);
            setir(1, setmac(1, r + (s64)IR0 * i1, sf), lm);
            setir(2, setmac(2, g + (s64)IR0 * i2, sf), lm);
            setir(3, setmac(3, b + (s64)IR0 * i3, sf), lm);
            push_rgb();
        }
        break;
    }
    case 0x11: {                                                /* INTPL */
        s64 r = (s64)IR1 << 12, g = (s64)IR2 << 12, b = (s64)IR3 << 12;
        s32 i1 = setir(1, setmac(1, ((s64)TR(2, 0) << 12) - r, sf), 0);
        s32 i2 = setir(2, setmac(2, ((s64)TR(2, 1) << 12) - g, sf), 0);
        s32 i3 = setir(3, setmac(3, ((s64)TR(2, 2) << 12) - b, sf), 0);
        setir(1, setmac(1, r + (s64)IR0 * i1, sf), lm);
        setir(2, setmac(2, g + (s64)IR0 * i2, sf), lm);
        setir(3, setmac(3, b + (s64)IR0 * i3, sf), lm);
        push_rgb();
        break;
    }
    case 0x12: {                                                /* MVMVA */
        int mx = (cmd >> 17) & 3, vx = (cmd >> 15) & 3, tx = (cmd >> 13) & 3, i;
        s32 v[3]; s64 t[3];
        if (vx < 3) { v[0] = VX(vx); v[1] = VY(vx); v[2] = VZ(vx); }
        else { v[0] = IR1; v[1] = IR2; v[2] = IR3; }
        for (i = 0; i < 3; i++) t[i] = tx < 3 ? (s64)TR(tx, i) << 12 : 0;
        for (i = 0; i < 3; i++) {
            s64 a;
            if (mx == 3) a = t[i];   /* garbage matrix: approximate */
            else a = t[i] + (s64)M(mx, i, 0) * v[0] + (s64)M(mx, i, 1) * v[1] + (s64)M(mx, i, 2) * v[2];
            setir(1 + i, setmac(1 + i, a, sf), lm);
        }
        break;
    }
    case 0x13: ncds_core(0, sf, lm, 2); break;                 /* NCDS */
    case 0x16: ncds_core(0, sf, lm, 2); ncds_core(1, sf, lm, 2); ncds_core(2, sf, lm, 2); break;
    case 0x1B: ncds_core(0, sf, lm, 1); break;                 /* NCCS */
    case 0x3F: ncds_core(0, sf, lm, 1); ncds_core(1, sf, lm, 1); ncds_core(2, sf, lm, 1); break;
    case 0x1E: ncds_core(0, sf, lm, 0); break;                 /* NCS */
    case 0x20: ncds_core(0, sf, lm, 0); ncds_core(1, sf, lm, 0); ncds_core(2, sf, lm, 0); break;
    case 0x14: case 0x1C: {                                     /* CDP, CC */
        s64 c1 = (s64)TR(1, 0) * 0x1000 + (s64)M(2, 0, 0) * IR1 + (s64)M(2, 0, 1) * IR2 + (s64)M(2, 0, 2) * IR3;
        s64 c2 = (s64)TR(1, 1) * 0x1000 + (s64)M(2, 1, 0) * IR1 + (s64)M(2, 1, 1) * IR2 + (s64)M(2, 1, 2) * IR3;
        s64 c3 = (s64)TR(1, 2) * 0x1000 + (s64)M(2, 2, 0) * IR1 + (s64)M(2, 2, 1) * IR2 + (s64)M(2, 2, 2) * IR3;
        s32 r = D[6] & 255, g = (D[6] >> 8) & 255, b = (D[6] >> 16) & 255;
        s64 m1, m2, m3;
        setir(1, setmac(1, c1, sf), lm); setir(2, setmac(2, c2, sf), lm); setir(3, setmac(3, c3, sf), lm);
        m1 = (s64)(r * IR1) << 4; m2 = (s64)(g * IR2) << 4; m3 = (s64)(b * IR3) << 4;
        if ((cmd & 0x3F) == 0x14) {
            s32 i1 = setir(1, setmac(1, ((s64)TR(2, 0) << 12) - m1, sf), 0);
            s32 i2 = setir(2, setmac(2, ((s64)TR(2, 1) << 12) - m2, sf), 0);
            s32 i3 = setir(3, setmac(3, ((s64)TR(2, 2) << 12) - m3, sf), 0);
            m1 += (s64)IR0 * i1; m2 += (s64)IR0 * i2; m3 += (s64)IR0 * i3;
        }
        setir(1, setmac(1, m1, sf), lm); setir(2, setmac(2, m2, sf), lm); setir(3, setmac(3, m3, sf), lm);
        push_rgb();
        break;
    }
    case 0x28:                                                  /* SQR */
        setir(1, setmac(1, (s64)IR1 * IR1, sf), lm);
        setir(2, setmac(2, (s64)IR2 * IR2, sf), lm);
        setir(3, setmac(3, (s64)IR3 * IR3, sf), lm);
        break;
    case 0x29: {                                                /* DCPL */
        s32 r = D[6] & 255, g = (D[6] >> 8) & 255, b = (D[6] >> 16) & 255;
        s64 m1 = (s64)(r * IR1) << 4, m2 = (s64)(g * IR2) << 4, m3 = (s64)(b * IR3) << 4;
        s32 i1 = setir(1, setmac(1, ((s64)TR(2, 0) << 12) - m1, sf), 0);
        s32 i2 = setir(2, setmac(2, ((s64)TR(2, 1) << 12) - m2, sf), 0);
        s32 i3 = setir(3, setmac(3, ((s64)TR(2, 2) << 12) - m3, sf), 0);
        setir(1, setmac(1, m1 + (s64)IR0 * i1, sf), lm);
        setir(2, setmac(2, m2 + (s64)IR0 * i2, sf), lm);
        setir(3, setmac(3, m3 + (s64)IR0 * i3, sf), lm);
        push_rgb();
        break;
    }
    case 0x2D: {                                                /* AVSZ3 */
        s64 v = (s64)(s16)C[29] * (D[17] + D[18] + D[19]);
        s32 o;
        setmac0(v); o = (s32)(v >> 12);
        if (o > 0xFFFF) { o = 0xFFFF; FLAG |= 1 << 18; } else if (o < 0) { o = 0; FLAG |= 1 << 18; }
        D[7] = o;
        break;
    }
    case 0x2E: {                                                /* AVSZ4 */
        s64 v = (s64)(s16)C[30] * (D[16] + D[17] + D[18] + D[19]);
        s32 o;
        setmac0(v); o = (s32)(v >> 12);
        if (o > 0xFFFF) { o = 0xFFFF; FLAG |= 1 << 18; } else if (o < 0) { o = 0; FLAG |= 1 << 18; }
        D[7] = o;
        break;
    }
    case 0x3D: case 0x3E: {                                     /* GPF, GPL */
        s64 b1 = 0, b2 = 0, b3 = 0;
        if ((cmd & 0x3F) == 0x3E) { b1 = (s64)MAC1 << (sf ? 12 : 0); b2 = (s64)MAC2 << (sf ? 12 : 0); b3 = (s64)MAC3 << (sf ? 12 : 0); }
        setir(1, setmac(1, b1 + (s64)IR0 * IR1, sf), lm);
        setir(2, setmac(2, b2 + (s64)IR0 * IR2, sf), lm);
        setir(3, setmac(3, b3 + (s64)IR0 * IR3, sf), lm);
        push_rgb();
        break;
    }
    default:
        rt_log("gte: unknown command %07x\n", cmd);
        break;
    }
    if (FLAG & 0x7F87E000) FLAG |= 0x80000000;
}

u32 gte_read(int r) {
    if (r >= 32) {
        r -= 32;
        /* short-valued control registers read sign-extended */
        if (r == 4 || r == 12 || r == 20 || r == 26 || r == 27 || r == 29 || r == 30) return (u32)(s32)(s16)C[r];
        return (u32)C[r];
    }
    switch (r) {
    case 1: case 3: case 5: case 8: case 9: case 10: case 11: return (u32)(s32)(s16)D[r];
    case 7: case 16: case 17: case 18: case 19: return (u32)D[r] & 0xFFFF;
    case 15: return (u32)D[14];
    case 28: case 29: {
        int r5 = IR1 >> 7, g5 = IR2 >> 7, b5 = IR3 >> 7;
        r5 = r5 < 0 ? 0 : r5 > 31 ? 31 : r5;
        g5 = g5 < 0 ? 0 : g5 > 31 ? 31 : g5;
        b5 = b5 < 0 ? 0 : b5 > 31 ? 31 : b5;
        return (u32)(r5 | (g5 << 5) | (b5 << 10));
    }
    default: return (u32)D[r];
    }
}

void gte_write(int r, u32 v) {
    if (r >= 32) {
        r -= 32;
        if (r == 31) { C[31] = v & 0x7FFFF000; if (C[31] & 0x7F87E000) C[31] |= 0x80000000; }
        else C[r] = (s32)v;
        return;
    }
    switch (r) {
    case 1: case 3: case 5: case 8: case 9: case 10: case 11: D[r] = (s16)v; break;    /* 16-bit registers */
    case 7: case 16: case 17: case 18: case 19: D[r] = v & 0xFFFF; break;
    case 15: D[12] = D[13]; D[13] = D[14]; D[14] = (s32)v; break;   /* SXYP pushes */
    case 28:
        D[28] = v & 0x7FFF;
        IR1 = (v & 31) << 7; IR2 = ((v >> 5) & 31) << 7; IR3 = ((v >> 10) & 31) << 7;
        break;
    case 29: break;
    case 30: D[30] = (s32)v; D[31] = lzcr((s32)v); break;
    case 31: break;
    default: D[r] = (s32)v; break;
    }
}
