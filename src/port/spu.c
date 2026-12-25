/* The sound chip: 512 KB of sound RAM, 24 ADPCM voices with their ADSR
 * envelopes, the reverb, and the CD input (XA ADPCM from the drive), mixed at
 * 44.1 kHz. A vertical blank's worth is mixed after each blank's sequencer
 * tick, so notes start on time; platform.c plays it. libspu's calls set the
 * voices. */
#include <stdlib.h>
#include <math.h>
#include "port.h"
#include "amount.h"

u8 spu_ram[512 * 1024];

static const int f0[5] = { 0, 60, 115, 98, 122 };
static const int f1[5] = { 0, 0, -52, -55, -60 };

enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

typedef struct {
    u16 voll, volr, pitch, adsr1, adsr2;
    u32 start, repeat;
    /* playing */
    int on;
    u32 addr;           /* current block */
    s16 buf[28];
    int prev1, prev2;
    u32 pos;            /* 12-bit fraction within the block's 28 samples */
    int idx;            /* sample index in buf */
    s16 last, cur;
    int env, phase, env_wait;
    int reverb, noise;  /* sent to the reverb; noise instead of the sample */
    int keyed;          /* on since the last key off, as libspu counts it */
} voice_t;

static voice_t vc[24];
static s16 mvol_l = 0x3FFF, mvol_r = 0x3FFF, cdvol_l = 0x3FFF, cdvol_r = 0x3FFF;
static int cd_mix = 1;
static u32 xfer_addr;

/* --------------------------------------------------------------- XA input */
#define XA_RING 65536
static s16 xa_ring[XA_RING * 2];
static volatile u32 xa_w, xa_r;
static int xa_prev[2][2];
static double xa_frac;
static s16 xa_last[2];

void xa_reset(void) {
    xa_w = xa_r = 0; memset(xa_prev, 0, sizeof xa_prev); xa_frac = 0;
}

static void xa_out(int l, int r, double step) {
    /* resample to 44.1 kHz by linear interpolation from the previous sample */
    while (xa_frac < 1.0) {
        double t = xa_frac;
        u32 w = xa_w;
        if (((w + 1) & (XA_RING - 1)) == (xa_r & (XA_RING - 1))) return;   /* full */
        xa_ring[(w & (XA_RING - 1)) * 2] = (s16)(xa_last[0] + (l - xa_last[0]) * t);
        xa_ring[(w & (XA_RING - 1)) * 2 + 1] = (s16)(xa_last[1] + (r - xa_last[1]) * t);
        xa_w = w + 1;
        xa_frac += step;
    }
    xa_frac -= 1.0;
    xa_last[0] = (s16)l; xa_last[1] = (s16)r;
}

void xa_push(const u8 *s) {
    u8 coding = s[19];
    int stereo = coding & 1, rate = (coding & 4) ? 18900 : 37800, bits8 = (coding >> 4) & 1;
    double step = rate / 44100.0;
    int g, blk, i;
    s16 out[2][28 * 8];
    if (bits8) return;   /* 8-bit XA is not used by the game */
    for (g = 0; g < 18; g++) {
        const u8 *grp = s + 24 + g * 128;
        int nl = 0, nr = 0;
        for (blk = 0; blk < 8; blk++) {
            int ch = stereo ? (blk & 1) : 0;
            int param = grp[4 + blk], shift = param & 15, filt = (param >> 4) & 3;
            s16 *o = stereo ? out[ch] + (ch ? nr : nl) : out[0] + nl;
            if (shift > 12) shift = 9;
            for (i = 0; i < 28; i++) {
                int nib = (grp[16 + blk / 2 + i * 4] >> ((blk & 1) * 4)) & 15;
                int smp = ((s16)(nib << 12)) >> shift;
                smp += (xa_prev[ch][0] * f0[filt] + xa_prev[ch][1] * f1[filt] + 32) >> 6;
                if (smp > 32767) smp = 32767;
                if (smp < -32768) smp = -32768;
                xa_prev[ch][1] = xa_prev[ch][0]; xa_prev[ch][0] = smp;
                o[i] = (s16)smp;
            }
            if (stereo) { if (ch) nr += 28; else nl += 28; } else nl += 28;
        }
        if (stereo) for (i = 0; i < nl; i++) xa_out(out[0][i], out[1][i], step);
        else for (i = 0; i < nl; i++) xa_out(out[0][i], out[0][i], step);
    }
}

/* ---------------------------------------------------------------- voices */
static void decode_block(voice_t *v) {
    const u8 *b = spu_ram + (v->addr & 0x7FFF0);
    int shift = b[0] & 15, filt = (b[0] >> 4) & 7, i;
    if (filt > 4) filt = 4;
    if (shift > 12) shift = 9;
    for (i = 0; i < 28; i++) {
        int nib = (b[2 + i / 2] >> ((i & 1) * 4)) & 15;
        int s = ((s16)(nib << 12)) >> shift;
        s += (v->prev1 * f0[filt] + v->prev2 * f1[filt] + 32) >> 6;
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        v->prev2 = v->prev1; v->prev1 = s;
        v->buf[i] = (s16)s;
    }
    if (b[1] & 4) v->repeat = v->addr;
}

static void next_block(voice_t *v) {
    const u8 *b = spu_ram + (v->addr & 0x7FFF0);
    u8 flags = b[1];
    if (flags & 1) {                       /* loop end */
        v->addr = v->repeat;
        if (!(flags & 2)) { v->phase = ENV_RELEASE; v->env = 0; v->on = 0; }
    } else {
        v->addr += 16;
    }
    v->addr &= 0x7FFFF;
    decode_block(v);
}

static void env_step(voice_t *v) {
    int rate, dec, expo, target = 0;
    if (v->phase == ENV_OFF) return;
    switch (v->phase) {
    case ENV_ATTACK: rate = (v->adsr1 >> 8) & 0x7F; dec = 0; expo = v->adsr1 >> 15; break;
    case ENV_DECAY: rate = ((v->adsr1 >> 4) & 15) << 2; dec = 1; expo = 1; target = ((v->adsr1 & 15) + 1) * 0x800; break;
    case ENV_SUSTAIN: rate = (v->adsr2 >> 6) & 0x7F; dec = (v->adsr2 >> 14) & 1; expo = v->adsr2 >> 15; break;
    default: rate = (v->adsr2 & 31) << 2; dec = 1; expo = (v->adsr2 >> 5) & 1; break;
    }
    if (--v->env_wait > 0) return;
    {
        int shift = rate >> 2;
        int step = dec ? -8 + (rate & 3) : 7 - (rate & 3);
        int cycles = 1 << (shift > 11 ? shift - 11 : 0);
        int val = step << (shift < 11 ? 11 - shift : 0);
        if (expo && !dec && v->env > 0x6000) cycles *= 4;
        if (expo && dec) val = val * v->env >> 15;
        v->env_wait = cycles;
        v->env += val;
    }
    if (v->env > 0x7FFF) v->env = 0x7FFF;
    if (v->env < 0) v->env = 0;
    if (v->phase == ENV_ATTACK && v->env >= 0x7FFF) { v->phase = ENV_DECAY; v->env_wait = 0; }
    else if (v->phase == ENV_DECAY && v->env <= target) { v->phase = ENV_SUSTAIN; v->env_wait = 0; }
    else if (v->phase == ENV_RELEASE && v->env <= 0) { v->phase = ENV_OFF; v->on = 0; }
}

static void key_on(int i) {
    voice_t *v = &vc[i]; static int log_on = -1;
    if (log_on < 0) log_on = getenv("HMBTN_KEYLOG") != 0;      /* tests: which sounds are played, and when */
    if (log_on) rt_log("key: blank %u voice %d sample %05x pitch %x volume %x %x\n", vblank_count, i, v->start & 0x7FFF0, v->pitch, v->voll, v->volr);
    v->addr = v->start & 0x7FFF0;
    v->repeat = v->start & 0x7FFF0;
    v->prev1 = v->prev2 = 0;
    v->pos = 0; v->idx = 0;
    v->env = 0; v->phase = ENV_ATTACK; v->env_wait = 0;
    v->on = 1;
    decode_block(v);
    v->last = v->cur = 0;
}
static void key_off(int i) { if (vc[i].phase != ENV_OFF) { vc[i].phase = ENV_RELEASE; vc[i].env_wait = 0; } }

static inline int vol(u16 reg) { return (reg & 0x8000) ? 0x7FFF : (s16)((reg & 0x7FFF) << 1); }

/* ---------------------------------------------------------------- reverb
 * the console's network of comb and all-pass filters, at half the rate, in
 * its work area at the end of sound RAM; the preset sets its 32 values */
enum { dAPF1, dAPF2, vIIR, vCOMB1, vCOMB2, vCOMB3, vCOMB4, vWALL, vAPF1, vAPF2, mLSAME, mRSAME, mLCOMB1, mRCOMB1,
       mLCOMB2, mRCOMB2, dLSAME, dRSAME, mLDIFF, mRDIFF, mLCOMB3, mRCOMB3, mLCOMB4, mRCOMB4, dLDIFF, dRDIFF,
       mLAPF1, mRAPF1, mLAPF2, mRAPF2, vLIN, vRIN };
static s16 rv[32];
static int rv_on, rv_voll, rv_volr, rv_phase, rv_cd;
static u32 rv_base = 0x7FFF0, rv_pos = 0x7FFF0;
static s16 rv_in[2], rv_out[2], rv_last[2];

static inline int sat(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }
static inline u32 rv_addr(int off) {
    u32 size = 0x80000 - rv_base, a = rv_pos - rv_base + (u32)off;
    a %= size;
    return (rv_base + a) & ~1u;
}
static inline int rr(int off) { s16 v; memcpy(&v, spu_ram + rv_addr(off), 2); return v; }
static inline void rw(int off, int val) { s16 v = (s16)sat(val); if (rv_on) memcpy(spu_ram + rv_addr(off), &v, 2); }
#define OFS(i) ((int)(u16)rv[i] * 8)
#define MUL(a, b) (((a) * (b)) >> 15)

static void reverb_step(int inl, int inr) {
    int side, in[2], out[2];
    in[0] = MUL(inl, rv[vLIN]); in[1] = MUL(inr, rv[vRIN]);
    {
        static const u8 same[2] = { mLSAME, mRSAME }, dsame[2] = { dLSAME, dRSAME }, diff[2] = { mLDIFF, mRDIFF }, ddiff[2] = { dRDIFF, dLDIFF };
        for (side = 0; side < 2; side++) {
            int p = rr(OFS(same[side]) - 2);
            rw(OFS(same[side]), p + MUL(sat(in[side] + MUL(rr(OFS(dsame[side])), rv[vWALL]) - p), rv[vIIR]));
            p = rr(OFS(diff[side]) - 2);
            rw(OFS(diff[side]), p + MUL(sat(in[side] + MUL(rr(OFS(ddiff[side])), rv[vWALL]) - p), rv[vIIR]));
        }
    }
    for (side = 0; side < 2; side++) {
        int o = MUL(rv[vCOMB1], rr(OFS(mLCOMB1 + side))) + MUL(rv[vCOMB2], rr(OFS(mLCOMB2 + side)))
              + MUL(rv[vCOMB3], rr(OFS(mLCOMB3 + side))) + MUL(rv[vCOMB4], rr(OFS(mLCOMB4 + side))), d;
        o = sat(o);
        d = rr(OFS(mLAPF1 + side) - OFS(dAPF1));
        o = sat(o - MUL(rv[vAPF1], d)); rw(OFS(mLAPF1 + side), o); o = sat(MUL(o, rv[vAPF1]) + d);
        d = rr(OFS(mLAPF2 + side) - OFS(dAPF2));
        o = sat(o - MUL(rv[vAPF2], d)); rw(OFS(mLAPF2 + side), o); o = sat(MUL(o, rv[vAPF2]) + d);
        out[side] = o;
    }
    rv_last[0] = rv_out[0]; rv_last[1] = rv_out[1];
    rv_out[0] = (s16)out[0]; rv_out[1] = (s16)out[1];
    rv_pos += 2;
    if (rv_pos >= 0x80000) rv_pos = rv_base;
}

static int noise_clock, noise_wait, noise_val = 1;
static int noise_step(void) {
    int shift = noise_clock >> 2, step = (noise_clock & 3) + 4;
    noise_wait -= step;
    while (noise_wait < 0) {
        int b = ((noise_val >> 15) ^ (noise_val >> 12) ^ (noise_val >> 11) ^ (noise_val >> 10) ^ 1) & 1;
        noise_val = ((noise_val << 1) | b) & 0xFFFF;
        noise_wait += 0x20000 >> shift;
    }
    return (s16)noise_val;
}

void spu_mix(s16 *out, int frames) {
    int f, i;
    for (f = 0; f < frames; f++) {
        int l = 0, r = 0, el = 0, er = 0, nz = noise_step();
        for (i = 0; i < 24; i++) {
            voice_t *v = &vc[i];
            int s, step, a, b;
            if (v->phase == ENV_OFF) continue;
            step = v->pitch > 0x4000 ? 0x4000 : v->pitch;
            /* linear interpolation between the last two samples */
            s = v->last + (((v->cur - v->last) * (int)(v->pos & 0xFFF)) >> 12);
            v->pos += step;
            while (v->pos >= 0x1000) {
                v->pos -= 0x1000;
                v->last = v->cur;
                v->cur = v->buf[v->idx];
                if (++v->idx >= 28) { v->idx = 0; next_block(v); }
            }
            if (v->noise) s = nz;
            env_step(v);
            s = s * v->env >> 15;
            a = s * vol(v->voll) >> 15;
            b = s * vol(v->volr) >> 15;
            l += a; r += b;
            if (v->reverb) { el += a; er += b; }
        }
        if (xa_r != xa_w) {
            u32 k = xa_r & (XA_RING - 1);
            if (cd_mix) {
                int a = xa_ring[k * 2] * vol(cdvol_l) >> 15, b = xa_ring[k * 2 + 1] * vol(cdvol_r) >> 15;
                l += a; r += b;
                if (rv_cd) { el += a; er += b; }
            }
            xa_r++;
        }
        if ((rv_phase ^= 1)) { rv_in[0] = (s16)sat(el); rv_in[1] = (s16)sat(er); }
        else reverb_step((rv_in[0] + sat(el)) / 2, (rv_in[1] + sat(er)) / 2);
        if (rv_phase) { l += MUL(rv_out[0], rv_voll); r += MUL(rv_out[1], rv_volr); }
        else { l += MUL((rv_out[0] + rv_last[0]) / 2, rv_voll); r += MUL((rv_out[1] + rv_last[1]) / 2, rv_volr); }
        l = sat(l) * vol(mvol_l) >> 15;
        r = sat(r) * vol(mvol_r) >> 15;
        out[f * 2] = (s16)sat(l); out[f * 2 + 1] = (s16)sat(r);
    }
}

float spu_master(void) { return (vol(mvol_l) + vol(mvol_r)) / 65532.0f; }
void spu_frame(void) {
    static s16 pcm[800 * 2];
    static double carry;
    int n;
    carry += 44100.0 * 16683 / 1000000.0;
    n = (int)carry; carry -= n;
    spu_mix(pcm, n);
    { extern void storm_sound(s16 *pcm, int frames); extern void snow_sound(s16 *pcm, int frames); extern void nature_sound(s16 *pcm, int frames); extern void blizzard_sound(s16 *pcm, int frames); extern int port_nature, port_steps; { extern void cat_sound(s16 *pcm, int frames); own_sound(cat_sound, pcm, n, VOL_CAT, sound_cat); } own_sound(nature_sound, pcm, n, VOL_NATURE, 1); own_sound(blizzard_sound, pcm, n, VOL_BLIZZARD, sound_blizzard); own_sound(storm_sound, pcm, n, VOL_THUNDER, sound_thunder); { extern void indoors_sound(s16 *pcm, int frames); own_sound(indoors_sound, pcm, n, VOL_INDOORS, sound_indoors); } { extern void shed_sound(s16 *pcm, int frames); own_sound(shed_sound, pcm, n, VOL_SHED, sound_shed); } { extern void mill_sound(s16 *pcm, int frames); own_sound(mill_sound, pcm, n, VOL_MILL, sound_mill); } { extern void jump_sound(s16 *pcm, int frames); own_sound(jump_sound, pcm, n, VOL_JUMP, sound_jump); } own_sound(snow_sound, pcm, n, VOL_STEPS, 1); { extern void steps_mix(s16 *pcm, int frames); own_sound(steps_mix, pcm, n, VOL_STEPS + 0, 1); } }
    platform_audio(pcm, n);
}

void spu_init(void) {
    memset(vc, 0, sizeof vc);
    memset(spu_ram, 0, sizeof spu_ram);
}

/* ---------------------------------------------------------------- libspu
 * the library's own variables that its remaining (recompiled) parts read:
 * the memory allocator needs the reverb's reserved area, key status the
 * keyed voices */
#define G_TRANS_ADDR 0x80055a34u
#define G_TRANS_MODE 0x80055a38u
#define G_KEYSTAT 0x80055a88u
#define G_REV_FLAG 0x80055a90u
#define G_REV_RESERVE 0x80055a94u
#define G_REV_OFFSET 0x80055a98u
#define G_REV_MODE 0x80055aa0u
#define G_REV_DEPTHL 0x80055aa4u
#define G_REV_DEPTHR 0x80055aa6u
#define G_REV_DELAY 0x80055aa8u
#define G_REV_FEEDBACK 0x80055aacu
#define G_REV_STARTS 0x80055b0cu    /* work area start of each mode, 8 bytes a unit */
#define G_REV_PRESETS 0x800560acu   /* mask and 32 values of each mode */

static void rev_base(u32 units) { rv_base = (units * 8) & 0x7FFF8; if (rv_base < 0x1000) rv_base = 0x7FFF0; rv_pos = rv_base; }
static void rev_attr(u32 a) {
    u32 mask = RD32(a); int i;
    for (i = 0; i < 32; i++) if (!mask || (mask & (1u << i))) rv[i] = (s16)RD16(a + 4 + i * 2);
}
static int rev_area_free(u32 units) {   /* not taken by SpuMalloc? */
    cpu_t save = cpu; u32 v;
    A0 = units; f_80027954(); v = V0;    /* _SpuIsInAllocateArea_ */
    cpu = save;
    return v == 0;
}

HLE_FN(80026204, _spu_init) {
    int i;
    for (i = 0; i < 24; i++) { memset(&vc[i], 0, sizeof vc[i]); vc[i].pitch = 0x3FFF; vc[i].start = 0x1000; }
    mvol_l = mvol_r = 0; rv_on = rv_voll = rv_volr = 0; rv_cd = 0; noise_clock = 0;
    WR16(G_TRANS_ADDR, 0x200); WR32(G_TRANS_MODE, 0); WR32(0x80055a3c, 0);
    WR32(0x80055a40, 2); WR32(0x80055a44, 3); WR32(0x80055a48, 8); WR32(0x80055a4c, 7);
    WR32(0x80055a50, 1); WR32(0x80055a54, 0); WR32(0x80055a58, 0);
    V0 = 0;
}
HLE_FN(80026e2c, SpuStart) { WR32(0x80055aec, 1); }
HLE_FN(80026b10, _spu_FsetRXX) { if (A0 == 0xD1) rev_base((A2 ? A1 >> 3 : A1) & 0xFFFF); else rt_log("_spu_FsetRXX %x %x\n", A0, A1); }

/* libsnd's own start: 16 settings of the chip from a table (all volumes and
 * voices off), then its voice manager and the sequence table */
HLE_FN(80027634, _SsInit) {
    u32 ra = RA, i;
    mvol_l = (s16)RD16(0x80055b48); mvol_r = (s16)RD16(0x80055b4a);
    rv_voll = (s16)RD16(0x80055b4c); rv_volr = (s16)RD16(0x80055b4e);
    SP -= 0x18; A0 = 0x18; f_8002f1b4(); SP += 0x18; RA = ra;   /* _SsVmInit(24) */
    for (i = 0; i < 32 * 16; i++) WR32(0x800a0890 + i * 4, 0);
    WR32(0x800a080c, 60); WR32(0x800a0808, 0); WR32(0x800a0804, 0);
}

HLE_FN(80032984, SpuSetTransferStartAddr) {
    if (A0 < 0x1010 || A0 >= 0x7FFF9) { V0 = 0; return; }
    xfer_addr = (A0 + 7) & 0x7FFF8;
    WR16(G_TRANS_ADDR, xfer_addr >> 3);
    V0 = xfer_addr;
}
HLE_FN(800329e4, SpuSetTransferMode) { WR32(0x80055a8c, A0); WR32(G_TRANS_MODE, A0 == 1); V0 = A0; }
HLE_FN(80032ad4, SpuIsTransferCompleted) { WR32(0x80055a50, 1); V0 = 1; }
/* writes, and leaves the transfer address after what it wrote */
HLE_FN(80032a14, SpuWritePartly) {
    u32 n = A1 > 0x7EFF0 ? 0x7EFF0 : A1, i;
    for (i = 0; i < n && xfer_addr + i < sizeof spu_ram; i++) spu_ram[xfer_addr + i] = (u8)RD8(A0 + i);
    xfer_addr = (xfer_addr + n + 7) & 0x7FFF8;
    WR16(G_TRANS_ADDR, xfer_addr >> 3);
    V0 = n;
}

/* CdInit's part: CD input at 0x3FFF on both sides, CD audio on */
void spu_cd_initvol(void) { cdvol_l = cdvol_r = 0x3FFF; cd_mix = 1; }

HLE_FN(8002efd4, SpuSetKey) {
    u32 k = RD32(G_KEYSTAT), m = A1 & 0xFFFFFF;
    int i;
    for (i = 0; i < 24; i++) {
        if (!(m & (1u << i))) continue;
        if (A0 == 1) key_on(i); else if (A0 == 0) key_off(i);
    }
    if (A0 == 1) k |= m; else if (A0 == 0) k &= ~m;
    WR32(G_KEYSTAT, k);
}
static int key_status(int i) {
    int env = vc[i].phase != ENV_OFF && (vc[i].env > 0 || vc[i].phase == ENV_ATTACK);
    return (RD32(G_KEYSTAT) >> i) & 1 ? (env ? 1 : 3) : (env ? 2 : 0);
}
HLE_FN(80026174, SpuGetKeyStatus) {
    int i;
    for (i = 0; i < 24; i++) if (A0 & (1u << i)) { V0 = key_status(i); return; }
    V0 = (u32)-1;
}
HLE_FN(80026fa8, SpuGetAllKeysStatus) { int i; for (i = 0; i < 24; i++) WR8(A0 + i, key_status(i)); }
HLE_FN(80026ed4, SpuRGetAllKeysStatus) {
    s32 lo = (s32)A0, hi = (s32)A1, i;
    if (lo < 0 || hi > 23 || lo > hi) { V0 = (u32)-3; return; }
    for (i = lo; i <= hi; i++) WR8(A2 + i, key_status(i));
    V0 = 0;
}
HLE_FN(8002f194, SpuGetVoiceEnvelope) {
    voice_t *v = &vc[A0 % 24];
    WR16(A1, v->phase == ENV_OFF ? 0 : v->env ? v->env : v->phase == ENV_ATTACK ? 1 : 0);
}

/* SpuVoiceAttr: voice 0, mask 4, volume 8, volmode 12, volumex 16, pitch 20,
 * note 22, sample_note 24, envx 26, addr 28, loop_addr 32, a_mode 36, s_mode 40,
 * r_mode 44, ar 48, dr 50, sr 52, rr 54, sl 56, adsr1 58, adsr2 60 */
HLE_FN(8002c024, SpuSetVoiceAttr) {
    u32 a = A0, voices = RD32(a), mask = RD32(a + 4);
    int i;
#define HAS(bit) (mask == 0 || (mask & (1u << (bit))))
#define MIN(x, m) ((x) > (m) ? (m) : (x))
    for (i = 0; i < 24; i++) {
        voice_t *v = &vc[i];
        if (!(voices & (1u << i))) continue;
        if (HAS(4)) v->pitch = (u16)RD16(a + 20);
        if (HAS(5)) {
            s32 note = (s16)RD16(a + 22), base = (s16)RD16(a + 24);
            double semis = ((note >> 8) + (note & 0xFF) / 128.0) - ((base >> 8) + (base & 0xFF) / 128.0);
            v->pitch = (u16)(0x1000 * pow(2.0, semis / 12.0));
        }
        if (HAS(0)) v->voll = (u16)(RD16(a + 8) & 0x7FFF);     /* no sweeps: the game's calls set none */
        if (HAS(1)) v->volr = (u16)(RD16(a + 10) & 0x7FFF);
        if (HAS(7)) v->start = RD32(a + 28) & 0x7FFFF;
        if (HAS(16)) v->repeat = RD32(a + 32) & 0x7FFFF;
        if (HAS(17)) v->adsr1 = (u16)RD16(a + 58);
        if (HAS(18)) v->adsr2 = (u16)RD16(a + 60);
        if (HAS(11)) v->adsr1 = (u16)((v->adsr1 & 0xFF) | ((MIN(RD16(a + 48), 0x7F) | (HAS(8) && RD32(a + 36) == 5 ? 0x80 : 0)) << 8));
        if (HAS(12)) v->adsr1 = (u16)((v->adsr1 & 0xFF0F) | (MIN(RD16(a + 50), 15) << 4));
        if (HAS(13)) {
            u32 m = HAS(9) ? RD32(a + 40) : 3, bits = m == 5 ? 0x200 : m == 1 ? 0 : m == 7 ? 0x300 : 0x100;
            v->adsr2 = (u16)((v->adsr2 & 0x3F) | ((MIN(RD16(a + 52), 0x7F) | bits) << 6));
        }
        if (HAS(14)) v->adsr2 = (u16)((v->adsr2 & 0xFFC0) | MIN(RD16(a + 54), 31) | (HAS(10) && RD32(a + 44) == 7 ? 0x20 : 0));
        if (HAS(15)) v->adsr1 = (u16)((v->adsr1 & 0xFFF0) | MIN(RD16(a + 56), 15));
    }
}

/* SpuCommonAttr: mask 0, mvol 4, mvolmode 8, mvolx 12, cd.volume 16, cd.reverb 20,
 * cd.mix 24, ext.volume 28 ... (no external input here) */
HLE_FN(80027034, SpuSetCommonAttr) {
    u32 a = A0, mask = RD32(a);
    if (HAS(0)) mvol_l = (s16)(RD16(a + 4) & 0x7FFF);
    if (HAS(1)) mvol_r = (s16)(RD16(a + 6) & 0x7FFF);
    if (HAS(6)) cdvol_l = (s16)RD16(a + 16);
    if (HAS(7)) cdvol_r = (s16)RD16(a + 18);
    if (HAS(8)) rv_cd = RD32(a + 20) != 0;
    if (HAS(9)) cd_mix = RD32(a + 24) != 0;
}

/* voices sent to the reverb, or playing noise: mode 0 off, 1 on, 8 exactly these */
static u32 any_voices(int reg) {
    u32 m = 0; int i;
    for (i = 0; i < 24; i++) if (reg == 0xCC ? vc[i].reverb : reg == 0xCA ? vc[i].noise : 0) m |= 1u << i;
    return m;
}
HLE_FN(8002ec54, _SpuSetAnyVoice) {
    u32 old = any_voices((int)A2), m = A1 & 0xFFFFFF; int i;
    m = A0 == 0 ? old & ~m : A0 == 1 ? old | m : A0 == 8 ? m : old;
    for (i = 0; i < 24; i++) { if (A2 == 0xCC) vc[i].reverb = (m >> i) & 1; if (A2 == 0xCA) vc[i].noise = (m >> i) & 1; }
    V0 = m;
}
HLE_FN(8002ef44, _SpuGetAnyVoice) { V0 = any_voices((int)A0); }
HLE_FN(80030494, SpuSetNoiseClock) { s32 c = (s32)A0; c = c < 0 ? 0 : c > 63 ? 63 : c; noise_clock = c; V0 = (u32)c; }

HLE_FN(8002df24, SpuSetReverb) {
    if (A0 == 0) {
        rv_on = 0; rv_voll = rv_volr = 0;
        WR32(G_REV_FLAG, 0); WR16(G_REV_DEPTHL, 0); WR16(G_REV_DEPTHR, 0);
    } else if (A0 == 1) {
        rv_on = RD32(G_REV_RESERVE) == 1 || rev_area_free(RD32(G_REV_OFFSET));
        WR32(G_REV_FLAG, rv_on);
    }
    V0 = RD32(G_REV_FLAG);
}
static void rev_depth(u32 a, u32 mask) {
    if (HAS(1)) { rv_voll = (s16)RD16(a + 8); WR16(G_REV_DEPTHL, RD16(a + 8)); }
    if (HAS(2)) { rv_volr = (s16)RD16(a + 10); WR16(G_REV_DEPTHR, RD16(a + 10)); }
}
HLE_FN(8002a354, SpuSetReverbDepth) { rev_depth(A0, RD32(A0)); V0 = 0; }
static void rev_clear(void) { memset(spu_ram + rv_base, 0, sizeof spu_ram - rv_base); }
HLE_FN(80027734, SpuClearReverbWorkArea) {
    u32 start = A0 < 10 ? RD32(G_REV_STARTS + A0 * 4) : 0;
    if (A0 >= 10 || !rev_area_free(start)) { V0 = (u32)-1; return; }
    start = A0 == 0 ? 0x7FFF0 : (start * 8) & 0x7FFFF;
    memset(spu_ram + start, 0, sizeof spu_ram - start);
    V0 = 0;
}
/* SpuReverbAttr: mask 0, mode 4, depth 8, delay 12, feedback 16 */
HLE_FN(8002d444, SpuSetReverbModeParam) {
    u32 a = A0, mask = RD32(a), mode = RD32(G_REV_MODE);
    int newmode = 0, clear = 0;
    if (HAS(0)) {
        mode = RD32(a + 4);
        clear = (mode & 0x100) != 0; mode &= ~0x100u;
        if (mode >= 10 || !rev_area_free(RD32(G_REV_STARTS + mode * 4))) { V0 = (u32)-1; return; }
        newmode = 1;
        WR32(G_REV_OFFSET, RD32(G_REV_STARTS + mode * 4));
        WR32(G_REV_MODE, mode);
        WR32(G_REV_DELAY, mode == 7 || mode == 8 ? 0x7F : 0);
        WR32(G_REV_FEEDBACK, mode == 7 ? 0x7F : 0);
        rev_attr(G_REV_PRESETS + mode * 0x44);
    }
    if (mode == 7 || mode == 8) {   /* echo and delay take a time and (echo) a feedback */
        if (HAS(3)) {
            s32 d = (s32)RD32(a + 12), k = d * 0x2000 / 0x7F, h = d * 0x1000 / 0x7F;
            u32 p = G_REV_PRESETS + mode * 0x44 + 4;
#define PRE(i) ((s16)RD16(p + (i) * 2))
            WR32(G_REV_DELAY, d);
            rv[mLSAME] = (s16)(k - PRE(dAPF1)); rv[mRSAME] = (s16)(h - PRE(dAPF2));
            rv[mLCOMB1] = (s16)(PRE(mRCOMB1) + h); rv[dLSAME] = (s16)(PRE(dRSAME) + h);
            rv[mLAPF1] = (s16)(PRE(mLAPF2) + h); rv[mRAPF1] = (s16)(PRE(mRAPF2) + h);
#undef PRE
        }
        if (HAS(4)) { s32 f = (s32)RD32(a + 16); WR32(G_REV_FEEDBACK, f); rv[vWALL] = (s16)(f * 0x8100 / 0x7F); }
    }
    if (newmode) {
        rv_voll = rv_volr = 0; WR16(G_REV_DEPTHL, 0); WR16(G_REV_DEPTHR, 0);
        rev_base(RD32(G_REV_OFFSET));
        if (clear) rev_clear();
    } else rev_depth(a, mask);
    V0 = 0;
}
#undef HAS
